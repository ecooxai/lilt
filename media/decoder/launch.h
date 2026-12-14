#ifndef LILT_DECODER_LAUNCH_H
#define LILT_DECODER_LAUNCH_H
#include <gio/gio.h>

/* A fixed trusted executable adjacent to this build. No implicit PATH or
 * legacy FFmpeg fallback when an isolated build cannot launch the helper. */
static inline GSubprocess *lilt_decode_spawn(GSubprocessLauncher *launcher,
                                            const char *job, gboolean mov,
                                            gsize size, guint slot, guint w, guint h,
                                            GError **err) {
    char *self=g_file_read_link("/proc/self/exe",err);
    if (!self) return NULL;
    char *dir=g_path_get_dirname(self);
    char *path=g_build_filename(dir,"lilt-media",NULL);
    g_free(dir);
    g_free(self);
    char bytes[32], index[16], width[16], height[16];
    g_snprintf(bytes,sizeof bytes,"%" G_GSIZE_FORMAT,size);
    g_snprintf(index,sizeof index,"%u",slot);
    g_snprintf(width,sizeof width,"%u",w);
    g_snprintf(height,sizeof height,"%u",h);
    const char *argv[]={path,job,mov?"mp4":"webm",bytes,index,width,height,NULL};
    char *env[]={"LC_ALL=C","OPENBLAS_NUM_THREADS=1",NULL};
    g_subprocess_launcher_set_environ(launcher,env);
    GSubprocess *child=g_subprocess_launcher_spawnv(launcher,argv,err);
    g_free(path);
    return child;
}
#endif
