#ifndef LILT_TRIAL_PREFIX_H
#define LILT_TRIAL_PREFIX_H
#include "src/media_feed.h"
/* Observe the integrated GTK player, not an independent decoder. The page
 * has not requested its last resource at either color checkpoint. */
static gboolean drive_prefix(App *app,Tab *t){
    static guint step=0,page=0;
    static gint64 hold_at=0,held=0,click_at=0;
    if(!t||t->cancel||!t->doc||t->script_io||!t->cache)return G_SOURCE_CONTINUE;
    Document *d=t->doc;LiltFeed *feed=d->feed;
    if(step==9){
        g_assert_cmpstr(d->url,==,"about:blank");g_assert_null(feed);
        g_assert_null(t->stream);g_assert_null(d->session);
        passed=TRUE;gtk_widget_destroy(app->window);return G_SOURCE_REMOVE;
    }
    if(!feed||!d->session||feed->failed||strstr(d->title,"error")||strstr(d->title,"Error"))
        g_error("Prefix %u/%u: title %s, status %d, feed %d, session %d",page,step,d->title,
                d->script_status,feed!=NULL,d->session!=NULL);
    gboolean paired=g_strcmp0(g_getenv("LILT_PAIR_CHECK"),"1")==0;
    gboolean vorbis=page&&paired&&g_strcmp0(g_getenv("LILT_VORBIS_CHECK"),"1")==0;
    gboolean seek=g_strcmp0(g_getenv("LILT_SEEK_CHECK"),"1")==0;
    g_assert_cmpint(!!feed->audio,==,paired);
    if(paired){
        g_assert_false(feed->audio->failed);g_assert_cmpuint(feed->audio->size,>,0);
        g_assert_cmpuint(feed->audio->pieces->len,==,feed->pieces->len);
        g_assert_cmpint(feed->audio->finished,==,feed->finished);
        g_assert_cmpint(!!d->buffered_audio,==,feed->finished);
    }
    g_assert_cmpuint(d->synthetic_sources,==,0);
    if(step>0){g_assert_true(stream_is_progressive(t->stream));g_assert_true(stream_muted(t->stream));}
    gint64 now=g_get_monotonic_time(),pos=stream_position(t->stream);
    if(step<7){g_assert_false(feed->finished);g_assert_null(d->buffered_clip);}
    guint samples=stream_timed_samples(t->stream);
    if(!paired)g_assert_cmpuint(samples,==,0);
    switch(step){
    case 0:
        g_assert_true(g_str_has_prefix(d->title,"Ready:1:0:"));
        g_assert_null(t->stream);g_assert_cmpuint(feed->pieces->len,==,1);
        g_assert_cmpuint(feed->family,==,page+1);
        g_print("Prefix initial %u: %zu bytes | %s\n",page,feed->size,d->title);
        click_at=now;page_button(t);step++;break;
    case 1:
        if(pos<165000||!g_str_has_prefix(d->title,"Playing:1:1:"))break;
        verify_frame(t,2);
        if(paired){
            g_assert_cmpuint(samples,>,3400);g_assert_cmpuint(samples,<,16000);
            g_print("Timed PCM before EOF: %u samples, red\n",samples);
        }
        g_print("Prefix visible before final: red %zu bytes, +%"G_GINT64_FORMAT"us, %s\n",feed->size,now-click_at,d->title);
        if(!page)capture(app,paired?"tmp/split-red.png":"tmp/prefix-red.png");
        activate(t,d->buffered_video);hold_at=now;held=pos;step++;break;
    case 2:
        g_assert_false(stream_playing(t->stream));g_assert_cmpint(held,==,pos);
        if(now-hold_at<150000)break;
        g_assert_true(g_str_has_prefix(d->title,"Paused:1:1:"));
        activate(t,d->buffered_video);step++;break;
    case 3:
        if(!stream_starved(t->stream))break;
        hold_at=now;held=pos;step++;break;
    case 4:
        g_assert_true(stream_starved(t->stream));g_assert_cmpint(held,==,pos);
        if(now-hold_at<160000)break;
        g_print("Prefix clock held: %"G_GINT64_FORMAT"us for %"G_GINT64_FORMAT"us\n",pos,now-hold_at);
        if(!page)capture(app,paired?"tmp/split-wait.png":"tmp/prefix-wait.png");
        page_button(t);step=seek?10:5;hold_at=now;break;
    case 10:
        if(!(stream_snapshot(t->stream).flags&PLAY_SEEKING)||now-hold_at<180000)break;
        g_assert_true(g_str_has_prefix(d->title,"Seeking:1:1:"));
        g_assert_cmpint(held,==,pos);g_assert_cmpuint(feed->pieces->len,==,1);
        g_assert_false(feed->finished);verify_frame(t,2);
        g_print("Pending jump held: red at %"G_GINT64_FORMAT"us awaiting 1250000us\n",pos);
        page_button(t);step=5;break;
    case 5:
        g_assert_cmpuint(feed->pieces->len,==,2);
        g_assert_cmpuint(feed->size,>,g_bytes_get_size(g_ptr_array_index(feed->pieces,0)));
        step++;break;
    case 6:
        if(pos<(seek?1250000:1190000)||!g_str_has_prefix(d->title,"Playing:3:1:"))break;
        g_assert_false(!!(stream_snapshot(t->stream).flags&PLAY_SEEKING));
        verify_frame(t,0);
        if(paired){
            g_assert_cmpuint(samples,>,27000);g_assert_cmpuint(samples,<,44000);
            g_print("Timed PCM before EOF: %u samples, blue\n",samples);
        }
        g_print("Prefix visible before final: blue %zu bytes, +%"G_GINT64_FORMAT"us, %s\n",feed->size,now-click_at,d->title);
        if(!page)capture(app,paired?"tmp/split-blue.png":"tmp/prefix-blue.png");
        if(seek){activate(t,d->buffered_video);step=11;break;}
        page_button(t);step++;break;
    case 11:
        g_assert_false(stream_playing(t->stream));
        g_assert_true(g_str_has_prefix(d->title,"Paused:3:1:"));
        page_button(t);step=12;break;
    case 12:
        if(!g_str_has_prefix(d->title,"Rewound:3:1:"))break;
        g_assert_false(stream_playing(t->stream));
        g_assert_cmpint(pos,==,250000);
        g_assert_cmpint(stream_extent(t->stream),>=,1250000);
        g_assert_false(feed->finished);verify_frame(t,2);
        g_print("Paused red after rewind: %"G_GINT64_FORMAT"us · extent %"G_GINT64_FORMAT"us\n",pos,stream_extent(t->stream));
        activate(t,d->buffered_video);step=14;break;
    case 14:
        if(!stream_playing(t->stream)||!g_str_has_prefix(d->title,"Playing:3:1:"))break;
        page_button(t);step=7;break;
    case 7:
        g_assert_true(feed->finished);g_assert_nonnull(d->buffered_clip);
        g_assert_cmpuint(feed->size,==,g_bytes_get_size(d->buffered_clip));
        g_assert_cmpuint(feed->pieces->len,==,3);
        step++;break;
    case 8:
        if(stream_playing(t->stream))break;
        g_assert_true(g_str_has_prefix(d->title,"Ended:4:1:"));
        g_assert_cmpint(pos,>,1700000);
        if(paired){
            g_assert_cmpuint(samples,==,vorbis?48480:page?48000:48640);
            g_print("Timed PCM ended: %u samples\n",samples);
        }
        g_print("Prefix ended: %s with %zu bytes, +%"G_GINT64_FORMAT"us\n",d->title,feed->size,now-click_at);
        if(seek){activate(t,d->buffered_video);step=13;break;}
        goto next_page;
    case 13:
        if(pos<105000||pos>850000||!g_str_has_prefix(d->title,"Playing:4:1:"))break;
        verify_frame(t,2);g_assert_true(stream_playing(t->stream));
        g_print("Visible replay after EOF: %"G_GINT64_FORMAT"us after restarting from cached data\n",pos);
next_page:
        if(page==0){page++;step=0;navigate(t,pages[1],TRUE);}
        else{step=9;navigate(t,"about:blank",TRUE);}
        break;
    }
    if(step&&step!=9&&now-click_at>8500000)
        g_error("Prefix timeout on %u, step %u at %"G_GINT64_FORMAT"us, %s",page,step,pos,d->title);
    return G_SOURCE_CONTINUE;
}
#endif
