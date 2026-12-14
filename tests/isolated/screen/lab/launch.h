/* Host-only helpers for the finite test capsule. The VM and viewer run
 * in different private namespaces. Only the viewer has a private X socket.
 * The host never takes a shell command, URL, port or image path as input. */
#include <fcntl.h>
#include <dirent.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <sys/prctl.h>
#include <sys/random.h>
#include <sys/stat.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
#include <limits.h>
#include <stdlib.h>
#include <inttypes.h>

typedef struct {const char *file,*digest;} Image;
#ifdef LILT_OFFLINE_SURFACE
#ifdef LILT_BOUND_SURFACE
#include "build/isolated/screen/bound.h"
#elif defined(LILT_PARTIAL_SURFACE)
#include "build/isolated/screen/partial.h"
#elif defined(LILT_SEALED_STILL)
#include "build/isolated/screen/still.h"
#else
#include "build/isolated/screen/presenter.h"
#endif
enum { VIEWER, RENDERER, CLEANER };
_Static_assert(G_N_ELEMENTS(images)==3,"disconnected image catalog");
#else
#include "build/isolated/screen/package.h"
enum { VIEWER, FIXTURES, RENDERER, NETWORK, CLEANER, CLOCKED, PLAYER, PROGRESS, DECODER };
_Static_assert(G_N_ELEMENTS(images)==9,"private image catalog");
#endif
typedef struct {pid_t pid,inner;int in,out;pid_t bootstrap;} Link;
typedef struct {
    char *path[G_N_ELEMENTS(images)];
    char root[64],display[8],auth[PATH_MAX],socket[64];
    gint64 until;
    unsigned failure,boxes,reaped_bootstraps;
} Machine;
static Machine machine;
static volatile sig_atomic_t stopped;
static void stop_signal(int sig){(void)sig;stopped=1;}
static gint64 now(void){return g_get_monotonic_time();}
static int fail_at(unsigned line){if(!machine.failure)machine.failure=line;return 0;}
#define CHECK(x) do{if(!(x))return fail_at(__LINE__);}while(0)
static void close_end(int *p){if(*p>=0)close(*p);*p=-1;}
static void clear_link(Link *p){*p=(Link){.in=-1,.out=-1};}

/* Enforce the same monotonic wall deadline across every request, frame,
 * read/write, teardown and wait. No blocking file reads from web sources. */
static int ready(struct pollfd *fds,unsigned n,gint64 until){
    for(;;){
        gint64 usec=MIN(until,machine.until)-now();
        if(usec<=0||stopped)return 0;
        int rc=poll(fds,n,(int)((usec+999)/1000));
        if(rc<0&&errno==EINTR)continue;
        return rc>0;
    }
}
static int transfer(int fd,void *data,size_t left,int sending){
    unsigned char *p=data;
    while(left){
        short interest=sending?POLLOUT:POLLIN;
        struct pollfd x={fd,interest,0};
        if(fd<0||!ready(&x,1,machine.until)||!(x.revents&interest))return 0;
        ssize_t n=sending?write(fd,p,MIN(left,65536u)):read(fd,p,left);
        if(n<0&&(errno==EAGAIN||errno==EINTR))continue;
        if(n<=0)return 0;
        p+=n;left-=(size_t)n;
    }
    return 1;
}
static int take(Link *p,void *buf,size_t n){return transfer(p->out,buf,n,0);}
static int offer(Link *p,const void *buf,size_t n){return transfer(p->in,(void *)buf,n,1);}
static int header(Link *p,Record m){return offer(p,&m,sizeof m);}
static int equal_msg(Record a,Record b){return !memcmp(&a,&b,sizeof b);}
static int expect(Link *p,Record m){Record r;return take(p,&r,sizeof r)&&equal_msg(r,m);}
/* This build of bwrap uses a short-lived namespace init which is reparented
 * to the subreaper after the outer launcher exits. Account for its exact PID,
 * captured before document transmission, instead of relying on its name. */
static int finish_nested(pid_t *slot,int expected,gint64 end,int bootstrap){
    if(!*slot)return 1;
    CHECK(*slot>1);
    /* The namespace init can still be reaping the inner process at
     * launcher exit. ECHILD means 'not our child', not 'gone'. A transient
     * live child, including reparenting, must fit the original deadline.
     * Accept only a checked exit or kernel-confirmed disappearance. */
    while(now()<end&&!stopped){
        int status;
        pid_t pid=*slot,rc=waitpid(pid,&status,WNOHANG);
        if(rc==pid){
            *slot=0;
            CHECK(WIFEXITED(status)&&WEXITSTATUS(status)==expected);
            if(bootstrap)machine.reaped_bootstraps++;
            return 1;
        }
        if(rc<0){
            if(errno==EINTR)continue;
            CHECK(errno==ECHILD);
            if(kill(pid,0)<0){
                CHECK(errno==ESRCH);
                *slot=0;return 1;
            }
        }
        g_usleep(1000);
    }
    return fail_at(__LINE__);
}
static int wait_for(Link *p,int code,gint64 end){
    if(p->pid<=0)return 0;
    close_end(&p->in);
    struct pollfd pipe={p->out,POLLIN,0};
    unsigned char extra;
    if(!ready(&pipe,1,end)||read(p->out,&extra,1)!=0)return 0;
    close_end(&p->out);
    while(now()<end&&!stopped){
        int status;
        pid_t r=waitpid(p->pid,&status,WNOHANG);
        if(r==p->pid){
            p->pid=0;
            CHECK(WIFEXITED(status)&&WEXITSTATUS(status)==code);
            CHECK(finish_nested(&p->bootstrap,code,end,1));
            CHECK(finish_nested(&p->inner,code,end,0));
            return 1;
        }
        if(r<0&&errno!=EINTR)return 0;
        g_usleep(1000);
    }
    return 0;
}
static int finish(Link *p,int code){return wait_for(p,code,MIN(now()+500000,machine.until));}
static void discard(Link *p){
    close_end(&p->in);close_end(&p->out);
    if(p->pid>0){
        int status;
        pid_t rc;
        do rc=waitpid(p->pid,&status,WNOHANG);while(rc<0&&errno==EINTR);
        if(!rc){
            kill(p->pid,SIGKILL);
            while(waitpid(p->pid,&status,0)<0&&errno==EINTR){}
        }
    }
    clear_link(p);
}
static int exact_mode(const struct stat *s){
    return S_ISREG(s->st_mode)&&(s->st_uid==geteuid()||!s->st_uid)&&
           !(s->st_mode&(S_ISGID|S_ISUID|0022));
}
static int installed(unsigned id){
    struct stat s;
    const char *path=machine.path[id];
    if(lstat(path,&s)||!exact_mode(&s)||s.st_size<=0||s.st_size>32*1024*1024||access(path,X_OK))return 0;
    g_autoptr(GMappedFile) buf=g_mapped_file_new(path,FALSE,NULL);
    return buf&&pinned(g_mapped_file_get_contents(buf),g_mapped_file_get_length(buf),images[id].digest);
}
static int same(const char *a,const char *b){
    struct stat x,y;
    return !stat(a,&x)&&!stat(b,&y)&&x.st_dev==y.st_dev&&x.st_ino==y.st_ino;
}
static int running(pid_t pid,unsigned image){
    char path[64];g_snprintf(path,sizeof path,"/proc/%d/exe",(int)pid);
    return same(path,machine.path[image])&&installed(image);
}
static char *proc(pid_t pid,const char *name,gsize *size){
    g_autofree char *file=g_strdup_printf("/proc/%ld/%s",(long)pid,name);
    char *contents=NULL;
    return g_file_get_contents(file,&contents,size,NULL)?contents:NULL;
}
static int display_check(void){
    const char *display=g_getenv("DISPLAY"),*auth=g_getenv("XAUTHORITY");
    if(!display||!auth||!g_regex_match_simple("^:[0-9]{3}$",display,0,0)||
       atoi(display+1)<250||!g_regex_match_simple("^/tmp/xvfb-run[.][a-zA-Z0-9]+/Xauthority$",auth,0,0))return 0;
    struct stat st;
    if(lstat(auth,&st)||!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||(st.st_mode&077))return 0;
    char lock[64];
    g_snprintf(lock,sizeof lock,"/tmp/.X%s-lock",display+1);
    g_snprintf(machine.socket,sizeof machine.socket,"/tmp/.X11-unix/X%s",display+1);
    if(lstat(machine.socket,&st)||!S_ISSOCK(st.st_mode)||st.st_uid!=geteuid()||
       lstat(lock,&st)||!S_ISREG(st.st_mode)||st.st_uid!=geteuid()||st.st_size>40)return 0;
    g_autofree char *text=NULL;
    if(!g_file_get_contents(lock,&text,NULL,NULL))return 0;
    int pid=atoi(text);
    g_autofree char *path=g_strdup_printf("/proc/%d/exe",pid);
    if(pid<=1||lstat(path,&st)||st.st_uid!=geteuid()||!same(path,"/usr/bin/Xvfb"))return 0;
    gsize total=0;
    g_autofree char *args=proc(pid,"cmdline",&total);
    if(!args||total>4096||total<2||args[total-1])return 0;
    unsigned flags=0;
    for(gsize pos=0;pos<total;){
        const char *x=args+pos;
        pos+=strlen(x)+1;
        const char *next=pos<total?args+pos:"";
        if(!strcmp(x,display))flags|=1;
        else if(!strcmp(x,"-auth")&&!strcmp(next,auth))flags|=2;
        else if(!strcmp(x,"-nolisten")&&!strcmp(next,"tcp"))flags|=4;
        else if(!strcmp(x,"-extension")&&!strcmp(next,"MIT-SHM"))flags|=8;
        else if(!strcmp(x,"-ac")||!strcmp(x,"-listen"))return 0;
    }
    if(flags!=15||strlen(auth)>=sizeof machine.auth)return 0;
    g_strlcpy(machine.auth,auth,sizeof machine.auth);g_strlcpy(machine.display,display,sizeof machine.display);
    return 1;
}
static int verify_mounts(pid_t pid,int ui){
    const char *ns[]={"user","net","mnt","pid","ipc","uts"};
    for(unsigned i=0;i<G_N_ELEMENTS(ns);i++){
        char p[64],q[64];struct stat x,y;
        g_snprintf(p,sizeof p,"/proc/%d/ns/%s",pid,ns[i]);
        g_snprintf(q,sizeof q,"/proc/self/ns/%s",ns[i]);
        if(stat(p,&x)||stat(q,&y)||(x.st_ino==y.st_ino&&x.st_dev==y.st_dev))return 0;
    }
    char path[96];
    g_snprintf(path,sizeof path,"/proc/%d/root",pid);
    g_autoptr(GDir) dir=g_dir_open(path,0,NULL);
    if(!dir)return 0;
    const char *entry;
    while((entry=g_dir_read_name(dir))){
        if(!strcmp(entry,"usr")||!strcmp(entry,"lib")||!strcmp(entry,"lib64"))continue;
        if(!ui&&(!strcmp(entry,"lilt")||!strcmp(entry,"clean")))continue;
        if(ui&&(!strcmp(entry,"tmp")||!strcmp(entry,"viewer")||!strcmp(entry,"etc")||!strcmp(entry,"cookie")))continue;
        return 0;
    }
    if(ui){
        g_snprintf(path,sizeof path,"/proc/%d/root/tmp/.X11-unix",pid);
        g_autoptr(GDir) sockets=g_dir_open(path,0,NULL);
        if(!sockets||g_strcmp0(g_dir_read_name(sockets),strrchr(machine.socket,'/')+1)||
           g_dir_read_name(sockets))return 0;
    }
    g_autofree char *net=proc(pid,"net/dev",NULL);
    if(!net)return 0;
    g_auto(GStrv) lines=g_strsplit(net,"\n",-1);
    if(g_strv_length(lines)!=4||*lines[3])return 0;
    char *row=g_strstrip(lines[2]);
    return g_str_has_prefix(row,"lo:")&&strspn(row+3," 0\t")==strlen(row+3);
}
static int limits_ok(const char *limit){
    const char *names[]={"Max open files","Max file size","Max core file size","Max cpu time","Max address space"};
    const long expected[]={2,0,0,2,268435456};
    for(unsigned i=0;i<G_N_ELEMENTS(names);i++){
        const char *line=strstr(limit,names[i]);
        long a,b;
        if(!line||sscanf(line+strlen(names[i]),"%ld %ld",&a,&b)!=2||a!=expected[i]||b!=expected[i])return 0;
    }
    return 1;
}
static int verify_guest(pid_t pid,const Link *p){
    g_autofree char *status=proc(pid,"status",NULL),*limits=proc(pid,"limits",NULL);
    gsize n=0;
    g_autofree char *env=proc(pid,"environ",&n);
    if(!status||!limits||!env||n||!limits_ok(limits))return 0;
    const char *keys[]={"\nSeccomp:","\nNoNewPrivs:","\nThreads:","\nCapEff:"};
    const char *expected[]={"2","1","1","0000000000000000"};
    for(unsigned i=0;i<G_N_ELEMENTS(keys);i++){
        const char *at=strstr(status,keys[i]);
        char value[40];
        if(!at||sscanf(at+strlen(keys[i]),"%39s",value)!=1||strcmp(value,expected[i]))return 0;
    }
    char path[64];g_snprintf(path,sizeof path,"/proc/%d/fd",pid);
    g_autoptr(GDir) dir=g_dir_open(path,0,NULL);
    if(!dir)return 0;
    unsigned mask=0;
    const char *fd;
    while((fd=g_dir_read_name(dir))){
        unsigned bit=!strcmp(fd,"0")?1:!strcmp(fd,"1")?2:0;
        if(!bit)return 0;
        char name[80];struct stat a,b;
        g_snprintf(name,sizeof name,"%s/%s",path,fd);
        if(stat(name,&a)||!S_ISFIFO(a.st_mode)||fstat(bit==1?p->in:p->out,&b)||
           a.st_dev!=b.st_dev||a.st_ino!=b.st_ino)return 0;
        mask|=bit;
    }
    return mask==3;
}
static int confined(Link *channel,unsigned id){
    pid_t pid=channel->pid;
    for(unsigned depth=0;depth<5;depth++){
        if(running(pid,id)){
            if(!verify_mounts(pid,id==VIEWER))return 0;
            if(id==RENDERER&&!verify_guest(pid,channel))return 0;
            if(id==VIEWER&&!display_check())return 0;
            channel->inner=pid;
            return 1;
        }
        char path[64];
        g_snprintf(path,sizeof path,"/proc/%d/exe",pid);
        if(!same(path,"/usr/bin/bwrap"))return 0;
        if(depth){
            if(channel->bootstrap&&channel->bootstrap!=pid)return 0;
            channel->bootstrap=pid;
        }
        char attr[64],extra;int child;
        g_snprintf(attr,sizeof attr,"task/%d/children",pid);
        g_autofree char *descendants=proc(pid,attr,NULL);
        if(!descendants||sscanf(descendants,"%d %c",&child,&extra)!=1||child<=1)return 0;
        pid=child;
    }
    return 0;
}

/* Build argv in this trusted process. Exec only compiled-in peer names.
 * With a cooperative stop, close and reap before the whole-lab watchdog.
 * Session cleanup cannot signal a process after waitpid has consumed it. */
static int begin(Link *channel,unsigned id){
#ifdef LILT_OFFLINE_SURFACE
    CHECK(id==VIEWER||id==RENDERER);
#endif
    CHECK(!channel->pid&&id<G_N_ELEMENTS(images)&&installed(id));
    const char *args[1024];int used=0;
#define ADD(x) do{if(used>=1023)return 0;args[used++]=(x);}while(0)
#define PAIR(x,y) do{ADD(x);ADD(y);}while(0)
#define BIND(x,y) do{ADD("--ro-bind");PAIR(x,y);}while(0)
#define SET(x,y) do{ADD("--setenv");PAIR(x,y);}while(0)
    int enclosed=id==VIEWER||id==RENDERER;
    if(enclosed){
        ++machine.boxes;
        ADD("/usr/bin/bwrap");ADD("--unshare-all");ADD("--clearenv");
        ADD("--die-with-parent");ADD("--new-session");PAIR("--cap-drop","ALL");
        if(id==RENDERER){
            CHECK(installed(CLEANER));
            ADD("--unshare-user");
            BIND(machine.path[RENDERER],"/lilt");BIND(machine.path[CLEANER],"/clean");
            for(unsigned j=0;j<G_N_ELEMENTS(libs);j++)BIND(libs[j],libs[j]);
        }else{
            CHECK(display_check());
            BIND(machine.path[VIEWER],"/viewer");
            PAIR("--tmpfs","/tmp");PAIR("--dir","/tmp/home");PAIR("--dir","/tmp/.X11-unix");
            BIND(machine.socket,machine.socket);BIND(machine.auth,"/cookie");
            const char *dirs[]={"/lib","/lib64","/usr/lib","/usr/share/glib-2.0",
                "/usr/share/X11","/usr/share/icons","/usr/share/fonts","/etc/fonts"};
            for(unsigned j=0;j<G_N_ELEMENTS(dirs);j++)
                if(g_file_test(dirs[j],G_FILE_TEST_IS_DIR))BIND(dirs[j],dirs[j]);
            SET("DISPLAY",machine.display);SET("XAUTHORITY","/cookie");
            SET("HOME","/tmp/home");SET("LANG","C.UTF-8");
            SET("NO_AT_BRIDGE","1");SET("GDK_BACKEND","x11");SET("GDK_GL","disable");
            SET("GDK_SCALE","1");SET("GTK_CSD","0");SET("GTK_USE_PORTAL","0");
            SET("GTK_THEME","Adwaita");SET("GSETTINGS_BACKEND","memory");
        }
        PAIR("--remount-ro","/");ADD("--");ADD(id==VIEWER?"/viewer":"/clean");
    }else ADD(machine.path[id]);
    args[used]=NULL;
#undef ADD
#undef PAIR
#undef BIND
#undef SET
#ifndef LILT_OFFLINE_SURFACE
    char home[96];
    g_snprintf(home,sizeof home,"HOME=%s",machine.root);
    char *env[]={home,"LANG=C.UTF-8","GSETTINGS_BACKEND=memory","PATH=/usr/bin:/bin",NULL};
#endif
    char *none[]={NULL};
    int rx[2],tx[2];
    CHECK(!pipe2(rx,O_CLOEXEC));
    if(pipe2(tx,O_CLOEXEC)){close(rx[0]);close(rx[1]);return fail_at(__LINE__);}
    pid_t parent=getpid(),pid=fork();
    if(!pid){
        int log=open("/dev/null",O_WRONLY|O_CLOEXEC);
        if(log<0||prctl(PR_SET_PDEATHSIG,SIGKILL)||getppid()!=parent||
           dup2(tx[0],0)<0||dup2(rx[1],1)<0||dup2(log,2)<0||
           close_range(3,~0u,0))_exit(126);
        signal(SIGPIPE,SIG_DFL);
#ifdef LILT_OFFLINE_SURFACE
        if(chdir("/")||!enclosed)_exit(126);
        execve(args[0],(char *const *)args,none);
#else
        if(chdir(id==NETWORK||id==FIXTURES?machine.root:"/"))_exit(126);
        execve(args[0],(char *const *)args,id==NETWORK?env:none);
#endif
        _exit(127);
    }
    close(rx[1]);close(tx[0]);
    if(pid<0){close(rx[0]);close(tx[1]);return fail_at(__LINE__);}
    *channel=(Link){pid,0,tx[1],rx[0],0};
    CHECK(fcntl(rx[0],F_SETFL,O_NONBLOCK)==0&&fcntl(tx[1],F_SETFL,O_NONBLOCK)==0);
    if(!enclosed){
        gint64 end=MIN(machine.until,now()+400000);
        while(!running(pid,id)){
            CHECK(now()<end&&!stopped);
            g_usleep(1000);
        }
    }
    return 1;
}
static int clean_generation(void){
    char path[128];g_snprintf(path,sizeof path,"%s/root.pem",machine.root);
    return unlink(path)==0||errno==ENOENT;
}
static int setup_lab(void){
    const struct rlimit core={0,0},cpu={4,4},mem={768u*1024*1024,768u*1024*1024};
    signal(SIGPIPE,SIG_IGN);
    struct sigaction act={.sa_handler=stop_signal};
    sigemptyset(&act.sa_mask);
    CHECK(!sigaction(SIGTERM,&act,NULL)&&!sigaction(SIGINT,&act,NULL)&&!sigaction(SIGALRM,&act,NULL));
    alarm(13);
    machine.until=now()+11000000;
    CHECK(!setrlimit(RLIMIT_CORE,&core)&&!setrlimit(RLIMIT_CPU,&cpu)&&!setrlimit(RLIMIT_AS,&mem));
    CHECK(!prctl(PR_SET_CHILD_SUBREAPER,1)&&display_check());
    g_autofree char *self=g_file_read_link("/proc/self/exe",NULL);
    CHECK(self&&g_path_is_absolute(self));
    g_autofree char *dir=g_path_get_dirname(self);
    struct stat meta;
    CHECK(!lstat(dir,&meta)&&S_ISDIR(meta.st_mode)&&meta.st_uid==geteuid()&&!(meta.st_mode&077));
    for(unsigned j=0;j<G_N_ELEMENTS(images);j++){
        machine.path[j]=g_build_filename(dir,images[j].file,NULL);
        CHECK(installed(j));
    }
    umask(077);
    g_strlcpy(machine.root,"/tmp/lilt-lab-XXXXXX",sizeof machine.root);
    if(!mkdtemp(machine.root)){machine.root[0]='\0';return fail_at(__LINE__);}
    return 1;
}
static int shutdown_lab(void){
    alarm(0);
    for(unsigned j=0;j<G_N_ELEMENTS(images);j++)g_free(machine.path[j]);
    int tmp_ok=!*machine.root||(clean_generation()&&rmdir(machine.root)==0);
    /* Any unaccounted child is an error. Drain all on exceptional exits. */
    int left=0,status;
    gint64 stop=now()+450000;
    do{
        pid_t pid=waitpid(-1,&status,WNOHANG);
        if(pid<0&&errno==ECHILD){
            if(machine.boxes)printf("BOOTSTRAPS %u %u\n",machine.boxes,machine.reaped_bootstraps);
            return tmp_ok&&!left;
        }
        if(pid>0)left=1;
        else g_usleep(1500);
    }while(now()<stop);
    return 0;
}
