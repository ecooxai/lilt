#define _GNU_SOURCE
#include "wire.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

static int64_t now_ms(void) {
    struct timespec t;
    if (clock_gettime(CLOCK_MONOTONIC, &t) != 0) return -1;
    return (int64_t)t.tv_sec*1000 + t.tv_nsec/1000000;
}

static int time_left(int64_t deadline) {
    int64_t now = now_ms();
    return now < 0 || now >= deadline ? 0 : (int)(deadline-now);
}

static int ready(int fd, short events, int64_t deadline) {
    struct pollfd watch = {.fd=fd, .events=events};
    int left;
    while ((left=time_left(deadline)) > 0) {
        int n = poll(&watch,1,left);
        if (n < 0 && errno == EINTR) continue;
        return n == 1 && (watch.revents & (events|POLLHUP));
    }
    return 0;
}

static int send_all(int fd, const void *buf, size_t n, int64_t deadline) {
    const unsigned char *p = buf;
    while (n) {
        if (!ready(fd,POLLOUT,deadline)) return 0;
        ssize_t w = send(fd,p,n,MSG_NOSIGNAL|MSG_DONTWAIT);
        if (w < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        if (w <= 0) return 0;
        p += w;
        n -= (size_t)w;
    }
    return 1;
}

static int read_all(int fd, void *buf, size_t n, int64_t deadline) {
    unsigned char *p = buf;
    while (n) {
        if (!ready(fd,POLLIN,deadline)) return 0;
        ssize_t w = recv(fd,p,n,MSG_DONTWAIT);
        if (w < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        if (w <= 0) return 0;
        p += w;
        n -= (size_t)w;
    }
    return 1;
}

static int end_of_reply(int fd, int64_t deadline) {
    unsigned char extra;
    while (ready(fd,POLLIN,deadline)) {
        ssize_t n = recv(fd,&extra,1,MSG_DONTWAIT);
        if (n < 0 && (errno == EAGAIN || errno == EINTR)) continue;
        return n == 0;
    }
    return 0;
}

static int reap_child(pid_t pid, int64_t deadline, int ok) {
    int status;
    while (ok && time_left(deadline)) {
        pid_t got = waitpid(pid,&status,WNOHANG);
        if (got == pid) return WIFEXITED(status) && WEXITSTATUS(status)==0;
        if (got < 0 && errno != EINTR) return 0;
        nanosleep(&(struct timespec){.tv_nsec=1000000},NULL);
    }
    /* Child and descendants have a private process group and bwrap PID
     * namespace. No inherited parent signal handlers are relied upon. */
    kill(-pid,SIGKILL);
    kill(pid,SIGKILL);
    while (waitpid(pid,&status,0) < 0 && errno == EINTR) {}
    return 0;
}

static int path_to(char dest[PATH_MAX], const char *dir, const char *file) {
    int n = snprintf(dest,PATH_MAX,"%s/%s",dir,file);
    return n > 0 && n < PATH_MAX && access(dest,R_OK) == 0;
}

static pid_t start_worker(const char *dir, LgMode mode, int *channel) {
    char worker[PATH_MAX], library[PATH_MAX], icd[PATH_MAX], driver[PATH_MAX];
    if (access("/usr/bin/bwrap",X_OK) ||
        !path_to(worker,dir,"lilt-gpu-worker") || access(worker,X_OK) ||
        !path_to(library,dir,"libwgpu_native.so")) return -1;
    if (mode == LG_SOFTWARE && (!path_to(icd,dir,"lavapipe/lvp.json") ||
        !path_to(driver,dir,"lavapipe/usr/lib/x86_64-linux-gnu/libvulkan_lvp.so")))
        return -1;
    if (mode == LG_HARDWARE && (access("/dev/nvidiactl",F_OK) ||
        access("/dev/nvidia0",F_OK) || access("/usr/share/vulkan/icd.d/nvidia_icd.json",R_OK)))
        return -1;

    char *args[100] = {
        "/usr/bin/bwrap","--unshare-all","--die-with-parent","--clearenv",
        "--cap-drop","ALL","--ro-bind","/usr/lib","/usr/lib",
        "--ro-bind","/usr/lib64","/usr/lib64","--symlink","usr/lib","/lib",
        "--symlink","usr/lib64","/lib64","--ro-bind","/etc/ld.so.cache","/etc/ld.so.cache",
        "--dev","/dev","--proc","/proc","--tmpfs","/tmp",
        "--ro-bind",library,"/gpu/libwgpu_native.so","--ro-bind",worker,"/gpu/worker",
        "--chdir","/gpu","--setenv","HOME","/tmp","--setenv","XDG_CACHE_HOME","/tmp",
        "--setenv","XDG_RUNTIME_DIR","/tmp","--setenv","LP_NUM_THREADS","2",
        "--setenv","MESA_SHADER_CACHE_DISABLE","true","--setenv","__GL_SHADER_DISK_CACHE","0",
        "--setenv","VK_ICD_FILENAMES","/gpu/icd.json","--setenv","VK_DRIVER_FILES","/gpu/icd.json",
        NULL
    };
    char *hardware[] = {
        "--ro-bind","/usr/share/vulkan/icd.d/nvidia_icd.json","/gpu/icd.json",
        "--dev-bind","/dev/nvidiactl","/dev/nvidiactl",
        "--dev-bind","/dev/nvidia0","/dev/nvidia0",
        "--ro-bind","/usr/share/glvnd/egl_vendor.d/10_nvidia.json",
                    "/usr/share/glvnd/egl_vendor.d/10_nvidia.json",
        "/gpu/worker","--hardware",NULL
    };
    char *software[] = {
        "--ro-bind",icd,"/gpu/icd.json",
        "--ro-bind",driver,"/gpu/usr/lib/x86_64-linux-gnu/libvulkan_lvp.so",
        "/gpu/worker","--software",NULL
    };
    size_t i = 0;
    while (args[i]) ++i;
    char **tail = mode == LG_HARDWARE ? hardware : software;
    while (*tail) {
        if (i >= sizeof args/sizeof args[0]-1) return -1;
        args[i++] = *tail++;
    }
    args[i] = NULL;
    int s[2];
    if (socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,s)) return -1;
    if (s[0] <= 2 || s[1] <= 2) { close(s[0]); close(s[1]); return -1; }
    pid_t pid = fork();
    if (!pid) {
        char *env[] = {NULL};
        int nullfd = open("/dev/null",O_WRONLY|O_CLOEXEC);
        if (setpgid(0,0) || nullfd < 0 || dup2(s[1],0) < 0 || dup2(s[1],1) < 0 ||
            dup2(nullfd,2) < 0 || close_range(3,UINT_MAX,0)) _exit(126);
        execve(args[0],args,env);
        _exit(127);
    }
    close(s[1]);
    if (pid < 0) close(s[0]);
    else *channel = s[0];
    return pid;
}

static int reply_ok(const LgRequest *r, LgMode mode, const LgReply *p) {
    if (p->magic != LG_REP || p->version != LG_VERSION || p->operation != r->operation ||
        p->generation != r->generation || p->frame != r->frame || p->kind != (uint32_t)mode ||
        p->reserved[0] || p->reserved[1] || p->width != r->width || p->height != r->height ||
        p->status > LG_ERROR) return 0;
    if (p->status != LG_OK) return p->bytes == 0;
    if (r->operation == LG_QUERY) {
        return !p->bytes && p->max_texture_2d && p->max_texture_2d <= 65536 &&
               p->max_bind_groups && p->max_bind_groups <= 64 &&
               p->max_buffer_size && p->max_buffer_size <= (1ull<<40);
    }
    return p->bytes == 4u*r->width*r->height &&
           !p->max_texture_2d && !p->max_bind_groups && !p->max_buffer_size;
}

static LgStatus exchange(const char *dir, LgMode mode, const LgRequest *r,
                         const LgVertex *v, void *pixels, LgCaps *caps) {
    if (!dir || dir[0] != '/' || (mode != LG_HARDWARE && mode != LG_SOFTWARE) ||
        !lg_header_ok(r) || !lg_vertices_ok(r,v)) return LG_INVALID;
    int64_t start = now_ms(), deadline = start + 2000;
    if (start < 0) return LG_ERROR;
    int fd = -1;
    pid_t pid = start_worker(dir,mode,&fd);
    if (pid < 0) return LG_UNAVAILABLE;
    LgReply p = {0};
    int ok = send_all(fd,r,sizeof *r,deadline) && send_all(fd,v,r->bytes,deadline) &&
             shutdown(fd,SHUT_WR) == 0 && read_all(fd,&p,sizeof p,deadline) &&
             reply_ok(r,mode,&p);
    void *private_frame = NULL;
    if (ok && p.bytes) {
        private_frame = malloc(p.bytes);
        ok = private_frame && read_all(fd,private_frame,p.bytes,deadline);
    }
    if (ok) ok = end_of_reply(fd,deadline);
    close(fd);
    if (!reap_child(pid,deadline,ok)) ok = 0;
    if (ok && p.status == LG_OK) {
        if (caps) *caps = (LgCaps){mode,p.max_texture_2d,p.max_bind_groups,p.max_buffer_size};
        if (pixels && private_frame) memcpy(pixels,private_frame,p.bytes);
    }
    free(private_frame);
    return ok ? (LgStatus)p.status : LG_ERROR;
}

LgStatus lg_host_query(const char *dir, LgMode mode, uint32_t generation, LgCaps *out) {
    if (!out) return LG_INVALID;
    *out = (LgCaps){0};
    LgRequest r = {.magic=LG_REQ, .version=LG_VERSION, .operation=LG_QUERY,
                   .generation=generation};
    return exchange(dir,mode,&r,NULL,NULL,out);
}

LgStatus lg_host_submit(const char *dir, LgMode mode,
                        uint32_t generation, uint32_t frame,
                        uint32_t width, uint32_t height, const float clear[4],
                        const LgVertex *vertices, size_t count,
                        void *pixels, size_t capacity) {
    if (!pixels || !clear || width > LG_WIRE_SIDE || height > LG_WIRE_SIDE ||
        capacity < 4u*width*height || count > LG_MAX_VERTICES) return LG_INVALID;
    LgRequest r = {.magic=LG_REQ, .version=LG_VERSION, .operation=LG_SUBMIT,
                   .generation=generation, .frame=frame, .bytes=(uint32_t)(count*sizeof *vertices),
                   .width=width, .height=height, .count=(uint32_t)count,
                   .profile=count ? LG_PROFILE_VERTEX : 0};
    memcpy(r.clear,clear,sizeof r.clear);
    return exchange(dir,mode,&r,vertices,pixels,NULL);
}
