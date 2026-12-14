/* Optional public diagnostic: run on an isolated Xvfb only.
 * Exit status reports collection, NOT site support.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int ticks=0;static gboolean passed=FALSE;
static gboolean check_preview(gpointer unused){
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

    if(++ticks>150){gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    static int phase=0;
    Tab *t=current(a);if(!t||t->cancel||!t->doc||!t->cache)return G_SOURCE_CONTINUE;
    Document *d=t->doc;
    if(!phase||phase==4){
        unsigned videos=0,search=0,results=0,plays=0;
        Node *target=NULL;
        for(guint i=0;i<d->nodes->len;i++){
            Node *n=g_ptr_array_index(d->nodes,i);if(!n->name||n->text)continue;
            if(tag(n,"video")){videos++;if(!phase&&n->w>0&&n->h>0)target=n;}
            if(tag(n,"button")&&!g_ascii_strcasecmp(attr(n,"aria-label"),"Play"))plays++;
            if(tag(n,"input")&&(!strcmp(attr(n,"name"),"search_query")||!g_ascii_strcasecmp(attr(n,"type"),"search"))){
                search++;
                g_print("Search control %.1fx%.1f nesting:",n->w,n->h);
                for(Node *q=n;q;q=q->parent)g_print(" %s(%d)",q->name,q->style.display);
                g_print("\n");
            }
            if(tag(n,"a")&&strstr(attr(n,"href"),"/watch?")&&n->w>0&&n->h>0)results++;
        }
        g_print("%s scripts=%d controls=%u videos=%u play-buttons=%u search-fields=%u visible-watch-links=%u document-links=%u\n",
            phase?"search":"watch",d->script_status,d->controls->len,videos,plays,search,results,d->links->len);
        if(!phase){
            if(!target&&d->links->len==0&&d->controls->len==0){
                GdkEventButton e={.type=GDK_BUTTON_PRESS,.button=1,.x=gtk_widget_get_allocated_width(t->view)/2.0,.y=gtk_widget_get_allocated_height(t->view)/2.0};
                g_print("No linked target. Empty viewport center click handled=%d\n",click(t->view,&e,t));
            }else if(target)activate_field(t,target);
        }
    }
    g_print("phase=%d stream=%d clock_us=%"G_GINT64_FORMAT" playing=%d\n",phase,!!t->stream,stream_position(t->stream),stream_playing(t->stream));
    if(phase==3)gtk_notebook_set_current_page(GTK_NOTEBOOK(a->book),1);
    if(phase++==5){passed=TRUE;gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;}
    return G_SOURCE_CONTINUE;
}
int main(int argc,char **argv){
    g_assert_cmpstr(g_getenv("LILT_ISOLATED_SMOKE"),==,"1");
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":100");
    g_assert_cmpstr(g_getenv("SDL_AUDIODRIVER"),==,"dummy");
    const char *urls[]={"https://www.youtube.com/watch?v=aqz-KE-bpKQ","https://www.youtube.com/results?search_query=Big+Buck+Bunny"};
    lilt_backend=FORCE_CPU;enable_local_scripts=FALSE;
    g_timeout_add(600,check_preview,NULL);browser_tabs(argc,argv,urls,2,FALSE);
    return passed?0:1;
}
