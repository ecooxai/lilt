#define _GNU_SOURCE
#include "../decoder/isolate.h"
#include "wire.h"
#include <string.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/channel_layout.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>

/* Incremental, non-seekable input. The child reports its byte watermark
 * immediately before each potentially blocking read. No explicit buffering
 * of the whole clip and no reopening a decoder between appends. */
typedef struct {
    AVFormatContext *fmt;
    AVCodecContext *decoder[2];
    AVStream *stream[2];
    struct SwsContext *scale;
    struct SwrContext *resample;
    uint8_t *pixels;
    int width,height,channels,rate,sample_fmt;
    int64_t last_video,first_audio;
    unsigned used,frames,samples,audio_frames;
    int eof;
} Pipeline;

static int put(const void *data,size_t n) {
    const uint8_t *p=data;
    while (n) {
        ssize_t wrote=write(1,p,n);
        if (wrote<0 && errno==EINTR) continue;
        if (wrote<=0) return -1;
        n-=(size_t)wrote;
        p+=wrote;
    }
    return 0;
}

static int record(LPHeader h,const void *data) {
    return put(&h,sizeof h) || (h.size && put(data,h.size)) ? -1 : 0;
}

static int pull(void *opaque,uint8_t *buf,int count) {
    Pipeline *p=opaque;
    if (p->eof) return AVERROR_EOF;
    if (count<=0 || record((LPHeader){.kind=LP_REQUEST,.a=p->used},NULL))
        return AVERROR(EIO);
    ssize_t n;
    do { n=read(0,buf,(size_t)FFMIN(count,16384)); } while (n<0 && errno==EINTR);
    if (n<0 || n>LP_INPUT-p->used) return AVERROR(EIO);
    if (!n) { p->eof=1; return AVERROR_EOF; }
    p->used+=(unsigned)n;
    return (int)n;
}

static int deny(AVFormatContext *ctx,AVIOContext **io,const char *url,int flags,
                AVDictionary **opts) {
    (void)ctx; (void)io; (void)url; (void)flags; (void)opts;
    return AVERROR(EPERM);
}

static int open_pipeline(Pipeline *p,int mp4,int sound,int single_track) {
    AVFormatContext *fmt=avformat_alloc_context();
    AVInputFormat *type=av_find_input_format(mp4?"mov":"matroska");
    uint8_t *buffer=av_malloc(4096);
    if (!fmt || !type || !buffer) return -1;
    fmt->pb=avio_alloc_context(buffer,4096,0,p,pull,NULL,NULL);
    if (!fmt->pb) return -1;
    fmt->pb->seekable=0;
    fmt->max_streams=2;
    fmt->max_index_size=256*1024;
    fmt->probesize=262144;
    fmt->io_open=deny;
    fmt->protocol_whitelist=av_strdup("lilt-no-protocols");
    fmt->flags|=AVFMT_FLAG_CUSTOM_IO;
    AVDictionary *opts=NULL;
    if (mp4 && (av_dict_set(&opts,"enable_drefs","0",0)<0 ||
                av_dict_set(&opts,"use_absolute_path","0",0)<0)) return -1;
    if (!fmt->protocol_whitelist || avformat_open_input(&fmt,NULL,type,&opts)<0 ||
        fmt->nb_streams>2 || fmt->duration>LP_SECONDS*AV_TIME_BASE) return -1;
    av_dict_free(&opts);
    p->fmt=fmt;
    for (unsigned i=0;i<fmt->nb_streams;i++) {
        AVStream *s=fmt->streams[i];
        AVCodecParameters *par=s->codecpar;
        int audio=par->codec_type==AVMEDIA_TYPE_AUDIO;
        if (single_track && (fmt->nb_streams!=1 || audio!=sound)) return -1;
        if ((!audio && par->codec_type!=AVMEDIA_TYPE_VIDEO) || p->stream[audio] ||
            (s->disposition&AV_DISPOSITION_ATTACHED_PIC) ||
            s->time_base.num<=0 || s->time_base.den<=0 ||
            par->extradata_size<0 || par->extradata_size>65536) return -1;
        p->stream[audio]=s;
        enum AVCodecID id=par->codec_id;
        if (audio) {
            if (mp4 ? id!=AV_CODEC_ID_AAC : id!=AV_CODEC_ID_OPUS && id!=AV_CODEC_ID_VORBIS)
                return -1;
            if (!sound) continue;
        } else {
            if (mp4 ? id!=AV_CODEC_ID_H264 : id!=AV_CODEC_ID_VP9 && id!=AV_CODEC_ID_VP8)
                return -1;
            if (par->width<=0 || par->width>LP_WIDTH ||
                par->height<=0 || par->height>LP_HEIGHT) return -1;
            p->width=par->width; p->height=par->height;
            p->pixels=av_mallocz((size_t)p->width*p->height*LP_BPP+64);
            if (!p->pixels) return -1;
        }
        const AVCodec *codec=avcodec_find_decoder(id);
        if (!codec) return -1;
        AVCodecContext *c=avcodec_alloc_context3(codec);
        if (!c || avcodec_parameters_to_context(c,par)<0) return -1;
        c->thread_count=1;
        c->thread_type=0;
        c->max_pixels=LP_WIDTH*LP_HEIGHT;
        c->pkt_timebase=s->time_base;
        if (avcodec_open2(c,codec,NULL)<0) return -1;
        p->decoder[audio]=c;
    }
    return p->decoder[single_track && sound]?0:-1;
}

static int64_t stamp(Pipeline *p,AVFrame *frame,int audio) {
    int64_t pts=frame->best_effort_timestamp;
    if (pts==AV_NOPTS_VALUE) return -1;
    int64_t us=av_rescale_q(pts,p->stream[audio]->time_base,AV_TIME_BASE_Q);
    /* WebM timestamps are rounded to ms even for sub-ms codec delay. */
    if (audio && us>=-1000 && us<0) return 0;
    return us<0 || us>LP_SECONDS*AV_TIME_BASE ? -1 : us;
}

static int picture(Pipeline *p,AVFrame *frame) {
    int64_t us=stamp(p,frame,0);
    if (us<0 || us<=p->last_video || ++p->frames>LP_MAX_FRAMES ||
        frame->width!=p->width || frame->height!=p->height) return -1;
    p->last_video=us;
    int w=p->width,h=p->height;
    p->scale=sws_getCachedContext(p->scale,w,h,frame->format,w,h,AV_PIX_FMT_BGRA,
                                  SWS_BILINEAR,NULL,NULL,NULL);
    if (!p->scale) return -1;
    int stride[4]={w*LP_BPP,0,0,0};
    uint8_t *dst[4]={p->pixels,NULL,NULL,NULL};
    if (sws_scale(p->scale,(const uint8_t *const *)frame->data,frame->linesize,
                  0,h,dst,stride)!=h) return -1;
    return record((LPHeader){LP_FRAME,w*h*LP_BPP,w,h,us},p->pixels);
}

static int pcm(Pipeline *p,const uint8_t **src,int n) {
    uint8_t data[LP_SAMPLES*2];
    uint8_t *dst[1]={data};
    int got=swr_convert(p->resample,dst,LP_SAMPLES,src,n);
    if (got<=0) return got;
    if ((unsigned)got>LP_HZ*LP_SECONDS-p->samples) return -1;
    int64_t us=p->first_audio+av_rescale_q(p->samples,(AVRational){1,LP_HZ},AV_TIME_BASE_Q);
    if (us>LP_SECONDS*AV_TIME_BASE ||
        record((LPHeader){LP_PCM,got*2,got,LP_HZ,us},data)) return -1;
    p->samples+=(unsigned)got;
    return got;
}

static int sound(Pipeline *p,AVFrame *f) {
    if (++p->audio_frames>LP_MAX_PACKETS || f->channels<1 || f->channels>8 ||
        f->sample_rate<8000 || f->sample_rate>192000 ||
        f->nb_samples<=0 || f->nb_samples>8192) return -1;
    if (!p->resample) {
        /* AAC encoders may lead a presentation with one decoded priming
         * block. Only an initial whole block ending exactly at t=0 can
         * be omitted: retain positive track offsets, and never clamp an
         * arbitrary negative timestamp or shift later presentation time. */
        if (p->audio_frames==1 && p->decoder[1]->codec_id==AV_CODEC_ID_AAC &&
            f->best_effort_timestamp!=AV_NOPTS_VALUE && f->best_effort_timestamp<0 &&
            av_compare_ts(f->best_effort_timestamp,p->stream[1]->time_base,
                          -f->nb_samples,(AVRational){1,f->sample_rate})==0)
            return 0;
        p->first_audio=stamp(p,f,1);
        if (p->first_audio<0) return -1;
        p->rate=f->sample_rate; p->channels=f->channels; p->sample_fmt=f->format;
        int64_t layout=f->channel_layout?(int64_t)f->channel_layout:
                                       av_get_default_channel_layout(f->channels);
        p->resample=swr_alloc_set_opts(NULL,AV_CH_LAYOUT_MONO,AV_SAMPLE_FMT_S16,LP_HZ,
                                       layout,f->format,p->rate,0,NULL);
        if (!p->resample || swr_init(p->resample)<0) return -1;
    }
    if (f->channels!=p->channels || f->sample_rate!=p->rate || f->format!=p->sample_fmt)
        return -1;
    int got=pcm(p,(const uint8_t **)f->extended_data,f->nb_samples);
    while (got==LP_SAMPLES) {
        const uint8_t *empty[8]={0};
        got=pcm(p,empty,0);
    }
    return got<0?-1:0;
}

static int decode(Pipeline *p,int audio,AVPacket *packet,AVFrame *f) {
    AVCodecContext *c=p->decoder[audio];
    if (!c) return 0;
    if (avcodec_send_packet(c,packet)<0) return -1;
    for (;;) {
        int rc=avcodec_receive_frame(c,f);
        if (rc==AVERROR(EAGAIN) || rc==AVERROR_EOF) return 0;
        if (rc<0 || (audio?sound(p,f):picture(p,f))) return -1;
        av_frame_unref(f);
    }
}

static int run(Pipeline *p) {
    AVPacket *packet=av_packet_alloc();
    AVFrame *frame=av_frame_alloc();
    if (!packet || !frame) return -1;
    for (int i=0;i<LP_MAX_PACKETS;i++) {
        int rc=av_read_frame(p->fmt,packet);
        if (rc==AVERROR_EOF) {
            if (!p->eof || decode(p,0,NULL,frame) || decode(p,1,NULL,frame) ||
                (p->decoder[0] && !p->frames))
                return -1;
            if (p->resample) {
                int n;
                do { n=pcm(p,NULL,0); } while (n>0);
                if (n<0) return -1;
            }
            if (!p->decoder[0] && !p->samples) return -1;
            return record((LPHeader){LP_END,0,p->frames,p->samples,0},NULL);
        }
        if (rc<0 || packet->size<=0 || packet->size>1048576 ||
            (packet->flags&AV_PKT_FLAG_CORRUPT)) return -1;
        int audio=!p->stream[0] || packet->stream_index!=p->stream[0]->index;
        if (audio && (!p->stream[1] || packet->stream_index!=p->stream[1]->index))
            return -1;
        if (decode(p,audio,packet,frame)) return -1;
        av_packet_unref(packet);
    }
    return -1;
}

int main(int argc,char **argv) {
    if (argc!=3) return 2;
    int mp4=!strcmp(argv[1],"mp4"), audio=!strcmp(argv[2],"pcm");
    int single_audio=!strcmp(argv[2],"audio-only"), single_video=!strcmp(argv[2],"video-only");
    if ((!mp4 && strcmp(argv[1],"webm")) ||
        (!audio && !single_audio && !single_video && strcmp(argv[2],"muted"))) return 2;
    if (isolate(0)) _exit(3);
    av_log_set_level(AV_LOG_QUIET);
    av_max_alloc(16*1024*1024);
    Pipeline pipeline={.last_video=-1};
    if (open_pipeline(&pipeline,mp4,audio||single_audio,single_audio||single_video)) _exit(4);
    _exit(run(&pipeline)?5:0);
}
