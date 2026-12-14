/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int phase=0,ticks=0;static gboolean passed=FALSE;

#include <stdio.h>
static int settled,scroll;
static guint64 initial;
static unsigned int previous;
static Node *by_id(Tab *t,const char *key){
    for(guint i=0;i<t->doc->nodes->len;i++){
        Node *n=g_ptr_array_index(t->doc->nodes,i);
        if(!strcmp(attr(n,"id"),key))return n;
    }
    return NULL;
}
typedef struct {int clicks,changes,cross,scrolls,visible,hit,cw,ch,ready;} Snapshot;
static Snapshot expect[]={
    {0,1,1,0,0,0,240,100,0},
    {0,1,2,1,1,250,240,100,0},
    {0,1,2,2,1,250,240,100,0},
    {0,1,3,3,1,625,240,100,1},
    {1,2,3,3,1,625,300,100,1},
    {2,3,4,3,0,0,0,0,1},
    {3,4,5,3,1,625,300,100,1},
    {4,4,5,3,1,625,300,100,1},
    {4,4,5,4,1,625,300,100,1},
    {4,4,5,4,1,625,300,100,1}
};
static void inspect(Tab *t){
    g_assert_cmpuint(t->doc->origin.document_id,==,initial);
    g_assert_true(t->view==t->cpu&&gtk_widget_get_mapped(t->view));
    g_print("phase=%d title=[%s] status=%d errors=%u scroll=%.1f\n",phase,t->doc->title,
            t->doc->script_status,t->doc->script_errors,t->doc->scroll_y);
    g_assert_cmpint(t->doc->script_status,==,1);g_assert_cmpint(t->doc->script_errors,==,0);
    g_assert_nonnull(t->doc->session);g_assert_false(t->doc->script_hidden);
    Snapshot actual={0},expected=expect[phase];
    int top,sy;
    g_assert_cmpint(sscanf(t->doc->title,"L %d %d %d %d %d %d %d %d %d %d %d",
                    &actual.clicks,&actual.changes,&actual.cross,&actual.scrolls,&actual.visible,
                    &actual.hit,&actual.cw,&actual.ch,&sy,&top,&actual.ready),==,11);
    g_assert_cmpint(actual.clicks,==,expected.clicks);g_assert_cmpint(actual.changes,==,expected.changes);
    g_assert_cmpint(actual.cross,==,expected.cross);g_assert_cmpint(actual.scrolls,==,expected.scrolls);
    g_assert_cmpint(actual.visible,==,expected.visible);g_assert_cmpint(actual.hit,==,expected.hit);
    g_assert_cmpint(actual.cw,==,expected.cw);g_assert_cmpint(actual.ch,==,expected.ch);
    g_assert_cmpint(actual.ready,==,expected.ready);g_assert_cmpint(sy,==,scroll);
    g_assert_cmpint(top,==,phase==5?0:980-scroll);
    Node *box=by_id(t,"stage");g_assert_nonnull(box);g_assert_cmpint(box->laid_out,==,phase!=5);
    if(phase>=1&&phase<=7&&phase!=5){
        int w=gtk_widget_get_allocated_width(t->view),h=gtk_widget_get_allocated_height(t->view);
        cairo_surface_t *image=cairo_image_surface_create(CAIRO_FORMAT_RGB24,w,h);
        cairo_t *cr=cairo_create(image);page_draw(t,cr,w,h);cairo_destroy(cr);cairo_surface_flush(image);
        int stride=cairo_image_surface_get_stride(image);
        uint32_t pixel=0;memcpy(&pixel,cairo_image_surface_get_data(image)+stride*(top+12)+12*4,4);
        g_assert_cmpuint(pixel&0xffffff,==,expected.ready?0x00ff00:0x0000ff);
        cairo_surface_destroy(image);
    }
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
    if(phase<10)inspect(t);
    switch(phase++){
    case 0:
        scroll=980-t->doc->viewport_h+30;g_assert_cmpint(scroll,>,0);
        gtk_adjustment_set_value(t->scroll,scroll);break;
    case 1:scroll+=20;gtk_adjustment_set_value(t->scroll,scroll);break;
    case 2:scroll+=25;gtk_adjustment_set_value(t->scroll,scroll);break;
    case 3:case 4:case 5:case 6:{
        Node *action=by_id(t,"size");g_assert_nonnull(action);g_assert_true(action->scriptable);
        send_action(t,action,SCRIPT_CLICK,NULL);break;
    }
    case 7:
        g_assert_cmpint((int)by_id(t,"stage")->w,==,340);
        scroll=0;gtk_adjustment_set_value(t->scroll,0);break;
    case 8:
        previous=t->doc->script_errors;
        invalidate(t);gtk_widget_queue_draw(t->view);break;
    case 9:
        g_assert_cmpuint(t->doc->script_errors,==,previous);
        gtk_adjustment_set_value(t->scroll,100);
        g_assert_cmpuint(t->resize_timer,>,0);
        navigate(t,"about:home",TRUE);
        g_assert_cmpuint(t->resize_timer,==,0);break;
    case 10:
        g_assert_null(t->doc->session);
        g_assert_cmpuint(t->doc->origin.document_id,!=,initial);
        g_assert_false(g_str_has_prefix(t->doc->title,"L "));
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
    char *url=navigation_url(NULL,"tests/geometry.html");g_assert_true(g_str_has_prefix(url,"file:///"));
    g_timeout_add(75,drive,NULL);browser(1,argv,url);g_free(url);
    if(passed)g_print("PASS %s GTK layout feedback: 10 states, 6 pixels, 5 intersections, 4 resizes, 4 scrolls and cleanup\n",argv[1]);
    return passed?0:1;
}
