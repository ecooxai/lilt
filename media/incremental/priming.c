/* Decode one private testsrc2 fixture two ways: in the isolated streaming
 * worker and, independently, a reference FFmpeg CLI pass with timestamps
 * trimmed at zero. The CLI pass never sees page-provided media. */
#include "progress.h"
#include <string.h>

static GBytes *read_bytes(const char *name){
    gchar *contents=NULL;gsize n;
    g_assert_true(g_file_get_contents(name,&contents,&n,NULL));
    return g_bytes_new_take(contents,n);
}
static void verify(GBytes *input,GBytes *rgb,GBytes *pcm,gboolean audio){
    gsize size,vbytes,abytes;
    const guint8 *src=g_bytes_get_data(input,&size);
    const guint8 *video=g_bytes_get_data(rgb,&vbytes);
    const guint8 *samples=g_bytes_get_data(pcm,&abytes);
    GError *err=NULL;
    LiltProgress *p=lilt_progress_new("video/mp4",audio,&err);
    g_assert_no_error(err);
    g_assert_nonnull(p);
    guint pictures=0,heard=0;
    gsize cut=size*4/6;
    g_assert_true(lilt_progress_append(p,src,cut,&err));
    g_assert_no_error(err);
    gboolean sealed=FALSE,done=FALSE;
    for(guint i=0;i<160;i++){
        LiltProgressEvent e;
        LiltProgressStatus state=lilt_progress_next(p,&e,1200,&err);
        g_assert_no_error(err);
        if(state==LILT_PROGRESS_NEED_BYTES){
            g_assert_false(sealed);
            g_assert_cmpuint(pictures,>=,7);
            if(audio)g_assert_cmpuint(heard,>,0);
            g_assert_true(lilt_progress_append(p,src+cut,size-cut,&err));
            g_assert_no_error(err);
            g_assert_true(lilt_progress_finish(p,&err));
            g_assert_no_error(err);
            sealed=TRUE;
            continue;
        }
        if(state==LILT_PROGRESS_END){done=TRUE;break;}
        if(state==LILT_PROGRESS_FRAME){
            g_assert_cmpuint(e.width,==,480);
            g_assert_cmpuint(e.height,==,270);
            g_assert_cmpuint(e.size,==,480*270*4);
            g_assert_cmpint(e.pts_us,==,((gint64)pictures*1000000+12)/24);
            gsize offset=(gsize)pictures*e.size;
            g_assert_cmpuint(offset+e.size,<=,vbytes);
            g_assert_cmpmem(e.data,e.size,video+offset,e.size);
            pictures++;continue;
        }
        g_assert_cmpint(state,==,LILT_PROGRESS_PCM);
        g_assert_true(audio);
        g_assert_cmpuint(e.samples,>,0);
        g_assert_cmpuint(e.size,==,e.samples*2);
        g_assert_cmpint(e.pts_us,==,((gint64)heard*1000000+12000)/24000);
        gsize offset=(gsize)heard*2;
        g_assert_cmpuint(offset+e.size,<=,abytes);
        g_assert_cmpmem(e.data,e.size,samples+offset,e.size);
        heard+=e.samples;
    }
    g_assert_true(done&&sealed);
    g_assert_cmpuint(pictures,==,24);
    g_assert_cmpuint(vbytes,==,(gsize)pictures*480*270*4);
    g_assert_cmpuint(heard,==,audio?24064:0);
    if(audio)g_assert_cmpuint(abytes,==,heard*2);
    lilt_progress_free(p);
    g_print("verified full reference pixels=%u frames, samples=%u, all timestamps\n",pictures,heard);
}
int main(void){
    g_autoptr(GBytes) input=read_bytes("clock.mp4");
    g_autoptr(GBytes) picture=read_bytes("reference.rgb");
    g_autoptr(GBytes) sound=read_bytes("reference.pcm");
    verify(input,picture,sound,FALSE);
    verify(input,picture,sound,TRUE);
    return 0;
}
