#ifndef LILT_RASTER_WIRE_H
#define LILT_RASTER_WIRE_H
#include <stdint.h>
#include <string.h>

enum { RASTER_ABI=0x4c525301, RASTER_PNG=1, RASTER_JPEG=2,
       RASTER_INPUT=4*1024*1024, RASTER_SIDE=4096, RASTER_PIXELS=4000000 };
typedef struct {uint32_t abi,limit,side,pixels;} RasterHello;
typedef struct {uint32_t abi,format,length,pixels;} RasterRequest;
typedef struct {uint32_t abi,format,width,height,bytes;} RasterReply;
static inline uint32_t raster_format(const uint8_t *buf,size_t n){
    if(n>=8&&!memcmp(buf,"\x89PNG\r\n\x1a\n",8))return RASTER_PNG;
    if(n>=3&&buf[0]==255&&buf[1]==216&&buf[2]==255)return RASTER_JPEG;
    return 0;
}
static inline int raster_size(uint32_t w,uint32_t h,uint32_t limit){
    return w&&h&&w<=RASTER_SIDE&&h<=RASTER_SIDE&&limit<=RASTER_PIXELS&&w*h<=limit;
}
static inline int raster_reply_ok(const RasterReply *r,const RasterRequest *q){
    return r->abi==RASTER_ABI&&r->format==q->format&&raster_size(r->width,r->height,q->pixels)
        &&r->bytes==4*r->width*r->height;
}
#endif
