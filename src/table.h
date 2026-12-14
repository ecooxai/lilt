#ifndef LILT_TABLE_H
#define LILT_TABLE_H
/* Column sizing for independent HTML/CSS table boxes. Compute occupancy
 * bottom-up, then allocate the same grid to each row, even across row groups.
 * Row spans and full CSS collapsed-border conflict resolution are future work. */
enum { MAX_GRID_COLUMNS=256 };
typedef struct {
    Node *table;
    unsigned count,declared;
    double gap,width[MAX_GRID_COLUMNS];
    gboolean fixed[MAX_GRID_COLUMNS];
} Grid;
static double horizontal(const Style *s){
    return s->padding[L]+s->padding[R]+s->border[L]+s->border[R];
}
static int span_value(const Node *n,const char *key){
    const char *s=attr(n,key);if(!*s)return 1;
    char *end=NULL;gint64 value=g_ascii_strtoll(s,&end,10);
    return end==s||*end?1:(int)CLAMP(value,1,MAX_GRID_COLUMNS);
}
void fit_contents(Node *parent,double available){
    /* Width auto follows the actual containing block, not the initial
     * viewport. Avoid touching detached, floating or shrink-to-fit boxes. */
    for(Node *k=parent->first;k;k=k->next){
        Style *s=&k->style;
        if(k->text||s->display==HIDDEN||s->position>=ABSOLUTE_BOX||s->inline_box||s->floated||
           s->width>=0||s->table_part!=TABLE_NONE)continue;
        double w=available;
        if(s->display!=INLINE){
            w=CLAMP(available-s->margin[L]-s->margin[R]-horizontal(s),s->minwidth,s->maxwidth);
            k->w=MAX(0,w);
        }
        fit_contents(k,w);
    }
}
static void grid_column(Grid *g,Node *n,unsigned span){
    Style *s=&n->style;
    double w=MAX(s->minwidth,s->width);
    for(unsigned i=0;i<span&&g->declared<MAX_GRID_COLUMNS;i++,g->declared++){
        g->width[g->declared]=MAX(g->width[g->declared],w);
        g->fixed[g->declared]|=s->width>=0;
    }
    g->count=MAX(g->count,g->declared);
}
static void grid_row(Grid *g,Node *row,gboolean assign){
    unsigned col=0;
    for(Node *k=box_child(row,NULL);k;k=box_child(row,k)){
        Style *s=&k->style;
        if(s->table_part!=TABLE_CELL||s->display==HIDDEN||s->position>=ABSOLUTE_BOX)continue;
        if(col>=MAX_GRID_COLUMNS)break;
        unsigned span=(unsigned)span_value(k,"colspan");
        span=MIN(span,MAX_GRID_COLUMNS-col);
        double width=(span-1)*g->gap;
        for(unsigned x=0;x<span;x++)width+=g->width[col+x];
        if(assign){
            k->w=MAX(0,width-horizontal(s));k->intrinsic=width;
            fit_contents(k,k->w);
        }else{
            double demand=MAX(k->intrinsic,s->minwidth+horizontal(s));
            double extra=MAX(0,demand-width)/span;
            for(unsigned x=0;x<span;x++){
                g->width[col+x]+=extra;
                if(s->width>=0)g->fixed[col+x]=TRUE;
            }
            g->count=MAX(g->count,col+span);
        }
        col+=span;
    }
    if(assign&&row!=g->table){
        row->w=MAX(0,g->table->w-horizontal(&row->style));row->intrinsic=g->table->w;
        row->style.spacing_x=g->gap;
    }
}
static void grid_pass(Grid *g,Node *parent,gboolean assign){
    Style *t=&g->table->style;
    if(!assign){
        gboolean cells=FALSE;
        for(Node *k=box_child(parent,NULL);k;k=box_child(parent,k)){
            if(k->text||k->style.display==HIDDEN)continue;
            if(k->style.table_part!=TABLE_CELL){cells=FALSE;break;}
            cells=TRUE;
        }
        parent->style.anonymous_row=cells;
    }
    if(parent->style.anonymous_row){grid_row(g,parent,assign);return;}
    for(Node *n=parent->first;n;n=n->next){
        Style *s=&n->style;
        if(s->display==HIDDEN||s->position>=ABSOLUTE_BOX||n->text)continue;
        if(s->table_part==TABLE_ROW)grid_row(g,n,assign);
        else if(s->table_part==TABLE_GROUP||s->contents){
            if(assign){
                n->w=MAX(0,g->table->w-horizontal(s));
                n->intrinsic=g->table->w;s->spacing_y=t->spacing_y;
            }
            grid_pass(g,n,assign);
        }else if(!assign&&s->table_part==TABLE_COLUMN){
            grid_column(g,n,(unsigned)span_value(n,"span"));
        }else if(!assign&&s->table_part==TABLE_COLUMNS){
            unsigned start=g->declared;
            grid_pass(g,n,FALSE);
            if(start==g->declared)grid_column(g,n,(unsigned)span_value(n,"span"));
        }
        /* A group sharing the table's outside edge contributes its stronger
         * collapsed border there, rather than painting an independent box. */
        if(!assign&&t->border_collapse&&(s->table_part==TABLE_COLUMNS||s->table_part==TABLE_GROUP)){
            for(int side=L;side>=R;side-=2){
                if(s->border[side]>t->border[side]){t->border[side]=s->border[side];t->edge[side]=s->edge[side];}
                s->border[side]=0;
            }
        }
    }
}
static void measure_grid(Node *table){
    Style *s=&table->style;
    Grid g={.table=table,.gap=s->spacing_x};
    grid_pass(&g,table,FALSE);
    if(!g.count)return;
    double total=g.gap*(g.count-1);unsigned flexible=0;
    for(unsigned k=0;k<g.count;k++){total+=g.width[k];flexible+=!g.fixed[k];}
    table->grid_min=total;
    double wanted=s->width<0?s->minwidth:table->w;
    wanted=CLAMP(MAX(total,wanted),0,50000);
    if(wanted>total){
        double extra=(wanted-total)/(flexible?flexible:g.count);
        for(unsigned k=0;k<g.count;k++)if(!flexible||!g.fixed[k])g.width[k]+=extra;
    }
    table->w=wanted;table->intrinsic=wanted+horizontal(s)+s->margin[L]+s->margin[R];
    grid_pass(&g,table,TRUE);
}
#endif
