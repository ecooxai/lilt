#define _POSIX_C_SOURCE 200809L
#include "record.h"
#include <errno.h>
#include <fcntl.h>
#include <glib/gstdio.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <string.h>
#include <unistd.h>

/* Capture the engine's own Cairo page, never a display or other application.
 * One queued surface plus the writer and its previous sample. A slow encoder
 * repeats the last frame to preserve the timeline rather than growing RAM. */
enum { FPS=10, FRAMES=FPS*300 };
typedef struct {guint sequence; cairo_surface_t *surface;} Frame;
struct Recorder {
    RecordDraw draw;
    RecordDone done;
    gpointer data;
    int w,h;
    char *path,*temp;
    GSubprocess *child;
    GAsyncQueue *queue;
    guint timer,deadline,skipped,last;
    gint64 start;
    gboolean stopping;
};
static Frame sentinel;
static void free_frame(gpointer ptr){
    Frame *f=ptr;
    if(f==&sentinel||!f)return;
    cairo_surface_destroy(f->surface);g_free(f);
}
static void release(Recorder *r){
    if(r->timer)g_source_remove(r->timer);
    if(r->deadline)g_source_remove(r->deadline);
    if(r->temp)g_unlink(r->temp);
    g_free(r->temp);g_free(r->path);
    g_clear_pointer(&r->queue,g_async_queue_unref);
    g_clear_object(&r->child);g_free(r);
}
static gboolean force_end(gpointer data){
    Recorder *r=data;r->deadline=0;g_subprocess_force_exit(r->child);return G_SOURCE_REMOVE;
}
void record_stop(Recorder *r){
    if(!r||r->stopping)return;
    r->stopping=TRUE;
    if(r->timer){g_source_remove(r->timer);r->timer=0;}
    g_async_queue_push(r->queue,&sentinel);
    r->deadline=g_timeout_add(5000,force_end,r);
}
static gboolean sample(gpointer data){
    Recorder *r=data;
    gint64 age=g_get_monotonic_time()-r->start;
    guint sequence=(guint)MIN((gint64)FRAMES,MAX((gint64)0,(age*FPS+50000)/1000000));
    if(sequence>=FRAMES){r->timer=0;record_stop(r);return G_SOURCE_REMOVE;}
    if(sequence<r->last||g_async_queue_length(r->queue)>0)return G_SOURCE_CONTINUE;
    cairo_surface_t *s=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,r->w,r->h);
    cairo_t *cr=cairo_create(s);
    gboolean ok=r->draw(r->data,cr,r->w,r->h)&&cairo_status(cr)==CAIRO_STATUS_SUCCESS;
    cairo_destroy(cr);cairo_surface_flush(s);
    if(!ok){
        cairo_surface_destroy(s);r->timer=0;record_stop(r);return G_SOURCE_REMOVE;
    }
    Frame *f=g_new0(Frame,1);f->surface=s;f->sequence=sequence;
    r->skipped+=sequence-r->last;r->last=sequence+1;
    g_async_queue_push(r->queue,f);
    return G_SOURCE_CONTINUE;
}
static gboolean output(GOutputStream *pipe,Frame *f,GError **err){
    size_t size=(size_t)cairo_image_surface_get_stride(f->surface)*cairo_image_surface_get_height(f->surface);
    return g_output_stream_write_all(pipe,cairo_image_surface_get_data(f->surface),size,NULL,NULL,err);
}
static void encode(GTask *task,gpointer source,gpointer data,GCancellable *cancel){
    (void)source;(void)cancel;Recorder *r=data;
    GOutputStream *pipe=g_subprocess_get_stdin_pipe(r->child);
    /* The worker may see EPIPE if the encoder fails. Never change the
     * caller's signal policy, and don't pass blocked signals to other jobs. */
    sigset_t block,old,pending;sigemptyset(&block);sigaddset(&block,SIGPIPE);
    pthread_sigmask(SIG_BLOCK,&block,&old);
    Frame *prev=NULL;guint frames=0;GError *error=NULL;
    for(;;){
        Frame *next=g_async_queue_pop(r->queue);
        if(next==&sentinel)break;
        for(;frames<next->sequence;frames++)if(!output(pipe,prev?prev:next,&error))break;
        if(!error&&output(pipe,next,&error))frames++;
        free_frame(prev);prev=next;
        if(error)break;
    }
    free_frame(prev);
    g_output_stream_close(pipe,NULL,NULL);
    if(error){g_subprocess_force_exit(r->child);g_subprocess_wait(r->child,NULL,NULL);}
    else if(g_subprocess_wait_check(r->child,NULL,&error)&&!frames)
        g_set_error_literal(&error,G_IO_ERROR,G_IO_ERROR_FAILED,"No page frames were available.");
    if(sigpending(&pending)==0&&sigismember(&pending,SIGPIPE)&&!sigismember(&old,SIGPIPE)){
        int sig;sigwait(&block,&sig);
    }
    pthread_sigmask(SIG_SETMASK,&old,NULL);
    if(error)g_task_return_error(task,error);else g_task_return_int(task,frames);
}
static void encoded(GObject *source,GAsyncResult *result,gpointer data){
    (void)source;Recorder *r=data;GError *error=NULL;
    int frames=(int)g_task_propagate_int(G_TASK(result),&error);
    if(!error&&link(r->temp,r->path)!=0)
        g_set_error(&error,G_IO_ERROR,g_io_error_from_errno(errno),"Could not create a new recording: %s",g_strerror(errno));
    r->done(r->data,MAX(frames,0),r->skipped,error?error->message:NULL);
    g_clear_error(&error);release(r);
}
Recorder *record_start(const char *path,int width,int height,RecordDraw draw,
                       RecordDone done,gpointer data,GError **err){
    if(!path||!g_path_is_absolute(path)||!g_str_has_suffix(path,".webm")||
       !draw||!done||width<2||height<2||width>32768||height>32768){
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_INVALID_ARGUMENT,"Choose a new .webm file.");return NULL;
    }
    if(g_file_test(path,G_FILE_TEST_EXISTS|G_FILE_TEST_IS_SYMLINK)){
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_EXISTS,"Choose a new file. Existing recordings are never replaced.");return NULL;
    }
    char *dir=g_path_get_dirname(path);char *tmp=g_build_filename(dir,".lilt-record-XXXXXX",NULL);g_free(dir);
    int fd=g_mkstemp_full(tmp,O_RDWR|O_CLOEXEC,0600);
    if(fd<0){
        g_set_error(err,G_IO_ERROR,g_io_error_from_errno(errno),"Cannot start a recording: %s",g_strerror(errno));
        g_free(tmp);return NULL;
    }
    Recorder *r=g_new0(Recorder,1);r->temp=tmp;r->path=g_strdup(path);
    r->draw=draw;r->done=done;r->data=data;
    double scale=MIN(1.,MIN(1280./width,720./height));
    r->w=MAX(2,(int)floor(width*scale)&~1);
    r->h=MAX(2,(int)floor(height*scale)&~1);
    char size[32];g_snprintf(size,sizeof size,"%dx%d",r->w,r->h);
    GSubprocessLauncher *launcher=g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDIN_PIPE|G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    g_subprocess_launcher_take_stdout_fd(launcher,fd);
    g_subprocess_launcher_unsetenv(launcher,"FFREPORT");
    r->child=g_subprocess_launcher_spawn(launcher,err,"ffmpeg","-nostdin","-hide_banner","-loglevel","error",
        "-threads","1","-filter_threads","1","-max_alloc","33554432","-protocol_whitelist","pipe",
        "-f","rawvideo","-pixel_format",
#if G_BYTE_ORDER == G_LITTLE_ENDIAN
        "bgra",
#else
        "argb",
#endif
        "-video_size",size,"-framerate","10","-i","pipe:0","-an","-dn","-sn",
        "-c:v","libvpx-vp9","-threads","2","-deadline","realtime","-cpu-used","6","-b:v","0",
        "-crf","32","-g","30","-pix_fmt","yuv420p","-fs","268435456","-f","webm","pipe:1",NULL);
    g_object_unref(launcher);
    if(!r->child){release(r);return NULL;}
    r->queue=g_async_queue_new_full(free_frame);
    GTask *task=g_task_new(NULL,NULL,encoded,r);
    g_task_set_task_data(task,r,NULL);g_task_run_in_thread(task,encode);g_object_unref(task);
    r->start=g_get_monotonic_time();
    if(sample(r))r->timer=g_timeout_add(1000/FPS,sample,r);
    return r;
}
