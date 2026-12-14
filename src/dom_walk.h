#ifndef LILT_DOM_WALK_H
#define LILT_DOM_WALK_H
/* Physical DOM tree only; never traverse through a template/shadow host.
 * NODES is the live document. Other documents have ordinary node IDs. */
enum { MAX_WALKS=128, WALK_DOC=NODES, WALK_ERR=-2, WK_ACCEPT=1, WK_REJECT=2, WK_SKIP=3 };
typedef struct {
    JSValue object,filter;
    unsigned mask;
    int root,at,iterator,before,active;
    int pending,pending_before; /* iterator position evaluated by the running filter */
} DOMWalk;
static DOMWalk walk_pool[MAX_WALKS];
static int walk_count;
static JSValue walk_proto[2];
static void web_label(JSContext *c,JSValueConst global,JSValueConst prototype,const char *label);
static int walk_id(JSValueConst o){return identical(o,ev_doc)?WALK_DOC:node_id(o);}
static JSValue walk_js(int i){return i==WALK_DOC?ev_doc:elements[i];}
static int walk_up(int i){
    if(i<0||i==WALK_DOC)return -1;
    unsigned p=page.nodes[i].parent;
    return p==ORIGINAL_ROOT?WALK_DOC:p<page.count?(int)p:-1;
}
static int walk_near(int i,int forward){return i<0||i==WALK_DOC?-1:near_node(i,forward);}
static int walk_child(JSContext *c,int i,int forward){
    if(i<0)return -1;
    if(i!=WALK_DOC&&ensure_leaf(c,i))return WALK_ERR;
    unsigned p=i==WALK_DOC?ORIGINAL_ROOT:(unsigned)i;
    if(forward)return child_after(p,0,page.count,0);
    int last=-1;
    for(unsigned k=0;k<page.count;k++)if(page.nodes[k].parent==p&&
        (last<0||page.nodes[last].order<page.nodes[k].order))last=(int)k;
    return last;
}
static int walk_after(int i,int root){
    for(int depth=0;i>=0&&i!=root&&depth<=NODES;depth++,i=walk_up(i)){
        int next=walk_near(i,1);
        if(next>=0)return next;
    }
    return -1;
}
static int walk_step(JSContext *c,int i,int root,int forward){
    if(forward){
        int first=walk_child(c,i,1);
        return first==-1?walk_after(i,root):first;
    }
    if(i==root)return -1;
    int prev=walk_near(i,0);
    if(prev<0)return walk_up(i);
    for(int depth=0;depth<=NODES;depth++){
        int last=walk_child(c,prev,0);
        if(last==-1)return prev;
        if(last==WALK_ERR)return WALK_ERR;
        prev=last;
    }
    return -1;
}
/* NodeIterator pre-removing steps. TreeWalker.currentNode doesn't move.
 * An iterator rooted inside the removed subtree keeps its references. */
static int walk_retarget(JSContext *c,int i,int root,int *at,int *before){
    int q=*at;
    while(q>=0&&q!=root&&q!=i)q=walk_up(q);
    if(q!=i)return 0;
    if(*before){
        int next=walk_after(i,root);
        if(next>=0){*at=next;return 0;}
        *before=0;
    }
    int prev=walk_step(c,i,root,0);
    if(prev==WALK_ERR)return -1;
    if(prev>=0)*at=prev;
    return 0;
}
static int walk_unlink(JSContext *c,int i){
    for(int j=0;j<walk_count;j++){
        DOMWalk *w=walk_pool+j;
        if(!w->iterator||i==w->root)continue;
        if(walk_retarget(c,i,w->root,&w->at,&w->before))return -1;
        /* A filter may mutate the tree before accepting, rejecting, or
         * throwing. Its private candidate position is also a live cursor.
         * Do not expose that cursor via referenceNode during filtering. */
        if(w->active&&walk_retarget(c,i,w->root,&w->pending,&w->pending_before))return -1;
    }
    return 0;
}
static DOMWalk *walk_this(JSContext *c,JSValueConst obj,int iterator){
    for(int i=0;i<walk_count;i++){
        DOMWalk *w=walk_pool+i;
        if(w->iterator==iterator&&identical(obj,w->object))return w;
    }
    JS_ThrowTypeError(c,"Invalid traversal receiver");return NULL;
}
static int walk_accept(JSContext *c,DOMWalk *w,int i,int *fuel){
    if(--*fuel<0){JS_ThrowRangeError(c,"Traversal limit exceeded");return WALK_ERR;}
    if(w->active){throw_dom(c,"InvalidStateError","Filter is already active");return WALK_ERR;}
    int type=i==WALK_DOC?9:node_kind(page.nodes[i].name);
    if(!(w->mask&(1u<<(type-1))))return WK_SKIP;
    if(JS_IsNull(w->filter))return WK_ACCEPT;
    w->active=1;
    int callable=JS_IsFunction(c,w->filter);
    JSValue fn=callable?JS_DupValue(c,w->filter):JS_GetPropertyStr(c,w->filter,"acceptNode");
    JSValue arg=walk_js(i);
    JSValue ret=JS_IsException(fn)?JS_EXCEPTION:JS_Call(c,fn,callable?JS_UNDEFINED:w->filter,1,&arg);
    JS_FreeValue(c,fn);
    uint32_t v=0;
    int failure=JS_IsException(ret)||JS_ToUint32(c,&v,ret)<0;
    JS_FreeValue(c,ret);w->active=0;
    return failure?WALK_ERR:(int)(v&0xffffu);
}
static int walk_iterator(JSContext *c,DOMWalk *w,int forward,int *fuel){
    if(w->active){throw_dom(c,"InvalidStateError","Filter is already active");return WALK_ERR;}
    int q=w->at,before=w->before;
    while(q>=0){
        if(before!=forward)q=walk_step(c,q,w->root,forward);
        if(q<0)return q;
        w->pending=q;w->pending_before=!forward;
        int v=walk_accept(c,w,q,fuel);
        if(v==WALK_ERR)return WALK_ERR;
        if(v==WK_ACCEPT){
            w->at=w->pending;w->before=w->pending_before;
            return q; /* always return the actual argument to acceptNode */
        }
        /* Reject and skip both advance from the adjusted candidate. */
        q=w->pending;before=w->pending_before;
    }
    return q;
}
static int walk_parent(JSContext *c,DOMWalk *w,int *fuel){
    int q=w->at;
    while(q>=0&&q!=w->root){
        q=walk_up(q);if(q<0)break;
        int v=walk_accept(c,w,q,fuel);
        if(v==WALK_ERR)return WALK_ERR;
        if(v==WK_ACCEPT)return q;
    }
    return -1;
}
static int walk_side(JSContext *c,DOMWalk *w,int forward,int sibling,int *fuel){
    int q=w->at;
    if(sibling&&q==w->root)return -1;
    int next=sibling?walk_near(q,forward):walk_child(c,q,forward);
    for(;;){
        if(next==WALK_ERR)return WALK_ERR;
        if(next>=0){
            q=next;int v=walk_accept(c,w,q,fuel);
            if(v==WALK_ERR)return WALK_ERR;
            if(v==WK_ACCEPT)return q;
            if(v==WK_SKIP){
                next=walk_child(c,q,forward);
                if(next!=-1)continue;
            }
            next=walk_near(q,forward);continue;
        }
        if(!sibling&&q==w->at)return -1;
        q=walk_up(q);
        if(q<0||q==w->root||(!sibling&&q==w->at))return -1;
        if(sibling){
            int v=walk_accept(c,w,q,fuel);
            if(v==WALK_ERR)return WALK_ERR;
            if(v==WK_ACCEPT)return -1;
        }
        next=walk_near(q,forward);
    }
}
static int walk_forward(JSContext *c,DOMWalk *w,int *fuel){
    int q=w->at,verdict=WK_ACCEPT;
    for(;;){
        int next=verdict==WK_REJECT?-1:walk_child(c,q,1);
        if(next==-1)next=walk_after(q,w->root);
        if(next<0)return next;
        q=next;verdict=walk_accept(c,w,q,fuel);
        if(verdict==WALK_ERR)return WALK_ERR;
        if(verdict==WK_ACCEPT)return q;
    }
}
static int walk_back(JSContext *c,DOMWalk *w,int *fuel){
    int q=w->at;
    while(q>=0&&q!=w->root){
        int prev=walk_near(q,0);
        if(prev<0){
            q=walk_up(q);
            if(q<0)return -1;
            int v=walk_accept(c,w,q,fuel);
            if(v==WALK_ERR)return WALK_ERR;
            if(v==WK_ACCEPT)return q;
            continue;
        }
        q=prev;
        for(;;){
            int v=walk_accept(c,w,q,fuel);
            if(v==WALK_ERR)return WALK_ERR;
            if(v==WK_REJECT)break;
            int last=walk_child(c,q,0);
            if(last==WALK_ERR)return WALK_ERR;
            if(last<0){
                if(v==WK_ACCEPT)return q;
                break;
            }
            q=last;
        }
    }
    return -1;
}
static JSValue walk_move(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)argc;(void)argv;
    DOMWalk *w=walk_this(c,self,mode>=7);if(!w)return JS_EXCEPTION;
    if(mode==9)return JS_UNDEFINED; /* detach() is an obsolete no-op. */
    int fuel=NODES*5,result;
    if(w->iterator)result=walk_iterator(c,w,mode==7,&fuel);
    else if(mode==0)result=walk_forward(c,w,&fuel);
    else if(mode==1)result=walk_back(c,w,&fuel);
    else if(mode==2)result=walk_parent(c,w,&fuel);
    else result=walk_side(c,w,mode==3||mode==5,mode>=5,&fuel);
    if(result==WALK_ERR)return JS_EXCEPTION;
    if(result<0)return JS_NULL;
    if(!w->iterator)w->at=result;
    return JS_DupValue(c,walk_js(result));
}
static JSValue walk_attr(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    DOMWalk *w=walk_this(c,self,mode>=10);if(!w)return JS_EXCEPTION;
    switch(mode%10){
    case 0:return JS_DupValue(c,walk_js(w->root));
    case 1:return JS_NewUint32(c,w->mask);
    case 2:return JS_DupValue(c,w->filter);
    case 3:return JS_DupValue(c,walk_js(w->at));
    case 4:return JS_NewBool(c,w->before);
    default:{
        int node=argc?walk_id(argv[0]):-1;
        if(node<0)return JS_ThrowTypeError(c,"currentNode requires a Node");
        w->at=node;return JS_UNDEFINED;
    }}
}
static JSValue walk_create(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int iterator){
    int receiver=walk_id(self);
    if(receiver<0||(receiver!=WALK_DOC&&node_kind(page.nodes[receiver].name)!=9))
        return JS_ThrowTypeError(c,"Document required");
    int root=argc?walk_id(argv[0]):-1;
    if(root<0)return JS_ThrowTypeError(c,"Traversal root must be a Node");
    uint32_t mask=UINT32_MAX;
    if(argc>1&&!JS_IsUndefined(argv[1])&&JS_ToUint32(c,&mask,argv[1])<0)return JS_EXCEPTION;
    JSValueConst filter=argc>2&&!JS_IsUndefined(argv[2])?argv[2]:JS_NULL;
    if(!JS_IsObject(filter)&&!JS_IsNull(filter))return JS_ThrowTypeError(c,"Invalid NodeFilter");
    if(walk_count>=MAX_WALKS)return JS_ThrowRangeError(c,"Too many traversals");
    JSValue out=JS_NewObjectProto(c,walk_proto[iterator]);
    if(JS_IsException(out))return JS_EXCEPTION;
    DOMWalk *w=walk_pool+walk_count++;
    w->object=JS_DupValue(c,out);w->filter=JS_DupValue(c,filter);
    w->mask=mask;w->at=w->root=root;w->iterator=iterator;w->before=1;return out;
}
static JSValue walk_illegal(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int mode){
    (void)self;(void)argc;(void)argv;(void)mode;
    return JS_ThrowTypeError(c,"Illegal constructor");
}
static int walks_begin(JSContext *c,JSValue global){
    JSValue f=JS_NewObject(c);
    if(JS_IsException(f))return -1;
    const char *show[]={"SHOW_ELEMENT","SHOW_ATTRIBUTE","SHOW_TEXT","SHOW_CDATA_SECTION",
        "SHOW_ENTITY_REFERENCE","SHOW_ENTITY","SHOW_PROCESSING_INSTRUCTION","SHOW_COMMENT",
        "SHOW_DOCUMENT","SHOW_DOCUMENT_TYPE","SHOW_DOCUMENT_FRAGMENT","SHOW_NOTATION"};
    const char *accept[]={"FILTER_ACCEPT","FILTER_REJECT","FILTER_SKIP"};
    for(int i=0;i<12;i++)JS_DefinePropertyValueStr(c,f,show[i],JS_NewUint32(c,1u<<i),JS_PROP_ENUMERABLE);
    for(int i=0;i<3;i++)JS_DefinePropertyValueStr(c,f,accept[i],JS_NewInt32(c,i+1),JS_PROP_ENUMERABLE);
    JS_DefinePropertyValueStr(c,f,"SHOW_ALL",JS_NewUint32(c,UINT32_MAX),JS_PROP_ENUMERABLE);
    web_label(c,global,f,"NodeFilter");
    JS_SetPropertyStr(c,global,"NodeFilter",f);
    const char *moves[]={"nextNode","previousNode","parentNode","firstChild","lastChild",
        "nextSibling","previousSibling","nextNode","previousNode","detach"};
    for(int i=0;i<2;i++){
        const char *name=i?"NodeIterator":"TreeWalker";
        JSValue p=walk_proto[i]=JS_NewObject(c);
        if(JS_IsException(p))return -1;
        web_label(c,global,p,name);
        JSValue ctor=JS_NewCFunctionMagic(c,walk_illegal,name,0,JS_CFUNC_constructor_magic,0);
        if(JS_IsException(ctor)||JS_SetConstructor(c,ctor,p)<0){JS_FreeValue(c,ctor);return -1;}
        JS_SetPropertyStr(c,global,name,ctor);
        const char *attrs[]={"root","whatToShow","filter",i?"referenceNode":"currentNode","pointerBeforeReferenceNode"};
        for(int k=0;k<4+i;k++){
            JSAtom key=JS_NewAtom(c,attrs[k]);
            JSValue getter=JS_NewCFunctionMagic(c,walk_attr,attrs[k],0,JS_CFUNC_generic_magic,i*10+k);
            JSValue setter=!i&&k==3?JS_NewCFunctionMagic(c,walk_attr,attrs[k],1,JS_CFUNC_generic_magic,5):JS_UNDEFINED;
            int ret=JS_DefinePropertyGetSet(c,p,key,getter,setter,JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
            JS_FreeAtom(c,key);if(ret<0)return -1;
        }
        for(int k=i?7:0;k<(i?10:7);k++)method(c,p,moves[k],walk_move,0,k);
    }
    return 0;
}
static void walks_end(JSContext *c){
    for(int i=0;i<walk_count;i++){
        JS_FreeValue(c,walk_pool[i].object);JS_FreeValue(c,walk_pool[i].filter);
    }
    JS_FreeValue(c,walk_proto[0]);JS_FreeValue(c,walk_proto[1]);
}
#endif
