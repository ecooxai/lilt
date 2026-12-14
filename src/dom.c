#define _POSIX_C_SOURCE 200809L
#include "lilt.h"
#include "markup_input.h"
#include "document_loader.h"
#include "script_wire.h"
#include "media_feed.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

const char *attr(const Node *n,const char *key) {
    const char *s=n && n->attr ? g_hash_table_lookup(n->attr,key):NULL;
    return s?s:"";
}
gboolean tag(const Node *n,const char *name){ return n && !strcmp(n->name,name); }
static void drop_node(gpointer ptr);
void clear_generated(Node *n){
    for(guint i=0;i<G_N_ELEMENTS(n->pseudo);i++){
        Node *pseudo=n->pseudo[i];
        if(!pseudo)continue;
        if(pseudo->first)drop_node(pseudo->first);
        drop_node(pseudo);n->pseudo[i]=NULL;
    }
    g_clear_pointer(&n->vars,g_hash_table_unref);
    g_clear_pointer(&n->content,g_free);
    g_clear_pointer(&n->bg_current,g_free);
    n->own_color=n->own_font=n->own_family=n->first_used=n->line_used=FALSE;
}
static void drop_node(gpointer ptr){
    clear_generated(ptr);
    Node *n=ptr; g_free(n->name);g_free(n->text);g_free(n->script);g_free(n->script_url);g_free(n->edited);
    if(n->attr) g_hash_table_unref(n->attr);
    g_clear_object(&n->pix);
    g_free(n);
}
static void drop_rule(gpointer ptr){
    Rule *r=ptr;g_free(r->selector);g_free(r->body);g_free(r->media);g_free(r);
}
void free_document(Document *d){
    if(!d)return;
    scripts_close(d);find_clear(d);policy_clear(d);
    g_clear_pointer(&d->buffered_clip,g_bytes_unref);g_free(d->buffered_type);
    g_clear_pointer(&d->buffered_audio,g_bytes_unref);
    g_clear_pointer(&d->feed,feed_release);
    g_free(d->url);g_free(d->base);g_free(d->title);
    g_ptr_array_unref(d->nodes);g_ptr_array_unref(d->rules);g_ptr_array_unref(d->controls);
    g_array_unref(d->links);g_clear_pointer(&d->layers,g_hash_table_unref);g_free(d);
}
static Node *child(Document *d,Node *parent,const char *name){
    Node *n=g_new0(Node,1);
    n->parent=parent;n->name=g_strdup(name);
    if(parent) {
        if(parent->last){parent->last->next=n;n->prev=parent->last;}
        else parent->first=n;
        parent->last=n;
    }
    g_ptr_array_add(d->nodes,n);
    return n;
}
static char *unescape(const char *s,size_t len){
    if(!memchr(s,'&',len))return g_strndup(s,len);
    GString *out=g_string_sized_new(len+1);
    const char *end=s+len;
    static const struct {const char *name;gunichar value;} names[]={
        {"amp",38},{"AMP",38},{"lt",60},{"gt",62},{"quot",34},{"apos",39},
        {"nbsp",160},{"copy",169},{"reg",174},{"trade",8482},{"hellip",8230},
        {"ndash",8211},{"mdash",8212},{"middot",183},{"bull",8226},{"lsquo",8216},
        {"rsquo",8217},{"ldquo",8220},{"rdquo",8221},{"laquo",171},{"raquo",187},
        {"rarr",8594},{"larr",8592},{"times",215},{"euro",8364},{"pound",163}
    };
    while(s<end){
        if(*s=='&'){
            const char *semi=memchr(s,';',MIN((size_t)(end-s),18u));
            if(semi && semi>s+1){
                char name[20];size_t l=(size_t)(semi-s-1);
                memcpy(name,s+1,l);name[l]=0;gunichar c=0;
                if(name[0]=='#'){
                    gboolean hex=name[1]=='x'||name[1]=='X';
                    char *a=name+(hex?2:1),*b=NULL;
                    guint64 cp=g_ascii_strtoull(a,&b,hex?16:10);
                    if(b>a && !*b) c=cp>0 && cp<=0x10ffff && g_unichar_validate((gunichar)cp)?(gunichar)cp:0xfffd;
                } else for(size_t i=0;i<G_N_ELEMENTS(names);i++)if(!strcmp(name,names[i].name)){c=names[i].value;break;}
                if(c){g_string_append_unichar(out,c);s=semi+1;continue;}
            }
        }
        g_string_append_c(out,*s++);
    }
    return g_string_free(out,FALSE);
}
static gboolean among(const char *name,const char *set){
    size_t n=strlen(name);if(!n || n>48)return FALSE;
    while(*set){
        const char *e=strchr(set,' ');size_t k=e?(size_t)(e-set):strlen(set);
        if(n==k && !memcmp(set,name,n))return TRUE;
        if(!e)break;
        set=e+1;
    }
    return FALSE;
}
static void text_node(Document *d,Node *parent,const char *s,size_t count){
    if(!count)return;
    if(d->text_bytes+count>LILT_MAX_TEXT){ d->truncated=TRUE;return; }
    Node *t=child(d,parent,"#text");t->text=unescape(s,count);
    d->text_bytes+=count;
}
/* Element character data is XML text for application/xhtml+xml except
 * within CDATA sections. HTML script and style are raw-text elements. */
static char *raw_text(const char *start,const char *end,gboolean xml){
    if(!xml)return g_strndup(start,end-start);
    GString *out=g_string_sized_new(end-start);
    while(start<end){
        const char *open=g_strstr_len(start,end-start,"<![CDATA[");
        const char *stop=open?open:end;
        char *decoded=unescape(start,stop-start);
        g_string_append(out,decoded);g_free(decoded);
        if(!open)break;
        start=open+9;
        const char *close=g_strstr_len(start,end-start,"]]>");
        g_string_append_len(out,start,(close?close:end)-start);
        if(!close)break;
        start=close+3;
    }
    return g_string_free(out,FALSE);
}
static Document *parse_mode(const char *url,const char *source,size_t size,gboolean xml,const char *csp,
                            gboolean network,GCancellable *cancel,GError **err){
    Document *d=g_new0(Document,1);
    origin_init(&d->origin,url);policy_add(d,csp);
    d->nodes=g_ptr_array_new_with_free_func(drop_node);
    d->rules=g_ptr_array_new_with_free_func(drop_rule);
    d->controls=g_ptr_array_new();
    d->links=g_array_new(FALSE,FALSE,sizeof(Link));
    d->url=g_strdup(url);d->base=g_strdup(url);d->title=g_strdup("");
    d->root=child(d,NULL,"#document");
    /* Continue rendering imperfect input, but do not treat a recovery-only
     * parse as a complete policy decision for the isolated script trial. */
    d->policy_incomplete=size>LILT_MAX_BODY||!g_utf8_validate(source,(gssize)size,NULL);
    g_autofree char *buf=g_utf8_make_valid(source,(gssize)MIN(size,LILT_MAX_BODY));
    size_t length=strlen(buf);
    if(length>MARKUP_LIMIT){
        length=MARKUP_LIMIT;
        while(length&&!mark_aligned(buf,(unsigned)length))length--;
        buf[length]=0;d->policy_incomplete=TRUE;
    }
    Markup markup={0};
#if defined(LILT_SEALED_STILL) || defined(LILT_PARTIAL_SURFACE)
    /* In the one-shot static process we already run behind confinement.
     * Never compile a second-parser launch into this image. */
    (void)markup_remote;
    gboolean parsed=!network&&mark_parse(buf,(uint32_t)length,&markup);
#else
    gboolean parsed=network?markup_remote(&markup,buf,(uint32_t)length,cancel):
                            mark_parse(buf,(uint32_t)length,&markup);
#endif
    if(!parsed||!validate_markup(&markup,buf,(unsigned)length)){
        if(!cancel||!g_cancellable_set_error_if_cancelled(cancel,err))
            g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_FAILED,"HTML parser unavailable or document failed validation");
        markup_free(&markup);free_document(d);return NULL;
    }
    d->policy_incomplete|=!!markup.h.flags;
    d->html=child(d,d->root,"html");
    Node *head=child(d,d->html,"head");
    d->body=child(d,d->html,"body");
    g_autofree Node **resolved=g_new0(Node *,markup.h.parts+4);
    resolved[0]=d->root;resolved[1]=d->html;resolved[2]=head;resolved[3]=d->body;
    for(unsigned i=0;i<markup.h.parts;i++){
        if(d->nodes->len>=LILT_MAX_NODES||d->truncated){d->truncated=TRUE;break;}
        const MarkPart *part=&markup.parts[i];
        if(part->type==M_TEXT){
            if(part->parent!=UINT32_MAX)
                text_node(d,resolved[part->parent],buf+part->start,part->stop-part->start);
            continue;
        }
        if(part->type!=M_START)continue;
        g_autofree char *lower=g_ascii_strdown(buf+part->start+1,part->name_len);
        gboolean structural=part->parent==UINT32_MAX;
        Node *n=structural?(!strcmp(lower,"html")?d->html:!strcmp(lower,"head")?head:d->body):
                           child(d,resolved[part->parent],lower);
        resolved[4+i]=n;
        for(unsigned j=0;j<part->count;j++){
            const MarkAttr *a=&markup.fields[part->first+j];
            if(!n->attr)n->attr=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
            char *key=g_ascii_strdown(buf+a->start,a->key);
            if(g_hash_table_contains(n->attr,key))g_free(key);
            else g_hash_table_insert(n->attr,key,unescape(buf+a->offset,a->length));
        }
        if(structural)continue;
        gboolean inert=template_content(n);
        /* Never reconstruct document permissions from mutable DOM after a
         * script runs. Meta policies narrow, never replace, the response. */
        if(!inert&&tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"content-security-policy"))
            policy_add(d,attr(n,"content"));
        if(!inert&&tag(n,"base") && *attr(n,"href") && !strcmp(d->base,url)){
            char *base=resolve_url(url,attr(n,"href"));
            if(base&&policy_url(d,CSP_BASE,base)){g_free(d->base);d->base=base;}
            else g_free(base);
        }
        if(among(n->name,"script style title textarea")){
            const char *p=buf+part->after,*e=buf+part->stop;
            /* Keep offsets, never a copy of remote script bodies. Only a
             * valid complete HTML document maps back to the response bytes. */
            if(!inert&&tag(n,"script")&&!xml&&(gsize)(e-buf)<=size){
                n->raw_offset=(guint32)(p-buf);n->raw_length=(guint32)(e-p);
            }
            if(!inert&&tag(n,"script")&&enable_local_scripts&&g_str_has_prefix(url,"file:///")&&!(n->attr&&g_hash_table_contains(n->attr,"src"))&&e-p<PROGRAM&&
               (!*attr(n,"type")||!g_ascii_strcasecmp(attr(n,"type"),"module")||!g_ascii_strcasecmp(attr(n,"type"),"text/javascript")||!g_ascii_strcasecmp(attr(n,"type"),"application/javascript")))
            {
                char *text=raw_text(p,e,xml);
                if(policy_inline(d,CSP_SCRIPT_ELEM,n,text))n->script=text;
                else g_free(text);
            }
#if defined(LILT_SEALED_STILL) || defined(LILT_PARTIAL_SURFACE)
            if(!inert&&tag(n,"style")&&e-p>262144)d->truncated=TRUE;
#endif
            if(tag(n,"style") && e-p<=262144){
                char *css=raw_text(p,e,xml);if(!inert)add_sheet(d,n,css);
                if(enable_local_scripts&&g_str_has_prefix(url,"file:///")&&e-p<2048)n->script=css;
                else g_free(css);
            }
            if(!inert&&tag(n,"title") && !*d->title && e-p<=4096){g_free(d->title);d->title=g_strstrip(unescape(p,e-p));}
            /* Title is RCDATA, not an invisible void node. Keep its original
             * text child available to DOM traversal; the tab label is trimmed. */
            if(tag(n,"textarea")||tag(n,"title"))text_node(d,n,p,(size_t)(e-p));
        }
    }
    d->truncated|=!!(markup.h.flags&M_TRUNCATED);
    markup_free(&markup);return d;
}
Document *parse_document(const char *url,const char *source,size_t size){
    return parse_mode(url,source,size,FALSE,NULL,FALSE,NULL,NULL);
}
Document *document_from_response(Response *r,GError **err){
    return document_load(r,NULL,err);
}
Document *document_load(Response *r,GCancellable *cancel,GError **err){
    gsize n=0;const char *p=g_bytes_get_data(r->body,&n);
    if(!p)p="";
    if(!g_ascii_strcasecmp(r->mime,"text/html") || !g_ascii_strcasecmp(r->mime,"application/xhtml+xml")){
        gboolean network=!g_ascii_strncasecmp(r->url,"http://",7)||!g_ascii_strncasecmp(r->url,"https://",8);
        Document *d=parse_mode(r->url,p,n,!g_ascii_strcasecmp(r->mime,"application/xhtml+xml"),r->csp,
                              network,cancel,err);
        if(d&&network){d->capture_allowed=r->capture_allowed;d->capture_all=r->capture_all;}
        return d;
    }
    if(g_str_has_prefix(r->mime,"text/") || !strcmp(r->mime,"application/json")){
        char *valid=g_utf8_make_valid(p,MIN(n,LILT_MAX_TEXT/6));
        char *escaped=g_markup_escape_text(valid,-1);char *body=g_strdup_printf("<body><pre>%s</pre></body>",escaped);
        Document *doc=parse_document(r->url,body,strlen(body));g_free(valid);g_free(escaped);g_free(body);return doc;
    }
    g_set_error(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,"Unsupported type: %s",r->mime);return NULL;
}

