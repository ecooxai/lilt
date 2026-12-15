#ifndef LILT_DIAGNOSTIC_REPORT_H
#define LILT_DIAGNOSTIC_REPORT_H
#ifdef LILT_V8_OBSERVER
#include "src/v8/runtime.h"
#else
#include "quickjs.h"
#endif
#include <glib.h>
/* Non-authoritative debugging hints only. The table is compile-time,
 * consists exclusively of web-platform API names, and is NEVER extended
 * from page content. Stack, bytes, positions and exception text never leave
 * the disconnected process. Inspect native data, not JS accessors. */
static unsigned trial_current_program;
#ifdef LILT_FLOW_TEST
#if !defined(LILT_ISOLATED_ENTRY) || defined(LILT_V8_OBSERVER) || defined(LILT_TEST_NETWORK) || defined(LILT_LOOKUP) || defined(LILT_RECEIVER_TEST) || defined(LILT_LINEAGE_TEST) || defined(LILT_OPERAND_TEST)
#error isolated fixture copy only
#endif
static unsigned flow_dispatch,flow_record;
void lilt_flow_record(unsigned code){
    flow_dispatch=trial_metrics?trial_metrics->attempted:0;
    unsigned step=code>>8,kind=code&255;
    flow_record=step&&step<=10&&kind&&kind<=240?code:0;
}
#endif
#ifdef LILT_OPERAND_TEST
#if !defined(LILT_ISOLATED_ENTRY) || defined(LILT_V8_OBSERVER) || defined(LILT_TEST_NETWORK) || defined(LILT_LOOKUP) || defined(LILT_RECEIVER_TEST) || defined(LILT_LINEAGE_TEST)
#error operand observations are for the dedicated disconnected VM only
#endif
static unsigned op_dispatch,op_category;
void lilt_op_record(unsigned category){
    op_dispatch=trial_metrics?trial_metrics->attempted:0;
    op_category=category<=9?category:0;
}
#endif
#ifdef LILT_LOOKUP
#include "lookup.h"
#endif
static const char *const diagnostic_names[]={
#include "apis.inc"
};
_Static_assert(sizeof diagnostic_names/sizeof diagnostic_names[0]<=240,"API vocabulary");

/* Prefer a direct lexical receiver of .prototype at this call site. Never
 * expose strings, page-defined names, JS values or source positions. */
static int api_identifier(char c){return g_ascii_isalnum(c)||c=='_'||c=='$';}
static unsigned receiver_api(const char *s,size_t n,size_t cursor){
    if(cursor>n||n<11)return 0;
    size_t lo=cursor>30?cursor-30:0,hi=cursor+18<n?cursor+18:n,dist=12;
    unsigned found=0;
    for(size_t i=lo;i+10<=n&&i<hi;i++){
        if(i==0||s[i]!='.'||memcmp(s+i,".prototype",10)||(i+10<n&&api_identifier(s[i+10])))continue;
        size_t start=i;
        while(start>0&&i-start<32&&api_identifier(s[start-1]))start--;
        if(start==i||!g_ascii_isupper(s[start])||(start&&api_identifier(s[start-1])))continue;
        size_t d=cursor<start?start-cursor:cursor>i+10?cursor-i-10:0;
        if(d>=dist)continue;
        for(unsigned k=0;k<G_N_ELEMENTS(diagnostic_names);k++){
            const char *entry=diagnostic_names[k];
            if(i-start==strlen(entry)&&!memcmp(s+start,entry,i-start)){
                dist=d;found=k+1;break;
            }
        }
    }
    return found;
}
static unsigned near_api(const char *s,size_t n,size_t cursor,int prototype){
    if(prototype){
        unsigned key=receiver_api(s,n,cursor);
        if(key)return key;
        return 0;
    }
    if(cursor>n)return 0;
    const size_t lo=cursor>32?cursor-32:0,hi=cursor+18<n?cursor+18:n;
    unsigned best=0;size_t distance=26;
    for(size_t i=lo;i<hi;){
        if(!g_ascii_isalpha(s[i])&&s[i]!='_'){i++;continue;}
        size_t pos=i;
        while(i<n&&(g_ascii_isalnum(s[i])||s[i]=='_'||s[i]=='$'))i++;
        if(pos&&(g_ascii_isalnum(s[pos-1])||s[pos-1]=='_'||s[pos-1]=='$'))continue;
        size_t d=cursor<pos?pos-cursor+3:cursor>i?cursor-i:0;
        if(d>=distance)continue;
        for(unsigned k=0;k<G_N_ELEMENTS(diagnostic_names);k++){
            const char *name=diagnostic_names[k];
            if(i-pos==strlen(name)&&!memcmp(s+pos,name,i-pos)){
                best=k+1;distance=d;break;
            }
        }
    }
    return best;
}
#ifdef LILT_V8_OBSERVER
/* A V8 Error.stack may be a lazy accessor. Only the native error's V8
 * source coordinates are needed. Do not read Error.stack or call a JS
 * formatter. The only output is still the fixed numeric API vocabulary. */
extern bool v8__Value__IsNativeError(V);
extern V v8__Exception__CreateMessage(V,V);
extern V v8__Message__GetScriptResourceName(V);
extern int v8__Message__GetStartPosition(V);
static unsigned frame_slot(JSContext *c,JSValueConst exception,const ScriptPage *doc,
                           const ProgramInfo *info,const char *body,unsigned *kind,int prototype){
    if(!JS_IsObject(exception)||!v8__Value__IsNativeError(exception)||
       trial_current_program>=doc->scripts)return 0;
    V8_SCOPE;
    V msg=v8__Exception__CreateMessage(V8ISO,exception);
    V resource=msg?v8__Message__GetScriptResourceName(msg):NULL;
    int pos=msg?v8__Message__GetStartPosition(msg):-1;
    unsigned index=trial_current_program,found=0;
    if(pos>=0&&resource&&v8__Value__IsString(resource)){
        for(unsigned j=0;j<doc->scripts;j++){
            if(!*info[j].url)continue;
            V name=v8_key(info[j].url);
            if(name&&v8__Value__StrictEquals(resource,name)){index=j;found=2;break;}
        }
        if(!found&&!*info[index].url){
            V name=v8_key(doc->address);
            if(name&&v8__Value__StrictEquals(resource,name))found=1;
        }
    }
    if(v8_done(&vs)){JS_FreeValue(c,JS_GetException(c));return 0;}
    if(!found)return 0;
    const char *src=body+doc->offsets[index],*end=body+doc->offsets[index+1]-1,*cur=src;
    while(cur<end&&pos>0){
        pos-=(unsigned char)*cur>=0xf0?2:1;
        cur=g_utf8_next_char(cur);
    }
    if(pos||cur>end)return 0;
    *kind=found;
    return near_api(src,(size_t)(end-src),(size_t)(cur-src),prototype);
}
#else
#ifdef LILT_RECEIVER_TEST
#include "receiver.h"
#endif
static unsigned coordinate(const char **p){
    unsigned n=0;
    while(g_ascii_isdigit(**p)){
        if(n>8*1024*1024u)return 0;
        n=n*10u+(unsigned)(**p-'0');(*p)++;
    }
    return n;
}
#ifdef LILT_LINEAGE_TEST
#include "lineage.h"
#endif
static unsigned frame_api(const char *trace,const ScriptPage *document,const ProgramInfo *info,
                          const char *body,unsigned *frame,int prototype){
    const char *p=strchr(trace,'(');
    if(!p||trial_current_program>=document->scripts)return 0;
    ++p;
    unsigned idx=trial_current_program;size_t prefix=0;
    for(unsigned j=0;j<document->scripts;j++){
        if(!*info[j].url)continue;
        size_t n=strlen(info[j].url);
        if(!strncmp(p,info[j].url,n)&&p[n]==':'){prefix=n;idx=j;*frame=2;break;}
    }
    if(!prefix){
        size_t n=strlen(document->address);
        if(!n||*info[idx].url||strncmp(p,document->address,n)||p[n]!=':')return 0;
        prefix=n;*frame=1;
    }
    p+=prefix+1;
    unsigned line=coordinate(&p);if(!line||*p!=':')return 0;
    p++;
    unsigned column=coordinate(&p);if(!column||*p!=')')return 0;
    const char *s=body+document->offsets[idx];
    const char *end=body+document->offsets[idx+1]-1;
    while(line>1){
        const char *next=memchr(s,'\n',(size_t)(end-s));
        if(!next)return 0;
        s=next+1;line--;
    }
    const char *z=memchr(s,'\n',(size_t)(end-s));
    if(z)end=z;
    const char *cur=s;
    while(cur<end&&column>1){
        if((unsigned char)*cur>=0xf0&&column>2)column--;
        cur=g_utf8_next_char(cur);column--;
    }
    if(column!=1||cur>end)return 0;
    unsigned api=near_api(s,(size_t)(end-s),(size_t)(cur-s),prototype);
#ifdef LILT_LINEAGE_TEST
    if(prototype&&!api&&trial_metrics->issue_kind==0)
        return binding_origin(document,info,body,idx,cur,trace,frame);
#endif
#ifdef LILT_RECEIVER_TEST
    /* No lookup, eval or contents: a fixed syntactic category only when
     * the original classifier cannot identify a standard receiver. */
    if(prototype&&!api){
        unsigned hint=receiver_hint(s,(size_t)(end-s),(size_t)(cur-s));
        if(hint){*frame+=5;return hint;}
    }
#endif
    return api;
}
static unsigned frame_slot(JSContext *c,JSValueConst exception,const ScriptPage *doc,
                           const ProgramInfo *info,const char *body,unsigned *kind,int prototype){
    if(!JS_IsError(c,exception))return 0;
    JSAtom key=JS_NewAtom(c,"stack");
    if(key==JS_ATOM_NULL){JS_FreeValue(c,JS_GetException(c));return 0;}
    JSPropertyDescriptor d={0};
    int found=JS_GetOwnProperty(c,&d,exception,key);
    JS_FreeAtom(c,key);
    if(found<0)JS_FreeValue(c,JS_GetException(c));
    if(found<=0)return 0;
    unsigned slot=0;
    if(JS_IsString(d.value)){
        size_t n=0;
        const char *trace=JS_ToCStringLen(c,&n,d.value);
        if(trace){
            if(n<=32768)slot=frame_api(trace,doc,info,body,kind,prototype);
            JS_FreeCString(c,trace);
        }else JS_FreeValue(c,JS_GetException(c));
    }
    JS_FreeValue(c,d.value);JS_FreeValue(c,d.getter);JS_FreeValue(c,d.setter);
    return slot;
}
#endif
static void entry_report(JSContext *c,JSValueConst exception,const char *message,
                         const ScriptPage *doc,const ProgramInfo *info,const char *body){
    unsigned slot=0;
    while(slot<G_N_ELEMENTS(trial_metrics->reports)&&trial_metrics->reports[slot])slot++;
    if(slot>=G_N_ELEMENTS(trial_metrics->reports))return;
    unsigned frame=0,code=entry_family(message);
#ifdef LILT_V8_OBSERVER
    /* V8 includes the API name and object in these TypeErrors. Normalize
     * their generic families independently of the vocabulary label. */
    if(g_str_has_prefix(message,"TypeError: ")&&g_str_has_suffix(message," is not a function"))
        code=entry_family("not a function");
    else if(g_str_has_prefix(message,"TypeError: Cannot read properties of undefined"))
        code=entry_family("undefined");
#endif
    int prototype=(code==25||code==37||code==39)&&strlen(message)<512&&
                  strstr(message,"'prototype'")!=NULL;
#ifdef LILT_OPERAND_TEST
    unsigned operand=op_dispatch==trial_metrics->attempted?op_category:0;
    op_category=0;
#endif
    unsigned api=frame_slot(c,exception,doc,info,body,&frame,prototype);
#ifdef LILT_FLOW_TEST
    if(!slot&&code==25&&prototype&&flow_dispatch==trial_metrics->attempted&&flow_record){
        frame=44+(flow_record>>8);api=flow_record&255;
    }
    flow_record=0;
#endif
#ifdef LILT_OPERAND_TEST
    if(!slot&&code==25&&prototype&&operand){frame=44;api=operand;}
#endif
#ifdef LILT_LINEAGE_TEST
    if(frame>=8&&code!=25){api=0;frame=0;}
#endif
#ifdef LILT_RECEIVER_TEST
    if(frame>=6&&code!=25){api=0;frame-=5;}
    if(prototype&&code==25&&!api&&trial_current_program<doc->scripts){
        /* The failure may be thrown by an application callback or have
         * no mappable coordinates. Report the current dispatch class,
         * NOT a supposed location or identity of the offending expression. */
        frame=*info[trial_current_program].url?7:6;
        api=7;
    }
#endif
    /* For an absent global or property, prefer an exact quoted, recognized
     * identifier from the standard day-to-day API vocabulary. Never export
     * unrecognized identifiers, snippets, exception values or positions. */
    if(!(prototype&&api)&&(code==25||code==37||code==39)&&strlen(message)<512){
        const char *quote=strchr(message,'\'');
        if(quote){
            const char *end=strchr(quote+1,'\'');
            if(end&&end>quote+1)for(unsigned j=0;j<G_N_ELEMENTS(diagnostic_names);j++){
                size_t n=(size_t)(end-quote-1);
                if(strlen(diagnostic_names[j])==n&&!memcmp(quote+1,diagnostic_names[j],n)){
                    api=j+1;frame=3;break;
                }
            }
        }
    }
#ifdef LILT_LOOKUP
    if(code==25&&prototype){
        unsigned standard=missing_standard(&frame);
        if(standard)api=standard;
    }
#endif
    if(!slot){
        trial_metrics->issue_index=trial_metrics->attempted;
        trial_metrics->issue_kind=code;
    }
    trial_metrics->reports[slot]=trial_metrics->attempted|(code<<8)|(api<<16)|(frame<<24);
}
#endif
