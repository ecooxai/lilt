/* Controlled source, no locations or data-dependent command-line options.
 * Frames come through Lilt's normal sealed snapshot and isolated decoder,
 * not the FFmpeg CLI. The mute-only clip has no audio track. */
#define _GNU_SOURCE
#include <gio/gio.h>
#include <unistd.h>
#include <errno.h>
#include "media/inline_video.h"
#include "wire.h"
#if !defined(LILT_MEDIA_ISOLATED) || G_BYTE_ORDER != G_LITTLE_ENDIAN
#error isolated little-endian test only
#endif
enum { FILE_LEN=130714, COUNT=15, STEP=6 };
static const char expected[]="a13714f015e6f73e474e5ee778d426a2a8cd4640d5c4adc8856ddacf2fe93139";
static int io(void *buf,size_t n,int out){
    unsigned char *p=buf;
    while(n){
        ssize_t r=out?write(1,p,n):read(0,p,n);
        if(r<0&&errno==EINTR)continue;
        if(r<=0)return 0;
        p+=r;n-=(size_t)r;
    }
    return 1;
}
static int sample(LiltVideo *video,Record boot){
    g_autofree guint8 *rgb=g_try_malloc(SN);
    if(!rgb)return 0;
    LiltFrame f;
    unsigned n=0;
    gint64 start=0;
    for(unsigned i=0;i<COUNT;i++){
        if(lilt_video_next(video,&f,NULL)!=1||f.width!=SW||f.height!=SH||f.stride!=4*SW||
           !f.pixels||f.pts_us!=(gint64)i*1000000/24)return 0;
        if(i%STEP)continue;
        for(unsigned p=0;p<SW*SH;p++){
            rgb[p*3]=f.pixels[p*4+2];
            rgb[p*3+1]=f.pixels[p*4+1];
            rgb[p*3+2]=f.pixels[p*4];
        }
        Record stamp=rec(boot,TIMING,n,i,(unsigned)f.pts_us,COUNT,24);
        Record frame=rec(boot,FRAME,n,SW,SH,SS,SN);
        gint64 wait=start+f.pts_us-g_get_monotonic_time();
        if(start&&wait>0)g_usleep((gulong)wait);
        if(!io(&stamp,sizeof stamp,1)||!io(&frame,sizeof frame,1)||!io(rgb,SN,1))return 0;
        Record ack;
        if(!io(&ack,sizeof ack,0)||!match(ack,boot,PAINTED,n)||!geometry(ack))return 0;
        if(!n){
            Record event;
            if(!io(&event,sizeof event,0)||!valid_input(event,boot,1,0)||event.a!=TAP)return 0;
            start=g_get_monotonic_time();
        }
        n++;
    }
    if(lilt_video_next(video,&f,NULL)!=0||n!=3)return 0;
    Record end=rec(boot,END,n,0,0,0,0);
    return io(&end,sizeof end,1);
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1)return 2;
    alarm(9);
    Record boot;
    if(!io(&boot,sizeof boot,0)||!match(boot,boot,INIT,0)||!geometry(boot))return 3;
    g_autofree guint8 *src=g_try_malloc(FILE_LEN);
    if(!src||!io(src,FILE_LEN,0))return 3;
    g_autofree char *sha=g_compute_checksum_for_data(G_CHECKSUM_SHA256,src,FILE_LEN);
    if(g_strcmp0(sha,expected))return 4;
    g_autoptr(GBytes) bytes=g_bytes_new_static(src,FILE_LEN);
    LiltVideo *v=lilt_video_open(bytes,"video/mp4",NULL);
    if(!v)return 5;
    int ok=sample(v,boot);
    lilt_video_free(v);
    char rest;
    return ok&&read(0,&rest,1)==0?0:6;
}
