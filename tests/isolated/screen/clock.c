/* Private progressive A/V path. A trusted, finite, predeclared fMP4 is
 * delivered in two independently pinned cuts. No audio device is opened.
 * Present a real decoded frame and wait for a native paint receipt before
 * allowing the rest of the movie to be appended in this same process. */
#define _GNU_SOURCE
#include "media/incremental/progress.h"
#include "film.h"
#include <unistd.h>
#include <errno.h>
#if G_BYTE_ORDER != G_LITTLE_ENDIAN
#error little-endian RGB conversion required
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


static int seal(LiltProgress *v,Record boot,const uint8_t *prefix){
    Record m;
    if(!io(&m,sizeof m,0)||!match(m,boot,STREAM_FULL,2)||m.a!=STREAM_BYTES||
       m.b!=STREAM_PREFIX||m.c!=FILM_PARTS||m.d)return 0;
    g_autofree uint8_t *all=g_try_malloc(STREAM_BYTES);
    if(!all||!io(all,STREAM_BYTES,0)||memcmp(all,prefix,STREAM_PREFIX)||
       !clip_pin(STREAM,all,STREAM_BYTES))return 0;
    return lilt_progress_append(v,all+STREAM_PREFIX,STREAM_BYTES-STREAM_PREFIX,NULL)&&
           lilt_progress_finish(v,NULL);
}
static int present(LiltProgress *v,Record boot,const uint8_t *prefix){
    g_autofree uint8_t *rgb=g_try_malloc(FILM_RGB);
    if(!rgb)return 0;
    unsigned pictures=0,samples=0,pre=0,nonzero=0;
    gint64 last_audio=-1;
    gint64 start=g_get_monotonic_time();
    for(;;){
        LiltProgressEvent e;
        LiltProgressStatus state=lilt_progress_next(v,&e,800,NULL);
        if(state==LILT_PROGRESS_END)break;
        if(state==LILT_PROGRESS_PCM){
            if(!e.data||e.samples<1||e.samples>8192||e.size!=e.samples*2||
               e.pts_us<=last_audio||samples>48000-e.samples)return 0;
            last_audio=e.pts_us;samples+=e.samples;
            for(unsigned j=0;j<e.samples;j++)nonzero+=!!(e.data[j*2]|e.data[2*j+1]);
            continue;
        }
        if(state!=LILT_PROGRESS_FRAME||pictures>=FILM_FRAMES||e.width!=FILM_WIDTH||
           e.height!=FILM_HEIGHT||e.size!=FILM_WIDTH*FILM_HEIGHT*4||
           !e.data||e.pts_us!=((gint64)pictures*1000000+12)/24)return 0;
        unsigned i=pictures++;
        if(i%FILM_STEP)continue;
        for(unsigned k=0;k<FILM_WIDTH*FILM_HEIGHT;k++){
            rgb[k*3]=e.data[k*4+2];rgb[k*3+1]=e.data[k*4+1];rgb[k*3+2]=e.data[k*4];
        }
        unsigned seq=1+i/FILM_STEP;
        Record frame=rec(boot,MOVIE_SAMPLE,seq,i,(unsigned)e.pts_us,FILM_WIDTH,FILM_HEIGHT);
        gint64 wait=start+e.pts_us-g_get_monotonic_time();
        if(wait>0)g_usleep((gulong)wait);
        if(!io(&frame,sizeof frame,1)||!io(rgb,FILM_RGB,1))return 0;
        if(seq==2){
            pre=samples;
            if(!seal(v,boot,prefix))return 0;
        }
        Record ack;
        if(!io(&ack,sizeof ack,0)||!match(ack,boot,PAINTED,seq)||!geometry(ack))return 0;
    }
    if(pictures!=FILM_FRAMES||samples<23000||samples>26000||pre>samples||nonzero<12000)return 0;
    Record counts=rec(boot,STREAM_STATS,FILM_SAMPLES+1,samples,nonzero,FILM_STEP+1,pre);
    gint64 wait=start+1000000-g_get_monotonic_time();
    if(wait>0)g_usleep((gulong)wait);
    Record end=rec(boot,MOVIE_END,FILM_SAMPLES+1,pictures,1000000,FILM_WIDTH,FILM_HEIGHT);
    return io(&counts,sizeof counts,1)&&io(&end,sizeof end,1);
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1)return 2;
    alarm(5);
    Record boot;
    if(!io(&boot,sizeof boot,0)||!match(boot,boot,MOVIE_OPEN,1)||boot.a!=STREAM_PREFIX||
       boot.b!=FILM_WIDTH||boot.c!=FILM_HEIGHT||boot.d!=FILM_FRAMES)return 3;
    g_autofree guint8 *bytes=g_try_malloc(STREAM_PREFIX);
    if(!bytes||!io(bytes,STREAM_PREFIX,0)||!stream_prefix(bytes,STREAM_PREFIX))return 4;
    LiltProgress *v=lilt_progress_new("video/mp4",TRUE,NULL);
    if(!v)return 5;
    int ok=lilt_progress_append(v,bytes,STREAM_PREFIX,NULL)&&present(v,boot,bytes);
    lilt_progress_free(v);
    char extra;
    return ok&&!read(0,&extra,1)?0:6;
}
