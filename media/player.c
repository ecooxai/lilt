#define _POSIX_C_SOURCE 200809L
#include "player.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

enum { PW=640, PH=360, CHANNELS=4, FRAME_BYTES=PW*PH*CHANNELS,
       FPS=24, DURATION_CAP=300, MAX_FILE_BYTES=256*1024*1024 };
typedef struct LocalMovie LocalMovie;

/* Exactly one outstanding async operation at a time; detach on Stop/close.
 * An outstanding callback retains only this structure, never any GTK objects. */
typedef struct {
    LocalMovie *owner;
    GSubprocess *proc;
    GCancellable *cancel;
    guint timer;
    gboolean busy, ready, eof;
    gint64 due;
    guint8 pixels[FRAME_BYTES];
} MovieFeed;

struct LocalMovie {
    GtkWidget *window, *view, *toggle, *status, *time, *stop;
    cairo_surface_t *image;
    char *filename;
    struct stat file;
    gboolean mov, paused;
    guint frame;
    MovieFeed *feed;
};

static void pump_movie(MovieFeed *feed);

static gboolean movie_error(GError **err, const char *msg) {
    g_set_error_literal(err, G_IO_ERROR, G_IO_ERROR_FAILED, msg);
    return FALSE;
}
static int movie_fd(LocalMovie *m, GError **err) {
    struct stat st;
    int fd = open(m->filename, O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0 || fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size != m->file.st_size ||
        st.st_dev != m->file.st_dev || st.st_ino != m->file.st_ino) {
        if (fd >= 0) close(fd);
        movie_error(err,"Cannot read this file or it has changed. Choose it again.");
        return -1;
    }
    guint8 sig[12];
    if (pread(fd,sig,sizeof sig,0) != (ssize_t)sizeof sig ||
        (m->mov ? memcmp(sig+4,"ftyp",4) : memcmp(sig,"\x1a\x45\xdf\xa3",4))) {
        close(fd);
        movie_error(err,"The file does not match its MP4 or WebM extension.");
        return -1;
    }
    return fd;
}

static void free_feed(MovieFeed *feed) {
    g_clear_object(&feed->cancel);
    g_clear_object(&feed->proc);
    g_free(feed);
}

static void detach_feed(LocalMovie *m) {
    MovieFeed *feed = m->feed;
    if (!feed) return;
    m->feed = NULL;
    feed->owner = NULL;
    if (feed->timer) g_source_remove(feed->timer);
    g_cancellable_cancel(feed->cancel);
    if (!feed->eof) g_subprocess_force_exit(feed->proc);
    if (!feed->busy) free_feed(feed);
}

static void set_state(LocalMovie *m, const char *message) {
    gtk_label_set_text(GTK_LABEL(m->status), message);
    gtk_button_set_label(GTK_BUTTON(m->toggle),
                         m->feed && !m->paused ? "Pause" : "Play");
    gtk_widget_set_sensitive(m->stop,m->feed || m->frame);
}
static void update_time(LocalMovie *m) {
    char buf[64];
    g_snprintf(buf,sizeof buf,"%02u:%02u",m->frame/FPS/60,m->frame/FPS%60);
    gtk_label_set_text(GTK_LABEL(m->time),buf);
}

static void finish_movie(GObject *proc, GAsyncResult *result, gpointer data) {
    MovieFeed *feed = data;
    gboolean ok = g_subprocess_wait_check_finish(G_SUBPROCESS(proc),result,NULL);
    feed->busy = FALSE;
    feed->eof = TRUE;
    LocalMovie *m = feed->owner;
    if (!m) { free_feed(feed); return; }
    detach_feed(m);
    set_state(m, (!ok || !m->frame) ? "Could not decode. Try WebM or fast-start MP4."
                     : m->frame >= FPS*DURATION_CAP ? "Reached the five-minute clip limit." : "Ended");
}

static void frame_ready(GObject *stream, GAsyncResult *result, gpointer data) {
    MovieFeed *feed = data;
    gsize bytes=0;
    gboolean ok = g_input_stream_read_all_finish(G_INPUT_STREAM(stream),result,&bytes,NULL);
    feed->busy = FALSE;
    LocalMovie *m = feed->owner;
    if (!m) { free_feed(feed); return; }
    if (!ok || (bytes && bytes!=FRAME_BYTES)) {
        detach_feed(m);
        set_state(m,"Could not read a complete frame.");
    } else if (!bytes) {
        feed->busy = TRUE;
        g_subprocess_wait_check_async(feed->proc,feed->cancel,finish_movie,feed);
    } else {
        feed->ready = TRUE;
        pump_movie(feed);
    }
}

static gboolean next_frame(gpointer data) {
    MovieFeed *feed = data;
    feed->timer = 0;
    pump_movie(feed);
    return G_SOURCE_REMOVE;
}

static void pump_movie(MovieFeed *feed) {
    LocalMovie *m = feed->owner;
    if (m->paused || feed->busy || feed->timer) return;
    if (feed->ready) {
        gint64 now = g_get_monotonic_time();
        if (now < feed->due) {
            feed->timer = g_timeout_add((guint)((feed->due-now+999)/1000), next_frame, feed);
            return;
        }
        cairo_surface_flush(m->image);
        memcpy(cairo_image_surface_get_data(m->image), feed->pixels, FRAME_BYTES);
        cairo_surface_mark_dirty(m->image);
        gtk_widget_queue_draw(m->view);
        if (!feed->due) set_state(m,"Playing");
        m->frame++;
        if (!(m->frame % FPS)) update_time(m);
        feed->due = MAX(now - G_USEC_PER_SEC/FPS,feed->due) + G_USEC_PER_SEC/FPS;
        if (feed->due <= now) feed->due = now + G_USEC_PER_SEC/FPS;
        feed->ready = FALSE;
    }
    feed->busy = TRUE;
    g_input_stream_read_all_async(g_subprocess_get_stdout_pipe(feed->proc),
        feed->pixels,FRAME_BYTES,G_PRIORITY_DEFAULT,feed->cancel,frame_ready,feed);
}

static gboolean start_movie(LocalMovie *m, guint seconds, GError **err) {
    int fd = movie_fd(m,err);
    if (fd < 0) return FALSE;
    GSubprocessLauncher *launcher = g_subprocess_launcher_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    /* Never pass a user path to the child, shell, network, concat or playlist parser.
     * pipe:0 refers to one already-validated regular file. External MOV tracks off. */
    g_subprocess_launcher_take_stdin_fd(launcher, fd);
    g_subprocess_launcher_unsetenv(launcher, "FFREPORT");
    seconds = MIN(seconds, DURATION_CAP-1);
    char seek[16], length[16];
    g_snprintf(seek,sizeof seek,"%u",seconds);
    g_snprintf(length,sizeof length,"%u",DURATION_CAP-seconds);
    const char *args[64] = {
        "ffmpeg", "-nostdin", "-loglevel", "error",
        "-max_alloc", "33554432", "-timelimit", "180", "-threads", "1",
        "-max_pixels", "8388608", "-protocol_whitelist", "pipe",
        "-f", m->mov ? "mov" : "matroska", NULL
    };
    guint n = 0;
    while (args[n]) ++n;
    if (m->mov) {
        args[n++] = "-enable_drefs"; args[n++] = "0";
        args[n++] = "-use_absolute_path"; args[n++] = "0";
    }
    const char *tail[] = {
        "-i", "pipe:0", "-ss", seek, "-t", length, "-map", "0:v:0",
        "-an", "-sn", "-dn", "-filter_threads", "1",
        "-vf", "fps=24,scale=640:360:force_original_aspect_ratio=decrease,"
               "pad=640:360:(ow-iw)/2:(oh-ih)/2:color=black,setsar=1",
        "-c:v", "rawvideo", "-threads", "1", "-pix_fmt",
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
        "bgra",
#else
        "argb",
#endif
        "-f", "rawvideo", "pipe:1", NULL
    };
    g_assert(n+G_N_ELEMENTS(tail) <= G_N_ELEMENTS(args));
    memcpy(args+n,tail,sizeof tail);
    GSubprocess *proc = g_subprocess_launcher_spawnv(launcher,args,err);
    g_object_unref(launcher);
    if (!proc) return FALSE;
    detach_feed(m);
    m->feed = g_new0(MovieFeed,1);
    m->feed->owner = m;
    m->feed->proc = proc;
    m->feed->cancel = g_cancellable_new();
    m->paused = FALSE;
    m->frame = seconds * FPS;
    set_state(m, seconds ? "Seeking…" : "Opening…");
    update_time(m);
    pump_movie(m->feed);
    return TRUE;
}

static gboolean paint_movie(GtkWidget *view, cairo_t *cr, gpointer data) {
    LocalMovie *m = data;
    int w = gtk_widget_get_allocated_width(view), h = gtk_widget_get_allocated_height(view);
    double zoom = MIN(w/(double)PW,h/(double)PH);
    cairo_set_source_rgb(cr,0,0,0);
    cairo_paint(cr);
    if (zoom > 0) {
        cairo_translate(cr,(w-PW*zoom)/2.0,(h-PH*zoom)/2.0);
        cairo_scale(cr,zoom,zoom);
        cairo_set_source_surface(cr,m->image,0,0);
        cairo_paint(cr);
    }
    return TRUE;
}

static void movie_gone(GtkWidget *widget,gpointer data) {
    (void)widget;
    LocalMovie *m = data;
    detach_feed(m);
    cairo_surface_destroy(m->image);
    g_free(m->filename);
    g_free(m);
}

static void play_from(LocalMovie *m, guint seconds) {
    GError *err = NULL;
    if (!start_movie(m,seconds,&err)) {
        set_state(m,err->message);
        g_error_free(err);
    }
}
static void movie_toggle(GtkButton *button,gpointer data) {
    (void)button;
    LocalMovie *m = data;
    if (!m->feed) { play_from(m,0); return; }
    m->paused = !m->paused;
    set_state(m,m->paused ? "Paused" : "Playing");
    if (!m->paused) {
        m->feed->due = 0;
        pump_movie(m->feed);
    }
}
static void movie_stop(GtkButton *button,gpointer data) {
    (void)button;
    LocalMovie *m = data;
    detach_feed(m);
    m->frame = 0;
    cairo_surface_flush(m->image);
    memset(cairo_image_surface_get_data(m->image),0,FRAME_BYTES);
    cairo_surface_mark_dirty(m->image);
    gtk_widget_queue_draw(m->view);
    set_state(m,"Stopped");
    update_time(m);
}
static void movie_back(GtkButton *button,gpointer data) {
    (void)button;
    LocalMovie *m = data;
    guint sec = m->frame/FPS;
    play_from(m,sec > 5 ? sec-5 : 0);
}
static void movie_forward(GtkButton *button,gpointer data) {
    (void)button;
    LocalMovie *m = data;
    play_from(m,m->frame/FPS+5);
}
static GtkWidget *control(GtkWidget *bar, const char *text, GCallback action, LocalMovie *m) {
    GtkWidget *widget = gtk_button_new_with_label(text);
    gtk_box_pack_start(GTK_BOX(bar),widget,FALSE,FALSE,0);
    g_signal_connect(widget,"clicked",action,m);
    return widget;
}

gboolean lilt_player_open(GtkWindow *parent, const char *filename, GError **err) {
    if (!filename || !g_path_is_absolute(filename))
        return movie_error(err,"Select an absolute local MP4 or WebM path.");
    const char *suffix = strrchr(filename,'.');
    if (!suffix || (g_ascii_strcasecmp(suffix,".mp4") && g_ascii_strcasecmp(suffix,".webm")))
        return movie_error(err,"Only local MP4 and WebM files are supported here.");
    struct stat st;
    if (lstat(filename,&st) || !S_ISREG(st.st_mode) ||
        st.st_size < 12 || st.st_size > MAX_FILE_BYTES)
        return movie_error(err,"Choose a regular local video file of up to 256 MiB.");
    LocalMovie *m = g_new0(LocalMovie,1);
    m->file = st;
    m->mov = !g_ascii_strcasecmp(suffix,".mp4");
    m->filename = g_strdup(filename);
    m->image = cairo_image_surface_create(CAIRO_FORMAT_RGB24,PW,PH);
    if (cairo_surface_status(m->image)!=CAIRO_STATUS_SUCCESS ||
        cairo_image_surface_get_stride(m->image)!=PW*CHANNELS) {
        movie_gone(NULL,m);
        return movie_error(err,"Could not allocate a video surface.");
    }
    m->window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_default_size(GTK_WINDOW(m->window),750,486);
    gtk_window_set_title(GTK_WINDOW(m->window),"Lilt · Local video");
    if (parent) {
        gtk_window_set_transient_for(GTK_WINDOW(m->window),parent);
        gtk_window_set_destroy_with_parent(GTK_WINDOW(m->window),TRUE);
    }
    g_signal_connect(m->window,"destroy",G_CALLBACK(movie_gone),m);
    GtkWidget *layout = gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
    gtk_container_add(GTK_CONTAINER(m->window),layout);
    m->view = gtk_drawing_area_new();
    gtk_widget_set_size_request(m->view,320,180);
    g_signal_connect(m->view,"draw",G_CALLBACK(paint_movie),m);
    gtk_box_pack_start(GTK_BOX(layout),m->view,TRUE,TRUE,0);
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL,8);
    gtk_container_set_border_width(GTK_CONTAINER(bar),10);
    gtk_box_pack_start(GTK_BOX(layout),bar,FALSE,FALSE,0);
    m->toggle = control(bar,"Pause",G_CALLBACK(movie_toggle),m);
    m->stop = control(bar,"Stop",G_CALLBACK(movie_stop),m);
    control(bar,"−5 s",G_CALLBACK(movie_back),m);
    control(bar,"+5 s",G_CALLBACK(movie_forward),m);
    m->time = gtk_label_new("00:00");
    gtk_box_pack_start(GTK_BOX(bar),m->time,FALSE,FALSE,0);
    m->status = gtk_label_new("Opening…");
    gtk_label_set_ellipsize(GTK_LABEL(m->status), PANGO_ELLIPSIZE_END);
    gtk_label_set_xalign(GTK_LABEL(m->status),0);
    gtk_box_pack_start(GTK_BOX(bar),m->status,TRUE,TRUE,0);
    GtkWidget *note = gtk_label_new("Video only · 5 min max");
    gtk_style_context_add_class(gtk_widget_get_style_context(note),"dim-label");
    gtk_box_pack_end(GTK_BOX(bar),note,FALSE,FALSE,0);
    if (!start_movie(m,0,err)) {
        gtk_widget_destroy(m->window);
        return FALSE;
    }
    gtk_widget_show_all(m->window);
    return TRUE;
}
