/* A single compressed raster in, a checked RGBA rectangle out. This worker
 * has no GTK, network, filesystem, plugin loading, or application settings. */
#define _GNU_SOURCE
#include "raster_wire.h"
#include "worker_runtime.h"
#include <stdlib.h>
#include <stdio.h>
#include <setjmp.h>
#include <png.h>
#include <jpeglib.h>

static uint8_t *unpack_png(const RasterRequest *q,const uint8_t *in,RasterReply *out){
    png_image p={.version=PNG_IMAGE_VERSION};
    uint8_t *data=NULL;
    if(png_image_begin_read_from_memory(&p,in,q->length)&&raster_size(p.width,p.height,q->pixels)){
        p.format=PNG_FORMAT_RGBA;
        out->width=p.width;out->height=p.height;out->bytes=4*p.width*p.height;
        data=malloc(out->bytes);
        if(data&&!png_image_finish_read(&p,NULL,data,0,NULL)){
            free(data);data=NULL;
        }
    }
    png_image_free(&p);
    return data;
}

typedef struct {
    struct jpeg_decompress_struct decoder;
    struct jpeg_error_mgr errors;
    jmp_buf failed;
    uint8_t *row,*data;
} Photo;
static void on_jpeg_error(j_common_ptr info){
    Photo *photo=(Photo *)info;
    longjmp(photo->failed,1);
}
static void ignore_message(j_common_ptr info){(void)info;}
static int jpeg_rows(Photo *p,const RasterRequest *q,const uint8_t *in,RasterReply *out){
    struct jpeg_decompress_struct *d=&p->decoder;
    d->err=jpeg_std_error(&p->errors);
    p->errors.error_exit=on_jpeg_error;p->errors.output_message=ignore_message;
    if(setjmp(p->failed))return 0;
    jpeg_create_decompress(d);
    jpeg_mem_src(d,in,q->length);
    if(jpeg_read_header(d,TRUE)!=JPEG_HEADER_OK||!raster_size(d->image_width,d->image_height,q->pixels))return 0;
    int cmyk=d->jpeg_color_space==JCS_CMYK||d->jpeg_color_space==JCS_YCCK;
    d->out_color_space=cmyk?JCS_CMYK:JCS_RGB;
    if(!jpeg_start_decompress(d)||d->output_components!=(cmyk?4:3)||
       !raster_size(d->output_width,d->output_height,q->pixels))return 0;
    out->width=d->output_width;out->height=d->output_height;
    out->bytes=out->width*out->height*4;
    p->data=malloc(out->bytes);p->row=malloc(out->width*4);
    if(!p->row||!p->data)return 0;
    while(d->output_scanline<d->output_height){
        uint8_t *to=p->data+4*d->output_scanline*d->output_width;
        if(jpeg_read_scanlines(d,&p->row,1)!=1)return 0;
        for(uint32_t x=0;x<out->width;x++,to+=4){
            if(cmyk){
                const uint8_t *c=p->row+4*x;
                for(unsigned i=0;i<3;i++){
                    unsigned k=d->saw_Adobe_marker?c[i]*c[3]:(255-c[i])*(255-c[3]);
                    to[i]=(uint8_t)((k+127)/255);
                }
            }else memcpy(to,p->row+3*x,3);
            to[3]=255;
        }
    }
    return jpeg_finish_decompress(d)&&!p->errors.num_warnings;
}
static uint8_t *unpack_jpeg(const RasterRequest *q,const uint8_t *in,RasterReply *out){
    /* Keep ownership outside the function with setjmp. */
    Photo *p=calloc(1,sizeof *p);if(!p)return NULL;
    int ok=jpeg_rows(p,q,in,out);
    jpeg_destroy_decompress(&p->decoder);free(p->row);
    uint8_t *data=p->data;free(p);
    if(!ok){free(data);return NULL;}
    return data;
}
int main(int argc,char **argv){
    (void)argv;if(argc!=1)return 2;
    const struct rlimit cpu={1,1},memory={96u*1024*1024,96u*1024*1024},no_core={0,0};
    if(setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&memory)||setrlimit(RLIMIT_CORE,&no_core))return 9;
    alarm(2);
    if(protect())return 9;
    RasterHello hello={RASTER_ABI,RASTER_INPUT,RASTER_SIDE,RASTER_PIXELS};
    if(transfer(&hello,sizeof hello,1))return 9;
    RasterRequest q;
    if(transfer(&q,sizeof q,0)||q.abi!=RASTER_ABI||!q.length||q.length>RASTER_INPUT||
       !q.pixels||q.pixels>RASTER_PIXELS||(q.format!=RASTER_JPEG&&q.format!=RASTER_PNG))return 2;
    uint8_t *input=malloc(q.length);
    if(!input)return 3;
    if(transfer(input,q.length,0)||raster_format(input,q.length)!=q.format){free(input);return 2;}
    RasterReply out={.abi=RASTER_ABI,.format=q.format};
    uint8_t *pixels=q.format==RASTER_PNG?unpack_png(&q,input,&out):unpack_jpeg(&q,input,&out);
    free(input);
    int rc=!pixels||!raster_reply_ok(&out,&q)||transfer(&out,sizeof out,1)||transfer(pixels,out.bytes,1);
    free(pixels);return rc?4:0;
}
