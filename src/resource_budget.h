#ifndef LILT_RESOURCE_BUDGET_H
#define LILT_RESOURCE_BUDGET_H
#include <gio/gio.h>

/* One short-lived deadline for the whole batch, not one per request.
 * Session IO is synchronous and can be on a worker without a main loop.
 * A cancellable shared with the parent cannot be used here: a child timeout
 * must not abort the top-level navigation or an unrelated resource batch. */
typedef struct {
    GCancellable *cancel,*parent;
    gulong signal;
    GThread *clock;
    GMutex mutex;
    GCond cond;
    gboolean done;
    gint64 deadline;
    gsize left;
    unsigned hops;
} ResourceBudget;
static void propagate_stop(GCancellable *sender,gpointer data){
    (void)sender;
    g_cancellable_cancel(data);
}
static gpointer budget_clock(gpointer data){
    ResourceBudget *b=data;
    g_mutex_lock(&b->mutex);
    while(!b->done&&g_cond_wait_until(&b->cond,&b->mutex,b->deadline)){}
    gboolean expired=!b->done;
    g_mutex_unlock(&b->mutex);
    if(expired)g_cancellable_cancel(b->cancel);
    return NULL;
}
static void budget_start(ResourceBudget *b,GCancellable *parent,gint64 duration,gsize bytes,unsigned hops){
    *b=(ResourceBudget){.left=bytes,.hops=hops,.cancel=g_cancellable_new(),
                        .deadline=g_get_monotonic_time()+duration,.parent=parent};
    g_mutex_init(&b->mutex);g_cond_init(&b->cond);
    if(parent)b->signal=g_cancellable_connect(parent,G_CALLBACK(propagate_stop),b->cancel,NULL);
    b->clock=g_thread_try_new("lilt-resources",budget_clock,b,NULL);
    if(!b->clock)g_cancellable_cancel(b->cancel);
}
static gboolean budget_time_left(ResourceBudget *b){
    return !g_cancellable_is_cancelled(b->cancel)&&g_get_monotonic_time()<b->deadline;
}
static inline gboolean budget_open(ResourceBudget *b){
    return b->left&&b->hops&&budget_time_left(b);
}
static inline gboolean budget_charge(ResourceBudget *b,guint64 count){
    if(!b)return TRUE;
    if(count>b->left){b->left=0;return FALSE;}
    b->left-=(gsize)count;
    return TRUE;
}
static gboolean budget_finish(ResourceBudget *b){
    g_mutex_lock(&b->mutex);b->done=TRUE;g_cond_signal(&b->cond);g_mutex_unlock(&b->mutex);
    if(b->clock)g_thread_join(b->clock);
    if(b->signal)g_cancellable_disconnect(b->parent,b->signal);
    gboolean ok=budget_time_left(b);
    g_clear_object(&b->cancel);g_cond_clear(&b->cond);g_mutex_clear(&b->mutex);
    return ok;
}
#endif
