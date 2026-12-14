#ifndef LILT_DOM_SELECTOR_H
#define LILT_DOM_SELECTOR_H
/* Parse once; match from the rightmost compound. One immutable tree-order
 * snapshot per call, bounded parser/matcher depth and a combinator work cap.
 * Scope limits candidate enumeration, never matching of ancestor compounds. */
enum { SEL_MAX=128, SEL_ARG=320, SEL_DEPTH=8, SEL_FUEL=200000 };
enum { S_ANY,S_TAG,S_ID,S_CLASS,S_ATTR,S_SCOPE,S_ANCHOR,S_ROOT,S_EMPTY,S_FIRST,S_LAST,
       S_ONLY,S_NOT,S_IS,S_HAS,S_REQ,S_OPT,S_INVALID,S_VALID,S_ENABLED,S_DISABLED,S_CHECKED,
       S_FIRST_TYPE,S_LAST_TYPE,S_ONLY_TYPE,S_NTH,S_NTH_LAST,S_NTH_TYPE,S_NTH_LAST_TYPE };
typedef struct { int code,child,next,fold,a,b; char op,key[96],value[SEL_ARG]; } SelAtom;
typedef struct { int first,left,alternative; char rel; } SelPart;
typedef struct {
    SelAtom atoms[SEL_MAX];SelPart parts[SEL_MAX];
    int used,steps,scope,root,anchor,remaining;
    int parent[NODES],prev[NODES],next[NODES],first[NODES+1],last[NODES+1];
    unsigned order[NODES];int count;
    const char *p;
} Selector;
static int sel_skip(Selector *s){
    size_t n=strspn(s->p," \t\n\f\r");s->p+=n;return n!=0;
}
static int sel_ident(unsigned char ch){
    return isalnum(ch)||ch=='-'||ch=='_'||ch>=0x80;
}
static void ascii_lower(char *key){
    for(;*key;key++)if(*key>='A'&&*key<='Z')*key+=(char)('a'-'A');
}
static int sel_text(Selector *s,char *out,size_t cap,char quote){
    size_t i=0;
    while(*s->p){
        unsigned char ch=(unsigned char)*s->p;
        if(quote?ch==(unsigned char)quote:!sel_ident(ch)&&ch!='\\')break;
        s->p++;
        if(ch=='\\'){
            if(!*s->p||strchr("\r\n\f",*s->p))return 0;
            if(isxdigit((unsigned char)*s->p)){
                uint32_t cp=0;
                for(int k=0;k<6&&isxdigit((unsigned char)*s->p);k++){
                    unsigned char c=(unsigned char)*s->p++;cp=cp*16+(isdigit(c)?c-'0':tolower(c)-'a'+10);
                }
                if(isspace((unsigned char)*s->p))s->p++;
                if(!cp||cp>0x10ffff||(cp>=0xd800&&cp<=0xdfff))cp=0xfffd;
                if(cp<128)ch=(unsigned char)cp;
                else{
                    int width=cp<2048?2:cp<65536?3:4;if(i+width>=cap)return 0;
                    out[i++]=(char)((width==2?0xc0:width==3?0xe0:0xf0)|(cp>>(6*(width-1))));
                    for(int t=width-2;t>=0;t--)out[i++]=(char)(0x80|((cp>>(6*t))&63));
                    continue;
                }
            }else ch=(unsigned char)*s->p++;
        }else if(ch=='\r'||ch=='\n'||ch=='\f')return 0;
        if(i+1>=cap)return 0;
        out[i++]=(char)ch;
    }
    if(quote){if(*s->p!=quote)return 0;s->p++;}
    out[i]=0;return quote||i;
}
static int sel_attribute(Selector *s,SelAtom *a){
    sel_skip(s);
    if(!sel_text(s,a->key,sizeof a->key,0))return 0;
    ascii_lower(a->key);sel_skip(s);a->code=S_ATTR;
    if(*s->p==']'){s->p++;return 1;}
    if(!*s->p||!strchr("=~|^$*",*s->p))return 0;
    a->op=*s->p++;
    if(a->op!='='){if(*s->p!='=')return 0;s->p++;}
    sel_skip(s);char quote=*s->p=='\''||*s->p=='"'?*s->p++:0;
    if(!sel_text(s,a->value,sizeof a->value,quote))return 0;
    sel_skip(s);
    char flag=(char)tolower((unsigned char)*s->p);
    if(flag=='i'||flag=='s'){a->fold=flag=='i';s->p++;sel_skip(s);}
    if(*s->p!=']')return 0;
    s->p++;return 1;
}
static int sel_nth(Selector *s,SelAtom *a){
    char buf[40]={0};size_t n=0;
    while(*s->p&&*s->p!=')'){
        char c=*s->p++;if(isspace((unsigned char)c))continue;
        if(n+1>=sizeof buf)return 0;
        buf[n++]=(char)tolower((unsigned char)c);
    }
    if(!n||*s->p!=')')return 0;
    s->p++;
    if(!strcmp(buf,"odd")||!strcmp(buf,"even")){a->a=2;a->b=buf[0]=='o';return 1;}
    char *p=buf,*end=NULL;long v=0;
    if(*p=='n'||((*p=='-'||*p=='+')&&p[1]=='n')){
        v=*p=='-'?-1:1;end=p+(*p!='n');
    }else{v=strtol(p,&end,10);if(end==p||v< -100000||v>100000)return 0;}
    if(!*end){a->b=(int)v;return 1;}
    if(*end!='n')return 0;
    a->a=(int)v;p=end+1;if(!*p)return 1;
    if(*p!='+'&&*p!='-')return 0;
    v=strtol(p,&end,10);if(*end||p==end||v< -100000||v>100000)return 0;
    a->b=(int)v;return 1;
}
static int sel_list(Selector *s,int depth,int relative,int has);
static int sel_pseudo(Selector *s,SelAtom *a,int depth,int has){
    if(!sel_text(s,a->key,sizeof a->key,0))return 0;
    ascii_lower(a->key);
    static const struct {const char *name;int k;} supported[]={
        {"scope",S_SCOPE},{"root",S_ROOT},{"empty",S_EMPTY},{"first-child",S_FIRST},{"last-child",S_LAST},
        {"only-child",S_ONLY},{"not",S_NOT},{"where",S_IS},{"is",S_IS},{"has",S_HAS},
        {"required",S_REQ},{"optional",S_OPT},{"invalid",S_INVALID},{"valid",S_VALID},
        {"enabled",S_ENABLED},{"disabled",S_DISABLED},{"checked",S_CHECKED},
        {"first-of-type",S_FIRST_TYPE},{"last-of-type",S_LAST_TYPE},{"only-of-type",S_ONLY_TYPE},
        {"nth-child",S_NTH},{"nth-last-child",S_NTH_LAST},{"nth-of-type",S_NTH_TYPE},{"nth-last-of-type",S_NTH_LAST_TYPE}
    };
    for(unsigned i=0;i<sizeof supported/sizeof *supported;i++)if(!strcmp(a->key,supported[i].name)){
        a->code=supported[i].k;
        if(a->code>=S_NTH){if(*s->p!='(')return 0;s->p++;return sel_nth(s,a);}
        if(a->code!=S_NOT&&a->code!=S_IS&&a->code!=S_HAS)return 1;
        if(*s->p!='('||(has&&a->code==S_HAS))return 0;
        s->p++;a->child=sel_list(s,depth+1,a->code==S_HAS,has||a->code==S_HAS);
        if(a->child<0||*s->p!=')')return 0;
        s->p++;return 1;
    }
    return 0;
}
static int sel_part(Selector *s,int left,char rel){
    if(s->steps>=SEL_MAX)return -1;
    int part=s->steps++;s->parts[part]=(SelPart){.first=-1,.left=left,.alternative=-1,.rel=rel};
    return part;
}
static int sel_list(Selector *s,int depth,int relative,int has){
    if(depth>SEL_DEPTH)return -1;
    int list=-1;
    for(;;){
        sel_skip(s);int left=-1;char rel=0;
        if(relative){
            left=sel_part(s,-1,0);if(left<0||s->used>=SEL_MAX)return -1;
            s->parts[left].first=s->used;s->atoms[s->used++]=(SelAtom){.code=S_ANCHOR,.next=-1};
            rel=*s->p&&strchr(">+~",*s->p)?*s->p++:' ';sel_skip(s);
        }
        for(;;){
            int idx=sel_part(s,left,rel);if(idx<0)return -1;
            SelPart *part=s->parts+idx;
            while(*s->p&&!strchr(" \r\n\t\f,)>+~",*s->p)){
                if(s->used>=SEL_MAX)return -1;
                int j=s->used++;SelAtom *a=s->atoms+j;
                a->next=part->first;part->first=j;
                char op=*s->p++;
                if(op=='#'||op=='.'){
                    a->code=op=='#'?S_ID:S_CLASS;
                    if(!sel_text(s,a->value,sizeof a->value,0))return -1;
                }else if(op=='['){if(!sel_attribute(s,a))return -1;}
                else if(op==':'){if(!sel_pseudo(s,a,depth,has))return -1;}
                else if(a->next!=-1)return -1;
                else if(op=='*')a->code=S_ANY;
                else{
                    s->p--;a->code=S_TAG;
                    if(isdigit((unsigned char)*s->p)||!sel_text(s,a->key,sizeof a->key,0))return -1;
                    ascii_lower(a->key);
                }
            }
            if(part->first==-1)return -1;
            left=idx;int space=sel_skip(s);
            if(!*s->p||*s->p==','||*s->p==')')break;
            if(strchr(">+~",*s->p)){rel=*s->p++;sel_skip(s);}
            else if(space)rel=' ';
            else return -1;
        }
        s->parts[left].alternative=list;list=left;
        if(*s->p!=',')return list;
        s->p++;
    }
}
static int sel_matches_attribute(const char *value,const SelAtom *a){
    if(!value)return 0;
    if(!a->op)return 1;
    const char *v=a->value;size_t n=strlen(v),m=strlen(value);
    int (*cmp)(const char*,const char*,size_t)=a->fold?strncasecmp:strncmp;
    if(a->op=='=')return m==n&&!cmp(value,v,n);
    if(a->op=='|')return m>=n&&!cmp(value,v,n)&&(m==n||value[n]=='-');
    if(!n||m<n)return 0;
    if(a->op=='^')return !cmp(value,v,n);
    if(a->op=='$')return !cmp(value+m-n,v,n);
    if(a->op=='*')return a->fold?strcasestr(value,v)!=NULL:strstr(value,v)!=NULL;
    if(a->op=='~'){
        while(*value){
            value+=strspn(value," \t\r\n\f");size_t len=strcspn(value," \t\r\n\f");
            if(len==n&&!cmp(value,v,n))return 1;
            value+=len;
        }
    }
    return 0;
}
static int sel_form_field(int i){
    const char *tag=page.nodes[i].name;
    if(!strcmp(tag,"input")){
        const char *type=attr_value(i,"type");
        if(type&&(!strcasecmp(type,"hidden")||!strcasecmp(type,"button")||!strcasecmp(type,"reset")||
                  !strcasecmp(type,"submit")||!strcasecmp(type,"image")))return 0;
        return 1;
    }
    return !strcmp(tag,"select")||!strcmp(tag,"textarea");
}
static int sel_disabled(Selector *s,int i){
    if(attr_value(i,"disabled"))return 1;
    for(int p=s->parent[i];p>=0;p=s->parent[p])if(!strcmp(page.nodes[p].name,"fieldset")&&attr_value(p,"disabled"))return 1;
    return 0;
}
static int sel_invalid(Selector *s,int i){
    const char *tag=page.nodes[i].name;
    if(!strcmp(tag,"form")||!strcmp(tag,"fieldset")){
        for(int j=0;j<s->count;j++){
            int n=(int)s->order[j];
            if(sel_form_field(n)&&descendant(n,i)&&sel_invalid(s,n))return 1;
        }
        return 0;
    }
    if(!sel_form_field(i)||!attr_value(i,"required")||attr_value(i,"readonly")||sel_disabled(s,i))return 0;
    if(!strcmp(tag,"select")){
        int first=-1,chosen=-1;
        for(int j=0;j<s->count;j++){
            int n=(int)s->order[j];
            if(!strcmp(page.nodes[n].name,"option")&&descendant(n,i)){
                if(first==-1)first=n;
                if(attr_value(n,"selected"))chosen=n;
            }
        }
        if(chosen<0)chosen=attr_value(i,"multiple")?-1:first;
        if(chosen<0)return 1;
        const char *v=attr_value(chosen,"value");
        return chosen==first&&s->parent[first]==i&&!attr_value(i,"multiple")&&!(v?*v:*page.nodes[chosen].text);
    }
    if(!strcmp(tag,"textarea"))return !*page.nodes[i].text;
    const char *t=attr_value(i,"type"),*v=attr_value(i,"value");
    if(t&&(!strcasecmp(t,"checkbox")||!strcasecmp(t,"radio")))return !attr_value(i,"checked");
    return !v||!*v;
}
static int sel_collect(Selector *s,int i,int depth){
    if(depth>NODES||s->count>=NODES)return 0;
    s->order[s->count++]=(unsigned)i;
    for(int j=s->first[i];j>=0;j=s->next[j])if(!sel_collect(s,j,depth+1))return 0;
    return 1;
}
static int sel_tree(Selector *s,int root){
    s->root=root;s->scope=root;s->anchor=-1;s->remaining=SEL_FUEL;
    for(int i=0;i<=NODES;i++)s->first[i]=s->last[i]=-1;
    for(unsigned i=0;i<page.count;i++){
        JNode *n=&page.nodes[i];
        int p=n->parent<page.count?(int)n->parent:NODES;
        s->parent[i]=p==NODES?-1:p;s->prev[i]=s->next[i]=-1;
        if(n->name[0]=='#'||n->parent==DETACHED)continue;
        int j=s->last[p];
        while(j>=0&&page.nodes[j].order>n->order)j=s->prev[j];
        int next=j<0?s->first[p]:s->next[j];
        if(next>=0)s->prev[next]=(int)i;else s->last[p]=(int)i;
        if(j<0)s->first[p]=(int)i;else s->next[j]=(int)i;
        s->prev[i]=j;s->next[i]=next;
    }
    if(root<0){
        s->scope=s->first[NODES];
        for(int j=s->root=s->first[NODES];j>=0;j=s->next[j])if(!sel_collect(s,j,0))return 0;
    }else{
        int top=root;
        while(s->parent[top]>=0)top=s->parent[top];
        if(!sel_collect(s,top,0))return 0;
    }
    return 1;
}
static int sel_any(Selector *s,int idx,int i);
static int sel_atom_matches(Selector *s,const SelAtom *a,int i){
    const char *v,*tag=page.nodes[i].name;
    if(*tag=='#'&&a->code!=S_SCOPE&&a->code!=S_ANCHOR)return 0;
    switch(a->code){
        case S_ANY:return 1;
        case S_ANCHOR:return i==s->anchor;
        case S_SCOPE:return i==s->scope;
        case S_ROOT:return page.nodes[i].parent==ORIGINAL_ROOT;
        case S_EMPTY:
            if(s->first[i]>=0||*page.nodes[i].text)return 0;
            for(unsigned j=0;j<page.count;j++)if(page.nodes[j].parent==(unsigned)i&&*page.nodes[j].text)return 0;
            return 1;
        case S_TAG:return !strcmp(tag,a->key);
        case S_ID:v=attr_value(i,"id");return v&&!strcmp(v,a->value);
        case S_CLASS:v=attr_value(i,"class");return v&&has_class(v,a->value);
        case S_ATTR:return sel_matches_attribute(attr_value(i,a->key),a);
        case S_FIRST:return s->prev[i]<0;
        case S_LAST:return s->next[i]<0;
        case S_ONLY:return s->prev[i]<0&&s->next[i]<0;
        case S_NOT:return !sel_any(s,a->child,i);
        case S_IS:return sel_any(s,a->child,i);
        case S_HAS:{
            int found=0,anchor=s->anchor;s->anchor=i;
            for(int j=0;j<s->count&&s->remaining>0&&!found;j++)found=sel_any(s,a->child,(int)s->order[j]);
            s->anchor=anchor;return found;
        }
        case S_REQ:case S_OPT:return sel_form_field(i)&&((attr_value(i,"required")!=NULL)==(a->code==S_REQ));
        case S_INVALID:case S_VALID:
            return (sel_form_field(i)||!strcmp(tag,"form")||!strcmp(tag,"fieldset"))&&
                   (sel_invalid(s,i)==(a->code==S_INVALID));
        case S_DISABLED:case S_ENABLED:
            return (sel_form_field(i)||!strcmp(tag,"input")||!strcmp(tag,"button")||!strcmp(tag,"fieldset")||
                    !strcmp(tag,"option")||!strcmp(tag,"optgroup"))&&(sel_disabled(s,i)==(a->code==S_DISABLED));
        case S_CHECKED:return (!strcmp(tag,"input")&&attr_value(i,"checked"))||
                              (!strcmp(tag,"option")&&attr_value(i,"selected"));
        case S_FIRST_TYPE:case S_LAST_TYPE:case S_ONLY_TYPE:
            if(a->code!=S_LAST_TYPE)for(int j=s->prev[i];j>=0;j=s->prev[j])if(!strcmp(tag,page.nodes[j].name))return 0;
            if(a->code!=S_FIRST_TYPE)for(int j=s->next[i];j>=0;j=s->next[j])if(!strcmp(tag,page.nodes[j].name))return 0;
            return 1;
        case S_NTH:case S_NTH_LAST:case S_NTH_TYPE:case S_NTH_LAST_TYPE:{
            int pos=1,*link=a->code==S_NTH_LAST||a->code==S_NTH_LAST_TYPE?s->next:s->prev;
            for(int j=link[i];j>=0;j=link[j])if(a->code<S_NTH_TYPE||!strcmp(tag,page.nodes[j].name))pos++;
            int delta=pos-a->b;return a->a?delta%a->a==0&&delta/a->a>=0:delta==0;
        }
    }
    return 0;
}
static int sel_match(Selector *s,int idx,int i){
    if(i<0||s->remaining<=0)return 0;
    const SelPart *part=s->parts+idx;
    for(int j=part->first;j>=0;j=s->atoms[j].next){
        if(--s->remaining<=0||!sel_atom_matches(s,s->atoms+j,i))return 0;
    }
    if(part->left<0)return 1;
    if(part->rel=='>')return sel_match(s,part->left,s->parent[i]);
    if(part->rel=='+')return sel_match(s,part->left,s->prev[i]);
    int *link=part->rel=='~'?s->prev:s->parent;
    for(int j=link[i];j>=0&&s->remaining>0;j=link[j])if(sel_match(s,part->left,j))return 1;
    return 0;
}
static int sel_any(Selector *s,int idx,int i){
    for(int k=idx;k>=0&&s->remaining>0;k=s->parts[k].alternative)if(sel_match(s,k,i))return 1;
    return 0;
}
static int sel_classes(const char *s,const char *names){
    if(!s)return 0;
    int any=0;
    while(*names){
        names+=strspn(names," \t\r\n\f");size_t n=strcspn(names," \t\r\n\f");if(!n)break;
        char token[256];if(n>=sizeof token)return 0;
        memcpy(token,names,n);token[n]=0;if(!has_class(s,token))return 0;
        names+=n;any=1;
    }
    return any;
}
static JSValue find_node(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    if(argc<1)return JS_ThrowTypeError(c,"Expected a selector");
    int root=node_id(self),all=mode>=2&&mode<=4;
    if(root<0&&!identical(self,ev_doc))return JS_ThrowTypeError(c,"Not a query context");
    size_t size=0;const char *q=JS_ToCStringLen(c,&size,argv[0]);
    if(!q)return JS_EXCEPTION;
    Selector *s=calloc(1,sizeof *s);JSValue out=JS_NULL;
    if(!s||size>4096||memchr(q,0,size)||!sel_tree(s,root)){
        out=JS_ThrowRangeError(c,"Selector budget exceeded");goto done;
    }
    int list=-1;
    if(mode==1||mode==2||mode>=5){
        s->p=q;list=sel_list(s,0,0,0);
        if(list<0||*s->p){out=throw_dom(c,"SyntaxError","Invalid or unsupported selector");goto done;}
    }
    if(mode==5)out=JS_NewBool(c,sel_any(s,list,root));
    else if(mode==6){
        for(int i=root;i>=0&&*page.nodes[i].name!='#';i=s->parent[i])if(sel_any(s,list,i)){out=JS_DupValue(c,elements[i]);break;}
    }else{
        if(all)out=JS_NewArray(c);
        unsigned matched=0;
        for(int j=0;j<s->count&&s->remaining>0;j++){
            unsigned i=s->order[j];
            if(root>=0&&!descendant(i,(unsigned)root))continue;
            const char *id=attr_value(i,"id");
            int ok=mode==0?*q&&id&&!strcmp(q,id):
                   mode==3?!strcasecmp(q,page.nodes[i].name)||!strcmp(q,"*"):
                   mode==4?sel_classes(attr_value(i,"class"),q):sel_any(s,list,i);
            if(!ok)continue;
            if(!all){out=JS_DupValue(c,elements[i]);break;}
            if(JS_SetPropertyUint32(c,out,matched++,JS_DupValue(c,elements[i]))<0){JS_FreeValue(c,out);out=JS_EXCEPTION;break;}
        }
    }
    if(s->remaining<=0){JS_FreeValue(c,out);out=JS_ThrowRangeError(c,"Selector work budget exceeded");}
done:
    free(s);JS_FreeCString(c,q);return out;
}
static void selectors(JSContext *c,JSValue o,int document){
    static const char *keys[]={"getElementById","querySelector","querySelectorAll","getElementsByTagName",
                               "getElementsByClassName","matches","closest"};
    for(int i=document?0:1;i<(document?5:7);i++)method(c,o,keys[i],find_node,1,i);
}
#endif
