#ifndef LILT_DOM_SESSION_H
#define LILT_DOM_SESSION_H
/* Browser -> worker input is a bounded local control record with a wire node index.
 * The only output is a length-checked prefix of the existing DOM schema. All
 * IDs here belong to the process pair, never to another origin or tab. */
static ScriptPage frame;
static unsigned wire_ids[NODES],source_ids[NODES],sent_count;
static int send_frame(void){
    for(unsigned i=0;i<page.count;i++){
        if(wire_ids[i]!=DETACHED)continue;
        int kind=node_kind(page.nodes[i].name);
        if((kind!=1&&kind!=3)||!connected(i))continue;
        wire_ids[i]=sent_count;source_ids[sent_count++]=i;
    }
    memcpy(&frame,&page,offsetof(ScriptPage,nodes));frame.count=sent_count;frame.timer_ms=timers_delay();
    for(unsigned j=0;j<sent_count;j++){
        JNode *out=&frame.nodes[j];*out=page.nodes[source_ids[j]];
        if(out->parent<page.count)out->parent=wire_ids[out->parent];
    }
    mse_prepare(&frame);
    return transfer(&frame,offsetof(ScriptPage,nodes)+sizeof(JNode)*sent_count,1)||mse_send(&frame);
}
static int notify_control(JSContext *c,JSValueConst target,const char *name){
    JSValue event=new_event(c,name,0,1,0,!strcmp(name,"input"));
    if(JS_IsException(event))return -1;
    JSValue result=dispatch(c,target,event);
    JS_FreeValue(c,event);int fail=JS_IsException(result);JS_FreeValue(c,result);
    return fail?-1:0;
}
static int control_action(JSContext *c,unsigned i,const ScriptAction *act){
    JSValue target=elements[i];int field=page.nodes[i].field;
    if(field==SCRIPT_CLICK||field==SCRIPT_CHECK){
        if(field==SCRIPT_CLICK&&act->event!=SCRIPT_CLICK)return -1;
        if(field==SCRIPT_CHECK){
            if(act->event!=SCRIPT_CHECK&&act->event!=SCRIPT_UNCHECK)return -1;
            if(JS_SetPropertyStr(c,target,"checked",JS_NewBool(c,act->event==SCRIPT_CHECK))<0)return -1;
        }
        JSValue result=dispatch_js(c,target,0,NULL,1);
        if(JS_IsException(result))return -1;
        JS_FreeValue(c,result);
        if(field==SCRIPT_CLICK)return 0;
    }else{
        if(field==SCRIPT_INPUT){
            if(act->event!=SCRIPT_INPUT&&act->event!=SCRIPT_CHANGE)return -1;
        }else if(field!=SCRIPT_SELECT||act->event!=SCRIPT_SELECT)return -1;
        if(JS_SetPropertyStr(c,target,"value",JS_NewString(c,act->value))<0)return -1;
    }
    if(act->event!=SCRIPT_CHANGE&&notify_control(c,target,"input"))return -1;
    if(act->event!=SCRIPT_INPUT&&notify_control(c,target,"change"))return -1;
    return 0;
}
static int run_local_events(JSContext *c,JSRuntime *rt,JSValue doc,unsigned original){
    sent_count=original;
    for(unsigned i=0;i<NODES;i++){
        wire_ids[i]=i<original?i:DETACHED;source_ids[i]=i;
    }
    if(send_frame())return -1;
    for(unsigned step=1;step<=SCRIPT_ACTIONS;step++){
        ScriptAction act;
        if(transfer(&act,sizeof act,0))return 0;
        if(act.document_id!=page.document_id||act.abi!=SCRIPT_ABI||act.sequence!=step||!memchr(act.value,0,sizeof act.value))return -1;
        if(clock_gettime(CLOCK_MONOTONIC,&start))return -1;
        if(act.sources>SOURCE_ALL||media_set_flags(c,(int)act.sources))return -1;
        if(act.event==SCRIPT_SOURCES){
            if(act.target!=UINT32_MAX||*act.value)return -1;
        }else if(act.event==SCRIPT_TIMER){
            if(act.target!=UINT32_MAX||*act.value||!frame.timer_ms||timers_fire(c,rt))return -1;
        }else{
            if(act.target>=sent_count)return -1;
            unsigned i=source_ids[act.target];
            if(!page.nodes[i].field||(connected(i)&&control_action(c,i,&act)))return -1;
        }
        if(jobs(c,rt)||collect(c,doc)||interrupt(rt,NULL))return -1;
        if(send_frame())return -1;
    }
    return 0;
}
#endif
