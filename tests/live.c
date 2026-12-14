/* Integration test: exercise the actual GTK app in an isolated X server.
 * Only targets the process and widgets started inside this test harness. */
#include "src/browser.c"
static int phase=0,ticks=0;static gboolean passed=FALSE;
static void shortcut(App *a,guint key,guint mods){
    GdkEventKey ev={.type=GDK_KEY_PRESS,.state=mods,.keyval=key};
    g_assert_true(keys(a->window,&ev,a));
}
static void choose(Tab *t,int id){
    g_assert_cmpint(id,<,(int)t->doc->controls->len);
    Node *n=g_ptr_array_index(t->doc->controls,id);
    GdkEventButton e={.type=GDK_BUTTON_PRESS,.button=1,.x=(n->x+2)*t->zoom,.y=(n->y+2-gtk_adjustment_get_value(t->scroll))*t->zoom};
    g_assert_true(click(t->view,&e,t));
}
static char *guide,*stress,*reading,*timers,*delayed,*lab,*visibility;
static Tab *first_page(App *a){
    GtkWidget *p=gtk_notebook_get_nth_page(GTK_NOTEBOOK(a->book),0);
    g_assert_nonnull(p);return g_object_get_data(G_OBJECT(p),"tab");
}
static void set_iconified(App *a,gboolean hidden){
    GdkEventWindowState e={.changed_mask=GDK_WINDOW_STATE_ICONIFIED,
                           .new_window_state=hidden?GDK_WINDOW_STATE_ICONIFIED:0};
    window_state(a->window,&e,a);
}
static Node *by_id(Document *d,const char *id){
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(!strcmp(attr(n,"id"),id))return n;
    }
    return NULL;
}
static void expect(Document *d,const char *id,const char *text){
    Node *n=by_id(d,id);g_assert_nonnull(n);g_assert_nonnull(n->first);
    g_assert_cmpstr(n->first->text,==,text);
}
static void capture(App *a,const char *file){
    if(!g_getenv("LILT_TEST_VISUALS"))return;
    GdkWindow *window=gtk_widget_get_window(a->window);g_assert_nonnull(window);
    gpointer owner=NULL;gdk_window_get_user_data(window,&owner);g_assert_true(owner==a->window);
    g_assert_true(gtk_widget_get_mapped(a->window));
    /* This function is only used on a separate private test Xvfb. */
    g_assert_cmpstr(g_getenv("DISPLAY"),!=,":100");
    GdkPixbuf *p=gdk_pixbuf_get_from_window(window,0,0,gdk_window_get_width(window),gdk_window_get_height(window));
    g_assert_nonnull(p);g_assert_true(gdk_pixbuf_save(p,file,"png",NULL,NULL));g_object_unref(p);
}
#include "live_grant.h"
static gboolean drive(gpointer unused){
    (void)unused;
    GList *wins=gtk_window_list_toplevels();App *a=NULL;
    for(GList *it=wins;it;it=it->next){
        GtkWindow *w=it->data;const char *title=gtk_window_get_title(w);
        if(!title||!strstr(title,"Lilt"))continue;
        GtkWidget *v=gtk_bin_get_child(GTK_BIN(w));
        if(!v||!GTK_IS_BOX(v))continue;
        GList *children=gtk_container_get_children(GTK_CONTAINER(v));
        for(GList *k=children;k;k=k->next)if(GTK_IS_NOTEBOOK(k->data)){
            GtkWidget *p=gtk_notebook_get_nth_page(k->data,0);
            if(p){Tab *t=g_object_get_data(G_OBJECT(p),"tab");if(t)a=t->app;}
        }
        g_list_free(children);
    }
    g_list_free(wins);

    if(++ticks>180){g_printerr("Timeout: %d\n",phase);gtk_main_quit();return G_SOURCE_REMOVE;}
    if(!a)return G_SOURCE_CONTINUE;
    Tab *t=current(a);if(!t||t->cancel||!t->cache||!t->doc||t->script_io)return G_SOURCE_CONTINUE;
    Document *d=t->doc;
    g_print("event state %d: %s\n",phase,d->title);
    switch(phase++){
    case 0:
        g_assert_cmpint(d->script_status,==,1);g_assert_nonnull(d->session);
        g_assert_cmpstr(d->title,==,"Tidal pools | Field Atlas");g_assert_cmpuint(d->controls->len,==,3);
        expect(d,"count","Your field notes");capture(a,"tmp/live-01.png");choose(t,1);break;
    case 1:
        expect(d,"count","Your field notes  ·  1");expect(d,"stops","Tidal pools");
        choose(t,0);break;
    case 2:
        g_assert_cmpstr(d->title,==,"Redwood groves | Field Atlas");
        g_assert_cmpstr(attr(by_id(d,"panel"),"class"),==,"redwood");
        g_assert_nonnull(strstr(gtk_window_get_title(GTK_WINDOW(a->window)),"Redwood groves"));
        capture(a,"tmp/live-02.png");choose(t,1);choose(t,0);
        g_assert_cmpuint(t->action_count,==,1);break;
    case 3:
        g_assert_cmpstr(d->title,==,"High desert | Field Atlas");
        expect(d,"stops","Tidal pools   →   Redwood groves");
        capture(a,"tmp/live-03.png");
        shortcut(a,GDK_KEY_Tab,0);shortcut(a,GDK_KEY_space,0);break;
    case 4:
        expect(d,"count","Your field notes  ·  3");
        expect(d,"stops","Tidal pools   →   Redwood groves   →   High desert");
        shortcut(a,GDK_KEY_Return,0);break;
    case 5:
        expect(d,"count","Your field notes  ·  2");
        choose(t,2);break;
    case 6:
        expect(d,"count","Your field notes");g_assert_cmpstr(d->title,==,"Tidal pools | Field Atlas");
        choose(t,0);navigate(t,stress,TRUE);break;
    case 7:
        g_assert_nonnull(d->session);g_assert_cmpstr(d->title,==,"Small counter");
        for(int i=0;i<12;i++)choose(t,0);
        break;
    case 8:
        g_assert_cmpstr(d->title,==,"Count 12");
        expect(d,"label","12");g_assert_cmpstr(attr(by_id(d,"label"),"data-value"),==,"12");
        choose(t,1);break;
    case 9:
        g_assert_null(d->session);g_assert_cmpstr(d->title,==,"Count 12");
        g_assert_true(field_disabled(by_id(d,"hang")));
        enable_local_scripts=FALSE;
        navigate(t,guide,TRUE);break;
    case 10:
        g_assert_null(d->session);g_assert_cmpint(d->script_status,==,0);
        g_assert_cmpstr(d->title,==,"Field Atlas");g_assert_true(field_disabled(by_id(d,"nextPlace")));
        enable_local_scripts=TRUE;navigate(t,reading,TRUE);break;
    case 11:
        g_assert_nonnull(d->session);expect(d,"count","3 titles");
        g_assert_cmpuint(d->controls->len,==,5);
        capture(a,"tmp/live-input-01.png");
        choose(t,0);g_assert_true(GTK_IS_ENTRY(t->editor));
        gtk_entry_set_text(GTK_ENTRY(t->editor),"r");
        gtk_entry_set_text(GTK_ENTRY(t->editor),"river");
        gtk_entry_set_text(GTK_ENTRY(t->editor),"river a");
        g_assert_cmpuint(t->action_count,<=,1);break;
    case 12:
        expect(d,"count","1 title");g_assert_cmpstr(attr(by_id(d,"book1"),"class"),==,"row");
        g_assert_cmpstr(attr(by_id(d,"book2"),"class"),==,"hidden");
        gtk_entry_set_text(GTK_ENTRY(t->editor),"");choose(t,1);
        g_assert_true(GTK_IS_COMBO_BOX(t->editor));
        g_assert_true(gtk_combo_box_set_active_id(GTK_COMBO_BOX(t->editor),"essay"));break;
    case 13:
        expect(d,"count","2 titles");expect(d,"activity","2 changes · filter");
        choose(t,2);break;
    case 14:
        expect(d,"count","1 title");expect(d,"activity","3 changes · stars");
        g_assert_true(field_checked(by_id(d,"stars")));
        capture(a,"tmp/live-input-02.png");
        choose(t,3);g_assert_true(GTK_IS_TEXT_VIEW(t->editor));
        gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(t->editor)),"Signal · Echo",-1);break;
    case 15:
        expect(d,"state","13 characters");
        choose(t,4);break;
    case 16:
        expect(d,"state","Pinned: Signal · Echo");expect(d,"activity","4 changes · note");
        capture(a,"tmp/live-input-03.png");choose(t,2);break;
    case 17:
        expect(d,"count","2 titles");g_assert_false(field_checked(by_id(d,"stars")));
        choose(t,0);gtk_entry_set_text(GTK_ENTRY(t->editor),"no match");break;
    case 18:
        expect(d,"count","0 titles");g_assert_cmpstr(attr(by_id(d,"empty"),"class"),==,"row");
        choose(t,2);navigate(t,reading,TRUE);break;
    case 19:
        expect(d,"count","3 titles");
        g_assert_cmpuint(t->action_count,==,0);g_assert_null(t->editor);
        g_assert_cmpstr(field_value(by_id(d,"query")),==,"");
        navigate(t,timers,TRUE);break;
    case 20:
        if(d->session){phase--;break;}
        g_assert_cmpstr(d->title,==,"All timers settled");
        g_assert_false(d->action_limit);g_assert_cmpuint(t->script_timer,==,0);
        expect(d,"check","3 ticks; callback args; microtask; frame");
        g_assert_false(gtk_widget_get_visible(a->console_bar));
        shortcut(a,GDK_KEY_j,GDK_CONTROL_MASK|GDK_SHIFT_MASK);
        g_assert_true(gtk_widget_get_visible(a->console_bar));g_assert_cmpuint(d->log.count,==,2);
        {
            const char *contents=gtk_label_get_text(GTK_LABEL(a->console_text));
            g_assert_nonnull(strstr(contents,"Timer fixture"));g_assert_nonnull(strstr(contents,"Ready 3 <timers>"));
        }
        phase=47;break;
    case 47:
        capture(a,"tmp/live-console.png");
        phase=21;navigate(t,delayed,TRUE);break;
    case 21:
        g_assert_cmpuint(d->log.count,==,0);
        g_assert_cmpstr(gtk_label_get_text(GTK_LABEL(a->console_text)),==,"No messages from this page.");
        shortcut(a,GDK_KEY_j,GDK_CONTROL_MASK|GDK_SHIFT_MASK);
        g_assert_false(gtk_widget_get_visible(a->console_bar));
        g_print("Page log: toggle, literal text and navigation reset OK\n");
        g_assert_cmpstr(d->title,==,"Pending");g_assert_nonnull(d->session);
        g_assert_cmpuint(t->script_timer,>,0);navigate(t,guide,TRUE);
        g_assert_cmpuint(t->script_timer,==,0);break;
    case 22:
        g_assert_cmpstr(d->title,==,"Tidal pools | Field Atlas");g_assert_nonnull(d->session);
        g_assert_cmpuint(t->script_timer,==,0);g_assert_false(d->action_limit);
        navigate(t,visibility,TRUE);phase=39;break;
    case 39:
        /* No controls and no initial timer. A visibility listener alone must
         * keep the event process alive. */
        g_assert_nonnull(d->session);g_assert_cmpstr(d->title,==,"V");
        new_tab(a,"about:blank");break;
    case 40:{
        Tab *old=first_page(a);g_assert_true(old!=t);
        if(old->script_io){phase--;break;}
        g_assert_true(old->doc->script_hidden);g_assert_cmpuint(old->script_timer,==,0);
        g_assert_cmpstr(old->doc->title,==,"Vh+");
        navigate(old,visibility,TRUE);break;}
    case 41:{
        Tab *old=first_page(a);
        if(old->cancel||old->script_io||!old->doc){phase--;break;}
        g_assert_cmpstr(old->doc->title,==,"H");g_assert_true(old->doc->script_hidden);
        close_tab(NULL,t);break;}
    case 42:
        g_assert_cmpstr(d->title,==,"Hv+");g_assert_false(d->script_hidden);
        set_iconified(a,TRUE);break;
    case 43:
        g_assert_cmpstr(d->title,==,"Hv+h+");g_assert_true(d->script_hidden);
        g_assert_cmpuint(scripts_wait_ms(d),>,0);g_assert_cmpuint(t->script_timer,==,0);break;
    case 44:
        g_assert_cmpstr(d->title,==,"Hv+h+");set_iconified(a,FALSE);break;
    case 45:
        if(!strcmp(d->title,"Hv+h+v+")){phase--;break;}
        g_assert_cmpstr(d->title,==,"Hv+h+v+f");g_assert_false(d->script_hidden);
        new_tab(a,"about:blank");close_tab(NULL,current(a));break;
    case 46:
        if(!strcmp(d->title,"Hv+h+v+fh+v+")){phase--;break;}
        g_assert_cmpstr(d->title,==,"Hv+h+v+fh+v+f");g_assert_false(d->script_hidden);
        g_print("Tab visibility: active, background load, minimize handler, frame resume, fast switch OK\n");
#ifdef LILT_MEDIA
        phase=23;navigate(t,lab,TRUE);break;
    case 23:
        g_assert_cmpstr(d->title,==,"Input lab");g_assert_nonnull(d->session);
        g_assert_cmpuint(d->controls->len,==,5);g_assert_cmpuint(checked_sources(t),==,0);
        expect(d,"permissions","Camera denied · Microphone denied · Screen denied");
        permit(t,0);choose(t,1);break;
    case 24:
        g_assert_cmpstr(d->title,==,"NotAllowedError");
        expect(d,"sources","No sources allowed");assert_frame(t,0);
        studio_select(a,1);permit(t,0);permit(t,5);break;
    case 25:
        expect(d,"sources","Virtual blue · Virtual silence");choose(t,1);break;
    case 26:
        g_assert_cmpstr(d->title,==,"Blue · 320 × 180");
        expect(d,"status","Silent · 480 samples");assert_frame(t,1);
        expect(d,"permissions","Camera granted · Microphone granted · Screen denied");
        capture(a,"tmp/live-grant-01.png");
        gtk_button_clicked(GTK_BUTTON(a->virtual_badge));break;
    case 27:
        g_assert_cmpstr(d->title,==,"Permission ended");assert_frame(t,0);
        g_assert_cmpuint(checked_sources(t),==,0);expect(d,"sources","No sources allowed");
        expect(d,"permissions","Camera denied · Microphone denied · Screen denied");
        capture(a,"tmp/live-grant-02.png");permit(t,4);break;
    case 28:
        expect(d,"permissions","Camera denied · Microphone granted · Screen denied");
        expect(d,"sources","Virtual silence");choose(t,1);break;
    case 29:
        g_assert_cmpstr(d->title,==,"NotAllowedError");choose(t,3);break;
    case 30:
        g_assert_cmpstr(d->title,==,"No video");
        expect(d,"status","Silent · 480 samples");assert_frame(t,0);
        studio_select(a,2);break;
    case 31:
        g_assert_cmpstr(d->title,==,"Permission ended");g_assert_cmpuint(checked_sources(t),==,0);
        permit(t,2);break;
    case 32:
        expect(d,"permissions","Camera granted · Microphone denied · Screen denied");
        expect(d,"sources","Virtual black");choose(t,2);break;
    case 33:
        g_assert_cmpstr(d->title,==,"Black · 320 × 180");assert_frame(t,2);
        expect(d,"status","No audio");capture(a,"tmp/live-grant-03.png");choose(t,4);break;
    case 34:
        g_assert_cmpstr(d->title,==,"Stopped");assert_frame(t,0);
        g_assert_cmpuint(checked_sources(t),==,2);navigate(t,lab,TRUE);break;
    case 35:
        g_assert_cmpstr(d->title,==,"Input lab");g_assert_cmpuint(checked_sources(t),==,0);
        expect(d,"sources","No sources allowed");g_assert_false(gtk_widget_get_visible(a->virtual_badge));
        permit(t,6);break;
    case 36:
        choose(t,1);break;
    case 37:
        g_assert_cmpstr(d->title,==,"Black · 320 × 180");assert_frame(t,2);
        expect(d,"status","Silent · 480 samples");studio_select(a,0);break;
    case 38:
        g_assert_cmpstr(d->title,==,"Permission ended");assert_frame(t,0);
        g_assert_cmpuint(checked_sources(t),==,0);g_assert_false(gtk_widget_get_visible(a->virtual_badge));
        studio_select(a,1);permit(t,5);phase=52;break;
    case 52:
        choose(t,1);break;
    case 53:
        assert_frame(t,1);
        new_tab(a,"about:blank");
        g_assert_cmpuint(d->synthetic_sources,==,0);
        g_assert_cmpuint(lilt_grant_flags(&t->grant,d->url,t->doc_id),==,0);
        g_assert_false(gtk_widget_get_visible(a->virtual_badge));
        break;
    case 54:{
        Tab *old=first_page(a);g_assert_true(old!=t);
        if(old->script_io){phase--;break;}
        g_assert_cmpstr(old->doc->title,==,"Permission ended");
        g_assert_true(old->doc->script_hidden);close_tab(NULL,t);break;}
    case 55:
        assert_frame(t,0);g_assert_cmpuint(checked_sources(t),==,0);
        expect(d,"permissions","Camera denied · Microphone denied · Screen denied");
        permit(t,5);break;
    case 56:
        choose(t,1);break;
    case 57:
        assert_frame(t,1);set_iconified(a,TRUE);
        g_assert_cmpuint(d->synthetic_sources,==,0);
        g_assert_cmpuint(lilt_grant_flags(&t->grant,d->url,t->doc_id),==,0);
        g_assert_false(gtk_widget_get_visible(a->virtual_badge));break;
    case 58:
        g_assert_cmpstr(d->title,==,"Permission ended");
        g_assert_true(d->script_hidden);set_iconified(a,FALSE);break;
    case 59:
        assert_frame(t,0);g_assert_cmpuint(checked_sources(t),==,0);
        expect(d,"permissions","Camera denied · Microphone denied · Screen denied");
        g_print("Foreground: input revoked on tab switch and minimize; no automatic restart\n");
        permit(t,5);phase=48;break;
    case 48:
        choose(t,1);break;
    case 49:
        assert_frame(t,1);
        g_assert_cmpuint(checked_sources(t),==,5);g_assert_true(gtk_widget_get_visible(a->virtual_badge));
        g_assert_nonnull(scripts_worker(d));
        g_subprocess_force_exit(scripts_worker(d));break;
    case 50:
        if(d->session){phase--;break;}
        g_assert_cmpuint(t->action_count,==,0);g_assert_cmpuint(t->script_timer,==,0);
        g_assert_cmpuint(d->synthetic_sources,==,0);assert_frame(t,0);
        g_assert_cmpuint(checked_sources(t),==,0);g_assert_false(gtk_widget_get_visible(a->virtual_badge));
        g_assert_cmpstr(t->message,==,"Page script stopped. Reload to retry.");
        g_print("Worker shutdown: idle input revoked, frame and UI cleared\n");
        studio_select(a,0);navigate(t,lab,TRUE);break;
    case 51:
        g_assert_nonnull(d->session);g_assert_cmpstr(d->title,==,"Input lab");
        g_assert_cmpuint(checked_sources(t),==,0);
        expect(d,"permissions","Camera denied · Microphone denied · Screen denied");
        g_print("Permissions: deny, combined, audio, video, revoke, new document OK\n");
#endif
        passed=TRUE;gtk_widget_destroy(a->window);return G_SOURCE_REMOVE;
    }
    return G_SOURCE_CONTINUE;
}
int main(int argc,char **argv){
    g_assert_cmpint(argc,==,1);
    guide=navigation_url(NULL,"examples/field-guide.html");stress=navigation_url(NULL,"tests/live-fixture.html");
    g_assert_true(g_str_has_prefix(guide,"file:///"));g_assert_true(g_str_has_prefix(stress,"file:///"));
    reading=navigation_url(NULL,"examples/reading-room.html");
    timers=navigation_url(NULL,"tests/live-timers.html");
    delayed=navigation_url(NULL,"tests/live-delayed.html");
    lab=navigation_url(NULL,"examples/input-lab.html");
    visibility=navigation_url(NULL,"tests/live-visibility.html");
    lilt_backend=FORCE_CPU;enable_local_scripts=TRUE;
    g_timeout_add(90,drive,NULL);browser(1,argv,guide);g_free(guide);g_free(stress);g_free(reading);g_free(timers);g_free(delayed);g_free(lab);g_free(visibility);
    return passed?0:1;
}
