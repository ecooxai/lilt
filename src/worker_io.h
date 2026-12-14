#ifndef LILT_WORKER_IO_H
#define LILT_WORKER_IO_H
#include <gio/gio.h>
#ifdef __linux__
#include <signal.h>
#include <errno.h>
#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>
#endif
static inline char *local_worker_sibling(const char *name){
#ifdef __linux__
    /* Only a regular, installed sibling of the host process; never search
     * PATH or the document directory. The installation itself is trusted. */
    g_autofree char *exe=g_file_read_link("/proc/self/exe",NULL);
    if(!exe)return NULL;
    g_autofree char *dir=g_path_get_dirname(exe);
    return g_build_filename(dir,name,NULL);
#else
    (void)name;return NULL;
#endif
}
static inline char *local_worker_path(const char *name){
#ifdef __linux__
    g_autofree char *file=local_worker_sibling(name);
    if(!file)return NULL;
    struct stat st;
    if(lstat(file,&st)||!S_ISREG(st.st_mode)||!((st.st_uid==geteuid())||st.st_uid==0)||
       st.st_mode&(S_ISUID|S_ISGID|S_IWOTH))return NULL;
    return g_steal_pointer(&file);
#else
    (void)name;return NULL;
#endif
}
static inline GSubprocess *local_worker(const char *name,const char *arg){
#ifdef __linux__
    g_autofree char *file=local_worker_path(name);
    if(!file)return NULL;
    g_autoptr(GSubprocessLauncher) launch=g_subprocess_launcher_new(
        G_SUBPROCESS_FLAGS_STDIN_PIPE|G_SUBPROCESS_FLAGS_STDOUT_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    char *environment[]={"LANG=C","TZ=UTC",NULL};
    g_subprocess_launcher_set_environ(launch,environment);
    g_subprocess_launcher_set_cwd(launch,"/");
    return g_subprocess_launcher_spawn(launch,NULL,file,arg,NULL);
#else
    (void)name;(void)arg;return NULL;
#endif
}
static inline gboolean read_worker(GSubprocess *proc,void *out,gsize len,GCancellable *cancel){
    gsize got=0;
    return g_input_stream_read_all(g_subprocess_get_stdout_pipe(proc),out,len,&got,cancel,NULL)&&got==len;
}
static inline gboolean write_pipe(GSubprocess *proc,const void *src,gsize bytes,GCancellable *cancel){
    GOutputStream *out=g_subprocess_get_stdin_pipe(proc);
#ifdef __linux__
    /* Do not let a helper that hit its time/memory limit terminate the UI.
     * Scope signal handling to this task thread and preserve a pending signal. */
    sigset_t mask,old,pending;
    sigemptyset(&mask);sigaddset(&mask,SIGPIPE);
    if(pthread_sigmask(SIG_BLOCK,&mask,&old))return FALSE;
    sigpending(&pending);int previous=sigismember(&pending,SIGPIPE);
#endif
    gboolean ok=g_output_stream_write_all(out,src,bytes,NULL,cancel,NULL);
#ifdef __linux__
    if(!ok&&!previous){
        struct timespec now={0,0};
        while(sigtimedwait(&mask,NULL,&now)<0&&errno==EINTR){}
    }
    pthread_sigmask(SIG_SETMASK,&old,NULL);
#endif
    return ok;
}
#endif
