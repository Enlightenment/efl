/* Import of EVAS_NATIVE_SURFACE_WL_DMABUF buffers through
 * EGL_EXT_image_dma_buf_import, for any GL engine that has an EGLDisplay.
 *
 * evas_gl_common_dmabuf_native_attach() installs the bind, unbind and free
 * callbacks of this file on the image, so an engine's own native callbacks
 * never see this surface type.
 */
#include "evas_gl_private.h"
#include "../software_generic/evas_native_common.h"

#ifdef GL_GLES

# include <EGL/eglext.h>

/* For EGL and DRM headers older than the extensions. The values are fixed
 * by the EGL registry and the kernel. */
# ifndef DRM_FORMAT_MOD_INVALID
#  define DRM_FORMAT_MOD_INVALID ((1ULL << 56) - 1)
# endif
# ifndef EGL_DMA_BUF_PLANE3_FD_EXT
#  define EGL_DMA_BUF_PLANE3_FD_EXT 0x3440
# endif
# ifndef EGL_DMA_BUF_PLANE3_OFFSET_EXT
#  define EGL_DMA_BUF_PLANE3_OFFSET_EXT 0x3441
# endif
# ifndef EGL_DMA_BUF_PLANE3_PITCH_EXT
#  define EGL_DMA_BUF_PLANE3_PITCH_EXT 0x3442
# endif
# ifndef EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT
#  define EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT 0x3443
# endif
# ifndef EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT
#  define EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT 0x3444
# endif
# ifndef EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT
#  define EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT 0x3445
# endif
# ifndef EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT
#  define EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT 0x3446
# endif
# ifndef EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT
#  define EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT 0x3447
# endif
# ifndef EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT
#  define EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT 0x3448
# endif
# ifndef EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT
#  define EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT 0x3449
# endif
# ifndef EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT
#  define EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT 0x344A
# endif

# define DMABUF_FOURCC(a, b, c, d) \
   ((uint32_t)(a) | ((uint32_t)(b) << 8) | ((uint32_t)(c) << 16) | ((uint32_t)(d) << 24))

/* The YUV formats of drm_fourcc.h. An EGLImage of one is converted to RGB
 * only when it is sampled through GL_TEXTURE_EXTERNAL_OES: bound to
 * GL_TEXTURE_2D, Mesa gives the bare luma plane in red. A driver that lists
 * no modifier for a format (AMD GFX8 and older, for one) cannot say that the
 * format is external only, so the format has to tell. */
static const uint32_t _dmabuf_yuv_formats[] =
{
   DMABUF_FOURCC('Y', 'U', 'Y', 'V'), DMABUF_FOURCC('Y', 'V', 'Y', 'U'),
   DMABUF_FOURCC('U', 'Y', 'V', 'Y'), DMABUF_FOURCC('V', 'Y', 'U', 'Y'),
   DMABUF_FOURCC('A', 'Y', 'U', 'V'), DMABUF_FOURCC('X', 'Y', 'U', 'V'),
   DMABUF_FOURCC('V', 'U', 'Y', '4'), DMABUF_FOURCC('Y', '2', '1', '0'),
   DMABUF_FOURCC('Y', '2', '1', '2'), DMABUF_FOURCC('Y', '2', '1', '6'),
   DMABUF_FOURCC('Y', '4', '1', '0'), DMABUF_FOURCC('Y', '4', '1', '2'),
   DMABUF_FOURCC('Y', '4', '1', '6'), DMABUF_FOURCC('X', 'V', '3', '0'),
   DMABUF_FOURCC('X', 'V', '3', '6'), DMABUF_FOURCC('X', 'V', '4', '8'),
   DMABUF_FOURCC('N', 'V', '1', '2'), DMABUF_FOURCC('N', 'V', '2', '1'),
   DMABUF_FOURCC('N', 'V', '1', '6'), DMABUF_FOURCC('N', 'V', '6', '1'),
   DMABUF_FOURCC('N', 'V', '2', '4'), DMABUF_FOURCC('N', 'V', '4', '2'),
   DMABUF_FOURCC('N', 'V', '1', '5'), DMABUF_FOURCC('N', 'V', '2', '0'),
   DMABUF_FOURCC('N', 'V', '3', '0'), DMABUF_FOURCC('P', '2', '1', '0'),
   DMABUF_FOURCC('P', '0', '1', '0'), DMABUF_FOURCC('P', '0', '1', '2'),
   DMABUF_FOURCC('P', '0', '1', '6'), DMABUF_FOURCC('P', '0', '3', '0'),
   DMABUF_FOURCC('Q', '4', '1', '0'), DMABUF_FOURCC('Q', '4', '0', '1'),
   DMABUF_FOURCC('Y', 'U', 'V', '9'), DMABUF_FOURCC('Y', 'V', 'U', '9'),
   DMABUF_FOURCC('Y', 'U', '1', '1'), DMABUF_FOURCC('Y', 'V', '1', '1'),
   DMABUF_FOURCC('Y', 'U', '1', '2'), DMABUF_FOURCC('Y', 'V', '1', '2'),
   DMABUF_FOURCC('Y', 'U', '1', '6'), DMABUF_FOURCC('Y', 'V', '1', '6'),
   DMABUF_FOURCC('Y', 'U', '2', '4'), DMABUF_FOURCC('Y', 'V', '2', '4'),
};

static Eina_Bool
_dmabuf_format_is_yuv(uint32_t format)
{
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(_dmabuf_yuv_formats); i++)
     if (_dmabuf_yuv_formats[i] == format) return EINA_TRUE;
   return EINA_FALSE;
}

/* What the driver supports is a property of the EGLDisplay, so the answer
 * is cached for the display it was asked about. */
static EGLDisplay _dmabuf_disp = NULL;
static Eina_Bool _dmabuf_probed = EINA_FALSE;
static Eina_Bool _dmabuf_have_import = EINA_FALSE;
static Eina_Bool _dmabuf_modifiers = EINA_FALSE;

static Eina_Bool
_dmabuf_probe(EGLDisplay disp)
{
   const char *exts;

   if ((_dmabuf_probed) && (_dmabuf_disp == disp)) return _dmabuf_have_import;

   _dmabuf_disp = disp;
   _dmabuf_probed = EINA_TRUE;
   _dmabuf_have_import = EINA_FALSE;
   _dmabuf_modifiers = EINA_FALSE;

   exts = eglQueryString(disp, EGL_EXTENSIONS);
   if (!exts) return EINA_FALSE;

   _dmabuf_have_import =
     evas_gl_extension_string_check(exts, "EGL_EXT_image_dma_buf_import");
   _dmabuf_modifiers =
     evas_gl_extension_string_check(exts,
                                    "EGL_EXT_image_dma_buf_import_modifiers");

   return _dmabuf_have_import;
}

/* Code from weston's gl-renderer, by way of the gl_drm engine. */
static void *
_dmabuf_import_attempt(EGLDisplay disp, struct dmabuf_attributes *attr,
                       Eina_Bool with_modifier)
{
   static const EGLint fd_attr[4] =
     { EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE1_FD_EXT,
       EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE3_FD_EXT };
   static const EGLint off_attr[4] =
     { EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT,
       EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT };
   static const EGLint pitch_attr[4] =
     { EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT,
       EGL_DMA_BUF_PLANE2_PITCH_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT };
   static const EGLint mod_lo_attr[4] =
     { EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT,
       EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT };
   static const EGLint mod_hi_attr[4] =
     { EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT,
       EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT };
   EGLAttrib attribs[6 + (4 * 10) + 1];
   Eina_Bool has_modifier = EINA_FALSE;
   int atti = 0, i;

   /* A driver without EGL_EXT_image_dma_buf_import_modifiers rejects the
    * whole import with EGL_BAD_ATTRIBUTE when it is given modifiers, which
    * shows as a black window. Let it guess the layout instead. */
   if ((with_modifier) && (_dmabuf_modifiers) &&
       (attr->modifier[0] != DRM_FORMAT_MOD_INVALID))
     has_modifier = EINA_TRUE;

   attribs[atti++] = EGL_WIDTH;
   attribs[atti++] = attr->width;
   attribs[atti++] = EGL_HEIGHT;
   attribs[atti++] = attr->height;
   attribs[atti++] = EGL_LINUX_DRM_FOURCC_EXT;
   attribs[atti++] = attr->format;

   for (i = 0; (i < attr->n_planes) && (i < 4); i++)
     {
        attribs[atti++] = fd_attr[i];
        attribs[atti++] = attr->fd[i];
        attribs[atti++] = off_attr[i];
        attribs[atti++] = attr->offset[i];
        attribs[atti++] = pitch_attr[i];
        attribs[atti++] = attr->stride[i];
        if (has_modifier)
          {
             attribs[atti++] = mod_lo_attr[i];
             attribs[atti++] = attr->modifier[i] & 0xFFFFFFFF;
             attribs[atti++] = mod_hi_attr[i];
             attribs[atti++] = attr->modifier[i] >> 32;
          }
     }

   attribs[atti++] = EGL_NONE;

   /* This requires the Mesa commit in
    * Mesa 10.3 (08264e5dad4df448e7718e782ad9077902089a07) or
    * Mesa 10.2.7 (55d28925e6109a4afd61f109e845a8a51bd17652).
    * Otherwise Mesa closes the fd behind our back and re-importing
    * will fail.
    * https://bugs.freedesktop.org/show_bug.cgi?id=76188
    */
   return evas_gl_common_eglCreateImage(disp, EGL_NO_CONTEXT,
                                        EGL_LINUX_DMA_BUF_EXT, NULL, attribs);
}

static void *
_dmabuf_import(EGLDisplay disp, struct dmabuf_attributes *attr)
{
   void *img;

   if (!attr) return NULL;
   if (attr->version != EVAS_DMABUF_ATTRIBUTE_VERSION) return NULL;
   if (!_dmabuf_probe(disp)) return NULL;

   img = _dmabuf_import_attempt(disp, attr, EINA_TRUE);
   if (img) return img;

   /* A driver can advertise import_modifiers and still refuse a given
    * modifier. */
   if ((_dmabuf_modifiers) && (attr->modifier[0] != DRM_FORMAT_MOD_INVALID))
     {
        DBG("dmabuf import with modifier %#" PRIx64 " failed (%#x), "
            "retrying without", attr->modifier[0], eglGetError());
        img = _dmabuf_import_attempt(disp, attr, EINA_FALSE);
     }

   return img;
}

static void
_dmabuf_native_bind_cb(void *image)
{
   Evas_GL_Image *im = image;
   Native *n;

   if (!im) return;
   if (!(n = im->native.data)) return;

   /* Must re-import every time for coherency. */
   if (n->ns_data.wl_surface_dmabuf.image)
     evas_gl_common_eglDestroyImage(im->native.disp,
                                    n->ns_data.wl_surface_dmabuf.image);
   n->ns_data.wl_surface_dmabuf.image =
     _dmabuf_import(im->native.disp, &n->ns_data.wl_surface_dmabuf.attr);
   if (!n->ns_data.wl_surface_dmabuf.image)
     {
        im->native.invalid = EINA_TRUE;
        return;
     }
   im->native.invalid = EINA_FALSE;
   if (secsym_glEGLImageTargetTexture2DOES)
     secsym_glEGLImageTargetTexture2DOES(im->native.target,
                                         n->ns_data.wl_surface_dmabuf.image);
}

static void
_dmabuf_native_unbind_cb(void *image)
{
   Evas_GL_Image *im = image;
   Native *n;

   if (!im) return;
   if (!(n = im->native.data)) return;

   if (n->ns_data.wl_surface_dmabuf.image)
     {
        evas_gl_common_eglDestroyImage(im->native.disp,
                                       n->ns_data.wl_surface_dmabuf.image);
        n->ns_data.wl_surface_dmabuf.image = NULL;
     }
}

static void
_dmabuf_native_free_cb(void *image)
{
   Evas_GL_Image *im = image;
   Native *n;

   if (!im) return;
   if (!(n = im->native.data)) return;

   if (n->ns_data.wl_surface_dmabuf.image)
     {
        evas_gl_common_eglDestroyImage(im->native.disp,
                                       n->ns_data.wl_surface_dmabuf.image);
        GLERRV("eglDestroyImage() failed.");
        n->ns_data.wl_surface_dmabuf.image = NULL;
     }
   im->native.data = NULL;
   im->native.func.bind = NULL;
   im->native.func.unbind = NULL;
   im->native.func.free = NULL;
   free(n);
}

/* A surface with attributes but no wl_resource asks whether such a buffer
 * can be imported: Enlightenment's e_pixmap_dmabuf_test() does it before it
 * accepts a buffer from a client. Import it, drop it, and answer with an
 * image of the right size. */
EMODAPI Evas_GL_Image *
evas_gl_common_dmabuf_test_image_new(Evas_Engine_GL_Context *gc,
                                     const Evas_Native_Surface *ns,
                                     EGLDisplay disp)
{
   struct dmabuf_attributes *attr;
   void *img;

   if ((!gc) || (!ns)) return NULL;
   attr = ns->data.wl_dmabuf.attr;
   if (!attr) return NULL;

   img = _dmabuf_import(disp, attr);
   if (!img) return NULL;
   evas_gl_common_eglDestroyImage(disp, img);

   return evas_gl_common_image_new_from_data(gc, attr->width, attr->height,
                                             NULL, 1, EVAS_COLORSPACE_ARGB8888);
}

/* Returns im when it already holds this very surface, NULL when it needs a
 * new attach. Images are not shared by wl_buffer address: an image can
 * outlive its wl_buffer, and the next one is often allocated at the same
 * address. */
EMODAPI Evas_GL_Image *
evas_gl_common_dmabuf_native_lookup(Evas_Engine_GL_Context *gc, Evas_GL_Image *im,
                                    const Evas_Native_Surface *ns)
{
   struct dmabuf_attributes *attr;
   Native *n;

   if ((!gc) || (!im) || (!ns)) return NULL;
   if (im->native.func.free != _dmabuf_native_free_cb) return NULL;
   n = im->native.data;
   attr = ns->data.wl_dmabuf.attr;
   if ((!n) || (!attr)) return NULL;

   if (n->ns.data.wl_dmabuf.resource != ns->data.wl_dmabuf.resource)
     return NULL;
   if ((n->ns.data.wl_dmabuf.scanout.handler !=
        ns->data.wl_dmabuf.scanout.handler) ||
       (n->ns.data.wl_dmabuf.scanout.data != ns->data.wl_dmabuf.scanout.data))
     return NULL;
   if (memcmp(&n->ns_data.wl_surface_dmabuf.attr, attr, sizeof(*attr)))
     return NULL;

   return im;
}

/* Returns EINA_FALSE, leaving im untouched, when the attributes cannot be
 * used. The GL context of gc must be current. */
EMODAPI Eina_Bool
evas_gl_common_dmabuf_native_attach(Evas_Engine_GL_Context *gc, Evas_GL_Image *im,
                                    const Evas_Native_Surface *ns,
                                    EGLDisplay disp)
{
   struct dmabuf_attributes *attr;
   GLenum target = GL_TEXTURE_2D;
   Native *n;

   if ((!gc) || (!im) || (!ns)) return EINA_FALSE;
   attr = ns->data.wl_dmabuf.attr;
   if (!attr) return EINA_FALSE;
   if (attr->version != EVAS_DMABUF_ATTRIBUTE_VERSION) return EINA_FALSE;
   if (_dmabuf_format_is_yuv(attr->format))
     {
        if (!evas_gl_extension_string_check((const char *)glGetString(GL_EXTENSIONS),
                                            "GL_OES_EGL_image_external"))
          {
             ERR("no GL_OES_EGL_image_external, cannot draw a %.4s dmabuf",
                 (const char *)&attr->format);
             return EINA_FALSE;
          }
        target = GL_TEXTURE_EXTERNAL_OES;
     }

   n = calloc(1, sizeof(Native));
   if (!n) return EINA_FALSE;

   memcpy(&n->ns, ns, sizeof(Evas_Native_Surface));
   memcpy(&n->ns_data.wl_surface_dmabuf.attr, attr, sizeof(*attr));
   n->ns_data.wl_surface_dmabuf.resource = ns->data.wl_dmabuf.resource;

   im->native.yinvert = 1;
   im->native.loose = 0;
   im->native.disp = disp;
   im->native.shared = gc->shared;
   im->native.data = n;
   im->native.func.bind = _dmabuf_native_bind_cb;
   im->native.func.unbind = _dmabuf_native_unbind_cb;
   im->native.func.free = _dmabuf_native_free_cb;
   im->native.target = target;
   im->native.mipmap = 0;

   evas_gl_common_image_native_enable(im);

   return EINA_TRUE;
}

#endif
