/* The native shell. Keep styles off site content and other GTK windows. */
static const char lilt_shell_style[] =
    "#bar {background:linear-gradient(to right,#e7f4ff,#ecedff);padding:8px 12px;"
    " border-bottom:1px solid #dce3fa;}"
    "#bar button, #lilt-actions button, #find button, #lilt-tabs tab button {"
    " background:none; border:0; box-shadow:none; text-shadow:none; color:#484d83;"
    " border-radius:18px; padding:0; min-height:36px; min-width:36px;}"
    "#bar button:disabled {color:#949fc1;}"
    "#bar button:hover, #bar button:focus, #find button:hover, #lilt-tabs tab button:hover {background:#dbe2fd;}"
    "#bar #more {background:#dedeff; color:#484899;}"
    "#bar #more:focus {box-shadow:inset 0 0 0 2px #9694e6;}"
    "#bar #more:hover, #bar #more:checked {background:#6664c5; color:white;}"
    "#url {color:#212a52; background:#fdfdff; border:1px solid #d6def4;"
    " border-radius:22px; padding:0 14px; min-height:38px; box-shadow:0 1px 2px rgba(65,79,145,0.05); font-size:14px;}"
    "#url image {color:#777ab2; padding-right:7px;}"
    "#url:focus,#find entry:focus,#lilt-settings entry:focus {border-color:#8584dc;box-shadow:0 0 0 2px rgba(125,120,219,0.16);}"
    "#url selection,#find entry selection,#lilt-settings entry selection {background:#d5dbff;color:#212559;}"
    "#lilt-menu {background:#fdfdff;border-radius:18px; border:1px solid #d8def4; color:#272e55;}"
    "#lilt-actions button {border-radius:12px; color:#272e55; padding:2px 12px; min-height:36px;}"
    "#lilt-actions button image {color:#6564ad;}"
    "#lilt-actions .shortcut {color:#717897;font-size:12px;}"
    "#lilt-actions button:hover,#lilt-actions button:focus {background:#ecedff;color:#464398;}"
    "#lilt-actions separator {background:#e0e5f6; margin:5px 9px;}"
    "#lilt-settings {background:linear-gradient(to bottom,#e5f3ff,#f0efff); color:#252e55;}"
    "#lilt-settings #lilt-logo {font-size:26px;font-weight:bold;color:#252e55;}"
    "#lilt-settings #lilt-version {background:#dcddff;color:#504d96;border-radius:14px;"
    " padding:4px 10px;font-size:12px;font-weight:bold;}"
    "#lilt-settings .group {background:#fefeff;border:1px solid #dce2f5;border-radius:16px;padding:14px;}"
    "#lilt-settings .subtle {color:#565f80;font-size:13px;}"
    "#lilt-settings button,#lilt-settings entry,#find entry {background:#f7f9ff;color:#3c426c;"
    " border:1px solid #d6def5;border-radius:14px;text-shadow:none;box-shadow:none;padding:3px 12px;}"
    "#lilt-settings button:hover {background:#e5e9ff;}"
    "#lilt-settings button.suggested-action {background:#6260be;color:white;border-color:#6260be;}"
    "#lilt-settings button.suggested-action:hover {background:#5351ac;}"
    "#find {background:#f7f8ff;padding:6px 10px;border-bottom:1px solid #dce3fa;color:#454e77;}"
    "#find button {min-width:30px;min-height:30px;}"
    "#info {min-height:28px;padding:2px 12px;background:#f3f6ff;color:#505b81;font-size:12px; border-top:1px solid #e0e5f5;}"
    "#info #stop-recording,#info #stop-input {background:#aa2d53;color:white;border:0;box-shadow:none;"
    " text-shadow:none; border-radius:14px;font-weight:bold;padding:0 9px;min-height:28px;}"
    "#lilt-tabs {border:0;}"
    "#lilt-tabs header {background:#eef2ff;border:0;padding:3px 10px 4px;}"
    "#lilt-tabs tab {min-height:29px;margin:0 3px;padding:1px 7px 1px 11px; color:#535f87; border:0; border-radius:16px;box-shadow:none;}"
    "#lilt-tabs tab:checked {background:#dcdfff;color:#393975;}"
    "#lilt-tabs tab button {min-width:24px;min-height:24px;padding:0;}"
    "#bar.compact {padding:6px 7px;}"
    "#bar.compact button {min-width:36px;}"
    "#bar.compact #url {padding:0 10px;}";

/* A small, original sky vignette for Settings; no external theme files. */
static gboolean horizon(GtkWidget *canvas,cairo_t *cr,gpointer data){
    (void)data;
    double w=gtk_widget_get_allocated_width(canvas),h=gtk_widget_get_allocated_height(canvas);
    cairo_save(cr);
    cairo_translate(cr,w-154,(h-58)/2);
    cairo_set_source_rgb(cr,1,.83,.85);cairo_arc(cr,101,24,15,0,2*G_PI);cairo_fill(cr);
    cairo_set_source_rgb(cr,.77,.81,.98);
    cairo_move_to(cr,8,49);cairo_line_to(cr,46,23);cairo_line_to(cr,62,34);
    cairo_line_to(cr,86,11);cairo_line_to(cr,135,49);cairo_close_path(cr);cairo_fill(cr);
    cairo_set_source_rgb(cr,.99,.99,1);
    cairo_move_to(cr,74,23);cairo_line_to(cr,86,11);cairo_line_to(cr,101,23);
    cairo_line_to(cr,89,20);cairo_line_to(cr,86,24);cairo_line_to(cr,83,20);cairo_fill(cr);
    cairo_set_source_rgb(cr,.63,.69,.92);
    cairo_move_to(cr,0,49);cairo_curve_to(cr,48,26,66,52,103,37);
    cairo_curve_to(cr,122,30,130,37,153,49);cairo_close_path(cr);cairo_fill(cr);
    static const double locations[][3]={{31,20,6},{15,34,4},{50,10,3.5}};
    for(guint i=0;i<G_N_ELEMENTS(locations);i++){
        cairo_save(cr);cairo_translate(cr,locations[i][0],locations[i][1]);
        double radius=locations[i][2];
        cairo_set_source_rgb(cr,.98,.68,.78);
        for(int p=0;p<5;p++){
            cairo_rotate(cr,2*G_PI/5);
            cairo_arc(cr,0,-radius*.59,radius*.41,0,2*G_PI);cairo_fill(cr);
        }
        cairo_set_source_rgb(cr,1,1,.94);cairo_arc(cr,0,0,radius*.27,0,2*G_PI);cairo_fill(cr);
        cairo_restore(cr);
    }
    cairo_restore(cr);return FALSE;
}

static GtkWidget *setting_group(GtkWidget *parent){
    GtkWidget *group=gtk_box_new(GTK_ORIENTATION_VERTICAL,8);
    gtk_style_context_add_class(gtk_widget_get_style_context(group),"group");
    gtk_box_pack_start(GTK_BOX(parent),group,FALSE,FALSE,0);
    return group;
}

static void setting_header(GtkWidget *parent){
    GtkWidget *row=gtk_box_new(GTK_ORIENTATION_HORIZONTAL,10);
    GtkWidget *title=gtk_label_new("Lilt"),*version=gtk_label_new("v" LILT_VERSION);
    gtk_widget_set_name(title,"lilt-logo");gtk_widget_set_name(version,"lilt-version");
    gtk_widget_set_valign(version,GTK_ALIGN_CENTER);
    gtk_box_pack_start(GTK_BOX(row),title,FALSE,FALSE,0);
    gtk_box_pack_start(GTK_BOX(row),version,FALSE,FALSE,0);
    GtkWidget *art=gtk_drawing_area_new();
    gtk_widget_set_size_request(art,64,58);
    g_signal_connect(art,"draw",G_CALLBACK(horizon),NULL);
    gtk_box_pack_start(GTK_BOX(row),art,TRUE,TRUE,0);
    gtk_box_pack_start(GTK_BOX(parent),row,FALSE,FALSE,0);
}
