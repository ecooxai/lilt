#define _POSIX_C_SOURCE 200809L
#include "host.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <errno.h>
#include <time.h>

static long long ms(void) {
    struct timespec t;
    assert(clock_gettime(CLOCK_MONOTONIC,&t)==0);
    return (long long)t.tv_sec*1000+t.tv_nsec/1000000;
}
static const LgVertex tri[] = {
    {-.75f,-.75f,{0,1,0,1}}, {.75f,-.75f,{0,1,0,1}}, {0,.75f,{0,1,0,1}}
};
static const float clear[] = {0,0,.25f,.5f};

static void bad_inputs(const char *dir) {
    unsigned char out[16] = {0};
    const unsigned char zero[16] = {0};
    LgCaps caps;
    assert(lg_host_query(dir,LG_HARDWARE,0,&caps)==LG_INVALID);
    assert(lg_host_query(dir,0,3,&caps)==LG_INVALID);
    assert(lg_host_query(".",LG_HARDWARE,1,&caps)==LG_INVALID);
    assert(lg_host_query("/missing",LG_HARDWARE,1,&caps)==LG_UNAVAILABLE);
#define INVALID(F,W,H,C,V,N,Z) \
    assert(lg_host_submit(dir,LG_HARDWARE,1,F,W,H,C,V,N,out,Z)==LG_INVALID)
    INVALID(0,2,2,clear,NULL,0,16);
    INVALID(1,2,2,clear,tri,2,16);
    INVALID(1,2,2,clear,NULL,3,16);
    INVALID(1,2,2,clear,tri,SIZE_MAX,16);
    INVALID(1,2,2,clear,tri,3,15);
    INVALID(1,0,2,clear,tri,3,16);
    INVALID(1,1025,1,clear,tri,3,16);
    INVALID(1,UINT32_MAX,UINT32_MAX,clear,NULL,0,16);
    float badclear[] = {0,0,.25f,.1f};
    INVALID(1,2,2,badclear,NULL,0,16);
    badclear[3] = INFINITY;
    INVALID(1,2,2,badclear,NULL,0,16);
    LgVertex bad[3];
    memcpy(bad,tri,sizeof tri);
    bad[1].x = NAN;
    INVALID(1,2,2,clear,bad,3,16);
    bad[1].x = 1;
    bad[1].rgba[3] = .5f;
    INVALID(1,2,2,clear,bad,3,16);
#undef INVALID
    assert(!memcmp(out,zero,sizeof out));
}

static int check(const char *dir, LgMode mode) {
    LgCaps caps;
    long long start = ms();
    LgStatus q = lg_host_query(dir,mode,101,&caps);
    long long after_query = ms();
    fprintf(stderr,"mode=%d query_status=%d time=%lldms\n",mode,q,after_query-start);
    if (q == LG_UNAVAILABLE) return 0;
    if (q!=LG_OK || caps.mode!=mode || caps.max_texture_2d<1024) exit(1);
    uint8_t *pixels = malloc(LG_WIRE_MAX_RGBA);
    assert(pixels);
    const uint8_t bg[4] = {0,0,64,128}, fg[4] = {0,255,0,255};
    assert(lg_host_submit(dir,mode,101,1,127,73,clear,NULL,0,pixels,LG_WIRE_MAX_RGBA)==LG_OK);
    for (unsigned i = 0; i < 127*73; ++i) assert(!memcmp(pixels+4*i,bg,4));
    long long after_clear = ms();
    /* Maximum payload and maximum output. Keep the other triangles degenerate,
     * so this is a boundary test rather than pathological overdraw. */
    LgVertex *list = calloc(LG_MAX_VERTICES,sizeof *list);
    assert(list);
    memcpy(list,tri,sizeof tri);
    assert(lg_host_submit(dir,mode,101,2,1024,1024,clear,list,LG_MAX_VERTICES,
                          pixels,LG_WIRE_MAX_RGBA)==LG_OK);
    long long after_draw = ms();
    size_t green = 0;
    for (int y=0; y<1024; ++y) {
        for (int x=0; x<1024; ++x) {
            int dx = abs(2*x+1-1024), dy = 1024-2*y-1;
            int inside = dy > -768 && 2*dx+dy < 768;
            assert(!memcmp(pixels+4*(y*1024+x),inside ? fg : bg,4));
            green += inside;
        }
    }
    fprintf(stderr,"mode=%d clear=%lldms max-submit=%lldms pixels=%u green=%zu\n",
            mode,after_clear-after_query,after_draw-after_clear,127*73+1024*1024,green);
    free(list);
    free(pixels);
    errno = 0;
    assert(waitpid(-1,NULL,WNOHANG)==-1 && errno==ECHILD);
    return 1;
}

int main(int argc, char **argv) {
    assert(argc==2 || argc==3);
    bad_inputs(argv[1]);
    int hardware = check(argv[1],LG_HARDWARE);
    int software = check(argv[1],LG_SOFTWARE);
    if (argc==3 && (strcmp(argv[2],"--require-both") || !hardware || !software)) return 1;
    printf("broker invalid=16 hardware=%d software=%d\n",hardware,software);
    return hardware || software ? 0 : 77;
}
