#ifdef LILT_MEDIA
/* Exercise the native dialogs, not a hidden permission path. Only the private
 * test-display GTK widgets created in this process can be addressed. */
static GtkWidget *dialog_named(const char *caption){
    GList *windows=gtk_window_list_toplevels();GtkWidget *dialog=NULL;
    for(GList *p=windows;p;p=p->next){
        if(GTK_IS_DIALOG(p->data)&&!g_strcmp0(gtk_window_get_title(p->data),caption)){
            dialog=p->data;break;
        }
    }
    g_list_free(windows);g_assert_nonnull(dialog);return dialog;
}
static GtkWidget *inside(GtkWidget *w,GType kind,const char *label){
    if(g_type_is_a(G_OBJECT_TYPE(w),kind)&&(!label||
       (GTK_IS_BUTTON(w)&&!g_strcmp0(gtk_button_get_label(GTK_BUTTON(w)),label))))return w;
    if(!GTK_IS_CONTAINER(w))return NULL;
    GList *children=gtk_container_get_children(GTK_CONTAINER(w));GtkWidget *out=NULL;
    for(GList *k=children;k&&!out;k=k->next)out=inside(k->data,kind,label);
    g_list_free(children);return out;
}
static void studio_select(App *a,unsigned selection){
    lilt_media_show(GTK_WINDOW(a->window));
    GtkWidget *w=dialog_named("Virtual inputs");
    GtkWidget *toggle=inside(w,GTK_TYPE_SWITCH,NULL);
    g_assert_nonnull(toggle);
    gtk_switch_set_active(GTK_SWITCH(toggle),selection!=0);
    if(selection){
        GtkWidget *camera=inside(w,GTK_TYPE_COMBO_BOX,NULL);
        g_assert_nonnull(camera);
        gtk_combo_box_set_active(GTK_COMBO_BOX(camera),selection==2);
    }
    gtk_dialog_response(GTK_DIALOG(w),GTK_RESPONSE_CLOSE);
    g_assert_cmpuint(lilt_grant_available(),==,selection?selection+4:0);
}
static gboolean accept_lab(gpointer ptr){
    guint bits=GPOINTER_TO_UINT(ptr);
    GtkWidget *w=dialog_named("Virtual input for this tab");
    GtkWidget *allowed=gtk_dialog_get_widget_for_response(GTK_DIALOG(w),GTK_RESPONSE_ACCEPT);
    g_assert_false(gtk_widget_get_sensitive(allowed));
    GtkWidget *camera=inside(w,GTK_TYPE_CHECK_BUTTON,lilt_grant_available()==5?"Camera · Blue":"Camera · Black");
    GtkWidget *mic=inside(w,GTK_TYPE_CHECK_BUTTON,"Microphone · Silence");
    g_assert_nonnull(camera);g_assert_nonnull(mic);
    if(bits&3)gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(camera),TRUE);
    if(bits&4)gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(mic),TRUE);
    g_assert_true(gtk_widget_get_sensitive(allowed)==!!bits);
    gtk_dialog_response(GTK_DIALOG(w),bits?GTK_RESPONSE_ACCEPT:GTK_RESPONSE_CANCEL);
    return G_SOURCE_REMOVE;
}
static gboolean ask_lab(gpointer ptr){
    GtkWidget *w=dialog_named("Lilt settings");
    GtkWidget *local=g_object_get_data(G_OBJECT(w),"local-grant");
    g_assert_nonnull(local);
    if(lilt_grant_available())g_idle_add(accept_lab,ptr);
    gtk_button_clicked(GTK_BUTTON(local));
    gtk_dialog_response(GTK_DIALOG(w),GTK_RESPONSE_CLOSE);return G_SOURCE_REMOVE;
}
static void permit(Tab *t,unsigned bits){
    g_idle_add(ask_lab,GUINT_TO_POINTER(bits));
    settings(NULL,t->app);
    g_assert_cmpuint(checked_sources(t),==,bits);
    g_assert_cmpint(gtk_widget_get_visible(t->app->virtual_badge),==,!!bits);
}
static void assert_frame(Tab *t,int expected){
    Node *v=by_id(t->doc,"monitor");
    g_assert_nonnull(v);g_assert_cmpint(v->virtual_frame,==,expected);
    g_assert_cmpfloat(v->w,>,100);
    cairo_surface_t *test=cairo_image_surface_create(CAIRO_FORMAT_RGB24,1,1);
    cairo_t *cr=cairo_create(test);
    cairo_set_source_surface(cr,t->cache,-floor(v->x+v->w/2),-floor(v->y+v->h/2));
    cairo_paint(cr);cairo_destroy(cr);cairo_surface_flush(test);
    guint32 rgb=(*(guint32 *)cairo_image_surface_get_data(test))&0xffffff;
    if(expected)g_assert_cmpuint(rgb,==,expected==1?255:0);
    else g_assert_cmpuint(rgb,!=,255);
    cairo_surface_destroy(test);
}
#endif
