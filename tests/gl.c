/* An unmapped GDK window, independent framebuffer. No desktop capture. */
#include "src/lilt.h"
#include "src/compositor.h"
#include <epoxy/gl.h>
#include <string.h>
int main(int argc,char **argv){
    if(!gtk_init_check(&argc,&argv))return 77;
    GtkWidget *w=gtk_window_new(GTK_WINDOW_TOPLEVEL);gtk_widget_realize(w);
    GError *error=NULL;
    GdkGLContext *ctx=gdk_window_create_gl_context(gtk_widget_get_window(w),&error);
    if(!ctx){g_printerr("%s\n",error->message);return 77;}
    gdk_gl_context_set_required_version(ctx,3,2);
    if(!gdk_gl_context_realize(ctx,&error)){g_printerr("%s\n",error->message);return 77;}
    gdk_gl_context_make_current(ctx);
    g_print("GL %s | hardware=%s\n",layer_renderer(),layer_is_hardware()?"yes":"no");
    GLuint target,output;
    glGenTextures(1,&output);glBindTexture(GL_TEXTURE_2D,output);
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,256,128,0,GL_RGBA,GL_UNSIGNED_BYTE,NULL);
    glGenFramebuffers(1,&target);glBindFramebuffer(GL_FRAMEBUFFER,target);
    glFramebufferTexture2D(GL_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,output,0);
    glDrawBuffer(GL_COLOR_ATTACHMENT0);glReadBuffer(GL_COLOR_ATTACHMENT0);
    g_assert_cmpint(glCheckFramebufferStatus(GL_FRAMEBUFFER),==,GL_FRAMEBUFFER_COMPLETE);
    const char *source="<body style='margin:0'><div style='background:red;height:32px'></div><div style='background:blue;height:32px'></div>";
    Document *d=parse_document("about:blank",source,strlen(source));
    cairo_surface_t *image=cairo_image_surface_create(CAIRO_FORMAT_ARGB32,128,64);
    cairo_t *cr=cairo_create(image);render(d,cr,128,64);cairo_destroy(cr);
    Layer l={0};
    g_assert_true(layer_present(&l,image,256,128));g_assert_cmpuint(l.uploads,==,1);
    for(int i=0;i<4;i++){
        unsigned char bottom[4],top[4];
        glReadPixels(110,10,1,1,GL_RGBA,GL_UNSIGNED_BYTE,bottom);
        glReadPixels(110,110,1,1,GL_RGBA,GL_UNSIGNED_BYTE,top);
        g_assert_cmphex(top[0],==,255);g_assert_cmphex(top[2],==,0);
        g_assert_cmphex(bottom[2],==,255);g_assert_cmphex(bottom[0],==,0);
        g_assert_true(layer_present(&l,NULL,256,128));
    }
    g_assert_cmpuint(l.uploads,==,1);
    g_print("PASS: DOM red/blue readback, double-size blit, 4 cached presentations, 1 upload\n");
    layer_clear(&l);cairo_surface_destroy(image);free_document(d);
    glBindFramebuffer(GL_FRAMEBUFFER,0);glDeleteTextures(1,&output);glDeleteFramebuffers(1,&target);
    gdk_gl_context_clear_current();g_object_unref(ctx);gtk_widget_destroy(w);
    return 0;
}

