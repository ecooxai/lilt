/* Private player implementation; included after movie_fd and advance prototypes.
 * SDL2 is optional and resolved only on an explicit Unmute action. The ABI
 * below follows the public SDL2 SDL_AudioSpec layout, not SDL3. */
#include <dlfcn.h>

enum { SAMPLE_RATE=24000, AUDIO_BLOCK=SAMPLE_RATE / FPS * 2,
       SDL_AUDIO_SUBSYSTEM=0x10, SDL_SIGNED_16LE=0x8010 };
typedef struct {
    int freq;
    guint16 format;
    guint8 channels, silence;
    guint16 samples, padding;
    guint32 size;
    void (*callback)(void *, guint8 *, int);
    void *userdata;
} OutputSpec;

typedef struct {
    int (*InitSubSystem)(guint32);
    void (*QuitSubSystem)(guint32);
    const char *(*GetCurrentAudioDriver)(void);
    guint32 (*OpenAudioDevice)(const char *,int,const OutputSpec *,OutputSpec *,int);
    void (*CloseAudioDevice)(guint32);
    void (*PauseAudioDevice)(guint32,int);
    int (*QueueAudio)(guint32,const void *,guint32);
    guint32 (*GetQueuedAudioSize)(guint32);
    void (*ClearQueuedAudio)(guint32);
} Speaker;

struct SoundFeed {
    LocalMovie *owner;
    GSubprocess *proc;
    GCancellable *cancel;
    guint32 device;
    gboolean ready, busy, initialized;
    guint8 pcm[AUDIO_BLOCK];
    guint blocks;
};
static Speaker output;
static gboolean audio_driver(void) {
    static void *library;
    if (library) return TRUE;
#ifdef __APPLE__
    const char *files[] = {
        "/opt/homebrew/opt/sdl2/lib/libSDL2-2.0.0.dylib",
        "/usr/local/opt/sdl2/lib/libSDL2-2.0.0.dylib",
        "/opt/homebrew/opt/sdl2/lib/libSDL2.dylib",
        "/usr/local/opt/sdl2/lib/libSDL2.dylib",
        "/opt/homebrew/lib/libSDL2-2.0.0.dylib",
        "/usr/local/lib/libSDL2-2.0.0.dylib",
        "libSDL2-2.0.0.dylib", NULL
    };
#else
    const char *files[] = {"libSDL2-2.0.so.0", NULL};
#endif
    for (int i=0; !library && files[i]; ++i) library=dlopen(files[i],RTLD_LOCAL|RTLD_NOW);
    if (!library) return FALSE;
#define LOAD_PLAYER_SYMBOL(symbol) do {                                      \
        void *addr=dlsym(library,"SDL_" #symbol);                            \
        if (!addr) { dlclose(library); library=NULL; return FALSE; }         \
        G_STATIC_ASSERT(sizeof output.symbol == sizeof addr);                 \
        memcpy(&output.symbol,&addr,sizeof addr);                             \
    } while (0)
    LOAD_PLAYER_SYMBOL(InitSubSystem);
    LOAD_PLAYER_SYMBOL(QuitSubSystem);
    LOAD_PLAYER_SYMBOL(GetCurrentAudioDriver);
    LOAD_PLAYER_SYMBOL(OpenAudioDevice);
    LOAD_PLAYER_SYMBOL(CloseAudioDevice);
    LOAD_PLAYER_SYMBOL(PauseAudioDevice);
    LOAD_PLAYER_SYMBOL(QueueAudio);
    LOAD_PLAYER_SYMBOL(GetQueuedAudioSize);
    LOAD_PLAYER_SYMBOL(ClearQueuedAudio);
#undef LOAD_PLAYER_SYMBOL
    return TRUE;
}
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
    if (a->device) {
        output.PauseAudioDevice(a->device,1);
        output.ClearQueuedAudio(a->device);
        output.CloseAudioDevice(a->device);
    }
    if (a->initialized) output.QuitSubSystem(SDL_AUDIO_SUBSYSTEM);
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
    if (!audio_driver()) { sound_off(m,"Install SDL2"); return; }
#ifdef LILT_REQUIRE_DUMMY
    if (g_strcmp0(g_getenv("SDL_AUDIODRIVER"),"dummy") != 0) {
        sound_off(m,"Dummy only"); return;
    }
#endif
    SoundFeed *a=g_new0(SoundFeed,1);
    a->owner=m;
    m->audio=a;
    if (output.InitSubSystem(SDL_AUDIO_SUBSYSTEM)) goto unavailable;
    a->initialized=TRUE;
#ifdef LILT_REQUIRE_DUMMY
    if (g_strcmp0(output.GetCurrentAudioDriver(),"dummy") != 0) goto unavailable;
#endif
    OutputSpec spec={.freq=SAMPLE_RATE,.format=SDL_SIGNED_16LE,.channels=1,.samples=512};
    /* SDL2's iscapture argument is always zero: this is output only. */
    a->device=output.OpenAudioDevice(NULL,0,&spec,NULL,0);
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
