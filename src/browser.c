#include "lilt.h"
#include "document_loader.h"
#include "page_source.h"
#include <stdio.h>
#include "identity.h"
#include "js_choice.h"
#include "controls.h"
#include "script_action.h"
#include "record.h"
#include "compositor.h"
#include <math.h>
#include <string.h>
#ifdef LILT_MEDIA
#include "media/media.h"
#include "media/grant.h"
#include "media/player.h"
#include "stream.h"
#include "media/dual/dual.h"
#include "media/mse/mse.h"
#endif

typedef struct {
    GtkWidget *window,*address,*back,*next,*book,*status,*spinner,*zoomlabel,*device;
    GtkCssProvider *theme;
    GtkWidget *more_button,*first_action,*record_action;
    GtkWidget *record_button,*console_bar,*console_text,*console_count;
    Recorder *recording;
#ifdef LILT_MEDIA
    GtkWidget *virtual_badge;
#endif
    gboolean alive,minimized;
    int opening;
} App;
typedef struct {
    Node *node;unsigned event;char *value;
    ScriptPlayback media;
} PendingAction;
typedef struct {
    App *app;
    GtkWidget *panel,*view,*caption,*stack,*cpu,*gl,*editor,*overlay;
    Node *editing,*focused;
    GtkWidget *findbar,*findbox,*tally;
    gboolean find_reveal;
    double positions[128],initial_scroll;
    gboolean restore_scroll;
    gboolean redraw,softgl;
    char *renderer;
    GtkAdjustment *scroll;
    char *url,*message;
    GPtrArray *history;
    int index;
    int w,h;
    double zoom;
    Document *doc;
    cairo_surface_t *cache;
    GCancellable *cancel,*clip,*script_io;
    PendingAction actions[32];guint action_count;
    gboolean changed;
    Recorder *record;
#ifdef LILT_MEDIA
    Stream *stream;
    LiltGrant grant;
    guint64 doc_id;
    gulong input_watch;
    Node *movie;
    ScriptPlayback last_playback;
#endif
    gboolean closed,hot,worker_ended;
    int refs,opening;
    guint refresh_hook,redirects,script_timer,resize_timer;
    char *automatic_target;
} Tab;
typedef struct {char *url,*automatic_target;guint delay;gboolean add,initially_hidden;Document *doc;int status,width,height;unsigned scale;} Job;
static Tab *current(App *a){
    int i=gtk_notebook_get_current_page(GTK_NOTEBOOK(a->book));
    GtkWidget *panel=gtk_notebook_get_nth_page(GTK_NOTEBOOK(a->book),i);
    return panel?g_object_get_data(G_OBJECT(panel),"tab"):NULL;
}
static void invalidate(Tab *t){
    t->redraw=TRUE;
    if(t->cache){cairo_surface_destroy(t->cache);t->cache=NULL;}
}
static void clear_actions(Tab *t){
    while(t->action_count)g_free(t->actions[--t->action_count].value);
}
static void unref_tab(Tab *t){
    if(--t->refs)return;
    clear_actions(t);invalidate(t);free_document(t->doc);g_clear_object(&t->cancel);g_ptr_array_unref(t->history);
    g_free(t->url);g_free(t->message);g_free(t->renderer);g_free(t);
}
static void dismiss_field(Tab *t);
static void cancel_clip(Tab *t){
#ifdef LILT_MEDIA
    if(t->stream){
        stream_close(t->stream);t->stream=NULL;t->movie=NULL;t->last_playback=(ScriptPlayback){0};
        if(!t->closed){t->redraw=TRUE;gtk_widget_queue_draw(t->view);}
    }
#endif
    if(t->clip)g_cancellable_cancel(t->clip);
    g_clear_object(&t->clip);
}
static void stop_refresh(Tab *t){
    if(t->refresh_hook)g_source_remove(t->refresh_hook);
    t->refresh_hook=0;g_clear_pointer(&t->automatic_target,g_free);
}
static void schedule_script(Tab *t);
static void cancel_resize_timer(Tab *t){
    if(t->resize_timer){guint id=t->resize_timer;t->resize_timer=0;g_source_remove(id);}
}
static void cancel_script_timer(Tab *t){
    if(t->script_timer){guint id=t->script_timer;t->script_timer=0;g_source_remove(id);}
}
#ifdef LILT_MEDIA
static void input_badge(Tab *t);
static guint checked_sources(Tab *t);
#endif
static void cancel_tab(Tab *t){
#ifdef LILT_MEDIA
    lilt_grant_revoke(&t->grant);t->doc_id=0;
#endif
    stop_refresh(t);
    cancel_resize_timer(t);cancel_script_timer(t);
    if(t->script_io)g_cancellable_cancel(t->script_io);
    g_clear_object(&t->script_io);clear_actions(t);
    scripts_close(t->doc);
    if(t->record)record_stop(t->record);
    cancel_clip(t);
    if(t->cancel)g_cancellable_cancel(t->cancel);
    g_clear_object(&t->cancel);
}
static void status(Tab *t,const char *msg){
    if(!t->closed&&current(t->app)==t)
        gtk_label_set_text(GTK_LABEL(t->app->status),msg?msg:"");
}
static void end_page_actions(Tab *t){
    cancel_resize_timer(t);cancel_script_timer(t);clear_actions(t);
    scripts_close(t->doc);
    if(t->doc){
        t->doc->media_action=0;t->doc->media_seek_us=0;
        if(t->doc->buffered_video||t->doc->feed)cancel_clip(t);
    }
#ifdef LILT_MEDIA
    lilt_grant_revoke(&t->grant);input_badge(t);
#endif
}
/* Observe an idle helper's expiry even if no further user action occurs. A
 * worker may normally exit just after sending its last permitted frame. The
 * cancellable bounded action completion owns revocation in that race. */
static void worker_exited(GObject *source,GAsyncResult *result,gpointer data){
    Tab *t=data;
    g_subprocess_wait_finish(G_SUBPROCESS(source),result,NULL);
    if(!t->closed&&t->app->alive&&scripts_worker(t->doc)==G_SUBPROCESS(source)){
        t->worker_ended=TRUE;
        if(!t->script_io){
            end_page_actions(t);
            invalidate(t);gtk_widget_queue_draw(t->view);
            g_free(t->message);t->message=g_strdup("Page script stopped. Reload to retry.");
            status(t,t->message);
        }
    }
    unref_tab(t);
}
static void refresh_console(Tab *t){
    App *a=t->app;
    if(!a->console_bar||!gtk_widget_get_visible(a->console_bar)||current(a)!=t)return;
    Document *d=t->doc;
    GString *lines=g_string_new(NULL);
    if(d)for(guint i=0;i<d->log.count;i++){
        if(i)g_string_append_c(lines,'\n');
        g_string_append(lines,d->log.lines[i]);
    }
    if(!lines->len)g_string_append(lines,"No messages from this page.");
    gtk_label_set_text(GTK_LABEL(a->console_text),lines->str);g_string_free(lines,TRUE);
    char label[96];g_snprintf(label,sizeof label,"%u of %u lines   ·   %u uncaught",
                             d?d->log.count:0,SCRIPT_LINES,d?d->script_errors:0);
    gtk_label_set_text(GTK_LABEL(a->console_count),label);
}
static void toggle_console(Tab *t){
    App *a=t->app;
    if(gtk_widget_get_visible(a->console_bar)){
        gtk_widget_hide(a->console_bar);
        gtk_label_set_text(GTK_LABEL(a->console_text),"");
    }else{gtk_widget_show(a->console_bar);refresh_console(t);}
}
static void hide_console(GtkButton *button,gpointer data){
    (void)button;App *a=data;Tab *t=current(a);
    if(t&&gtk_widget_get_visible(a->console_bar))toggle_console(t);
}
static void build_console(App *a,GtkWidget *box){
    GtkWidget *bar=a->console_bar=gtk_box_new(GTK_ORIENTATION_VERTICAL,2);
    GtkWidget *row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    GtkWidget *head=gtk_label_new("Page log   ·   Site-provided text");
    gtk_widget_set_margin_start(head,12);
    gtk_box_pack_start(GTK_BOX(row),head,FALSE,FALSE,0);
    a->console_count=gtk_label_new("");
    gtk_box_pack_start(GTK_BOX(row),a->console_count,FALSE,FALSE,6);
    GtkWidget *close=gtk_button_new_with_label("Close   Ctrl+Shift+J");
    gtk_button_set_relief(GTK_BUTTON(close),GTK_RELIEF_NONE);
    g_signal_connect(close,"clicked",G_CALLBACK(hide_console),a);
    gtk_box_pack_end(GTK_BOX(row),close,FALSE,FALSE,6);
    gtk_box_pack_start(GTK_BOX(bar),row,FALSE,FALSE,0);
    /* Eight bounded lines: no nested scrolling surface or editable input. */
    a->console_text=gtk_label_new("");
    GtkLabel *label=GTK_LABEL(a->console_text);
    gtk_label_set_xalign(label,0);gtk_label_set_yalign(label,0);
    gtk_label_set_selectable(label,TRUE);gtk_label_set_ellipsize(label,PANGO_ELLIPSIZE_END);
    gtk_label_set_max_width_chars(label,100);gtk_widget_set_margin_start(a->console_text,12);
    gtk_widget_set_margin_end(a->console_text,12);gtk_widget_set_size_request(a->console_text,-1,144);
    PangoAttrList *style=pango_attr_list_new();
    pango_attr_list_insert(style,pango_attr_family_new("Monospace"));
    gtk_label_set_attributes(label,style);pango_attr_list_unref(style);
    gtk_box_pack_start(GTK_BOX(bar),a->console_text,FALSE,FALSE,2);
    gtk_box_pack_start(GTK_BOX(box),bar,FALSE,FALSE,0);
    gtk_widget_show_all(bar);gtk_widget_hide(bar);gtk_widget_set_no_show_all(bar,TRUE);
}
static void sync_tab(Tab *t){
    App *a=t->app;
    if(t->closed)return;
    const char *title=t->doc&&*t->doc->title?t->doc->title:t->url;
    gtk_label_set_text(GTK_LABEL(t->caption),title?title:"New tab");
    if(current(a)!=t)return;
    refresh_console(t);
    char *caption=g_strdup_printf("%s  ·  Lilt",title?title:"");
    gtk_window_set_title(GTK_WINDOW(a->window),caption);g_free(caption);
    gtk_entry_set_text(GTK_ENTRY(a->address),t->url?t->url:"");
    gtk_editable_set_position(GTK_EDITABLE(a->address),0);
    gtk_widget_set_sensitive(a->back,t->index>0);
    gtk_widget_set_sensitive(a->next,t->index+1<(int)t->history->len);
    char zoom[32];g_snprintf(zoom,sizeof zoom,"%d%%",(int)round(100*t->zoom));
    gtk_label_set_text(GTK_LABEL(a->zoomlabel),zoom);
    if(t->cancel)gtk_spinner_start(GTK_SPINNER(a->spinner));else gtk_spinner_stop(GTK_SPINNER(a->spinner));
    const char *device=t->view==t->cpu?"CPU  ·  Cairo":t->softgl?"GL  ·  Software":"GPU  ·  OpenGL";
    gtk_label_set_text(GTK_LABEL(a->device),device);
#ifdef LILT_MEDIA
    input_badge(t);
#endif
    gtk_widget_set_tooltip_text(a->device,t->view==t->cpu?"CPU composition":t->renderer);
    status(t,t->message);
}
static void find_rendered(Tab *t){
    Document *d=t->doc;
    if(!t->findbar||!gtk_widget_get_visible(t->findbar)||!d)return;
    guint count=d->find_y?d->find_y->len:0;
    char label[48];
    if(!count)g_strlcpy(label,d->find_pattern?"No matches":"",sizeof label);
    else{
        if(d->find_active>=count)d->find_active=0;
        g_snprintf(label,sizeof label,"%u / %u%s",d->find_active+1,count,count==LILT_MATCH_LIMIT?"+":"");
        if(t->find_reveal){
            double top=g_array_index(d->find_y,double,d->find_active);
            double now=gtk_adjustment_get_value(t->scroll);
            if(top<now+10||top>now+t->h-32)
                gtk_adjustment_set_value(t->scroll,MAX(0.,top-t->h*.36));
        }
    }
    gtk_label_set_text(GTK_LABEL(t->tally),label);t->find_reveal=FALSE;
}
static void find_changed(GtkEditable *widget,gpointer data){
    Tab *t=data;
    if(t->closed||!t->doc)return;
    find_start(t->doc,gtk_entry_get_text(GTK_ENTRY(widget)));t->find_reveal=TRUE;
    invalidate(t);gtk_widget_queue_draw(t->view);
}
static void find_toggle(Tab *t,gboolean show){
    if(!t||!t->findbar||t->closed)return;
    if(show){
        dismiss_field(t);t->focused=NULL;
        gtk_widget_show(t->findbar);
        gtk_widget_grab_focus(t->findbox);
        gtk_editable_select_region(GTK_EDITABLE(t->findbox),0,-1);
    }else{
        gtk_widget_hide(t->findbar);gtk_entry_set_text(GTK_ENTRY(t->findbox),"");
        gtk_label_set_text(GTK_LABEL(t->tally),"");
        gtk_widget_grab_focus(t->view);
    }
}
static void find_step(Tab *t,int offset){
    if(!t->findbar||!gtk_widget_get_visible(t->findbar)){find_toggle(t,TRUE);return;}
    if(!t->doc||!t->doc->find_y||!t->doc->find_y->len)return;
    guint count=t->doc->find_y->len;
    t->doc->find_active=(t->doc->find_active+count+offset)%count;t->find_reveal=TRUE;
    invalidate(t);gtk_widget_queue_draw(t->view);
}
static void find_prev_button(GtkButton *b,gpointer data){(void)b;find_step(data,-1);}
static void find_next_button(GtkButton *b,gpointer data){(void)b;find_step(data,1);}
static void find_close_button(GtkButton *b,gpointer data){(void)b;find_toggle(data,FALSE);}
static void find_toolbar(GtkButton *b,gpointer data){(void)b;find_toggle(current(data),TRUE);}
static void save_scroll(Tab *t){
    if(t->doc&&t->index>=0&&t->index<128)t->positions[t->index]=gtk_adjustment_get_value(t->scroll);
}
static void navigate(Tab *t,const char *url,gboolean add);
static gboolean follow_refresh(gpointer ptr){
    Tab *t=ptr;
    t->refresh_hook=0;
    char *target=g_steal_pointer(&t->automatic_target);
    if(!t->closed&&!t->cancel&&!t->editor&&!t->record&&target&&t->index>=0&&t->redirects<4){
        int depth=(int)t->redirects+1;
        t->positions[t->index]=0;
        g_free(g_ptr_array_index(t->history,t->index));
        g_ptr_array_index(t->history,t->index)=g_strdup(target);
        navigate(t,target,FALSE);t->redirects=(guint)depth;
    }
    g_free(target);
    return G_SOURCE_REMOVE;
}
static void release_job(gpointer p){Job *j=p;free_document(j->doc);g_free(j->url);g_free(j->automatic_target);g_free(j);}
#ifndef LILT_TRIAL_GTK
static Response *open_navigation(PageSource *p,const char *url,GCancellable *cancel,GError **err){
    return page_open(p,url,cancel,err);
}
static void page_scripts(PageSource *p,Document *d,GCancellable *cancel){
    (void)p;
    run_gui_scripts(d,cancel);
}
#endif
static void run_job(GTask *task,gpointer origin,gpointer data,GCancellable *cancel){
    (void)origin;Job *j=data;
    /* Synchronous libsoup HTTP/2 still dispatches through the thread-default
     * context. Never let GTK dispatch a worker's transport sources. */
    GMainContext *io=g_main_context_new();
    g_main_context_push_thread_default(io);
    engine_begin();ua_begin();GError *err=NULL;PageSource page={0};
    Response *r=open_navigation(&page,j->url,cancel,&err);
    if(r&&!g_cancellable_is_cancelled(cancel)){
        j->status=(int)r->status;j->doc=document_load(r,cancel,&err);
        if(j->doc&&!g_cancellable_is_cancelled(cancel)){
            if(r->status==200)j->automatic_target=document_refresh(j->doc,r->refresh,&j->delay);
            if(!j->automatic_target||j->delay>0)page_resources(&page,j->doc,cancel);
            j->doc->viewport_w=j->width;j->doc->viewport_h=j->height;j->doc->viewport_scale=j->scale;
            j->doc->script_hidden=j->initially_hidden;
            if(!g_cancellable_is_cancelled(cancel))page_scripts(&page,j->doc,cancel);
        }
    }
    page_close(&page);
    ua_end();engine_end();
    g_main_context_pop_thread_default(io);g_main_context_unref(io);
    if(err)g_task_return_error(task,err);
    else g_task_return_boolean(task,j->doc!=NULL);
}
static void finish_job(GObject *src,GAsyncResult *res,gpointer data){
    (void)src;GTask *task=G_TASK(res);Tab *t=data;
    if(!t->closed && t->cancel==g_task_get_cancellable(task)){
        Job *j=g_task_get_task_data(task);GError *err=NULL;
        gboolean ok=g_task_propagate_boolean(task,&err);
        g_clear_object(&t->cancel);g_clear_pointer(&t->message,g_free);
        free_document(t->doc);t->doc=NULL;invalidate(t);
        if(ok&&j->doc){
            t->doc=j->doc;j->doc=NULL;
            t->worker_ended=FALSE;
            GSubprocess *worker=scripts_worker(t->doc);
            if(worker){t->refs++;g_subprocess_wait_async(worker,NULL,worker_exited,t);}
#ifdef LILT_MEDIA
            t->doc_id=t->doc->origin.document_id;
#endif
            g_free(t->url);t->url=g_strdup(t->doc->url);
            t->message=g_strdup_printf("%s%d  ·  %u nodes  ·  %d images%s",
                g_str_has_prefix(t->url,"http")?"HTTP ":"Local ",j->status,t->doc->nodes->len,t->doc->image_count,
                t->doc->truncated?"  ·  Document limited":t->doc->script_errors?"  ·  Local script errors":t->doc->script_status>0?"  ·  Local script":t->doc->script_status<0?"  ·  Script skipped or failed":"");
        }else{
            char *message=g_markup_escape_text(err?err->message:"No response",-1);
            char *html=g_strdup_printf("<title>Could not load</title><body style='font-family:sans; margin:60px;color:#153e3c'>"
                "<h1>Could not open the page</h1><p>%s</p><p>Check the address or reload.</p></body>",message);
            t->doc=parse_document(t->url,html,strlen(html));
            t->message=g_strdup("Load failed");g_free(message);g_free(html);
        }
        g_clear_error(&err);
        if(j->add){
            if(t->index+1<(int)t->history->len)g_ptr_array_set_size(t->history,t->index+1);
            if(t->history->len>=128){
                g_ptr_array_remove_index(t->history,0);
                memmove(t->positions,t->positions+1,127*sizeof(double));
            }
            g_ptr_array_add(t->history,g_strdup(t->url));t->index=(int)t->history->len-1;
            t->positions[t->index]=0;
        }
        t->restore_scroll=TRUE;
        t->initial_scroll=t->index<0?0:t->positions[t->index];
        gtk_adjustment_set_value(t->scroll,0);
        if(ok&&j->automatic_target&&t->redirects<4){
            t->automatic_target=g_steal_pointer(&j->automatic_target);
            t->refresh_hook=g_timeout_add(MAX(100u,j->delay*1000),follow_refresh,t);
            char *msg=g_strdup_printf("%s  ·  Redirecting  ·  Esc to cancel",t->message);
            g_free(t->message);t->message=msg;
        }
        sync_tab(t);
        schedule_script(t);
        if(t->opening){
            const char *expected[]={"YouTube","ChatGPT","Google"};
            const char *label=gtk_label_get_text(GTK_LABEL(t->caption));
            const char *kind=strstr(label,expected[t->opening-1])?expected[t->opening-1]:
                strstr(label,"Just a moment")?"challenge":!ok?"failed":"other";
            g_print("preview tab=%d notebook=%d index=%d http=%d title=%s scripts=%d nodes=%u\n",
                t->opening,gtk_notebook_get_n_pages(GTK_NOTEBOOK(t->app->book)),
                gtk_notebook_page_num(GTK_NOTEBOOK(t->app->book),t->panel)+1,j->status,kind,
                t->doc?t->doc->script_status:0,t->doc?t->doc->nodes->len:0);
            fflush(stdout);t->opening=0;
        }
        gtk_widget_queue_draw(t->view);
    }
    unref_tab(t);
}
static unsigned viewport_scale(const Tab *t){
    return (unsigned)CLAMP(lround(t->zoom*gtk_widget_get_scale_factor(t->view)*1000),100,32000);
}
static void navigate(Tab *t,const char *url,gboolean add){
    if(!t||!url||!*url)return;
    Job *j=g_new0(Job,1);j->url=g_strdup(url);j->add=add;
    j->initially_hidden=t->app->minimized||current(t->app)!=t;
    if(add)save_scroll(t);
    if(t->findbar&&gtk_widget_get_visible(t->findbar))find_toggle(t,FALSE);
    /* Start classic scripts with the actual page area, not a hard-coded
     * desktop guess. Unmapped notebook pages may inherit the visible
     * stack's geometry until GTK allocates their own content. */
    GtkWidget *viewport=t->stack;
    Tab *active=current(t->app);
    if(gtk_widget_get_allocated_height(viewport)<=1&&active)viewport=active->stack;
    int width=gtk_widget_get_allocated_width(viewport),height=gtk_widget_get_allocated_height(viewport);
    j->width=width>1?MAX(1,(int)floor(width/t->zoom)):800;
    j->height=height>1?MAX(1,(int)floor(height/t->zoom)):600;
    j->scale=viewport_scale(t);
    dismiss_field(t);t->focused=NULL;
    cancel_tab(t);t->opening=t->app->opening;t->redirects=0;
    t->cancel=g_cancellable_new();
    g_free(t->url);t->url=g_strdup(j->url);
    g_free(t->message);t->message=g_strdup("Loading…");
    free_document(t->doc);t->doc=NULL;invalidate(t);
    t->refs++;
    GTask *job=g_task_new(NULL,t->cancel,finish_job,t);
    g_task_set_task_data(job,j,release_job);
    g_task_run_in_thread(job,run_job);g_object_unref(job);
    gtk_widget_queue_draw(t->view);
    sync_tab(t);
}
static void go(App *a,int delta){
    Tab *t=current(a);
    if(!t)return;
    int target=t->index+delta;
    if(target>=0&&target<(int)t->history->len){
        save_scroll(t);t->index=target;navigate(t,g_ptr_array_index(t->history,target),FALSE);
    }
}
static void page_draw(Tab *t,cairo_t *cr,int width,int height){
    cairo_set_source_rgb(cr,1,1,1);cairo_paint(cr);
    if(!t->doc)return;
    int w=MAX(1,(int)floor(width/t->zoom)),h=MAX(1,(int)floor(height/t->zoom));
    unsigned scale=viewport_scale(t);
    if(w!=t->w||h!=t->h||scale!=t->doc->viewport_scale){
        t->w=w;t->h=h;t->doc->viewport_scale=scale;invalidate(t);
    }
    if(!t->cache){
        cairo_rectangle_t rect={0,0,w,LILT_MAX_HEIGHT};
        t->cache=cairo_recording_surface_create(CAIRO_CONTENT_COLOR_ALPHA,&rect);
        cairo_t *ctx=cairo_create(t->cache);
        cairo_font_options_t *opts=cairo_font_options_create();
        cairo_font_options_set_hint_metrics(opts,CAIRO_HINT_METRICS_ON);
        cairo_set_font_options(ctx,opts);cairo_font_options_destroy(opts);
        render(t->doc,ctx,w,h);cairo_destroy(ctx);
        double initial=t->restore_scroll?t->initial_scroll:gtk_adjustment_get_value(t->scroll);
        t->restore_scroll=FALSE;
        gtk_adjustment_configure(t->scroll,initial,0,MAX(h,t->doc->height),36,h*.9,h);
        t->doc->scroll_y=gtk_adjustment_get_value(t->scroll);
        find_rendered(t);
        if(scripts_need_resize(t->doc))schedule_script(t);
    }
    cairo_save(cr);cairo_scale(cr,t->zoom,t->zoom);
    cairo_set_source_surface(cr,t->cache,0,-gtk_adjustment_get_value(t->scroll));
    cairo_paint(cr);
#ifdef LILT_MEDIA
    if(t->stream&&t->movie){
        Node *n=t->movie;
        stream_paint(t->stream,cr,n->x,n->y-gtk_adjustment_get_value(t->scroll),n->w,n->h);
    }
#endif
    if(t->focused&&!t->editor){
        Node *node=t->focused;
        cairo_set_source_rgb(cr,.04,.48,.37);cairo_set_line_width(cr,2.0);
        cairo_rectangle(cr,node->x-3,node->y-gtk_adjustment_get_value(t->scroll)-3,node->w+6,node->h+6);
        cairo_stroke(cr);
    }
    cairo_restore(cr);
}
static gboolean draw_recording(gpointer ptr,cairo_t *cr,int width,int height){
    Tab *t=ptr;
    if(t->closed||!t->app->alive||current(t->app)!=t||!t->doc||t->cancel)return FALSE;
    int w=gtk_widget_get_allocated_width(t->view),h=gtk_widget_get_allocated_height(t->view);
    if(w<2||h<2)return FALSE;
    double scale=MIN(width/(double)w,height/(double)h);
    cairo_set_source_rgb(cr,0,0,0);cairo_paint(cr);
    cairo_translate(cr,(width-w*scale)/2,(height-h*scale)/2);cairo_scale(cr,scale,scale);
    cairo_rectangle(cr,0,0,w,h);cairo_clip(cr);
    page_draw(t,cr,w,h);return TRUE;
}
static void saved_recording(gpointer ptr,guint frames,guint skipped,const char *error){
    Tab *t=ptr;App *a=t->app;
    t->record=NULL;a->recording=NULL;
    if(a->alive){
        gtk_widget_set_sensitive(a->record_button,TRUE);
        gtk_widget_hide(a->record_button);gtk_widget_set_sensitive(a->record_action,TRUE);
        gtk_button_set_label(GTK_BUTTON(a->record_button),"Record");
        gtk_widget_set_tooltip_text(a->record_button,"Record only this page · no microphone or desktop");
        gtk_widget_set_name(a->record_button,"record");
        Tab *visible=current(a);
        if(visible){
            char *msg=error?g_strdup_printf("Recording failed: %s",error):
                g_strdup_printf("WebM saved · %.1f s · %u repeated frames",frames/10.,skipped);
            status(visible,msg);g_free(msg);
        }
    }
    unref_tab(t);
    if(!a->alive)gtk_main_quit();
}
static gboolean begin_recording(Tab *t,const char *filename,GError **err){
    if(!t||!t->doc||t->closed||t->app->recording||t->cancel)return FALSE;
    dismiss_field(t);t->focused=NULL;
    int w=gtk_widget_get_allocated_width(t->view),h=gtk_widget_get_allocated_height(t->view);
    t->record=record_start(filename,w,h,draw_recording,saved_recording,t,err);
    if(!t->record)return FALSE;
    t->refs++;t->app->recording=t->record;
    gtk_widget_set_name(t->app->record_button,"stop-recording");
    gtk_button_set_label(GTK_BUTTON(t->app->record_button),"● Stop");
    gtk_widget_set_tooltip_text(t->app->record_button,"Finish and save this page recording");
    gtk_widget_show(t->app->record_button);gtk_widget_set_sensitive(t->app->record_action,FALSE);
    status(t,"Recording this page only · no audio, camera or desktop · 5 min maximum");
    return TRUE;
}
static void toggle_record(GtkWidget *button,gpointer data){
    App *a=data;Tab *t=current(a);
    if(a->recording){
        record_stop(a->recording);gtk_widget_set_sensitive(button,FALSE);
        gtk_button_set_label(GTK_BUTTON(button),"Saving…");return;
    }
    if(!t||!t->doc||t->cancel){if(t)status(t,"Wait until the page loads before recording.");return;}
    t->refs++;Document *page=t->doc;
    GtkFileChooserNative *dialog=gtk_file_chooser_native_new("Record the visible page only · no desktop or audio",
        GTK_WINDOW(a->window),GTK_FILE_CHOOSER_ACTION_SAVE,"Start recording","Cancel");
    gtk_file_chooser_set_local_only(GTK_FILE_CHOOSER(dialog),TRUE);
    GDateTime *now=g_date_time_new_now_local();
    char *name=g_date_time_format(now,"Lilt-Page-%Y%m%d-%H%M%S.webm");
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog),name);g_date_time_unref(now);g_free(name);
    int response=gtk_native_dialog_run(GTK_NATIVE_DIALOG(dialog));
    if(response==GTK_RESPONSE_ACCEPT&&a->alive&&!t->closed&&page==t->doc&&t==current(a)){
        char *path=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        GError *err=NULL;
        if(!begin_recording(t,path,&err))status(t,err?err->message:"Cannot record the current page.");
        g_clear_error(&err);g_free(path);
    }
    g_object_unref(dialog);unref_tab(t);
}
static gboolean draw(GtkWidget *view,cairo_t *cr,gpointer ptr){
    Tab *t=ptr;page_draw(t,cr,gtk_widget_get_allocated_width(view),gtk_widget_get_allocated_height(view));
    return TRUE;
}
static void zoom(Tab *t,int step){
    if(!t)return;
    t->zoom=step?CLAMP(t->zoom+step*.1,.5,3):1.0;
    invalidate(t);gtk_widget_queue_draw(t->view);sync_tab(t);
}
static void scroll_by(Tab *t,double dy){gtk_adjustment_set_value(t->scroll,gtk_adjustment_get_value(t->scroll)+dy);}
static gboolean wheel(GtkWidget *view,GdkEventScroll *e,gpointer ptr){
    (void)view;Tab *t=ptr;double y=0;
    if(e->direction==GDK_SCROLL_UP)y=-1;
    else if(e->direction==GDK_SCROLL_DOWN)y=1;
    else if(e->direction==GDK_SCROLL_SMOOTH)y=e->delta_y;
    if(e->state&(GDK_CONTROL_MASK|GDK_META_MASK)){if(y)zoom(t,y<0?1:-1);}
    else scroll_by(t,y*64);
    return TRUE;
}
static void send_action(Tab *t,Node *n,unsigned event,const char *value);
static void send_payload(Tab *t,Node *n,unsigned event,const char *value,const ScriptPlayback *media);
static void dismiss_field(Tab *t){
    if(!t||!t->editor)return;
    if(t->changed&&t->editing&&t->editing->scriptable&&!t->closed)
        send_action(t,t->editing,SCRIPT_CHANGE,field_value(t->editing));
    t->changed=FALSE;
    GtkWidget *widget=t->editor;t->editor=NULL;t->editing=NULL;
    gtk_widget_destroy(widget);
    invalidate(t);
    if(!t->closed)gtk_widget_queue_draw(t->view);
}
static gboolean place_field(GtkOverlay *overlay,GtkWidget *widget,GdkRectangle *pos,gpointer ptr){
    (void)overlay;
    Tab *t=ptr;Node *n=t->editing;
    if(!n||widget!=t->editor)return FALSE;
    int width=gtk_widget_get_allocated_width(t->view),height=gtk_widget_get_allocated_height(t->view);
    pos->x=(int)CLAMP(floor(n->x*t->zoom),-8192,8192);
    pos->y=(int)CLAMP(floor((n->y-gtk_adjustment_get_value(t->scroll))*t->zoom),-8192,8192);
    pos->width=CLAMP((int)ceil(n->w*t->zoom),40,MAX(40,width));
    pos->height=CLAMP((int)ceil(n->h*t->zoom),32,MAX(32,height));
    return TRUE;
}
static void value_changed(GObject *widget,gpointer data){
    Tab *t=data;Node *n=t->editing;
    if(!n||t->closed)return;
    if(GTK_IS_ENTRY(widget))field_change(n,gtk_entry_get_text(GTK_ENTRY(widget)));
    if(GTK_IS_TEXT_BUFFER(widget)){
        GtkTextBuffer *buf=GTK_TEXT_BUFFER(widget);
        if(gtk_text_buffer_get_char_count(buf)>4096){status(t,"Text preview limit: 4096 characters.");return;}
        GtkTextIter begin,end;gtk_text_buffer_get_bounds(buf,&begin,&end);
        char *text=gtk_text_buffer_get_text(buf,&begin,&end,FALSE);
        field_change(n,text);g_free(text);
    }
    if(GTK_IS_COMBO_BOX(widget)){
        const char *id=gtk_combo_box_get_active_id(GTK_COMBO_BOX(widget));
        if(id)field_change(n,id);
    }
    if(n->scriptable){
        gboolean select=GTK_IS_COMBO_BOX(widget);
        if(!select)t->changed=TRUE;
        send_action(t,n,select?SCRIPT_SELECT:SCRIPT_INPUT,field_value(n));
    }
}
static void submit_field(Tab *t,Node *which){
    GError *err=NULL;
    char *target=form_target(t->doc,which,&err);
    if(target){navigate(t,target,TRUE);g_free(target);}
    else status(t,err?err->message:"Cannot submit form.");
    g_clear_error(&err);
}
static void submit_entry(GtkEntry *entry,gpointer data){
    (void)entry;Tab *t=data;Node *n=t->editing;
    if(!n)return;
    dismiss_field(t);gtk_widget_grab_focus(t->view);submit_field(t,n);
}
static void start_edit(Tab *t,Node *n){
    dismiss_field(t);Field kind=field_kind(n);
    GtkWidget *widget=NULL;
    if(kind==FIELD_SELECT){
        widget=gtk_combo_box_text_new();guint count=0;
        for(Node *k=n->first;k&&count<256;k=k->next){
            if(!tag(k,"option")||field_has(k,"disabled"))continue;
            char *name=field_label(k);
            gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(widget),field_has(k,"value")?attr(k,"value"):name,name);
            g_free(name);count++;
        }
        gtk_combo_box_set_active_id(GTK_COMBO_BOX(widget),field_value(n));
        g_signal_connect(widget,"changed",G_CALLBACK(value_changed),t);
    }else if(kind==FIELD_AREA){
        widget=gtk_text_view_new();gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(widget),GTK_WRAP_WORD_CHAR);
        GtkTextBuffer *buf=gtk_text_view_get_buffer(GTK_TEXT_VIEW(widget));
        gtk_text_buffer_set_text(buf,field_value(n),-1);
        gtk_text_view_set_editable(GTK_TEXT_VIEW(widget),!field_readonly(n));
        g_signal_connect(buf,"changed",G_CALLBACK(value_changed),t);
    }else{
        widget=gtk_entry_new();
        const char *limit=attr(n,"maxlength");
        int max=*limit?(int)CLAMP(g_ascii_strtoll(limit,NULL,10),1,4096):4096;
        gtk_entry_set_max_length(GTK_ENTRY(widget),max);
        gtk_entry_set_placeholder_text(GTK_ENTRY(widget),attr(n,"placeholder"));
        gtk_entry_set_text(GTK_ENTRY(widget),field_value(n));
        gtk_editable_set_editable(GTK_EDITABLE(widget),!field_readonly(n));
        g_signal_connect(widget,"changed",G_CALLBACK(value_changed),t);
        g_signal_connect(widget,"activate",G_CALLBACK(submit_entry),t);
    }
    t->editing=n;t->editor=widget;
    gtk_overlay_add_overlay(GTK_OVERLAY(t->overlay),widget);gtk_widget_show(widget);gtk_widget_grab_focus(widget);
    status(t,field_readonly(n)?"Read-only":kind==FIELD_AREA?"Editing · Ctrl+Enter submits · Esc returns":"Editing · Esc returns to the page");
}
#ifdef LILT_MEDIA
typedef struct {char *owner,*url,*type;GBytes *bytes,*audio;Node *node;gboolean popup;LiltVideo *opened;} Clip;
/* Report the clock only at ~4 Hz. State transitions bypass the clock
 * throttle, so a quick pause, seek or end is not swallowed by coalescing. */
static void publish_playback(Tab *t,Node *n,ScriptPlayback state){
    if(!n||!n->scriptable||!t->doc||!t->doc->session||t->cancel)return;
    const ScriptPlayback *prev=&t->last_playback;
    if(state.flags==prev->flags&&state.width==prev->width&&state.height==prev->height&&
       state.duration_us==prev->duration_us&&state.pts_us>=prev->pts_us&&state.pts_us-prev->pts_us<240000)return;
    t->last_playback=state;send_payload(t,n,SCRIPT_PLAYBACK,NULL,&state);
}
static void clear_playback(Tab *t){
    if(t->movie&&t->stream)publish_playback(t,t->movie,stream_snapshot(NULL));
}
static void stream_changed(gpointer data,const char *message){
    Tab *t=data;
    if(t->closed||!t->app->alive)return;
    if(message)status(t,message);
    t->redraw=TRUE;
    Node *n=t->movie;
    if(t->stream)publish_playback(t,n,stream_snapshot(t->stream));
    if(!n||t->view!=t->cpu)gtk_widget_queue_draw(t->view);
    else gtk_widget_queue_draw_area(t->view,(int)floor(n->x*t->zoom)-3,
        (int)floor((n->y-gtk_adjustment_get_value(t->scroll))*t->zoom)-3,
        (int)ceil(n->w*t->zoom)+6,(int)ceil(n->h*t->zoom)+6);
}
static void drop_clip(gpointer ptr){
    Clip *clip=ptr;lilt_video_free(clip->opened);g_clear_pointer(&clip->bytes,g_bytes_unref);
    g_clear_pointer(&clip->audio,g_bytes_unref);
    g_free(clip->type);g_free(clip->owner);g_free(clip->url);g_free(clip);
}
/* Launch the isolated packet copier only when playback has been requested.
 * Never parse track codecs on the GTK thread. Revalidate returned framing
 * as a final, bounded stream before giving it to the separate decoder. */
static GBytes *prepare_clip(Clip *clip,GCancellable *cancel,GError **err){
    if(!clip->audio)return g_bytes_ref(clip->bytes);
    g_autoptr(GBytes) joined=lilt_dual_mux(clip->bytes,clip->audio,clip->type,0,cancel,err);
    if(!joined||g_cancellable_set_error_if_cancelled(cancel,err))return NULL;
    LiltMse *parser=lilt_mse_new(clip->type,err);if(!parser)return NULL;
    gsize size;const guint8 *data=g_bytes_get_data(joined,&size);
    GBytes *result=lilt_mse_append(parser,data,size,err)?lilt_mse_end(parser,err):NULL;
    lilt_mse_free(parser);return result;
}
static void read_clip(GTask *task,gpointer source,gpointer data,GCancellable *cancel){
    (void)source;Clip *clip=data;GError *error=NULL;
    GMainContext *io=g_main_context_new();
    g_main_context_push_thread_default(io);
    Response *r=NULL;
    if(clip->bytes){
        GBytes *bytes=prepare_clip(clip,cancel,&error);
        if(bytes){
            r=g_new0(Response,1);r->status=200;r->mime=g_strdup(clip->type);
            r->body=bytes;
        }
    }else{
        ua_begin();r=fetch_clip(clip->owner,clip->url,cancel,&error);ua_end();
    }
    g_main_context_pop_thread_default(io);g_main_context_unref(io);
    if(r&&!clip->popup&&!g_cancellable_is_cancelled(cancel)){
        clip->opened=lilt_video_open(r->body,r->mime,&error);
        if(!clip->opened){free_response(r);r=NULL;}
    }
    if(r)g_task_return_pointer(task,r,(GDestroyNotify)free_response);
    else if(error)g_task_return_error(task,error);
    else g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_FAILED,"Could not load this clip.");
}
static void clip_ready(GObject *source,GAsyncResult *result,gpointer ptr){
    (void)source;Tab *t=ptr;GTask *task=G_TASK(result);
    if(!t->closed&&t->clip==g_task_get_cancellable(task)){
        GError *error=NULL;Response *r=g_task_propagate_pointer(task,&error);
        g_clear_object(&t->clip);
        Clip *clip=g_task_get_task_data(task);
        if(r&&current(t->app)==t&&clip->opened){
            t->movie=clip->node;
            t->stream=stream_new(g_steal_pointer(&clip->opened),stream_changed,t);
            status(t,"Starting inline playback…");
        }else if(r&&current(t->app)==t&&clip->popup&&lilt_player_open_bytes(GTK_WINDOW(t->app->window),r->body,r->mime,&error))
            status(t,"Local video opened");
        else{
            if(!clip->popup&&error&&current(t->app)==t){
                ScriptPlayback failed=stream_snapshot(NULL);failed.flags|=PLAY_ERROR;
                publish_playback(t,clip->node,failed);
            }
            status(t,error?error->message:"Playback cancelled");
        }
        g_clear_error(&error);free_response(r);
    }
    unref_tab(t);
}
static void play_clip(Tab *t,Node *n,gboolean popup){
    if(!popup&&t->stream&&n==t->movie){
        gboolean recover=stream_is_progressive(t->stream)&&t->doc->buffered_clip&&
            !!(stream_snapshot(t->stream).flags&PLAY_ERROR);
        if(!recover){stream_toggle(t->stream);return;}
    }
    if(t->doc->feed&&t->doc->buffered_video==n&&!t->doc->buffered_clip){
        if(popup){status(t,"Wait for all segments before opening the player");return;}
        clear_playback(t);cancel_clip(t);
        GError *e=NULL;
        t->stream=stream_progressive(t->doc->feed,stream_changed,t,&e);
        if(t->stream){t->movie=n;status(t,"Buffering inline video…");}
        else{
            ScriptPlayback failed=stream_snapshot(NULL);failed.flags|=PLAY_ERROR;
            publish_playback(t,n,failed);
            status(t,e?e->message:"Cannot start progressive playback");g_clear_error(&e);
        }
        return;
    }
    gboolean buffered=t->doc->buffered_video==n&&t->doc->buffered_clip;
    GError *error=NULL;char *url=buffered?NULL:video_target(t->doc,n,&error);
    if(!url&&!buffered){status(t,error?error->message:"No source.");g_clear_error(&error);return;}
    clear_playback(t);cancel_clip(t);
    Clip *clip=g_new0(Clip,1);clip->owner=g_strdup(t->doc->url);clip->url=url;clip->node=n;clip->popup=popup;
    if(buffered){
        clip->bytes=g_bytes_ref(t->doc->buffered_clip);clip->type=g_strdup(t->doc->buffered_type);
        if(t->doc->buffered_audio)clip->audio=g_bytes_ref(t->doc->buffered_audio);
    }
    t->refs++;t->clip=g_cancellable_new();
    GTask *task=g_task_new(NULL,t->clip,clip_ready,t);
    g_task_set_task_data(task,clip,drop_clip);
    status(t,buffered?"Opening segmented video…":"Loading a local video…");g_task_run_in_thread(task,read_clip);g_object_unref(task);
}
#endif
/* Dispatch only explicit local action buttons, never form submission.
 * Serialize rapid clicks on one document. Navigation cancels outstanding I/O
 * and drops queued node pointers before the current page is released. */
/* The private worker has no access to GTK or OS timer APIs. A tab owns
 * at most one one-shot source; hidden tabs pause until selected again. */
static gboolean script_tick(gpointer data){
    Tab *t=data;t->script_timer=0;
    if(!t->closed&&t->app->alive&&!t->app->minimized&&current(t->app)==t&&!t->cancel&&!t->script_io)
        send_action(t,NULL,SCRIPT_TIMER,NULL);
    return G_SOURCE_REMOVE;
}
/* Coalesce native configure/scale notifications. A single trailing update
 * uses the latest committed layout, never an in-flight document or raw event. */
static gboolean resize_tick(gpointer data){
    Tab *t=data;t->resize_timer=0;
    if(!t->closed&&t->app->alive&&!t->app->minimized&&current(t->app)==t&&
       !t->cancel&&!t->script_io&&t->cache&&scripts_need_resize(t->doc))
        send_action(t,NULL,SCRIPT_RESIZE,NULL);
    return G_SOURCE_REMOVE;
}
static void timer_unref(gpointer data){unref_tab(data);}
static void schedule_script(Tab *t){
    if(t->closed||t->cancel||!t->app->alive)return;
    gboolean hidden=t->app->minimized||current(t->app)!=t;
    if(hidden){cancel_resize_timer(t);cancel_script_timer(t);}
    /* While a frame is in flight the displayed tab can change several times.
     * Reconcile to the latest state only once the previous reply is accepted. */
    if(t->script_io||!t->doc||!t->doc->session)return;
    if(hidden!=t->doc->script_hidden){
        send_action(t,NULL,hidden?SCRIPT_HIDE:SCRIPT_SHOW,NULL);return;
    }
    if(hidden)return;
    if(!t->resize_timer&&t->cache&&scripts_need_resize(t->doc)){
        t->refs++;
        t->resize_timer=g_timeout_add_full(G_PRIORITY_DEFAULT,75,resize_tick,t,timer_unref);
    }
    if(t->script_timer)return;
    guint delay=scripts_wait_ms(t->doc);if(!delay)return;
    t->refs++;
    t->script_timer=g_timeout_add_full(G_PRIORITY_DEFAULT,MAX(4u,delay),script_tick,t,timer_unref);
}
static void action_done(GObject *src,GAsyncResult *result,gpointer data){
    (void)src;
    Tab *t=data;
    if(!t->closed&&t->script_io==g_task_get_cancellable(G_TASK(result))){
        g_clear_object(&t->script_io);
        gboolean ok=scripts_finish(t->doc,result);
        if(!ok||!t->doc||!t->doc->session||t->worker_ended){
            end_page_actions(t);
            if(!ok||(t->worker_ended&&t->doc&&!t->doc->action_limit))status(t,"Local page script stopped. Reload to retry.");
            else if(t->doc&&t->doc->action_limit)status(t,"Local event limit reached. Reload to resume.");
        }
        if(ok&&t->doc){
            const char *title=*t->doc->title?t->doc->title:t->url;
            gtk_label_set_text(GTK_LABEL(t->caption),title);
            if(current(t->app)==t){
                refresh_console(t);
                char *caption=g_strdup_printf("%s  ·  Lilt",title);
                gtk_window_set_title(GTK_WINDOW(t->app->window),caption);g_free(caption);
                if(t->doc->session)status(t,t->message);
            }
        }
        invalidate(t);gtk_widget_queue_draw(t->view);
        if(t->action_count){
            PendingAction next=t->actions[0];t->action_count--;
            memmove(t->actions,t->actions+1,t->action_count*sizeof t->actions[0]);
            send_payload(t,next.node,next.event,next.value,next.event==SCRIPT_PLAYBACK?&next.media:NULL);
            g_free(next.value);
        }else schedule_script(t);
#ifdef LILT_MEDIA
        if(ok&&t->doc&&t->doc->session&&t->doc->media_action){
            unsigned request=t->doc->media_action;t->doc->media_action=MEDIA_NONE;
            Node *n=t->doc->buffered_video;
            if(n&&t->movie==n&&t->stream&&request==MEDIA_PAUSE)stream_pause(t->stream);
            if(n&&t->movie==n&&t->stream&&request==MEDIA_SEEK&&stream_is_progressive(t->stream))
                stream_seek(t->stream,t->doc->media_seek_us);
            t->doc->media_seek_us=0;
            if(n&&request==MEDIA_START){
                if(current(t->app)!=t||!n->parent||n->virtual_frame||t->cancel||t->clip){
                    ScriptPlayback denied=stream_snapshot(NULL);denied.flags|=PLAY_ERROR;
                    publish_playback(t,n,denied);
                }else if(t->movie==n&&t->stream&&stream_playing(t->stream)){
                    ScriptPlayback state=stream_snapshot(t->stream);
                    send_payload(t,n,SCRIPT_PLAYBACK,NULL,&state);
                }else play_clip(t,n,FALSE);
            }
        }
#endif
    }
    unref_tab(t);
}
static void send_action(Tab *t,Node *n,unsigned event,const char *value){
    send_payload(t,n,event,value,NULL);
}
static void send_payload(Tab *t,Node *n,unsigned event,const char *value,const ScriptPlayback *media){
    if((event==SCRIPT_PLAYBACK)!=!!media)return;
    if(!t->doc||!t->doc->session||t->closed||t->cancel)return;
    if(event==SCRIPT_TIMER||event==SCRIPT_SOURCES||event==SCRIPT_HIDE||event==SCRIPT_SHOW||event==SCRIPT_RESIZE){
        if(n||value||t->script_io||(event==SCRIPT_TIMER&&!scripts_wait_ms(t->doc)))return;
    }else if(!n||!n->scriptable)return;
    if(value&&strlen(value)>=SCRIPT_VALUE){
        status(t,"Edited value too long for the local script preview.");return;
    }
    if(t->script_io){
        PendingAction *tail=t->action_count?&t->actions[t->action_count-1]:NULL;
        /* Only the newest intermediate edit is needed. Never coalesce a
         * committed change, another field, or an intervening button press. */
        if(event==SCRIPT_INPUT&&tail&&tail->event==SCRIPT_INPUT&&tail->node==n){
            g_free(tail->value);tail->value=g_strdup(value);return;
        }
        if(media&&tail&&tail->event==event&&tail->node==n&&tail->media.flags==media->flags&&
           tail->media.duration_us==media->duration_us&&tail->media.width==media->width&&tail->media.height==media->height){
            tail->media=*media;return;
        }
        if(t->action_count<G_N_ELEMENTS(t->actions))
            t->actions[t->action_count++]=(PendingAction){n,event,g_strdup(value),media?*media:(ScriptPlayback){0}};
        else status(t,"Waiting for the previous page updates…");
        return;
    }
    cancel_script_timer(t);
#ifdef LILT_MEDIA
    t->doc->synthetic_sources=checked_sources(t);
#endif
    t->script_io=g_cancellable_new();t->refs++;
    gboolean ok=media?scripts_playback(t->doc,n,media,t->script_io,action_done,t):
        scripts_control(t->doc,n,event,value,t->script_io,action_done,t);
    if(!ok){
        clear_actions(t);g_clear_object(&t->script_io);
        status(t,"No active script for this control.");unref_tab(t);
    }
}
#ifdef LILT_MEDIA
#include "tab_input.h"
#endif
static void activate_field(Tab *t,Node *n){
    if(!n||field_disabled(n)){status(t,"This control is unavailable.");return;}
    switch(field_kind(n)){
    case FIELD_TEXT:case FIELD_AREA:case FIELD_SELECT:start_edit(t,n);return;
    case FIELD_CHECK:case FIELD_RADIO:
        field_toggle(t->doc,n);
        if(n->scriptable)send_action(t,n,field_checked(n)?SCRIPT_CHECK:SCRIPT_UNCHECK,NULL);
        break;
    case FIELD_BUTTON:send_action(t,n,SCRIPT_CLICK,NULL);return;
    case FIELD_SUBMIT:submit_field(t,n);return;
    case FIELD_RESET:field_reset(t->doc,n);break;
#ifdef LILT_MEDIA
    case FIELD_VIDEO:
        if(n->virtual_frame){status(t,"Virtual video · Select Stop below");return;}
        play_clip(t,n,FALSE);return;
#endif
    default:return;
    }
    invalidate(t);gtk_widget_queue_draw(t->view);
}
static gboolean focus_next(Tab *t,int delta){
    if(!t->doc||!t->doc->controls->len)return FALSE;
    GPtrArray *items=t->doc->controls;
    int count=(int)items->len,at=delta>0?-1:0;
    for(int i=0;i<count;i++)if(t->focused==g_ptr_array_index(items,i)){at=i;break;}
    for(int step=1;step<=count;step++){
        Node *n=g_ptr_array_index(items,(at+step*delta+count)%count);
        if(field_disabled(n)||!strcmp(attr(n,"tabindex"),"-1"))continue;
        dismiss_field(t);t->focused=n;
        gtk_adjustment_clamp_page(t->scroll,n->y,n->y+n->h);
        Field kind=field_kind(n);
        if(kind==FIELD_TEXT||kind==FIELD_SELECT||kind==FIELD_AREA)start_edit(t,n);
        else{
            gtk_widget_grab_focus(t->view);t->redraw=TRUE;gtk_widget_queue_draw(t->view);
            const char *label=attr(n,"aria-label");status(t,*label?label:"Press Space or Enter to activate");
        }
        return TRUE;
    }
    return FALSE;
}
static Node *control_at(Tab *t,double x,double y){
    return field_at(t->doc,x/t->zoom,y/t->zoom+gtk_adjustment_get_value(t->scroll));
}
static const char *hit(Tab *t,double x,double y){
    return t&&t->doc?link_at(t->doc,x/t->zoom,y/t->zoom+gtk_adjustment_get_value(t->scroll)):NULL;
}
static gboolean move(GtkWidget *view,GdkEventMotion *e,gpointer ptr){
    Tab *t=ptr;const char *href=hit(t,e->x,e->y);
    Node *control=control_at(t,e->x,e->y);
    gboolean hot=href||(control&&!field_disabled(control));
    if(t->hot!=hot){
        t->hot=hot;
        GdkCursor *cursor=t->hot?gdk_cursor_new_from_name(gtk_widget_get_display(view),"pointer"):NULL;
        gdk_window_set_cursor(gtk_widget_get_window(view),cursor);g_clear_object(&cursor);
    }
    status(t,href?href:t->message);return FALSE;
}
static void new_tab(App *a,const char *url);
static gboolean click(GtkWidget *view,GdkEventButton *e,gpointer ptr){
    Tab *t=ptr;gtk_widget_grab_focus(view);
    if(e->button==8||e->button==9){go(t->app,e->button==8?-1:1);return TRUE;}
    if(e->button!=1&&e->button!=2)return FALSE;
    Node *control=control_at(t,e->x,e->y);
    dismiss_field(t);t->focused=control;t->redraw=TRUE;gtk_widget_queue_draw(t->view);
    if(control){
#ifdef LILT_MEDIA
        if(field_kind(control)==FIELD_VIDEO&&!field_disabled(control)){
            if(control->virtual_frame){status(t,"Virtual video · Select Stop below");return TRUE;}
            gboolean popout=e->button==2||(e->state&GDK_SHIFT_MASK);
            if(popout){play_clip(t,control,TRUE);return TRUE;}
            if(t->stream&&t->movie==control&&control->w>230&&control->h>=55&&stream_extent(t->stream)>0){
                double dx=e->x/t->zoom-control->x;
                double dy=e->y/t->zoom+gtk_adjustment_get_value(t->scroll)-control->y;
                if(dx>control->w-65&&dy>=control->h-32){
                    stream_set_muted(t->stream,!stream_muted(t->stream));
                    return TRUE;
                }
                if(dx>=130&&dx<=control->w-65&&dy>=control->h-28){
                    double fraction=(dx-130)/(control->w-195);
                    stream_seek(t->stream,(gint64)(stream_extent(t->stream)*fraction));return TRUE;
                }
            }
        }
#endif
        if(e->button==1)activate_field(t,control);
        return TRUE;
    }
    const char *href=hit(t,e->x,e->y);
    if(!href)return FALSE;
    if(*href=='#'){
        for(guint i=0;i<t->doc->nodes->len;i++){
            Node *n=g_ptr_array_index(t->doc->nodes,i);
            if(!template_content(n)&&!strcmp(attr(n,"id"),href+1)){gtk_adjustment_set_value(t->scroll,n->y);break;}
        }
        return TRUE;
    }
    char *url=navigation_url(t->doc->base,href);
    if(url){
        if(e->button==2||(e->state&(GDK_CONTROL_MASK|GDK_META_MASK)))new_tab(t->app,url);
        else navigate(t,url,TRUE);
        g_free(url);
    }else status(t,"Unsupported link or blocked local file");
    return TRUE;
}

static void close_tab(GtkWidget *b,gpointer data){
    (void)b;Tab *t=data;App *a=t->app;
    if(gtk_notebook_get_n_pages(GTK_NOTEBOOK(a->book))<=1){gtk_widget_destroy(a->window);return;}
    gtk_notebook_remove_page(GTK_NOTEBOOK(a->book),gtk_notebook_page_num(GTK_NOTEBOOK(a->book),t->panel));
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(a->book),gtk_notebook_get_n_pages(GTK_NOTEBOOK(a->book))>1);
}
static void kill_tab(GtkWidget *panel,gpointer data){
    (void)panel;Tab *t=data;t->closed=TRUE;
#ifdef LILT_MEDIA
    lilt_grant_unwatch(t->input_watch);t->input_watch=0;
#endif
    dismiss_field(t);cancel_tab(t);unref_tab(t);
}
static GtkWidget *button(GtkWidget *box,const char *icon,const char *tip,GCallback fn,gpointer data){
    GtkWidget *b=gtk_button_new_from_icon_name(icon,GTK_ICON_SIZE_BUTTON);
    gtk_button_set_relief(GTK_BUTTON(b),GTK_RELIEF_NONE);gtk_widget_set_tooltip_text(b,tip);
    gtk_widget_set_can_focus(b,FALSE);
    gtk_box_pack_start(GTK_BOX(box),b,FALSE,FALSE,0);
    g_signal_connect(b,"clicked",fn,data);return b;
}
static void drop_layer(GtkGLArea *area,gpointer data){
    (void)data;gtk_gl_area_make_current(area);
    Layer *layer=g_object_get_data(G_OBJECT(area),"layer");
    if(!gtk_gl_area_get_error(area))layer_clear(layer);
}
static void select_cpu(Tab *t){
    t->view=t->cpu;
    gtk_stack_set_visible_child(GTK_STACK(t->stack),t->view);
    gtk_widget_queue_draw(t->view);
    if(current(t->app)==t)gtk_label_set_text(GTK_LABEL(t->app->device),"CPU  ·  Cairo");
}
static void check_layer(GtkGLArea *area,gpointer data){
    Tab *t=data;
    gtk_gl_area_make_current(area);
    if(gtk_gl_area_get_error(area)){select_cpu(t);return;}
    gboolean device=layer_is_hardware();
    if(!device&&lilt_backend==AUTO_GL){select_cpu(t);return;}
    t->softgl=!device;t->redraw=TRUE;
    g_free(t->renderer);t->renderer=g_strdup(layer_renderer());
    if(current(t->app)==t)sync_tab(t);
}
static gboolean render_layer(GtkGLArea *area,GdkGLContext *context,gpointer data){
    (void)context;Tab *t=data;
    if(t->closed||t->view!=GTK_WIDGET(area))return TRUE;
    Layer *layer=g_object_get_data(G_OBJECT(area),"layer");
    int w=gtk_widget_get_allocated_width(t->view),h=gtk_widget_get_allocated_height(t->view);
    int scale=gtk_widget_get_scale_factor(t->view);
    if(w<1||h<1||w>8192||h>8192||scale<1||scale>4||(gint64)w*h*scale*scale>16000000){select_cpu(t);return TRUE;}
    cairo_surface_t *pixels=NULL;
    if(t->redraw||!layer->texture||layer->width!=w*scale||layer->height!=h*scale){
        pixels=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,w*scale,h*scale);
        cairo_surface_set_device_scale(pixels,scale,scale);
        cairo_t *cr=cairo_create(pixels);
        page_draw(t,cr,w,h);
        cairo_destroy(cr);
        t->redraw=FALSE;
    }
    gboolean ok=layer_present(layer,pixels,w*scale,h*scale);
    if(pixels)cairo_surface_destroy(pixels);
    if(!ok)select_cpu(t);
    return TRUE;
}
static void scroll_update(GtkAdjustment *adj,gpointer data){
    Tab *t=data;t->redraw=TRUE;gtk_widget_queue_draw(t->view);
    if(t->doc){
        t->doc->scroll_y=gtk_adjustment_get_value(adj);
        if(t->cache&&scripts_need_resize(t->doc))schedule_script(t);
    }
    if(t->editor)gtk_widget_queue_resize(t->overlay);
}
static void configure_input(Tab *t,GtkWidget *widget){
    gtk_widget_set_can_focus(widget,TRUE);
    gtk_widget_add_events(widget,GDK_BUTTON_PRESS_MASK|GDK_POINTER_MOTION_MASK|GDK_SCROLL_MASK|GDK_SMOOTH_SCROLL_MASK);
    g_signal_connect(widget,"button-press-event",G_CALLBACK(click),t);
    g_signal_connect(widget,"motion-notify-event",G_CALLBACK(move),t);
    g_signal_connect(widget,"scroll-event",G_CALLBACK(wheel),t);
}
static void new_tab(App *a,const char *url){
    if(gtk_notebook_get_n_pages(GTK_NOTEBOOK(a->book))>=12){Tab *t=current(a);if(t)status(t,"Close a tab to open another.");return;}
    Tab *t=g_new0(Tab,1);t->app=a;t->refs=1;t->index=-1;t->history=g_ptr_array_new_with_free_func(g_free);
    t->zoom=1;
#ifdef LILT_MEDIA
    t->input_watch=lilt_grant_watch(studio_updated,t);
#endif
    GtkWidget *p=t->panel=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
    GtkWidget *row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,0);
    t->findbar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,5);gtk_widget_set_name(t->findbar,"find");
    gtk_box_pack_start(GTK_BOX(p),t->findbar,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(p),row,TRUE,TRUE,0);
    GtkWidget *spacer=gtk_label_new(NULL);gtk_box_pack_start(GTK_BOX(t->findbar),spacer,TRUE,TRUE,0);
    t->findbox=gtk_entry_new();gtk_entry_set_max_length(GTK_ENTRY(t->findbox),256);
    gtk_entry_set_width_chars(GTK_ENTRY(t->findbox),6);gtk_entry_set_max_width_chars(GTK_ENTRY(t->findbox),26);
    gtk_entry_set_placeholder_text(GTK_ENTRY(t->findbox),"Find in page");
    gtk_box_pack_start(GTK_BOX(t->findbar),t->findbox,TRUE,TRUE,0);
    t->tally=gtk_label_new("");gtk_widget_set_size_request(t->tally,86,-1);
    gtk_box_pack_start(GTK_BOX(t->findbar),t->tally,FALSE,FALSE,0);
    button(t->findbar,"go-up-symbolic","Previous match (Shift + Enter)",G_CALLBACK(find_prev_button),t);
    button(t->findbar,"go-down-symbolic","Next match (Enter)",G_CALLBACK(find_next_button),t);
    button(t->findbar,"window-close-symbolic","Close search (Escape)",G_CALLBACK(find_close_button),t);
    g_signal_connect(t->findbox,"changed",G_CALLBACK(find_changed),t);
    gtk_widget_show_all(t->findbar);gtk_widget_hide(t->findbar);
    gtk_widget_set_no_show_all(t->findbar,TRUE);
    g_object_set_data(G_OBJECT(p),"tab",t);
    GtkWidget *tab=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,4);
    t->caption=gtk_label_new("New tab");gtk_label_set_ellipsize(GTK_LABEL(t->caption),PANGO_ELLIPSIZE_END);
    gtk_label_set_width_chars(GTK_LABEL(t->caption),11);
    gtk_label_set_max_width_chars(GTK_LABEL(t->caption),22);gtk_box_pack_start(GTK_BOX(tab),t->caption,TRUE,TRUE,2);
    button(tab,"window-close-symbolic","Close tab",G_CALLBACK(close_tab),t);
    t->overlay=gtk_overlay_new();gtk_box_pack_start(GTK_BOX(row),t->overlay,TRUE,TRUE,0);
    g_signal_connect(t->overlay,"get-child-position",G_CALLBACK(place_field),t);
    t->stack=gtk_stack_new();gtk_container_add(GTK_CONTAINER(t->overlay),t->stack);
    t->view=t->cpu=gtk_drawing_area_new();configure_input(t,t->cpu);
    g_signal_connect(t->cpu,"draw",G_CALLBACK(draw),t);
    gtk_stack_add_named(GTK_STACK(t->stack),t->cpu,"cpu");gtk_widget_show(t->cpu);
    if(lilt_backend!=FORCE_CPU){
        t->gl=gtk_gl_area_new();configure_input(t,t->gl);
        gtk_gl_area_set_required_version(GTK_GL_AREA(t->gl),3,2);
        gtk_gl_area_set_use_es(GTK_GL_AREA(t->gl),FALSE);
        g_object_set_data_full(G_OBJECT(t->gl),"layer",g_new0(Layer,1),g_free);
        g_signal_connect(t->gl,"realize",G_CALLBACK(check_layer),t);
        g_signal_connect(t->gl,"render",G_CALLBACK(render_layer),t);
        g_signal_connect(t->gl,"unrealize",G_CALLBACK(drop_layer),NULL);
        gtk_stack_add_named(GTK_STACK(t->stack),t->gl,"gl");
        t->view=t->gl;gtk_widget_show(t->gl);
        gtk_stack_set_visible_child(GTK_STACK(t->stack),t->gl);
    }
    t->scroll=gtk_adjustment_new(0,0,0,32,480,480);
    GtkWidget *bar=gtk_scrollbar_new(GTK_ORIENTATION_VERTICAL,t->scroll);
    gtk_box_pack_start(GTK_BOX(row),bar,FALSE,FALSE,0);
    g_signal_connect(t->scroll,"value-changed",G_CALLBACK(scroll_update),t);
    g_signal_connect(p,"destroy",G_CALLBACK(kill_tab),t);
    gtk_widget_show_all(tab);gtk_widget_show_all(p);
    int index=gtk_notebook_append_page(GTK_NOTEBOOK(a->book),p,tab);
    gtk_notebook_set_tab_reorderable(GTK_NOTEBOOK(a->book),p,TRUE);
    gtk_notebook_set_show_tabs(GTK_NOTEBOOK(a->book),index>0);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(a->book),index);
    if(url){
        gtk_container_check_resize(GTK_CONTAINER(a->window));
        navigate(t,url,TRUE);
    }
    gtk_widget_grab_focus(t->view);
}
static void switched(GtkNotebook *book,GtkWidget *panel,guint pos,gpointer data){
    (void)book;(void)pos;App *a=data;
    Tab *t=g_object_get_data(G_OBJECT(panel),"tab");
    if(a->recording&&(!t||t->record!=a->recording))record_stop(a->recording);
    for(int i=0;i<gtk_notebook_get_n_pages(book);i++){
        Tab *other=g_object_get_data(G_OBJECT(gtk_notebook_get_nth_page(book,i)),"tab");
        if(!other||other==t)continue;
#ifdef LILT_MEDIA
        /* A hidden tab cannot keep a source supplying frames after its
         * visible stop button disappears. Returning requires a new grant. */
        if(other->doc&&other->doc->synthetic_sources)unset_input(other);
        if(other->stream)stream_pause(other->stream);
#endif
        schedule_script(other);
    }
    if(t&&a->alive){sync_tab(t);schedule_script(t);}
}
static gboolean window_state(GtkWidget *window,GdkEventWindowState *event,gpointer data){
    (void)window;App *a=data;
    if(!a->alive||!(event->changed_mask&GDK_WINDOW_STATE_ICONIFIED))return FALSE;
    a->minimized=!!(event->new_window_state&GDK_WINDOW_STATE_ICONIFIED);
    Tab *t=current(a);
#ifdef LILT_MEDIA
    if(a->minimized&&t&&t->doc&&t->doc->synthetic_sources)unset_input(t);
#endif
    if(t)schedule_script(t);
    return FALSE;
}
static void open_input(Tab *t,const char *url){
#ifdef LILT_MEDIA
    if(g_str_has_prefix(url,"file:///") && (g_str_has_suffix(url,".mp4")||g_str_has_suffix(url,".webm"))){
        GError *err=NULL;char *filename=g_filename_from_uri(url,NULL,&err);
        if(filename&&!lilt_player_open(GTK_WINDOW(t->app->window),filename,&err))
            status(t,err?err->message:"Cannot open the selected video.");
        g_clear_error(&err);g_free(filename);return;
    }
#endif
    navigate(t,url,TRUE);
}
static void address_go(GtkEntry *entry,gpointer data){
    App *a=data;Tab *t=current(a);if(!t)return;
    char *url=address_target(gtk_entry_get_text(entry));
    if(!url){status(t,"Use an HTTP(S) address, local file, or about:home.");return;}
    open_input(t,url);g_free(url);gtk_widget_grab_focus(t->view);
}
static void home(GtkWidget *button,gpointer data){(void)button;navigate(current(data),"about:home",TRUE);}
static void back(GtkWidget *button,gpointer data){(void)button;go(data,-1);}
static void next_page(GtkWidget *button,gpointer data){(void)button;go(data,1);}
static void reload(GtkWidget *button,gpointer data){(void)button;Tab *t=current(data);if(t){save_scroll(t);navigate(t,t->url,FALSE);}}
static void more(GtkWidget *button,gpointer data){(void)button;new_tab(data,"about:home");}
static void restore_ua(GtkButton *button,gpointer data){
    (void)button;gtk_entry_set_text(GTK_ENTRY(data),ua_default());gtk_editable_set_position(GTK_EDITABLE(data),0);
}
static void limit_ua(GtkEditable *entry,gchar *value,gint n,gint *pos,gpointer data){
    (void)pos;
    if(n<0)n=(gint)strlen(value);
    int before=0,after=0;
    gtk_editable_get_selection_bounds(entry,&before,&after);
    gboolean ok=n<=LILT_UA_LENGTH&&gtk_entry_get_text_length(GTK_ENTRY(entry))-ABS(after-before)+n<=LILT_UA_LENGTH;
    for(int i=0;i<n;i++)if((unsigned char)value[i]<32||(unsigned char)value[i]>126)ok=FALSE;
    if(!ok){
        gtk_label_set_text(GTK_LABEL(data),"Use up to 512 printable ASCII characters, without line breaks.");
        g_signal_stop_emission_by_name(entry,"insert-text");
    }else gtk_label_set_text(GTK_LABEL(data),"");
}
#include "toolbar_theme.h"
static void settings(GtkWidget *button,gpointer data){
    (void)button;App *a=data;
    GtkWidget *dialog=gtk_dialog_new_with_buttons("Lilt settings",GTK_WINDOW(a->window),
        GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT,"Cancel",GTK_RESPONSE_CANCEL,"Save",GTK_RESPONSE_ACCEPT,NULL);
    gtk_widget_set_name(dialog,"lilt-settings");
    int w=gtk_widget_get_allocated_width(a->window);
    GdkMonitor *monitor=gdk_display_get_monitor_at_window(gtk_widget_get_display(a->window),gtk_widget_get_window(a->window));
    GdkRectangle area={0,0,1024,768};if(monitor)gdk_monitor_get_workarea(monitor,&area);
    int width=MIN(604,MAX(300,MIN(area.width,w>280?w:area.width)-20));
    gtk_window_set_default_size(GTK_WINDOW(dialog),width,MIN(width<440?560:492,area.height-36));
    gtk_window_set_position(GTK_WINDOW(dialog),GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_dialog_set_default_response(GTK_DIALOG(dialog),GTK_RESPONSE_ACCEPT);
    GtkWidget *save=gtk_dialog_get_widget_for_response(GTK_DIALOG(dialog),GTK_RESPONSE_ACCEPT);
    gtk_style_context_add_class(gtk_widget_get_style_context(save),GTK_STYLE_CLASS_SUGGESTED_ACTION);
    GtkWidget *content=gtk_dialog_get_content_area(GTK_DIALOG(dialog));
    gtk_container_set_border_width(GTK_CONTAINER(content),12);
    GtkWidget *scroll=gtk_scrolled_window_new(NULL,NULL);
    /* A native scrollbar also keeps GTK's offscreen window snapshots stable. */
    gtk_scrolled_window_set_overlay_scrolling(GTK_SCROLLED_WINDOW(scroll),FALSE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    gtk_box_pack_start(GTK_BOX(content),scroll,TRUE,TRUE,0);
    GtkWidget *groups=gtk_box_new(GTK_ORIENTATION_VERTICAL,10);
    gtk_container_add(GTK_CONTAINER(scroll),groups);
    setting_header(groups);
    GtkWidget *box=setting_group(groups);
    GtkWidget *heading=gtk_label_new(NULL);
    gtk_label_set_markup(GTK_LABEL(heading),"<big><b>User-Agent</b></big>");
    gtk_label_set_xalign(GTK_LABEL(heading),0);gtk_box_pack_start(GTK_BOX(box),heading,FALSE,FALSE,0);
    GtkWidget *note=gtk_label_new("Chrome compatibility string for testing only. Reload tabs to apply.");
    gtk_label_set_xalign(GTK_LABEL(note),0);gtk_label_set_line_wrap(GTK_LABEL(note),TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(note),"subtle");
    gtk_box_pack_start(GTK_BOX(box),note,FALSE,FALSE,0);
    GtkWidget *entry=gtk_entry_new(),*warning=gtk_label_new("");
    gtk_entry_set_max_length(GTK_ENTRY(entry),LILT_UA_LENGTH);gtk_entry_set_activates_default(GTK_ENTRY(entry),TRUE);
    gtk_widget_set_name(entry,"lilt-user-agent");gtk_label_set_xalign(GTK_LABEL(warning),0);
    gtk_label_set_line_wrap(GTK_LABEL(warning),TRUE);gtk_label_set_max_width_chars(GTK_LABEL(warning),42);
    gtk_label_set_line_wrap_mode(GTK_LABEL(warning),PANGO_WRAP_WORD_CHAR);
    g_object_set_data(G_OBJECT(dialog),"user-agent",entry);
    char *initial=ua_read();gtk_entry_set_text(GTK_ENTRY(entry),initial);g_free(initial);
    gtk_editable_set_position(GTK_EDITABLE(entry),0);
    g_signal_connect(entry,"insert-text",G_CALLBACK(limit_ua),warning);
    gtk_box_pack_start(GTK_BOX(box),entry,FALSE,FALSE,0);
    GtkWidget *reset=gtk_button_new_with_label("Reset to Chrome default");
    g_object_set_data(G_OBJECT(dialog),"reset-ua",reset);
    gtk_widget_set_halign(reset,GTK_ALIGN_START);
    g_signal_connect(reset,"clicked",G_CALLBACK(restore_ua),entry);
    gtk_box_pack_start(GTK_BOX(box),reset,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(box),warning,FALSE,FALSE,0);
    box=setting_group(groups);
    GtkWidget *row=gtk_box_new(width<440?GTK_ORIENTATION_VERTICAL:GTK_ORIENTATION_HORIZONTAL,8);
    GtkWidget *label=gtk_label_new_with_mnemonic("_JavaScript engine");
    gtk_label_set_xalign(GTK_LABEL(label),0);
    GtkWidget *choice=gtk_combo_box_text_new();
    ScriptEngine before=engine_read();
    gtk_widget_set_name(choice,"lilt-js-engine");
    gtk_label_set_mnemonic_widget(GTK_LABEL(label),choice);
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(choice),"v8",
        engine_available(SCRIPT_V8)?"V8":"V8 · not installed");
    gtk_combo_box_text_append(GTK_COMBO_BOX_TEXT(choice),"quickjs",
        engine_available(SCRIPT_QUICKJS)?"Lilt · QuickJS":"Lilt · QuickJS · not installed");
    gtk_combo_box_set_active_id(GTK_COMBO_BOX(choice),engine_name(before));
    g_object_set_data(G_OBJECT(dialog),"js-engine",choice);
    gtk_box_pack_start(GTK_BOX(row),label,FALSE,FALSE,0);
    gtk_box_pack_end(GTK_BOX(row),choice,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(box),row,FALSE,FALSE,0);
    GtkWidget *hint=gtk_label_new(before==SCRIPT_INVALID?
        "Invalid engine preference. Choose an installed engine to restore scripts.":
        engine_overridden()?"Command-line selection is active. Saved choice applies on the next normal launch.":
        "Applies on reload. Site permissions do not change.");
    gtk_label_set_xalign(GTK_LABEL(hint),0);gtk_label_set_line_wrap(GTK_LABEL(hint),TRUE);
    gtk_style_context_add_class(gtk_widget_get_style_context(hint),"subtle");
    gtk_box_pack_start(GTK_BOX(box),hint,FALSE,FALSE,0);
#ifdef LILT_MEDIA
    box=setting_group(groups);
    GtkWidget *media=gtk_button_new_with_label("Virtual camera and microphone…");
    gtk_widget_set_halign(media,GTK_ALIGN_START);
    g_signal_connect_swapped(media,"clicked",G_CALLBACK(lilt_media_show),dialog);
    gtk_box_pack_start(GTK_BOX(box),media,FALSE,FALSE,0);
    Tab *t=current(a);
    if(eligible_tab(t)){
        GtkWidget *local=gtk_button_new_with_label(checked_sources(t)?"Stop virtual input for this page":"Allow virtual input for this page…");
        gtk_widget_set_name(local,"lilt-grant");
        gtk_widget_set_halign(local,GTK_ALIGN_START);
        g_signal_connect(local,"clicked",G_CALLBACK(ask_input),a);
        gtk_box_pack_start(GTK_BOX(box),local,FALSE,FALSE,0);
        g_object_set_data(G_OBJECT(dialog),"local-grant",local);
    }
#endif
    gtk_widget_show_all(dialog);
    gtk_widget_grab_focus(entry);gtk_editable_set_position(GTK_EDITABLE(entry),0);
    while(gtk_dialog_run(GTK_DIALOG(dialog))==GTK_RESPONSE_ACCEPT){
        GError *err=NULL;
        ScriptEngine selected=engine_parse(gtk_combo_box_get_active_id(GTK_COMBO_BOX(choice)));
        g_autofree char *old_agent=ua_read();
        if(selected==SCRIPT_INVALID){
            gtk_label_set_text(GTK_LABEL(warning),"Choose a JavaScript engine.");continue;
        }
        if(ua_save(gtk_entry_get_text(GTK_ENTRY(entry)),&err)){
            if(selected==before||engine_save(selected,&err)){
                if(current(a))status(current(a),"Settings saved. Reload this page to apply.");
                break;
            }
            ua_save(old_agent,NULL);
        }
        gtk_label_set_text(GTK_LABEL(warning),err?err->message:"Could not save.");g_clear_error(&err);
    }
    if(a->alive)gtk_widget_destroy(dialog);
}
static void focus_entry(App *a){
    Tab *t=current(a);if(t){dismiss_field(t);t->focused=NULL;}
    gtk_widget_grab_focus(a->address);gtk_editable_select_region(GTK_EDITABLE(a->address),0,-1);
}
static void choose_file(App *a){
    GtkFileChooserNative *d=gtk_file_chooser_native_new("Open a document",GTK_WINDOW(a->window),GTK_FILE_CHOOSER_ACTION_OPEN,"Open","Cancel");
    if(gtk_native_dialog_run(GTK_NATIVE_DIALOG(d))==GTK_RESPONSE_ACCEPT&&a->alive){
        char *url=gtk_file_chooser_get_uri(GTK_FILE_CHOOSER(d));
        if(url&&g_str_has_prefix(url,"file:///"))open_input(current(a),url);
        g_free(url);
    }
    g_object_unref(d);
}
#include "toolbar.h"
static gboolean keys(GtkWidget *widget,GdkEventKey *e,gpointer data){
    (void)widget;App *a=data;Tab *t=current(a);if(!t)return FALSE;
    guint k=gdk_keyval_to_lower(e->keyval);
    GtkPopover *menu=a->more_button?gtk_menu_button_get_popover(GTK_MENU_BUTTON(a->more_button)):NULL;
    gboolean opened=menu&&gtk_widget_get_visible(GTK_WIDGET(menu));
    if(menu&&(k==GDK_KEY_F10||((e->state&GDK_MOD1_MASK)&&k==GDK_KEY_f)||(opened&&k==GDK_KEY_Escape))){
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->more_button),!opened);
        gtk_widget_grab_focus(opened?a->more_button:a->first_action);
        return TRUE;
    }
    if(opened)return FALSE;
    if(k==GDK_KEY_F6){
        GtkWidget *order[]={a->address,a->more_button,a->record_button,
#ifdef LILT_MEDIA
            a->virtual_badge,
#endif
            t->view};
        int n=(int)G_N_ELEMENTS(order),dir=e->state&GDK_SHIFT_MASK?-1:1;
        int i=n-1;
        for(int j=0;j<n;j++)if(gtk_window_get_focus(GTK_WINDOW(a->window))==order[j])i=j;
        for(int j=0;j<n;j++){
            i=(i+dir+n)%n;
            if(gtk_widget_get_mapped(order[i])&&gtk_widget_is_sensitive(order[i])){
                gtk_widget_grab_focus(order[i]);break;
            }
        }
        return TRUE;
    }
    if(e->state&(GDK_CONTROL_MASK|GDK_META_MASK)){
        switch(k){
        case GDK_KEY_comma:settings(NULL,a);return TRUE;
        case GDK_KEY_j:if(e->state&GDK_SHIFT_MASK){toggle_console(t);return TRUE;}return FALSE;
        case GDK_KEY_f:find_toggle(t,TRUE);return TRUE;
        case GDK_KEY_g:find_step(t,(e->state&GDK_SHIFT_MASK)?-1:1);return TRUE;
        case GDK_KEY_k:
            focus_entry(a);gtk_entry_set_text(GTK_ENTRY(a->address),"? ");
            gtk_editable_set_position(GTK_EDITABLE(a->address),-1);
            status(t,"Google Search  ·  Press Enter to send");return TRUE;
        case GDK_KEY_l:focus_entry(a);return TRUE;
        case GDK_KEY_t:new_tab(a,"about:home");focus_entry(a);return TRUE;
        case GDK_KEY_o:choose_file(a);return TRUE;
        case GDK_KEY_w:close_tab(NULL,t);return TRUE;
        case GDK_KEY_r:reload(NULL,a);return TRUE;
        case GDK_KEY_equal:case GDK_KEY_plus:zoom(t,1);return TRUE;
        case GDK_KEY_minus:zoom(t,-1);return TRUE;
        case GDK_KEY_0:zoom(t,0);return TRUE;
        case GDK_KEY_Tab:gtk_notebook_set_current_page(GTK_NOTEBOOK(a->book),
            (gtk_notebook_get_current_page(GTK_NOTEBOOK(a->book))+1)%gtk_notebook_get_n_pages(GTK_NOTEBOOK(a->book)));return TRUE;
        }
    }
    if(e->state&GDK_MOD1_MASK){
        if(k==GDK_KEY_Left){go(a,-1);return TRUE;}
        if(k==GDK_KEY_Right){go(a,1);return TRUE;}
        if(k==GDK_KEY_Home){home(NULL,a);return TRUE;}
    }
    if(k==GDK_KEY_F3){find_step(t,(e->state&GDK_SHIFT_MASK)?-1:1);return TRUE;}
    if(t->findbar&&gtk_widget_get_visible(t->findbar)){
        if(k==GDK_KEY_Escape){find_toggle(t,FALSE);return TRUE;}
        if(gtk_widget_has_focus(t->findbox)){
            if(k==GDK_KEY_Return||k==GDK_KEY_KP_Enter){
                find_step(t,(e->state&GDK_SHIFT_MASK)?-1:1);return TRUE;
            }
            return FALSE;
        }
    }
    if(k==GDK_KEY_Escape){
        if(t->refresh_hook){
            stop_refresh(t);g_free(t->message);t->message=g_strdup("Redirect cancelled");
            sync_tab(t);gtk_widget_grab_focus(t->view);return TRUE;
        }
        if(t->editor||t->focused){dismiss_field(t);t->focused=NULL;t->redraw=TRUE;gtk_widget_queue_draw(t->view);gtk_widget_grab_focus(t->view);status(t,t->message);return TRUE;}
#ifdef LILT_MEDIA
        if(t->stream){clear_playback(t);cancel_clip(t);status(t,"Stopped video");return TRUE;}
#endif
        if(t->clip){cancel_clip(t);status(t,"Stopped");return TRUE;}
        if(t->cancel){cancel_tab(t);g_free(t->message);t->message=g_strdup("Stopped");}
        sync_tab(t);gtk_widget_grab_focus(t->view);return TRUE;
    }
    if(gtk_widget_has_focus(a->address))return FALSE;
    if(gtk_widget_has_focus(a->more_button)||gtk_widget_has_focus(a->record_button))return FALSE;
#ifdef LILT_MEDIA
    if(gtk_widget_has_focus(a->virtual_badge))return FALSE;
#endif
    if(k==GDK_KEY_Tab||k==GDK_KEY_ISO_Left_Tab)return focus_next(t,(e->state&GDK_SHIFT_MASK)?-1:1);
    if(t->editor){
        if(t->editing&&field_kind(t->editing)==FIELD_AREA&&(k==GDK_KEY_Return||k==GDK_KEY_KP_Enter)&&
            !(e->state&GDK_SHIFT_MASK)&&((e->state&(GDK_CONTROL_MASK|GDK_META_MASK))||
               !g_ascii_strcasecmp(attr(t->editing,"role"),"searchbox")||
               !g_ascii_strcasecmp(attr(t->editing,"role"),"combobox"))){
            Node *n=t->editing;dismiss_field(t);gtk_widget_grab_focus(t->view);submit_field(t,n);return TRUE;
        }
        return FALSE;
    }
#ifdef LILT_MEDIA
    if(t->stream&&t->focused==t->movie&&k==GDK_KEY_m&&!(e->state&(GDK_CONTROL_MASK|GDK_META_MASK|GDK_MOD1_MASK))){
        stream_set_muted(t->stream,!stream_muted(t->stream));return TRUE;
    }
    if(t->stream&&t->focused==t->movie&&(k==GDK_KEY_Left||k==GDK_KEY_Right)){
        stream_seek(t->stream,stream_position(t->stream)+(k==GDK_KEY_Left?-5000000:5000000));return TRUE;
    }
#endif
    if(t->focused&&(k==GDK_KEY_space||k==GDK_KEY_Return||k==GDK_KEY_KP_Enter)){
        activate_field(t,t->focused);return TRUE;
    }
    switch(k){
    case GDK_KEY_Down:scroll_by(t,48);return TRUE;
    case GDK_KEY_Up:scroll_by(t,-48);return TRUE;
    case GDK_KEY_space:case GDK_KEY_Page_Down:scroll_by(t,t->h*.9);return TRUE;
    case GDK_KEY_Page_Up:scroll_by(t,-t->h*.9);return TRUE;
    case GDK_KEY_Home:gtk_adjustment_set_value(t->scroll,0);return TRUE;
    case GDK_KEY_End:gtk_adjustment_set_value(t->scroll,gtk_adjustment_get_upper(t->scroll));return TRUE;
    case GDK_KEY_F5:reload(NULL,a);return TRUE;
    }
    return FALSE;
}
static void quit_app(GtkWidget *w,gpointer data){
    (void)w;App *a=data;a->alive=FALSE;
    if(a->recording)record_stop(a->recording);else gtk_main_quit();
}
static int browser_tabs(int argc,char **argv,const char *const *urls,int count,gboolean report){
    g_set_application_name("Lilt");
    if(!gtk_init_check(&argc,&argv)){g_printerr("No display available. Use --screenshot PATH for offscreen rendering.\n");return 2;}
    App base={.alive=TRUE};App *a=&base;
    a->window=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    GdkMonitor *monitor=gdk_display_get_primary_monitor(gtk_widget_get_display(a->window));
    GdkRectangle area={0,0,1120,780};if(monitor)gdk_monitor_get_workarea(monitor,&area);
    gtk_window_set_default_size(GTK_WINDOW(a->window),MIN(1120,area.width),MIN(780,area.height));
    gtk_window_set_position(GTK_WINDOW(a->window),GTK_WIN_POS_CENTER);
    gtk_window_set_title(GTK_WINDOW(a->window),"Lilt");
    a->theme=gtk_css_provider_new();
    gtk_css_provider_load_from_data(a->theme,lilt_shell_style,-1,NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(),GTK_STYLE_PROVIDER(a->theme),GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    GtkWidget *box=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);gtk_container_add(GTK_CONTAINER(a->window),box);
    toolbar(a,box);
    a->book=gtk_notebook_new();gtk_notebook_set_scrollable(GTK_NOTEBOOK(a->book),TRUE);
    gtk_widget_set_name(a->book,"lilt-tabs");
    gtk_box_pack_start(GTK_BOX(box),a->book,TRUE,TRUE,0);
    g_signal_connect_after(a->book,"switch-page",G_CALLBACK(switched),a);
    build_console(a,box);
    GtkWidget *info=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,10);gtk_widget_set_name(info,"info");
    capture_actions(a,info);
    a->spinner=gtk_spinner_new();gtk_box_pack_start(GTK_BOX(info),a->spinner,FALSE,FALSE,0);
    a->status=gtk_label_new("Ready");gtk_label_set_xalign(GTK_LABEL(a->status),0);
    gtk_label_set_ellipsize(GTK_LABEL(a->status),PANGO_ELLIPSIZE_END);
    gtk_box_pack_start(GTK_BOX(info),a->status,TRUE,TRUE,0);
    a->zoomlabel=gtk_label_new("100%");gtk_box_pack_end(GTK_BOX(info),a->zoomlabel,FALSE,FALSE,0);
    a->device=gtk_label_new("CPU  ·  Cairo");gtk_box_pack_end(GTK_BOX(info),a->device,FALSE,FALSE,4);
    gtk_label_set_ellipsize(GTK_LABEL(a->device),PANGO_ELLIPSIZE_END);
    gtk_box_pack_end(GTK_BOX(box),info,FALSE,FALSE,0);
    g_signal_connect(a->window,"destroy",G_CALLBACK(quit_app),a);
    g_signal_connect(a->window,"key-press-event",G_CALLBACK(keys),a);
    g_signal_connect(a->window,"window-state-event",G_CALLBACK(window_state),a);
    /* Complete the initial allocation before snapshotting innerWidth and
     * innerHeight. Scripts can derive fixed observer margins from them
     * before the first layout; a later resize cannot repair such values. */
    for(int i=0;i<count;i++)new_tab(a,NULL);
    gtk_notebook_set_current_page(GTK_NOTEBOOK(a->book),0);
    gtk_widget_show_all(a->window);
    for(int i=0;i<count;i++){
        GtkWidget *panel=gtk_notebook_get_nth_page(GTK_NOTEBOOK(a->book),i);
        if(!panel)break;
        a->opening=report?i+1:0;
        navigate(g_object_get_data(G_OBJECT(panel),"tab"),urls[i],TRUE);
    }
    a->opening=0;gtk_main();
    g_object_unref(a->theme);
    return 0;
}
int browser(int argc,char **argv,const char *url){
    return browser_tabs(argc,argv,&url,1,FALSE);
}
int browser_preview(int argc,char **argv){
    const char *sites[]={"https://youtube.com/","https://chatgpt.com/","https://google.com/"};
    enable_local_scripts=FALSE;
    return browser_tabs(argc,argv,sites,G_N_ELEMENTS(sites),TRUE);
}

