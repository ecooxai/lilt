static void hide_menu(GtkButton *button,gpointer data){
    (void)button;
    App *a=data;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(a->more_button),FALSE);
}

static void open_menu_file(GtkButton *button,gpointer data){
    (void)button;choose_file(data);
}
static void open_menu_console(GtkButton *button,gpointer data){
    (void)button;toggle_console(current(data));
}
static void new_menu_tab(GtkButton *button,gpointer data){
    more(GTK_WIDGET(button),data);focus_entry(data);
}

static GtkWidget *add_action(App *a,GtkWidget *parent,const char *icon,
        const char *caption,const char *shortcut,GCallback callback){
    GtkWidget *item=gtk_button_new();
    GtkWidget *line=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,12);
    GtkWidget *label=gtk_label_new(caption);
    gtk_label_set_xalign(GTK_LABEL(label),0);
    gtk_box_pack_start(GTK_BOX(line),gtk_image_new_from_icon_name(icon,GTK_ICON_SIZE_MENU),FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(line),label,TRUE,TRUE,0);
    if(shortcut){
        GtkWidget *hint=gtk_label_new(shortcut);
        gtk_style_context_add_class(gtk_widget_get_style_context(hint),"shortcut");
        gtk_box_pack_end(GTK_BOX(line),hint,FALSE,FALSE,0);
    }
    gtk_container_add(GTK_CONTAINER(item),line);
    gtk_box_pack_start(GTK_BOX(parent),item,FALSE,FALSE,0);
    atk_object_set_name(gtk_widget_get_accessible(item),caption);
    g_signal_connect(item,"clicked",G_CALLBACK(hide_menu),a);
    g_signal_connect(item,"clicked",callback,a);
    return item;
}

static void menu_bar(App *a,GtkWidget *bar){
    GtkWidget *choice=gtk_menu_button_new();
    a->more_button=choice;
    gtk_widget_set_name(choice,"more");
    gtk_widget_set_tooltip_text(choice,"More (F10)");
    atk_object_set_name(gtk_widget_get_accessible(choice),"More");
    gtk_button_set_image(GTK_BUTTON(choice),gtk_image_new_from_icon_name("view-more-symbolic",GTK_ICON_SIZE_BUTTON));
    gtk_box_pack_end(GTK_BOX(bar),choice,FALSE,FALSE,0);
    GtkWidget *pop=gtk_popover_new(choice),*actions=gtk_box_new(GTK_ORIENTATION_VERTICAL,2);
    gtk_widget_set_name(pop,"lilt-menu");gtk_widget_set_name(actions,"lilt-actions");
    gtk_container_set_border_width(GTK_CONTAINER(actions),7);
    gtk_widget_set_size_request(actions,246,-1);
    gtk_popover_set_position(GTK_POPOVER(pop),GTK_POS_BOTTOM);
    gtk_container_add(GTK_CONTAINER(pop),actions);
    a->first_action=add_action(a,actions,"list-add-symbolic","New tab","Ctrl+T",G_CALLBACK(new_menu_tab));
    add_action(a,actions,"go-home-symbolic","Home","Alt+Home",G_CALLBACK(home));
    add_action(a,actions,"document-open-symbolic","Open file","Ctrl+O",G_CALLBACK(open_menu_file));
    gtk_box_pack_start(GTK_BOX(actions),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
    add_action(a,actions,"edit-find-symbolic","Find in page","Ctrl+F",G_CALLBACK(find_toolbar));
    a->record_action=add_action(a,actions,"media-record-symbolic","Record this tab…",NULL,G_CALLBACK(toggle_record));
    gtk_widget_set_tooltip_text(a->record_action,"Record only this page · no microphone or desktop");
    add_action(a,actions,"utilities-terminal-symbolic","Console","Ctrl+Shift+J",G_CALLBACK(open_menu_console));
    gtk_box_pack_start(GTK_BOX(actions),gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),FALSE,FALSE,0);
    add_action(a,actions,"preferences-system-symbolic","Settings","Ctrl+,",G_CALLBACK(settings));
    gtk_widget_show_all(actions);
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(choice),pop);
}

static void toolbar_resize(GtkWidget *bar,GtkAllocation *size,gpointer data){
    App *a=data;
    gboolean compact=size->width<560;
    GtkStyleContext *style=gtk_widget_get_style_context(bar);
    if(compact==gtk_style_context_has_class(style,"compact"))return;
    if(compact)gtk_style_context_add_class(style,"compact");
    else gtk_style_context_remove_class(style,"compact");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(a->address),GTK_ENTRY_ICON_PRIMARY,
        compact?NULL:"web-browser-symbolic");
    gtk_entry_set_placeholder_text(GTK_ENTRY(a->address),compact?"Address":"Open an address or file   ·   Ctrl+K to search");
}

static void toolbar(App *a,GtkWidget *box){
    GtkWidget *bar=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,3);
    gtk_widget_set_name(bar,"bar");
    gtk_box_pack_start(GTK_BOX(box),bar,FALSE,FALSE,0);
    a->back=button(bar,"go-previous-symbolic","Back (Alt + Left)",G_CALLBACK(back),a);
    a->next=button(bar,"go-next-symbolic","Forward (Alt + Right)",G_CALLBACK(next_page),a);
    GtkWidget *refresh=button(bar,"view-refresh-symbolic","Reload (Ctrl + R)",G_CALLBACK(reload),a);
    atk_object_set_name(gtk_widget_get_accessible(a->back),"Back");
    atk_object_set_name(gtk_widget_get_accessible(a->next),"Forward");
    atk_object_set_name(gtk_widget_get_accessible(refresh),"Reload");
    a->address=gtk_entry_new();gtk_widget_set_name(a->address,"url");
    gtk_entry_set_icon_from_icon_name(GTK_ENTRY(a->address),GTK_ENTRY_ICON_PRIMARY,"web-browser-symbolic");
    gtk_entry_set_icon_activatable(GTK_ENTRY(a->address),GTK_ENTRY_ICON_PRIMARY,FALSE);
    gtk_entry_set_placeholder_text(GTK_ENTRY(a->address),"Open an address or file   ·   Ctrl+K to search");
    gtk_entry_set_width_chars(GTK_ENTRY(a->address),6);
    gtk_entry_set_max_length(GTK_ENTRY(a->address),LILT_MAX_URI);
    atk_object_set_name(gtk_widget_get_accessible(a->address),"Address");
    gtk_box_pack_start(GTK_BOX(bar),a->address,TRUE,TRUE,5);
    g_signal_connect(a->address,"activate",G_CALLBACK(address_go),a);
    menu_bar(a,bar);
    g_signal_connect(bar,"size-allocate",G_CALLBACK(toolbar_resize),a);
}

/* Keep capture controls outside the menu whenever a source is active. */
static void capture_actions(App *a,GtkWidget *info){
    a->record_button=gtk_button_new_with_label("Record");
    gtk_widget_set_name(a->record_button,"record");
    gtk_widget_set_no_show_all(a->record_button,TRUE);
    gtk_box_pack_start(GTK_BOX(info),a->record_button,FALSE,FALSE,0);
    g_signal_connect(a->record_button,"clicked",G_CALLBACK(toggle_record),a);
#ifdef LILT_MEDIA
    a->virtual_badge=gtk_button_new_with_label("Virtual input · Stop");
    gtk_widget_set_name(a->virtual_badge,"stop-input");
    gtk_widget_set_no_show_all(a->virtual_badge,TRUE);
    gtk_widget_set_tooltip_text(a->virtual_badge,"Revoke access to solid colors or silence for this page");
    gtk_box_pack_start(GTK_BOX(info),a->virtual_badge,FALSE,FALSE,0);
    g_signal_connect(a->virtual_badge,"clicked",G_CALLBACK(badge_click),a);
#endif
}
