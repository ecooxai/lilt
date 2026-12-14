#ifndef LILT_WORKER_RUNTIME_H
#define LILT_WORKER_RUNTIME_H
/* Linux process containment shared by the C interpreter and raster worker.
 * Establish before sending the ready marker or accepting any page bytes. */
#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <unistd.h>
#include <sys/resource.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/syscall.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
static int protect(void){
#if defined(__x86_64__)
#define LILT_ARCH AUDIT_ARCH_X86_64
#elif defined(__aarch64__)
#define LILT_ARCH AUDIT_ARCH_AARCH64
#else
    return -1;
#endif
#ifdef LILT_ARCH
#define ALLOW(sys) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_##sys,0,1),BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)
    struct sock_filter rules[]={
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,arch)),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,LILT_ARCH,1,0),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,nr)),
        /* Establish confinement before input. The only I/O channels are
         * the private stdin/stdout pipes opened by our parent process. */
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_read,0,4),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[0])),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,STDIN_FILENO,0,1),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_write,0,4),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[0])),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,STDOUT_FILENO,0,1),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
        /* New mappings must be anonymous and
         * never executable. No file-backed mappings or mprotect authority. */
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_mmap,0,6),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[2])),
        BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,PROT_EXEC,3,0),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS,offsetof(struct seccomp_data,args[3])),
        BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,MAP_ANONYMOUS,0,1),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM),
        ALLOW(exit),ALLOW(exit_group),ALLOW(brk),ALLOW(munmap),
        ALLOW(mremap),ALLOW(madvise),ALLOW(futex),ALLOW(clock_gettime),ALLOW(gettimeofday),
        ALLOW(rt_sigreturn),ALLOW(rt_sigprocmask),ALLOW(getrandom),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM)
    };
#undef ALLOW
#undef LILT_ARCH
    struct sock_fprog p={.len=sizeof rules/sizeof *rules,.filter=rules};
    return prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)||prctl(PR_SET_SECCOMP,SECCOMP_MODE_FILTER,&p);
#endif
}
static int transfer(void *buf,size_t left,int output){
    char *p=buf;
    while(left){
        ssize_t n=output?write(STDOUT_FILENO,p,left):read(STDIN_FILENO,p,left);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return -1;
        p+=n;left-=(size_t)n;
    }
    return 0;
}
#endif
