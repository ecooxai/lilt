#define _GNU_SOURCE
#include "js_choice.h"
#include "worker_io.h"
#include <glib/gstdio.h>
#include <errno.h>
#include <fcntl.h>
#include <string.h>
/* An override is parsed before the browser starts. Never load worker paths
 * from config, the URL, an environment variable or a page's filesystem. */
static ScriptEngine launch;
static GPrivate pinned=G_PRIVATE_INIT(NULL);

ScriptEngine engine_parse(const char *name){
    if(!g_strcmp0(name,"v8"))return SCRIPT_V8;
    if(!g_strcmp0(name,"quickjs"))return SCRIPT_QUICKJS;
    return SCRIPT_INVALID;
}
const char *engine_name(ScriptEngine e){
    return e==SCRIPT_V8?"v8":e==SCRIPT_QUICKJS?"quickjs":"invalid";
}
const char *engine_worker(ScriptEngine e){
    return e==SCRIPT_V8?"lilt-js-v8":e==SCRIPT_QUICKJS?"lilt-js":NULL;
}
gboolean engine_available(ScriptEngine e){
    const char *name=engine_worker(e);
    if(!name)return FALSE;
    g_autofree char *file=local_worker_path(name);
    return file&&g_file_test(file,G_FILE_TEST_IS_EXECUTABLE);
}
ScriptEngine engine_default(void){
#ifdef __linux__
    /* Full installations default to V8 even if a damaged or missing worker
     * is discovered. Never retry the same script using a different engine.
     * Only a deliberate minimal, QuickJS-only package lacks both siblings. */
    g_autofree char *worker=local_worker_sibling("lilt-js-v8");
    g_autofree char *required=local_worker_sibling("lilt-js-v8.required");
    struct stat st;
    if(!worker||!required)return SCRIPT_INVALID;
    if(!lstat(worker,&st)||errno!=ENOENT||!lstat(required,&st)||errno!=ENOENT)
        return SCRIPT_V8;
#endif
    return SCRIPT_QUICKJS;
}
static char *option_path(void){
    return g_build_filename(g_get_user_config_dir(),"lilt","js-engine",NULL);
}
ScriptEngine engine_read(void){
    g_autofree char *file=option_path();
#ifdef __linux__
    int fd=open(file,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(fd<0)return errno==ENOENT?engine_default():SCRIPT_INVALID;
    struct stat st;char buf[8]={0};ssize_t n=-1;
    if(!fstat(fd,&st)&&S_ISREG(st.st_mode)&&st.st_size>0&&st.st_size<8)
        n=read(fd,buf,sizeof buf);
    close(fd);
    if(n<=0||n>7||n!=st.st_size||memchr(buf,0,(size_t)n))return SCRIPT_INVALID;
    return engine_parse(buf);
#else
    return engine_default();
#endif
}
gboolean engine_save(ScriptEngine e,GError **err){
    if(!engine_available(e)){
        g_set_error_literal(err,G_FILE_ERROR,G_FILE_ERROR_NOENT,
            "This JavaScript engine is not installed. Run make browser to install both.");
        return FALSE;
    }
    g_autofree char *file=option_path(),*dir=g_path_get_dirname(file);
    if(g_mkdir_with_parents(dir,0700)){
        g_set_error(err,G_FILE_ERROR,g_file_error_from_errno(errno),
                    "Could not save engine choice: %s",g_strerror(errno));return FALSE;
    }
    return g_file_set_contents_full(file,engine_name(e),-1,G_FILE_SET_CONTENTS_CONSISTENT,0600,err);
}
gboolean engine_override(const char *name){
    launch=engine_parse(name);return launch!=SCRIPT_INVALID;
}
gboolean engine_overridden(void){return launch!=SCRIPT_INVALID;}
void engine_begin(void){
    ScriptEngine selected=launch?launch:engine_read();
    g_private_set(&pinned,GINT_TO_POINTER((int)selected+1));
}
void engine_end(void){g_private_set(&pinned,NULL);}
ScriptEngine engine_current(void){
    gpointer selected=g_private_get(&pinned);
    if(selected)return (ScriptEngine)(GPOINTER_TO_INT(selected)-1);
    return launch?launch:engine_read();
}
