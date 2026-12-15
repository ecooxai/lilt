#ifndef LILT_DOM_EDIT_H
#define LILT_DOM_EDIT_H
/* The incoming wire format packs direct text into each element. Materialize
 * its JS node identity only when needed. A live packed leaf is never emitted
 * twice in a frame: the parent remains the source of its paint text. */
static int make_node(JSContext *c,const char *name,const char *data,int doc);
static unsigned char packed_leaf[NODES];
static int packed_id[NODES]; /* index + 1, zero is absent */
static int is_data_node(int id){
    int k=node_kind(page.nodes[id].name);return k==3||k==7||k==8;
}
static int editable_parent(int id){
    int k=node_kind(page.nodes[id].name);return k==1||k==9||k==11;
}
static int ensure_leaf(JSContext *c,int p){
    JNode *n=page.nodes+p;
    if(packed_id[p]||!*n->text||!editable_parent(p))return 0;
    int i=make_node(c,"#text",n->text,owner_of(p));if(i<0)return -1;
    page.nodes[i].parent=(unsigned)p;page.nodes[i].order=1;
    packed_leaf[i]=1;packed_id[p]=i+1;return 0;
}
static void unpack_leaf(int i){
    if(!packed_leaf[i])return;
    unsigned p=page.nodes[i].parent;
    if(p<page.count){packed_id[p]=0;page.nodes[p].text[0]=0;}
    packed_leaf[i]=0;
}
static int ordered_children(unsigned p,int *ids){
    int n=0,i;unsigned at=0;
    while((i=child_after(p,at,page.count,0))>=0){
        ids[n++]=i;at=page.nodes[i].order;
    }
    return n;
}
static int near_node(int i,int forward){
    unsigned p=page.nodes[i].parent,order=page.nodes[i].order;
    if(p>=page.count&&p!=ORIGINAL_ROOT)return -1;
    if(forward)return child_after(p,order,page.count,0);
    int result=-1;
    for(unsigned k=0;k<page.count;k++)if(page.nodes[k].parent==p&&page.nodes[k].order<order&&
       (result<0||page.nodes[k].order>page.nodes[result].order))result=(int)k;
    return result;
}
#include "dom_walk.h"
static int unparent(JSContext *c,int i){
    unsigned p=page.nodes[i].parent;
    if(p>=page.count&&p!=ORIGINAL_ROOT)return 0;
    if(mo_queue(c,p==ORIGINAL_ROOT?NODES:(int)p,MO_CHILD,NULL,NULL,NULL,
                NULL,0,&i,1,near_node(i,0),near_node(i,1)))return -1;
    int active=ce_size&&connected((unsigned)i);
    if(walk_unlink(c,i))return -1;
    owner[i]=owner_of(i);unpack_leaf(i);page.nodes[i].parent=DETACHED;
    return active?ce_trigger(c,i,CE_DISCONNECTED):0;
}
static int invalid_child(JSContext *c,int p,int kid){
    if(!editable_parent(p)||node_kind(page.nodes[kid].name)==9||shadow_is_root(kid)||
       (node_kind(page.nodes[kid].name)==10&&node_kind(page.nodes[p].name)!=9)||
       is_host_ancestor(p,kid)){
        throw_dom(c,"HierarchyRequestError","Invalid document hierarchy");return 1;
    }
    return 0;
}
/* Insert one node or all children of a DocumentFragment. Preserve a single
 * destination mutation, even when there are several inserted children. */
static int insert_node(JSContext *c,int p,int kid,int before){
    if(invalid_child(c,p,kid))return -1;
    if(before>=0&&page.nodes[before].parent!=(unsigned)p){
        throw_dom(c,"NotFoundError","Reference does not belong to parent");return -1;
    }
    if(ensure_leaf(c,p))return -1;
    if(before==kid)before=near_node(kid,1);
    int ids[NODES],tail[NODES],n=1;
    ids[0]=kid;
    int fragment=node_kind(page.nodes[kid].name)==11;
    if(fragment){
        if(ensure_leaf(c,kid))return -1;
        n=ordered_children((unsigned)kid,ids);
        if(!n)return 0;
    }
    if(node_kind(page.nodes[p].name)==9){
        int have=child_after(p,0,page.count,1);
        for(int j=0;j<n;j++){
            int kind=node_kind(page.nodes[ids[j]].name);
            if(kind==3||(kind==1&&have>=0&&have!=ids[j])){
                throw_dom(c,"HierarchyRequestError","Invalid document child");return -1;
            }
            if(kind==1)have=ids[j];
        }
    }
    if(serial+2*NODES>100000){JS_ThrowRangeError(c,"Too many tree mutations");return -1;}
    if(fragment){
        if(mo_queue(c,kid,MO_CHILD,NULL,NULL,NULL,NULL,0,ids,n,-1,-1))return -1;
        for(int j=0;j<n;j++){if(walk_unlink(c,ids[j]))return -1;unpack_leaf(ids[j]);page.nodes[ids[j]].parent=DETACHED;}
    }else if(unparent(c,kid)<0)return -1;
    int n_tail=0,prev=-1,after=0;
    unsigned at=0;int i;
    while((i=child_after((unsigned)p,at,page.count,0))>=0){
        at=page.nodes[i].order;
        if(i==before)after=1;
        if(after)tail[n_tail++]=i;else prev=i;
    }
    if(before>=0)unpack_leaf(before);
    for(int j=0;j<n;j++){
        int k=ids[j];owner[k]=owner_of(p);page.nodes[k].parent=(unsigned)p;page.nodes[k].order=++serial;
#ifdef LILT_TEST_NETWORK
        dynamic_attach((unsigned)k);
#endif
    }
    for(int j=0;j<n_tail;j++)page.nodes[tail[j]].order=++serial;
    if(mo_queue(c,p,MO_CHILD,NULL,NULL,NULL,ids,n,NULL,0,prev,before))return -1;
    for(int j=0;j<n;j++)if(ce_trigger(c,ids[j],CE_CONNECTED))return -1;
    return local_inserted(c,p,ids,n);
}
static int attach_one(JSContext *c,int id,int kid){return insert_node(c,id,kid,-1);}
static int swap_children(JSContext *c,int p,int *plus,int adds,int pack){
    if(!editable_parent(p)||node_kind(page.nodes[p].name)==9){
        throw_dom(c,"HierarchyRequestError","Invalid content parent");return -1;
    }
    if(serial+NODES>100000){JS_ThrowRangeError(c,"Too many tree mutations");return -1;}
    if(ensure_leaf(c,p))return -1;
    int minus[NODES],removes=ordered_children((unsigned)p,minus);
#ifdef LILT_OFFLINE_SURFACE
    if(!adds&&!removes){state_text[p]=NULL;return 0;}
#else
    if(!adds&&!removes)return 0;
#endif
    if(mo_queue(c,p,MO_CHILD,NULL,NULL,NULL,plus,adds,minus,removes,-1,-1))return -1;
#ifdef LILT_OFFLINE_SURFACE
    state_text[p]=NULL;
#endif
    for(int j=0;j<removes;j++){
        int i=minus[j],active=ce_size&&connected((unsigned)i);
        if(walk_unlink(c,i))return -1;
        owner[i]=owner_of(i);unpack_leaf(i);page.nodes[i].parent=DETACHED;
        if(active&&ce_trigger(c,i,CE_DISCONNECTED))return -1;
    }
    for(int j=0;j<adds;j++){
        int k=plus[j];owner[k]=owner_of(p);page.nodes[k].parent=(unsigned)p;page.nodes[k].order=++serial;
#ifdef LILT_TEST_NETWORK
        dynamic_attach((unsigned)k);
#endif
    }
    for(int j=0;j<adds;j++)if(ce_trigger(c,plus[j],CE_CONNECTED))return -1;
    if(pack&&adds==1){
        int k=plus[0];packed_leaf[k]=1;packed_id[p]=k+1;
        memcpy(page.nodes[p].text,page.nodes[k].text,strlen(page.nodes[k].text)+1);
    }
    return local_inserted(c,p,plus,adds);
}
static int text_change(JSContext *c,int id,const char *s){
    JNode *node=page.nodes+id;
#ifdef LILT_TYPED_FIXTURE
    if(!strcmp(node->name,"script")){JS_ThrowTypeError(c,"No dynamic script text");return -1;}
#endif
    if(is_data_node(id)){
        if(mo_queue(c,id,MO_DATA,NULL,NULL,node->text,NULL,0,NULL,0,-1,-1))return -1;
        memcpy(node->text,s,strlen(s)+1);
        if(packed_leaf[id]&&node->parent<page.count)memcpy(page.nodes[node->parent].text,s,strlen(s)+1);
        return 0;
    }
    if(node_kind(node->name)==9)return 0;
    if(!mo_active&&!packed_id[id]&&!shadow_is_root(id)&&strcmp(node->name,"slot")&&child_after(id,0,page.count,0)<0){
#if LILT_FILE_CLASSIC
        /* Packed raw text bypasses mo_queue until a Text node or observer
         * is requested. :empty selectors and author sheets must still change. */
        if(strcmp(node->text,s))style_generation++;
#endif
#ifdef LILT_OFFLINE_SURFACE
        state_text[id]=NULL;
#endif
        memcpy(node->text,s,strlen(s)+1);return local_inserted(c,id,NULL,0);
    }
    int leaf=-1;
    if(*s){leaf=make_node(c,"#text",s,owner_of(id));if(leaf<0)return -1;}
    return swap_children(c,id,&leaf,leaf>=0,!shadow_is_root(id));
}
/* Iterative traversal, no recursion into a script-sized tree. */
static JSValue tree_text(JSContext *c,int id){
    if(is_data_node(id)||child_after(id,0,page.count,0)<0){
#ifdef LILT_OFFLINE_SURFACE
        if(state_text[id])return JS_NewString(c,state_text[id]);
#endif
        return JS_NewString(c,page.nodes[id].text);
    }
    char *buf=js_malloc(c,65536);if(!buf)return JS_EXCEPTION;
    int i=id;size_t used=0;
    while(i>=0){
        JNode *n=page.nodes+i;int kind=node_kind(n->name);
        if(kind!=8&&kind!=7&&!packed_leaf[i]){
            const char *raw=n->text;
#ifdef LILT_OFFLINE_SURFACE
            if(state_text[i])raw=state_text[i];
#endif
            size_t len=strlen(raw);
            if(len>65535-used){js_free(c,buf);return JS_ThrowRangeError(c,"Subtree text too long");}
            memcpy(buf+used,raw,len);used+=len;
        }
        int next=child_after(i,0,page.count,0);
        while(next<0&&i!=id){
            next=near_node(i,1);i=(int)page.nodes[i].parent;
        }
        i=next;
    }
    JSValue result=JS_NewStringLen(c,buf,used);js_free(c,buf);return result;
}
static JSValue node_text(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int id=node_id(self);
    if(id<0&&identical(self,ev_doc))return mode%2?JS_UNDEFINED:JS_NULL;
    if(id<0)return JS_ThrowTypeError(c,"Expected node");
    if(node_kind(page.nodes[id].name)==9||node_kind(page.nodes[id].name)==10||(mode>=2&&!is_data_node(id)))return mode%2?JS_UNDEFINED:JS_NULL;
    if(!(mode%2))return tree_text(c,id);
    char text[TEXT]={0};
    if(argc&&!JS_IsNull(args[0])&&!attr_copy(c,text,sizeof text,args[0]))return JS_EXCEPTION;
    int begin=ce_queued;
    return ce_result(c,begin,text_change(c,id,text)?JS_EXCEPTION:JS_UNDEFINED);
}
static int define_node_text(JSContext *c,JSValue obj,const char *name,int mode){
    JSAtom atom=JS_NewAtom(c,name);
    int ok=JS_DefinePropertyGetSet(c,obj,atom,
        JS_NewCFunctionMagic(c,node_text,name,0,JS_CFUNC_generic_magic,mode),
        JS_NewCFunctionMagic(c,node_text,name,1,JS_CFUNC_generic_magic,mode+1),
        JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
    JS_FreeAtom(c,atom);return ok<0?-1:0;
}
static JSValue tree_info(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)argc;(void)args;
    int id=node_id(self);
    if(id<0&&identical(self,ev_doc)){
        if(mode>=3)return JS_NULL;
        int links[NODES];int total=ordered_children(ORIGINAL_ROOT,links);
        if(mode==2)return mo_nodes(c,links,total);
        return mo_node(c,total?links[mode?total-1:0]:-1);
    }
    if(id<0)return JS_ThrowTypeError(c,"Expected node");
    if(mode>=3){
        unsigned p=page.nodes[id].parent;
        if(p<page.count&&ensure_leaf(c,p))return JS_EXCEPTION;
        return mo_node(c,near_node(id,mode==4));
    }
    if(ensure_leaf(c,id))return JS_EXCEPTION;
    int children[NODES];int n=ordered_children(id,children);
    if(mode==2)return mo_nodes(c,children,n);
    return mo_node(c,n?children[mode?n-1:0]:-1);
}
static JSValue tree_normalize(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    (void)argc;(void)args;(void)mode;
    int root=node_id(self);
    if(root<0)return JS_ThrowTypeError(c,"Expected node");
    for(unsigned p=0;p<page.count;p++){
        if(((int)p!=root&&!descendant(p,(unsigned)root))||!editable_parent((int)p))continue;
        if(child_after(p,0,page.count,0)<0)continue;
        if(ensure_leaf(c,(int)p)<0)return JS_EXCEPTION;
        int children[NODES],n=ordered_children(p,children);
        for(int j=0;j<n;){
            int i=children[j++];
            if(node_kind(page.nodes[i].name)!=3)continue;
            if(!*page.nodes[i].text){if(unparent(c,i)<0)return JS_EXCEPTION;continue;}
            char data[TEXT];strcpy(data,page.nodes[i].text);
            int begin=j;
            while(j<n&&node_kind(page.nodes[children[j]].name)==3){
                const char *more=page.nodes[children[j++]].text;
                if(strlen(data)+strlen(more)>=sizeof data)return JS_ThrowRangeError(c,"Normalized text too long");
                strcat(data,more);
            }
            if(text_change(c,i,data))return JS_EXCEPTION;
            for(int k=begin;k<j;k++)if(unparent(c,children[k])<0)return JS_EXCEPTION;
        }
    }
    return shadow_sync(c)<0?JS_EXCEPTION:JS_UNDEFINED;
}
/* CharacterData counts UTF-16 units, not UTF-8 bytes. Use QuickJS's CESU-8
 * export for slicing and return through its normal UTF-8 encoder. */
#ifndef LILT_V8
#define vm_from_units JS_NewStringLen
#endif
static size_t char_offset(const char *s,uint32_t n){
    const unsigned char *p=(const unsigned char *)s;
    while(*p&&n){
        p++;while((*p&0xc0u)==0x80u)p++;
        n--;
    }
    return n?SIZE_MAX:(size_t)(p-(const unsigned char *)s);
}
static JSValue edit_data(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int i=node_id(self);
    if(i<0||!is_data_node(i))return JS_ThrowTypeError(c,"Expected character data");
    static const int need[]={1,2,2,3,2,0};
    if(argc<need[mode])return JS_ThrowTypeError(c,"Missing CharacterData argument");
    uint32_t offset=0,count=0;
    if(mode>0&&mode<5&&JS_ToUint32(c,&offset,args[0]))return JS_EXCEPTION;
    if(mode>=2&&mode<=4&&JS_ToUint32(c,&count,args[1]))return JS_EXCEPTION;
    size_t len=0;
    const char *added=NULL;
    if(mode==0||mode==1||mode==3){
        added=JS_ToCStringLen2(c,&len,args[need[mode]-1],1);if(!added)return JS_EXCEPTION;
    }
    JSValue input=JS_NewString(c,page.nodes[i].text);
    size_t size=0;const char *s=JS_IsException(input)?NULL:JS_ToCStringLen2(c,&size,input,1);
    JS_FreeValue(c,input);JSValue ret=JS_EXCEPTION;
    if(!s)goto end;
    if(mode==5){
        unsigned units=0;
        for(size_t j=0;j<size;j++)if((s[j]&0xc0)!=0x80)units++;
        ret=JS_NewUint32(c,units);goto end;
    }
    size_t begin=mode?char_offset(s,offset):size;
    if(begin==SIZE_MAX){ret=throw_dom(c,"IndexSizeError","Character offset out of range");goto end;}
    size_t removed=char_offset(s+begin,count);
    if(removed==SIZE_MAX)removed=size-begin;
    if(mode==4){ret=vm_from_units(c,s+begin,removed);goto end;}
    char result[TEXT*2],utf8[TEXT];
    if(len>=sizeof result||size-removed+len>=sizeof result){
        ret=JS_ThrowRangeError(c,"Character data budget exceeded");goto end;
    }
    memcpy(result,s,begin);
    if(len)memcpy(result+begin,added,len);
    memcpy(result+begin+len,s+begin+removed,size-begin-removed);
    JSValue str=vm_from_units(c,result,size-removed+len);
    if(!JS_IsException(str)&&attr_copy(c,utf8,sizeof utf8,str)&&!text_change(c,i,utf8))ret=JS_UNDEFINED;
    JS_FreeValue(c,str);
end:
    if(added)JS_FreeCString(c,added);
    if(s)JS_FreeCString(c,s);
    return ret;
}
/* ChildNode relative insertion shares the checked insert/unparent path,
 * including fragment expansion, mutation delivery, and custom reactions. */
static JSValue edit_relative(JSContext *c,int self,int argc,JSValueConst *args,int mode){
    unsigned parent=page.nodes[self].parent;
    if(parent>=page.count)return JS_UNDEFINED;
    if(argc>NODES)return JS_ThrowRangeError(c,"Too many siblings");
    int items[NODES];uint8_t moving[NODES]={0};
    for(int j=0;j<argc;j++){
        int id=node_id(args[j]);
        if(id<0){
            JSValue text=create_element(c,JS_UNDEFINED,1,args+j,1);
            if(JS_IsException(text))return JS_EXCEPTION;
            id=node_id(text);JS_FreeValue(c,text);
        }
        if(id<0||invalid_child(c,(int)parent,id))return JS_EXCEPTION;
        items[j]=id;moving[id]=1;
    }
    if(page.nodes[self].parent!=parent)return JS_UNDEFINED;
    int before=mode==6?self:near_node(self,1);
    while(before>=0&&moving[before])before=near_node(before,1);
    if(mode==8&&!moving[self]&&unparent(c,self))return JS_EXCEPTION;
    for(int j=0;j<argc;j++){
        if(insert_node(c,(int)parent,items[j],before))return JS_EXCEPTION;
    }
    return JS_UNDEFINED;
}
static JSValue edit_children_inner(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int p=node_id(self);
    if(p<0)return JS_ThrowTypeError(c,"Expected node");
    if(mode>=6)return edit_relative(c,p,argc,args,mode);
    if(mode==2)return unparent(c,p)?JS_EXCEPTION:JS_UNDEFINED;
    if(mode==0||mode==1||mode==4){
        if(!argc||(mode==4&&argc<2))return JS_ThrowTypeError(c,"Missing node");
        int kid=node_id(args[0]);if(kid<0)return JS_ThrowTypeError(c,"Expected a node");
        int ref=-1;
        if(mode==4&&!JS_IsNull(args[1])&&!JS_IsUndefined(args[1])){
            ref=node_id(args[1]);if(ref<0)return JS_ThrowTypeError(c,"Expected a reference node");
        }
        if(mode==1){
            if(page.nodes[kid].parent!=(unsigned)p)return throw_dom(c,"NotFoundError","Not a child");
            if(unparent(c,kid))return JS_EXCEPTION;
        }else if(insert_node(c,p,kid,ref))return JS_EXCEPTION;
        return JS_DupValue(c,elements[kid]);
    }
    if(!editable_parent(p)||node_kind(page.nodes[p].name)==9)return throw_dom(c,"HierarchyRequestError","Invalid parent");
    if(argc>NODES)return JS_ThrowRangeError(c,"Too many children");
    int ids[NODES],n=0;
    for(int j=0;j<argc;j++){
        int kid=node_id(args[j]);
        if(kid<0){
            JSValue leaf=create_element(c,JS_UNDEFINED,1,&args[j],1);
            if(JS_IsException(leaf))return JS_EXCEPTION;
            kid=node_id(leaf);JS_FreeValue(c,leaf);
        }
        ids[n++]=kid;
    }
    /* Conversion above may mutate the DOM. Recheck against the final tree. */
    for(int j=0;j<n;j++)if(invalid_child(c,p,ids[j]))return JS_EXCEPTION;
    if(mode==3&&n==1)return insert_node(c,p,ids[0],-1)?JS_EXCEPTION:JS_UNDEFINED;
    if(mode==3&&!n)return JS_UNDEFINED;
    int items[NODES],m=0;
    for(int j=0;j<n;j++){
        int k=ids[j];
        if(node_kind(page.nodes[k].name)==11){
            if(ensure_leaf(c,k))return JS_EXCEPTION;
            int kids[NODES],nk=ordered_children(k,kids);
            if(nk&&mo_queue(c,k,MO_CHILD,NULL,NULL,NULL,NULL,0,kids,nk,-1,-1))return JS_EXCEPTION;
            for(int l=0;l<nk;l++){
                int i=kids[l];if(walk_unlink(c,i))return JS_EXCEPTION;
                unpack_leaf(i);page.nodes[i].parent=DETACHED;
                if(m>=NODES)return JS_ThrowRangeError(c,"Child limit");
                items[m++]=i;
            }
        }else{
            if(unparent(c,k))return JS_EXCEPTION;
            for(int l=0;l<m;l++)if(items[l]==k){
                memmove(items+l,items+l+1,(size_t)(m-l-1)*sizeof *items);m--;break;
            }
            if(m>=NODES)return JS_ThrowRangeError(c,"Child limit");
            items[m++]=k;
        }
    }
    if(mode==5)return swap_children(c,p,items,m,0)?JS_EXCEPTION:JS_UNDEFINED;
    if(ensure_leaf(c,p))return JS_EXCEPTION;
    int prev=-1;
    for(unsigned i=0;i<page.count;i++)if(page.nodes[i].parent==(unsigned)p&&
       (prev<0||page.nodes[i].order>page.nodes[prev].order))prev=(int)i;
    if(serial+NODES>100000)return JS_ThrowRangeError(c,"Too many tree mutations");
    for(int j=0;j<m;j++){
        int k=items[j];owner[k]=owner_of(p);page.nodes[k].parent=(unsigned)p;page.nodes[k].order=++serial;
#ifdef LILT_TEST_NETWORK
        dynamic_attach((unsigned)k);
#endif
    }
    if(m&&mo_queue(c,p,MO_CHILD,NULL,NULL,NULL,items,m,NULL,0,prev,-1))return JS_EXCEPTION;
    for(int j=0;j<m;j++)if(ce_trigger(c,items[j],CE_CONNECTED))return JS_EXCEPTION;
    return local_inserted(c,p,items,m)?JS_EXCEPTION:JS_UNDEFINED;
}
static JSValue edit_children(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode){
    int begin=ce_queued;
    return ce_result(c,begin,edit_children_inner(c,self,argc,args,mode));
}
static int edit_prototypes(JSContext *c){
    if(define_node_text(c,ce_node,"textContent",0)||define_node_text(c,ce_node,"nodeValue",2)||
       define_node_text(c,ce_html,"innerText",0))return -1;
    {
        JSValue o=ce_data;
        if(define_node_text(c,o,"data",2))return -1;
        const char *methods[]={"appendData","insertData","deleteData","replaceData","substringData"};
        const int arity[]={1,2,2,3,2};
        for(int j=0;j<5;j++)method(c,o,methods[j],edit_data,arity[j],j);
        JSAtom key=JS_NewAtom(c,"length");
        int ok=JS_DefinePropertyGetSet(c,o,key,JS_NewCFunctionMagic(c,edit_data,"length",0,JS_CFUNC_generic_magic,5),JS_UNDEFINED,JS_PROP_ENUMERABLE);
        JS_FreeAtom(c,key);if(ok<0)return -1;
    }
    const char *props[]={"firstChild","lastChild","childNodes","previousSibling","nextSibling"};
    for(int j=0;j<5;j++){
        JSAtom x=JS_NewAtom(c,props[j]);
        int ok=JS_DefinePropertyGetSet(c,ce_node,x,JS_NewCFunctionMagic(c,tree_info,props[j],0,JS_CFUNC_generic_magic,j),
                                       JS_UNDEFINED,JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE);
        JS_FreeAtom(c,x);if(ok<0)return -1;
    }
    const char *ops[]={"appendChild","removeChild","remove","append","insertBefore","replaceChildren","before","after","replaceWith"};
    const int arities[]={1,1,0,0,2,0,0,0,0};
    for(int j=0;j<9;j++){
        if(j==2||j>=6){
            method(c,ce_element,ops[j],edit_children,0,j);
            method(c,ce_data,ops[j],edit_children,0,j);
            method(c,ce_doctype,ops[j],edit_children,0,j);
        }else if(j==3||j==5){
            method(c,ce_element,ops[j],edit_children,arities[j],j);
            method(c,fragment_proto,ops[j],edit_children,arities[j],j);
        }else method(c,ce_node,ops[j],edit_children,arities[j],j);
    }
    method(c,ce_node,"normalize",tree_normalize,0,0);
    method(c,ce_node,"cloneNode",clone_js,0,0);
    return 0;
}
#endif
