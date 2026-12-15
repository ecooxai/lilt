/* One invented response. Keep the ordinary value collector exactly as in
 * the browser. Only the in-memory message-header functions and URL resolver
 * survive section GC here; no session, VM, account or resource loader. */
#include "src/net.c"
#include "src/typed_policy.h"
#if !defined(LILT_TT_PARSE_ONLY) || defined(LILT_TEST_NETWORK) || defined(LILT_TYPED_FIXTURE)
#error Parser-only admission
#endif

static GStrv original;
static unsigned profiles;
/* This single document deliberately has two source-bearing fields, one
 * dedicated name/enforcement field and one preceding meta policy. The
 * independent source-list checker receives each unmodified source field.
 * Any extra or mixed directive in the dedicated field is out of scope.
 * No filtering, rewriting or fallback to the first supported layer. */
static const char dedicated[]="require-trusted-types-for 'script'; trusted-types note";
const char *ordered_value(unsigned i){
    return original&&i<3?original[i]:NULL;
}
void ordered_free(void){
    g_clear_pointer(&original,g_strfreev);
}
int ordered_fields(char *raw,unsigned html_length,char **all){
    if(original||!raw||!all)return 0;
    g_autofree char *prefix=g_strdup_printf(
        "Content-Type: text/html; charset=UTF-8\r\nContent-Length: %u\r\n",html_length);
    if(!g_str_has_prefix(raw,prefix))return 0;
    g_autoptr(SoupMessageHeaders) headers=soup_message_headers_new(SOUP_MESSAGE_HEADERS_RESPONSE);
    const char *key="Content-Security-Policy",*start="Content-Security-Policy: ";
    char *q=raw+strlen(prefix),*expected[3]={0};
    for(unsigned i=0;i<3;i++){
        if(!g_str_has_prefix(q,start))return 0;
        q+=strlen(start);
        char *end=strstr(q,"\r\n");
        if(!end||end==q)return 0;
        *end=0;expected[i]=q;
        if(strpbrk(q,"\r\n,")||q[0]==' '||end[-1]==' ')return 0;
        soup_message_headers_append(headers,key,q);q=end+2;
    }
    if(strcmp(q,"\r\n")||strcmp(expected[2],dedicated))return 0;
    Response r={0};
    enforced_fields(&r,headers);
    *all=r.csp;
    original=response_policy_fields(&r);
    if(!original||r.csp_dropped||r.csp_count!=3||g_strv_length(original)!=3)return 0;
    for(unsigned i=0;i<3;i++)if(strcmp(original[i],expected[i]))return 0;
    return 1;
}
int ordered_profile(const char *nonce,const char *meta){
    if(!original||!meta||!*meta)return 0;
    const char *values[]={original[0],original[1],original[2],meta};
    TTProfile profile;
    if(!tt_compile(&profile,values,4,nonce)||profile.layers!=4||!profile.required||
       profile.lists!=1||!tt_admit(&profile,"note",0)||tt_admit(&profile,"note",1)||
       tt_admit(&profile,"other",0))return 0;
    profiles++;
    return 1;
}
unsigned ordered_checked(void){return profiles;}
