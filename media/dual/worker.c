#define _GNU_SOURCE
#include "../decoder/isolate.h"
#include <stdint.h>
#include <string.h>
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/avutil.h>

/* Two role-specific memory demuxers -> one muxer. No decoders, encoders,
 * shell, paths, URLs, arbitrary options, devices or ongoing process state. */
enum { LIMIT=4*1024*1024, MAX_OFFSET=5000000, MAX_PACKETS=32768 };
typedef struct { uint8_t *data; int size, pos, overflow; } Memory;
typedef struct {
    AVFormatContext *demux;
    AVStream *src, *dst;
    AVPacket *packet;
    int64_t first, last_dts, shift;
    unsigned count;
    int payload;
} Track;

static int number(const char *s,int cap) {
    int n=0;
    if (!*s) return -1;
    for (;*s;++s) {
        if (*s<'0' || *s>'9' || n>(cap-(*s-'0'))/10) return -1;
        n=n*10+*s-'0';
    }
    return n;
}
static int read_track(Memory *in,int mp4) {
    in->data=av_mallocz((size_t)in->size+AV_INPUT_BUFFER_PADDING_SIZE);
    if (!in->data) return -1;
    for (int i=0;i<in->size;) {
        ssize_t n=read(0,in->data+i,(size_t)(in->size-i));
        if (n<0 && errno==EINTR) continue;
        if (n<=0) return -1;
        i+=(int)n;
    }
    return mp4 ? memcmp(in->data+4,"ftyp",4) : memcmp(in->data,"\x1a\x45\xdf\xa3",4);
}
static int take(void *opaque,uint8_t *buf,int n) {
    Memory *m=opaque;
    if (n<=0 || m->pos>=m->size) return AVERROR_EOF;
    n=FFMIN(n,m->size-m->pos);
    memcpy(buf,m->data+m->pos,(size_t)n);
    m->pos+=n;
    return n;
}
static int put(void *opaque,uint8_t *buf,int n) {
    Memory *m=opaque;
    if (n<0 || n>LIMIT-m->pos) { m->overflow=1; return AVERROR(ENOSPC); }
    memcpy(m->data+m->pos,buf,(size_t)n);
    m->pos+=n;
    if (m->pos>m->size) m->size=m->pos;
    return n;
}
static int64_t seek_data(void *opaque,int64_t off,int whence) {
    Memory *m=opaque;
    if (whence==AVSEEK_SIZE) return m->size;
    whence&=~AVSEEK_FORCE;
    int base=whence==SEEK_CUR ? m->pos : whence==SEEK_END ? m->size : whence==SEEK_SET ? 0 : -1;
    if (base<0 || off < -base || off>m->size-base) return AVERROR(EINVAL);
    return m->pos=base+(int)off;
}
static int deny_open(AVFormatContext *s,AVIOContext **pb,const char *url,int flags,AVDictionary **opts) {
    (void)s;(void)pb;(void)url;(void)flags;(void)opts;
    return AVERROR(EPERM);
}
static int memory_io(AVFormatContext *fmt,Memory *m,int output) {
    uint8_t *buf=av_malloc(32768);
    if (!buf) return -1;
    fmt->pb=avio_alloc_context(buf,32768,output,m,output?NULL:take,output?put:NULL,seek_data);
    fmt->io_open=deny_open;
    fmt->protocol_whitelist=av_strdup("lilt-no-protocols");
    fmt->flags|=AVFMT_FLAG_CUSTOM_IO|AVFMT_FLAG_BITEXACT;
    return fmt->pb && fmt->protocol_whitelist ? 0 : -1;
}
static int valid_stream(const AVCodecParameters *par,int audio,int mp4) {
    if (par->extradata_size<0 || par->extradata_size>65536) return 0;
    enum AVCodecID id=par->codec_id;
    if (audio) {
        if (par->codec_type!=AVMEDIA_TYPE_AUDIO || par->sample_rate<8000 ||
            par->sample_rate>192000 || par->channels<1 || par->channels>8) return 0;
        return mp4 ? id==AV_CODEC_ID_AAC : id==AV_CODEC_ID_OPUS || id==AV_CODEC_ID_VORBIS;
    }
    if (par->codec_type!=AVMEDIA_TYPE_VIDEO || par->width<1 || par->height<1 ||
        par->width>2048 || par->height>2048 || par->width*par->height>1920*1080) return 0;
    return mp4 ? id==AV_CODEC_ID_H264 : id==AV_CODEC_ID_VP8 || id==AV_CODEC_ID_VP9;
}
static int open_track(Track *t,Memory *m,AVFormatContext *out,int mp4,int audio) {
    AVFormatContext *input=avformat_alloc_context();
    AVInputFormat *format=av_find_input_format(mp4?"mov":"matroska");
    if (!input || !format || memory_io(input,m,0)) return -1;
    input->max_streams=1;
    input->probesize=262144;
    AVDictionary *opts=NULL;
    if (mp4 && (av_dict_set(&opts,"enable_drefs","0",0)<0 ||
                av_dict_set(&opts,"use_absolute_path","0",0)<0)) return -1;
    if (avformat_open_input(&input,NULL,format,&opts)<0 || input->nb_streams!=1 ||
        input->duration>300LL*AV_TIME_BASE) return -1;
    av_dict_free(&opts);
    t->demux=input;
    t->src=input->streams[0];
    AVCodecParameters *par=t->src->codecpar;
    if ((t->src->disposition & AV_DISPOSITION_ATTACHED_PIC) ||
        !valid_stream(par,audio,mp4) || t->src->time_base.num<=0 || t->src->time_base.den<=0)
        return -1;
    t->dst=avformat_new_stream(out,NULL);
    t->packet=av_packet_alloc();
    if (!t->dst || !t->packet || avcodec_parameters_copy(t->dst->codecpar,par)<0) return -1;
    t->dst->codecpar->codec_tag=0;
    t->dst->time_base=t->src->time_base;
    t->dst->avg_frame_rate=t->src->avg_frame_rate;
    t->dst->sample_aspect_ratio=t->src->sample_aspect_ratio;
    return 0;
}

/* Preserve packet spacing and composition delays. Both tracks start from
 * their first presentation packet, not an arbitrary shared file epoch. */
static int advance(Track *t) {
    AVPacket *pkt=t->packet;
    av_packet_unref(pkt);
    int rc=av_read_frame(t->demux,pkt);
    if (rc==AVERROR_EOF) return t->count ? 0 : -1;
    if (rc<0 || pkt->stream_index!=0 || pkt->size<=0 || pkt->size>LIMIT-t->payload ||
        t->count>=MAX_PACKETS || (pkt->flags&AV_PKT_FLAG_CORRUPT) ||
        pkt->pts==AV_NOPTS_VALUE || pkt->duration<0 || pkt->duration>INT32_MAX) return -1;
    if (pkt->dts==AV_NOPTS_VALUE) pkt->dts=pkt->pts;
    const int64_t cap=INT64_C(1)<<52;
    if (pkt->pts < -cap || pkt->pts>cap || pkt->dts < -cap || pkt->dts>cap) return -1;
    if (!t->count) t->first=pkt->pts;
    pkt->pts-=t->first;
    pkt->dts-=t->first;
    AVRational src=t->src->time_base, dst=t->dst->time_base;
    int64_t pts=av_rescale_q(pkt->pts,src,AV_TIME_BASE_Q);
    int64_t dts=av_rescale_q(pkt->dts,src,AV_TIME_BASE_Q);
    if (pts<0 || pts>300LL*AV_TIME_BASE-t->shift ||
        dts < -5LL*AV_TIME_BASE || dts>pts ||
        av_rescale_q(pkt->duration,src,AV_TIME_BASE_Q)>300LL*AV_TIME_BASE) return -1;
    av_packet_rescale_ts(pkt,src,dst);
    int64_t delta=av_rescale_q(t->shift,AV_TIME_BASE_Q,dst);
    pkt->pts+=delta;
    pkt->dts+=delta;
    if (t->count && pkt->dts<t->last_dts) return -1;
    t->last_dts=pkt->dts;
    pkt->stream_index=t->dst->index;
    pkt->pos=-1;
    t->payload+=pkt->size;
    ++t->count;
    return 1;
}
static int mux(Memory *video,Memory *audio,Memory *result,int mp4,int shift) {
    AVFormatContext *out=NULL;
    if (avformat_alloc_output_context2(&out,NULL,mp4?"mp4":"webm",NULL)<0 || !out) return -1;
    result->data=av_mallocz(LIMIT);
    if (!result->data || memory_io(out,result,1)) return -1;
    out->avoid_negative_ts=0; /* FFmpeg 4.4: disabled, preserve explicit time offsets. */
    Track v={.shift=shift<0?-shift:0},a={.shift=shift>0?shift:0};
    if (open_track(&v,video,out,mp4,0) || open_track(&a,audio,out,mp4,1)) return -1;
    AVDictionary *opts=NULL;
    if (mp4) {
        if (av_dict_set(&opts,"movflags","frag_keyframe+delay_moov+default_base_moof",0)<0 ||
            av_dict_set(&opts,"use_editlist","1",0)<0) return -1;
    } else if (av_dict_set(&opts,"cluster_time_limit","500",0)<0) return -1;
    if (avformat_write_header(out,&opts)<0) return -1;
    av_dict_free(&opts);
    int has_v=advance(&v),has_a=advance(&a);
    while (has_v>0 || has_a>0) {
        if (has_v<0 || has_a<0) return -1;
        int use_v=has_v && (!has_a ||
            av_compare_ts(v.packet->dts,v.dst->time_base,a.packet->dts,a.dst->time_base)<=0);
        Track *t=use_v?&v:&a;
        if (av_write_frame(out,t->packet)<0 || result->overflow || out->pb->error) return -1;
        if (use_v) has_v=advance(&v);
        else has_a=advance(&a);
    }
    if (has_v<0 || has_a<0 || av_write_trailer(out)<0) return -1;
    avio_flush(out->pb);
    return result->overflow || out->pb->error || result->size<12 ? -1 : 0;
}
int main(int argc,char **argv) {
    if (argc!=5) return 2;
    int mp4=!strcmp(argv[1],"mp4");
    Memory video={.size=number(argv[2],LIMIT)},audio={.size=number(argv[3],LIMIT)},result={0};
    int encoded=number(argv[4],2*MAX_OFFSET);
    if ((!mp4 && strcmp(argv[1],"webm")) || video.size<12 || audio.size<12 ||
        video.size+audio.size>LIMIT || encoded<0) return 2;
    if (isolate(1)) _exit(3);
    av_log_set_level(AV_LOG_QUIET);
    av_max_alloc(16*1024*1024);
    if (read_track(&video,mp4) || read_track(&audio,mp4)) _exit(4);
    if (mux(&video,&audio,&result,mp4,encoded-MAX_OFFSET)) _exit(result.overflow?8:5);
    for (int i=0;i<result.size;) {
        ssize_t n=write(1,result.data+i,(size_t)(result.size-i));
        if (n<0 && errno==EINTR) continue;
        if (n<=0) _exit(6);
        i+=(int)n;
    }
    _exit(0);
}
