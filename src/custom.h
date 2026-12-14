#ifndef LILT_CUSTOM_H
#define LILT_CUSTOM_H
/* One registry per disposable document realm. The registry handles autonomous
 * HTML elements, never installs a host script handler or grants capabilities.
 * A registered tag uses the same validated tree operations as a static div. */
#include "custom_name.h"
enum { CE_LIMIT=64, CE_AWAIT=64, CE_TASKS=512, CE_DEPTH=24, CE_ATTRIBUTES=24 };
enum { CE_CONNECTED,CE_DISCONNECTED,CE_ADOPTED,CE_ATTR,CE_MOVE,CE_ACTIVATE,CE_COUNT=CE_ACTIVATE };
enum { CE_NEW,CE_RUNNING,CE_CUSTOM,CE_FAILED };
typedef struct {
    char name[64],observed[CE_ATTRIBUTES][96];
    int count;
    JSValue ctor,proto,callback[CE_COUNT];
} CeType;
typedef struct { char name[64];JSValue promise,resolve; } CeAwait;
typedef struct { int id,definition,called; } CeFrame;
typedef struct { int id,kind; } CeTask;
typedef struct { unsigned char state,index; } CeInstance;
static CeInstance ce_instances[NODES];
static CeType ce_types[CE_LIMIT];
static CeAwait ce_wait[CE_AWAIT];
static CeFrame ce_frames[CE_DEPTH];
static CeTask ce_tasks[CE_TASKS];
static int ce_size,ce_in_define,ce_depth,ce_queued,ce_callbacks;
static JSValue ce_registry,ce_registry_proto,ce_node,ce_element,ce_html,ce_unknown;
static JSValue ce_text,ce_data,ce_comment,ce_attr,ce_intrinsic,ce_template,ce_doctype,ce_slot;
static JSValue ce_div,ce_p,ce_form,ce_input,ce_button,ce_span;
static JSValue ce_window,ce_navigator;
/* Use the same interface for parser, createElement() and cloned nodes.
 * Interface identity does not grant a browsing context or resource load. */
static const char *const html_names[][2]={
    {"html","HTMLHtmlElement"},{"head","HTMLHeadElement"},{"body","HTMLBodyElement"},
    {"title","HTMLTitleElement"},{"meta","HTMLMetaElement"},{"link","HTMLLinkElement"},
    {"base","HTMLBaseElement"},{"script","HTMLScriptElement"},{"style","HTMLStyleElement"},
    {"a","HTMLAnchorElement"},{"img","HTMLImageElement"},{"canvas","HTMLCanvasElement"},
    {"iframe","HTMLIFrameElement"},{"source","HTMLSourceElement"},{"track","HTMLTrackElement"},
    {"textarea","HTMLTextAreaElement"},{"select","HTMLSelectElement"},{"option","HTMLOptionElement"},
    {"label","HTMLLabelElement"},{"ol","HTMLOListElement"},{"ul","HTMLUListElement"},
    {"li","HTMLLIElement"},{"br","HTMLBRElement"},{"hr","HTMLHRElement"},
    {"picture","HTMLPictureElement"},{"pre","HTMLPreElement"},{"dialog","HTMLDialogElement"},
    {"details","HTMLDetailsElement"},{"output","HTMLOutputElement"},{"table","HTMLTableElement"},
    {"tr","HTMLTableRowElement"},{"td","HTMLTableCellElement"},{"h1","HTMLHeadingElement"}
};
#define LILT_HTML_COUNT (sizeof html_names/sizeof *html_names)
static JSValue ce_special[LILT_HTML_COUNT];
static int ce_scan(JSContext *c,int root,int kind,int filter);
static int ce_flush(JSContext *c,int begin);
static int ce_create(JSContext *c,int id);
static int ce_attribute(JSContext *c,int id,const char *name,const char *ns,const char *old,const char *now);
static int ce_has_attrs(unsigned i){return ce_instances[i].state==CE_CUSTOM;}
static JSValue ce_result(JSContext *c,int begin,JSValue result){
    if(JS_IsException(result)){ce_queued=begin;return result;}
    if(shadow_sync(c)<0||ce_flush(c,begin)<0){JS_FreeValue(c,result);return JS_EXCEPTION;}
    return result;
}
static int ce_trigger(JSContext *c,int i,int kind){
    if(!ce_size)return 0;
    if(kind==CE_CONNECTED&&!connected((unsigned)i))return 0;
    return ce_scan(c,i,kind,-1);
}
static JSValue ce_proto_for(const char *tag){
    if(!strcmp(tag,"#text"))return ce_text;
    if(!strcmp(tag,"#comment"))return ce_comment;
    if(!strcmp(tag,"#processing-instruction"))return ce_data;
    if(!strcmp(tag,"template"))return ce_template;
    if(!strcmp(tag,"slot"))return ce_slot;
    if(!strcmp(tag,"#doctype"))return ce_doctype;
    if(!strcmp(tag,"div"))return ce_div;
    if(!strcmp(tag,"p"))return ce_p;
    if(!strcmp(tag,"span"))return ce_span;
    if(!strcmp(tag,"form"))return ce_form;
    if(!strcmp(tag,"input"))return ce_input;
    if(!strcmp(tag,"button"))return ce_button;
    if(!strcmp(tag,"th"))tag="td";
    if(*tag=='h'&&tag[1]>='2'&&tag[1]<='6'&&!tag[2])tag="h1";
    for(unsigned i=0;i<LILT_HTML_COUNT;i++)
        if(!strcmp(tag,html_names[i][0]))return ce_special[i];
    return ce_html;
}
#endif
