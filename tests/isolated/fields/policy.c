/* Report a finite vocabulary for planning only. The unchanged compiler
 * receives every original field and preceding meta; these counters do
 * not decide, rewrite, extract a policy name, or recover a permission. */
#include "wire.h"
#include "src/typed_policy.h"
#ifndef LILT_TT_PARSE_ONLY
#error No active sinks in this inventory
#endif
_Static_assert((unsigned)FIELDS==TT_LAYERS&&(unsigned)FIELD_BYTES==TT_BYTES,"compiler budget");
static int eq(const char *x,const char *y){return !g_ascii_strcasecmp(x,y);}
static unsigned directive_class(const char *d){
    if(eq(d,"report-uri")||eq(d,"report-to"))return 1;
    if(eq(d,"frame-ancestors")||eq(d,"sandbox")||eq(d,"form-action"))return 2;
    if(eq(d,"script-src-elem")||eq(d,"script-src-attr")||eq(d,"require-sri-for"))return 4;
    if(eq(d,"style-src")||eq(d,"style-src-elem")||eq(d,"style-src-attr"))return 8;
    if(eq(d,"img-src")||eq(d,"media-src")||eq(d,"frame-src")||eq(d,"font-src")||
       eq(d,"worker-src")||eq(d,"child-src")||eq(d,"manifest-src"))return 16;
    if(eq(d,"upgrade-insecure-requests")||eq(d,"block-all-mixed-content"))return 32;
    if(eq(d,"script-src")||eq(d,"default-src")||eq(d,"trusted-types")||
       eq(d,"require-trusted-types-for")||eq(d,"base-uri")||eq(d,"object-src")||
       eq(d,"connect-src"))return 0;
    return 64;
}
static unsigned source_class(const char *s){
    if(!*s||!strcmp(s,"'strict-dynamic'")||!strcmp(s,"'self'")||!strcmp(s,"https:")||
       !strcmp(s,"'none'")||g_str_has_prefix(s,"'nonce-"))return 0;
    if(eq(s,"'unsafe-inline'"))return 1;
    if(eq(s,"'unsafe-eval'")||eq(s,"'wasm-unsafe-eval'"))return 2;
    if(eq(s,"'report-sample'"))return 4;
    if(g_str_has_prefix(s,"'sha"))return 8;
    if(eq(s,"http:")||strchr(s,'.')||strchr(s,'*')||strstr(s,"://"))return 16;
    return 32;
}
int inventory_grammar(const char *v,Report *r){
    if(!plain(v)||strlen(v)>TT_BYTES)return 0;
    g_auto(GStrv) layers=g_strsplit(v,",",TT_LAYERS+1);
    for(unsigned k=0;layers[k];k++){
        if(++r->layers>TT_LAYERS||!*g_strstrip(layers[k]))return 0;
        g_auto(GStrv) clauses=g_strsplit(layers[k],";",-1);
        for(unsigned j=0;clauses[j];j++){
            char *clause=g_strstrip(clauses[j]);if(!*clause)continue;
            g_auto(GStrv) words=g_strsplit_set(clause," \t",-1);
            r->unsupported_directives|=directive_class(words[0]);
            if(eq(words[0],"default-src")||eq(words[0],"script-src"))
                for(unsigned i=1;words[i];i++)r->unsupported_terms|=source_class(words[i]);
        }
    }
    return 1;
}
int inventory_profile(const char *const *fields,unsigned count,const char *nonce,Report *r){
    TTProfile profile;
    if(!tt_compile(&profile,fields,count,nonce))return 0;
    if(!profile.active||profile.layers!=r->layers)return 0;
    r->compiled++;r->required+=!!profile.required;
    return 1;
}
