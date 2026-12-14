#ifndef LILT_SCREEN_FILM_H
#define LILT_SCREEN_FILM_H
#include <glib.h>
#include <string.h>
#include "wire.h"
enum { STREAM=4, STREAM_HEAD=4, STREAM_BYTES=82368,
       STREAM_PREFIX=STREAM_BYTES*STREAM_HEAD/6, STREAM_FULL=17, STREAM_STATS=18,
       FILM=3, MOVIE_SLOT=2, MOVIE_OPEN=14, MOVIE_SAMPLE=15, MOVIE_END=16,
       FILM_WIDTH=480,FILM_HEIGHT=270,FILM_RGB=FILM_WIDTH*FILM_HEIGHT*3,
       FILM_FRAMES=24,FILM_STEP=6,FILM_SAMPLES=FILM_FRAMES/FILM_STEP,
       FILM_PARTS=6,FILM_BYTES=81659,FILM_LIMIT=16384 };
#define FILM_TYPE "video/mp4; codecs=\"avc1.42C01E\""
#define FILM_HASH "41cf22be519eb05f1f212143dac12e470da2e2b9f54004608c68f1c19eaa1faf"
#define FILM_TAG "\"lilt-" FILM_HASH "\""
#define STREAM_HASH "0f3d79c4f7ccc9d5dc7d99e53f3d22fd9d168fce0e903d789f26b8278dffb04d"
#define STREAM_TAG "\"lilt-" STREAM_HASH "\""
#define STREAM_TYPE "video/mp4; codecs=\"avc1.42C01E,mp4a.40.2\""
static inline int is_movie(unsigned role){return role==FILM||role==STREAM;}
static inline guint total_bytes(unsigned role){return role==FILM?FILM_BYTES:role==STREAM?STREAM_BYTES:0;}
static inline guint part_size(unsigned role,unsigned i){
    guint bytes=total_bytes(role);
    return i>=FILM_PARTS?0:(i+1)*bytes/FILM_PARTS-i*bytes/FILM_PARTS;
}
static inline int movie_is(const void *data,gsize n,const char *expected){
    g_autofree char *hash=g_compute_checksum_for_data(G_CHECKSUM_SHA256,data,n);
    return hash&&!strcmp(hash,expected);
}
static inline int complete_movie(const void *data,gsize n){
    return n==FILM_BYTES&&movie_is(data,n,FILM_HASH);
}
static inline int pinned_part(unsigned role,unsigned i,const void *data,gsize n){
    static const char *const stream_hashes[FILM_PARTS]={
        "f5e29639dd875e35a1118c6c97c18886b4f31c64f44bf8dc6a870e854ac4cd75",
        "d6940e58ff477a078c6eb2bbb7d8b05a9e9eca7e7014767628e29300f65be40b",
        "5e2c5ba7c755d54d39ef1ac0e5408a4c06f5bc1ca69e6cf3e2153e10c118e243",
        "fd6e4de78f7a12a9802ff9f3999c8fb34aa80f71bae9b0850eb27c4213e5559c",
        "030fff692338135343a84fcc8593837facd8eda28ad379ccb5b9b7aad9cfadc5",
        "c9a4adebcb4c63b59d067374ecb4561ba5927297500dd808d9284865d4dcc7e7"
    };
    static const char *const hashes[FILM_PARTS]={
        "be7f0f1c5ef9a7375c34707f828ce425400695b41180684498ecb9e0cb18735a",
        "8ad050aa29c31fdfc578eb11c338b186bed0d3df0a89079ce194191cf47f0a01",
        "2e05cff97dc9f8021e7608bca9c75eddbbc8ddb99af350d0a764eaef44e3d810",
        "1a43332f986415597370986ce5908eb594e90484e3438febff2e3c1902f7a6c2",
        "c70f43af3fb15558025e1ca76df22ff218f4dbdb77bc8515efc61beedd56233c",
        "b2be1fc64f0840f6fbad760b2f6d0e891d68bda99ebca8e9422d7888d257e25c"
    };
    return is_movie(role)&&i<FILM_PARTS&&n==part_size(role,i)&&
           movie_is(data,n,role==STREAM?stream_hashes[i]:hashes[i]);
}
static inline int stream_prefix(const void *data,gsize n){
    if(!data||n!=STREAM_PREFIX)return 0;
    for(unsigned i=0;i<STREAM_HEAD;i++)
        if(!pinned_part(STREAM,i,(const guint8 *)data+i*STREAM_BYTES/FILM_PARTS,
                        part_size(STREAM,i)))return 0;
    return 1;
}
static inline int clip_pin(unsigned role,const void *data,gsize n){
    if(role==FILM)return complete_movie(data,n);
    return role==STREAM&&((n==STREAM_BYTES&&movie_is(data,n,STREAM_HASH))||stream_prefix(data,n));
}
static inline int open_movie(Record m,Record boot){
    return match(m,boot,MOVIE_OPEN,1)&&m.a==FILM_BYTES&&m.b==FILM_WIDTH&&
           m.c==FILM_HEIGHT&&m.d==FILM_FRAMES;
}
#endif
