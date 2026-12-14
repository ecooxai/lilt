#include "lilt.h"
#include "identity.h"
#include "js_choice.h"
#include "compositor.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "readiness.h"

static void help(FILE *to){
    fputs("Usage: lilt [--screenshot PATH --width N --height N] [--dump] [--cpu | --gpu] [--enable-local-scripts] [--js-engine v8|quickjs] [URL | FILE]\n"
          "       lilt --readiness HTTP_URL | --preview-sites | --version | --js-worker\n",to);
}
static int dimension(const char *s){
    char *e;long x=strtol(s,&e,10);
    if(!*s||*e||x<1||x>4096)return 0;
    return (int)x;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--js-worker")){
        const char *name=engine_worker(engine_current());
        if(!name)return 2;
        puts(name);return 0;
    }
    if(argc==2&&!strcmp(argv[1],"--preview-sites")){
        char *gtk_args[]={argv[0],NULL};return browser_preview(1,gtk_args);
    }
    if(argc==3&&!strcmp(argv[1],"--readiness"))return readiness(argv[2]);
    const char *url="about:home",*out=NULL;
    int w=1000,h=700;gboolean dump=FALSE,address=FALSE;
    for(int i=1;i<argc;i++){
        if(!strcmp(argv[i],"--version")){puts("Lilt " LILT_VERSION " · C engine");return 0;}
        if(!strcmp(argv[i],"--help")){help(stdout);return 0;}
        if(!strcmp(argv[i],"--screenshot")&&i+1<argc)out=argv[++i];
        else if(!strcmp(argv[i],"--width")&&i+1<argc)w=dimension(argv[++i]);
        else if(!strcmp(argv[i],"--height")&&i+1<argc)h=dimension(argv[++i]);
        else if(!strcmp(argv[i],"--dump"))dump=TRUE;
        else if(!strcmp(argv[i],"--cpu"))lilt_backend=FORCE_CPU;
        else if(!strcmp(argv[i],"--gpu"))lilt_backend=REQUEST_GL;
        else if(!strcmp(argv[i],"--enable-local-scripts"))enable_local_scripts=TRUE;
        else if(!strcmp(argv[i],"--js-engine")&&i+1<argc){
            if(!engine_override(argv[++i])){fputs("Expected --js-engine v8 or quickjs\n",stderr);return 2;}
        }
        else if(argv[i][0]!='-'&&!address){url=argv[i];address=TRUE;}
        else {help(stderr);return 2;}
    }
    if(!w||!h){help(stderr);return 2;}
    char *target=navigation_url(NULL,url);
    if(!target){fputs("Invalid address or unsupported scheme\n",stderr);return 2;}
    if(!out&&!dump){
        char *args[]={argv[0],NULL};
        int r=browser(1,args,target);g_free(target);return r;
    }
    GError *err=NULL;gint64 before=g_get_monotonic_time();
    engine_begin();ua_begin();Response *r=fetch(target,NULL,&err);g_free(target);
    Document *d=r?document_from_response(r,&err):NULL;
    int result=0;
    if(d){
        load_resources(d,NULL);d->viewport_w=w;d->viewport_h=h;run_scripts(d,NULL);
        if(out && !snapshot(d,out,w,h,&err))result=1;
        if(dump){
            char *t=g_strescape(d->title,NULL);
            printf("status=%ld mime=%s title=\"%s\" nodes=%u css_rules=%u images=%d links=%u truncated=%d scripts=%d errors=%u log_entries=%u js_engine=%s elapsed_ms=%.2f\n",
                r->status,r->mime,t,d->nodes->len,d->rules->len,d->image_count,d->links->len,d->truncated,d->script_status,d->script_errors,d->log.count,engine_name(engine_current()),
                (g_get_monotonic_time()-before)/1000.0);g_free(t);
        }
        if(r->status>=400)result=3;
    }else result=1;
    if(err){fprintf(stderr,"Lilt: %s\n",err->message);g_clear_error(&err);}
    free_document(d);free_response(r);ua_end();engine_end();return result;
}

