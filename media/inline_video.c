#if defined(__APPLE__) && !defined(_DARWIN_C_SOURCE)
#define _DARWIN_C_SOURCE 1
#endif
#define _GNU_SOURCE
#define _POSIX_C_SOURCE 200809L
#include "inline_video.h"
#include <gio/gio.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef LILT_MEDIA_ISOLATED
#include "decoder/launch.h"
#else
#include "runtime.h"
#endif
#ifdef __linux__
#include <sys/mman.h>
#include <sys/resource.h>
#endif

/* Streaming, fixed-rate video from a caller-authorized clip. Only the GLib/GIO
 * application process ever sees this API. No URLs, filenames, options, shell,
 * capture devices, external references, playlist parser or audio output. */
enum {
    MAX_CLIP=16*1024*1024, RATE=24, MAX_SECONDS=300,
    MAX_FRAME_COUNT=RATE*MAX_SECONDS, MAX_INPUT_AREA=1920*1080,
    MAX_OUTPUT_WIDTH=1280, MAX_OUTPUT_HEIGHT=720, READ_SLICE_MS=25
};
struct LiltVideo {
    GBytes *bytes;
    /* Optional audio decoder. Only the worker owns it; cancellation reads
     * the parent's atomic stop flag rather than racing a sidecar pointer. */
    LiltVideo *pcm, *owner;
    GSubprocess *child;
    int fd;
    gboolean mov, eof, failed;
    gint cancelled;
    int width, height;
    guint index;
    gint64 duration;
    guint8 *pixels;
};

static gboolean fail_video(GError **err, const char *message) {
    g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_FAILED,message);
    return FALSE;
}

static gboolean cancelled(const LiltVideo *v) {
    if (v->owner) v=v->owner;
    return g_atomic_int_get(&v->cancelled) != 0;
}
void lilt_video_cancel(LiltVideo *v) {
    if (v) g_atomic_int_set(&v->cancelled,1);
}

static int clip_fd(LiltVideo *v, GError **err) {
    int fd=-1;
#if defined(__linux__) && !defined(LILT_TEST_PORTABLE_FD)
    fd=memfd_create("lilt-video",MFD_CLOEXEC);
#endif
    if (fd < 0) {
        char *file=NULL;
        fd=g_file_open_tmp("lilt-XXXXXX",&file,err);
        if (fd<0) return -1;
        int rc=unlink(file);
        g_free(file);
        if (rc || fcntl(fd,F_SETFD,FD_CLOEXEC)<0) goto fail;
    }
    gsize remaining=0;
    const guint8 *p=g_bytes_get_data(v->bytes,&remaining);
    while (remaining && !cancelled(v)) {
        ssize_t n=write(fd,p,MIN(remaining,(gsize)65536));
        if (n<0 && errno==EINTR) continue;
        if (n<=0) goto fail;
        p+=n;
        remaining-=(gsize)n;
    }
    if (!remaining && lseek(fd,0,SEEK_SET)==0) return fd;
fail:
    close(fd);
    fail_video(err,"Cannot prepare media input.");
    return -1;
}

static void terminate_video(LiltVideo *v) {
    if (v->child) {
        /* GSubprocess reaps even if the caller releases the last reference. */
        g_subprocess_force_exit(v->child);
        g_clear_object(&v->child);
    }
    if (v->fd>=0) { close(v->fd); v->fd=-1; }
}

void lilt_video_reset_pcm(LiltVideo *v) {
    if (v && v->pcm) {
        lilt_video_free(v->pcm);
        v->pcm=NULL;
    }
}

void lilt_video_free(LiltVideo *v) {
    if (!v) return;
    lilt_video_reset_pcm(v);
    terminate_video(v);
    g_clear_pointer(&v->bytes,g_bytes_unref);
    g_free(v->pixels);
    g_free(v);
}

#ifdef __linux__
/* Runs in the child after fork, before exec. Only async-signal-safe operations.
 * Retain any stricter inherited limits and do not change the browser's limits. */
static void child_bounds(gpointer unused) {
    (void)unused;
    struct rlimit cap;
    if (getrlimit(RLIMIT_AS,&cap)==0) {
        cap.rlim_cur=MIN(cap.rlim_cur,(rlim_t)768*1024*1024);
        if (setrlimit(RLIMIT_AS,&cap)) _exit(125);
    }
    if (getrlimit(RLIMIT_CORE,&cap)==0) {
        cap.rlim_cur=0;
        if (setrlimit(RLIMIT_CORE,&cap)) _exit(125);
    }
}
#endif

static gboolean launch_decoder(LiltVideo *v, gboolean probe, GError **err) {
    int input=clip_fd(v,err);
    if (input<0) return FALSE;
    int p[2]={-1,-1};
#if defined(__linux__) && !defined(LILT_TEST_PORTABLE_FD)
    int rc=pipe2(p,O_CLOEXEC);
#else
    int rc=pipe(p);
    if (!rc && (fcntl(p[0],F_SETFD,FD_CLOEXEC)<0 || fcntl(p[1],F_SETFD,FD_CLOEXEC)<0)) rc=-1;
#endif
    if (rc || fcntl(p[0],F_SETFL,O_NONBLOCK)<0) {
        close(input);
        if (p[0]>=0) close(p[0]);
        if (p[1]>=0) close(p[1]);
        return fail_video(err,"Cannot create decoder output pipe.");
    }
    GSubprocessLauncher *launcher=g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_take_stdin_fd(launcher,input);
    g_subprocess_launcher_take_stdout_fd(launcher,p[1]);
    g_subprocess_launcher_unsetenv(launcher,"FFREPORT");
#ifdef __linux__
    g_subprocess_launcher_set_child_setup(launcher,child_bounds,NULL,NULL);
#endif
#ifdef LILT_MEDIA_ISOLATED
    v->child=lilt_decode_spawn(launcher,probe ? "probe" : v->owner ? "pcm" : "frames",
                              v->mov,g_bytes_get_size(v->bytes),v->index,v->width,v->height,err);
#else
    /* The demuxer is fixed, not guessed from the input. Each decoder gets a
     * separate, seekable snapshot, not a writable pipe requiring a producer. */
    const char *args[80]={
        probe ? "ffprobe" : "ffmpeg", "-v","error",
        "-threads","1","-max_alloc","33554432","-max_pixels","2073600",
        "-protocol_whitelist","pipe","-f",v->mov?"mov":"matroska",NULL
    };
    guint n=0;
    while (args[n]) n++;
    if (v->mov) {
        args[n++]="-enable_drefs"; args[n++]="0";
        args[n++]="-use_absolute_path"; args[n++]="0";
    }
    char filters[192], limit[20];
    if (probe) {
        const char *tail[]={
            "-select_streams","v:0","-show_entries","stream=width,height,duration:format=duration",
            "-of","default=nw=1","-i","pipe:0",NULL
        };
        g_assert(n+G_N_ELEMENTS(tail)<=G_N_ELEMENTS(args));
        memcpy(args+n,tail,sizeof tail);
    } else if (v->owner) {
        /* The same cadence as normalized video: 1,000 mono samples per
         * presentation slot. Trim after resampling for sample-accurate seeks. */
        g_snprintf(filters,sizeof filters,
            "aresample=24000:async=1:first_pts=0,atrim=start_sample=%u,asetpts=PTS-STARTPTS",
            v->index*1000u);
        const char *tail[]={
            "-nostdin","-xerror","-timelimit","90","-i","pipe:0",
            "-map","0:a:0","-vn","-sn","-dn","-filter_threads","1",
            "-af",filters,"-ac","1","-ar","24000","-t","300",
            "-c:a","pcm_s16le","-threads","1","-f","s16le","pipe:1",NULL
        };
        g_assert(n+G_N_ELEMENTS(tail)<=G_N_ELEMENTS(args));
        memcpy(args+n,tail,sizeof tail);
    } else {
        /* A normalized 24fps timeline makes PTS and frame-exact seeks consistent
         * for both formats. Trim after fps conversion, before expensive scaling. */
        g_snprintf(filters,sizeof filters,
                   "setpts=PTS-STARTPTS,fps=24,trim=start_frame=%u,setpts=PTS-STARTPTS,"
                   "scale=%d:%d:flags=bilinear,setsar=1",v->index,v->width,v->height);
        g_snprintf(limit,sizeof limit,"%u",MAX_FRAME_COUNT-v->index);
        const char *tail[]={
            "-nostdin","-xerror","-timelimit","90","-noautorotate","-i","pipe:0",
            "-map","0:v:0","-an","-sn","-dn","-filter_threads","1",
            "-vf",filters,"-frames:v",limit,"-c:v","rawvideo","-threads","1",
            "-pix_fmt",
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
            "bgra",
#else
            "argb",
#endif
            "-f","rawvideo","pipe:1",NULL
        };
        g_assert(n+G_N_ELEMENTS(tail)<=G_N_ELEMENTS(args));
        memcpy(args+n,tail,sizeof tail);
    }
    v->child=lilt_media_spawn(launcher,args,err);
#endif
    g_object_unref(launcher);
    if (!v->child) { close(p[0]); return FALSE; }
    v->fd=p[0];
    return TRUE;
}

static gssize read_output(LiltVideo *v, guint8 *out, gsize capacity, GError **err) {
    gsize got=0;
    gint64 deadline=g_get_monotonic_time()+(v->owner?2:8)*G_USEC_PER_SEC;
    while (got<capacity) {
        if (cancelled(v)) {
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_CANCELLED,"Playback cancelled.");
            return -1;
        }
        if (g_get_monotonic_time()>=deadline) {
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_TIMED_OUT,"Video decoder timed out.");
            return -1;
        }
        struct pollfd p={.fd=v->fd,.events=POLLIN};
        int ready=poll(&p,1,READ_SLICE_MS);
        if (!ready || (ready<0 && errno==EINTR)) continue;
        if (ready<0 || p.revents&POLLNVAL) break;
        ssize_t n=read(v->fd,out+got,capacity-got);
        if (n<0 && (errno==EINTR || errno==EAGAIN)) continue;
        if (n<0) break;
        if (!n) return (gssize)got;
        got+=(gsize)n;
    }
    if (got==capacity) return (gssize)got;
    fail_video(err,"Failed to read video data.");
    return -1;
}

typedef struct { gboolean done, ok; } End;
static void child_exited(GObject *child,GAsyncResult *result,gpointer data) {
    End *end=data;
    end->ok=g_subprocess_wait_check_finish(G_SUBPROCESS(child),result,NULL);
    end->done=TRUE;
}

/* EOF usually means FFmpeg has already exited. Bound the wait if its stdout was
 * explicitly closed before the process itself stopped. No dispatch on GTK. */
static gboolean end_child(LiltVideo *v) {
    GMainContext *ctx=g_main_context_new();
    g_main_context_push_thread_default(ctx);
    GCancellable *stop=g_cancellable_new();
    End end={0};
    g_subprocess_wait_check_async(v->child,stop,child_exited,&end);
    gint64 until=g_get_monotonic_time()+500000;
    while (!end.done) {
        if (cancelled(v) || g_get_monotonic_time()>=until) g_cancellable_cancel(stop);
        g_main_context_iteration(ctx,FALSE);
        if (!end.done) g_usleep(1000);
    }
    g_object_unref(stop);
    g_main_context_pop_thread_default(ctx);
    g_main_context_unref(ctx);
    if (!end.ok) g_subprocess_force_exit(v->child);
    close(v->fd);
    v->fd=-1;
    g_clear_object(&v->child);
    return end.ok;
}

static gboolean probe_clip(LiltVideo *v,GError **err) {
    if (!launch_decoder(v,TRUE,err)) return FALSE;
    char info[512];
    gssize n=read_output(v,(guint8 *)info,sizeof info-1,err);
    if (n<0) return FALSE;
    if (!n || n==(gssize)sizeof info-1 || !end_child(v))
        return fail_video(err,"Invalid or unsupported video metadata.");
    info[n]=0;
    guint64 w=0,h=0;
    char *rest=info;
    for (char *line=strtok_r(info,"\r\n",&rest);line;line=strtok_r(NULL,"\r\n",&rest)) {
        if (g_str_has_prefix(line,"width=")) w=g_ascii_strtoull(line+6,NULL,10);
        if (g_str_has_prefix(line,"height=")) h=g_ascii_strtoull(line+7,NULL,10);
        if (g_str_has_prefix(line,"duration=") && v->duration<0) {
            double seconds=g_ascii_strtod(line+9,NULL);
            if (seconds>0 && seconds<=MAX_SECONDS)
                v->duration=(gint64)(seconds*G_USEC_PER_SEC+0.5);
            else if (seconds>MAX_SECONDS) return fail_video(err,"Clip exceeds five minutes.");
        }
    }
    if (!w || !h || w>2048 || h>2048 || w*h>MAX_INPUT_AREA)
        return fail_video(err,"Unsupported video dimensions.");
    double scale=MIN(1.0,MIN(MAX_OUTPUT_WIDTH/(double)w,MAX_OUTPUT_HEIGHT/(double)h));
    v->width=MAX(1,(int)(w*scale+0.5));
    v->height=MAX(1,(int)(h*scale+0.5));
    return TRUE;
}

LiltVideo *lilt_video_open(GBytes *bytes,const char *mime,GError **err) {
    if (!bytes || !mime || (strcmp(mime,"video/mp4") && strcmp(mime,"video/webm"))) {
        fail_video(err,"Expected an MP4 or WebM clip.");
        return NULL;
    }
    gsize size=0;
    const guint8 *p=g_bytes_get_data(bytes,&size);
    gboolean mov=!strcmp(mime,"video/mp4");
    if (size<12 || size>MAX_CLIP ||
        (mov ? memcmp(p+4,"ftyp",4) : memcmp(p,"\x1a\x45\xdf\xa3",4))) {
        fail_video(err,"Invalid clip signature, or clip exceeds 16 MiB.");
        return NULL;
    }
    LiltVideo *v=g_new0(LiltVideo,1);
    v->bytes=g_bytes_ref(bytes);
    v->fd=-1;
    v->duration=-1;
    v->mov=mov;
    if (!probe_clip(v,err)) { lilt_video_free(v); return NULL; }
    v->pixels=g_try_malloc_n((gsize)v->width*4,v->height);
    if (!v->pixels) {
        fail_video(err,"Could not allocate video frame.");
        lilt_video_free(v);
        return NULL;
    }
    return v;
}

gint64 lilt_video_duration_us(const LiltVideo *v) {
    return v ? v->duration : -1;
}

gboolean lilt_video_seek(LiltVideo *v,gint64 target_us,GError **err) {
    if (!v || target_us<0) return fail_video(err,"Invalid seek target.");
    lilt_video_reset_pcm(v);
    terminate_video(v);
    if (cancelled(v)) {
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_CANCELLED,"Playback cancelled.");
        return FALSE;
    }
    v->failed=FALSE;
    v->index=(guint)((MIN(target_us,(gint64)MAX_SECONDS*G_USEC_PER_SEC)*RATE+
                      G_USEC_PER_SEC-1)/G_USEC_PER_SEC);
    v->eof=v->index>=MAX_FRAME_COUNT || (v->duration>0 && target_us>=v->duration);
    return TRUE;
}

int lilt_video_next(LiltVideo *v,LiltFrame *out,GError **err) {
    if (out) *out=(LiltFrame){0};
    if (!v || !out || v->failed) {
        fail_video(err,"Invalid or failed decoder.");
        return -1;
    }
    if (cancelled(v)) {
        terminate_video(v);
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_CANCELLED,"Playback cancelled.");
        return -1;
    }
    if (v->eof || v->index>=MAX_FRAME_COUNT) {
        terminate_video(v);
        return 0;
    }
    if (!v->child && !launch_decoder(v,FALSE,err)) goto bad;
    gssize size=(gssize)v->width*v->height*4;
    gssize got=read_output(v,v->pixels,(gsize)size,err);
    if (got<0) goto bad;
    if (!got) {
        if (!end_child(v) || !v->index) {
            fail_video(err,"Decoder did not return a playable video stream.");
            goto bad;
        }
        v->eof=TRUE;
        if (v->duration<0) v->duration=(gint64)v->index*G_USEC_PER_SEC/RATE;
        return 0;
    }
    if (got!=size) {
        fail_video(err,"Decoder returned an incomplete frame.");
        goto bad;
    }
    *out=(LiltFrame){v->pixels,v->width,v->height,v->width*4,
                     (gint64)v->index*G_USEC_PER_SEC/RATE};
    v->index++;
    return 1;
bad:
    terminate_video(v);
    v->failed=TRUE;
    return -1;
}

gboolean lilt_video_read_pcm(LiltVideo *v,gint64 pts_us,guint8 pcm[LILT_PCM_BYTES]) {
    if (!pcm) return FALSE;
    memset(pcm,0,LILT_PCM_BYTES);
    if (!v || cancelled(v) || pts_us<0 || pts_us>=(gint64)MAX_SECONDS*G_USEC_PER_SEC)
        return FALSE;
    guint index=(guint)((pts_us*RATE+G_USEC_PER_SEC/2)/G_USEC_PER_SEC);
    if (index>=MAX_FRAME_COUNT) return FALSE;
    if (v->pcm && v->pcm->index!=index) lilt_video_reset_pcm(v);
    if (!v->pcm) {
        LiltVideo *sidecar=g_new0(LiltVideo,1);
        sidecar->owner=v;
        sidecar->bytes=g_bytes_ref(v->bytes);
        sidecar->mov=v->mov;
        sidecar->index=index;
        sidecar->fd=-1;
        if (!launch_decoder(sidecar,FALSE,NULL)) {
            lilt_video_free(sidecar);
            return FALSE;
        }
        v->pcm=sidecar;
    }
    gssize n=read_output(v->pcm,pcm,LILT_PCM_BYTES,NULL);
    if (n<=0 || n%2) {
        lilt_video_reset_pcm(v);
        memset(pcm,0,LILT_PCM_BYTES);
        return FALSE;
    }
    v->pcm->index++;
    return TRUE;
}
