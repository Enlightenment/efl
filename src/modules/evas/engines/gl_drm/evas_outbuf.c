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
 * user data of the buffer. It is freed once the buffer is gone and the
 * consumer gave it back, in whichever order those happen. */
struct _Outbuf_Frame
{
   Evas_Engine_GL_Drm_Frame frame;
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
   Eina_Bool held : 1;
   /* Given to Evas_Engine_Info_GL_Drm.frame.func at least once */
   Eina_Bool delivered : 1;
   /* Made with GBM_BO_USE_LINEAR and no modifiers, for which gbm has no
    * modifier to tell */
   Eina_Bool made_linear : 1;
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
   else flags |= GBM_BO_USE_LINEAR;

   ob->surface =
     gbm_surface_create(ob->info->info.gbm, w, h, format, flags);

   ob->info->info.surface = ob->surface;

   if (!ob->surface) ERR("Failed to create gbm surface");
}

static void
_evas_outbuf_fb_cb_destroy(struct gbm_bo *bo EINA_UNUSED, void *data)
{
   Ecore_Drm2_Fb *fb;

   fb = data;
   if (fb) ecore_drm2_fb_discard(fb);
}

void
_evas_outbuf_release_fb(Ecore_Drm2_Fb *fb, Ecore_Drm2_Fb_Status status, void *data)
{
   struct gbm_bo *bo;
   Outbuf *ob;

   if (status != ECORE_DRM2_FB_STATUS_RELEASE) return;

   ob = data;
   bo = ecore_drm2_fb_bo_get(fb);
   if ((!ob->surface) || (!bo)) return;
   gbm_surface_release_buffer(ob->surface, bo);
}

static Ecore_Drm2_Fb *
_evas_outbuf_fb_get(Outbuf *ob, struct gbm_bo *bo)
{
   Ecore_Drm2_Fb *fb;
   uint32_t format, hdl, stride;
   int w, h;

   fb = gbm_bo_get_user_data(bo);
   if (fb) return fb;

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

   gbm_bo_set_user_data(bo, fb, _evas_outbuf_fb_cb_destroy);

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
   frame->made_linear = !ob->modifiers;
   gbm_bo_set_user_data(bo, frame, _evas_outbuf_frame_bo_destroy);

   return frame;
}

void
evas_outbuf_frame_release(Evas_Engine_GL_Drm_Frame *released)
{
   Outbuf_Frame *frame = (Outbuf_Frame *)released;

   EINA_SAFETY_ON_NULL_RETURN(released);

   frame->held = EINA_FALSE;
   if (!frame->frame.bo)
     {
        free(frame);
        return;
     }
   gbm_surface_release_buffer(frame->surface, frame->frame.bo);
}

Eina_Bool
evas_outbuf_frame_buffer_available(const Evas_Engine_Info_GL_Drm *info)
{
   if (!info->info.surface) return EINA_FALSE;

   return !!gbm_surface_has_free_buffers(info->info.surface);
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

   /* The surface could not have been made without these two */
   *modifier = sym_gbm_bo_get_modifier(bo);
   if (*modifier == DRM_FORMAT_MOD_INVALID)
     {
        ERR("The driver gave a frame no modifier");
        return EINA_FALSE;
     }

   *planes = sym_gbm_bo_get_plane_count(bo);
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
evas_outbuf_frame_dmabuf_get(const Evas_Engine_GL_Drm_Frame *frame,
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

static const EGLAttrib _evas_outbuf_dmabuf_plane_attribs[4][5] =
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
       (glsym_evas_gl_common_eglDestroyImage))
     glsym_evas_gl_common_eglDestroyImage(ob->egl.disp, frame->readback_image);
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

   evas_outbuf_use(ob);
   EINA_LIST_FREE(ob->readback_frames, frame)
     _evas_outbuf_frame_readback_free(ob, frame);
}

static EGLImageKHR
_evas_outbuf_frame_image_new(Outbuf *ob, const Outbuf_Frame *frame)
{
   Evas_Engine_GL_Drm_Dmabuf dmabuf;
   EGLAttrib attribs[40];
   EGLImageKHR image;
   Eina_Bool modifiers;
   unsigned int i;
   int n = 0;

   if ((!glsym_evas_gl_common_eglCreateImage) ||
       (!_ckext(eglQueryString(ob->egl.disp, EGL_EXTENSIONS), "EGL_EXT_image_dma_buf_import")))
     {
        ERR("This EGL cannot import the buffer of a frame as an image");
        return EGL_NO_IMAGE_KHR;
     }

   if (!evas_outbuf_frame_dmabuf_get(&frame->frame, &dmabuf)) return EGL_NO_IMAGE_KHR;

   modifiers = !!_ckext(eglQueryString(ob->egl.disp, EGL_EXTENSIONS),
                        "EGL_EXT_image_dma_buf_import_modifiers");
   attribs[n++] = EGL_WIDTH;
   attribs[n++] = dmabuf.w;
   attribs[n++] = EGL_HEIGHT;
   attribs[n++] = dmabuf.h;
   attribs[n++] = EGL_LINUX_DRM_FOURCC_EXT;
   attribs[n++] = dmabuf.format;
   for (i = 0; i < dmabuf.plane_count; i++)
     {
        attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][0];
        attribs[n++] = dmabuf.fd[i];
        attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][1];
        attribs[n++] = dmabuf.offset[i];
        attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][2];
        attribs[n++] = dmabuf.stride[i];
        if (modifiers)
          {
             attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][3];
             attribs[n++] = dmabuf.modifier & 0xffffffff;
             attribs[n++] = _evas_outbuf_dmabuf_plane_attribs[i][4];
             attribs[n++] = dmabuf.modifier >> 32;
          }
     }
   attribs[n++] = EGL_NONE;

   image = glsym_evas_gl_common_eglCreateImage(ob->egl.disp, EGL_NO_CONTEXT,
                                               EGL_LINUX_DMA_BUF_EXT, NULL, attribs);
   /* The image keeps its own references to the buffer */
   for (i = 0; i < dmabuf.plane_count; i++) close(dmabuf.fd[i]);
   if (image == EGL_NO_IMAGE_KHR)
     ERR("Could not import the buffer of a frame as an image. code=%#x", eglGetError());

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
        if (!_ckext((const char *)glGetString(GL_EXTENSIONS), "GL_OES_EGL_image"))
          goto fail;
        image_target_renderbuffer =
          glsym_eglGetProcAddress("glEGLImageTargetRenderbufferStorageOES");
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
evas_outbuf_frame_pixels_read(const Evas_Engine_GL_Drm_Frame *frame_in,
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

   evas_outbuf_use(ob);
   if (eglGetCurrentContext() != ob->egl.context) return EINA_FALSE;

   /* What it takes to read, and nothing of the state of Evas is changed
    * but the framebuffer, which is put back */
   glGetIntegerv(GL_FRAMEBUFFER_BINDING, &framebuffer);
   if (!_evas_outbuf_frame_readback_make(ob, frame)) return EINA_FALSE;

   extensions = (const char *)glGetString(GL_EXTENSIONS);
   bgra = !!_ckext(extensions, "GL_EXT_read_format_bgra");
   format = bgra ? GL_BGRA_EXT : GL_RGBA;
   row_length = (((stride % 4) == 0) &&
                 ((ob->gl_context->gles_version >= 3) ||
                  (!!_ckext(extensions, "GL_NV_pack_subimage"))));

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

static void
_evas_outbuf_frame_deliver(Outbuf *ob, Tilebuf_Rect *surface_damage)
{
   struct gbm_bo *bo;
   Outbuf_Frame *frame;
   Eina_Rectangle *damage;
   Tilebuf_Rect *r;
   unsigned int count, i = 0;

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

   frame->held = EINA_TRUE;
   if (!ob->info->frame.func)
     {
        evas_outbuf_frame_release(&frame->frame);
        ob->frame_lost = EINA_TRUE;
        return;
     }

   frame->delivered = EINA_TRUE;

   count = eina_inlist_count(EINA_INLIST_GET(surface_damage));
   damage = alloca(sizeof(Eina_Rectangle) * count);
   EINA_INLIST_FOREACH(EINA_INLIST_GET(surface_damage), r)
     {
        EINA_RECTANGLE_SET(&damage[i], r->x, r->y, r->w, r->h);
        i++;
     }

   ob->info->frame.func(ob->info->frame.data, &frame->frame, damage, count);
}

static void
_evas_outbuf_buffer_swap(Outbuf *ob, Tilebuf_Rect *surface_damage)
{
   struct gbm_bo *bo;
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
   if (bo) fb = _evas_outbuf_fb_get(ob, bo);

   if (fb)
     {
        if (!ob->priv.plane)
          ob->priv.plane = ecore_drm2_plane_assign(ob->priv.output, fb, 0, 0);
        else ecore_drm2_plane_fb_set(ob->priv.plane, fb);

        ecore_drm2_fb_flip(fb, ob->priv.output);
     }
   else
     WRN("Could not get FBO from Bo");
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
     if (_ckext(exts, "EGL_EXT_platform_base"))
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

   if (_extn_have_context_priority)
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

   eng_egl_symbols(ob->egl.disp);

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
   glsym_evas_gl_symbols(glsym_eglGetProcAddress, exts);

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

   ob->gl_context = glsym_evas_gl_common_context_new();
   if (!ob->gl_context) goto err;

#ifdef GL_GLES
   ob->gl_context->egldisp = ob->egl.disp;
   ob->gl_context->eglctxt = ob->egl.context;
#endif

   evas_outbuf_use(ob);
   glsym_evas_gl_common_context_resize(ob->gl_context,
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

   if (!_ckext(eglQueryString(disp, EGL_EXTENSIONS),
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
 * *resolved is NULL for buffers made linear with a flag, and otherwise the
 * modifiers to make them with, to free. Failing leaves nothing behind.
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

Outbuf *
evas_outbuf_new(Evas_Engine_Info_GL_Drm *info, int w, int h, Render_Output_Swap_Mode swap_mode)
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

   /* if ((num = getenv("EVAS_GL_DRM_VSYNC"))) */
   /*   ob->vsync = atoi(num); */

   if ((ob->rotation == 0) || (ob->rotation == 180))
     _evas_outbuf_gbm_surface_create(ob, w, h);
   else if ((ob->rotation == 90) || (ob->rotation == 270))
     _evas_outbuf_gbm_surface_create(ob, h, w);

   if (!_evas_outbuf_egl_setup(ob))
     {
        evas_outbuf_free(ob);
        return NULL;
     }

   return ob;
}

void
evas_outbuf_free(Outbuf *ob)
{
   int ref = 0;

   win_count--;
   evas_outbuf_use(ob);
   _evas_outbuf_readback_free(ob);

   if (win_count == 0) evas_common_font_ext_clear();

   if (ob == _evas_gl_drm_window) _evas_gl_drm_window = NULL;

   if (ob->gl_context)
     {
        ref = ob->gl_context->references - 1;
        glsym_evas_gl_common_context_free(ob->gl_context);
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
evas_outbuf_use(Outbuf *ob)
{
   Eina_Bool force = EINA_FALSE;

   glsym_evas_gl_preload_render_lock(_evas_outbuf_make_current, ob);

   if (_evas_gl_drm_window)
     {
        if (eglGetCurrentContext() != _evas_gl_drm_window->egl.context)
          force = EINA_TRUE;
     }

   if ((_evas_gl_drm_window != ob) || (force))
     {
        if (_evas_gl_drm_window)
          {
             glsym_evas_gl_common_context_use(_evas_gl_drm_window->gl_context);
             glsym_evas_gl_common_context_flush(_evas_gl_drm_window->gl_context);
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

   if (ob) glsym_evas_gl_common_context_use(ob->gl_context);
}

void
evas_outbuf_resurf(Outbuf *ob)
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
evas_outbuf_unsurf(Outbuf *ob)
{
   if (!ob->surf) return;
   if (!getenv("EVAS_GL_WIN_RESURF")) return;
   if (getenv("EVAS_GL_INFO")) printf("unsurf %p\n", ob);

   if (_evas_gl_drm_window)
      glsym_evas_gl_common_context_flush(_evas_gl_drm_window->gl_context);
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
evas_outbuf_reconfigure(Outbuf *ob, int w, int h, int rot, Outbuf_Depth depth)
{
   if (depth == OUTBUF_DEPTH_INHERIT) depth = ob->depth;

   if (ob->dev)
     while (ecore_drm2_fb_release(ob->priv.output, EINA_TRUE));

   ob->w = w;
   ob->h = h;
   ob->rotation = rot;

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

   evas_outbuf_use(ob);
   glsym_evas_gl_common_context_resize(ob->gl_context,
                                       ob->w, ob->h, ob->rotation);
   ob->surf = EINA_TRUE;
}

Render_Output_Swap_Mode
evas_outbuf_buffer_state_get(Outbuf *ob)
{
   /* check for valid output buffer */
   if (!ob) return MODE_FULL;

   if (ob->dev) ecore_drm2_fb_release(ob->priv.output, EINA_FALSE);
   else if (ob->frame_lost)
     /* This render is skipped: no buffer to query the age of, and a failed
      * query would reset prev_age for nothing. */
     return MODE_FULL;

   if (ob->swap_mode == MODE_AUTO && _extn_have_buffer_age)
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
evas_outbuf_rot_get(Outbuf *ob)
{
   return ob->rotation;
}

Eina_Bool
evas_outbuf_update_region_first_rect(Outbuf *ob)
{
   Eina_Bool was_lost = EINA_FALSE;

   /* ob->gl_context->preserve_bit = GL_COLOR_BUFFER_BIT0_QCOM; */

   glsym_evas_gl_preload_render_lock(_evas_outbuf_make_current, ob);
   evas_outbuf_use(ob);

   if (!_re_wincheck(ob)) return EINA_TRUE;

   if (!ob->dev)
     {
        was_lost = ob->frame_lost;
        ob->frame_lost = !gbm_surface_has_free_buffers(ob->surface);
        if (ob->frame_lost)
          {
             glsym_evas_gl_preload_render_unlock(_evas_outbuf_make_current, ob);
             return EINA_TRUE;
          }
     }

   glsym_evas_gl_common_context_resize(ob->gl_context, ob->w, ob->h, ob->rotation);
   glsym_evas_gl_common_context_flush(ob->gl_context);
   glsym_evas_gl_common_context_newframe(ob->gl_context);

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
evas_outbuf_damage_region_set(Outbuf *ob, Tilebuf_Rect *damage)
{
   /* No swap follows a skipped render, and a second damage region set
    * before a swap can fail (EGL_KHR_partial_update). */
   if (ob->frame_lost) return;

   if (glsym_eglSetDamageRegionKHR)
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
        glsym_eglSetDamageRegionKHR(ob->egl.disp, ob->egl.surface, rects, count);
     }
}

void *
evas_outbuf_update_region_new(Outbuf *ob, int x, int y, int w, int h, int *cx EINA_UNUSED, int *cy EINA_UNUSED, int *cw EINA_UNUSED, int *ch EINA_UNUSED)
{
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
evas_outbuf_update_region_push(Outbuf *ob, RGBA_Image *update EINA_UNUSED, int x EINA_UNUSED, int y EINA_UNUSED, int w EINA_UNUSED, int h EINA_UNUSED)
{
   /* Is it really necessary to flush per region ? Shouldn't we be able to
      still do that for the full canvas when doing partial update */
   if (!_re_wincheck(ob)) return;
   ob->drew = EINA_TRUE;
   glsym_evas_gl_common_context_flush(ob->gl_context);
}

void
evas_outbuf_flush(Outbuf *ob, Tilebuf_Rect *surface_damage, Tilebuf_Rect *buffer_damage EINA_UNUSED, Evas_Render_Mode render_mode)
{
   if (render_mode == EVAS_RENDER_MODE_ASYNC_INIT) goto end;

   if (!_re_wincheck(ob)) goto end;
   if (!ob->drew) goto end;

   ob->drew = EINA_FALSE;
   evas_outbuf_use(ob);
   glsym_evas_gl_common_context_done(ob->gl_context);

   if (!ob->vsync)
     {
        if (ob->info->info.vsync) eglSwapInterval(ob->egl.disp, 1);
        else eglSwapInterval(ob->egl.disp, 0);
        ob->vsync = 1;
     }

   /* if (ob->info->callback.pre_swap) */
   /*   ob->info->callback.pre_swap(ob->info->callback.data, ob->evas); */

   if ((glsym_eglSwapBuffersWithDamage) && (surface_damage) &&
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
             glsym_eglSwapBuffersWithDamage(ob->egl.disp, ob->egl.surface,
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
   glsym_evas_gl_preload_render_unlock(_evas_outbuf_make_current, ob);
}

Evas_Engine_GL_Context *
evas_outbuf_gl_context_get(Outbuf *ob)
{
   return ob->gl_context;
}

void *
evas_outbuf_egl_display_get(Outbuf *ob)
{
   return ob->egl.disp;
}

Context_3D *
evas_outbuf_gl_context_new(Outbuf *ob)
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
evas_outbuf_gl_context_free(Context_3D *ctx)
{
   eglDestroyContext(ctx->display, ctx->context);
   free(ctx);
}

void
evas_outbuf_gl_context_use(Context_3D *ctx)
{
   if (eglMakeCurrent(ctx->display, ctx->surface,
                      ctx->surface, ctx->context) == EGL_FALSE)
     ERR("eglMakeCurrent() failed.");
}
