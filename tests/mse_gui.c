/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int phase=0,ticks=0;static gboolean passed=FALSE,dual=FALSE;
static char *second;
static guint64 original_id;
static gint64 first_pts,pause_sent,paused_at,paused_pts;
static void activate(Tab *t,Node *n){
    g_assert_nonnull(n);g_assert_cmpfloat(n->w,>,0);g_assert_cmpfloat(n->h,>,0);
    GdkEventButton e={.type=GDK_BUTTON_PRESS,.button=1,.x=(n->x+n->w*.5)*t->zoom,
        .y=(n->y+n->h*.5-gtk_adjustment_get_value(t->scroll))*t->zoom};
    g_assert_true(click(t->view,&e,t));
}
static void page_button(Tab *t){
    g_assert_cmpuint(t->doc->controls->len,==,2);
    Node *b=g_ptr_array_index(t->doc->controls,1);g_assert_true(tag(b,"button"));
    activate(t,b);
}
static void verify_frame(Tab *t,int channel){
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
    cairo_surface_destroy(surface);
    g_print("Visible frame %"G_GINT64_FORMAT" us RGB #%06x\n",stream_position(t->stream),rgb);
}
static void capture(App *a,const char *file){
    if(!g_getenv("LILT_TEST_VISUALS"))return;
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":0");
    GdkWindow *window=gtk_widget_get_window(a->window);g_assert_nonnull(window);
    gpointer owner=NULL;gdk_window_get_user_data(window,&owner);g_assert_true(owner==a->window);
    g_assert_true(gtk_widget_get_mapped(a->window));
    /* This function is only used on a separate private test Xvfb. */
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":100");
    GdkPixbuf *p=gdk_pixbuf_get_from_window(window,0,0,gdk_window_get_width(window),gdk_window_get_height(window));
    g_assert_nonnull(p);g_assert_true(gdk_pixbuf_save(p,file,"png",NULL,NULL));g_object_unref(p);
}
static void component_capture(App *a,Tab *t,const char *path){
    if(!g_getenv("LILT_TEST_VISUALS"))return;
    gint64 pts=t->stream?stream_position(t->stream):0;
    capture(a,path);
    g_print("Component PNG %s wall=%"G_GINT64_FORMAT" pts=%"G_GINT64_FORMAT"\n",path,g_get_real_time(),pts);
}
#ifdef LILT_TRIAL_GTK
#include "trial_actions.h"
#include "trial_prefix.h"
#include "trial_hd.h"
#include "trial_navigation.h"
/* Require host visibility as well as the JS observer proof before
 * accepting a media request. The server records any early attempts. */
static gboolean viewport_pending(Tab *t){
    static unsigned stage;
    Document *d=t->doc;
    if(t->resize_timer||scripts_need_resize(d))return TRUE;
    g_assert_cmpuint(d->script_errors,==,0);
    g_assert_cmpint(d->script_status,==,2);
    g_assert_nonnull(d->session);
    g_assert_cmpuint(d->controls->len,==,2);
    Node *movie=g_ptr_array_index(d->controls,0);
    g_assert_true(tag(movie,"video")&&movie->laid_out);
    g_assert_cmpfloat(movie->w,==,448);g_assert_cmpfloat(movie->h,==,252);
    double y=movie->y-d->scroll_y;
    double visible=MAX(0.,MIN(y+movie->h,d->viewport_h)-MAX(y,0.))/movie->h;
    g_print("Lazy GTK %u: %.3f visible, %s\n",stage,visible,d->title);
    if(stage<2){
        g_assert_null(t->stream);g_assert_null(t->clip);
        g_assert_null(d->buffered_clip);g_assert_null(d->buffered_audio);
        g_assert_false(g_file_test(viewport_gate,G_FILE_TEST_EXISTS));
    }
    if(!stage){
        g_assert_true(y>d->viewport_h);
        g_assert_cmpstr(d->title,==,"waiting:outside");
        stage++;
        gtk_adjustment_set_value(t->scroll,movie->y-d->viewport_h+63);
        return TRUE;
    }
    if(stage==1){
        g_assert_cmpfloat_with_epsilon(visible,.25,.005);
        g_assert_cmpstr(d->title,==,"waiting:quarter");
        g_assert_true(g_file_set_contents(viewport_gate,"scrolling",-1,NULL));
        stage++;
        gtk_adjustment_set_value(t->scroll,movie->y-60);
        return TRUE;
    }
    g_assert_cmpuint(stage,==,2);
    g_assert_cmpfloat_with_epsilon(visible,1,.001);
    g_assert_true(g_str_has_prefix(d->title,"ready:mp4:"));
    g_assert_true(g_file_test(viewport_gate,G_FILE_TEST_IS_REGULAR));
    return FALSE;
}
#endif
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

    if(++ticks>240){g_printerr("Timeout: %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    Tab *t=current(a);
#ifdef LILT_TRIAL_GTK
    if(loading_css)return drive_navigation(a,t);
    if(receiving)return drive_actions(a,t);
    if(progressive)return drive_prefix(a,t);
    if(high_definition)return drive_hd(a,t);
#endif
    if(!t||t->cancel||!t->cache||!t->doc||t->script_io)return G_SOURCE_CONTINUE;
    Document *d=t->doc;
#ifdef LILT_TRIAL_GTK
    if(!phase&&viewport_gate&&viewport_pending(t))return G_SOURCE_CONTINUE;
    if(phase==0||phase==6){
        g_assert_cmpint(d->script_status,==,(phase==0?2:scaled?47:1));
        g_assert_cmpint(d->script_errors,==,0);
        g_assert_cmpuint(d->controls->len,==,2);
        Node *player=g_ptr_array_index(d->controls,0);
        g_assert_true(tag(player,"video")&&player->scriptable);
        g_assert_true(field_has(player,"controls")&&field_has(player,"playsinline"));
        g_assert_cmpstr(attr(player,"width"),==,"448");
        g_assert_cmpstr(attr(player,"height"),==,"252");
        g_assert_cmpstr(attr(player,"id"),==,"screen");
        g_assert_cmpstr(attr(player->parent,"id"),==,"slot");
        g_assert_false(field_has(player,"src"));
        guint players=0,inert=0;
        for(guint k=0;k<d->nodes->len;k++){
            Node *n=g_ptr_array_index(d->nodes,k);
            if(!tag(n,"video"))continue;
            Node *top=n;while(top->parent)top=top->parent;
            if(top==d->root){g_assert_true(n==player);players++;}
            else {g_assert_false(n->scriptable);inert++;}
        }
        g_assert_cmpuint(players,==,1);
        g_assert_cmpuint(inert,==,phase==6?1:0);
        if(d->buffered_video)g_assert_true(d->buffered_video==player);
        Node *generated=g_ptr_array_index(d->controls,1);
        g_assert_true(tag(generated,"button")&&generated->scriptable);
        g_assert_cmpstr(attr(generated,"type"),==,"button");
        g_assert_cmpstr(attr(generated,"id"),==,"start");
        if(phase==6){
            Node *slot=generated->parent;
            g_assert_true(tag(slot,"slot")&&slot->parent==player->parent);
            g_assert_cmpstr(attr(slot,"id"),==,"command-slot");
        }
        g_assert_cmpuint(d->synthetic_sources,==,0);
        g_assert_true(g_str_has_prefix(d->url,"https://127.0.0.1:"));
        g_assert_nonnull(d->session);
        g_print("TLS GUI: %s | %s\n",d->url,d->title);
    }
#endif
    if((phase==1||phase==8)&&(!t->stream||stream_position(t->stream)<260000))return G_SOURCE_CONTINUE;
    if((phase==3||phase==11)&&(!t->stream||stream_position(t->stream)<1250000))return G_SOURCE_CONTINUE;
    if(phase==4&&t->stream&&stream_playing(t->stream))return G_SOURCE_CONTINUE;
    if(phase==5&&t->stream&&(stream_position(t->stream)>900000||stream_position(t->stream)<260000))return G_SOURCE_CONTINUE;
    /* The click crosses the asynchronous JS pipe. The decoder may deliver
     * a frame between click dispatch and the confirmed pause. Measure from
     * that acknowledgement, then require a truly stationary playhead. */
    if(phase==2){
        g_assert_nonnull(t->stream);
        if(!paused_at){
            if(stream_playing(t->stream))return G_SOURCE_CONTINUE;
            paused_at=g_get_monotonic_time();paused_pts=stream_position(t->stream);
            g_assert_cmpint(paused_pts,>=,first_pts);
            g_assert_cmpint(paused_pts-first_pts,<,250000);
            g_print("Pause acknowledged at %"G_GINT64_FORMAT" us, after %"G_GINT64_FORMAT" us\n",
                paused_pts,paused_at-pause_sent);
        }
        g_assert_false(stream_playing(t->stream));g_assert_cmpint(stream_position(t->stream),==,paused_pts);
        if(g_get_monotonic_time()-paused_at<180000)return G_SOURCE_CONTINUE;
    }
    g_print("MSE state %d: %s\n",phase,d->title);
    switch(phase++){
    case 0:
        g_assert_true(g_str_has_prefix(d->title,"ready:mp4:"));
        original_id=d->origin.document_id;
        g_assert_nonnull(d->buffered_clip);g_assert_true(!!d->buffered_audio==dual);g_assert_cmpstr(d->buffered_type,==,"video/mp4");
        g_assert_null(t->stream);g_assert_null(t->clip);
        capture(a,"tmp/mse-ready.png");activate(t,d->buffered_video);break;
    case 1:case 8:
        g_assert_true(stream_playing(t->stream));g_assert_true(stream_muted(t->stream));
        g_assert_true(g_str_has_prefix(d->title,phase==2?"playing:mp4:1:1:1:0:0:0:0:0:":"playing:webm:1:1:1:0:0:0:0:1:"));
        verify_frame(t,2);first_pts=stream_position(t->stream);
        if(phase==2){
            capture(a,"tmp/mse-red.png");pause_sent=g_get_monotonic_time();page_button(t);
        }else{
            component_capture(a,t,"tmp/component-red.png");
            stream_set_muted(t->stream,FALSE);
        }
        break;
    case 2:
        g_assert_false(stream_playing(t->stream));g_assert_cmpint(stream_position(t->stream),==,paused_pts);
        g_assert_true(g_str_has_prefix(d->title,"paused:mp4:1:1:1:1:0:0:0:0:"));
        page_button(t);break;
    case 3:case 11:
        g_assert_true(stream_playing(t->stream));g_assert_true(stream_muted(t->stream));
        g_assert_cmpint(stream_position(t->stream)-first_pts,>,750000);
        g_assert_true(g_str_has_prefix(d->title,phase==4?"playing:mp4:1:2:2:1:0:0:0:1:":"playing:webm:1:1:1:0:0:0:2:1:"));
        g_assert_cmpint(g_ascii_strtoll(strrchr(d->title,':')+1,NULL,10),>,950);
        verify_frame(t,0);
        if(phase==4)capture(a,"tmp/mse-blue.png");else{
            component_capture(a,t,"tmp/component-blue.png");
            navigate(t,"about:blank",TRUE);
        }
        break;
    case 4:
        g_assert_nonnull(t->stream);g_assert_false(stream_playing(t->stream));
        g_assert_true(g_str_has_prefix(d->title,"ended:mp4:1:2:2:2:0:0:0:"));
        activate(t,d->buffered_video);break;
    case 5:
        g_assert_true(g_str_has_prefix(d->title,"playing:mp4:1:3:3:2:1:1:0:"));
        g_assert_true(stream_playing(t->stream));verify_frame(t,2);
        navigate(t,second,TRUE);break;
    case 6:{
        g_assert_cmpuint(d->origin.document_id,!=,original_id);
        g_assert_null(t->stream);g_assert_null(t->clip);g_assert_null(d->buffered_clip);
        g_assert_cmpstr(d->title,==,"Segment lab");
        g_assert_cmpuint(d->controls->len,==,2);
        Node *button=g_ptr_array_index(d->controls,1);g_assert_true(tag(button,"button"));
        activate(t,button);break;
    }
    case 7:
        g_assert_true(g_str_has_prefix(d->title,"ready:webm:"));g_assert_nonnull(d->buffered_clip);
        g_assert_true(!!d->buffered_audio==dual);
        g_assert_cmpstr(d->buffered_type,==,"video/webm");g_assert_null(t->stream);g_assert_null(t->clip);
        component_capture(a,t,"tmp/component-ready.png");
        page_button(t);break;
    case 9:
        g_assert_false(stream_muted(t->stream));
        g_assert_true(g_str_has_prefix(d->title,"playing:webm:1:1:1:0:0:0:1:"));
        stream_set_muted(t->stream,TRUE);break;
    case 10:
        g_assert_true(stream_muted(t->stream));
        g_assert_true(g_str_has_prefix(d->title,"playing:webm:1:1:1:0:0:0:2:"));break;
    case 12:
        g_assert_cmpstr(d->url,==,"about:blank");g_assert_null(t->stream);
        g_assert_null(t->clip);g_assert_null(d->buffered_clip);g_assert_null(d->buffered_audio);g_assert_null(d->session);
        passed=TRUE;gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
#ifndef LILT_TRIAL_GTK
int main(int argc,char **argv){
    g_assert_cmpint(argc,==,4);dual=!strcmp(argv[3],"dual");g_assert_cmpstr(g_getenv("SDL_AUDIODRIVER"),==,"dummy");
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":100");
    char *first=navigation_url(NULL,argv[1]);second=navigation_url(NULL,argv[2]);
    g_assert_true(g_str_has_prefix(first,"file:///"));g_assert_true(g_str_has_prefix(second,"file:///"));
    lilt_backend=FORCE_CPU;enable_local_scripts=TRUE;
    g_timeout_add(80,drive,NULL);browser(1,argv,first);g_free(first);g_free(second);
    return passed?0:1;
}
#endif
