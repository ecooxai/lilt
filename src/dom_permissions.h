#ifndef LILT_DOM_PERMISSIONS_H
#define LILT_DOM_PERMISSIONS_H
#include "origin.h"
/* Permission status is a view over document-scoped, host-owned grants. A
 * query never opens a dialog, allocates a capture device or grants access. */
enum { CAPTURE_STATUS_LIMIT=96 };
typedef struct {JSValue object;unsigned bit;} CaptureStatus;
static CaptureStatus capture_status[CAPTURE_STATUS_LIMIT];
static int capture_count;
static JSValue status_proto,permissions,document_policy;
static const char *device_names[]={"camera","microphone","display-capture"};
static int capture_granted(unsigned access,int grants){
    if(!page.local_inputs||!(page.capture_allowed&access))return 0;
    if(access==DEVICE_CAMERA)return !!(grants&SOURCE_VIDEO);
    if(access==DEVICE_MIC)return !!(grants&SOURCE_SILENCE);
    return 0; /* No desktop capture capability is offered to pages. */
}
static JSValue capture_read(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)argc;(void)argv;
    for(int i=0;i<capture_count;i++)if(identical(self,capture_status[i].object)){
        unsigned bit=capture_status[i].bit;
        if(key==0)return JS_NewString(c,device_names[bit==1?0:bit==2?1:2]);
        return JS_NewString(c,capture_granted(bit,grant_bits)?"granted":"denied");
    }
    return JS_ThrowTypeError(c,"Expected a permission status");
}
static JSValue capture_invalid(JSContext *c){
    JS_ThrowTypeError(c,"Unsupported permission descriptor");
    return media_promise(c,JS_GetException(c),1);
}
static JSValue capture_query(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)key;
    if(!identical(self,permissions)||!argc||!JS_IsObject(argv[0]))return capture_invalid(c);
    JSValue name=JS_GetPropertyStr(c,argv[0],"name");
    if(JS_IsException(name))return media_promise(c,JS_GetException(c),1);
    size_t len=0;const char *s=JS_ToCStringLen(c,&len,name);JS_FreeValue(c,name);
    if(!s)return media_promise(c,JS_GetException(c),1);
    unsigned bit=len==strlen(s)?(unsigned)capture_id(s):0;JS_FreeCString(c,s);
    if(!bit)return capture_invalid(c);
    if(capture_count>=CAPTURE_STATUS_LIMIT)return media_reject(c,"QuotaExceededError","Too many active permission views");
    JSValue status=JS_NewObjectProto(c,status_proto);
    if(JS_IsException(status))return JS_EXCEPTION;
    capture_status[capture_count++]=(CaptureStatus){JS_DupValue(c,status),bit};
    JS_SetPropertyStr(c,status,"onchange",JS_NULL);
    return media_promise(c,status,0);
}
static int permissions_changed(JSContext *c,int old){
    int count=capture_count;
    for(int i=0;i<count;i++){
        CaptureStatus *view=&capture_status[i];
        if(capture_granted(view->bit,old)==capture_granted(view->bit,grant_bits))continue;
        JSValue ev=new_event(c,"change",0,0,0,0);if(JS_IsException(ev))return -1;
        event_state(ev)->trusted=1;
        JSValue result=dispatch(c,view->object,ev);JS_FreeValue(c,ev);
        if(JS_IsException(result))return -1;
        JS_FreeValue(c,result);
    }
    return 0;
}
static JSValue capture_allows(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    if(!identical(self,document_policy))return JS_ThrowTypeError(c,"Expected a document policy");
    if(key>=2){
        JSValue list=JS_NewArray(c);unsigned j=0;
        for(unsigned i=0;i<3;i++)if(key==2||(page.capture_allowed&(1u<<i)))
            if(JS_SetPropertyUint32(c,list,j++,JS_NewString(c,device_names[i]))<0){
                JS_FreeValue(c,list);return JS_EXCEPTION;
            }
        return list;
    }
    if(!argc)return JS_ThrowTypeError(c,"Expected a feature name");
    size_t len=0;const char *s=JS_ToCStringLen(c,&len,argv[0]);if(!s)return JS_EXCEPTION;
    unsigned bit=len==strlen(s)?(unsigned)capture_id(s):0;JS_FreeCString(c,s);
    int allowed=!!(bit&page.capture_allowed);
    if(key==1){
        JSValue list=JS_NewArray(c);
        if(allowed&&JS_SetPropertyUint32(c,list,0,JS_NewString(c,(bit&page.capture_all)?"*":page.origin))<0){
            JS_FreeValue(c,list);return JS_EXCEPTION;
        }
        return list;
    }
    if(argc>1&&!JS_IsUndefined(argv[1])){
        const char *target=JS_ToCStringLen(c,&len,argv[1]);if(!target)return JS_EXCEPTION;
        char tuple[320];
        allowed=allowed&&len==strlen(target)&&origin_authority(target,tuple,sizeof tuple)&&
                ((bit&page.capture_all)||!strcmp(tuple,page.origin));
        JS_FreeCString(c,target);
    }
    return JS_NewBool(c,allowed);
}
static JSValue illegal_status(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int key){
    (void)self;(void)argc;(void)argv;(void)key;
    return JS_ThrowTypeError(c,"Illegal constructor");
}
static int permissions_init(JSContext *c,JSValue global,JSValue doc,JSValue navigator){
    status_proto=JS_NewObjectProto(c,proto_target);
    permissions=JS_NewObject(c);document_policy=JS_NewObject(c);
    if(JS_IsException(status_proto)||JS_IsException(permissions)||JS_IsException(document_policy))return -1;
    JSValue ctor=JS_NewCFunctionMagic(c,illegal_status,"PermissionStatus",0,JS_CFUNC_constructor_magic,0);
    if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,status_proto)<0){JS_FreeValue(c,ctor);return -1;}
    if(JS_SetPropertyStr(c,global,"PermissionStatus",ctor)<0)return -1;
    media_getset(c,status_proto,"name",capture_read,0,0);
    media_getset(c,status_proto,"state",capture_read,1,0);
    method(c,permissions,"query",capture_query,1,0);
    method(c,document_policy,"allowsFeature",capture_allows,1,0);
    method(c,document_policy,"getAllowlistForFeature",capture_allows,1,1);
    method(c,document_policy,"features",capture_allows,0,2);
    method(c,document_policy,"allowedFeatures",capture_allows,0,3);
    return JS_DefinePropertyValueStr(c,navigator,"permissions",JS_DupValue(c,permissions),JS_PROP_ENUMERABLE)<0||
           JS_DefinePropertyValueStr(c,doc,"permissionsPolicy",JS_DupValue(c,document_policy),JS_PROP_ENUMERABLE)<0||
           JS_DefinePropertyValueStr(c,doc,"featurePolicy",JS_DupValue(c,document_policy),JS_PROP_ENUMERABLE)<0;
}
static void permissions_end(JSContext *c){
    for(int i=0;i<capture_count;i++)JS_FreeValue(c,capture_status[i].object);
    JS_FreeValue(c,status_proto);JS_FreeValue(c,permissions);JS_FreeValue(c,document_policy);
}
#endif
