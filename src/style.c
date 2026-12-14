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
        else if(*sel=='['){
            score+=100;while(*sel&&*sel!=']')sel++;if(*sel)sel++;continue;
        }else if(*sel=='.'||*sel==':'){
            if(sel[0]==':'&&sel[1]==':'){score++;sel+=2;}
            else{score+=100;sel++;}
        }else if(ident(*sel))score++;
        else {sel++;continue;}
        while(ident(*sel))sel++;
        /* The An+B expression is a value, not another type selector. */
        if(*sel=='('){int depth=1;sel++;
            while(*sel&&depth){if(*sel=='(')depth++;if(*sel==')')depth--;sel++;}
        }
    }
    return score;
}
/* A bounded subset of screen media conditions and named cascade layers. */
static guint layer_id(Document *d,const char *name){
    if(!d->layers)d->layers=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,NULL);
    guint id=GPOINTER_TO_UINT(g_hash_table_lookup(d->layers,name));
    if(!id&&g_hash_table_size(d->layers)<128){
        id=g_hash_table_size(d->layers)+1;
        g_hash_table_insert(d->layers,g_strdup(name),GUINT_TO_POINTER(id));
    }
    return id;
}
static gboolean media_one(Document *d,char *q){
    q=g_strstrip(q);
    if(!strcmp(q,"not print"))return TRUE;
    if(g_str_has_prefix(q,"only "))q=(char *)skip(q+5);
    if(!strcmp(q,"all")||!strcmp(q,"screen"))return TRUE;
    if(g_str_has_prefix(q,"screen and "))q=(char *)skip(q+11);
    if(g_str_has_prefix(q,"all and "))q=(char *)skip(q+8);
    if(*q!='(')return FALSE;
    for(int i=0;i<8;i++){
        if(*q!='(')return FALSE;
        char *close=strchr(q+1,')');if(!close)return FALSE;*close=0;
        char *colon=strchr(q+1,':');if(!colon)return FALSE;*colon++=0;
        char *name=g_strstrip(q+1),*v=g_strstrip(colon);
        if(!strcmp(name,"orientation")){
            if(strcmp(v,d->viewport_w>d->viewport_h?"landscape":"portrait"))return FALSE;
        }else if(!strcmp(name,"prefers-color-scheme")){
            if(strcmp(v,"light"))return FALSE;
        }else{
            gboolean min=g_str_has_prefix(name,"min-"),max=g_str_has_prefix(name,"max-");
            if(min||max)name+=4;
            if(strcmp(name,"width")&&strcmp(name,"height"))return FALSE;
            int ref=!strcmp(name,"width")?d->viewport_w:d->viewport_h;
            char *end;double value=g_ascii_strtod(v,&end);
            if(!isfinite(value)||end==v||value<0)return FALSE;
            if(!strcmp(end,"em")||!strcmp(end,"rem"))value*=16;
            else if(strcmp(end,"px")&&(*end||value))return FALSE;
            if(min?ref<value:max?ref>value:ref!=value)return FALSE;
        }
        q=(char *)skip(close+1);if(!*q)return TRUE;
        if(strncmp(q,"and ",4))return FALSE;
        q=(char *)skip(q+4);
    }
    return FALSE;
}
static gboolean media_enabled(Document *d,const char *query){
    if(!query||!*query)return TRUE;
    if(strlen(query)>1024)return FALSE;
    char *lower=g_ascii_strdown(query,-1);
    char **parts=g_strsplit(lower,",",16);
    gboolean match=FALSE;
    for(int i=0;parts[i]&&!match;i++)match=media_one(d,parts[i]);
    g_strfreev(parts);g_free(lower);return match;
}
static void add_group(Document *d,const char *text,guint layer,const char *media,guint depth){
    if(depth>8||d->rules->len>=LILT_MAX_RULES)return;
    char *buf=g_strdup(text),*p=buf;
    for(char *c=buf;(c=strstr(c,"/*"));){
        char *e=strstr(c+2,"*/");
        if(!e){*c=0;break;}
        memset(c,' ',(size_t)(e+2-c));c=e+2;
    }
    if(g_str_has_prefix(skip(p),"<![CDATA["))p=(char *)skip(p)+9;
    while(*p && d->rules->len<LILT_MAX_RULES){
        p=(char *)skip(p);
        char *b=strchr(p,'{');
        char *semi=b?memchr(p,';',b-p):strchr(p,';');
        if(semi){
            *semi=0;
            if(g_str_has_prefix(p,"@layer ")){
                char **list=g_strsplit(p+7,",",64);
                for(int i=0;list[i];i++){char *name=g_strstrip(list[i]);if(*name&&strlen(name)<96)layer_id(d,name);}
                g_strfreev(list);
            }
            p=semi+1;continue;
        }
        if(!b)break;
        *b++=0;
        char *e=b;int nesting=1;
        while(*e && nesting){if(*e=='{')nesting++;if(*e=='}')nesting--;if(nesting)e++;}
        char *next=*e?e+1:e;*e=0;
        g_strstrip(p);
        if(g_str_has_prefix(p,"@layer ")&&strlen(p+7)<96){
            guint next_layer=layer_id(d,g_strstrip(p+7));
            if(next_layer)add_group(d,b,next_layer,media,depth+1);
        }else if(g_str_has_prefix(p,"@media ")&&!media&&strlen(p+7)<1024){
            add_group(d,b,layer,g_strstrip(p+7),depth+1);
        }else if(g_str_has_prefix(p,"@supports (color:")&&g_str_has_suffix(p,")")){
            p[strlen(p)-1]=0;
            GdkRGBA test;
            if(css_color(p+strlen("@supports (color:"),NULL,&test))add_group(d,b,layer,media,depth+1);
        }else if(*p!='@'&&e-b<=8192){
            char **sels=g_strsplit(p,",",65);
            gboolean valid=TRUE;
            for(int i=0;sels[i];i++){
                char *q=g_strstrip(sels[i]);
                if(!*q||i>=64||strlen(q)>300){valid=FALSE;break;}
                while((q=strchr(q,'['))){
                    const char *name=skip(++q);
                    if(g_ascii_isdigit(*name)){valid=FALSE;break;}
                }
            }
            for(int i=0;valid&&sels[i]&&i<64&&d->rules->len<LILT_MAX_RULES;i++){
                char *s=g_strstrip(sels[i]); if(!*s||strlen(s)>300)continue;
                Rule *r=g_new0(Rule,1);
                r->priority=specificity(s);r->order=d->rules->len;r->layer=layer;r->media=g_strdup(media);
                const char *pseudo_names[]={":before",":after",":first-letter",":first-line"};
                for(guint suffix=0;suffix<G_N_ELEMENTS(pseudo_names);suffix++){
                    if(!g_str_has_suffix(s,pseudo_names[suffix]))continue;
                    char *end=s+strlen(s)-strlen(pseudo_names[suffix]);
                    if(end>s&&end[-1]==':')end--;
                    *end=0;r->pseudo=suffix+1;break;
                }
                r->selector=g_strdup(*s?s:"*");r->body=g_strdup(b);
                g_ptr_array_add(d->rules,r);
            }
            g_strfreev(sels);
        }
        p=next;
    }
    g_free(buf);
}
void add_css(Document *d,const char *text){add_group(d,text,0,NULL,0);}
void add_sheet(Document *d,Node *owner,const char *text){
    if(tag(owner,"style")&&!policy_inline(d,CSP_STYLE_ELEM,owner,text))return;
    guint first=d->rules->len;
    add_css(d,text);
    for(guint i=first;i<d->rules->len;i++)((Rule *)g_ptr_array_index(d->rules,i))->owner=owner;
}
static Node *sibling(Node *n,gboolean prev){
    for(n=prev?n->prev:n->next;n&&n->text;n=prev?n->prev:n->next){}
    return n;
}
/* Cache structural positions per sibling list, not per selector. Text
 * nodes, generated boxes and the visual ordering of flex items do not count. */
static void structural_indices(Node *n){
    if(n->index)return;
    GHashTable *counts=g_hash_table_new(g_str_hash,g_str_equal);unsigned total=0;
    for(Node *k=n->parent->first;k;k=k->next)if(!k->text){
        k->index=++total;
        k->type_index=1+GPOINTER_TO_UINT(g_hash_table_lookup(counts,k->name));
        g_hash_table_insert(counts,k->name,GUINT_TO_POINTER(k->type_index));
    }
    for(Node *k=n->parent->first;k;k=k->next)if(!k->text){
        k->reverse_index=1+total-k->index;
        k->reverse_type_index=1+GPOINTER_TO_UINT(g_hash_table_lookup(counts,k->name))-k->type_index;
    }
    g_hash_table_unref(counts);
}
static gboolean nth_selector(Node *n,const char *key,const char **cursor){
    const char *p=*cursor;if(*p!='(')return FALSE;
    char arg[64];int len=0;
    for(p++;*p&&*p!=')';p++){
        if(g_ascii_isspace(*p))continue;
        if(len+1>=(int)sizeof arg)return FALSE;
        arg[len++]=g_ascii_tolower(*p);
    }
    if(!len||*p!=')')return FALSE;
    *cursor=p+1;arg[len]=0;
    structural_indices(n);
    gboolean last=strstr(key,"last")!=NULL;
    int pos=strstr(key,"type")?(last?n->reverse_type_index:n->type_index):
                            (last?n->reverse_index:n->index);
    if(!strcmp(arg,"odd"))return pos%2==1;
    if(!strcmp(arg,"even"))return pos%2==0;
    char *atom=strchr(arg,'n'),*end=NULL;gint64 a=0,b=0;
    if(!atom){
        b=g_ascii_strtoll(arg,&end,10);
        return end!=arg&&!*end&&pos==b;
    }
    *atom=0;
    if(!*arg||!strcmp(arg,"+"))a=1;
    else if(!strcmp(arg,"-"))a=-1;
    else{a=g_ascii_strtoll(arg,&end,10);if(*end||a<-1000000||a>1000000)return FALSE;}
    if(atom[1]){
        if(atom[1]!='-'&&atom[1]!='+')return FALSE;
        b=g_ascii_strtoll(atom+1,&end,10);
        if(end==atom+1||*end||b<-1000000||b>1000000)return FALSE;
    }
    return a?(pos-b)%a==0&&(pos-b)/a>=0:pos==b;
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
            else if(word("nth-child nth-last-child nth-of-type nth-last-of-type",key)){
                if(!nth_selector(n,key,&s))return FALSE;
            }else if(word("first-of-type last-of-type only-of-type",key)){
                structural_indices(n);
                if(strcmp(key,"last-of-type")&&n->type_index!=1)return FALSE;
                if(strcmp(key,"first-of-type")&&n->reverse_type_index!=1)return FALSE;
            }else if(!strcmp(key,"empty")){if(n->first)return FALSE;}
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
        char c=p[-1];if(c==']'||c==')')brackets++;if(c=='['||c=='(')brackets--;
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
    if(a->layer!=b->layer)return (a->layer?a->layer:G_MAXUINT)>(b->layer?b->layer:G_MAXUINT)?1:-1;
    if(a->priority!=b->priority)return (a->priority>b->priority)?1:-1;
    return (int)a->order-(int)b->order;
}
static gboolean color(const char *s,GdkRGBA *out){return css_color(s,NULL,out);}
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
static void display_mode(Node *n,const char *v){
    Style *s=&n->style;
    if(!strcmp(v,"inherit")&&n->parent){
        Style *p=&n->parent->style;
        s->display=p->display;s->contents=p->contents;s->inline_box=p->inline_box;
        s->table_part=p->table_part;s->flow_root=p->flow_root;s->flex=p->flex;return;
    }
    int role=TABLE_NONE;
    if(!strcmp(v,"table")||!strcmp(v,"inline-table"))role=TABLE_BOX;
    else if(!strcmp(v,"table-column-group"))role=TABLE_COLUMNS;
    else if(!strcmp(v,"table-column"))role=TABLE_COLUMN;
    else if(word("table-row-group table-header-group table-footer-group",v))role=TABLE_GROUP;
    else if(!strcmp(v,"table-row"))role=TABLE_ROW;
    else if(!strcmp(v,"table-cell"))role=TABLE_CELL;
    else if(!strcmp(v,"table-caption"))role=TABLE_CAPTION;
    if(!strcmp(v,"none"))s->display=HIDDEN;
    else if(word("inline contents initial unset",v))s->display=INLINE;
    else if(word(v,"list-item"))s->display=LIST;
    else if(role||word("block flow-root flex grid inline-flex inline-grid inline-block",v))s->display=BLOCK;
    else return;
    s->table_part=role;s->contents=!strcmp(v,"contents");s->flex=word("flex inline-flex",v);
    s->inline_box=word("inline-block inline-table inline-flex inline-grid",v);
    s->flow_root=role!=TABLE_NONE||word(v,"flow-root")||s->inline_box||word("flex grid",v);
}
#include "font.h"
#include "flex_style.h"
static void apply(Document *d,Node *n,char *key,char *v,double ref){
    Style *s=&n->style;
    if(!strcmp(key,"color")){
        GdkRGBA parent=n->parent?n->parent->style.color:(GdkRGBA){0,0,0,1};
        if(!strcmp(v,"inherit")||!strcmp(v,"unset"))s->color=parent;
        else if(!strcmp(v,"initial"))s->color=(GdkRGBA){0,0,0,1};
        else css_color(v,&parent,&s->color);
        return;
    }
    if(!strcmp(key,"opacity")){
        char *end;double o=g_ascii_strtod(v,&end);
        if(v!=end&&isfinite(o)){
            if(!strcmp(end,"%")){o/=100;end++;}
            if(!*end)s->opacity=CLAMP(o,0,1);
        }
        return;
    }
    if(!strcmp(key,"text-transform")){
        if(!strcmp(v,"uppercase"))s->transform_text=TEXT_UPPER;
        else if(!strcmp(v,"lowercase"))s->transform_text=TEXT_LOWER;
        else if(!strcmp(v,"capitalize"))s->transform_text=TEXT_TITLE;
        else if(!strcmp(v,"none"))s->transform_text=TEXT_DEFAULT;
        return;
    }
    if(!strcmp(key,"letter-spacing")){
        s->letter_spacing=!strcmp(v,"normal")?0:CLAMP(length(v,s->font,ref,d,s->letter_spacing),-48.,256.);
        return;
    }
    if((g_str_has_prefix(key,"flex")||g_str_has_prefix(key,"align-")||
        word("order gap row-gap column-gap place-content justify-content",key))&&flex_property(d,n,key,v,ref))return;
    if(!strcmp(key,"font")){font_shorthand(d,n,v);return;}
    if(!strcmp(key,"font-kerning")){s->kerning_off=!strcmp(v,"none");return;}
    if(!strcmp(key,"font-feature-settings")&&strstr(v,"kern")){
        s->kerning_off=strstr(v,"off")||strstr(v," 0");return;
    }
    if(!strcmp(key,"list-style")||!strcmp(key,"list-style-type")){s->suppress_marker=word(v,"none");return;}
    if(!strcmp(key,"writing-mode")){
        s->vertical=word("vertical-rl vertical-lr",v);
        s->vertical_ltr=!strcmp(v,"vertical-lr");return;
    }
    if(!strcmp(key,"font-variant")||!strcmp(key,"font-variant-caps")){
        if(!strcmp(v,"small-caps"))s->smallcaps=TRUE;
        else if(!strcmp(v,"normal"))s->smallcaps=FALSE;
        return;
    }
    if(!strcmp(key,"text-indent")){s->indent=length(v,s->font,ref,d,s->indent);return;}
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
        const char *value=v;gboolean inherited=!strcmp(v,"inherit")&&n->parent;
        if(inherited){
            if(!n->parent->bg_current){s->bg=n->parent->style.bg;g_clear_pointer(&n->bg_current,g_free);return;}
            value=n->parent->bg_current;
        }
        if(!css_color(value,&s->color,&s->bg)){
            if(strcmp(key,"background"))return;
            char *a[12];int count=split(v,a,12),i;
            for(i=0;i<count;i++)if(css_color(a[i],&s->color,&s->bg))break;
            if(i==count)return;
            value=a[i];
        }
        g_clear_pointer(&n->bg_current,g_free);
        if(strstr(value,"currentcolor"))n->bg_current=g_strdup(value);
        return;
    }
    if(!strcmp(key,"display")){
        display_mode(n,v);
    }else if(!strcmp(key,"border-collapse")){
        s->border_collapse=!strcmp(v,"collapse");
    }else if(!strcmp(key,"outline")){
        Style temp={.font=s->font,.color=s->color};
        border(d,&temp,v,-1);s->outline=temp.border[T];s->outline_color=temp.edge[T];
    }else if(!strcmp(key,"float"))s->floated=word("left right",v);
    else if(!strcmp(key,"clear"))s->clear=word("left right both",v);
    else if(!strcmp(key,"visibility"))s->invisible=!strcmp(v,"hidden");
    else if(!strcmp(key,"overflow")){s->clip_only=!strcmp(v,"clip");s->clip=word("hidden auto scroll clip",v);}
    else if(!strcmp(key,"box-sizing"))s->border_box=!strcmp(v,"border-box");
    else if(word("width height inline-size block-size",key)){
        gboolean wide=*key=='w'||(*key=='i'&&!s->vertical)||(*key=='b'&&s->vertical);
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
    else if(!strcmp(key,"min-height")){
        s->auto_minheight=!strcmp(v,"auto");s->minheight=length(v,s->font,d->viewport_h,d,0);
    }
    else if(!strcmp(key,"max-width"))s->maxwidth=length(v,s->font,ref,d,50000);
    else if(!strcmp(key,"max-height"))s->maxheight=length(v,s->font,d->viewport_h,d,LILT_MAX_HEIGHT);
    else if(!strcmp(key,"border-radius"))s->radius=length(v,s->font,ref,d,0);
    else if(!strcmp(key,"font-size")){
        double sz=font_size(d,n,v);if(sz>=0)s->font=MIN(sz,256);
    }else if(!strcmp(key,"font-weight"))s->bold=word("bold bolder 600 700 800 900",v);
    else if(!strcmp(key,"font-style"))s->italic=!strcmp(v,"italic")||!strcmp(v,"oblique");
    else if(!strcmp(key,"line-height")){
        double line=font_line(d,v,s->font);if(line>=0){s->line=line;s->zero_line=!line&&strcmp(v,"normal");}
    }else if(!strcmp(key,"font-family")){
        font_family(s,v);
    }else if(!strcmp(key,"text-align"))s->center=!strcmp(v,"center");
    else if(!strcmp(key,"text-decoration"))s->underline=word(v,"underline");
    else if(!strcmp(key,"white-space")){
        s->pre=g_str_has_prefix(v,"pre");s->nowrap=!strcmp(v,"pre")||!strcmp(v,"nowrap");
    }else if(!strcmp(key,"margin"))box(d,s,s->margin,v,ref,-1);
    else if(!strcmp(key,"padding"))box(d,s,s->padding,v,ref,-1);
    else if(!strcmp(key,"border"))border(d,s,v,-1);
    else if(!strcmp(key,"border-width")){
        if(n->parent&&!strcmp(v,"inherit"))memcpy(s->border,n->parent->style.border,sizeof s->border);
        else box(d,s,s->border,v,ref,-1);
    }
    else if(!strcmp(key,"border-color")){
        char *cols[4];int count=split(v,cols,4);if(!count)return;
        int idx[]={0,count>1?1:0,count>2?2:0,count>3?3:count>1?1:0};
        for(int i=0;i<4;i++)color(cols[idx[i]],&s->edge[i]);
    }else if(!strcmp(key,"border-style")){
        char *tokens[4];int count=split(v,tokens,4);if(!count)return;
        int at[]={0,count>1?1:0,count>2?2:0,count>3?3:count>1?1:0};
        for(int i=0;i<4;i++){
            const char *st=tokens[at[i]];
            gboolean off=word("none hidden",st)||(!strcmp(st,"inherit")&&n->parent&&!n->parent->style.border[i]);
            s->border[i]=off?0:(s->border[i]?s->border[i]:3);
        }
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
            else if(!strcmp(p+len,"-style"))s->border[i]=word("none hidden",v)?0:(s->border[i]?s->border[i]:3);
            break;
        }
    }
}

static char *expand_vars(Document *d,Node *n,const char *input,int nesting){
    if(nesting>8||strlen(input)>8192||d->work>=3000000)return NULL;
    d->work+=strlen(input)/8+1;
    const char *it=input;
    if(!strstr(it,"var("))return g_strdup(input);
    GString *out=g_string_new(NULL);
    while(*it){
        if(out->len>8192||d->work>=3000000)goto invalid;
        if(*it=='\''||*it=='"'){
            char q=*it;g_string_append_c(out,*it++);
            while(*it&&*it!=q){
                if(*it=='\\'&&it[1])g_string_append_c(out,*it++);
                g_string_append_c(out,*it++);
            }
            if(*it)g_string_append_c(out,*it++);
        }else if(!strncmp(it,"var(",4)){
            const char *begin=it+4,*stop=begin,*comma=NULL;
            int depth=1;
            while(*stop&&depth){
                if(*stop=='(')depth++;else if(*stop==')')depth--;
                else if(*stop==','&&!comma&&depth==1)comma=stop;
                if(depth)stop++;
            }
            if(depth)goto invalid;
            char *name=g_strndup(begin,(size_t)((comma?comma:stop)-begin));g_strstrip(name);
            const char *value=NULL;
            if(g_str_has_prefix(name,"--")){
                for(Node *cursor=n;cursor&&!value;cursor=cursor->parent)
                    if(cursor->vars)value=g_hash_table_lookup(cursor->vars,name);
            }
            g_free(name);
            char *fallback=!value&&comma?g_strndup(comma+1,stop-comma-1):NULL;
            char *resolved=value||fallback?expand_vars(d,n,value?value:fallback,nesting+1):NULL;
            g_free(fallback);
            if(!resolved)goto invalid;
            g_string_append(out,resolved);g_free(resolved);it=stop+1;
        }else g_string_append_c(out,*it++);
    }
    if(out->len<=8192)return g_string_free(out,FALSE);
invalid:
    g_string_free(out,TRUE);return NULL;
}
static char *css_split_value(char *p){
    int quote=0,depth=0;
    for(;*p;p++){
        if(*p=='\\'&&p[1]){p++;continue;}
        if(quote){if(*p==quote)quote=0;}
        else if(*p=='"'||*p=='\'')quote=*p;
        else if(*p=='(')depth++;
        else if(*p==')'&&depth)depth--;
        else if(*p==';'&&!depth)return p;
    }
    return NULL;
}
static void declarations(Document *d,Node *n,const char *css,double ref,gboolean important,int phase){
    if(!*css||strlen(css)>16384)return;
    if(!phase&&!strstr(css,"--"))return;
    if(phase==1&&!strchr(css,'c')&&!strchr(css,'C'))return;
    if(important&&!strchr(css,'!'))return;
    d->work+=strlen(css)/8;
    char *s=g_strdup(css),*p=s;
    while(*p){
        char *next=css_split_value(p);if(next)*next++=0;
        char *colon=strchr(p,':');
        if(colon){
            *colon++=0;
            char *flag=strrchr(colon,'!');
            gboolean high=flag&&!g_ascii_strcasecmp(g_strstrip(flag+1),"important");
            if(high)*flag=0;
            if(high==important){
                char *key=g_strstrip(p),*val=g_strstrip(colon);
                if(!phase&&g_str_has_prefix(key,"--")&&strlen(key)<129&&strlen(val)<8192){
                    if(!n->vars)n->vars=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
                    if(g_hash_table_size(n->vars)<64)g_hash_table_replace(n->vars,g_strdup(key),g_strdup(val));
                }else if(phase&&*key&&*val&&!g_str_has_prefix(key,"--")&&
                         ((phase==1)==(!g_ascii_strcasecmp(key,"color")))){
                    for(char *a=key;*a;a++)*a=g_ascii_tolower(*a);
                    if(!strcmp(key,"content")&&n->name[0]==':'){
                        g_free(n->content);n->content=g_strdup(val);
                    }else{
                        char *expanded=strstr(val,"var(")?expand_vars(d,n,val,0):NULL;
                        if(expanded)val=g_strstrip(expanded);
                        for(char *a=val;*a;a++)*a=g_ascii_tolower(*a);
                        if(!strcmp(key,"color"))n->own_color=TRUE;
                        if(!strcmp(key,"font-size"))n->own_font=TRUE;
                        if(!strcmp(key,"font-family"))n->own_family=TRUE;
                        apply(d,n,key,val,ref);g_free(expanded);
                    }
                }
            }
        }
        if(!next)break;
        p=next;
    }
    g_free(s);
}
static void defaults(Document *d,Node *n,double ref){
    Style *s=&n->style;
    *s=(Style){.auto_minheight=TRUE,.shrink=1,.basis=-1,.align=FLEX_STRETCH,.lines=FLEX_STRETCH,.width=-1,.height=-1,.maxwidth=50000,.maxheight=LILT_MAX_HEIGHT,.font=16,.opacity=1,.color={0,0,0,1}};
    g_strlcpy(s->family,"Liberation Serif",sizeof s->family);
    if(n->parent){
        const Style *p=&n->parent->style;
        s->color=p->color;s->font=p->font;s->line=p->line;s->bold=p->bold;s->italic=p->italic;s->underline=p->underline;
        s->center=p->center;s->pre=p->pre;s->nowrap=p->nowrap;s->invisible=p->invisible;
        s->smallcaps=p->smallcaps;s->indent=p->indent;s->letter_spacing=p->letter_spacing;
        s->transform_text=p->transform_text;s->kerning_off=p->kerning_off;s->zero_line=p->zero_line;
        s->vertical=p->vertical;s->vertical_ltr=p->vertical_ltr;s->suppress_marker=p->suppress_marker;
        memcpy(s->family,p->family,sizeof s->family);
    }
    if(n->text)return;
    for(int i=0;i<4;i++)s->edge[i]=s->color;
    if(word("#document html body address section article aside blockquote div dl dd dt fieldset figure figcaption footer form header main nav ol p pre table tr ul summary details h1 h2 h3 h4 h5 h6 center",n->name))s->display=BLOCK;
    if(word("script style title meta link head template source track base object embed iframe svg canvas",n->name))s->display=HIDDEN;
    if(tag(n,"table")){
        display_mode(n,"table");
        double gap=length(attr(n,"cellspacing"),s->font,ref,d,2);
        s->spacing_x=s->spacing_y=MAX(gap,0);
    }
    if(tag(n,"tr"))display_mode(n,"table-row");
    if(tag(n,"thead")||tag(n,"tbody")||tag(n,"tfoot"))display_mode(n,"table-row-group");
    if(tag(n,"col"))display_mode(n,"table-column");
    if(tag(n,"colgroup"))display_mode(n,"table-column-group");
    if(tag(n,"caption"))display_mode(n,"table-caption");
    if(tag(n,"td")||tag(n,"th")){
        display_mode(n,"table-cell");
        Node *ancestor=n->parent;while(ancestor&&!tag(ancestor,"table"))ancestor=ancestor->parent;
        double pad=length(attr(ancestor,"cellpadding"),s->font,ref,d,1);fill(s->padding,MAX(pad,0));
    }
    if(tag(n,"body"))fill(s->margin,8);
    if(tag(n,"a")&&*attr(n,"href")){s->underline=TRUE;color("#0000ee",&s->color);}
    if(tag(n,"img")||(tag(n,"canvas")&&n->pix))s->display=IMAGE;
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
/* External DOM remains untouched: generated boxes belong to their host and
 * are rebuilt at style resolution. This keeps selectors, events and script
 * lookup independent of painted pseudo-elements. */
static Node *decoration(Document *d,Node *n,guint which,double ref){
    Node **slot=&n->pseudo[which-1];
    if(!*slot){
        if(d->pseudo_count>=4096){d->truncated=TRUE;return NULL;}
        d->pseudo_count++;
        *slot=g_new0(Node,1);
        (*slot)->name=g_strdup(which==1?"::before":which==2?"::after":which==3?"::first-letter":"::first-line");
        (*slot)->parent=n;
        defaults(d,*slot,ref);
    }
    return *slot;
}
static void cascade(Document *d,Node *n,Rule *rule,double ref,gboolean important,int phase){
    Node *target=rule->pseudo?decoration(d,n,rule->pseudo,ref):n;
    if(target)declarations(d,target,rule->body,ref,important,phase);
}
static void make_content(Document *d,Node *host,guint index,double ref){
    Node *n=host->pseudo[index];if(!n)return;
    Style *s=&n->style,*p=&host->style;
    if(!n->own_color)s->color=p->color;
    if(!n->own_font)s->font=p->font;
    if(!n->own_family)g_strlcpy(s->family,p->family,sizeof s->family);
    if(index>=2)return;
    if(!n->content||s->display==HIDDEN){s->display=HIDDEN;return;}
    char *literal=expand_vars(d,n,n->content,0);
    if(!literal){s->display=HIDDEN;return;}
    const char *it=literal;
    GString *buf=g_string_new(NULL);
    gboolean generated=FALSE;
    while(*it&&buf->len<8192){
        it=skip(it);
        if(*it=='\''||*it=='"'){
            char quote=*it++;
            while(*it&&*it!=quote&&buf->len<8192){
                if(*it=='\\'&&it[1]){
                    it++;
                    if(g_ascii_isxdigit(*it)){
                        gunichar code=0;
                        for(int i=0;i<6&&g_ascii_isxdigit(*it);i++)code=code*16+g_ascii_xdigit_value(*it++);
                        if(g_ascii_isspace(*it))it++;
                        g_string_append_unichar(buf,code&&g_unichar_validate(code)?code:0xfffd);
                        continue;
                    }
                }
                g_string_append_c(buf,*it++);
            }
            if(*it!=quote){generated=FALSE;break;}
            it++;generated=TRUE;
        }else if(!g_ascii_strncasecmp(it,"attr(",5)){
            const char *end=strchr(it+5,')');
            if(!end||end-it>128){generated=FALSE;break;}
            char *key=g_ascii_strdown(it+5,end-it-5);
            const char *value=attr(host,g_strstrip(key));g_free(key);
            if(strlen(value)>8192-buf->len){generated=FALSE;break;}
            g_string_append(buf,value);it=end+1;generated=TRUE;
        }else if(*it){generated=FALSE;break;}
    }
    if(generated&&d->generated_bytes+buf->len<=262144&&g_utf8_validate(buf->str,-1,NULL)){
        d->generated_bytes+=buf->len;
        if(buf->len){
            Node *leaf=g_new0(Node,1);leaf->name=g_strdup("#text");leaf->parent=n;
            leaf->text=g_strdup(buf->str);leaf->style=*s;n->first=n->last=leaf;
        }
        if(s->position>=ABSOLUTE_BOX||s->floated)s->display=BLOCK;
        n->w=MAX(0.,s->width>=0?s->width:ref-s->margin[L]-s->margin[R]-s->padding[L]-s->padding[R]-s->border[L]-s->border[R]);
    }else s->display=HIDDEN;
    g_string_free(buf,TRUE);g_free(literal);
}
#include "table.h"
#include "text.h"
void compute_styles(Document *d,int width,int height){
    d->pseudo_count=0;d->generated_bytes=0;
    for(guint i=0;i<d->nodes->len;i++)((Node*)g_ptr_array_index(d->nodes,i))->index=0;
    d->viewport_w=width;d->viewport_h=height;d->work=0;
    g_ptr_array_sort(d->rules,cmp_rule);
    for(guint i=0;i<d->rules->len;i++){
        Rule *r=g_ptr_array_index(d->rules,i);
        r->enabled=!r->expired&&media_enabled(d,r->media);
        if(r->owner&&r->enabled){
            Node *top=r->owner;while(top->parent)top=top->parent;
            r->enabled=top==d->root&&media_enabled(d,attr(r->owner,"media"));
        }
    }
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        double ref=n->parent?n->parent->w:width;
        clear_generated(n);defaults(d,n,ref);Style *s=&n->style;
        if(n->parent&&tag(n->parent,"template")){s->display=HIDDEN;continue;}
        if(!n->text && n->parent && d->work<3000000){
            Rule *selected[LILT_MAX_RULES];int count=0;
            for(guint j=0;j<d->rules->len&&d->work<3000000;j++){
                Rule *r=g_ptr_array_index(d->rules,j);
                if(r->enabled&&matches(d,n,r->selector))selected[count++]=r;
            }
            const char *inline_css=attr(n,"style");
            if(*inline_css&&!policy_inline(d,CSP_STYLE_ATTR,n,inline_css))inline_css="";
            /* A later custom property is visible to earlier var() references;
             * computed foreground color is similarly available to backgrounds. */
            for(int phase=0;phase<3&&d->work<3000000;phase++){
                for(int j=0;j<count;j++)cascade(d,n,selected[j],ref,FALSE,phase);
                declarations(d,n,inline_css,ref,FALSE,phase);
                /* !important reverses layer order, but not specificity. */
                for(int end=count;end;){
                    int begin=end-1;
                    while(begin&&selected[begin-1]->layer==selected[end-1]->layer)begin--;
                    for(int j=begin;j<end;j++)cascade(d,n,selected[j],ref,TRUE,phase);
                    end=begin;
                }
                declarations(d,n,inline_css,ref,TRUE,phase);
            }
        }
        if(d->work>=3000000)d->truncated=TRUE;
        Node *parent=n->parent;
        while(parent&&parent->style.contents)parent=parent->parent;
        if(parent&&parent->style.flex&&!n->text&&!s->contents&&s->position<ABSOLUTE_BOX){
            if(s->display==INLINE)s->display=BLOCK;
            s->floated=s->inline_box=FALSE;s->flow_root=TRUE;
        }
        s->measure_text=(n->parent&&n->parent->style.measure_text)||s->table_part==TABLE_BOX||s->inline_box||s->floated||s->flex;
        s->inline_ink=s->display==INLINE&&(n->own_color||(n->parent&&n->parent->style.inline_ink));
        if(s->contents){
            s->position=STATIC_BOX;s->floated=s->clip=s->clear=FALSE;s->bg.alpha=0;s->background_kind=0;
            s->width=-1;s->height=-1;s->minwidth=0;s->maxwidth=50000;
            fill(s->margin,0);fill(s->padding,0);fill(s->border,0);
        }
        if(s->table_part==TABLE_COLUMN||s->table_part==TABLE_COLUMNS||
           s->table_part==TABLE_ROW||s->table_part==TABLE_GROUP){
            fill(s->margin,0);fill(s->padding,0);
        }
        if(s->table_part==TABLE_CELL)fill(s->margin,0);
        if(s->table_part==TABLE_BOX&&s->border_collapse)s->spacing_x=s->spacing_y=0;
        if((s->position>=ABSOLUTE_BOX||s->floated)&&s->display==INLINE)s->display=BLOCK;
        double edge=s->padding[L]+s->padding[R]+s->border[L]+s->border[R];
        double w=s->width<0?ref-s->margin[L]-s->margin[R]-edge:s->width;
        w=MAX(s->minwidth,MIN(w,s->maxwidth));
        if(s->width>=0&&s->border_box)w-=edge;
        n->w=CLAMP(w,0,50000);
        for(guint k=0;k<G_N_ELEMENTS(n->pseudo);k++)if(n->pseudo[k])make_content(d,n,k,n->w);
    }
    /* Shape only shrink-to-fit runs, with a per-layout cap on font work. */
    PangoLayout *measurement=NULL;
    size_t measured_runs=0,measured_bytes=0;
    /* Determine preferred sizes bottom-up for shrink-to-fit boxes and tables. */
    for(guint i=d->nodes->len;i>0;i--){
        Node *n=g_ptr_array_index(d->nodes,i-1);Style *s=&n->style;
        if(s->display==HIDDEN)continue;
        double inner=0;
        if(n->text){
            const char *p=skip(n->text);
            if(*p&&s->measure_text&&measured_runs<512&&(measured_bytes+=strlen(p))<=65536){
                ++measured_runs;
                if(!measurement){
                    PangoContext *ctx=pango_font_map_create_context(pango_cairo_font_map_get_default());
                    measurement=pango_layout_new(ctx);g_object_unref(ctx);
                }
                PangoFontDescription *font=layout_font(s);
                pango_layout_set_font_description(measurement,font);
                pango_font_description_free(font);
                PangoAttrList *attrs=pango_attr_list_new();
                if(s->kerning_off)pango_attr_list_insert(attrs,pango_attr_font_features_new("kern=0"));
                if(s->letter_spacing)pango_attr_list_insert(attrs,pango_attr_letter_spacing_new((int)round(s->letter_spacing*PANGO_SCALE)));
                pango_layout_set_attributes(measurement,attrs);
                pango_attr_list_unref(attrs);
                char *value=transformed(p,s,TRUE);
                pango_layout_set_text(measurement,value?value:p,-1);g_free(value);
                int pixels=0;pango_layout_get_pixel_size(measurement,&pixels,NULL);
                inner=MIN(50000,pixels);
            }else if(*p)inner=MIN(50000,(double)g_utf8_strlen(p,-1)*s->font*.53);
        }
        gboolean row=s->table_part==TABLE_ROW,table=s->table_part==TABLE_BOX;
        if(table){
            s->padding[T]+=s->spacing_y;s->padding[B]+=s->spacing_y;
            s->padding[L]+=s->spacing_x;s->padding[R]+=s->spacing_x;
        }
        int cells=0;
        double line=0,extent=0,band=0,inline_preferred=s->display==INLINE?0:s->indent;
        gboolean seen_inline=FALSE;
        double cross=s->height>=0?s->height:(n->parent?n->parent->style.height:-1);
        for(Node *k=n->first;k;k=k->next){
            if(k->style.position>=ABSOLUTE_BOX)continue;
            if(k->style.display==HIDDEN)continue;
            if(s->flex&&!s->column){
                if(!k->text||*skip(k->text)){
                    if(cells++)inner+=s->col_gap;
                    inner+=k->intrinsic;
                }
            }else if(s->vertical&&k->style.inline_box){
                double h=MAX(0,k->style.height)+k->style.margin[T]+k->style.margin[B];
                if(cross>0&&line>0&&line+h>cross){extent+=band;line=band=0;}
                band=MAX(band,k->intrinsic);line+=h;inner=MAX(inner,extent+band);
            }else if(row&&k->style.contents)inner+=k->intrinsic;
            else if(row&&k->style.table_part==TABLE_CELL){
                if(cells++&&n->parent)inner+=n->parent->style.spacing_x;
                inner+=k->intrinsic;
            }else if(s->measure_text&&(k->style.display==INLINE||k->style.inline_box)){
                if(k->text&&s->pre&&strchr(k->text,'\n'))inline_preferred=0;
                if(k->style.inline_box&&seen_inline)inner=MAX(inner,k->intrinsic);
                if(k->style.inline_box||k->intrinsic>0)seen_inline=TRUE;
                inline_preferred+=k->intrinsic;inner=MAX(inner,inline_preferred);
            }else{inline_preferred=0;inner=MAX(inner,k->intrinsic);}
        }
        if(s->width<0&&(table||row||s->table_part==TABLE_CELL||s->position>=ABSOLUTE_BOX||s->inline_box||s->floated))
            n->w=CLAMP(inner,s->minwidth,s->maxwidth);
        n->intrinsic=MAX(s->minwidth,s->width>=0?n->w:inner)+s->margin[L]+s->margin[R]+s->padding[L]+s->padding[R]+s->border[L]+s->border[R];
        /* A table's specified width is a preferred size, not its minimum.
         * Preserve the unsized child demand before expanding its grid. */
        if(table){n->grid_min=inner;measure_grid(n);}
    }
    g_clear_object(&measurement);
}

