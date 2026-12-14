#define _GNU_SOURCE
#include "isolate.h"
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/avutil.h>
#include <libavutil/channel_layout.h>
#include <libavutil/mem.h>
#include <libavutil/intreadwrite.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>

/* Single-purpose Linux worker; argv contains only a mode, a demuxer id, byte
 * count, 24 Hz starting slot and fixed output dimensions. No URL or filename. */
enum { MAX_BYTES=16*1024*1024, MAX_PIXELS=1920*1080, MAX_SECONDS=300,
       FPS=24, RATE=24000, MAX_FRAMES=FPS*MAX_SECONDS, MAX_SAMPLES=RATE*MAX_SECONDS,
       MAX_PREFIX=1024, MAX_DELAY=5*RATE,
       MAX_PACKETS=65536, MAX_DECODED_FRAMES=65536, AUDIO_CHUNK=8192 };
typedef struct {
    uint8_t *data;
    int pos, size;
} Input;
typedef struct {
    AVFormatContext *fmt;
    AVCodecContext *dec;
    AVStream *stream;
    int audio, index, start;
    int width, height;
    int picture, picture_end, grid;
    int64_t origin;
    AVPacket *prefix[MAX_PREFIX];
    int read, saved, offset, end; /* signed audio minus video in 24 kHz samples */
    struct SwsContext *scale;
    uint8_t *pixels;
    struct SwrContext *resample;
    int samples, channels, sample_rate, sample_fmt;
} Decoder;

static int number(const char *s, int cap) {
    int out=0;
    if (!s || !*s) return -1;
    for (; *s; ++s) {
        if (*s<'0' || *s>'9' || out>(cap-(*s-'0'))/10) return -1;
        out=out*10+*s-'0';
    }
    return out<=cap ? out : -1;
}
static int emit(const void *data, size_t n) {
    const uint8_t *p=data;
    while (n) {
        ssize_t count=write(1,p,n);
        if (count<0 && errno==EINTR) continue;
        if (count<=0) return -1;
        n-=(size_t)count;
        p+=count;
    }
    return 0;
}
static int read_input(Input *in, int mp4) {
    in->data=av_mallocz((size_t)in->size + AV_INPUT_BUFFER_PADDING_SIZE);
    if (!in->data) return -1;
    for (int i=0; i<in->size;) {
        ssize_t n=read(0,in->data+i,(size_t)(in->size-i));
        if (n<0 && errno==EINTR) continue;
        if (n<=0) return -1;
        i+=(int)n;
    }
    return mp4 ? memcmp(in->data+4,"ftyp",4) : memcmp(in->data,"\x1a\x45\xdf\xa3",4);
}
static int take(void *opaque, uint8_t *buf, int size) {
    Input *in=opaque;
    if (size<=0 || in->pos>=in->size) return AVERROR_EOF;
    if (size>in->size-in->pos) size=in->size-in->pos;
    memcpy(buf,in->data+in->pos,(size_t)size);
    in->pos+=size;
    return size;
}
static int64_t seek_in(void *opaque, int64_t offset, int whence) {
    Input *in=opaque;
    if (whence==AVSEEK_SIZE) return in->size;
    whence&=~AVSEEK_FORCE;
    int base=whence==SEEK_SET?0:whence==SEEK_END?in->size:whence==SEEK_CUR?in->pos:-1;
    if (base<0 || offset < -base || offset>in->size-base) return AVERROR(EINVAL);
    return in->pos=base+(int)offset;
}
static int deny_open(AVFormatContext *s, AVIOContext **io, const char *url, int flags,
                     AVDictionary **options) {
    (void)s; (void)io; (void)url; (void)flags; (void)options;
    return AVERROR(EPERM);
}
static int valid_size(int w,int h) {
    return w>0 && h>0 && w<=2048 && h<=2048 && w*h<=MAX_PIXELS;
}
/* Establish a common presentation origin without opening another demuxer or
 * reading the media twice. Keep just this worker's selected packets while
 * waiting for the other start. No audio decoding or device access for video.
 * Missing timestamps/streams retain the original zero-based behavior. */
static int starts(Decoder *d, int probe) {
    AVStream *s[2]={NULL,NULL};
    for (unsigned i=0;i<d->fmt->nb_streams;i++) {
        AVStream *st=d->fmt->streams[i];
        if (st->disposition&AV_DISPOSITION_ATTACHED_PIC) continue;
        int type=st->codecpar->codec_type;
        if (type==AVMEDIA_TYPE_VIDEO && !s[0]) s[0]=st;
        if (type==AVMEDIA_TYPE_AUDIO && !s[1]) s[1]=st;
    }
    if (!s[0] || !s[1]) return 0;
    AVPacket *p=av_packet_alloc();
    if (!p) return -1;
    int64_t stamp[2]={AV_NOPTS_VALUE,AV_NOPTS_VALUE};
    int bytes=0;
    while (d->read<MAX_PREFIX && (stamp[0]==AV_NOPTS_VALUE || stamp[1]==AV_NOPTS_VALUE)) {
        int rc=av_read_frame(d->fmt,p);
        if (rc==AVERROR_EOF) break;
        if (rc<0 || p->size<0 || p->size>MAX_BYTES-bytes) return -1;
        ++d->read;
        bytes+=p->size;
        int track=p->stream_index==s[0]->index?0:p->stream_index==s[1]->index?1:-1;
        if (track>=0 && stamp[track]==AV_NOPTS_VALUE) {
            AVStream *st=s[track];
            AVRational tb=st->time_base;
            if (tb.num<=0 || tb.den<=0) return -1;
            int64_t ts=p->pts;
            if (ts==AV_NOPTS_VALUE) ts=p->dts;
            if (ts==AV_NOPTS_VALUE) ts=0;
            /* MP4 edits may signal skipped samples on the first packet.
             * Opus in WebM signals codec delay in the stream parameters
             * instead. Apply one correction in container ticks, not both. */
            if (track) {
                int rate=st->codecpar->sample_rate;
                int64_t skip=st->codecpar->initial_padding;
                for (int i=0;i<p->side_data_elems;i++) {
                    const AVPacketSideData *sd=&p->side_data[i];
                    if (sd->type==AV_PKT_DATA_SKIP_SAMPLES && sd->size>=4)
                        skip=AV_RL32(sd->data);
                }
                if (skip>0 && rate>0) {
                    if (skip>rate) return -1;
                    int64_t correction=av_rescale_q(skip,(AVRational){1,rate},tb);
                    if (correction<0 || ts>INT64_MAX-correction) return -1;
                    ts+=correction;
                }
            }
            stamp[track]=av_rescale_q(ts,tb,(AVRational){1,RATE});
            if (stamp[track]<INT_MIN || stamp[track]>INT_MAX) return -1;
        }
        if (!probe && p->stream_index==d->index) {
            AVPacket *held=av_packet_alloc();
            if (!held) return -1;
            av_packet_move_ref(held,p);
            d->prefix[d->saved++]=held;
        }
        av_packet_unref(p);
    }
    av_packet_free(&p);
    if (stamp[0]==AV_NOPTS_VALUE || stamp[1]==AV_NOPTS_VALUE) return 0;
    int64_t diff=stamp[1]-stamp[0];
    if (!diff) return 0;
    if (diff< -MAX_DELAY || diff>MAX_DELAY) return -1;
    d->offset=(int)diff;
    /* Fragmented MP4 may expose only per-track durations. WebM segment
     * duration already includes the delay. Extend only a bounded final
     * hold/silence; never use untrusted duration to emit arbitrary frames. */
    int64_t end=0;
    if (d->fmt->duration>0)
        end=av_rescale_q(d->fmt->duration,AV_TIME_BASE_Q,(AVRational){1,RATE});
    for (int i=0;i<2;i++) {
        if (s[i]->duration<=0) continue;
        int64_t n=av_rescale_q(s[i]->duration,s[i]->time_base,(AVRational){1,RATE});
        if (n<0 || n>MAX_SAMPLES) return -1;
        end=FFMAX(end,n+FFMAX(0,i?diff:-diff));
    }
    if (end>MAX_SAMPLES) return -1;
    d->end=(int)end;
    return 0;
}
static int prepare(Decoder *d, Input *in, int mp4, int probe) {
    AVFormatContext *fmt=avformat_alloc_context();
    uint8_t *buffer=av_malloc(32768);
    if (!fmt || !buffer) return -1;
    fmt->pb=avio_alloc_context(buffer,32768,0,in,take,NULL,seek_in);
    if (!fmt->pb) return -1;
    fmt->flags|=AVFMT_FLAG_CUSTOM_IO;
    fmt->io_open=deny_open;
    fmt->protocol_whitelist=av_strdup("lilt-no-external-protocol");
    fmt->max_streams=8;
    fmt->probesize=1048576;
    fmt->max_analyze_duration=2*AV_TIME_BASE;
    AVDictionary *opts=NULL;
    if (mp4 && (av_dict_set(&opts,"enable_drefs","0",0)<0 ||
                av_dict_set(&opts,"use_absolute_path","0",0)<0)) return -1;
#if LIBAVFORMAT_VERSION_MAJOR >= 59
    const
#endif
    AVInputFormat *format=av_find_input_format(mp4 ? "mov" : "matroska");
    if (!format || !fmt->protocol_whitelist ||
        avformat_open_input(&fmt,NULL,format,&opts)<0) return -1;
    av_dict_free(&opts);
    d->fmt=fmt;
    if (fmt->duration > (int64_t)MAX_SECONDS*AV_TIME_BASE) return -1;
    for (unsigned i=0;i<fmt->nb_streams;i++) {
        AVStream *s=fmt->streams[i];
        if (s->disposition & AV_DISPOSITION_ATTACHED_PIC) continue;
        if (s->codecpar->codec_type!=(d->audio?AVMEDIA_TYPE_AUDIO:AVMEDIA_TYPE_VIDEO)) continue;
        d->stream=s;
        d->index=(int)i;
        break;
    }
    if (!d->stream || d->stream->time_base.den<=0 || d->stream->time_base.num<=0) return -1;
    AVCodecParameters *par=d->stream->codecpar;
    if (!d->audio && !valid_size(par->width,par->height)) return -1;
    enum AVCodecID codec=par->codec_id;
    if (d->audio) {
        if (codec!=AV_CODEC_ID_AAC && codec!=AV_CODEC_ID_OPUS &&
            codec!=AV_CODEC_ID_VORBIS && codec!=AV_CODEC_ID_MP3 &&
            codec!=AV_CODEC_ID_FLAC) return -1;
    } else if (codec!=AV_CODEC_ID_H264 && codec!=AV_CODEC_ID_MPEG4 &&
               codec!=AV_CODEC_ID_VP8 && codec!=AV_CODEC_ID_VP9) return -1;
    if (starts(d,probe)) return -1;
    if (probe) {
        char metadata[128];
        int64_t us=d->end ? av_rescale_q(d->end,(AVRational){1,RATE},AV_TIME_BASE_Q) :
                            fmt->duration;
        if (us<=0 && d->stream->duration>0)
            us=av_rescale_q(d->stream->duration,d->stream->time_base,AV_TIME_BASE_Q);
        if (us<0) us=0;
        if (us>(int64_t)MAX_SECONDS*AV_TIME_BASE) return -1;
        int n=snprintf(metadata,sizeof metadata,"width=%d\nheight=%d\nduration=%d.%06d\n",
                       par->width,par->height,(int)(us/AV_TIME_BASE),(int)(us%AV_TIME_BASE));
        return n>0 && (size_t)n<sizeof metadata ? emit(metadata,(size_t)n) : -1;
    }
    const AVCodec *decoder=avcodec_find_decoder(codec);
    if (!decoder || !(d->dec=avcodec_alloc_context3(decoder)) ||
        avcodec_parameters_to_context(d->dec,par)<0) return -1;
    d->dec->thread_count=1;
    d->dec->thread_type=0;
    d->dec->max_pixels=MAX_PIXELS;
    d->dec->pkt_timebase=d->stream->time_base;
    if (avcodec_open2(d->dec,decoder,NULL)<0) return -1;
    if (!d->audio) {
        d->pixels=av_mallocz((size_t)d->width*d->height*4+64);
        if (!d->pixels) return -1;
    }
    return 0;
}

/* Keep only the most recent converted frame. Bound the presentation timeline
 * rather than trusting an arbitrary frame count or timestamps in the file. */
static int display_until(Decoder *d,int end) {
    if (end>MAX_FRAMES) end=MAX_FRAMES;
    while (d->picture && d->grid<end) {
        if (d->grid>=d->start && emit(d->pixels,(size_t)d->width*d->height*4)) return -1;
        d->grid++;
    }
    return 0;
}
static int picture(Decoder *d, AVFrame *frame) {
    if (!valid_size(frame->width,frame->height)) return -1;
    AVRational rate={1,FPS};
    int slot=d->picture_end;
    int64_t pts=frame->best_effort_timestamp;
    if (pts!=AV_NOPTS_VALUE) {
        int64_t ts=av_rescale_q(pts,d->stream->time_base,rate);
        if (ts<INT_MIN || ts>INT_MAX) return -1;
        if (d->origin==AV_NOPTS_VALUE) d->origin=ts-slot;
        int64_t rel=ts-d->origin;
        if (rel<0 || rel>MAX_FRAMES) return -1;
        slot=(int)rel;
    }
    if (slot<d->grid || display_until(d,slot)) return -1;
#if LIBAVUTIL_VERSION_MAJOR >= 58
    int64_t ticks=frame->duration;
#else
    int64_t ticks=frame->pkt_duration;
#endif
    int64_t span=ticks>0 ? av_rescale_q(ticks,d->stream->time_base,rate) : 0;
    if (span<=0 && d->stream->avg_frame_rate.num>0 && d->stream->avg_frame_rate.den>0)
        span=av_rescale_q(1,av_inv_q(d->stream->avg_frame_rate),rate);
    if (span<1) span=1;
    if (span>MAX_FRAMES) return -1;
    d->picture_end=slot+(int)span;
    int w=d->width, h=d->height;
    if (w*frame->height>h*frame->width) w=FFMAX(1,h*frame->width/frame->height);
    else h=FFMAX(1,w*frame->height/frame->width);
    d->scale=sws_getCachedContext(d->scale,frame->width,frame->height,frame->format,
                                  w,h,AV_PIX_FMT_BGRA,SWS_BILINEAR,NULL,NULL,NULL);
    if (!d->scale) return -1;
    if (w!=d->width || h!=d->height) memset(d->pixels,0,(size_t)d->width*d->height*4);
    int stride[4]={d->width*4,0,0,0};
    uint8_t *dst[4]={d->pixels+((d->height-h)/2*d->width+(d->width-w)/2)*4,NULL,NULL,NULL};
    if (sws_scale(d->scale,(const uint8_t *const *)frame->data,frame->linesize,
                  0,frame->height,dst,stride)!=h) return -1;
    d->picture=1;
    return 0;
}
static int convert_audio(Decoder *d,const uint8_t **input,int samples) {
    uint8_t output[AUDIO_CHUNK*2];
    uint8_t *dst[1]={output};
    int got=swr_convert(d->resample,dst,AUDIO_CHUNK,input,samples);
    if (got<0) return -1;
    if (got>MAX_SAMPLES-d->samples) got=MAX_SAMPLES-d->samples;
    int skip=d->start*(RATE/FPS)-d->samples;
    if (skip<0) skip=0;
    if (got>skip && emit(output+2*skip,(size_t)(got-skip)*2)) return -1;
    d->samples+=got;
    return got;
}
static int sound(Decoder *d,AVFrame *frame) {
#if LIBAVUTIL_VERSION_MAJOR >= 57
    int ch=frame->ch_layout.nb_channels;
#else
    int ch=frame->channels;
#endif
    if (ch<1 || ch>8 || frame->sample_rate<8000 || frame->sample_rate>192000 ||
        frame->nb_samples<1 || frame->nb_samples>32768) return -1;
    if (!d->resample) {
        d->channels=ch;
        d->sample_rate=frame->sample_rate;
        d->sample_fmt=frame->format;
#if LIBAVUTIL_VERSION_MAJOR >= 57
        AVChannelLayout mono=AV_CHANNEL_LAYOUT_MONO;
        if (swr_alloc_set_opts2(&d->resample,&mono,AV_SAMPLE_FMT_S16,RATE,&frame->ch_layout,
                                frame->format,frame->sample_rate,0,NULL)<0) return -1;
#else
        int64_t layout=frame->channel_layout ? (int64_t)frame->channel_layout :
                                              av_get_default_channel_layout(ch);
        d->resample=swr_alloc_set_opts(NULL,AV_CH_LAYOUT_MONO,AV_SAMPLE_FMT_S16,RATE,
                                      layout,frame->format,frame->sample_rate,0,NULL);
#endif
        if (!d->resample || swr_init(d->resample)<0) return -1;
    }
    if (d->channels!=ch || d->sample_rate!=frame->sample_rate || d->sample_fmt!=frame->format)
        return -1;
    int n=convert_audio(d,(const uint8_t **)frame->extended_data,frame->nb_samples);
    while (n==AUDIO_CHUNK && d->samples<MAX_SAMPLES) {
        const uint8_t *empty[8]={0};
        n=convert_audio(d,empty,0);
    }
    return n<0 ? -1 : 0;
}
/* Align the sample clock before trimming the seek prefix. */
static int silence_to(Decoder *d, int end) {
    static const uint8_t silence[2*(RATE/FPS)]={0};
    if (end>MAX_SAMPLES) end=MAX_SAMPLES;
    int pos=FFMAX(d->start*(RATE/FPS),d->samples);
    while (pos<end) {
        int count=FFMIN(end-pos,RATE/FPS);
        if (emit(silence,(size_t)count*2)) return -1;
        pos+=count;
    }
    d->samples=FFMAX(d->samples,end);
    return 0;
}
static int decode(Decoder *d) {
    AVPacket *packet=av_packet_alloc();
    AVFrame *frame=av_frame_alloc();
    if (!packet || !frame) return -1;
    if (d->audio && d->offset>0 && silence_to(d,d->offset)) return -1;
    if (!d->audio && d->offset<0) {
        d->picture_end=(-d->offset+RATE/FPS/2)/(RATE/FPS);
        d->picture=1; /* zeroed RGB24 is black until the video presentation start */
    }
    int frames=0, next=0;
    while (next<d->saved || d->read<MAX_PACKETS) {
        int rc=0;
        if (next<d->saved) {
            av_packet_move_ref(packet,d->prefix[next]);
            av_packet_free(&d->prefix[next++]);
        } else {
            rc=av_read_frame(d->fmt,packet);
            d->read++;
        }
        int eof=rc==AVERROR_EOF;
        if (rc<0 && !eof) return -1;
        if (eof || packet->stream_index==d->index) {
            if (avcodec_send_packet(d->dec,eof?NULL:packet)<0) return -1;
            for (;;) {
                rc=avcodec_receive_frame(d->dec,frame);
                if (rc==AVERROR(EAGAIN) || rc==AVERROR_EOF) break;
                if (rc<0 || ++frames>MAX_DECODED_FRAMES) return -1;
                if (d->audio ? sound(d,frame) : picture(d,frame)) return -1;
                av_frame_unref(frame);
                if (d->grid>=MAX_FRAMES || d->samples>=MAX_SAMPLES) return 0;
            }
        }
        av_packet_unref(packet);
        if (eof) {
            if (!frames) return -1;
            if (!d->audio) {
                int end=d->picture_end;
                if (d->offset>0 && d->end>0) {
                    int hold=(d->end+RATE/FPS-1)/(RATE/FPS);
                    end=FFMAX(end,FFMIN(hold,end+MAX_DELAY/(RATE/FPS)+1));
                }
                return display_until(d,end);
            }
            int n;
            do { n=convert_audio(d,NULL,0); } while (n>0 && d->samples<MAX_SAMPLES);
            if (n<0) return -1;
            if (d->offset && d->end>d->samples) {
                int end=(d->end+RATE/FPS-1)/(RATE/FPS)*(RATE/FPS);
                return silence_to(d,FFMIN(end,d->samples+MAX_DELAY+RATE/FPS));
            }
            return 0;
        }
    }
    return -1;
}

int main(int argc,char **argv) {
    if (argc!=7) return 2;
    int probe=!strcmp(argv[1],"probe");
    Decoder d={.audio=!strcmp(argv[1],"pcm"),.origin=AV_NOPTS_VALUE};
    int mp4=!strcmp(argv[2],"mp4");
    if ((!probe && !d.audio && strcmp(argv[1],"frames")) ||
        (!mp4 && strcmp(argv[2],"webm"))) return 2;
    Input in={.size=number(argv[3],MAX_BYTES)};
    d.start=number(argv[4],MAX_FRAMES);
    d.width=number(argv[5],1280);
    d.height=number(argv[6],720);
    if (in.size<12 || d.start<0 || d.width<0 || d.height<0 ||
        (!probe && !d.audio && (!d.width || !d.height))) return 2;
    if (isolate(probe)) _exit(3);
    av_log_set_level(AV_LOG_QUIET);
    av_max_alloc(32*1024*1024);
    if (read_input(&in,mp4)) _exit(4);
    if (prepare(&d,&in,mp4,probe)) _exit(5);
    if (!probe && decode(&d)) _exit(6);
    /* One job per process. Release all kernel descriptors and private memory
     * atomically without invoking codec or library shutdown callbacks. */
    _exit(0);
}
