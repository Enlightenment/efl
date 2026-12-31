#ifndef EVAS_ENGINE_H
# define EVAS_ENGINE_H

# include "evas_common_private.h"
# include "evas_macros.h"
# include "evas_private.h"
# include "Evas.h"
# include "Evas_Engine_GL_Drm.h"

# include <Ecore.h>
# include <drm_fourcc.h>
# include <xf86drm.h>
# include <xf86drmMode.h>

# define EGL_EGLEXT_PROTOTYPES
# define GL_GLEXT_PROTOTYPES

# if !defined(HAVE_ECORE_X_XLIB) && !defined(EGL_NO_X11)
#  define EGL_NO_X11
# endif

# include <EGL/egl.h>
# include <EGL/eglext.h>
# include <EGL/eglmesaext.h>
# include <GLES2/gl2.h>
# include <GLES2/gl2ext.h>
# include "../gl_generic/Evas_Engine_GL_Generic.h"

extern int _evas_engine_gl_drm_log_dom;
extern int gl_drm_extn_have_buffer_age;
extern int gl_drm_extn_have_context_priority;

# ifdef ERR
#  undef ERR
# endif
# define ERR(...) EINA_LOG_DOM_ERR(_evas_engine_gl_drm_log_dom, __VA_ARGS__)

# ifdef DBG
#  undef DBG
# endif
# define DBG(...) EINA_LOG_DOM_DBG(_evas_engine_gl_drm_log_dom, __VA_ARGS__)

# ifdef INF
#  undef INF
# endif
# define INF(...) EINA_LOG_DOM_INFO(_evas_engine_gl_drm_log_dom, __VA_ARGS__)

# ifdef WRN
#  undef WRN
# endif
# define WRN(...) EINA_LOG_DOM_WARN(_evas_engine_gl_drm_log_dom, __VA_ARGS__)

# ifdef CRI
#  undef CRI
# endif
# define CRI(...) EINA_LOG_DOM_CRIT(_evas_engine_gl_drm_log_dom, __VA_ARGS__)

extern Evas_GL_Common_Context_New gl_drm_glsym_evas_gl_common_context_new;
extern Evas_GL_Common_Context_Call gl_drm_glsym_evas_gl_common_context_flush;
extern Evas_GL_Common_Context_Call gl_drm_glsym_evas_gl_common_context_free;
extern Evas_GL_Common_Context_Call gl_drm_glsym_evas_gl_common_context_use;
extern Evas_GL_Common_Context_Call gl_drm_glsym_evas_gl_common_context_newframe;
extern Evas_GL_Common_Context_Call gl_drm_glsym_evas_gl_common_context_done;
extern Evas_GL_Common_Context_Resize_Call gl_drm_glsym_evas_gl_common_context_resize;
extern Evas_GL_Common_Buffer_Dump_Call gl_drm_glsym_evas_gl_common_buffer_dump;
extern Evas_GL_Preload_Render_Call gl_drm_glsym_evas_gl_preload_render_lock;
extern Evas_GL_Preload_Render_Call gl_drm_glsym_evas_gl_preload_render_unlock;
extern Evas_Gl_Symbols gl_drm_glsym_evas_gl_symbols;
extern void * (*gl_drm_glsym_eglGetProcAddress) (const char *a);
extern Evas_Gl_Extension_String_Check gl_drm_ckext;
extern EGLImageKHR (*gl_drm_glsym_evas_gl_common_eglCreateImage)(EGLDisplay a, EGLContext b, EGLenum c, EGLClientBuffer d, const EGLAttrib *e);
extern int (*gl_drm_glsym_evas_gl_common_eglDestroyImage)(EGLDisplay a, void *b);
extern Evas_GL_Common_Image_Call gl_drm_glsym_evas_gl_common_image_free;
extern Evas_GL_Image *(*gl_drm_glsym_evas_gl_common_image_surface_egl_image_new)(Evas_Engine_GL_Context *gc, unsigned int w, unsigned int h, void *image);
extern void (*gl_drm_glsym_evas_gl_common_context_target_surface_set)(Evas_Engine_GL_Context *gc, Evas_GL_Image *surface);

typedef struct _Outbuf_Target Outbuf_Target;
typedef struct _Render_Engine Render_Engine;
struct _Render_Engine
{
   Render_Output_GL_Generic generic;

   Ecore_Drm2_Device *dev;
};

struct _Context_3D
{
   EGLDisplay display;
   EGLContext context;
   EGLSurface surface;
};

struct _Outbuf
{
   Evas_Engine_Info_GL_Drm *info;
   Evas_Engine_GL_Context *gl_context;

   Ecore_Drm2_Device *dev;

   int w, h, bpp;
   unsigned int rotation, depth, format, modifier_count;
   int prev_age;
   Render_Output_Swap_Mode swap_mode;

   struct gbm_surface *surface;
   /* The state of the render engine of the canvas, which a render into a
    * target takes care of */
   Render_Output_Software_Generic *software;
   /* The targets that the canvas made, as Outbuf_Target */
   Eina_List *targets;
   /* The target that the render under way draws into, or NULL */
   Outbuf_Target *target;
   /* What of software the render into a target put aside: the areas
    * of the last renders and whether the next one is whole */
   struct
     {
        Tilebuf_Rect *rects_prev[4];
        Render_Output_Swap_Mode swap_mode;
        Eina_Bool lost_back : 1;
        Eina_Bool put_aside : 1;
     } aside;
   /* The frames of the surface that the consumer holds */
   unsigned int frames_held;
   /* The frames that have the objects which read them with the GPU,
    * freed before their buffers are */
   Eina_List *readback_frames;
   /* What the surface is made with when the consumer chose modifiers, and
    * NULL when the buffers are made linear with a flag, or in the layout of
    * the driver */
   uint64_t *modifiers;

   struct
     {
        EGLContext context;
        EGLSurface surface;
        EGLConfig config;
        EGLDisplay disp;
     } egl;

   struct
     {
        Ecore_Drm2_Output *output;
        Ecore_Drm2_Plane *plane;
     } priv;

   Eina_Bool destination_alpha : 1;
   Eina_Bool vsync : 1;
   Eina_Bool lost_back : 1;
   Eina_Bool surf : 1;
   Eina_Bool drew : 1;
   /* Linear was among the modifiers wanted, and is what is left to make the
    * buffers with if the driver cannot allocate the others at a new size */
   Eina_Bool linear_wanted : 1;
   /* A canvas without a device whose consumer left the layout to the driver */
   Eina_Bool driver_layout : 1;
   /* The surface made with modifiers gave no buffer, and it was said */
   Eina_Bool lock_failed : 1;
   /* The render under way, or the last one, produced no frame for the
    * consumer: the next one has to redraw everything */
   Eina_Bool frame_lost : 1;
   /* The last frame of a canvas with a device was not given to a consumer,
    * or there was none: what changed since the one it has is not known, and
    * the next frame it is given has the whole canvas as its damage */
   Eina_Bool frame_gap : 1;
};

Eina_Bool eng_gl_drm_gbm_init(Evas_Engine_Info_GL_Drm *info);
Eina_Bool eng_gl_drm_gbm_shutdown(Evas_Engine_Info_GL_Drm *info);

Outbuf *eng_gl_drm_outbuf_new(Evas_Engine_Info_GL_Drm *info, int w, int h, Render_Output_Swap_Mode swap_mode);
void eng_gl_drm_outbuf_free(Outbuf *ob);
void eng_gl_drm_outbuf_use(Outbuf *ob);
void eng_gl_drm_outbuf_resurf(Outbuf *ob);
void eng_gl_drm_outbuf_unsurf(Outbuf *ob);
void eng_gl_drm_outbuf_reconfigure(Outbuf *ob, int w, int h, int rot, Outbuf_Depth depth);
Render_Output_Swap_Mode eng_gl_drm_outbuf_buffer_state_get(Outbuf *ob);
int eng_gl_drm_outbuf_rot_get(Outbuf *ob);
Eina_Bool eng_gl_drm_outbuf_update_region_first_rect(Outbuf *ob);
void *eng_gl_drm_outbuf_update_region_new(Outbuf *ob, int x, int y, int w, int h, int *cx, int *cy, int *cw, int *ch);
void eng_gl_drm_outbuf_update_region_push(Outbuf *ob, RGBA_Image *update, int x, int y, int w, int h);
void eng_gl_drm_outbuf_flush(Outbuf *ob, Tilebuf_Rect *surface_damage, Tilebuf_Rect *buffer_damage, Evas_Render_Mode render_mode);
void eng_gl_drm_outbuf_frame_release(Evas_Engine_GL_Drm_Frame *frame);
Eina_Bool eng_gl_drm_outbuf_frame_buffer_available(const Evas_Engine_Info_GL_Drm *info);
Eina_Bool eng_gl_drm_outbuf_frame_dmabuf_get(const Evas_Engine_GL_Drm_Frame *frame,
                                             Evas_Engine_GL_Drm_Dmabuf *dmabuf);
Eina_Bool eng_gl_drm_outbuf_frame_pixels_read(const Evas_Engine_GL_Drm_Frame *frame,
                                              int x, int y, int w, int h,
                                              void *pixels, int stride);
Evas_Engine_GL_Drm_Target *eng_gl_drm_outbuf_target_new(Evas_Engine_Info_GL_Drm *info,
                                                        const Evas_Engine_GL_Drm_Dmabuf *dmabuf);
void eng_gl_drm_outbuf_target_free(Evas_Engine_GL_Drm_Target *target);
Eina_Bool eng_gl_drm_outbuf_target_render_begin(Evas_Engine_Info_GL_Drm *info,
                                                Evas_Engine_GL_Drm_Target *target);
Eina_Bool eng_gl_drm_outbuf_target_render_end(Evas_Engine_Info_GL_Drm *info);
Eina_Bool eng_gl_drm_outbuf_target_modifiers_get(Evas_Engine_Info_GL_Drm *info, unsigned int format,
                                                 uint64_t **modifiers, unsigned int *count);
void eng_gl_drm_outbuf_damage_region_set(Outbuf *ob, Tilebuf_Rect *damage);

Evas_Engine_GL_Context* eng_gl_drm_outbuf_gl_context_get(Outbuf *ob);
void *eng_gl_drm_outbuf_egl_display_get(Outbuf *ob);
Context_3D *eng_gl_drm_outbuf_gl_context_new(Outbuf *ob);
void eng_gl_drm_outbuf_gl_context_use(Context_3D *ctx);

void eng_gl_drm_egl_symbols(EGLDisplay edsp);

static inline Eina_Bool
_re_wincheck(Outbuf *ob)
{
   if (ob->surf) return EINA_TRUE;
   eng_gl_drm_outbuf_resurf(ob);
   ob->lost_back = 1;
   if (!ob->surf) ERR("GL engine can't re-create window surface!");
   return EINA_FALSE;
}

static inline Outbuf *
eng_get_ob(Render_Engine *re)
{
   return re->generic.software.ob;
}

extern unsigned int (*gl_drm_glsym_eglSwapBuffersWithDamage)(EGLDisplay a, void *b, const EGLint *d, EGLint c);
extern unsigned int (*gl_drm_glsym_eglSetDamageRegionKHR)(EGLDisplay a, EGLSurface b, EGLint *c, EGLint d);

#endif
