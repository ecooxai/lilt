/* One diagnostic, on the first uncaught undefined prototype access only.
 * Native frame coordinates and lexemes never leave the isolated process.
 * This is not a JS evaluator or proof of dynamic data flow. No rereading
 * a JS property, invoking a getter, or inspecting a variable's value. */
#if !defined(LILT_BUNDLE_FRAME) || !defined(LILT_ISOLATED_ENTRY) || defined(LILT_TEST_NETWORK) || defined(LILT_V8_OBSERVER) || defined(LILT_LOOKUP) || defined(LILT_RECEIVER_TEST)
#error incompatible lineage test target
#endif
#include "source_tokens.h"
enum { B_ALIAS=8, B_FORMAL, B_GLOBAL, B_MODULE, B_UNINITIALIZED, B_UNKNOWN };
enum { K_UNKNOWN=0, K_STANDARD, K_PAGE_GLOBAL, K_MEMBER, K_CALL, K_IMPORT, K_LOCAL, K_COMPUTED };
enum { W_NONE=0, W_BEFORE, W_AFTER, W_BOTH, W_PARTIAL };
static const char *const fixed_names[]={
#include "interfaces.inc"
};
_Static_assert(G_N_ELEMENTS(fixed_names)==216,"interface vocabulary version");
static unsigned binding_code(unsigned *frame,unsigned role,unsigned kind,unsigned writes){
    *frame=role;
    return 1+kind*5+writes;
}
static int standard_name(Lexeme x){
    if(!x.n||!(x.kind==WORD||x.kind==QUOTED))return 0;
    if(x.label)return 1;
    for(size_t i=0;i<G_N_ELEMENTS(fixed_names);i++)if(text_is(x,fixed_names[i]))return 1;
    for(size_t i=0;i<G_N_ELEMENTS(diagnostic_names);i++)if(text_is(x,diagnostic_names[i]))return 1;
    return 0;
}
static int source_words(const ScriptPage *p,const char *b,unsigned i,Lexeme **tokens,unsigned *budget){
    unsigned n=p->offsets[i+1]-p->offsets[i]-1;
    if(!n||n>*budget||n>512*1024)return -1;
    *budget-=n;
    *tokens=g_try_new0(Lexeme,MIN(n,(unsigned)MAX_LEXEMES));
    if(!*tokens)return -1;
    return lex(b+p->offsets[i],n,*tokens);
}
static int plain_equal(const Lexeme *a,int n,int i){
    return i>=0&&i+1<n&&a[i].kind=='='&&a[i+1].kind!='='&&a[i+1].kind!='>';
}
static int same_spelling(Lexeme n,Lexeme key){
    return n.n&&n.n==key.n&&!memcmp(n.v,key.v,n.n);
}
/* Only direct writes with a statically named global target. Function
 * bodies may not run, so refer to "scheduled writers", not actual writes.
 * For bare globals accept explicit top-level declarations as well. */
static unsigned writer_in(const Lexeme *a,int n,Lexeme key,int use,int fallback,int property){
    unsigned result=0;
    int nesting=0;
    for(int i=0;i<n;i++){
        if(a[i].kind=='{')nesting++;
        if(a[i].kind=='}'&&nesting>0)nesting--;
        if(!same_spelling(a[i],key))continue;
        int dot=i>=2&&global_name(a[i-2])&&a[i-1].kind=='.'&&a[i].kind==WORD;
        int bracket=i>=2&&global_name(a[i-2])&&a[i-1].kind=='['&&a[i].kind==QUOTED&&i+1<n&&a[i+1].kind==']';
        int bare=!nesting&&i>=1&&a[i].kind==WORD&&(text_is(a[i-1],"var")||(!property&&(text_is(a[i-1],"let")||text_is(a[i-1],"const"))));
        if(!(dot||bracket||bare)||!plain_equal(a,n,i+1+bracket))continue;
        if(use<0)result|=fallback;
        else if(i!=use)result|=i<use?W_BEFORE:W_AFTER;
    }
    return result;
}
static unsigned candidate_writers(const ScriptPage *p,const ProgramInfo *info,const char *b,
                                  unsigned idx,const Lexeme *a,int n,int use,Lexeme key,unsigned *budget,int property){
    unsigned signs=writer_in(a,n,key,use,0,property);
    int partial=0;
    for(unsigned j=0;j<p->scripts;j++){
        if(j==idx)continue;
        /* Earlier synchronous entries run before async and defer, even
         * when they appear later in document order. No speculative fetch. */
        if(info[j].kind>CLASSIC_DEFER){partial=1;continue;}
        int earlier=info[j].kind==info[idx].kind?j<idx:info[j].kind<info[idx].kind;
        g_autofree Lexeme *other=NULL;
        int total=source_words(p,b,j,&other,budget);
        if(total<0){partial=1;continue;}
        signs|=writer_in(other,total,key,-1,earlier?W_BEFORE:W_AFTER,property);
    }
    return partial&&!signs?W_PARTIAL:signs;
}
/* Locate a bare receiver immediately to the left of a plain .prototype
 * load. Ignore matches in comments/strings, object properties and ties. */
static int lexical_use(const Lexeme *a,int n,const char *pos){
    ptrdiff_t best=12;
    int found=-1;
    for(int i=0;i+2<n;i++){
        if(a[i].kind!=WORD||!a[i].n||(i&&a[i-1].kind=='.')||
           a[i+1].kind!='.'||a[i+2].kind!=WORD||!text_is(a[i+2],"prototype"))continue;
        const char *end=a[i+2].v+a[i+2].n;
        ptrdiff_t d=pos<a[i].v?a[i].v-pos:(pos>end?pos-end:0);
        if(d<best){best=d;found=i;}else if(d==best)found=-1;
    }
    return found;
}
static int decl_word(Lexeme t){
    return text_is(t,"let")||text_is(t,"var")||text_is(t,"const");
}
static int formal_at(const Lexeme *a,int n,int use,Lexeme key,int *fn){
    int nest=0;
    for(int j=use-1;j>=0&&j>=use-768;j--){
        if(a[j].kind=='}'){nest++;continue;}
        if(a[j].kind!='{')continue;
        if(nest){nest--;continue;}
        int end=j-1;
        if(end<0)continue;
        int arrow=end>=2&&a[end].kind=='>'&&a[end-1].kind=='=';
        if(arrow){end-=2;if(same_word(a[end],key)){*fn=-2-j;return 0;}}
        if(a[end].kind!=')')continue;
        int left=end-1;
        while(left>=0&&left>=end-40&&a[left].kind!='('&&a[left].kind!='{')left--;
        if(left<0||a[left].kind!='(')continue;
        int named=left>=2&&text_is(a[left-2],"function")&&a[left-1].kind==WORD;
        if(!arrow&&!named&&!(left>=1&&text_is(a[left-1],"function")))continue;
        *fn=named?left-1:-2-j;
        for(int arg=left+1;arg<end&&arg<n;arg+=2){
            if(a[arg].kind!=WORD||(arg+1<end&&a[arg+1].kind!=','))break;
            if(same_word(a[arg],key))return (arg-left-1)/2;
        }
        return -1;
    }
    return -1;
}
/* Only one plain call of a named function or a directly applied
 * function expression. Never infer the value returned by a call. */
static int argument_at(const Lexeme *a,int n,int fn,int param){
    if(fn==-1||param<0)return -1;
    int args=-1;
    if(fn<-1){
        int open=-2-fn,depth=0;
        for(int j=open;j<n&&j<=open+1024;j++){
            if(a[j].kind=='{')depth++;
            if(a[j].kind!='}'||--depth)continue;
            int end=j+1;
            if(end<n&&a[end].kind==')')end++;
            if(end<n&&a[end].kind=='(')args=end+1;
            break;
        }
    }else for(int i=0;i+2<n;i++){
        if(i==fn||!same_word(a[i],a[fn])||a[i+1].kind!='('||(i&&a[i-1].kind=='.'))continue;
        if(args>=0)return -1;
        args=i+2;
    }
    if(args<0)return -1;
    int j=args,arg=0;
    for(;j<n&&j<args+64&&arg<param;j++){
        if(a[j].kind==',')arg++;
        else if(a[j].kind!='.'&&a[j].kind!=WORD&&a[j].kind!=QUOTED)return -1;
    }
    if(j>=n||arg!=param||a[j].kind==')')return -1;
    return j;
}
static int is_global_reference(const Lexeme *a,int n,int i){
    if(global_name(a[i]))return 1;
    int source=-1;
    for(int j=i-1;j>=0&&j>=i-128;j--){
        if(!same_word(a[j],a[i])||(j&&a[j-1].kind=='.'))continue;
        if(plain_equal(a,n,j+1)){source=j+2;break;}
        if(j&&decl_word(a[j-1]))return 0;
    }
    if(source<0){
        int fn=-1;
        int arg=formal_at(a,n,i,a[i],&fn);
        source=argument_at(a,n,fn,arg);
    }
    if(source<0||source>=n||!global_name(a[source]))return 0;
    return source+1==n||a[source+1].kind==')'||a[source+1].kind==';'||a[source+1].kind==',';
}
static unsigned binding_origin(const ScriptPage *p,const ProgramInfo *info,const char *body,
                               unsigned idx,const char *pos,const char *trace,unsigned *frame){
    (void)trace; /* No new inspection of a stack or any other frame. */
    unsigned budget=1024*1024;
    g_autofree Lexeme *a=NULL;
    int n=source_words(p,body,idx,&a,&budget);
    int use=n>0?lexical_use(a,n,pos):-1;
    if(use<0)return binding_code(frame,B_UNKNOWN,K_UNKNOWN,W_NONE);
    unsigned role=B_GLOBAL,kind=K_UNKNOWN;
    Lexeme global={0},key=a[use];
    int origin=use,property=0;
    for(int depth=0;depth<5;depth++){
        int rhs=-1;
        for(int j=origin-1;j>=0&&j>=origin-512;j--){
            if(!same_word(a[j],key)||(j&&a[j-1].kind=='.'))continue;
            if(plain_equal(a,n,j+1)){rhs=j+2;if(role==B_GLOBAL)role=B_ALIAS;break;}
            if(j&&decl_word(a[j-1])){
                if(role==B_GLOBAL)role=B_UNINITIALIZED;
                kind=K_LOCAL;break;
            }
            if(j&&text_is(a[j-1],"import"))return binding_code(frame,B_MODULE,K_IMPORT,W_NONE);
        }
        if(kind==K_LOCAL)break;
        if(rhs<0){
            int fn=-1;
            int param=formal_at(a,n,origin,key,&fn);
            if(param>=0){role=B_FORMAL;rhs=argument_at(a,n,fn,param);if(rhs<0)break;}
            else{global=key;kind=standard_name(key)?K_STANDARD:K_PAGE_GLOBAL;break;}
        }
        if(rhs>=n||a[rhs].kind!=WORD){kind=K_COMPUTED;break;}
        if(text_is(a[rhs],"import")){role=B_MODULE;kind=K_IMPORT;break;}
        if(rhs+1<n&&a[rhs+1].kind=='('){kind=K_CALL;break;}
        if(rhs+2<n&&(a[rhs+1].kind=='.'||a[rhs+1].kind=='[')){
            int bracket=a[rhs+1].kind=='[';
            if(bracket&&a[rhs+2].kind!=QUOTED){kind=K_COMPUTED;break;}
            int beyond=rhs+3+bracket;
            if(bracket&&(rhs+3>=n||a[rhs+3].kind!=']')){kind=K_COMPUTED;break;}
            if(beyond<n){
                unsigned t=a[beyond].kind;
                if(t=='('){kind=K_CALL;break;}
                if(t=='.'||t=='['){kind=K_MEMBER;break;}
                if(t!=')'&&t!=';'&&t!=','&&t!='}'){kind=K_COMPUTED;break;}
            }
            if(!is_global_reference(a,n,rhs)){
                kind=rhs+3<n&&a[rhs+3].kind=='('?K_CALL:K_MEMBER;break;
            }
            property=1;global=a[rhs+2];kind=standard_name(global)?K_STANDARD:K_PAGE_GLOBAL;break;
        }
        if(text_is(a[rhs],"undefined")||text_is(a[rhs],"null")){kind=K_LOCAL;break;}
        if(rhs>=origin){global=a[rhs];kind=standard_name(global)?K_STANDARD:K_PAGE_GLOBAL;break;}
        key=a[rhs];origin=rhs;
    }
    unsigned writes=global.n?candidate_writers(p,info,body,idx,a,n,use,global,&budget,property):W_NONE;
    /* Emit an interface only if its exact spelling is from the original
     * read-only browser vocabulary. Neither positions nor partial names
     * can escape. A matching token does not establish actual identity. */
    if(kind==K_STANDARD&&global.n)for(size_t k=0;k<G_N_ELEMENTS(fixed_names);k++){
        if(text_is(global,fixed_names[k])){
            *frame=14+(role-B_ALIAS)*5+writes;
            return k+1;
        }
    }
    return binding_code(frame,role,kind,writes);
}
