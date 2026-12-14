#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#endif
#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "clip.h"
#include "runtime.h"
#include <errno.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef __linux__
#include <sys/mman.h>
#include <sys/resource.h>
#endif

/* All file work happens on the picker's worker. Snapshot both the input and
 * output in anonymous descriptors: no feeding pipe can block a cancelled load.
 * Only this bounded prefix is retained; the player is a separate code path. */
enum {
    INPUT_LIMIT = 16 * 1024 * 1024, CLIP_SECONDS = 8, CLIP_FPS = 15,
    CLIP_RATE = 48000, VIDEO_LIMIT = CLIP_SECONDS * CLIP_FPS * LILT_RGB_BYTES,
    AUDIO_LIMIT = CLIP_SECONDS * CLIP_RATE * 2
};

static gboolean clip_error(GError **err, const char *message) {
    g_set_error_literal(err, G_IO_ERROR, G_IO_ERROR_FAILED, message);
    return FALSE;
}

static int scratch(void) {
    int fd = -1;
#if defined(__linux__) && !defined(LILT_TEST_PORTABLE_FD)
    fd = memfd_create("lilt-preview", MFD_CLOEXEC);
#endif
    if (fd < 0) {
        gchar *name = NULL;
        fd = g_file_open_tmp("lilt-preview-XXXXXX", &name, NULL);
        if (fd < 0) return -1;
        int rc = unlink(name);
        g_free(name);
        if (rc || fcntl(fd, F_SETFD, FD_CLOEXEC) < 0) { close(fd); return -1; }
    }
    return fd;
}

static gboolean snapshot(FILE *f, int fd, guint64 size, GCancellable *cancel) {
    guint8 buf[32768];
    if (fseek(f, 0, SEEK_SET)) return FALSE;
    while (size && !g_cancellable_is_cancelled(cancel)) {
        gsize n = MIN(size, sizeof buf);
        if (fread(buf, 1, n, f) != n) return FALSE;
        for (gsize i = 0; i < n;) {
            ssize_t wrote = write(fd, buf+i, n-i);
            if (wrote < 0 && errno == EINTR) continue;
            if (wrote <= 0) return FALSE;
            i += (gsize)wrote;
        }
        size -= n;
    }
    return !size && lseek(fd, 0, SEEK_SET) == 0;
}

#ifdef __linux__
static void lower_limit(int which, rlim_t n) {
    struct rlimit lim;
    if (getrlimit(which, &lim)) _exit(125);
    lim.rlim_cur = MIN(lim.rlim_cur, n);
    if (setrlimit(which, &lim)) _exit(125);
}
static void child_caps(gpointer unused) {
    (void)unused;
    lower_limit(RLIMIT_CORE, 0);
    lower_limit(RLIMIT_AS, 768 * 1024 * 1024);
    lower_limit(RLIMIT_FSIZE, 24 * 1024 * 1024);
    lower_limit(RLIMIT_CPU, 6);
}
#endif

typedef struct { gboolean done, success; } ExitStatus;
static void exited(GObject *child, GAsyncResult *result, gpointer data) {
    ExitStatus *status = data;
    status->success = g_subprocess_wait_check_finish(G_SUBPROCESS(child), result, NULL);
    status->done = TRUE;
}

static gboolean decode_to_fd(int source, int output, gboolean video, const char *format,
                             GCancellable *cancel, GError **err) {
    /* MOVs with a trailing moov atom need backwards seeks. The cache wrapper
     * only wraps our own stdin snapshot, never a path. External references stay
     * off, even if a container requests a data reference or playlist. */
    gboolean mov = !strcmp(format, "mov");
    const char *args[80] = {
        "ffmpeg", "-v", "error", "-nostdin", "-xerror", "-timelimit", "5",
        "-max_alloc", "33554432", "-max_pixels", "2073600", "-max_streams", "8",
        "-threads", "1", "-filter_threads", "1", "-protocol_whitelist",
        mov ? "pipe,cache" : "pipe", "-f", format, NULL
    };
    guint n = 0;
    while (args[n]) ++n;
    if (mov) {
        args[n++] = "-enable_drefs"; args[n++] = "0";
        args[n++] = "-use_absolute_path"; args[n++] = "0";
        args[n++] = "-read_ahead_limit"; args[n++] = "-1";
    }
    args[n++] = "-i"; args[n++] = mov ? "cache:pipe:0" : "pipe:0";
    const char *picture[] = {
        "-map", "0:V:0", "-an", "-sn", "-dn", "-vf",
        "setpts=PTS-STARTPTS,fps=15,scale=320:180:force_original_aspect_ratio=decrease:"
        "flags=bilinear,pad=320:180:(ow-iw)/2:(oh-ih)/2,setsar=1",
        "-frames:v", "120", "-c:v", "rawvideo", "-threads", "1",
        "-pix_fmt", "rgb24", "-f", "rawvideo", "pipe:1", NULL
    };
    const char *sound[] = {
        "-map", "0:a:0", "-vn", "-sn", "-dn", "-af",
        "aresample=48000,atrim=end_sample=384000,asetpts=PTS-STARTPTS",
        "-t", "8", "-ac", "1", "-ar", "48000", "-c:a", "pcm_s16le",
        "-threads", "1", "-f", "s16le", "pipe:1", NULL
    };
    g_assert(n + MAX(G_N_ELEMENTS(picture), G_N_ELEMENTS(sound)) <= G_N_ELEMENTS(args));
    memcpy(args+n, video ? picture : sound, video ? sizeof picture : sizeof sound);

    int in = fcntl(source, F_DUPFD_CLOEXEC, 3), out = fcntl(output, F_DUPFD_CLOEXEC, 3);
    if (in < 0 || out < 0) {
        if (in >= 0) close(in);
        if (out >= 0) close(out);
        return clip_error(err, "Cannot prepare a decoder.");
    }
    GSubprocessLauncher *launcher = g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_take_stdin_fd(launcher, in);
    g_subprocess_launcher_take_stdout_fd(launcher, out);
    g_subprocess_launcher_unsetenv(launcher, "FFREPORT");
#ifdef __linux__
    g_subprocess_launcher_set_child_setup(launcher, child_caps, NULL, NULL);
#endif
    GSubprocess *child = lilt_media_spawn(launcher, args, err);
    g_object_unref(launcher);
    if (!child) return FALSE;

    /* This dispatches only our private worker context, never another GTK job. */
    GMainContext *ctx = g_main_context_new();
    g_main_context_push_thread_default(ctx);
    ExitStatus status = {0};
    gint64 deadline = g_get_monotonic_time() + 8 * G_USEC_PER_SEC;
    gboolean aborted = FALSE;
    g_subprocess_wait_check_async(child, NULL, exited, &status);
    while (!status.done) {
        g_main_context_iteration(ctx, FALSE);
        if (status.done) break;
        if (!aborted && (g_cancellable_is_cancelled(cancel) ||
                         g_get_monotonic_time() >= deadline)) {
            aborted = TRUE;
            g_subprocess_force_exit(child);
        }
        g_usleep(10000);
    }
    g_main_context_pop_thread_default(ctx);
    g_main_context_unref(ctx);
    g_object_unref(child);
    if (g_cancellable_set_error_if_cancelled(cancel, err)) return FALSE;
    if (aborted) return clip_error(err, "This preview timed out. Choose a smaller clip.");
    if (!status.success) return clip_error(err, video ?
        "Cannot decode video. Choose a supported camera clip up to 1080p." :
        "No decodable audio. Choose a clip with an audio track.");
    return TRUE;
}

static gboolean retain(int fd, LiltTrack *track, gboolean video, GError **err) {
    struct stat st;
    guint stride = video ? LILT_RGB_BYTES : 2;
    if (fstat(fd, &st) || st.st_size <= 0 || st.st_size > (video ? VIDEO_LIMIT : AUDIO_LIMIT) ||
        st.st_size % stride || lseek(fd, 0, SEEK_SET))
        return clip_error(err, "No complete preview samples.");
    gsize size = (gsize)st.st_size;
    guint8 *buf = g_try_malloc(size);
    if (!buf) return clip_error(err, "Not enough memory for this preview.");
    for (gsize i = 0; i < size;) {
        ssize_t got = read(fd, buf+i, size-i);
        if (got < 0 && errno == EINTR) continue;
        if (got <= 0) { g_free(buf); return clip_error(err, "Incomplete preview."); }
        i += (gsize)got;
    }
    track->clip = g_bytes_new_take(buf, size);
    track->count = (guint)size / stride;
    if (video) {
        track->w = LILT_VIDEO_WIDTH; track->h = LILT_VIDEO_HEIGHT;
        track->fps_num = CLIP_FPS; track->fps_den = 1;
    } else {
        track->rate = CLIP_RATE;
        track->channels = 1;
    }
    return TRUE;
}

gboolean lilt_clip_decode(FILE *file, guint64 size, LiltTrack *track,
                          GCancellable *cancel, GError **err) {
    gboolean video = track->kind == LILT_Y4M;
    if (size > INPUT_LIMIT) return clip_error(err, "Choose a compressed clip up to 16 MiB.");
    guint8 h[12];
    if (fseek(file, 0, SEEK_SET) || fread(h, 1, sizeof h, file) != sizeof h)
        return clip_error(err, "Cannot read this clip.");
    const char *format = NULL;
    if (!memcmp(h+4, "ftyp", 4)) format = "mov";
    else if (!memcmp(h, "\x1a\x45\xdf\xa3", 4)) format = "matroska";
    else if (!video && !memcmp(h, "OggS", 4)) format = "ogg";
    else if (!video && !memcmp(h, "fLaC", 4)) format = "flac";
    else if (!video && (!memcmp(h, "ID3", 3) ||
             (h[0] == 0xff && (h[1] & 0xe6) == 0xe2))) format = "mp3";
    if (!format) return clip_error(err, video ? "Choose MP4, WebM or Y4M." :
                                   "Choose WAV, MP3, Ogg, FLAC, M4A, MP4 or WebM.");
    int in = scratch(), out = scratch();
    gboolean ok = FALSE;
    if (in < 0 || out < 0 || !snapshot(file, in, size, cancel)) {
        if (!g_cancellable_set_error_if_cancelled(cancel, err))
            clip_error(err, "Unable to prepare this local file.");
    } else if (decode_to_fd(in, out, video, format, cancel, err)) {
        ok = retain(out, track, video, err);
    }
    if (in >= 0) close(in);
    if (out >= 0) close(out);
    return ok;
}
