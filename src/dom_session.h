#ifndef LILT_DOM_SESSION_H
#define LILT_DOM_SESSION_H
/* Browser -> worker input is only a fixed click record with a wire node index.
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
    memcpy(&frame,&page,offsetof(ScriptPage,nodes));frame.count=sent_count;
    for(unsigned j=0;j<sent_count;j++){
        JNode *out=&frame.nodes[j];*out=page.nodes[source_ids[j]];
        if(out->parent<page.count)out->parent=wire_ids[out->parent];
    }
    return transfer(&frame,offsetof(ScriptPage,nodes)+sizeof(JNode)*sent_count,1);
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
        if(act.abi!=SCRIPT_ABI||act.sequence!=step||act.target>=sent_count||act.event!=SCRIPT_CLICK)return -1;
        unsigned i=source_ids[act.target];
        JNode *n=&page.nodes[i];
        if(strcmp(n->name,"button")&&strcmp(n->name,"input"))return -1;
        if(clock_gettime(CLOCK_MONOTONIC,&start))return -1;
        if(connected(i)){
            JSValue ret=dispatch_js(c,elements[i],0,NULL,1);
            if(JS_IsException(ret))return -1;
            JS_FreeValue(c,ret);
            if(jobs(c,rt)||collect(c,doc)||interrupt(rt,NULL))return -1;
        }
        if(send_frame())return -1;
    }
    return 0;
}
#endif
