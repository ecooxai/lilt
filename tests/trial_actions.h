#ifndef LILT_TRIAL_ACTIONS_H
#define LILT_TRIAL_ACTIONS_H
/* Private test only: let two overlapping pages use their own network
 * grants. Verify a page change cancels the old reader while a slow
 * body is in progress; neither the title nor another tab may change. */
static gboolean drive_actions(App *app,Tab *t){
    static guint state=0,step=0;
    static gint64 started=0;
    static GCancellable *pending;
    static Tab *first,*second_tab;
    static guint64 id[2];
    GtkNotebook *book=GTK_NOTEBOOK(app->book);
    if(!t)return G_SOURCE_CONTINUE;
    if(state==6){
        if(!g_file_test(receiving,G_FILE_TEST_IS_REGULAR))return G_SOURCE_CONTINUE;
        g_assert_true(t==second_tab);g_assert_nonnull(t->script_io);
        pending=g_object_ref(t->script_io);g_assert_false(g_cancellable_is_cancelled(pending));
        navigate(t,"about:blank",TRUE);
        g_assert_true(g_cancellable_is_cancelled(pending));g_clear_object(&pending);
        started=g_get_monotonic_time();state++;return G_SOURCE_CONTINUE;
    }
    if(t->cancel||!t->doc||t->script_io||!t->cache)return G_SOURCE_CONTINUE;
    Document *d=t->doc;
    if(state<7){
        g_assert_nonnull(d->session);g_assert_cmpuint(d->synthetic_sources,==,0);
        g_assert_cmpint(d->script_status,==,1);
        g_assert_cmpuint(d->controls->len,==,2);
    }
    switch(state){
    case 0:
        g_assert_cmpstr(d->title,==,"A:1");
        first=t;id[0]=d->origin.document_id;new_tab(app,pages[1]);state++;break;
    case 1:
        g_assert_true(t!=first);g_assert_cmpstr(d->title,==,"B:1");
        second_tab=t;id[1]=d->origin.document_id;
        g_assert_cmpuint(id[0],!=,id[1]);
        activate(t,g_ptr_array_index(d->controls,0));state++;break;
    case 2:
        g_assert_cmpstr(d->title,==,"B:2");g_assert_true(t==second_tab);
        gtk_notebook_set_current_page(book,0);state++;break;
    case 3:
        g_assert_true(t==first);g_assert_cmpuint(id[0],==,d->origin.document_id);
        g_assert_cmpstr(d->title,==,"A:1");
        activate(t,g_ptr_array_index(d->controls,0));step=2;state++;break;
    case 4:{
        char expected[32];g_snprintf(expected,sizeof expected,"A:%u",step);
        g_assert_true(t==first);
        g_assert_cmpstr(d->title,==,step<=8?expected:"A:quota");
        if(step<=8){activate(t,g_ptr_array_index(d->controls,0));step++;}
        else{gtk_notebook_set_current_page(book,1);state++;}
        break;
    }
    case 5:
        g_assert_true(t==second_tab);g_assert_cmpuint(id[1],==,d->origin.document_id);
        g_assert_cmpstr(d->title,==,"B:2");
        activate(t,g_ptr_array_index(d->controls,1));
        g_assert_nonnull(t->script_io);state++;break;
    case 7:
        if(g_get_monotonic_time()-started<650000)return G_SOURCE_CONTINUE;
        g_assert_cmpstr(d->url,==,"about:blank");g_assert_null(d->session);
        g_assert_cmpuint(d->origin.document_id,!=,id[1]);
        g_assert_cmpstr(first->doc->title,==,"A:quota");
        g_assert_null(first->script_io);
        g_assert_cmpint(gtk_notebook_get_n_pages(book),==,2);
        g_print("TLS actions: two live tabs, isolated identities, 8+2 replies, quota, in-flight cancellation and replacement OK\n");
        passed=TRUE;gtk_widget_destroy(app->window);return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
#endif
