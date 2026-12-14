#ifndef LILT_DOM_DECLARATIONS_H
#define LILT_DOM_DECLARATIONS_H
/* Parse a single, bounded inline declaration block. Property name/value
 * pointers are borrowed from this parse, never retained across JS calls.
 * Replacement preserves source order; shorthand writes affect all edges. */
#define CSS_SLOT_MAX (INLINE_CSS/4+1)
typedef struct {const char *key,*val;unsigned high;} DeclItem;
typedef struct {unsigned count;char raw[INLINE_CSS],canonical[INLINE_CSS];DeclItem row[CSS_SLOT_MAX];} DeclBlock;
static JSValue css_delete;
static uint16_t css_indexed[NODES];
static const char *const edge_groups[][5]={
    {"margin","margin-top","margin-right","margin-bottom","margin-left"},
    {"padding","padding-top","padding-right","padding-bottom","padding-left"},
    {"border-width","border-top-width","border-right-width","border-bottom-width","border-left-width"},
    {"border-color","border-top-color","border-right-color","border-bottom-color","border-left-color"},
    {"border-style","border-top-style","border-right-style","border-bottom-style","border-left-style"}
};
static const char *const *decl_group(const char *s){
    for(unsigned i=0;i<sizeof edge_groups/sizeof *edge_groups;i++)if(!strcmp(s,edge_groups[i][0]))return edge_groups[i];
    return NULL;
}
static void lower_ascii(char *s){
    for(;*s;s++)if(*s>='A'&&*s<='Z')*s=(char)(*s+32);
}
static int decl_key(char *key,const char *s){
    size_t n=strlen(s);
    if(!n||n>128||strspn(s,"0123456789_abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-")!=n)return 0;
    memcpy(key,s,n+1);if(strncmp(key,"--",2))lower_ascii(key);return 1;
}
static int decl_recognized(const char *key){
    if(!strncmp(key,"--",2))return key[2]!=0;
    for(unsigned i=0;i<sizeof names/sizeof names[0];i++)if(!strcmp(key,names[i][1]))return 1;
    static const char *const extra[]={
        "word-spacing","font","font-variant","font-stretch","font-kerning","text-decoration-color","text-shadow",
        "flex","flex-grow","flex-shrink","flex-basis","flex-direction","flex-wrap","flex-flow","align-items",
        "justify-content","order","gap","column-gap","row-gap","align-content","align-self","z-index","clear",
        "transition","transition-duration","animation","background-image","background-size","background-position",
        "background-repeat","outline-color","outline-width","outline-style","outline-offset","user-select",
        "cursor","pointer-events","inset","list-style","list-style-type","direction","box-shadow","object-fit",
        "object-position","aspect-ratio","filter","vertical-align","counter-increment","min-inline-size",
        "inline-size","block-size","min-block-size","margin-inline","overflow-wrap","white-space","contain"
    };
    for(unsigned i=0;i<sizeof extra/sizeof *extra;i++)if(!strcmp(key,extra[i]))return 1;
    for(unsigned i=0;i<sizeof edge_groups/sizeof *edge_groups;i++)
        for(unsigned j=1;j<=4;j++)if(!strcmp(key,edge_groups[i][j]))return 1;
    return 0;
}
/* Legacy comma-separated RGB/HSL and hash colors; leave unsupported
 * functions (var(), color(), space-separated syntax) to the renderer. */
static unsigned css_octet(double x){
    return (unsigned)floor(fmax(0.,fmin(1.,x))*255.+.5);
}
static int css_hash(const char *s,uint32_t *out){
    size_t n=strlen(++s);
    if(n!=3&&n!=4&&n!=6&&n!=8)return -1;
    unsigned u=0;
    for(;*s;s++){
        int ch=tolower((unsigned char)*s);
        int v=ch>='0'&&ch<='9'?ch-'0':ch>='a'&&ch<='f'?ch-'a'+10:-1;
        if(v<0)return -1;
        u=n<5?(u<<8)|(unsigned)v*17u:(u<<4)|(unsigned)v;
    }
    *out=n==3||n==6?(u<<8)|255:u;return 1;
}
static int css_function_color(const char *s,uint32_t *out){
    if(*s=='#')return css_hash(s,out);
    int rgb=!strncasecmp(s,"rgb(",4)||!strncasecmp(s,"rgba(",5);
    if(!rgb&&strncasecmp(s,"hsl(",4)&&strncasecmp(s,"hsla(",5))return 0;
    if(!strchr(s,',')||strstr(s,"var(")||strstr(s,"calc("))return 0;
    MqInput q={strchr(s,'(')+1,0,{0}};
    double v[4]={0,0,0,1};unsigned mask=0;
    for(int i=0;i<4;i++){
        q.p=mq_skip(q.p);
        if(!mq_number(&q,v+i))return -1;
        if(!rgb&&!i){
            if(!strncasecmp(q.p,"deg",3))q.p+=3;
            else if(!strncasecmp(q.p,"turn",4)){v[i]*=360;q.p+=4;}
            else if(!strncasecmp(q.p,"rad",3)){v[i]*=57.29577951308232;q.p+=3;}
            else if(!strncasecmp(q.p,"grad",4)){v[i]*=.9;q.p+=4;}
        }else if(*q.p=='%'){mask|=1u<<i;v[i]/=100;q.p++;}
        else if(i<3)v[i]/=255;
        q.p=mq_skip(q.p);
        if(i>=2&&*q.p==')')break;
        if(i==3||*q.p!=',')return -1;
        q.p++;
    }
    if(*q.p!=')'||*mq_skip(q.p+1))return -1;
    if(rgb){
        if((mask&7)&&((mask&7)!=7))return -1;
    }else{
        if((mask&7)!=6)return -1;
        double h=fmod(v[0],360.)/30;if(h<0)h+=12;
        double sat=fmin(1.,fmax(0.,v[1])),l=fmin(1.,fmax(0.,v[2]));
        double a=sat*fmin(l,1.-l);
        for(int i=0;i<3;i++){
            double k=fmod(h+(i==1?8:i==2?4:0),12);
            v[i]=l-a*fmax(-1.,fmin(1.,fmin(k-3,9-k)));
        }
    }
    *out=(css_octet(v[0])<<24)|(css_octet(v[1])<<16)|(css_octet(v[2])<<8)|css_octet(v[3]);
    return 1;
}
static int decl_prepare(const char *key,char **v,char converted[64]){
    if(!strncmp(key,"--",2))return 1;
    if(!strcasecmp(*v,"undefined")||!strcasecmp(*v,"null"))return 0;
    if(!strcmp(key,"color")||!strcmp(key,"background-color")||!strcmp(key,"outline-color")){
        uint32_t rgba=0;int valid=css_function_color(*v,&rgba);
        if(valid<0)return 0;
        if(valid){css_color_text(converted,rgba);*v=converted;}
        else if(!strchr(*v,'('))lower_ascii(*v);
    }
    int size=!strcmp(key,"height")||!strcmp(key,"width")||!strcmp(key,"font-size")||
             !strcmp(key,"max-width")||!strcmp(key,"min-width")||!strcmp(key,"max-height")||!strcmp(key,"min-height")||
             !strncmp(key,"padding-",8);
    if(size||!strcmp(key,"left")||!strcmp(key,"right")||!strcmp(key,"top")||!strcmp(key,"bottom")||!strncmp(key,"margin-",7)){
        MqInput q={*v,0,{0}};double n;
        if(mq_number(&q,&n)){
            if(size&&n<0)return 0;
            if(!*q.p){
                if(n)return 0;
                memcpy(converted,"0px",4);*v=converted;
            }
        }
    }
    return 1;
}
static int decl_parts(char *s,char *part[4]){
    int n=0;
    while(*s){
        if(n>=4)return -1;
        int quote=0,depth=0;
        part[n++]=s;
        while(*s){
            if(*s=='\\'&&s[1]){s+=2;continue;}
            if(quote){if(*s==quote)quote=0;}
            else if(*s=='"'||*s=='\'')quote=*s;
            else if(*s=='(')depth++;
            else if(*s==')'){if(!depth)return -1;depth--;}
            else if(!depth&&mq_space(*s))break;
            s++;
        }
        if(depth||quote)return -1;
        while(*s&&mq_space(*s))*s++=0;
    }
    if(!n)return -1;
    for(int j=n;j<4;j++)part[j]=part[n==1?0:j-2];
    return n;
}
static int decl_put(DeclBlock *b,const char *key,const char *v,int high,int force){
    unsigned j=0;
    while(j<b->count&&strcmp(b->row[j].key,key))j++;
    if(!*v){
        if(j<b->count){b->count--;memmove(b->row+j,b->row+j+1,(b->count-j)*sizeof(DeclItem));}
        return 0;
    }
    if(j<b->count&&b->row[j].high&&!high&&!force)return 0;
    if(j==b->count){
        if(b->count>=CSS_SLOT_MAX)return -1;
        b->count++;
    }
    b->row[j]=(DeclItem){key,v,(unsigned)high};return 0;
}
static int decl_assign(DeclBlock *b,const char *key,char *v,int high,int force){
    const char *const *group=decl_group(key);
    if(!group)return decl_put(b,key,v,high,force);
    char *part[4]={v,v,v,v};
    if(*v&&decl_parts(v,part)<0)return 0;
    for(int k=0;k<4;k++)if(decl_put(b,group[k+1],part[k],high,force))return -1;
    return 0;
}
static int decl_parse(DeclBlock *b,const char *s){
    b->count=0;
    if(!s)return 0;
    size_t n=strlen(s);if(n>=sizeof b->raw)return -1;
    memcpy(b->raw,s,n+1);size_t used=0;
    for(char *p=b->raw;*p;){
        char *end=declaration_end(p),*next=end;if(*end){*end=0;next=end+1;}
        char *colon=strchr(p,':');
        if(colon){
            *colon=0;char *key=strip_css(p),*v=strip_css(colon+1);
            char *bang=strrchr(v,'!');
            int high=bang&&!strcasecmp(strip_css(bang+1),"important");
            if(high){*bang=0;v=strip_css(v);}
            if(strncmp(key,"--",2))lower_ascii(key);
            char converted[64];
            if(*key&&*v&&decl_prepare(key,&v,converted)){
                if(v==converted){
                    size_t bytes=strlen(converted)+1;
                    if(bytes>sizeof b->canonical-used)return -1;
                    v=memcpy(b->canonical+used,converted,bytes);used+=bytes;
                }
                if(decl_assign(b,key,v,high,0))return -1;
            }
        }
        p=next;
    }
    return 0;
}
static const DeclItem *decl_find(const DeclBlock *b,const char *key){
    for(unsigned j=0;j<b->count;j++)if(!strcmp(key,b->row[j].key))return b->row+j;
    return NULL;
}
static int decl_short(const DeclBlock *b,const char *const *group,char *out,int *high){
    const char *v[4];
    for(int k=0;k<4;k++){
        const DeclItem *r=decl_find(b,group[k+1]);
        if(!r||(k&&(int)r->high!=*high))return 0;
        *high=(int)r->high;v[k]=r->val;
    }
    int n=strcmp(v[1],v[3])?4:strcmp(v[0],v[2])?3:strcmp(v[0],v[1])?2:1;
    size_t used=0;
    for(int j=0;j<n;j++){
        int k=snprintf(out+used,INLINE_CSS-used,"%s%s",j?" ":"",v[j]);
        if(k<0||(size_t)k>=INLINE_CSS-used)return 0;
        used+=(size_t)k;
    }
    return 1;
}
static int decl_render(const DeclBlock *b,char *out){
    out[0]=0;
    for(unsigned i=0;i<b->count;i++){
        const DeclItem *r=b->row+i;
        int high=r->high;
        const char *key=r->key,*v=r->val;char tmp[INLINE_CSS];
        if(i+4<=b->count)for(unsigned j=0;j<sizeof edge_groups/sizeof *edge_groups;j++){
            const char *const *group=edge_groups[j];
            int k=0;while(k<4&&!strcmp(b->row[i+k].key,group[k+1]))k++;
            if(k==4&&decl_short(b,group,tmp,&high)){key=group[0];v=tmp;i+=3;break;}
            high=(int)r->high;
        }
        if(add_css_text(out,key,v,high?" !important":""))return -1;
    }
    return 0;
}
static JSValue decl_text(JSContext *c,int id,const char *v){
    DeclBlock b;char out[INLINE_CSS];
    if(decl_parse(&b,v)||decl_render(&b,out))return JS_ThrowRangeError(c,"CSS text budget exhausted");
    if(id<0)return JS_NewString(c,out);
    DomAttr *old=attr_lookup((unsigned)id,"","style");
    return write_attr(c,id,old,"","style",out)?JS_EXCEPTION:JS_UNDEFINED;
}
static int indexed_remove(JSContext *c,JSValueConst obj,unsigned j){
    JSValue k=JS_NewInt32(c,j);
    JSValueConst args[2]={obj,k};
    JSValue result=JS_Call(c,css_delete,JS_UNDEFINED,2,args);
    JS_FreeValue(c,k);
    if(JS_IsException(result))return -1;
    int ok=JS_ToBool(c,result);JS_FreeValue(c,result);
    if(!ok){JS_ThrowTypeError(c,"Index is not configurable");return -1;}
    return 0;
}
static int decl_refresh(JSContext *c,unsigned id,const char *raw){
    DeclBlock b;
    if(decl_parse(&b,raw)){JS_ThrowRangeError(c,"CSS declaration budget");return -1;}
    JSValue o=attr_styles[id];
    for(unsigned j=0;j<b.count;j++)
        if(JS_DefinePropertyValueUint32(c,o,j,JS_NewString(c,b.row[j].key),
                                      JS_PROP_CONFIGURABLE|JS_PROP_ENUMERABLE)<0)return -1;
    for(unsigned j=b.count;j<css_indexed[id];j++)if(indexed_remove(c,o,j))return -1;
    css_indexed[id]=(uint16_t)b.count;return 0;
}
static int decl_owner(JSValueConst self){
    for(unsigned i=0;i<page.count;i++)if(vm_same_object(self,attr_styles[i]))return (int)i;
    return -1;
}
static JSValue decl_reflect(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int op){
    int id=node_id(self);
    if(id<0||node_kind(page.nodes[id].name)!=1)return JS_ThrowTypeError(c,"Expected an element");
    if(!op)return JS_DupValue(c,attr_styles[id]);
    if(!argc)return JS_ThrowTypeError(c,"Expected an inline style");
    return attr_reflect(c,attr_styles[id],1,args,6);
}
#endif
