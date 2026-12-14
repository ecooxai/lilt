#ifndef LILT_COMPOSITOR_H
#define LILT_COMPOSITOR_H
#include <gtk/gtk.h>
typedef enum { AUTO_GL, FORCE_CPU, REQUEST_GL } Backend;
extern Backend lilt_backend;
typedef struct { unsigned int texture,framebuffer; int width,height; unsigned uploads; } Layer;
gboolean layer_is_hardware(void);
const char *layer_renderer(void);
gboolean layer_present(Layer *p,cairo_surface_t *image,int w,int h);
void layer_clear(Layer *p);
#endif

