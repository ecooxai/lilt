#ifndef LILT_DOM_CONSOLE_H
#define LILT_DOM_CONSOLE_H
/* A bounded in-memory page log, not stdout. No inspection of object getters,
 * no clipboard, disk or shell. The browser marks these lines as page content. */
enum { LOG_GROUP=7,LOG_END,LOG_CLEAR,LOG_COUNT,LOG_RESET,LOG_TIME,LOG_ELAPSED,LOG_FINISH };
typedef struct {char label[64];unsigned count;double since;int timing;} LogLabel;
static LogLabel labels[16];
static unsigned log_indent;
static void log_add(const char *type,const char *line){
    ScriptLog *log=&page.log;
    if(log->count==SCRIPT_LINES){
        memmove(log->lines,log->lines+1,(SCRIPT_LINES-1)*SCRIPT_WIDTH);log->count--;
    }
    char *dst=log->lines[log->count++];memset(dst,0,SCRIPT_WIDTH);
    size_t at=(size_t)snprintf(dst,SCRIPT_WIDTH,"%-6s %*s",type,(int)(log_indent*2),"");
    const unsigned char *s=(const unsigned char *)line;
    while(*s&&at+1<SCRIPT_WIDTH){
        if(*s<32||*s==127){dst[at++]=' ';s++;continue;}
        size_t n=*s<128?1:*s<224?2:*s<240?3:4;
        size_t k=1;while(k<n&&(s[k]&192)==128)k++;
        if(k<n||at+n>=SCRIPT_WIDTH)break;
        memcpy(dst+at,s,n);s+=n;at+=n;
    }
}
static double log_clock(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000.+t.tv_nsec/1e6;
}
static JSValue console_call(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;
    if(mode==LOG_CLEAR){memset(&page.log,0,sizeof page.log);log_indent=0;return JS_UNDEFINED;}
    if(mode==LOG_END){if(log_indent)log_indent--;return JS_UNDEFINED;}
    char line[SCRIPT_WIDTH]={0};
    if(mode>=LOG_COUNT){
        const char *name=argc?JS_ToCString(c,argv[0]):"default";
        if(!name)return JS_EXCEPTION;
        char label[64];snprintf(label,sizeof label,"%s",name);
        if(argc)JS_FreeCString(c,name);
        if(!label[0])strcpy(label," ");
        LogLabel *slot=NULL;
        for(int i=0;i<16;i++){
            if(!strcmp(labels[i].label,label)){slot=&labels[i];break;}
            if(!slot&&!labels[i].label[0])slot=&labels[i];
        }
        if(!slot){log_add("warn","Page counter limit");return JS_UNDEFINED;}
        if(!slot->label[0])memcpy(slot->label,label,strlen(label)+1);
        if(mode==LOG_RESET){slot->count=0;return JS_UNDEFINED;}
        if(mode==LOG_COUNT)snprintf(line,sizeof line,"%s: %u",label,++slot->count);
        else if(mode==LOG_TIME){
            if(slot->timing)log_add("warn","Timer already exists");
            else{slot->timing=1;slot->since=log_clock();}
            return JS_UNDEFINED;
        }else{
            if(!slot->timing){log_add("warn","No such timer");return JS_UNDEFINED;}
            snprintf(line,sizeof line,"%s: %.2f ms",label,log_clock()-slot->since);
            if(mode==LOG_FINISH)slot->timing=0;
        }
        log_add("info",line);return JS_UNDEFINED;
    }
    if(mode==5){
        if(argc&&JS_ToBool(c,argv[0]))return JS_UNDEFINED;
        strcpy(line,"Assertion failed");
    }
    for(int i=mode==5;i<argc;i++){
        size_t at=strlen(line);
        if(at+2>=sizeof line)break;
        const char *value=NULL,*raw=NULL;
        if(JS_IsObject(argv[i]))value=JS_IsFunction(c,argv[i])?"[function]":"[object]";
        else if(JS_IsSymbol(argv[i]))value="[symbol]";
        else value=raw=JS_ToCString(c,argv[i]);
        if(!value)return JS_EXCEPTION;
        if(at)line[at++]=' ';
        snprintf(line+at,sizeof line-at,"%s",value);
        if(raw)JS_FreeCString(c,raw);
    }
    const char *levels[]={"log","info","warn","error","debug","assert","trace","group"};
    log_add(levels[mode],line);if(mode==LOG_GROUP&&log_indent<6)log_indent++;
    return JS_UNDEFINED;
}
static int console_start(JSContext *c,JSValue global){
    const char *methods[]={"log","info","warn","error","debug","assert","trace","group","groupEnd",
                           "clear","count","countReset","time","timeLog","timeEnd"};
    JSValue o=JS_NewObject(c);if(JS_IsException(o))return -1;
    for(unsigned i=0;i<sizeof methods/sizeof methods[0];i++)method(c,o,methods[i],console_call,0,(int)i);
    method(c,o,"dir",console_call,1,0);method(c,o,"dirxml",console_call,1,0);
    method(c,o,"table",console_call,1,0);method(c,o,"groupCollapsed",console_call,0,LOG_GROUP);
    return JS_SetPropertyStr(c,global,"console",o)<0;
}
#endif
