#include "lilt.h"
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
static const char *spaces(const char *s){while(*s && g_ascii_isspace(*s))s++;return s;}
static gboolean name_char(char c){return g_ascii_isalnum(c)||c=='-'||c=='_'||c==':';}
static const char *raw_end(const char *s,const char *name){
    size_t k=strlen(name);
    while((s=strchr(s,'<'))!=NULL){
        if(s[1]=='/' && !g_ascii_strncasecmp(s+2,name,k) &&
            (s[2+k]=='>'||g_ascii_isspace(s[2+k])))return s;
        s++;
    }
    return NULL;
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
static Document *parse_mode(const char *url,const char *source,size_t size,gboolean xml,const char *csp){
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
    char *buf=g_utf8_make_valid(source,(gssize)MIN(size,LILT_MAX_BODY));
    const char *p=buf;
    /* The structural elements always exist even when their tags are omitted.
     * Initially route metadata into head. The first flow token starts body;
     * later html/body tags can supply missing attributes, not nested bodies. */
    d->html=child(d,d->root,"html");
    Node *head=child(d,d->html,"head");
    d->body=child(d,d->html,"body");
    Node *parent=head;
    gboolean in_body=FALSE;
    unsigned depth=2;
    while(*p){
        if(d->nodes->len>=LILT_MAX_NODES || depth>=LILT_MAX_DEPTH || d->truncated){ d->truncated=TRUE;break; }
        if(*p!='<' || (!g_ascii_isalpha(p[1]) && p[1]!='!'&&p[1]!='?'&&p[1]!='/')){
            const char *e=strchr(p+1,'<'); if(!e)e=p+strlen(p);
            if(parent==head||parent==d->html||parent==d->root){
                const char *visible=p;
                while(visible<e&&g_ascii_isspace(*visible))visible++;
                if(visible==e){p=e;continue;}
                parent=d->body;depth=2;in_body=TRUE;
            }
            text_node(d,parent,p,(size_t)(e-p));p=e;continue;
        }
        if(g_str_has_prefix(p,"<!--")){const char *e=strstr(p+4,"-->");if(!e){d->policy_incomplete=TRUE;break;}p=e+3;continue;}
        if(p[1]=='!'||p[1]=='?'){const char *e=strchr(p,'>');if(!e){d->policy_incomplete=TRUE;break;}p=e+1;continue;}
        p++;
        gboolean close=*p=='/'; if(close)p++;
        const char *name=p;while(name_char(*p))p++;
        if(p==name||p-name>100){d->policy_incomplete=TRUE;const char *e=strchr(p,'>');if(!e){d->policy_incomplete=TRUE;break;}p=e+1;continue;}
        char *lower=g_ascii_strdown(name,(gssize)(p-name));
        if(close){
            Node *n=parent;unsigned k=depth;
            while(n!=d->root && !tag(n,lower)){n=n->parent;k--;}
            if(n!=d->root){parent=n->parent;depth=k-1;}
            g_free(lower);const char *e=strchr(p,'>');if(!e){d->policy_incomplete=TRUE;break;}p=e+1;continue;
        }
        if((tag(parent,"p") && among(lower,"p div h1 h2 h3 h4 h5 h6 section table ul ol pre hr article header footer")) ||
           (tag(parent,"li") && !strcmp(lower,"li")) || (tag(parent,"option")&&!strcmp(lower,"option")) || (tag(parent,"head") && !strcmp(lower,"body"))){
            parent=parent->parent;depth--;
        }
        Node *n=NULL;
        gboolean structural=TRUE;
        if(!strcmp(lower,"html"))n=d->html;
        else if(!strcmp(lower,"head"))n=head;
        else if(!strcmp(lower,"body")){
            n=d->body;
            if(!in_body){parent=d->body;depth=2;in_body=TRUE;}
        }else{
            structural=FALSE;
            if(parent==d->root||parent==d->html||parent==head){
                if(!in_body&&among(lower,"base basefont bgsound link meta noframes noscript script style template title"))
                    parent=head;
                else{parent=d->body;in_body=TRUE;}
                depth=2;
            }
            n=child(d,parent,lower);
        }
        g_free(lower);
        unsigned attrs=0;gboolean self=FALSE,closed=FALSE;
        while(*p){
            p=spaces(p);if(!*p)break;
            if(*p=='>'){p++;closed=TRUE;break;}
            if(*p=='/'&&p[1]=='>'){p+=2;self=TRUE;closed=TRUE;break;}
            if(!name_char(*p)){d->policy_incomplete=TRUE;p++;continue;}
            const char *a=p;while(name_char(*p))p++;
            size_t l=(size_t)(p-a);p=spaces(p);
            const char *value="";size_t vlen=0;
            if(*p=='='){
                p=spaces(p+1);char quote=(*p=='\''||*p=='"')?*p++:0;
                value=p;
                while(*p && (quote?*p!=quote:!g_ascii_isspace(*p)&&*p!='>'))p++;
                vlen=(size_t)(p-value);if(*p && quote)p++;
            }
            if(attrs++>=64 || l>128 || vlen>262144){d->policy_incomplete=TRUE;continue;}
            if(!n->attr)n->attr=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
            char *k=g_ascii_strdown(a,(gssize)l);
            if(g_hash_table_contains(n->attr,k))g_free(k);
            else g_hash_table_insert(n->attr,k,unescape(value,vlen));
        }
        if(!closed)d->policy_incomplete=TRUE;
        if(structural)continue;
        /* Never reconstruct document permissions from mutable DOM after a
         * script runs. Meta policies narrow, never replace, the response. */
        if(tag(n,"meta")&&!g_ascii_strcasecmp(attr(n,"http-equiv"),"content-security-policy"))
            policy_add(d,attr(n,"content"));
        if(tag(n,"base") && *attr(n,"href") && !strcmp(d->base,url)){
            char *base=resolve_url(url,attr(n,"href"));
            if(base&&policy_url(d,CSP_BASE,base)){g_free(d->base);d->base=base;}
            else g_free(base);
        }
        if(among(n->name,"script style title textarea")){
            const char *e=raw_end(p,n->name);
            if(!e){d->policy_incomplete=TRUE;e=p+strlen(p);}
            /* Keep offsets, never a copy of remote script bodies. Only a
             * valid complete HTML document maps back to the response bytes. */
            if(tag(n,"script")&&!xml&&(gsize)(e-buf)<=size){
                n->raw_offset=(guint32)(p-buf);n->raw_length=(guint32)(e-p);
            }
            if(tag(n,"script")&&enable_local_scripts&&g_str_has_prefix(url,"file:///")&&!(n->attr&&g_hash_table_contains(n->attr,"src"))&&e-p<PROGRAM&&
               (!*attr(n,"type")||!g_ascii_strcasecmp(attr(n,"type"),"module")||!g_ascii_strcasecmp(attr(n,"type"),"text/javascript")||!g_ascii_strcasecmp(attr(n,"type"),"application/javascript")))
            {
                char *text=raw_text(p,e,xml);
                if(policy_inline(d,CSP_SCRIPT_ELEM,n,text))n->script=text;
                else g_free(text);
            }
            if(tag(n,"style") && e-p<=262144){
                char *css=raw_text(p,e,xml);add_sheet(d,n,css);
                if(enable_local_scripts&&g_str_has_prefix(url,"file:///")&&e-p<2048)n->script=css;
                else g_free(css);
            }
            if(tag(n,"title") && !*d->title && e-p<=4096){g_free(d->title);d->title=g_strstrip(unescape(p,e-p));}
            if(tag(n,"textarea"))text_node(d,n,p,(size_t)(e-p));
            p=e;continue;
        }
        if(!self && !among(n->name,"area base br col embed hr img input link meta param source track wbr")){
            parent=n;depth++;
        }
    }
    g_free(buf);return d;
}
Document *parse_document(const char *url,const char *source,size_t size){
    return parse_mode(url,source,size,FALSE,NULL);
}
Document *document_from_response(Response *r,GError **err){
    gsize n=0;const char *p=g_bytes_get_data(r->body,&n);
    if(!p)p="";
    if(!g_ascii_strcasecmp(r->mime,"text/html") || !g_ascii_strcasecmp(r->mime,"application/xhtml+xml"))
        return parse_mode(r->url,p,n,!g_ascii_strcasecmp(r->mime,"application/xhtml+xml"),r->csp);
    if(g_str_has_prefix(r->mime,"text/") || !strcmp(r->mime,"application/json")){
        char *valid=g_utf8_make_valid(p,MIN(n,LILT_MAX_TEXT/6));
        char *escaped=g_markup_escape_text(valid,-1);char *body=g_strdup_printf("<body><pre>%s</pre></body>",escaped);
        Document *doc=parse_document(r->url,body,strlen(body));g_free(valid);g_free(escaped);g_free(body);return doc;
    }
    g_set_error(err,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,"Unsupported type: %s",r->mime);return NULL;
}

