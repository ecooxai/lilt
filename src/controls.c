#include "controls.h"
#include <string.h>

static gboolean eq(const char *a,const char *b){return !g_ascii_strcasecmp(a,b);}
gboolean field_has(const Node *n,const char *name){return n&&n->attr&&g_hash_table_contains(n->attr,name);}
static Node *form_of(const Node *n){
    for(Node *k=n?n->parent:NULL;k;k=k->parent)if(tag(k,"template"))return NULL;else if(tag(k,"form"))return k;
    return NULL;
}
Field field_kind(const Node *n){
    if(tag(n,"video"))return FIELD_VIDEO;
    if(tag(n,"textarea"))return FIELD_AREA;
    if(tag(n,"select"))return field_has(n,"multiple")?FIELD_UNSUPPORTED:FIELD_SELECT;
    if(!tag(n,"input")&&!tag(n,"button"))return FIELD_NONE;
    const char *type=attr(n,"type");
    if(eq(type,"submit")||(tag(n,"button")&&!*type))return FIELD_SUBMIT;
    if(eq(type,"reset"))return FIELD_RESET;
    if(eq(type,"button")&&n->scriptable)return FIELD_BUTTON;
    if(tag(n,"button"))return FIELD_UNSUPPORTED;
    if(eq(type,"radio"))return FIELD_RADIO;
    if(eq(type,"checkbox"))return FIELD_CHECK;
    if(eq(type,"hidden"))return FIELD_HIDDEN;
    if(!*type||eq(type,"text")||eq(type,"search")||eq(type,"email")||eq(type,"url")||eq(type,"tel"))return FIELD_TEXT;
    return FIELD_UNSUPPORTED;
}
gboolean field_disabled(const Node *n){
    if(!n||field_has(n,"disabled")||field_kind(n)==FIELD_UNSUPPORTED)return TRUE;
    for(Node *p=n->parent;p;p=p->parent)if(tag(p,"fieldset")&&field_has(p,"disabled"))return TRUE;
    return FALSE;
}
gboolean field_readonly(const Node *n){return field_has(n,"readonly");}
gboolean field_checked(const Node *n){return n->toggle?n->toggle>0:field_has(n,"checked");}
Node *field_at(Document *d,double x,double y){
    if(!d)return NULL;
    for(guint i=d->controls->len;i>0;i--){
        Node *n=g_ptr_array_index(d->controls,i-1);
        if(x<n->x||y<n->y||x>=n->x+n->w||y>=n->y+n->h)continue;
        gboolean clipped=FALSE;
        for(Node *p=n->parent;p;p=p->parent){
            if(p->style.clip&&(x<p->x||x>=p->x+p->w||y<p->y||y>=p->y+p->h)){clipped=TRUE;break;}
        }
        if(!clipped)return n;
    }
    return NULL;
}
static const char *first_text(const Node *n){
    if(n->text)return n->text;
    for(Node *k=n->first;k;k=k->next){const char *s=first_text(k);if(*s)return s;}
    return "";
}
static const Node *option(const Node *n){
    const Node *chosen=NULL;
    for(Node *k=n->first;k;k=k->next){
        if(!tag(k,"option")||field_has(k,"disabled"))continue;
        const char *v=field_has(k,"value")?attr(k,"value"):first_text(k);
        if(n->edited&&!strcmp(v,n->edited))return k;
        if(!chosen||field_has(k,"selected"))chosen=k;
    }
    return chosen;
}
const char *field_value(const Node *n){
    if(n->edited)return n->edited;
    Field f=field_kind(n);
    if(f==FIELD_AREA)return first_text(n);
    if(f==FIELD_SELECT){
        const Node *selected=option(n);
        return !selected?"":field_has(selected,"value")?attr(selected,"value"):first_text(selected);
    }
    if((f==FIELD_CHECK||f==FIELD_RADIO)&&!field_has(n,"value"))return "on";
    return attr(n,"value");
}
char *field_label(const Node *n){
    Field f=field_kind(n);const char *text="";
    if(f==FIELD_TEXT||f==FIELD_AREA)text=*field_value(n)?field_value(n):attr(n,"placeholder");
    else if(f==FIELD_SUBMIT||f==FIELD_RESET||f==FIELD_BUTTON||f==FIELD_UNSUPPORTED){
        text=tag(n,"button")?first_text(n):f==FIELD_UNSUPPORTED?"":field_value(n);
        if(!*text)text=f==FIELD_SUBMIT?"Submit":f==FIELD_RESET?"Reset":f==FIELD_BUTTON?"Button":"Unavailable";
    }else if(f==FIELD_SELECT){const Node *k=option(n);if(k)text=first_text(k);}
    else if(f==FIELD_VIDEO)text="Play video";
    else if(tag(n,"option"))text=first_text(n);
    return g_utf8_substring(text,0,MIN(g_utf8_strlen(text,-1),512));
}
void field_change(Node *n,const char *value){
    if(!n||!value||field_readonly(n)||field_disabled(n)||strlen(value)>16384||!g_utf8_validate(value,-1,NULL))return;
    char *copy=g_strdup(value);g_free(n->edited);n->edited=copy;
}
void field_toggle(Document *d,Node *n){
    Field f=field_kind(n);if(field_disabled(n))return;
    if(f==FIELD_CHECK)n->toggle=field_checked(n)?-1:1;
    if(f==FIELD_RADIO){
        const char *name=attr(n,"name");Node *form=form_of(n);
        if(*name)for(guint i=0;i<d->nodes->len;i++){
            Node *k=g_ptr_array_index(d->nodes,i);
            if(field_kind(k)==FIELD_RADIO&&form_of(k)==form&&!strcmp(attr(k,"name"),name))k->toggle=-1;
        }
        n->toggle=1;
    }
}
void field_reset(Document *d,Node *trigger){
    Node *form=form_of(trigger);if(!form||field_disabled(trigger))return;
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if((n->toggle||n->edited)&&form_of(n)==form){g_clear_pointer(&n->edited,g_free);n->toggle=0;}
    }
}
static gboolean encode(GString *s,const char *value){
    const unsigned char *p=(const unsigned char *)value;
    for(;*p;p++){
        if(s->len>LILT_MAX_URI)return FALSE;
        if(g_ascii_isalnum(*p)||strchr("-_.*",*p))g_string_append_c(s,*p);
        else if(*p==' ')g_string_append_c(s,'+');
        else if(*p=='\n'||*p=='\r'){
            if(*p=='\r'&&p[1]=='\n')p++;
            g_string_append(s,"%0D%0A");
        }else g_string_append_printf(s,"%%%02X",*p);
    }
    return s->len<=LILT_MAX_URI;
}
static char *problem(GError **e,const char *s){
    g_set_error_literal(e,G_IO_ERROR,G_IO_ERROR_NOT_SUPPORTED,s);return NULL;
}
static gboolean http(const char *url){
    return url&&(!g_ascii_strncasecmp(url,"http://",7)||!g_ascii_strncasecmp(url,"https://",8));
}
char *form_target(Document *d,Node *which,GError **err){
    Node *form=form_of(which);
    if(!form||field_disabled(which))return problem(err,"This control has no active form.");
    if(!http(d->url))return problem(err,"Form submission is available only on same-origin HTTP(S) pages.");
    const char *method=field_has(which,"formmethod")?attr(which,"formmethod"):attr(form,"method");
    if(*method&&!eq(method,"get"))return problem(err,"Only GET forms are supported in this preview.");
    if(field_has(which,"form"))return problem(err,"External form associations are not supported yet.");
    const char *action=field_has(which,"formaction")?attr(which,"formaction"):attr(form,"action");
    char *base=resolve_url(d->base,*action?action:d->url);
    if(!http(base)||!same_origin(d->url,base)){
        g_free(base);return problem(err,"This preview can submit only to the current site's origin.");
    }
    if(!policy_url(d,CSP_FORM,base)){
        g_free(base);return problem(err,"The page's content security policy blocked this form.");
    }
    char *hash=strchr(base,'#');if(hash)*hash++='\0';
    char *query=strchr(base,'?');if(query)*query='\0';
    GString *out=g_string_new(base);g_string_append_c(out,'?');gboolean first=TRUE;
    for(guint i=0;i<d->nodes->len;i++){
        Node *n=g_ptr_array_index(d->nodes,i);Field f=field_kind(n);
        if(!f||f==FIELD_VIDEO||f==FIELD_BUTTON||f==FIELD_RESET||(f==FIELD_SUBMIT&&n!=which)||form_of(n)!=form)continue;
        if(field_has(n,"form")||f==FIELD_UNSUPPORTED){
            if(*attr(n,"name")&&!field_has(n,"disabled")){
                g_string_free(out,TRUE);g_free(base);return problem(err,"This form uses unsupported controls. No data sent.");
            }
            continue;
        }
        if(field_disabled(n))continue;
        if((f==FIELD_RADIO||f==FIELD_CHECK)&&!field_checked(n)){
            if(f==FIELD_CHECK&&field_has(n,"required"))goto incomplete;
            continue;
        }
        const char *name=attr(n,"name"),*value=field_value(n);
        if(field_has(n,"required")&&!*value)goto incomplete;
        if(!*name)continue;
        if(!first)g_string_append_c(out,'&');
        first=FALSE;
        if(!encode(out,name))goto over;
        g_string_append_c(out,'=');
        if(!encode(out,value))goto over;
    }
    if(hash){g_string_append_c(out,'#');g_string_append(out,hash);}
    if(out->len>LILT_MAX_URI)goto over;
    g_free(base);return g_string_free(out,FALSE);
incomplete:
    g_string_free(out,TRUE);g_free(base);return problem(err,"Complete the required fields first.");
over:
    g_string_free(out,TRUE);g_free(base);return problem(err,"That form exceeds the address length limit.");
}
char *video_target(Document *d,Node *n,GError **err){
    if(!tag(n,"video"))return problem(err,"Expected a video control.");
    const char *src=attr(n,"src");
    if(!*src)for(Node *k=n->first;k;k=k->next)if(tag(k,"source")&&*attr(k,"src")){
        const char *type=attr(k,"type");
        if(!*type||g_str_has_prefix(type,"video/mp4")||g_str_has_prefix(type,"video/webm")){src=attr(k,"src");break;}
    }
    if(!*src)return problem(err,"No supported video source.");
    char *uri=resolve_url(d->base,src);
    if(!uri||!safe_child(d->url,uri)){
        g_free(uri);return problem(err,"This preview plays only co-located, trusted media.");
    }
    if(!policy_url(d,CSP_MEDIA,uri)){
        g_free(uri);return problem(err,"The page's content security policy blocked this video.");
    }
    if(!clip_source_allowed(d->url)){
        g_free(uri);return problem(err,"Remote video is not enabled. Use local files or loopback fixtures.");
    }
    return uri;
}
gboolean clip_source_allowed(const char *url){
    if(!http(url))return url&&g_str_has_prefix(url,"file:///");
    GUri *u=g_uri_parse(url,G_URI_FLAGS_ENCODED,NULL);
    const char *host=u?g_uri_get_host(u):NULL;
    gboolean loop=host&&(eq(host,"127.0.0.1")||eq(host,"::1"));
    if(u)g_uri_unref(u);
    return loop;
}
