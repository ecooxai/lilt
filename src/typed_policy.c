/* Restricted CSP compiler for the disconnected, nonce-bound test context.
 * Inputs are separate enforced values, not Report-Only fields. A directive
 * that is not modeled cannot be treated as implicit permission. No value
 * leaving this compiler can acquire a resource or enable dynamic code. */
#include "typed_policy.h"
#include <glib.h>

static int type_names(TTProfile *p,char **words){
    if(p->lists==TT_LAYERS)return 0;
    TTList *l=p->list+p->lists++;
    l->first=p->names;
    for(unsigned i=1;words[i];i++){
        const char *s=words[i];
        if(!strcmp(s,"'none'"))return i==1&&!words[i+1];
        if(!strcmp(s,"'allow-duplicates'")){if(l->duplicates++)return 0;continue;}
        if(!strcmp(s,"*")){if(l->wild++)return 0;continue;}
        if(!tt_valid_name(s)||p->names>=TT_NAMES)return 0;
        for(unsigned j=0;j<l->count;j++)if(!strcmp(p->name[l->first+j],s))return 0;
        memcpy(p->name[p->names++],s,strlen(s)+1);l->count++;
    }
    return 1;
}
static int valid_nonce(const char *text){
    if(!text||!*text||strlen(text)>128)return 0;
    const char *s=text;
    while(g_ascii_isalnum(*s)||(*s&&strchr("-+/_",*s)))s++;
    if(s==text)return 0;
    if(*s=='=')s++;
    if(*s=='=')s++;
    return !*s;
}
static int list_rule(char **w,const char *expected,int *allow){
    int match=0,strict=0,nonce=0;
    for(unsigned i=1;w[i];i++){
        const char *s=w[i];
        if(!strcmp(s,"'self'")||!strcmp(s,"https:"))continue;
        if(!strcmp(s,"'none'")){if(i!=1||w[i+1])return 0;continue;}
        if(!strcmp(s,"'strict-dynamic'")){if(strict++)return 0;continue;}
        if(!g_str_has_prefix(s,"'nonce-")||strlen(s)<9||!g_str_has_suffix(s,"'"))return 0;
        g_autofree char *value=g_strndup(s+7,strlen(s)-8);
        if(!valid_nonce(value))return 0;
        nonce++;match|=!strcmp(expected,value);
    }
    if(strict&&!nonce)return 0;
    *allow=match;return 1;
}
static int compile_layer(TTProfile *p,char *layer,const char *expected,int *authorized){
    static const char *const supported[]={"script-src","default-src","trusted-types",
        "require-trusted-types-for","object-src","base-uri","connect-src"};
    if(++p->layers>TT_LAYERS||!*g_strstrip(layer))return 0;
    g_auto(GStrv) clauses=g_strsplit(layer,";",18);
    int active=-1,fallback=-1;unsigned seen=0;
    for(unsigned i=0;clauses[i];i++){
        char *decl=g_strstrip(clauses[i]);
        if(!*decl){if(clauses[i+1])return 0;continue;}
        g_auto(GStrv) raw=g_strsplit_set(decl," \t",-1);
        char *w[TT_NAMES+4]={0};unsigned len=0;
        for(unsigned j=0;raw[j];j++)if(*raw[j]){
            if(len>=G_N_ELEMENTS(w)-1)return 0;
            w[len++]=raw[j];
        }
        if(!len)return 0;
        unsigned k=0;
        while(k<G_N_ELEMENTS(supported)&&g_ascii_strcasecmp(w[0],supported[k]))k++;
        if(k==G_N_ELEMENTS(supported)||seen&(1u<<k))return 0;
        seen|=1u<<k;
        if(k<2){if(!list_rule(w,expected,k?&fallback:&active))return 0;}
        else if(k==2){if(!type_names(p,w))return 0;}
        else if(k==3){
            if(len!=2||strcmp(w[1],"'script'"))return 0;
            p->required=1;
        }else if(len!=2||(strcmp(w[1],"'none'")&&(k!=5||strcmp(w[1],"'self'"))))return 0;
    }
    int allowed=active<0?fallback:active;
    if(!seen||allowed==0)return 0;
    if(allowed>0)*authorized=1;
    return 1;
}
int tt_compile(TTProfile *out,const char *const *headers,size_t count,const char *nonce){
    TTProfile result={0};size_t bytes=0;int authorized=0;
    if(!out)return 0;
    memset(out,0,sizeof *out);
    if(!valid_nonce(nonce)||!headers||!count||count>TT_LAYERS)return 0;
    for(size_t i=0;i<count;i++){
        const char *s=headers[i];
        if(!s||!*s||strlen(s)+(i!=0)>TT_BYTES-bytes)return 0;
        bytes+=strlen(s)+(i!=0);
        for(const unsigned char *c=(const unsigned char *)s;*c;c++)
            if((*c<' '&&*c!='\t')||*c>'~')return 0;
        g_auto(GStrv) layers=g_strsplit(s,",",TT_LAYERS+1);
        for(unsigned j=0;layers[j];j++)
            if(!compile_layer(&result,layers[j],nonce,&authorized))return 0;
    }
    if(!authorized)return 0;
    result.active=1;*out=result;return 1;
}
