/* No path from a page. The owner delivers one route from its independent
 * private test-server manifest, over a dedicated pipe. One connection only. */
#define main unused_private_controller
#include "../fields/collect.c"
#undef main
#include "scope.h"
#if !defined(LILT_PRIVATE_FIELDS) || !defined(LILT_PRIVATE_BOOT_ASSET)
#error Receipt transport: private asset-only build
#endif
int main(int argc,char **argv){
    (void)protect;
    struct stat st;
    if(argc!=3||fstat(0,&st)||!S_ISFIFO(st.st_mode)||fstat(1,&st)||!S_ISFIFO(st.st_mode))return 2;
    const struct rlimit zero={0,0},cpu={4,4},mem={512u<<20,512u<<20};
    if(setrlimit(RLIMIT_CORE,&zero)||setrlimit(RLIMIT_FSIZE,&zero)||
       setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem))return 2;
    alarm(12);
    if(!*argv[1]||strlen(argv[1])>5||strspn(argv[1],"0123456789")!=strlen(argv[1]))return 2;
    Envelope e={.id=0x4c464131,.total=sizeof e,.port=(uint32_t)atoi(argv[1])};
    char path[29]={0};
    unsigned char tail;
    if(e.port<1024||e.port>65535||transfer(&e.lease,sizeof e.lease,0)||
       transfer(path,28,0)||read(0,&tail,1)!=0||!test_route(path)||!current_lease(&e.lease))return 2;
    g_autofree char *target=g_strdup_printf("https://127.0.0.1:%u%s",e.port,path);
    return read_doc(&e,target,argv[2]);
}
