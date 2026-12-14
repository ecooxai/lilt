#ifndef LILT_FLEX_H
#define LILT_FLEX_H
/* A flex item is rendered once. Respect min/max bounds when distributing
 * free space, then translate recorded operations, not a second DOM tree. */
typedef struct {
    Node *node;
    unsigned order,begin,end,link0,link1,find0,find1;
    double base,size,cross,edge,extra;
    gboolean frozen,auto0,auto1;
} FlexItem;
typedef struct {
    int first,count;
    double cross;
} FlexLine;
static int flex_compare(gconstpointer a,gconstpointer b){
    const FlexItem *x=a,*y=b;
    if(x->node->style.order!=y->node->style.order)return x->node->style.order-y->node->style.order;
    return (int)x->order-(int)y->order;
}
static double flex_edge(const Style *s,gboolean column){
    int first=column?T:L,last=column?B:R;
    return s->margin[first]+s->margin[last]+s->padding[first]+s->padding[last]+s->border[first]+s->border[last];
}
static void flex_space(FlexAlign align,int count,double remaining,double *offset,double *gap){
    *offset=0;
    if(align==FLEX_END)*offset=remaining;
    else if(align==FLEX_CENTER)*offset=remaining/2;
    else if(remaining>0&&count>0){
        if(align==FLEX_BETWEEN&&count>1)*gap+=remaining/(count-1);
        else if(align==FLEX_AROUND){*offset=remaining/(count*2);*gap+=remaining/count;}
        else if(align==FLEX_EVEN){*offset=remaining/(count+1);*gap+=*offset;}
    }
}
static double flex_distribute(FlexItem *items,int count,gboolean column,double limit,double gap){
    double free_start=limit-gap*MAX(0,count-1),free_now=free_start;
    for(int i=0;i<count;i++){
        FlexItem *it=&items[i];free_now-=it->base+it->edge;
        it->frozen=FALSE;it->size=it->base;
    }
    gboolean grow=free_now>0;
    /* Freeze clamped items; cap redistributions for pathological sequences
     * of min/max constraints. Each pass remains linear. */
    for(int pass=0;pass<12;pass++){
        double left=free_start,weight=0,sum=0;
        for(int i=0;i<count;i++){
            FlexItem *it=&items[i];Style *s=&it->node->style;
            left-=it->edge+(it->frozen?it->size:it->base);
            if(!it->frozen){weight+=grow?s->grow:s->shrink*it->base;sum+=grow?s->grow:s->shrink;}
        }
        if(sum<1&&fabs(free_now*sum)<fabs(left))left=free_now*sum;
        int frozen=0;
        for(int i=0;i<count;i++){
            FlexItem *it=&items[i];if(it->frozen)continue;
            Style *s=&it->node->style;
            double min=column?s->minheight:s->minwidth,max=column?s->maxheight:s->maxwidth;
            if(!column&&s->table_part==TABLE_BOX)min=MAX(min,it->node->intrinsic-it->edge);
            double factor=grow?s->grow:s->shrink*it->base;
            double value=it->base+(weight>0?left*factor/weight:0);
            it->size=CLAMP(value,MAX(0,min),MAX(min,max));
            if(it->size!=value){it->frozen=TRUE;frozen++;}
        }
        if(!frozen)break;
    }
    for(int i=0;i<count;i++)free_start-=items[i].edge+items[i].size;
    return free_start;
}
static void flex_shift(Flow *flow,FlexItem *it,double dx,double dy,double new_height){
    Frame *fr=flow->frame;Document *d=fr->doc;
    for(guint i=it->begin;i<it->end;i++){
        Item *op=&g_array_index(fr->ops,Item,i);
        op->x+=dx;op->y+=dy;
        if(op->kind==PAINT_BOX||op->kind==PAINT_CONTROL){
            op->n->x+=dx;op->n->y+=dy;
        }
        if(op->n==it->node&&new_height>=0&&(op->kind==PAINT_BOX||op->kind==PAINT_CLIP)){
            op->n->h=op->h=new_height;
        }
    }
    for(guint i=it->link0;i<it->link1;i++){
        Link *link=&g_array_index(d->links,Link,i);link->x+=dx;link->y+=dy;
    }
    for(guint i=it->find0;i<it->find1;i++)g_array_index(d->find_y,double,i)+=dy;
}
static void flex_paint(Flow *flow,FlexItem *it,const char *href,gboolean column){
    Node *n=it->node;Style *s=&n->style;
    Frame *fr=flow->frame;Document *d=fr->doc;
    it->begin=fr->ops->len;it->link0=d->links->len;it->find0=d->find_y?d->find_y->len:0;
    double content=column?it->cross:it->size;
    gboolean left=s->auto_left,right=s->auto_right;
    s->auto_left=s->auto_right=FALSE;
    n->w=MAX(0,content);
    fit_contents(n,n->w);
    Flow item=*flow;
    item.w=n->w+flex_edge(s,FALSE);item.pending=0;item.adjoined=NULL;
    item.text=g_string_new(NULL);item.attrs=pango_attr_list_new();
    item.spans=g_array_new(FALSE,FALSE,sizeof(Span));item.ink=NULL;
    item.space=FALSE;item.line_h=item.line_x=item.float_bottom=0;
    /* An indefinite column main size needs the inner content contribution.
     * A definite flex-basis supersedes the declared height, which remains a
     * cap on the automatic minimum, not another fixed-size layout pass. */
    double declared=s->height;
    gboolean natural=column&&flow->parent->style.height<0&&s->basis>=0&&s->auto_minheight&&!s->clip;
    if(natural)s->height=-1;
    visit(&item,n,href);flush(&item);s->height=declared;
    g_clear_pointer(&item.ink,g_array_unref);
    g_string_free(item.text,TRUE);pango_attr_list_unref(item.attrs);g_array_unref(item.spans);
    s->auto_left=left;s->auto_right=right;
    it->end=fr->ops->len;it->link1=d->links->len;it->find1=d->find_y?d->find_y->len:0;
    double height=MAX(n->h,item.y-flow->y-s->margin[T]);
    if(column){
        if(s->basis<0&&s->height<0)it->base=MAX(0,height-flex_edge(s,TRUE)+s->margin[T]+s->margin[B]);
        if(natural){
            double h=MAX(0,height-flex_edge(s,TRUE)+s->margin[T]+s->margin[B]);
            if(declared>=0)h=MIN(h,declared);
            it->base=MAX(it->base,h);
        }
        it->cross+=it->extra;
    }else it->cross=height+s->margin[T]+s->margin[B];
}
static void flex_layout(Flow *flow,const char *href){
    Node *container=flow->parent;Style *s=&container->style;
    gboolean col=s->column;
    double gap=col?s->row_gap:s->col_gap,between=col?s->col_gap:s->row_gap;
    double height=s->height;
    if(height>=0&&s->border_box)height=MAX(0,height-s->padding[T]-s->padding[B]-s->border[T]-s->border[B]);
    double main=col?height:flow->w,cross=col?flow->w:height;
    GArray *items=g_array_new(FALSE,FALSE,sizeof(FlexItem));
    GArray *lines=g_array_new(FALSE,FALSE,sizeof(FlexLine));
    flush(flow);
    for(Node *k=box_child(container,NULL);k;k=box_child(container,k)){
        Style *v=&k->style;
        if(v->display==HIDDEN||field_kind(k)==FIELD_HIDDEN)continue;
        if(k->text&&!k->text[strspn(k->text," \n\t\r\f")])continue;
        if(v->position>=ABSOLUTE_BOX){visit(flow,k,href);continue;}
        FlexItem item={.node=k,.order=items->len,.edge=flex_edge(v,col),.extra=flex_edge(v,!col)};
        if(!col){item.auto0=s->reverse?v->auto_right:v->auto_left;item.auto1=s->reverse?v->auto_left:v->auto_right;}
        double width=v->width>=0?k->w:MAX(0,k->intrinsic-flex_edge(v,FALSE));
        if(v->width<0){
            if(k->pix)width=gdk_pixbuf_get_width(k->pix);
            else if(field_kind(k)!=FIELD_NONE){
                Field kind=field_kind(k);
                if(kind==FIELD_RADIO||kind==FIELD_CHECK)width=19;
                else if(kind==FIELD_SUBMIT||kind==FIELD_BUTTON||kind==FIELD_RESET){
                    char *label=field_label(k);
                    width=MAX(64.,MIN(480.,v->font*.65*g_utf8_strlen(label,-1)+26));g_free(label);
                }else width=kind==FIELD_VIDEO?520:CLAMP(v->font,12,32)*15;
            }
        }
        item.base=MAX(0,v->basis>=0?v->basis:col?v->height:width);
        if(col){
            FlexAlign align=v->self?v->self:s->align;
            double w=align==FLEX_STRETCH&&v->width<0&&!s->wrap?flow->w-item.extra:width;
            item.cross=CLAMP(w,MAX(0,v->minwidth),MAX(v->minwidth,v->maxwidth));
        }
        g_array_append_val(items,item);
    }
    if(!items->len){g_array_unref(items);g_array_unref(lines);return;}
    g_array_sort(items,flex_compare);
    FlexItem *all=(FlexItem*)items->data;
    FlexLine line={0};double packed=0;
    for(guint i=0;i<items->len;i++){
        FlexItem *it=&all[i];
        if(col)flex_paint(flow,it,href,TRUE);
        double outer=it->edge+it->base;
        if(s->wrap&&main>=0&&line.count&&packed+gap+outer>main){
            g_array_append_val(lines,line);line=(FlexLine){.first=(int)i};packed=0;
        }
        packed+=outer+(line.count?gap:0);line.count++;
    }
    g_array_append_val(lines,line);
    if(main<0)main=packed;
    double cross_total=between*(lines->len-1);
    for(guint row=0;row<lines->len;row++){
        FlexLine *ln=&g_array_index(lines,FlexLine,row);
        FlexItem *items_at=all+ln->first;
        flex_distribute(items_at,ln->count,col,main,gap);
        for(int i=0;i<ln->count;i++){
            if(!col)flex_paint(flow,&items_at[i],href,FALSE);
            ln->cross=MAX(ln->cross,items_at[i].cross);
        }
        cross_total+=ln->cross;
    }
    if(cross<0)cross=cross_total;
    double extra=MAX(0,cross-cross_total),offset=0;
    if(lines->len==1&&!s->wrap){
        g_array_index(lines,FlexLine,0).cross=cross;
    }else if(s->lines==FLEX_STRETCH){
        for(guint r=0;r<lines->len;r++)g_array_index(lines,FlexLine,r).cross+=extra/lines->len;
    }else flex_space(s->lines,(int)lines->len,extra,&offset,&between);
    for(guint row=0;row<lines->len;row++){
        FlexLine *ln=&g_array_index(lines,FlexLine,row);
        FlexItem *group=all+ln->first;
        double spare=main-gap*(ln->count-1);int autos=0;
        for(int i=0;i<ln->count;i++){
            spare-=group[i].edge+group[i].size;autos+=group[i].auto0+group[i].auto1;
        }
        double cursor=0,stride=gap,automatic=autos?MAX(0,spare)/autos:0;
        if(!autos)flex_space(s->justify,ln->count,spare,&cursor,&stride);
        if(s->safe_justify&&spare<0)cursor=s->reverse?spare:0;
        for(int i=0;i<ln->count;i++){
            FlexItem *it=&group[i];Style *v=&it->node->style;
            FlexAlign align=v->self?v->self:s->align;
            double total=it->size+it->edge,room=ln->cross-it->cross;
            if(it->auto0)cursor+=automatic;
            double x=s->reverse?main-cursor-total:cursor;
            double y=s->wrap_reverse?cross-offset-ln->cross:offset;
            double newheight=col?MAX(0,total-v->margin[T]-v->margin[B]):-1;
            if(s->safe_align&&room<0)align=FLEX_START;
            if(align==FLEX_CENTER)y+=room*.5;
            else if(align==FLEX_END)y+=room;
            else if(!col&&align==FLEX_STRETCH&&v->height<0&&field_kind(it->node)==FIELD_NONE){
                double h=CLAMP(ln->cross-it->extra,v->minheight,MAX(v->maxheight,v->minheight));
                newheight=MAX(0,h+it->extra-v->margin[T]-v->margin[B]);
            }
            flex_shift(flow,it,col?y:x,col?x:y,newheight);
            cursor+=total+stride+(it->auto1?automatic:0);
        }
        offset+=ln->cross+between;
    }
    flow->y+=MAX(0,col?main:cross);
    g_array_unref(items);g_array_unref(lines);
}
#endif
