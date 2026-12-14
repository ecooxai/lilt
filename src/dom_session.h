#ifndef LILT_DOM_SESSION_H
#define LILT_DOM_SESSION_H
/* Browser -> worker input is a bounded local control record with a wire node index.
 * The only output is a length-checked prefix of the existing DOM schema. All
 * IDs here belong to the process pair, never to another origin or tab. */
static ScriptPage frame;
static unsigned wire_ids[NODES],source_ids[NODES],sent_count;
static int send_frame(unsigned sequence){
    for(unsigned i=0;i<page.count;i++){
        if(wire_ids[i]!=DETACHED)continue;
        if(!display_node(i))continue;
        if(sent_count>=WIRE_NODES)return -1;
        wire_ids[i]=sent_count;source_ids[sent_count++]=i;
    }
    memcpy(&frame,&page,offsetof(ScriptPage,nodes));frame.count=sent_count;frame.timer_ms=timers_delay();
    for(unsigned j=0;j<sent_count;j++){
        JNode *out=&frame.nodes[j];*out=page.nodes[source_ids[j]];
        unsigned id=source_ids[j];
        if(shadow_count){
            out->parent=display_node(id)?shadow_paint_parent(id):DETACHED;out->order=shadow_paint_order(id);
            if(slot_first[id])out->text[0]=0;
        }
        if(out->parent<page.count)out->parent=wire_ids[out->parent];
    }
    mse_prepare(&frame);
    if(frame.clip.bytes)frame.clip.node=wire_ids[frame.clip.node];
    if(frame.audio.bytes)frame.audio.node=wire_ids[frame.audio.node];
    if(!wire_seal(&frame,sequence?FRAME_ACTION:FRAME_INITIAL,sequence))return -1;
    return transfer(&frame,frame.frame_bytes,1)||mse_send(&frame);
}
static int notify_control(JSContext *c,JSValueConst target,const char *name){
    JSValue event=new_event(c,name,0,1,0,!strcmp(name,"input")||!strcmp(name,"click"));
    if(JS_IsException(event))return -1;
    JSValue result=dispatch(c,target,event);
    JS_FreeValue(c,event);int fail=JS_IsException(result);JS_FreeValue(c,result);
    return fail?-1:0;
}
/* Native media controls remain authoritative. These unidirectional snapshots
 * are emitted by the tab on actual decoded frames and clock transitions. */
static int playback_action(JSContext *c,unsigned i,const ScriptPlayback *state){
    if(!page.mse_allowed||strcmp(page.nodes[i].name,"video")||state->flags>PLAY_ALL||
       state->width>1280||state->height>720||state->pts_us<0||state->duration_us < -1||
       state->buffered_us<0||state->buffered_us>65000000||
       !!(state->flags&PLAY_FRAME)!=!!(state->width&&state->height))return -1;
    if(video_attached[i])return 0;
    ScriptPlayback old=playback[i];
    played_update(i,&old,state);
    playback[i]=*state;
    JSValueConst target=elements[i];
    int first=!(old.flags&PLAY_FRAME),has=!!(state->flags&PLAY_FRAME);
    int prev_paused=first||(old.flags&PLAY_PAUSED),paused=!!(state->flags&PLAY_PAUSED);
    int seeking=!!(state->flags&PLAY_SEEKING),was_seeking=!!(old.flags&PLAY_SEEKING);
    int ended=!!(state->flags&PLAY_ENDED);
    int waiting=!!(state->flags&PLAY_WAITING),was_waiting=!!(old.flags&PLAY_WAITING);
    if(playback_owns_src((int)i)){
        if((state->flags&PLAY_ERROR)||(!has&&!first)||ended){
            if(finish_play(c,1))return -1;
        }else if(has&&!seeking&&!paused&&finish_play(c,0))return -1;
    }
    if(state->flags&PLAY_ERROR)return mse_fire(c,target,"error");
    if(!has)return first?0:mse_fire(c,target,"emptied");
    if((first||old.duration_us!=state->duration_us)&&mse_fire(c,target,"durationchange"))return -1;
    if((first||old.width!=state->width||old.height!=state->height)&&mse_fire(c,target,"resize"))return -1;
    if(first&&(mse_fire(c,target,"loadedmetadata")||mse_fire(c,target,"loadeddata")||
               mse_fire(c,target,"canplay")||(!(state->flags&PLAY_PROGRESSIVE)&&mse_fire(c,target,"canplaythrough"))))return -1;
    if(state->buffered_us>old.buffered_us&&mse_fire(c,target,"progress"))return -1;
    if(waiting&&!was_waiting&&!paused&&mse_fire(c,target,"waiting"))return -1;
    if(seeking&&!was_seeking&&mse_fire(c,target,"seeking"))return -1;
    if(!first&&((old.flags^state->flags)&PLAY_MUTED)&&mse_fire(c,target,"volumechange"))return -1;
    if(!paused&&prev_paused&&mse_fire(c,target,"play"))return -1;
    if(!paused&&!seeking&&!waiting&&(prev_paused||was_seeking||was_waiting)&&mse_fire(c,target,"playing"))return -1;
    if(!seeking&&(was_seeking||old.pts_us!=state->pts_us||ended)&&mse_fire(c,target,"timeupdate"))return -1;
    if(!seeking&&was_seeking&&mse_fire(c,target,"seeked"))return -1;
    if(paused&&!prev_paused&&mse_fire(c,target,"pause"))return -1;
    if(ended&&!(old.flags&PLAY_ENDED)&&mse_fire(c,target,"ended"))return -1;
    return 0;
}
static int control_action(JSContext *c,unsigned i,const ScriptAction *act){
    JSValue target=elements[i];int field=page.nodes[i].field;
    if(field==SCRIPT_CLICK||field==SCRIPT_CHECK){
        if(field==SCRIPT_CLICK&&act->event!=SCRIPT_CLICK)return -1;
        if(field==SCRIPT_CHECK){
            if(act->event!=SCRIPT_CHECK&&act->event!=SCRIPT_UNCHECK)return -1;
            if(JS_SetPropertyStr(c,target,"checked",JS_NewBool(c,act->event==SCRIPT_CHECK))<0)return -1;
        }
        activation_available=field==SCRIPT_CLICK;
        JSValue result=dispatch_js(c,target,0,NULL,1);
        activation_available=0;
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
    if(send_frame(0))return -1;
    for(unsigned step=1;step<=SCRIPT_ACTIONS;step++){
        ScriptAction act;
        if(transfer(&act,sizeof act,0))return 0;
        if(act.document_id!=page.document_id||act.abi!=SCRIPT_ABI||act.sequence!=step||!memchr(act.value,0,sizeof act.value))return -1;
        if(clock_gettime(CLOCK_MONOTONIC,&start))return -1;
        page.media_action=MEDIA_NONE;page.media_seek_us=0;
        if(act.sources>SOURCE_ALL||media_set_flags(c,(int)act.sources))return -1;
        if(act.viewport.scripting!=page.viewport.scripting)return -1;
        if(act.event!=SCRIPT_RESIZE&&(act.boxes||act.scroll!=0||!viewport_same(act.viewport,page.viewport)))return -1;
        if(act.event==SCRIPT_RESIZE){
            if(act.target!=UINT32_MAX||*act.value||page.hidden||!viewport_valid(act.viewport)||
               act.boxes!=sent_count||!isfinite(act.scroll)||act.scroll<0||act.scroll>8388608)return -1;
            ScriptBox boxes[WIRE_NODES];
            if(act.boxes&&transfer(boxes,act.boxes*sizeof *boxes,0))return -1;
#if LILT_FILE_CLASSIC
            /* A fresh host paint supersedes the synchronous read-through. */
            style_generation++;
            if(act.boxes)style_committed=style_generation;
#endif
            for(unsigned j=0;j<act.boxes;j++){
                if(!layout_valid(boxes[j]))return -1;
                page.nodes[source_ids[j]].box=boxes[j];
            }
            int scroll_changed=act.scroll!=geometry_scroll;
            geometry_scroll=act.scroll;
            if(!viewport_same(page.viewport,act.viewport)&&viewport_update(c,act.viewport))return -1;
            if(layout_deliver(c,scroll_changed))return -1;
        }else if(act.event==SCRIPT_SOURCES){
            if(act.target!=UINT32_MAX||*act.value)return -1;
        }else if(act.event==SCRIPT_HIDE||act.event==SCRIPT_SHOW){
            unsigned hidden=act.event==SCRIPT_HIDE;
            if(act.target!=UINT32_MAX||*act.value||page.hidden==hidden)return -1;
            page.hidden=hidden;
            if(notify_control(c,doc,"visibilitychange"))return -1;
        }else if(act.event==SCRIPT_TIMER){
            if(act.target!=UINT32_MAX||*act.value||page.hidden||!frame.timer_ms||timers_fire(c,rt))return -1;
        }else{
            if(act.target>=sent_count)return -1;
            unsigned i=source_ids[act.target];
            if(act.event==SCRIPT_PLAYBACK){
                if(*act.value||(connected(i)&&playback_action(c,i,&act.playback)))return -1;
            }else if(!page.nodes[i].field||(connected(i)&&control_action(c,i,&act)))return -1;
        }
        if(jobs(c,rt))return -1;
#ifdef LILT_TEST_NETWORK
        if(fetch_drain(c,rt,step))return -1;
#endif
        if(collect(c,doc)||interrupt(rt,NULL))return -1;
        if(send_frame(step))return -1;
    }
    return 0;
}
#endif
