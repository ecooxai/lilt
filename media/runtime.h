#ifndef LILT_MEDIA_RUNTIME_H
#define LILT_MEDIA_RUNTIME_H
#include <gio/gio.h>
#include <string.h>

/* Finder may start a process without either Homebrew bin directory on PATH.
 * Do not change the browser environment or run a login shell to reconstruct it.
 * Only the two fixed decoder executable names are accepted, never a URL, user
 * input or a directory named by page content. */
static gchar *lilt_find_media_tool(const char *tool,const char *const *dirs) {
    if (!tool || (strcmp(tool,"ffmpeg") && strcmp(tool,"ffprobe"))) return NULL;
    gchar *path=g_find_program_in_path(tool);
    if (path && g_path_is_absolute(path) && g_file_test(path,G_FILE_TEST_IS_REGULAR))
        return path;
    g_free(path);
    for (guint i=0;dirs && dirs[i];++i) {
        if (!g_path_is_absolute(dirs[i])) continue;
        path=g_build_filename(dirs[i],tool,NULL);
        if (g_file_test(path,G_FILE_TEST_IS_REGULAR) &&
            g_file_test(path,G_FILE_TEST_IS_EXECUTABLE)) return path;
        g_free(path);
    }
    return NULL;
}

static inline GSubprocess *lilt_media_spawn(GSubprocessLauncher *launcher,
                                           const char **argv,GError **err) {
    static const char *const dirs[]={
#ifdef __APPLE__
        "/opt/homebrew/bin","/usr/local/bin",
        "/opt/homebrew/opt/ffmpeg/bin","/usr/local/opt/ffmpeg/bin",
#endif
        NULL
    };
    const char *tool=argv[0];
    gchar *path=lilt_find_media_tool(tool,dirs);
    if (!path) {
        g_set_error_literal(err,G_IO_ERROR,G_IO_ERROR_NOT_FOUND,
                            "Local media playback requires FFmpeg and FFprobe.");
        return NULL;
    }
    argv[0]=path;
    GSubprocess *child=g_subprocess_launcher_spawnv(launcher,argv,err);
    argv[0]=tool;
    g_free(path);
    return child;
}
#endif
