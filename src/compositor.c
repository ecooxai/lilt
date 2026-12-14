#include "compositor.h"
#include <epoxy/gl.h>
#include <string.h>

Backend lilt_backend=AUTO_GL;
const char *layer_renderer(void){const char *s=(const char *)glGetString(GL_RENDERER);return s?s:"unavailable";}
gboolean layer_is_hardware(void){
    char *name=g_ascii_strdown(layer_renderer(),-1);
    gboolean hw=!strstr(name,"llvmpipe")&&!strstr(name,"softpipe")&&!strstr(name,"software")&&
        !strstr(name,"swiftshader")&&!strstr(name,"unavailable");
    g_free(name);
    return hw;
}
void layer_clear(Layer *p){
    if(p->texture)glDeleteTextures(1,&p->texture);
    if(p->framebuffer)glDeleteFramebuffers(1,&p->framebuffer);
    *p=(Layer){0};
}
/* Cairo shapes and rasterizes the DOM. The GL compositor uploads visible
 * pixels only, then flips and scales the layer into GTK's framebuffer.
 * A redraw with no input change reuses the texture without a new upload. */
gboolean layer_present(Layer *p,cairo_surface_t *image,int w,int h){
    if(w<1||h<1||!epoxy_is_desktop_gl()||epoxy_gl_version()<32)return FALSE;
    GLint lastRead=0,lastTexture=0,maxSize=0;
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING,&lastRead);
    glGetIntegerv(GL_TEXTURE_BINDING_2D,&lastTexture);
    glGetIntegerv(GL_MAX_TEXTURE_SIZE,&maxSize);
    gboolean scissor=glIsEnabled(GL_SCISSOR_TEST);
    if(scissor)glDisable(GL_SCISSOR_TEST);
    gboolean ok=FALSE;
    if(image){
        if(cairo_surface_status(image)!=CAIRO_STATUS_SUCCESS)goto restore;
        int iw=cairo_image_surface_get_width(image),ih=cairo_image_surface_get_height(image);
        if(iw<=0||ih<=0||iw>maxSize||ih>maxSize||cairo_image_surface_get_stride(image)!=iw*4)goto restore;
        cairo_surface_flush(image);
        if(!p->texture)glGenTextures(1,&p->texture);
        if(!p->framebuffer)glGenFramebuffers(1,&p->framebuffer);
        glBindTexture(GL_TEXTURE_2D,p->texture);
        if(iw!=p->width||ih!=p->height){
            glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA8,iw,ih,0,GL_BGRA,GL_UNSIGNED_BYTE,NULL);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
            p->width=iw;p->height=ih;
        }
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,iw,ih,GL_BGRA,GL_UNSIGNED_BYTE,cairo_image_surface_get_data(image));
        glBindFramebuffer(GL_READ_FRAMEBUFFER,p->framebuffer);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER,GL_COLOR_ATTACHMENT0,GL_TEXTURE_2D,p->texture,0);
        glReadBuffer(GL_COLOR_ATTACHMENT0);p->uploads++;
    }else if(p->texture&&p->framebuffer)glBindFramebuffer(GL_READ_FRAMEBUFFER,p->framebuffer);
    else goto restore;
    if(glCheckFramebufferStatus(GL_READ_FRAMEBUFFER)!=GL_FRAMEBUFFER_COMPLETE)goto restore;
    glBlitFramebuffer(0,0,p->width,p->height,0,h,w,0,GL_COLOR_BUFFER_BIT,GL_LINEAR);
    ok=glGetError()==GL_NO_ERROR;
restore:
    glBindFramebuffer(GL_READ_FRAMEBUFFER,(GLuint)lastRead);glBindTexture(GL_TEXTURE_2D,(GLuint)lastTexture);
    if(scissor)glEnable(GL_SCISSOR_TEST);
    return ok;
}

