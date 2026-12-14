#define _GNU_SOURCE
#include "wire.h"
#include <errno.h>
#include <linux/audit.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>

/* The host starts us inside a dedicated mount/PID/network namespace.
 * Deny socket creation here too. This is not a driver sandbox for arbitrary
 * shaders; allow only the compiled profile and bounded numeric data below. */
static int confine(void) {
    const struct sock_filter rules[] = {
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS, offsetof(struct seccomp_data,arch)),
        BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,AUDIT_ARCH_X86_64,1,0),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS),
        BPF_STMT(BPF_LD|BPF_W|BPF_ABS, offsetof(struct seccomp_data,nr)),
        BPF_JUMP(BPF_JMP|BPF_JGE|BPF_K,0x40000000u,0,1),
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_KILL_PROCESS),
#define DENY(n) BPF_JUMP(BPF_JMP|BPF_JEQ|BPF_K,SYS_##n,0,1), \
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ERRNO|EPERM)
        DENY(socket), DENY(connect), DENY(bind), DENY(listen),
        DENY(execve), DENY(execveat), DENY(ptrace), DENY(mount),
        DENY(io_uring_setup), DENY(unshare), DENY(setns),
#undef DENY
        BPF_STMT(BPF_RET|BPF_K,SECCOMP_RET_ALLOW)
    };
    struct sock_fprog p = {.len=sizeof rules/sizeof rules[0],
                           .filter=(struct sock_filter *)rules};
    /* NVIDIA initializes internal backing storage. A zero file-size limit
     * raises SIGXFSZ even with disk caches disabled. Only a private tmpfs
     * is writable; cap each backing file and forbid persistent shader caches. */
    const rlim_t scratch = 16u*1024*1024;
    alarm(2);
    return setrlimit(RLIMIT_CORE,&(struct rlimit){0,0}) == 0 &&
           setrlimit(RLIMIT_CPU,&(struct rlimit){2,2}) == 0 &&
           setrlimit(RLIMIT_FSIZE,&(struct rlimit){scratch,scratch}) == 0 &&
           prctl(PR_SET_NO_NEW_PRIVS,1,0,0,0) == 0 &&
           prctl(PR_SET_SECCOMP,SECCOMP_MODE_FILTER,&p) == 0;
}

static int transfer(int output, void *buf, size_t n) {
    unsigned char *p = buf;
    while (n) {
        ssize_t done = output ? write(STDOUT_FILENO,p,n) : read(STDIN_FILENO,p,n);
        if (done < 0 && errno == EINTR) continue;
        if (done <= 0) return 0;
        p += done;
        n -= (size_t)done;
    }
    return 1;
}

int main(int argc, char **argv) {
    if (argc != 2 || !confine()) return 2;
    LgMode mode = !strcmp(argv[1],"--hardware") ? LG_HARDWARE :
                  !strcmp(argv[1],"--software") ? LG_SOFTWARE : 0;
    if (!mode) return 2;
    LgRequest r;
    LgVertex vertices[LG_MAX_VERTICES];
    unsigned char extra;
    if (!transfer(0,&r,sizeof r) || !lg_header_ok(&r) ||
        !transfer(0,vertices,r.bytes) || read(STDIN_FILENO,&extra,1) != 0 ||
        !lg_vertices_ok(&r,vertices)) return 3;
    LgReply reply = {.magic=LG_REP, .version=LG_VERSION, .operation=r.operation,
                     .generation=r.generation, .frame=r.frame, .kind=mode,
                     .width=r.width, .height=r.height};
    LiltGpu *g = NULL;
    LgInfo info = {0};
    uint8_t *pixels = NULL;
    reply.status = lg_open(mode,&g,&info);
    if (reply.status == LG_OK && r.operation == LG_QUERY) {
        reply.max_texture_2d = info.max_texture_2d;
        reply.max_bind_groups = info.max_bind_groups;
        reply.max_buffer_size = info.max_buffer_size;
    } else if (reply.status == LG_OK) {
        const size_t n = r.width * r.height * 4u;
        LgFrame f = {r.width,r.height,r.count ? LG_TRIANGLE : LG_CLEAR,{0}};
        for (int k = 0; k < 4; ++k) f.clear[k] = (uint8_t)(r.clear[k]*255.f+.5f);
        pixels = malloc(n);
        if (!pixels) reply.status = LG_ERROR;
        else if (r.count) reply.status = lg_mesh(g,&f,vertices,r.count,pixels,n,r.width*4u);
        else reply.status = lg_render(g,&f,pixels,n,r.width*4u);
        if (reply.status == LG_OK) reply.bytes = (uint32_t)n;
    }
    lg_close(g);
    int ok = transfer(1,&reply,sizeof reply) && transfer(1,pixels,reply.bytes);
    free(pixels);
    return ok ? 0 : 4;
}
