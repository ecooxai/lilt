/* Find in Page works only with the rendered Pango text runs. It never
 * searches scripts, undisplayed DOM text or form values and does no I/O. */
#include "lilt.h"
#include <string.h>

void find_clear(Document *d){
    if(!d)return;
    g_clear_pointer(&d->find_pattern,g_regex_unref);
    g_clear_pointer(&d->find_y,g_array_unref);
    d->find_active=0;
}
void find_start(Document *d,const char *text){
    if(!d)return;
    find_clear(d);
    if(!text||!*text||strlen(text)>1024||!g_utf8_validate(text,-1,NULL))return;
    char *literal=g_regex_escape_string(text,-1);
    d->find_pattern=g_regex_new(literal,G_REGEX_CASELESS,0,NULL);g_free(literal);
    if(d->find_pattern)d->find_y=g_array_sized_new(FALSE,FALSE,sizeof(double),8);
}
static void mark(PangoAttrList *list,PangoAttribute *color,int lo,int hi){
    color->start_index=lo;color->end_index=hi;pango_attr_list_change(list,color);
}
void find_matches(Document *d,PangoLayout *layout,double y){
    if(!d->find_pattern||d->find_y->len>=LILT_MATCH_LIMIT)return;
    const char *run=pango_layout_get_text(layout);
    if(!run||!*run)return;
    GMatchInfo *info=NULL;
    if(!g_regex_match(d->find_pattern,run,0,&info)){if(info)g_match_info_free(info);return;}
    PangoAttrList *attrs=pango_layout_get_attributes(layout);
    PangoAttrList *edited=attrs?pango_attr_list_copy(attrs):pango_attr_list_new();
    do{
        int start,end;
        if(!g_match_info_fetch_pos(info,0,&start,&end)||end<=start)break;
        PangoRectangle r;
        pango_layout_index_to_pos(layout,start,&r);
        double top=y+r.y/(double)PANGO_SCALE;
        gboolean current=d->find_active==d->find_y->len;
        g_array_append_val(d->find_y,top);
        PangoAttribute *bg=current?pango_attr_background_new(0x1a1a,0x5858,0x4848):
                                   pango_attr_background_new(0xffff,0xe6e6,0x8888);
        PangoAttribute *fg=current?pango_attr_foreground_new(65535,65535,65535):
                                   pango_attr_foreground_new(0x1111,0x3434,0x3030);
        mark(edited,bg,start,end);mark(edited,fg,start,end);
        if(d->find_y->len>=LILT_MATCH_LIMIT)break;
    }while(g_match_info_next(info,NULL));
    pango_layout_set_attributes(layout,edited);
    pango_attr_list_unref(edited);g_match_info_free(info);
}
