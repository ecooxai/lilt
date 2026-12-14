#ifndef LILT_TAB_INPUT_H
#define LILT_TAB_INPUT_H
/* These callbacks run only in the parent GTK process. The worker can neither
 * open a permission dialog nor supply a permission, path, or document ID. */
static gboolean eligible_tab(Tab *t){
    return t&&!t->closed&&t->app->alive&&!t->app->minimized&&current(t->app)==t&&
           t->doc&&t->doc->session&&
           !t->cancel&&enable_local_scripts&&g_str_has_prefix(t->doc->url,"file:///");
}
static guint checked_sources(Tab *t){
    if(!eligible_tab(t))return 0;
    return lilt_grant_flags(&t->grant,t->doc->url,t->doc_id);
}
static void input_badge(Tab *t){
    if(!t||t->closed||!t->app->alive||!t->app->virtual_badge||current(t->app)!=t)return;
    guint bits=checked_sources(t);
    GtkWidget *badge=t->app->virtual_badge;
    if(bits)gtk_button_set_label(GTK_BUTTON(badge),bits==LILT_GRANT_SILENCE?"Silence · Stop":
        bits&LILT_GRANT_SILENCE?"Virtual A/V · Stop":"Virtual video · Stop");
    gtk_widget_set_visible(badge,!!bits);
}
static void unset_input(Tab *t){
    lilt_grant_revoke(&t->grant);
    if(!t->doc)return;
    t->doc->synthetic_sources=0;
    for(guint i=0;i<t->doc->nodes->len;i++){
        Node *n=g_ptr_array_index(t->doc->nodes,i);
        n->virtual_frame=0;
    }
    if(t->closed)return;
    input_badge(t);
    invalidate(t);gtk_widget_queue_draw(t->view);
    if(!t->doc->session||t->cancel)return;
    if(t->script_io){
        /* An in-flight frame was produced under the old rights. Revoke it
         * synchronously rather than applying it under the new permission. */
        cancel_script_timer(t);g_cancellable_cancel(t->script_io);
        g_clear_object(&t->script_io);clear_actions(t);scripts_close(t->doc);
        status(t,"Virtual input stopped. Reload to resume the local script.");
    }else send_action(t,NULL,SCRIPT_SOURCES,NULL);
}
static void studio_updated(gpointer ptr){
    Tab *t=ptr;
    if(!t->closed&&t->doc&&t->doc->synthetic_sources)unset_input(t);
}
static void badge_click(GtkButton *button,gpointer data){
    (void)button;Tab *t=current(data);
    if(t&&t->doc&&t->doc->synthetic_sources)unset_input(t);
}
static void ask_input(GtkButton *button,gpointer data){
    App *app=data;Tab *t=current(app);
    GtkWidget *parent=gtk_widget_get_toplevel(GTK_WIDGET(button));
    if(!eligible_tab(t))return;
    if(checked_sources(t)){
        unset_input(t);gtk_button_set_label(button,"Allow virtual input for this page…");return;
    }
    if(!lilt_grant_available()){
        gtk_button_set_label(button,"Enable solid video and silence above first");return;
    }
    if(t->script_io){gtk_button_set_label(button,"Page busy · Try again");return;}
    g_object_ref(button);g_object_ref(parent);t->refs++;
    guint64 serial=t->doc_id;
    char *url=g_strdup(t->doc->url);
    LiltGrant temporary={0};
    guint mask=lilt_grant_prompt(GTK_WINDOW(parent),&temporary,url,serial);
    if(mask&&app->alive&&eligible_tab(t)&&serial==t->doc_id&&current(app)==t&&
       gtk_widget_get_visible(parent)&&!t->script_io&&!g_strcmp0(t->doc->url,url)&&
       lilt_grant_flags(&temporary,t->doc->url,t->doc_id)==mask){
        t->grant=temporary;
        t->doc->synthetic_sources=checked_sources(t);
        cancel_clip(t);
        send_action(t,NULL,SCRIPT_SOURCES,NULL);
        if(t->script_io){
            input_badge(t);gtk_button_set_label(button,"Stop virtual input for this page");
        }else unset_input(t);
    }
    lilt_grant_revoke(&temporary);g_free(url);
    unref_tab(t);g_object_unref(parent);g_object_unref(button);
}
#endif
