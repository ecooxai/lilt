#define _GNU_SOURCE
#include "track_internal.h"
#include "wire.h"
#include "../mse/mse.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

/* Linux client-side state. The local socketpair is anonymous and one-way in
 * use (stdin for the confined process). MSG_NOSIGNAL avoids changing process
 * SIGPIPE policy. At most one <=16 KiB send per worker demand watermark. */
struct LiltProgress {
    LiltMse *source;
    GSubprocess *worker;
    int input,output;
    gboolean audio,single_track,paused,waiting,finished,ended,failed;
    guint sent,queued,head,requests,frames,samples;
    gint64 video_pts,audio_pts;
    LPHeader record;
    guint have_header,have_payload;
    guint8 pending[LP_QUEUE],*payload;
    guint capacity;
};

static void close_fd(int *fd) {
    if (*fd>=0) { close(*fd); *fd=-1; }
}
static void stop(LiltProgress *p) {
    close_fd(&p->input);
    close_fd(&p->output);
    if (p->worker) {
        g_subprocess_force_exit(p->worker);
        g_subprocess_wait(p->worker,NULL,NULL);
        g_clear_object(&p->worker);
    }
}
void lilt_progress_free(LiltProgress *p) {
    if (p) {
        stop(p);
        lilt_mse_free(p->source);
        g_free(p->payload);
        g_free(p);
    }
}
static gboolean reject(GError **err,GIOErrorEnum code,const char *msg) {
    g_set_error_literal(err,G_IO_ERROR,code,msg);
    return FALSE;
}
static gboolean launch(LiltProgress *p,GError **err) {
    g_autofree char *self=g_file_read_link("/proc/self/exe",err);
    if (!self) return FALSE;
    g_autofree char *dir=g_path_get_dirname(self);
    g_autofree char *path=g_build_filename(dir,"lilt-progress",NULL);
    gboolean mov=!strcmp(lilt_mse_mime(p->source),"video/mp4");
    const char *mode=p->single_track ? (p->audio?"audio-only":"video-only") :
                                      (p->audio?"pcm":"muted");
    const char *argv[]={path,mov?"mp4":"webm",mode,NULL};
    char *env[]={"LC_ALL=C","OPENBLAS_NUM_THREADS=1",NULL};
    int pair[2]={-1,-1},pipefd[2]={-1,-1};
    if (socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,pair) ||
        pipe2(pipefd,O_CLOEXEC) || fcntl(pipefd[0],F_SETFL,O_NONBLOCK)<0) {
        close_fd(&pair[0]); close_fd(&pair[1]);
        close_fd(&pipefd[0]); close_fd(&pipefd[1]);
        return reject(err,G_IO_ERROR_FAILED,"Cannot create incremental media channels.");
    }
    p->input=pair[0];
    p->output=pipefd[0];
    GSubprocessLauncher *l=g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_set_environ(l,env);
    g_subprocess_launcher_take_stdin_fd(l,pair[1]);
    g_subprocess_launcher_take_stdout_fd(l,pipefd[1]);
    p->worker=g_subprocess_launcher_spawnv(l,argv,err);
    g_object_unref(l);
    return p->worker!=NULL;
}

LiltProgress *lilt_progress_new(const char *mime,gboolean audio,GError **err) {
    return lilt_progress_open_role(mime,audio,FALSE,err);
}
LiltProgress *lilt_progress_open_role(const char *mime,gboolean audio,
                                      gboolean single_track,GError **err) {
    LiltMse *source=lilt_mse_new(mime,err);
    if (!source) return NULL;
    LiltProgress *p=g_try_new0(LiltProgress,1);
    if (!p) {
        lilt_mse_free(source);
        reject(err,G_IO_ERROR_NO_SPACE,"Cannot allocate incremental media state.");
        return NULL;
    }
    p->input=p->output=-1;
    p->audio_pts=p->video_pts=-1;
    p->audio=audio;
    p->single_track=single_track;
    p->source=source;
    if (!launch(p,err)) { lilt_progress_free(p); return NULL; }
    return p;
}

gsize lilt_progress_capacity(const LiltProgress *p) {
    if (!p || p->finished || p->failed || p->ended) return 0;
    return MIN(LP_QUEUE-p->queued,LP_INPUT-p->sent-p->queued);
}
gboolean lilt_progress_append(LiltProgress *p,const guint8 *data,gsize n,GError **err) {
    if (!p || p->finished || p->failed || p->ended)
        return reject(err,G_IO_ERROR_CLOSED,"Media input is closed.");
    if (!n) return TRUE;
    if (!data) return reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Missing append bytes.");
    if (n>LP_INPUT-p->sent-p->queued)
        return reject(err,G_IO_ERROR_NO_SPACE,"Media exceeds the 4 MiB stream limit.");
    if (n>LP_QUEUE-p->queued)
        return reject(err,G_IO_ERROR_WOULD_BLOCK,"Split input or consume media events first.");
    if (!lilt_mse_append(p->source,data,n,err)) {
        p->failed=TRUE;
        stop(p);
        return FALSE;
    }
    guint tail=(p->head+p->queued)%LP_QUEUE;
    gsize first=MIN(n,LP_QUEUE-tail);
    memcpy(p->pending+tail,data,first);
    if (n>first) memcpy(p->pending,data+first,n-first);
    p->queued+=(guint)n;
    return TRUE;
}
gboolean lilt_progress_finish(LiltProgress *p,GError **err) {
    if (!p || p->finished || p->failed || p->ended)
        return reject(err,G_IO_ERROR_CLOSED,"Media input is closed.");
    GBytes *bytes=lilt_mse_end(p->source,err);
    if (!bytes) return FALSE; /* partial input can be completed and retried */
    g_bytes_unref(bytes);
    p->finished=TRUE;
    return TRUE;
}
void lilt_progress_pause(LiltProgress *p,gboolean paused) {
    if (p) p->paused=paused;
}

/* Only send when the worker has consumed the whole previous batch. */
static int send_batch(LiltProgress *p) {
    if (!p->queued) {
        if (!p->finished) return 0;
        close_fd(&p->input);
    } else {
        guint bytes=MIN(MIN(p->queued,LP_QUEUE-p->head),16384u);
        ssize_t n=send(p->input,p->pending+p->head,bytes,MSG_NOSIGNAL|MSG_DONTWAIT);
        if (n<0 && (errno==EINTR || errno==EAGAIN)) return 2;
        if (n<=0) return -1;
        p->sent+=(guint)n;
        p->queued-=(guint)n;
        p->head=(p->head+(guint)n)%LP_QUEUE;
    }
    p->waiting=FALSE;
    return 1;
}
static gboolean valid(LiltProgress *p) {
    const LPHeader *h=&p->record;
    if (h->pts_us<0 || h->pts_us>LP_SECONDS*G_USEC_PER_SEC) return FALSE;
    switch (h->kind) {
    case LP_REQUEST:
        return !h->size && !h->b && !h->pts_us && h->a<=p->sent &&
               ++p->requests<=131072;
    case LP_END:
        return p->finished && !p->queued && !h->size && !h->pts_us &&
               (p->single_track && p->audio ? h->b : h->a) &&
               h->a==p->frames && h->b==p->samples;
    case LP_FRAME:
        return !(p->single_track && p->audio) &&
               h->a && h->a<=LP_WIDTH && h->b && h->b<=LP_HEIGHT &&
               h->size==h->a*h->b*LP_BPP && h->pts_us>p->video_pts &&
               p->frames<LP_MAX_FRAMES;
    case LP_PCM:
        return p->audio && h->a && h->a<=LP_SAMPLES && h->b==LP_HZ &&
               h->size==h->a*2 && h->pts_us>p->audio_pts &&
               h->a<=LP_HZ*LP_SECONDS-p->samples;
    default: return FALSE;
    }
}
static LiltProgressStatus fail(LiltProgress *p,GError **err,const char *reason) {
    p->failed=TRUE;
    stop(p);
    reject(err,G_IO_ERROR_INVALID_DATA,reason);
    return LILT_PROGRESS_ERROR;
}
LiltProgressStatus lilt_progress_next(LiltProgress *p,LiltProgressEvent *out,
                                      guint timeout_ms,GError **err) {
    if (out) *out=(LiltProgressEvent){0};
    if (!p || !out || timeout_ms>2000 || p->failed) {
        reject(err,G_IO_ERROR_INVALID_ARGUMENT,"Invalid media state or timeout.");
        return LILT_PROGRESS_ERROR;
    }
    if (p->ended) return LILT_PROGRESS_END;
    if (p->paused) return LILT_PROGRESS_PAUSED;
    gint64 deadline=g_get_monotonic_time()+timeout_ms*1000;
    /* Preserve partial records across short UI polling deadlines. */
    for (int iteration=0;iteration<1024;iteration++) {
        if (p->waiting) {
            int rc=send_batch(p);
            if (rc<0) return fail(p,err,"Decoder stopped accepting input.");
            if (!rc) return LILT_PROGRESS_NEED_BYTES;
            if (rc==2) return LILT_PROGRESS_TIMEOUT;
        }
        gint64 left=deadline-g_get_monotonic_time();
        if (timeout_ms && iteration && left<=0) break;
        struct pollfd fd={.fd=p->output,.events=POLLIN};
        int ready=poll(&fd,1,left<=0?0:(int)((left+999)/1000));
        if (ready<0 && errno==EINTR) continue;
        if (!ready) break;
        if (ready<0 || (fd.revents&POLLNVAL)) return fail(p,err,"Decoder channel failure.");
        LPHeader *h=&p->record;
        gboolean header=p->have_header<sizeof *h;
        guint *have=header?&p->have_header:&p->have_payload;
        guint8 *dst=header?(guint8 *)h:p->payload;
        guint target=header?sizeof *h:h->size;
        ssize_t got=read(p->output,dst+*have,target-*have);
        if (got<0 && (errno==EINTR || errno==EAGAIN)) continue;
        if (got<=0) return fail(p,err,"Decoder stopped before a clean media end.");
        *have+=(guint)got;
        if (*have<target) continue;
        if (header && !valid(p)) return fail(p,err,"Unexpected decoder record.");
        if (header && h->size) {
            /* Grow only after checking dimensions and size. Audio-only and
             * small-picture sessions never reserve a whole HD frame. */
            if (h->size>p->capacity) {
                guint8 *larger=g_try_realloc(p->payload,h->size);
                if (!larger) return fail(p,err,"Cannot allocate the validated media record.");
                p->payload=larger;
                p->capacity=h->size;
            }
            continue;
        }
        p->have_payload=p->have_header=0;
        if (h->kind==LP_REQUEST) {
            p->waiting=h->a==p->sent;
            continue;
        }
        if (h->kind==LP_END) {
            p->ended=TRUE;
            stop(p);
            return LILT_PROGRESS_END;
        }
        out->data=p->payload; out->size=h->size; out->pts_us=h->pts_us;
        if (h->kind==LP_FRAME) {
            out->width=h->a; out->height=h->b;
            p->video_pts=h->pts_us;
            ++p->frames;
            return LILT_PROGRESS_FRAME;
        }
        out->samples=h->a;
        p->audio_pts=h->pts_us;
        p->samples+=h->a;
        return LILT_PROGRESS_PCM;
    }
    return LILT_PROGRESS_TIMEOUT;
}
