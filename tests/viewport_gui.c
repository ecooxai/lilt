/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int phase=0,ticks=0;static gboolean passed=FALSE;

#include <stdio.h>
static unsigned threshold_count,resize_count,dpr_count,settled;
static guint64 initial;
static void inspect(Tab *t){
    int w=gtk_widget_get_allocated_width(t->view),h=gtk_widget_get_allocated_height(t->view);
    g_assert_cmpuint(t->doc->origin.document_id,==,initial);
    g_assert_true(gtk_widget_get_mapped(t->view));
    g_assert_true(t->view==t->cpu);
    g_assert_false(t->doc->script_hidden);
    g_assert_cmpint(t->doc->script_errors,==,0);
    g_assert_cmpint(t->doc->script_status,==,1);
    g_assert_nonnull(t->doc->session);
    g_assert_cmpint(t->doc->viewport_w,==,(int)floor(w/t->zoom));
    g_assert_cmpint(t->doc->viewport_h,==,(int)floor(h/t->zoom));
    int width,height,dpr,wide;
    g_assert_cmpint(sscanf(t->doc->title,"V %d %d %d %d %u %u %u",&width,&height,&dpr,&wide,
                            &resize_count,&threshold_count,&dpr_count),==,7);
    g_assert_cmpint(width,==,t->doc->viewport_w);g_assert_cmpint(height,==,t->doc->viewport_h);
    g_assert_cmpint(dpr,==,(int)viewport_scale(t));
    g_assert_cmpint(wide,==,width>=1000);
    cairo_surface_t *image=cairo_image_surface_create(CAIRO_FORMAT_RGB24,w,h);
    cairo_t *cr=cairo_create(image);page_draw(t,cr,w,h);cairo_destroy(cr);cairo_surface_flush(image);
    int stride=cairo_image_surface_get_stride(image);
    const unsigned char *bytes=cairo_image_surface_get_data(image);
    uint32_t rgb=0;memcpy(&rgb,bytes+10*stride+10*4,4);
    g_assert_cmpuint(rgb&0xffffff,==,wide?0x00ff00:0x0000ff);
    memcpy(&rgb,bytes+44*stride+10*4,4);
    g_assert_cmpuint(rgb&0xffffff,==,dpr>=1050?0xffff00:0xff0000);
    cairo_surface_destroy(image);g_print("step=%d %s\n",phase,t->doc->title);
}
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
    if(++ticks>180){g_printerr("Timeout at %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    Tab *t=current(a);if(!t||t->cancel||!t->cache||!t->doc)return G_SOURCE_CONTINUE;
    if(t->script_io||t->resize_timer||scripts_need_resize(t->doc)){settled=0;return G_SOURCE_CONTINUE;}
    if(++settled<3)return G_SOURCE_CONTINUE;
    settled=0;
    if(!phase)initial=t->doc->origin.document_id;
    static unsigned first,previous,changes;
    if(phase<5)inspect(t);
    switch(phase++){
    case 0:
        g_assert_cmpint(t->doc->viewport_w,>,1000);
        first=threshold_count;previous=resize_count;
        gtk_window_resize(GTK_WINDOW(a->window),850,700);break;
    case 1:
        g_assert_cmpint(t->doc->viewport_w,<,1000);
        g_assert_cmpuint(threshold_count,==,first+1);
        g_assert_cmpuint(resize_count,>,previous);previous=resize_count;
        gtk_window_resize(GTK_WINDOW(a->window),900,650);break;
    case 2:
        g_assert_cmpuint(threshold_count,==,first+1);
        g_assert_cmpuint(resize_count,>,previous);previous=resize_count;
        changes=dpr_count;zoom(t,1);break;
    case 3:
        g_assert_cmpuint(dpr_count,==,changes+1);
        g_assert_cmpuint(resize_count,>,previous);previous=resize_count;
        invalidate(t);gtk_widget_queue_draw(t->view);break;
    case 4:
        g_assert_cmpuint(resize_count,==,previous);
        g_assert_cmpuint(dpr_count,==,changes+1);
        /* Schedule a real layout change, then revoke it by navigating. */
        t->doc->viewport_w-=37;schedule_script(t);g_assert_cmpuint(t->resize_timer,!=,0);
        navigate(t,"about:home",TRUE);g_assert_cmpuint(t->resize_timer,==,0);break;
    case 5:
        g_assert_cmpuint(t->doc->origin.document_id,!=,initial);
        g_assert_null(t->doc->session);g_assert_false(g_str_has_prefix(t->doc->title,"V "));
        passed=TRUE;gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
int main(int argc,char **argv){
    g_assert_cmpint(argc,==,2);
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":100");
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":0");
    g_assert_true(engine_override(argv[1]));
    lilt_backend=FORCE_CPU;enable_local_scripts=TRUE;
    char *url=navigation_url(NULL,"tests/viewport.html");g_assert_true(g_str_has_prefix(url,"file:///"));
    g_timeout_add(75,drive,NULL);browser(1,argv,url);g_free(url);
    if(passed)g_print("PASS %s GTK resized viewport, media change, zoom, 10 pixels, cleanup\n",argv[1]);
    return passed?0:1;
}
