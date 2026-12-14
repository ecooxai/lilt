/* Minimal trusted display side. No URL parser, HTML, JavaScript, raw device,
 * fonts, profile, compressed-image decoding or access to a real desktop.
 * Only verified fixture RGB and exact controls are accepted. */
#define _GNU_SOURCE
#include <gtk/gtk.h>
#include <gdk/gdkx.h>
#include <unistd.h>
#include <errno.h>
#include <string.h>
#include <signal.h>
#include <sys/resource.h>
#include "view_wire.h"
#include "surface_pins.h"

typedef struct {
    GtkWidget *window;
    GdkPixbuf *surface;
    uint64_t token;
    unsigned phase,drawn,waiting,acted,broken;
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
static int message(ViewRecord v){return io(&v,sizeof v,1);}
static gboolean paint(GtkWidget *w,cairo_t *cr,gpointer data){
    View *s=data;
    if(!s->surface)return FALSE;
    if(gtk_widget_get_allocated_width(w)!=VIEW_WIDTH||gtk_widget_get_allocated_height(w)!=VIEW_HEIGHT||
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
    ViewRecord event=view(VIEW_ACTION,s->token,s->phase+1,kind,x,y);
    if(!bounded_action(event,s->token,s->phase+1))return TRUE;
    if(!message(event))s->broken=1;
    s->acted=1;return TRUE;
}
static gboolean click(GtkWidget *w,GdkEventButton *event,gpointer data){
    if(event->type!=GDK_BUTTON_PRESS||event->button!=1||event->window!=gtk_widget_get_window(w)||
       event->x<0||event->y<0||event->x>=VIEW_WIDTH||event->y>=VIEW_HEIGHT)return TRUE;
    return send_action(data,VIEW_TAP,(unsigned)event->x,(unsigned)event->y);
}
static gboolean key(GtkWidget *w,GdkEventKey *event,gpointer data){
    (void)w;
    if(event->type!=GDK_KEY_PRESS)return TRUE;
    if(event->keyval==GDK_KEY_F7)return send_action(data,VIEW_HIDE,0,0);
    if(event->keyval==GDK_KEY_F8)return send_action(data,VIEW_SHOW,0,0);
    return TRUE;
}
static gboolean stop(GtkWidget *w,GdkEvent *event,gpointer data){
    (void)w;(void)event;((View *)data)->broken=1;return TRUE;
}
static int checked_pixels(const guint8 *buf,int stride,guint phase){
    if(!buf||phase>=VIEW_FRAMES||stride<VIEW_WIDTH*3||stride>VIEW_WIDTH*3+64)return 0;
    GChecksum *hash=g_checksum_new(G_CHECKSUM_SHA256);if(!hash)return 0;
    for(unsigned y=0;y<VIEW_HEIGHT;y++)g_checksum_update(hash,buf+y*stride,VIEW_WIDTH*3);
    int matched=!strcmp(g_checksum_get_string(hash),surfaces[surface_order[phase]]);
    g_checksum_free(hash);
    return matched;
}
static int show(View *s){
    ViewRecord h;
    if(!io(&h,sizeof h,0)||!view_match(h,VIEW_FRAME,s->token,s->phase)||
       h.a!=VIEW_WIDTH||h.b!=VIEW_HEIGHT||h.c!=VIEW_BYTES)return 0;
    g_autofree unsigned char *raw=g_try_malloc(VIEW_BYTES);
    if(!raw||!io(raw,VIEW_BYTES,0)||!checked_pixels(raw,VIEW_WIDTH*3,s->phase))return 0;
    /* Copy only an exact, independently approved surface to the widget. */
    if(!s->surface)s->surface=gdk_pixbuf_new(GDK_COLORSPACE_RGB,FALSE,8,VIEW_WIDTH,VIEW_HEIGHT);
    if(!s->surface||gdk_pixbuf_get_rowstride(s->surface)!=VIEW_WIDTH*3)return 0;
    memcpy(gdk_pixbuf_get_pixels(s->surface),raw,VIEW_BYTES);
    s->drawn=s->acted=s->waiting=0;
    gtk_widget_queue_draw(s->window);
    while(!s->drawn&&!s->broken)gtk_main_iteration_do(TRUE);
    if(s->broken||!gtk_widget_get_mapped(s->window))return 0;
    GdkWindow *w=gtk_widget_get_window(s->window);
    gdk_display_sync(gdk_window_get_display(w));
    GdkPixbuf *snap=gdk_pixbuf_get_from_window(w,0,0,VIEW_WIDTH,VIEW_HEIGHT);
    int ok=snap&&gdk_pixbuf_get_width(snap)==VIEW_WIDTH&&gdk_pixbuf_get_height(snap)==VIEW_HEIGHT&&
           gdk_pixbuf_get_n_channels(snap)==3&&
           checked_pixels(gdk_pixbuf_read_pixels(snap),gdk_pixbuf_get_rowstride(snap),s->phase);
    g_clear_object(&snap);
    if(!ok||!message(view(VIEW_ACK,s->token,s->phase,VIEW_WIDTH,VIEW_HEIGHT,VIEW_BYTES)))return 0;
    if(s->phase+1==VIEW_FRAMES)return 1;
    s->waiting=1;
    while(!s->acted&&!s->broken)gtk_main_iteration_do(TRUE);
    s->waiting=0;return !s->broken;
}
int main(int argc,char **argv){
    if(argc!=1)return 2;
    alarm(15);
    const struct rlimit core={0,0},cpu={3,3},heap={512u*1024*1024,512u*1024*1024};
    if(setrlimit(RLIMIT_CORE,&core)||setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&heap))return 2;
    ViewRecord boot;
    if(!io(&boot,sizeof boot,0)||!view_match(boot,VIEW_CONNECT,boot.token,0)||
       boot.a!=VIEW_WIDTH||boot.b!=VIEW_HEIGHT||boot.c!=VIEW_FRAMES)return 3;
    if(!gtk_init_check(&argc,&argv)||!GDK_IS_X11_DISPLAY(gdk_display_get_default()))return 4;
    GtkWidget *w=gtk_window_new(GTK_WINDOW_TOPLEVEL);
    View state={.window=w,.token=boot.token};
    gtk_window_set_title(GTK_WINDOW(w),"Lilt | Offline session");
    gtk_window_set_default_size(GTK_WINDOW(w),VIEW_WIDTH,VIEW_HEIGHT);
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
    if(!xid||xid>UINT32_MAX||!message(view(VIEW_FOCUS,state.token,0,(unsigned)xid,VIEW_WIDTH,VIEW_HEIGHT)))return 5;
    for(state.phase=0;state.phase<VIEW_FRAMES;state.phase++)if(!show(&state))return 6;
    unsigned char extra;
    if(!io(&boot,sizeof boot,0)||!view_match(boot,VIEW_END,state.token,VIEW_FRAMES)||boot.a||boot.b||boot.c||
       read(0,&extra,1)!=0)return 7;
    gtk_widget_destroy(w);
    g_clear_object(&state.surface);
    return 0;
}
