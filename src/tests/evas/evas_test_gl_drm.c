/* The gl_drm engine rendering on a render node, with no DRM device and no
 * output: every finished frame goes to a callback.
 *
 * These tests need a render node the GPU driver can draw on and return
 * quietly, saying why, when there is none, when it cannot be opened or when
 * the engine refuses it (software GL is refused on purpose).
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdio.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef __linux__
# include <linux/dma-buf.h>
# define HAVE_DMABUF_SYNC 1
#endif

#include <xf86drm.h>
#include <drm_fourcc.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES2/gl2.h>
#include <GLES2/gl2ext.h>

#include <Evas.h>
#include <Ecore_Evas.h>

#include "../../lib/evas/include/evas_common_private.h"
#include "../../lib/evas/include/evas_private.h"
#include "../../modules/evas/engines/gl_drm/Evas_Engine_GL_Drm.h"

#include "evas_suite.h"

/* Not in every drm_fourcc.h */
#ifndef DRM_FORMAT_MOD_LINEAR
# define DRM_FORMAT_MOD_LINEAR 0ULL
#endif
#ifndef DRM_FORMAT_MOD_INVALID
# define DRM_FORMAT_MOD_INVALID ((1ULL << 56) - 1)
#endif

#define CANVAS_W 128
#define CANVAS_H 96
#define DAMAGE_MAX 64
#define HELD_MAX 32

#define RED 0x00ff0000u
#define GREEN 0x0000ff00u
#define BLUE 0x000000ffu
#define YELLOW 0x00ffff00u

/* Frames are read back through their dmabuf, bracketed by
 * DMA_BUF_IOCTL_SYNC. */
#ifdef HAVE_DMABUF_SYNC
# define READBACK_OR_RETURN() do { } while (0)
#else
# define READBACK_OR_RETURN() \
   do { \
      fprintf(stderr, "gl_drm: skipped, no DMA_BUF_IOCTL_SYNC here\n"); \
      return; \
   } while (0)
#endif

typedef struct _Test_Canvas Test_Canvas;

struct _Test_Canvas
{
   Evas *evas;
   Evas_Engine_Info_GL_Drm *info;
   /* Kept apart because frames outlive the info, which goes with the canvas */
   void (*release)(Evas_Engine_GL_Drm_Frame *frame);
   Evas_Object *background;
   Evas_Object *top_left;
   Evas_Object *bottom_right;
   Evas_Object *mover;
   Evas_Engine_GL_Drm_Frame *held[HELD_MAX];
   const uint64_t *modifiers;

   uint64_t ids[HELD_MAX];
   uint64_t freed[HELD_MAX];
   /* The frames given when each buffer of freed[] was announced */
   unsigned int freed_at_frame[HELD_MAX];

   Eina_Rectangle damage[DAMAGE_MAX];
   Eina_Rectangle mover_rect;

   unsigned int held_count;
   unsigned int warnings;
   unsigned int damage_count;
   unsigned int id_count;
   unsigned int freed_count;
   unsigned int frame_count;
   unsigned int rotation;
   unsigned int modifier_count;
   int fd;
   int w, h;

   Eina_Bool hold : 1;
   Eina_Bool release_in_buffer_free : 1;
   Eina_Bool owns_fd : 1;
   Eina_Bool damage_overflow : 1;
};

static int
_fd_count_on(const char *prefix)
{
   char link[PATH_MAX], path[320];
   struct dirent *entry;
   DIR *dir;
   int count = 0;

   dir = opendir("/proc/self/fd");
   if (!dir) return -1;
   while ((entry = readdir(dir)))
     {
        ssize_t len;

        snprintf(path, sizeof(path), "/proc/self/fd/%s", entry->d_name);
        len = readlink(path, link, sizeof(link) - 1);
        if (len < 0) continue;
        link[len] = '\0';
        if (!strncmp(link, prefix, strlen(prefix))) count++;
     }
   closedir(dir);

   return count;
}

static int
_render_nodes_fd_count(void)
{
   return _fd_count_on("/dev/dri/renderD");
}

/* The engine reports what went wrong in a frame it could not deliver, so
 * a test that expects no trouble counts what the engine logs. */
static void
_log_count_cb(const Eina_Log_Domain *domain, Eina_Log_Level level,
              const char *file, const char *fnc, int line, const char *fmt,
              void *data, va_list args)
{
   Test_Canvas *c = data;

   if ((level <= EINA_LOG_LEVEL_WARN) && (domain) && (domain->name) &&
       (!strcmp(domain->name, "evas-gl-drm")))
     c->warnings++;
   eina_log_print_cb_stderr(domain, level, file, fnc, line, fmt, NULL, args);
}

static void
_frame_cb(void *data, Evas_Engine_GL_Drm_Frame *frame,
          const Eina_Rectangle *damage, unsigned int damage_count)
{
   Test_Canvas *c = data;
   unsigned int i;

   for (i = 0; i < c->id_count; i++)
     if (c->ids[i] == frame->id) break;
   if ((i == c->id_count) && (i < HELD_MAX)) c->ids[c->id_count++] = frame->id;

   c->frame_count++;
   if (damage_count > DAMAGE_MAX)
     {
        c->damage_overflow = EINA_TRUE;
        damage_count = DAMAGE_MAX;
     }
   c->damage_count = damage_count;
   memcpy(c->damage, damage, sizeof(Eina_Rectangle) * damage_count);

   if (c->hold)
     {
        ck_assert_uint_lt(c->held_count, HELD_MAX);
        c->held[c->held_count++] = frame;
     }
   else
     c->release(frame);
}

static void
_buffer_free_cb(void *data, uint64_t id)
{
   Test_Canvas *c = data;
   unsigned int i;

   ck_assert_uint_lt(c->freed_count, HELD_MAX);
   c->freed_at_frame[c->freed_count] = c->frame_count;
   c->freed[c->freed_count++] = id;

   if (!c->release_in_buffer_free) return;

   for (i = 0; i < c->held_count; i++)
     {
        if (c->held[i]->id != id) continue;

        ck_assert_ptr_null(c->held[i]->bo);
        c->release(c->held[i]);
        c->held[i] = c->held[--c->held_count];
        break;
     }
}

static void
_held_release_all(Test_Canvas *c)
{
   while (c->held_count)
     c->release(c->held[--c->held_count]);
}

static Evas_Object *
_rect_add(Test_Canvas *c, unsigned int rgb, int x, int y, int w, int h)
{
   Evas_Object *rect = evas_object_rectangle_add(c->evas);

   evas_object_color_set(rect, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff,
                         rgb & 0xff, 255);
   evas_object_move(rect, x, y);
   evas_object_resize(rect, w, h);
   evas_object_show(rect);
   return rect;
}

static void
_scene_build(Test_Canvas *c)
{
   c->background = _rect_add(c, BLUE, 0, 0, c->w, c->h);
   c->top_left = _rect_add(c, RED, 8, 8, 32, 16);
   c->bottom_right = _rect_add(c, GREEN, c->w - 40, c->h - 24, 32, 16);
   EINA_RECTANGLE_SET(&c->mover_rect, 56, 40, 16, 16);
   c->mover = _rect_add(c, YELLOW, c->mover_rect.x, c->mover_rect.y,
                        c->mover_rect.w, c->mover_rect.h);
}

static void
_mover_move(Test_Canvas *c, int x, int y)
{
   c->mover_rect.x = x;
   c->mover_rect.y = y;
   evas_object_move(c->mover, x, y);
}

static void
_canvas_size_set(Test_Canvas *c, int w, int h)
{
   c->w = w;
   c->h = h;
   evas_output_size_set(c->evas, w, h);
   evas_output_viewport_set(c->evas, 0, 0, w, h);
}

static void
_canvas_resize(Test_Canvas *c, int w, int h)
{
   _canvas_size_set(c, w, h);
   evas_object_resize(c->background, w, h);
   evas_object_move(c->bottom_right, w - 40, h - 24);
}

static void
_info_fill(Test_Canvas *c)
{
   c->info->info.fd = c->fd;
   c->info->info.format = DRM_FORMAT_XRGB8888;
   c->info->info.rotation = c->rotation;
   c->info->info.modifiers = c->modifiers;
   c->info->info.modifier_count = c->modifier_count;
   c->info->frame.func = _frame_cb;
   c->info->frame.buffer_free = _buffer_free_cb;
   c->info->frame.data = c;
}

static Eina_Bool
_canvas_open_on(Test_Canvas *c, int fd)
{
   int method;

   method = evas_render_method_lookup("gl_drm");
   if (!method)
     {
        fprintf(stderr, "gl_drm: skipped, the engine is not available\n");
        return EINA_FALSE;
     }

   c->fd = fd;
   c->evas = evas_new();
   _canvas_size_set(c, c->w ? c->w : CANVAS_W, c->h ? c->h : CANVAS_H);
   evas_output_method_set(c->evas, method);
   c->info = (Evas_Engine_Info_GL_Drm *)evas_engine_info_get(c->evas);
   if (!c->info)
     {
        evas_free(c->evas);
        c->evas = NULL;
        return EINA_FALSE;
     }

   _info_fill(c);
   c->release = c->info->func.frame_release;
   if (!evas_engine_info_set(c->evas, (Evas_Engine_Info *)c->info))
     {
        evas_free(c->evas);
        c->evas = NULL;
        return EINA_FALSE;
     }

   _scene_build(c);
   return EINA_TRUE;
}

/* Walks the render nodes until the engine accepts one. */
static Test_Canvas *
_canvas_new_with(const uint64_t *modifiers, unsigned int modifier_count)
{
   Test_Canvas *c;
   drmDevicePtr devices[16];
   int count, i;

   c = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(c);
   c->modifiers = modifiers;
   c->modifier_count = modifier_count;
   /* The tests expect the partial updates the driver offers */
   unsetenv("EVAS_GL_PARTIAL_DISABLE");
   unsetenv("EVAS_GL_SWAP_MODE");
   eina_log_domain_level_set("evas-gl-drm", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, c);

   count = drmGetDevices2(0, devices, 16);
   if (count <= 0)
     {
        fprintf(stderr, "gl_drm: skipped, no DRM device\n");
        goto skip;
     }

   for (i = 0; i < count; i++)
     {
        int fd;

        if (!(devices[i]->available_nodes & (1 << DRM_NODE_RENDER))) continue;

        fd = open(devices[i]->nodes[DRM_NODE_RENDER], O_RDWR | O_CLOEXEC);
        if (fd < 0)
          {
             fprintf(stderr, "gl_drm: %s: %s\n",
                     devices[i]->nodes[DRM_NODE_RENDER], strerror(errno));
             continue;
          }

        if (_canvas_open_on(c, fd))
          {
             c->owns_fd = EINA_TRUE;
             c->warnings = 0;
             drmFreeDevices(devices, count);
             return c;
          }
        fprintf(stderr, "gl_drm: %s: the engine refuses it\n",
                devices[i]->nodes[DRM_NODE_RENDER]);
        close(fd);
     }
   drmFreeDevices(devices, count);
   fprintf(stderr, "gl_drm: skipped, no render node to draw on\n");

skip:
   eina_log_print_cb_set(NULL, NULL);
   free(c);
   return NULL;
}

static Test_Canvas *
_canvas_new(void)
{
   return _canvas_new_with(NULL, 0);
}

static void
_canvas_free(Test_Canvas *c)
{
   if (c->evas) evas_free(c->evas);
   _held_release_all(c);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_uint_eq(c->warnings, 0);
   if (c->owns_fd) close(c->fd);
   free(c);
}

static void
_render(Test_Canvas *c)
{
   evas_render(c->evas);
}

/* A change that is certain to be drawn. */
static void
_change_and_render(Test_Canvas *c)
{
   _mover_move(c, (c->mover_rect.x == 56) ? 60 : 56, 40);
   _render(c);
}

#ifdef HAVE_DMABUF_SYNC
static uint32_t
_pixel_get(Evas_Engine_GL_Drm_Frame *frame, int x, int y)
{
   struct dma_buf_sync sync = { 0 };
   uint32_t stride, pixel;
   uint32_t *map;
   size_t size;
   int fd;

   ck_assert_ptr_nonnull(frame->bo);
   stride = gbm_bo_get_stride(frame->bo);
   size = (size_t)stride * gbm_bo_get_height(frame->bo);
   fd = gbm_bo_get_fd(frame->bo);
   ck_assert_int_ge(fd, 0);
   map = mmap(NULL, size, PROT_READ, MAP_SHARED, fd, 0);
   ck_assert_ptr_ne(map, MAP_FAILED);

   /* Waits for the GPU to be done with the buffer */
   sync.flags = DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ;
   ck_assert_int_eq(ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync), 0);
   pixel = map[(y * (stride / 4)) + x] & 0x00ffffff;
   sync.flags = DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ;
   ck_assert_int_eq(ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync), 0);

   munmap(map, size);
   close(fd);
   return pixel;
}

static Eina_Bool
_pixel_is(Evas_Engine_GL_Drm_Frame *frame, int x, int y, uint32_t rgb)
{
   uint32_t got = _pixel_get(frame, x, y);

   if (got != rgb)
     fprintf(stderr, "pixel %d,%d is %06x, expected %06x\n", x, y, got, rgb);
   return got == rgb;
}
#else
static Eina_Bool
_pixel_is(Evas_Engine_GL_Drm_Frame *frame EINA_UNUSED, int x EINA_UNUSED,
          int y EINA_UNUSED, uint32_t rgb EINA_UNUSED)
{
   return EINA_FALSE;
}
#endif

/* Unions the damage of the last frame into a mask of the canvas and counts
 * how many of the pixels of rect it covers. */
static int
_damage_covered(Test_Canvas *c, const Eina_Rectangle *rect)
{
   unsigned char *mask;
   int x, y, covered = 0;
   unsigned int i;

   ck_assert(!c->damage_overflow);
   mask = calloc(c->w * c->h, 1);
   ck_assert_ptr_nonnull(mask);
   for (i = 0; i < c->damage_count; i++)
     {
        const Eina_Rectangle *d = &c->damage[i];

        ck_assert_int_ge(d->x, 0);
        ck_assert_int_ge(d->y, 0);
        ck_assert_int_le(d->x + d->w, c->w);
        ck_assert_int_le(d->y + d->h, c->h);
        for (y = d->y; y < d->y + d->h; y++)
          memset(mask + (y * c->w) + d->x, 1, d->w);
     }

   for (y = rect->y; y < rect->y + rect->h; y++)
     for (x = rect->x; x < rect->x + rect->w; x++)
       covered += mask[(y * c->w) + x];
   free(mask);

   return covered;
}

static Eina_Bool
_damage_is_all(Test_Canvas *c)
{
   Eina_Rectangle all;

   EINA_RECTANGLE_SET(&all, 0, 0, c->w, c->h);
   return _damage_covered(c, &all) == (c->w * c->h);
}

static Eina_Bool
_damage_covers(Test_Canvas *c, const Eina_Rectangle *rect)
{
   return _damage_covered(c, rect) == (rect->w * rect->h);
}

/* The canvas the engine draws on has partial damage to offer only where the
 * driver tells the age of its buffers. */
static Eina_Bool
_driver_has_buffer_age(int fd)
{
   struct gbm_device *gbm;
   EGLDisplay disp;
   const char *exts;
   Eina_Bool has = EINA_FALSE;
   EGLint major, minor;
   PFNEGLGETPLATFORMDISPLAYEXTPROC get_display;

   gbm = gbm_create_device(fd);
   ck_assert_ptr_nonnull(gbm);
   get_display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
     eglGetProcAddress("eglGetPlatformDisplayEXT");
   if (get_display)
     {
        disp = get_display(EGL_PLATFORM_GBM_MESA, gbm, NULL);
        if ((disp != EGL_NO_DISPLAY) && (eglInitialize(disp, &major, &minor)))
          {
             exts = eglQueryString(disp, EGL_EXTENSIONS);
             has = (exts) && (strstr(exts, "EGL_EXT_buffer_age"));
             eglTerminate(disp);
          }
     }
   gbm_device_destroy(gbm);

   return has;
}

/* Fills every buffer and renders on until the engine has none left to draw
 * in. Returns the number of frames the consumer holds by then. */
static unsigned int
_buffers_use_up(Test_Canvas *c)
{
   c->hold = EINA_TRUE;
   if (!c->frame_count) _render(c);
   while (c->held_count < HELD_MAX)
     {
        unsigned int before = c->frame_count;

        _change_and_render(c);
        if (c->frame_count == before) break;
     }
   ck_assert_uint_lt(c->held_count, HELD_MAX);
   ck_assert_uint_ge(c->held_count, 2);

   return c->held_count;
}

static Eina_Bool
_buffer_available(Test_Canvas *c)
{
   return c->info->func.frame_buffer_available(c->info);
}

static void
_frame_release_one(Test_Canvas *c)
{
   c->release(c->held[--c->held_count]);
}

static void
_frame_release_oldest(Test_Canvas *c)
{
   c->release(c->held[0]);
   c->held_count--;
   memmove(c->held, c->held + 1, sizeof(c->held[0]) * c->held_count);
}

EFL_START_TEST(evas_test_gl_drm_first_frame)
{
   Test_Canvas *c = _canvas_new();
   Evas_Engine_GL_Drm_Frame *frame;

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);

   ck_assert_uint_eq(c->frame_count, 1);
   frame = c->held[0];
   ck_assert_ptr_nonnull(frame->bo);
   ck_assert_uint_ne(frame->id, 0);
   ck_assert_uint_eq(gbm_bo_get_width(frame->bo), c->w);
   ck_assert_uint_eq(gbm_bo_get_height(frame->bo), c->h);
   ck_assert_int_eq(frame->w, c->w);
   ck_assert_int_eq(frame->h, c->h);
   ck_assert_uint_eq(gbm_bo_get_format(frame->bo), GBM_FORMAT_XRGB8888);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
}
EFL_END_TEST

/* Only the descriptors of dmabufs: the driver opens files of its own */
static int
_dmabuf_fd_count(void)
{
   return _fd_count_on("/dmabuf:") + _fd_count_on("anon_inode:dmabuf");
}

/* The layout of a frame as a dmabuf is what the engine asked for, and each
 * export is made of new descriptors. */
EFL_START_TEST(evas_test_gl_drm_dmabuf)
{
   Test_Canvas *c = _canvas_new();
   Evas_Engine_GL_Drm_Dmabuf first, second;
   struct stat first_stat, second_stat;
   int fds;

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   fds = _dmabuf_fd_count();

   ck_assert(c->info->func.frame_dmabuf_get(c->held[0], &first));
   ck_assert(c->info->func.frame_dmabuf_get(c->held[0], &second));
   ck_assert_int_eq(_dmabuf_fd_count(), fds + 2);

   ck_assert_uint_eq(first.plane_count, 1);
   ck_assert_int_gt(first.fd[0], 2);
   ck_assert_int_eq(first.fd[1], -1);
   ck_assert_int_eq(first.fd[2], -1);
   ck_assert_int_eq(first.fd[3], -1);
   ck_assert_uint_eq(first.format, DRM_FORMAT_XRGB8888);
   ck_assert(first.modifier == DRM_FORMAT_MOD_LINEAR);
   ck_assert_int_eq(first.w, c->w);
   ck_assert_int_eq(first.h, c->h);
   ck_assert_uint_ge(first.stride[0], c->w * 4);
   ck_assert_uint_eq(first.offset[0], 0);

   /* Two descriptors of one buffer */
   ck_assert_int_ne(first.fd[0], second.fd[0]);
   ck_assert_int_eq(fstat(first.fd[0], &first_stat), 0);
   ck_assert_int_eq(fstat(second.fd[0], &second_stat), 0);
   ck_assert(first_stat.st_ino == second_stat.st_ino);
   ck_assert_uint_eq(first.stride[0], second.stride[0]);

   close(first.fd[0]);
   close(second.fd[0]);
   ck_assert_int_eq(_dmabuf_fd_count(), fds);

   _canvas_free(c);
}
EFL_END_TEST

/* The frame of a buffer that is gone has nothing to export. */
EFL_START_TEST(evas_test_gl_drm_dmabuf_gone)
{
   Test_Canvas *c = _canvas_new();
   Evas_Engine_GL_Drm_Dmabuf dmabuf;

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   _canvas_resize(c, 160, 120);
   _render(c);
   ck_assert_uint_eq(c->held_count, 2);
   ck_assert_ptr_null(c->held[0]->bo);

   memset(&dmabuf, 0xa5, sizeof(dmabuf));
   ck_assert(!c->info->func.frame_dmabuf_get(c->held[0], &dmabuf));
   ck_assert_uint_eq(dmabuf.plane_count, 0xa5a5a5a5);

   ck_assert(c->info->func.frame_dmabuf_get(c->held[1], &dmabuf));
   ck_assert_int_eq(dmabuf.w, 160);
   ck_assert_int_eq(dmabuf.h, 120);
   close(dmabuf.fd[0]);

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_orientation)
{
   Test_Canvas *c;
   Evas_Engine_GL_Drm_Frame *frame;

   READBACK_OR_RETURN();
   c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   frame = c->held[0];

   /* Rows run top to bottom: what is at the top of the canvas is in the
    * first rows of the buffer. */
   ck_assert(_pixel_is(frame, 24, 16, RED));
   ck_assert(_pixel_is(frame, c->w - 24, c->h - 16, GREEN));
   ck_assert(_pixel_is(frame, c->w - 24, 16, BLUE));
   ck_assert(_pixel_is(frame, 24, c->h - 16, BLUE));
   ck_assert(_pixel_is(frame, 64, 48, YELLOW));

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_damage)
{
   Test_Canvas *c = _canvas_new();
   Eina_Bool partial = EINA_FALSE;
   int i;

   if (!c) return;

   _render(c);
   for (i = 0; i < 12; i++)
     {
        Eina_Rectangle old = c->mover_rect;

        _mover_move(c, 20 + ((i % 2) * 40), 30 + (i * 3));
        c->frame_count = 0;
        _render(c);
        ck_assert_uint_eq(c->frame_count, 1);
        ck_assert(_damage_covers(c, &old));
        ck_assert(_damage_covers(c, &c->mover_rect));
        if (!_damage_is_all(c)) partial = EINA_TRUE;
     }

   /* The damage is what changed, not the whole canvas, as soon as the
    * driver tells how old the buffer it gives back is. */
   if (_driver_has_buffer_age(c->fd)) ck_assert(partial);

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_one_frame_per_render)
{
   Test_Canvas *c = _canvas_new();
   int i;

   if (!c) return;

   _render(c);
   ck_assert_uint_eq(c->frame_count, 1);

   for (i = 0; i < 6; i++)
     {
        _render(c);
        ck_assert_uint_eq(c->frame_count, (unsigned int)i + 1);

        _change_and_render(c);
        ck_assert_uint_eq(c->frame_count, (unsigned int)i + 2);
     }

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_frame_id)
{
   Test_Canvas *c = _canvas_new();
   int i;

   if (!c) return;

   for (i = 0; i < 20; i++) _change_and_render(c);

   /* The engine goes round a few buffers and each one keeps its name. */
   ck_assert_uint_eq(c->frame_count, 20);
   ck_assert_uint_ge(c->id_count, 1);
   ck_assert_uint_lt(c->id_count, 20);

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_no_callback)
{
   Test_Canvas *c = _canvas_new();
   int i;

   if (!c) return;

   c->info->frame.func = NULL;
   ck_assert(evas_engine_info_set(c->evas, (Evas_Engine_Info *)c->info));

   /* Frames nobody asked for must not use up the buffers, and the first
    * one somebody asks for later has to be whole: its buffer never saw
    * what was drawn in the others. */
   for (i = 0; i < 20; i++) _change_and_render(c);
   ck_assert_uint_eq(c->frame_count, 0);

   c->info->frame.func = _frame_cb;
   ck_assert(evas_engine_info_set(c->evas, (Evas_Engine_Info *)c->info));
   _change_and_render(c);
   ck_assert_uint_eq(c->frame_count, 1);
   ck_assert(_damage_is_all(c));

   _change_and_render(c);
   ck_assert_uint_eq(c->frame_count, 2);
   ck_assert(_damage_covers(c, &c->mover_rect));

   _canvas_free(c);
}
EFL_END_TEST

/* A consumer that keeps every frame must not crash or block the engine: the
 * renders it cannot draw are skipped. */
EFL_START_TEST(evas_test_gl_drm_slow_consumer)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held;

   if (!c) return;

   held = _buffers_use_up(c);
   ck_assert_uint_eq(c->frame_count, held);
   ck_assert(!_buffer_available(c));

   _change_and_render(c);
   _change_and_render(c);
   ck_assert_uint_eq(c->frame_count, held);

   _canvas_free(c);
}
EFL_END_TEST

/* A consumer that asks before it renders has no render skipped, and what
 * the engine says tells where its buffers end. */
EFL_START_TEST(evas_test_gl_drm_buffer_available)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held, before;

   if (!c) return;

   c->hold = EINA_TRUE;
   ck_assert(_buffer_available(c));
   while (_buffer_available(c))
     {
        ck_assert_uint_lt(c->held_count, HELD_MAX);
        before = c->frame_count;
        _change_and_render(c);
        ck_assert_uint_eq(c->frame_count, before + 1);
     }
   held = c->held_count;
   ck_assert_uint_ge(held, 2);

   _frame_release_one(c);
   ck_assert(_buffer_available(c));
   _change_and_render(c);
   ck_assert_uint_eq(c->held_count, held);
   ck_assert(!_buffer_available(c));
   ck_assert(_damage_covers(c, &c->mover_rect));

   _canvas_free(c);
}
EFL_END_TEST

/* Frames held across a resize do not take buffers of the new surface. The
 * resize reaches the engine with the render that follows it. */
EFL_START_TEST(evas_test_gl_drm_buffer_available_resize)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held;

   if (!c) return;

   c->hold = EINA_TRUE;
   while (_buffer_available(c))
     {
        ck_assert_uint_lt(c->held_count, HELD_MAX);
        _change_and_render(c);
     }
   held = c->held_count;
   ck_assert_uint_ge(held, 2);

   _canvas_resize(c, 160, 120);
   _render(c);
   ck_assert_uint_eq(c->frame_count, held + 1);
   ck_assert(_buffer_available(c));

   _canvas_free(c);
}
EFL_END_TEST

/* What changed while the engine could not draw comes with the next frame,
 * which is a full one, whatever triggers that render. */
EFL_START_TEST(evas_test_gl_drm_slow_consumer_recovers)
{
   Test_Canvas *c;
   unsigned int held;

   READBACK_OR_RETURN();
   c = _canvas_new();

   if (!c) return;

   held = _buffers_use_up(c);

   evas_object_color_set(c->top_left, 255, 255, 0, 255);
   _render(c);
   ck_assert_uint_eq(c->frame_count, held);

   _frame_release_one(c);
   _change_and_render(c);
   ck_assert_uint_eq(c->frame_count, held + 1);
   ck_assert(_damage_is_all(c));
   ck_assert(_pixel_is(c->held[held - 1], 24, 16, YELLOW));
   ck_assert(_pixel_is(c->held[held - 1], c->w - 24, c->h - 16, GREEN));

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_slow_consumer_damaged)
{
   Test_Canvas *c;
   unsigned int held;

   READBACK_OR_RETURN();
   c = _canvas_new();

   if (!c) return;

   held = _buffers_use_up(c);

   evas_object_color_set(c->top_left, 255, 255, 0, 255);
   _render(c);
   ck_assert_uint_eq(c->frame_count, held);

   _frame_release_one(c);
   evas_damage_rectangle_add(c->evas, 0, 0, c->w, c->h);
   _render(c);
   ck_assert_uint_eq(c->frame_count, held + 1);
   ck_assert(_damage_is_all(c));
   ck_assert(_pixel_is(c->held[held - 1], 24, 16, YELLOW));

   _canvas_free(c);
}
EFL_END_TEST

/* The consumer lets go of the oldest frame whenever it has a few, so the
 * buffers have a steady age when it stops doing so. */
EFL_START_TEST(evas_test_gl_drm_slow_consumer_steady)
{
   Test_Canvas *c;
   unsigned int held;
   int i;

   READBACK_OR_RETURN();
   c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   for (i = 0; i < 12; i++)
     {
        _change_and_render(c);
        if (c->held_count > 3) _frame_release_oldest(c);
     }
   ck_assert_uint_eq(c->held_count, 3);

   held = _buffers_use_up(c);
   evas_object_color_set(c->top_left, 255, 255, 0, 255);
   _render(c);
   ck_assert_uint_eq(c->held_count, held);

   _frame_release_oldest(c);
   _change_and_render(c);
   ck_assert_uint_eq(c->held_count, held);
   ck_assert(_damage_is_all(c));
   ck_assert(_pixel_is(c->held[held - 1], 24, 16, YELLOW));

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_resize)
{
   Test_Canvas *c;
   Evas_Engine_GL_Drm_Frame *old;

   READBACK_OR_RETURN();
   c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   old = c->held[0];
   ck_assert_ptr_nonnull(old->bo);

   _canvas_resize(c, 160, 120);
   _render(c);
   ck_assert_uint_eq(c->frame_count, 2);
   ck_assert_uint_eq(gbm_bo_get_width(c->held[1]->bo), 160);
   ck_assert_uint_eq(gbm_bo_get_height(c->held[1]->bo), 120);
   ck_assert(_damage_is_all(c));
   ck_assert(_pixel_is(c->held[1], 24, 16, RED));
   ck_assert(_pixel_is(c->held[1], 160 - 24, 120 - 16, GREEN));

   /* The buffer of the frame held across the resize went away with the
    * surface it came from. */
   ck_assert_ptr_null(old->bo);
   ck_assert_int_eq(old->w, CANVAS_W);
   ck_assert_int_eq(old->h, CANVAS_H);
   ck_assert_int_eq(c->held[1]->w, 160);
   ck_assert_int_eq(c->held[1]->h, 120);
   _held_release_all(c);

   _canvas_resize(c, 64, 48);
   c->hold = EINA_FALSE;
   _render(c);
   ck_assert_uint_eq(c->frame_count, 3);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_free_with_frame_held)
{
   Test_Canvas *c = _canvas_new();
   Evas_Engine_GL_Drm_Frame *frame;

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   frame = c->held[0];
   ck_assert_ptr_nonnull(frame->bo);

   evas_free(c->evas);
   c->evas = NULL;
   ck_assert_ptr_null(frame->bo);

   _canvas_free(c);
}
EFL_END_TEST

static void
_canvas_cycle(int resizes)
{
   Test_Canvas *c = _canvas_new();
   int i;

   if (!c) return;

   _render(c);
   for (i = 0; i < resizes; i++)
     {
        _canvas_resize(c, 64 + (i * 8), 48 + (i * 6));
        _render(c);
        ck_assert_uint_eq(c->frame_count, (unsigned int)i + 2);
     }
   _canvas_free(c);
}

/* A canvas that was resized leaves nothing behind once it is freed. */
EFL_START_TEST(evas_test_gl_drm_resize_then_free)
{
   int before, after;

   before = _render_nodes_fd_count();
   _canvas_cycle(8);
   after = _render_nodes_fd_count();

   ck_assert_int_eq(after, before);
}
EFL_END_TEST

/* How many times an id was announced */
static unsigned int
_freed_times(const Test_Canvas *c, uint64_t id)
{
   unsigned int i, times = 0;

   for (i = 0; i < c->freed_count; i++)
     {
        if (c->freed[i] == id) times++;
     }
   return times;
}

/* Frames held at the same time are in different buffers: holds some, and
 * gives them back. */
static void
_buffers_cycle(Test_Canvas *c)
{
   unsigned int i;

   c->hold = EINA_TRUE;
   for (i = 0; i < 3; i++)
     {
        _change_and_render(c);
     }
   ck_assert_uint_eq(c->held_count, 3);
   _held_release_all(c);
   c->hold = EINA_FALSE;
}

/* Each buffer given to the consumer is announced once, as the resize
 * destroys it and before a frame of the new size, and then never again. */
EFL_START_TEST(evas_test_gl_drm_buffer_free_resize)
{
   Test_Canvas *c = _canvas_new();
   unsigned int i, delivered, frames;

   if (!c) return;

   _buffers_cycle(c);
   delivered = c->id_count;
   frames = c->frame_count;
   ck_assert_uint_ge(delivered, 2);
   ck_assert_uint_eq(c->freed_count, 0);

   _canvas_resize(c, 160, 120);
   _render(c);
   ck_assert_uint_eq(c->freed_count, delivered);
   for (i = 0; i < delivered; i++)
     {
        ck_assert_uint_eq(_freed_times(c, c->ids[i]), 1);
        ck_assert_uint_eq(c->freed_at_frame[i], frames);
     }

   /* What comes after the resize is another buffer, not announced yet */
   ck_assert_uint_eq(c->id_count, delivered + 1);
   ck_assert_uint_eq(_freed_times(c, c->ids[delivered]), 0);

   _canvas_free(c);
}
EFL_END_TEST

/* The canvas that is freed announces the buffers it still has. */
EFL_START_TEST(evas_test_gl_drm_buffer_free_canvas_free)
{
   Test_Canvas *c = _canvas_new();
   unsigned int i;

   if (!c) return;

   _buffers_cycle(c);
   ck_assert_uint_ge(c->id_count, 2);
   ck_assert_uint_eq(c->freed_count, 0);

   evas_free(c->evas);
   c->evas = NULL;
   ck_assert_uint_eq(c->freed_count, c->id_count);
   for (i = 0; i < c->id_count; i++)
     {
        ck_assert_uint_eq(_freed_times(c, c->ids[i]), 1);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* The announcement comes while the consumer still holds a frame of the
 * buffer, which has no bo by then and which the consumer may release from
 * the callback, or later. */
EFL_START_TEST(evas_test_gl_drm_buffer_free_frames_held)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   _change_and_render(c);
   ck_assert_uint_eq(c->held_count, 2);

   _canvas_resize(c, 160, 120);
   _render(c);
   ck_assert_uint_eq(c->freed_count, 2);
   ck_assert_uint_eq(c->held_count, 3);
   ck_assert_ptr_null(c->held[0]->bo);
   ck_assert_ptr_null(c->held[1]->bo);
   _held_release_all(c);

   /* And released by the callback itself: not twice, not never. Valgrind
    * sees what an assertion cannot. */
   c->release_in_buffer_free = EINA_TRUE;
   _change_and_render(c);
   _change_and_render(c);
   ck_assert_uint_eq(c->held_count, 2);
   _canvas_resize(c, 64, 48);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   evas_free(c->evas);
   c->evas = NULL;
   ck_assert_uint_eq(c->held_count, 0);

   _canvas_free(c);
}
EFL_END_TEST

/* A buffer drawn while no frame was wanted was never given to anyone. */
EFL_START_TEST(evas_test_gl_drm_buffer_free_never_delivered)
{
   Test_Canvas *c = _canvas_new();
   unsigned int i, delivered;

   if (!c) return;

   /* The frames held make the next one go to another buffer, which nobody
    * draws in after: the engine reads the function when it has a frame. */
   c->hold = EINA_TRUE;
   _render(c);
   _change_and_render(c);
   delivered = c->id_count;
   ck_assert_uint_eq(delivered, 2);
   c->info->frame.func = NULL;
   _change_and_render(c);
   ck_assert_uint_eq(c->frame_count, 2);
   c->info->frame.func = _frame_cb;

   _canvas_resize(c, 160, 120);
   _render(c);
   ck_assert_uint_eq(c->freed_count, delivered);
   for (i = 0; i < delivered; i++)
     {
        ck_assert_uint_eq(_freed_times(c, c->ids[i]), 1);
     }

   evas_free(c->evas);
   c->evas = NULL;
   ck_assert_uint_eq(c->freed_count, delivered + 1);

   _canvas_free(c);
}
EFL_END_TEST

/* The function is the one set when the buffer dies. With none the canvas
 * goes on, and one set later is told of the buffers that die after. */
EFL_START_TEST(evas_test_gl_drm_buffer_free_replaced)
{
   Test_Canvas *c = _canvas_new();
   unsigned int delivered;

   if (!c) return;

   _buffers_cycle(c);
   delivered = c->id_count;

   c->info->frame.buffer_free = NULL;
   _canvas_resize(c, 160, 120);
   _render(c);
   ck_assert_uint_eq(c->freed_count, 0);

   c->info->frame.buffer_free = _buffer_free_cb;
   _buffers_cycle(c);
   ck_assert_uint_gt(c->id_count, delivered);
   _canvas_resize(c, 64, 48);
   _render(c);
   /* Not the ones of the first size, whose end nobody was told of, and not
    * the one of the last size, which is alive */
   ck_assert_uint_eq(c->freed_count, c->id_count - delivered - 1);
   ck_assert_uint_eq(_freed_times(c, c->ids[delivered - 1]), 0);

   _canvas_free(c);
}
EFL_END_TEST

#define MODIFIERS_MAX 32
/* The most that drivers take for a side */
#define MAX_SIZE 16384

/* The modifiers the driver says it can draw XRGB8888 in, that are not
 * linear. They belong to the vendor, and are found out here, never assumed. */
static unsigned int
_driver_modifiers_get(int fd, uint64_t *modifiers)
{
   struct gbm_device *gbm;
   EGLDisplay disp;
   PFNEGLGETPLATFORMDISPLAYEXTPROC get_display;
   PFNEGLQUERYDMABUFMODIFIERSEXTPROC query;
   uint64_t listed[MODIFIERS_MAX];
   EGLBoolean external_only[MODIFIERS_MAX];
   EGLint major, minor, listed_count = 0, i;
   unsigned int count = 0;

   gbm = gbm_create_device(fd);
   ck_assert_ptr_nonnull(gbm);
   get_display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
     eglGetProcAddress("eglGetPlatformDisplayEXT");
   query = (PFNEGLQUERYDMABUFMODIFIERSEXTPROC)
     eglGetProcAddress("eglQueryDmaBufModifiersEXT");
   if ((!get_display) || (!query)) goto end;

   disp = get_display(EGL_PLATFORM_GBM_MESA, gbm, NULL);
   if ((disp == EGL_NO_DISPLAY) || (!eglInitialize(disp, &major, &minor)))
     goto end;

   if (query(disp, DRM_FORMAT_XRGB8888, MODIFIERS_MAX, listed, external_only,
             &listed_count))
     {
        for (i = 0; i < listed_count; i++)
          {
             if ((external_only[i]) || (listed[i] == DRM_FORMAT_MOD_LINEAR))
               continue;

             modifiers[count++] = listed[i];
          }
     }
   eglTerminate(disp);

end:
   gbm_device_destroy(gbm);
   return count;
}

typedef struct gbm_bo *(*Gbm_Bo_Create_With_Modifiers2)
   (struct gbm_device *gbm, uint32_t w, uint32_t h, uint32_t format,
    const uint64_t *modifiers, const unsigned int count, uint32_t flags);

/* Whether the driver allocates a buffer with the modifier at that size: the
 * test asks it itself, and does not take the word of what it tests. It asks
 * as the engine does: gbm_bo_create_with_modifiers2() only exists since
 * Mesa 21.3, so it is looked up at run time, and the gbm headers the test is
 * built with may not declare it. */
static Eina_Bool
_driver_allocates(int fd, uint64_t modifier, int w, int h)
{
   Gbm_Bo_Create_With_Modifiers2 create_with_modifiers2;
   struct gbm_device *gbm = gbm_create_device(fd);
   struct gbm_bo *bo;

   ck_assert_ptr_nonnull(gbm);
   create_with_modifiers2 = (Gbm_Bo_Create_With_Modifiers2)
     dlsym(RTLD_DEFAULT, "gbm_bo_create_with_modifiers2");
   if (create_with_modifiers2)
     bo = create_with_modifiers2(gbm, w, h, GBM_FORMAT_XRGB8888,
                                 &modifier, 1, GBM_BO_USE_RENDERING);
   else
     bo = gbm_bo_create_with_modifiers(gbm, w, h, GBM_FORMAT_XRGB8888,
                                       &modifier, 1);
   if (bo) gbm_bo_destroy(bo);
   gbm_device_destroy(gbm);
   return !!bo;
}

#ifdef HAVE_DMABUF_SYNC
/* What a consumer that imports the frames does: the dmabuf goes into GL on
 * another context of the node, and is read back from a framebuffer. That
 * shows that what the layout says is what the driver can read, whatever the
 * tiling or the compression. Returns EINA_FALSE, saying why, when this
 * driver cannot be asked. */
static Eina_Bool
_reimport_pixels_get(int fd, const Evas_Engine_GL_Drm_Dmabuf *dmabuf,
                     uint32_t *pixels)
{
   static const EGLint fd_attr[4] =
     { EGL_DMA_BUF_PLANE0_FD_EXT, EGL_DMA_BUF_PLANE1_FD_EXT,
       EGL_DMA_BUF_PLANE2_FD_EXT, EGL_DMA_BUF_PLANE3_FD_EXT };
   static const EGLint offset_attr[4] =
     { EGL_DMA_BUF_PLANE0_OFFSET_EXT, EGL_DMA_BUF_PLANE1_OFFSET_EXT,
       EGL_DMA_BUF_PLANE2_OFFSET_EXT, EGL_DMA_BUF_PLANE3_OFFSET_EXT };
   static const EGLint pitch_attr[4] =
     { EGL_DMA_BUF_PLANE0_PITCH_EXT, EGL_DMA_BUF_PLANE1_PITCH_EXT,
       EGL_DMA_BUF_PLANE2_PITCH_EXT, EGL_DMA_BUF_PLANE3_PITCH_EXT };
   static const EGLint modifier_lo_attr[4] =
     { EGL_DMA_BUF_PLANE0_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_LO_EXT,
       EGL_DMA_BUF_PLANE2_MODIFIER_LO_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_LO_EXT };
   static const EGLint modifier_hi_attr[4] =
     { EGL_DMA_BUF_PLANE0_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE1_MODIFIER_HI_EXT,
       EGL_DMA_BUF_PLANE2_MODIFIER_HI_EXT, EGL_DMA_BUF_PLANE3_MODIFIER_HI_EXT };
   static const EGLint config_attr[] =
     { EGL_RENDERABLE_TYPE, EGL_OPENGL_ES2_BIT, EGL_NONE };
   static const EGLint context_attr[] = { EGL_CONTEXT_CLIENT_VERSION, 2, EGL_NONE };
   PFNEGLGETPLATFORMDISPLAYEXTPROC get_display;
   PFNEGLCREATEIMAGEKHRPROC create_image;
   PFNEGLDESTROYIMAGEKHRPROC destroy_image;
   PFNGLEGLIMAGETARGETTEXTURE2DOESPROC image_target;
   struct gbm_device *gbm;
   EGLDisplay disp;
   EGLContext context;
   EGLConfig config;
   EGLImageKHR image;
   EGLint attr[64], major, minor, configs = 0;
   GLuint texture, framebuffer;
   uint8_t *rgba;
   const char *exts;
   Eina_Bool read = EINA_FALSE;
   unsigned int i;
   int n = 0, x, y;

   get_display = (PFNEGLGETPLATFORMDISPLAYEXTPROC)
     eglGetProcAddress("eglGetPlatformDisplayEXT");
   create_image = (PFNEGLCREATEIMAGEKHRPROC)eglGetProcAddress("eglCreateImageKHR");
   destroy_image = (PFNEGLDESTROYIMAGEKHRPROC)eglGetProcAddress("eglDestroyImageKHR");
   image_target = (PFNGLEGLIMAGETARGETTEXTURE2DOESPROC)
     eglGetProcAddress("glEGLImageTargetTexture2DOES");
   if ((!get_display) || (!create_image) || (!destroy_image) || (!image_target))
     {
        fprintf(stderr, "gl_drm: no EGL image functions to read the frame back\n");
        return EINA_FALSE;
     }

   gbm = gbm_create_device(fd);
   ck_assert_ptr_nonnull(gbm);
   disp = get_display(EGL_PLATFORM_GBM_MESA, gbm, NULL);
   ck_assert(disp != EGL_NO_DISPLAY);
   ck_assert(eglInitialize(disp, &major, &minor));
   exts = eglQueryString(disp, EGL_EXTENSIONS);
   if ((!strstr(exts, "EGL_EXT_image_dma_buf_import")) ||
       (!strstr(exts, "EGL_EXT_image_dma_buf_import_modifiers")) ||
       (!strstr(exts, "EGL_KHR_surfaceless_context")))
     {
        fprintf(stderr, "gl_drm: this EGL cannot import dmabufs with modifiers\n");
        goto terminate;
     }

   ck_assert(eglBindAPI(EGL_OPENGL_ES_API));
   ck_assert(eglChooseConfig(disp, config_attr, &config, 1, &configs));
   ck_assert_int_eq(configs, 1);
   context = eglCreateContext(disp, config, EGL_NO_CONTEXT, context_attr);
   ck_assert(context != EGL_NO_CONTEXT);
   ck_assert(eglMakeCurrent(disp, EGL_NO_SURFACE, EGL_NO_SURFACE, context));

   attr[n++] = EGL_WIDTH;
   attr[n++] = dmabuf->w;
   attr[n++] = EGL_HEIGHT;
   attr[n++] = dmabuf->h;
   attr[n++] = EGL_LINUX_DRM_FOURCC_EXT;
   attr[n++] = dmabuf->format;
   for (i = 0; i < dmabuf->plane_count; i++)
     {
        attr[n++] = fd_attr[i];
        attr[n++] = dmabuf->fd[i];
        attr[n++] = offset_attr[i];
        attr[n++] = dmabuf->offset[i];
        attr[n++] = pitch_attr[i];
        attr[n++] = dmabuf->stride[i];
        attr[n++] = modifier_lo_attr[i];
        attr[n++] = dmabuf->modifier & 0xffffffff;
        attr[n++] = modifier_hi_attr[i];
        attr[n++] = dmabuf->modifier >> 32;
     }
   attr[n++] = EGL_NONE;

   image = create_image(disp, EGL_NO_CONTEXT, EGL_LINUX_DMA_BUF_EXT, NULL, attr);
   ck_assert_msg(image != EGL_NO_IMAGE_KHR,
                 "the driver cannot import what the frame says it is: %#x",
                 eglGetError());

   glGenTextures(1, &texture);
   glBindTexture(GL_TEXTURE_2D, texture);
   image_target(GL_TEXTURE_2D, image);
   glGenFramebuffers(1, &framebuffer);
   glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
   glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                          texture, 0);
   if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
     fprintf(stderr, "gl_drm: the imported frame cannot be a framebuffer\n");
   else
     {
        rgba = malloc((size_t)dmabuf->w * dmabuf->h * 4);
        ck_assert_ptr_nonnull(rgba);
        glReadPixels(0, 0, dmabuf->w, dmabuf->h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
        ck_assert_int_eq(glGetError(), GL_NO_ERROR);
        for (y = 0; y < dmabuf->h; y++)
          {
             for (x = 0; x < dmabuf->w; x++)
               {
                  const uint8_t *p = rgba + (((size_t)y * dmabuf->w) + x) * 4;

                  pixels[(y * dmabuf->w) + x] = (p[0] << 16) | (p[1] << 8) | p[2];
               }
          }
        free(rgba);
        read = EINA_TRUE;
     }

   glBindFramebuffer(GL_FRAMEBUFFER, 0);
   glDeleteFramebuffers(1, &framebuffer);
   glDeleteTextures(1, &texture);
   destroy_image(disp, image);
   eglMakeCurrent(disp, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
   eglDestroyContext(disp, context);

terminate:
   eglTerminate(disp);
   eglReleaseThread();
   gbm_device_destroy(gbm);
   return read;
}

static void
_reimport_pixels_check(Test_Canvas *c, const Evas_Engine_GL_Drm_Dmabuf *dmabuf,
                       Eina_Bool *proven)
{
   uint32_t *pixels = malloc((size_t)dmabuf->w * dmabuf->h * sizeof(uint32_t));

   ck_assert_ptr_nonnull(pixels);
   if (_reimport_pixels_get(c->fd, dmabuf, pixels))
     {
        /* Rows run top to bottom: the red rectangle is in the first rows */
        ck_assert_uint_eq(pixels[(16 * dmabuf->w) + 24], RED);
        ck_assert_uint_eq(pixels[((dmabuf->h - 16) * dmabuf->w) + dmabuf->w - 24],
                          GREEN);
        ck_assert_uint_eq(pixels[(16 * dmabuf->w) + dmabuf->w - 24], BLUE);
        ck_assert_uint_eq(pixels[((dmabuf->h - 16) * dmabuf->w) + 24], BLUE);
        ck_assert_uint_eq(pixels[(48 * dmabuf->w) + 64], YELLOW);
        *proven = EINA_TRUE;
     }
   free(pixels);
}
#endif

static Eina_Bool
_modifier_listed(const uint64_t *list, unsigned int count, uint64_t modifier)
{
   unsigned int i;

   for (i = 0; i < count; i++)
     {
        if (list[i] == modifier) return EINA_TRUE;
     }
   return EINA_FALSE;
}

/* Every plane is described: a descriptor of a dmabuf that holds it, a
 * stride and an offset inside it, and no descriptor for the rest. */
static void
_dmabuf_planes_check(const Evas_Engine_GL_Drm_Dmabuf *dmabuf)
{
   unsigned int i;

   ck_assert_uint_ge(dmabuf->plane_count, 1);
   ck_assert_uint_le(dmabuf->plane_count, 4);
   ck_assert_uint_eq(dmabuf->format, DRM_FORMAT_XRGB8888);
   for (i = 0; i < 4; i++)
     {
        off_t size;

        if (i >= dmabuf->plane_count)
          {
             ck_assert_int_eq(dmabuf->fd[i], -1);
             continue;
          }

        ck_assert_int_gt(dmabuf->fd[i], 2);
        size = lseek(dmabuf->fd[i], 0, SEEK_END);
        ck_assert_int_gt(size, 0);
        ck_assert_uint_gt(dmabuf->stride[i], 0);
        ck_assert((off_t)dmabuf->offset[i] < size);
     }
   ck_assert_uint_ge(dmabuf->stride[0], dmabuf->w * 4);
   ck_assert_uint_eq(dmabuf->offset[0], 0);
}

static void
_dmabuf_close(Evas_Engine_GL_Drm_Dmabuf *dmabuf)
{
   unsigned int i;

   for (i = 0; i < dmabuf->plane_count; i++)
     {
        close(dmabuf->fd[i]);
     }
}

/* The default is linear, as before: it is what a consumer that maps the
 * frame needs, and what every importer takes. */
EFL_START_TEST(evas_test_gl_drm_modifiers_default)
{
   Test_Canvas *c = _canvas_new();
   Evas_Engine_GL_Drm_Dmabuf dmabuf;

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert(c->info->func.frame_dmabuf_get(c->held[0], &dmabuf));
   ck_assert(dmabuf.modifier == DRM_FORMAT_MOD_LINEAR);
   ck_assert_uint_eq(dmabuf.plane_count, 1);
   _dmabuf_planes_check(&dmabuf);
   _dmabuf_close(&dmabuf);

   _canvas_free(c);
}
EFL_END_TEST

/* A list with nothing but linear is the default. */
EFL_START_TEST(evas_test_gl_drm_modifiers_linear_only)
{
   static const uint64_t linear[] = { DRM_FORMAT_MOD_LINEAR };
   Test_Canvas *c = _canvas_new_with(linear, 1);
   Evas_Engine_GL_Drm_Dmabuf dmabuf;

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert(c->info->func.frame_dmabuf_get(c->held[0], &dmabuf));
   ck_assert(dmabuf.modifier == DRM_FORMAT_MOD_LINEAR);
   ck_assert_uint_eq(dmabuf.plane_count, 1);
   _dmabuf_close(&dmabuf);

   _canvas_free(c);
}
EFL_END_TEST

/* Each modifier the driver lists is what the frame says it has, with every
 * plane described, and the pixels are those that were drawn. */
EFL_START_TEST(evas_test_gl_drm_modifiers_listed)
{
   Test_Canvas *probe = _canvas_new();
   uint64_t listed[MODIFIERS_MAX];
   unsigned int count, i;
   Eina_Bool proven = EINA_FALSE;
   int fd;

   if (!probe) return;

   fd = probe->fd;
   count = _driver_modifiers_get(fd, listed);
   if (!count)
     {
        fprintf(stderr, "gl_drm: skipped, the driver offers no other modifier than linear\n");
        _canvas_free(probe);
        return;
     }

   for (i = 0; i < count; i++)
     {
        Test_Canvas other = { 0 };
        Evas_Engine_GL_Drm_Dmabuf dmabuf;

        other.modifiers = &listed[i];
        other.modifier_count = 1;
        ck_assert(_canvas_open_on(&other, fd));
        other.hold = EINA_TRUE;
        _render(&other);
        ck_assert_uint_eq(other.held_count, 1);

        ck_assert(other.info->func.frame_dmabuf_get(other.held[0], &dmabuf));
        fprintf(stderr, "gl_drm: modifier %#llx gives %u planes\n",
                (unsigned long long)listed[i], dmabuf.plane_count);
        ck_assert(dmabuf.modifier == listed[i]);
        _dmabuf_planes_check(&dmabuf);
#ifdef HAVE_DMABUF_SYNC
        _reimport_pixels_check(&other, &dmabuf, &proven);
#endif
        _dmabuf_close(&dmabuf);

        evas_free(other.evas);
        _held_release_all(&other);
     }
   if (!proven)
     fprintf(stderr, "gl_drm: the content of the frames could not be read back\n");

   _canvas_free(probe);
}
EFL_END_TEST

/* With the whole list the driver chooses, and what it chose is in the
 * list, and again after a resize makes another surface. */
EFL_START_TEST(evas_test_gl_drm_modifiers_all_listed)
{
   Test_Canvas *probe = _canvas_new();
   uint64_t listed[MODIFIERS_MAX];
   unsigned int count;
   Test_Canvas other = { 0 };
   Evas_Engine_GL_Drm_Dmabuf dmabuf;

   if (!probe) return;

   count = _driver_modifiers_get(probe->fd, listed);
   if (!count)
     {
        fprintf(stderr, "gl_drm: skipped, the driver offers no other modifier than linear\n");
        _canvas_free(probe);
        return;
     }

   other.modifiers = listed;
   other.modifier_count = count;
   ck_assert(_canvas_open_on(&other, probe->fd));
   other.hold = EINA_TRUE;
   _render(&other);
   ck_assert(other.info->func.frame_dmabuf_get(other.held[0], &dmabuf));
   ck_assert(_modifier_listed(listed, count, dmabuf.modifier));
   _dmabuf_close(&dmabuf);

   _canvas_resize(&other, 160, 120);
   _render(&other);
   ck_assert_uint_eq(other.held_count, 2);
   ck_assert(other.info->func.frame_dmabuf_get(other.held[1], &dmabuf));
   ck_assert(_modifier_listed(listed, count, dmabuf.modifier));
   ck_assert_int_eq(dmabuf.w, 160);
   _dmabuf_planes_check(&dmabuf);
   _dmabuf_close(&dmabuf);

   evas_free(other.evas);
   _held_release_all(&other);
   _canvas_free(probe);
}
EFL_END_TEST

/* A list of nothing the driver draws in is a canvas that is not made, said
 * so, and what is made already is not hurt. */
EFL_START_TEST(evas_test_gl_drm_modifiers_bogus)
{
   static const uint64_t bogus[] = { 0x00ffee0123456789ULL, 0x00ffee0123456788ULL };
   Test_Canvas *c = _canvas_new();
   Test_Canvas other = { 0 };
   int nodes, dmabufs;

   if (!c) return;

   _render(c);
   nodes = _render_nodes_fd_count();
   dmabufs = _fd_count_on("/dmabuf:") + _fd_count_on("anon_inode:dmabuf");

   other.modifiers = bogus;
   other.modifier_count = 2;
   ck_assert(!_canvas_open_on(&other, c->fd));
   ck_assert_ptr_null(other.evas);
   /* The engine says why */
   ck_assert_uint_ge(c->warnings, 1);
   c->warnings = 0;
   ck_assert_int_eq(_render_nodes_fd_count(), nodes);
   ck_assert_int_eq(_fd_count_on("/dmabuf:") + _fd_count_on("anon_inode:dmabuf"),
                    dmabufs);

   /* The canvas that was there goes on, and so does another that asks for
    * what can be had */
   _change_and_render(c);
   ck_assert_uint_eq(c->frame_count, 2);
   ck_assert_uint_eq(c->warnings, 0);

   other.modifiers = NULL;
   other.modifier_count = 0;
   ck_assert(_canvas_open_on(&other, c->fd));
   evas_free(other.evas);

   _canvas_free(c);
}
EFL_END_TEST

/* The same, with no other canvas to share the driver with: nothing is left
 * behind that a canvas that works afterwards trips on. */
EFL_START_TEST(evas_test_gl_drm_modifiers_bogus_first)
{
   static const uint64_t bogus[] = { 0x00ffee0123456789ULL };
   Test_Canvas *c = _canvas_new();
   Test_Canvas other = { 0 };
   int fd, nodes;

   if (!c) return;

   fd = c->fd;
   evas_free(c->evas);
   c->evas = NULL;
   nodes = _render_nodes_fd_count();

   other.modifiers = bogus;
   other.modifier_count = 1;
   ck_assert(!_canvas_open_on(&other, fd));
   c->warnings = 0;
   ck_assert_int_eq(_render_nodes_fd_count(), nodes);

   other.modifiers = NULL;
   other.modifier_count = 0;
   ck_assert(_canvas_open_on(&other, fd));
   other.hold = EINA_TRUE;
   _render(&other);
   ck_assert_uint_eq(other.held_count, 1);
   evas_free(other.evas);
   _held_release_all(&other);

   _canvas_free(c);
}
EFL_END_TEST

/* A list the driver cannot allocate at some size gives no frame at that
 * size, says so once and not at each render, and works again at a size it
 * can. With linear in the list, the frames go on, linear. */
EFL_START_TEST(evas_test_gl_drm_modifiers_unallocatable_size)
{
   Test_Canvas *probe = _canvas_new();
   uint64_t listed[MODIFIERS_MAX], with_linear[2];
   Test_Canvas other = { 0 };
   Evas_Engine_GL_Drm_Dmabuf dmabuf;
   unsigned int count, i, bad = 0;
   int size;
   Eina_Bool found = EINA_FALSE;

   if (!probe) return;

   count = _driver_modifiers_get(probe->fd, listed);
   if (!count)
     {
        fprintf(stderr, "gl_drm: skipped, the driver offers no other modifier than linear\n");
        _canvas_free(probe);
        return;
     }

   /* A modifier that cannot be had at a size where linear can: the sizes
    * from the smallest, one allocation at a time and given back, until the
    * first. Few drivers go as far as the sizes that cost much memory. */
   for (size = 256; (!found) && (size <= MAX_SIZE); size *= 2)
     {
        if (!_driver_allocates(probe->fd, DRM_FORMAT_MOD_LINEAR, size, size))
          break;

        for (i = 0; i < count; i++)
          {
             if (_driver_allocates(probe->fd, listed[i], size, size)) continue;

             bad = i;
             found = EINA_TRUE;
             break;
          }
     }
   if (!found)
     {
        fprintf(stderr, "gl_drm: skipped, no modifier is refused at a size where linear is not\n");
        _canvas_free(probe);
        return;
     }
   size /= 2;

   /* At a size it cannot allocate, a list that the driver lists is not
    * made into a canvas, which the caller can try again, and is with
    * linear to fall back to */
   other.modifiers = &listed[bad];
   other.modifier_count = 1;
   other.w = other.h = size;
   ck_assert(!_canvas_open_on(&other, probe->fd));
   ck_assert_uint_ge(probe->warnings, 1);
   probe->warnings = 0;
   with_linear[0] = listed[bad];
   with_linear[1] = DRM_FORMAT_MOD_LINEAR;
   memset(&other, 0, sizeof(other));
   other.modifiers = with_linear;
   other.modifier_count = 2;
   other.w = other.h = size;
   ck_assert(_canvas_open_on(&other, probe->fd));
   evas_free(other.evas);
   probe->warnings = 0;

   memset(&other, 0, sizeof(other));
   other.modifiers = &listed[bad];
   other.modifier_count = 1;
   ck_assert(_canvas_open_on(&other, probe->fd));
   other.hold = EINA_TRUE;
   _render(&other);
   ck_assert_uint_eq(other.held_count, 1);
   _held_release_all(&other);
   ck_assert_uint_eq(probe->warnings, 0);

   _canvas_resize(&other, size, size);
   for (i = 0; i < 3; i++)
     {
        _render(&other);
        _mover_move(&other, 20 + i, 30);
     }
   ck_assert_uint_eq(other.frame_count, 1);
   /* Once, whatever the number of renders */
   ck_assert_uint_eq(probe->warnings, 1);
   probe->warnings = 0;

   _canvas_resize(&other, 160, 120);
   _render(&other);
   ck_assert_uint_eq(other.frame_count, 2);
   ck_assert(other.info->func.frame_dmabuf_get(other.held[0], &dmabuf));
   ck_assert(dmabuf.modifier == listed[bad]);
   _dmabuf_close(&dmabuf);
   _held_release_all(&other);

   /* Linear to fall back to */
   evas_free(other.evas);
   memset(&other, 0, sizeof(other));
   other.modifiers = with_linear;
   other.modifier_count = 2;
   ck_assert(_canvas_open_on(&other, probe->fd));
   other.hold = EINA_TRUE;
   _canvas_resize(&other, size, size);
   _render(&other);
   ck_assert_uint_eq(other.frame_count, 1);
   ck_assert(other.info->func.frame_dmabuf_get(other.held[0], &dmabuf));
   ck_assert(dmabuf.modifier == DRM_FORMAT_MOD_LINEAR);
   _dmabuf_close(&dmabuf);
   _held_release_all(&other);
   _canvas_resize(&other, 160, 120);
   _render(&other);
   ck_assert_uint_ge(other.frame_count, 1);
   probe->warnings = 0;

   evas_free(other.evas);
   _held_release_all(&other);
   _canvas_free(probe);
}
EFL_END_TEST

/* A modifier the driver does not know next to linear is a request for
 * linear. */
EFL_START_TEST(evas_test_gl_drm_modifiers_bogus_and_linear)
{
   static const uint64_t list[] = { 0x00ffee0123456789ULL, DRM_FORMAT_MOD_LINEAR };
   Test_Canvas *c = _canvas_new_with(list, 2);
   Evas_Engine_GL_Drm_Dmabuf dmabuf;

   if (!c) return;

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert(c->info->func.frame_dmabuf_get(c->held[0], &dmabuf));
   ck_assert(dmabuf.modifier == DRM_FORMAT_MOD_LINEAR);
   ck_assert_uint_eq(dmabuf.plane_count, 1);
   _dmabuf_close(&dmabuf);

   _canvas_free(c);
}
EFL_END_TEST

/* A count with no list is a mistake, not a request. */
EFL_START_TEST(evas_test_gl_drm_modifiers_count_without_list)
{
   Test_Canvas *c = _canvas_new();
   Test_Canvas other = { 0 };

   if (!c) return;

   other.modifier_count = 2;
   ck_assert(!_canvas_open_on(&other, c->fd));
   ck_assert_uint_ge(c->warnings, 1);
   c->warnings = 0;

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_no_card_node)
{
   Test_Canvas *c;
   int before;

   before = _fd_count_on("/dev/dri/card");
   c = _canvas_new();
   if (!c) return;

   _render(c);
   _canvas_resize(c, 160, 120);
   _render(c);
   ck_assert_uint_eq(c->frame_count, 2);
   ck_assert_int_eq(_fd_count_on("/dev/dri/card"), before);

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_same_node)
{
   Test_Canvas *c = _canvas_new(), *other;
   int fd;

   if (!c) return;

   other = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(other);
   ck_assert(_canvas_open_on(other, c->fd));

   _render(c);
   _render(other);
   ck_assert_uint_eq(c->frame_count, 1);
   ck_assert_uint_eq(other->frame_count, 1);

   /* One gbm device serves the process: another descriptor, even of the
    * same node, is refused and not silently mixed up with it. */
   fd = dup(c->fd);
   ck_assert_int_ge(fd, 0);
   EXPECT_ERROR_START;
   ck_assert(!_canvas_open_on(&(Test_Canvas){ 0 }, fd));
   EXPECT_ERROR_END;
   close(fd);
   eina_log_print_cb_set(_log_count_cb, c);

   _canvas_free(other);
   _canvas_free(c);
}
EFL_END_TEST

/* A new vector object is drawn, and then removed. */
static void
_vg_render_check(Test_Canvas *c, unsigned int rgb)
{
   Evas_Object *vg;
   Evas_Vg_Node *root, *shape;

   vg = evas_object_vg_add(c->evas);
   evas_object_resize(vg, c->w, c->h);
   evas_object_show(vg);
   root = evas_vg_container_add(vg);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_rect(shape, 20, 20, 60, 50, 0, 0);
   evas_vg_node_color_set(shape, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff,
                          rgb & 0xff, 255);
   evas_object_vg_root_node_set(vg, root);

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 40, 40, rgb));
   _held_release_all(c);
   evas_object_del(vg);
}

/* Vector objects are drawn on a canvas made after the previous one, and
 * its GL context, are gone. */
EFL_START_TEST(evas_test_gl_drm_vg_canvas_after_canvas)
{
   Test_Canvas *c;
   int i;

   READBACK_OR_RETURN();
   for (i = 0; i < 3; i++)
     {
        c = _canvas_new();
        if (!c) return;
        _vg_render_check(c, RED);
        _canvas_free(c);
     }
}
EFL_END_TEST

/* Each canvas has a GL context of its own, and a canvas makes a new one
 * before freeing the old when its alpha changes. */
EFL_START_TEST(evas_test_gl_drm_vg_two_contexts)
{
   Test_Canvas *first, *second;

   READBACK_OR_RETURN();
   first = _canvas_new();
   if (!first) return;
   _vg_render_check(first, RED);

   /* On the descriptor of the first one, which the second keeps */
   second = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(second);
   ck_assert(_canvas_open_on(second, first->fd));
   second->owns_fd = first->owns_fd;
   first->owns_fd = EINA_FALSE;
   _vg_render_check(second, GREEN);
   _vg_render_check(first, YELLOW);
   _canvas_free(first);
   _vg_render_check(second, RED);

   second->info->info.destination_alpha = EINA_TRUE;
   second->info->info.format = DRM_FORMAT_ARGB8888;
   ck_assert(evas_engine_info_set(second->evas, (Evas_Engine_Info *)second->info));
   _vg_render_check(second, GREEN);

   _canvas_free(second);
}
EFL_END_TEST

/* Asking for a node with a DRM device set to none is refused; the same
 * request while the gbm device was made from a real device (which would
 * hand the card's gbm to a canvas that gave no node) needs such a device
 * and cannot be run here. */
/* A canvas with no device cannot be rotated: the damage is in canvas
 * coordinates and the buffer would not be. */
EFL_START_TEST(evas_test_gl_drm_rotation_refused)
{
   Test_Canvas *c = _canvas_new();
   Test_Canvas other = { 0 };

   if (!c) return;

   EXPECT_ERROR_START;
   other.rotation = 90;
   ck_assert(!_canvas_open_on(&other, c->fd));
   EXPECT_ERROR_END;
   eina_log_print_cb_set(_log_count_cb, c);

   /* Evas does not look at what an update answers: what shows is that the
    * canvas goes on with the buffers it had. */
   c->hold = EINA_TRUE;
   EXPECT_ERROR_START;
   c->info->info.rotation = 90;
   evas_engine_info_set(c->evas, (Evas_Engine_Info *)c->info);
   EXPECT_ERROR_END;
   eina_log_print_cb_set(_log_count_cb, c);

   _render(c);
   ck_assert_uint_eq(c->frame_count, 1);
   ck_assert_uint_eq(gbm_bo_get_width(c->held[0]->bo), c->w);
   ck_assert_uint_eq(gbm_bo_get_height(c->held[0]->bo), c->h);
   c->info->info.rotation = 0;

   _canvas_free(c);
}
EFL_END_TEST

/* An image object of IMAGE_W by IMAGE_H pixels, one color on its left half
 * and another on its right half. Turned by 90 degrees it shows IMAGE_H by
 * IMAGE_W, the color of its left half on top. */
#define IMAGE_W 32
#define IMAGE_H 16
#define IMAGE_Y 56

static unsigned int *
_split_image_data(unsigned int left, unsigned int right)
{
   unsigned int *data = malloc(sizeof(unsigned int) * IMAGE_W * IMAGE_H);
   int x, y;

   ck_assert_ptr_nonnull(data);
   for (y = 0; y < IMAGE_H; y++)
     for (x = 0; x < IMAGE_W; x++)
       data[(y * IMAGE_W) + x] = 0xff000000 | ((x < (IMAGE_W / 2)) ? left : right);
   return data;
}

/* Renders and, where the frame can be read, checks that the turned image
 * has the color of its left half on top and the other below, over its whole
 * size and not more. */
static void
_turned_image_check(Test_Canvas *c, unsigned int top, unsigned int bottom)
{
   _render(c);
   ck_assert_uint_ge(c->held_count, 1);
#ifdef HAVE_DMABUF_SYNC
   {
      Evas_Engine_GL_Drm_Frame *frame = c->held[c->held_count - 1];

      ck_assert(_pixel_is(frame, 1, IMAGE_Y + 1, top));
      ck_assert(_pixel_is(frame, IMAGE_H - 2, IMAGE_Y + (IMAGE_W / 2) - 2, top));
      ck_assert(_pixel_is(frame, 1, IMAGE_Y + (IMAGE_W / 2) + 1, bottom));
      ck_assert(_pixel_is(frame, IMAGE_H - 2, IMAGE_Y + IMAGE_W - 2, bottom));
      /* Not as wide as the image was before it was turned */
      ck_assert(_pixel_is(frame, IMAGE_H + 4, IMAGE_Y + 2, BLUE));
   }
#endif
   _held_release_all(c);
}

/* Orienting an image object makes the engine a new image around the same
 * pixels as the one it replaces. Giving the object other pixels afterwards
 * frees that image, and the object must be able to do it again and again,
 * with the pixels coming out turned every time. */
EFL_START_TEST(evas_test_gl_drm_image_orient_new_data)
{
   Test_Canvas *c = _canvas_new();
   unsigned int *first, *second;
   Evas_Object *image;
   int i;

   if (!c) return;

   c->hold = EINA_TRUE;
   first = _split_image_data(RED, GREEN);
   second = _split_image_data(GREEN, RED);
   image = evas_object_image_filled_add(c->evas);
   evas_object_image_size_set(image, IMAGE_W, IMAGE_H);
   evas_object_image_data_set(image, first);
   evas_object_move(image, 0, IMAGE_Y);
   evas_object_resize(image, IMAGE_W, IMAGE_H);
   evas_object_show(image);
   _render(c);
   _held_release_all(c);

   evas_object_image_orient_set(image, EVAS_IMAGE_ORIENT_90);
   evas_object_resize(image, IMAGE_H, IMAGE_W);
   _turned_image_check(c, RED, GREEN);

   for (i = 0; i < 4; i++)
     {
        Eina_Bool odd = i & 1;

        evas_object_image_data_set(image, odd ? first : second);
        evas_object_image_data_update_add(image, 0, 0, IMAGE_W, IMAGE_H);
        /* The update region is in pixels of the image, not turned like it */
        evas_damage_rectangle_add(c->evas, 0, IMAGE_Y, IMAGE_W, IMAGE_W);
        _turned_image_check(c, odd ? RED : GREEN, odd ? GREEN : RED);
     }

   evas_object_del(image);
   _render(c);
   _held_release_all(c);
   free(first);
   free(second);
   _canvas_free(c);
}
EFL_END_TEST

/* What Enlightenment hands the engine for a client's dmabuf, as
 * evas_native_common.h has it at EVAS_DMABUF_ATTRIBUTE_VERSION 1. */
typedef struct _Test_Dmabuf_Attributes
{
   int version;
   int32_t width;
   int32_t height;
   uint32_t format;
   uint32_t flags;
   int n_planes;
   int fd[4];
   uint32_t offset[4];
   uint32_t stride[4];
   uint64_t modifier[4];
} Test_Dmabuf_Attributes;

/* NV12 colors of about red and green, as Y, U, V. */
static const unsigned char nv12_red[3] = { 81, 90, 240 };
static const unsigned char nv12_green[3] = { 145, 54, 34 };

/* The RGB of an NV12 color by the default of EGL_EXT_image_dma_buf_import:
 * ITU-R BT.601, narrow range. */
static unsigned int
_nv12_rgb(const unsigned char *yuv)
{
   double y = 1.164 * (yuv[0] - 16), u = yuv[1] - 128, v = yuv[2] - 128;
   double rgb[3] = { y + (1.596 * v), y - (0.813 * v) - (0.391 * u), y + (2.018 * u) };
   unsigned int pixel = 0;
   int i;

   for (i = 0; i < 3; i++)
     {
        int c = (int)(rgb[i] + 0.5);

        if (c < 0) c = 0;
        if (c > 255) c = 255;
        pixel |= (unsigned int)c << (16 - (8 * i));
     }
   return pixel;
}

#ifdef HAVE_DMABUF_SYNC
/* Within 2 per channel: drivers round the conversion their own way. */
static Eina_Bool
_pixel_near(Evas_Engine_GL_Drm_Frame *frame, int x, int y, unsigned int rgb)
{
   unsigned int got = _pixel_get(frame, x, y);
   int shift;

   for (shift = 0; shift < 24; shift += 8)
     {
        int a = (got >> shift) & 0xff, b = (rgb >> shift) & 0xff;

        if (abs(a - b) > 2)
          {
             fprintf(stderr, "pixel %d,%d is %06x, expected about %06x\n", x, y, got, rgb);
             return EINA_FALSE;
          }
     }
   return EINA_TRUE;
}
#endif

/* A linear NV12 buffer of IMAGE_W x IMAGE_H, nv12_red on the left and
 * nv12_green on the right: the Y plane, then the interleaved UV plane, in a
 * single R8 allocation, as a video decoder lays them out. */
static struct gbm_bo *
_nv12_bo_new(struct gbm_device *gbm)
{
   struct gbm_bo *bo;
   unsigned char *map;
   void *map_data = NULL;
   uint32_t stride = 0;
   int x, y;

   bo = gbm_bo_create(gbm, IMAGE_W, IMAGE_H * 3 / 2, GBM_FORMAT_R8,
                      GBM_BO_USE_LINEAR | GBM_BO_USE_RENDERING);
   if (!bo) return NULL;
   map = gbm_bo_map(bo, 0, 0, IMAGE_W, IMAGE_H * 3 / 2, GBM_BO_TRANSFER_WRITE,
                    &stride, &map_data);
   ck_assert_ptr_nonnull(map);
   for (y = 0; y < IMAGE_H; y++)
     for (x = 0; x < IMAGE_W; x++)
       map[(y * stride) + x] = ((x < (IMAGE_W / 2)) ? nv12_red : nv12_green)[0];
   for (y = 0; y < (IMAGE_H / 2); y++)
     for (x = 0; x < IMAGE_W; x += 2)
       {
          const unsigned char *yuv = (x < (IMAGE_W / 2)) ? nv12_red : nv12_green;
          unsigned char *uv = map + ((IMAGE_H + y) * stride) + x;

          uv[0] = yuv[1];
          uv[1] = yuv[2];
       }
   gbm_bo_unmap(bo, map_data);
   return bo;
}

/* A YUV dmabuf is drawn in the RGB it stands for, not as its bare planes. */
EFL_START_TEST(evas_test_gl_drm_dmabuf_nv12)
{
   Test_Canvas *c = _canvas_new();
   Test_Dmabuf_Attributes attr = { 0 };
   Evas_Native_Surface ns = { 0 };
   struct gbm_device *gbm;
   struct gbm_bo *bo;
   Evas_Object *image;
   int resource;

   if (!c) return;

   gbm = gbm_create_device(c->fd);
   ck_assert_ptr_nonnull(gbm);
   bo = _nv12_bo_new(gbm);
   if (!bo)
     {
        fprintf(stderr, "gl_drm: skipped, the driver cannot allocate a linear R8 buffer\n");
        gbm_device_destroy(gbm);
        _canvas_free(c);
        return;
     }

   attr.version = 1;
   attr.width = IMAGE_W;
   attr.height = IMAGE_H;
   attr.format = DRM_FORMAT_NV12;
   attr.n_planes = 2;
   attr.fd[0] = attr.fd[1] = gbm_bo_get_fd(bo);
   attr.offset[1] = gbm_bo_get_stride(bo) * IMAGE_H;
   attr.stride[0] = attr.stride[1] = gbm_bo_get_stride(bo);
   attr.modifier[0] = attr.modifier[1] = DRM_FORMAT_MOD_INVALID;
   ns.version = EVAS_NATIVE_SURFACE_VERSION;
   ns.type = EVAS_NATIVE_SURFACE_WL_DMABUF;
   ns.data.wl_dmabuf.attr = &attr;
   /* Only told apart from other buffers, never used as a wl_resource */
   ns.data.wl_dmabuf.resource = &resource;

   c->hold = EINA_TRUE;
   image = evas_object_image_filled_add(c->evas);
   evas_object_image_size_set(image, IMAGE_W, IMAGE_H);
   evas_object_image_native_surface_set(image, &ns);
   ck_assert_int_eq(evas_object_image_load_error_get(image), EVAS_LOAD_ERROR_NONE);
   evas_object_move(image, 0, IMAGE_Y);
   evas_object_resize(image, IMAGE_W, IMAGE_H);
   evas_object_show(image);
   _render(c);
   ck_assert_uint_ge(c->held_count, 1);
#ifdef HAVE_DMABUF_SYNC
   {
      Evas_Engine_GL_Drm_Frame *frame = c->held[c->held_count - 1];

      ck_assert(_pixel_near(frame, 2, IMAGE_Y + 2, _nv12_rgb(nv12_red)));
      ck_assert(_pixel_near(frame, (IMAGE_W / 2) - 3, IMAGE_Y + IMAGE_H - 3,
                            _nv12_rgb(nv12_red)));
      ck_assert(_pixel_near(frame, (IMAGE_W / 2) + 2, IMAGE_Y + 2, _nv12_rgb(nv12_green)));
      ck_assert(_pixel_near(frame, IMAGE_W - 3, IMAGE_Y + IMAGE_H - 3,
                            _nv12_rgb(nv12_green)));
   }
#endif
   _held_release_all(c);

   evas_object_del(image);
   _render(c);
   _held_release_all(c);
   close(attr.fd[0]);
   gbm_bo_destroy(bo);
   gbm_device_destroy(gbm);
   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_no_node)
{
   Test_Canvas c = { 0 };

   if (!evas_render_method_lookup("gl_drm")) return;

   EXPECT_ERROR_START;
   ck_assert(!_canvas_open_on(&c, -1));
   EXPECT_ERROR_END;
}
EFL_END_TEST

static Evas_Vg_Node *
_vg_shape_add(Evas_Vg_Node *root, int x, int y, int w, int h,
              unsigned int fill, unsigned int stroke)
{
   Evas_Vg_Node *shape = evas_vg_shape_add(root);

   evas_vg_shape_append_rect(shape, x, y, w, h, 0, 0);
   if (fill)
     evas_vg_node_color_set(shape, (fill >> 16) & 0xff, (fill >> 8) & 0xff,
                            fill & 0xff, 255);
   else
     evas_vg_node_color_set(shape, 0, 0, 0, 0);
   if (stroke)
     {
        evas_vg_shape_stroke_color_set(shape, (stroke >> 16) & 0xff,
                                       (stroke >> 8) & 0xff, stroke & 0xff, 255);
        evas_vg_shape_stroke_width_set(shape, 8);
     }
   return shape;
}

/* Shapes with only a fill, only a stroke or both are painted one over the
 * other in the order of the tree. */
EFL_START_TEST(evas_test_gl_drm_vg_fill_stroke_order)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;

   vg = evas_object_vg_add(c->evas);
   evas_object_resize(vg, c->w, c->h);
   evas_object_show(vg);
   root = evas_vg_container_add(vg);
   _vg_shape_add(root, 8, 8, 32, 32, RED, 0);
   _vg_shape_add(root, 60, 16, 40, 40, BLUE, GREEN);
   _vg_shape_add(root, 16, 64, 40, 24, 0, YELLOW);
   _vg_shape_add(root, 8, 70, 24, 10, RED, 0);
   _vg_shape_add(root, 30, 66, 60, 20, 0, GREEN);
   evas_object_vg_root_node_set(vg, root);

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 24, 24, RED));
   ck_assert(_pixel_is(c->held[0], 80, 36, BLUE));
   /* the inner half of a stroke covers its own fill */
   ck_assert(_pixel_is(c->held[0], 62, 36, GREEN));
   ck_assert(_pixel_is(c->held[0], 52, 76, YELLOW));
   /* a fill covers the stroke of a shape before it */
   ck_assert(_pixel_is(c->held[0], 17, 75, RED));
   /* and a stroke covers the fill of a shape before it */
   ck_assert(_pixel_is(c->held[0], 28, 75, GREEN));
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

static Evas_Object *
_vg_add(Test_Canvas *c, Evas_Vg_Node **root)
{
   Evas_Object *vg = evas_object_vg_add(c->evas);

   evas_object_resize(vg, c->w, c->h);
   evas_object_show(vg);
   *root = evas_vg_container_add(vg);
   evas_object_vg_root_node_set(vg, *root);
   return vg;
}

#define COMB_W 320
#define TOOTH_X(i) (2 + (3 * (i)))

/* A shape with more spans on a row than one span texture holds is drawn
 * from several: a stroke above it has to stay above all of them. */
EFL_START_TEST(evas_test_gl_drm_vg_split_fill_below_stroke)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *comb;
   int i;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   _canvas_resize(c, COMB_W, CANVAS_H);

   vg = _vg_add(c, &root);
   _vg_shape_add(root, 2, 2, 4, 4, 0, BLUE);
   comb = evas_vg_shape_add(root);
   for (i = 0; i < 99; i++)
     evas_vg_shape_append_rect(comb, TOOTH_X(i), 16, 1, 64, 0, 0);
   evas_vg_node_color_set(comb, 255, 0, 0, 255);
   _vg_shape_add(root, 8, 40, 304, 30, 0, GREEN);

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   for (i = 4; i < 99; i++)
     {
        ck_assert(_pixel_is(c->held[0], TOOTH_X(i), 24, RED));
        ck_assert(_pixel_is(c->held[0], TOOTH_X(i), 40, GREEN));
     }
   _held_release_all(c);
   evas_object_del(vg);

   /* The next shapes reuse the collectors of the comb */
   vg = _vg_add(c, &root);
   _vg_shape_add(root, 2, 2, 4, 4, 0, BLUE);
   _vg_shape_add(root, 200, 20, 100, 60, RED, GREEN);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 250, 50, RED));
   ck_assert(_pixel_is(c->held[0], 202, 50, GREEN));
   ck_assert(_pixel_is(c->held[0], 297, 50, GREEN));
   ck_assert(_pixel_is(c->held[0], 250, 22, GREEN));
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

/* A mask applies to each shape on its own, not to a shape and the one above
 * it blended together. */
EFL_START_TEST(evas_test_gl_drm_vg_half_mask_overlap)
{
   Test_Canvas *c;
   Evas_Vg_Node *root, *masked, *mask;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;

   _vg_add(c, &root);
   mask = evas_vg_container_add(root);
   /* premultiplied white at half opacity */
   evas_vg_node_color_set(_vg_shape_add(mask, 0, 0, c->w, c->h, 0x00ffffffu, 0),
                          128, 128, 128, 128);
   masked = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _vg_shape_add(masked, 2, 2, 4, 4, 0, BLUE);
   _vg_shape_add(masked, 20, 20, 60, 50, RED, 0);
   _vg_shape_add(masked, 50, 30, 60, 30, 0, GREEN);

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   /* Half red over the blue background, then half green over that */
   ck_assert(_pixel_near(c->held[0], 50, 45, 0x003f8040));
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

/* A group under an opaque mask that only lets the given rectangle through. */
static Evas_Vg_Node *
_vg_masked_add(Evas_Vg_Node *root, int x, int y, int w, int h)
{
   Evas_Vg_Node *mask, *masked;

   mask = evas_vg_container_add(root);
   _vg_shape_add(mask, x, y, w, h, 0x00ffffffu, 0);
   masked = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   return masked;
}

/* A mask is for the group that has it, not for the whole vector object. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_per_group)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root;
   int masked_first;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   for (masked_first = 0; masked_first < 2; masked_first++)
     {
        vg = _vg_add(c, &root);
        if (!masked_first) _vg_shape_add(root, 60, 50, 40, 30, GREEN, 0);
        _vg_shape_add(_vg_masked_add(root, 0, 0, 30, 40), 0, 0, 60, 40, RED, 0);
        if (masked_first) _vg_shape_add(root, 60, 50, 40, 30, GREEN, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 16, 20, RED));
        ck_assert(_pixel_is(c->held[0], 45, 20, BLUE));
        ck_assert(_pixel_is(c->held[0], 80, 65, GREEN));
        _held_release_all(c);
        evas_object_del(vg);
     }

   _vg_add(c, &root);
   _vg_shape_add(_vg_masked_add(root, 0, 0, 30, c->h), 0, 0, c->w, 40, RED, 0);
   _vg_shape_add(_vg_masked_add(root, 90, 0, 30, c->h),
                 0, 50, c->w, 40, YELLOW, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 16, 20, RED));
   ck_assert(_pixel_is(c->held[0], 100, 20, BLUE));
   ck_assert(_pixel_is(c->held[0], 16, 70, BLUE));
   ck_assert(_pixel_is(c->held[0], 100, 70, YELLOW));
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

/* A group whose mask is removed, or given no method, is not masked anymore. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_removed)
{
   Test_Canvas *c;
   Evas_Vg_Node *root, *masked, *mask;
   Evas_Object *vg;
   int removed;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   for (removed = 0; removed < 2; removed++)
     {
        vg = _vg_add(c, &root);
        mask = evas_vg_container_add(root);
        _vg_shape_add(mask, 0, 0, 30, 40, 0x00ffffffu, 0);
        masked = evas_vg_container_add(root);
        efl_canvas_vg_node_comp_method_set(masked, mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        _vg_shape_add(masked, 0, 0, 60, 40, RED, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 45, 20, BLUE));
        _held_release_all(c);

        efl_canvas_vg_node_comp_method_set(masked, removed ? NULL : mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_NONE);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 16, 20, RED));
        ck_assert(_pixel_is(c->held[0], 45, 20, RED));
        _held_release_all(c);
        evas_object_del(vg);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* A group which is not a mask itself starts from none, so adding one to it or
 * taking the difference with it leaves what the mask covers. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_add_difference)
{
   const Efl_Gfx_Vg_Composite_Method methods[] = {
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE
   };
   Test_Canvas *c;
   Evas_Vg_Node *root, *masked, *mask;
   Evas_Object *vg;
   unsigned int i;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(methods); i++)
     {
        vg = _vg_add(c, &root);
        mask = evas_vg_container_add(root);
        _vg_shape_add(mask, 0, 0, 30, 40, 0x00ffffffu, 0);
        masked = evas_vg_container_add(root);
        efl_canvas_vg_node_comp_method_set(masked, mask, methods[i]);
        _vg_shape_add(masked, 0, 0, 60, 40, RED, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 16, 20, RED));
        ck_assert(_pixel_is(c->held[0], 45, 20, BLUE));
        _held_release_all(c);
        evas_object_del(vg);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* A container which was drawn under its own mask may then become a mask
 * itself: the surface made for that drawing must not mask it anymore. */
EFL_START_TEST(evas_test_gl_drm_vg_masked_group_becomes_mask)
{
   const Efl_Gfx_Vg_Composite_Method methods[] = {
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE
   };
   Test_Canvas *c;
   Evas_Vg_Node *root, *masked, *mask, *stacked;
   Evas_Object *vg;
   unsigned int i;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(methods); i++)
     {
        vg = _vg_add(c, &root);
        stacked = evas_vg_container_add(root);
        _vg_shape_add(stacked, 0, 0, 20, 40, 0x00ffffffu, 0);
        mask = evas_vg_container_add(root);
        efl_canvas_vg_node_comp_method_set(mask, stacked, methods[i]);
        /* translucent, for adding or taking the difference to show */
        efl_gfx_color_set(_vg_shape_add(mask, 0, 0, 30, 40, 0x00ffffffu, 0),
                          128, 128, 128, 128);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        _held_release_all(c);

        masked = evas_vg_container_add(root);
        efl_canvas_vg_node_comp_method_set(masked, mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        _vg_shape_add(masked, 0, 0, 60, 40, RED, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        /* the mask is the same on both sides of where the stacked one ends */
        ck_assert_uint_ne(_pixel_get(c->held[0], 25, 35), BLUE);
        ck_assert_uint_eq(_pixel_get(c->held[0], 10, 35),
                          _pixel_get(c->held[0], 25, 35));
        ck_assert(_pixel_is(c->held[0], 45, 35, BLUE));
        _held_release_all(c);
        evas_object_del(vg);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* A vector object larger than a texture can be gets no mask surface.  The one
 * it had is gone then, and must not be used. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_surface_failure)
{
   Test_Canvas *c;
   Evas_Vg_Node *root, *shape;
   Evas_Object *vg;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   vg = _vg_add(c, &root);
   shape = _vg_shape_add(_vg_masked_add(root, 0, 0, 30, 40),
                         0, 0, 60, 40, RED, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   _held_release_all(c);

   evas_object_resize(vg, 70000, c->h);
   /* the tree is only drawn again for a change of its own */
   evas_vg_node_color_set(shape, 0, 255, 0, 255);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   _held_release_all(c);

   evas_object_resize(vg, c->w, c->h);
   evas_vg_node_color_set(shape, 255, 0, 0, 255);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 16, 20, RED));
   ck_assert(_pixel_is(c->held[0], 45, 20, BLUE));
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

/* A mask of its own may be shared by vector objects and outlive them. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_outlives_object)
{
   Test_Canvas *c;
   Evas_Vg_Node *root, *masked, *mask;
   Evas_Object *vg;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   mask = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   _vg_shape_add(mask, 0, 0, 30, 40, 0x00ffffffu, 0);
   vg = _vg_add(c, &root);
   masked = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _vg_shape_add(masked, 0, 0, 60, 40, RED, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 16, 20, RED));
   _held_release_all(c);

   evas_object_del(vg);
   _render(c);
   _held_release_all(c);
   _canvas_free(c);
   efl_unref(mask);
}
EFL_END_TEST

/* A rectangle from x 40 to 100 as a mask, itself under the mask of a
 * rectangle from x 20 to 60. */
static void
_vg_nested_mask_add(Evas_Vg_Node *root, Evas_Vg_Node *content,
                    Efl_Gfx_Vg_Composite_Method method, Eina_Bool inside)
{
   Evas_Vg_Node *mask, *outer, *shape;

   mask = evas_vg_container_add(root);
   outer = evas_vg_container_add(inside ? mask : root);
   _vg_shape_add(outer, 20, 20, 40, 60, 0x00ffffffu, 0);
   if (inside)
     {
        Evas_Vg_Node *group = evas_vg_container_add(mask);

        shape = group;
        _vg_shape_add(group, 40, 10, 60, 60, 0x00ffffffu, 0);
     }
   else
     {
        _vg_shape_add(mask, 40, 10, 60, 60, 0x00ffffffu, 0);
        shape = mask;
     }
   efl_canvas_vg_node_comp_method_set(shape, outer, method);
   efl_canvas_vg_node_comp_method_set(content, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
}

/* The shapes of a mask are under the masks of their own groups. */
EFL_START_TEST(evas_test_gl_drm_vg_masked_mask)
{
   static const struct {
      Efl_Gfx_Vg_Composite_Method method;
      Eina_Bool inside;
      /* at x 30, 50 and 90 */
      unsigned int rgb[3];
   } scenes[] = {
      { EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA, EINA_FALSE, { BLUE, RED, BLUE } },
      { EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA, EINA_TRUE, { RED, RED, BLUE } },
      { EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE, EINA_FALSE, { BLUE, BLUE, RED } }
   };
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *content;
   unsigned int i;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);
   c->hold = EINA_TRUE;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(scenes); i++)
     {
        vg = _vg_add(c, &root);
        /* The masks are built before the content that they are for */
        content = evas_vg_container_add(root);
        _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
        _vg_nested_mask_add(root, content, scenes[i].method, scenes[i].inside);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 30, 40, scenes[i].rgb[0]));
        ck_assert(_pixel_is(c->held[0], 50, 40, scenes[i].rgb[1]));
        ck_assert(_pixel_is(c->held[0], 90, 40, scenes[i].rgb[2]));
        _held_release_all(c);
        evas_object_del(vg);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* The CPU fallback, used without the span shaders, does not combine masks. */
static Eina_Bool
_span_path_off(void)
{
   const char *tier = getenv("EVAS_GL_SPAN_TIER");

   return tier && (!strcmp(tier, "off"));
}

/* The masks of a layer the way the JSON loader builds them: the content is
 * masked by a base group, itself masked by the first mask with its method,
 * itself masked by the second one with its own, which is inside it. */
static void
_vg_mask_stack_add(Evas_Vg_Node *root, Evas_Vg_Node **content,
                   Evas_Vg_Node **first, Evas_Vg_Node **second,
                   const Efl_Gfx_Vg_Composite_Method *methods)
{
   Evas_Vg_Node *base;

   *content = evas_vg_container_add(root);
   base = evas_vg_container_add(*content);
   efl_canvas_vg_node_comp_method_set(*content, base,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   *first = evas_vg_container_add(base);
   *second = NULL;
   efl_canvas_vg_node_comp_method_set(base, *first, methods[0]);
}

static void
_vg_mask_shape_add(Evas_Vg_Node *mask, int x, int y, int w, int h, int alpha)
{
   Evas_Vg_Node *shape = _vg_shape_add(mask, x, y, w, h, 0, 0);

   evas_vg_node_color_set(shape, alpha, alpha, alpha, alpha);
}

/* What a mask which covers s of a pixel leaves of it, when v was there. */
static double
_mask_combine(Efl_Gfx_Vg_Composite_Method method, double v, double s)
{
   switch (method)
     {
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT:
        return v * (1.0 - s);
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT:
        return v * s;
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE:
        return (s * (1.0 - v)) + (v * (1.0 - s));
      default:
        return v + (s * (1.0 - v));
     }
}

static Eina_Bool
_mask_starts_full(Efl_Gfx_Vg_Composite_Method method)
{
   return ((method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT) ||
           (method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT));
}

/* Red content of which v is left, over a blue canvas. */
static Eina_Bool
_pixel_masked_is(Evas_Engine_GL_Drm_Frame *frame, int x, int y, double v)
{
   uint32_t got = _pixel_get(frame, x, y);
   int r = (got >> 16) & 0xff, g = (got >> 8) & 0xff, b = got & 0xff;
   int expected = (int)((v * 255.0) + 0.5);

   if ((abs(r - expected) <= 3) && (abs(b - (255 - expected)) <= 3) && (g <= 3))
     return EINA_TRUE;
   fprintf(stderr, "pixel %d,%d is %06x, expected %02x00%02x\n",
           x, y, got, expected, 255 - expected);
   return EINA_FALSE;
}

/* One mask or two, with every method: each combines with what the ones before
 * it left. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_stack)
{
   static const Efl_Gfx_Vg_Composite_Method methods[] = {
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE,
   };
   /* in the first mask only, the second only, both and neither */
   static const int points[][2] = { { 80, 40 }, { 30, 75 }, { 50, 40 }, { 15, 15 } };
   static const int alphas[] = { 255, 128 };
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *content, *first, *second;
   unsigned int a, i, j, p;
   int failures = 0;

   READBACK_OR_RETURN();
   if (_span_path_off()) return;
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);

   for (a = 0; a < EINA_C_ARRAY_LENGTH(alphas); a++)
     for (i = 0; i < EINA_C_ARRAY_LENGTH(methods); i++)
       for (j = 0; j <= EINA_C_ARRAY_LENGTH(methods); j++)
         {
            const Eina_Bool two = j < EINA_C_ARRAY_LENGTH(methods);
            Efl_Gfx_Vg_Composite_Method used[2] = { methods[i], 0 };

            if (two) used[1] = methods[j];
            vg = _vg_add(c, &root);
            _vg_mask_stack_add(root, &content, &first, &second, used);
            _vg_mask_shape_add(first, 40, 10, 60, 60, alphas[a]);
            if (two)
              {
                 second = evas_vg_container_add(first);
                 _vg_mask_shape_add(second, 20, 20, 40, 60, alphas[a]);
                 efl_canvas_vg_node_comp_method_set(first, second, used[1]);
              }
            _vg_shape_add(content, 10, 10, 100, 80, RED, 0);
            _render(c);
            ck_assert_uint_eq(c->held_count, 1);

            for (p = 0; p < EINA_C_ARRAY_LENGTH(points); p++)
              {
                 const int x = points[p][0], y = points[p][1];
                 double v = _mask_starts_full(used[0]) ? 1.0 : 0.0;
                 double s;

                 s = ((x >= 40) && (y < 70) && (y >= 10) && (x < 100)) ?
                     (alphas[a] / 255.0) : 0.0;
                 v = _mask_combine(used[0], v, s);
                 if (two)
                   {
                      s = ((x >= 20) && (x < 60) && (y >= 20) && (y < 80)) ?
                          (alphas[a] / 255.0) : 0.0;
                      v = _mask_combine(used[1], v, s);
                   }
                 if (!_pixel_masked_is(c->held[0], x, y, v))
                   {
                      fprintf(stderr, "  methods %d %d, alpha %d\n",
                              used[0], used[1], alphas[a]);
                      failures++;
                   }
              }
            _held_release_all(c);
            evas_object_del(vg);
         }
   ck_assert_int_eq(failures, 0);

   /* shown through a duplicate, as the loaders do */
   {
      const Efl_Gfx_Vg_Composite_Method used[] = {
         EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
         EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
      };
      Evas_Vg_Node *dup;

      vg = _vg_add(c, &root);
      _vg_mask_stack_add(root, &content, &first, &second, used);
      _vg_mask_shape_add(first, 40, 10, 60, 60, 255);
      second = evas_vg_container_add(first);
      _vg_mask_shape_add(second, 20, 20, 40, 60, 255);
      efl_canvas_vg_node_comp_method_set(first, second, used[1]);
      _vg_shape_add(content, 10, 10, 100, 80, RED, 0);
      dup = efl_duplicate(root);
      evas_object_vg_root_node_set(vg, dup);
      _render(c);
      ck_assert_uint_eq(c->held_count, 1);
      ck_assert(_pixel_masked_is(c->held[0], 80, 40, 1.0));
      ck_assert(_pixel_masked_is(c->held[0], 50, 40, 0.0));
      _held_release_all(c);
      evas_object_del(vg);
      efl_unref(dup);
   }

   _canvas_free(c);
}
EFL_END_TEST

/* The masks of a stack also combine where they have no span at all: hidden,
 * outside of the object, or split over several span textures. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_stack_edges)
{
   static const Efl_Gfx_Vg_Composite_Method methods[] = {
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT,
   };
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *content, *first, *second, *shape;
   int i;

   READBACK_OR_RETURN();
   if (_span_path_off()) return;
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;
   _canvas_resize(c, COMB_W, CANVAS_H);
   _rect_add(c, BLUE, 0, 0, c->w, c->h);

   /* a hidden mask takes nothing away */
   for (i = 0; i < 2; i++)
     {
        vg = _vg_add(c, &root);
        _vg_mask_stack_add(root, &content, &first, &second, &methods[i]);
        shape = _vg_shape_add(first, 0, 0, 40, 40, 0x00ffffffu, 0);
        evas_vg_node_visible_set(shape, EINA_FALSE);
        _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 20, 20, RED));
        ck_assert(_pixel_is(c->held[0], 80, 60, RED));
        _held_release_all(c);
        evas_object_del(vg);
     }

   /* a mask outside of the object covers nothing of it */
   for (i = 0; i < 2; i++)
     {
        const uint32_t rgb = i ? BLUE : RED;

        vg = _vg_add(c, &root);
        _vg_mask_stack_add(root, &content, &first, &second, &methods[i]);
        _vg_shape_add(first, c->w + 10, c->h + 10, 40, 40, 0x00ffffffu, 0);
        _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 20, 20, rgb));
        ck_assert(_pixel_is(c->held[0], 80, 60, rgb));
        _held_release_all(c);
        evas_object_del(vg);
     }

   /* a stacked mask which is not a child is not drawn: the first one is not
    * filled for it to be taken away from */
   for (i = 0; i < 2; i++)
     {
        Evas_Vg_Node *mask, *beside;

        vg = _vg_add(c, &root);
        content = evas_vg_container_add(root);
        mask = evas_vg_container_add(root);
        efl_canvas_vg_node_comp_method_set(content, mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        _vg_shape_add(mask, 0, 0, 40, c->h, 0x00ffffffu, 0);
        beside = evas_vg_container_add(root);
        _vg_shape_add(beside, 20, 0, 40, c->h, 0x00ffffffu, 0);
        efl_canvas_vg_node_comp_method_set(mask, beside, methods[i]);
        _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 10, 30, RED));
        ck_assert(_pixel_is(c->held[0], 80, 30, BLUE));
        _held_release_all(c);
        evas_object_del(vg);
     }

   /* a stacked mask follows its group when that moves */
   {
      const Efl_Gfx_Vg_Composite_Method used[] = {
         EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
         EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
      };
      Eina_Matrix3 m;

      vg = _vg_add(c, &root);
      _vg_mask_stack_add(root, &content, &first, &second, used);
      second = evas_vg_container_add(first);
      efl_canvas_vg_node_comp_method_set(first, second, used[1]);
      _vg_shape_add(second, 0, 0, 40, c->h, 0x00ffffffu, 0);
      _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
      _render(c);
      ck_assert_uint_eq(c->held_count, 1);
      _held_release_all(c);
      eina_matrix3_identity(&m);
      eina_matrix3_translate(&m, 60, 0);
      evas_vg_node_transformation_set(content, &m);
      _render(c);
      ck_assert_uint_eq(c->held_count, 1);
      ck_assert(_pixel_is(c->held[0], 20, 30, BLUE));
      ck_assert(_pixel_is(c->held[0], 80, 30, RED));
      _held_release_all(c);
      evas_object_del(vg);
   }

   /* a shape with only a stroke, outside of the object */
   vg = _vg_add(c, &root);
   _vg_mask_stack_add(root, &content, &first, &second, &methods[1]);
   shape = _vg_shape_add(first, c->w + 10, c->h + 10, 40, 40, 0,
                         0x00ffffffu);
   _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 20, 20, BLUE));
   _held_release_all(c);
   evas_object_del(vg);

   /* a shape intersects with its fill and its stroke together */
   vg = _vg_add(c, &root);
   _vg_mask_stack_add(root, &content, &first, &second, &methods[1]);
   _vg_shape_add(first, 10, 10, 40, 40, 0x00ffffffu, 0x00ffffffu);
   _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 30, 30, RED));
   ck_assert(_pixel_is(c->held[0], 8, 30, RED));
   ck_assert(_pixel_is(c->held[0], 12, 30, RED));
   ck_assert(_pixel_is(c->held[0], 60, 30, BLUE));
   _held_release_all(c);
   evas_object_del(vg);

   /* a stroke alone does not intersect along with the fill of another shape */
   vg = _vg_add(c, &root);
   _vg_mask_stack_add(root, &content, &first, &second, &methods[1]);
   _vg_shape_add(first, 10, 10, 40, 40, 0x00ffffffu, 0);
   _vg_shape_add(first, 40, 10, 40, 40, 0, 0x00ffffffu);
   _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 40, 30, RED));
   ck_assert(_pixel_is(c->held[0], 20, 30, BLUE));
   ck_assert(_pixel_is(c->held[0], 78, 30, BLUE));
   _held_release_all(c);
   evas_object_del(vg);

   /* a comb with more spans on a row than one span texture holds */
   vg = _vg_add(c, &root);
   _vg_mask_stack_add(root, &content, &first, &second, &methods[1]);
   shape = evas_vg_shape_add(first);
   for (i = 0; i < 100; i++)
     evas_vg_shape_append_rect(shape, TOOTH_X(i), 2, 1, 60, 0, 0);
   evas_vg_node_color_set(shape, 255, 255, 255, 255);
   _vg_shape_add(content, 0, 0, c->w, c->h, RED, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   for (i = 0; i < 100; i++)
     {
        ck_assert(_pixel_is(c->held[0], TOOTH_X(i), 30, RED));
        ck_assert(_pixel_is(c->held[0], TOOTH_X(i) + 1, 30, BLUE));
     }
   _held_release_all(c);
   evas_object_del(vg);

   /* a tree larger than the canvas, of which only a part is drawn */
   vg = _vg_add(c, &root);
   evas_object_move(vg, -c->w / 2, 0);
   evas_object_resize(vg, c->w * 2, c->h);
   _vg_mask_stack_add(root, &content, &first, &second, &methods[1]);
   _vg_shape_add(first, (c->w / 2) + 20, 0, 40, c->h, 0x00ffffffu, 0);
   _vg_shape_add(content, 0, 0, c->w * 2, c->h, RED, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 10, 30, BLUE));
   ck_assert(_pixel_is(c->held[0], 40, 30, RED));
   ck_assert(_pixel_is(c->held[0], 100, 30, BLUE));
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

/* A masked group inside of a masked group is under both masks, when its own is
 * a matte or only adds. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_nested_groups)
{
   static const Efl_Gfx_Vg_Composite_Method add =
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD;
   static const Efl_Gfx_Vg_Composite_Method outers[] = {
      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA,
      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE,
   };
   static const int points[][2] = { { 80, 40 }, { 30, 75 }, { 50, 40 }, { 15, 15 } };
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *group, *inner, *outer_mask, *mask, *content, *first, *second, *shape;
   unsigned int i, p;
   int stack;

   READBACK_OR_RETURN();
   if (_span_path_off()) return;
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(outers); i++)
     for (stack = 0; stack < 2; stack++)
       {
          vg = _vg_add(c, &root);
          outer_mask = evas_vg_container_add(root);
          shape = _vg_shape_add(outer_mask, 40, 10, 60, 60, 0x00ffffffu, 0);
          group = evas_vg_container_add(root);
          efl_canvas_vg_node_comp_method_set(group, outer_mask, outers[i]);
          if (stack)
            {
               _vg_mask_stack_add(group, &content, &first, &second, &add);
               _vg_mask_shape_add(first, 20, 20, 40, 60, 255);
               inner = content;
            }
          else
            {
               mask = evas_vg_container_add(group);
               _vg_mask_shape_add(mask, 20, 20, 40, 60, 255);
               inner = evas_vg_container_add(group);
               efl_canvas_vg_node_comp_method_set(inner, mask, outers[0]);
            }
          _vg_shape_add(inner, 10, 10, 100, 80, RED, 0);
          /* then drawn again for a change of the outer mask alone */
          for (p = 0; p < 2; p++)
            {
               const int dx = p * 20;
               unsigned int q;

               if (p)
                 {
                    evas_vg_shape_reset(shape);
                    evas_vg_shape_append_rect(shape, 40 + dx, 10, 60, 60, 0, 0);
                 }
               _render(c);
               ck_assert_uint_eq(c->held_count, 1);
               for (q = 0; q < EINA_C_ARRAY_LENGTH(points); q++)
                 {
                    const int x = points[q][0], y = points[q][1];
                    int in_outer = (x >= 40 + dx) && (x < 100 + dx) &&
                       (y >= 10) && (y < 70);
                    const int in_inner = (x >= 20) && (x < 60) &&
                       (y >= 20) && (y < 80);

                    if (i) in_outer = !in_outer;
                    ck_assert_msg(_pixel_masked_is(c->held[0], x, y,
                                                   in_outer && in_inner),
                                  "outer %d, stack %d, moved %d", outers[i], stack, dx);
                 }
               _held_release_all(c);
            }
          evas_object_del(vg);
       }

   _canvas_free(c);
}
EFL_END_TEST

/* The tree of evas_test_gl_drm_vg_mask_nested_tree: a mask from 0 to 40 around
 * a group masked from 20 to 64. */
static void
_vg_nested_tree_add(Evas_Vg_Node *root, Evas_Vg_Node **outer,
                    Evas_Vg_Node **inner, Evas_Vg_Node **outer_mask)
{
   Evas_Vg_Node *mask;

   *outer_mask = evas_vg_container_add(root);
   _vg_shape_add(*outer_mask, 0, 0, 40, 64, 0x00ffffffu, 0);
   *outer = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(*outer, *outer_mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   *inner = evas_vg_container_add(*outer);
   mask = evas_vg_container_add(*outer);
   _vg_shape_add(mask, 20, 0, 44, 64, 0x00ffffffu, 0);
   efl_canvas_vg_node_comp_method_set(*inner, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _vg_shape_add(*inner, 0, 0, 64, 64, RED, 0);
}

/* The mask around a nested group is kept by a duplicate of the tree, and no
 * longer applies once it is removed or the group is moved out of it.  A mask
 * which is inside of what it masks does not take itself as its outer mask. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_nested_tree)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *outer, *inner, *outer_mask, *dup, *group, *mask,
      *masked, *inner_mask;

   READBACK_OR_RETURN();
   if (_span_path_off()) return;
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);

#define CHECK_NESTED(a, b, d) \
   do { \
      _render(c); \
      ck_assert_uint_eq(c->held_count, 1); \
      ck_assert(_pixel_is(c->held[0], 10, 30, a)); \
      ck_assert(_pixel_is(c->held[0], 30, 30, b)); \
      ck_assert(_pixel_is(c->held[0], 50, 30, d)); \
      _held_release_all(c); \
   } while (0)

   /* A mask inside of its group once duplicated, as the SVG loader shows a
    * clip path with a clip path */
   vg = _vg_add(c, &root);
   group = evas_vg_container_add(root);
   _vg_shape_add(group, 0, 0, 64, 64, RED, 0);
   mask = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(group, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   masked = evas_vg_container_add(mask);
   _vg_shape_add(masked, 0, 0, 40, 64, 0x00ffffffu, 0);
   inner_mask = evas_vg_container_add(mask);
   _vg_shape_add(inner_mask, 20, 0, 44, 64, 0x00ffffffu, 0);
   efl_canvas_vg_node_comp_method_set(masked, inner_mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   dup = efl_duplicate(root);
   evas_object_vg_root_node_set(vg, dup);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 10, 30, BLUE));
   ck_assert(_pixel_is(c->held[0], 30, 30, RED));
   _held_release_all(c);
   evas_object_del(vg);
   efl_unref(dup);

   vg = _vg_add(c, &root);
   _vg_nested_tree_add(root, &outer, &inner, &outer_mask);
   dup = efl_duplicate(root);
   evas_object_vg_root_node_set(vg, dup);
   CHECK_NESTED(BLUE, RED, BLUE);
   evas_object_del(vg);
   efl_unref(dup);

   vg = _vg_add(c, &root);
   _vg_nested_tree_add(root, &outer, &inner, &outer_mask);
   CHECK_NESTED(BLUE, RED, BLUE);
   efl_parent_set(inner, root);
   CHECK_NESTED(BLUE, RED, RED);
   efl_parent_set(inner, outer);
   CHECK_NESTED(BLUE, RED, BLUE);
   /* the mask, not used anymore, is drawn as the rest of the tree */
   efl_canvas_vg_node_comp_method_set(outer, NULL,
                                      EFL_GFX_VG_COMPOSITE_METHOD_NONE);
   efl_gfx_entity_visible_set(outer_mask, EINA_FALSE);
   CHECK_NESTED(BLUE, RED, RED);
   evas_object_del(vg);

   /* a masked group in a mask which is inside of its group */
   vg = _vg_add(c, &root);
   group = evas_vg_container_add(root);
   _vg_shape_add(group, 0, 0, 64, 64, RED, 0);
   mask = evas_vg_container_add(group);
   efl_canvas_vg_node_comp_method_set(group, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   masked = evas_vg_container_add(mask);
   _vg_shape_add(masked, 0, 0, 40, 64, 0x00ffffffu, 0);
   inner_mask = evas_vg_container_add(mask);
   _vg_shape_add(inner_mask, 20, 0, 44, 64, 0x00ffffffu, 0);
   efl_canvas_vg_node_comp_method_set(masked, inner_mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 10, 30, BLUE));
   ck_assert(_pixel_is(c->held[0], 30, 30, RED));
   _held_release_all(c);
   evas_object_del(vg);

#undef CHECK_NESTED

   _canvas_free(c);
}
EFL_END_TEST

/* A root masked by its child, which it masks as well, has no outer mask to
 * find: drawing it has to end. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_loop)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *child;

   c = _canvas_new();
   if (!c) return;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);

   vg = _vg_add(c, &root);
   child = evas_vg_container_add(root);
   _vg_shape_add(child, 0, 0, 40, 64, 0x00ffffffu, 0);
   _vg_shape_add(root, 0, 0, 64, 64, RED, 0);
   efl_canvas_vg_node_comp_method_set(root, child,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   efl_canvas_vg_node_comp_method_set(child, root,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _render(c);
   evas_object_del(vg);

   _canvas_free(c);
}
EFL_END_TEST

/* A mask lets through the pixels it covers, not their neighbours. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_edges)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *mask, *content, *shape;
   int x, y;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);

   vg = evas_object_vg_add(c->evas);
   evas_object_resize(vg, c->w, c->h);
   evas_object_show(vg);
   root = evas_vg_container_add(vg);
   mask = evas_vg_container_add(root);
   shape = evas_vg_shape_add(mask);
   evas_vg_shape_append_rect(shape, 20, 20, 60, 50, 0, 0);
   evas_vg_node_color_set(shape, 255, 255, 255, 255);
   content = evas_vg_container_add(root);
   shape = evas_vg_shape_add(content);
   evas_vg_shape_append_rect(shape, 0, 0, c->w, c->h, 0, 0);
   evas_vg_node_color_set(shape, 255, 0, 0, 255);
   efl_canvas_vg_node_comp_method_set(content, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   evas_object_vg_root_node_set(vg, root);

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   for (x = 19; x <= 80; x++)
     {
        unsigned int rgb = ((x >= 20) && (x < 80)) ? RED : BLUE;

        ck_assert(_pixel_is(c->held[0], x, 19, BLUE));
        ck_assert(_pixel_is(c->held[0], x, 20, rgb));
        ck_assert(_pixel_is(c->held[0], x, 69, rgb));
        ck_assert(_pixel_is(c->held[0], x, 70, BLUE));
     }
   for (y = 20; y < 70; y++)
     {
        ck_assert(_pixel_is(c->held[0], 19, y, BLUE));
        ck_assert(_pixel_is(c->held[0], 20, y, RED));
        ck_assert(_pixel_is(c->held[0], 79, y, RED));
        ck_assert(_pixel_is(c->held[0], 80, y, BLUE));
     }
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

/* A mask is placed on the vector object, wherever the content begins. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_origin)
{
   static const Eina_Rectangle contents[] = {
      { 30, 25, 60, 50 }, { -10, -8, 100, 80 }
   };
   static const struct {
      int x, y;
   } inside[] = { { 41, 31 }, { 78, 31 }, { 41, 58 }, { 78, 58 } },
     outside[] = { { 38, 31 }, { 81, 31 }, { 41, 28 }, { 41, 61 } };
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root;
   unsigned int i, j;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);
   c->hold = EINA_TRUE;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(contents); i++)
     {
        const Eina_Rectangle *r = &contents[i];

        vg = _vg_add(c, &root);
        /* From 40,30 to 80,60 */
        _vg_shape_add(_vg_masked_add(root, 40, 30, 40, 30),
                      r->x, r->y, r->w, r->h, RED, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        for (j = 0; j < EINA_C_ARRAY_LENGTH(inside); j++)
          ck_assert(_pixel_is(c->held[0], inside[j].x, inside[j].y, RED));
        for (j = 0; j < EINA_C_ARRAY_LENGTH(outside); j++)
          ck_assert(_pixel_is(c->held[0], outside[j].x, outside[j].y, BLUE));
        _held_release_all(c);
        evas_object_del(vg);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* The mask itself does not change when its object grows. */
EFL_START_TEST(evas_test_gl_drm_vg_mask_object_resize)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *shape;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);
   c->hold = EINA_TRUE;

   vg = _vg_add(c, &root);
   evas_object_resize(vg, 40, 40);
   /* From 5,5 to 65,45 */
   shape = _vg_shape_add(_vg_masked_add(root, 5, 5, 60, 40),
                         0, 0, 40, 40, RED, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 30, 30, RED));
   ck_assert(_pixel_is(c->held[0], 2, 30, BLUE));
   _held_release_all(c);

   evas_object_resize(vg, 90, 60);
   _render(c);
   _held_release_all(c);

   evas_vg_shape_reset(shape);
   evas_vg_shape_append_rect(shape, 0, 0, 85, 55, 0, 0);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 60, 40, RED));
   ck_assert(_pixel_is(c->held[0], 70, 30, BLUE));
   ck_assert(_pixel_is(c->held[0], 30, 50, BLUE));
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

static Evas_Vg_Node *
_vg_rect_add(Evas_Vg_Node *root, unsigned int rgb, int x, int y, int w, int h)
{
   Evas_Vg_Node *shape = evas_vg_shape_add(root);

   evas_vg_shape_append_rect(shape, x, y, w, h, 0, 0);
   evas_vg_node_color_set(shape, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 255);
   return shape;
}

static void
_frame_pixel_check(Test_Canvas *c, int x, int y, unsigned int rgb)
{
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], x, y, rgb));
   _held_release_all(c);
}

/* A vector object or a mask which is left with nothing to draw does not keep
 * what it showed before. */
EFL_START_TEST(evas_test_gl_drm_vg_nothing_left)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *shape, *mask, *content;
   int deleted;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   _rect_add(c, BLUE, 0, 0, c->w, c->h);
   c->hold = EINA_TRUE;

   vg = evas_object_vg_add(c->evas);
   evas_object_resize(vg, c->w, c->h);
   evas_object_show(vg);
   root = evas_vg_container_add(vg);
   evas_object_vg_root_node_set(vg, root);
   shape = _vg_rect_add(root, RED, 20, 20, 60, 50);
   _frame_pixel_check(c, 40, 40, RED);
   evas_vg_node_visible_set(shape, EINA_FALSE);
   _frame_pixel_check(c, 40, 40, BLUE);
   evas_object_del(vg);

   for (deleted = 0; deleted < 2; deleted++)
     {
        vg = evas_object_vg_add(c->evas);
        evas_object_resize(vg, c->w, c->h);
        evas_object_show(vg);
        root = evas_vg_container_add(vg);
        evas_object_vg_root_node_set(vg, root);
        mask = evas_vg_container_add(root);
        shape = _vg_rect_add(mask, GREEN, 20, 20, 60, 50);
        content = evas_vg_container_add(root);
        _vg_rect_add(content, RED, 0, 0, c->w, c->h);
        efl_canvas_vg_node_comp_method_set(content, mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        _frame_pixel_check(c, 40, 40, RED);
        if (deleted)
          efl_del(shape);
        else
          evas_vg_node_visible_set(shape, EINA_FALSE);
        _frame_pixel_check(c, 40, 40, BLUE);
        evas_object_del(vg);
     }

   _canvas_free(c);
}
EFL_END_TEST

static void
_gradient_color_set(Evas_Vg_Node *grad, unsigned int rgb)
{
   const Evas_Vg_Gradient_Stop stops[] = {
      { 0.0, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 255 },
      { 1.0, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 255 },
   };

   evas_vg_gradient_stop_set(grad, stops, EINA_C_ARRAY_LENGTH(stops));
}

/* The colors of a gradient are a row of a texture the engine keeps: new
 * stops have to reach it. */
EFL_START_TEST(evas_test_gl_drm_gradient_stops_change)
{
   /* The two gradients never have the same colors, so they never share a
    * row */
   static const unsigned int colors[][2] = {
      { RED, BLUE }, { GREEN, YELLOW }, { YELLOW, RED }, { RED, BLUE }
   };
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *shape, *linear, *radial, *other;
   unsigned int i;

   READBACK_OR_RETURN();
   c = _canvas_new();

   if (!c) return;

   vg = evas_object_vg_add(c->evas);
   evas_object_resize(vg, c->w, c->h);
   evas_object_show(vg);
   root = evas_vg_container_add(vg);
   linear = evas_vg_gradient_linear_add(root);
   evas_vg_gradient_linear_end_set(linear, c->w, 0);
   radial = evas_vg_gradient_radial_add(root);
   evas_vg_gradient_radial_center_set(radial, c->w / 2, c->h / 2);
   evas_vg_gradient_radial_radius_set(radial, c->w);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_fill_set(shape, linear);
   other = evas_vg_shape_add(root);
   evas_vg_shape_fill_set(other, radial);
   evas_object_vg_root_node_set(vg, root);

   c->hold = EINA_TRUE;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(colors); i++)
     {
        _gradient_color_set(linear, colors[i][0]);
        _gradient_color_set(radial, colors[i][1]);
        evas_vg_shape_reset(shape);
        evas_vg_shape_append_rect(shape, 0, 0, c->w / 2, c->h, 0, 0);
        evas_vg_shape_reset(other);
        evas_vg_shape_append_rect(other, c->w / 2, 0, c->w / 2, c->h, 0, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 16, 48, colors[i][0]));
        ck_assert(_pixel_is(c->held[0], c->w - 16, 48, colors[i][1]));
        _held_release_all(c);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* The spans of a shape that only moves down stay the same: the rows they are
 * on have to reach the texture too. */
EFL_START_TEST(evas_test_gl_drm_shape_moves_down)
{
   static const int rows[] = { 16, 48, 16, 64 };
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *back, *shape;
   unsigned int i;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;

   vg = evas_object_vg_add(c->evas);
   evas_object_resize(vg, c->w, c->h);
   evas_object_show(vg);
   root = evas_vg_container_add(vg);
   back = evas_vg_shape_add(root);
   evas_vg_node_color_set(back, 255, 0, 0, 255);
   evas_vg_shape_append_rect(back, 0, 0, c->w, c->h, 0, 0);
   shape = evas_vg_shape_add(root);
   evas_vg_node_color_set(shape, 0, 0, 255, 255);
   evas_object_vg_root_node_set(vg, root);

   c->hold = EINA_TRUE;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(rows); i++)
     {
        evas_vg_shape_reset(shape);
        evas_vg_shape_append_rect(shape, 8, rows[i], 16, 16, 0, 0);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 16, rows[i] + 8, BLUE));
        if (i > 0) ck_assert(_pixel_is(c->held[0], 16, rows[i - 1] + 8, RED));
        _held_release_all(c);
     }

   _canvas_free(c);
}
EFL_END_TEST

static Evas_Vg_Node *
_plain_gradient_add(Evas_Vg_Node *root, unsigned int rgb)
{
   Evas_Vg_Gradient_Stop stops[2] = {
      { 0.0, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 255 },
      { 1.0, (rgb >> 16) & 0xff, (rgb >> 8) & 0xff, rgb & 0xff, 255 }
   };
   Evas_Vg_Node *gradient = evas_vg_gradient_linear_add(root);

   evas_vg_gradient_stop_set(gradient, stops, 2);
   evas_vg_gradient_linear_end_set(gradient, 10, 0);
   return gradient;
}

/* More ramps than the atlas holds: the one of a stroke must not take the row
 * of the fill drawn with it. */
EFL_START_TEST(evas_test_gl_drm_vg_gradient_fill_and_stroke_atlas_full)
{
   Evas_Vg_Node *root, *shape;
   Test_Canvas *c;
   int i;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   _vg_add(c, &root);
   for (i = 0; i < 64; i++)
     {
        shape = evas_vg_shape_add(root);
        evas_vg_shape_append_rect(shape, (i % 16) * 8, (i / 16) * 8, 8, 8, 0, 0);
        evas_vg_shape_fill_set(shape,
                               _plain_gradient_add(root, i ? 0x00000000u + i : RED));
     }
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_rect(shape, 20, 40, 60, 48, 0, 0);
   evas_vg_shape_fill_set(shape, _plain_gradient_add(root, RED));
   evas_vg_shape_stroke_width_set(shape, 10);
   evas_vg_shape_stroke_color_set(shape, 255, 255, 255, 255);
   evas_vg_shape_stroke_fill_set(shape, _plain_gradient_add(root, GREEN));

   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 50, 64, RED));
   ck_assert(_pixel_is(c->held[0], 20, 64, GREEN));
   ck_assert(_pixel_is(c->held[0], 4, 4, RED));

   _canvas_free(c);
}
EFL_END_TEST

/* More shapes than the page of span rows has room for, in content and in a
 * mask of it: the page is emptied while they are drawn. */
EFL_START_TEST(evas_test_gl_drm_vg_many_shapes)
{
   Test_Canvas *c;
   Evas_Object *vg;
   Evas_Vg_Node *root, *mask, *masked;
   int i, pass;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;

   vg = evas_object_vg_add(c->evas);
   evas_object_resize(vg, c->w, c->h);
   evas_object_show(vg);
   root = evas_vg_container_add(vg);
   // 40 x 40 different squares in the top half, one every 2 x 1 pixels.
   for (i = 0; i < 1100; i++)
     _vg_shape_add(root, (i % 40) * 2, i / 40, 1 + ((i / 40) % 2), 1,
                   (i % 2) ? RED : GREEN, 0);
   mask = evas_vg_container_add(root);
   for (i = 0; i < 1100; i++)
     _vg_shape_add(mask, i % 100, 40 + (i / 100), 1, 1, 0x00ffffffu, 0);
   masked = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _vg_shape_add(masked, 0, 40, c->w, 20, YELLOW, 0);
   evas_object_vg_root_node_set(vg, root);

   c->hold = EINA_TRUE;
   for (pass = 0; pass < 2; pass++)
     {
        evas_object_color_set(c->top_left, 255, 0, 0, pass ? 254 : 255);
        evas_damage_rectangle_add(c->evas, 0, 0, c->w, c->h);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        for (i = 0; i < 1100; i += 53)
          ck_assert(_pixel_is(c->held[0], (i % 40) * 2, i / 40,
                              (i % 2) ? RED : GREEN));
        for (i = 0; i < 1100; i += 47)
          ck_assert(_pixel_is(c->held[0], i % 100, 40 + (i / 100), YELLOW));
        ck_assert(_pixel_is(c->held[0], 110, 45, BLUE));
        _held_release_all(c);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* A hard stop of a ramp stretched until one of its texels is 8 pixels wide:
 * the ramp stays interpolated after the textures the first vector object
 * makes. */
EFL_START_TEST(evas_test_gl_drm_vg_ramp_stays_interpolated)
{
   const Evas_Vg_Gradient_Stop stops[2] = {
      { 0.5, 0, 0, 0, 255 }, { 0.5, 255, 255, 255, 255 }
   };
   Evas_Vg_Node *root, *shape, *gradient;
   Test_Canvas *c;
   int frame, x, grey;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   _vg_add(c, &root);
   gradient = evas_vg_gradient_linear_add(root);
   evas_vg_gradient_stop_set(gradient, stops, 2);
   evas_vg_gradient_linear_start_set(gradient, 64 - 4096, 0);
   evas_vg_gradient_linear_end_set(gradient, 64 + 4096, 0);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_rect(shape, 0, 0, CANVAS_W, CANVAS_H, 0, 0);
   evas_vg_shape_fill_set(shape, gradient);

   for (frame = 0; frame < 2; frame++)
     {
        evas_damage_rectangle_add(c->evas, 0, 0, c->w, c->h);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        grey = 0;
        for (x = 56; x < 72; x++)
          {
             const uint32_t blue = _pixel_get(c->held[0], x, 48) & 0xff;

             if ((blue > 16) && (blue < 239)) grey++;
          }
        ck_assert_int_ge(grey, 4);
        _held_release_all(c);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* A scene drawn by the software engine and by this one, frame after frame. */
typedef struct
{
   void (*build)(Evas *e, Evas_Object **objects);
   void (*change)(Evas_Object **objects, int frame);
   int frames;
} Vg_Scene;

static Evas_Object *
_vg_object_add(Evas *e, Evas_Vg_Node **root, int x, int y, int w, int h)
{
   Evas_Object *vg = evas_object_vg_add(e);

   evas_object_geometry_set(vg, x, y, w, h);
   evas_object_show(vg);
   *root = evas_vg_container_add(vg);
   evas_object_vg_root_node_set(vg, *root);
   return vg;
}

static void
_vg_gradient_add(Evas_Vg_Node *root, int x, int y, int w, int h,
                 unsigned int from, unsigned int to)
{
   Evas_Vg_Gradient_Stop stops[2] = {
      { 0.0, (from >> 16) & 0xff, (from >> 8) & 0xff, from & 0xff, 255 },
      { 1.0, (to >> 16) & 0xff, (to >> 8) & 0xff, to & 0xff, 255 }
   };
   Evas_Vg_Node *gradient = evas_vg_gradient_linear_add(root);
   Evas_Vg_Node *shape = evas_vg_shape_add(root);

   // 30 degrees
   evas_vg_gradient_stop_set(gradient, stops, 2);
   evas_vg_gradient_linear_start_set(gradient, x, y);
   evas_vg_gradient_linear_end_set(gradient, x + (w * 0.866), y + (h * 0.5));
   evas_vg_shape_append_rect(shape, x, y, w, h, 0, 0);
   evas_vg_shape_fill_set(shape, gradient);
}

static void
_vg_scene_check(const Vg_Scene *scene)
{
   Evas_Object *drawn[8] = { NULL }, *expected[8] = { NULL };
   Test_Canvas *c, sw = { 0 };
   const uint32_t *pixels;
   Ecore_Evas *ee;
   int frame, x, y;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;

   ecore_evas_init();
   ee = ecore_evas_buffer_new(c->w, c->h);
   ck_assert_ptr_nonnull(ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   sw.evas = ecore_evas_get(ee);
   sw.w = c->w;
   sw.h = c->h;
   _scene_build(&sw);

   scene->build(c->evas, drawn);
   scene->build(sw.evas, expected);
   c->hold = EINA_TRUE;
   for (frame = 0; frame < scene->frames; frame++)
     {
        int off = 0;

        if (frame)
          {
             scene->change(drawn, frame);
             scene->change(expected, frame);
          }
        _render(c);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_uint_eq(c->held_count, 1);
        for (y = 0; y < c->h; y++)
          {
             for (x = 0; x < c->w; x++)
               {
                  uint32_t got = _pixel_get(c->held[0], x, y);
                  uint32_t want = pixels[(y * c->w) + x];
                  int shift;

                  for (shift = 0; shift < 24; shift += 8)
                    {
                       if (abs((int)((got >> shift) & 0xff) -
                               (int)((want >> shift) & 0xff)) <= 3) continue;
                       if (!off)
                         fprintf(stderr, "frame %d: pixel %d,%d is %06x, expected %06x\n",
                                 frame, x, y, got, want & 0x00ffffff);
                       off++;
                       break;
                    }
               }
          }
        ck_assert_int_eq(off, 0);
        _held_release_all(c);
     }

   ecore_evas_free(ee);
   ecore_evas_shutdown();
   _canvas_free(c);
}

static void
_gradients_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root, *group;

   // Where a surface turned upside down would show.
   objects[0] = _vg_object_add(e, &root, 8, 30, 64, 64);
   _vg_gradient_add(root, 0, 0, 64, 64, RED, GREEN);
   // The color of an object and the alpha of a group apply to gradients.
   objects[1] = _vg_object_add(e, &root, 76, 2, 48, 40);
   _vg_gradient_add(root, 0, 0, 48, 40, YELLOW, RED);
   evas_object_color_set(objects[1], 128, 128, 128, 128);
   objects[2] = _vg_object_add(e, &root, 76, 48, 48, 40);
   group = evas_vg_container_add(root);
   evas_vg_node_color_set(group, 128, 128, 128, 128);
   _vg_gradient_add(group, 0, 0, 48, 40, GREEN, YELLOW);
}

EFL_START_TEST(evas_test_gl_drm_vg_direct_gradients)
{
   const Vg_Scene scene = { _gradients_build, NULL, 1 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

// A translucent rectangle over the whole canvas, which changes each frame: the
// objects under it are drawn again without having changed.
static Evas_Object *
_cover_add(Evas *e)
{
   Evas_Object *o = evas_object_rectangle_add(e);

   evas_object_geometry_set(o, 0, 0, 128, 96);
   evas_object_color_set(o, 0, 0, 32, 32);
   evas_object_show(o);
   return o;
}

static void
_cover_change(Evas_Object *o, int frame)
{
   evas_object_color_set(o, 0, 0, 32 + (frame & 1), 32 + (frame & 1));
}

static void
_kept_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root, *shape;

   objects[0] = _vg_object_add(e, &root, 4, 4, 56, 56);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_circle(shape, 28, 28, 26);
   evas_vg_node_color_set(shape, 255, 128, 0, 255);
   objects[1] = _vg_object_add(e, &root, 64, 4, 56, 56);
   _vg_gradient_add(root, 0, 0, 56, 56, RED, GREEN);
   objects[2] = evas_object_rectangle_add(e);
   evas_object_geometry_set(objects[2], 0, 0, 128, 96);
   evas_object_show(objects[2]);
   evas_object_clip_set(objects[1], objects[2]);
   objects[3] = _cover_add(e);
   // Grown later: nothing of its tree changes then, only how much shows.
   evas_object_resize(objects[0], 30, 40);
}

static void
_kept_change(Evas_Object **objects, int frame)
{
   switch (frame)
     {
      case 2:
        evas_object_color_set(objects[0], 128, 128, 128, 128);
        break;
      case 4:
        evas_object_move(objects[0], 20, 36);
        break;
      case 6:
        evas_object_geometry_set(objects[2], 70, 10, 30, 30);
        break;
      case 8:
        evas_object_resize(objects[0], 56, 56);
        break;
     }
   _cover_change(objects[3], frame);
}

EFL_START_TEST(evas_test_gl_drm_vg_kept)
{
   const Vg_Scene scene = { _kept_build, _kept_change, 10 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

static Evas_Vg_Node *
_triangle_add(Evas_Vg_Node *root)
{
   Evas_Vg_Node *shape = evas_vg_shape_add(root);

   evas_vg_shape_append_move_to(shape, 0, 0);
   evas_vg_shape_append_line_to(shape, 60, 60);
   evas_vg_shape_append_line_to(shape, 0, 60);
   evas_vg_shape_append_close(shape);
   evas_vg_node_color_set(shape, 255, 0, 0, 255);
   return shape;
}

// A file does not replace the tree of the user: both are drawn.
static void
_two_trees_build(Evas *e, Evas_Object **objects)
{
   static const char svg[] =
      "<svg xmlns='http://www.w3.org/2000/svg' width='60' height='60'"
      " viewBox='0 0 60 60'>"
      "<rect x='0' y='0' width='60' height='60' fill='#0000ff'/></svg>";
   Evas_Vg_Node *root;
   Eina_File *f;

   objects[0] = _vg_object_add(e, &root, 10, 10, 60, 60);
   objects[1] = (Evas_Object *)_triangle_add(root);
   objects[2] = _cover_add(e);
   f = eina_file_virtualize("vg-two-trees.svg", svg, sizeof(svg) - 1, EINA_FALSE);
   ck_assert_ptr_ne(f, NULL);
   ck_assert_int_eq(efl_file_simple_mmap_load(objects[0], f, NULL), EINA_TRUE);
   eina_file_close(f);
}

static void
_two_trees_change(Evas_Object **objects, int frame)
{
   if (frame == 2)
     evas_vg_node_color_set((Evas_Vg_Node *)objects[1], 0, 255, 0, 255);
   else if (frame == 4) efl_file_unload(objects[0]);
   _cover_change(objects[2], frame);
}

// Only the last object given a tree is told of its changes.
static void
_shared_tree_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root;
   Evas_Object *second;

   objects[0] = _vg_object_add(e, &root, 2, 10, 60, 60);
   objects[1] = (Evas_Object *)_triangle_add(root);
   second = evas_object_vg_add(e);
   evas_object_geometry_set(second, 64, 10, 60, 60);
   evas_object_show(second);
   evas_object_vg_root_node_set(second, root);
   objects[2] = _cover_add(e);
}

static void
_shared_tree_change(Evas_Object **objects, int frame)
{
   if (frame == 2)
     evas_vg_node_color_set((Evas_Vg_Node *)objects[1], 0, 255, 0, 255);
   _cover_change(objects[2], frame);
}

EFL_START_TEST(evas_test_gl_drm_vg_kept_two_trees)
{
   const Vg_Scene scene = { _two_trees_build, _two_trees_change, 6 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gl_drm_vg_kept_shared_tree)
{
   const Vg_Scene scene = { _shared_tree_build, _shared_tree_change, 4 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

// Shapes which no other frame had: they fill the page of spans.
static void
_circles_set(Evas_Vg_Node *root, int frame)
{
   Evas_Vg_Node *shape;
   int i;

   for (i = 0; i < 200; i++)
     {
        shape = evas_vg_shape_add(root);
        evas_vg_shape_append_circle(shape, 10 + (i % 20) * 5.3,
                                    10 + (i / 20) * 2.1,
                                    3 + (i * 0.031) + (frame * 0.47));
        evas_vg_node_color_set(shape, 0, (i * 7) % 256, 255, 255);
     }
}

static void
_kept_page_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root, *shape;

   objects[0] = _vg_object_add(e, &root, 2, 2, 40, 40);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_circle(shape, 20, 20, 18);
   evas_vg_node_color_set(shape, 255, 128, 0, 255);
   objects[1] = _vg_object_add(e, &root, 2, 48, 124, 46);
   _circles_set(root, 0);
   objects[2] = _cover_add(e);
}

static void
_kept_page_change(Evas_Object **objects, int frame)
{
   Evas_Vg_Node *root = evas_vg_container_add(objects[1]);

   _circles_set(root, frame);
   evas_object_vg_root_node_set(objects[1], root);
   _cover_change(objects[2], frame);
}

EFL_START_TEST(evas_test_gl_drm_vg_kept_page)
{
   const Vg_Scene scene = { _kept_page_build, _kept_page_change, 12 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

// Gradients which no other frame had: they take the rows of the ramp atlas.
static void
_ramps_set(Evas_Vg_Node *root, int frame)
{
   int i;

   for (i = 0; i < 40; i++)
     _vg_gradient_add(root, (i % 20) * 6, (i / 20) * 20, 6, 20,
                      (i * 6) | ((frame * 40) << 16), (frame * 20) << 8);
}

static void
_kept_ramps_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root;

   objects[0] = _vg_object_add(e, &root, 2, 2, 40, 40);
   _vg_gradient_add(root, 0, 0, 40, 40, RED, GREEN);
   objects[1] = _vg_object_add(e, &root, 2, 48, 124, 46);
   _ramps_set(root, 0);
   objects[2] = _cover_add(e);
}

static void
_kept_ramps_change(Evas_Object **objects, int frame)
{
   Evas_Vg_Node *root = evas_vg_container_add(objects[1]);

   _ramps_set(root, frame);
   evas_object_vg_root_node_set(objects[1], root);
   // Its ramp is taken by others while it is not drawn.
   if (frame == 2) evas_object_hide(objects[0]);
   if (frame == 5) evas_object_show(objects[0]);
   _cover_change(objects[2], frame);
}

EFL_START_TEST(evas_test_gl_drm_vg_kept_ramps)
{
   const Vg_Scene scene = { _kept_ramps_build, _kept_ramps_change, 8 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

static void
_kept_split_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root;
   int i;

   objects[0] = _vg_object_add(e, &root, 2, 2, 124, 92);
   for (i = 0; i < 70; i++)
     _vg_gradient_add(root, (i % 10) * 12, (i / 10) * 13, 11, 12,
                      (i * 3) << 16, (i * 3) << 8);
   objects[1] = _cover_add(e);
}

static void
_kept_split_change(Evas_Object **objects, int frame)
{
   _cover_change(objects[1], frame);
}

EFL_START_TEST(evas_test_gl_drm_vg_kept_split)
{
   const Vg_Scene scene = { _kept_split_build, _kept_split_change, 3 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

static void
_changed_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root, *shape;

   objects[0] = _vg_object_add(e, &root, 20, 20, 60, 50);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_rect(shape, 10, 10, 30, 20, 0, 0);
   evas_vg_node_color_set(shape, 255, 0, 0, 255);
   objects[1] = (Evas_Object *)shape;
   objects[2] = _cover_add(e);
}

// The tree changes while as much of it shows as before, or nothing.  It shows
// again as the object grows, without another change.
static void
_changed_change(Evas_Object **objects, int frame)
{
   Evas_Vg_Node *shape = (Evas_Vg_Node *)objects[1];

   switch (frame)
     {
      case 1:
        evas_vg_node_color_set(shape, 0, 255, 0, 255);
        break;
      case 2:
        evas_vg_node_origin_set(shape, 5, 7);
        break;
      case 3:
        evas_vg_node_origin_set(shape, 65, 7);
        evas_vg_node_color_set(shape, 0, 0, 255, 255);
        break;
      case 5:
        evas_object_resize(objects[0], 108, 50);
        break;
     }
   _cover_change(objects[2], frame);
}

// The tier is read again once the last canvas is gone.  Without fork, the tests
// which follow need the former one back.
static char *
_span_tier_off(void)
{
   const char *tier = getenv("EVAS_GL_SPAN_TIER");
   char *former = tier ? strdup(tier) : NULL;

   setenv("EVAS_GL_SPAN_TIER", "off", 1);
   return former;
}

static void
_span_tier_restore(char *former)
{
   if (former) setenv("EVAS_GL_SPAN_TIER", former, 1);
   else unsetenv("EVAS_GL_SPAN_TIER");
   free(former);
}

// Without the span shader, each object is drawn on a surface of its own, which
// is kept until its tree changes.
EFL_START_TEST(evas_test_gl_drm_vg_without_span_shader)
{
   const Vg_Scene scenes[] = {
      { _kept_build, _kept_change, 10 },
      { _kept_page_build, _kept_page_change, 4 },
      { _changed_build, _changed_change, 7 },
      { _two_trees_build, _two_trees_change, 6 },
      { _shared_tree_build, _shared_tree_change, 4 }
   };
   char *tier = _span_tier_off();
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(scenes); i++)
     {
        _vg_scene_check(&scenes[i]);
     }
   _span_tier_restore(tier);
}
EFL_END_TEST

// The surface of an object outlives the GL context it was made with, as the
// canvas makes a new one before freeing the old when its alpha changes.
EFL_START_TEST(evas_test_gl_drm_vg_surface_across_contexts)
{
   Evas_Object *vg;
   Evas_Vg_Node *root, *shape;
   Test_Canvas *c;
   char *tier;

   READBACK_OR_RETURN();
   tier = _span_tier_off();
   c = _canvas_new();
   if (!c)
     {
        _span_tier_restore(tier);
        return;
     }
   vg = _vg_object_add(c->evas, &root, 20, 20, 60, 50);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_rect(shape, 0, 0, 60, 50, 0, 0);
   evas_vg_node_color_set(shape, 0, 255, 0, 255);

   c->hold = EINA_TRUE;
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 40, 40, GREEN));
   _held_release_all(c);

   c->info->info.destination_alpha = EINA_TRUE;
   c->info->info.format = DRM_FORMAT_ARGB8888;
   ck_assert(evas_engine_info_set(c->evas, (Evas_Engine_Info *)c->info));
   evas_damage_rectangle_add(c->evas, 0, 0, c->w, c->h);
   _render(c);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_pixel_is(c->held[0], 40, 40, GREEN));
   _held_release_all(c);

   evas_object_del(vg);
   _canvas_free(c);
   _span_tier_restore(tier);
}
EFL_END_TEST

static void
_clipped_build(Evas *e, Evas_Object **objects)
{
   Evas_Object *clip, *over;
   Evas_Vg_Node *root;

   // Over the border of the canvas.
   objects[0] = _vg_object_add(e, &root, -20, -10, 80, 60);
   _vg_gradient_add(root, 0, 0, 80, 60, RED, BLUE);
   _vg_shape_add(root, 30, 20, 20, 20, YELLOW, 0);
   // Clipped, with something opaque over its middle.
   objects[1] = _vg_object_add(e, &root, 50, 30, 70, 60);
   _vg_gradient_add(root, 0, 0, 70, 60, GREEN, RED);
   clip = evas_object_rectangle_add(e);
   evas_object_geometry_set(clip, 56, 34, 50, 44);
   evas_object_show(clip);
   evas_object_clip_set(objects[1], clip);
   over = evas_object_rectangle_add(e);
   evas_object_geometry_set(over, 70, 44, 24, 20);
   evas_object_show(over);
   objects[2] = over;
}

static void
_clipped_change(Evas_Object **objects, int frame)
{
   // A partial update which cuts through both objects.
   evas_object_move(objects[2], 70 - (frame * 14), 44 - (frame * 9));
}

EFL_START_TEST(evas_test_gl_drm_vg_direct_clipped)
{
   const Vg_Scene scene = { _clipped_build, _clipped_change, 4 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

static void
_order_build(Evas *e, Evas_Object **objects)
{
   static uint32_t data[32 * 32];
   Evas_Vg_Node *root;
   int i;

   for (i = 0; i < 32 * 32; i++)
     data[i] = 0xff000000u | ((i % 32) * 8);
   objects[0] = _vg_object_add(e, &root, 10, 10, 50, 50);
   _vg_shape_add(root, 0, 0, 50, 50, RED, 0);
   objects[1] = evas_object_image_filled_add(e);
   evas_object_image_size_set(objects[1], 32, 32);
   evas_object_image_data_copy_set(objects[1], data);
   evas_object_geometry_set(objects[1], 40, 25, 32, 32);
   evas_object_show(objects[1]);
   objects[2] = _vg_object_add(e, &root, 55, 35, 50, 50);
   _vg_shape_add(root, 0, 0, 50, 50, GREEN, 0);
   // Through a proxy, and through a map which leaves it where it is.
   objects[3] = evas_object_image_filled_add(e);
   evas_object_image_source_set(objects[3], objects[2]);
   evas_object_geometry_set(objects[3], 5, 64, 50, 30);
   evas_object_show(objects[3]);
   objects[4] = _vg_object_add(e, &root, 70, 4, 50, 28);
   _vg_gradient_add(root, 0, 0, 50, 28, YELLOW, BLUE);
}

static void
_order_change(Evas_Object **objects, int frame)
{
   if (frame == 1)
     {
        Evas_Map *map = evas_map_new(4);

        evas_map_util_points_populate_from_object(map, objects[4]);
        evas_object_map_set(objects[4], map);
        evas_object_map_enable_set(objects[4], EINA_TRUE);
        evas_map_free(map);
     }
   else evas_object_move(objects[1], 40 - (frame * 6), 25);
}

EFL_START_TEST(evas_test_gl_drm_vg_direct_order)
{
   const Vg_Scene scene = { _order_build, _order_change, 4 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

/* More gradients in one frame than the ramp atlas has rows, in objects of one
 * each and in a single object. */
static void
_many_gradients_build(Evas *e, Evas_Object **objects EINA_UNUSED)
{
   Evas_Vg_Node *root;
   int i;

   for (i = 0; i < 80; i++)
     {
        _vg_object_add(e, &root, (i % 16) * 8, (i / 16) * 8, 8, 8);
        _vg_gradient_add(root, 0, 0, 8, 8, (i * 3) << 16, 0x00ff00u - (i << 9));
     }
   _vg_object_add(e, &root, 0, 48, 128, 48);
   for (i = 0; i < 80; i++)
     _vg_gradient_add(root, (i % 16) * 8, (i / 16) * 8, 8, 8,
                      0x0000ffu + (i << 17), (i * 3) << 8);
}

EFL_START_TEST(evas_test_gl_drm_vg_direct_many_gradients)
{
   const Vg_Scene scene = { _many_gradients_build, NULL, 1 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

static void
_mask_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root, *mask, *masked;

   objects[0] = _vg_object_add(e, &root, 20, 16, 80, 64);
   mask = evas_vg_container_add(root);
   objects[1] = (Evas_Object *)_vg_shape_add(mask, 10, 10, 30, 30, 0x00ffffffu, 0);
   masked = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _vg_gradient_add(masked, 0, 0, 80, 64, RED, GREEN);
}

static void
_mask_change(Evas_Object **objects, int frame)
{
   Evas_Vg_Node *shape = (Evas_Vg_Node *)objects[1];

   evas_vg_shape_reset(shape);
   evas_vg_shape_append_rect(shape, 10 + (frame * 9), 10 + (frame * 5), 30, 30, 0, 0);
   evas_object_move(objects[0], 20 - (frame * 3), 16 + frame);
}

EFL_START_TEST(evas_test_gl_drm_vg_direct_mask)
{
   const Vg_Scene scene = { _mask_build, _mask_change, 4 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

// The mask is kept while the color of the object changes, which must not be in
// it.  An object of a single shape is not flattened for its color.
static void
_faded_mask_build(Evas *e, Evas_Object **objects)
{
   _mask_build(e, objects);
   evas_object_color_set(objects[0], 64, 64, 64, 64);
}

static void
_faded_mask_change(Evas_Object **objects, int frame)
{
   int alpha = MIN(64 * (frame + 1), 255);

   evas_object_color_set(objects[0], alpha, alpha, alpha, alpha);
}

EFL_START_TEST(evas_test_gl_drm_vg_direct_faded_mask)
{
   const Vg_Scene scene = { _faded_mask_build, _faded_mask_change, 4 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

/* A shape with a fill and a stroke which reaches around it. */
static void
_stroked_add(Evas_Vg_Node *root, int x, int y, int w, int h)
{
   Evas_Vg_Node *shape = _vg_shape_add(root, x, y, w, h, 0x00c08040u, 0);

   evas_vg_shape_stroke_width_set(shape, 5);
   evas_vg_shape_stroke_color_set(shape, 32, 128, 64, 160);
}

/* Each composite method, with a mask reaching where the shape it applies to
 * does not paint and the other way round. */
static void
_tight_masks_build(Evas *e, Evas_Object **objects)
{
   static const Efl_Gfx_Vg_Composite_Method methods[] = {
      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA,
      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE,
   };
   Evas_Vg_Node *root, *mask, *masked;
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(methods); i++)
     {
        objects[i] = _vg_object_add(e, &root, 2 + ((i % 4) * 31), 2 + ((i / 4) * 46),
                                    30, 44);
        // Where the mask paints without the shape, the object has to be larger
        // than both.
        _vg_shape_add(root, 0, 0, 1, 1, 0x00ffffffu, 0);
        _vg_shape_add(root, 29, 43, 1, 1, 0x00ffffffu, 0);
        mask = evas_vg_container_add(root);
        _vg_mask_shape_add(mask, 10, 16, 18, 26, 192);
        masked = evas_vg_container_add(root);
        efl_canvas_vg_node_comp_method_set(masked, mask, methods[i]);
        _stroked_add(masked, 4, 5, 14, 20);
     }
   // Without a mask, and a stroke alone.
   objects[6] = _vg_object_add(e, &root, 64, 48, 62, 46);
   _stroked_add(root, 8, 8, 16, 12);
   _vg_shape_add(root, 34, 22, 18, 14, 0, 0x00ff00ffu);
   _vg_gradient_add(root, 5, 30, 20, 12, RED, GREEN);
}

static void
_tight_masks_change(Evas_Object **objects, int frame)
{
   int i;

   for (i = 0; i < 7; i++)
     {
        int x, y;

        evas_object_geometry_get(objects[i], &x, &y, NULL, NULL);
        evas_object_move(objects[i], x + 1, y + ((frame & 1) ? 1 : -1));
     }
}

EFL_START_TEST(evas_test_gl_drm_vg_tight_masks)
{
   const Vg_Scene scene = { _tight_masks_build, _tight_masks_change, 3 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

/* Bars between pixels: more spans in each row than one texture holds. */
static Evas_Vg_Node *
_bars_add(Evas_Vg_Node *root, int x, int y, int h)
{
   Evas_Vg_Node *shape = evas_vg_shape_add(root);
   int i;

   for (i = 0; i < 44; i++)
     evas_vg_shape_append_rect(shape, x + 0.3 + (i * 2.7), y + (i % 3), 1.4, h, 0, 0);
   evas_vg_node_color_set(shape, 255, 255, 255, 255);
   return shape;
}

static void
_tight_split_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root, *mask, *masked;

   objects[0] = _vg_object_add(e, &root, 3, 3, 122, 44);
   _bars_add(root, 0, 0, 36);
   objects[1] = _vg_object_add(e, &root, 3, 49, 122, 44);
   evas_vg_shape_stroke_width_set(_bars_add(root, 1, 3, 30), 2);
   // Such a shape as a mask, and under one.
   objects[2] = _vg_object_add(e, &root, 3, 27, 122, 44);
   mask = evas_vg_container_add(root);
   _bars_add(mask, 0, 2, 30);
   masked = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT);
   _bars_add(masked, 1, 12, 28);
}

static void
_tight_split_change(Evas_Object **objects, int frame)
{
   evas_object_move(objects[0], 3 + frame, 3);
   evas_object_move(objects[1], 3, 49 - frame);
}

EFL_START_TEST(evas_test_gl_drm_vg_tight_split)
{
   const Vg_Scene scene = { _tight_split_build, _tight_split_change, 3 };

   _vg_scene_check(&scene);
}
EFL_END_TEST

static void
_kept_foreign_mask_build(Evas *e, Evas_Object **objects)
{
   Evas_Vg_Node *root, *mask, *masked;

   objects[0] = _vg_object_add(e, &root, 2, 2, 60, 60);
   mask = evas_vg_container_add(root);
   _vg_shape_add(mask, 4, 4, 40, 40, 0x00ffffffu, 0);
   masked = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _vg_shape_add(masked, 0, 0, 60, 60, RED, 0);
   // Masked by the mask of the first object.
   objects[1] = _vg_object_add(e, &root, 66, 2, 56, 56);
   masked = evas_vg_container_add(root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   _vg_shape_add(masked, 0, 0, 56, 56, GREEN, 0);
   objects[2] = _cover_add(e);
}

static void
_kept_foreign_mask_change(Evas_Object **objects, int frame)
{
   // The mask is built again for the first object, at another size.
   evas_object_resize(objects[0], 60 + (frame * 4), 60 + (frame * 4));
   _cover_change(objects[2], frame);
}

// What was drawn under the mask of another object is not drawn again from
// what was kept of it.
EFL_START_TEST(evas_test_gl_drm_vg_kept_foreign_mask)
{
   const Vg_Scene scene = {
      _kept_foreign_mask_build, _kept_foreign_mask_change, 6
   };

   _vg_scene_check(&scene);
}
EFL_END_TEST

/* How many images the canvas draws: a flattened vector object is one. */
static unsigned int _image_draws;
static Eina_Bool (*_image_draw)(void *engine, void *data, void *context,
                                void *surface, void *image,
                                int sx, int sy, int sw, int sh,
                                int dx, int dy, int dw, int dh,
                                int smooth, Eina_Bool do_async);

static Eina_Bool
_counting_image_draw(void *engine, void *data, void *context, void *surface,
                     void *image, int sx, int sy, int sw, int sh,
                     int dx, int dy, int dw, int dh,
                     int smooth, Eina_Bool do_async)
{
   _image_draws++;
   return _image_draw(engine, data, context, surface, image, sx, sy, sw, sh,
                      dx, dy, dw, dh, smooth, do_async);
}

// A masked object needs no surface of its own while the canvas holds all of it.
EFL_START_TEST(evas_test_gl_drm_vg_masked_inside_is_drawn_on_the_canvas)
{
   Evas_Object *objects[2] = { NULL };
   Evas_Public_Data *canvas;
   Evas_Func counting, *func;
   Test_Canvas *c;

   READBACK_OR_RETURN();
   // The CPU fallback draws each shape as an image.
   if (_span_path_off()) return;
   c = _canvas_new();
   if (!c) return;

   canvas = efl_data_scope_get(c->evas, EVAS_CANVAS_CLASS);
   func = canvas->engine.func;
   counting = *func;
   _image_draw = func->image_draw;
   counting.image_draw = _counting_image_draw;
   canvas->engine.func = &counting;

   _mask_build(c->evas, objects);
   _image_draws = 0;
   _render(c);
   ck_assert_uint_eq(_image_draws, 0);

   // Partly outside of the canvas, it does.
   evas_object_move(objects[0], -20, -16);
   _render(c);
   ck_assert_uint_ge(_image_draws, 1);

   canvas->engine.func = func;
   _canvas_free(c);
}
EFL_END_TEST

/* The masked content sits at "off" in its object, and with it the mask. */
static Evas_Object *
_shared_mask_user_add(Test_Canvas *c, Efl_VG *mask, int x, int off,
                      Evas_Vg_Node **shape)
{
   Evas_Object *vg;
   Evas_Vg_Node *root, *moved, *masked;
   Eina_Matrix3 m;

   vg = _vg_add(c, &root);
   evas_object_move(vg, x, 0);
   evas_object_resize(vg, 48, 48);
   moved = evas_vg_container_add(root);
   eina_matrix3_identity(&m);
   eina_matrix3_translate(&m, off, off);
   evas_vg_node_transformation_set(moved, &m);
   masked = evas_vg_container_add(moved);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   *shape = _vg_shape_add(masked, 0, 0, 48 - off, 48 - off, RED, 0);
   return vg;
}

EFL_START_TEST(evas_test_gl_drm_vg_shared_mask_of_two_transforms)
{
   Evas_Vg_Node *shape[2];
   Test_Canvas *c;
   Efl_VG *mask;
   int frame;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;
   c->hold = EINA_TRUE;

   mask = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   _vg_shape_add(mask, 0, 0, 20, 20, 0x00ffffffu, 0);
   _shared_mask_user_add(c, mask, 0, 0, &shape[0]);
   _shared_mask_user_add(c, mask, 64, 20, &shape[1]);
   _render(c);
   _held_release_all(c);

   // One object changes, the other is only drawn again.
   for (frame = 0; frame < 4; frame++)
     {
        evas_vg_node_color_set(shape[frame & 1], 0, 255, 0, 255);
        evas_damage_rectangle_add(c->evas, 0, 0, c->w, c->h);
        _render(c);
        ck_assert_uint_eq(c->held_count, 1);
        ck_assert(_pixel_is(c->held[0], 10, 10, GREEN));
        ck_assert(_pixel_is(c->held[0], 64 + 30, 30,
                            (frame < 1) ? RED : GREEN));
        _held_release_all(c);
     }

   _canvas_free(c);
   efl_unref(mask);
}
EFL_END_TEST

void
evas_test_gl_drm(TCase *tc)
{
   tcase_add_test(tc, evas_test_gl_drm_first_frame);
   tcase_add_test(tc, evas_test_gl_drm_dmabuf);
   tcase_add_test(tc, evas_test_gl_drm_dmabuf_gone);
   tcase_add_test(tc, evas_test_gl_drm_orientation);
   tcase_add_test(tc, evas_test_gl_drm_damage);
   tcase_add_test(tc, evas_test_gl_drm_one_frame_per_render);
   tcase_add_test(tc, evas_test_gl_drm_frame_id);
   tcase_add_test(tc, evas_test_gl_drm_no_callback);
   tcase_add_test(tc, evas_test_gl_drm_slow_consumer);
   tcase_add_test(tc, evas_test_gl_drm_buffer_available);
   tcase_add_test(tc, evas_test_gl_drm_buffer_available_resize);
   tcase_add_test(tc, evas_test_gl_drm_slow_consumer_recovers);
   tcase_add_test(tc, evas_test_gl_drm_slow_consumer_damaged);
   tcase_add_test(tc, evas_test_gl_drm_slow_consumer_steady);
   tcase_add_test(tc, evas_test_gl_drm_resize);
   tcase_add_test(tc, evas_test_gl_drm_free_with_frame_held);
   tcase_add_test(tc, evas_test_gl_drm_resize_then_free);
   tcase_add_test(tc, evas_test_gl_drm_buffer_free_resize);
   tcase_add_test(tc, evas_test_gl_drm_buffer_free_canvas_free);
   tcase_add_test(tc, evas_test_gl_drm_buffer_free_frames_held);
   tcase_add_test(tc, evas_test_gl_drm_buffer_free_never_delivered);
   tcase_add_test(tc, evas_test_gl_drm_buffer_free_replaced);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_default);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_linear_only);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_listed);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_all_listed);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_bogus);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_bogus_first);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_unallocatable_size);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_bogus_and_linear);
   tcase_add_test(tc, evas_test_gl_drm_modifiers_count_without_list);
   tcase_add_test(tc, evas_test_gl_drm_no_card_node);
   tcase_add_test(tc, evas_test_gl_drm_same_node);
   tcase_add_test(tc, evas_test_gl_drm_vg_canvas_after_canvas);
   tcase_add_test(tc, evas_test_gl_drm_vg_two_contexts);
   tcase_add_test(tc, evas_test_gl_drm_rotation_refused);
   tcase_add_test(tc, evas_test_gl_drm_image_orient_new_data);
   tcase_add_test(tc, evas_test_gl_drm_dmabuf_nv12);
   tcase_add_test(tc, evas_test_gl_drm_vg_fill_stroke_order);
   tcase_add_test(tc, evas_test_gl_drm_vg_split_fill_below_stroke);
   tcase_add_test(tc, evas_test_gl_drm_vg_half_mask_overlap);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_per_group);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_removed);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_add_difference);
   tcase_add_test(tc, evas_test_gl_drm_vg_masked_group_becomes_mask);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_surface_failure);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_outlives_object);
   tcase_add_test(tc, evas_test_gl_drm_vg_masked_mask);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_edges);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_stack);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_stack_edges);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_nested_groups);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_nested_tree);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_loop);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_origin);
   tcase_add_test(tc, evas_test_gl_drm_vg_mask_object_resize);
   tcase_add_test(tc, evas_test_gl_drm_vg_nothing_left);
   tcase_add_test(tc, evas_test_gl_drm_gradient_stops_change);
   tcase_add_test(tc, evas_test_gl_drm_shape_moves_down);
   tcase_add_test(tc, evas_test_gl_drm_vg_many_shapes);
   tcase_add_test(tc, evas_test_gl_drm_vg_kept);
   tcase_add_test(tc, evas_test_gl_drm_vg_kept_two_trees);
   tcase_add_test(tc, evas_test_gl_drm_vg_kept_shared_tree);
   tcase_add_test(tc, evas_test_gl_drm_vg_without_span_shader);
   tcase_add_test(tc, evas_test_gl_drm_vg_surface_across_contexts);
   tcase_add_test(tc, evas_test_gl_drm_vg_kept_page);
   tcase_add_test(tc, evas_test_gl_drm_vg_kept_ramps);
   tcase_add_test(tc, evas_test_gl_drm_vg_kept_split);
   tcase_add_test(tc, evas_test_gl_drm_vg_direct_gradients);
   tcase_add_test(tc, evas_test_gl_drm_vg_direct_clipped);
   tcase_add_test(tc, evas_test_gl_drm_vg_direct_order);
   tcase_add_test(tc, evas_test_gl_drm_vg_direct_many_gradients);
   tcase_add_test(tc, evas_test_gl_drm_vg_direct_mask);
   tcase_add_test(tc, evas_test_gl_drm_vg_direct_faded_mask);
   tcase_add_test(tc, evas_test_gl_drm_vg_kept_foreign_mask);
   tcase_add_test(tc, evas_test_gl_drm_vg_tight_masks);
   tcase_add_test(tc, evas_test_gl_drm_vg_tight_split);
   tcase_add_test(tc, evas_test_gl_drm_vg_masked_inside_is_drawn_on_the_canvas);
   tcase_add_test(tc, evas_test_gl_drm_no_node);
   tcase_add_test(tc, evas_test_gl_drm_vg_gradient_fill_and_stroke_atlas_full);
   tcase_add_test(tc, evas_test_gl_drm_vg_ramp_stays_interpolated);
   tcase_add_test(tc, evas_test_gl_drm_vg_shared_mask_of_two_transforms);
}
