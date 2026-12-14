#ifndef LILT_TRIAL_HD_H
#define LILT_TRIAL_HD_H
/* Only called from the synthetic TLS/Xvfb harness. Sample the actual mapped
 * top-level GDK window as well as the CPU draw path; never the root window. */
static void hd_visible(App *a,Tab *t,unsigned channel,const char *file){
    ScriptPlayback p=stream_snapshot(t->stream);
    g_assert_cmpuint(p.width,==,1280);g_assert_cmpuint(p.height,==,720);
    verify_frame(t,(int)channel);
    GdkWindow *win=gtk_widget_get_window(a->window);
    gpointer owner=NULL;gdk_window_get_user_data(win,&owner);
    g_assert_true(owner==a->window);g_assert_true(gtk_widget_get_mapped(a->window));
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":0");
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":100");
    int x=0,y=0;
    g_assert_true(gtk_widget_translate_coordinates(t->view,a->window,
         (int)((t->movie->x+t->movie->w*.5)*t->zoom),
         (int)((t->movie->y+t->movie->h*.5-gtk_adjustment_get_value(t->scroll))*t->zoom),&x,&y));
    GdkPixbuf *pixel=gdk_pixbuf_get_from_window(win,x,y,1,1);
    g_assert_nonnull(pixel);
    const guint8 *rgb=gdk_pixbuf_read_pixels(pixel);
    for(unsigned i=0;i<3;i++){
        if(i==2-channel)g_assert_cmpuint(rgb[i],>,190);else g_assert_cmpuint(rgb[i],<,45);
    }
    g_print("HD GTK %02x%02x%02x at %"G_GINT64_FORMAT"us, %u timed PCM samples; %s\n",
            rgb[0],rgb[1],rgb[2],p.pts_us,stream_timed_samples(t->stream),t->doc->title);
    g_object_unref(pixel);capture(a,file);
}
static gboolean drive_hd(App *app,Tab *t){
    static gint64 origin,held,stamp;
    if(!t||t->cancel||!t->doc||t->script_io||!t->cache)return G_SOURCE_CONTINUE;
    Document *d=t->doc;
    if(phase==8){
        g_assert_cmpstr(d->url,==,pages[1]);g_assert_cmpstr(d->title,==,"Next origin");
        g_assert_null(t->stream);g_assert_null(d->feed);g_assert_null(d->buffered_clip);
        g_assert_cmpuint(d->synthetic_sources,==,0);
        g_print("HD navigation: second origin has no previous feed or stream\n");
        passed=TRUE;gtk_widget_destroy(app->window);return G_SOURCE_REMOVE;
    }
    LiltFeed *feed=d->feed;
    if(!feed||feed->failed||!d->session||d->script_errors||strstr(d->title,"Error"))
        g_error("HD state %d title=%s JS=%d errors=%d feed=%d",phase,d->title,d->script_status,d->script_errors,!!feed);
    gint64 now=g_get_monotonic_time(),pos=stream_position(t->stream);
    if(phase){
        g_assert_true(stream_is_progressive(t->stream));
        g_assert_true(stream_muted(t->stream));
        g_assert_false(stream_snapshot(t->stream).flags&PLAY_ERROR);
    }
    if(phase<6){g_assert_false(feed->finished);g_assert_null(d->buffered_clip);}
    switch(phase){
    case 0:
        g_assert_cmpstr(d->title,==,"Ready:5");
        g_assert_cmpuint(feed->size,==,5u*65536);
        g_assert_cmpuint(feed->pieces->len,==,1);
        g_assert_null(t->stream);
        capture(app,"tmp/hd-ready.png");origin=now;page_button(t);phase++;break;
    case 1:
        if(pos<320000||!g_str_has_prefix(d->title,"Playing:5:1280x720:"))break;
        hd_visible(app,t,2,"tmp/hd-red.png");
        stamp=now;held=pos;activate(t,d->buffered_video);phase++;break;
    case 2:
        if(now-stamp<175000)break;
        g_assert_cmpint(stream_position(t->stream),==,held);
        g_assert_false(stream_playing(t->stream));
        g_assert_true(g_str_has_prefix(d->title,"Paused:"));
        activate(t,d->buffered_video);phase++;break;
    case 3:
        if(!stream_starved(t->stream))break;
        stamp=now;held=pos;phase++;break;
    case 4:
        if(now-stamp<175000)break;
        g_assert_cmpint(stream_position(t->stream),==,held);
        g_assert_cmpuint(feed->size,==,5u*65536);
        g_assert_cmpuint(feed->pieces->len,==,1);
        g_print("HD stall held at %"G_GINT64_FORMAT"us before byte %zu\n",pos,feed->size);
        page_button(t);phase++;break;
    case 5:
        if(!g_strcmp0(g_getenv("LILT_HD_CHANGED"),"1")){
            if(strcmp(d->title,"Source changed"))break;
            g_assert_false(feed->finished);g_assert_true(stream_starved(t->stream));
            g_assert_cmpuint(feed->size,==,5u*65536);g_assert_cmpint(held,==,pos);
            g_print("HD identity changed: five verified pieces; dropping active feed\n");
            phase=8;navigate(t,pages[1],TRUE);break;
        }
        if(pos<2700000||!g_str_has_prefix(d->title,"Playing:13:1280x720:"))break;
        g_assert_cmpuint(feed->size,==,13u*65536);
        g_assert_cmpuint(feed->pieces->len,==,2);
        hd_visible(app,t,1,"tmp/hd-green.png");
        page_button(t);phase++;break;
    case 6:
        if(pos<4650000||!g_str_has_prefix(d->title,"Playing:"))break;
        g_assert_true(feed->finished);g_assert_nonnull(d->buffered_clip);
        hd_visible(app,t,0,"tmp/hd-blue.png");
        phase++;break;
    case 7:
        if(!(stream_snapshot(t->stream).flags&PLAY_ENDED)||!g_str_has_prefix(d->title,"Ended:"))break;
        g_assert_cmpuint(stream_timed_samples(t->stream),==,144000);
        g_print("HD EOS: %u delivered batches, %zu bytes, 144000 timed samples, elapsed %.3fs\n",
                feed->pieces->len,feed->size,(now-origin)/1e6);
        phase++;navigate(t,pages[1],TRUE);break;
    }
    return G_SOURCE_CONTINUE;
}
#endif
