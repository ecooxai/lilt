/* The broker starts this trusted adapter only after a native video tap and
 * an exact MSE output digest. Only Lilt's isolated FFmpeg worker decodes. */
#define _GNU_SOURCE
#include <gio/gio.h>
#include <unistd.h>
#include <errno.h>
#include "media/inline_video.h"
#include "film.h"
#if !defined(LILT_MEDIA_ISOLATED) || G_BYTE_ORDER != G_LITTLE_ENDIAN
#error isolated little-endian test only
#endif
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

static int clocked(LiltVideo *v,Record boot){
    LiltFrame f;
    g_autofree guint8 *rgb=g_try_malloc(FILM_RGB);
    if(!rgb)return 0;
    gint64 duration=lilt_video_duration_us(v);
    if(duration!=-1&&(duration<999999||duration>1000001))return 0;
    gint64 start=g_get_monotonic_time();
    for(unsigned i=0;i<FILM_FRAMES;i++){
        if(lilt_video_next(v,&f,NULL)!=1||!f.pixels||f.width!=FILM_WIDTH||
           f.height!=FILM_HEIGHT||f.stride!=4*FILM_WIDTH||f.pts_us!=(gint64)i*1000000/24)return 0;
        if(i%FILM_STEP)continue;
        for(unsigned p=0;p<FILM_WIDTH*FILM_HEIGHT;p++){
            rgb[p*3]=f.pixels[p*4+2];
            rgb[p*3+1]=f.pixels[p*4+1];
            rgb[p*3+2]=f.pixels[p*4];
        }
        unsigned seq=1+i/FILM_STEP;
        Record frame=rec(boot,MOVIE_SAMPLE,seq,i,(unsigned)f.pts_us,FILM_WIDTH,FILM_HEIGHT);
        gint64 wait=start+f.pts_us-g_get_monotonic_time();
        if(wait>0)g_usleep((gulong)wait);
        Record ack;
        if(!io(&frame,sizeof frame,1)||!io(rgb,FILM_RGB,1)||
           !io(&ack,sizeof ack,0)||!match(ack,boot,PAINTED,seq)||!geometry(ack))return 0;
    }
    if(lilt_video_next(v,&f,NULL)!=0)return 0;
    gint64 wait=start+1000000-g_get_monotonic_time();
    if(wait>0)g_usleep((gulong)wait);
    Record end=rec(boot,MOVIE_END,FILM_SAMPLES+1,FILM_FRAMES,1000000,FILM_WIDTH,FILM_HEIGHT);
    return io(&end,sizeof end,1);
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1)return 2;
    alarm(5);
    Record boot;
    if(!io(&boot,sizeof boot,0)||!open_movie(boot,boot))return 3;
    g_autofree guint8 *src=g_try_malloc(FILM_BYTES);
    if(!src||!io(src,FILM_BYTES,0)||!complete_movie(src,FILM_BYTES))return 4;
    g_autoptr(GBytes) bytes=g_bytes_new_static(src,FILM_BYTES);
    LiltVideo *v=lilt_video_open(bytes,"video/mp4",NULL);
    if(!v)return 5;
    int ok=clocked(v,boot);
    lilt_video_free(v);
    char rest;
    return ok&&read(0,&rest,1)==0?0:6;
}
