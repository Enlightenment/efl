#include "evas_engine.h"

#include <dlfcn.h>

/* Not in the drm_fourcc.h that the EFL carries */
#ifndef DRM_FORMAT_MOD_LINEAR
# define DRM_FORMAT_MOD_LINEAR 0ULL
#endif
#ifndef DRM_FORMAT_MOD_INVALID
# define DRM_FORMAT_MOD_INVALID ((1ULL << 56) - 1)
#endif

/* local variables */
static Outbuf *_evas_gl_drm_window = NULL;
static EGLContext context = EGL_NO_CONTEXT;
static int win_count = 0;
/* Every output made and not freed, which the functions that only get the
 * info of a canvas look the output up in */
static Eina_List *_evas_outbufs = NULL;

#ifdef EGL_MESA_platform_gbm
static PFNEGLGETPLATFORMDISPLAYEXTPROC dlsym_eglGetPlatformDisplayEXT = NULL;
static PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC dlsym_eglCreatePlatformWindowSurfaceEXT = NULL;
#endif

typedef struct _Outbuf_Frame Outbuf_Frame;

/* Only in recent gbm, see _evas_outbuf_gbm_layout_symbols_resolve() */
static uint64_t (*sym_gbm_bo_get_modifier)(struct gbm_bo *bo) = NULL;
static int (*sym_gbm_bo_get_plane_count)(struct gbm_bo *bo) = NULL;
static int (*sym_gbm_bo_get_fd_for_plane)(struct gbm_bo *bo, int plane) = NULL;
static uint32_t (*sym_gbm_bo_get_stride_for_plane)(struct gbm_bo *bo, int plane) = NULL;
static uint32_t (*sym_gbm_bo_get_offset)(struct gbm_bo *bo, int plane) = NULL;
static struct gbm_surface *(*sym_gbm_surface_create_with_modifiers)
   (struct gbm_device *gbm, uint32_t w, uint32_t h, uint32_t format,
    const uint64_t *modifiers, const unsigned int count) = NULL;
static struct gbm_surface *(*sym_gbm_surface_create_with_modifiers2)
   (struct gbm_device *gbm, uint32_t w, uint32_t h, uint32_t format,
    const uint64_t *modifiers, const unsigned int count, uint32_t flags) = NULL;
static struct gbm_bo *(*sym_gbm_bo_create_with_modifiers)
   (struct gbm_device *gbm, uint32_t w, uint32_t h, uint32_t format,
    const uint64_t *modifiers, const unsigned int count) = NULL;
static struct gbm_bo *(*sym_gbm_bo_create_with_modifiers2)
   (struct gbm_device *gbm, uint32_t w, uint32_t h, uint32_t format,
    const uint64_t *modifiers, const unsigned int count, uint32_t flags) = NULL;

static void _evas_outbuf_gbm_layout_symbols_resolve(void);

/* What an Evas_Engine_GL_Drm_Frame really is: one per gbm_bo, kept as the
 * user data of the buffer, whether the canvas has a device or not. It is
 * freed once the buffer is gone and the consumer gave it back, in whichever
 * order those happen.
 *
 * A buffer goes back to its surface with gbm_surface_release_buffer() when
 * every owner it was locked for let go of it: the consumer that holds the
 * frame (held) and, for a canvas with a device, KMS (kms_busy), whichever
 * comes last. */
struct _Outbuf_Frame
{
   Evas_Engine_GL_Drm_Frame frame;
   /* Made the first time the buffer is flipped, and discarded with it */
   Ecore_Drm2_Fb *fb;
   struct gbm_surface *surface;
   Evas_Engine_Info_GL_Drm *info;
   /* Valid while frame.bo is, as the surface goes with the buffers */
   Outbuf *ob;
   /* What reads the buffer with the GPU, made by the first read: the
    * buffer as an image, a renderbuffer on it and the framebuffer that has
    * the renderbuffer.  They belong to the context of ob. */
   EGLImageKHR readback_image;
   GLuint readback_renderbuffer;
   GLuint readback_framebuffer;
   Eina_Bool readback_failed : 1;
   /* The consumer holds the frame: it was given and not released */
   Eina_Bool held : 1;
   /* KMS holds the framebuffer of the buffer: it was flipped and the
    * status handler was not told that it is released */
   Eina_Bool kms_busy : 1;
   /* Made with no modifier asked for: its layout is the driver's */
   Eina_Bool driver_layout : 1;
   /* Given to Evas_Engine_Info_GL_Drm.frame.func at least once */
   Eina_Bool delivered : 1;
   /* Made with GBM_BO_USE_LINEAR and no modifiers, for which gbm has no
    * modifier to tell */
   Eina_Bool made_linear : 1;
};

/* What a canvas with no device renders into instead of its own buffers.  It
 * is the caller's, and outlives the output that made it. */
struct _Outbuf_Target
{
   Evas_Engine_GL_Drm_Target target;
   /* NULL once the output is gone, and with it image */
   Outbuf *ob;
   /* A surface of the context of ob that draws into the buffer */
   Evas_GL_Image *image;
};

static void
_evas_outbuf_gbm_surface_destroy(Outbuf *ob)
{
   if (!ob) return;
   if (ob->surface)
     {
        gbm_surface_destroy(ob->surface);
        ob->surface = NULL;
        ob->info->info.surface = NULL;
     }
}

static struct gbm_surface *
_evas_outbuf_gbm_surface_modifiers_create(Outbuf *ob, int w, int h)
{
   if (sym_gbm_surface_create_with_modifiers2)
     return sym_gbm_surface_create_with_modifiers2(ob->info->info.gbm, w, h,
                                                   GBM_FORMAT_XRGB8888,
                                                   ob->modifiers,
                                                   ob->modifier_count,
                                                   GBM_BO_USE_RENDERING);

   return sym_gbm_surface_create_with_modifiers(ob->info->info.gbm, w, h,
                                                GBM_FORMAT_XRGB8888,
                                                ob->modifiers,
                                                ob->modifier_count);
}

static void
_evas_outbuf_gbm_surface_create(Outbuf *ob, int w, int h)
{
   unsigned int format = GBM_FORMAT_XRGB8888;
   unsigned int flags = GBM_BO_USE_RENDERING;

   if (!ob) return;

   if (ob->modifiers)
     {
        ob->lock_failed = EINA_FALSE;
        ob->surface = _evas_outbuf_gbm_surface_modifiers_create(ob, w, h);
        ob->info->info.surface = ob->surface;
        if (!ob->surface) ERR("Failed to create gbm surface with modifiers");
        return;
     }

   if (ob->dev) flags |= GBM_BO_USE_SCANOUT;
   else if (!ob->driver_layout) flags |= GBM_BO_USE_LINEAR;

   ob->surface =
     gbm_surface_create(ob->info->info.gbm, w, h, format, flags);

   ob->info->info.surface = ob->surface;

   if (!ob->surface) ERR("Failed to create gbm surface");
}

/* Gives the buffer back to the surface, if nobody holds it any more */
static void
_evas_outbuf_frame_buffer_return(Outbuf_Frame *frame)
{
   if ((frame->held) || (frame->kms_busy)) return;

   gbm_surface_release_buffer(frame->surface, frame->frame.bo);
}

static void
_evas_outbuf_release_fb(Ecore_Drm2_Fb *fb, Ecore_Drm2_Fb_Status status, void *data)
{
   struct gbm_bo *bo;
   Outbuf_Frame *frame;
   Outbuf *ob;

   if (status != ECORE_DRM2_FB_STATUS_RELEASE) return;

   ob = data;
   bo = ecore_drm2_fb_bo_get(fb);
   if ((!ob->surface) || (!bo)) return;

   frame = gbm_bo_get_user_data(bo);
   if (!frame) return;

   frame->kms_busy = EINA_FALSE;
   _evas_outbuf_frame_buffer_return(frame);
}

static Ecore_Drm2_Fb *
_evas_outbuf_frame_fb_get(Outbuf *ob, Outbuf_Frame *frame)
{
   struct gbm_bo *bo = frame->frame.bo;
   Ecore_Drm2_Fb *fb;
   uint32_t format, hdl, stride;
   int w, h;

   if (frame->fb) return frame->fb;

   format = gbm_bo_get_format(bo);
   w = gbm_bo_get_width(bo);
   h = gbm_bo_get_height(bo);
   hdl = gbm_bo_get_handle(bo).u32;
   stride = gbm_bo_get_stride(bo);
   /* fb->size = fb->stride * fb->h; */

   fb =
     ecore_drm2_fb_gbm_create(ob->dev, w, h, ob->depth, ob->bpp,
                              format, hdl, stride, bo);
   if (!fb)
     {
        ERR("Failed to create FBO");
        return NULL;
     }

   ecore_drm2_fb_status_handler_set(fb, _evas_outbuf_release_fb, ob);
   frame->fb = fb;

   return fb;
}

static void
_evas_outbuf_frame_bo_destroy(struct gbm_bo *bo EINA_UNUSED, void *data)
{
   Outbuf_Frame *frame = data;
   Evas_Engine_Info_GL_Drm *info = frame->info;
   uint64_t id = frame->frame.id;
   Eina_Bool held = frame->held;
   Eina_Bool delivered = frame->delivered;

   if (frame->fb) ecore_drm2_fb_discard(frame->fb);
   if (held) frame->ob->frames_held--;
   frame->frame.bo = NULL;
   if (!held) free(frame);
   /* The consumer may release a frame it holds from here: it is not ours
    * any more */
   if ((delivered) && (info->frame.buffer_free))
     info->frame.buffer_free(info->frame.data, id);
}

static Outbuf_Frame *
_evas_outbuf_frame_get(Outbuf *ob, struct gbm_bo *bo)
{
   static uint64_t frame_count = 0;
   Outbuf_Frame *frame;

   frame = gbm_bo_get_user_data(bo);
   if (frame) return frame;

   frame = calloc(1, sizeof(Outbuf_Frame));
   if (!frame) return NULL;

   frame->frame.bo = bo;
   frame->frame.id = ++frame_count;
   frame->frame.w = ob->w;
   frame->frame.h = ob->h;
   frame->surface = ob->surface;
   frame->info = ob->info;
   frame->ob = ob;
   frame->driver_layout = (ob->dev) || (ob->driver_layout);
   frame->made_linear = (!frame->driver_layout) && (!ob->modifiers);
   gbm_bo_set_user_data(bo, frame, _evas_outbuf_frame_bo_destroy);

   return frame;
}

void
eng_gl_drm_outbuf_frame_release(Evas_Engine_GL_Drm_Frame *released)
{
   Outbuf_Frame *frame = (Outbuf_Frame *)released;

   EINA_SAFETY_ON_NULL_RETURN(released);

   frame->held = EINA_FALSE;
   if (!frame->frame.bo)
     {
        free(frame);
        return;
     }
   frame->ob->frames_held--;
   _evas_outbuf_frame_buffer_return(frame);
}

static Outbuf *
_evas_outbuf_of_info(const Evas_Engine_Info_GL_Drm *info)
{
   Outbuf *ob;
   Eina_List *l;

   EINA_LIST_FOREACH(_evas_outbufs, l, ob)
     {
        if (ob->info == info) return ob;
     }
   return NULL;
}

/* Whether a render started now has a buffer of the surface to draw in.  A
 * canvas with a device that no consumer holds a frame of is not asked: the
 * surface has as many as KMS needs, and when it does run out the buffer on
 * screen is taken back, which is what the canvas has always done.  With a
 * frame held the buffers KMS may hold are not all there are, and taking one
 * back would show the consumer's. */
static Eina_Bool
_evas_outbuf_buffer_available(const Outbuf *ob)
{
   if (!ob->surface) return EINA_FALSE;
   if ((ob->dev) && (!ob->frames_held)) return EINA_TRUE;

   return !!gbm_surface_has_free_buffers(ob->surface);
}

Eina_Bool
eng_gl_drm_outbuf_frame_buffer_available(const Evas_Engine_Info_GL_Drm *info)
{
   Outbuf *ob = _evas_outbuf_of_info(info);

   if (!ob) return EINA_FALSE;

   return _evas_outbuf_buffer_available(ob);
}

/* Recent gbm answers more than a linear buffer needs, and is needed for
 * the others: resolved at run time so that an older one is no reason to
 * refuse to draw. */
static void
_evas_outbuf_gbm_layout_symbols_resolve(void)
{
   static Eina_Bool resolved = EINA_FALSE;

   if (resolved) return;
   resolved = EINA_TRUE;

   sym_gbm_bo_get_modifier = dlsym(RTLD_DEFAULT, "gbm_bo_get_modifier");
   sym_gbm_bo_get_plane_count = dlsym(RTLD_DEFAULT, "gbm_bo_get_plane_count");
   sym_gbm_bo_get_fd_for_plane = dlsym(RTLD_DEFAULT, "gbm_bo_get_fd_for_plane");
   sym_gbm_bo_get_stride_for_plane = dlsym(RTLD_DEFAULT, "gbm_bo_get_stride_for_plane");
   sym_gbm_bo_get_offset = dlsym(RTLD_DEFAULT, "gbm_bo_get_offset");
   sym_gbm_surface_create_with_modifiers =
     dlsym(RTLD_DEFAULT, "gbm_surface_create_with_modifiers");
   sym_gbm_surface_create_with_modifiers2 =
     dlsym(RTLD_DEFAULT, "gbm_surface_create_with_modifiers2");
   sym_gbm_bo_create_with_modifiers =
     dlsym(RTLD_DEFAULT, "gbm_bo_create_with_modifiers");
   sym_gbm_bo_create_with_modifiers2 =
     dlsym(RTLD_DEFAULT, "gbm_bo_create_with_modifiers2");
}

/* What the buffer of a frame is: its modifier and its number of planes, or
 * a refusal for a layout this export would describe wrongly. */
static Eina_Bool
_evas_outbuf_frame_layout_get(const Outbuf_Frame *frame, uint64_t *modifier,
                              int *planes)
{
   struct gbm_bo *bo = frame->frame.bo;

   _evas_outbuf_gbm_layout_symbols_resolve();

   if (frame->made_linear)
     {
        /* One plane, which gbm says when it can, and the modifier the
         * engine asked for, which is not what gbm answers for a surface
         * made without any. */
        if (sym_gbm_bo_get_plane_count)
          {
             *planes = sym_gbm_bo_get_plane_count(bo);
             if (*planes != 1)
               {
                  ERR("A frame has %d planes, one is expected", *planes);
                  return EINA_FALSE;
               }
          }

        if (sym_gbm_bo_get_modifier)
          {
             *modifier = sym_gbm_bo_get_modifier(bo);
             if ((*modifier != DRM_FORMAT_MOD_INVALID) &&
                 (*modifier != DRM_FORMAT_MOD_LINEAR))
               {
                  ERR("A frame has the modifier %#llx, linear is expected",
                      (unsigned long long)*modifier);
                  return EINA_FALSE;
               }
          }

        *modifier = DRM_FORMAT_MOD_LINEAR;
        *planes = 1;
        return EINA_TRUE;
     }

   if (frame->driver_layout)
     {
        /* No modifiers were asked for: the driver's own, which it may have
         * none of */
        *modifier = sym_gbm_bo_get_modifier ? sym_gbm_bo_get_modifier(bo) :
          DRM_FORMAT_MOD_INVALID;
        *planes = sym_gbm_bo_get_plane_count ? sym_gbm_bo_get_plane_count(bo) : 1;
     }
   else
     {
        /* The surface could not have been made without these two */
        *modifier = sym_gbm_bo_get_modifier(bo);
        if (*modifier == DRM_FORMAT_MOD_INVALID)
          {
             ERR("The driver gave a frame no modifier");
             return EINA_FALSE;
          }

        *planes = sym_gbm_bo_get_plane_count(bo);
     }
   if ((*planes < 1) || (*planes > 4))
     {
        ERR("A frame has %d planes, one to four are expected", *planes);
        return EINA_FALSE;
     }

   if ((*planes > 1) &&
       ((!sym_gbm_bo_get_fd_for_plane) || (!sym_gbm_bo_get_stride_for_plane) ||
        (!sym_gbm_bo_get_offset)))
     {
        ERR("This gbm cannot tell the planes of a frame that has %d", *planes);
        return EINA_FALSE;
     }

   return EINA_TRUE;
}

Eina_Bool
eng_gl_drm_outbuf_frame_dmabuf_get(const Evas_Engine_GL_Drm_Frame *frame,
                                   Evas_Engine_GL_Drm_Dmabuf *dmabuf)
{
   const Outbuf_Frame *outbuf_frame = (const Outbuf_Frame *)frame;
   Evas_Engine_GL_Drm_Dmabuf layout;
   uint64_t modifier;
   int i, planes;

   EINA_SAFETY_ON_NULL_RETURN_VAL(frame, EINA_FALSE);
   EINA_SAFETY_ON_NULL_RETURN_VAL(dmabuf, EINA_FALSE);

   if (!frame->bo) return EINA_FALSE;

   if (!_evas_outbuf_frame_layout_get(outbuf_frame, &modifier, &planes))
     return EINA_FALSE;

   memset(&layout, 0, sizeof(Evas_Engine_GL_Drm_Dmabuf));
   for (i = 0; i < 4; i++)
     {
        layout.fd[i] = -1;
     }
   for (i = 0; i < planes; i++)
     {
        if (planes == 1) layout.fd[i] = gbm_bo_get_fd(frame->bo);
        else layout.fd[i] = sym_gbm_bo_get_fd_for_plane(frame->bo, i);
        if (layout.fd[i] < 0)
          {
             ERR("Could not export plane %d of the buffer of a frame as a dmabuf", i);
             goto fail;
          }

        if (planes == 1)
          {
             layout.stride[i] = gbm_bo_get_stride(frame->bo);
             if (sym_gbm_bo_get_offset)
               layout.offset[i] = sym_gbm_bo_get_offset(frame->bo, i);
          }
        else
          {
             layout.stride[i] = sym_gbm_bo_get_stride_for_plane(frame->bo, i);
             layout.offset[i] = sym_gbm_bo_get_offset(frame->bo, i);
          }
     }
   layout.modifier = modifier;
   layout.format = gbm_bo_get_format(frame->bo);
   layout.w = frame->w;
   layout.h = frame->h;
   layout.plane_count = planes;
   *dmabuf = layout;

   return EINA_TRUE;

fail:
   for (i = 0; i < 4; i++)
     {
        if (layout.fd[i] >= 0) close(layout.fd[i]);
     }
   return EINA_FALSE;
}

#ifndef GL_PACK_ROW_LENGTH
# define GL_PACK_ROW_LENGTH 0x0D02
#endif

/* The planes of Evas_Engine_GL_Drm_Dmabuf */
#define DMABUF_PLANES_MAX 4

static const EGLAttrib _evas_outbuf_dmabuf_plane_attribs[DMABUF_PLANES_MAX][5] =
{
   { EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE0_OFFSET_EXT,
     EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT,
     EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT },
   { EGL_DMA_BUF_PLANE1_FD_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT,
     EGL_DMA_BUF_PLANE1_PITCH_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT,
     EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT },
   { EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE2_OFFSET_EXT,
     EGL_DMA_BUF_PLANE2_PITCH_EXT, EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT,
     EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT },
   { EGL_DMA_BUF_PLANE3_FD_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT,
     EGL_DMA_BUF_PLANE3_PITCH_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT,
     EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT },
};

/* The context that makes the objects of the readback of a frame is the one
 * of the canvas, which is current when this is called. */
static void
_evas_outbuf_frame_readback_free(Outbuf *ob, Outbuf_Frame *frame)
{
   if (frame->readback_framebuffer)
     glDeleteFramebuffers(1, &frame->readback_framebuffer);
   if (frame->readback_renderbuffer)
     glDeleteRenderbuffers(1, &frame->readback_renderbuffer);
   if ((frame->readback_image != EGL_NO_IMAGE_KHR) &&
       (gl_drm_glsym_evas_gl_common_eglDestroyImage))
     gl_drm_glsym_evas_gl_common_eglDestroyImage(ob->egl.disp, frame->readback_image);
   frame->readback_framebuffer = 0;
   frame->readback_renderbuffer = 0;
   frame->readback_image = EGL_NO_IMAGE_KHR;
}

/* Frees what reads the frames of the surface, which has to be done before
 * the surface goes with their buffers. */
static void
_evas_outbuf_readback_free(Outbuf *ob)
{
   Outbuf_Frame *frame;

   if (!ob->readback_frames) return;

   eng_gl_drm_outbuf_use(ob);
   EINA_LIST_FREE(ob->readback_frames, frame)
     _evas_outbuf_frame_readback_free(ob, frame);
}

/* An EGL image of dmabuf, which does not take its descriptors. */
static EGLImageKHR
_evas_outbuf_dmabuf_image_new(Outbuf *ob, const Evas_Engine_GL_Drm_Dmabuf *dmabuf)
{
   /* Size, format, then at most 10 entries of each plane, then EGL_NONE */
   EGLAttrib attribs[6 + (DMABUF_PLANES_MAX * 10) + 1];
   EGLImageKHR image;
   Eina_Bool modifiers;
   unsigned int i;
   int n = 0;

   if ((!gl_drm_glsym_evas_gl_common_eglCreateImage) ||
       (!gl_drm_ckext(eglQueryString(ob->egl.disp, EGL_EXTENSIONS), "EGL_EXT_image_dma_buf_import")))
     {
        ERR("This EGL cannot import a dmabuf as an image");
        return EGL_NO_IMAGE_KHR;
     }

   modifiers = !!gl_drm_ckext(eglQueryString(ob->egl.disp, EGL_EXTENSIONS),
                              "EGL_EXT_image_dma_buf_import_modifiers");
   /* Without the extension the layout of the buffer cannot be told, and the
    * driver would read it as linear */
   if ((!modifiers) && (dmabuf->modifier != DRM_FORMAT_MOD_LINEAR) &&
       (dmabuf->modifier != DRM_FORMAT_MOD_INVALID))
     {
        ERR("This EGL cannot import a dmabuf of modifier %#llx",
            (unsigned long long)dmabuf->modifier);
        return EGL_NO_IMAGE_KHR;
     }
   attribs[n++] = EGL_WIDTH;
   attribs[n++] = dmabuf->w;
   attribs[n++] = EGL_HEIGHT;
   attribs[n++] = dmabuf->h;
   attribs[n++] = EGL_LINUX_DRM_FOURCC_EXT;
   attribs[n++] = dmabuf->format;
   for (i = 0; i < dmabuf->plane_count; i++)
     {
        attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][0];
        attribs[n++] = dmabuf->fd[i];
        attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][1];
        attribs[n++] = dmabuf->offset[i];
        attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][2];
        attribs[n++] = dmabuf->stride[i];
        if ((modifiers) && (dmabuf->modifier != DRM_FORMAT_MOD_INVALID))
          {
             attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][3];
             attribs[n++] = dmabuf->modifier & 0xffffffff;
             attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][4];
             attribs[n++] = dmabuf->modifier >> 32;
          }
     }
   attribs[n++] = EGL_NONE;

   image = gl_drm_glsym_evas_gl_common_eglCreateImage(ob->egl.disp, EGL_NO_CONTEXT,
                                                      EGL_LINUX_DMA_BUF_EXT, NULL, attribs);
   if (image == EGL_NO_IMAGE_KHR)
     ERR("Could not import a dmabuf as an image. code=%#x", eglGetError());

   return image;
}

static EGLImageKHR
_evas_outbuf_frame_image_new(Outbuf *ob, const Outbuf_Frame *frame)
{
   Evas_Engine_GL_Drm_Dmabuf dmabuf;
   EGLImageKHR image;
   unsigned int i;

   if (!eng_gl_drm_outbuf_frame_dmabuf_get(&frame->frame, &dmabuf)) return EGL_NO_IMAGE_KHR;

   image = _evas_outbuf_dmabuf_image_new(ob, &dmabuf);
   /* The image keeps its own references to the buffer */
   for (i = 0; i < dmabuf.plane_count; i++) close(dmabuf.fd[i]);

   return image;
}

/* The framebuffer that reads the buffer of a frame, made the first time and
 * kept with the buffer.  The context of the canvas is current, and the
 * bindings it leaves are those it found. */
static Eina_Bool
_evas_outbuf_frame_readback_make(Outbuf *ob, Outbuf_Frame *frame)
{
   static void (*image_target_renderbuffer)(GLenum target, void *image) = NULL;
   GLint framebuffer, renderbuffer;
   GLenum status;

   if (frame->readback_framebuffer) return EINA_TRUE;
   if (frame->readback_failed) return EINA_FALSE;

   if (!image_target_renderbuffer)
     {
        if (!gl_drm_ckext((const char *)glGetString(GL_EXTENSIONS), "GL_OES_EGL_image"))
          goto fail;
        image_target_renderbuffer =
          gl_drm_glsym_eglGetProcAddress("glEGLImageTargetRenderbufferStorageOES");
        if (!image_target_renderbuffer) goto fail;
     }

   frame->readback_image = _evas_outbuf_frame_image_new(ob, frame);
   if (frame->readback_image == EGL_NO_IMAGE_KHR) goto fail;

   glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
   glGetIntegerv(GL_RENDERBUFFER_BINDING, &renderbuffer);
   glGenRenderbuffers(1, &frame->readback_renderbuffer);
   glBindRenderbuffer(GL_RENDERBUFFER, frame->readback_renderbuffer);
   image_target_renderbuffer(GL_RENDERBUFFER, frame->readback_image);
   glGenFramebuffers(1, &frame->readback_framebuffer);
   glBindFramebuffer(GL_FRAMEBUFFER, frame->readback_framebuffer);
   glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                             GL_RENDERBUFFER, frame->readback_renderbuffer);
   status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
   glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
   glBindRenderbuffer(GL_RENDERBUFFER, renderbuffer);
   if (status != GL_FRAMEBUFFER_COMPLETE)
     {
        ERR("The buffer of a frame cannot be read with the GPU: framebuffer status %#x", status);
        goto fail;
     }

   ob->readback_frames = eina_list_append(ob->readback_frames, frame);
   if (eina_list_data_get(eina_list_last(ob->readback_frames)) != frame) goto fail;

   return EINA_TRUE;

fail:
   _evas_outbuf_frame_readback_free(ob, frame);
   frame->readback_failed = EINA_TRUE;
   return EINA_FALSE;
}

/* A pixel of the rectangle as RGBA, which a context with no
 * EXT_read_format_bgra gives, to ARGB8888 as a word. */
static void
_evas_outbuf_rgba_to_argb(void *pixels, int w, int h, int stride)
{
   unsigned char *row = pixels;
   int x, y;

   for (y = 0; y < h; y++, row += stride)
     {
        unsigned char *p = row;

        for (x = 0; x < w; x++, p += 4)
          {
             unsigned char red = p[0];

             p[0] = p[2];
             p[2] = red;
          }
     }
}

Eina_Bool
eng_gl_drm_outbuf_frame_pixels_read(const Evas_Engine_GL_Drm_Frame *frame_in,
                                    int x, int y, int w, int h, void *pixels, int stride)
{
   Outbuf_Frame *frame = (Outbuf_Frame *)frame_in;
   const char *extensions;
   GLenum format;
   GLint framebuffer;
   Eina_Bool bgra, row_length, ok = EINA_TRUE;
   Outbuf *ob;

   EINA_SAFETY_ON_NULL_RETURN_VAL(frame, EINA_FALSE);
   EINA_SAFETY_ON_NULL_RETURN_VAL(pixels, EINA_FALSE);

   if (!frame->frame.bo) return EINA_FALSE;
   if ((x < 0) || (y < 0) || (w < 1) || (h < 1) ||
       (w > (frame->frame.w - x)) || (h > (frame->frame.h - y)))
     return EINA_FALSE;
   if (stride < (w * 4)) return EINA_FALSE;

   ob = frame->ob;
   if (ob->egl.surface == EGL_NO_SURFACE) return EINA_FALSE;

   eng_gl_drm_outbuf_use(ob);
   if (eglGetCurrentContext() != ob->egl.context) return EINA_FALSE;

   /* What it takes to read, and nothing of the state of Evas is changed
    * but the framebuffer, which is put back */
   glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
   if (!_evas_outbuf_frame_readback_make(ob, frame)) return EINA_FALSE;

   extensions = (const char *)glGetString(GL_EXTENSIONS);
   bgra = !!gl_drm_ckext(extensions, "GL_EXT_read_format_bgra");
   format = bgra ? GL_BGRA_EXT : GL_RGBA;
   row_length = (((stride % 4) == 0) &&
                 ((ob->gl_context->gles_version >= 3) ||
                  (!!gl_drm_ckext(extensions, "GL_NV_pack_subimage"))));

   while (glGetError() != GL_NO_ERROR);
   glBindFramebuffer(GL_FRAMEBUFFER, frame->readback_framebuffer);
   if ((stride == (w * 4)) || (h == 1))
     {
        glReadPixels(x, y, w, h, format, GL_UNSIGNED_BYTE, pixels);
     }
   else if (row_length)
     {
        glPixelStorei(GL_PACK_ROW_LENGTH, stride / 4);
        glReadPixels(x, y, w, h, format, GL_UNSIGNED_BYTE, pixels);
        glPixelStorei(GL_PACK_ROW_LENGTH, 0);
     }
   else
     {
        int row;

        for (row = 0; row < h; row++)
          glReadPixels(x, y + row, w, 1, format, GL_UNSIGNED_BYTE,
                       (char *)pixels + ((size_t)row * stride));
     }
   glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
   if (glGetError() != GL_NO_ERROR) ok = EINA_FALSE;

   if ((ok) && (!bgra)) _evas_outbuf_rgba_to_argb(pixels, w, h, stride);

   return ok;
}

/* Calls the consumer with the frame, which it holds from then on.  The damage
 * is what changed since the frame the consumer was given before, or the whole
 * canvas when there is no such frame. */
static void
_evas_outbuf_frame_hand_out(Outbuf *ob, Outbuf_Frame *frame,
                            Tilebuf_Rect *surface_damage, Eina_Bool whole)
{
   Eina_Rectangle *damage;
   Tilebuf_Rect *r;
   unsigned int count, i = 0;

   frame->held = EINA_TRUE;
   ob->frames_held++;
   frame->delivered = EINA_TRUE;

   if (whole)
     {
        count = 1;
        damage = alloca(sizeof(Eina_Rectangle));
        EINA_RECTANGLE_SET(&damage[0], 0, 0, frame->frame.w, frame->frame.h);
     }
   else
     {
        count = eina_inlist_count(EINA_INLIST_GET(surface_damage));
        damage = alloca(sizeof(Eina_Rectangle) * count);
        EINA_INLIST_FOREACH(EINA_INLIST_GET(surface_damage), r)
          {
             EINA_RECTANGLE_SET(&damage[i], r->x, r->y, r->w, r->h);
             i++;
          }
     }

   ob->info->frame.func(ob->info->frame.data, &frame->frame, damage, count);
}

static void
_evas_outbuf_frame_deliver(Outbuf *ob, Tilebuf_Rect *surface_damage)
{
   struct gbm_bo *bo;
   Outbuf_Frame *frame;

   bo = gbm_surface_lock_front_buffer(ob->surface);
   if (!bo)
     {
        /* A surface made with modifiers is allocated when drawn in, and
         * one the driver cannot allocate gives no buffer, at each frame */
        if (!ob->modifiers) WRN("Could not lock the front buffer");
        else if (!ob->lock_failed)
          {
             ERR("The driver gave no buffer of %dx%d with the modifiers wanted: "
                 "no frame comes until the size changes", ob->w, ob->h);
             ob->lock_failed = EINA_TRUE;
          }
        ob->frame_lost = EINA_TRUE;
        return;
     }

   frame = _evas_outbuf_frame_get(ob, bo);
   if (!frame)
     {
        gbm_surface_release_buffer(ob->surface, bo);
        ob->frame_lost = EINA_TRUE;
        return;
     }

   if (!ob->info->frame.func)
     {
        _evas_outbuf_frame_buffer_return(frame);
        ob->frame_lost = EINA_TRUE;
        return;
     }

   _evas_outbuf_frame_hand_out(ob, frame, surface_damage, EINA_FALSE);
}

/* The consumer is given the frame before KMS is, so that what it does with
 * the buffer is not behind the flip.  The buffer is the consumer's as much as
 * KMS's: see Outbuf_Frame. */
static void
_evas_outbuf_buffer_swap(Outbuf *ob, Tilebuf_Rect *surface_damage)
{
   struct gbm_bo *bo;
   Outbuf_Frame *frame = NULL;
   Ecore_Drm2_Fb *fb = NULL;

   if (!ob->dev)
     {
        _evas_outbuf_frame_deliver(ob, surface_damage);
        return;
     }

   bo = gbm_surface_lock_front_buffer(ob->surface);
   if (!bo)
     {
        ecore_drm2_fb_release(ob->priv.output, EINA_TRUE);
        bo = gbm_surface_lock_front_buffer(ob->surface);
     }
   if (bo) frame = _evas_outbuf_frame_get(ob, bo);
   if (frame) fb = _evas_outbuf_frame_fb_get(ob, frame);

   if (!fb)
     {
        WRN("Could not get FBO from Bo");
        if (bo) gbm_surface_release_buffer(ob->surface, bo);
        ob->frame_gap = EINA_TRUE;
        return;
     }

   frame->kms_busy = EINA_TRUE;

   /* A rotated canvas has buffers that no consumer could use as they are */
   if ((ob->rotation == 0) && (ob->info->frame.func))
     {
        _evas_outbuf_frame_hand_out(ob, frame, surface_damage, ob->frame_gap);
        ob->frame_gap = EINA_FALSE;
     }
   else ob->frame_gap = EINA_TRUE;

   if (!ob->priv.plane)
     ob->priv.plane = ecore_drm2_plane_assign(ob->priv.output, fb, 0, 0);
   else ecore_drm2_plane_fb_set(ob->priv.plane, fb);

   ecore_drm2_fb_flip(fb, ob->priv.output);
}

static Eina_Bool
_evas_outbuf_make_current(void *data, void *doit)
{
   Outbuf *ob;

   if (!(ob = data)) return EINA_FALSE;

   if (doit)
     {
        if (!eglMakeCurrent(ob->egl.disp, ob->egl.surface,
                            ob->egl.surface, ob->egl.context))
          return EINA_FALSE;
     }
   else
     {
        if (!eglMakeCurrent(ob->egl.disp, EGL_NO_SURFACE,
                            EGL_NO_SURFACE, EGL_NO_CONTEXT))
          return EINA_FALSE;
     }

   return EINA_TRUE;
}

static Eina_Bool
_evas_outbuf_init(void)
{
   static int _init = 0;

   if (_init) return EINA_TRUE;
#ifdef EGL_MESA_platform_gbm
   {
     const char *exts;

     exts = eglQueryString(NULL, EGL_EXTENSIONS);
     if (gl_drm_ckext(exts, "EGL_EXT_platform_base"))
       {
          dlsym_eglGetPlatformDisplayEXT = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
                eglGetProcAddress("eglGetPlatformDisplayEXT");
          dlsym_eglCreatePlatformWindowSurfaceEXT = (PFNEGLCREATEPLATFORMWINDOWSURFACEEXTPROC)
                eglGetProcAddress("eglCreatePlatformWindowSurfaceEXT");
       }
   }
#endif
   _init = 1;
   return EINA_TRUE;
}

/* Legacy path for stacks predating the platform extensions:
 * eglGetDisplay() only knows its argument is a gbm_device from
 * EGL_PLATFORM. Mesa reads it once, there, and anything left set is
 * inherited by every process this one starts. */
static EGLDisplay
_evas_outbuf_legacy_egl_display_get(struct gbm_device *gbm)
{
   char *platform_env = eina_strdup(getenv("EGL_PLATFORM"));
   EGLDisplay disp;

   setenv("EGL_PLATFORM", "drm", 1);
   disp = eglGetDisplay((EGLNativeDisplayType)gbm);
   if (platform_env)
     setenv("EGL_PLATFORM", platform_env, 1);
   else
     unsetenv("EGL_PLATFORM");
   free(platform_env);
   return disp;
}

static Eina_Bool
_evas_outbuf_egl_surface_create(Outbuf *ob)
{
   if (ob->egl.surface != EGL_NO_SURFACE)
     eglDestroySurface(ob->egl.disp, ob->egl.surface);
   ob->egl.surface = EGL_NO_SURFACE;
#ifdef EGL_MESA_platform_gbm
   if (dlsym_eglCreatePlatformWindowSurfaceEXT)
     ob->egl.surface =
       dlsym_eglCreatePlatformWindowSurfaceEXT(ob->egl.disp, ob->egl.config,
                                               ob->surface, NULL);
#endif
   if (ob->egl.surface == EGL_NO_SURFACE)
     ob->egl.surface = eglCreateWindowSurface(ob->egl.disp, ob->egl.config,
                                              (EGLNativeWindowType)ob->surface,
                                              NULL);
   if (ob->egl.surface == EGL_NO_SURFACE)
     {
        ERR("eglCreateWindowSurface() fail for %p. code=%#x",
            ob->surface, eglGetError());
        return EINA_FALSE;
     }

   return EINA_TRUE;
}

static Eina_Bool
_evas_outbuf_egl_setup(Outbuf *ob)
{
   const char *exts;
   int ctx_attr[5];
   int cfg_attr[40];
   int maj = 0, min = 0, n = 0, i = 0, cn = 0;
   EGLint ncfg = 0;
   EGLConfig *cfgs;
   const GLubyte *vendor, *renderer, *version, *glslversion;
   Eina_Bool blacklist = EINA_FALSE;

   if (!_evas_outbuf_init())
     {
        ERR("Could not initialize engine!");
        return EINA_FALSE;
     }

   /* setup gbm egl surface */
   ctx_attr[cn++] = EGL_CONTEXT_CLIENT_VERSION;
   ctx_attr[cn++] = 2;

   if (gl_drm_extn_have_context_priority)
     {
        ctx_attr[cn++] = EGL_CONTEXT_PRIORITY_LEVEL_IMG;
        ctx_attr[cn++] = EGL_CONTEXT_PRIORITY_HIGH_IMG;
     }
   ctx_attr[cn++] = EGL_NONE;

   cfg_attr[n++] = EGL_RENDERABLE_TYPE;
   cfg_attr[n++] = EGL_OPENGL_ES2_BIT;
   cfg_attr[n++] = EGL_SURFACE_TYPE;
   cfg_attr[n++] = EGL_WINDOW_BIT;

   cfg_attr[n++] = EGL_RED_SIZE;
   cfg_attr[n++] = 1;
   cfg_attr[n++] = EGL_GREEN_SIZE;
   cfg_attr[n++] = 1;
   cfg_attr[n++] = EGL_BLUE_SIZE;
   cfg_attr[n++] = 1;


   cfg_attr[n++] = EGL_ALPHA_SIZE;
   if (ob->destination_alpha) cfg_attr[n++] = 1;
   else cfg_attr[n++] = 0;
   cfg_attr[n++] = EGL_NONE;

   ob->egl.disp = EGL_NO_DISPLAY;
#ifdef EGL_MESA_platform_gbm
   if (dlsym_eglGetPlatformDisplayEXT)
     ob->egl.disp = dlsym_eglGetPlatformDisplayEXT(EGL_PLATFORM_GBM_MESA,
                                                   ob->info->info.gbm,
                                                   NULL);
#endif
   if (ob->egl.disp == EGL_NO_DISPLAY)
     ob->egl.disp = _evas_outbuf_legacy_egl_display_get(ob->info->info.gbm);
   if (ob->egl.disp == EGL_NO_DISPLAY)
     {
        ERR("eglGetDisplay() fail. code=%#x", eglGetError());
        return EINA_FALSE;
     }

   if (!eglInitialize(ob->egl.disp, &maj, &min))
     {
        ERR("eglInitialize() fail. code=%#x", eglGetError());
        return EINA_FALSE;
     }

   eglBindAPI(EGL_OPENGL_ES_API);
   if (eglGetError() != EGL_SUCCESS)
     {
        ERR("eglBindAPI() fail. code=%#x", eglGetError());
        return EINA_FALSE;
     }

   eng_gl_drm_egl_symbols(ob->egl.disp);

   if (!eglGetConfigs(ob->egl.disp, NULL, 0, &ncfg) || (ncfg == 0))
     {
        ERR("eglGetConfigs() fail. code=%#x", eglGetError());
        return EINA_FALSE;
     }

   cfgs = malloc(ncfg * sizeof(EGLConfig));
   if (!cfgs)
     {
        ERR("Failed to malloc space for egl configs");
        return EINA_FALSE;
     }

   if (!eglChooseConfig(ob->egl.disp, cfg_attr, cfgs,
                        ncfg, &ncfg) || (ncfg == 0))
     {
        ERR("eglChooseConfig() fail. code=%#x", eglGetError());
        goto err;
     }

   /* cleared so the check below sees a failed search rather than a config
    * left over from an earlier setup */
   ob->egl.config = NULL;
   for (; i < ncfg; ++i)
     {
        EGLint format = 0;

        if (!eglGetConfigAttrib(ob->egl.disp, cfgs[i], EGL_NATIVE_VISUAL_ID,
                                &format))
          {
             ERR("eglGetConfigAttrib() fail. code=%#x", eglGetError());
             goto err;
          }

        if (format == (int)ob->info->info.format)
          {
             ob->egl.config = cfgs[i];
             break;
          }
     }

   /* Without this, a driver that offers no config matching the scanout
    * format leaves egl.config at whatever it happened to hold and we hand
    * that to eglCreateWindowSurface.  Mesa's config ordering is not
    * stable across releases, so fail loudly rather than render nothing. */
   if (!ob->egl.config)
     {
        ERR("No EGL config found for DRM format %#x among %d configs",
            ob->info->info.format, ncfg);
        goto err;
     }

   if (!_evas_outbuf_egl_surface_create(ob)) goto err;

   ob->egl.context =
     eglCreateContext(ob->egl.disp, ob->egl.config, context, ctx_attr);
   if (ob->egl.context == EGL_NO_CONTEXT)
     {
        ERR("eglCreateContext() fail. code=%#x", eglGetError());
        goto err;
     }

   if (context == EGL_NO_CONTEXT) context = ob->egl.context;

   if (eglMakeCurrent(ob->egl.disp, ob->egl.surface,
                      ob->egl.surface, ob->egl.context) == EGL_FALSE)
     {
        ERR("eglMakeCurrent() fail. code=%#x", eglGetError());
        goto err;
     }

   exts = eglQueryString(ob->egl.disp, EGL_EXTENSIONS);
   gl_drm_glsym_evas_gl_symbols(gl_drm_glsym_eglGetProcAddress, exts);

   vendor = glGetString(GL_VENDOR);
   renderer = glGetString(GL_RENDERER);
   version = glGetString(GL_VERSION);
   glslversion = glGetString(GL_SHADING_LANGUAGE_VERSION);
   if (!vendor)   vendor   = (unsigned char *)"-UNKNOWN-";
   if (!renderer) renderer = (unsigned char *)"-UNKNOWN-";
   if (!version)  version  = (unsigned char *)"-UNKNOWN-";
   if (!glslversion) glslversion = (unsigned char *)"-UNKNOWN-";
   if (getenv("EVAS_GL_INFO"))
     {
        fprintf(stderr, "vendor  : %s\n", vendor);
        fprintf(stderr, "renderer: %s\n", renderer);
        fprintf(stderr, "version : %s\n", version);
        fprintf(stderr, "glsl ver: %s\n", glslversion);
     }

   if (strstr((const char *)vendor, "Mesa Project"))
     {
        if (strstr((const char *)renderer, "Software Rasterizer"))
          blacklist = EINA_TRUE;
     }
   if (strstr((const char *)renderer, "softpipe"))
     blacklist = EINA_TRUE;
   if (strstr((const char *)renderer, "llvmpipe"))
     blacklist = EINA_TRUE;

   if ((blacklist) && (!getenv("EVAS_GL_NO_BLACKLIST")))
     {
        ERR("OpenGL Driver blacklisted:");
        ERR("Vendor: %s", (const char *)vendor);
        ERR("Renderer: %s", (const char *)renderer);
        ERR("Version: %s", (const char *)version);
        goto err;
     }

   ob->gl_context = gl_drm_glsym_evas_gl_common_context_new();
   if (!ob->gl_context) goto err;

#ifdef GL_GLES
   ob->gl_context->egldisp = ob->egl.disp;
   ob->gl_context->eglctxt = ob->egl.context;
#endif

   eng_gl_drm_outbuf_use(ob);
   gl_drm_glsym_evas_gl_common_context_resize(ob->gl_context,
                                              ob->w, ob->h, ob->rotation);

   ob->surf = EINA_TRUE;

   free(cfgs);
   return EINA_TRUE;

err:
   free(cfgs);
   return EINA_FALSE;
}

/* The display that _evas_outbuf_egl_setup() will use: EGL gives the same
 * one for the same gbm device. The surface of the output has to be made
 * with what the driver says it draws, which is asked of the display before
 * the setup that comes after the surface. */
static EGLDisplay
_evas_outbuf_egl_display_get(struct gbm_device *gbm)
{
   EGLDisplay disp = EGL_NO_DISPLAY;
   EGLint maj = 0, min = 0;

   _evas_outbuf_init();
#ifdef EGL_MESA_platform_gbm
   if (dlsym_eglGetPlatformDisplayEXT)
     disp = dlsym_eglGetPlatformDisplayEXT(EGL_PLATFORM_GBM_MESA, gbm, NULL);
#endif
   if (disp == EGL_NO_DISPLAY)
     disp = _evas_outbuf_legacy_egl_display_get(gbm);
   if (disp == EGL_NO_DISPLAY)
     {
        ERR("eglGetDisplay() fail. code=%#x", eglGetError());
        return EGL_NO_DISPLAY;
     }

   if (!eglInitialize(disp, &maj, &min))
     {
        ERR("eglInitialize() fail. code=%#x", eglGetError());
        return EGL_NO_DISPLAY;
     }

   return disp;
}

/* What of wanted the display lists for XRGB8888 and that are not external
 * only, which says how a dmabuf can be sampled and not that it can be
 * drawn in: _evas_outbuf_modifiers_allocate() is what proves it.  Gives the
 * number of them in kept, and 0 when the display cannot tell. */
static unsigned int
_evas_outbuf_modifiers_renderable(EGLDisplay disp, const uint64_t *wanted,
                                  unsigned int wanted_count, uint64_t *kept)
{
   PFNEGLQUERYDMABUFMODIFIERSEXTPROC query;
   uint64_t *listed;
   EGLBoolean *external_only;
   EGLint listed_count = 0, i;
   unsigned int j, kept_count = 0;

   if (!gl_drm_ckext(eglQueryString(disp, EGL_EXTENSIONS),
                     "EGL_EXT_image_dma_buf_import_modifiers"))
     return 0;

   query = (PFNEGLQUERYDMABUFMODIFIERSEXTPROC)
     eglGetProcAddress("eglQueryDmaBufModifiersEXT");
   if ((!query) ||
       (!query(disp, DRM_FORMAT_XRGB8888, 0, NULL, NULL, &listed_count)) ||
       (listed_count < 1))
     return 0;

   listed = malloc(sizeof(uint64_t) * listed_count);
   external_only = malloc(sizeof(EGLBoolean) * listed_count);
   if ((!listed) || (!external_only) ||
       (!query(disp, DRM_FORMAT_XRGB8888, listed_count, listed, external_only,
               &listed_count)))
     {
        free(listed);
        free(external_only);
        return 0;
     }

   for (i = 0; i < listed_count; i++)
     {
        if (external_only[i]) continue;

        for (j = 0; j < wanted_count; j++)
          {
             if (wanted[j] != listed[i]) continue;

             /* Not more than the room: a list can have a modifier twice */
             if (kept_count < wanted_count) kept[kept_count++] = listed[i];
             break;
          }
     }

   free(listed);
   free(external_only);
   return kept_count;
}

static Eina_Bool
_evas_outbuf_driver_layout_wanted(const Evas_Engine_Info_GL_Drm *info)
{
   return (info->info.modifiers) && (info->info.modifier_count == 1) &&
          (info->info.modifiers[0] == DRM_FORMAT_MOD_INVALID);
}

static Eina_Bool
_evas_outbuf_modifiers_have_linear(const Evas_Engine_Info_GL_Drm *info)
{
   unsigned int i;

   for (i = 0; i < info->info.modifier_count; i++)
     {
        if (info->info.modifiers[i] == DRM_FORMAT_MOD_LINEAR) return EINA_TRUE;
     }
   return EINA_FALSE;
}

/* gbm makes the buffers of a surface when it first draws in it, and a list
 * that it cannot allocate then shows as no buffer at each frame, with the
 * surface as good as made. One allocated now, and given back, says it. */
static Eina_Bool
_evas_outbuf_modifiers_allocate(struct gbm_device *gbm, int w, int h,
                                const uint64_t *modifiers, unsigned int count)
{
   struct gbm_bo *bo;

   _evas_outbuf_gbm_layout_symbols_resolve();
   if (sym_gbm_bo_create_with_modifiers2)
     bo = sym_gbm_bo_create_with_modifiers2(gbm, w, h, GBM_FORMAT_XRGB8888,
                                            modifiers, count,
                                            GBM_BO_USE_RENDERING);
   else if (sym_gbm_bo_create_with_modifiers)
     bo = sym_gbm_bo_create_with_modifiers(gbm, w, h, GBM_FORMAT_XRGB8888,
                                           modifiers, count);
   else
     return EINA_FALSE;

   if (!bo) return EINA_FALSE;

   gbm_bo_destroy(bo);
   return EINA_TRUE;
}

/* Decides how the surface of a canvas with no device is made. On success,
 * *resolved is NULL for buffers made with none, linear or in the layout of
 * the driver, and otherwise the modifiers to make them with, to free. Failing
 * leaves nothing behind.
 *
 * Linear is always possible, with the flag, so a list that has it and
 * nothing the driver can use is not a failure. */
static Eina_Bool
_evas_outbuf_modifiers_resolve(Evas_Engine_Info_GL_Drm *info, int w, int h,
                               uint64_t **resolved, unsigned int *resolved_count)
{
   const uint64_t *wanted = info->info.modifiers;
   unsigned int wanted_count = info->info.modifier_count, kept_count = 0;
   Eina_Bool linear_wanted;
   EGLDisplay disp;
   uint64_t *kept;

   *resolved = NULL;
   *resolved_count = 0;

   if (!wanted_count) return EINA_TRUE;

   if (!wanted)
     {
        ERR("%u modifiers wanted, and no list", wanted_count);
        return EINA_FALSE;
     }

   if (_evas_outbuf_driver_layout_wanted(info)) return EINA_TRUE;

   linear_wanted = _evas_outbuf_modifiers_have_linear(info);
   if (linear_wanted && (wanted_count == 1)) return EINA_TRUE;

   _evas_outbuf_gbm_layout_symbols_resolve();
   if (((!sym_gbm_surface_create_with_modifiers2) &&
        (!sym_gbm_surface_create_with_modifiers)) ||
       (!sym_gbm_bo_get_modifier) || (!sym_gbm_bo_get_plane_count))
     {
        WRN("This gbm cannot make surfaces with modifiers");
        goto none;
     }

   disp = _evas_outbuf_egl_display_get(info->info.gbm);
   if (disp == EGL_NO_DISPLAY) goto none;

   kept = malloc(sizeof(uint64_t) * wanted_count);
   if (kept)
     kept_count = _evas_outbuf_modifiers_renderable(disp, wanted, wanted_count,
                                                    kept);
   if ((kept_count) &&
       (!_evas_outbuf_modifiers_allocate(info->info.gbm, w, h, kept, kept_count)))
     {
        WRN("The driver lists modifiers for XRGB8888 and cannot allocate a "
            "buffer of %dx%d with any", w, h);
        kept_count = 0;
     }
   if (kept_count)
     {
        *resolved = kept;
        *resolved_count = kept_count;
        return EINA_TRUE;
     }
   free(kept);

   /* Only the display that is not used by a canvas is left to terminate:
    * the same one is the canvases' */
   if (!linear_wanted)
     {
        if (!win_count)
          {
             eglTerminate(disp);
             eglReleaseThread();
          }
        ERR("The driver cannot draw XRGB8888 in any of the %u modifiers wanted",
            wanted_count);
        return EINA_FALSE;
     }

   INF("No modifier wanted can be drawn in: linear");
   return EINA_TRUE;

none:
   if (linear_wanted) return EINA_TRUE;

   ERR("Only linear can be had here, and it is not among the %u modifiers wanted",
       wanted_count);
   return EINA_FALSE;
}

Evas_Engine_GL_Drm_Target *
eng_gl_drm_outbuf_target_new(Evas_Engine_Info_GL_Drm *info, const Evas_Engine_GL_Drm_Dmabuf *dmabuf)
{
   Outbuf_Target *target;
   EGLImageKHR image;
   Outbuf *ob;

   EINA_SAFETY_ON_NULL_RETURN_VAL(info, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(dmabuf, NULL);

   ob = _evas_outbuf_of_info(info);
   if ((!ob) || (ob->dev) || (ob->egl.surface == EGL_NO_SURFACE)) return NULL;
   if ((dmabuf->format != DRM_FORMAT_XRGB8888) || (dmabuf->w < 1) || (dmabuf->h < 1) ||
       (dmabuf->plane_count < 1) || (dmabuf->plane_count > DMABUF_PLANES_MAX))
     return NULL;
   if (!gl_drm_glsym_evas_gl_common_image_surface_egl_image_new) return NULL;

   eng_gl_drm_outbuf_use(ob);
   if (eglGetCurrentContext() != ob->egl.context) return NULL;
   if (!gl_drm_ckext((const char *)glGetString(GL_EXTENSIONS), "GL_OES_EGL_image"))
     {
        ERR("This context cannot draw into an imported buffer");
        return NULL;
     }

   target = calloc(1, sizeof(Outbuf_Target));
   if (!target) return NULL;

   image = _evas_outbuf_dmabuf_image_new(ob, dmabuf);
   if (image == EGL_NO_IMAGE_KHR) goto fail;

   target->image = gl_drm_glsym_evas_gl_common_image_surface_egl_image_new(ob->gl_context,
                                                                           dmabuf->w, dmabuf->h,
                                                                           image);
   /* The texture of the surface holds the buffer without it */
   gl_drm_glsym_evas_gl_common_eglDestroyImage(ob->egl.disp, image);
   if (!target->image)
     {
        ERR("A buffer of %dx%d, modifier %#llx, cannot be drawn into", dmabuf->w, dmabuf->h,
            (unsigned long long)dmabuf->modifier);
        goto fail;
     }

   ob->targets = eina_list_append(ob->targets, target);
   if (eina_list_data_get(eina_list_last(ob->targets)) != target)
     {
        gl_drm_glsym_evas_gl_common_image_free(target->image);
        goto fail;
     }

   target->ob = ob;
   target->target.w = dmabuf->w;
   target->target.h = dmabuf->h;
   return &target->target;

fail:
   free(target);
   return NULL;
}

void
eng_gl_drm_outbuf_target_free(Evas_Engine_GL_Drm_Target *target_in)
{
   Outbuf_Target *target = (Outbuf_Target *)target_in;
   Outbuf *ob;

   if (!target) return;

   ob = target->ob;
   if (ob)
     {
        ob->targets = eina_list_remove(ob->targets, target);
        eng_gl_drm_outbuf_use(ob);
        gl_drm_glsym_evas_gl_common_image_free(target->image);
     }
   free(target);
}

/* What the surface of the output has of the renders it did, which the render
 * of a canvas keeps in its render engine, is put aside for the render into a
 * target: it is of the buffers of the surface, and none of them is drawn in. */
static void
_evas_outbuf_aside_put(Outbuf *ob)
{
   Render_Output_Software_Generic *re = ob->software;
   int i;

   if (ob->aside.put_aside) return;

   for (i = 0; i < 4; i++)
     {
        ob->aside.rects_prev[i] = re->rects_prev[i];
        re->rects_prev[i] = NULL;
     }
   ob->aside.swap_mode = re->swap_mode;
   ob->aside.lost_back = re->lost_back;
   ob->aside.put_aside = EINA_TRUE;
}

static void
_evas_outbuf_aside_restore(Outbuf *ob)
{
   Render_Output_Software_Generic *re = ob->software;
   int i;

   for (i = 0; i < 4; i++)
     {
        if (re->rects_prev[i]) evas_common_tilebuf_free_render_rects(re->rects_prev[i]);
        re->rects_prev[i] = ob->aside.rects_prev[i];
        ob->aside.rects_prev[i] = NULL;
     }
   re->swap_mode = ob->aside.swap_mode;
   re->lost_back = ob->aside.lost_back;
   ob->aside.put_aside = EINA_FALSE;
}

Eina_Bool
eng_gl_drm_outbuf_target_render_begin(Evas_Engine_Info_GL_Drm *info, Evas_Engine_GL_Drm_Target *target_in)
{
   Outbuf_Target *target = (Outbuf_Target *)target_in;
   Outbuf *ob;

   EINA_SAFETY_ON_NULL_RETURN_VAL(info, EINA_FALSE);
   EINA_SAFETY_ON_NULL_RETURN_VAL(target, EINA_FALSE);

   ob = _evas_outbuf_of_info(info);
   if ((!ob) || (ob->dev) || (ob->target) || (!ob->software) || (target->ob != ob))
     return EINA_FALSE;
   if (!_re_wincheck(ob)) return EINA_FALSE;

   ob->target = target;
   return EINA_TRUE;
}

Eina_Bool
eng_gl_drm_outbuf_target_render_end(Evas_Engine_Info_GL_Drm *info)
{
   Outbuf *ob;

   EINA_SAFETY_ON_NULL_RETURN_VAL(info, EINA_FALSE);

   /* The render replaced the output (a change of depth or of destination
    * alpha does): its new buffers took what was drawn since */
   ob = _evas_outbuf_of_info(info);
   if ((!ob) || (!ob->target)) return EINA_FALSE;

   if (ob->aside.put_aside) _evas_outbuf_aside_restore(ob);

   /* Draws after this one are to the surface of the output, as the engine
    * tracks it */
   eng_gl_drm_outbuf_use(ob);
   gl_drm_glsym_evas_gl_common_context_target_surface_set(ob->gl_context,
                                                          ob->gl_context->def_surface);
   ob->target = NULL;
   return EINA_TRUE;
}

/* The render into a target is over: what was drawn is where the buffer is
 * when this returns. */
static void
_evas_outbuf_target_render_finish(Outbuf *ob)
{
   eng_gl_drm_outbuf_use(ob);
   gl_drm_glsym_evas_gl_common_context_flush(ob->gl_context);
   gl_drm_glsym_evas_gl_common_context_done(ob->gl_context);
   glFinish();
}

Eina_Bool
eng_gl_drm_outbuf_target_modifiers_get(Evas_Engine_Info_GL_Drm *info, unsigned int format,
                                       uint64_t **modifiers, unsigned int *count)
{
   PFNEGLQUERYDMABUFMODIFIERSEXTPROC query;
   uint64_t *listed = NULL, *kept;
   EGLBoolean *external_only = NULL;
   EGLint listed_count = 0, i;
   unsigned int kept_count = 0;
   Eina_Bool linear = EINA_FALSE;
   EGLDisplay disp;
   Outbuf *ob;

   EINA_SAFETY_ON_NULL_RETURN_VAL(info, EINA_FALSE);
   EINA_SAFETY_ON_NULL_RETURN_VAL(modifiers, EINA_FALSE);
   EINA_SAFETY_ON_NULL_RETURN_VAL(count, EINA_FALSE);

   if (format != DRM_FORMAT_XRGB8888) return EINA_FALSE;

   ob = _evas_outbuf_of_info(info);
   if (!ob) return EINA_FALSE;
   disp = ob->egl.disp;

   /* A target cannot be made without them, so no modifier is of any use */
   eng_gl_drm_outbuf_use(ob);
   if ((eglGetCurrentContext() != ob->egl.context) ||
       (!gl_drm_ckext((const char *)glGetString(GL_EXTENSIONS), "GL_OES_EGL_image")) ||
       (!gl_drm_ckext(eglQueryString(disp, EGL_EXTENSIONS), "EGL_EXT_image_dma_buf_import")))
     return EINA_FALSE;

   query = NULL;
   if (gl_drm_ckext(eglQueryString(disp, EGL_EXTENSIONS), "EGL_EXT_image_dma_buf_import_modifiers"))
     query = (PFNEGLQUERYDMABUFMODIFIERSEXTPROC)eglGetProcAddress("eglQueryDmaBufModifiersEXT");
   if ((query) && (query(disp, format, 0, NULL, NULL, &listed_count)) && (listed_count > 0))
     {
        listed = malloc(sizeof(uint64_t) * listed_count);
        external_only = malloc(sizeof(EGLBoolean) * listed_count);
        if ((!listed) || (!external_only) ||
            (!query(disp, format, listed_count, listed, external_only, &listed_count)))
          listed_count = 0;
     }
   else listed_count = 0;

   /* The one more is for linear, which is always possible */
   kept = malloc(sizeof(uint64_t) * (listed_count + 1));
   if (!kept)
     {
        free(listed);
        free(external_only);
        return EINA_FALSE;
     }

   for (i = 0; i < listed_count; i++)
     {
        if ((external_only[i]) || (listed[i] == DRM_FORMAT_MOD_INVALID)) continue;

        kept[kept_count++] = listed[i];
        if (listed[i] == DRM_FORMAT_MOD_LINEAR) linear = EINA_TRUE;
     }
   if (!linear) kept[kept_count++] = DRM_FORMAT_MOD_LINEAR;

   free(listed);
   free(external_only);
   *modifiers = kept;
   *count = kept_count;
   return EINA_TRUE;
}

Outbuf *
eng_gl_drm_outbuf_new(Evas_Engine_Info_GL_Drm *info, int w, int h, Render_Output_Swap_Mode swap_mode)
{
   Outbuf *ob;
   uint64_t *modifiers = NULL;
   unsigned int modifier_count = 0;

   if (!info) return NULL;

   if ((!info->info.dev) &&
       (!_evas_outbuf_modifiers_resolve(info, w, h, &modifiers, &modifier_count)))
     return NULL;

   /* try to allocate space for outbuf */
   if (!(ob = calloc(1, sizeof(Outbuf))))
     {
        free(modifiers);
        return NULL;
     }

   win_count++;

   ob->modifiers = modifiers;
   ob->modifier_count = modifier_count;
   ob->linear_wanted = _evas_outbuf_modifiers_have_linear(info);
   ob->driver_layout = _evas_outbuf_driver_layout_wanted(info);

   ob->w = w;
   ob->h = h;
   ob->info = info;
   ob->depth = info->info.depth;
   ob->rotation = info->info.rotation;
   ob->destination_alpha = info->info.destination_alpha;
   /* ob->vsync = info->info.vsync; */
   ob->swap_mode = swap_mode;

   ob->dev = info->info.dev;
   ob->bpp = info->info.bpp;
   ob->format = info->info.format;
   ob->priv.output = info->info.output;
   ob->frame_gap = EINA_TRUE;

   /* if ((num = getenv("EVAS_GL_DRM_VSYNC"))) */
   /*   ob->vsync = atoi(num); */

   if ((ob->rotation == 0) || (ob->rotation == 180))
     _evas_outbuf_gbm_surface_create(ob, w, h);
   else if ((ob->rotation == 90) || (ob->rotation == 270))
     _evas_outbuf_gbm_surface_create(ob, h, w);

   if (!_evas_outbuf_egl_setup(ob))
     {
        eng_gl_drm_outbuf_free(ob);
        return NULL;
     }

   /* The newest first: the output that replaces another has the info of it
    * as well, for a while */
   _evas_outbufs = eina_list_prepend(_evas_outbufs, ob);

   return ob;
}

void
eng_gl_drm_outbuf_free(Outbuf *ob)
{
   Outbuf_Target *target;
   int ref = 0, i;

   win_count--;
   _evas_outbufs = eina_list_remove(_evas_outbufs, ob);
   eng_gl_drm_outbuf_use(ob);
   _evas_outbuf_readback_free(ob);

   /* A render into a target the output was replaced in: what was put aside
    * is of buffers that go too */
   for (i = 0; i < 4; i++)
     {
        if (ob->aside.rects_prev[i])
          evas_common_tilebuf_free_render_rects(ob->aside.rects_prev[i]);
     }

   /* The targets are the consumer's to free, but what draws into them goes
    * with the context */
   EINA_LIST_FREE(ob->targets, target)
     {
        gl_drm_glsym_evas_gl_common_image_free(target->image);
        target->image = NULL;
        target->ob = NULL;
     }

   if (win_count == 0) evas_common_font_ext_clear();

   if (ob == _evas_gl_drm_window) _evas_gl_drm_window = NULL;

   if (ob->gl_context)
     {
        ref = ob->gl_context->references - 1;
        gl_drm_glsym_evas_gl_common_context_free(ob->gl_context);
     }

   eglMakeCurrent(ob->egl.disp, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);

   if (ob->egl.context != context)
     eglDestroyContext(ob->egl.disp, ob->egl.context);

   if (ob->egl.surface != EGL_NO_SURFACE)
     eglDestroySurface(ob->egl.disp, ob->egl.surface);

   _evas_outbuf_gbm_surface_destroy(ob);

   if (ref == 0)
     {
        if (context) eglDestroyContext(ob->egl.disp, context);
        eglTerminate(ob->egl.disp);
        eglReleaseThread();
        context = EGL_NO_CONTEXT;
     }

   free(ob->modifiers);
   free(ob);
}

void
eng_gl_drm_outbuf_use(Outbuf *ob)
{
   Eina_Bool force = EINA_FALSE;

   gl_drm_glsym_evas_gl_preload_render_lock(_evas_outbuf_make_current, ob);

   if (_evas_gl_drm_window)
     {
        if (eglGetCurrentContext() != _evas_gl_drm_window->egl.context)
          force = EINA_TRUE;
     }

   if ((_evas_gl_drm_window != ob) || (force))
     {
        if (_evas_gl_drm_window)
          {
             gl_drm_glsym_evas_gl_common_context_use(_evas_gl_drm_window->gl_context);
             gl_drm_glsym_evas_gl_common_context_flush(_evas_gl_drm_window->gl_context);
          }

        _evas_gl_drm_window = ob;

        if (ob)
          {
             if (ob->egl.surface != EGL_NO_SURFACE)
               {
                  if (eglMakeCurrent(ob->egl.disp, ob->egl.surface,
                                     ob->egl.surface,
                                     ob->egl.context) == EGL_FALSE)
                    ERR("eglMakeCurrent() failed!");
               }
          }
     }

   if (ob) gl_drm_glsym_evas_gl_common_context_use(ob->gl_context);
}

void
eng_gl_drm_outbuf_resurf(Outbuf *ob)
{
   if (ob->surf) return;
   if (getenv("EVAS_GL_INFO")) printf("resurf %p\n", ob);

   if (ob->egl.surface != EGL_NO_SURFACE)
     {
        _evas_outbuf_readback_free(ob);
        eglDestroySurface(ob->egl.disp, ob->egl.surface);
     }
   ob->egl.surface =
     eglCreateWindowSurface(ob->egl.disp, ob->egl.config,
                            (EGLNativeWindowType)ob->surface, NULL);

   if (ob->egl.surface == EGL_NO_SURFACE)
     {
        ERR("eglCreateWindowSurface() fail for %p. code=%#x",
            ob->surface, eglGetError());
        return;
     }

   if (eglMakeCurrent(ob->egl.disp, ob->egl.surface, ob->egl.surface,
                      ob->egl.context) == EGL_FALSE)
     ERR("eglMakeCurrent() failed!");

   ob->surf = EINA_TRUE;
}

void
eng_gl_drm_outbuf_unsurf(Outbuf *ob)
{
   if (!ob->surf) return;
   if (!getenv("EVAS_GL_WIN_RESURF")) return;
   if (getenv("EVAS_GL_INFO")) printf("unsurf %p\n", ob);

   if (_evas_gl_drm_window)
      gl_drm_glsym_evas_gl_common_context_flush(_evas_gl_drm_window->gl_context);
   if (_evas_gl_drm_window == ob)
     {
        _evas_outbuf_readback_free(ob);
        eglMakeCurrent(ob->egl.disp, EGL_NO_SURFACE,
                       EGL_NO_SURFACE, EGL_NO_CONTEXT);
        if (ob->egl.surface != EGL_NO_SURFACE)
           eglDestroySurface(ob->egl.disp, ob->egl.surface);
        ob->egl.surface = EGL_NO_SURFACE;

        _evas_gl_drm_window = NULL;
     }

   ob->surf = EINA_FALSE;
}

void
eng_gl_drm_outbuf_reconfigure(Outbuf *ob, int w, int h, int rot, Outbuf_Depth depth)
{
   if (depth == OUTBUF_DEPTH_INHERIT) depth = ob->depth;

   if (ob->dev)
     while (ecore_drm2_fb_release(ob->priv.output, EINA_TRUE));

   ob->w = w;
   ob->h = h;
   ob->rotation = rot;
   ob->frame_gap = EINA_TRUE;

   _evas_outbuf_readback_free(ob);
   _evas_outbuf_gbm_surface_destroy(ob);

   /* A list proved at one size is not at another */
   if ((ob->modifiers) &&
       (!_evas_outbuf_modifiers_allocate(ob->info->info.gbm, w, h,
                                         ob->modifiers, ob->modifier_count)))
     {
        if (ob->linear_wanted)
          {
             WRN("The driver cannot allocate %dx%d with the modifiers wanted: "
                 "linear", w, h);
             free(ob->modifiers);
             ob->modifiers = NULL;
             ob->modifier_count = 0;
          }
     }

   if ((ob->rotation == 0) || (ob->rotation == 180))
     _evas_outbuf_gbm_surface_create(ob, w, h);
   else if ((ob->rotation == 90) || (ob->rotation == 270))
     _evas_outbuf_gbm_surface_create(ob, h, w);

   if (!_evas_outbuf_egl_surface_create(ob)) return;

   if (eglMakeCurrent(ob->egl.disp, ob->egl.surface, ob->egl.surface,
                      ob->egl.context) == EGL_FALSE)
     {
        ERR("eglMakeCurrent() failed!");
        return;
     }

   eng_gl_drm_outbuf_use(ob);
   gl_drm_glsym_evas_gl_common_context_resize(ob->gl_context,
                                              ob->w, ob->h, ob->rotation);
   ob->surf = EINA_TRUE;
}

Render_Output_Swap_Mode
eng_gl_drm_outbuf_buffer_state_get(Outbuf *ob)
{
   /* check for valid output buffer */
   if (!ob) return MODE_FULL;

   /* No buffer of the surface is drawn in, and its age is for the next
    * render of it to ask */
   if (ob->target) return MODE_COPY;

   if (ob->dev) ecore_drm2_fb_release(ob->priv.output, EINA_FALSE);

   /* This render is skipped: no buffer to query the age of, and a failed
    * query would reset prev_age for nothing. */
   if (ob->frame_lost) return MODE_FULL;

   if (ob->swap_mode == MODE_AUTO && gl_drm_extn_have_buffer_age)
     {
        Render_Output_Swap_Mode swap_mode;
        EGLint age = 0;

        eina_evlog("+gl_query_surf_swap_mode", ob, 0.0, NULL);
        if (!eglQuerySurface(ob->egl.disp, ob->egl.surface,
                             EGL_BUFFER_AGE_EXT, &age))
          age = 0;

        if (age == 1) swap_mode = MODE_COPY;
        else if (age == 2) swap_mode = MODE_DOUBLE;
        else if (age == 3) swap_mode = MODE_TRIPLE;
        else if (age == 4) swap_mode = MODE_QUADRUPLE;
        else swap_mode = MODE_FULL;
        if ((int)age != ob->prev_age)
          {
             char buf[16];
             snprintf(buf, sizeof(buf), "! %i", (int)age);
             eina_evlog("!gl_buffer_age", ob, 0.0, buf);
             swap_mode = MODE_FULL;
          }
        else
          {
             char buf[16];
             snprintf(buf, sizeof(buf), "%i", (int)age);
             eina_evlog("!gl_buffer_age", ob, 0.0, buf);
          }
        ob->prev_age = age;

        eina_evlog("-gl_query_surf_swap_mode", ob, 0.0, NULL);
        return swap_mode;
     }
   else
     return MODE_FULL;
}

int
eng_gl_drm_outbuf_rot_get(Outbuf *ob)
{
   return ob->rotation;
}

Eina_Bool
eng_gl_drm_outbuf_update_region_first_rect(Outbuf *ob)
{
   Eina_Bool was_lost = EINA_FALSE;

   if (ob->target)
     {
        gl_drm_glsym_evas_gl_preload_render_lock(_evas_outbuf_make_current, ob);
        eng_gl_drm_outbuf_use(ob);
        _evas_outbuf_aside_put(ob);
        gl_drm_glsym_evas_gl_common_context_resize(ob->gl_context, ob->w, ob->h, ob->rotation);
        gl_drm_glsym_evas_gl_common_context_flush(ob->gl_context);
        gl_drm_glsym_evas_gl_common_context_newframe(ob->gl_context);
        return EINA_FALSE;
     }

   /* ob->gl_context->preserve_bit = GL_COLOR_BUFFER_BIT0_QCOM; */

   gl_drm_glsym_evas_gl_preload_render_lock(_evas_outbuf_make_current, ob);
   eng_gl_drm_outbuf_use(ob);

   if (!_re_wincheck(ob)) return EINA_TRUE;

   /* What KMS gave up waiting for the next flip is a buffer too, and it is
    * what the render would give up first */
   if ((ob->dev) && (ob->frames_held))
     ecore_drm2_fb_release(ob->priv.output, EINA_FALSE);

   was_lost = ob->frame_lost;
   ob->frame_lost = !_evas_outbuf_buffer_available(ob);
   if (ob->frame_lost)
     {
        gl_drm_glsym_evas_gl_preload_render_unlock(_evas_outbuf_make_current, ob);
        return EINA_TRUE;
     }

   gl_drm_glsym_evas_gl_common_context_resize(ob->gl_context, ob->w, ob->h, ob->rotation);
   gl_drm_glsym_evas_gl_common_context_flush(ob->gl_context);
   gl_drm_glsym_evas_gl_common_context_newframe(ob->gl_context);

   return was_lost;
}

static void
_glcoords_convert(int *result, Outbuf *ob, int x, int y, int w, int h)
{
   switch (ob->rotation)
     {
      case 0:
        result[0] = x;
        result[1] = ob->gl_context->h - (y + h);
        result[2] = w;
        result[3] = h;
        break;
      case 90:
        result[0] = y;
        result[1] = x;
        result[2] = h;
        result[3] = w;
        break;
      case 180:
        result[0] = ob->gl_context->w - (x + w);
        result[1] = y;
        result[2] = w;
        result[3] = h;
        break;
      case 270:
        result[0] = ob->gl_context->h - (y + h);
        result[1] = ob->gl_context->w - (x + w);
        result[2] = h;
        result[3] = w;
        break;
      default:
        result[0] = x;
        result[1] = ob->gl_context->h - (y + h);
        result[2] = w;
        result[3] = h;
        break;
     }
}

void
eng_gl_drm_outbuf_damage_region_set(Outbuf *ob, Tilebuf_Rect *damage)
{
   /* No swap follows a skipped render, and a second damage region set
    * before a swap can fail (EGL_KHR_partial_update). */
   if ((ob->frame_lost) || (ob->target)) return;

   if (gl_drm_glsym_eglSetDamageRegionKHR)
     {
        Tilebuf_Rect *tr;
        int *rect, *rects, count;

        count = eina_inlist_count(EINA_INLIST_GET(damage));
        rects = alloca(sizeof(int) * 4 * count);
        rect = rects;
        EINA_INLIST_FOREACH(damage, tr)
          {
             _glcoords_convert(rect, ob, tr->x, tr->y, tr->w, tr->h);
             rect += 4;
          }
        gl_drm_glsym_eglSetDamageRegionKHR(ob->egl.disp, ob->egl.surface, rects, count);
     }
}

void *
eng_gl_drm_outbuf_update_region_new(Outbuf *ob, int x, int y, int w, int h, int *cx EINA_UNUSED, int *cy EINA_UNUSED, int *cw EINA_UNUSED, int *ch EINA_UNUSED)
{
   if (ob->target)
     {
        /* The clip of the update is the one the objects are drawn with */
        ob->gl_context->master_clip.enabled = EINA_FALSE;
        return ob->target->image;
     }

   if (ob->frame_lost) return NULL;

   if ((w == ob->w) && (h == ob->h))
     ob->gl_context->master_clip.enabled = EINA_FALSE;
   else
     {
        ob->gl_context->master_clip.enabled = EINA_TRUE;
        ob->gl_context->master_clip.x = x;
        ob->gl_context->master_clip.y = y;
        ob->gl_context->master_clip.w = w;
        ob->gl_context->master_clip.h = h;
     }

   return ob->gl_context->def_surface;
}

void
eng_gl_drm_outbuf_update_region_push(Outbuf *ob, RGBA_Image *update EINA_UNUSED, int x EINA_UNUSED, int y EINA_UNUSED, int w EINA_UNUSED, int h EINA_UNUSED)
{
   /* Is it really necessary to flush per region ? Shouldn't we be able to
      still do that for the full canvas when doing partial update */
   if (!_re_wincheck(ob)) return;
   if (!ob->target) ob->drew = EINA_TRUE;
   gl_drm_glsym_evas_gl_common_context_flush(ob->gl_context);
}

void
eng_gl_drm_outbuf_flush(Outbuf *ob, Tilebuf_Rect *surface_damage, Tilebuf_Rect *buffer_damage EINA_UNUSED, Evas_Render_Mode render_mode)
{
   if (render_mode == EVAS_RENDER_MODE_ASYNC_INIT) goto end;

   if (ob->target)
     {
        _evas_outbuf_target_render_finish(ob);
        goto end;
     }

   if (!_re_wincheck(ob)) goto end;
   if (!ob->drew) goto end;

   ob->drew = EINA_FALSE;
   eng_gl_drm_outbuf_use(ob);
   gl_drm_glsym_evas_gl_common_context_done(ob->gl_context);

   if (!ob->vsync)
     {
        if (ob->info->info.vsync) eglSwapInterval(ob->egl.disp, 1);
        else eglSwapInterval(ob->egl.disp, 0);
        ob->vsync = 1;
     }

   /* if (ob->info->callback.pre_swap) */
   /*   ob->info->callback.pre_swap(ob->info->callback.data, ob->evas); */

   if ((gl_drm_glsym_eglSwapBuffersWithDamage) && (surface_damage) &&
       (ob->swap_mode != MODE_FULL))
     {
        EGLint num = 0, *result = NULL, i = 0;
        Tilebuf_Rect *r;

        // if partial swaps can be done use surface_damage
        num = eina_inlist_count(EINA_INLIST_GET(surface_damage));
        if (num > 0)
          {
             result = alloca(sizeof(EGLint) * 4 * num);
             EINA_INLIST_FOREACH(EINA_INLIST_GET(surface_damage), r)
               {
                  _glcoords_convert(&result[i], ob, r->x, r->y, r->w, r->h);
                  i += 4;
               }
             gl_drm_glsym_eglSwapBuffersWithDamage(ob->egl.disp, ob->egl.surface,
                                                   result, num);
          }
     }
   else
      eglSwapBuffers(ob->egl.disp, ob->egl.surface);

   /* if (ob->info->callback.post_swap) */
   /*   ob->info->callback.post_swap(ob->info->callback.data, ob->evas); */

   _evas_outbuf_buffer_swap(ob, surface_damage);

end:
   //TODO: Need render unlock after drm page flip?
   gl_drm_glsym_evas_gl_preload_render_unlock(_evas_outbuf_make_current, ob);
}

Evas_Engine_GL_Context *
eng_gl_drm_outbuf_gl_context_get(Outbuf *ob)
{
   return ob->gl_context;
}

void *
eng_gl_drm_outbuf_egl_display_get(Outbuf *ob)
{
   return ob->egl.disp;
}

Context_3D *
eng_gl_drm_outbuf_gl_context_new(Outbuf *ob)
{
   Context_3D *ctx;
   int context_attrs[3] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };

   if (!ob) return NULL;

   ctx = calloc(1, sizeof(Context_3D));
   if (!ctx) return NULL;

   ctx->context = eglCreateContext(ob->egl.disp, ob->egl.config,
                                   ob->egl.context, context_attrs);

   if (!ctx->context)
     {
        ERR("EGL context creation failed.");
        goto error;
     }

   ctx->display = ob->egl.disp;
   ctx->surface = ob->egl.surface;

   return ctx;

error:
   free(ctx);
   return NULL;
}

void
eng_gl_drm_outbuf_gl_context_free(Context_3D *ctx)
{
   eglDestroyContext(ctx->display, ctx->context);
   free(ctx);
}

void
eng_gl_drm_outbuf_gl_context_use(Context_3D *ctx)
{
   if (eglMakeCurrent(ctx->display, ctx->surface,
                      ctx->surface, ctx->context) == EGL_FALSE)
     ERR("eglMakeCurrent() failed.");
}
