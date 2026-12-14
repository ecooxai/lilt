/* No runtime or JS library. Source is borrowed only inside the restricted
 * transient process. Inspect the external scripts scheduled up to the
 * first observed failure, never embedded data or records from a profile.
 * The analyzer handles a small lexical subset, not dynamic call targets.
 * "bound" below means a syntactic relationship only, not proof of flow. */
#if !defined(LILT_BUNDLE_FRAME) || defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER) || defined(LILT_SCAN_FRAME) || defined(LILT_PINNED_PAINT)
#error incompatible inventory target
#endif
#include "src/url_core.h"
enum { EARLIER=1, CURRENT=2, MEMBER=4, BINDING=8, TARGET_STEP=7, MAX_LEXEMES=130000 };
static const char *const labels[]={
#include "vocabulary.inc"
};
_Static_assert(G_N_ELEMENTS(labels)==120,"inventory vocabulary");
typedef struct {const char *v;unsigned short n;unsigned char kind,label;} Lexeme;
typedef struct {unsigned names[15],bare,external,here;} Inventory;
_Static_assert(offsetof(ObserverResult,issue_index)+sizeof(((Inventory*)0)->names)==sizeof(ObserverResult),
               "inventory result width");
enum { WORD=1,QUOTED=2,OPAQUE=3 };
static int ascii_name(char x){return g_ascii_isalnum(x)||x=='_'||x=='$';}
static int same_word(Lexeme a,Lexeme b){
    return a.kind==WORD&&b.kind==WORD&&a.n&&a.n==b.n&&!memcmp(a.v,b.v,a.n);
}
static int text_is(Lexeme a,const char *text){
    return a.n&&strlen(text)==a.n&&!memcmp(a.v,text,a.n);
}
static unsigned label_for(const char *p,size_t n){
    if(!n||n>40)return 0;
    unsigned lo=0,hi=G_N_ELEMENTS(labels);
    while(lo<hi){
        unsigned k=(lo+hi)/2;size_t m=strlen(labels[k]);
        int d=memcmp(p,labels[k],MIN(m,n));
        if(!d&&m==n)return k+1;
        if(d<0||(!d&&n<m))hi=k;
        else lo=k+1;
    }
    return 0;
}
static void record_bit(Inventory *r,unsigned id,unsigned bit){
    if(id>0&&id<=G_N_ELEMENTS(labels)){
        id--;r->names[id/8]|=bit<<(4*(id%8));
    }
}
/* String and template contents are opaque except an entire simple
 * literal member key. Skip comments. Regexes and scoping are deliberately
 * not interpreted. No execution or recursive grammar expansion. */
static int lex(const char *s,unsigned n,Lexeme *a){
    unsigned count=0;
    for(unsigned i=0;i<n;){
        if(g_ascii_isspace(s[i])){i++;continue;}
        if(s[i]=='/'&&i+1<n&&s[i+1]=='/'){
            i+=2;while(i<n&&s[i]!='\n'&&s[i]!='\r')i++;continue;
        }
        if(s[i]=='/'&&i+1<n&&s[i+1]=='*'){
            i+=2;while(i+1<n&&(s[i]!='*'||s[i+1]!='/'))i++;i+=2;continue;
        }
        if(count>=MAX_LEXEMES)return -1;
        unsigned begin=i,kind=(unsigned char)s[i++];
        if(ascii_name(s[begin])){
            while(i<n&&ascii_name(s[i]))i++;
            kind=WORD;
        }else if(kind=='\''||kind=='"'||kind==96){
            unsigned char quote=kind;kind=OPAQUE;
            int escaped=0;
            while(i<n&&(unsigned char)s[i]!=quote){
                if(s[i]=='\\'&&i+1<n){i++;escaped=1;}
                i++;
            }
            if(i<n&&quote!=96&&!escaped)kind=QUOTED;
            unsigned len=i-begin-1;
            a[count++]=(Lexeme){s+begin+1,len<=64?len:0,kind,kind==QUOTED?label_for(s+begin+1,len):0};
            if(i<n)i++;
            continue;
        }else if(kind<32||kind>=127)kind=OPAQUE;
        unsigned len=i-begin;
        a[count++]=(Lexeme){s+begin,len<=64?len:0,kind,kind==WORD?label_for(s+begin,len):0};
    }
    return (int)count;
}
static int global_name(Lexeme token){
    return token.kind==WORD&&(text_is(token,"window")||text_is(token,"globalThis")||text_is(token,"self"));
}
static unsigned standard_expr(const Lexeme *a,int n,int i){
    if(i>=n)return 0;
    if(a[i].kind!=WORD)return 0;
    if(a[i].label)return a[i].label;
    if(i+2<n&&a[i+1].kind=='.'&&a[i+2].kind==WORD)return a[i+2].label;
    if(i+3<n&&a[i+1].kind=='['&&a[i+2].kind==QUOTED&&a[i+3].kind==']')return a[i+2].label;
    return 0;
}
/* For short direct assignments and one-level aliases, follow only bare
 * names on the left of a simple '=' in the preceding 256 tokens. */
static unsigned nearest_alias(const Lexeme *a,int n,int use){
    Lexeme sought=a[use];
    unsigned links=0;
    for(int j=use-1;j>=0&&j>=use-256;j--){
        if(!same_word(a[j],sought)||(j&&a[j-1].kind=='.')||j+2>=n||a[j+1].kind!='='||
           a[j+2].kind=='='||a[j+2].kind=='>')continue;
        unsigned label=standard_expr(a,n,j+2);
        if(label)return label;
        if(++links>2||a[j+2].kind!=WORD)return 0;
        sought=a[j+2];j--;
    }
    return 0;
}
/* A precise limited case: named function with a simple parameter list,
 * direct calls in the same file with a bare/global argument in that slot.
 * Name shadowing can cause false matches, so these are only hints. */
static void parameter(Inventory *r,const Lexeme *a,int n,int use,int *budget){
    int parameter_index=-1,fn=-1;
    for(int j=use-1;j>=0&&j>=use-192;j--){
        if(a[j].kind!=WORD||!text_is(a[j],"function"))continue;
        if(j+3>=use||a[j+1].kind!=WORD||a[j+2].kind!='(')return;
        fn=j+1;
        for(int k=j+3;k<use&&k<=j+19;k+=2){
            if(a[k].kind!=WORD||k+1>=n||(a[k+1].kind!=','&&a[k+1].kind!=')'))return;
            if(same_word(a[k],a[use])){parameter_index=(k-j-3)/2;break;}
            if(a[k+1].kind==')')return;
        }
        break;
    }
    if(fn<0||parameter_index<0||*budget<n)return;
    *budget-=n;
    for(int i=0;i+2<n;i++){
        if(i==fn||!same_word(a[i],a[fn])||a[i+1].kind!='('||(i&&a[i-1].kind=='.'))continue;
        int start=i+2,index=0;
        for(int j=start;j<n&&j<start+32;j++){
            if(index==parameter_index){record_bit(r,standard_expr(a,n,j),BINDING);break;}
            if(a[j].kind==',')index++;
            else if(a[j].kind=='('||a[j].kind==')'||a[j].kind=='{'||a[j].kind=='[')break;
        }
    }
}
static int classify(Inventory *r,const char *source,unsigned bytes,unsigned current){
    if(!bytes||bytes>512u*1024)return 0;
    g_autofree Lexeme *a=g_new0(Lexeme,MIN((unsigned)MAX_LEXEMES,bytes));
    int n=lex(source,bytes,a),budget=1000000;
    if(n<1)return 0;
    for(int i=0;i<n;i++){
        unsigned label=a[i].label;
        int key=i>0&&a[i-1].kind=='['&&i+1<n&&a[i+1].kind==']';
        if(label&&(a[i].kind==WORD||key)){
            record_bit(r,label,current?CURRENT:EARLIER);
            if(i>=2&&((a[i-1].kind=='.'&&a[i].kind==WORD)||key)&&global_name(a[i-2]))
                record_bit(r,label,MEMBER);
        }
        if(i+2>=n||a[i].kind!=WORD||(i&&a[i-1].kind=='.')||
           !text_is(a[i+2],"prototype"))continue;
        if(!((a[i+1].kind=='.'&&a[i+2].kind==WORD)||
             (a[i+1].kind=='['&&a[i+2].kind==QUOTED&&i+3<n&&a[i+3].kind==']')))continue;
        r->bare=1;
        record_bit(r,label,BINDING);
        record_bit(r,nearest_alias(a,n,i),BINDING);
        parameter(r,a,n,i,&budget);
    }
    r->external++;
    r->here|=current;
    return 1;
}
static int inventory(Document *d,ObserverResult *out){
    g_autoptr(GArray) programs=g_array_new(FALSE,TRUE,sizeof(ProgramInfo));
    ProgramSet set={.info=programs};
    g_autofree ScriptPage *p=g_new0(ScriptPage,1);
    if(!collect_page(d,p,&set)||p->scripts!=out->accepted||p->scripts<TARGET_STEP)return 0;
    unsigned step=0;
    Inventory state={0};
    /* Same order as the supported ready classic queue in web_module.h.
     * Discard all source after the 7th dispatched program. */
    for(unsigned phase=CLASSIC_SYNC;phase<=CLASSIC_DEFER&&step<TARGET_STEP;phase++){
        for(unsigned j=0;j<p->scripts&&step<TARGET_STEP;j++){
            ProgramInfo *info=&g_array_index(set.info,ProgramInfo,j);
            if(info->kind!=phase)continue;
            step++;
            if(!*info->url)continue;
            if(!classify(&state,set.text[j],p->offsets[j+1]-p->offsets[j]-1,step==TARGET_STEP))return 0;
        }
    }
    if(step!=TARGET_STEP||!state.external)return 0;
    out->marker=state.external|(state.here<<3)|(state.bare<<4);
    memcpy((unsigned char *)out+offsetof(ObserverResult,issue_index),state.names,sizeof state.names);
    return 1;
}
