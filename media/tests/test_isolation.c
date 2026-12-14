#define _POSIX_C_SOURCE 200809L
#include <gio/gio.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

/* Linux-only observation of our own worker with a synthetic clip. Reading one
 * frame forces decoding to start; backpressure keeps the job alive while its
 * status is checked. No attempts to access any disallowed resource. */
static guint field(const char *status, const char *key) {
    const char *line=strstr(status,key);
    g_assert_nonnull(line);
    return (guint)g_ascii_strtoull(line+strlen(key),NULL,10);
}
static void inspect(gconstpointer suffix) {
    char *fixture=g_strdup_printf("build/media-inline/fixture.%s",(const char *)suffix);
    char *contents=NULL;
    gsize n=0;
    g_assert_true(g_file_get_contents(fixture,&contents,&n,NULL));
    g_free(fixture);
    gchar *size=g_strdup_printf("%" G_GSIZE_FORMAT,n);
    GSubprocess *child=g_subprocess_new(G_SUBPROCESS_FLAGS_STDIN_PIPE |
                                        G_SUBPROCESS_FLAGS_STDOUT_PIPE,NULL,
                                        "build/lilt-media","frames",suffix,size,"0","96","64",NULL);
    g_assert_nonnull(child);
    char *path=g_strdup_printf("/proc/%s/status",g_subprocess_get_identifier(child));
    GOutputStream *to=g_subprocess_get_stdin_pipe(child);
    GInputStream *from=g_subprocess_get_stdout_pipe(child);
    alarm(10);
    g_assert_true(g_output_stream_write_all(to,contents,n,NULL,NULL,NULL));
    g_assert_true(g_output_stream_close(to,NULL,NULL));
    g_free(contents);
    g_free(size);
    guint8 frame[96*64*4];
    gsize got=0;
    g_assert_true(g_input_stream_read_all(from,frame,sizeof frame,&got,NULL,NULL));
    g_assert_cmpuint(got,==,sizeof frame);
    g_assert_cmpuint(frame[2],>,220);
    char *status=NULL, *self=NULL;
    g_assert_true(g_file_get_contents(path,&status,NULL,NULL));
    g_assert_true(g_file_get_contents("/proc/self/status",&self,NULL,NULL));
    g_assert_cmpuint(field(status,"NoNewPrivs:"),==,1);
    g_assert_cmpuint(field(status,"Seccomp:"),==,2);
    if (strstr(self,"Seccomp_filters:"))
        g_assert_cmpuint(field(status,"Seccomp_filters:"),>,field(self,"Seccomp_filters:"));
    g_assert_cmpuint(field(status,"Threads:"),==,1);
    g_assert_cmpuint(field(status,"VmSize:"),<=,768u*1024);
    g_test_message("%s worker: seccomp filter active; no-new-privileges; one thread; %u KiB RSS",
                   (const char *)suffix,field(status,"VmRSS:"));
    g_free(self);
    g_free(status);
    g_assert_true(g_input_stream_close(from,NULL,NULL));
    g_assert_true(g_subprocess_wait(child,NULL,NULL));
    g_assert_false(g_file_test(path,G_FILE_TEST_EXISTS));
    alarm(0);
    g_free(path);
    g_object_unref(child);
}
int main(int argc,char **argv) {
    g_test_init(&argc,&argv,NULL);
    g_test_add_data_func("/worker/mp4", "mp4", inspect);
    g_test_add_data_func("/worker/webm","webm",inspect);
    return g_test_run();
}
