#ifndef LILT_FONT_H
#define LILT_FONT_H
/* CSS Fonts, supported subset. Quoted family names and comma-delimited
 * fallbacks are preserved when splitting the shorthand. */
static double font_size(Document *d,Node *n,const char *v){
    double parent=n->parent?n->parent->style.font:16;
    if(!strcmp(v,"larger"))return parent*1.2;
    if(!strcmp(v,"smaller"))return parent/1.2;
    if(word("unset inherit",v))return parent;
    if(!strcmp(v,"initial"))return 16;
    static const struct {const char *keyword;double pixels;} sizes[]={
        {"xx-small",9},{"x-small",10},{"small",13},{"medium",16},
        {"large",18},{"x-large",24},{"xx-large",32},{"xxx-large",48}
    };
    for(size_t k=0;k<G_N_ELEMENTS(sizes);k++)if(!strcmp(sizes[k].keyword,v))return sizes[k].pixels;
    return length(v,parent,parent,d,-1);
}
static gboolean font_family(Style *s,const char *v){
    char **families=g_strsplit(v,",",8);
    GString *names=g_string_new(NULL);gboolean generic=FALSE;
    for(int k=0;families[k];k++){
        char *name=g_strstrip(g_strdelimit(families[k],"\"'",' '));
        if(word("inherit unset",name)||!*name)continue;
        if(word("sans-serif system-ui",name))name="sans";
        if(word("serif initial",name))name="Liberation Serif";
        generic|=!strcmp(name,"Liberation Serif")||word("sans monospace cursive fantasy",name);
        if(names->len)g_string_append_c(names,',');
        g_string_append(names,name);
    }
    if(names->len&&!generic&&names->len+sizeof ",Liberation Serif"<=sizeof s->family)
        g_string_append(names,",Liberation Serif");
    gboolean valid=names->len&&names->len<sizeof s->family;
    if(valid)g_strlcpy(s->family,names->str,sizeof s->family);
    g_string_free(names,TRUE);g_strfreev(families);return valid;
}
static double font_line(Document *d,const char *v,double size){
    if(!strcmp(v,"normal"))return 0;
    char *end;double value=g_ascii_strtod(v,&end);
    if(end==v||!isfinite(value)||value<0)return -1;
    return MIN(10000,*end?length(v,size,size,d,-1):value*size);
}
static void font_shorthand(Document *d,Node *n,char *v){
    Style t=n->style;t.bold=t.italic=t.smallcaps=t.zero_line=FALSE;t.line=0;
    if(!strcmp(v,"initial")){
        t.font=16;g_strlcpy(t.family,"Liberation Serif",sizeof t.family);
    }else if(word("inherit unset",v)&&n->parent){
        Style *p=&n->parent->style;
        t.bold=p->bold;t.italic=p->italic;t.smallcaps=p->smallcaps;
        t.line=p->line;t.zero_line=p->zero_line;t.font=p->font;memcpy(t.family,p->family,sizeof t.family);
    }else{
        gboolean found=FALSE,slash=FALSE;
        char *p=v;
        for(int k=0;k<6&&*p;k++){
            p=(char*)skip(p);char *token=p;
            while(*p&&*p!='/'&&!g_ascii_isspace(*p))p++;
            if(!*p)return;
            slash=*p=='/';*p++=0;
            if(word("italic oblique",token))t.italic=TRUE;
            else if(word("bold bolder 600 700 800 900",token))t.bold=TRUE;
            else if(!strcmp(token,"small-caps"))t.smallcaps=TRUE;
            else if(!word("normal lighter 100 200 300 400 500",token)){
                double value=font_size(d,n,token);if(value<0)return;
                t.font=MIN(value,256);found=TRUE;break;
            }
            if(slash)return;
        }
        if(!found)return;
        p=(char*)skip(p);
        if(slash||*p=='/'){
            if(!slash)p=(char*)skip(p+1);
            char *start=p;
            while(*p&&!g_ascii_isspace(*p))p++;
            if(!*p)return;
            *p++=0;t.line=font_line(d,start,t.font);
            if(t.line<0)return;
            t.zero_line=!t.line&&strcmp(start,"normal");
        }
        if(!font_family(&t,skip(p)))return;
    }
    n->style=t;n->own_family=n->own_font=TRUE;
}
#endif
