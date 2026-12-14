#ifndef LILT_DECODER_ISOLATE_H
#define LILT_DECODER_ISOLATE_H
/* Linux worker only. The parent supplies a bounded, anonymous input descriptor
 * and an output pipe. Loader setup finishes before this profile, but no byte
 * of the input is consumed until all restrictions are in place. */
#include <errno.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <signal.h>
#include <stddef.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#if defined(__x86_64__) && !defined(__ILP32__)
#define WORKER_ARCH AUDIT_ARCH_X86_64
#elif defined(__aarch64__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
#define WORKER_ARCH AUDIT_ARCH_AARCH64
#else
#error Unsupported Linux decoder ABI
#endif

static int bound(int resource, rlim_t limit) {
    struct rlimit r;
    if (getrlimit(resource, &r)) return -1;
    if (r.rlim_cur > limit) r.rlim_cur = limit;
    r.rlim_max = r.rlim_cur;
    return setrlimit(resource, &r);
}

#define LOAD(field) BPF_STMT(BPF_LD|BPF_W|BPF_ABS, offsetof(struct seccomp_data,field))
#define OK BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)
#define NO BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM)
#define ALLOW(id) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_##id,0,1), OK
#define IO(id,fd) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_##id,0,4), \
                  LOAD(args[0]), BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,fd,0,1), OK, NO

static int isolate(int probe) {
    pid_t parent = getppid();
    if (prctl(PR_SET_PDEATHSIG,SIGKILL,0,0,0) || getppid()!=parent ||
        prctl(PR_SET_DUMPABLE,0,0,0,0) ||
        bound(RLIMIT_CPU,probe ? 4 : 90) || bound(RLIMIT_CORE,0) ||
        bound(RLIMIT_FSIZE,0) || bound(RLIMIT_NOFILE,3) ||
        bound(RLIMIT_AS,768u*1024*1024) || bound(RLIMIT_STACK,8u*1024*1024))
        return -1;
    alarm(probe ? 8 : 900); /* eventual cleanup even if output stalls permanently */
    static const struct sock_filter code[] = {
        LOAD(arch), BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,WORKER_ARCH,1,0),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS),
        LOAD(nr), IO(read,0), IO(write,1),
        ALLOW(exit), ALLOW(exit_group), ALLOW(rt_sigreturn),
        ALLOW(futex), ALLOW(clock_gettime), ALLOW(getpid), ALLOW(gettid),
        ALLOW(sched_getaffinity), ALLOW(brk), ALLOW(munmap), ALLOW(madvise),
        ALLOW(mremap),
        /* Anonymous, non-executable mappings only. No path, device, network,
         * external process, thread creation or replacement syscalls. */
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,__NR_mmap,1,0), NO,
        LOAD(args[2]), BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,PROT_EXEC,0,1), NO,
        LOAD(args[3]), BPF_JUMP(BPF_JMP|BPF_JSET|BPF_K,MAP_ANONYMOUS,0,1), OK, NO
    };
    struct sock_fprog policy = {
        .len = (unsigned short)(sizeof code / sizeof *code),
        .filter = (struct sock_filter *)code
    };
    if (prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0)) return -1;
    /* TSYNC also covers any thread created in a linked library constructor. */
    return syscall(SYS_seccomp,SECCOMP_SET_MODE_FILTER,SECCOMP_FILTER_FLAG_TSYNC,&policy)
           == 0 ? 0 : -1;
}
#undef LOAD
#undef OK
#undef NO
#undef ALLOW
#undef IO
#undef WORKER_ARCH
#endif
