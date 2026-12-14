/* Private, one-document image only. The parser has no filesystem, font
 * service, display or network. Use one immutable, build-pinned face directly.
 * No user font loading or discovery, including through PangoFc. Pango is
 * used only for character and line boundary attributes. */
#ifndef LILT_OFFLINE_SURFACE
#error private text backend requires the offline document target
#endif
#include <ft2build.h>
#include FT_FREETYPE_H
#include <cairo-ft.h>
#include <hb-ft.h>
#include <fribidi.h>

extern const unsigned char _binary_dejavu_ttf_start[],_binary_dejavu_ttf_end[];
enum { TEXT_PARAGRAPH=8192, TEXT_RUNS=1024, TEXT_FRAME=65536, TEXT_LINES=4096 };
static struct {
    FT_Library library;
    FT_Face face,raster;
    hb_font_t *font;
    cairo_font_face_t *cairo;
    unsigned size,characters,lines;
    gboolean failed;
} font_page;
#ifdef LILT_ADMISSION_ONLY
static int text_fault;
int embedded_text_fault(void){return text_fault;}
#define TEXT_FAULT(code) do{if(!text_fault)text_fault=(code);}while(0)
#else
#define TEXT_FAULT(code) ((void)0)
#endif
static int font_size_prepare(unsigned size){
    if(font_page.failed)return 0;
    if(!font_page.library){
        const unsigned char *bytes=_binary_dejavu_ttf_start;
        long amount=(long)((uintptr_t)_binary_dejavu_ttf_end-(uintptr_t)bytes);
        /* FreeType's current size is mutable; keep the shaper and raster
         * faces independent even when Cairo holds a scaled-font cache. */
        if(FT_Init_FreeType(&font_page.library)||
           FT_New_Memory_Face(font_page.library,bytes,amount,0,&font_page.face))goto fail;
#ifndef LILT_LAYOUT_PROOF
        if(FT_New_Memory_Face(font_page.library,bytes,amount,0,&font_page.raster))goto fail;
        font_page.cairo=cairo_ft_font_face_create_for_ft_face(font_page.raster,FT_LOAD_NO_HINTING);
        if(cairo_font_face_status(font_page.cairo)!=CAIRO_STATUS_SUCCESS)goto fail;
#endif
        font_page.font=hb_ft_font_create_referenced(font_page.face);
        if(!font_page.font||font_page.font==hb_font_get_empty())goto fail;
    }
    if(size!=font_page.size){
        if(FT_Set_Pixel_Sizes(font_page.face,0,size))goto fail;
        hb_ft_font_changed(font_page.font);
        hb_ft_font_set_load_flags(font_page.font,FT_LOAD_NO_HINTING);
        font_page.size=size;
    }
    return 1;
fail:
    font_page.failed=TRUE;return 0;
}
static unsigned grid_unit(const Style *s){return (unsigned)CLAMP(round(s->font),1,96);}

typedef struct {
    int from,to,visual;
    hb_script_t script;
    FriBidiLevel level;
} Sequence;
typedef struct {
    int count;
    cairo_glyph_t glyphs[];
} GlyphLine;
typedef struct {double width;gboolean start;} Advance;
static int visual_order(const void *a,const void *b){
    const Sequence *l=a,*r=b;return l->visual-r->visual;
}
/* First pass measures logical clusters. Paint pass re-shapes each chosen
 * line in visual run order, preserving contextual forms at line endings. */
static int shape(const gunichar *u,int length,unsigned size,FriBidiParType *base,
                 Advance *measure,GlyphLine **output,double *width){
#ifdef LILT_LAYOUT_PROOF
    if(output)return 0;
#endif
    if(length<1||length>TEXT_PARAGRAPH||!font_size_prepare(size))return 0;
    g_autofree FriBidiLevel *levels=g_new(FriBidiLevel,length);
    g_autofree FriBidiStrIndex *at=g_new(FriBidiStrIndex,length);
    if(!fribidi_log2vis(u,length,base,NULL,at,NULL,levels))return 0;
    g_autofree Sequence *runs=g_new(Sequence,MIN(TEXT_RUNS,length));
    int nr=0;
    hb_unicode_funcs_t *unicode=hb_unicode_funcs_get_default();
    for(int i=0;i<length;i++){
        hb_script_t script=hb_unicode_script(unicode,u[i]);
        if(script==HB_SCRIPT_COMMON||script==HB_SCRIPT_INHERITED)script=HB_SCRIPT_INVALID;
        if(!nr||levels[i]!=runs[nr-1].level||
           (script&&runs[nr-1].script&&runs[nr-1].script!=script)){
            if(nr==TEXT_RUNS){TEXT_FAULT(2);return 0;}
            runs[nr++]=(Sequence){i,i+1,at[i],script,levels[i]};
        }else{
            runs[nr-1].to=i+1;
            if(!runs[nr-1].script)runs[nr-1].script=script;
        }
    }
    qsort(runs,(size_t)nr,sizeof *runs,visual_order);
    int capacity=3*length+12;
    g_autofree GlyphLine *line=output?g_malloc0(sizeof *line+capacity*sizeof(cairo_glyph_t)):NULL;
    hb_buffer_t *buf=hb_buffer_create();if(!buf)return 0;
    int valid=0;
    double x=0;
    for(int i=0;i<nr;i++){
        Sequence r=runs[i];
        hb_buffer_reset(buf);
        hb_buffer_set_direction(buf,(r.level&1)?HB_DIRECTION_RTL:HB_DIRECTION_LTR);
        hb_buffer_set_script(buf,r.script?r.script:HB_SCRIPT_COMMON);
        hb_buffer_set_language(buf,hb_language_from_string("und",-1));
        hb_buffer_add_utf32(buf,u,length,(unsigned)r.from,r.to-r.from);
        hb_shape(font_page.font,buf,NULL,0);
        if(!hb_buffer_allocation_successful(buf))goto done;
        unsigned count=0;
        hb_glyph_info_t *ids=hb_buffer_get_glyph_infos(buf,&count);
        hb_glyph_position_t *pos=hb_buffer_get_glyph_positions(buf,&count);
        if(count>(unsigned)capacity)goto done;
        capacity-=(int)count;
        for(unsigned k=0;k<count;k++){
            unsigned cluster=ids[k].cluster;
            /* An uncovered character is an explicit unsupported surface,
             * not a question mark presented as a successfully drawn glyph. */
            if(!ids[k].codepoint){TEXT_FAULT(1);goto done;}
            if(cluster>=(unsigned)length)goto done;
            double step=pos[k].x_advance/64.;
            if(measure){measure[cluster].width+=step;measure[cluster].start=TRUE;}
            if(line){
                line->glyphs[line->count++]=(cairo_glyph_t){ids[k].codepoint,
                    x+pos[k].x_offset/64.,size*.94-pos[k].y_offset/64.};
            }
            x+=step;
        }
    }
    if(output)*output=g_steal_pointer(&line);
    *width=x;valid=1;
done:
    hb_buffer_destroy(buf);
    return valid;
}
int embedded_width(const Style *style,const char *text,double *result){
    if(strlen(text)>TEXT_PARAGRAPH*4){TEXT_FAULT(2);return 0;}
    if(!g_utf8_validate(text,-1,NULL))return 0;
    glong length=0;
    g_autofree gunichar *u=g_utf8_to_ucs4_fast(text,-1,&length);
    if(length>TEXT_PARAGRAPH){TEXT_FAULT(2);return 0;}
    *result=0;
    int begin=0;
    for(int i=0;i<=length;i++){
        if(i==length||u[i]=='\n'){
            double width=0;
            FriBidiParType base=FRIBIDI_PAR_ON;
            if(i>begin&&!shape(u+begin,i-begin,grid_unit(style),&base,NULL,NULL,&width))return 0;
            *result=MAX(*result,width);
            begin=i+1;
        }else if(u[i]=='\r'||u[i]=='\t')u[i]=' ';
    }
    return 1;
}
#ifndef LILT_LAYOUT_PROOF
static void draw_line(cairo_t *cr,const GlyphLine *line,double x,double y,unsigned size){
    cairo_save(cr);
    cairo_set_font_face(cr,font_page.cairo);cairo_set_font_size(cr,size);
    cairo_translate(cr,x,y);
    cairo_show_glyphs(cr,line->glyphs,line->count);
    cairo_restore(cr);
}
static void grid_draw(cairo_t *cr,const char *label,double x,double y,unsigned size){
    if(!*label)return;
    if(!g_utf8_validate(label,-1,NULL)||strlen(label)>TEXT_PARAGRAPH){font_page.failed=TRUE;return;}
    glong n;g_autofree gunichar *u=g_utf8_to_ucs4_fast(label,-1,&n);
    g_autofree GlyphLine *line=NULL;
    FriBidiParType base=FRIBIDI_PAR_ON;double width;
    if(!shape(u,(int)n,size,&base,NULL,&line,&width)){font_page.failed=TRUE;return;}
    draw_line(cr,line,x,y,size);
}
#endif
static int wrapped(Flow *f,const gunichar *u,int count,int byte_start,unsigned size,double height,
                   guint *span_start){
    if(count==0){
        if(++font_page.lines>TEXT_LINES){TEXT_FAULT(2);return 0;}
        if(!f->parent->style.zero_line)f->y+=height;
        f->parent->line_used=TRUE;
        return 1;
    }
    g_autofree Advance *adv=g_new0(Advance,count);
    g_autofree PangoLogAttr *breaks=g_new0(PangoLogAttr,count+1);
    g_autofree int *bytes=g_new(int,count+1);
    const char *src=f->text->str+byte_start;
    bytes[0]=byte_start;
    for(int i=0;i<count;i++){
        src=g_utf8_next_char(src);
        bytes[i+1]=(int)(src-f->text->str);
    }
    pango_get_log_attrs(f->text->str+byte_start,bytes[count]-byte_start,-1,
                        pango_language_from_string("und"),breaks,count+1);
    double total=0;
    FriBidiParType base=FRIBIDI_PAR_ON;
    if(!shape(u,count,size,&base,adv,NULL,&total))return 0;
    const Style *s=&f->parent->style;
    int start=0;
    while(start<count){
        if(++font_page.lines>TEXT_LINES){TEXT_FAULT(2);return 0;}
        double indent=f->parent->line_used?0:s->indent;
        double limit=MAX(1,f->w-indent);
        int end=count,last=-1;
        double width=0;
        for(int i=start;i<count&&!s->nowrap;i++){
            if(i>start&&adv[i].start&&breaks[i].is_cursor_position){
                if(breaks[i].is_line_break)last=i;
                if((s->pre||u[i]!=' ')&&width+adv[i].width>limit){
                    end=last>start?last:i;
                    break;
                }
            }
            width+=adv[i].width;
        }
        int visible=end;
        if(!s->pre)while(visible>start&&u[visible-1]==' ')visible--;
        if(visible>start){
            GlyphLine *line=NULL;
            FriBidiParType direction=base;
#ifdef LILT_LAYOUT_PROOF
            if(!shape(u+start,visible-start,size,&direction,NULL,NULL,&width))return 0;
#else
            if(!shape(u+start,visible-start,size,&direction,NULL,&line,&width))return 0;
#endif
            double x=f->x+indent;
            if(s->center)x+=MAX(0,limit-width)/2;
            double top=f->y+(s->zero_line?-height*.5:0);
            Item *op=emit(f->frame,PAINT_TEXT,f->parent,x,top,width,height);
            op->grid=(char*)line;
            /* This viewer is not interactive. Clip a wrapped link to its
             * own line's logical advances; mixed bidi hit testing deferred. */
            int cp=start;
            double before=0;
            if(!s->invisible)for(guint j=*span_start;j<f->spans->len;j++){
                Span span=g_array_index(f->spans,Span,j);
                if(span.start>=bytes[visible])break;
                if(span.end<=bytes[start]){*span_start=j+1;continue;}
                while(cp<visible&&bytes[cp]<span.start)before+=adv[cp++].width;
                double inside=0;
                while(cp<visible&&bytes[cp]<span.end)inside+=adv[cp++].width;
                if(inside>0){
                    Link hit={x+before,top,inside,height,span.href};
                    g_array_append_val(f->frame->doc->links,hit);
                }
                before+=inside;
            }
        }
        if(!s->zero_line)f->y+=height;
        f->parent->line_used=TRUE;
        start=end;
        if(!s->pre)while(start<count&&u[start]==' ')start++;
    }
    return 1;
}
static void grid_layout(Flow *f){
    const Style *s=&f->parent->style;
    unsigned size=grid_unit(s);
    double h=s->line>0?s->line:ceil(size*1.2);
    if(f->text->len>4*TEXT_PARAGRAPH)TEXT_FAULT(2);
    if(font_page.failed||f->text->len>4*TEXT_PARAGRAPH||
       !g_utf8_validate(f->text->str,(gssize)f->text->len,NULL)){
        f->frame->doc->truncated=TRUE;return;
    }
    glong count;
    g_autofree gunichar *u=g_utf8_to_ucs4_fast(f->text->str,-1,&count);
    if(count>TEXT_PARAGRAPH||count>TEXT_FRAME-font_page.characters){
        TEXT_FAULT(2);
        f->frame->doc->truncated=TRUE;return;
    }
    font_page.characters+=(unsigned)count;
    int begin=0,byte_start=0;
    guint span_start=0;
    const char *raw=f->text->str;
    for(int i=0;i<=count;i++){
        if(i==count||u[i]=='\n'){
            if(!wrapped(f,u+begin,i-begin,byte_start,size,h,&span_start)){
                f->frame->doc->truncated=TRUE;return;
            }
            begin=i+1;
            if(i<count)byte_start=(int)(g_utf8_next_char(raw)-f->text->str);
        }
        if(i<count){if(u[i]=='\t'||u[i]=='\r')u[i]=' ';raw=g_utf8_next_char(raw);}
    }
}
