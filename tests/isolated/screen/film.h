#ifndef LILT_SCREEN_FILM_H
#define LILT_SCREEN_FILM_H
#include <glib.h>
#include <string.h>
#include "wire.h"
enum { FILM=3, MOVIE_SLOT=2, MOVIE_OPEN=14, MOVIE_SAMPLE=15, MOVIE_END=16,
       FILM_WIDTH=480,FILM_HEIGHT=270,FILM_RGB=FILM_WIDTH*FILM_HEIGHT*3,
       FILM_FRAMES=24,FILM_STEP=6,FILM_SAMPLES=FILM_FRAMES/FILM_STEP,
       FILM_PARTS=6,FILM_BYTES=81659,FILM_LIMIT=16384 };
#define FILM_TYPE "video/mp4; codecs=\"avc1.42C01E\""
#define FILM_HASH "41cf22be519eb05f1f212143dac12e470da2e2b9f54004608c68f1c19eaa1faf"
#define FILM_TAG "\"lilt-" FILM_HASH "\""
static inline guint part_size(unsigned i){
    return i>=FILM_PARTS?0:(i+1)*FILM_BYTES/FILM_PARTS-i*FILM_BYTES/FILM_PARTS;
}
static inline int movie_is(const void *data,gsize n,const char *expected){
    g_autofree char *hash=g_compute_checksum_for_data(G_CHECKSUM_SHA256,data,n);
    return hash&&!strcmp(hash,expected);
}
static inline int complete_movie(const void *data,gsize n){
    return n==FILM_BYTES&&movie_is(data,n,FILM_HASH);
}
static inline int pinned_part(unsigned i,const void *data,gsize n){
    static const char *const hashes[FILM_PARTS]={
        "be7f0f1c5ef9a7375c34707f828ce425400695b41180684498ecb9e0cb18735a",
        "8ad050aa29c31fdfc578eb11c338b186bed0d3df0a89079ce194191cf47f0a01",
        "2e05cff97dc9f8021e7608bca9c75eddbbc8ddb99af350d0a764eaef44e3d810",
        "1a43332f986415597370986ce5908eb594e90484e3438febff2e3c1902f7a6c2",
        "c70f43af3fb15558025e1ca76df22ff218f4dbdb77bc8515efc61beedd56233c",
        "b2be1fc64f0840f6fbad760b2f6d0e891d68bda99ebca8e9422d7888d257e25c"
    };
    return i<FILM_PARTS&&n==part_size(i)&&movie_is(data,n,hashes[i]);
}
static inline int open_movie(Record m,Record boot){
    return match(m,boot,MOVIE_OPEN,1)&&m.a==FILM_BYTES&&m.b==FILM_WIDTH&&
           m.c==FILM_HEIGHT&&m.d==FILM_FRAMES;
}
#endif
