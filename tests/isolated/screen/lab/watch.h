/* The C controller can unblock on F5/Escape during an outstanding GET.
 * A paired UNWATCH/receipt resolves the race with an arriving response.
 * These two host actions never become renderer messages. */
static gboolean host_ready(gint fd,GIOCondition what,gpointer p){
    (void)fd;(void)what;
    *(int *)p=1;
    return G_SOURCE_REMOVE;
}
static int watch_for_control(View *s){
    for(int n=0;gtk_events_pending();n++){
        if(n>=128||s->broken)return 0;
        gtk_main_iteration_do(FALSE);
    }
    s->lifecycle_only=1;s->waiting=1;
    int awake=0;
    guint source=g_unix_fd_add(0,G_IO_IN|G_IO_HUP|G_IO_ERR|G_IO_NVAL,host_ready,&awake);
    if(!source||!message(rec(s->id,ARMED,s->phase,WATCH,0,0,0)))return 0;
    while(!awake&&!s->acted&&!s->broken)gtk_main_iteration_do(TRUE);
    s->waiting=s->lifecycle_only=0;
    if(!awake)g_source_remove(source);
    Record release;
    if(s->broken||!io(&release,sizeof release,0)||
       !match(release,s->id,UNWATCH,s->phase)||!empty(release))return 0;
    return message(rec(s->id,CLEARED,s->phase,s->reset,0,0,0));
}
