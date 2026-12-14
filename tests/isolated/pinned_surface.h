/* Software raster control for the two predeclared, offline fixture builds.
 * The surface stays here. A comparison, never raw content, leaves the box. */
#if !defined(LILT_PINNED_SESSION) && !defined(LILT_PINNED_PAINT)
#error fixed reference fixtures only
#endif
enum { PAINT_WIDTH=800, PAINT_HEIGHT=600 };
static int checked_surface(Document *d,const char *expected,unsigned char *pixels){
    cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,PAINT_WIDTH,PAINT_HEIGHT);
    cairo_t *cr=cairo_create(surface);
    render(d,cr,PAINT_WIDTH,PAINT_HEIGHT);
    cairo_surface_flush(surface);
    int match=0;
    if(!d->truncated&&cairo_status(cr)==CAIRO_STATUS_SUCCESS&&
       cairo_surface_status(surface)==CAIRO_STATUS_SUCCESS){
        const unsigned char *data=cairo_image_surface_get_data(surface);
        int stride=cairo_image_surface_get_stride(surface);
        GChecksum *hash=g_checksum_new(G_CHECKSUM_SHA256);
        if(data&&stride>=4*PAINT_WIDTH&&hash){
            /* Cairo's 32-bit native RGB contains one unused byte per
             * pixel. Normalize ordered RGB like the independent PNG reader. */
            unsigned char rgb[PAINT_WIDTH*3];
            for(int y=0;y<PAINT_HEIGHT;y++){
                const uint32_t *row=(const uint32_t *)(data+y*stride);
                for(int x=0;x<PAINT_WIDTH;x++){
                    rgb[3*x]=(unsigned char)(row[x]>>16);
                    rgb[3*x+1]=(unsigned char)(row[x]>>8);
                    rgb[3*x+2]=(unsigned char)row[x];
                }
                if(pixels)memcpy(pixels+(size_t)y*sizeof rgb,rgb,sizeof rgb);
                g_checksum_update(hash,rgb,sizeof rgb);
            }
            match=!strcmp(g_checksum_get_string(hash),expected);
        }
        if(hash)g_checksum_free(hash);
    }
    cairo_destroy(cr);cairo_surface_destroy(surface);
    return match;
}
static int surface_matches(Document *d,const char *expected){
    return checked_surface(d,expected,NULL);
}
