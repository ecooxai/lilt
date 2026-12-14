#include "lilt.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

enum { T, R, B, L };
static const char *edge_name[]={"top","right","bottom","left"};
static const char *skip(const char *p){while(g_ascii_isspace(*p))p++;return p;}
static gboolean ident(char c){return g_ascii_isalnum(c)||c=='-'||c=='_'||(unsigned char)c>=128;}
static gboolean word(const char *s,const char *name){
    size_t n=strlen(name);if(!n)return FALSE;
    while(*(s=skip(s))){
        const char *e=s;while(*e&&!g_ascii_isspace(*e))e++;
        if(e-s==(ptrdiff_t)n&&!memcmp(s,name,n))return TRUE;
        s=e;
    }
    return FALSE;
}
static unsigned specificity(const char *sel){
    unsigned score=0;
    while(*sel){
        if(*sel=='#'){score+=10000;sel++;}
        else if(*sel=='.'||*sel=='['||*sel==':'){score+=100;sel++;}
        else if(ident(*sel))score++;
        else {sel++;continue;}
        while(ident(*sel))sel++;
    }
    return score;
}
void add_css(Document *d,const char *text){
    char *buf=g_strdup(text),*p=buf;
    for(char *c=buf;(c=strstr(c,"/*"));){
        char *e=strstr(c+2,"*/");
        if(!e){*c=0;break;}
        memset(c,' ',(size_t)(e+2-c));c=e+2;
    }
    if(g_str_has_prefix(skip(p),"<![CDATA["))p=(char *)skip(p)+9;
    while(*p && d->rules->len<LILT_MAX_RULES){
        p=(char *)skip(p);
        char *b=strchr(p,'{');if(!b)break;
        char *semi=memchr(p,';',b-p);
        if(semi){p=semi+1;continue;}
        *b++=0;
        char *e=b;int nesting=1;
        while(*e && nesting){if(*e=='{')nesting++;if(*e=='}')nesting--;if(nesting)e++;}
        char *next=*e?e+1:e;*e=0;
        if(*p!='@'&&e-b<=8192){
            char **sels=g_strsplit(p,",",65);
            for(int i=0;sels[i]&&i<64&&d->rules->len<LILT_MAX_RULES;i++){
                char *s=g_strstrip(sels[i]); if(!*s||strlen(s)>300)continue;
                Rule *r=g_new0(Rule,1);
                r->selector=g_strdup(s);r->body=g_strdup(b);
                r->priority=specificity(s);r->order=d->rules->len;
                g_ptr_array_add(d->rules,r);
            }
            g_strfreev(sels);
        }
        p=next;
    }
    g_free(buf);
}
static Node *sibling(Node *n,gboolean prev){
    for(n=prev?n->prev:n->next;n&&n->text;n=prev?n->prev:n->next){}
    return n;
}
static gboolean matches_part(Node *n,const char *s){
    if(!n||n->text||!n->parent||!*s)return FALSE;
    if(*s=='*')s++;
    else if(ident(*s)){
        const char *start=s;while(ident(*s))s++;
        if((size_t)(s-start)!=strlen(n->name)||g_ascii_strncasecmp(n->name,start,s-start))return FALSE;
    }
    while(*s){
        char op=*s++;
        if(op=='['){
            s=skip(s);const char *start=s;while(ident(*s))s++;
            if(start==s)return FALSE;
            char key[302];memcpy(key,start,s-start);key[s-start]=0;
            if(!n->attr||!g_hash_table_contains(n->attr,key))return FALSE;
            s=skip(s);
            if(*s!=']'){
                char q=0;if(strchr("^*$|~",*s)&&*s)q=*s++;
                if(*s!='=')return FALSE;
                s=skip(s+1);char quote=(*s=='\''||*s=='"')?*s++:0;
                start=s;
                while(*s&&(quote?*s!=quote:!g_ascii_isspace(*s)&&*s!=']'))s++;
                if(!*s)return FALSE;
                char val[302];memcpy(val,start,s-start);val[s-start]=0;
                if(quote)s++;
                s=skip(s);
                const char *a=attr(n,key);size_t len=strlen(val);
                if(!q&&strcmp(a,val))return FALSE;
                if(q && !len)return FALSE;
                if(q=='^'&&!g_str_has_prefix(a,val))return FALSE;
                if(q=='$'&&!g_str_has_suffix(a,val))return FALSE;
                if(q=='*'&&!strstr(a,val))return FALSE;
                if(q=='~'&&!word(a,val))return FALSE;
                if(q=='|'&&(!g_str_has_prefix(a,val)||(a[len]&&a[len]!='-')))return FALSE;
            }
            if(*s!=']')return FALSE;
            s++;continue;
        }
        const char *start=s;while(ident(*s))s++;
        if(s==start)return FALSE;
        char key[302];memcpy(key,start,s-start);key[s-start]=0;
        if(op=='#'){if(strcmp(attr(n,"id"),key))return FALSE;}
        else if(op=='.'){if(!word(attr(n,"class"),key))return FALSE;}
        else if(op==':'){
            if(!strcmp(key,"first-child")){if(sibling(n,TRUE))return FALSE;}
            else if(!strcmp(key,"last-child")){if(sibling(n,FALSE))return FALSE;}
            else if(!strcmp(key,"only-child")){if(sibling(n,FALSE)||sibling(n,TRUE))return FALSE;}
            else if(!strcmp(key,"empty")){if(n->first)return FALSE;}
            else if(!strcmp(key,"root")){if(n->parent->parent)return FALSE;}
            else if(!strcmp(key,"link")){if(!tag(n,"a")||!*attr(n,"href"))return FALSE;}
            else return FALSE;
        }else return FALSE;
    }
    return TRUE;
}
static gboolean matches(Document *d,Node *n,char *sel){
    if(!n||!*sel||!n->parent||++d->work>3000000)return FALSE;
    char *p=sel+strlen(sel);int brackets=0;
    while(p>sel){
        char c=p[-1];if(c==']')brackets++;if(c=='[')brackets--;
        if(!brackets&&(g_ascii_isspace(c)||c=='>'||c=='+'||c=='~'))break;
        p--;
    }
    if(!matches_part(n,p))return FALSE;
    if(p==sel)return TRUE;
    while(p>sel&&g_ascii_isspace(p[-1]))p--;
    char combinator=' ';
    if(p>sel&&(p[-1]=='>'||p[-1]=='+'||p[-1]=='~'))combinator=*--p;
    while(p>sel&&g_ascii_isspace(p[-1]))p--;
    char save=*p;*p=0;
    gboolean found=FALSE;
    if(combinator=='>')found=matches(d,n->parent,sel);
    else if(combinator=='+')found=matches(d,sibling(n,TRUE),sel);
    else for(Node *a=combinator=='~'?sibling(n,TRUE):n->parent;a&&d->work<3000000;a=combinator=='~'?sibling(a,TRUE):a->parent)
        if(matches(d,a,sel)){found=TRUE;break;}
    *p=save;return found;
}
static int cmp_rule(const void *aa,const void *bb){
    const Rule *a=*(Rule *const *)aa,*b=*(Rule *const *)bb;
    if(a->priority!=b->priority)return (a->priority>b->priority)?1:-1;
    return (int)a->order-(int)b->order;
}
static gboolean color(const char *s,GdkRGBA *out){
    if(!strcmp(s,"transparent")){*out=(GdkRGBA){0,0,0,0};return TRUE;}
    if(*s=='#'&&(strlen(s)==5||strlen(s)==9)){
        int n=strlen(s)==5?1:2;unsigned v[4]={0};
        for(int i=0;i<n*4;i++){
            int digit=g_ascii_xdigit_value(s[i+1]);if(digit<0)return FALSE;
            v[i/n]=v[i/n]*16+digit;
        }
        double m=n==1?15.0:255.0;
        *out=(GdkRGBA){v[0]/m,v[1]/m,v[2]/m,v[3]/m};return TRUE;
    }
    GdkRGBA c;
    if(!gdk_rgba_parse(&c,s)||!isfinite(c.red+c.green+c.blue+c.alpha))return FALSE;
    *out=c;return TRUE;
}
static void fill(double v[4],double n){ for(int i=0;i<4;i++)v[i]=n; }
static double length(const char *s,double em,double percent,Document *d,double fallback){
    if(!s)return fallback;
    char *end;double x=g_ascii_strtod(s,&end);
    if(s==end||!isfinite(x))return fallback;
    end=(char *)skip(end);
    if(!strcmp(end,"px")||!*end){}
    else if(!strcmp(end,"%"))x*=percent/100;
    else if(!strcmp(end,"em"))x*=em;
    else if(!strcmp(end,"rem"))x*=16;
    else if(!strcmp(end,"ex")||!strcmp(end,"ch"))x*=em/2;
    else if(!strcmp(end,"vw"))x*=d->viewport_w/100.0;
    else if(!strcmp(end,"vh"))x*=d->viewport_h/100.0;
    else if(!strcmp(end,"in"))x*=96;
    else if(!strcmp(end,"pt"))x*=96.0/72;
    else if(!strcmp(end,"pc"))x*=16;
    else if(!strcmp(end,"mm"))x*=96.0/25.4;
    else if(!strcmp(end,"cm"))x*=96.0/2.54;
    else return fallback;
    return CLAMP(x,-50000,50000);
}
static int split(char *v,char **tokens,int n){
    int count=0;
    while(*v&&count<n){
        while(g_ascii_isspace(*v))v++;
        if(!*v)break;
        tokens[count++]=v;int depth=0;
        while(*v && (depth>0||!g_ascii_isspace(*v))){
            if(*v=='(')depth++;
            if(*v==')')depth--;
            v++;
        }
        if(*v)*v++=0;
    }
    return count;
}
static void box(Document *d,Style *s,double *target,char *value,double ref,int edge){
    char *v[4];int count=split(value,v,4);if(!count)return;
    int at[]={0,count>1?1:0,count>2?2:0,count>3?3:count>1?1:0};
    for(int i=0;i<4;i++)if(edge<0||i==edge){
        const char *val=v[at[i]];
        gboolean automatic=!strcmp(val,"auto");
        if(target==s->margin){
            if(i==L)s->auto_left=automatic;
            if(i==R)s->auto_right=automatic;
        }
        double size=automatic?0:length(val,s->font,ref,d,target[i]);
        if(target==s->border){
            if(!strcmp(val,"thin"))size=1;
            if(!strcmp(val,"medium"))size=3;
            if(!strcmp(val,"thick"))size=5;
        }
        if(target==s->margin||size>=0)target[i]=size;
    }
}
static void border(Document *d,Style *s,char *value,int edge){
    char *v[8];int count=split(value,v,8);
    double width=3;GdkRGBA col=s->color;gboolean on=FALSE;
    for(int i=0;i<count;i++){
        const char *p=v[i];
        if(word("solid double inset outset dashed dotted groove ridge",p))on=TRUE;
        else if(!strcmp(p,"thin"))width=1;
        else if(!strcmp(p,"thick"))width=5;
        else if(!color(p,&col))width=length(p,s->font,0,d,width);
    }
    for(int i=0;i<4;i++)if(edge<0||edge==i){s->border[i]=on?MAX(0,width):0;s->edge[i]=col;}
}
static gboolean stops(Document *doc,Style *s,char *text,GdkRGBA *out,double *value,gboolean *pixels){
    char *parts[3];int n=split(text,parts,3);if(!n||!color(parts[0],out))return FALSE;
    if(n>1){*pixels=strchr(parts[1],'%')==NULL;*value=length(parts[1],s->font,1,doc,*value);}
    return TRUE;
}
static gboolean gradient(Document *doc,Style *s,char *v){
    gboolean radial=g_str_has_prefix(v,"radial-gradient(");
    if(!radial&&!g_str_has_prefix(v,"linear-gradient("))return FALSE;
    char *begin=strchr(v,'(')+1,*p=begin,*pieces[4]={begin};int count=1,depth=0;
    for(;*p;p++){
        if(!depth&&*p==','){if(count==4)return FALSE;*p=0;pieces[count++]=p+1;}
        else if(*p=='(')depth++;
        else if(*p==')'){if(!depth){*p=0;break;}depth--;}
    }
    if(count<2||count>3)return FALSE;
    const char *direction=count==3?skip(pieces[0]):"to bottom";
    s->angle=180;s->stop1=0;s->stop2=1;s->stop1_px=s->stop2_px=FALSE;
    if(!radial){
        if(g_str_has_prefix(direction,"to ")){
            int xx=word(direction,"right")-word(direction,"left"),yy=word(direction,"bottom")-word(direction,"top");
            if(xx||yy)s->angle=atan2(xx,-yy)*180/G_PI;
        }else if(g_str_has_suffix(direction,"deg")){
            double angle=g_ascii_strtod(direction,NULL);if(isfinite(angle))s->angle=fmod(angle,360);
        }
    }else{
        char *a[12];int k=count==3?split(pieces[0],a,12):0;
        if(k>0)s->radius_bg=length(a[0],s->font,1,doc,0);
    }
    if(!stops(doc,s,pieces[count-2],&s->start_color,&s->stop1,&s->stop1_px)||
       !stops(doc,s,pieces[count-1],&s->end_color,&s->stop2,&s->stop2_px))return FALSE;
    s->background_kind=radial?2:1;
    return TRUE;
}
static void apply(Document *d,Node *n,char *key,char *v,double ref){
    Style *s=&n->style;
    if(!strcmp(key,"color")){color(v,&s->color);return;}
    if(!strcmp(key,"perspective")){
        if(!strcmp(v,"none"))s->perspective_box=FALSE;
        else if(length(v,s->font,ref,d,-1)>=0)s->perspective_box=TRUE;
        return;
    }
    if(!strcmp(key,"transform")){
        if(!strcmp(v,"none")){s->transform_box=FALSE;s->translate_x=s->translate_y=0;return;}
        char *open=strchr(v,'('),*close=strrchr(v,')');
        if(!open||!close||close<=open||close[1])return;
        *open=0;*close=0;
        if(!word("translate translatex translatey translate3d",v))return;
        char *args=open+1,*rest=strchr(args,',');
        if(rest)*rest++=0;
        if(rest&&strchr(rest,','))*strchr(rest,',')=0;
        double first=length(args,s->font,ref,d,NAN),second=rest?length(rest,s->font,d->viewport_h,d,NAN):0;
        if(!isfinite(first)||!isfinite(second))return;
        s->transform_box=TRUE;
        s->translate_x=!strcmp(v,"translatey")?0:first;
        s->translate_y=!strcmp(v,"translatey")?first:second;return;
    }
    if(!strcmp(key,"background-size")){
        char *a[2];int count=split(v,a,2);
        if(count>=1)s->tile_w=length(a[0],s->font,ref,d,0);
        if(count>=2)s->tile_h=length(a[1],s->font,d->viewport_h,d,0);
        return;
    }
    if(!strcmp(key,"background-position")){
        s->pos_x=word(v,"right")?1:word(v,"center")?.5:0;
        s->pos_y=word(v,"bottom")?1:word(v,"center")?.5:0;return;
    }
    if(!strcmp(key,"background-image")||!strcmp(key,"background")){
        s->background_kind=0;if(gradient(d,s,v))return;
    }
    if(!strcmp(key,"background-color")||!strcmp(key,"background")){
        if(!strcmp(v,"currentcolor"))s->bg=s->color;
        else if(!color(v,&s->bg)){char *a[12];int count=split(v,a,12);for(int i=0;i<count;i++)if(color(a[i],&s->bg))break;}
        return;
    }
    if(!strcmp(key,"display")){
        if(!strcmp(v,"none"))s->display=HIDDEN;
        else if(!strcmp(v,"inline"))s->display=INLINE;
        else if(!strcmp(v,"list-item"))s->display=LIST;
        else if(word("block flow-root flex grid table inline-block",v))s->display=BLOCK;
        s->inline_box=!strcmp(v,"inline-block");
    }else if(!strcmp(key,"outline")){
        Style temp={.font=s->font,.color=s->color};
        border(d,&temp,v,-1);s->outline=temp.border[T];s->outline_color=temp.edge[T];
    }else if(!strcmp(key,"float"))s->floated=word("left right",v);
    else if(!strcmp(key,"clear"))s->clear=word("left right both",v);
    else if(!strcmp(key,"visibility"))s->invisible=!strcmp(v,"hidden");
    else if(!strcmp(key,"overflow"))s->clip=!strcmp(v,"hidden")||!strcmp(v,"clip");
    else if(!strcmp(key,"box-sizing"))s->border_box=!strcmp(v,"border-box");
    else if(!strcmp(key,"width")||!strcmp(key,"height")){
        gboolean wide=*key=='w';
        double basis=wide?ref:(n->parent&&n->parent->style.height>=0?n->parent->style.height:d->viewport_h);
        double size=length(v,s->font,basis,d,-1);
        if(size>=0||!strcmp(v,"auto")){if(wide)s->width=size;else s->height=size;}
    }else if(!strcmp(key,"position")){
        if(!strcmp(v,"absolute"))s->position=ABSOLUTE_BOX;
        else if(!strcmp(v,"relative"))s->position=RELATIVE_BOX;
        else if(!strcmp(v,"fixed"))s->position=FIXED_BOX;
        else if(!strcmp(v,"static"))s->position=STATIC_BOX;
    }else if(!strcmp(key,"left")){s->left=length(v,s->font,ref,d,0);s->left_set=strcmp(v,"auto")!=0;}
    else if(!strcmp(key,"top")){s->top=length(v,s->font,d->viewport_h,d,0);s->top_set=strcmp(v,"auto")!=0;}
    else if(!strcmp(key,"border-spacing")){
        char *a[2];int count=split(v,a,2);
        if(count){
            s->spacing_x=MAX(0,length(a[0],s->font,ref,d,0));
            s->spacing_y=count>1?MAX(0,length(a[1],s->font,ref,d,0)):s->spacing_x;
        }
    }
    else if(!strcmp(key,"min-width"))s->minwidth=length(v,s->font,ref,d,0);
    else if(!strcmp(key,"min-height"))s->minheight=length(v,s->font,d->viewport_h,d,0);
    else if(!strcmp(key,"max-width"))s->maxwidth=length(v,s->font,ref,d,50000);
    else if(!strcmp(key,"max-height"))s->maxheight=length(v,s->font,d->viewport_h,d,LILT_MAX_HEIGHT);
    else if(!strcmp(key,"border-radius"))s->radius=length(v,s->font,ref,d,0);
    else if(!strcmp(key,"font-size")){
        double sz=length(v,s->font,s->font,d,s->font);
        if(!strcmp(v,"larger"))sz=s->font*1.2;
        if(!strcmp(v,"smaller"))sz=s->font/1.2;
        s->font=CLAMP(sz,0,256);
    }else if(!strcmp(key,"font-weight"))s->bold=word("bold bolder 600 700 800 900",v);
    else if(!strcmp(key,"font-style"))s->italic=!strcmp(v,"italic")||!strcmp(v,"oblique");
    else if(!strcmp(key,"line-height")){
        char *end;double v0=g_ascii_strtod(v,&end);
        s->line=CLAMP(*end?length(v,s->font,s->font,d,0):isfinite(v0)?v0*s->font:0,0,10000);
    }else if(!strcmp(key,"font-family")){
        char **families=g_strsplit(v,",",8);
        GString *names=g_string_new(NULL);
        for(int k=0;families[k];k++){
            char *name=g_strstrip(g_strdelimit(families[k],"\"'",' '));
            if(!strcmp(name,"sans-serif")||!strcmp(name,"system-ui"))name="sans";
            if(!strcmp(name,"serif")||!strcmp(name,"initial"))name="Liberation Serif";
            if(!strcmp(name,"inherit")||!*name)continue;
            if(names->len)g_string_append_c(names,',');
            g_string_append(names,name);
        }
        if(names->len&&names->len<sizeof s->family)g_strlcpy(s->family,names->str,sizeof s->family);
        g_string_free(names,TRUE);g_strfreev(families);
    }else if(!strcmp(key,"text-align"))s->center=!strcmp(v,"center");
    else if(!strcmp(key,"text-decoration"))s->underline=word(v,"underline");
    else if(!strcmp(key,"white-space")){
        s->pre=g_str_has_prefix(v,"pre");s->nowrap=!strcmp(v,"pre")||!strcmp(v,"nowrap");
    }else if(!strcmp(key,"margin"))box(d,s,s->margin,v,ref,-1);
    else if(!strcmp(key,"padding"))box(d,s,s->padding,v,ref,-1);
    else if(!strcmp(key,"border"))border(d,s,v,-1);
    else if(!strcmp(key,"border-width"))box(d,s,s->border,v,ref,-1);
    else if(!strcmp(key,"border-color")){
        char *cols[4];int count=split(v,cols,4);if(!count)return;
        int idx[]={0,count>1?1:0,count>2?2:0,count>3?3:count>1?1:0};
        for(int i=0;i<4;i++)color(cols[idx[i]],&s->edge[i]);
    }else if(!strcmp(key,"border-style")){
        for(int i=0;i<4;i++)s->border[i]=!strcmp(v,"none")?0:(s->border[i]?s->border[i]:3);
    }else if(g_str_has_prefix(key,"margin-")||g_str_has_prefix(key,"padding-")||g_str_has_prefix(key,"border-")){
        char *p=strchr(key,'-')+1;
        for(int i=0;i<4;i++){
            size_t len=strlen(edge_name[i]);if(strncmp(p,edge_name[i],len))continue;
            if(*key=='m')box(d,s,s->margin,v,ref,i);
            else if(*key=='p')box(d,s,s->padding,v,ref,i);
            else if(!p[len])border(d,s,v,i);
            else if(!strcmp(p+len,"-width"))box(d,s,s->border,v,ref,i);
            else if(!strcmp(p+len,"-color")){
                if(!strcmp(v,"inherit")&&n->parent)s->edge[i]=n->parent->style.edge[i];
                else if(!strcmp(v,"currentcolor"))s->edge[i]=s->color;
                else color(v,&s->edge[i]);
            }
            else if(!strcmp(p+len,"-style"))s->border[i]=!strcmp(v,"none")?0:(s->border[i]?s->border[i]:3);
            break;
        }
    }
}

static void declarations(Document *d,Node *n,const char *css,double ref,gboolean important){
    if(!*css||strlen(css)>16384)return;
    if(important&&!strchr(css,'!'))return;
    d->work+=strlen(css)/8;
    char *s=g_ascii_strdown(css,-1),*p=s;
    while(*p){
        char *next=strchr(p,';');if(next)*next++=0;
        char *colon=strchr(p,':');
        if(colon){
            *colon++=0;
            char *flag=strchr(colon,'!');
            if(flag)*flag++=0;
            if((flag&&!strcmp(g_strstrip(flag),"important"))==important){
                char *key=g_strstrip(p),*val=g_strstrip(colon);
                if(*key&&*val)apply(d,n,key,val,ref);
            }
        }
        if(!next)break;
        p=next;
    }
    g_free(s);
}
static void defaults(Document *d,Node *n,double ref){
    Style *s=&n->style;
    *s=(Style){.width=-1,.height=-1,.maxwidth=50000,.maxheight=LILT_MAX_HEIGHT,.font=16,.color={0,0,0,1}};
    g_strlcpy(s->family,"Liberation Serif",sizeof s->family);
    if(n->parent){
        const Style *p=&n->parent->style;
        s->color=p->color;s->font=p->font;s->line=p->line;s->bold=p->bold;s->italic=p->italic;s->underline=p->underline;
        s->center=p->center;s->pre=p->pre;s->nowrap=p->nowrap;s->invisible=p->invisible;
        memcpy(s->family,p->family,sizeof s->family);
    }
    if(n->text)return;
    for(int i=0;i<4;i++)s->edge[i]=s->color;
    if(word("#document html body address section article aside blockquote div dl dd dt fieldset figure figcaption footer form header main nav ol p pre table tr ul summary details h1 h2 h3 h4 h5 h6 center",n->name))s->display=BLOCK;
    if(word("script style title meta link head template source track base object embed iframe svg canvas",n->name))s->display=HIDDEN;
    if(tag(n,"table")){
        double gap=length(attr(n,"cellspacing"),s->font,ref,d,2);
        s->spacing_x=s->spacing_y=MAX(gap,0);
    }
    if(tag(n,"td")||tag(n,"th")){
        s->display=BLOCK;
        Node *ancestor=n->parent;while(ancestor&&!tag(ancestor,"table"))ancestor=ancestor->parent;
        double pad=length(attr(ancestor,"cellpadding"),s->font,ref,d,1);fill(s->padding,MAX(pad,0));
    }
    if(tag(n,"body"))fill(s->margin,8);
    if(tag(n,"a")&&*attr(n,"href")){s->underline=TRUE;color("#0000ee",&s->color);}
    if(tag(n,"img"))s->display=IMAGE;
    if(tag(n,"br"))s->display=BREAK;
    if(tag(n,"hr")){s->display=RULE;s->height=1;s->margin[T]=s->margin[B]=s->font*0.5;color("#a8a8a8",&s->bg);}
    if(tag(n,"center"))s->center=TRUE;
    if(tag(n,"li"))s->display=LIST;
    if(word("strong b th",n->name))s->bold=TRUE;
    if(word("i em cite",n->name))s->italic=TRUE;
    if(word("pre tt code kbd samp",n->name))g_strlcpy(s->family,"Monospace",sizeof s->family);
    if(tag(n,"pre"))s->pre=s->nowrap=TRUE;
    if(word("pre p ul ol blockquote dl figure",n->name))s->margin[T]=s->margin[B]=s->font;
    if(word("ul ol",n->name))s->padding[L]=40;
    if(word("blockquote figure",n->name))s->margin[L]=s->margin[R]=40;
    if(tag(n,"dd"))s->margin[L]=40;
    if(tag(n,"small"))s->font/=1.2;
    if(tag(n,"u"))s->underline=TRUE;
    if(n->name[0]=='h'&&n->name[1]>='1'&&n->name[1]<='6'&&!n->name[2]){
        int i=n->name[1]-'1';const double mul[]={2,1.5,1.17,1,.83,.67},pad[]={.67,.83,1,1.33,1.67,2.33};
        s->bold=TRUE;s->font=MIN(256,s->font*mul[i]);s->margin[T]=s->margin[B]=pad[i]*s->font;
    }
    if(*attr(n,"bgcolor"))color(attr(n,"bgcolor"),&s->bg);
    if(*attr(n,"width"))s->width=length(attr(n,"width"),s->font,ref,d,-1);
    if(*attr(n,"height"))s->height=length(attr(n,"height"),s->font,d->viewport_h,d,-1);
    if(!strcmp(attr(n,"align"),"center"))s->center=TRUE;
    if(n->attr&&g_hash_table_contains(n->attr,"hidden"))s->display=HIDDEN;
}
void compute_styles(Document *d,int width,int height){
    d->viewport_w=width;d->viewport_h=height;d->work=0;
    g_ptr_array_sort(d->rules,cmp_rule);
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        double ref=n->parent?n->parent->w:width;
        defaults(d,n,ref);Style *s=&n->style;
        if(!n->text && n->parent && d->work<3000000){
            Rule *selected[LILT_MAX_RULES];int count=0;
            for(guint j=0;j<d->rules->len&&d->work<3000000;j++){
                Rule *r=g_ptr_array_index(d->rules,j);
                if(matches(d,n,r->selector)){selected[count++]=r;declarations(d,n,r->body,ref,FALSE);}
            }
            declarations(d,n,attr(n,"style"),ref,FALSE);
            for(int j=0;j<count;j++)declarations(d,n,selected[j]->body,ref,TRUE);
            declarations(d,n,attr(n,"style"),ref,TRUE);
        }
        if(d->work>=3000000)d->truncated=TRUE;
        if((s->position>=ABSOLUTE_BOX||s->floated)&&s->display==INLINE)s->display=BLOCK;
        double edge=s->padding[L]+s->padding[R]+s->border[L]+s->border[R];
        double w=s->width<0?ref-s->margin[L]-s->margin[R]-edge:s->width;
        w=MAX(s->minwidth,MIN(w,s->maxwidth));
        if(s->width>=0&&s->border_box)w-=edge;
        n->w=CLAMP(w,0,50000);
    }
    /* Determine preferred sizes bottom-up for shrink-to-fit boxes and tables. */
    for(guint i=d->nodes->len;i>0;i--){
        Node *n=g_ptr_array_index(d->nodes,i-1);Style *s=&n->style;
        if(s->display==HIDDEN)continue;
        double inner=0;
        if(n->text){
            const char *p=skip(n->text);
            if(*p)inner=MIN(50000,(double)g_utf8_strlen(p,-1)*s->font*.53);
        }
        gboolean row=tag(n,"tr"),table=tag(n,"table");
        if(table){
            s->padding[T]+=s->spacing_y;s->padding[B]+=s->spacing_y;
            s->padding[L]+=s->spacing_x;s->padding[R]+=s->spacing_x;
        }
        int cells=0;
        for(Node *k=n->first;k;k=k->next){
            if(k->style.position>=ABSOLUTE_BOX)continue;
            if(row&&(tag(k,"td")||tag(k,"th"))){
                if(cells++&&n->parent)inner+=n->parent->style.spacing_x;
                inner+=k->intrinsic;
            }else inner=MAX(inner,k->intrinsic);
        }
        if(s->width<0&&(table||row||tag(n,"td")||tag(n,"th")||s->position>=ABSOLUTE_BOX||s->inline_box||s->floated))
            n->w=CLAMP(inner,s->minwidth,s->maxwidth);
        n->intrinsic=(s->width>=0?n->w:inner)+s->margin[L]+s->margin[R]+s->padding[L]+s->padding[R]+s->border[L]+s->border[R];
    }
}

