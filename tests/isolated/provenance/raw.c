/* An independent, confined lexical witness. No Lilt DOM, evaluator, socket
 * or output string. This recognizer deliberately admits only an unambiguous
 * HTML subset; it does not attempt correction or implicit close rules. */
#define _GNU_SOURCE
#define main unused_observer_main
#include "tests/observer/main.c"
#undef main
#include "scope.h"
#include "src/typed_policy.h"
#if defined(LILT_TEST_NETWORK) || defined(LILT_BUNDLE_FRAME) || defined(LILT_BOOTSTRAP_SESSION)
#error isolated lexical witness only
#endif
typedef struct {const char *s; size_t length;} Span;
typedef struct {Span k,v;} Field;
typedef struct {Span name;uint32_t start;} Parent;
static Catalog result;
static Parent stack[192];
static unsigned depth;
static const char *policies[TX_FIELDS];
static const char *ws(const char *s){return s+strspn(s," \n\r\t\f");}
static int is(Span a,const char *s){
    return a.length==strlen(s)&&!g_ascii_strncasecmp(a.s,s,a.length);
}
static int same(Span a,Span b){
    return a.length==b.length&&!g_ascii_strncasecmp(a.s,b.s,a.length);
}
static int key(unsigned char c){
    return g_ascii_isalnum(c)||c=='-'||c=='_'||c=='.'||c==':';
}
static char *take(Span v){return v.length?g_strndup(v.s,v.length):g_strdup("");}
static int scan(const char **cursor,Field *fields,unsigned *count){
    const char *p=*cursor;
    *count=0;
    while(*p&&*p!='>'){
        const char *q=ws(p);
        if(p==q)return 0;
        p=q;
        if(*p=='>')break;
        if(*count>=64||!key(*p))return 0;
        for(;key(*p);p++);
        Span name={q,(size_t)(p-q)};
        if(name.length>80||(name.length>=2&&!g_ascii_strncasecmp(q,"on",2)))return 0;
        for(unsigned i=0;i<*count;i++)if(same(name,fields[i].k))return 0;
        q=ws(p);
        Span value={0};
        if(*q=='='){
            q=ws(q+1);
            if(*q!='"'&&*q!='\'')return 0;
            char mark=*q++;
            p=q;
            while(*p&&*p!=mark){
                if(*p=='<'||*p=='>'||*p=='&'||*p=='\r'||*p=='\n')return 0;
                p++;
            }
            if(*p!=mark)return 0;
            value=(Span){q,(size_t)(p-q)};p++;
        }
        fields[(*count)++]=(Field){name,value};
    }
    if(*p!='>'||p-*cursor>4096)return 0;
    *cursor=p+1;return 1;
}
static unsigned witness(const char *body,const char *start,const char *after,const char *stop,
                        const Field *fields,unsigned count){
    result.first=result.slots+1;
    if(!depth||result.slots>=TX_ROWS)return TX_BUDGET;
    Span type={0},nonce={0},src={0};
    int async=0,defer=0,integrity=0,cross=0;
    for(unsigned i=0;i<count;i++){
        Span k=fields[i].k,v=fields[i].v;
        if(is(k,"async")||is(k,"defer")){
            if(v.s)return TX_SOURCE;
            async|=is(k,"async");defer|=is(k,"defer");
        }else if(!v.s)return TX_SOURCE;
        else if(is(k,"nonce"))nonce=v;
        else if(is(k,"type"))type=v;
        else if(is(k,"src"))src=v;
        else if(is(k,"crossorigin")){if(!is(v,"anonymous"))return TX_SOURCE;cross=1;}
        else if(is(k,"integrity")){if(!v.length||v.length>=192)return TX_SOURCE;integrity=1;}
        else if(!is(k,"id")||v.length>=128)return TX_SOURCE;
    }
    unsigned role=SLOT_INLINE;
    int data=is(type,"application/json")||is(type,"application/ld+json");
    if(data){
        if(src.s||nonce.s)return TX_SOURCE;
        role=SLOT_DATA; result.states++;
    }else{
        if(type.length&&!is(type,"text/javascript")&&!is(type,"application/javascript"))return TX_SOURCE;
        g_autofree char *grant=take(nonce);
        TTProfile profile;
        if(!tt_compile(&profile,policies,result.fields+result.meta,grant)||!profile.required)return TX_POLICY;
        if(result.layers&&result.layers!=profile.layers)return TX_POLICY;
        result.layers=profile.layers;
    }
    if(src.s){
        g_autofree char *path=take(src);
        if(!integrity||!test_route(path)||after!=stop||(async&&defer))return TX_SOURCE;
        if(++result.assets>TX_LIMIT)return TX_BUDGET;
        role=async?SLOT_ASYNC:defer?SLOT_DEFER:SLOT_UNIT;
    }else{
        if(after==stop||async||defer||integrity||cross)return TX_SOURCE;
        result.known+=(unsigned)(stop-after)+1;
    }
    unsigned owner=stack[depth-1].start;
    result.map[result.slots]=(Original){result.first,(unsigned)(start-body),(unsigned)(after-body),
        (unsigned)(stop-body),owner,role,src.s?(unsigned)(src.s-body):0,(unsigned)src.length};
    result.slots++;result.first=0;
    return TX_OK;
}
static unsigned walk(const Record *page){
    const char *body=page->body,*p=body;
    result.fields=page->count;
    memcpy(policies,page->fields,page->count*sizeof *policies);
    int html=0,head=0,main_body=0;
    while(*p){
        if(*p!='<'){p++;continue;}
        const char *open=p++;
        if(!strncmp(p,"!--",3)){
            p=strstr(p+3,"-->");if(!p)return TX_FORMAT;p+=3;continue;
        }
        if(open==body&&!g_ascii_strncasecmp(p,"!doctype html>",14)){p+=14;continue;}
        int close=*p=='/';p+=close;
        const char *start=p;
        while(key(*p))p++;
        Span name={start,(size_t)(p-start)};
        if(!name.length||name.length>80)return TX_FORMAT;
        if(close){
            p=ws(p);
            if(!depth||!same(name,stack[depth-1].name)||*p!='>')return TX_FORMAT;
            depth--;p++;continue;
        }
        Field fields[64];unsigned count;
        if(!scan(&p,fields,&count))return TX_FORMAT;
        unsigned parent=(unsigned)(open-body);
        if(is(name,"html")){
            if(depth||html++)return TX_FORMAT;
        }else if(is(name,"head")){
            if(depth!=1||!is(stack[0].name,"html")||head++||main_body)return TX_FORMAT;
            parent=UINT32_MAX;
        }else if(is(name,"body")){
            if(depth!=1||!is(stack[0].name,"html")||main_body++)return TX_FORMAT;
            parent=UINT32_MAX-1;
        }else if(depth<2||is(name,"base")||is(name,"template")||is(name,"noscript")||
                 is(name,"iframe")||is(name,"object")||is(name,"svg")||is(name,"math"))return TX_FORMAT;
        if(is(name,"meta")){
            Span kind={0},value={0};
            for(unsigned i=0;i<count;i++){
                if(is(fields[i].k,"http-equiv"))kind=fields[i].v;
                if(is(fields[i].k,"content"))value=fields[i].v;
            }
            if(is(kind,"refresh"))return TX_FORMAT;
            if(is(kind,"content-security-policy")){
                if(!is(stack[depth-1].name,"head")||result.slots||!value.length||
                   result.fields+result.meta>=TX_FIELDS)return TX_POLICY;
                policies[result.fields+result.meta++]=take(value);
            }
            continue;
        }
        if(is(name,"br")||is(name,"link")||is(name,"img")||is(name,"input")||
           is(name,"hr")||is(name,"source")||is(name,"wbr"))continue;
        if(is(name,"script")||is(name,"style")||is(name,"title")||is(name,"textarea")){
            g_autofree char *tag=take(name);
            g_autofree char *end=g_strdup_printf("</%s>",tag);
            const char *stop=strcasestr(p,end);
            if(!stop)return TX_FORMAT;
            if(is(name,"script")){
                unsigned code=witness(body,open,p,stop,fields,count);
                if(code)return code;
            }
            p=stop+strlen(end);continue;
        }
        if(depth>=G_N_ELEMENTS(stack))return TX_BUDGET;
        stack[depth++]=(Parent){name,parent};
    }
    return depth||!main_body||!html||!head||!result.assets||!result.layers?TX_FORMAT:TX_OK;
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 3;
    uint32_t hello[]={TX_MAGIC+2,TX_PROGRAM,TX_MAX,sizeof result},n,ready=TX_MAGIC+1;
    Challenge c;
    if(transfer(hello,sizeof hello,1)||transfer(&c,sizeof c,0)||!live_challenge(&c)||
       transfer(&ready,sizeof ready,1)||transfer(&n,sizeof n,0)||!n||n>TX_MAX)return 4;
    g_autofree unsigned char *raw=g_malloc(n);
    unsigned char extra;
    if(transfer(raw,n,0)||read(0,&extra,1)||!live_challenge(&c))return 5;
    Record page={0};
    result.status=decode(raw,n,&c.txn,0,&page)?walk(&page):TX_RECEIPT;
    for(unsigned i=0;i<result.meta;i++)g_free((char *)policies[result.fields+i]);
    release(&page);
    if(result.status){
        unsigned first=result.first,status=result.status;
        memset(&result,0,sizeof result);result.status=status;result.first=first;
    }
    return !live_challenge(&c)||transfer(&result,sizeof result,1)?6:0;
}
