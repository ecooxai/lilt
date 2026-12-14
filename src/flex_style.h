#ifndef LILT_FLEX_STYLE_H
#define LILT_FLEX_STYLE_H
static FlexAlign alignment(const char *v,FlexAlign fallback){
    if(g_str_has_prefix(v,"safe "))v=skip(v+5);
    if(g_str_has_prefix(v,"unsafe "))v=skip(v+7);
    if(word("start left flex-start self-start",v))return FLEX_START;
    if(word("end right flex-end self-end",v))return FLEX_END;
    if(!strcmp(v,"center"))return FLEX_CENTER;
    if(!strcmp(v,"space-between"))return FLEX_BETWEEN;
    if(!strcmp(v,"space-around"))return FLEX_AROUND;
    if(!strcmp(v,"space-evenly"))return FLEX_EVEN;
    if(!strcmp(v,"stretch"))return FLEX_STRETCH;
    if(!strcmp(v,"auto"))return FLEX_AUTO;
    return fallback;
}
static double flex_number(const char *v,double fallback){
    char *end;double ratio=g_ascii_strtod(v,&end);
    return v!=end&&!(*end)&&isfinite(ratio)&&ratio>=0?MIN(ratio,100000):fallback;
}
static double flex_length(Document *d,Node *n,const char *v,double ref){
    if(word("auto content",v))return -1;
    if(n->parent&&n->parent->style.column){
        ref=n->parent->style.height;
        if(ref<0&&strchr(v,'%'))return -1;
    }
    return length(v,n->style.font,ref,d,-1);
}
static gboolean flex_property(Document *d,Node *n,const char *key,char *v,double ref){
    Style *s=&n->style;
    if(!strcmp(key,"justify-content")){s->safe_justify=word(v,"safe");s->justify=alignment(v,s->justify);}
    else if(!strcmp(key,"align-items")){s->safe_align=word(v,"safe");s->align=alignment(v,s->align);}
    else if(!strcmp(key,"align-self"))s->self=alignment(v,s->self);
    else if(!strcmp(key,"align-content"))s->lines=alignment(v,s->lines);
    else if(!strcmp(key,"place-content")){
        char *p[2];int n=split(v,p,2);if(n){
            s->lines=alignment(p[0],s->lines);s->justify=alignment(p[n-1],s->justify);
        }
    }else if(!strcmp(key,"order")){
        char *end;gint64 k=g_ascii_strtoll(v,&end,10);
        if(end!=v&&!*end)s->order=(int)CLAMP(k,-1000000,1000000);
    }else if(!strcmp(key,"gap")){
        char *p[2];int m=split(v,p,2);
        if(m){s->row_gap=MAX(0,length(p[0],s->font,ref,d,0));s->col_gap=MAX(0,length(p[m-1],s->font,ref,d,0));}
    }else if(!strcmp(key,"column-gap"))s->col_gap=MAX(0,length(v,s->font,ref,d,0));
    else if(!strcmp(key,"row-gap"))s->row_gap=MAX(0,length(v,s->font,ref,d,0));
    else if(!strcmp(key,"flex-flow")||!strcmp(key,"flex-direction")||!strcmp(key,"flex-wrap")){
        if(strcmp(key,"flex-wrap")){
            s->column=word(v,"column")||word(v,"column-reverse");
            s->reverse=word(v,"column-reverse")||word(v,"row-reverse");
        }
        if(strcmp(key,"flex-direction")){
            s->wrap=word(v,"wrap")||word(v,"wrap-reverse");
            s->wrap_reverse=word(v,"wrap-reverse");
        }
    }else if(!strcmp(key,"flex-grow"))s->grow=flex_number(v,s->grow);
    else if(!strcmp(key,"flex-shrink"))s->shrink=flex_number(v,s->shrink);
    else if(!strcmp(key,"flex-basis"))s->basis=flex_length(d,n,v,ref);
    else if(!strcmp(key,"flex")){
        if(!strcmp(v,"none")){s->grow=s->shrink=0;s->basis=-1;return TRUE;}
        if(!strcmp(v,"initial")){s->grow=0;s->shrink=1;s->basis=-1;return TRUE;}
        char *item[4];int m=split(v,item,4);
        double grow=1,shrink=1,basis=0;int numbers=0;gboolean size=FALSE;
        if(m>3)return TRUE;
        for(int k=0;k<m;k++){
            double value=flex_number(item[k],-1);
            if(value>=0&&numbers<2){if(!numbers++)grow=value;else shrink=value;}
            else if(!size){
                basis=flex_length(d,n,item[k],ref);
                if(basis<0&&!word("auto content",item[k]))return TRUE;
                size=TRUE;
            }else return TRUE;
        }
        s->grow=grow;s->shrink=shrink;s->basis=basis;
    }else return FALSE;
    return TRUE;
}
#endif
