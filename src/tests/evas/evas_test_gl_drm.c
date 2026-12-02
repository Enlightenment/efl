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

#include <Evas.h>

#include "../../modules/evas/engines/gl_drm/Evas_Engine_GL_Drm.h"

#include "evas_suite.h"

/* Not in every drm_fourcc.h */
#ifndef DRM_FORMAT_MOD_LINEAR
# define DRM_FORMAT_MOD_LINEAR 0ULL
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
   _canvas_size_set(c, CANVAS_W, CANVAS_H);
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
_canvas_new(void)
{
   Test_Canvas *c;
   drmDevicePtr devices[16];
   int count, i;

   c = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(c);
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

EFL_START_TEST(evas_test_gl_drm_no_node)
{
   Test_Canvas c = { 0 };

   if (!evas_render_method_lookup("gl_drm")) return;

   EXPECT_ERROR_START;
   ck_assert(!_canvas_open_on(&c, -1));
   EXPECT_ERROR_END;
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
   tcase_add_test(tc, evas_test_gl_drm_no_card_node);
   tcase_add_test(tc, evas_test_gl_drm_same_node);
   tcase_add_test(tc, evas_test_gl_drm_rotation_refused);
   tcase_add_test(tc, evas_test_gl_drm_no_node);
}
