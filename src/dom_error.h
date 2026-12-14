#ifndef LILT_DOM_ERROR_H
#define LILT_DOM_ERROR_H
/* Realm exceptions stay local to this document. Only a bounded error count,
 * never the thrown object, stack or a stringified page log, crosses the ABI.
 * A fault in an error handler must not recursively dispatch another error. */
static unsigned reporting_errors,total_reports;
static int realm_report(JSContext *c,JSValueConst exception,const char *file){
    if(total_reports>=SCRIPT_ERRORS||interrupt(JS_GetRuntime(c),NULL))return -1;
    total_reports++;
    if(reporting_errors){page.faults++;return 0;}
    reporting_errors=1;
    JSValue event=new_event(c,"error",3,0,1,0);
    int handled=-1;
    if(JS_IsException(event))goto done;
    event_state(event)->trusted=1;
    JSValue message=JS_ToString(c,exception);
    if(JS_IsException(message)){
        JS_FreeValue(c,JS_GetException(c));
        message=JS_NewString(c,"Uncaught exception");
    }
#ifdef LILT_ENTRY_FRAME
    if(!JS_IsException(message)
#ifndef LILT_BUNDLE_FRAME
       &&!trial_metrics->issue_kind
#endif
    ){
        const char *line=JS_ToCString(c,message);
        if(line){
#ifdef LILT_BUNDLE_FRAME
            entry_report(c,exception,line,&page,program_info,source_bytes);
#else
            entry_classify(line);
#endif
            JS_FreeCString(c,line);
        }
        else JS_FreeValue(c,JS_GetException(c));
    }
#endif
    if(JS_IsException(message)||
       JS_DefinePropertyValueStr(c,event,"message",message,JS_PROP_ENUMERABLE)<0||
       JS_DefinePropertyValueStr(c,event,"filename",JS_NewString(c,file),JS_PROP_ENUMERABLE)<0||
       JS_DefinePropertyValueStr(c,event,"lineno",JS_NewInt32(c,0),JS_PROP_ENUMERABLE)<0||
       JS_DefinePropertyValueStr(c,event,"colno",JS_NewInt32(c,0),JS_PROP_ENUMERABLE)<0||
       JS_DefinePropertyValueStr(c,event,"error",JS_DupValue(c,exception),JS_PROP_ENUMERABLE)<0)goto done;
    JSValue result=dispatch(c,ev_global,event);
    if(!JS_IsException(result)){
        handled=!JS_ToBool(c,result);
        if(!handled){
            page.faults++;
            JSValue msg=JS_GetPropertyStr(c,event,"message");
            const char *line=JS_ToCString(c,msg);
            if(line){log_add("error",line);JS_FreeCString(c,line);}else handled=-1;
            JS_FreeValue(c,msg);
        }
        JS_FreeValue(c,result);
    }
done:
    reporting_errors=0;JS_FreeValue(c,event);return handled;
}
static int report_pending(JSContext *c,const char *file){
    JSValue exception=JS_GetException(c);
    int result=realm_report(c,exception,file);
    JS_FreeValue(c,exception);
    return result;
}
static JSValue report_error(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)mode;
    if(!argc)return JS_ThrowTypeError(c,"Missing error value");
    if(realm_report(c,argv[0],page.address)<0)return JS_ThrowRangeError(c,"Document error limit");
    return JS_UNDEFINED;
}
#endif
