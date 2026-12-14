/* Test internal framing and cancellation, without linking host.o twice.
 * No device is opened: the real isolated worker refuses each invalid envelope
 * before requesting an adapter. The CPU-only launcher mounts no GPU nodes. */
#include "host.c"
#include <assert.h>

static void rejected(const char *dir, const LgRequest *r, size_t n,
                     const void *body, size_t len) {
    int fd = -1;
    int64_t end = now_ms()+2000;
    pid_t pid = start_worker(dir,LG_SOFTWARE,&fd);
    assert(pid > 0 && fd >= 0);
    assert(send_all(fd,r,n,end) && send_all(fd,body,len,end));
    assert(shutdown(fd,SHUT_WR)==0);
    assert(end_of_reply(fd,end));
    close(fd);
    int status = 0;
    assert(waitpid(pid,&status,0)==pid);
    assert(WIFEXITED(status) && WEXITSTATUS(status)==3);
}

int main(int argc, char **argv) {
    assert(argc==2);
    const LgRequest query = {.magic=LG_REQ,.version=LG_VERSION,.operation=LG_QUERY,
                             .generation=123};
    LgReply p = {.magic=LG_REP,.version=LG_VERSION,.operation=LG_QUERY,.generation=123,
                 .kind=LG_SOFTWARE,.max_texture_2d=8192,.max_bind_groups=4,
                 .max_buffer_size=268435456};
    assert(reply_ok(&query,LG_SOFTWARE,&p));
    assert(!reply_ok(&query,LG_HARDWARE,&p));
    p.frame = 1;
    assert(!reply_ok(&query,LG_SOFTWARE,&p));
    p.frame = 0;
    ++p.generation;
    assert(!reply_ok(&query,LG_SOFTWARE,&p));
    --p.generation;
    ++p.bytes;
    assert(!reply_ok(&query,LG_SOFTWARE,&p));

    rejected(argv[1],&query,sizeof query-1,NULL,0);
    rejected(argv[1],&query,sizeof query,"x",1);
    LgRequest bad = query;
    bad.reserved[1] = 1;
    rejected(argv[1],&bad,sizeof bad,NULL,0);
    bad = query;
    ++bad.version;
    rejected(argv[1],&bad,sizeof bad,NULL,0);
    bad = (LgRequest){.magic=LG_REQ,.version=LG_VERSION,.operation=LG_SUBMIT,
                      .generation=123,.frame=1,.width=64,.height=64,.count=3,
                      .profile=LG_PROFILE_VERTEX,.bytes=3*sizeof(LgVertex)};
    LgVertex v[3] = {{0}};
    rejected(argv[1],&bad,sizeof bad,v,sizeof v-1);
    v[1].y = 2;
    rejected(argv[1],&bad,sizeof bad,v,sizeof v);
    ++bad.profile;
    rejected(argv[1],&bad,sizeof bad,NULL,0);

    /* A missing EOF cannot hang navigation cancellation. Hold the input
     * stream open and exercise parent-side deadline + kill + waitpid. */
    int fd = -1;
    pid_t pid = start_worker(argv[1],LG_SOFTWARE,&fd);
    assert(pid>0 && fd>=0);
    int64_t start = now_ms();
    assert(send_all(fd,&query,sizeof query,start+120));
    assert(!ready(fd,POLLIN,start+120));
    assert(!reap_child(pid,start+120,0));
    close(fd);
    int64_t elapsed = now_ms()-start;
    assert(elapsed >= 115 && elapsed < 1000);
    errno = 0;
    assert(waitpid(-1,NULL,WNOHANG)==-1 && errno==ECHILD);
    printf("wire invalid-requests=7 mismatched-replies=4 cancel=%lldms reaped=1\n",
           (long long)elapsed);
    return 0;
}
