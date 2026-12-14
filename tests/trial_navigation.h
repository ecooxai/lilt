#ifndef LILT_TRIAL_NAVIGATION_H
#define LILT_TRIAL_NAVIGATION_H
/* Exercise all non-GUI terminal paths on one thread. The same GTask pool
 * thread can later own another navigation; it must not inherit any state. */
static void navigation_preflight(void){
    g_autoptr(GMainContext) io=g_main_context_new();
    g_main_context_push_thread_default(io);
    g_autoptr(GCancellable) c=g_cancellable_new();
    PageSource page={0};
    GError *err=NULL;
    Response *first=open_navigation(&page,pages[0],c,&err);
    g_assert_no_error(err);g_assert_nonnull(first);
    g_assert_null(document_load(first,c,&err));
    g_assert_error(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED);
    g_clear_error(&err);page_close(&page);
    g_assert_null(page.session);g_assert_null(page.response);
    g_assert_null(g_private_get(&active_grant));

    /* When the endpoint keeps writing one byte, an inactivity timeout
     * cannot fire; the shared wall deadline must still end the request. */
    page.session=new_session();
    soup_session_set_proxy_resolver(page.session,NULL);
    soup_session_set_tls_database(page.session,authority);
    gint64 begin=g_get_monotonic_time();
    page.response=top_request(page.session,pages[0],pages[0],262144,320000,c,&err);
    gint64 elapsed=g_get_monotonic_time()-begin;
    g_assert_null(page.response);g_assert_error(err,G_IO_ERROR,G_IO_ERROR_TIMED_OUT);
    g_clear_error(&err);page_close(&page);
    g_assert_false(g_cancellable_is_cancelled(c));
    g_assert_cmpint(elapsed,>=,300000);g_assert_cmpint(elapsed,<,1500000);
    Response *retry=open_navigation(&page,pages[0],c,&err);
    g_assert_no_error(err);g_assert_nonnull(retry);
    g_cancellable_cancel(c);
    g_assert_null(document_load(retry,c,&err));
    g_clear_error(&err);page_close(&page);
    g_assert_null(page.session);g_assert_null(page.response);
    g_assert_null(g_private_get(&active_grant));

    g_cancellable_reset(c);
    retry=open_navigation(&page,pages[0],c,&err);
    g_assert_no_error(err);g_assert_nonnull(retry);
    Document *d=document_load(retry,c,&err);
    g_assert_no_error(err);g_assert_nonnull(d);
    g_assert_cmpstr(d->title,==,"Pending");
    free_document(d);page_close(&page);page_close(&page);
    g_main_context_pop_thread_default(io);
    g_print("Transfer scope: MIME error, deadline after %"G_GINT64_FORMAT" ms, pre-parse cancel and fresh retry OK\n",elapsed/1000);
}
static void assert_navigation(Tab *t,const char *label){
    Document *d=t->doc;
    g_assert_nonnull(d);g_assert_nonnull(d->session);
    g_assert_cmpstr(d->title,==,label);g_assert_cmpuint(d->synthetic_sources,==,0);
    g_assert_cmpint(d->script_status,==,1);
    g_assert_cmpuint(d->image_count,==,2);
    guint found=0;
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(tag(n,"div")&&!strcmp(attr(n,"id"),"marker")){
            g_assert_cmpfloat(n->w,==,173);
            g_assert_cmpfloat(n->h,==,51);
            found++;
        }
        if(tag(n,"img")||tag(n,"video")){
            g_assert_nonnull(n->pix);
            g_assert_cmpint(gdk_pixbuf_get_width(n->pix),==,tag(n,"img")?11:19);
            found++;
        }
    }
    g_assert_cmpuint(found,==,3);
}
static gboolean drive_navigation(App *app,Tab *t){
    static Tab *sibling;
    static guint64 first_id,reloaded_id;
    static gint64 cancelled_at;
    if(!t)return G_SOURCE_CONTINUE;
    if(phase==1){
        if(!g_file_test(loading_css,G_FILE_TEST_IS_REGULAR))return G_SOURCE_CONTINUE;
        g_assert_true(sibling!=t);g_assert_nonnull(t->cancel);
        GCancellable *old=g_object_ref(t->cancel);
        navigate(t,pages[1],FALSE);
        cancelled_at=g_get_monotonic_time();
        g_assert_true(g_cancellable_is_cancelled(old));g_assert_true(old!=t->cancel);g_object_unref(old);
        phase++;return G_SOURCE_CONTINUE;
    }
    if(t->cancel||!t->doc||!t->cache||t->script_io)return G_SOURCE_CONTINUE;
    if(!phase){
        assert_navigation(t,"A");
        sibling=t;first_id=t->doc->origin.document_id;
        new_tab(app,pages[1]);phase++;
        return G_SOURCE_CONTINUE;
    }
    assert_navigation(t,"B");
    g_assert_cmpuint(sibling->doc->origin.document_id,==,first_id);
    g_assert_cmpstr(sibling->doc->title,==,"A");
    if(phase==2){
        reloaded_id=t->doc->origin.document_id;g_assert_cmpuint(reloaded_id,!=,first_id);
        phase++;
    }
    g_assert_cmpuint(t->doc->origin.document_id,==,reloaded_id);
    if(g_get_monotonic_time()-cancelled_at<900000)return G_SOURCE_CONTINUE;
    g_print("Scoped GTK: stylesheet, image, poster and script on two origins; slow sheet cancelled, sibling intact, no late update\n");
    passed=TRUE;gtk_widget_destroy(app->window);return G_SOURCE_REMOVE;
}
#endif
