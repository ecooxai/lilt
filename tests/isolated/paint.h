/* Known synthetic input only. In particular, no URL or policy from a
 * network fetch may enter the paint target. The pin covers the complete
 * response record, not just the script text or the HTML body. */
#if !defined(LILT_ENTRY_FRAME) || defined(LILT_BUNDLE_FRAME) || defined(LILT_SCAN_FRAME) || defined(LILT_TEST_NETWORK)
#error isolated paint is not a network, script discovery or catalog target
#endif
enum { PAINT_WIDTH=800, PAINT_HEIGHT=600, PRE_DISPATCH=0, POST_COMMIT=1 };
static int pinned_input(const unsigned char *buf,guint32 len){
    if(len!=4203)return 0;
    g_autofree char *hash=g_compute_checksum_for_data(G_CHECKSUM_SHA256,buf,len);
    return !g_strcmp0(hash,"ff8c4e91b029a2ad598d01ac1ea27ef1fbf77486f4ac0eb38c47f1292556fa75");
}

static int pinned_frame(Document *d,unsigned phase){
    static const char *const expected[]={
        "0a459f46c88512f5c7fe445dae53790d5f1efcd6df2abd86a154db4a1d5a6770",
        "0527997f27d1f21cbe936dcad517e957a88c1be360a2ef1a39bebce922985d79"
    };
    if(phase>=G_N_ELEMENTS(expected))return 0;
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
                g_checksum_update(hash,rgb,sizeof rgb);
            }
            match=!strcmp(g_checksum_get_string(hash),expected[phase]);
        }
        if(hash)g_checksum_free(hash);
    }
    cairo_destroy(cr);cairo_surface_destroy(surface);
    return match;
}
