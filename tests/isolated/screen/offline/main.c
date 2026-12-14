/* Separate offline v5 supervisor. No HTTP, site-loading or page API.
 * Untrusted content never reaches GTK, only the exact validated RGB
 * payload of a completely reaped, disconnected guest. */
#define _GNU_SOURCE
#include "pipe.h"
static int pinned(const void *data,size_t n,const char *sha){
    g_autofree char *digest=g_compute_checksum_for_data(G_CHECKSUM_SHA256,data,n);
    return digest&&!strcmp(digest,sha);
}
#include "../lab/launch.h"

typedef struct {
    Link guest,viewer;
    Record token;
    unsigned count,refused;
    guint8 *frames[2];
} Presentation;

static int fresh(Record *id){
    Record k={0};
    CHECK(getrandom(&k.key,sizeof k.key,0)==sizeof k.key&&
          getrandom(&k.doc,sizeof k.doc,0)==sizeof k.doc&&
          getrandom(&k.generation,sizeof k.generation,0)==sizeof k.generation);
    CHECK(k.key&&k.doc&&k.generation&&k.key!=id->key&&k.doc!=id->doc&&k.generation!=id->generation);
    *id=rec(k,INIT,0,SW,SH,SS,SN);
    return 1;
}

static int one_document(Presentation *s){
    ObserverInput h;
    struct stat meta;
    CHECK(!fstat(0,&meta)&&S_ISFIFO(meta.st_mode));
    CHECK(transfer(0,&h,sizeof h,0)&&compatible(h));
    g_autofree guint8 *doc=g_try_malloc(h.bytes);
    CHECK(doc&&transfer(0,doc,h.bytes,0));
    struct pollfd end={0,POLLIN,0};
#ifdef LILT_BOUND_SURFACE
    Seal manifest;
    CHECK(transfer(0,&manifest,sizeof manifest,0)&&bound_transcript(h,doc,&manifest));
#endif
    guint8 extra,hash[32];
    CHECK(ready(&end,1,machine.until)&&read(0,&extra,1)==0&&envelope(h,doc)&&fingerprint(h,doc,hash));

    Link *g=&s->guest;
    CHECK(fresh(&s->token)&&begin(g,RENDERER));
    Record key=s->token;
    const guint32 hello[]={OBS_READY,OBS_VERSION,MAX_TRANSCRIPT,MAX_ASSETS};
    guint32 ack[G_N_ELEMENTS(hello)];
    CHECK(take(g,ack,sizeof ack)&&!memcmp(ack,hello,sizeof ack)&&confined(g,RENDERER));
    printf("GUEST %d %d %d\n",g->pid,g->bootstrap,g->inner);
    CHECK(header(g,key)&&offer(g,&h,sizeof h)&&offer(g,hash,sizeof hash)&&offer(g,doc,h.bytes));
#ifdef LILT_BOUND_SURFACE
    CHECK(timely(&manifest)&&offer(g,&manifest,sizeof manifest));
#endif
    close_end(&g->in);
    g_clear_pointer(&doc,g_free);
    Record info,phase;
#ifdef LILT_BOUND_SURFACE
    Record detail;
    CHECK(take(g,&detail,sizeof detail)&&assembly_report(detail,key));
#endif
    CHECK(take(g,&info,sizeof info));
    if(equal_msg(info,rec(key,REFUSED,0,0,0,0,0))){
        CHECK(finish(g,4));
#ifdef LILT_BOUND_SURFACE
        CHECK(detail.a);
        printf("STATUS %u %u %u %u\n",detail.a,detail.b,detail.c,detail.d);
#endif
        s->refused=1;return 1;
    }
#ifdef LILT_PARTIAL_SURFACE
    Record plan=info;
    CHECK(match(plan,key,SOURCES,0)&&source_counts(plan.a,plan.b,plan.c,plan.d));
    CHECK(take(g,&info,sizeof info)&&info.a==plan.b);
#ifdef LILT_BOUND_SURFACE
    CHECK(plan.a>=manifest.seen&&plan.b>=manifest.count&&plan.d>=manifest.denied&&
          !detail.a&&detail.b==plan.b);
#endif
#endif
    CHECK(match(info,key,COUNTS,0)&&take(g,&phase,sizeof phase)&&match(phase,key,PHASES,0));
    CHECK(aggregate_bounds(info.a,info.b,info.c,info.d,phase.a,phase.b,phase.c,phase.d));
    for(unsigned i=0;i<phase.a;i++){
        CHECK(expect(g,rec(key,FRAME,i,SW,SH,SS,SN)));
        s->frames[i]=g_try_malloc(SN);
        CHECK(s->frames[i]&&take(g,s->frames[i],SN));
    }
    CHECK(expect(g,rec(key,DONE,phase.a,0,0,0,0))&&finish(g,0));
    s->count=phase.a;
#ifdef LILT_BOUND_SURFACE
    CHECK(timely(&manifest));
    printf("STATUS %u %u %u %u\n",detail.a,detail.b,detail.c,detail.d);
#endif
#ifdef LILT_PARTIAL_SURFACE
    printf("SOURCES %u %u %u %u\n",plan.a,plan.b,plan.c,plan.d);
#endif
    printf("COMMITTED %u %u %u %u %u %u %u %u\n",info.a,info.b,info.c,info.d,phase.a,phase.b,phase.c,phase.d);
    return 1;
}
static int paint(Presentation *s){
    Link *v=&s->viewer;
    CHECK(s->count&&s->count<=2&&!s->guest.pid&&fresh(&s->token)&&begin(v,VIEWER));
    Record id=s->token,m;
    CHECK(header(v,id)&&take(v,&m,sizeof m)&&match(m,id,MAPPED,0)&&m.a&&
          m.b==SW&&m.c==SH&&m.d==MAX_FRAMES&&confined(v,VIEWER));
    printf("VIEWER %d %d %d\n",v->pid,v->bootstrap,v->inner);
    for(unsigned i=0;i<s->count;i++){
        CHECK(header(v,rec(id,FRAME,i,SW,SH,SS,SN))&&offer(v,s->frames[i],SN));
        CHECK(expect(v,rec(id,PAINTED,i,SW,SH,SS,SN)));
        printf("PAINT %u %u\n",m.a,i);
#if defined(LILT_SEALED_STILL) || defined(LILT_PARTIAL_SURFACE)
        /* Host-computed commitment to the painted RGB for a private
         * readback comparison, never a digest of the response envelope. */
        g_autofree char *rgb=g_compute_checksum_for_data(G_CHECKSUM_SHA256,s->frames[i],SN);
        CHECK(rgb!=NULL);
        printf("RGB %s\n",rgb);
#endif
        /* Only for observable presentation. Not a loading time or frame rate. */
        g_usleep(DISPLAY_DUE_US);
    }
    CHECK(header(v,rec(id,END,s->count,0,0,0,0))&&finish(v,0));
    return 1;
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1)return 2;
    setvbuf(stdout,NULL,_IONBF,0);
    Presentation s={0};
    clear_link(&s.guest);clear_link(&s.viewer);
    int ok=setup_lab()&&one_document(&s)&&(s.refused||paint(&s));
    discard(&s.viewer);discard(&s.guest);
    for(unsigned i=0;i<2;i++)g_free(s.frames[i]);
    int clean=shutdown_lab();
    if(!ok||!clean){
        printf("INCOMPLETE %u %d\n",machine.failure,clean);return 3;
    }
    if(s.refused){puts("REFUSED");return 4;}
    printf("REAPED %u\n",s.count);
    return 0;
}
