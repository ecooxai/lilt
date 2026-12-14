#ifndef LILT_DOM_OBSERVE_H
#define LILT_DOM_OBSERVE_H
/* A reflow is reported only by the authenticated local GTK worker pair.
 * Coalesce registrations, never poll. No element URLs, handles or capture
 * data are sent with geometry. Axis-aligned layout and one viewport only. */
enum { GEOM_LIMIT=16, GEOM_TARGETS=64, GEOM_STEPS=32,
       G_RESIZE=0,G_INTERSECTION=1,G_R_ENTRY=2,G_I_ENTRY=3,G_SIZE=4 };
typedef struct {
    int node,choice;
    int previous,visible;
    double width,height;
    unsigned generation;
} LayoutWatch;
typedef struct { double px[4]; unsigned relative; } GeoInset;
typedef struct {
    JSValue object,callback;
    int kind,root;
    GeoInset root_margin,scroll_margin;
    double thresholds[GEOM_STEPS];
    unsigned steps,count;
    LayoutWatch list[GEOM_TARGETS];
} LayoutListener;
static LayoutListener geometry[GEOM_LIMIT];
static JSValue geom_proto[5],geometry_freeze;
static unsigned layout_count,layout_total,layout_serial;
static int geom_put(JSContext *c,JSValue o,const char *name,JSValue v){
    return JS_IsException(v)||JS_DefinePropertyValueStr(c,o,name,v,JS_PROP_ENUMERABLE)<0;
}
static JSValue geom_lock(JSContext *c,JSValue o){
    JSValue out=JS_Call(c,geometry_freeze,JS_UNDEFINED,1,&o);
    JS_FreeValue(c,o);return out;
}
static int geom_threshold(JSContext *c,LayoutListener *obs,JSValueConst value){
    double x;
    if(JS_ToFloat64(c,&x,value)<0)return -1;
    if(!isfinite(x)){JS_ThrowTypeError(c,"Invalid threshold");return -1;}
    if(x<0||x>1||obs->steps>=GEOM_STEPS){JS_ThrowRangeError(c,"Intersection thresholds out of range");return -1;}
    unsigned j=obs->steps++;
    while(j>0&&x<obs->thresholds[j-1]){obs->thresholds[j]=obs->thresholds[j-1];j--;}
    obs->thresholds[j]=x;return 0;
}
static int geom_sequence(JSContext *c,LayoutListener *obs,JSValueConst value){
    if(JS_IsUndefined(value))return 0;
    if(!JS_IsObject(value))return geom_threshold(c,obs,value);
    JSValue get=JS_GetProperty(c,value,params_it);
    if(JS_IsException(get))return -1;
    if(JS_IsUndefined(get)||JS_IsNull(get)){JS_FreeValue(c,get);return geom_threshold(c,obs,value);}
    JSValue iterator=JS_Call(c,get,value,0,NULL);JS_FreeValue(c,get);
    if(JS_IsException(iterator))return -1;
    if(!JS_IsObject(iterator)){
        JS_FreeValue(c,iterator);JS_ThrowTypeError(c,"Invalid threshold iterable");return -1;
    }
    JSValue next=JS_GetPropertyStr(c,iterator,"next");
    int ok=0;
    if(!JS_IsException(next))for(;;){
        JSValue e=JS_Call(c,next,iterator,0,NULL);
        if(JS_IsException(e))break;
        if(!JS_IsObject(e)){JS_FreeValue(c,e);JS_ThrowTypeError(c,"Invalid iterator result");break;}
        int done=bool_property(c,e,"done");
        if(done){JS_FreeValue(c,e);ok=done>0;break;}
        JSValue v=JS_GetPropertyStr(c,e,"value");JS_FreeValue(c,e);
        if(JS_IsException(v))break;
        int failed=geom_threshold(c,obs,v);JS_FreeValue(c,v);if(failed)break;
    }
    JS_FreeValue(c,next);JS_FreeValue(c,iterator);
    return ok?0:-1;
}
static int geom_margins(GeoInset *set,const char *s){
    static const struct {const char *unit;double scale;} lengths[]={
        {"px",1},{"in",96},{"cm",96/2.54},{"mm",96/25.4},{"q",96/101.6},{"pt",96/72.},{"pc",16}
    };
    int count=0;MqInput q={mq_skip(s),0,{0}};
    while(*q.p){
        double x;
        if(count>=4||!mq_number(&q,&x)||fabs(x)>1000000)return -1;
        if(*q.p=='%'){set->relative|=1u<<count;q.p++;}
        else{
            const char *unit=q.p;
            for(unsigned k=0;k<sizeof lengths/sizeof *lengths;k++){
                size_t len=strlen(lengths[k].unit);
                if(!strncasecmp(q.p,lengths[k].unit,len)){
                    x=floor(x*lengths[k].scale);q.p+=len;break;
                }
            }
            if(q.p==unit||fabs(x)>1000000)return -1;
        }
        if(*q.p&&!mq_space(*q.p))return -1;
        set->px[count++]=x;q.p=mq_skip(q.p);
    }
    for(int i=count;i<4;i++){
        int copy=count<=1?0:i-2;
        set->px[i]=set->px[copy];
        if(set->relative&(1u<<copy))set->relative|=1u<<i;
    }
    return 0;
}
static int geom_margin_option(JSContext *c,JSValue opts,const char *key,GeoInset *set){
    JSValue margin=JS_GetPropertyStr(c,opts,key);
    if(JS_IsException(margin))return -1;
    if(!JS_IsUndefined(margin)){
        size_t len=0;const char *s=JS_ToCStringLen(c,&len,margin);
        if(!s){JS_FreeValue(c,margin);return -1;}
        int bad=len>256||memchr(s,0,len)||geom_margins(set,s);
        JS_FreeCString(c,s);
        if(bad){
            JS_FreeValue(c,margin);
            throw_dom(c,"SyntaxError","Expected one to four absolute or percentage lengths");return -1;
        }
    }
    JS_FreeValue(c,margin);return 0;
}
static int geom_options(JSContext *c,LayoutListener *obs,JSValue opts){
    obs->root=-1;
    if(JS_IsUndefined(opts)||JS_IsNull(opts))return 0;
    if(!JS_IsObject(opts)){JS_ThrowTypeError(c,"Expected observer options");return -1;}
    JSValue root=JS_GetPropertyStr(c,opts,"root");
    if(JS_IsException(root))return -1;
    if(!JS_IsUndefined(root)&&!JS_IsNull(root)){
        if(identical(root,ev_doc))obs->root=-2;
        else{
            int id=node_id(root);
            if(id<0||node_kind(page.nodes[id].name)!=1){
                JS_FreeValue(c,root);JS_ThrowTypeError(c,"Expected a document or element root");return -1;
            }
            obs->root=id;
        }
    }
    JS_FreeValue(c,root);
    if(geom_margin_option(c,opts,"rootMargin",&obs->root_margin)||
       geom_margin_option(c,opts,"scrollMargin",&obs->scroll_margin))return -1;
    JSValue v=JS_GetPropertyStr(c,opts,"threshold");
    if(JS_IsException(v))return -1;
    int failed=geom_sequence(c,obs,v);JS_FreeValue(c,v);
    if(failed)return -1;
    int visibility=bool_property(c,opts,"trackVisibility");
    if(visibility<0)return -1;
    if(visibility){throw_dom(c,"NotSupportedError","Occlusion tracking is unavailable");return -1;}
    return 0;
}
static int geom_margin_property(JSContext *c,JSValue o,const char *key,const GeoInset *set){
    char text[200];unsigned n=0;
    for(int i=0;i<4;i++){
        int k=snprintf(text+n,sizeof text-n,"%s%.12g%s",i?" ":"",set->px[i]==0?0:set->px[i],
                       set->relative&(1u<<i)?"%":"px");
        if(k<0||(unsigned)k>=sizeof text-n){JS_ThrowRangeError(c,"Root margin serialization");return -1;}
        n+=(unsigned)k;
    }
    return geom_put(c,o,key,JS_NewString(c,text))?-1:0;
}
static int geom_define_options(JSContext *c,JSValue o,LayoutListener *obs){
    JSValueConst root=obs->root<0?(obs->root==-1?JS_NULL:ev_doc):elements[obs->root];
    if(geom_put(c,o,"root",JS_DupValue(c,root))||
       geom_margin_property(c,o,"rootMargin",&obs->root_margin)||
       geom_margin_property(c,o,"scrollMargin",&obs->scroll_margin)||
       geom_put(c,o,"trackVisibility",JS_NewBool(c,0))||geom_put(c,o,"delay",JS_NewInt32(c,0)))return -1;
    JSValue ts=JS_NewArray(c);if(JS_IsException(ts))return -1;
    if(!obs->steps)obs->steps=1;
    for(unsigned k=0;k<obs->steps;k++)
        if(JS_DefinePropertyValueUint32(c,ts,k,JS_NewFloat64(c,obs->thresholds[k]),JS_PROP_C_W_E)<0){
            JS_FreeValue(c,ts);return -1;
        }
    return geom_put(c,o,"thresholds",geom_lock(c,ts));
}
static JSValue geom_ctor(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    if(mode>G_INTERSECTION)return JS_ThrowTypeError(c,"Illegal constructor");
    if(!argc||!JS_IsFunction(c,args[0]))return JS_ThrowTypeError(c,"Expected observer callback");
    LayoutListener spec={.kind=mode,.root=-1};
    if(mode==G_INTERSECTION&&argc>1&&geom_options(c,&spec,args[1]))return JS_EXCEPTION;
    JSValue p=JS_GetPropertyStr(c,self,"prototype");
    if(JS_IsException(p))return JS_EXCEPTION;
    JSValue o=JS_NewObjectProto(c,JS_IsObject(p)?p:geom_proto[mode]);JS_FreeValue(c,p);
    if(JS_IsException(o))return JS_EXCEPTION;
    if(mode==G_INTERSECTION&&geom_define_options(c,o,&spec)){JS_FreeValue(c,o);return JS_EXCEPTION;}
    if(layout_count>=GEOM_LIMIT){
        JS_FreeValue(c,o);return JS_ThrowRangeError(c,"Layout observer limit");
    }
    spec.object=JS_DupValue(c,o);spec.callback=JS_DupValue(c,args[0]);
    geometry[layout_count++]=spec;return o;
}
static JSValue geom_control(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int kind=mode/4;mode%=4;
    LayoutListener *o=NULL;
    for(unsigned i=0;i<layout_count;i++)
        if(geometry[i].kind==kind&&identical(geometry[i].object,self)){o=&geometry[i];break;}
    if(!o)return JS_ThrowTypeError(c,"Expected a layout observer");
    if(mode==2){layout_total-=o->count;o->count=0;return JS_UNDEFINED;}
    if(mode==3)return JS_NewArray(c); /* Each accepted batch delivers synchronously. */
    int id=argc?node_id(args[0]):-1;
    if(id<0||node_kind(page.nodes[id].name)!=1)return JS_ThrowTypeError(c,"Expected an element");
    int choice=0;
    if(!mode&&!kind&&argc>1&&!JS_IsUndefined(args[1])&&!JS_IsNull(args[1])){
        if(!JS_IsObject(args[1]))return JS_ThrowTypeError(c,"Expected box options");
        JSValue box=JS_GetPropertyStr(c,args[1],"box");
        if(JS_IsException(box))return JS_EXCEPTION;
        if(!JS_IsUndefined(box)){
            size_t n=0;const char *s=JS_ToCStringLen(c,&n,box);
            if(!s){JS_FreeValue(c,box);return JS_EXCEPTION;}
            choice=memchr(s,0,n)?-1:!strcmp(s,"content-box")?0:!strcmp(s,"border-box")?1:
                !strcmp(s,"device-pixel-content-box")?2:-1;
            JS_FreeCString(c,s);
        }
        JS_FreeValue(c,box);
        if(choice<0)return JS_ThrowTypeError(c,"Invalid resize box");
    }
    unsigned k=0;while(k<o->count&&o->list[k].node!=id)k++;
    if(mode==1){
        if(k<o->count){
            o->count--;layout_total--;
            memmove(o->list+k,o->list+k+1,(o->count-k)*sizeof(LayoutWatch));
        }
        return JS_UNDEFINED;
    }
    if(k<o->count&&o->list[k].choice==choice)return JS_UNDEFINED;
    if(layout_serial>=65536|| (k==o->count&&layout_total>=GEOM_TARGETS))
        return JS_ThrowRangeError(c,"Observed target limit");
    if(k==o->count){o->count++;layout_total++;}
    o->list[k]=(LayoutWatch){.node=id,.choice=choice,.previous=-1,.generation=++layout_serial};
    return JS_UNDEFINED;
}
static JSValue geom_size(JSContext *c,double w,double h){
    JSValue size=JS_NewObjectProto(c,geom_proto[G_SIZE]);
    if(JS_IsException(size))return size;
    if(geom_put(c,size,"inlineSize",JS_NewFloat64(c,w))||geom_put(c,size,"blockSize",JS_NewFloat64(c,h))){
        JS_FreeValue(c,size);return JS_EXCEPTION;
    }
    JSValue array=JS_NewArray(c);
    if(JS_IsException(array)){JS_FreeValue(c,size);return JS_EXCEPTION;}
    if(JS_DefinePropertyValueUint32(c,array,0,size,JS_PROP_C_W_E)<0){JS_FreeValue(c,array);return JS_EXCEPTION;}
    return geom_lock(c,array);
}
static JSValue geom_resize(JSContext *c,LayoutWatch *t){
    ScriptBox b=has_box(t->node)?page.nodes[t->node].box:(ScriptBox){0};
    double scale=page.viewport.scale/1000.;
    double widths[]={b.iw,b.w,round(b.iw*scale)},heights[]={b.ih,b.h,round(b.ih*scale)};
    double w=widths[t->choice],h=heights[t->choice];
    t->previous=0;
    if(w==t->width&&h==t->height)return JS_UNDEFINED;
    t->width=w;t->height=h;
    JSValue entry=JS_NewObjectProto(c,geom_proto[G_R_ENTRY]);
    if(JS_IsException(entry))return entry;
    DomBox r={b.dx,b.dy,b.iw,b.ih};
    const char *keys[]={"contentBoxSize","borderBoxSize","devicePixelContentBoxSize"};
    if(geom_put(c,entry,"target",JS_DupValue(c,elements[t->node]))||
       geom_put(c,entry,"contentRect",rect_new(c,r,0)))goto fail;
    for(int k=0;k<3;k++)
        if(geom_put(c,entry,keys[k],geom_size(c,widths[k],heights[k])))goto fail;
    return entry;
fail:
    JS_FreeValue(c,entry);return JS_EXCEPTION;
}
/* Edge contact counts as an intersection with zero area. Missing boxes
 * never count, even where their returned zero rectangles would overlap. */
static int geom_clip(DomBox *r,DomBox clip){
    double x=fmax(r->x,clip.x),y=fmax(r->y,clip.y);
    double x1=fmin(r->x+r->w,clip.x+clip.w),y1=fmin(r->y+r->h,clip.y+clip.h);
    if(x1<x||y1<y)return 0;
    *r=(DomBox){x,y,x1-x,y1-y};
    return 1;
}
/* Root and scroll margins independently resolve against the undilated
 * width. Overflow:clip clips, but does not create a scroll container. */
static DomBox geom_boundary(int id){
    if(id<0)return (DomBox){0,0,page.viewport.width,page.viewport.height};
    DomBox box=element_rect(id);
    ScriptBox b=page.nodes[id].box;
    if(b.clip&&has_box(id)){box.x+=b.bx;box.y+=b.by;box.w=b.cw;box.h=b.ch;}
    return box;
}
static void geom_extend(DomBox *r,const GeoInset *inset,double width){
    double x[4];
    for(int k=0;k<4;k++)x[k]=inset->px[k]*((inset->relative&(1u<<k))?width/100:1);
    r->x-=x[3];r->w+=x[1]+x[3];r->y-=x[0];r->h+=x[0]+x[2];
}
static JSValue geom_intersect(JSContext *c,LayoutListener *o,LayoutWatch *t,double stamp){
    DomBox root=geom_boundary(o->root);
    double width=root.w;
    geom_extend(&root,&o->root_margin,width);
    if(o->root<0||page.nodes[o->root].box.clip==1)geom_extend(&root,&o->scroll_margin,width);
    int positive=root.w>=0&&root.h>=0;
    if(!positive)root=(DomBox){0};
    DomBox bounds=element_rect(t->node),r=bounds;
    int ok=positive&&has_box(t->node)&&(o->root<0||has_box(o->root));
    int matched=o->root<0;
    unsigned j=(unsigned)t->node;
    for(unsigned i=0;i<page.count&&ok;i++){
        unsigned p=slot_for[j]?slot_for[j]-1:shadow_parent(j);
        if(p>=page.count)break;
        if((int)p==o->root){matched=1;break;}
        if(page.nodes[p].box.clip){
            DomBox clip=geom_boundary((int)p);
            if(page.nodes[p].box.clip==1)geom_extend(&clip,&o->scroll_margin,clip.w);
            ok=clip.w>=0&&clip.h>=0&&geom_clip(&r,clip);
        }
        j=p;
    }
    ok=ok&&matched&&geom_clip(&r,root);
    if(!ok)r=(DomBox){0};
    double area=bounds.w*bounds.h;
    double ratio=area>0?fmin(1.,r.w*r.h/area):(double)ok;
    int k=0;while(k<(int)o->steps&&o->thresholds[k]<=ratio)k++;
    if(k==t->previous&&ok==t->visible)return JS_UNDEFINED;
    t->previous=k;t->visible=ok;
    JSValue entry=JS_NewObjectProto(c,geom_proto[G_I_ENTRY]);
    if(JS_IsException(entry))return entry;
    if(geom_put(c,entry,"target",JS_DupValue(c,elements[t->node]))||
       geom_put(c,entry,"time",JS_NewFloat64(c,stamp))||
       geom_put(c,entry,"isIntersecting",JS_NewBool(c,ok))||
       geom_put(c,entry,"intersectionRatio",JS_NewFloat64(c,ratio))||
       geom_put(c,entry,"boundingClientRect",rect_new(c,bounds,0))||
       geom_put(c,entry,"intersectionRect",rect_new(c,r,0))||
       geom_put(c,entry,"rootBounds",rect_new(c,root,0))){
        JS_FreeValue(c,entry);return JS_EXCEPTION;
    }
    return entry;
}
static int layout_watch(JSContext *c){
    int flags=geometry_read?BOX_METRICS:0;
    for(unsigned j=0;j<layout_count;j++){
        LayoutListener *o=&geometry[j];
        if(!o->count)continue;
        flags|=o->kind?BOX_INTERSECTION:BOX_RESIZE;
        for(unsigned i=0;i<o->count;i++)if(o->list[i].previous<0)flags|=BOX_INITIAL;
    }
    for(int i=0;i<observer_count;i++){
        Observer *l=&observers[i];
        if(!l->removed&&!strcmp(l->name,"scroll")&&
           (identical(l->target,ev_global)||identical(l->target,ev_doc)))return flags|BOX_SCROLL;
    }
    JSAtom key=JS_NewAtom(c,"onscroll");
    int win=JS_HasProperty(c,ev_global,key),doc=win<0?-1:JS_HasProperty(c,ev_doc,key);
    JS_FreeAtom(c,key);
    return win<0||doc<0?-1:(win||doc?flags|BOX_SCROLL:flags);
}
static int layout_deliver(JSContext *c,int scrolled){
    unsigned end=layout_serial,n=layout_count;
    if(scrolled&&(page.layout_watch&BOX_SCROLL)){
        JSValue ev=new_event(c,"scroll",0,1,0,0);
        if(JS_IsException(ev))return -1;
        EventState *state=event_state(ev);if(state)state->trusted=1;
        JSValue out=dispatch(c,ev_doc,ev);JS_FreeValue(c,ev);
        if(JS_IsException(out))return -1;
        JS_FreeValue(c,out);
    }
    double stamp=(double)(now_ticks()-clock_origin);
    for(int kind=G_RESIZE;kind<=G_INTERSECTION;kind++)for(unsigned i=0;i<n;i++){
        LayoutListener *o=geometry+i;
        if(!o->count||o->kind!=kind)continue;
        JSValue batch=JS_UNDEFINED;unsigned pushed=0;
        for(unsigned j=0;j<o->count;j++){
            LayoutWatch *t=&o->list[j];
            if(t->generation>end)continue;
            JSValue row=kind?geom_intersect(c,o,t,stamp):geom_resize(c,t);
            if(JS_IsUndefined(row))continue;
            if(JS_IsException(row)){JS_FreeValue(c,batch);return -1;}
            if(!pushed)batch=JS_NewArray(c);
            if(JS_IsException(batch)){JS_FreeValue(c,row);return -1;}
            if(JS_DefinePropertyValueUint32(c,batch,pushed++,row,JS_PROP_C_W_E)<0){
                JS_FreeValue(c,batch);return -1;
            }
        }
        if(!pushed)continue;
        JSValueConst args[2]={batch,o->object};
        JSValue result=JS_Call(c,o->callback,o->object,2,args);
        JS_FreeValue(c,batch);
        if(JS_IsException(result)){
            if(report_pending(c,page.address)<0)return -1;
        }else JS_FreeValue(c,result);
    }
    return 0;
}
static int layout_begin(JSContext *c,JSValue global){
    JSValue object=JS_GetPropertyStr(c,global,"Object");
    geometry_freeze=JS_GetPropertyStr(c,object,"freeze");JS_FreeValue(c,object);
    if(!JS_IsFunction(c,geometry_freeze))return -1;
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);
    JS_FreeValue(c,tag);JS_FreeValue(c,sym);
    const char *names[]={"ResizeObserver","IntersectionObserver","ResizeObserverEntry","IntersectionObserverEntry","ResizeObserverSize"};
    for(int i=0;i<5;i++){
        JSValue p=geom_proto[i]=JS_NewObject(c);
        JSValue ctor=JS_NewCFunctionMagic(c,geom_ctor,names[i],i<2,JS_CFUNC_constructor_magic,i);
        if(JS_IsException(p)||JS_IsException(ctor)||JS_SetConstructor(c,ctor,p)<0||
           JS_DefinePropertyValue(c,p,key,JS_NewString(c,names[i]),JS_PROP_CONFIGURABLE)<0){
            JS_FreeValue(c,ctor);JS_FreeAtom(c,key);return -1;
        }
        if(JS_SetPropertyStr(c,global,names[i],ctor)<0){JS_FreeAtom(c,key);return -1;}
        if(i<2){
            method(c,p,"observe",geom_control,1,i*4);
            method(c,p,"unobserve",geom_control,1,i*4+1);
            method(c,p,"disconnect",geom_control,0,i*4+2);
            if(i)method(c,p,"takeRecords",geom_control,0,7);
        }
    }
    JS_FreeAtom(c,key);return 0;
}
static void layout_end(JSContext *c){
    for(unsigned i=0;i<layout_count;i++){
        JS_FreeValue(c,geometry[i].object);JS_FreeValue(c,geometry[i].callback);
    }
    for(unsigned i=0;i<5;i++)JS_FreeValue(c,geom_proto[i]);
    JS_FreeValue(c,geometry_freeze);
}
#endif
