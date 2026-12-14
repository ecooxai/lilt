#include "lilt.h"
#include "controls.h"
#include "text.h"
#include <math.h>
#include <string.h>

enum { T, R, B, L };
typedef enum { PAINT_BOX, PAINT_TEXT, PAINT_IMAGE, PAINT_CLIP, END_CLIP, PAINT_DOT, PAINT_CONTROL, ISOLATE, COMPOSITE } Kind;
typedef struct { Kind kind; Node *n; PangoLayout *layout; double x,y,w,h;
#ifdef LILT_GRID_TEXT
    char *grid;
#endif
} Item;
typedef struct { int start,end;const char *href; } Span;
typedef struct { int start,end;GdkRGBA color; } InkRange;
typedef struct {
    Document *doc;
    cairo_t *cr;
    GArray *ops;
    size_t paint_count;
    guint layers,max_layers,group_count;
} Frame;
typedef struct {
    Frame *frame;
    Node *parent;
    GString *text;
    PangoAttrList *attrs;
    GArray *spans;
    gboolean space;
    double x,y,w,pending;
    double line_x,line_h,float_bottom;
    Node *adjoined;
    GArray *ink;
} Flow;
static Item *emit(Frame *f,Kind kind,Node *n,double x,double y,double w,double h){
#ifdef LILT_GRID_TEXT
    Item it={kind,n,NULL,x,y,w,h,NULL};
#else
    Item it={kind,n,NULL,x,y,w,h};
#endif
    g_array_append_val(f->ops,it);return &g_array_index(f->ops,Item,f->ops->len-1);
}
static void insert(PangoAttrList *attrs,PangoAttribute *v,int start,int end){
    v->start_index=start;v->end_index=end;pango_attr_list_insert(attrs,v);
}
static void style_text(Flow *f,Style *s,int a,int b,const char *href){
    if(b<=a)return;
    PangoFontDescription *fd=layout_font(s);
    if(s->kerning_off)insert(f->attrs,pango_attr_font_features_new("kern=0"),a,b);
    if(s->letter_spacing)insert(f->attrs,pango_attr_letter_spacing_new((int)round(s->letter_spacing*PANGO_SCALE)),a,b);
    insert(f->attrs,pango_attr_font_desc_new(fd),a,b);
    pango_font_description_free(fd);
    GdkRGBA c=s->color;double alpha=s->display==INLINE?s->opacity:1;
    c.alpha*=alpha;
    insert(f->attrs,pango_attr_foreground_new(c.red*65535,c.green*65535,c.blue*65535),a,b);
    if(s->inline_ink&&f->parent->pseudo[3]&&!f->parent->line_used){
        if(!f->ink)f->ink=g_array_new(FALSE,FALSE,sizeof(InkRange));
        InkRange range={a,b,c};g_array_append_val(f->ink,range);
    }
    if(s->invisible||c.alpha<1)
        insert(f->attrs,pango_attr_foreground_alpha_new(s->invisible?1:MAX(1,c.alpha*65535)),a,b);
    if(s->bg.alpha>0 && s->display==INLINE){
        GdkRGBA bg=s->bg;bg.alpha*=alpha;
        insert(f->attrs,pango_attr_background_new(bg.red*65535,bg.green*65535,bg.blue*65535),a,b);
        if(bg.alpha<1)insert(f->attrs,pango_attr_background_alpha_new(MAX(1,bg.alpha*65535)),a,b);
    }
    if(s->underline)insert(f->attrs,pango_attr_underline_new(PANGO_UNDERLINE_SINGLE),a,b);
#if PANGO_VERSION_CHECK(1,50,0)
    if(s->line>0)insert(f->attrs,pango_attr_line_height_new_absolute(s->line*PANGO_SCALE),a,b);
#endif
    if(href&&*href&&!s->invisible){Span span={a,b,href};g_array_append_val(f->spans,span);}
}
static gboolean around_initial(gunichar c){
    switch(g_unichar_type(c)){
    case G_UNICODE_OPEN_PUNCTUATION:case G_UNICODE_CLOSE_PUNCTUATION:
    case G_UNICODE_INITIAL_PUNCTUATION:case G_UNICODE_FINAL_PUNCTUATION:
    case G_UNICODE_OTHER_PUNCTUATION:return TRUE;
    default:return FALSE;
    }
}
static void inline_text(Flow *f,Style *s,const char *text,const char *href){
    if(!text||!s->font)return;
    int start=f->text->len;
    char *modified=transformed(text,s,!start||f->space);
    if(modified)text=modified;
    if(s->pre){g_string_append(f->text,text);f->space=FALSE;}
    else while(*text){
        if(g_ascii_isspace(*text)){
            f->space=f->text->len>0 && f->text->str[f->text->len-1]!='\n';text++;
        }else{
            if(f->space){g_string_append_c(f->text,' ');f->space=FALSE;}
            const char *p=text;while(*text&&!g_ascii_isspace(*text))text++;
            g_string_append_len(f->text,p,text-p);
        }
    }
    g_free(modified);
    if(f->parent->pseudo[2]&&!f->parent->first_used&&(int)f->text->len>start){
        const char *p=f->text->str+start;
        while(*p&&g_unichar_isspace(g_utf8_get_char(p)))p=g_utf8_next_char(p);
        if(*p){
            int index=(int)(p-f->text->str);
            style_text(f,s,start,index,href);
            while(*p&&around_initial(g_utf8_get_char(p)))p=g_utf8_next_char(p);
            if(*p&&!g_unichar_isspace(g_utf8_get_char(p)))p=g_utf8_next_char(p);
            while(*p&&(g_unichar_combining_class(g_utf8_get_char(p))||around_initial(g_utf8_get_char(p))))p=g_utf8_next_char(p);
            start=(int)(p-f->text->str);
            style_text(f,&f->parent->pseudo[2]->style,index,start,href);
            f->parent->first_used=TRUE;
        }
    }
    style_text(f,s,start,f->text->len,href);
}
static void record_links(Flow *f,PangoLayout *layout,double x,double y){
    if(!f->spans->len)return;
    PangoLayoutIter *iter=pango_layout_get_iter(layout);
    guint first=0;
    do {
        PangoLayoutLine *line=pango_layout_iter_get_line_readonly(iter);
        PangoRectangle logical;pango_layout_iter_get_line_extents(iter,NULL,&logical);
        int a=line->start_index,b=a+line->length;
        while(first<f->spans->len&&g_array_index(f->spans,Span,first).end<=a)first++;
        for(guint i=first;i<f->spans->len;i++){
            Span sp=g_array_index(f->spans,Span,i);if(sp.start>=b)break;
            int from=MAX(a,sp.start),to=MIN(b,sp.end),left,right;
            if(to<=from)continue;
            pango_layout_line_index_to_x(line,from,FALSE,&left);
            pango_layout_line_index_to_x(line,to,FALSE,&right);
            Link hit={x+(logical.x+MIN(left,right))/(double)PANGO_SCALE,y+logical.y/(double)PANGO_SCALE,
                fabs((double)right-left)/PANGO_SCALE,logical.height/(double)PANGO_SCALE,sp.href};
            g_array_append_val(f->frame->doc->links,hit);
        }
    }while(pango_layout_iter_next_line(iter));
    pango_layout_iter_free(iter);
}
#ifdef LILT_GRID_TEXT
#ifdef LILT_EMBEDDED_TEXT
#include "embedded_text.h"
#else
#include "grid_text.h"
#endif
#endif
static void flush(Flow *f){
    f->space=FALSE;
    if(f->line_x>0||f->line_h>0){f->y+=f->line_h;f->line_x=f->line_h=0;}
    if(!f->text->len)return;
    f->y+=f->pending;f->pending=0;
#ifdef LILT_GRID_TEXT
    grid_layout(f);g_clear_pointer(&f->ink,g_array_unref);
    g_string_truncate(f->text,0);g_array_set_size(f->spans,0);
    pango_attr_list_unref(f->attrs);f->attrs=pango_attr_list_new();
    return;
#endif
    PangoLayout *layout=pango_cairo_create_layout(f->frame->cr);
    pango_layout_set_attributes(layout,f->attrs);
    pango_layout_set_text(layout,f->text->str,(int)f->text->len);
    double indent=f->parent->line_used?0:f->parent->style.indent;
    double shift=MIN(0.,indent);
    if(!f->parent->style.nowrap){
        pango_layout_set_width(layout,MAX(1,f->w-shift)*PANGO_SCALE);
        pango_layout_set_indent(layout,(int)round(indent*PANGO_SCALE));
        pango_layout_set_wrap(layout,PANGO_WRAP_WORD_CHAR);
    }
    if(f->parent->style.center)pango_layout_set_alignment(layout,PANGO_ALIGN_CENTER);
    Node *line=f->parent->pseudo[3];
    if(!f->parent->line_used&&line&&line->own_color){
        PangoLayoutLine *first=pango_layout_get_line_readonly(layout,0);
        if(first&&first->length>0){
            GdkRGBA c=line->style.color;
            PangoAttribute *attr=pango_attr_foreground_new(c.red*65535,c.green*65535,c.blue*65535);
            attr->start_index=0;attr->end_index=first->length;
            PangoAttrList *copy=pango_attr_list_copy(f->attrs);
            pango_attr_list_change(copy,attr);
            for(guint i=0;f->ink&&i<f->ink->len;i++){
                InkRange r=g_array_index(f->ink,InkRange,i);if(r.start>=first->length)break;
                GdkRGBA v=r.color;
                attr=pango_attr_foreground_new(v.red*65535,v.green*65535,v.blue*65535);
                attr->start_index=r.start;attr->end_index=MIN(r.end,first->length);
                pango_attr_list_change(copy,attr);
            }
            pango_layout_set_attributes(layout,copy);pango_attr_list_unref(copy);
        }
    }
    g_clear_pointer(&f->ink,g_array_unref);
    f->parent->line_used=TRUE;
    if(f->parent->style.nowrap)shift=indent;
    int width,height;pango_layout_get_pixel_size(layout,&width,&height);
    double ty=f->parent->style.zero_line?f->y-height*.5:f->y;
    Item *op=emit(f->frame,PAINT_TEXT,f->parent,f->x+shift,ty,width,height);
    op->layout=layout;
    record_links(f,layout,f->x+shift,ty);
    if(!f->parent->style.invisible)find_matches(f->frame->doc,layout,ty);
    if(!f->parent->style.zero_line)f->y+=height;
    g_string_truncate(f->text,0);
    g_array_set_size(f->spans,0);
    pango_attr_list_unref(f->attrs);f->attrs=pango_attr_list_new();
}
static double collapse(double a,double b){return MAX(MAX(a,b),0)+MIN(MIN(a,b),0);}
static void visit(Flow *f,Node *n,const char *href);
static Node *adjoining_child(Node *n){
    Style *s=&n->style;
    if(!n->parent||!n->parent->parent||tag(n,"body")||s->border[T]||s->padding[T]||s->flow_root||
       s->floated||s->inline_box||(s->clip&&!s->clip_only)||s->position>=ABSOLUTE_BOX||n->pseudo[0])return NULL;
    for(Node *k=n->first;k;k=k->next){
        Style *child=&k->style;
        if(child->display==HIDDEN||child->position>=ABSOLUTE_BOX||child->floated)continue;
        if(k->text&&!k->text[strspn(k->text," \t\n\r\f")])continue;
        return child->display==BLOCK&&!child->clear&&!child->inline_box?k:NULL;
    }
    return NULL;
}
static double adjoining_top(Node *n,double pending){
    double hi=MAX(pending,0),lo=MIN(pending,0);
    for(Node *p=n;p;p=adjoining_child(p)){
        hi=MAX(hi,p->style.margin[T]);lo=MIN(lo,p->style.margin[T]);
    }
    return hi+lo;
}
#include "flex.h"
static void block(Flow *outer,Node *n,const char *href){
    Frame *fr=outer->frame;Style *s=&n->style;
    flush(outer);
    double ex=s->border[L]+s->border[R]+s->padding[L]+s->padding[R];
    double ey=s->border[T]+s->border[B]+s->padding[T]+s->padding[B];
    double w=n->w,total=w+ex;
    double x=outer->x+s->margin[L];
    if(s->auto_left)x+=MAX(0,outer->w-total-s->margin[R])/(s->auto_right?2:1);
    gboolean joined=outer->adjoined==n;
    double y=outer->y+(joined?0:adjoining_top(n,outer->pending));
    double flow_y=y;
    if(s->position>=ABSOLUTE_BOX){
        Node *container=n->parent;
        while(container && !(container->style.transform_box||container->style.perspective_box) &&
              (s->position==FIXED_BOX||container->style.position==STATIC_BOX))
            container=container->parent;
        if(s->left_set)x=(container?container->x+container->style.border[L]:0)+s->left+s->margin[L];
        else if(outer->parent->style.center)x=outer->x+outer->w/2+s->margin[L];
        if(s->top_set)y=(container?container->y+container->style.border[T]:0)+s->top+s->margin[T];
    }else if(s->position==RELATIVE_BOX){x+=s->left;y+=s->top;}
    x+=s->translate_x;y+=s->translate_y;
    n->laid_out=TRUE;n->x=x;n->y=y;
    gboolean isolate=s->opacity<1&&fr->layers<fr->max_layers&&fr->group_count<128;
    if(isolate){emit(fr,ISOLATE,n,0,0,0,0);fr->layers++;fr->group_count++;}
    else if(s->opacity<1)fr->doc->truncated=TRUE;
    guint slot=fr->ops->len;
    emit(fr,PAINT_BOX,n,x,y,total,0);
    if(s->clip)emit(fr,PAINT_CLIP,n,x,y,total,0);
    if(s->display==LIST&&!s->suppress_marker)emit(fr,PAINT_DOT,n,x-11,y+s->font*.6,2,2);
    double top=y+s->border[T]+s->padding[T];
    Flow child={fr,n,g_string_new(NULL),pango_attr_list_new(),g_array_new(FALSE,FALSE,sizeof(Span)),FALSE,
                x+s->border[L]+s->padding[L],top,w,0,0,0,0,adjoining_child(n),NULL};
    if(tag(n,"body")&&!s->border[T]&&!s->padding[T]) {
        child.pending=MAX(0,s->margin[T]);child.y-=child.pending;
    }
    if(n->pseudo[0])visit(&child,n->pseudo[0],href);
    if(s->flex)flex_layout(&child,href);
    else if(s->table_part==TABLE_ROW||s->anonymous_row){
        double bottom=top,gap=s->spacing_x;
        guint begin=fr->ops->len;
        for(Node *k=s->anonymous_row?box_child(n,NULL):n->first;k;k=s->anonymous_row?box_child(n,k):k->next){
            if(k->style.display==HIDDEN||k->text)continue;
            if(k->style.contents){visit(&child,k,href);continue;}
            if(k->style.table_part!=TABLE_CELL)continue;
            child.y=top;child.pending=0;child.w=k->intrinsic;
            visit(&child,k,href);bottom=MAX(bottom,child.y);child.x+=k->intrinsic+gap;
        }
        child.y=MAX(bottom,top+MAX(0,s->height));
        for(guint i=begin;i<fr->ops->len;i++){
            Item *item=&g_array_index(fr->ops,Item,i);
            if((item->kind==PAINT_BOX||item->kind==PAINT_CLIP)&&item->n->parent==n&&item->n->style.table_part==TABLE_CELL){
                item->n->h=item->h=MAX(item->h,child.y-top);
            }
        }
    }else if(s->vertical&&n->first){
        double cross=s->height>=0?s->height:(n->parent?n->parent->style.height:-1);
        double used=0,band=0,extent=0,bottom=top;
        for(Node *k=n->first;k;k=k->next){
            if(k->style.display==HIDDEN)continue;
            if(k->text&&!k->text[strspn(k->text," \n\t\r\f")])continue;
            if(!k->style.inline_box){visit(&child,k,href);bottom=MAX(bottom,child.y);continue;}
            flush(&child);
            double h=MAX(0,k->style.height)+k->style.margin[T]+k->style.margin[B];
            if(cross>0&&used>0&&used+h>cross){extent+=band;used=band=0;}
            Flow line=child;
            line.x+=s->vertical_ltr?extent:MAX(0,w-extent-k->intrinsic);
            line.y=top+used;line.w=k->intrinsic;
            block(&line,k,href);band=MAX(band,k->intrinsic);
            used+=k->h+k->style.margin[T]+k->style.margin[B];
            bottom=MAX(bottom,top+used);
        }
        child.y=bottom;
    }else{
        gboolean had_row=FALSE;
        for(Node *k=n->first;k;k=k->next){
            if((s->table_part==TABLE_BOX||s->table_part==TABLE_GROUP)&&
               (k->style.table_part==TABLE_ROW||k->style.table_part==TABLE_GROUP)&&k->style.display!=HIDDEN){
                if(had_row)child.y+=s->spacing_y;
                had_row=TRUE;
            }
            visit(&child,k,href);
        }
    }
    if(n->pseudo[1])visit(&child,n->pseudo[1],href);
    flush(&child);
    gboolean merge_bottom=s->height<0&&!s->border[B]&&!s->padding[B]&&
        !s->flow_root&&!s->clip&&!s->inline_box&&s->position<ABSOLUTE_BOX&&!s->floated&&n->parent;
    double natural=MAX(0,child.y+(merge_bottom?0:child.pending)-top);
    if(natural<s->minheight||natural>s->maxheight)merge_bottom=FALSE;
    double bottom=merge_bottom?collapse(s->margin[B],child.pending):s->margin[B];
    g_string_free(child.text,TRUE);pango_attr_list_unref(child.attrs);g_array_unref(child.spans);
    double content=s->height<0?natural:MAX(0,s->height-(s->border_box?ey:0));
    content=MAX(s->minheight,MIN(content,s->maxheight));
    n->h=MAX(0,content)+ey;
    g_array_index(fr->ops,Item,slot).h=n->h;
    if(s->clip){
        g_array_index(fr->ops,Item,slot+1).h=n->h;
        emit(fr,END_CLIP,n,0,0,0,0);
    }
    if(isolate){emit(fr,COMPOSITE,n,0,0,0,0);fr->layers--;}
    if(s->position<ABSOLUTE_BOX){
        /* Adjoining margins of an empty flow block collapse through the box.
         * Do not count both margins as independent content in the parent. */
        if(n->h==0 && !s->inline_box && !s->floated && !s->clip && !s->minheight &&
           (s->height<0||s->height==0) && child.y==top){
            double hi=MAX(MAX(outer->pending,joined?0:s->margin[T]),MAX(s->margin[B],child.pending));
            double lo=MIN(MIN(outer->pending,joined?0:s->margin[T]),MIN(s->margin[B],child.pending));
            outer->pending=MAX(hi,0)+MIN(lo,0);
        }else{outer->y=flow_y+n->h;outer->pending=bottom;}
    }
}
static void field_box(Flow *f,Node *n,Field kind){
    if(kind==FIELD_HIDDEN)return;
    Style *s=&n->style;
    gboolean tick=kind==FIELD_CHECK||kind==FIELD_RADIO;
    gboolean action=kind==FIELD_SUBMIT||kind==FIELD_RESET||kind==FIELD_BUTTON||kind==FIELD_UNSUPPORTED;
    gboolean movie=kind==FIELD_VIDEO;
    if(f->text->len||s->display==BLOCK||movie)flush(f);
    double size=CLAMP(s->font,12,32);
    double w=tick?19:movie?MIN(520.,f->w):size*15,h=tick?19:kind==FIELD_AREA?88:size+17;
    if(action){
        char *label=field_label(n);w=MAX(64.,MIN(480.,size*.65*g_utf8_strlen(label,-1)+26));g_free(label);
    }
    if(s->width>=0)w=s->width;
    if(movie)h=w*9.0/16;
    if(s->height>=0)h=s->height;
    w=CLAMP(w,s->minwidth,s->maxwidth);h=CLAMP(h,s->minheight,s->maxheight);
    if(w<=0||h<=0)return;
    if(s->width<0)w=MIN(w,MAX(1,f->w-s->margin[L]-s->margin[R]));
    double space=f->line_x>0?6:0;
    if(f->line_x>0&&f->line_x+space+w+s->margin[L]+s->margin[R]>f->w){flush(f);space=0;}
    f->y+=f->pending;f->pending=0;f->space=FALSE;
    n->x=f->x+f->line_x+space+s->margin[L];n->y=f->y+s->margin[T];
    if((movie||s->display==BLOCK)&&f->parent->style.center)n->x+=MAX(0.,f->w-w)/2;
    n->laid_out=TRUE;n->w=w;n->h=h;
    if(!s->invisible){
        emit(f->frame,PAINT_CONTROL,n,n->x,n->y,w,h);
        g_ptr_array_add(f->frame->doc->controls,n);
    }
    f->line_x+=space+w+s->margin[L]+s->margin[R];
    f->line_h=MAX(f->line_h,MAX(0.,h+s->margin[T]+s->margin[B]));
    if(movie||s->display==BLOCK)flush(f);
}
static void inline_space(Flow *f,double width){
    if(width<=0)return;
    int start=f->text->len;
    g_string_append_unichar(f->text,0xfffc);
    PangoRectangle ink={0,0,0,0},logical={0,0,(int)round(width*PANGO_SCALE),0};
    insert(f->attrs,pango_attr_shape_new(&ink,&logical),start,f->text->len);
}
static void visit(Flow *f,Node *n,const char *href){
    if(f->y>LILT_MAX_HEIGHT||f->frame->paint_count++>LILT_MAX_NODES*2){f->frame->doc->truncated=TRUE;return;}
    Style *s=&n->style;
    if(s->display==HIDDEN)return;
    if(n->text){
        if(f->line_x>0){
            if(!n->text[strspn(n->text," \t\r\n\f")]){f->space=TRUE;return;}
            flush(f);
        }
        inline_text(f,&n->parent->style,n->text,href);return;
    }
    if(s->table_part==TABLE_COLUMN||s->table_part==TABLE_COLUMNS)return;
    Field kind=field_kind(n);
    if(kind!=FIELD_NONE&&!s->contents){field_box(f,n,kind);return;}
    if(tag(n,"a")&&*attr(n,"href"))href=attr(n,"href");
    if(s->display==BREAK){g_string_append_c(f->text,'\n');f->space=FALSE;return;}
    /* display changes the outer flow, not whether an img is replaced. */
    if(tag(n,"img")||(tag(n,"canvas")&&n->pix)){
        if(!n->pix){inline_text(f,s,attr(n,"alt"),href);return;}
        gboolean block_image=s->display==BLOCK&&!s->inline_box;
        if(f->text->len||block_image)flush(f);
        double ow=gdk_pixbuf_get_width(n->pix),oh=gdk_pixbuf_get_height(n->pix);
        double w=s->width>=0?s->width:(s->height>=0?s->height*ow/oh:ow);
        w=CLAMP(w,s->minwidth,s->maxwidth);
        double h=s->height>=0?s->height:w*oh/ow;
        h=CLAMP(h,s->minheight,s->maxheight);
        if(s->width<0)w=CLAMP(h*ow/oh,s->minwidth,s->maxwidth);
        if(w<=0||h<=0)return;
        double space=f->space&&f->line_x>0?s->font*.25:0;
        double extent=w+s->margin[L]+s->margin[R];
        if(f->line_x>0&&f->line_x+space+extent>f->w){flush(f);space=0;}
        f->y+=f->pending;f->pending=0;f->space=FALSE;
        n->x=f->x+f->line_x+space+s->margin[L];n->y=f->y+s->margin[T];
        if(s->auto_left&&block_image)n->x+=MAX(0,f->w-extent)/(s->auto_right?2:1);
        else if(f->parent->style.center&&!f->line_x)n->x+=MAX(0,f->w-extent)/2;
        n->laid_out=TRUE;n->w=w;n->h=h;
        if(!s->invisible){
            emit(f->frame,PAINT_IMAGE,n,n->x,n->y,w,h);
            if(href){Link hit={n->x,n->y,w,h,href};g_array_append_val(f->frame->doc->links,hit);}
        }
        f->line_x+=space+extent;
        f->line_h=MAX(f->line_h,MAX(0.,h+s->margin[T]+s->margin[B]));
        if(block_image)flush(f);
        return;
    }
    if(s->clear&&f->float_bottom>f->y){
        flush(f);
        f->y=MAX(f->y,f->float_bottom);
        f->pending=-s->margin[T];
        if(!n->first&&!s->padding[T]&&!s->padding[B]&&s->height<=0){
            f->pending=MAX(0,s->margin[B]-s->margin[T]);return;
        }
    }
    if(s->floated){
        if(!n->first&&s->width<0&&s->height<0)return;
        double y=f->y,pending=f->pending;block(f,n,href);
        f->float_bottom=MAX(f->float_bottom,f->y);f->y=y;f->pending=pending;return;
    }
    if(s->inline_box&&s->position<ABSOLUTE_BOX){
        gboolean plain=!s->flex&&s->table_part==TABLE_NONE&&s->width<0&&!s->clip&&!s->bg.alpha&&!s->padding[L]&&!s->padding[R]&&!s->border[L]&&!s->border[R];
        for(Node *k=n->first;k&&plain;k=k->next)if(!k->text&&!k->style.floated&&k->style.display!=INLINE)plain=FALSE;
        if(plain){for(Node *k=n->first;k;k=k->next)visit(f,k,href);return;}
        if(f->text->len)flush(f);
        if(!f->parent->line_used&&!f->line_x){
            f->line_x=f->parent->style.indent;f->parent->line_used=TRUE;
        }
        double gap=f->space?f->parent->style.font*.25:0;
        if(f->line_x>0&&f->line_x+gap+n->intrinsic>f->w){flush(f);gap=0;}
        f->y+=f->pending;f->pending=0;f->space=FALSE;
        Flow row=*f;
        row.x+=f->line_x+gap;row.w=n->intrinsic;row.line_x=row.line_h=0;
        block(&row,n,href);
        f->line_x+=gap+n->intrinsic;
        f->line_h=MAX(f->line_h,n->h+s->margin[T]+s->margin[B]);
        return;
    }
    if(s->display==BLOCK||s->display==RULE||s->display==LIST){block(f,n,href);return;}
    if(s->position==RELATIVE_BOX){flush(f);f->x+=s->left;f->y+=s->top;}
    inline_space(f,s->margin[L]);
    if(n->pseudo[0])visit(f,n->pseudo[0],href);
    for(Node *k=n->first;k;k=k->next)visit(f,k,href);
    if(n->pseudo[1])visit(f,n->pseudo[1],href);
    inline_space(f,s->margin[R]);
    if(s->position==RELATIVE_BOX){flush(f);f->x-=s->left;f->y-=s->top;}
}

#ifdef LILT_LAYOUT_PROOF
/* Pre-dispatch geometry only. No Cairo context, pixel store, rendering
 * function or snapshot endpoint is compiled into this one-shot checker. */
#if !defined(LILT_EMBEDDED_TEXT) || !defined(LILT_ADMISSION_ONLY)
#error document layout proof requires the disconnected measurement backend
#endif
int measure_document(Document *d,int width,int height){
    if(!d||!d->root||d->truncated||d->policy_incomplete||
       d->capture_allowed||d->capture_all||width!=800||height!=600)return 0;
    font_page.characters=font_page.lines=0;
    g_array_set_size(d->links,0);
    g_ptr_array_set_size(d->controls,0);
    compute_styles(d,width,height);
    Frame frame={.doc=d,.ops=g_array_new(FALSE,FALSE,sizeof(Item)),.max_layers=8};
    Flow outer={&frame,d->root,g_string_new(NULL),pango_attr_list_new(),
                g_array_new(FALSE,FALSE,sizeof(Span)),FALSE,0,0,width,0,0,0,0,NULL,NULL};
    if(!d->truncated)block(&outer,d->root,NULL);
    /* The measurement backend must not generate any glyph/raster payload. */
    unsigned ok=!d->truncated&&!font_page.failed;
    for(guint j=0;j<frame.ops->len;j++){
        Item *op=&g_array_index(frame.ops,Item,j);
        if(op->grid||op->layout)ok=0;
        g_free(op->grid);
        g_clear_object(&op->layout);
    }
    g_array_unref(frame.ops);
    g_array_unref(outer.spans);
    g_string_free(outer.text,TRUE);
    pango_attr_list_unref(outer.attrs);
    return ok;
}
#else
static void rounded(cairo_t *c,double x,double y,double w,double h,double r){
    r=MAX(0,MIN(r,MIN(w,h)/2));
    if(!r){cairo_rectangle(c,x,y,w,h);return;}
    cairo_new_sub_path(c);
    cairo_arc(c,x+w-r,y+r,r,-G_PI_2,0);
    cairo_arc(c,x+w-r,y+h-r,r,0,G_PI_2);
    cairo_arc(c,x+r,y+h-r,r,G_PI_2,G_PI);
    cairo_arc(c,x+r,y+r,r,G_PI,3*G_PI_2);
    cairo_close_path(c);
}
static void rect(cairo_t *cr,GdkRGBA c,double x,double y,double w,double h){
    if(w<=0||h<=0||c.alpha<=0)return;
    gdk_cairo_set_source_rgba(cr,&c);cairo_rectangle(cr,x,y,w,h);cairo_fill(cr);
}
static void tile(cairo_t *cr,Style *s,double x,double y,double w,double h){
    if(!s->background_kind||w<=0||h<=0)return;
    double tw=s->tile_w>0?s->tile_w:w,th=s->tile_h>0?s->tile_h:h;
    if(tw<.5||th<.5)return;
    double ox=x+(w-tw)*s->pos_x,oy=y+(h-th)*s->pos_y;
    double dx=sin(s->angle*G_PI/180),dy=-cos(s->angle*G_PI/180);
    double span=fabs(dx)*tw+fabs(dy)*th;
    if(s->background_kind==2)span=s->radius_bg>0?s->radius_bg:hypot(tw,th)/2;
    if(span<=0)return;
    double lo=s->stop1_px?s->stop1/span:s->stop1,hi=s->stop2_px?s->stop2/span:s->stop2;
    lo=CLAMP(lo,0.,1.);hi=CLAMP(hi,lo,1.);
    int nx=(int)ceil(w/tw)+2,ny=(int)ceil(h/th)+2;
    if((gint64)nx*ny>4096)return;
    ox-=ceil((ox-x)/tw)*tw;oy-=ceil((oy-y)/th)*th;
    cairo_save(cr);cairo_rectangle(cr,x,y,w,h);cairo_clip(cr);
    for(int j=0;j<ny;j++)for(int i=0;i<nx;i++){
        double u=ox+i*tw,v=oy+j*th;
        if(u>=x+w||v>=y+h)continue;
        double cx=u+tw/2,cy=v+th/2;
        cairo_pattern_t *pat=s->background_kind==2?cairo_pattern_create_radial(cx,cy,0,cx,cy,span):
            cairo_pattern_create_linear(cx-dx*span/2,cy-dy*span/2,cx+dx*span/2,cy+dy*span/2);
        GdkRGBA a=s->start_color,b=s->end_color;
        cairo_pattern_add_color_stop_rgba(pat,lo,a.red,a.green,a.blue,a.alpha);
        cairo_pattern_add_color_stop_rgba(pat,hi,b.red,b.green,b.blue,b.alpha);
        cairo_pattern_set_extend(pat,CAIRO_EXTEND_PAD);cairo_set_source(cr,pat);cairo_pattern_destroy(pat);
        cairo_rectangle(cr,u,v,tw,th);cairo_fill(cr);
    }
    cairo_restore(cr);
}
static void paint_control(cairo_t *cr,Node *n,double x,double y,double w,double h){
    Field kind=field_kind(n);Style *s=&n->style;
    gboolean tick=kind==FIELD_CHECK||kind==FIELD_RADIO;
    gboolean action=kind==FIELD_SUBMIT||kind==FIELD_RESET||kind==FIELD_BUTTON||kind==FIELD_UNSUPPORTED;
    gboolean muted=field_disabled(n),movie=kind==FIELD_VIDEO;
    gboolean selected=tick&&field_checked(n);
    gboolean accent=!muted&&(selected||kind==FIELD_SUBMIT);
    double r=kind==FIELD_RADIO?MIN(w,h)*.5:s->radius?s->radius:tick?4:movie?10:7;
    cairo_save(cr);rounded(cr,x,y,w,h,r);cairo_clip(cr);
    if(movie&&n->virtual_frame){
        /* Solid-color sources are composited without an image allocation. */
        cairo_set_source_rgb(cr,0,0,n->virtual_frame==1?1:0);
        cairo_paint(cr);cairo_restore(cr);return;
    }
    if(movie)cairo_set_source_rgb(cr,.08,.12,.14);
    else if(muted)cairo_set_source_rgb(cr,.9,.92,.93);
    else if(s->bg.alpha)gdk_cairo_set_source_rgba(cr,&s->bg);
    else if(accent)cairo_set_source_rgb(cr,.07,.33,.29);
    else if(action)cairo_set_source_rgb(cr,.93,.95,.94);
    else cairo_set_source_rgb(cr,1,1,1);
    cairo_paint(cr);
    if(movie){
        double cx=x+w*.5,cy=y+h*.5,rad=MIN(30.,MIN(w,h)*.25);
        if(n->pix){
            double ww=gdk_pixbuf_get_width(n->pix),hh=gdk_pixbuf_get_height(n->pix);
            double scale=MIN(w/ww,h/hh);
            cairo_save(cr);cairo_translate(cr,cx-ww*scale*.5,cy-hh*scale*.5);
            cairo_scale(cr,scale,scale);gdk_cairo_set_source_pixbuf(cr,n->pix,0,0);cairo_paint(cr);cairo_restore(cr);
        }
        cairo_set_source_rgba(cr,.04,.1,.14,.8);cairo_arc(cr,cx,cy,rad,0,2*G_PI);cairo_fill(cr);
        cairo_set_source_rgb(cr,1,1,1);cairo_move_to(cr,cx-rad*.27,cy-rad*.47);
        cairo_line_to(cr,cx+rad*.49,cy);cairo_line_to(cr,cx-rad*.27,cy+rad*.47);cairo_close_path(cr);cairo_fill(cr);
        cairo_restore(cr);return;
    }
    if(!accent){
        rounded(cr,x+.5,y+.5,MAX(w-1,0),MAX(h-1,0),r);
        cairo_set_source_rgb(cr,.57,.63,.63);cairo_set_line_width(cr,1);cairo_stroke(cr);
    }
    if(tick){
        if(selected){
            cairo_set_source_rgb(cr,1,1,1);cairo_set_line_width(cr,2);
            if(kind==FIELD_RADIO){
                cairo_arc(cr,x+w/2,y+h/2,MIN(w,h)*.21,0,2*G_PI);cairo_fill(cr);
            }else{
                cairo_move_to(cr,x+w*.22,y+h*.5);cairo_line_to(cr,x+w*.43,y+h*.72);
                cairo_line_to(cr,x+w*.8,y+h*.27);cairo_stroke(cr);
            }
        }
        cairo_restore(cr);return;
    }
    char *label=field_label(n);
#ifdef LILT_GRID_TEXT
    if(muted||!*field_value(n))cairo_set_source_rgb(cr,.42,.46,.49);
    else gdk_cairo_set_source_rgba(cr,&s->color);
    unsigned unit=grid_unit(s);
#ifdef LILT_EMBEDDED_TEXT
    grid_draw(cr,label,x+18,y+(h-unit*1.2)/2,unit);
#else
    grid_draw(cr,label,x+18,y+(h-unit*7)/2,unit);
#endif
    g_free(label);cairo_restore(cr);return;
#endif
    PangoLayout *layout=pango_cairo_create_layout(cr);
    PangoFontDescription *desc=pango_font_description_new();
    pango_font_description_set_family(desc,"sans-serif");
    pango_font_description_set_absolute_size(desc,CLAMP(s->font-2,12,28)*PANGO_SCALE);
    if(action||s->bold)pango_font_description_set_weight(desc,PANGO_WEIGHT_SEMIBOLD);
    pango_layout_set_font_description(layout,desc);pango_font_description_free(desc);
    pango_layout_set_text(layout,label,-1);
    pango_layout_set_width(layout,MAX(1.,w-(kind==FIELD_SELECT?36.:18.))*PANGO_SCALE);
    pango_layout_set_ellipsize(layout,PANGO_ELLIPSIZE_END);
    pango_layout_set_single_paragraph_mode(layout,kind!=FIELD_AREA);
    if(kind==FIELD_AREA)pango_layout_set_height(layout,MAX(1.,h-10)*PANGO_SCALE);
    if(action)pango_layout_set_alignment(layout,PANGO_ALIGN_CENTER);
    int text_h=0;pango_layout_get_pixel_size(layout,NULL,&text_h);
    if(muted||((kind==FIELD_TEXT||kind==FIELD_AREA)&&!*field_value(n)))cairo_set_source_rgb(cr,.42,.46,.49);
    else if(accent&&!s->bg.alpha)cairo_set_source_rgb(cr,1,1,1);
    /* FieldText belongs to a native light surface. A display:contents node
     * has no such surface; its descendants keep ordinary CSS inheritance. */
    else if(!n->own_color&&!s->bg.alpha)cairo_set_source_rgb(cr,.09,.16,.18);
    else gdk_cairo_set_source_rgba(cr,&s->color);
    cairo_move_to(cr,x+9,kind==FIELD_AREA?y+6:y+(h-text_h)/2);pango_cairo_show_layout(cr,layout);
    g_object_unref(layout);g_free(label);
    if(kind==FIELD_SELECT){
        cairo_move_to(cr,x+w-20,y+h*.43);cairo_line_to(cr,x+w-15,y+h*.57);
        cairo_line_to(cr,x+w-10,y+h*.43);cairo_set_line_width(cr,1.5);cairo_stroke(cr);
    }
    cairo_restore(cr);
}
static void paint(Frame *f,Item *op){
    Node *n=op->n;Style *s=&n->style;cairo_t *cr=f->cr;
    double x=op->x,y=op->y,w=op->w,h=op->h;
    if(op->kind==ISOLATE){cairo_push_group(cr);return;}
    if(op->kind==COMPOSITE){
        cairo_pop_group_to_source(cr);cairo_paint_with_alpha(cr,s->opacity);
        cairo_set_source_rgb(cr,0,0,0);return;
    }
    if(op->kind==END_CLIP){cairo_restore(cr);return;}
    if(op->kind==PAINT_CLIP){
        cairo_save(cr);
        rounded(cr,x+s->border[L],y+s->border[T],MAX(0,w-s->border[L]-s->border[R]),MAX(0,h-s->border[T]-s->border[B]),MAX(0,s->radius-s->border[L]));
        cairo_clip(cr);return;
    }
    if(op->kind==PAINT_TEXT){
#ifdef LILT_GRID_TEXT
        if(op->grid){
            if(!s->invisible){
                gdk_cairo_set_source_rgba(cr,&s->color);
#ifdef LILT_EMBEDDED_TEXT
                draw_line(cr,(const GlyphLine*)op->grid,x,y,grid_unit(s));
#else
                grid_draw(cr,op->grid,x,y,grid_unit(s));
#endif
            }
            g_free(op->grid);return;
        }
#endif
        cairo_move_to(cr,x,y);cairo_set_source_rgb(cr,0,0,0);pango_cairo_show_layout(cr,op->layout);
        g_object_unref(op->layout);return;
    }
    if(s->invisible)return;
    if(op->kind==PAINT_CONTROL){paint_control(cr,n,x,y,w,h);return;}
    if(op->kind==PAINT_DOT){gdk_cairo_set_source_rgba(cr,&s->color);cairo_arc(cr,x,y,w,0,2*G_PI);cairo_fill(cr);return;}
    if(op->kind==PAINT_IMAGE){
        cairo_save(cr);cairo_translate(cr,x,y);
        cairo_scale(cr,w/gdk_pixbuf_get_width(n->pix),h/gdk_pixbuf_get_height(n->pix));
        gdk_cairo_set_source_pixbuf(cr,n->pix,0,0);cairo_paint(cr);cairo_restore(cr);return;
    }
    if(s->outline>0){
        double w2=s->outline*.5;
        cairo_save(cr);gdk_cairo_set_source_rgba(cr,&s->outline_color);
        cairo_set_line_width(cr,s->outline);cairo_rectangle(cr,x-w2,y-w2,w+s->outline,h+s->outline);
        cairo_stroke(cr);cairo_restore(cr);
    }
    if(w<=0||h<=0)return;
    gboolean rootfill=n==f->doc->html || (n==f->doc->body&&(!f->doc->html||!f->doc->html->style.bg.alpha));
    if(s->radius>0){cairo_save(cr);rounded(cr,x,y,w,h,s->radius);cairo_clip(cr);}
    if(!rootfill)rect(cr,s->bg,x,y,w,h);
    if(!rootfill)tile(cr,s,x,y,w,h);
    rect(cr,s->edge[T],x,y,w,s->border[T]);
    rect(cr,s->edge[B],x,y+h-s->border[B],w,s->border[B]);
    rect(cr,s->edge[L],x,y,s->border[L],h);
    rect(cr,s->edge[R],x+w-s->border[R],y,s->border[R],h);
    if(s->radius>0)cairo_restore(cr);
}
void render(Document *d,cairo_t *cr,int width,int height){
#ifdef LILT_EMBEDDED_TEXT
    font_page.characters=font_page.lines=0;
#endif
    if(d->find_y)g_array_set_size(d->find_y,0);
    g_array_set_size(d->links,0);g_ptr_array_set_size(d->controls,0);
    if(d->script_capable)for(guint i=0;i<d->nodes->len;i++){
        Node *node=g_ptr_array_index(d->nodes,i);node->laid_out=FALSE;
    }
    compute_styles(d,width,height);
    cairo_save(cr);
    cairo_set_source_rgb(cr,1,1,1);cairo_paint(cr);
    Node *canvas=d->html&&(d->html->style.bg.alpha||d->html->style.background_kind)?d->html:d->body;
    if(canvas&&canvas->style.bg.alpha>0){
        gdk_cairo_set_source_rgba(cr,&canvas->style.bg);cairo_paint(cr);
    }
    if(canvas)tile(cr,&canvas->style,0,0,width,height);
    /* Keep at most 64 MiB of concurrent full-viewport opacity surfaces. */
    double x0,y0,x1,y1;cairo_clip_extents(cr,&x0,&y0,&x1,&y1);
    double area=MAX(1,ceil(x1-x0)*ceil(y1-y0));
    if(cairo_surface_get_type(cairo_get_target(cr))==CAIRO_SURFACE_TYPE_RECORDING)
        area=MAX(1.,(double)width*height);
    Frame frame={.doc=d,.cr=cr,.ops=g_array_new(FALSE,FALSE,sizeof(Item)),
                 .max_layers=(guint)MIN(8.,16777216./area)};
    Flow outer={&frame,d->root,g_string_new(NULL),pango_attr_list_new(),g_array_new(FALSE,FALSE,sizeof(Span)),FALSE,0,0,width,0,0,0,0,NULL,NULL};
    block(&outer,d->root,NULL);
    d->height=CLAMP(ceil(outer.y+outer.pending),height,LILT_MAX_HEIGHT);
    for(guint i=0;i<frame.ops->len;i++)paint(&frame,&g_array_index(frame.ops,Item,i));
    g_array_unref(frame.ops);g_array_unref(outer.spans);g_string_free(outer.text,TRUE);pango_attr_list_unref(outer.attrs);
#ifdef LILT_EMBEDDED_TEXT
    if(font_page.failed)d->truncated=TRUE;
#endif
    cairo_restore(cr);
}
const char *link_at(Document *d,double x,double y){
    for(guint i=0;i<d->links->len;i++){
        Link a=g_array_index(d->links,Link,i);
        if(x>=a.x&&x<a.x+a.w&&y>=a.y&&y<a.y+a.h)return a.href;
    }
    return NULL;
}
gboolean snapshot(Document *d,const char *path,int width,int height,GError **err){
    cairo_surface_t *surf=cairo_image_surface_create(CAIRO_FORMAT_RGB24,width,height);
    cairo_t *cr=cairo_create(surf);render(d,cr,width,height);
    cairo_status_t state=cairo_status(cr);cairo_destroy(cr);
    if(!state)state=cairo_surface_write_to_png(surf,path);
    cairo_surface_destroy(surf);
    if(state)g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_FAILED,cairo_status_to_string(state));
    return !state;
}
#endif
