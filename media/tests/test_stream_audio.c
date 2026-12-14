/* No GTK window and no display. Refuse non-dummy output before opening SDL. */
#define LILT_REQUIRE_DUMMY 1
#include "../../src/stream.c"

typedef struct {
    Stream *s;
    guint calls, blocks;
    gboolean red_tone, blue_silent, green_tone, no_audio;
} Check;

static void spin(guint ms){
    gint64 stop=g_get_monotonic_time()+ms*1000;
    while(g_get_monotonic_time()<stop){
        while(g_main_context_iteration(NULL,FALSE)){}
        g_usleep(1000);
    }
}
static void changed(gpointer data,const char *msg){
    Check *c=data;
    Stream *s=c->s;
    c->calls++;
    if(msg&&strstr(msg,"Audio unavailable"))c->no_audio=TRUE;
    /* A notification immediately after the swap exposes exactly the pair
     * submitted to the renderer and device. No worker can touch PCM then. */
    if(!s||s->busy||!s->front||s->ended||s->paused||!s->device||
       !s->pcm_ready||s->queued||s->pos!=s->next_pts)return;
    g_assert_cmpstr(output.GetCurrentAudioDriver(),==,"dummy");
    g_assert_cmpuint(output.GetQueuedAudioSize(s->device),<=,3*LILT_PCM_BYTES);
    c->blocks++;
    int peak=0;
    for(guint i=0;i<LILT_PCM_BYTES;i+=2){
        int sample=(gint16)(s->pcm[i]|(s->pcm[i+1]<<8));
        peak=MAX(peak,ABS(sample));
    }
    cairo_surface_flush(s->front);
    guint32 pixel;
    memcpy(&pixel,cairo_image_surface_get_data(s->front)+32*
           cairo_image_surface_get_stride(s->front)+48*4,4);
    int red=(pixel>>16)&255,blue=pixel&255,green=(pixel>>8)&255;
    if(s->pos>=120000&&s->pos<=350000&&red>200&&peak>500)c->red_tone=TRUE;
    if(s->pos>=850000&&s->pos<=1200000&&blue>200&&peak<50)c->blue_silent=TRUE;
    if(s->pos>=1650000&&s->pos<=1850000&&green>200&&peak>500)c->green_tone=TRUE;
}

static void start(Check *c,const char *path){
    gchar *data=NULL;
    gsize size=0;
    GError *err=NULL;
    g_assert_true(g_file_get_contents(path,&data,&size,&err));
    GBytes *b=g_bytes_new_take(data,size);
    LiltVideo *v=lilt_video_open(b,"video/mp4",&err);
    g_bytes_unref(b);
    g_assert_no_error(err);
    g_assert_nonnull(v);
    c->s=stream_new(v,changed,c);
    g_assert_true(stream_muted(c->s));
    g_assert_cmpuint(c->s->device,==,0);
}
static void close_check(Check *c){
    guint calls=c->calls;
    stream_close(c->s);
    c->s=NULL;
    spin(125);
    g_assert_cmpuint(c->calls,==,calls);
}
#define WAIT_FOR(expr) do { \
    for(int attempt=0;attempt<600&&!(expr);attempt++)spin(5); \
    g_assert_true(expr); \
} while(0)
static void av(void){
    Check c={0};
    start(&c,"av.mp4");
    Stream *s=c.s;
    WAIT_FOR(stream_position(s)>0);
    g_assert_cmpuint(c.blocks,==,0);
    stream_set_muted(s,FALSE);
    g_assert_false(stream_muted(s));
    stream_seek(s,0);
    WAIT_FOR(c.red_tone);
    stream_pause(s);
    g_assert_false(stream_playing(s));
    gint64 pos=stream_position(s);
    guint queued=output.GetQueuedAudioSize(s->device);
    spin(125);
    g_assert_cmpint(stream_position(s),==,pos);
    g_assert_cmpuint(output.GetQueuedAudioSize(s->device),==,queued);
    stream_toggle(s);
    WAIT_FOR(stream_position(s)>pos);
    stream_seek(s,900000);
    g_assert_cmpuint(output.GetQueuedAudioSize(s->device),==,0);
    WAIT_FOR(c.blue_silent);
    stream_set_muted(s,TRUE);
    g_assert_true(stream_muted(s));
    g_assert_cmpuint(s->device,==,0);
    stream_set_muted(s,FALSE);
    stream_seek(s,1650000);
    WAIT_FOR(c.green_tone);
    WAIT_FOR(s->ended);
    g_assert_true(stream_muted(s));
    g_assert_cmpuint(s->device,==,0);
    g_assert_cmpuint(c.blocks,>,5);
    g_test_message("%u paired PCM blocks, red/tone, blue/silence, green/tone",c.blocks);
    stream_toggle(s);
    g_assert_true(stream_muted(s));
    stream_set_muted(s,FALSE);
    stream_seek(s,1000000);
    close_check(&c);
}
static void unavailable(void){
    Check c={0};
    start(&c,"video.mp4");
    stream_set_muted(c.s,FALSE);
    WAIT_FOR(c.no_audio);
    g_assert_true(stream_muted(c.s));
    WAIT_FOR(stream_position(c.s)>=125000);
    g_assert_true(stream_playing(c.s));
    close_check(&c);
}
static void pending(void){
    Check c={0};
    start(&c,"av.mp4");
    stream_set_muted(c.s,FALSE);
    WAIT_FOR(c.blocks>=2);
    stream_pause(c.s);
    stream_set_muted(c.s,TRUE);
    stream_set_muted(c.s,FALSE);
    stream_seek(c.s,350000);
    stream_seek(c.s,1250000);
    stream_seek(c.s,1680000);
    g_assert_cmpuint(output.GetQueuedAudioSize(c.s->device),==,0);
    WAIT_FOR(c.green_tone);
    close_check(&c);
}
int main(int argc,char **argv){
    g_assert_cmpstr(g_getenv("SDL_AUDIODRIVER"),==,"dummy");
    g_test_init(&argc,&argv,NULL);
    g_test_add_func("/stream/synthetic-av",av);
    g_test_add_func("/stream/no-audio",unavailable);
    g_test_add_func("/stream/rapid-seeks",pending);
    return g_test_run();
}
