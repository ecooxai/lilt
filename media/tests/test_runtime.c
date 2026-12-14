#include "../runtime.h"

int main(int argc,char **argv) {
    g_assert_cmpint(argc,==,2);
    const char *const dirs[]={"relative/path",argv[1],NULL};
    g_assert_true(g_path_is_absolute(argv[1]));
    /* Simulate a launch without shell-initialized PATH. No helper is executed. */
    g_assert_true(g_setenv("PATH","/nonexistent-lilt-test-path",TRUE));
    g_assert_null(lilt_find_media_tool("ffprobe",NULL));
    g_assert_null(lilt_find_media_tool("../../ffmpeg",dirs));
    g_assert_null(lilt_find_media_tool("other",dirs));
    g_assert_null(lilt_find_media_tool("ffmpeg",dirs)); /* exists but not executable */
    gchar *found=lilt_find_media_tool("ffprobe",dirs);
    gchar *expected=g_build_filename(argv[1],"ffprobe",NULL);
    g_assert_cmpstr(found,==,expected);
    g_free(found);
    g_assert_true(g_setenv("PATH",argv[1],TRUE));
    found=lilt_find_media_tool("ffprobe",NULL);
    g_assert_cmpstr(found,==,expected);
    g_free(found);
    g_free(expected);
    g_print("ok: missing PATH, fixed fallback, executable checks, PATH preference, traversal rejection\n");
    return 0;
}
