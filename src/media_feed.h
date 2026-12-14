#ifndef LILT_MEDIA_FEED_H
#define LILT_MEDIA_FEED_H
#include "media/mse/mse.h"
#include <string.h>
/* The owner (GTK) publishes only accepted, immutable segments. Keeping
 * them independently of the tab allows teardown with a last frame in
 * flight. A complete seal must agree byte for byte with every prior cut. */
typedef struct LiltFeed {
    GPtrArray *pieces;
    struct LiltFeed *audio;
    char mime[256];
    LiltMse *gate;
    gsize size;
    guint family;
    gboolean finished,failed;
} LiltFeed;
static inline void feed_discard(gpointer p){
    LiltFeed *f=p;
    if(f->audio)g_rc_box_release_full(f->audio,feed_discard);
    g_ptr_array_unref(f->pieces);lilt_mse_free(f->gate);
}
static inline void feed_release(LiltFeed *f){if(f)g_rc_box_release_full(f,feed_discard);}
static inline LiltFeed *feed_ref(LiltFeed *f){return g_rc_box_acquire(f);}
static inline LiltFeed *feed_new(guint family,const char *mime){
    LiltMse *gate=lilt_mse_new(lilt_mse_container(family),NULL);
    if(!gate)return NULL;
    LiltFeed *f=g_rc_box_new0(LiltFeed);f->gate=gate;f->family=family;g_strlcpy(f->mime,mime,sizeof f->mime);
    f->pieces=g_ptr_array_new_with_free_func((GDestroyNotify)g_bytes_unref);return f;
}
static inline gboolean feed_apply(LiltFeed *f,GBytes *bytes,gsize offset,gboolean seal){
    gsize n;const guint8 *src=g_bytes_get_data(bytes,&n);
    if(f->finished||f->failed||n>LILT_MSE_MAX_BYTES)return FALSE;
    if(!n)return !seal&&offset==f->size&&offset>0;
    if(seal){
        gsize size=0;const guint8 *prior=lilt_mse_prefix(f->gate,&size);
        if(!prior||size!=f->size||size>n||memcmp(src,prior,size))goto fail;
        offset=size;src+=size;n-=size;
    }else if(offset!=f->size||n>LILT_MSE_MAX_BYTES-offset)goto fail;
    if(n){
        if(!lilt_mse_append(f->gate,src,n,NULL))goto fail;
        g_ptr_array_add(f->pieces,seal?g_bytes_new_from_bytes(bytes,offset,n):g_bytes_ref(bytes));
        f->size+=n;
    }
    if(seal){
        GBytes *complete=lilt_mse_end(f->gate,NULL);
        if(!complete)goto fail;
        g_bytes_unref(complete);f->finished=TRUE;lilt_mse_free(f->gate);f->gate=NULL;
    }
    return TRUE;
fail:
    f->failed=TRUE;return FALSE;
}
#endif
