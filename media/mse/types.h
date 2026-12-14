#ifndef LILT_MSE_TYPES_H
#define LILT_MSE_TYPES_H
#include <stddef.h>
#include <string.h>

/* Shared with the C script worker. ASCII only, no GLib, heap or locale.
 * The host rechecks the declaration; this is not container validation. */
#define LILT_MSE_MAX_BYTES (16u * 1024u * 1024u)
#define LILT_MSE_MAX_TYPE 255u
#define LILT_MSE_MAX_APPENDS 65536u

static inline char *lilt_mse_trim(char *p) {
    while (*p==' ' || *p=='\t') ++p;
    size_t n=strlen(p);
    while (n && (p[n-1]==' ' || p[n-1]=='\t')) p[--n]=0;
    return p;
}

static inline int lilt_mse_avc(const char *s) {
    if (strncmp(s,"avc1",4) && strncmp(s,"avc3",4)) return 0;
    if (!s[4]) return 1;
    if (s[4]!='.' || strlen(s+5)!=6) return 0;
    for (s+=5;*s;++s)
        if (!(*s>='0' && *s<='9') && !(*s>='a' && *s<='f')) return 0;
    return 1;
}
static inline int lilt_mse_vp(const char *s) {
    if (!strcmp(s,"vp8") || !strcmp(s,"vp8.0") ||
        !strcmp(s,"vp9") || !strcmp(s,"vp9.0") || !strcmp(s,"vp09")) return 1;
    if (strncmp(s,"vp09.",5)) return 0;
    int fields[8]={0}, n=0;
    for (s+=4;*s;) {
        if (n==8 || *s++!='.' || s[0]<'0' || s[0]>'9' || s[1]<'0' || s[1]>'9')
            return 0;
        fields[n++]=(s[0]-'0')*10+s[1]-'0';
        s+=2;
    }
    if ((n!=3 && n!=8) || fields[0]>3) return 0;
    switch (fields[1]) {
    case 10: case 11: case 20: case 21: case 30: case 31: case 40: case 41:
    case 50: case 51: case 52: case 60: case 61: case 62: break;
    default: return 0;
    }
    if (fields[0]<2 ? fields[2]!=8 : (fields[2]!=10 && fields[2]!=12)) return 0;
    return n==3 || (fields[3]<=3 && fields[7]<=1);
}

/* MIME parameters are separated only outside quoted strings. Preserve the
 * bounded codecs value while tolerating unrelated, well-formed metadata. */
static inline int lilt_mse_token(char c) {
    return (c>='0'&&c<='9') || (c>='a'&&c<='z') ||
        (c && strchr("!#$%&'*+-.^_|~",c)!=NULL);
}
static inline char *lilt_mse_codecs(char *p) {
    char *result=NULL;
    for (;;) {
        while (*p==' ' || *p=='\t') ++p;
        char *key=p;
        while (lilt_mse_token(*p)) ++p;
        if (p==key) return NULL;
        int wanted=p-key==6 && !memcmp(key,"codecs",6);
        while (*p==' ' || *p=='\t') ++p;
        if (*p!='=') return NULL;
        ++p;
        while (*p==' ' || *p=='\t') ++p;
        char *start=p,*out=p;
        if (*p=='"') {
            ++p;
            while (*p && *p!='"') {
                if (*p=='\\') {
                    ++p;
                    if (!*p) return NULL;
                }
                *out++=*p++;
            }
            if (*p!='"') return NULL;
            ++p;
        } else {
            while (lilt_mse_token(*p) || (wanted && *p==',')) ++p;
            if (p==start) return NULL;
            out=p;
        }
        while (*p==' ' || *p=='\t') ++p;
        if (*p && *p!=';') return NULL;
        int done=!*p;
        if (!done) ++p;
        if (wanted) {
            if (result || out==start) return NULL;
            *out=0;
            result=start;
        }
        if (done) return result;
    }
}

/* A positive family describes a video or muxed buffer, a negative family
 * an audio-only buffer. One means ISO BMFF, two means WebM. Framing alone
 * cannot distinguish tracks. The isolated demux worker verifies them. */
static inline int lilt_mse_track_info(const char *type, int *muxed, int *vorbis) {
    if (vorbis) *vorbis=0;
    if (muxed) *muxed=0;
    if (!type) return 0;
    char buf[LILT_MSE_MAX_TYPE+1];
    size_t i=0;
    for (;type[i];++i) {
        unsigned char c=(unsigned char)type[i];
        if (i>=LILT_MSE_MAX_TYPE || (c<32 && c!='\t') || c>126) return 0;
        buf[i]=(char)(c>='A' && c<='Z' ? c+32 : c);
    }
    buf[i]=0;
    char *params=strchr(buf,';');
    if (params) *params++=0;
    const char *mime=lilt_mse_trim(buf);
    int sound=!strcmp(mime,"audio/mp4") || !strcmp(mime,"audio/webm");
    int kind=!strcmp(mime,"video/mp4") || !strcmp(mime,"audio/mp4") ? 1 :
             !strcmp(mime,"video/webm") || !strcmp(mime,"audio/webm") ? 2 : 0;
    if (!kind || !params) return sound ? -kind : kind;
    char *values=lilt_mse_codecs(params);
    if (!values) return 0;
    int video=0, audio=0;
    while (values) {
        char *next=strchr(values,',');
        if (next) *next++=0;
        const char *s=lilt_mse_trim(values);
        if (kind==1 ? lilt_mse_avc(s) : lilt_mse_vp(s)) ++video;
        else if (kind==1 ? !strcmp(s,"mp4a.40.2") :
                 (!strcmp(s,"opus") || !strcmp(s,"vorbis"))) {
            if (vorbis && !strcmp(s,"vorbis")) *vorbis=1;
            ++audio;
        }
        else return 0;
        if (video>1 || audio>1) return 0;
        values=next;
    }
    /* A video container may carry a single encoded audio track. This is
     * still audio-only; never treat that declaration as a video stream. */
    if (!video && audio==1) return -kind;
    if (sound) return 0;
    if (muxed) *muxed=video && audio;
    return video==1 ? kind : 0;
}
static inline int lilt_mse_track_kind(const char *type,int *muxed) {
    return lilt_mse_track_info(type,muxed,NULL);
}
static inline int lilt_mse_type_kind(const char *type) {
    int family=lilt_mse_track_kind(type,NULL);
    return family>0 ? family : 0;
}
static inline const char *lilt_mse_container(int family) {
    switch (family) {
    case -1: case 1: return "video/mp4";
    case -2: case 2: return "video/webm";
    default: return NULL;
    }
}
static inline int lilt_mse_type_ok(const char *type) {
    return lilt_mse_type_kind(type)!=0;
}
#endif
