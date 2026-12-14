#include "lilt.h"
#include "identity.h"
#include "script_wire.h"
#include <string.h>

/* Explicit opt-in. This first experimental JS realm is local files only. */
gboolean enable_local_scripts=FALSE;
static gboolean store_string(char *out,size_t size,const char *src){
    return src && g_strlcpy(out,src,size)<size;
}
static gboolean valid(const char *s,size_t limit){
    return memchr(s,0,limit)!=NULL && g_utf8_validate(s,-1,NULL);
}
static void set_attr(Node *n,const char *k,const char *v){
    if(!n->attr)n->attr=g_hash_table_new_full(g_str_hash,g_str_equal,g_free,g_free);
    g_hash_table_replace(n->attr,g_strdup(k),g_strdup(v));
}
static gboolean collect_page(Document *doc,ScriptPage *p){
    if(!store_string(p->title,TITLE,doc->title)||!store_string(p->agent,sizeof p->agent,ua_current()))return FALSE;
    for(guint i=0;i<doc->nodes->len;i++){
        Node *n=g_ptr_array_index(doc->nodes,i);
        if(tag(n,"script")&&n->script){
            if(p->scripts>=SCRIPT_LIMIT)return FALSE;
            size_t at=p->offsets[p->scripts],len=strlen(n->script);
            if(len+1>PROGRAM-at)return FALSE;
            memcpy(p->code+at,n->script,len+1);p->scripts++;p->offsets[p->scripts]=at+len+1;continue;
        }
        if(n->text||!n->parent||tag(n,"script")||tag(n,"style")||tag(n,"meta"))continue;
        if(p->count>=NODES)return FALSE;
        JNode *o=&p->nodes[p->count++];o->index=i;
        if(!store_string(o->name,sizeof o->name,n->name)||
            !store_string(o->id,sizeof o->id,attr(n,"id"))||
            !store_string(o->classes,sizeof o->classes,attr(n,"class"))||
            !store_string(o->style,INLINE_CSS,attr(n,"style")))return FALSE;
        size_t len=0;
        for(Node *k=n->first;k;k=k->next)if(tag(k,"#text")){
            if(!store_string(o->text+len,TEXT-len,k->text))return FALSE;
            len+=strlen(k->text);
        }
    }
    return TRUE;
}
static gboolean apply_page(Document *doc,const ScriptPage *page,const ScriptPage *result){
    if(page->count!=result->count||!valid(result->title,TITLE))return FALSE;
    for(guint i=0;i<result->count;i++){
        const JNode *n=&result->nodes[i];
        if(n->index!=page->nodes[i].index||!valid(n->text,TEXT)||!valid(n->style,INLINE_CSS)||
            !valid(n->classes,sizeof n->classes))return FALSE;
    }
    for(guint i=0;i<result->count;i++){
        const JNode *before=&page->nodes[i],*changed=&result->nodes[i];
        Node *target=g_ptr_array_index(doc->nodes,before->index);
        if(strcmp(before->text,changed->text)){
            Node *leaf=g_new0(Node,1);leaf->name=g_strdup("#text");
            leaf->parent=target;leaf->text=g_strdup(changed->text);
            target->first=target->last=leaf;g_ptr_array_add(doc->nodes,leaf);
        }
        if(strcmp(before->style,changed->style))set_attr(target,"style",changed->style);
        if(strcmp(before->classes,changed->classes))set_attr(target,"class",changed->classes);
    }
    g_free(doc->title);doc->title=g_strdup(result->title);return TRUE;
}
void run_scripts(Document *doc,GCancellable *cancel){
    if(!enable_local_scripts||!g_str_has_prefix(doc->url,"file:///"))return;
    ScriptPage *p=g_new0(ScriptPage,1);
    if(!collect_page(doc,p)){doc->script_status=-1;g_free(p);return;}
    if(!p->scripts){g_free(p);return;}
    doc->script_status=-1;
    char *exe=g_file_read_link("/proc/self/exe",NULL);
    if(!exe){g_free(p);return;}
    char *dir=g_path_get_dirname(exe),*worker=g_build_filename(dir,"lilt-js",NULL);g_free(exe);g_free(dir);
    GSubprocessLauncher *launcher=g_subprocess_launcher_new(G_SUBPROCESS_FLAGS_STDIN_PIPE|G_SUBPROCESS_FLAGS_STDOUT_PIPE|
                                                           G_SUBPROCESS_FLAGS_STDERR_SILENCE);
    char *environment[]={"LANG=C","TZ=UTC",NULL};
    g_subprocess_launcher_set_environ(launcher,environment);
    g_subprocess_launcher_set_cwd(launcher,"/");
    GSubprocess *proc=g_subprocess_launcher_spawn(launcher,NULL,worker,NULL);
    g_free(worker);g_object_unref(launcher);
    if(!proc){g_free(p);return;}
    GBytes *input=g_bytes_new_static(p,sizeof *p),*output=NULL;
    gboolean ok=g_subprocess_communicate(proc,input,cancel,&output,NULL,NULL);
    if(!ok)g_subprocess_force_exit(proc);
    if(ok && output && g_subprocess_get_successful(proc)&&g_bytes_get_size(output)==sizeof *p){
        const ScriptPage *result=g_bytes_get_data(output,NULL);
        if(apply_page(doc,p,result))doc->script_status=(int)p->scripts;
    }
    g_bytes_unref(input);g_clear_pointer(&output,g_bytes_unref);g_object_unref(proc);g_free(p);
}

