/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int phase=0,ticks=0;static gboolean passed=FALSE;
static void shortcut(App *a,guint key,guint mods){
    GdkEventKey ev={.type=GDK_KEY_PRESS,.state=mods,.keyval=key};
    g_assert_true(keys(a->window,&ev,a));
}
static void choose(Tab *t,int id){
    g_assert_cmpint(id,<,(int)t->doc->controls->len);
    Node *n=g_ptr_array_index(t->doc->controls,id);
    GdkEventButton e={.button=1,.x=(n->x+2)*t->zoom,.y=(n->y+2-gtk_adjustment_get_value(t->scroll))*t->zoom};
    g_assert_true(click(t->view,&e,t));
}
static gboolean label_exists(GtkWidget *w,const char *wanted){
    if(GTK_IS_LABEL(w)&&!strcmp(gtk_label_get_text(GTK_LABEL(w)),wanted))return TRUE;
    if(!GTK_IS_CONTAINER(w))return FALSE;
    GList *children=gtk_container_get_children(GTK_CONTAINER(w));gboolean found=FALSE;
    for(GList *k=children;k&&!found;k=k->next)found=label_exists(k->data,wanted);
    g_list_free(children);return found;
}
static gboolean playback(void){
    GList *win=gtk_window_list_toplevels();gboolean yes=FALSE;
    for(GList *w=win;w;w=w->next){
        const char *title=gtk_window_get_title(GTK_WINDOW(w->data));
        if(title&&strstr(title,"Local video")&&label_exists(w->data,"Playing")&&label_exists(w->data,"00:01")){
            gtk_widget_destroy(w->data);yes=TRUE;break;
        }
    }
    g_list_free(win);return yes;
}
static void verify_frame(Tab *t,int channel,const char *file){
    g_assert_nonnull(t->stream);g_assert_nonnull(t->movie);
    int w=gtk_widget_get_allocated_width(t->view),h=gtk_widget_get_allocated_height(t->view);
    cairo_surface_t *surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,w,h);
    cairo_t *cr=cairo_create(surface);
    page_draw(t,cr,w,h);cairo_destroy(cr);cairo_surface_flush(surface);
    int x=(t->movie->x+t->movie->w*.5)*t->zoom;
    int y=(t->movie->y+t->movie->h*.5-gtk_adjustment_get_value(t->scroll))*t->zoom;
    g_assert_cmpint(x,>=,0);g_assert_cmpint(x,<,w);g_assert_cmpint(y,>=,0);g_assert_cmpint(y,<,h);
    const guint32 *row=(const guint32 *)(cairo_image_surface_get_data(surface)+y*cairo_image_surface_get_stride(surface));
    guint rgb=row[x]&0xffffff;
    for(int i=0;i<3;i++){
        guint v=(rgb>>(8*i))&255;
        if(channel==i)g_assert_cmpuint(v,>,200);else g_assert_cmpuint(v,<,30);
    }
    g_assert_cmpint(cairo_surface_write_to_png(surface,file),==,CAIRO_STATUS_SUCCESS);
    cairo_surface_destroy(surface);
    g_print("Visible frame %"G_GINT64_FORMAT" us RGB #%06x\n",stream_position(t->stream),rgb);
}
static gint64 paused_at;
static gboolean drive(gpointer unused){
    (void)unused;
    GList *wins=gtk_window_list_toplevels();App *a=NULL;
    for(GList *it=wins;it;it=it->next){
        GtkWindow *w=it->data;const char *title=gtk_window_get_title(w);
        if(!title||!strstr(title,"Lilt"))continue;
        GtkWidget *v=gtk_bin_get_child(GTK_BIN(w));
        if(!v||!GTK_IS_BOX(v))continue;
        GList *children=gtk_container_get_children(GTK_CONTAINER(v));
        for(GList *k=children;k;k=k->next)if(GTK_IS_NOTEBOOK(k->data)){
            GtkWidget *p=gtk_notebook_get_nth_page(k->data,0);
            if(p){Tab *t=g_object_get_data(G_OBJECT(p),"tab");if(t)a=t->app;}
        }
        g_list_free(children);
    }
    g_list_free(wins);

    if(++ticks>180){g_printerr("Timeout: %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    Tab *t=current(a);if(!t||t->cancel||!t->cache||!t->doc)return G_SOURCE_CONTINUE;
    if((phase==8&&stream_position(t->stream)<120000)||
       (phase==11&&stream_position(t->stream)<2000000)||
       (phase==12&&stream_position(t->stream)<5000000)||
       (phase==14&&!playback()))return G_SOURCE_CONTINUE;
    g_print("controls %d: %s\n",phase,t->doc->title);
    switch(phase++){
    case 0:
        g_assert_cmpint(t->doc->controls->len,==,6);choose(t,3);
        g_assert_true(strstr(gtk_label_get_text(GTK_LABEL(a->status)),"required")!=NULL);break;
    case 1:choose(t,0);g_assert_true(GTK_IS_ENTRY(t->editor));
        gtk_entry_set_text(GTK_ENTRY(t->editor),"C++ / α");break;
    case 2:shortcut(a,GDK_KEY_Tab,0);g_assert_true(GTK_IS_COMBO_BOX(t->editor));
        g_assert_true(gtk_combo_box_set_active_id(GTK_COMBO_BOX(t->editor),"film"));break;
    case 3:choose(t,2);g_assert_true(field_checked(g_ptr_array_index(t->doc->controls,2)));break;
    case 4:choose(t,3);break;
    case 5:g_assert_cmpstr(t->doc->title,==,"Submission received");
        g_assert_true(g_str_has_suffix(t->doc->url,"/results?q=C%2B%2B+%2F+%CE%B1&format=film&cc=yes&mode=search&source=lilt"));
        go(a,-1);break;
    case 6:g_assert_cmpint(t->doc->controls->len,==,6);choose(t,2);choose(t,4);
        g_assert_false(field_checked(g_ptr_array_index(t->doc->controls,2)));break;
    case 7:choose(t,5);break;
    case 8:
        g_assert_true(stream_playing(t->stream));
        verify_frame(t,2,"tmp/video-red.png");
        g_assert_true(stream_muted(t->stream));
        {
            Node *n=t->movie;
            GdkEventButton e={.button=1,.x=(n->x+n->w-23)*t->zoom,
               .y=(n->y+n->h-14-gtk_adjustment_get_value(t->scroll))*t->zoom};
            g_assert_true(click(t->view,&e,t));
            g_assert_false(stream_muted(t->stream));g_assert_true(stream_playing(t->stream));
            shortcut(a,GDK_KEY_m,0);g_assert_true(stream_muted(t->stream));
        }
        shortcut(a,GDK_KEY_space,0);paused_at=stream_position(t->stream);
        g_assert_false(stream_playing(t->stream));break;
    case 9:g_assert_cmpint(stream_position(t->stream),==,paused_at);
        shortcut(a,GDK_KEY_space,0);g_assert_true(stream_playing(t->stream));break;
    case 10:{
        Node *n=t->movie;
        g_assert_cmpint(stream_position(t->stream),>,paused_at);
        GdkEventButton e={.button=1,.x=(n->x+130+(n->w-195)*.42)*t->zoom,
            .y=(n->y+n->h-16-gtk_adjustment_get_value(t->scroll))*t->zoom};
        g_assert_true(click(t->view,&e,t));break;
    }
    case 11:verify_frame(t,0,"tmp/video-blue.png");shortcut(a,GDK_KEY_Right,0);break;
    case 12:
        verify_frame(t,1,"tmp/video-green.png");
        stream_seek(t->stream,0);g_assert_true(stream_playing(t->stream));
        shortcut(a,GDK_KEY_t,GDK_CONTROL_MASK);g_assert_false(stream_playing(t->stream));
        gtk_notebook_set_current_page(GTK_NOTEBOOK(a->book),0);break;
    case 13:{
        Node *n=t->movie;g_assert_nonnull(n);
        GdkEventButton e={.button=1,.state=GDK_SHIFT_MASK,.x=(n->x+20)*t->zoom,
            .y=(n->y+20-gtk_adjustment_get_value(t->scroll))*t->zoom};
        g_assert_true(click(t->view,&e,t));g_assert_null(t->stream);break;
    }
    case 14:shortcut(a,GDK_KEY_plus,GDK_CONTROL_MASK);break;
    case 15:choose(t,0);g_assert_true(GTK_IS_ENTRY(t->editor));
        gtk_entry_set_text(GTK_ENTRY(t->editor),"second");g_signal_emit_by_name(t->editor,"activate");break;
    case 16:g_assert_cmpstr(t->doc->title,==,"Submission received");choose(t,0);
        g_assert_true(GTK_IS_TEXT_VIEW(t->editor));
        gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(t->editor)),"C programming",-1);
        shortcut(a,GDK_KEY_Return,GDK_CONTROL_MASK);break;
    case 17:g_assert_cmpstr(t->doc->title,==,"Multiline received");
        g_assert_true(g_str_has_suffix(t->doc->url,"/search?q=C+programming"));
        {char *u=resolve_url(t->url,"/start");navigate(t,u,TRUE);g_free(u);}break;
    case 18:
        if(t->refresh_hook&&strcmp(t->doc->title,"Refresh destination")){phase--;break;}
        g_assert_cmpstr(t->doc->title,==,"Refresh destination");
        g_assert_cmpuint(t->redirects,==,2);
        g_assert_cmpstr(g_ptr_array_index(t->history,t->index),==,t->url);
        g_assert_true(g_str_has_suffix(g_ptr_array_index(t->history,t->index-1),"/search?q=C+programming"));
        g_assert_cmpuint(t->refresh_hook,>,0);shortcut(a,GDK_KEY_Escape,0);
        g_assert_cmpuint(t->refresh_hook,==,0);g_assert_null(t->automatic_target);
        passed=TRUE;
        gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
int main(int argc,char **argv){
    g_assert_cmpstr(g_getenv("SDL_AUDIODRIVER"),==,"dummy");
    g_assert_cmpint(argc,==,2);g_assert_true(g_str_has_prefix(argv[1],"http://127.0.0.1:"));
    char *url=g_strdup(argv[1]);
    lilt_backend=FORCE_CPU;
    g_timeout_add(100,drive,NULL);browser(1,argv,url);g_free(url);
    return passed?0:1;
}
