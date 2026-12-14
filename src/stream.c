#include "stream.h"
#include "media_feed.h"
#ifdef LILT_MEDIA_ISOLATED
#include "media/replay/replay.h"
#endif
#include "media/speaker.h"
#include <math.h>
#include <string.h>

/* Two surfaces only. Workers write back, GTK presents front. A second read
 * starts after the first has been presented, so paused tabs cannot buffer
 * growing queues and there is no GTK/future-frame data race. */
struct Stream {
    LiltVideo *decoder;
    LiltFeed *feed;
#ifdef LILT_MEDIA_ISOLATED
    LiltReplay *replay;
    LiltPresentationState live_state;
    guint part[2],live_frames,live_samples,generation;
    gsize part_offset[2];
    gboolean source_end[2];
#endif
    StreamChange changed;
    gpointer user;
    cairo_surface_t *front,*back;
    gint64 pos,duration,buffered_us,next_pts,base,seek_to,worker_seek;
    gboolean busy,stopped,paused,ended,queued,seeking,failed;
    guint timer;
    guint32 device;
    gint64 audio_wait;
    gboolean worker_audio,pcm_ready;
    guint8 pcm[LILT_PCM_BYTES];
};
G_STATIC_ASSERT(AUDIO_BLOCK==LILT_PCM_BYTES);
static void silence(Stream *s){
    lilt_speaker_close(s->device);
    s->device=0;
    s->audio_wait=0;
    if(!s->busy){
        lilt_video_reset_pcm(s->decoder);
        s->worker_audio=s->pcm_ready=FALSE;
    }
}
gboolean stream_muted(const Stream *s){return !s||s->device==0;}
void stream_set_muted(Stream *s,gboolean muted){
    if(!s||s->ended||s->stopped||stream_muted(s)==!!muted)return;
    if(s->feed){s->changed(s->user,"Progressive preview is muted");return;}
    if(muted)silence(s);
    else{
        s->device=lilt_speaker_open();
        if(!s->device){
            s->changed(s->user,"Audio output unavailable · continuing muted");
            return;
        }
    }
    s->changed(s->user,muted?"Muted":"Sound enabled");
}
static void discard(Stream *s){
    if(s->front)cairo_surface_destroy(s->front);
    if(s->back)cairo_surface_destroy(s->back);
    if(s->decoder)lilt_video_free(s->decoder);
#ifdef LILT_MEDIA_ISOLATED
    if(s->replay)lilt_replay_free(s->replay);
    feed_release(s->feed);
#endif
    g_free(s);
}
static void stop_timer(Stream *s){
    if(s->timer){g_source_remove(s->timer);s->timer=0;}
}
void stream_close(Stream *s){
    if(!s)return;
    s->stopped=TRUE;s->changed=NULL;s->user=NULL;
    if(!s->feed)silence(s);
    stop_timer(s);
    if(s->busy)lilt_video_cancel(s->decoder);
    else discard(s);
}
static void pump(Stream *s);
static void decode(GTask *task,gpointer source,gpointer ptr,GCancellable *cancel){
    (void)source;(void)cancel;Stream *s=ptr;
    LiltFrame f={0};GError *err=NULL;
    if(s->worker_seek>=0&&!lilt_video_seek(s->decoder,s->worker_seek,&err)){
        g_task_return_error(task,err);return;
    }
    int status=lilt_video_next(s->decoder,&f,&err);
    if(status<0){g_task_return_error(task,err);return;}
    if(!status){g_task_return_int(task,0);return;}
    if(f.width<1||f.height<1||f.width>1280||f.height>720||f.stride<f.width*4||!f.pixels){
        g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_FAILED,"Invalid video frame.");return;
    }
    if(s->back&&(cairo_image_surface_get_width(s->back)!=f.width||cairo_image_surface_get_height(s->back)!=f.height)){
        cairo_surface_destroy(s->back);s->back=NULL;
    }
    if(!s->back)s->back=cairo_image_surface_create(CAIRO_FORMAT_RGB24,f.width,f.height);
    if(cairo_surface_status(s->back)!=CAIRO_STATUS_SUCCESS){
        g_task_return_new_error(task,G_IO_ERROR,G_IO_ERROR_NO_SPACE,"Cannot allocate a video surface.");return;
    }
    cairo_surface_flush(s->back);
    guint8 *dst=cairo_image_surface_get_data(s->back);
    int step=cairo_image_surface_get_stride(s->back);
    for(int y=0;y<f.height;y++)memcpy(dst+y*step,f.pixels+y*f.stride,(size_t)f.width*4);
    cairo_surface_mark_dirty(s->back);
    /* PCM is produced only when the GTK thread requested audio when it
     * launched this task. Never access an output device on the worker. */
    s->pcm_ready=s->worker_audio&&lilt_video_read_pcm(s->decoder,f.pts_us,s->pcm);
    s->next_pts=f.pts_us;
    g_task_return_int(task,1);
}
static void delivered(GObject *object,GAsyncResult *result,gpointer ptr){
    (void)object;Stream *s=ptr;GError *error=NULL;
    gssize state=g_task_propagate_int(G_TASK(result),&error);
    s->busy=FALSE;
    if(s->stopped){g_clear_error(&error);discard(s);return;}
    if(!s->device&&s->worker_audio)silence(s);
    if(s->seek_to>=0){g_clear_error(&error);pump(s);return;}
    if(state<=0){
        silence(s);
        s->ended=TRUE;s->failed=error!=NULL;s->seeking=FALSE;
        s->duration=lilt_video_duration_us(s->decoder);
        s->changed(s->user,error?error->message:"Video ended · click to replay");
        g_clear_error(&error);return;
    }
    if(s->worker_audio&&!s->pcm_ready){
        silence(s);
        s->changed(s->user,"Audio unavailable or ended · continuing muted");
    }
    s->queued=TRUE;pump(s);
}
static gboolean tick(gpointer ptr){
    Stream *s=ptr;s->timer=0;pump(s);
    return G_SOURCE_REMOVE;
}
static void pump(Stream *s){
    if(s->busy||s->timer||s->ended||s->paused||s->stopped)return;
    if(s->queued){
        gint64 now=g_get_monotonic_time();
        if(!s->base || now-(s->base+s->next_pts)>250000)s->base=now-s->next_pts;
        gint64 wait=s->base+s->next_pts-now;
        if(wait>700){
            s->timer=g_timeout_add((guint)((wait+999)/1000),tick,s);
            return;
        }
        if(s->device&&s->pcm_ready){
            /* Device latency is independent of the wall-clock video timer.
             * Bound PCM lead to <3 blocks, and recover from stalled outputs. */
            if(output.GetQueuedAudioSize(s->device)>=2*LILT_PCM_BYTES){
                if(!s->audio_wait)s->audio_wait=now;
                if(now-s->audio_wait<250000){
                    s->timer=g_timeout_add(8,tick,s);
                    return;
                }
                silence(s);
                s->changed(s->user,"Audio stalled · continuing muted");
            }else if(output.QueueAudio(s->device,s->pcm,LILT_PCM_BYTES)){
                silence(s);
                s->changed(s->user,"Audio interrupted · continuing muted");
            }else{
                output.PauseAudioDevice(s->device,0);
                s->audio_wait=0;
            }
        }
        s->queued=FALSE;
        gboolean started=s->front==NULL||s->worker_seek>=0;
        cairo_surface_t *old=s->front;s->front=s->back;s->back=old;
        s->pos=s->next_pts;s->seeking=FALSE;
        s->changed(s->user,started?
            (stream_muted(s)?"Playing inline · muted · click to pause · Shift+click to open player"
                            :"Playing inline · sound on · click to pause · Shift+click to open player"):NULL);
    }
    s->worker_seek=s->seek_to;s->seek_to=-1;
    s->worker_audio=s->device!=0;
    s->pcm_ready=FALSE;
    s->busy=TRUE;
    GTask *task=g_task_new(NULL,NULL,delivered,s);
    g_task_set_task_data(task,s,NULL);
    g_task_run_in_thread(task,decode);g_object_unref(task);
}
Stream *stream_new(LiltVideo *decoder,StreamChange notify,gpointer user){
    g_return_val_if_fail(decoder&&notify,NULL);
    Stream *s=g_new0(Stream,1);
    s->decoder=decoder;s->changed=notify;s->user=user;
    s->duration=lilt_video_duration_us(decoder);s->seek_to=-1;
    pump(s);return s;
}
#include "stream_prefix.h"
gboolean stream_playing(const Stream *s){return s&&!s->paused&&!s->ended&&!s->stopped;}
gint64 stream_position(const Stream *s){return s?s->pos:0;}
gint64 stream_duration(const Stream *s){return s?s->duration:-1;}
gint64 stream_extent(const Stream *s){
    return !s?0:s->duration>0?s->duration:s->buffered_us;
}
ScriptPlayback stream_snapshot(const Stream *s){
    if(!s)return (ScriptPlayback){.duration_us=-1,.flags=PLAY_MUTED|PLAY_PAUSED};
    ScriptPlayback p={.pts_us=MAX((gint64)0,s->pos),.duration_us=s->duration>0?s->duration:-1};
    if(stream_muted(s))p.flags|=PLAY_MUTED;
    if(!stream_playing(s))p.flags|=PLAY_PAUSED;
    if(s->failed)p.flags|=PLAY_ERROR;
    else if(s->ended){p.flags|=PLAY_ENDED;if(p.duration_us>0)p.pts_us=p.duration_us;}
    if(s->seeking)p.flags|=PLAY_SEEKING;
    if(s->feed){
        p.flags|=PLAY_PROGRESSIVE;p.buffered_us=s->buffered_us;
        if(stream_starved(s))p.flags|=PLAY_WAITING;
    }
    if(s->front){
        p.width=(uint32_t)cairo_image_surface_get_width(s->front);
        p.height=(uint32_t)cairo_image_surface_get_height(s->front);
        p.flags|=PLAY_FRAME;
    }
    return p;
}
void stream_pause(Stream *s){
    if(!stream_playing(s))return;
    s->paused=TRUE;
#ifdef LILT_MEDIA_ISOLATED
    if(s->replay)lilt_replay_pause(s->replay,TRUE);
#endif
    if(!s->seeking||!s->feed)stop_timer(s);
    if(s->device)output.PauseAudioDevice(s->device,1);
    s->audio_wait=0;
    s->changed(s->user,"Paused · click to resume");
}
void stream_seek(Stream *s,gint64 t){
    if(!s||s->stopped)return;
#ifdef LILT_MEDIA_ISOLATED
    if(s->feed){prefix_seek(s,t,FALSE);return;}
#endif
    stop_timer(s);
    if(s->device){
        output.PauseAudioDevice(s->device,1);
        output.ClearQueuedAudio(s->device);
        s->audio_wait=0;
    }
    s->seek_to=MAX((gint64)0,t);
    if(s->duration>0)s->seek_to=MIN(s->seek_to,MAX((gint64)0,s->duration-50000));
    s->queued=s->ended=s->paused=s->failed=FALSE;s->seeking=TRUE;s->base=0;
    s->changed(s->user,"Seeking…");pump(s);
}
void stream_toggle(Stream *s){
    if(!s||s->stopped)return;
#ifdef LILT_MEDIA_ISOLATED
    if(s->ended&&s->feed){prefix_seek(s,0,TRUE);return;}
#endif
    if(s->ended){stream_seek(s,0);return;}
    if(!s->paused){stream_pause(s);return;}
    s->paused=FALSE;s->base=g_get_monotonic_time()-s->pos;
#ifdef LILT_MEDIA_ISOLATED
    if(s->replay){
        lilt_replay_pause(s->replay,FALSE);
        if(!s->timer)s->timer=g_timeout_add(16,prefix_tick,s);
        s->changed(s->user,"Playing as segments arrive · muted");return;
    }
#endif
    if(s->device&&output.GetQueuedAudioSize(s->device))output.PauseAudioDevice(s->device,0);
    s->changed(s->user,stream_muted(s)?"Playing inline · muted":"Playing inline · sound on");pump(s);
}
static void label_time(char *out,gsize size,gint64 us){
    int sec=(int)MAX((gint64)0,us/G_USEC_PER_SEC);
    g_snprintf(out,size,"%02d:%02d",sec/60,sec%60);
}
void stream_paint(Stream *s,cairo_t *cr,double x,double y,double w,double h){
    if(!s||!s->front||w<1||h<1||y+h<0)return;
    cairo_save(cr);cairo_translate(cr,x,y);cairo_rectangle(cr,0,0,w,h);cairo_clip(cr);
    cairo_set_source_rgb(cr,.025,.035,.045);cairo_paint(cr);
    int vw=cairo_image_surface_get_width(s->front),vh=cairo_image_surface_get_height(s->front);
    double scale=MIN(w/vw,h/vh);
    cairo_save(cr);cairo_translate(cr,(w-vw*scale)/2,(h-vh*scale)/2);
    cairo_scale(cr,scale,scale);cairo_set_source_surface(cr,s->front,0,0);
    cairo_pattern_set_filter(cairo_get_source(cr),CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);cairo_restore(cr);
    if(w>=122&&h>=55){
        cairo_set_source_rgba(cr,.025,.045,.06,.83);cairo_rectangle(cr,0,h-32,w,32);cairo_fill(cr);
        cairo_set_source_rgb(cr,1,1,1);
        if(stream_playing(s)){
            cairo_rectangle(cr,12,h-21,3,11);cairo_rectangle(cr,19,h-21,3,11);cairo_fill(cr);
        }else{
            cairo_move_to(cr,12,h-22);cairo_line_to(cr,22,h-16);cairo_line_to(cr,12,h-10);cairo_fill(cr);
        }
        char cur[24],end[24],both[56];label_time(cur,sizeof cur,s->pos);
        label_time(end,sizeof end,s->duration);
        g_snprintf(both,sizeof both,"%s / %s",cur,s->duration>0?end:"--:--");
        cairo_select_font_face(cr,"Sans",CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_NORMAL);
        cairo_set_font_size(cr,12);cairo_move_to(cr,30,h-11);cairo_show_text(cr,both);
        gint64 length=stream_extent(s);
        if(w>230&&length>0){
            cairo_set_source_rgba(cr,1,1,1,.32);cairo_rectangle(cr,130,h-18,w-195,4);cairo_fill(cr);
            cairo_set_source_rgb(cr,.4,.94,.77);
            double x=130+(w-195)*CLAMP((double)s->pos/length,0,1);
            cairo_rectangle(cr,130,h-18,x-130,4);cairo_fill(cr);
            cairo_arc(cr,x,h-16,4.,0.,2*G_PI);cairo_fill(cr);
            cairo_move_to(cr,w-54,h-11);
            cairo_show_text(cr,s->feed?(s->seeking?"Seek":"Silent"):stream_muted(s)?"Muted":"Sound");
        }
    }
    cairo_restore(cr);
}
