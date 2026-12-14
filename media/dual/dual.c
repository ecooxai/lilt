#define _GNU_SOURCE
#include "dual.h"
#include <string.h>
#ifdef __linux__
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/mman.h>
#include <unistd.h>

static gboolean put_clip(int fd,GBytes *clip,GCancellable *cancel) {
    gsize left;
    const guint8 *p=g_bytes_get_data(clip,&left);
    while (left && !g_cancellable_is_cancelled(cancel)) {
        ssize_t n=write(fd,p,MIN(left,(gsize)65536));
        if (n<0 && errno==EINTR) continue;
        if (n<=0) return FALSE;
        p+=n; left-=(gsize)n;
    }
    return !left;
}

/* Only anonymous byte snapshots plus a bounded stdout pipe. No shell, name
 * search, page-specified path or inherited proxy/environment settings. */
static GSubprocess *spawn_mux(int input,int output,gsize n,gsize m,gboolean mp4,
                              gint64 offset,GError **err) {
    GSubprocessLauncher *launch=g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_take_stdin_fd(launch,input);
    g_subprocess_launcher_take_stdout_fd(launch,output);
    char *env[]={"LC_ALL=C","OPENBLAS_NUM_THREADS=1",NULL};
    g_subprocess_launcher_set_environ(launch,env);
    GSubprocess *worker=NULL;
    char *self=g_file_read_link("/proc/self/exe",err);
    if (self) {
        char *dir=g_path_get_dirname(self), *path=g_build_filename(dir,"lilt-dual",NULL);
        char nv[16],na[16],shift[16];
        g_snprintf(nv,sizeof nv,"%u",(guint)n);
        g_snprintf(na,sizeof na,"%u",(guint)m);
        g_snprintf(shift,sizeof shift,"%d",(int)offset+LILT_DUAL_MAX_OFFSET_US);
        const char *argv[]={path,mp4?"mp4":"webm",nv,na,shift,NULL};
        worker=g_subprocess_launcher_spawnv(launch,argv,err);
        g_free(path);g_free(dir);g_free(self);
    }
    g_object_unref(launch);
    return worker;
}

static GBytes *receive(GSubprocess *worker,int fd,gboolean mp4,GCancellable *cancel,GError **err) {
    guint8 *buf=NULL;
    gsize n=0,cap=0;
    gint64 deadline=g_get_monotonic_time()+8*G_USEC_PER_SEC;
    GIOErrorEnum code=G_IO_ERROR_FAILED;
    const char *reason="Cannot collect multiplexed media.";
    for (;;) {
        if (g_cancellable_is_cancelled(cancel)) goto stop;
        if (g_get_monotonic_time()>=deadline) {
            code=G_IO_ERROR_TIMED_OUT; reason="Track assembly timed out."; goto stop;
        }
        struct pollfd p={.fd=fd,.events=POLLIN};
        int rc=poll(&p,1,20);
        if (rc==0 || (rc<0 && errno==EINTR)) continue;
        if (rc<0 || (p.revents&POLLNVAL)) goto stop;
        if (cap==n) {
            cap=MIN(MAX(cap*2,(gsize)32768),LILT_DUAL_MAX_BYTES+1u);
            guint8 *grow=g_try_realloc(buf,cap);
            if (!grow) { code=G_IO_ERROR_NO_SPACE; reason="Not enough media buffer memory."; goto stop; }
            buf=grow;
        }
        ssize_t got=read(fd,buf+n,cap-n);
        if (got<0 && (errno==EINTR || errno==EAGAIN)) continue;
        if (got<0) goto stop;
        if (!got) break;
        n+=(gsize)got;
        if (n>LILT_DUAL_MAX_BYTES) {
            code=G_IO_ERROR_NO_SPACE; reason="Multiplexed media exceeds 4 MiB."; goto stop;
        }
    }
    if (!g_subprocess_wait(worker,cancel,NULL)) goto stop;
    if (!g_subprocess_get_successful(worker) || n<12 ||
        (mp4 ? memcmp(buf+4,"ftyp",4) : memcmp(buf,"\x1a\x45\xdf\xa3",4))) {
        if (g_subprocess_get_if_exited(worker) && g_subprocess_get_exit_status(worker)==8) {
            code=G_IO_ERROR_NO_SPACE;reason="Multiplexed media exceeds 4 MiB.";
        } else {
            code=G_IO_ERROR_INVALID_DATA;reason="Unsupported, incomplete or mismatched media tracks.";
        }
        goto done;
    }
    if (g_cancellable_is_cancelled(cancel)) goto done;
    return g_bytes_new_take(buf,n);
stop:
    g_subprocess_force_exit(worker);
    g_subprocess_wait(worker,NULL,NULL);
done:
    g_free(buf);
    if (!g_cancellable_set_error_if_cancelled(cancel,err))
        g_set_error_literal(err,G_IO_ERROR,code,reason);
    return NULL;
}
#endif

GBytes *lilt_dual_mux(GBytes *video,GBytes *audio,const char *mime,gint64 offset,
                       GCancellable *cancel,GError **err) {
    if (g_cancellable_set_error_if_cancelled(cancel,err)) return NULL;
    if (!video || !audio || !mime || (strcmp(mime,"video/mp4") && strcmp(mime,"video/webm")) ||
        offset < -LILT_DUAL_MAX_OFFSET_US || offset > LILT_DUAL_MAX_OFFSET_US) {
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT,
                            "Expected two tracks of one container and an offset within ±5 seconds.");
        return NULL;
    }
    gsize n=g_bytes_get_size(video),m=g_bytes_get_size(audio);
    if (n<12 || m<12) {
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_DATA,"Missing media track.");
        return NULL;
    }
    if (n>LILT_DUAL_MAX_BYTES || m>LILT_DUAL_MAX_BYTES-n) {
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Combined input exceeds 4 MiB.");
        return NULL;
    }
#ifdef __linux__
    int input=memfd_create("lilt-tracks",MFD_CLOEXEC|MFD_ALLOW_SEALING);
    int p[2];
    if (input<0 || !put_clip(input,video,cancel) || !put_clip(input,audio,cancel) ||
        fcntl(input,F_ADD_SEALS,F_SEAL_SEAL|F_SEAL_WRITE|F_SEAL_GROW|F_SEAL_SHRINK)<0 ||
        lseek(input,0,SEEK_SET)!=0 || pipe2(p,O_CLOEXEC)) {
        if (input>=0) close(input);
        if (!g_cancellable_set_error_if_cancelled(cancel,err))
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_FAILED,"Cannot prepare isolated tracks.");
        return NULL;
    }
    gboolean mp4=!strcmp(mime,"video/mp4");
    GSubprocess *worker=spawn_mux(input,p[1],n,m,mp4,offset,err);
    GBytes *out=worker ? receive(worker,p[0],mp4,cancel,err) : NULL;
    close(p[0]);
    g_clear_object(&worker);
    return out;
#else
    g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,"Isolated track assembly requires Linux.");
    return NULL;
#endif
}
