/* Private GTK pixel sink for controlled integration tests. This process
 * sees a private X server and uncompressed, fixed-size RGB only. The
 * broker pairs each session with its own renderer and input budget. */
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <signal.h>
#include <sys/resource.h>
#include "wire.h"
#ifdef LILT_LAB_WATCH
#include <glib-unix.h>
#include "lab/lifecycle.h"
#endif

/* Host-only actions never go to a document worker or a network peer. */
enum { RELOAD_SURFACE=4,STOP_SURFACE=5 };
typedef struct {
    GtkWidget *window;
    GdkPixbuf *surface;
    Record id;
#ifdef LILT_LAB_WATCH
    int lifecycle_only,keyboard;
#endif
    unsigned phase,drawn,waiting,acted,broken,hidden,reset,rotations;
} View;
static int io(void *buf,size_t left,int out){
    unsigned char *p=buf;
    while(left){
        ssize_t n=out?write(1,p,left):read(0,p,left);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return 0;
        p+=n;left-=(size_t)n;
    }
    return 1;
}
static int message(Record v){return io(&v,sizeof v,1);}
static gboolean paint(GtkWidget *w,cairo_t *cr,gpointer data){
    View *s=data;
    if(!s->surface)return FALSE;
    if(gtk_widget_get_allocated_width(w)!=SW||gtk_widget_get_allocated_height(w)!=SH||
       gtk_widget_get_scale_factor(w)!=1){s->broken=1;return TRUE;}
    cairo_set_operator(cr,CAIRO_OPERATOR_SOURCE);
    gdk_cairo_set_source_pixbuf(cr,s->surface,0,0);
    cairo_paint(cr);
    if(cairo_status(cr)!=CAIRO_STATUS_SUCCESS)s->broken=1;
    s->drawn=1;
    return TRUE;
}
static gboolean send_action(View *s,unsigned kind,unsigned x,unsigned y){
    if(!s->waiting||s->acted||!s->drawn||s->broken)return TRUE;
#ifdef LILT_LAB_WATCH
    if(s->lifecycle_only&&kind!=RELOAD_SURFACE&&kind!=STOP_SURFACE)return TRUE;
    if(s->keyboard!=(kind==INPUT_KEY))return TRUE;
#endif
    Record event=rec(s->id,ACTION,s->phase,kind,x,y,0);
    if(kind==RELOAD_SURFACE||kind==STOP_SURFACE){
        if(s->hidden||s->reset||x||y||(kind==RELOAD_SURFACE&&s->rotations))return TRUE;
        s->reset=kind;
#ifdef LILT_LAB_WATCH
    }else if(kind==INPUT_KEY){
        if(s->hidden||s->reset||!edit_key(event,s->id,s->phase))return TRUE;
#endif
    }else if(!valid_input(event,s->id,s->phase,s->hidden))return TRUE;
    if(kind==HIDE||kind==SHOW)s->hidden=kind==HIDE;
    if(!message(event))s->broken=1;
    s->acted=1;return TRUE;
}
static gboolean click(GtkWidget *w,GdkEventButton *event,gpointer data){
    if(event->type!=GDK_BUTTON_PRESS||event->button!=1||event->window!=gtk_widget_get_window(w)||
       !(event->x>=0&&event->y>=0&&event->x<SW&&event->y<SH))return TRUE;
    return send_action(data,TAP,(unsigned)event->x,(unsigned)event->y);
}
static gboolean key(GtkWidget *w,GdkEventKey *event,gpointer data){
    (void)w;
    if(event->type!=GDK_KEY_PRESS)return TRUE;
#ifdef LILT_LAB_WATCH
    if(((View *)data)->keyboard){
        guint k=event->keyval;
        if(event->state&(GDK_CONTROL_MASK|GDK_MOD1_MASK|GDK_SUPER_MASK))return TRUE;
        if(k==GDK_KEY_BackSpace)return send_action(data,INPUT_KEY,8,0);
        if(k==GDK_KEY_Return||k==GDK_KEY_KP_Enter)return send_action(data,INPUT_KEY,13,0);
        if(k>=GDK_KEY_a&&k<=GDK_KEY_z)return send_action(data,INPUT_KEY,k,0);
        return TRUE;
    }
#endif
    if(event->keyval==GDK_KEY_F5)return send_action(data,RELOAD_SURFACE,0,0);
    if(event->keyval==GDK_KEY_Escape)return send_action(data,STOP_SURFACE,0,0);
    if(event->keyval==GDK_KEY_F7)return send_action(data,HIDE,0,0);
    if(event->keyval==GDK_KEY_F8)return send_action(data,SHOW,0,0);
    return TRUE;
}
static gboolean stop(GtkWidget *w,GdkEvent *event,gpointer data){
    (void)w;(void)event;((View *)data)->broken=1;return TRUE;
}
static int show(View *s,Record frame,int blank){
    if(!match(frame,s->id,FRAME,s->phase)||!geometry(frame))return 0;
    if(!s->surface)s->surface=gdk_pixbuf_new(GDK_COLORSPACE_RGB,FALSE,8,SW,SH);
    if(!s->surface||gdk_pixbuf_get_rowstride(s->surface)!=SS||
       gdk_pixbuf_get_byte_length(s->surface)!=SN)return 0;
    guint8 *pixels=gdk_pixbuf_get_pixels(s->surface);
    if(!pixels)return 0;
    if(blank)memset(pixels,0,SN);
    else if(!io(pixels,SN,0))return 0;
    s->drawn=s->acted=s->waiting=0;
    gtk_widget_queue_draw(s->window);
    while(!s->drawn&&!s->broken)gtk_main_iteration_do(TRUE);
    if(s->broken||!gtk_widget_get_mapped(s->window))return 0;
    GdkWindow *w=gtk_widget_get_window(s->window);
    gdk_display_sync(gdk_window_get_display(w));
    GdkPixbuf *snap=gdk_pixbuf_get_from_window(w,0,0,SW,SH);
    int ok=snap&&gdk_pixbuf_get_width(snap)==SW&&gdk_pixbuf_get_height(snap)==SH&&
           gdk_pixbuf_get_n_channels(snap)==3&&gdk_pixbuf_get_rowstride(snap)==SS&&
           gdk_pixbuf_get_byte_length(snap)==SN&&
           !memcmp(pixels,gdk_pixbuf_read_pixels(snap),SN);
    g_clear_object(&snap);
    return ok&&message(rec(s->id,PAINTED,s->phase,SW,SH,SS,SN));
}
static int next_input(View *s){
    /* Ignore gestures left pending by prior draws; do not grant more than
     * one ordinary in-window tap or lifecycle transition per fresh prompt. */
    for(int count=0;gtk_events_pending();count++){
        if(count>=128||s->broken)return 0;
        gtk_main_iteration_do(FALSE);
    }
    s->waiting=1;
    unsigned mode=s->hidden;
#ifdef LILT_LAB_WATCH
    if(s->keyboard)mode=INPUT_KEY;
#endif
    if(!message(rec(s->id,ARMED,s->phase,mode,0,0,0)))return 0;
    while(!s->acted&&!s->broken)gtk_main_iteration_do(TRUE);
    s->waiting=0;return !s->broken;
}
#ifdef LILT_LAB_WATCH
#include "lab/watch.h"
#endif
int main(int argc,char **argv){
    if(argc!=1)return 2;
    alarm(15);
    const struct rlimit core={0,0},cpu={3,3},heap={512u*1024*1024,512u*1024*1024};
    if(setrlimit(RLIMIT_CORE,&core)||setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&heap))return 2;
    Record boot;
    if(!io(&boot,sizeof boot,0)||!match(boot,boot,INIT,0)||!geometry(boot))return 3;
    if(!gtk_init_check(&argc,&argv)||!GDK_IS_X11_DISPLAY(gdk_display_get_default()))return 4;
    GtkWidget *w=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    View state={.window=w,.id=boot};
    gtk_window_set_title(GTK_WINDOW(w),"Lilt | Private surface");
    gtk_window_set_default_size(GTK_WINDOW(w),SW,SH);
    gtk_window_set_decorated(GTK_WINDOW(w),FALSE);
    gtk_window_set_resizable(GTK_WINDOW(w),FALSE);
    gtk_widget_set_app_paintable(w,TRUE);
    gtk_widget_add_events(w,GDK_BUTTON_PRESS_MASK|GDK_KEY_PRESS_MASK);
    g_signal_connect(w,"draw",G_CALLBACK(paint),&state);
    g_signal_connect(w,"button-press-event",G_CALLBACK(click),&state);
    g_signal_connect(w,"key-press-event",G_CALLBACK(key),&state);
    g_signal_connect(w,"delete-event",G_CALLBACK(stop),&state);
    gtk_widget_show_all(w);
    while(!gtk_widget_get_mapped(w)&&!state.broken)gtk_main_iteration_do(TRUE);
    gdk_display_sync(gdk_display_get_default());
    if(state.broken||gtk_widget_get_scale_factor(w)!=1)return 5;
    unsigned long xid=GDK_WINDOW_XID(gtk_widget_get_window(w));
    if(!xid||xid>UINT32_MAX||!message(rec(boot,MAPPED,0,(unsigned)xid,SW,SH,MAX_FRAMES)))return 5;
    for(;;){
        Record cmd;
        if(!io(&cmd,sizeof cmd,0))return 6;
        int next=0;
#ifdef LILT_LAB_WATCH
        if(!state.reset&&match(cmd,boot,NEXT_DOC,state.phase)&&empty(cmd)&&
           state.acted&&!state.hidden&&state.rotations<2){
            if(!io(&cmd,sizeof cmd,0))return 6;
            next=1;
        }
#endif
        if(next||state.reset==RELOAD_SURFACE){
            /* Tear down and explicitly blank the previous surface before the
             * next page is admitted. All three identifiers must change. */
            uint32_t generation=boot.generation==UINT32_MAX?1:boot.generation+1;
            if(!match(cmd,cmd,INIT,0)||!geometry(cmd)||cmd.generation!=generation||
               cmd.doc==boot.doc||cmd.key==boot.key||(!next&&state.rotations))return 6;
            boot=state.id=cmd;
            state.rotations++;state.phase=state.reset=state.hidden=0;
            if(!show(&state,rec(boot,FRAME,0,SW,SH,SS,SN),1)||
               !message(rec(boot,MAPPED,0,(unsigned)xid,SW,SH,MAX_FRAMES)))return 6;
            continue;
        }
        if(match(cmd,boot,END,state.phase)&&empty(cmd)&&state.phase)break;
        if(state.reset)return 6;
        if(state.phase>=MAX_FRAMES)return 6;
        if(match(cmd,boot,PROMPT,state.phase)&&empty(cmd)&&state.phase&&!state.acted){
            if(!next_input(&state))return 6;
            continue;
        }
#ifdef LILT_LAB_WATCH
        if(match(cmd,boot,PROMPT,state.phase)&&cmd.a==INPUT_KEY&&!cmd.b&&!cmd.c&&!cmd.d&&
           state.phase>=2&&!state.hidden&&!state.acted){
            state.keyboard=1;
            if(!next_input(&state))return 6;
            state.keyboard=0;
            continue;
        }
        if(match(cmd,boot,WATCH,state.phase)&&empty(cmd)&&state.phase==2&&
           !state.hidden&&!state.acted){
            if(!watch_for_control(&state))return 6;
            continue;
        }
#endif
        if(!show(&state,cmd,0))return 6;
        state.phase++;
    }
    unsigned char extra;
    if(read(0,&extra,1)!=0)return 7;
    gtk_widget_destroy(w);
    g_clear_object(&state.surface);
    return 0;
}
