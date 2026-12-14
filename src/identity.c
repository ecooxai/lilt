#include "identity.h"
#include "js_choice.h"
#include <errno.h>
#include <string.h>
#include <glib/gstdio.h>

/* Compatibility string only. Do not send spoofed client hints or claim
 * Chrome features. Linux value measured against an isolated Chrome navigator. */
#if defined(__ANDROID__)
#define PLATFORM "Linux; Android 10; K"
#define MOBILE " Mobile"
#elif defined(__APPLE__)
#define PLATFORM "Macintosh; Intel Mac OS X 10_15_7"
#define MOBILE ""
#else
#define PLATFORM "X11; Linux x86_64"
#define MOBILE ""
#endif
#define BASELINE "Mozilla/5.0 (" PLATFORM ") AppleWebKit/537.36 (KHTML, like Gecko) Chrome/156.0.0.0" MOBILE " Safari/537.36"
static GPrivate snapshot=G_PRIVATE_INIT(g_free);
const char *ua_default(void){return BASELINE;}
static char *path_for_user(void){
    return g_build_filename(g_get_user_config_dir(),"lilt","user-agent",NULL);
}
static gboolean allowed(const char *s,size_t len){
    if(!s||!len||len>LILT_UA_LENGTH||s[0]==' '||s[len-1]==' ')return FALSE;
    for(size_t i=0;i<len;i++)if((unsigned char)s[i]<32||(unsigned char)s[i]>126)return FALSE;
    return TRUE;
}
char *ua_read(void){
    char *path=path_for_user();GStatBuf meta;char *s=NULL;gsize len=0;
    gboolean ok=g_stat(path,&meta)==0&&S_ISREG(meta.st_mode)&&meta.st_size>0&&meta.st_size<=LILT_UA_LENGTH&&
        g_file_get_contents(path,&s,&len,NULL)&&allowed(s,len);
    g_free(path);
    if(!ok){g_free(s);return g_strdup(ua_default());}
    return s;
}
gboolean ua_save(const char *value,GError **err){
    if(!value||!allowed(value,strlen(value))){
        g_set_error_literal(err,G_FILE_ERROR,G_FILE_ERROR_INVAL,"Enter 1–512 printable ASCII characters, without leading or trailing spaces.");return FALSE;
    }
    char *path=path_for_user();gboolean ok=TRUE;
    if(!strcmp(value,ua_default())){
        if(g_unlink(path)<0&&errno!=ENOENT){g_set_error(err,G_FILE_ERROR,g_file_error_from_errno(errno),"Could not reset: %s",g_strerror(errno));ok=FALSE;}
    }else{
        char *dir=g_path_get_dirname(path);
        if(g_mkdir_with_parents(dir,0700)!=0){
            g_set_error(err,G_FILE_ERROR,g_file_error_from_errno(errno),"Could not save: %s",g_strerror(errno));ok=FALSE;
        }else ok=g_file_set_contents_full(path,value,-1,G_FILE_SET_CONTENTS_CONSISTENT,0600,err);
        g_free(dir);
    }
    g_free(path);return ok;
}
/* Snapshot the UA once per navigation, including all redirects, resources
 * and the isolated local script realm, even while Settings is being edited. */
void ua_begin(void){engine_begin();g_private_replace(&snapshot,ua_read());}
void ua_end(void){engine_end();g_private_replace(&snapshot,NULL);}
const char *ua_current(void){const char *s=g_private_get(&snapshot);return s?s:ua_default();}

