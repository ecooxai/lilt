#ifndef LILT_CAPTURE_POLICY_H
#define LILT_CAPTURE_POLICY_H
#include "capture_constants.h"
/* Response-header subset for our top-level documents, not an iframe
 * delegation API. Applies only to camera, microphone and display-capture.
 * Store the effective same-origin/wildcard result, never the raw header. */
static int capture_rule(const char *value,const char *origin){
    if(!strcmp(value,"*"))return 2;
    if(*value++!='(')return 0;
    int own=0;
    while(*value){
        value+=strspn(value," \t");
        if(*value==')')return !value[1]&&own;
        if(!strncmp(value,"self",4)){own=1;value+=4;}
        else if(*value=='"'){
            const char *close=strchr(++value,'"');
            if(!close||close-value>319)return 0;
            g_autofree char *candidate=g_strndup(value,(gsize)(close-value));
            char tuple[320];
            if(!origin_authority(candidate,tuple,sizeof tuple)||
               strlen(candidate)!=strcspn(candidate,"?#")||!strstr(candidate,"://")||
               strchr(strstr(candidate,"://")+3,'/'))return 0;
            if(!strcmp(tuple,origin))own=1;
            value=close+1;
        }else return 0;
        if(!*value||!strchr(" \t)",*value))return 0;
    }
    return 0;
}
static void capture_header(Response *r,const char *header){
    char origin[320];
    if(!origin_authority(r->url,origin,sizeof origin))return;
    if(!header){r->capture_allowed=DEVICE_ALL;return;}
    if(strlen(header)>8192)return;
    unsigned all=0,allowed=DEVICE_ALL,seen=0;
    g_auto(GStrv) entries=g_strsplit(header,",",65);
    for(unsigned i=0;entries[i];i++){
        char *key=g_strstrip(entries[i]),*eq=strchr(key,'=');
        if(i>=64||!eq)return;
        *eq++=0;
        unsigned bit=(unsigned)capture_id(g_strstrip(key));
        if(!bit)continue;
        int scope=capture_rule(g_strstrip(eq),origin);
        if((seen&bit)||!scope){allowed&=~bit;all&=~bit;}
        else if(scope==2)all|=bit;
        seen|=bit;
    }
    r->capture_allowed=allowed;r->capture_all=all;
}
#endif
