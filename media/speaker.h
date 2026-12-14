#ifndef LILT_SPEAKER_H
#define LILT_SPEAKER_H
#include <glib.h>
#include <string.h>
/* Shared, optional SDL2 audio output for native and inline playback.
 * SDL2 is optional and resolved only on an explicit Unmute action. The ABI
 * below follows the public SDL2 SDL_AudioSpec layout, not SDL3. */
#include <dlfcn.h>

enum { SAMPLE_RATE=24000, AUDIO_BLOCK=SAMPLE_RATE / 24 * 2,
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

static inline guint32 lilt_speaker_open(void) {
    if (!audio_driver()) return 0;
#ifdef LILT_REQUIRE_DUMMY
    if (g_strcmp0(g_getenv("SDL_AUDIODRIVER"),"dummy")!=0) return 0;
#endif
    if (output.InitSubSystem(SDL_AUDIO_SUBSYSTEM)) return 0;
#ifdef LILT_REQUIRE_DUMMY
    if (g_strcmp0(output.GetCurrentAudioDriver(),"dummy")!=0) {
        output.QuitSubSystem(SDL_AUDIO_SUBSYSTEM);
        return 0;
    }
#endif
    OutputSpec spec={.freq=SAMPLE_RATE,.format=SDL_SIGNED_16LE,.channels=1,.samples=512};
    guint32 device=output.OpenAudioDevice(NULL,0,&spec,NULL,0); /* output only */
    if (!device) output.QuitSubSystem(SDL_AUDIO_SUBSYSTEM);
    return device;
}
static inline void lilt_speaker_close(guint32 device) {
    if (device) {
        output.PauseAudioDevice(device,1);
        output.ClearQueuedAudio(device);
        output.CloseAudioDevice(device);
        output.QuitSubSystem(SDL_AUDIO_SUBSYSTEM);
    }
}
#endif
