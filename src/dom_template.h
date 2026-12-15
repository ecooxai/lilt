#ifndef LILT_DOM_TEMPLATE_H
#define LILT_DOM_TEMPLATE_H
#include "markup_scan.h"
/* Template contents have their own node document. A fragment has a host
 * only for adoption and hierarchy checks: selectors, mutation observers and
 * events never walk up through a template boundary. The inert document is
 * shared by nested templates and has no browsing context. */
static int template_get(JSContext *c,int host){
    int doc=owner_of(host);
    if(!template_document[doc+1]){
        int inert=make_node(c,"#document","",-1);if(inert<0)return -1;
        template_document[doc+1]=template_document[inert+1]=(unsigned)inert+1;
    }
    int target=(int)template_document[doc+1]-1;
    int content=(int)template_fragment[host]-1;
    if(content<0){
        content=make_node(c,"#document-fragment","",target);if(content<0)return -1;
        template_fragment[host]=(unsigned)content+1;template_host[content]=(unsigned)host+1;
    }else owner[content]=target;
    return content;
}
static JSValue template_content_js(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    (void)argc;(void)argv;(void)op;
    int id=node_id(self);
    if(id<0||strcmp(page.nodes[id].name,"template"))return JS_ThrowTypeError(c,"Expected a template");
    int f=template_get(c,id);return f<0?JS_EXCEPTION:JS_DupValue(c,elements[f]);
}
static int template_parse_hosts(JSContext *c,unsigned original){
    /* Incoming records are in parent-first order. Keep the local wire IDs
     * stable, but move the actual nodes into ordinary detached fragments
     * before publishing window names, preparing scripts or running upgrades. */
    for(unsigned i=0;i<original;i++){
        unsigned p=page.nodes[i].parent;
        if(p>=original||strcmp(page.nodes[p].name,"template"))continue;
        int f=template_get(c,(int)p);if(f<0)return -1;
        page.nodes[i].parent=(unsigned)f;owner[i]=owner_of(f);
    }
    return 0;
}
static int doctype_fields(JSContext *c,int i,const char *name,const char *pub,const char *sys){
    const char *keys[]={"name","nodeName","publicId","systemId"};
    const char *values[]={name,name,pub,sys};
    for(int k=0;k<4;k++)if(JS_DefinePropertyValueStr(c,elements[i],keys[k],
        JS_NewString(c,values[k]),JS_PROP_ENUMERABLE)<0)return -1;
    return 0;
}
static int doctype_new(JSContext *c,int doc,const char *name,const char *pub,const char *sys){
    int i=make_node(c,"#doctype","",doc);
    return i<0||doctype_fields(c,i,name,pub,sys)?-1:i;
}
static JSValue doctype_create(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int mode,JSValue *data){
    (void)self;(void)mode;
    char name[NAME_CAP],pub[INLINE_CSS],sys[INLINE_CSS];
    if(argc<3)return JS_ThrowTypeError(c,"Missing document type parameters");
    if(!attr_copy(c,name,sizeof name,args[0])||!attr_copy(c,pub,sizeof pub,args[1])||
       !attr_copy(c,sys,sizeof sys,args[2]))return JS_EXCEPTION;
    if(!valid_name(name))return throw_dom(c,"InvalidCharacterError","Invalid document type");
    int i=doctype_new(c,JS_VALUE_GET_INT(data[0]),name,pub,sys);
    return i<0?JS_EXCEPTION:JS_DupValue(c,elements[i]);
}
static int copy_doctype(JSContext *c,int source,int copy){
    char name[NAME_CAP],pub[INLINE_CSS],sys[INLINE_CSS];JSValue obj=elements[source];
    if(property(c,obj,"name",name,sizeof name)<1||property(c,obj,"publicId",pub,sizeof pub)<1||
       property(c,obj,"systemId",sys,sizeof sys)<1)return -1;
    return doctype_fields(c,copy,name,pub,sys);
}
static JSValue node_lineage(JSContext *c,JSValueConst self,int argc,JSValueConst *args,int op){
    int id=node_id(self),doc=identical(self,ev_doc);
    if(id<0&&!doc)return JS_ThrowTypeError(c,"Expected Node");
    if(op==1){
        if(!argc)return JS_ThrowTypeError(c,"Missing node");
        if(JS_IsNull(args[0]))return JS_FALSE;
        int item=node_id(args[0]);
        if(identical(self,args[0]))return JS_TRUE;
        if(identical(ev_doc,args[0])||attr_receiver(args[0]))return JS_FALSE;
        if(item<0)return JS_ThrowTypeError(c,"Expected Node");
        return JS_NewBool(c,doc?shadow_tree_root(item)==-1:descendant((unsigned)item,(unsigned)id));
    }
    if(op==2){
        if(doc)return JS_NewBool(c,child_after(ORIGINAL_ROOT,0,page.count,0)>=0);
        return JS_NewBool(c,(*page.nodes[id].text&&!is_data_node(id))||child_after(id,0,page.count,0)>=0);
    }
    int composed=argc&&JS_IsObject(args[0])?bool_property(c,args[0],"composed"):0;
    if(composed<0)return JS_EXCEPTION;
    if(doc)return JS_DupValue(c,ev_doc);
    for(unsigned depth=0;depth<=page.count;depth++){
        unsigned p=composed?shadow_parent(id):page.nodes[id].parent;
        if(p==ORIGINAL_ROOT)return JS_DupValue(c,ev_doc);
        if(p>=page.count)return JS_DupValue(c,elements[id]);
        id=(int)p;
    }
    return JS_ThrowRangeError(c,"Node ancestry budget");
}
/* The same standalone C tokenizer used by the network parser runs here
 * within the already isolated JS process. No URL fetches or executable
 * source records are produced by fragment parsing. Build the entire detached
 * replacement first, then perform one replace-all operation. */
enum { FRAGMENT_BYTES=32768,FRAGMENT_PARTS=768,FRAGMENT_DEPTH=64 };
static int fragment_unescape(char *dst,size_t cap,const char *text,size_t len){
    size_t n=0;
    for(size_t i=0;i<len;){
        unsigned ch=0;size_t end=i+1;
        if(text[i]=='&'){
            static const struct {const char *name;unsigned scalar;} named[]={
                {"amp;",38},{"lt;",60},{"gt;",62},{"apos;",39},{"quot;",34},{"nbsp;",160}
            };
            for(unsigned k=0;k<sizeof named/sizeof named[0];k++){
                size_t count=strlen(named[k].name);
                if(count<=len-end&&!memcmp(text+end,named[k].name,count)){
                    end+=count;ch=named[k].scalar;break;
                }
            }
            if(!ch&&end<len&&text[end]=='#'){
                size_t j=end+1;unsigned base=10,code=0;
                if(j<len&&(text[j]=='x'||text[j]=='X')){base=16;j++;}
                size_t first=j;
                for(;j<len;j++){
                    unsigned letter=mark_lower((unsigned char)text[j]);
                    unsigned digit=letter>='0'&&letter<='9'?letter-'0':
                                   letter>='a'&&letter<='f'?letter-'a'+10:16;
                    if(digit>=base)break;
                    if(code<=0x10ffff)code=code*base+digit;
                }
                if(j>first&&j<len&&text[j]==';'){
                    end=j+1;ch=(!code||code>0x10ffff||(code>=0xd800&&code<=0xdfff))?0xfffd:code;
                }
            }
        }
        if(!ch){if(n+1>=cap)return -1;dst[n++]=text[i++];continue;}
        unsigned bytes=ch<128?1:ch<2048?2:ch<65536?3:4;
        if(n+bytes>=cap)return -1;
        for(unsigned j=bytes;j>1;j--){dst[n+j-1]=(char)(0x80|(ch&63));ch>>=6;}
        dst[n]=(char)(ch|(bytes==1?0:bytes==2?0xc0:bytes==3?0xe0:0xf0));
        n+=bytes;i=end;
    }
    dst[n]=0;return 0;
}
static int fragment_build(JSContext *c,int target,const char *text,Markup *m){
    if(m->h.flags||m->h.parts>FRAGMENT_PARTS||m->h.fields>2048)goto limit;
    int top[NODES],count=0,parents[FRAGMENT_PARTS+4];
    for(unsigned i=0;i<4;i++)parents[i]=-1;
    for(unsigned i=0;i<m->h.parts;i++){
        MarkPart *p=m->parts+i;
        parents[i+4]=-1;
        if(p->type==M_END||p->type==M_SKIP||(p->type==M_START&&p->parent==UINT32_MAX))continue;
        if(p->parent!=UINT32_MAX&&p->parent>=i+4)goto limit;
        int parent=p->parent==UINT32_MAX?-1:parents[p->parent];
        int doc=owner_of(parent<0?target:parent);
        char name[64]="#text",value[TEXT]={0};
        if(p->type==M_TEXT){
            if(fragment_unescape(value,sizeof value,text+p->start,p->stop-p->start))goto limit;
        }else{
            if(p->name_len>=sizeof name||p->count>ATTR_CAP)goto limit;
            for(unsigned j=0;j<p->name_len;j++)name[j]=(char)mark_lower(text[p->start+1+j]);
            name[p->name_len]=0;
            if(p->stop>p->after){
                size_t len=p->stop-p->after;
                if(len>=sizeof value)goto limit;
                if(!strcmp(name,"style")||!strcmp(name,"script"))memcpy(value,text+p->after,len);
                else if(fragment_unescape(value,sizeof value,text+p->after,len))goto limit;
            }
        }
        int id=make_node(c,name,value,doc);
        if(id<0)return -1;
#ifdef LILT_TEST_NETWORK
        if(!strcmp(name,"script"))dynamic_inert((unsigned)id);
#endif
        for(unsigned j=0;j<p->count;j++){
            MarkAttr *field=m->fields+p->first+j;
            char key[NAME_CAP],v[INLINE_CSS];
            if(field->key>=sizeof key)goto limit;
            for(unsigned q=0;q<field->key;q++)key[q]=(char)mark_lower(text[field->start+q]);
            key[field->key]=0;
            if(attr_lookup(id,"",key))continue;
            if(fragment_unescape(v,sizeof v,text+field->offset,field->length))goto limit;
            if(write_attr(c,id,NULL,"",key,v)<0)return -1;
        }
        if(parent<0)top[count++]=id;
        else page.nodes[id].parent=(unsigned)parent;
        parents[i+4]=!strcmp(name,"template")?template_get(c,id):id;
        if(parents[i+4]<0)return -1;
    }
    if(swap_children(c,target,top,count,0))return -1;
    if(ce_size&&!connected(target)&&owner_of(target)<0)
        for(int j=0;j<count;j++)if(ce_scan(c,top[j],CE_ACTIVATE,-1))return -1;
    return 0;
limit:
    JS_ThrowRangeError(c,"HTML fragment exceeds supported grammar or size");return -1;
}
typedef struct {char data[FRAGMENT_BYTES+1];size_t len;} FragmentWriter;
static int fragment_put(FragmentWriter *w,const char *s,int mode){
    for(const unsigned char *p=(const unsigned char *)s;*p;p++){
        const char *entity=NULL;
        if(mode&&*p=='&')entity="&amp;";
        else if(mode&&*p=='<')entity="&lt;";
        else if(mode&&*p=='>')entity="&gt;";
        else if(mode==2&&*p=='"')entity="&quot;";
        else if(mode&&p[0]==0xc2&&p[1]==0xa0){entity="&nbsp;";p++;}
        if(entity){
            size_t n=strlen(entity);
            if(w->len+n>FRAGMENT_BYTES)return -1;
            memcpy(w->data+w->len,entity,n);w->len+=n;
        }else{
            if(w->len>=FRAGMENT_BYTES)return -1;
            w->data[w->len++]=(char)*p;
        }
    }
    return 0;
}
static int fragment_serialize(FragmentWriter *w,int id,int raw,int include,unsigned depth){
    if(depth>FRAGMENT_DEPTH)return -1;
    JNode *n=page.nodes+id;
    int type=node_kind(n->name);
    if(type==3)return fragment_put(w,n->text,!raw);
    if(type==8)return fragment_put(w,"<!--",0)||fragment_put(w,n->text,0)||fragment_put(w,"-->",0);
    if(include&&type==1){
        if(fragment_put(w,"<",0)||fragment_put(w,n->name,0))return -1;
        for(unsigned i=0;i<attr_maps[id].count;i++){
            DomAttr *a=attr_maps[id].a+i;
            if(fragment_put(w," ",0)||fragment_put(w,a->name,0)||fragment_put(w,"=\"",0)||
               fragment_put(w,a->value,2)||fragment_put(w,"\"",0))return -1;
        }
        if(fragment_put(w,">",0))return -1;
        if(mark_set_has(n->name,"area base br col embed hr img input link meta param source track wbr"))return 0;
    }
    int root=id;
    if(!strcmp(n->name,"template"))root=(int)template_fragment[id]-1;
    if(root>=0){
        int plain=!strcmp(n->name,"script")||!strcmp(n->name,"style");
        if(fragment_put(w,page.nodes[root].text,!plain))return -1;
        int kid;unsigned seq=0;
        while((kid=child_after((unsigned)root,seq,page.count,0))>=0){
            seq=page.nodes[kid].order;
            if(!packed_leaf[kid]&&fragment_serialize(w,kid,plain,1,depth+1))return -1;
        }
    }
    if(include&&type==1)return fragment_put(w,"</",0)||fragment_put(w,n->name,0)||fragment_put(w,">",0);
    return 0;
}
static JSValue fragment_html(JSContext *c,JSValueConst self,int argc,JSValueConst *argv,int op){
    int id=node_id(self);
    if(id<0||(node_kind(page.nodes[id].name)!=1&&!shadow_is_root(id)))return JS_ThrowTypeError(c,"Expected element or shadow root");
    if(!op){
        FragmentWriter *w=js_mallocz(c,sizeof *w);if(!w)return JS_EXCEPTION;
        int rc=fragment_serialize(w,id,0,0,0);
        JSValue out=rc?JS_ThrowRangeError(c,"HTML serialization budget"):JS_NewStringLen(c,w->data,w->len);
        js_free(c,w);return out;
    }
#if defined(LILT_ISOLATED_ENTRY) && !defined(LILT_TYPED_FIXTURE)
    /* No TrustedHTML policy factory or trusted values in a one-shot realm. */
    return JS_ThrowTypeError(c,"TrustedHTML is required");
#endif
    if(!argc)return JS_ThrowTypeError(c,"Missing markup");
    int clear=JS_IsNull(argv[0]);size_t len=0;
#ifdef LILT_TYPED_FIXTURE
    if(mark_set_has(page.nodes[id].name,"script style object embed iframe"))
        return JS_ThrowTypeError(c,"Only inert destinations");
    const char *sink=op==2?"DOMParser parseFromString":
                     shadow_is_root(id)?"ShadowRoot innerHTML":"Element innerHTML";
    JSValue approved=tt_markup(c,argv[0],sink,clear&&op!=2);
    if(JS_IsException(approved))return JS_EXCEPTION;
    const char *text=JS_ToCStringLen(c,&len,approved);
    JS_FreeValue(c,approved);clear=0;
    if(!text)return JS_EXCEPTION;
    if(!tt_inert(text,len)){
        JS_FreeCString(c,text);
        return JS_ThrowTypeError(c,"Only inert fragments");
    }
#else
    const char *text=clear?"":JS_ToCStringLen(c,&len,argv[0]);
    if(!text)return JS_EXCEPTION;
#endif
    int begin=ce_queued,rc=-1;
    if(len>FRAGMENT_BYTES||memchr(text,0,len))JS_ThrowRangeError(c,"Fragment source exceeds budget");
    else{
        int target=!strcmp(page.nodes[id].name,"template")?template_get(c,id):id;
        if(target>=0){
            if(mark_set_has(page.nodes[id].name,"script style title textarea")){
                if(len>=TEXT)JS_ThrowRangeError(c,"Text content budget");
                else rc=text_change(c,id,text);
            }else{
                Markup tokens={0};
                if(mark_parse(text,(uint32_t)len,&tokens))rc=fragment_build(c,target,text,&tokens);
                else JS_ThrowRangeError(c,"Fragment tokenizer unavailable");
                free(tokens.parts);free(tokens.fields);
            }
        }
    }
    if(!clear)JS_FreeCString(c,text);
    return ce_result(c,begin,rc<0?JS_EXCEPTION:JS_UNDEFINED);
}
static int template_interfaces(JSContext *c,JSValue global){
    JSValue sym=JS_GetPropertyStr(c,global,"Symbol"),tag=JS_GetPropertyStr(c,sym,"toStringTag");
    JSAtom key=JS_ValueToAtom(c,tag);JS_FreeValue(c,tag);JS_FreeValue(c,sym);
    int err=JS_DefinePropertyValue(c,doc_proto,key,JS_NewString(c,"Document"),JS_PROP_CONFIGURABLE)<0||
            JS_DefinePropertyValue(c,fragment_proto,key,JS_NewString(c,"DocumentFragment"),JS_PROP_CONFIGURABLE)<0;
    JS_FreeAtom(c,key);if(err)return -1;
    method(c,ce_node,"getRootNode",node_lineage,0,0);method(c,ce_node,"contains",node_lineage,1,1);
    method(c,ce_node,"hasChildNodes",node_lineage,0,2);
    key=JS_NewAtom(c,"content");
    err=JS_DefinePropertyGetSet(c,ce_template,key,
        JS_NewCFunctionMagic(c,template_content_js,"content",0,JS_CFUNC_generic_magic,0),
        JS_UNDEFINED,JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE)<0;
    JS_FreeAtom(c,key);if(err)return -1;
    key=JS_NewAtom(c,"innerHTML");
    err=JS_DefinePropertyGetSet(c,ce_element,key,
        JS_NewCFunctionMagic(c,fragment_html,"innerHTML",0,JS_CFUNC_generic_magic,0),
        JS_NewCFunctionMagic(c,fragment_html,"innerHTML",1,JS_CFUNC_generic_magic,1),
        JS_PROP_ENUMERABLE|JS_PROP_CONFIGURABLE)<0;
    JS_FreeAtom(c,key);return err?-1:0;
}
#endif
