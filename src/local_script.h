#ifndef LILT_LOCAL_SCRIPT_H
#define LILT_LOCAL_SCRIPT_H
#include <errno.h>
#include "script_wire.h"
#include <stdint.h>
#include <fcntl.h>
#include <unistd.h>
/* Only the opt-in local parent can load scripts. Open beneath the
 * document directory one component at a time. No worker file capabilities,
 * no redirects, and no interpretation of a remote base as a local directory. */
static char *sibling_program(const char *owner,const char *url,size_t remaining,GCancellable *cancel){
    if(!remaining||!local(owner)||!local(url))return NULL;
    char *base=g_filename_from_uri(owner,NULL,NULL);
    char *clean=g_strndup(url,strcspn(url,"?#"));
    char *file=g_filename_from_uri(clean,NULL,NULL),*path=NULL,*result=NULL;
    g_free(clean);
    int dir=-1,fd=-1;
    if(!base||!file||(!g_str_has_suffix(file,".js")&&!g_str_has_suffix(file,".mjs")))goto done;
    path=g_path_get_dirname(base);
    size_t length=strlen(path);
    if(length<2||!g_str_has_prefix(file,path)||file[length]!='/')goto done;
    const char *component=file+length+1;
    dir=open(path,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
    if(dir<0)goto done;
    for(unsigned i=0;i<16;i++){
        const char *slash=strchr(component,'/');
        size_t len=slash?(size_t)(slash-component):strlen(component);
        if(!len||len>255||(len==1&&*component=='.')||(len==2&&!strncmp(component,"..",2))||
           g_cancellable_is_cancelled(cancel))goto done;
        char piece[256];memcpy(piece,component,len);piece[len]=0;
        if(!slash){
            fd=openat(dir,piece,O_RDONLY|O_CLOEXEC|O_NOFOLLOW|O_NONBLOCK);
            break;
        }
        int sub=openat(dir,piece,O_RDONLY|O_DIRECTORY|O_CLOEXEC|O_NOFOLLOW);
        if(sub<0)goto done;
        close(dir);dir=sub;component=slash+1;
    }
    struct stat info;
    if(fd<0||fstat(fd,&info)||!S_ISREG(info.st_mode)||info.st_size<0||(uintmax_t)info.st_size>=remaining)goto done;
    size_t bytes=(size_t)info.st_size,current=0;
    char *text=g_malloc(bytes+1);
    while(current<bytes&&!g_cancellable_is_cancelled(cancel)){
        ssize_t got=read(fd,text+current,bytes-current);
        if(got<0&&errno==EINTR)continue;
        if(got<=0)break;
        current+=(size_t)got;
    }
    if(current==bytes&&g_utf8_validate(text,bytes,NULL)){text[bytes]=0;result=text;}
    else g_free(text);
done:
    if(fd>=0)close(fd);
    if(dir>=0)close(dir);
    g_free(base);g_free(path);g_free(file);return result;
}
static void local_programs(Document *d,GCancellable *cancel){
    if(!enable_local_scripts||!local(d->url))return;
    /* Map the selected document directory onto a virtual root; never expose
     * absolute host paths to import.meta or to the worker. */
    g_autofree char *folder=g_strndup(d->url,strcspn(d->url,"?#"));
    char *slash=strrchr(folder,'/');if(!slash)return;
    slash[1]=0;
    size_t remaining=PROGRAM;
    int loads=0;
    for(unsigned i=0;i<d->nodes->len&&remaining&&loads<SCRIPT_LIMIT;i++){
        Node *n=g_ptr_array_index(d->nodes,i);
        if(template_content(n))continue;
        gboolean hint=tag(n,"link")&&!g_ascii_strcasecmp(attr(n,"rel"),"modulepreload");
        if(!hint&&!tag(n,"script"))continue;
        const char *type=attr(n,"type");
        gboolean module=!g_ascii_strcasecmp(type,"module");
        if(field_has(n,"nomodule")&&!module)continue;
        if(n->script){
            size_t bytes=strlen(n->script)+1;
            if(bytes>=remaining)break;
            remaining-=bytes;continue;
        }
        const char *src=attr(n,hint?"href":"src");
        if(!*src||field_has(n,"integrity")||
           (*type&&!module&&g_ascii_strcasecmp(type,"text/javascript")&&g_ascii_strcasecmp(type,"application/javascript")))continue;
        char *resolved=resolve_url(d->base,src);loads++;
        if(resolved&&g_str_has_prefix(resolved,folder)&&policy_url(d,CSP_SCRIPT_ELEM,resolved)){
            n->script=sibling_program(d->url,resolved,remaining,cancel);
            if(n->script)n->script_url=g_strconcat("file:///",resolved+strlen(folder),NULL);
        }
        g_free(resolved);
        if(n->script)remaining-=strlen(n->script)+1;
    }
}
#endif
