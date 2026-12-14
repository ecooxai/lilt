#ifndef LILT_TRIAL_PATH_H
#define LILT_TRIAL_PATH_H
static int static_path(const char *path){
    if(!path||*path!='/'||path[1]=='/'||strlen(path)>420||!g_str_has_suffix(path,".js"))return 0;
    const char *part=path+1;
    for(const char *p=path+1;;p++){
        if(!*p||*p=='/'){
            gsize n=(gsize)(p-part);
            if(!n||(n==1&&*part=='.')||(n==2&&!memcmp(part,"..",2)))return 0;
            if(!*p)return 1;
            part=p+1;
        }else if(!g_ascii_isalnum(*p)&&!strchr("-_=.~+",*p))return 0;
    }
}
#endif
