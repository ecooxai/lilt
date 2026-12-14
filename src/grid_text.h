/* File-free renderer for controlled documents in a disconnected process.
 * Deliberately tiny original 5x7 bitmap, fixed advance, ASCII, single-line.
 * Neither fontconfig nor an OS font resource is needed inside that role.
 * The normal browser always uses Pango and does not include this file. */
#ifndef LILT_GRID_TEXT
#error renderer must explicitly request the bundled bitmap
#endif
static const guint8 cells[128][7]={
    ['A']={14,17,17,31,17,17,17},['B']={30,17,17,30,17,17,30},
    ['C']={15,16,16,16,16,16,15},['D']={30,17,17,17,17,17,30},
    ['E']={31,16,16,30,16,16,31},['F']={31,16,16,30,16,16,16},
    ['G']={15,16,16,19,17,17,15},['H']={17,17,17,31,17,17,17},
    ['I']={14,4,4,4,4,4,14},['J']={7,2,2,2,2,18,12},
    ['K']={17,18,20,24,20,18,17},['L']={16,16,16,16,16,16,31},
    ['M']={17,27,21,21,17,17,17},['N']={17,25,25,21,19,19,17},
    ['O']={14,17,17,17,17,17,14},['P']={30,17,17,30,16,16,16},
    ['Q']={14,17,17,17,21,18,13},['R']={30,17,17,30,20,18,17},
    ['S']={15,16,16,14,1,1,30},['T']={31,4,4,4,4,4,4},
    ['U']={17,17,17,17,17,17,14},['V']={17,17,17,17,17,10,4},
    ['W']={17,17,17,21,21,21,10},['X']={17,17,10,4,10,17,17},
    ['Y']={17,17,10,4,4,4,4},['Z']={31,1,2,4,8,16,31},
    ['a']={0,0,14,1,15,17,15},['b']={16,16,30,17,17,17,30},
    ['c']={0,0,15,16,16,16,15},['d']={1,1,15,17,17,17,15},
    ['e']={0,0,14,17,31,16,14},['f']={6,8,8,28,8,8,8},
    ['g']={0,0,15,17,15,1,14},['h']={16,16,30,17,17,17,17},
    ['i']={4,0,12,4,4,4,14},['j']={2,0,6,2,2,18,12},
    ['k']={16,16,18,20,24,20,18},['l']={12,4,4,4,4,4,14},
    ['m']={0,0,26,21,21,21,21},['n']={0,0,30,17,17,17,17},
    ['o']={0,0,14,17,17,17,14},['p']={0,0,30,17,30,16,16},
    ['q']={0,0,15,17,15,1,1},['r']={0,0,22,25,16,16,16},
    ['s']={0,0,15,16,14,1,30},['t']={8,8,28,8,8,9,6},
    ['u']={0,0,17,17,17,17,15},['v']={0,0,17,17,17,10,4},
    ['w']={0,0,17,17,21,21,10},['x']={0,0,17,10,4,10,17},
    ['y']={0,0,17,17,15,1,14},['z']={0,0,31,2,4,8,31},
    ['0']={14,17,19,21,25,17,14},['1']={4,12,4,4,4,4,14},
    ['2']={14,17,1,2,4,8,31},['3']={30,1,1,14,1,1,30},
    ['4']={2,6,10,18,31,2,2},['5']={31,16,16,30,1,1,30},
    ['6']={14,16,16,30,17,17,14},['7']={31,1,2,4,8,8,8},
    ['8']={14,17,17,14,17,17,14},['9']={14,17,17,15,1,1,14},
    ['/']={1,1,2,4,8,16,16},['.']={0,0,0,0,0,6,6},['-']={0,0,0,31,0,0,0},
    ['?']={14,17,1,2,4,0,4},[':']={0,4,4,0,4,4,0}
};
static unsigned grid_unit(const Style *style){
    return (unsigned)CLAMP(floor(style->font/8.0+.5),1,8);
}
static void grid_draw(cairo_t *ctx,const char *text,double x,double y,unsigned unit){
    x=round(x);y=round(y);
    for(guint i=0;i<256&&text[i];i++){
        unsigned ch=(unsigned char)text[i];
        if(ch!=' '&&(ch>=128||!memcmp(cells[ch],cells[' '],7)))ch='?';
        for(unsigned row=0;row<7;row++)for(unsigned col=0;col<5;col++)
            if(cells[ch][row]&(16u>>col))
                cairo_rectangle(ctx,x+(i*6+col)*unit,y+row*unit,unit,unit);
    }
    cairo_fill(ctx);
}
static void grid_layout(Flow *f){
    const Style *s=&f->parent->style;
    unsigned unit=grid_unit(s);
    double x=f->x,y=f->y,h=unit*8;
    size_t count=f->text->len;
    if(count>256||count*unit*6>f->w+1||!g_str_is_ascii(f->text->str)){
        /* Not a Unicode renderer. Do not claim success by clipping. */
        f->frame->doc->truncated=TRUE;return;
    }
    if(s->center)x+=MAX(0,f->w-count*unit*6)/2;
    Item *out=emit(f->frame,PAINT_TEXT,f->parent,x,y,count*unit*6,h);
    out->grid=g_strdup(f->text->str);
    if(!s->invisible)for(guint i=0;i<f->spans->len;i++){
        Span span=g_array_index(f->spans,Span,i);
        if(span.start<0||span.start>=span.end||(unsigned)span.end>count)continue;
        Link hit={x+span.start*unit*6,y,(span.end-span.start)*unit*6,h,span.href};
        g_array_append_val(f->frame->doc->links,hit);
    }
    if(!s->zero_line)f->y+=h;
    f->parent->line_used=TRUE;
}
