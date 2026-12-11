/* The gl_drm engine on the path of a canvas that owns a KMS output
 * (info.dev set), on a render node, with no KMS.
 *
 * The engine calls ecore_drm2 to make a framebuffer of each buffer it
 * draws, to flip it and to learn when the buffer is free again.  This file
 * defines those calls itself, with the names of the real ones: the test
 * executable exports them, so the engine module, which is loaded at run
 * time, binds to them before it binds to libecore_drm2.  What KMS would do
 * is then in the hands of the test: a flip completes when the test calls
 * _kms_flip_done(), as the page flip event does, and not before.  The slots
 * of a real output (current, pending, next), the reference each holds on a
 * framebuffer and the moments the real library tells the engine that a
 * framebuffer is released are those of ecore_drm2_fb.c.  A KMS that is slow
 * is a flip that is not completed yet.
 *
 * The fake sends the engine only RELEASE.  It models neither the references
 * of planes nor SCANOUT_ON, SCANOUT_OFF and DELETED, so a change of the
 * engine that depends on one of those is not covered here.
 *
 * Only the calls the device path makes are defined, and the device is a
 * pointer to nothing: a path that reaches for anything else of the device
 * crashes here instead of passing quietly.
 *
 * The executable exports these names, so they also catch the calls of the
 * software drm outbuf that evas_test_drm.c includes.  That test is made to
 * call none of them with anything but NULL (the engine it exercises has no
 * device); a NULL argument does here what the library does for it, which is
 * to return as the argument checks of the library do.  Any other handle
 * that is not one of this file's is a mistake and aborts.
 *
 * These tests need a render node the GPU driver can draw on and return
 * quietly, saying why, when there is none, when it cannot be opened or when
 * the engine refuses it (software GL is refused on purpose).
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

#ifdef __linux__
# include <linux/dma-buf.h>
#endif

#include <xf86drm.h>
#include <drm_fourcc.h>
#include <gbm.h>

#include <Evas.h>
#include <Ecore_Drm2.h>

#include "../../modules/evas/engines/gl_drm/Evas_Engine_GL_Drm.h"

#include "evas_suite.h"

#define DEVICE_CANVAS_W 128
#define DEVICE_CANVAS_H 96
#define FAKE_FB_MAX 64
/* Not in every drm_fourcc.h */
#ifndef DRM_FORMAT_MOD_LINEAR
# define DRM_FORMAT_MOD_LINEAR 0ULL
#endif
#ifndef DRM_FORMAT_MOD_INVALID
# define DRM_FORMAT_MOD_INVALID ((1ULL << 56) - 1)
#endif

#define ACCENT_W 16
#define ACCENT_H 8

#define RED 0x00ff0000u
#define GREEN 0x0000ff00u
#define BLUE 0x000000ffu
#define YELLOW 0x00ffff00u
#define MAGENTA 0x00ff00ffu

typedef struct _Fake_Fb Fake_Fb;

struct _Fake_Fb
{
   struct gbm_bo *bo;
   Ecore_Drm2_Fb_Status_Handler handler;
   void *handler_data;
   int ref;
   unsigned int stride;
   unsigned int released;
   Eina_Bool dead : 1;
   /* Gone, kept in the table until the end of the test so that a stale
    * pointer is caught instead of matching a new one */
   Eina_Bool freed : 1;
};

/* What the fake KMS has been asked and what it has answered */
static struct
{
   Fake_Fb *fbs[FAKE_FB_MAX];
   /* The slots of the output, each holding a reference */
   Fake_Fb *current;
   Fake_Fb *pending;
   Fake_Fb *next;
   int node_fd;
   unsigned int fb_count;
   /* Flips the kernel has taken and whose event the test has not delivered:
    * the events come in order, and whatever became of the pending slot */
   unsigned int kernel_flips;
   /* Flips the kernel refused */
   unsigned int flips_refused;
   /* Calls of ecore_drm2_fb_gbm_create() that fail, one after the other */
   unsigned int fb_create_failures;
   /* The hardware never finishes a flip, so that the kernel refuses the
    * next one while the event of the last is owed.  A working driver
    * finishes within a vblank, well inside the tries the real call makes,
    * and accepts it: this is for a case of its own. */
   Eina_Bool kernel_hung;
   /* Events that found no flip pending */
   unsigned int spurious_events;
   /* Calls of ecore_drm2_fb_flip() with a framebuffer */
   unsigned int flips;
   unsigned int flips_done;
   /* Flips that found one pending and went to the next slot */
   unsigned int flips_queued;
   /* Framebuffers the engine was told are released, and those among them
    * that left a slot to a release with panic */
   unsigned int releases;
   unsigned int panic_releases;
   unsigned int plane_assigns;
   unsigned int plane_fb_sets;
   /* What the engine asked of KMS and what KMS told it, in order: F and the
    * number of the framebuffer (in the order they were made) for a flip
    * taken with a framebuffer, R for a release, P for one with panic */
   char log[512];
   unsigned int log_len;
} _kms;

static char _fake_device;
static char _fake_output;
static char _fake_plane;

/* The calls of ecore_drm2 the device path of the engine makes, in the order
 * of evas_engine.c and evas_outbuf.c.  ecore_drm2_fb_dmabuf_import() and
 * ecore_drm2_plane_release() are for the import of a client buffer
 * (_eng_native_set() of a wl_surface dmabuf) and for the end of a scanout,
 * and nothing here drives either: they stay bound to the library, which
 * crashes on the dummy device. */

static Eina_Bool
_handle_is(const void *handle, const void *fake)
{
   if (!handle) return EINA_FALSE;
   if (handle != fake) abort();
   return EINA_TRUE;
}

static void
_kms_log(char what, const Fake_Fb *fb)
{
   unsigned int i;

   for (i = 0; i < FAKE_FB_MAX; i++)
     if (_kms.fbs[i] == fb) break;
   if (i == FAKE_FB_MAX) abort();
   /* The log has one digit for the number of a framebuffer */
   if (i >= 10) abort();
   if ((_kms.log_len + 3) >= sizeof(_kms.log)) abort();
   _kms.log[_kms.log_len++] = what;
   _kms.log[_kms.log_len++] = '0' + (i % 10);
   _kms.log[_kms.log_len] = '\0';
}

static Fake_Fb *
_fb_check(Ecore_Drm2_Fb *fb)
{
   unsigned int i;

   if (!fb) return NULL;
   for (i = 0; i < FAKE_FB_MAX; i++)
     if ((_kms.fbs[i] == (Fake_Fb *)fb) && (!_kms.fbs[i]->freed))
       return (Fake_Fb *)fb;
   abort();
}

EAPI int
ecore_drm2_device_fd_get(Ecore_Drm2_Device *device)
{
   if (!_handle_is(device, &_fake_device)) return -1;
   return _kms.node_fd;
}

EAPI Ecore_Drm2_Fb *
ecore_drm2_fb_gbm_create(Ecore_Drm2_Device *dev, int width EINA_UNUSED,
                         int height EINA_UNUSED, int depth EINA_UNUSED,
                         int bpp EINA_UNUSED, unsigned int format EINA_UNUSED,
                         unsigned int handle EINA_UNUSED,
                         unsigned int stride, void *bo)
{
   Fake_Fb *fb;
   unsigned int i;

   if (!_handle_is(dev, &_fake_device)) return NULL;
   if (_kms.fb_create_failures)
     {
        _kms.fb_create_failures--;
        return NULL;
     }
   for (i = 0; i < FAKE_FB_MAX; i++)
     if (!_kms.fbs[i]) break;
   if (i == FAKE_FB_MAX) return NULL;

   fb = calloc(1, sizeof(Fake_Fb));
   if (!fb) return NULL;
   fb->bo = bo;
   fb->ref = 1;
   fb->stride = stride;
   _kms.fbs[i] = fb;
   _kms.fb_count++;
   return (Ecore_Drm2_Fb *)fb;
}

EAPI void
ecore_drm2_fb_status_handler_set(Ecore_Drm2_Fb *fb,
                                 Ecore_Drm2_Fb_Status_Handler handler,
                                 void *data)
{
   Fake_Fb *f = _fb_check(fb);

   if (!f) return;
   f->handler = handler;
   f->handler_data = data;
}

EAPI void *
ecore_drm2_fb_bo_get(Ecore_Drm2_Fb *fb)
{
   Fake_Fb *f = _fb_check(fb);

   if ((!f) || (f->dead)) return NULL;
   return f->bo;
}

static void
_fb_deref(Fake_Fb *fb)
{
   fb->ref--;
   if (fb->ref) return;

   if (fb->handler)
     fb->handler((Ecore_Drm2_Fb *)fb, ECORE_DRM2_FB_STATUS_DELETED,
                 fb->handler_data);
   fb->freed = EINA_TRUE;
   _kms.fb_count--;
}

static void
_kms_fbs_free(void)
{
   unsigned int i;

   for (i = 0; i < FAKE_FB_MAX; i++)
     {
        free(_kms.fbs[i]);
        _kms.fbs[i] = NULL;
     }
}

/* Called when the buffer of a framebuffer is destroyed.  The framebuffer
 * stays where it is, in a slot of the output, until it leaves it. */
EAPI void
ecore_drm2_fb_discard(Ecore_Drm2_Fb *fb)
{
   Fake_Fb *f = _fb_check(fb);

   if (!f) return;
   f->dead = EINA_TRUE;
   _fb_deref(f);
}

EAPI Ecore_Drm2_Plane *
ecore_drm2_plane_assign(Ecore_Drm2_Output *output, Ecore_Drm2_Fb *fb,
                        int x EINA_UNUSED, int y EINA_UNUSED)
{
   if (!_handle_is(output, &_fake_output)) return NULL;
   _fb_check(fb);
   _kms.plane_assigns++;
   return (Ecore_Drm2_Plane *)&_fake_plane;
}

EAPI Eina_Bool
ecore_drm2_plane_fb_set(Ecore_Drm2_Plane *plane, Ecore_Drm2_Fb *fb)
{
   if (!_handle_is(plane, &_fake_plane)) return EINA_FALSE;
   _fb_check(fb);
   _kms.plane_fb_sets++;
   return EINA_TRUE;
}

/* _ecore_drm2_fb_buffer_release(): the slot lets go of its framebuffer,
 * and the engine is told that it is released when no other slot has it. */
static void
_slot_release(Fake_Fb **slot, Eina_Bool panic)
{
   Fake_Fb *fb = *slot;

   if (!fb) return;
   *slot = NULL;
   if ((fb->handler) && (fb != _kms.current) && (fb != _kms.pending) &&
       (fb != _kms.next))
     {
        _kms.releases++;
        if (panic) _kms.panic_releases++;
        _kms_log(panic ? 'P' : 'R', fb);
        fb->released++;
        fb->handler((Ecore_Drm2_Fb *)fb, ECORE_DRM2_FB_STATUS_RELEASE,
                    fb->handler_data);
     }
   _fb_deref(fb);
}

/* The flip of the real library.  A flip asked while one is pending waits in
 * the next slot, and a framebuffer already waiting there is given up for it.
 * With no framebuffer it flips what waits, or ticks.  With no framebuffer on
 * screen, or one of another stride, the framebuffer is set on the CRTC
 * first, which puts it on screen, and waits for the flip in flight to be
 * done in the hardware.  The page flip that follows is taken: the real call
 * tries again for 500 times, about 50 ms, which is more than the vblank a
 * working driver needs to be done with the last one, whether the event of
 * it was read or not.  With kernel_hung it is refused every time, and the
 * framebuffer is given back, or stays on screen if that is where the set
 * put it.  The events are the test's to deliver, one per flip taken. */
EAPI int
ecore_drm2_fb_flip(Ecore_Drm2_Fb *fb, Ecore_Drm2_Output *output)
{
   Fake_Fb *f = _fb_check(fb);

   if (!_handle_is(output, &_fake_output)) return -1;

   if (f) _kms.flips++;
   if (f) _kms_log('F', f);
   if (f && (f == _kms.next)) f = NULL;
   if (f) f->ref++;

   if (_kms.pending)
     {
        if (!f) return 0;
        _slot_release(&_kms.next, EINA_FALSE);
        _kms.next = f;
        _kms.flips_queued++;
        return 0;
     }
   if (!f)
     {
        f = _kms.next;
        _kms.next = NULL;
     }
   if ((!f) && (_kms.current))
     {
        f = _kms.current;
        f->ref++;
     }
   _slot_release(&_kms.next, EINA_FALSE);
   if (!f) return -1;

   if ((!_kms.current) || (_kms.current->stride != f->stride))
     {
        _slot_release(&_kms.current, EINA_FALSE);
        _kms.current = f;
        f->ref++;
        _kms.next = NULL;
     }

   if ((_kms.kernel_hung) && (_kms.kernel_flips))
     {
        _kms.flips_refused++;
        if (f == _kms.current) _fb_deref(f);
        else _slot_release(&f, EINA_FALSE);
        return -1;
     }
   _kms.kernel_flips++;
   _kms.pending = f;
   return 0;
}

/* The real one: the framebuffer waiting in the next slot goes first, with
 * panic the one on screen and then the one pending.  Nothing else is ever
 * given back by it. */
EAPI Eina_Bool
ecore_drm2_fb_release(Ecore_Drm2_Output *output, Eina_Bool panic)
{
   if (!_handle_is(output, &_fake_output)) return EINA_FALSE;

   if (_kms.next)
     {
        _slot_release(&_kms.next, EINA_FALSE);
        return EINA_TRUE;
     }
   if (!panic) return EINA_FALSE;

   if (_kms.current)
     {
        _slot_release(&_kms.current, EINA_TRUE);
        return EINA_TRUE;
     }
   if (_kms.pending)
     {
        _slot_release(&_kms.pending, EINA_TRUE);
        return EINA_TRUE;
     }
   return EINA_FALSE;
}

/* The page flip event, as _cb_pageflip() of ecore_evas handles it: the
 * framebuffer that was on screen is released by itself, between renders.
 * The event of a flip whose pending slot was emptied meanwhile still comes,
 * and finds nothing pending.  What waits in the next slot goes on to be
 * flipped at once when the canvas is not ticking.  When it is, which is how
 * it is while it animates, it is left for the render that follows, or for
 * _kms_evas_changed(). */
static Eina_Bool
_kms_flip_done(Eina_Bool ticking)
{
   Eina_Bool more;

   if (!_kms.kernel_flips) return EINA_FALSE;
   _kms.kernel_flips--;

   if (!_kms.pending)
     {
        _kms.spurious_events++;
        more = !!_kms.next;
     }
   else
     {
        if (_kms.current == _kms.pending)
          {
             _fb_deref(_kms.current);
             _kms.current = NULL;
          }
        _slot_release(&_kms.current, EINA_FALSE);
        _kms.current = _kms.pending;
        _kms.pending = NULL;
        _kms.flips_done++;
        more = !!_kms.next;
     }
   if ((!ticking) && more)
     ecore_drm2_fb_flip(NULL, (Ecore_Drm2_Output *)&_fake_output);
   return EINA_TRUE;
}

/* _drm_evas_changed() of ecore_evas, for a canvas that ticks and has
 * nothing drawn: what waits is flipped if no flip is pending. */
static void
_kms_evas_changed(void)
{
   if (!_kms.pending)
     ecore_drm2_fb_flip(NULL, (Ecore_Drm2_Output *)&_fake_output);
}

static void
_kms_reset(int node_fd)
{
   memset(&_kms, 0, sizeof(_kms));
   _kms.node_fd = node_fd;
}

/* The output goes away with its canvas: what it held is let go, with no
 * word to the engine, which is gone too. */
static void
_kms_output_drop(void)
{
   Fake_Fb **slots[] = { &_kms.current, &_kms.pending, &_kms.next };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(slots); i++)
     {
        Fake_Fb *fb = *slots[i];

        *slots[i] = NULL;
        if (fb)
          {
             fb->handler = NULL;
             _fb_deref(fb);
          }
     }
}

typedef struct _Device_Canvas Device_Canvas;

struct _Device_Canvas
{
   Evas *evas;
   Evas_Engine_Info_GL_Drm *info;
   Evas_Object *background;
   Evas_Object *accent;
   unsigned int warnings;
   int w, h;
   int fd;
};

static void
_log_count_cb(const Eina_Log_Domain *domain, Eina_Log_Level level,
              const char *file, const char *fnc, int line, const char *fmt,
              void *data, va_list args)
{
   Device_Canvas *c = data;

   if ((level <= EINA_LOG_LEVEL_WARN) && (domain) && (domain->name) &&
       (!strcmp(domain->name, "evas-gl-drm")))
     c->warnings++;
   eina_log_print_cb_stderr(domain, level, file, fnc, line, fmt, NULL, args);
}

static Eina_Bool
_device_canvas_open_on(Device_Canvas *c, int fd)
{
   int method;

   method = evas_render_method_lookup("gl_drm");
   if (!method)
     {
        fprintf(stderr, "gl_drm device: skipped, the engine is not available\n");
        return EINA_FALSE;
     }

   _kms_reset(fd);
   c->fd = fd;
   c->evas = evas_new();
   c->w = DEVICE_CANVAS_W;
   c->h = DEVICE_CANVAS_H;
   evas_output_size_set(c->evas, c->w, c->h);
   evas_output_viewport_set(c->evas, 0, 0, c->w, c->h);
   evas_output_method_set(c->evas, method);
   c->info = (Evas_Engine_Info_GL_Drm *)evas_engine_info_get(c->evas);
   if (!c->info)
     {
        evas_free(c->evas);
        c->evas = NULL;
        return EINA_FALSE;
     }

   c->info->info.dev = (Ecore_Drm2_Device *)&_fake_device;
   c->info->info.output = (Ecore_Drm2_Output *)&_fake_output;
   c->info->info.format = DRM_FORMAT_XRGB8888;
   c->info->info.depth = 24;
   c->info->info.bpp = 32;
   /* As the canvas of ecore_evas makes it */
   c->info->info.vsync = EINA_TRUE;
   if (!evas_engine_info_set(c->evas, (Evas_Engine_Info *)c->info))
     {
        evas_free(c->evas);
        c->evas = NULL;
        return EINA_FALSE;
     }

   c->background = evas_object_rectangle_add(c->evas);
   evas_object_move(c->background, 0, 0);
   evas_object_resize(c->background, c->w, c->h);
   evas_object_show(c->background);
   c->accent = evas_object_rectangle_add(c->evas);
   evas_object_move(c->accent, 0, 0);
   evas_object_resize(c->accent, ACCENT_W, ACCENT_H);
   evas_object_show(c->accent);
   return EINA_TRUE;
}

/* Walks the render nodes until the engine accepts one.  A node is never
 * opened through its card: the engine gets a render node as the fd of the
 * device. */
static Device_Canvas *
_device_canvas_new(void)
{
   Device_Canvas *c;
   drmDevicePtr devices[16];
   int count, i;

   c = calloc(1, sizeof(Device_Canvas));
   ck_assert_ptr_nonnull(c);
   unsetenv("EVAS_GL_PARTIAL_DISABLE");
   unsetenv("EVAS_GL_SWAP_MODE");
   eina_log_domain_level_set("evas-gl-drm", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, c);

   count = drmGetDevices2(0, devices, 16);
   if (count <= 0)
     {
        fprintf(stderr, "gl_drm device: skipped, no DRM device\n");
        goto skip;
     }

   for (i = 0; i < count; i++)
     {
        int fd;

        if (!(devices[i]->available_nodes & (1 << DRM_NODE_RENDER))) continue;

        fd = open(devices[i]->nodes[DRM_NODE_RENDER], O_RDWR | O_CLOEXEC);
        if (fd < 0)
          {
             fprintf(stderr, "gl_drm device: %s: %s\n",
                     devices[i]->nodes[DRM_NODE_RENDER], strerror(errno));
             continue;
          }

        if (_device_canvas_open_on(c, fd))
          {
             c->warnings = 0;
             drmFreeDevices(devices, count);
             return c;
          }
        fprintf(stderr, "gl_drm device: %s: the engine refuses it\n",
                devices[i]->nodes[DRM_NODE_RENDER]);
        close(fd);
     }
   drmFreeDevices(devices, count);
   fprintf(stderr, "gl_drm device: skipped, no render node to draw on\n");

skip:
   eina_log_print_cb_set(NULL, NULL);
   free(c);
   return NULL;
}

static void
_device_canvas_free(Device_Canvas *c)
{
   evas_free(c->evas);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_uint_eq(c->warnings, 0);
   _kms_output_drop();
   ck_assert_uint_eq(_kms.fb_count, 0);
   _kms_fbs_free();
   close(c->fd);
   free(c);
}

/* The background and the accent in its top left corner: with the two
 * colours different, the rows run top to bottom and the positions are
 * right, or the check below says otherwise. */
static void
_scene_colors_set(Device_Canvas *c, unsigned int bg, unsigned int accent)
{
   evas_object_color_set(c->background, (bg >> 16) & 0xff, (bg >> 8) & 0xff,
                         bg & 0xff, 255);
   evas_object_color_set(c->accent, (accent >> 16) & 0xff, (accent >> 8) & 0xff,
                         accent & 0xff, 255);
}

static void
_canvas_resize(Device_Canvas *c, int w, int h)
{
   c->w = w;
   c->h = h;
   evas_output_size_set(c->evas, w, h);
   evas_output_viewport_set(c->evas, 0, 0, w, h);
   evas_object_resize(c->background, w, h);
}

/* gbm older than Mesa 21.3 has no modifiers: nothing is known linear there */
static Eina_Bool
_bo_is_linear(struct gbm_bo *bo)
{
   uint64_t (*modifier_get)(struct gbm_bo *bo);

   modifier_get = dlsym(RTLD_DEFAULT, "gbm_bo_get_modifier");
   return (modifier_get) && (modifier_get(bo) == DRM_FORMAT_MOD_LINEAR);
}

/* Set when a buffer could not be read, and said once */
static Eina_Bool _readback_unavailable;

/* The pixel x, y of a buffer the engine drew, as 0xRRGGBB, through the
 * mapping of the driver, which untiles what the GPU drew.  A driver that
 * cannot map is read through its dmabuf, when the buffer is linear: no
 * pixel is given for a layout that cannot be read. */
static Eina_Bool
_bo_pixel_get(struct gbm_bo *bo, int x, int y, uint32_t *pixel)
{
   uint32_t stride = 0;
   void *map_data = NULL;
   uint32_t *map;

   map = gbm_bo_map(bo, 0, 0, gbm_bo_get_width(bo), gbm_bo_get_height(bo),
                    GBM_BO_TRANSFER_READ, &stride, &map_data);
   if (map)
     {
        *pixel = map[(y * (stride / 4)) + x] & 0x00ffffff;
        gbm_bo_unmap(bo, map_data);
        return EINA_TRUE;
     }

#ifdef __linux__
   if (_bo_is_linear(bo))
     {
        struct dma_buf_sync sync = { 0 };
        size_t size;
        int fd;

        stride = gbm_bo_get_stride(bo);
        size = (size_t)stride * gbm_bo_get_height(bo);
        fd = gbm_bo_get_fd(bo);
        ck_assert_int_ge(fd, 0);
        map = mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0);
        ck_assert_ptr_ne(map, MAP_FAILED);
        sync.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ;
        ck_assert_int_eq(ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync), 0);
        *pixel = map[(y * (stride / 4)) + x] & 0x00ffffff;
        sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
        ck_assert_int_eq(ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync), 0);
        munmap(map, size);
        close(fd);
        return EINA_TRUE;
     }
#endif
   if (!_readback_unavailable)
     fprintf(stderr, "gl_drm device: the pixels are not checked, the buffer "
             "cannot be mapped and is not linear\n");
   _readback_unavailable = EINA_TRUE;
   return EINA_FALSE;
}

/* The newest buffer the engine flipped: it waits in the next slot when a
 * flip is pending, is the pending one otherwise, and is the one on screen
 * when the flip was refused after it was set on the CRTC. */
static struct gbm_bo *
_kms_newest_bo(void)
{
   Fake_Fb *fb = _kms.next ? _kms.next : _kms.pending;

   if (!fb) fb = _kms.current;
   ck_assert_ptr_nonnull(fb);
   return fb->bo;
}

static void
_pixel_check(struct gbm_bo *bo, int x, int y, unsigned int rgb)
{
   uint32_t got;

   if (!_bo_pixel_get(bo, x, y, &got)) return;
   ck_assert_msg(got == rgb, "pixel %d,%d is %06x, expected %06x",
                 x, y, got, rgb);
}

static void
_newest_is_drawn(const Device_Canvas *c, unsigned int bg, unsigned int accent)
{
   struct gbm_bo *bo = _kms_newest_bo();

   ck_assert_int_eq(gbm_bo_get_width(bo), c->w);
   ck_assert_int_eq(gbm_bo_get_height(bo), c->h);
   ck_assert_uint_eq(gbm_bo_get_format(bo), GBM_FORMAT_XRGB8888);

   _pixel_check(bo, 0, 0, accent);
   _pixel_check(bo, ACCENT_W - 1, ACCENT_H - 1, accent);
   _pixel_check(bo, ACCENT_W, 0, bg);
   _pixel_check(bo, 0, ACCENT_H, bg);
   _pixel_check(bo, 0, c->h - 1, bg);
   _pixel_check(bo, c->w - 1, 0, bg);
   _pixel_check(bo, c->w - 1, c->h - 1, bg);
}

/* More colours than the surface has buffers, so that a buffer used again
 * after a whole turn of them does not hold the colour it is to be drawn */
static const unsigned int _colors[] = { RED, GREEN, BLUE, YELLOW, MAGENTA };

#define COLOR(i) _colors[(i) % EINA_C_ARRAY_LENGTH(_colors)]

/* Frames of known content go through the device path: each one is drawn
 * into a buffer of the gbm surface, handed to the fake KMS as a
 * framebuffer with a flip, and is read back before the flip completes.  The
 * flip event releases the buffer that was on screen, between two renders,
 * so that the surface does not run out however many frames are drawn. */
EFL_START_TEST(evas_test_gl_drm_device_frames_drawn)
{
   static const unsigned int frames = 12;
   Device_Canvas *c = _device_canvas_new();
   unsigned int i;

   if (!c) return;

   for (i = 0; i < frames; i++)
     {
        _scene_colors_set(c, COLOR(i), COLOR(i + 1));
        evas_render(c->evas);

        ck_assert_uint_eq(_kms.flips, i + 1);
        ck_assert_ptr_nonnull(_kms.pending);
        ck_assert_ptr_null(_kms.next);
        _newest_is_drawn(c, COLOR(i), COLOR(i + 1));
        /* Nothing leaves the screen before the next flip completes */
        ck_assert_uint_eq(_kms.releases, i ? i - 1 : 0);

        ck_assert(_kms_flip_done(EINA_FALSE));
        /* The event releases the one that was on screen, with no render */
        ck_assert_uint_eq(_kms.releases, i);
     }

   /* The first flip assigns the plane, the next ones only change what it shows */
   ck_assert_uint_eq(_kms.plane_assigns, 1);
   ck_assert_uint_eq(_kms.plane_fb_sets, frames - 1);
   ck_assert_uint_eq(_kms.flips_queued, 0);
   ck_assert_uint_eq(_kms.panic_releases, 0);
   /* One on screen, one drawn in at most, and what the others hold */
   ck_assert_uint_le(_kms.fb_count, 4);
   ck_assert_uint_lt(_kms.fb_count, frames);

   _device_canvas_free(c);
}
EFL_END_TEST

/* A KMS that is slow is a flip that is not complete: the frames the engine
 * draws meanwhile wait in the next slot, and the framebuffer on its way to
 * the screen is not touched.  It is how a later test holds a buffer.
 *
 * The framebuffer that waits is given up in one of two ways: by the flip
 * that replaces it, and by ecore_drm2_fb_release() at the start of a render.
 * It is the second that frees the buffers here: the render empties the next
 * slot before the frame is swapped, so the flip never finds one in it. */
static void
_slow_kms(Eina_Bool ticking)
{
   static const unsigned int frames = 8;
   Device_Canvas *c = _device_canvas_new();
   Fake_Fb *first = NULL;
   unsigned int i;

   if (!c) return;

   for (i = 0; i < frames; i++)
     {
        _scene_colors_set(c, COLOR(i), COLOR(i + 1));
        evas_render(c->evas);

        if (!i) first = _kms.pending;
        ck_assert_ptr_eq(_kms.pending, first);
        ck_assert_uint_eq(_kms.flips, i + 1);
        ck_assert_uint_eq(_kms.flips_queued, i);
        /* Each frame after the second pushes the one before it out */
        ck_assert_uint_eq(_kms.releases, (i > 1) ? i - 1 : 0);
        _newest_is_drawn(c, COLOR(i), COLOR(i + 1));
     }
   ck_assert_uint_eq(first->released, 0);
   ck_assert_uint_eq(_kms.plane_assigns, 1);
   ck_assert_uint_eq(_kms.panic_releases, 0);

   /* The first flip completes: the first framebuffer is on screen, and
    * what waits goes on when the canvas does not tick */
   ck_assert(_kms_flip_done(ticking));
   ck_assert_uint_eq(first->released, 0);
   if (!ticking)
     {
        ck_assert_ptr_nonnull(_kms.pending);
        ck_assert_ptr_null(_kms.next);
        ck_assert(_kms_flip_done(ticking));
        ck_assert_uint_eq(first->released, 1);
     }
   else
     {
        Fake_Fb *waiting = _kms.next;
        unsigned int releases = _kms.releases;
        unsigned int waiting_released;

        /* The first one is on screen, nothing is pending, one waits */
        ck_assert_ptr_eq(_kms.current, first);
        ck_assert_ptr_null(_kms.pending);
        ck_assert_ptr_nonnull(waiting);
        waiting_released = waiting->released;

        /* A render that comes first gives it back, never shown */
        _scene_colors_set(c, BLUE, RED);
        evas_render(c->evas);
        ck_assert_uint_eq(waiting->released, waiting_released + 1);
        ck_assert_uint_eq(_kms.releases, releases + 1);
        /* The surface may draw the frame in the same buffer */
        ck_assert_ptr_ne(_kms.current, waiting);
        ck_assert_ptr_nonnull(_kms.pending);
        ck_assert_ptr_null(_kms.next);
        _newest_is_drawn(c, BLUE, RED);
        ck_assert(_kms_flip_done(ticking));
        ck_assert_uint_eq(first->released, 1);

        /* A frame that waits and nothing drawn after it: the tick flips it */
        _scene_colors_set(c, GREEN, YELLOW);
        evas_render(c->evas);
        _scene_colors_set(c, RED, GREEN);
        evas_render(c->evas);
        waiting = _kms.next;
        ck_assert_ptr_nonnull(waiting);
        ck_assert(_kms_flip_done(ticking));
        ck_assert_ptr_null(_kms.pending);
        _kms_evas_changed();
        ck_assert_ptr_eq(_kms.pending, waiting);
        ck_assert_ptr_null(_kms.next);
        _newest_is_drawn(c, RED, GREEN);
     }

   /* What is in flight lands, and a frame goes through as before */
   while (_kms.kernel_flips) _kms_flip_done(EINA_FALSE);
   _scene_colors_set(c, MAGENTA, RED);
   evas_render(c->evas);
   _newest_is_drawn(c, MAGENTA, RED);
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert_uint_eq(_kms.panic_releases, 0);

   _device_canvas_free(c);
}

EFL_START_TEST(evas_test_gl_drm_device_slow_kms)
{
   _slow_kms(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_device_slow_kms_ticking)
{
   _slow_kms(EINA_TRUE);
}
EFL_END_TEST

/* A resize takes back everything the output holds, with panic: the one on
 * screen and the pending one included, as the real call does.  The flip
 * that was pending is still owed its event.  The new frame C is set on the
 * CRTC, which waits for that flip, and its own flip is taken, so that C is
 * on screen and pending.  The events come in order and are one behind from
 * then on: the one owed to the old flip completes C, which stays on screen;
 * the one of C completes the next frame D, which releases C before D is
 * shown; the one of D finds nothing pending.  No buffer is released but the
 * ones panic took and C. */
EFL_START_TEST(evas_test_gl_drm_device_resize)
{
   Device_Canvas *c = _device_canvas_new();

   if (!c) return;

   _scene_colors_set(c, RED, GREEN);
   evas_render(c->evas);
   ck_assert(_kms_flip_done(EINA_FALSE));
   _scene_colors_set(c, GREEN, BLUE);
   evas_render(c->evas);
   ck_assert_uint_eq(_kms.panic_releases, 0);
   ck_assert_uint_eq(_kms.kernel_flips, 1);

   _canvas_resize(c, DEVICE_CANVAS_W + 32, DEVICE_CANVAS_H + 24);
   _scene_colors_set(c, BLUE, YELLOW);
   evas_render(c->evas);

   ck_assert_uint_eq(_kms.panic_releases, 2);
   ck_assert_uint_eq(_kms.releases, 2);
   ck_assert_uint_eq(_kms.flips, 3);
   ck_assert_uint_eq(_kms.flips_refused, 0);
   ck_assert_ptr_nonnull(_kms.current);
   ck_assert_ptr_eq(_kms.current, _kms.pending);
   ck_assert_uint_eq(_kms.kernel_flips, 2);
   _newest_is_drawn(c, BLUE, YELLOW);

   /* The event of the old flip: C is on screen */
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert_ptr_nonnull(_kms.current);
   ck_assert_ptr_null(_kms.pending);
   ck_assert_uint_eq(_kms.releases, 2);
   ck_assert_uint_eq(_kms.spurious_events, 0);

   _scene_colors_set(c, YELLOW, MAGENTA);
   evas_render(c->evas);
   ck_assert_ptr_nonnull(_kms.pending);
   ck_assert_ptr_ne(_kms.pending, _kms.current);
   _newest_is_drawn(c, YELLOW, MAGENTA);
   ck_assert_uint_eq(_kms.kernel_flips, 2);

   /* The event of C completes D, and C goes back */
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert_uint_eq(_kms.releases, 3);
   ck_assert_ptr_null(_kms.pending);
   ck_assert_uint_eq(_kms.spurious_events, 0);

   /* The event of D has no flip to complete */
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert_uint_eq(_kms.spurious_events, 1);
   ck_assert_uint_eq(_kms.releases, 3);
   ck_assert(!_kms_flip_done(EINA_FALSE));

   _device_canvas_free(c);
}
EFL_END_TEST

/* A kernel that never finishes the flip in flight refuses the next one,
 * after the CRTC was set to it: the frame is on screen with no flip
 * pending, and the next frame flips as usual. */
EFL_START_TEST(evas_test_gl_drm_device_resize_kernel_hung)
{
   Device_Canvas *c = _device_canvas_new();

   if (!c) return;

   _scene_colors_set(c, RED, GREEN);
   evas_render(c->evas);
   ck_assert(_kms_flip_done(EINA_FALSE));
   _scene_colors_set(c, GREEN, BLUE);
   evas_render(c->evas);

   _kms.kernel_hung = EINA_TRUE;
   _canvas_resize(c, DEVICE_CANVAS_W + 32, DEVICE_CANVAS_H + 24);
   _scene_colors_set(c, BLUE, YELLOW);
   evas_render(c->evas);

   ck_assert_uint_eq(_kms.flips_refused, 1);
   ck_assert_uint_eq(_kms.releases, 2);
   ck_assert_ptr_null(_kms.pending);
   ck_assert_ptr_nonnull(_kms.current);
   _newest_is_drawn(c, BLUE, YELLOW);

   /* The event owed to the old flip finds nothing pending */
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert_uint_eq(_kms.spurious_events, 1);
   _kms.kernel_hung = EINA_FALSE;
   _scene_colors_set(c, YELLOW, MAGENTA);
   evas_render(c->evas);
   ck_assert_ptr_nonnull(_kms.pending);
   _newest_is_drawn(c, YELLOW, MAGENTA);
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert_uint_eq(_kms.releases, 3);

   _device_canvas_free(c);
}
EFL_END_TEST

/* A canvas with no device beside the one of the device path: it draws on a
 * render node of its own descriptor, as the canvas of
 * ecore_evas_gl_drm_offscreen_new() does, and gets its frames from the
 * engine. */
typedef struct _Offscreen_Canvas Offscreen_Canvas;

struct _Offscreen_Canvas
{
   Evas *evas;
   Evas_Engine_Info_GL_Drm *info;
   Evas_Object *background;
   Evas_Engine_GL_Drm_Frame *frame;
   unsigned int frames;
   int w, h;
   int fd;
};

static void
_offscreen_frame_cb(void *data, Evas_Engine_GL_Drm_Frame *frame,
                    const Eina_Rectangle *damage EINA_UNUSED,
                    unsigned int damage_count EINA_UNUSED)
{
   Offscreen_Canvas *oc = data;

   if (oc->frame) oc->info->func.frame_release(oc->frame);
   oc->frame = frame;
   oc->frames++;
}

/* The node of the device canvas, opened again: a canvas of ecore_evas opens
 * the path of the node itself, so its descriptor is not the one of the
 * device. */
static int
_node_reopen(int fd)
{
   drmDevicePtr device;
   int again = -1;

   if (drmGetDevice2(fd, 0, &device)) return -1;
   if (device->available_nodes & (1 << DRM_NODE_RENDER))
     again = open(device->nodes[DRM_NODE_RENDER], O_RDWR | O_CLOEXEC);
   drmFreeDevice(&device);
   return again;
}

/* EINA_FALSE when the engine refuses the node, which is not an error of
 * this function: the caller says whether it was to be. */
static Eina_Bool
_offscreen_canvas_open_on(Offscreen_Canvas *oc, int fd)
{
   int method = evas_render_method_lookup("gl_drm");

   ck_assert_int_ne(method, 0);
   oc->fd = fd;
   oc->w = 64;
   oc->h = 48;
   oc->evas = evas_new();
   evas_output_size_set(oc->evas, oc->w, oc->h);
   evas_output_viewport_set(oc->evas, 0, 0, oc->w, oc->h);
   evas_output_method_set(oc->evas, method);
   oc->info = (Evas_Engine_Info_GL_Drm *)evas_engine_info_get(oc->evas);
   ck_assert_ptr_nonnull(oc->info);

   oc->info->info.dev = NULL;
   oc->info->info.fd = fd;
   oc->info->info.format = DRM_FORMAT_XRGB8888;
   oc->info->info.depth = 24;
   oc->info->info.bpp = 32;
   oc->info->frame.func = _offscreen_frame_cb;
   oc->info->frame.data = oc;
   if (!evas_engine_info_set(oc->evas, (Evas_Engine_Info *)oc->info))
     {
        evas_free(oc->evas);
        oc->evas = NULL;
        return EINA_FALSE;
     }

   oc->background = evas_object_rectangle_add(oc->evas);
   evas_object_move(oc->background, 0, 0);
   evas_object_resize(oc->background, oc->w, oc->h);
   evas_object_show(oc->background);
   return EINA_TRUE;
}

static void
_offscreen_canvas_free(Offscreen_Canvas *oc)
{
   if (oc->frame) oc->info->func.frame_release(oc->frame);
   evas_free(oc->evas);
   close(oc->fd);
   free(oc);
}

static void
_offscreen_color_set(Offscreen_Canvas *oc, unsigned int rgb)
{
   evas_object_color_set(oc->background, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff,
                         rgb & 0xff, 255);
}

/* Draws the colour and checks that the frame that comes holds it */
static void
_offscreen_draws(Offscreen_Canvas *oc, unsigned int rgb)
{
   unsigned int frames = oc->frames;
   uint32_t pixels[2] = { 0, 0 };

   _offscreen_color_set(oc, rgb);
   evas_render(oc->evas);
   ck_assert_uint_eq(oc->frames, frames + 1);
   ck_assert_ptr_nonnull(oc->frame);
   ck_assert(oc->info->func.frame_pixels_read(oc->frame, oc->w - 1, oc->h - 1,
                                              1, 1, pixels, sizeof(pixels)));
   ck_assert_msg((pixels[0] & 0x00ffffff) == rgb, "pixel is %08x, expected %06x",
                 pixels[0], rgb);
}

static Offscreen_Canvas *
_offscreen_canvas_beside(const Device_Canvas *c)
{
   Offscreen_Canvas *oc = calloc(1, sizeof(Offscreen_Canvas));
   int fd = _node_reopen(c->fd);

   ck_assert_ptr_nonnull(oc);
   ck_assert_int_ge(fd, 0);
   ck_assert_msg(_offscreen_canvas_open_on(oc, fd),
                 "the offscreen canvas of the node of the device is refused");
   return oc;
}

static void
_device_draws(Device_Canvas *c, unsigned int bg, unsigned int accent)
{
   _scene_colors_set(c, bg, accent);
   evas_render(c->evas);
   _newest_is_drawn(c, bg, accent);
   ck_assert(_kms_flip_done(EINA_FALSE));
}

/* Draws a canvas into a buffer of the node that the consumer made: the
 * target is of the offscreen canvas, and the device canvas goes on drawing
 * right before and after it. */
static void
_offscreen_renders_into(Offscreen_Canvas *oc, unsigned int rgb)
{
   Evas_Engine_GL_Drm_Dmabuf dmabuf;
   Evas_Engine_GL_Drm_Target *target;
   struct gbm_device *gbm;
   struct gbm_bo *bo;
   uint32_t pixel = 0;
   int i;

   gbm = gbm_create_device(oc->fd);
   ck_assert_ptr_nonnull(gbm);
   bo = gbm_bo_create(gbm, oc->w, oc->h, GBM_FORMAT_XRGB8888,
                      GBM_BO_USE_RENDERING | GBM_BO_USE_LINEAR);
   ck_assert_ptr_nonnull(bo);

   memset(&dmabuf, 0, sizeof(dmabuf));
   for (i = 0; i < 4; i++) dmabuf.fd[i] = -1;
   dmabuf.modifier = DRM_FORMAT_MOD_LINEAR;
   dmabuf.fd[0] = gbm_bo_get_fd(bo);
   ck_assert_int_ge(dmabuf.fd[0], 0);
   dmabuf.stride[0] = gbm_bo_get_stride(bo);
   dmabuf.format = DRM_FORMAT_XRGB8888;
   dmabuf.w = oc->w;
   dmabuf.h = oc->h;
   dmabuf.plane_count = 1;

   target = oc->info->func.target_new(oc->info, &dmabuf);
   close(dmabuf.fd[0]);
   if (!target)
     {
        fprintf(stderr, "gl_drm device: no render into a target, the context "
                "cannot import a dmabuf\n");
        goto done;
     }

   _offscreen_color_set(oc, rgb);
   evas_damage_rectangle_add(oc->evas, 0, 0, oc->w, oc->h);
   ck_assert(oc->info->func.target_render_begin(oc->info, target));
   evas_render(oc->evas);
   ck_assert(oc->info->func.target_render_end(oc->info));
   if (_bo_pixel_get(bo, oc->w - 1, oc->h - 1, &pixel))
     ck_assert_msg(pixel == rgb, "pixel of the target is %06x, expected %06x",
                   pixel, rgb);
   oc->info->func.target_free(target);

done:
   gbm_bo_destroy(bo);
   gbm_device_destroy(gbm);
}

/* The canvas of a node of the device's GPU is made while the device path
 * is up, draws known content, renders into a target, and neither it nor
 * the device canvas disturbs what the other draws. */
EFL_START_TEST(evas_test_gl_drm_device_offscreen_beside_device)
{
   Device_Canvas *c = _device_canvas_new();
   Offscreen_Canvas *oc;

   if (!c) return;

   _device_draws(c, RED, GREEN);
   oc = _offscreen_canvas_beside(c);

   _offscreen_draws(oc, BLUE);
   _device_draws(c, GREEN, BLUE);
   _offscreen_draws(oc, YELLOW);
   _offscreen_renders_into(oc, MAGENTA);
   _device_draws(c, BLUE, YELLOW);
   _offscreen_draws(oc, RED);

   _offscreen_canvas_free(oc);
   _device_draws(c, YELLOW, MAGENTA);
   _device_canvas_free(c);
}
EFL_END_TEST

/* Another render node is another GPU only if it is another DRM device */
static int
_other_gpu_node_open(int fd)
{
   drmDevicePtr own, devices[16];
   int count, i, other = -1;

   if (drmGetDevice2(fd, 0, &own)) return -1;
   count = drmGetDevices2(0, devices, 16);
   for (i = 0; i < count; i++)
     {
        if (!(devices[i]->available_nodes & (1 << DRM_NODE_RENDER))) continue;
        if (drmDevicesEqual(own, devices[i])) continue;
        other = open(devices[i]->nodes[DRM_NODE_RENDER], O_RDWR | O_CLOEXEC);
        if (other >= 0) break;
     }
   if (count > 0) drmFreeDevices(devices, count);
   drmFreeDevice(&own);
   return other;
}

/* The engine has one gbm device and one EGL display: a node of another
 * GPU is refused beside the device canvas, and the device canvas is not
 * disturbed by the refusal. */
EFL_START_TEST(evas_test_gl_drm_device_offscreen_other_gpu_refused)
{
   Device_Canvas *c = _device_canvas_new();
   Offscreen_Canvas *oc;
   int other;

   if (!c) return;

   other = _other_gpu_node_open(c->fd);
   if (other < 0)
     {
        fprintf(stderr, "gl_drm device: skipped, there is no other GPU\n");
        _device_canvas_free(c);
        return;
     }

   _device_draws(c, RED, GREEN);
   oc = calloc(1, sizeof(Offscreen_Canvas));
   ck_assert_ptr_nonnull(oc);
   if (_offscreen_canvas_open_on(oc, other))
     {
        _offscreen_canvas_free(oc);
        ck_abort_msg("a node of another GPU was accepted beside the device");
     }
   close(other);
   free(oc);
   /* The engine says why it refuses, as an error: the one it was to say */
   ck_assert_uint_eq(c->warnings, 1);
   c->warnings = 0;
   _device_draws(c, GREEN, BLUE);
   _device_canvas_free(c);
}
EFL_END_TEST

/* A descriptor that is not a DRM node cannot be on the DRM device of the
 * canvas, whatever the engine knows of it: it is refused and says so. */
EFL_START_TEST(evas_test_gl_drm_device_offscreen_not_a_node_refused)
{
   Device_Canvas *c = _device_canvas_new();
   Offscreen_Canvas *oc;
   int null_fd;

   if (!c) return;

   _device_draws(c, RED, GREEN);
   null_fd = open("/dev/null", O_RDWR | O_CLOEXEC);
   ck_assert_int_ge(null_fd, 0);
   oc = calloc(1, sizeof(Offscreen_Canvas));
   ck_assert_ptr_nonnull(oc);
   if (_offscreen_canvas_open_on(oc, null_fd))
     {
        _offscreen_canvas_free(oc);
        ck_abort_msg("a descriptor that is no DRM node was accepted");
     }
   close(null_fd);
   free(oc);
   ck_assert_uint_eq(c->warnings, 1);
   c->warnings = 0;
   _device_draws(c, GREEN, BLUE);
   _device_canvas_free(c);
}
EFL_END_TEST

/* The gbm device is the one of the device canvas, whichever canvas goes
 * first: what is left draws, and a new pair of canvases can be made when
 * both are gone. */
EFL_START_TEST(evas_test_gl_drm_device_shared_device_lifetime)
{
   Device_Canvas *c = _device_canvas_new();
   Offscreen_Canvas *oc;

   if (!c) return;

   /* The device canvas goes first, with its descriptor */
   oc = _offscreen_canvas_beside(c);
   _device_draws(c, RED, GREEN);
   _offscreen_draws(oc, BLUE);
   _device_canvas_free(c);
   _offscreen_draws(oc, GREEN);
   _offscreen_canvas_free(oc);

   /* The device canvas is gone and a canvas of a node is left: a new
    * canvas of a device is refused, and the one left is not disturbed. */
   c = _device_canvas_new();
   ck_assert_ptr_nonnull(c);
   oc = _offscreen_canvas_beside(c);
   _device_canvas_free(c);
   {
      Device_Canvas *again = calloc(1, sizeof(Device_Canvas));
      int fd = _node_reopen(oc->fd);

      ck_assert_ptr_nonnull(again);
      ck_assert_int_ge(fd, 0);
      eina_log_print_cb_set(_log_count_cb, again);
      ck_assert_msg(!_device_canvas_open_on(again, fd),
                    "a canvas of a device took the gbm device of a gone one");
      ck_assert_uint_eq(again->warnings, 1);
      eina_log_print_cb_set(NULL, NULL);
      close(fd);
      free(again);
   }
   _offscreen_draws(oc, RED);
   _offscreen_canvas_free(oc);

   /* The offscreen canvas goes first */
   c = _device_canvas_new();
   ck_assert_ptr_nonnull(c);
   oc = _offscreen_canvas_beside(c);
   _device_draws(c, RED, GREEN);
   _offscreen_draws(oc, BLUE);
   _offscreen_canvas_free(oc);
   _device_draws(c, GREEN, BLUE);
   _device_canvas_free(c);

   /* Several canvases beside the device, in a mixed order */
   c = _device_canvas_new();
   ck_assert_ptr_nonnull(c);
   {
      Offscreen_Canvas *first = _offscreen_canvas_beside(c);
      Offscreen_Canvas *second = _offscreen_canvas_beside(c);

      _offscreen_draws(first, RED);
      _offscreen_draws(second, GREEN);
      _offscreen_canvas_free(first);
      _device_draws(c, BLUE, YELLOW);
      _device_canvas_free(c);
      _offscreen_draws(second, BLUE);
      _offscreen_canvas_free(second);
   }
}
EFL_END_TEST

/* With no consumer of frames the engine asks KMS for exactly what it did
 * before frames could be handed out, and is told what it was told: the
 * sequence of flips and releases of the fake, for frames that complete as
 * they come, for a slow KMS, for a render that gives back a waiting frame
 * and for a resize. */
EFL_START_TEST(evas_test_gl_drm_device_no_consumer_unchanged)
{
   static const char *expected =
     "F0F1R0F0R1F1R0F0R1F1R0F0F2R2F2R2F2R2F2R1R0F1R2F0F2R1R0F1P2P1F3F4R3F3R4F4R3F3R4";
   Device_Canvas *c = _device_canvas_new();
   unsigned int i;

   if (!c) return;

   for (i = 0; i < 6; i++)
     {
        _scene_colors_set(c, COLOR(i), COLOR(i + 1));
        evas_render(c->evas);
        ck_assert(_kms_flip_done(EINA_FALSE));
     }

   for (i = 0; i < 5; i++)
     {
        _scene_colors_set(c, COLOR(i + 2), COLOR(i + 3));
        evas_render(c->evas);
     }
   while (_kms.kernel_flips) _kms_flip_done(EINA_FALSE);

   _scene_colors_set(c, GREEN, YELLOW);
   evas_render(c->evas);
   ck_assert(_kms_flip_done(EINA_TRUE));
   _scene_colors_set(c, RED, GREEN);
   evas_render(c->evas);
   _scene_colors_set(c, BLUE, RED);
   evas_render(c->evas);
   _kms_flip_done(EINA_TRUE);
   _kms_evas_changed();
   while (_kms.kernel_flips) _kms_flip_done(EINA_TRUE);

   _scene_colors_set(c, YELLOW, MAGENTA);
   evas_render(c->evas);
   _canvas_resize(c, DEVICE_CANVAS_W + 32, DEVICE_CANVAS_H + 24);
   _scene_colors_set(c, BLUE, YELLOW);
   evas_render(c->evas);
   while (_kms.kernel_flips) _kms_flip_done(EINA_FALSE);
   for (i = 0; i < 4; i++)
     {
        _scene_colors_set(c, COLOR(i + 1), COLOR(i));
        evas_render(c->evas);
        _kms_flip_done(EINA_FALSE);
     }

   ck_assert_str_eq(_kms.log, expected);
   _device_canvas_free(c);
}
EFL_END_TEST

/* A consumer of the frames of the device canvas: it keeps every frame it is
 * given until the test releases it. */
#define CONSUMER_FRAMES_MAX 32

typedef struct _Device_Consumer Device_Consumer;

struct _Device_Consumer
{
   Device_Canvas *c;
   void (*release)(Evas_Engine_GL_Drm_Frame *frame);
   /* The frames given and not released, in the order they came */
   Evas_Engine_GL_Drm_Frame *held[CONSUMER_FRAMES_MAX];
   unsigned int held_count;
   /* The frames given, and the ids of their buffers */
   unsigned int frames;
   uint64_t ids[CONSUMER_FRAMES_MAX];
   /* The damage of the last frame */
   Eina_Rectangle damage[8];
   unsigned int damage_count;
   /* The buffers told as freed, with the number of frames given by then */
   uint64_t freed[CONSUMER_FRAMES_MAX];
   unsigned int freed_frames[CONSUMER_FRAMES_MAX];
   unsigned int freed_count;
};

static void
_consumer_frame_cb(void *data, Evas_Engine_GL_Drm_Frame *frame,
                   const Eina_Rectangle *damage, unsigned int damage_count)
{
   Device_Consumer *dc = data;
   unsigned int i;

   ck_assert_uint_lt(dc->held_count, CONSUMER_FRAMES_MAX);
   ck_assert_uint_lt(dc->frames, CONSUMER_FRAMES_MAX);
   dc->held[dc->held_count++] = frame;
   dc->ids[dc->frames++] = frame->id;
   dc->damage_count = (damage_count > EINA_C_ARRAY_LENGTH(dc->damage)) ?
     EINA_C_ARRAY_LENGTH(dc->damage) : damage_count;
   for (i = 0; i < dc->damage_count; i++) dc->damage[i] = damage[i];
}

static void
_consumer_buffer_free_cb(void *data, uint64_t id)
{
   Device_Consumer *dc = data;

   ck_assert_uint_lt(dc->freed_count, CONSUMER_FRAMES_MAX);
   dc->freed[dc->freed_count] = id;
   dc->freed_frames[dc->freed_count++] = dc->frames;
}

static Device_Consumer *
_consumer_new(Device_Canvas *c)
{
   Device_Consumer *dc = calloc(1, sizeof(Device_Consumer));

   ck_assert_ptr_nonnull(dc);
   dc->c = c;
   dc->release = c->info->func.frame_release;
   c->info->frame.func = _consumer_frame_cb;
   c->info->frame.buffer_free = _consumer_buffer_free_cb;
   c->info->frame.data = dc;
   return dc;
}

static void
_consumer_release_nth(Device_Consumer *dc, unsigned int n)
{
   Evas_Engine_GL_Drm_Frame *frame;

   ck_assert_uint_lt(n, dc->held_count);
   frame = dc->held[n];
   memmove(&dc->held[n], &dc->held[n + 1],
           sizeof(dc->held[0]) * (dc->held_count - n - 1));
   dc->held_count--;
   dc->release(frame);
}

static void
_consumer_free(Device_Consumer *dc)
{
   while (dc->held_count) _consumer_release_nth(dc, dc->held_count - 1);
   free(dc);
}

static Evas_Engine_GL_Drm_Frame *
_consumer_last(const Device_Consumer *dc)
{
   ck_assert_uint_gt(dc->held_count, 0);
   return dc->held[dc->held_count - 1];
}

/* The pixel x, y of a frame, as the consumer reads it with the GPU */
static void
_frame_pixel_check(const Device_Consumer *dc, Evas_Engine_GL_Drm_Frame *frame,
                   int x, int y, unsigned int rgb)
{
   uint32_t pixel = 0;

   ck_assert(dc->c->info->func.frame_pixels_read(frame, x, y, 1, 1, &pixel,
                                                sizeof(pixel)));
   ck_assert_msg((pixel & 0x00ffffff) == rgb, "pixel %d,%d of the frame is %06x, "
                 "expected %06x", x, y, pixel & 0x00ffffff, rgb);
   ck_assert_uint_eq(pixel >> 24, 0xff);
}

static void
_frame_is_drawn(const Device_Consumer *dc, Evas_Engine_GL_Drm_Frame *frame,
                unsigned int bg, unsigned int accent)
{
   _frame_pixel_check(dc, frame, 0, 0, accent);
   _frame_pixel_check(dc, frame, ACCENT_W - 1, ACCENT_H - 1, accent);
   _frame_pixel_check(dc, frame, ACCENT_W, 0, bg);
   _frame_pixel_check(dc, frame, 0, ACCENT_H, bg);
   _frame_pixel_check(dc, frame, frame->w - 1, frame->h - 1, bg);
}

/* gbm older than Mesa 21.3 has no modifiers */
static uint64_t
_bo_modifier_get(struct gbm_bo *bo)
{
   uint64_t (*modifier_get)(struct gbm_bo *bo);

   modifier_get = dlsym(RTLD_DEFAULT, "gbm_bo_get_modifier");
   return modifier_get ? modifier_get(bo) : DRM_FORMAT_MOD_INVALID;
}

static void
_device_renders(Device_Canvas *c, unsigned int bg, unsigned int accent)
{
   _scene_colors_set(c, bg, accent);
   evas_render(c->evas);
}

/* The frames of the device canvas are given to the consumer once each,
 * before the flip, with their damage; the buffer exports as a dmabuf with
 * the layout and the modifier that the driver gave it, and reads with the
 * GPU, rows top to bottom. */
EFL_START_TEST(evas_test_gl_drm_device_frame_delivered)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   Evas_Engine_GL_Drm_Dmabuf dmabuf;
   Evas_Engine_GL_Drm_Frame *frame;
   unsigned int i;
   int p;

   if (!c) return;

   dc = _consumer_new(c);
   for (i = 0; i < 6; i++)
     {
        _device_renders(c, COLOR(i), COLOR(i + 1));
        ck_assert_uint_eq(dc->frames, i + 1);
        frame = _consumer_last(dc);
        /* Given before the flip is told to complete, with what drew it */
        ck_assert_uint_eq(_kms.flips, i + 1);
        ck_assert_ptr_nonnull(frame->bo);
        ck_assert_int_eq(frame->w, c->w);
        ck_assert_int_eq(frame->h, c->h);
        ck_assert_ptr_eq(frame->bo, _kms_newest_bo());
        _frame_is_drawn(dc, frame, COLOR(i), COLOR(i + 1));

        /* The damage covers what changed: all of it here */
        ck_assert_uint_gt(dc->damage_count, 0);
        if (!i)
          {
             ck_assert_int_eq(dc->damage[0].x, 0);
             ck_assert_int_eq(dc->damage[0].y, 0);
             ck_assert_int_eq(dc->damage[0].w, c->w);
             ck_assert_int_eq(dc->damage[0].h, c->h);
          }

        memset(&dmabuf, 0, sizeof(dmabuf));
        ck_assert(c->info->func.frame_dmabuf_get(frame, &dmabuf));
        ck_assert_uint_ge(dmabuf.plane_count, 1);
        ck_assert_uint_le(dmabuf.plane_count, 4);
        ck_assert_uint_eq(dmabuf.format, DRM_FORMAT_XRGB8888);
        ck_assert_int_eq(dmabuf.w, c->w);
        ck_assert_int_eq(dmabuf.h, c->h);
        ck_assert_uint_ge(dmabuf.stride[0], (unsigned int)c->w * 4);
        /* The modifier the driver gave this buffer, linear or not */
        ck_assert_uint_eq(dmabuf.modifier, _bo_modifier_get(frame->bo));
        for (p = 0; p < 4; p++)
          {
             if ((unsigned int)p < dmabuf.plane_count)
               {
                  ck_assert_int_ge(dmabuf.fd[p], 0);
                  close(dmabuf.fd[p]);
               }
             else ck_assert_int_eq(dmabuf.fd[p], -1);
          }

        /* What goes to KMS is the buffer that was given */
        ck_assert(_kms_flip_done(EINA_FALSE));
        _consumer_release_nth(dc, dc->held_count - 1);
     }
   ck_assert_uint_eq(_kms.panic_releases, 0);

   /* A change of the corner only is a damage of the corner only */
   _device_renders(c, COLOR(5), BLUE);
   ck_assert_uint_eq(dc->frames, 7);
   ck_assert_uint_eq(dc->damage_count, 1);
   ck_assert_int_le(dc->damage[0].x, 0);
   ck_assert_int_le(dc->damage[0].y, 0);
   ck_assert_int_ge(dc->damage[0].x + dc->damage[0].w, ACCENT_W);
   ck_assert_int_ge(dc->damage[0].y + dc->damage[0].h, ACCENT_H);
   ck_assert_msg((dc->damage[0].w < c->w) || (dc->damage[0].h < c->h),
                 "the damage of a change of the corner is the whole canvas");
   ck_assert(_kms_flip_done(EINA_FALSE));

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* What changed since the frame the consumer was given before is not known
 * when it was given none: the first frame it is given has the whole canvas
 * as its damage, whatever the canvas drew meanwhile, and the next has what
 * changed. */
EFL_START_TEST(evas_test_gl_drm_device_first_frame_whole)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;

   if (!c) return;

   _device_draws(c, RED, GREEN);
   _device_draws(c, RED, BLUE);
   _device_draws(c, RED, YELLOW);

   dc = _consumer_new(c);
   _device_renders(c, RED, GREEN);
   ck_assert_uint_eq(dc->frames, 1);
   ck_assert_uint_eq(dc->damage_count, 1);
   ck_assert_int_eq(dc->damage[0].x, 0);
   ck_assert_int_eq(dc->damage[0].y, 0);
   ck_assert_int_eq(dc->damage[0].w, c->w);
   ck_assert_int_eq(dc->damage[0].h, c->h);
   ck_assert(_kms_flip_done(EINA_FALSE));

   _device_renders(c, RED, BLUE);
   ck_assert_uint_eq(dc->frames, 2);
   ck_assert_msg((dc->damage[0].w < c->w) || (dc->damage[0].h < c->h),
                 "the second frame has the whole canvas as its damage");
   ck_assert(_kms_flip_done(EINA_FALSE));

   /* Taken away, then given again: a gap, so a whole one */
   c->info->frame.func = NULL;
   _device_renders(c, RED, YELLOW);
   ck_assert_uint_eq(dc->frames, 2);
   ck_assert(_kms_flip_done(EINA_FALSE));
   c->info->frame.func = _consumer_frame_cb;
   _device_renders(c, RED, GREEN);
   ck_assert_uint_eq(dc->frames, 3);
   ck_assert_int_eq(dc->damage[0].w, c->w);
   ck_assert_int_eq(dc->damage[0].h, c->h);
   ck_assert(_kms_flip_done(EINA_FALSE));

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* A frame the consumer holds keeps its content while the canvas goes on
 * flipping, and the buffer comes back when the consumer gives it back. */
EFL_START_TEST(evas_test_gl_drm_device_frame_held)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   Evas_Engine_GL_Drm_Frame *held;
   uint64_t held_id;
   unsigned int i, flips;
   Eina_Bool again = EINA_FALSE;

   if (!c) return;

   dc = _consumer_new(c);
   _device_renders(c, RED, GREEN);
   held = _consumer_last(dc);
   held_id = held->id;
   ck_assert(_kms_flip_done(EINA_FALSE));
   dc->held_count = 0;
   _frame_is_drawn(dc, held, RED, GREEN);

   for (i = 0; i < 4; i++)
     {
        flips = _kms.flips;
        _device_renders(c, COLOR(i + 1), COLOR(i + 2));
        ck_assert_uint_eq(_kms.flips, flips + 1);
        ck_assert_ptr_nonnull(_kms.pending);
        ck_assert_ptr_ne(dc->held[dc->held_count - 1], held);
        ck_assert_uint_ne(_consumer_last(dc)->id, held_id);
        _newest_is_drawn(c, COLOR(i + 1), COLOR(i + 2));
        /* The one held did not change, and is not the one drawn in */
        _frame_is_drawn(dc, held, RED, GREEN);
        _frame_is_drawn(dc, _consumer_last(dc), COLOR(i + 1), COLOR(i + 2));
        ck_assert(_kms_flip_done(EINA_FALSE));
        _consumer_release_nth(dc, dc->held_count - 1);
     }
   ck_assert_uint_eq(_kms.panic_releases, 0);

   /* Given back, its buffer is drawn in again */
   dc->release(held);
   for (i = 0; (i < 8) && (!again); i++)
     {
        _device_renders(c, COLOR(i + 3), COLOR(i + 4));
        again = (_consumer_last(dc)->id == held_id);
        ck_assert(_kms_flip_done(EINA_FALSE));
        _consumer_release_nth(dc, dc->held_count - 1);
     }
   ck_assert_msg(again, "the buffer of a frame given back is not drawn in again");
   ck_assert_uint_eq(_kms.panic_releases, 0);

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* A consumer that holds the buffers the canvas needs makes it wait: it
 * does not draw, does not take the buffer that is on screen, and draws
 * again when a buffer is free. */
EFL_START_TEST(evas_test_gl_drm_device_buffers_exhausted)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   unsigned int i, flips, frames, holds;

   if (!c) return;

   dc = _consumer_new(c);
   /* Hold every frame until the canvas says it has no buffer to draw in */
   for (i = 0; (i < 8) && (c->info->func.frame_buffer_available(c->info)); i++)
     {
        _device_renders(c, COLOR(i), COLOR(i + 1));
        ck_assert_uint_eq(dc->frames, i + 1);
        ck_assert(_kms_flip_done(EINA_FALSE));
     }
   holds = dc->held_count;
   ck_assert_msg(i < 8, "the canvas never ran out of buffers");
   ck_assert_uint_ge(holds, 1);
   ck_assert_uint_eq(_kms.panic_releases, 0);

   /* A render that is made anyway is skipped, and nothing is taken from KMS */
   flips = _kms.flips;
   frames = dc->frames;
   _device_renders(c, BLUE, YELLOW);
   ck_assert_uint_eq(_kms.flips, flips);
   ck_assert_uint_eq(dc->frames, frames);
   ck_assert_uint_eq(_kms.panic_releases, 0);
   ck_assert_ptr_nonnull(_kms.current);
   ck_assert(!c->info->func.frame_buffer_available(c->info));

   /* One that is given back is a buffer to draw in. It was held by KMS no
    * more, so it goes back at once. */
   _consumer_release_nth(dc, 0);
   ck_assert(c->info->func.frame_buffer_available(c->info));

   /* What the skipped render changed is drawn with the one that follows */
   evas_object_color_set(c->accent, 255, 0, 0, 255);
   evas_render(c->evas);
   ck_assert_uint_eq(dc->frames, frames + 1);
   ck_assert_uint_eq(_kms.flips, flips + 1);
   _frame_is_drawn(dc, _consumer_last(dc), BLUE, RED);
   _newest_is_drawn(c, BLUE, RED);
   ck_assert_uint_eq(_kms.panic_releases, 0);

   /* The damage of that frame is the whole canvas */
   ck_assert_uint_ge(dc->damage_count, 1);
   ck_assert_int_eq(dc->damage[0].w, c->w);
   ck_assert_int_eq(dc->damage[0].h, c->h);
   ck_assert(_kms_flip_done(EINA_FALSE));

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* A buffer goes back to the surface when KMS is done with it and the
 * consumer is: the one that goes first does not free it. */
EFL_START_TEST(evas_test_gl_drm_device_two_owners)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   Evas_Engine_GL_Drm_Frame *shown;
   unsigned int i;

   if (!c) return;

   dc = _consumer_new(c);
   /* Everything given is held, until the canvas has no buffer to draw in */
   for (i = 0; (i < 8) && (c->info->func.frame_buffer_available(c->info)); i++)
     {
        _device_renders(c, COLOR(i), COLOR(i + 1));
        ck_assert(_kms_flip_done(EINA_FALSE));
     }
   ck_assert_msg(i < 8, "the canvas never ran out of buffers");

   /* The consumer is done with the one that KMS shows: it is not free */
   shown = _consumer_last(dc);
   ck_assert_ptr_eq(shown->bo, _kms.current->bo);
   _consumer_release_nth(dc, dc->held_count - 1);
   ck_assert(!c->info->func.frame_buffer_available(c->info));

   /* The consumer is done with one that KMS does not hold: it is free */
   _consumer_release_nth(dc, 0);
   ck_assert(c->info->func.frame_buffer_available(c->info));

   /* Drawn in, it is held again, and KMS lets go of the one that the
    * consumer gave back: that one is free */
   _device_renders(c, RED, BLUE);
   ck_assert(!c->info->func.frame_buffer_available(c->info));
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert(c->info->func.frame_buffer_available(c->info));

   /* KMS lets go of one that the consumer holds: it is not free until the
    * consumer is done too */
   shown = _consumer_last(dc);
   _device_renders(c, BLUE, GREEN);
   ck_assert(!c->info->func.frame_buffer_available(c->info));
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert_ptr_ne(shown->bo, _kms.current->bo);
   ck_assert(!c->info->func.frame_buffer_available(c->info));
   _consumer_release_nth(dc, dc->held_count - 2);
   ck_assert(c->info->func.frame_buffer_available(c->info));
   ck_assert_uint_eq(_kms.panic_releases, 0);

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* KMS is slow and the consumer holds frames: the flips wait, the canvas
 * keeps drawing while it has a buffer, and when it has none it draws nothing
 * and takes nothing from KMS, instead of the buffer on screen.  It draws the
 * delayed change once a frame is given back. */
EFL_START_TEST(evas_test_gl_drm_device_held_slow_kms)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   Evas_Engine_GL_Drm_Frame *first;
   unsigned int i, flips, frames;

   if (!c) return;

   dc = _consumer_new(c);
   /* No flip completes: the first frame is on screen and pending, the
    * ones after it wait in turn in the next slot.  All are held. */
   for (i = 0; i < 4; i++)
     {
        _device_renders(c, COLOR(i), COLOR(i + 1));
        ck_assert_uint_eq(dc->frames, i + 1);
        ck_assert_uint_eq(_kms.panic_releases, 0);
        _frame_is_drawn(dc, dc->held[0], COLOR(0), COLOR(1));
     }
   first = dc->held[0];
   ck_assert(!c->info->func.frame_buffer_available(c->info));

   /* No buffer: nothing is drawn, no flip is asked, and the frame on screen
    * is not taken.  What waited in the next slot is given up, as a render
    * that draws would. */
   flips = _kms.flips;
   frames = dc->frames;
   _device_renders(c, BLUE, YELLOW);
   ck_assert_uint_eq(dc->frames, frames);
   ck_assert_uint_eq(_kms.flips, flips);
   ck_assert_uint_eq(_kms.panic_releases, 0);
   ck_assert_ptr_nonnull(_kms.current);
   ck_assert_ptr_null(_kms.next);
   _frame_is_drawn(dc, first, COLOR(0), COLOR(1));

   /* A frame given back is a buffer, and the change is drawn */
   _consumer_release_nth(dc, 1);
   ck_assert(c->info->func.frame_buffer_available(c->info));
   evas_object_color_set(c->accent, 255, 0, 0, 255);
   evas_render(c->evas);
   ck_assert_uint_eq(dc->frames, frames + 1);
   ck_assert_uint_eq(_kms.panic_releases, 0);
   _frame_is_drawn(dc, _consumer_last(dc), BLUE, RED);

   while (_kms.kernel_flips) _kms_flip_done(EINA_FALSE);
   _newest_is_drawn(c, BLUE, RED);
   ck_assert_uint_eq(_kms.panic_releases, 0);
   _frame_is_drawn(dc, first, COLOR(0), COLOR(1));

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* The frame that waits in the next slot of a slow KMS is a buffer that the
 * render gives up first: the canvas that asks has none, and the render that
 * is made draws all the same, with no panic release. */
EFL_START_TEST(evas_test_gl_drm_device_held_slow_kms_next_given_up)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   unsigned int i, frames, flips;

   if (!c) return;

   dc = _consumer_new(c);
   for (i = 0; i < 4; i++)
     _device_renders(c, COLOR(i), COLOR(i + 1));
   ck_assert_uint_eq(dc->frames, 4);
   ck_assert_ptr_nonnull(_kms.next);
   /* Only the one that waits is given back: KMS is its only owner left */
   _consumer_release_nth(dc, 3);
   ck_assert(!c->info->func.frame_buffer_available(c->info));

   frames = dc->frames;
   flips = _kms.flips;
   _device_renders(c, BLUE, YELLOW);
   ck_assert_uint_eq(dc->frames, frames + 1);
   ck_assert_uint_eq(_kms.flips, flips + 1);
   ck_assert_uint_eq(_kms.panic_releases, 0);
   _frame_is_drawn(dc, _consumer_last(dc), BLUE, YELLOW);
   _frame_is_drawn(dc, dc->held[0], COLOR(0), COLOR(1));

   while (_kms.kernel_flips) _kms_flip_done(EINA_FALSE);
   ck_assert_uint_eq(_kms.panic_releases, 0);

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* A buffer whose framebuffer cannot be made is drawn into and given back
 * unseen: nothing is flipped, the consumer is given no frame, the render
 * is reported, and the canvas goes on.  The next frame has the whole canvas
 * as its damage here, but not because of what this case pins: a buffer that
 * has no framebuffer yet is a new one, which Evas draws whole. */
EFL_START_TEST(evas_test_gl_drm_device_fb_create_fails)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   unsigned int flips, i;

   if (!c) return;

   dc = _consumer_new(c);
   _device_renders(c, RED, GREEN);
   ck_assert_uint_eq(dc->frames, 1);
   ck_assert(_kms_flip_done(EINA_FALSE));
   _consumer_release_nth(dc, 0);

   flips = _kms.flips;
   _kms.fb_create_failures = 1;
   _device_renders(c, RED, BLUE);
   ck_assert_uint_eq(_kms.fb_create_failures, 0);
   ck_assert_uint_eq(dc->frames, 1);
   ck_assert_uint_eq(_kms.flips, flips);
   /* The engine says it twice: the framebuffer, and what it was for */
   ck_assert_uint_eq(c->warnings, 2);
   c->warnings = 0;

   _device_renders(c, RED, YELLOW);
   ck_assert_uint_eq(dc->frames, 2);
   ck_assert_uint_eq(dc->damage_count, 1);
   ck_assert_int_eq(dc->damage[0].x, 0);
   ck_assert_int_eq(dc->damage[0].y, 0);
   ck_assert_int_eq(dc->damage[0].w, c->w);
   ck_assert_int_eq(dc->damage[0].h, c->h);

   for (i = 0; i < 6; i++)
     {
        ck_assert(_kms_flip_done(EINA_FALSE));
        _consumer_release_nth(dc, dc->held_count - 1);
        _device_renders(c, RED, COLOR(i));
        ck_assert_uint_eq(dc->frames, 3 + i);
     }
   ck_assert_uint_eq(_kms.panic_releases, 0);
   ck_assert_uint_eq(c->warnings, 0);

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* A consumer that took its callbacks away while it holds frames still has
 * them: the canvas must report that it has no buffer, so that the caller
 * keeps what changed, and draws it once a frame is given back. */
EFL_START_TEST(evas_test_gl_drm_device_unset_with_held)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   unsigned int i, frames, flips;

   if (!c) return;

   dc = _consumer_new(c);
   for (i = 0; (i < 8) && (c->info->func.frame_buffer_available(c->info)); i++)
     {
        _device_renders(c, COLOR(i), COLOR(i + 1));
        ck_assert(_kms_flip_done(EINA_FALSE));
     }
   ck_assert_msg(i < 8, "the canvas never ran out of buffers");

   c->info->frame.func = NULL;
   c->info->frame.buffer_free = NULL;
   ck_assert(!c->info->func.frame_buffer_available(c->info));

   frames = dc->frames;
   flips = _kms.flips;
   _device_renders(c, BLUE, YELLOW);
   ck_assert_uint_eq(_kms.flips, flips);
   ck_assert_uint_eq(_kms.panic_releases, 0);
   _consumer_release_nth(dc, 0);
   ck_assert(c->info->func.frame_buffer_available(c->info));
   evas_object_color_set(c->accent, 255, 0, 0, 255);
   evas_render(c->evas);
   ck_assert_uint_eq(dc->frames, frames);
   _newest_is_drawn(c, BLUE, RED);
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert_uint_eq(_kms.panic_releases, 0);

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* A canvas that is rotated gives no frame: the buffers are rotated. */
EFL_START_TEST(evas_test_gl_drm_device_rotated_no_frames)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   unsigned int frames;

   if (!c) return;

   dc = _consumer_new(c);
   _device_renders(c, RED, GREEN);
   ck_assert_uint_eq(dc->frames, 1);
   ck_assert(_kms_flip_done(EINA_FALSE));
   _consumer_release_nth(dc, 0);

   c->info->info.rotation = 90;
   ck_assert(evas_engine_info_set(c->evas, (Evas_Engine_Info *)c->info));
   _canvas_resize(c, DEVICE_CANVAS_H, DEVICE_CANVAS_W);
   frames = dc->frames;
   _scene_colors_set(c, GREEN, BLUE);
   evas_render(c->evas);
   ck_assert_uint_gt(_kms.flips, 1);
   ck_assert_uint_eq(dc->frames, frames);
   ck_assert_uint_eq(dc->held_count, 0);
   ck_assert(_kms_flip_done(EINA_FALSE));
   ck_assert(c->info->func.frame_buffer_available(c->info));

   /* Upright again: frames come, and the first is a whole one */
   c->info->info.rotation = 0;
   ck_assert(evas_engine_info_set(c->evas, (Evas_Engine_Info *)c->info));
   _canvas_resize(c, DEVICE_CANVAS_W, DEVICE_CANVAS_H);
   _device_renders(c, BLUE, YELLOW);
   ck_assert_uint_eq(dc->frames, frames + 1);
   ck_assert_int_eq(_consumer_last(dc)->w, DEVICE_CANVAS_W);
   ck_assert_int_eq(dc->damage[0].w, DEVICE_CANVAS_W);
   ck_assert_int_eq(dc->damage[0].h, DEVICE_CANVAS_H);
   _frame_is_drawn(dc, _consumer_last(dc), BLUE, YELLOW);
   ck_assert(_kms_flip_done(EINA_FALSE));

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

/* The buffers are told as freed when the output is resized, for every
 * buffer a frame was given of and not for the others, before the first
 * frame of the new size; a frame still held is released as before. */
EFL_START_TEST(evas_test_gl_drm_device_resize_buffer_free)
{
   Device_Canvas *c = _device_canvas_new();
   Device_Consumer *dc;
   uint64_t told[CONSUMER_FRAMES_MAX];
   unsigned int told_count = 0, i, j, frames;
   Evas_Engine_GL_Drm_Frame *held;
   Evas_Engine_GL_Drm_Dmabuf dmabuf;

   if (!c) return;

   /* Two frames of buffers that nobody was given */
   _device_draws(c, RED, GREEN);
   _device_draws(c, GREEN, BLUE);

   dc = _consumer_new(c);
   for (i = 0; i < 4; i++)
     {
        _device_renders(c, COLOR(i), COLOR(i + 1));
        ck_assert(_kms_flip_done(EINA_FALSE));
        _consumer_release_nth(dc, dc->held_count - 1);
     }
   _device_renders(c, YELLOW, RED);
   held = _consumer_last(dc);
   ck_assert(_kms_flip_done(EINA_FALSE));
   dc->held_count = 0;
   ck_assert_uint_eq(dc->freed_count, 0);

   for (i = 0; i < dc->frames; i++)
     {
        for (j = 0; j < told_count; j++)
          if (told[j] == dc->ids[i]) break;
        if (j == told_count) told[told_count++] = dc->ids[i];
     }
   ck_assert_uint_ge(told_count, 2);

   frames = dc->frames;
   _canvas_resize(c, DEVICE_CANVAS_W + 32, DEVICE_CANVAS_H + 24);
   _scene_colors_set(c, BLUE, YELLOW);
   evas_render(c->evas);

   /* Each buffer of the frames given is told once, before the new frame */
   ck_assert_uint_eq(dc->freed_count, told_count);
   for (i = 0; i < dc->freed_count; i++)
     {
        ck_assert_uint_eq(dc->freed_frames[i], frames);
        for (j = 0; j < told_count; j++)
          if (told[j] == dc->freed[i]) break;
        ck_assert_uint_lt(j, told_count);
     }
   ck_assert_uint_eq(dc->frames, frames + 1);
   ck_assert_int_eq(_consumer_last(dc)->w, DEVICE_CANVAS_W + 32);
   for (i = 0; i < told_count; i++)
     ck_assert_uint_ne(_consumer_last(dc)->id, told[i]);

   /* The frame held has no buffer any more, and goes back as usual */
   ck_assert_ptr_null(held->bo);
   ck_assert(!c->info->func.frame_dmabuf_get(held, &dmabuf));
   ck_assert_int_eq(held->w, DEVICE_CANVAS_W);
   dc->release(held);
   ck_assert(_kms_flip_done(EINA_FALSE));

   _device_canvas_free(c);
   _consumer_free(dc);
}
EFL_END_TEST

void
evas_test_gl_drm_device(TCase *tc)
{
   tcase_add_test(tc, evas_test_gl_drm_device_frames_drawn);
   tcase_add_test(tc, evas_test_gl_drm_device_slow_kms);
   tcase_add_test(tc, evas_test_gl_drm_device_slow_kms_ticking);
   tcase_add_test(tc, evas_test_gl_drm_device_resize);
   tcase_add_test(tc, evas_test_gl_drm_device_resize_kernel_hung);
   tcase_add_test(tc, evas_test_gl_drm_device_offscreen_beside_device);
   tcase_add_test(tc, evas_test_gl_drm_device_offscreen_other_gpu_refused);
   tcase_add_test(tc, evas_test_gl_drm_device_offscreen_not_a_node_refused);
   tcase_add_test(tc, evas_test_gl_drm_device_shared_device_lifetime);
   tcase_add_test(tc, evas_test_gl_drm_device_no_consumer_unchanged);
   tcase_add_test(tc, evas_test_gl_drm_device_frame_delivered);
   tcase_add_test(tc, evas_test_gl_drm_device_first_frame_whole);
   tcase_add_test(tc, evas_test_gl_drm_device_frame_held);
   tcase_add_test(tc, evas_test_gl_drm_device_buffers_exhausted);
   tcase_add_test(tc, evas_test_gl_drm_device_two_owners);
   tcase_add_test(tc, evas_test_gl_drm_device_held_slow_kms);
   tcase_add_test(tc, evas_test_gl_drm_device_held_slow_kms_next_given_up);
   tcase_add_test(tc, evas_test_gl_drm_device_unset_with_held);
   tcase_add_test(tc, evas_test_gl_drm_device_fb_create_fails);
   tcase_add_test(tc, evas_test_gl_drm_device_rotated_no_frames);
   tcase_add_test(tc, evas_test_gl_drm_device_resize_buffer_free);
}
