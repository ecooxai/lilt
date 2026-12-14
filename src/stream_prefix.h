/* GTK-side adapter for multiplexed or independent segment queues. The playback
 * child is created by the presenter thread, only after user activation.
 * New chunks arrive on the same GTK context; a heartbeat never blocks
 * on decoder IO. No speaker or device is opened on this path. */
#ifdef LILT_MEDIA_ISOLATED
static gboolean prefix_fail(Stream *s,const char *msg){
    s->timer=0;s->failed=s->ended=TRUE;
    s->changed(s->user,msg);return G_SOURCE_REMOVE;
}
static gboolean prefix_feed(Stream *s,LiltFeed *q,guint track,GError **err){
    guint *part=&s->part[track];gsize *offset=&s->part_offset[track];
    if(q->failed)return FALSE;
    if(*part<q->pieces->len){
        GBytes *bytes=g_ptr_array_index(q->pieces,*part);gsize n=0;
        const guint8 *p=g_bytes_get_data(bytes,&n);
        gsize capacity=s->split?lilt_split_capacity(s->split,track):lilt_presenter_capacity(s->live);
        gsize take=MIN(n-*offset,capacity);
        take=MIN((gsize)65536,take);
        if(take){
            gboolean sent=s->split?lilt_split_append(s->split,track,p+*offset,take,err):
                                    lilt_presenter_append(s->live,p+*offset,take,err);
            if(!sent)return FALSE;
            *offset+=take;
            if(*offset==n){*offset=0;(*part)++;}
        }
    }
    if(q->finished&&!s->source_end[track]&&*part==q->pieces->len){
        gboolean done=s->split?lilt_split_finish(s->split,track,err):lilt_presenter_finish(s->live,err);
        if(!done)return FALSE;
        s->source_end[track]=TRUE;
    }
    return TRUE;
}
static gboolean prefix_tick(gpointer data){
    Stream *s=data;LiltFeed *q=s->feed;
    GError *err=NULL;
    if(!prefix_feed(s,q,0,&err)||(q->audio&&!prefix_feed(s,q->audio,1,&err))){
        g_clear_error(&err);return prefix_fail(s,"Source buffer unavailable or closed before its final segment");
    }
    LiltPresentation p={0};LiltPresentationState st;
    if(s->split){
        LiltSplitPresentation pair={0};
        st=lilt_split_tick(s->split,0,&pair);p=pair.media;s->live_samples=p.samples;
    }else st=lilt_presenter_tick(s->live,0,&p);
    if(st==LILT_PRESENTATION_FAILED)return prefix_fail(s,"Stream decoding failed");
    gboolean advanced=p.pixels&&p.frames!=s->live_frames;
    const char *message=NULL;
    if(advanced){
        if(!p.width||!p.height||p.stride!=4*p.width||p.width>640||p.height>360)
            return prefix_fail(s,"Unexpected frame dimensions");
        if(!s->front){
            s->front=cairo_image_surface_create(CAIRO_FORMAT_RGB24,(int)p.width,(int)p.height);
            if(cairo_surface_status(s->front)!=CAIRO_STATUS_SUCCESS)
                return prefix_fail(s,"Not enough memory for the video frame");
        }
        if((int)p.width!=cairo_image_surface_get_width(s->front)||
           (int)p.height!=cairo_image_surface_get_height(s->front)||
           (int)p.stride!=cairo_image_surface_get_stride(s->front))
            return prefix_fail(s,"Changed frame dimensions");
        cairo_surface_flush(s->front);
        memcpy(cairo_image_surface_get_data(s->front),p.pixels,p.stride*p.height);
        cairo_surface_mark_dirty(s->front);s->live_frames=p.frames;
    }
    if(st!=s->live_state){
        if(st==LILT_PRESENTATION_STARVED)message="Waiting for the next segment…";
        else if(st==LILT_PRESENTATION_PLAYING)message="Playing as segments arrive · muted · click to pause";
    }
    s->live_state=st;s->pos=p.position_us;
    if(st==LILT_PRESENTATION_ENDED){
        s->timer=0;s->ended=TRUE;s->duration=s->pos;
        s->changed(s->user,"Stream ended · click to replay");return G_SOURCE_REMOVE;
    }
    if(advanced||message)s->changed(s->user,message);
    return G_SOURCE_CONTINUE;
}
#endif
gboolean stream_is_progressive(const Stream *s){return s&&s->feed!=NULL;}
guint stream_timed_samples(const Stream *s){
#ifdef LILT_MEDIA_ISOLATED
    return s?s->live_samples:0;
#else
    (void)s;return 0;
#endif
}
gboolean stream_starved(const Stream *s){
#ifdef LILT_MEDIA_ISOLATED
    return stream_is_progressive(s)&&s->live_state==LILT_PRESENTATION_STARVED;
#else
    (void)s;return FALSE;
#endif
}
Stream *stream_progressive(LiltFeed *q,StreamChange notify,gpointer user,GError **err){
#ifdef LILT_MEDIA_ISOLATED
    if(!q||q->failed||q->finished||!q->size||!notify)return NULL;
    if(q->audio&&(q->audio->failed||!q->audio->size))return NULL;
    LiltSplit *pair=q->audio?lilt_split_new(q->mime,q->audio->mime,0,err):NULL;
    LiltPresenter *p=q->audio?NULL:lilt_presenter_new(lilt_mse_container(q->family),FALSE,err);
    if(!p&&!pair)return NULL;
    Stream *s=g_new0(Stream,1);
    s->feed=feed_ref(q);s->live=p;s->split=pair;s->changed=notify;s->user=user;
    s->duration=s->seek_to=-1;s->timer=g_timeout_add(16,prefix_tick,s);
    return s;
#else
    (void)q;(void)notify;(void)user;
    g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,"Progressive decoder unavailable");
    return NULL;
#endif
}
