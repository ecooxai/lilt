#ifndef LILT_TEXT_H
#define LILT_TEXT_H
/* Keep text shaping for preferred-size calculation and display in sync. */
#ifdef LILT_EMBEDDED_TEXT
int embedded_width(const Style *style,const char *text,double *result);
#endif
static PangoFontDescription *layout_font(const Style *s){
    PangoFontDescription *fd=pango_font_description_new();
    pango_font_description_set_family(fd,s->family);
    pango_font_description_set_absolute_size(fd,s->font*PANGO_SCALE);
    if(s->bold)pango_font_description_set_weight(fd,PANGO_WEIGHT_BOLD);
    if(s->smallcaps)pango_font_description_set_variant(fd,PANGO_VARIANT_SMALL_CAPS);
    if(s->italic)pango_font_description_set_style(fd,PANGO_STYLE_ITALIC);
    return fd;
}
static char *transformed(const char *text,Style *s,gboolean boundary){
    if(s->transform_text==TEXT_UPPER)return g_utf8_strup(text,-1);
    if(s->transform_text==TEXT_LOWER)return g_utf8_strdown(text,-1);
    if(s->transform_text!=TEXT_TITLE)return NULL;
    GString *result=g_string_new(NULL);
    for(const char *p=text;*p;p=g_utf8_next_char(p)){
        gunichar c=g_utf8_get_char(p);
        if(boundary&&g_unichar_isalpha(c))c=g_unichar_totitle(c);
        if(g_unichar_isalnum(c))boundary=FALSE;
        else if(g_unichar_isspace(c)||c=='-')boundary=TRUE;
        g_string_append_unichar(result,c);
    }
    return g_string_free(result,FALSE);
}
#endif
