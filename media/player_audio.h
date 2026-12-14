#include "speaker.h"
struct SoundFeed {
    LocalMovie *owner;
    GSubprocess *proc;
    GCancellable *cancel;
    guint32 device;
    gboolean ready, busy;
    guint8 pcm[AUDIO_BLOCK];
    guint blocks;
};
static void free_sound(SoundFeed *a) {
    g_clear_object(&a->proc);
    g_clear_object(&a->cancel);
    g_free(a);
}
static void detach_sound(LocalMovie *m) {
    SoundFeed *a=m->audio;
    if (!a) return;
    m->audio=NULL;
    a->owner=NULL;
    if (a->cancel) g_cancellable_cancel(a->cancel);
    if (a->proc) g_subprocess_force_exit(a->proc);
    lilt_speaker_close(a->device);
    if (!a->busy) free_sound(a);
}
static void sound_off(LocalMovie *m, const char *message) {
    detach_sound(m);
    gtk_button_set_label(GTK_BUTTON(m->sound_button),"Unmute");
    gtk_label_set_text(GTK_LABEL(m->sound_status),message);
}
static void sound_ready(GObject *stream, GAsyncResult *result, gpointer data) {
    SoundFeed *a=data;
    gsize count=0;
    gboolean ok=g_input_stream_read_all_finish(G_INPUT_STREAM(stream),result,&count,NULL);
    a->busy=FALSE;
    LocalMovie *m=a->owner;
    if (!m) { free_sound(a); return; }
    if (!ok || !count) {
        sound_off(m,a->blocks ? "Audio ended" : "No audio track");
    } else {
        if (count < AUDIO_BLOCK) memset(a->pcm+count,0,AUDIO_BLOCK-count);
        a->ready=TRUE;
    }
    if (m->feed) pump_movie(m->feed);
}
static void sound_next(SoundFeed *a) {
    a->busy=TRUE;
    a->ready=FALSE;
    g_input_stream_read_all_async(g_subprocess_get_stdout_pipe(a->proc),a->pcm,
        AUDIO_BLOCK,G_PRIORITY_DEFAULT,a->cancel,sound_ready,a);
}
static void sound_on(LocalMovie *m) {
    if (m->audio || !m->feed) return;
    SoundFeed *a=g_new0(SoundFeed,1);
    a->owner=m;
    m->audio=a;
    a->device=lilt_speaker_open();
    if (!a->device) goto unavailable;
    int fd=movie_fd(m,NULL);
    if (fd < 0) goto unavailable;
    GSubprocessLauncher *launcher=g_subprocess_launcher_new(
        G_SUBPROCESS_FLAGS_STDOUT_PIPE | G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_take_stdin_fd(launcher,fd);
    g_subprocess_launcher_unsetenv(launcher,"FFREPORT");
    /* Convert the next video frame timestamp to an exact integer microsecond value.
     * A fresh decoder seeks to the same PTS on enable, replay or a seek. */
    char seek[32];
    g_snprintf(seek,sizeof seek,"%u.%06u",m->frame/FPS,
        (guint)((guint64)(m->frame%FPS)*G_USEC_PER_SEC/FPS));
    const char *args[64] = {
        "ffmpeg","-nostdin","-loglevel","error","-max_alloc","33554432",
        "-timelimit","180","-threads","1","-max_pixels","8388608",
        "-protocol_whitelist","pipe","-f",m->mov?"mov":"matroska",NULL
    };
    guint n=0;
    while (args[n]) ++n;
    if (m->mov) {
        args[n++]="-enable_drefs"; args[n++]="0";
        args[n++]="-use_absolute_path"; args[n++]="0";
    }
    const char *tail[]={
        "-i","pipe:0","-ss",seek,"-t","300","-map","0:a:0",
        "-vn","-sn","-dn","-filter_threads","1",
        "-af","aresample=async=1:first_pts=0","-ac","1","-ar","24000",
        "-c:a","pcm_s16le","-threads","1","-f","s16le","pipe:1",NULL
    };
    g_assert(n+G_N_ELEMENTS(tail)<=G_N_ELEMENTS(args));
    memcpy(args+n,tail,sizeof tail);
#ifdef LILT_MEDIA_ISOLATED
    if (m->bytes)
        a->proc=lilt_decode_spawn(launcher,"pcm",m->mov,g_bytes_get_size(m->bytes),
                                  m->frame,0,0,NULL);
    else
#endif
        a->proc=lilt_media_spawn(launcher,args,NULL);
    g_object_unref(launcher);
    if (!a->proc) goto unavailable;
    a->cancel=g_cancellable_new();
    gtk_button_set_label(GTK_BUTTON(m->sound_button),"Mute");
    gtk_label_set_text(GTK_LABEL(m->sound_status),"Sound on");
    sound_next(a);
    return;
unavailable:
    sound_off(m,"Audio unavailable");
}
static void toggle_sound(GtkButton *button,gpointer data) {
    (void)button;
    LocalMovie *m=data;
    if (m->audio) {
        sound_off(m,"Muted");
        if (m->feed) pump_movie(m->feed);
    } else sound_on(m);
}
