#define _GNU_SOURCE
#include "observe.h"
#include "src/worker_runtime.h"
#include <fcntl.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/socket.h>
#include <signal.h>
#include <limits.h>

/* One document, no arguments or ambient integration. Both prototype transports
 * must be pipes. Check these boundaries before acknowledging the parent. */
static int restricted(void){
    struct stat st;
    if(fstat(0,&st)||!S_ISFIFO(st.st_mode)||fstat(1,&st)||!S_ISFIFO(st.st_mode))return 0;
    if(syscall(SYS_close_range,2u,UINT_MAX,0u)!=0)return 0;
    if(clearenv()!=0)return 0;
    const struct rlimit zero={0,0},pipes={2,2};
#ifdef LILT_V8_OBSERVER
    extern int isolated_v8_start(void);
    if(setrlimit(RLIMIT_CORE,&zero)||setrlimit(RLIMIT_FSIZE,&zero)||
       setrlimit(RLIMIT_NOFILE,&pipes)||!isolated_v8_start())return 0;
#else
    const struct rlimit cpu={2,2},mem={256u*1024*1024,256u*1024*1024};
    if(setrlimit(RLIMIT_CORE,&zero)||setrlimit(RLIMIT_FSIZE,&zero)||setrlimit(RLIMIT_NOFILE,&pipes)||
       setrlimit(RLIMIT_CPU,&cpu)||setrlimit(RLIMIT_AS,&mem))return 0;
#endif
    alarm(3);
    if(protect())return 0;
    /* Harmless probes of our own boundary. No connection to a service.
     * EPERM, not a missing path or FD shortage, must cause each refusal. */
    if(open("/dev/null",O_RDONLY)!=-1||errno!=EPERM)return 0;
    if(open("/",O_RDONLY|O_DIRECTORY)!=-1||errno!=EPERM)return 0;
    if(socket(AF_INET,SOCK_STREAM,0)!=-1||errno!=EPERM)return 0;
    if(socket(AF_UNIX,SOCK_STREAM,0)!=-1||errno!=EPERM)return 0;
    if(write(2,"",0)!=-1||errno!=EPERM)return 0;
    return 1;
}
int main(int argc,char **argv){
    (void)argv;
    if(argc!=1||!restricted())return 9;
    uint32_t hello[]={OBS_READY,OBS_VERSION,MAX_TRANSCRIPT,sizeof(ObserverResult)};
    if(transfer(hello,sizeof hello,1))return 9;
    ObserverInput in={0};
    ObserverResult out={.magic=OBS_DONE,.status=OBS_MALFORMED};
    if(!transfer(&in,sizeof in,0)&&in.magic==OBS_MAGIC&&in.version==OBS_VERSION&&
       in.bytes&&in.bytes<=MAX_TRANSCRIPT&&in.count&&in.count<=MAX_ASSETS){
        unsigned char *buf=malloc(in.bytes),more;
        if(!buf)return 4;
        if(!transfer(buf,in.bytes,0)&&read(0,&more,1)==0)observe_transcript(buf,&in,&out);
        free(buf);
    }
    return transfer(&out,sizeof out,1)?5:0;
}
