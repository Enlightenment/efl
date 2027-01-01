/* The offscreen canvas of the gl_drm engine: it draws on a render node and
 * gives every frame to a callback, with no display and no output, and the
 * input devices of a canvas that has none.
 *
 * These tests need a render node the GPU driver can draw on and return
 * quietly, saying why, when there is none or when the engine refuses it
 * (software GL is refused on purpose).
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <math.h>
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

#include <drm_fourcc.h>
#include <gbm.h>
#include <xf86drm.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>

#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Ecore_Input.h>
#include <Ecore_Input_Evas.h>

#include "ecore_private.h"
#include "ecore_evas_private.h"
#include "ecore_evas_drm.h"
#include "../../modules/evas/engines/gl_drm/Evas_Engine_GL_Drm.h"

#include "ecore_suite.h"

/* Not in every drm_fourcc.h */
#ifndef DRM_FORMAT_MOD_LINEAR
# define DRM_FORMAT_MOD_LINEAR 0ULL
#endif
#ifndef DRM_FORMAT_MOD_INVALID
# define DRM_FORMAT_MOD_INVALID ((1ULL << 56) - 1)
#endif

#define RED 0x00ff0000u
#define GREEN 0x0000ff00u
#define BLUE 0x000000ffu

#define CANVAS_W 128
#define CANVAS_H 96
#define DAMAGE_MAX 64
#define HELD_MAX 32
/* The animator ticks given to a consumer that holds every frame to show
 * that no frame comes: far more than the buffers a driver makes */
#define TICKS_BLOCKED 40

typedef struct _Test_Canvas Test_Canvas;
typedef struct _Test_Target Test_Target;

struct _Test_Canvas
{
   Ecore_Evas *ee;
   char *node;
   Evas_Object *background;
   Evas_Object *mover;
   Ecore_Timer *guard;
   Ecore_Animator *animator;
   Ecore_Evas_Gl_Drm_Frame *held[HELD_MAX];
   const uint64_t *modifiers;

   uint64_t ids[HELD_MAX];
   uint64_t freed[HELD_MAX];
   uint64_t other_freed[HELD_MAX];
   /* The frames given when each buffer of freed[] was announced */
   unsigned int freed_at_frame[HELD_MAX];

   Eina_Rectangle damage[DAMAGE_MAX];
   Eina_Rectangle mover_rect;
   /* The time of the last frame, and what ecore_time_get() said as it came */
   double frame_time;
   double frame_received;
   /* Before the canvas was shown */
   double shown_after;
   /* The loop time the animators saw at their last tick */
   double animator_loop_time;

   unsigned int held_count;
   unsigned int id_count;
   unsigned int frame_count;
   unsigned int begin_calls;
   unsigned int end_calls;
   unsigned int end_only_calls;
   unsigned int animator_ticks;
   unsigned int modifier_count;
   unsigned int freed_count;
   unsigned int other_freed_count;
   unsigned int damage_count;
   unsigned int quit_at;
   unsigned int ticks;
   unsigned int ticks_target;
   unsigned int other_calls;
   /* The Ecore mouse moves seen for the window of the canvas */
   unsigned int warps;
   int warp_x, warp_y;
   int frame_w, frame_h;

   /* Set to read the whole frame from the frame callback, into the
    * CANVAS_W x CANVAS_H x 4 bytes at in_frame_pixels */
   uint32_t *in_frame_pixels;
   /* Called once from the frame callback, after the frame is dealt with */
   void (*frame_hook)(Test_Canvas *c);
   Test_Canvas *hook_canvas;
   Test_Target *hook_target;
   Eina_Bool hook_result;
   unsigned int hook_calls;
   Eina_Bool in_frame_ok : 1;
   Eina_Bool hold : 1;
   /* The animator of the canvas changes nothing */
   Eina_Bool animator_quiet : 1;
   Eina_Bool release_in_buffer_free : 1;
   Eina_Bool ticks_change : 1;
   Eina_Bool damage_overflow : 1;
   Eina_Bool timed_out : 1;
};

/* What the engine and the library log at warning level or worse */
static unsigned int _warnings = 0;
static char _last_log[256];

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

/* The descriptors of dmabufs, which are all that a test about the ones it
 * exports may count: the driver opens files of its own at any time. */
static int
_dmabuf_fd_count(void)
{
   return _fd_count_on("/dmabuf:") + _fd_count_on("anon_inode:dmabuf");
}

static int
_dev_null_fd_count(void)
{
   return _fd_count_on("/dev/null");
}

static int
_render_nodes_fd_count(void)
{
   return _fd_count_on("/dev/dri/renderD");
}

static int
_card_nodes_fd_count(void)
{
   return _fd_count_on("/dev/dri/card");
}

static void
_log_count_cb(const Eina_Log_Domain *domain, Eina_Log_Level level,
              const char *file, const char *fnc, int line, const char *fmt,
              void *data EINA_UNUSED, va_list args)
{
   if ((level <= EINA_LOG_LEVEL_WARN) && (domain) && (domain->name) &&
       ((!strcmp(domain->name, "evas-gl-drm")) ||
        (!strcmp(domain->name, "ecore_evas"))))
     {
        va_list copy;

        _warnings++;
        va_copy(copy, args);
        vsnprintf(_last_log, sizeof(_last_log), fmt, copy);
        va_end(copy);
     }
   eina_log_print_cb_stderr(domain, level, file, fnc, line, fmt, NULL, args);
}

static void
_frame_cb(void *data, Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Frame *frame,
          const Eina_Rectangle *damage, unsigned int damage_count)
{
   Test_Canvas *c = data;
   uint64_t id = ecore_evas_gl_drm_frame_buffer_id_get(frame);
   unsigned int i;

   ck_assert_ptr_eq(ee, c->ee);
   ck_assert_uint_ne(id, 0);
   for (i = 0; i < c->id_count; i++)
     {
        if (c->ids[i] == id) break;
     }
   if ((i == c->id_count) && (i < HELD_MAX)) c->ids[c->id_count++] = id;

   ecore_evas_gl_drm_frame_size_get(frame, &c->frame_w, &c->frame_h);
   c->frame_time = ecore_evas_gl_drm_frame_time_get(frame);
   c->frame_received = ecore_time_get();
   if (damage_count > DAMAGE_MAX)
     {
        c->damage_overflow = EINA_TRUE;
        damage_count = DAMAGE_MAX;
     }
   c->damage_count = damage_count;
   memcpy(c->damage, damage, sizeof(Eina_Rectangle) * damage_count);

   if (c->in_frame_pixels)
     c->in_frame_ok = ecore_evas_gl_drm_frame_pixels_read(frame, 0, 0, CANVAS_W, CANVAS_H,
                                                          c->in_frame_pixels, CANVAS_W * 4);

   if (c->hold)
     {
        ck_assert_uint_lt(c->held_count, HELD_MAX);
        c->held[c->held_count++] = frame;
     }
   else
     ecore_evas_gl_drm_frame_release(frame);

   if (c->frame_hook)
     {
        void (*hook)(Test_Canvas *c) = c->frame_hook;

        c->frame_hook = NULL;
        hook(c);
     }

   c->frame_count++;
   if (c->frame_count >= c->quit_at) ecore_main_loop_quit();
}

/* The frames of the buffer that is announced are held, have no dmabuf any
 * more, and may be released from here. */
static void
_buffer_free_cb(void *data, uint64_t id)
{
   Test_Canvas *c = data;
   unsigned int i;

   for (i = 0; i < c->id_count; i++)
     {
        if (c->ids[i] == id) break;
     }
   ck_assert_msg(i < c->id_count, "buffer %llu was never given",
                 (unsigned long long)id);

   ck_assert_uint_lt(c->freed_count, HELD_MAX);
   c->freed_at_frame[c->freed_count] = c->frame_count;
   c->freed[c->freed_count++] = id;

   for (i = 0; i < c->held_count; i++)
     {
        Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

        if (ecore_evas_gl_drm_frame_buffer_id_get(c->held[i]) != id) continue;

        ck_assert(!ecore_evas_gl_drm_frame_dmabuf_get(c->held[i], &dmabuf));
        if (c->release_in_buffer_free)
          {
             ecore_evas_gl_drm_frame_release(c->held[i]);
             c->held[i--] = c->held[--c->held_count];
          }
     }
}

/* The announcements of another consumer */
static void
_buffer_free_other_cb(void *data, uint64_t id)
{
   Test_Canvas *c = data;

   ck_assert_uint_lt(c->other_freed_count, HELD_MAX);
   c->other_freed[c->other_freed_count++] = id;
}

/* Another callback, for the tests that change it */
static void
_frame_other_cb(void *data, Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Frame *frame,
                const Eina_Rectangle *damage, unsigned int damage_count)
{
   Test_Canvas *c = data;

   c->other_calls++;
   _frame_cb(data, ee, frame, damage, damage_count);
}

static Eina_Bool
_guard_cb(void *data)
{
   Test_Canvas *c = data;

   c->guard = NULL;
   c->timed_out = EINA_TRUE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Runs the main loop until something quits it. The timer is only the way
 * out of a failure: a test that works never waits for it. */
static void
_loop_run(Test_Canvas *c)
{
   /* Under valgrind the suite has no time limit of its own and all is slow */
   double limit = eina_streq(getenv("CK_FORK"), "no") ? 60.0 : 4.0;

   c->timed_out = EINA_FALSE;
   c->guard = ecore_timer_add(limit, _guard_cb, c);
   ecore_main_loop_begin();
   if (c->guard) ecore_timer_del(c->guard);
   c->guard = NULL;
   ck_assert_msg(!c->timed_out, "the main loop got nowhere in %.0f s", limit);
}

static void
_frames_wait(Test_Canvas *c, unsigned int count)
{
   c->quit_at = c->frame_count + count;
   _loop_run(c);
   c->quit_at = UINT_MAX;
}

/* The frame every canvas draws first, whether it came already or not */
static void
_first_frame_wait(Test_Canvas *c)
{
   if (!c->frame_count) _frames_wait(c, 1);
}

static void
_mover_move(Test_Canvas *c, int x, int y)
{
   c->mover_rect.x = x;
   c->mover_rect.y = y;
   evas_object_move(c->mover, x, y);
}

/* A change that is certain to be drawn, and that never undoes the one
 * before, whatever the number of changes a frame gets. */
static void
_mover_step(Test_Canvas *c)
{
   _mover_move(c, 8 + ((c->mover_rect.x - 8 + 5) % 100), 40);
}

static Eina_Bool
_ticks_cb(void *data)
{
   Test_Canvas *c = data;

   if (c->ticks_change) _mover_step(c);
   if (++c->ticks < c->ticks_target) return ECORE_CALLBACK_RENEW;

   c->animator = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_ticks_wait(Test_Canvas *c, unsigned int count, Eina_Bool change)
{
   c->ticks = 0;
   c->ticks_target = count;
   c->ticks_change = change;
   c->animator = ecore_animator_add(_ticks_cb, c);
   _loop_run(c);
}

/* Changes the canvas at each tick of an animator, and never renders. */
static void
_ticks_run(Test_Canvas *c, unsigned int count)
{
   _ticks_wait(c, count, EINA_TRUE);
}

/* Lets the canvas go through ticks with nothing new to draw. */
static void
_ticks_idle(Test_Canvas *c, unsigned int count)
{
   _ticks_wait(c, count, EINA_FALSE);
}

static Evas_Object *
_rect_add(Evas *evas, int r, int g, int b, int x, int y, int w, int h)
{
   Evas_Object *rect = evas_object_rectangle_add(evas);

   evas_object_color_set(rect, r, g, b, 255);
   evas_object_move(rect, x, y);
   evas_object_resize(rect, w, h);
   evas_object_show(rect);
   return rect;
}

static void
_scene_build(Test_Canvas *c)
{
   Evas *evas = ecore_evas_get(c->ee);

   c->background = _rect_add(evas, 0, 0, 255, 0, 0, CANVAS_W, CANVAS_H);
   _rect_add(evas, 255, 0, 0, 8, 8, 32, 16);
   _rect_add(evas, 0, 255, 0, CANVAS_W - 40, CANVAS_H - 24, 32, 16);
   EINA_RECTANGLE_SET(&c->mover_rect, 56, 40, 16, 16);
   c->mover = _rect_add(evas, 255, 255, 0, c->mover_rect.x, c->mover_rect.y,
                        c->mover_rect.w, c->mover_rect.h);
}

static Eina_Bool
_canvas_open_on(Test_Canvas *c, const char *node)
{
   c->quit_at = UINT_MAX;
   c->ee = ecore_evas_gl_drm_offscreen_new(node, CANVAS_W, CANVAS_H,
                                       c->modifiers, c->modifier_count);
   if (!c->ee) return EINA_FALSE;

   c->node = strdup(node);
   ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_cb, _buffer_free_cb, c);
   _scene_build(c);
   c->shown_after = ecore_time_get();
   ecore_evas_show(c->ee);
   return EINA_TRUE;
}

/* Walks the render nodes until the engine accepts one. */
static Test_Canvas *
_canvas_new_with(const uint64_t *modifiers, unsigned int modifier_count)
{
   Test_Canvas *c;
   drmDevicePtr devices[16];
   int count, i;

   fail_if(ecore_evas_init() == 0);

   _warnings = 0;
   eina_log_domain_level_set("evas-gl-drm", EINA_LOG_LEVEL_WARN);
   eina_log_domain_level_set("ecore_evas", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, NULL);

   c = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(c);
   c->modifiers = modifiers;
   c->modifier_count = modifier_count;

   count = drmGetDevices2(0, devices, 16);
   if (count <= 0)
     {
        fprintf(stderr, "gl_drm offscreen: skipped, no DRM device\n");
        goto skip;
     }

   for (i = 0; i < count; i++)
     {
        if (!(devices[i]->available_nodes & (1 << DRM_NODE_RENDER))) continue;

        if (_canvas_open_on(c, devices[i]->nodes[DRM_NODE_RENDER]))
          {
             drmFreeDevices(devices, count);
             _warnings = 0;
             return c;
          }
        fprintf(stderr, "gl_drm offscreen: %s: refused\n",
                devices[i]->nodes[DRM_NODE_RENDER]);
     }
   drmFreeDevices(devices, count);
   fprintf(stderr, "gl_drm offscreen: skipped, no render node to draw on\n");

skip:
   eina_log_print_cb_set(NULL, NULL);
   free(c);
   ecore_evas_shutdown();
   return NULL;
}

static Test_Canvas *
_canvas_new(void)
{
   return _canvas_new_with(NULL, 0);
}

static void
_held_release_all(Test_Canvas *c)
{
   while (c->held_count)
     {
        ecore_evas_gl_drm_frame_release(c->held[--c->held_count]);
     }
}

static void
_canvas_close(Test_Canvas *c)
{
   if (c->ee) ecore_evas_free(c->ee);
   c->ee = NULL;
   _held_release_all(c);
   free(c->node);
}

static void
_canvas_free(Test_Canvas *c)
{
   _canvas_close(c);
   free(c);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_uint_eq(_warnings, 0);
   ck_assert_int_eq(ecore_evas_shutdown(), 0);
}

/* Unions the damage of the last frame into a mask of the frame and counts
 * how many of the pixels of rect it covers. */
static int
_damage_covered(Test_Canvas *c, const Eina_Rectangle *rect)
{
   unsigned char *mask;
   int x, y, covered = 0;
   unsigned int i;

   ck_assert(!c->damage_overflow);
   mask = calloc(c->frame_w * c->frame_h, 1);
   ck_assert_ptr_nonnull(mask);
   for (i = 0; i < c->damage_count; i++)
     {
        const Eina_Rectangle *d = &c->damage[i];

        ck_assert_int_ge(d->x, 0);
        ck_assert_int_ge(d->y, 0);
        ck_assert_int_le(d->x + d->w, c->frame_w);
        ck_assert_int_le(d->y + d->h, c->frame_h);
        for (y = d->y; y < d->y + d->h; y++)
          {
             memset(mask + (y * c->frame_w) + d->x, 1, d->w);
          }
     }

   for (y = rect->y; y < rect->y + rect->h; y++)
     {
        for (x = rect->x; x < rect->x + rect->w; x++)
          {
             covered += mask[(y * c->frame_w) + x];
          }
     }
   free(mask);

   return covered;
}

static Eina_Bool
_damage_covers(Test_Canvas *c, const Eina_Rectangle *rect)
{
   return _damage_covered(c, rect) == (rect->w * rect->h);
}

static Eina_Bool
_damage_is_all(Test_Canvas *c)
{
   Eina_Rectangle all;

   EINA_RECTANGLE_SET(&all, 0, 0, c->frame_w, c->frame_h);
   return _damage_covers(c, &all);
}

/* Holds every frame and changes the canvas at each tick until the driver
 * has no buffer left to draw in, which it only shows by sending no more
 * frames. Returns the number of frames held by then. */
static unsigned int
_buffers_use_up(Test_Canvas *c)
{
   c->hold = EINA_TRUE;
   _ticks_run(c, TICKS_BLOCKED);
   ck_assert_uint_ge(c->held_count, 2);
   ck_assert_uint_lt(c->held_count, TICKS_BLOCKED / 2);
   ck_assert_uint_eq(c->frame_count, c->held_count);

   return c->held_count;
}

/* The frames are read back through their dmabuf, bracketed by
 * DMA_BUF_IOCTL_SYNC. */
#ifdef HAVE_DMABUF_SYNC
# define READBACK_OR_RETURN() do { } while (0)
#else
# define READBACK_OR_RETURN() \
   do { \
      fprintf(stderr, "gl_drm offscreen: skipped, no DMA_BUF_IOCTL_SYNC here\n"); \
      return; \
   } while (0)
#endif

static void
_dmabuf_close(Ecore_Evas_Gl_Drm_Dmabuf *dmabuf)
{
   unsigned int i;

   for (i = 0; i < dmabuf->plane_count; i++)
     {
        close(dmabuf->fd[i]);
     }
}

static void
_dmabuf_get(Test_Canvas *c, unsigned int index, Ecore_Evas_Gl_Drm_Dmabuf *dmabuf)
{
   ck_assert_uint_lt(index, c->held_count);
   ck_assert(ecore_evas_gl_drm_frame_dmabuf_get(c->held[index], dmabuf));
}

#ifdef HAVE_DMABUF_SYNC
static void
_dmabuf_sync(int fd, unsigned long long flags)
{
   struct dma_buf_sync sync = { .flags = flags };

   ck_assert_int_eq(ioctl(fd, DMA_BUF_IOCTL_SYNC, &sync), 0);
}

/* Reads pixels of the dmabuf by mapping it, which waits for the GPU. */
static uint32_t
_dmabuf_pixel_get(const Ecore_Evas_Gl_Drm_Dmabuf *dmabuf, int x, int y)
{
   uint32_t *map, pixel;
   size_t size = (size_t)dmabuf->stride[0] * dmabuf->h;

   map = mmap(NULL, size, PROT_READ, MAP_SHARED, dmabuf->fd[0], 0);
   ck_assert_ptr_ne(map, MAP_FAILED);

   _dmabuf_sync(dmabuf->fd[0], DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
   pixel = map[(y * (dmabuf->stride[0] / 4)) + x] & 0x00ffffff;
   _dmabuf_sync(dmabuf->fd[0], DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);

   munmap(map, size);
   return pixel;
}

/* Reads a pixel of the buffer imported again by gbm on the node. */
static uint32_t
_imported_pixel_get(struct gbm_bo *bo, int fd, int x, int y)
{
   uint32_t *map, pixel;
   uint32_t stride;
   void *map_data = NULL;

   _dmabuf_sync(fd, DMA_BUF_SYNC_START | DMA_BUF_SYNC_READ);
   map = gbm_bo_map(bo, 0, 0, gbm_bo_get_width(bo), gbm_bo_get_height(bo),
                    GBM_BO_TRANSFER_READ, &stride, &map_data);
   ck_assert_ptr_nonnull(map);
   pixel = map[(y * (stride / 4)) + x] & 0x00ffffff;
   gbm_bo_unmap(bo, map_data);
   _dmabuf_sync(fd, DMA_BUF_SYNC_END | DMA_BUF_SYNC_READ);

   return pixel;
}

static void
_dmabuf_pixel_check(uint32_t (*pixel_get)(void *data, int x, int y), void *data,
                    int w, int h)
{
   /* Rows run top to bottom: the red rectangle is in the first rows */
   ck_assert_uint_eq(pixel_get(data, 24, 16), RED);
   ck_assert_uint_eq(pixel_get(data, w - 24, h - 16), GREEN);
   ck_assert_uint_eq(pixel_get(data, w - 24, 16), BLUE);
   ck_assert_uint_eq(pixel_get(data, 24, h - 16), BLUE);
}

static uint32_t
_mapped_pixel_cb(void *data, int x, int y)
{
   return _dmabuf_pixel_get(data, x, y);
}

typedef struct
{
   struct gbm_bo *bo;
   int fd;
} Imported;

static uint32_t
_imported_pixel_cb(void *data, int x, int y)
{
   Imported *imported = data;

   return _imported_pixel_get(imported->bo, imported->fd, x, y);
}
#endif

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_layout)
{
   Test_Canvas *c = _canvas_new();
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;
   unsigned int i;
   int fds;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   fds = _dmabuf_fd_count();

   _dmabuf_get(c, 0, &dmabuf);
   ck_assert_int_eq(_dmabuf_fd_count(), fds + 1);

   ck_assert_uint_ge(dmabuf.plane_count, 1);
   ck_assert_uint_le(dmabuf.plane_count, 4);
   ck_assert_uint_eq(dmabuf.format, DRM_FORMAT_XRGB8888);
   /* Asked for linear, and said so, not left to be guessed */
   ck_assert(dmabuf.modifier == DRM_FORMAT_MOD_LINEAR);
   ck_assert_int_eq(dmabuf.w, CANVAS_W);
   ck_assert_int_eq(dmabuf.h, CANVAS_H);
   for (i = 0; i < 4; i++)
     {
        if (i < dmabuf.plane_count)
          ck_assert_int_gt(dmabuf.fd[i], 2);
        else
          ck_assert_int_eq(dmabuf.fd[i], -1);
     }
   ck_assert_uint_ge(dmabuf.stride[0], CANVAS_W * 4);
   ck_assert_uint_eq(dmabuf.offset[0], 0);

   _dmabuf_close(&dmabuf);
   ck_assert_int_eq(_dmabuf_fd_count(), fds);

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_pixels)
{
   Test_Canvas *c;
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;

#ifdef HAVE_DMABUF_SYNC
   c->hold = EINA_TRUE;
   _frames_wait(c, 1);

   _dmabuf_get(c, 0, &dmabuf);
   _dmabuf_pixel_check(_mapped_pixel_cb, &dmabuf, CANVAS_W, CANVAS_H);
   _dmabuf_close(&dmabuf);
#endif

   _canvas_free(c);
}
EFL_END_TEST

/* What an importer gets from the layout is the canvas: the dmabuf goes back
 * into gbm, on the node, as a consumer would import it into EGL. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_import)
{
   Test_Canvas *c;
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

   READBACK_OR_RETURN();
   c = _canvas_new();
   if (!c) return;

#ifdef HAVE_DMABUF_SYNC
   {
      struct gbm_import_fd_modifier_data data = { 0 };
      struct gbm_device *gbm;
      Imported imported;
      int node_fd;

      c->hold = EINA_TRUE;
      _frames_wait(c, 1);
      _dmabuf_get(c, 0, &dmabuf);

      node_fd = open(c->node, O_RDWR | O_CLOEXEC);
      ck_assert_int_ge(node_fd, 0);
      gbm = gbm_create_device(node_fd);
      ck_assert_ptr_nonnull(gbm);

      data.width = dmabuf.w;
      data.height = dmabuf.h;
      data.format = dmabuf.format;
      data.num_fds = dmabuf.plane_count;
      data.fds[0] = dmabuf.fd[0];
      data.strides[0] = dmabuf.stride[0];
      data.offsets[0] = dmabuf.offset[0];
      data.modifier = dmabuf.modifier;
      imported.bo = gbm_bo_import(gbm, GBM_BO_IMPORT_FD_MODIFIER, &data,
                                  GBM_BO_USE_RENDERING);
      ck_assert_ptr_nonnull(imported.bo);
      imported.fd = dmabuf.fd[0];

      ck_assert_int_eq(gbm_bo_get_width(imported.bo), CANVAS_W);
      ck_assert_int_eq(gbm_bo_get_height(imported.bo), CANVAS_H);
      ck_assert_uint_eq(gbm_bo_get_format(imported.bo), DRM_FORMAT_XRGB8888);
      ck_assert_uint_eq(gbm_bo_get_stride(imported.bo), dmabuf.stride[0]);
      _dmabuf_pixel_check(_imported_pixel_cb, &imported, CANVAS_W, CANVAS_H);

      gbm_bo_destroy(imported.bo);
      gbm_device_destroy(gbm);
      close(node_fd);
      _dmabuf_close(&dmabuf);
   }
#endif

   _canvas_free(c);
}
EFL_END_TEST

/* A buffer id names one dmabuf, whichever frame it comes with. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_buffer_identity)
{
   Test_Canvas *c = _canvas_new();
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf, again;
   struct stat st, other;
   unsigned int i, held;
   Eina_Bool found = EINA_FALSE;

   if (!c) return;

   held = _buffers_use_up(c);
   ck_assert_uint_ge(held, 2);

   for (i = 0; i < held; i++)
     {
        unsigned int j;

        _dmabuf_get(c, i, &dmabuf);
        ck_assert_int_eq(fstat(dmabuf.fd[0], &st), 0);

        /* Again: other descriptors, the same buffer */
        _dmabuf_get(c, i, &again);
        ck_assert_int_ne(again.fd[0], dmabuf.fd[0]);
        ck_assert_int_eq(fstat(again.fd[0], &other), 0);
        ck_assert(st.st_ino == other.st_ino);
        _dmabuf_close(&again);

        /* A buffer of its own for each id */
        for (j = 0; j < i; j++)
          {
             _dmabuf_get(c, j, &again);
             ck_assert_int_eq(fstat(again.fd[0], &other), 0);
             ck_assert(st.st_ino != other.st_ino);
             _dmabuf_close(&again);
          }
        _dmabuf_close(&dmabuf);
     }

   /* The buffer that comes back is the same one */
   _dmabuf_get(c, 0, &dmabuf);
   ck_assert_int_eq(fstat(dmabuf.fd[0], &st), 0);
   _dmabuf_close(&dmabuf);
   _held_release_all(c);
   c->hold = EINA_TRUE;
   for (i = 0; i < held; i++)
     {
        _mover_step(c);
        _frames_wait(c, 1);
     }
   for (i = 0; i < c->held_count; i++)
     {
        uint64_t id = ecore_evas_gl_drm_frame_buffer_id_get(c->held[i]);

        if (id != c->ids[0]) continue;
        _dmabuf_get(c, i, &dmabuf);
        ck_assert_int_eq(fstat(dmabuf.fd[0], &other), 0);
        ck_assert(st.st_ino == other.st_ino);
        _dmabuf_close(&dmabuf);
        found = EINA_TRUE;
     }
   ck_assert(found);

   _canvas_free(c);
}
EFL_END_TEST

/* The descriptors outlive the frame and the canvas, and are not leaked. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_outlives)
{
   int nodes = _render_nodes_fd_count();
   Test_Canvas *c = _canvas_new();
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;
   struct stat st;
   int fds;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _dmabuf_get(c, 0, &dmabuf);

   _held_release_all(c);
   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_int_eq(fstat(dmabuf.fd[0], &st), 0);
   ck_assert_int_eq(_render_nodes_fd_count(), nodes);

   fds = _dmabuf_fd_count();
   _dmabuf_close(&dmabuf);
   ck_assert_int_eq(_dmabuf_fd_count(), fds - 1);

   _canvas_free(c);
}
EFL_END_TEST

/* A frame whose buffer went with the canvas or its size has nothing to
 * export, and says so without touching what it was given. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_gone)
{
   Test_Canvas *c = _canvas_new();
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->held_count, 2);

   memset(&dmabuf, 0xa5, sizeof(dmabuf));
   ck_assert(!ecore_evas_gl_drm_frame_dmabuf_get(c->held[0], &dmabuf));
   ck_assert_uint_eq(dmabuf.plane_count, 0xa5a5a5a5);

   _dmabuf_get(c, 1, &dmabuf);
   ck_assert_int_eq(dmabuf.w, 160);
   ck_assert_int_eq(dmabuf.h, 120);
   _dmabuf_close(&dmabuf);

   ecore_evas_free(c->ee);
   c->ee = NULL;
   memset(&dmabuf, 0xa5, sizeof(dmabuf));
   ck_assert(!ecore_evas_gl_drm_frame_dmabuf_get(c->held[1], &dmabuf));
   ck_assert_uint_eq(dmabuf.plane_count, 0xa5a5a5a5);

   _canvas_free(c);
}
EFL_END_TEST

#define SENTINEL 0xa5a5a5a5u

/* What the scene of the canvas has at a pixel, as the frames hold it. */
static uint32_t
_scene_pixel(const Test_Canvas *c, int x, int y)
{
   if ((x >= c->mover_rect.x) && (x < (c->mover_rect.x + c->mover_rect.w)) &&
       (y >= c->mover_rect.y) && (y < (c->mover_rect.y + c->mover_rect.h)))
     return 0xff000000u | RED | GREEN;
   if ((x >= 8) && (x < 40) && (y >= 8) && (y < 24)) return 0xff000000u | RED;
   if ((x >= (CANVAS_W - 40)) && (x < (CANVAS_W - 8)) &&
       (y >= (CANVAS_H - 24)) && (y < (CANVAS_H - 8)))
     return 0xff000000u | GREEN;
   return 0xff000000u | BLUE;
}

/* The rectangle x, y, w x h of the scene is what pixels says, from the
 * stride it was read with. */
static void
_scene_check(const Test_Canvas *c, const uint32_t *pixels, int stride, int x, int y, int w, int h)
{
   int i, j;

   for (j = 0; j < h; j++)
     for (i = 0; i < w; i++)
       ck_assert_msg(pixels[(j * (stride / 4)) + i] == _scene_pixel(c, x + i, y + j),
                     "pixel %d,%d is %#x, the scene has %#x", x + i, y + j,
                     pixels[(j * (stride / 4)) + i], _scene_pixel(c, x + i, y + j));
}

static uint32_t *
_pixels_new(size_t count)
{
   uint32_t *pixels = malloc(count * sizeof(uint32_t));
   size_t i;

   ck_assert_ptr_nonnull(pixels);
   for (i = 0; i < count; i++) pixels[i] = SENTINEL;
   return pixels;
}

/* Nothing of the pixels was written */
static void
_pixels_untouched(const uint32_t *pixels, size_t count)
{
   size_t i;

   for (i = 0; i < count; i++) ck_assert_uint_eq(pixels[i], SENTINEL);
}

/* What was drawn in a frame is what the GPU reads back from it, with the
 * origin at the top left and the alpha at 0xff. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_whole)
{
   Test_Canvas *c = _canvas_new();
   uint32_t *pixels;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);

   pixels = _pixels_new(CANVAS_W * CANVAS_H);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, CANVAS_W, CANVAS_H,
                                                 pixels, CANVAS_W * 4));
   _scene_check(c, pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
   free(pixels);

   _canvas_free(c);
}
EFL_END_TEST

/* A rectangle read into a buffer with wider rows is where it belongs, and
 * the bytes around it are not written. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_stride)
{
   Test_Canvas *c = _canvas_new();
   /* Takes the red rectangle at its left and the mover at its right, and
    * ends in a row that has no room beyond its pixels */
   const int x = 4, y = 6, w = 60, h = 40, row = 100;
   uint32_t *pixels;
   int i, j;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);

   pixels = _pixels_new(row * h);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], x, y, w, h, pixels, row * 4));
   _scene_check(c, pixels, row * 4, x, y, w, h);
   for (j = 0; j < h; j++)
     for (i = w; i < row; i++)
       ck_assert_uint_eq(pixels[(j * row) + i], SENTINEL);
   free(pixels);

   /* A single row, and a single pixel in the last corner */
   pixels = _pixels_new(row * 2);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], 20, 10, 30, 1, pixels, row * 4));
   _scene_check(c, pixels, row * 4, 20, 10, 30, 1);
   ck_assert_uint_eq(pixels[30], SENTINEL);
   ck_assert_uint_eq(pixels[row], SENTINEL);
   free(pixels);
   pixels = _pixels_new(4);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], CANVAS_W - 1, CANVAS_H - 1, 1, 1,
                                                 pixels, 8));
   ck_assert_uint_eq(pixels[0], 0xff000000u | BLUE);
   ck_assert_uint_eq(pixels[1], SENTINEL);
   free(pixels);

   _canvas_free(c);
}
EFL_END_TEST

/* A read that cannot be done says so and writes nothing. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_refused)
{
   Test_Canvas *c = _canvas_new();
   uint32_t *pixels;
   const int bad[][5] =
     {
        /* x, y, w, h, stride */
        { -1, 0, 16, 16, 64 }, { 0, -1, 16, 16, 64 },
        { 0, 0, 0, 16, 64 }, { 0, 0, 16, 0, 64 }, { 0, 0, -16, 16, 64 }, { 0, 0, 16, -16, 64 },
        { CANVAS_W - 15, 0, 16, 16, 64 }, { 0, CANVAS_H - 15, 16, 16, 64 },
        { CANVAS_W, 0, 1, 1, 64 }, { 0, CANVAS_H, 1, 1, 64 },
        { 0, 0, CANVAS_W + 1, 1, (CANVAS_W + 1) * 4 }, { 0, 0, 1, CANVAS_H + 1, 64 },
        { 0, 0, 16, 16, 63 }, { 0, 0, 16, 16, 60 }, { 0, 0, 16, 16, 0 },
        { 0, 0, 16, 16, -64 },
        { INT_MAX, 0, 16, 16, 64 }, { 0, INT_MAX, 16, 16, 64 }, { 0, 0, INT_MAX, 16, INT_MAX },
        { 1, 1, INT_MAX, 16, 64 },
     };
   unsigned int i;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);

   pixels = _pixels_new(CANVAS_W * (CANVAS_H + 1));
   for (i = 0; i < (sizeof(bad) / sizeof(bad[0])); i++)
     ck_assert_msg(!ecore_evas_gl_drm_frame_pixels_read(c->held[0], bad[i][0], bad[i][1],
                                                        bad[i][2], bad[i][3], pixels, bad[i][4]),
                   "the read %u was not refused", i);
   _pixels_untouched(pixels, CANVAS_W * (CANVAS_H + 1));

   /* What the arguments have to be, and what the canvas does after a no */
   eina_log_print_cb_set(NULL, NULL);
   ck_assert(!ecore_evas_gl_drm_frame_pixels_read(NULL, 0, 0, 16, 16, pixels, 64));
   ck_assert(!ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, 16, 16, NULL, 64));
   eina_log_print_cb_set(_log_count_cb, NULL);
   _warnings = 0;
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, CANVAS_W, CANVAS_H,
                                                 pixels, CANVAS_W * 4));
   _scene_check(c, pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
   free(pixels);

   _canvas_free(c);
}
EFL_END_TEST

/* The frame of a canvas that was resized has no buffer to read, the one of
 * the new size reads right whole, and so does a bigger rectangle than the
 * old size had. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_resize)
{
   Test_Canvas *c = _canvas_new();
   uint32_t *pixels;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   pixels = _pixels_new(160 * 120);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, CANVAS_W, CANVAS_H,
                                                 pixels, 160 * 4));

   ecore_evas_resize(c->ee, 160, 120);
   evas_object_resize(c->background, 160, 120);
   _frames_wait(c, 1);
   ck_assert_int_eq(c->frame_w, 160);
   ck_assert_int_eq(c->frame_h, 120);

   ck_assert(!ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, 16, 16, pixels, 160 * 4));
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[1], 0, 0, 160, 120, pixels, 160 * 4));
   _scene_check(c, pixels, 160 * 4, 0, 0, 160, 120);
   ck_assert(!ecore_evas_gl_drm_frame_pixels_read(c->held[1], 0, 0, 161, 120, pixels, 161 * 4));
   free(pixels);

   _canvas_free(c);
}
EFL_END_TEST

/* A buffer whose rows are not a multiple of 4 bytes apart is filled as
 * well, as the shm buffer of a client can be, and the bytes between its rows
 * are not written. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_stride_unaligned)
{
   Test_Canvas *c = _canvas_new();
   const int x = 4, y = 6, w = 60, h = 40, stride = (w * 4) + 6;
   unsigned char *bytes;
   int i, j, k;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);

   bytes = malloc((size_t)stride * h);
   ck_assert_ptr_nonnull(bytes);
   memset(bytes, 0xa5, (size_t)stride * h);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], x, y, w, h, bytes, stride));
   for (j = 0; j < h; j++)
     {
        for (i = 0; i < w; i++)
          {
             uint32_t pixel;

             memcpy(&pixel, bytes + ((size_t)j * stride) + (i * 4), sizeof(pixel));
             ck_assert_msg(pixel == _scene_pixel(c, x + i, y + j),
                           "pixel %d,%d is %#x, the scene has %#x", x + i, y + j,
                           pixel, _scene_pixel(c, x + i, y + j));
          }
        for (k = w * 4; k < stride; k++)
          ck_assert_uint_eq(bytes[((size_t)j * stride) + k], 0xa5);
     }
   free(bytes);

   _canvas_free(c);
}
EFL_END_TEST

/* A frame whose canvas was freed has no buffer to read. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_gone)
{
   Test_Canvas *c = _canvas_new();
   uint32_t *pixels;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   pixels = _pixels_new(CANVAS_W * CANVAS_H);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, CANVAS_W, CANVAS_H,
                                                 pixels, CANVAS_W * 4));

   ecore_evas_free(c->ee);
   c->ee = NULL;
   memset(pixels, 0xa5, CANVAS_W * CANVAS_H * 4);
   ck_assert(!ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, CANVAS_W, CANVAS_H,
                                                  pixels, CANVAS_W * 4));
   _pixels_untouched(pixels, CANVAS_W * CANVAS_H);
   free(pixels);

   _canvas_free(c);
}
EFL_END_TEST

/* Reading leaves the canvas drawing right, frame after frame: what it
 * binds is put back, and the buffers cycle through the reads. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_then_draw)
{
   Test_Canvas *c = _canvas_new();
   uint32_t *pixels;
   int i;

   if (!c) return;

   pixels = _pixels_new(CANVAS_W * CANVAS_H);
   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   for (i = 0; i < 12; i++)
     {
        Ecore_Evas_Gl_Drm_Frame *frame = c->held[c->held_count - 1];

        ck_assert(ecore_evas_gl_drm_frame_pixels_read(frame, 0, 0, CANVAS_W, CANVAS_H,
                                                      pixels, CANVAS_W * 4));
        _scene_check(c, pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
        _held_release_all(c);
        _mover_step(c);
        _frames_wait(c, 1);
     }
   free(pixels);

   _canvas_free(c);
}
EFL_END_TEST

/* The frame callback runs inside the render, and may read the frame it
 * is given: the next frames are drawn right. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_in_callback)
{
   Test_Canvas *c = _canvas_new();
   int i;

   if (!c) return;

   c->in_frame_pixels = _pixels_new(CANVAS_W * CANVAS_H);
   for (i = 0; i < 4; i++)
     {
        c->in_frame_ok = EINA_FALSE;
        _mover_step(c);
        _frames_wait(c, 1);
        ck_assert(c->in_frame_ok);
        _scene_check(c, c->in_frame_pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
     }
   free(c->in_frame_pixels);
   c->in_frame_pixels = NULL;

   _canvas_free(c);
}
EFL_END_TEST

/* Reading a frame of one canvas leaves another canvas of the process
 * drawing right, and reads right itself after the other drew. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_two_canvases)
{
   Test_Canvas *c = _canvas_new();
   Test_Canvas *other;
   uint32_t *pixels;
   int i;

   if (!c) return;

   other = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(other);
   ck_assert(_canvas_open_on(other, c->node));
   c->hold = EINA_TRUE;
   other->hold = EINA_TRUE;
   _first_frame_wait(c);
   _first_frame_wait(other);

   pixels = _pixels_new(CANVAS_W * CANVAS_H);
   for (i = 0; i < 6; i++)
     {
        ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[c->held_count - 1], 0, 0,
                                                      CANVAS_W, CANVAS_H, pixels, CANVAS_W * 4));
        _scene_check(c, pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
        _held_release_all(c);

        _mover_step(other);
        _frames_wait(other, 1);
        ck_assert(ecore_evas_gl_drm_frame_pixels_read(other->held[other->held_count - 1], 0, 0,
                                                      CANVAS_W, CANVAS_H, pixels, CANVAS_W * 4));
        _scene_check(other, pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
        _held_release_all(other);

        _mover_step(c);
        _frames_wait(c, 1);
     }
   free(pixels);

   _canvas_close(other);
   free(other);
   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_node_required)
{
   char file[] = "/tmp/ecore_evas_gl_drm_XXXXXX";
   int nulls, fd;

   fail_if(ecore_evas_init() == 0);
   eina_log_domain_level_set("ecore_evas", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, NULL);
   nulls = _dev_null_fd_count();

   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new(NULL, CANVAS_W, CANVAS_H,
                                                     NULL, 0));
   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new("/nonexistent/renderD0",
                                                     CANVAS_W, CANVAS_H, NULL, 0));
   ck_assert_ptr_nonnull(strstr(_last_log, "Could not open"));

   /* What opens and is not a render node is refused as such, whatever the
    * engine would have made of it */
   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new("/dev/null",
                                                     CANVAS_W, CANVAS_H, NULL, 0));
   ck_assert_ptr_nonnull(strstr(_last_log, "not a DRM render node"));

   fd = mkstemp(file);
   ck_assert_int_ge(fd, 0);
   close(fd);
   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new(file, CANVAS_W, CANVAS_H,
                                                     NULL, 0));
   unlink(file);
   ck_assert_ptr_nonnull(strstr(_last_log, "not a DRM render node"));

   ck_assert_int_eq(_dev_null_fd_count(), nulls);

   eina_log_print_cb_set(NULL, NULL);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* A card node is a DRM device of the same GPU, but not a render node */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_card_node_refused)
{
   char path[64];
   int i, fd, cards;

   for (i = 0; i < 64; i++)
     {
        snprintf(path, sizeof(path), "/dev/dri/card%d", i);
        fd = open(path, O_RDWR | O_CLOEXEC);
        if (fd >= 0) break;
     }
   if (fd < 0)
     {
        fprintf(stderr, "No card node can be opened, the refusal of one is not tested\n");
        return;
     }
   close(fd);

   fail_if(ecore_evas_init() == 0);
   eina_log_domain_level_set("ecore_evas", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, NULL);
   cards = _card_nodes_fd_count();

   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new(path, CANVAS_W, CANVAS_H,
                                                     NULL, 0));
   ck_assert_ptr_nonnull(strstr(_last_log, "not a DRM render node"));
   ck_assert_int_eq(_card_nodes_fd_count(), cards);

   eina_log_print_cb_set(NULL, NULL);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_first_frame)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);

   ck_assert_uint_eq(c->frame_count, 1);
   ck_assert_int_eq(c->frame_w, CANVAS_W);
   ck_assert_int_eq(c->frame_h, CANVAS_H);
   ck_assert(_damage_is_all(c));
   ck_assert_ptr_null(ecore_evas_data_get(c->ee, "device"));
   ck_assert_str_eq(ecore_evas_engine_name_get(c->ee), "gl_drm");

   _canvas_free(c);
}
EFL_END_TEST

/* Nothing here calls a render: the frames come from the main loop, which
 * ticks the canvas by itself. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_ticks)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   _frames_wait(c, 1);
   _ticks_run(c, 10);

   ck_assert_uint_ge(c->frame_count, 3);

   _canvas_free(c);
}
EFL_END_TEST

static void
_mover_step_job(void *data)
{
   _mover_step(data);
}

/* One callback per frame, and a change alone, with no animator around,
 * ends up drawn. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_one_callback_per_frame)
{
   Test_Canvas *c = _canvas_new();
   int i;

   if (!c) return;

   _frames_wait(c, 1);
   for (i = 0; i < 5; i++)
     {
        unsigned int before = c->frame_count;

        ecore_job_add(_mover_step_job, c);
        _frames_wait(c, 1);
        ck_assert_uint_eq(c->frame_count, before + 1);
        ck_assert(_damage_covers(c, &c->mover_rect));
     }

   _canvas_free(c);
}
EFL_END_TEST

/* The consumer holds frames and the canvas keeps changing. No frame comes
 * while every buffer is held, the engine has nothing to complain about,
 * and the changes made meanwhile come with the frame that follows a
 * release, with nothing done but the release. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_throttle)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held;

   if (!c) return;

   held = _buffers_use_up(c);
   ck_assert_uint_eq(_warnings, 0);

   /* The canvas had its chances to draw the last change, and could not. */
   _ticks_idle(c, 5);
   ck_assert_uint_eq(c->frame_count, held);

   /* The animator is gone and nothing else is going to wake the loop but
    * what the canvas arms by itself. */
   ecore_evas_gl_drm_frame_release(c->held[--c->held_count]);
   _frames_wait(c, 1);

   ck_assert_uint_eq(c->frame_count, held + 1);
   ck_assert_uint_eq(c->held_count, held);
   ck_assert(_damage_covers(c, &c->mover_rect));
   ck_assert_uint_eq(_warnings, 0);

   _canvas_free(c);
}
EFL_END_TEST

/* What the consumer lets go of later still brings what changed. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_throttle_released_in_order)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held;
   int i;

   if (!c) return;

   held = _buffers_use_up(c);

   for (i = 0; i < 3; i++)
     {
        unsigned int before = c->frame_count;

        _mover_move(c, 10 + (i * 8), 10);
        _ticks_idle(c, 5);
        ck_assert_uint_eq(c->frame_count, before);
        ecore_evas_gl_drm_frame_release(c->held[0]);
        c->held_count--;
        memmove(c->held, c->held + 1, sizeof(c->held[0]) * c->held_count);
        _frames_wait(c, 1);
        ck_assert_uint_eq(c->frame_count, before + 1);
        ck_assert(_damage_covers(c, &c->mover_rect));
     }
   ck_assert_uint_eq(c->held_count, held);
   ck_assert_uint_eq(_warnings, 0);

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_ids)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held, i;

   if (!c) return;

   held = _buffers_use_up(c);
   /* Each frame is in a buffer of its own while all are held */
   ck_assert_uint_eq(c->id_count, held);

   _held_release_all(c);
   c->hold = EINA_FALSE;
   for (i = 0; i < held * 2; i++)
     {
        _mover_step(c);
        _frames_wait(c, 1);
     }
   /* And no other buffer ever comes */
   ck_assert_uint_eq(c->id_count, held);

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_resize)
{
   Test_Canvas *c = _canvas_new();
   int w, h;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   ck_assert_int_eq(c->frame_w, CANVAS_W);

   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ck_assert_int_eq(c->frame_w, 160);
   ck_assert_int_eq(c->frame_h, 120);
   ck_assert(_damage_is_all(c));

   /* The frame of the old size is still ours, and still says what it is */
   ecore_evas_gl_drm_frame_size_get(c->held[0], &w, &h);
   ck_assert_int_eq(w, CANVAS_W);
   ck_assert_int_eq(h, CANVAS_H);
   _held_release_all(c);

   c->hold = EINA_FALSE;
   ecore_evas_resize(c->ee, 64, 48);
   _frames_wait(c, 1);
   ck_assert_int_eq(c->frame_w, 64);
   ck_assert_int_eq(c->frame_h, 48);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
}
EFL_END_TEST

/* The frames held when the canvas is resized have no buffer left to
 * count: the new size is drawn without the consumer releasing a thing. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_resize_throttled)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held;

   if (!c) return;

   held = _buffers_use_up(c);

   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, held + 1);
   ck_assert_int_eq(c->frame_w, 160);
   ck_assert_int_eq(c->frame_h, 120);
   ck_assert(_damage_is_all(c));

   /* ... and the new surface is used up and freed again like the first */
   _ticks_run(c, TICKS_BLOCKED);
   ck_assert_uint_gt(c->frame_count, held + 1);
   ck_assert_uint_eq(_warnings, 0);

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_free_with_frames_held)
{
   int nodes = _render_nodes_fd_count();
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->held_count, 2);

   ecore_evas_free(c->ee);
   c->ee = NULL;
   /* The canvas is gone, its frames are not */
   _held_release_all(c);

   ck_assert_int_eq(_render_nodes_fd_count(), nodes);
   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_release_before_free)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _held_release_all(c);
   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_resize_then_free)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ecore_evas_free(c->ee);
   c->ee = NULL;
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

/* Two canvases of a process share the node, and the node stays open for
 * the second one when the first goes away. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_two_canvases)
{
   int nodes = _render_nodes_fd_count();
   Test_Canvas *c = _canvas_new();
   Test_Canvas *other;
   int render_fds;

   if (!c) return;

   render_fds = _render_nodes_fd_count();

   other = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(other);
   ck_assert(_canvas_open_on(other, c->node));
   /* One descriptor for both, and not one more than the engine's own */
   ck_assert_int_le(_render_nodes_fd_count(), render_fds + 1);

   _first_frame_wait(c);
   _first_frame_wait(other);
   ck_assert_uint_ge(c->frame_count, 1);
   ck_assert_uint_ge(other->frame_count, 1);

   _canvas_close(c);
   _mover_step(other);
   _frames_wait(other, 1);
   ck_assert_uint_ge(other->frame_count, 2);

   _canvas_close(other);
   free(other);
   ck_assert_int_eq(_render_nodes_fd_count(), nodes);

   free(c);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_uint_eq(_warnings, 0);
   ck_assert_int_eq(ecore_evas_shutdown(), 0);
}
EFL_END_TEST

/* The engine draws on one node per process: a canvas on another one is
 * refused and leaves the first alone. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_other_node)
{
   Test_Canvas *c = _canvas_new();
   int render_fds;

   if (!c) return;

   render_fds = _render_nodes_fd_count();
   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new("/dev/null",
                                                     CANVAS_W, CANVAS_H, NULL, 0));
   ck_assert_int_eq(_render_nodes_fd_count(), render_fds);

   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, 1);

   /* The refusal logged an error, the canvas did not */
   _warnings = 0;
   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_no_card_node)
{
   int cards = _card_nodes_fd_count();
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   _frames_wait(c, 1);
   ck_assert_int_eq(_card_nodes_fd_count(), cards);
   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ck_assert_int_eq(_card_nodes_fd_count(), cards);

   _canvas_free(c);
   ck_assert_int_eq(_card_nodes_fd_count(), cards);
}
EFL_END_TEST

/* A canvas with no screen refuses what needs one, and says so. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_no_screen)
{
   Test_Canvas *c = _canvas_new();
   int x, y, w, h;

   if (!c) return;

   ecore_evas_rotation_set(c->ee, 90);
   ck_assert_int_eq(ecore_evas_rotation_get(c->ee), 0);
   ecore_evas_fullscreen_set(c->ee, EINA_TRUE);
   ck_assert(!ecore_evas_fullscreen_get(c->ee));
   /* Both refusals are logged as such, which is not a failure here */
   ck_assert_uint_eq(_warnings, 2);
   _warnings = 0;

   ecore_evas_screen_geometry_get(c->ee, &x, &y, &w, &h);
   ck_assert_int_eq(w, CANVAS_W);
   ck_assert_int_eq(h, CANVAS_H);
   ecore_evas_pointer_xy_get(c->ee, &x, &y);

   /* It still draws, upright */
   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   ck_assert_int_eq(c->frame_w, CANVAS_W);
   ck_assert_int_eq(c->frame_h, CANVAS_H);

   _canvas_free(c);
}
EFL_END_TEST

/* A hidden canvas draws nothing, and draws everything when shown. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_hidden)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   _frames_wait(c, 1);

   ecore_evas_hide(c->ee);
   _ticks_run(c, 10);
   _ticks_idle(c, 5);
   ck_assert_uint_eq(c->frame_count, 1);

   ecore_evas_show(c->ee);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, 2);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
}
EFL_END_TEST

/* With no callback frames are given back at once, and the first one for a
 * callback set later covers the canvas. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_callback_unset)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   _frames_wait(c, 1);

   ecore_evas_gl_drm_frame_callbacks_set(c->ee, NULL, NULL, NULL);
   /* More frames than buffers: all of them were given back */
   _ticks_run(c, TICKS_BLOCKED);
   ck_assert_uint_eq(c->frame_count, 1);

   ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_cb, _buffer_free_cb, c);
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, 2);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
}
EFL_END_TEST

/* The canvas of another engine has no frames to give. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_other_engine)
{
   Ecore_Evas *ee;

   fail_if(ecore_evas_init() == 0);
   eina_log_domain_level_set("ecore_evas", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, NULL);
   _warnings = 0;
   ee = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   fail_if(ee == NULL);

   ecore_evas_gl_drm_frame_callbacks_set(ee, _frame_cb, NULL, NULL);
   ck_assert_uint_eq(_warnings, 1);
   ck_assert_ptr_nonnull(strstr(_last_log, "was not made by"));

   ecore_evas_free(ee);
   eina_log_print_cb_set(NULL, NULL);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

static void
_interface_function_never_called(Ecore_Evas *ee EINA_UNUSED,
                                 Ecore_Evas_Gl_Drm_Frame_Cb frame_func EINA_UNUSED,
                                 Ecore_Evas_Gl_Drm_Buffer_Free_Cb buffer_free_func EINA_UNUSED,
                                 const void *data)
{
   Eina_Bool *called = (Eina_Bool *)data;

   *called = EINA_TRUE;
}

/* The "drm" interface of an older module has no function to set the frame
 * callback, and the library must not look for one in it. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_interface_version)
{
   Ecore_Evas_Interface_Drm *iface;
   Eina_Bool called = EINA_FALSE;
   Ecore_Evas *ee;

   fail_if(ecore_evas_init() == 0);
   eina_log_domain_level_set("ecore_evas", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, NULL);
   _warnings = 0;
   ee = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   fail_if(ee == NULL);

   iface = calloc(1, sizeof(Ecore_Evas_Interface_Drm));
   ck_assert_ptr_nonnull(iface);
   iface->base.name = "drm";
   iface->base.version = 2;
   iface->frame_callbacks_set = _interface_function_never_called;
   ee->engine.ifaces = eina_list_append(ee->engine.ifaces, iface);

   ecore_evas_gl_drm_frame_callbacks_set(ee, _frame_cb, NULL, &called);
   ck_assert(!called);
   ck_assert_uint_eq(_warnings, 1);

   ecore_evas_free(ee);
   eina_log_print_cb_set(NULL, NULL);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* Whatever changes the callback, what it gets first is not relative to what
 * the other got: it covers the canvas. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_callback_replaced)
{
   Test_Canvas *c = _canvas_new();
   int i;

   if (!c) return;

   /* The first frame of each buffer is drawn whole, whatever the damage */
   for (i = 0; i < 6; i++)
     {
        _mover_step(c);
        _frames_wait(c, 1);
     }
   /* A small change is a small damage, or the rest proves nothing */
   ck_assert(!_damage_is_all(c));

   ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_other_cb, _buffer_free_cb, c);
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->other_calls, 1);
   ck_assert(_damage_is_all(c));

   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert(!_damage_is_all(c));

   ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_cb, _buffer_free_cb, c);
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
}
EFL_END_TEST

/* The frames held by the callback that is gone are still released, after
 * another one took over. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_callback_unset_with_frames_held)
{
   Test_Canvas *c = _canvas_new();
   Ecore_Evas_Gl_Drm_Frame *old;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   old = c->held[0];
   c->held_count = 0;

   ecore_evas_gl_drm_frame_callbacks_set(c->ee, NULL, NULL, NULL);
   ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_other_cb, _buffer_free_cb, c);
   ecore_evas_gl_drm_frame_release(old);

   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->other_calls, 1);
   ck_assert_uint_eq(c->held_count, 1);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
}
EFL_END_TEST

/* A canvas hidden while it waits for a buffer shows again, and draws when a
 * frame is released. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_hidden_throttled)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held;

   if (!c) return;

   held = _buffers_use_up(c);

   ecore_evas_hide(c->ee);
   _ticks_idle(c, 5);
   ecore_evas_show(c->ee);
   _ticks_idle(c, 5);
   ck_assert_uint_eq(c->frame_count, held);

   ecore_evas_gl_drm_frame_release(c->held[--c->held_count]);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, held + 1);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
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
        _mover_step(c);
        _frames_wait(c, 1);
     }
   ck_assert_uint_ge(c->held_count, 3);
   _held_release_all(c);
   c->hold = EINA_FALSE;
}

/* Each buffer given is announced once, as the resize destroys it and before
 * a frame of the new size comes, and the new ones are not announced. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_resize)
{
   Test_Canvas *c = _canvas_new();
   unsigned int i, delivered, frames;

   if (!c) return;

   _buffers_cycle(c);
   delivered = c->id_count;
   frames = c->frame_count;
   ck_assert_uint_ge(delivered, 3);
   ck_assert_uint_eq(c->freed_count, 0);

   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->freed_count, delivered);
   for (i = 0; i < delivered; i++)
     {
        ck_assert_uint_eq(_freed_times(c, c->ids[i]), 1);
        ck_assert_uint_eq(c->freed_at_frame[i], frames);
     }
   ck_assert_uint_eq(c->id_count, delivered + 1);
   ck_assert_uint_eq(_freed_times(c, c->ids[delivered]), 0);

   ecore_evas_resize(c->ee, 64, 48);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->freed_count, delivered + 1);
   ck_assert_uint_eq(_freed_times(c, c->ids[delivered]), 1);

   _canvas_free(c);
}
EFL_END_TEST

/* The canvas that is freed announces what it still has before it returns,
 * and the callback has no use for the canvas. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_canvas_free)
{
   Test_Canvas *c = _canvas_new();
   unsigned int i;

   if (!c) return;

   _buffers_cycle(c);
   ck_assert_uint_ge(c->id_count, 3);
   ck_assert_uint_eq(c->freed_count, 0);

   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_uint_eq(c->freed_count, c->id_count);
   for (i = 0; i < c->id_count; i++)
     {
        ck_assert_uint_eq(_freed_times(c, c->ids[i]), 1);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* Frames held across the resize and the free: announced while held, with
 * no dmabuf left, and released from the callback or later. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_frames_held)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->held_count, 2);

   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->freed_count, 2);
   ck_assert_uint_eq(c->held_count, 3);
   _held_release_all(c);

   /* Released by the callback itself: not twice, not never */
   c->release_in_buffer_free = EINA_TRUE;
   _mover_step(c);
   _frames_wait(c, 1);
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->held_count, 2);
   ecore_evas_resize(c->ee, 64, 48);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->held_count, 1);

   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_uint_eq(c->held_count, 0);

   _canvas_free(c);
}
EFL_END_TEST

/* The canvas is freed while the frames are held, and they are released
 * after: the announcement has come, the frame is still valid. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_then_release)
{
   Test_Canvas *c = _canvas_new();
   unsigned int held;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _mover_step(c);
   _frames_wait(c, 1);
   held = c->held_count;
   ck_assert_uint_eq(held, 2);

   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_uint_eq(c->freed_count, 2);
   ck_assert_uint_eq(c->held_count, held);
   _held_release_all(c);

   _canvas_free(c);
}
EFL_END_TEST

/* Something else holds the Evas, which then outlives the canvas: the
 * consumer is told of every buffer before ecore_evas_free() returns all the
 * same, and nothing of the canvas is read when the Evas goes. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_evas_referenced)
{
   Test_Canvas *c = _canvas_new();
   Evas *evas;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->id_count, 2);

   evas = ecore_evas_get(c->ee);
   efl_ref(evas);
   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_uint_eq(c->freed_count, 2);

   /* The frames are the consumer's to release, whenever */
   _held_release_all(c);
   efl_unref(evas);
   ck_assert_uint_eq(c->freed_count, 2);

   _canvas_free(c);
}
EFL_END_TEST

/* A consumer that replaces the other is not told of what it never got, and
 * the old one is told at once of what it knew, only once. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_consumer_replaced)
{
   Test_Canvas *c = _canvas_new();
   unsigned int known, i;

   if (!c) return;

   _buffers_cycle(c);
   known = c->id_count;
   ck_assert_uint_ge(known, 3);

   ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_other_cb,
                                         _buffer_free_other_cb, c);
   ck_assert_uint_eq(c->freed_count, known);
   for (i = 0; i < known; i++)
     {
        ck_assert_uint_eq(_freed_times(c, c->ids[i]), 1);
     }
   ck_assert_uint_eq(c->other_freed_count, 0);

   /* One frame is one buffer for the new consumer, and the end of the
    * others is nobody's business */
   _mover_step(c);
   _frames_wait(c, 1);
   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->other_freed_count, 1);
   ck_assert_uint_eq(c->freed_count, known);

   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_uint_eq(c->other_freed_count, 2);
   ck_assert_uint_eq(c->freed_count, known);

   _canvas_free(c);
}
EFL_END_TEST

/* With no consumer left, what it knew is told at once, and the buffers are
 * not announced to anybody until another one gets a frame. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_consumer_removed)
{
   Test_Canvas *c = _canvas_new();
   unsigned int known;

   if (!c) return;

   _buffers_cycle(c);
   known = c->id_count;

   ecore_evas_gl_drm_frame_callbacks_set(c->ee, NULL, NULL, NULL);
   ck_assert_uint_eq(c->freed_count, known);

   ecore_evas_resize(c->ee, 160, 120);
   _ticks_run(c, 5);
   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_uint_eq(c->freed_count, known);

   _canvas_free(c);
}
EFL_END_TEST

/* A consumer that keeps nothing per buffer needs no callback, and the
 * buffers it gets are never announced. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_none_wanted)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_cb, NULL, c);
   _buffers_cycle(c);
   ecore_evas_resize(c->ee, 160, 120);
   _frames_wait(c, 1);
   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_uint_eq(c->freed_count, 0);

   _canvas_free(c);
}
EFL_END_TEST

#define MODIFIERS_MAX 32

/* A canvas made while another is there: the library is initialized once
 * more for it, which the last _canvas_free() cannot count. */
static void
_canvas_nested_free(Test_Canvas *c)
{
   _canvas_close(c);
   free(c);
   ck_assert_int_gt(ecore_evas_shutdown(), 0);
}

/* The modifiers the driver says it can draw XRGB8888 in, that are not
 * linear. They belong to the vendor, and are found out here, never assumed. */
static unsigned int
_driver_modifiers_get(const char *node, uint64_t *modifiers)
{
   struct gbm_device *gbm;
   EGLDisplay disp;
   PFNEGLGETPLATFORMDISPLAYEXTPROC get_display;
   PFNEGLQUERYDMABUFMODIFIERSEXTPROC query;
   uint64_t listed[MODIFIERS_MAX];
   EGLBoolean external_only[MODIFIERS_MAX];
   EGLint major, minor, listed_count = 0, i;
   unsigned int count = 0;
   int fd;

   fd = open(node, O_RDWR | O_CLOEXEC);
   ck_assert_int_ge(fd, 0);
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
   close(fd);
   return count;
}

/* The modifier of a buffer made to be drawn in, with none asked for. */
static uint64_t
_driver_layout_get(const char *node)
{
   struct gbm_device *gbm;
   struct gbm_bo *bo;
   uint64_t modifier;
   int fd;

   fd = open(node, O_RDWR | O_CLOEXEC);
   ck_assert_int_ge(fd, 0);
   gbm = gbm_create_device(fd);
   ck_assert_ptr_nonnull(gbm);
   bo = gbm_bo_create(gbm, CANVAS_W, CANVAS_H, GBM_FORMAT_XRGB8888, GBM_BO_USE_RENDERING);
   ck_assert_ptr_nonnull(bo);
   modifier = gbm_bo_get_modifier(bo);
   gbm_bo_destroy(bo);
   gbm_device_destroy(gbm);
   close(fd);
   return modifier;
}

/* The canvases of the modifiers tests are made on the node the first one
 * found, and the driver is asked about that node. */
static unsigned int
_driver_modifiers_of(Test_Canvas *c, uint64_t *modifiers)
{
   unsigned int count = _driver_modifiers_get(c->node, modifiers);

   if (!count)
     fprintf(stderr, "gl_drm offscreen: skipped, the driver offers no other modifier than linear\n");
   return count;
}

/* Every plane is described: a descriptor of a dmabuf that holds it, a
 * stride and an offset inside it, and no descriptor for the rest. */
static void
_dmabuf_planes_check(const Ecore_Evas_Gl_Drm_Dmabuf *dmabuf)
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

/* Linear is what a consumer that maps the frames gets by default, and by
 * asking for it. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_modifiers_linear)
{
   static const uint64_t linear[] = { DRM_FORMAT_MOD_LINEAR };
   Test_Canvas *c = _canvas_new_with(linear, 1);
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _dmabuf_get(c, 0, &dmabuf);
   ck_assert(dmabuf.modifier == DRM_FORMAT_MOD_LINEAR);
   ck_assert_uint_eq(dmabuf.plane_count, 1);
   _dmabuf_planes_check(&dmabuf);
#ifdef HAVE_DMABUF_SYNC
   _dmabuf_pixel_check(_mapped_pixel_cb, &dmabuf, CANVAS_W, CANVAS_H);
#endif
   _dmabuf_close(&dmabuf);

   _canvas_free(c);
}
EFL_END_TEST

/* A modifier the driver lists comes back as the layout of the frames, with
 * every plane described. The pixels of such a frame are proven by the tests
 * of the engine, which reads them back through the driver. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_modifiers_listed)
{
   Test_Canvas *probe = _canvas_new();
   uint64_t listed[MODIFIERS_MAX];
   unsigned int count, i;

   if (!probe) return;

   count = _driver_modifiers_of(probe, listed);
   for (i = 0; i < count; i++)
     {
        Test_Canvas *c = _canvas_new_with(&listed[i], 1);
        Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

        ck_assert_ptr_nonnull(c);
        c->hold = EINA_TRUE;
        _frames_wait(c, 1);
        _dmabuf_get(c, 0, &dmabuf);
        ck_assert(dmabuf.modifier == listed[i]);
        _dmabuf_planes_check(&dmabuf);
        _dmabuf_close(&dmabuf);
        _canvas_nested_free(c);
     }

   _canvas_free(probe);
}
EFL_END_TEST

/* The GPU reads the frames in every layout the driver draws them in, tiled
 * or compressed ones, which a mapping of the dmabuf cannot. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_modifiers)
{
   Test_Canvas *probe = _canvas_new();
   uint64_t listed[MODIFIERS_MAX];
   unsigned int count, i;

   if (!probe) return;

   count = _driver_modifiers_of(probe, listed);
   for (i = 0; i < count; i++)
     {
        Test_Canvas *c = _canvas_new_with(&listed[i], 1);
        uint32_t *pixels = _pixels_new(CANVAS_W * CANVAS_H);

        ck_assert_ptr_nonnull(c);
        c->hold = EINA_TRUE;
        _frames_wait(c, 1);
        ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, CANVAS_W, CANVAS_H,
                                                      pixels, CANVAS_W * 4));
        _scene_check(c, pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
        free(pixels);
        _canvas_nested_free(c);
     }

   _canvas_free(probe);
}
EFL_END_TEST

/* The list is the consumer's again once the call returns, and the engine
 * reads it again when it makes its output again, as it does when the depth
 * changes. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_modifiers_copied)
{
   Test_Canvas *probe = _canvas_new();
   uint64_t listed[MODIFIERS_MAX], *given;
   unsigned int count, i;
   Test_Canvas *c;
   Evas_Engine_Info_GL_Drm *info;
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

   if (!probe) return;

   count = _driver_modifiers_of(probe, listed);
   if (!count)
     {
        _canvas_free(probe);
        return;
     }

   given = malloc(sizeof(uint64_t) * count);
   ck_assert_ptr_nonnull(given);
   memcpy(given, listed, sizeof(uint64_t) * count);
   c = _canvas_new_with(given, count);
   ck_assert_ptr_nonnull(c);
   /* Written through a volatile, or the compiler drops what precedes free() */
   for (i = 0; i < count; i++)
     {
        ((volatile uint64_t *)given)[i] = DRM_FORMAT_MOD_INVALID;
     }
   free(given);

   info = (Evas_Engine_Info_GL_Drm *)evas_engine_info_get(ecore_evas_get(c->ee));
   ck_assert_ptr_nonnull(info);
   info->info.depth = 24;
   ck_assert(evas_engine_info_set(ecore_evas_get(c->ee), (Evas_Engine_Info *)info));

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _dmabuf_get(c, 0, &dmabuf);
   ck_assert(_modifier_listed(listed, count, dmabuf.modifier));
   _dmabuf_close(&dmabuf);

   _canvas_nested_free(c);
   _canvas_free(probe);
}
EFL_END_TEST

/* Nothing the driver draws in: no canvas, a reason, and nothing left, with
 * the canvas that is there not hurt. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus)
{
   static const uint64_t bogus[] = { 0x00ffee0123456789ULL, 0x00ffee0123456788ULL };
   Test_Canvas *c = _canvas_new();
   int nodes, dmabufs;

   if (!c) return;

   _frames_wait(c, 1);
   nodes = _render_nodes_fd_count();
   dmabufs = _dmabuf_fd_count();

   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new(c->node, CANVAS_W, CANVAS_H,
                                                     bogus, 2));
   /* The engine says why, and the library that it gave up */
   ck_assert_uint_eq(_warnings, 2);
   ck_assert_ptr_nonnull(strstr(_last_log, "evas_engine_info_set()"));
   _warnings = 0;
   ck_assert_int_eq(_render_nodes_fd_count(), nodes);
   ck_assert_int_eq(_dmabuf_fd_count(), dmabufs);

   _mover_step(c);
   _frames_wait(c, 1);

   _canvas_free(c);
}
EFL_END_TEST

/* The same with no canvas to share the driver with, and then a canvas that
 * is made. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus_alone)
{
   static const uint64_t bogus[] = { 0x00ffee0123456789ULL };
   Test_Canvas *c = _canvas_new();
   char *node;
   int nodes;

   if (!c) return;

   node = strdup(c->node);
   _canvas_close(c);
   nodes = _render_nodes_fd_count();

   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new(node, CANVAS_W, CANVAS_H,
                                                     bogus, 1));
   _warnings = 0;
   ck_assert_int_eq(_render_nodes_fd_count(), nodes);

   c->ee = ecore_evas_gl_drm_offscreen_new(node, CANVAS_W, CANVAS_H, NULL, 0);
   ck_assert_ptr_nonnull(c->ee);
   ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_cb, _buffer_free_cb, c);
   _scene_build(c);
   ecore_evas_show(c->ee);
   c->node = node;
   _frames_wait(c, 1);

   _canvas_free(c);
}
EFL_END_TEST

/* What is unknown next to linear is a request for linear. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus_and_linear)
{
   static const uint64_t list[] = { 0x00ffee0123456789ULL, DRM_FORMAT_MOD_LINEAR };
   Test_Canvas *c = _canvas_new_with(list, 2);
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   _dmabuf_get(c, 0, &dmabuf);
   ck_assert(dmabuf.modifier == DRM_FORMAT_MOD_LINEAR);
   ck_assert_uint_eq(dmabuf.plane_count, 1);
   _dmabuf_close(&dmabuf);

   _canvas_free(c);
}
EFL_END_TEST

static void
_driver_layout_check(Test_Canvas *c)
{
   uint32_t *pixels = _pixels_new(CANVAS_W * CANVAS_H);
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, CANVAS_W, CANVAS_H,
                                                 pixels, CANVAS_W * 4));
   _scene_check(c, pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
   free(pixels);

   /* The layout is the one gbm gives a buffer nobody asked a modifier for */
   _dmabuf_get(c, 0, &dmabuf);
   ck_assert(dmabuf.modifier == _driver_layout_get(c->node));
   _dmabuf_planes_check(&dmabuf);
   _dmabuf_close(&dmabuf);
}

/* The invalid modifier alone leaves the layout to the driver, at every size. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_modifiers_driver)
{
   static const uint64_t driver[] = { DRM_FORMAT_MOD_INVALID };
   Test_Canvas *c = _canvas_new_with(driver, 1);

   if (!c) return;

   _driver_layout_check(c);
   _held_release_all(c);

   ecore_evas_resize(c->ee, CANVAS_W * 2, CANVAS_H * 2);
   _frames_wait(c, 1);
   ck_assert_int_eq(c->frame_w, CANVAS_W * 2);
   ck_assert_int_eq(c->frame_h, CANVAS_H * 2);

   _canvas_free(c);
}
EFL_END_TEST

/* The same canvas by its engine name, on a given node and on the first that
 * can be drawn on. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_engine_name)
{
   Test_Canvas *probe = _canvas_new();
   Eina_List *engines, *l;
   const char *name;
   char options[PATH_MAX];
   unsigned int i;
   Eina_Bool listed = EINA_FALSE, device_listed = EINA_FALSE;

   if (!probe) return;

   engines = ecore_evas_engines_get();
   EINA_LIST_FOREACH(engines, l, name)
     {
        if (!strcmp(name, "gl_drm_offscreen")) listed = EINA_TRUE;
        else if (!strcmp(name, "gl_drm")) device_listed = EINA_TRUE;
     }
   ecore_evas_engines_free(engines);
   /* The list is of the installed modules, and both are in the same one */
   ck_assert_int_eq(listed, device_listed);

   snprintf(options, sizeof(options), "device=%s", probe->node);
   for (i = 0; i < 2; i++)
     {
        Test_Canvas *c = calloc(1, sizeof(Test_Canvas));

        ck_assert_ptr_nonnull(c);
        /* undone by _canvas_nested_free() */
        ck_assert_int_gt(ecore_evas_init(), 1);
        c->quit_at = UINT_MAX;
        c->node = strdup(probe->node);
        c->ee = ecore_evas_new("gl_drm_offscreen", 0, 0, CANVAS_W, CANVAS_H,
                               i ? NULL : options);
        ck_assert_ptr_nonnull(c->ee);
        ecore_evas_gl_drm_frame_callbacks_set(c->ee, _frame_cb, _buffer_free_cb, c);
        _scene_build(c);
        ecore_evas_show(c->ee);
        _driver_layout_check(c);
        _canvas_nested_free(c);
     }

   ck_assert_ptr_null(ecore_evas_new("gl_drm_offscreen", 0, 0, CANVAS_W, CANVAS_H,
                                     "device=/dev/null"));
   ck_assert_ptr_nonnull(strstr(_last_log, "not a DRM render node"));
   _warnings = 0;

   _canvas_free(probe);
}
EFL_END_TEST

/* A count and no list is a mistake of the caller. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_modifiers_count_without_list)
{
   Test_Canvas *c = _canvas_new();
   int nodes;

   if (!c) return;

   nodes = _render_nodes_fd_count();
   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new(c->node, CANVAS_W, CANVAS_H,
                                                     NULL, 3));
   ck_assert_int_eq(_render_nodes_fd_count(), nodes);

   _canvas_free(c);
}
EFL_END_TEST

static void
_tick_begin_cb(void *data, Ecore_Evas *ee)
{
   Test_Canvas *c = data;

   ck_assert_ptr_eq(ee, c->ee);
   c->begin_calls++;
   /* Each begin has its end, and no two in a row */
   ck_assert_uint_eq(c->begin_calls, c->end_calls + 1);
}

static void
_tick_end_cb(void *data, Ecore_Evas *ee)
{
   Test_Canvas *c = data;

   ck_assert_ptr_eq(ee, c->ee);
   c->end_calls++;
   ck_assert_uint_eq(c->end_calls, c->begin_calls);
}

static void
_tick_end_only_cb(void *data, Ecore_Evas *ee EINA_UNUSED)
{
   Test_Canvas *c = data;

   c->end_only_calls++;
}

static void
_consumer_set(Test_Canvas *c)
{
   ecore_evas_gl_drm_tick_callbacks_set(c->ee, _tick_begin_cb, _tick_end_cb, c);
}

static void
_consumer_unset(Test_Canvas *c)
{
   ecore_evas_gl_drm_tick_callbacks_set(c->ee, NULL, NULL, NULL);
}

static void
_quit_job(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
}

/* One turn of the main loop, which goes idle once at the end of it: what
 * the canvas renders, it renders by then. */
static void
_turn(Test_Canvas *c)
{
   ecore_job_add(_quit_job, NULL);
   _loop_run(c);
}

static void
_animator_tick_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Test_Canvas *c = data;

   c->animator_ticks++;
   c->animator_loop_time = ecore_loop_time_get();
   if (!c->animator_quiet) _mover_step(c);
}

/* What animates on the canvas, so that it wants ticks until it is removed */
static void
_animator_add(Test_Canvas *c)
{
   efl_event_callback_add(ecore_evas_get(c->ee),
                          EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK,
                          _animator_tick_cb, c);
}

static void
_animator_del(Test_Canvas *c)
{
   efl_event_callback_del(ecore_evas_get(c->ee),
                          EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK,
                          _animator_tick_cb, c);
}

/* A canvas that ticks itself does not touch what the process uses for the
 * animators, whatever that was set to. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_animator_source_kept)
{
   Test_Canvas *c;

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);
   c = _canvas_new();
   if (!c)
     {
        ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
        return;
     }

   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);
   _frames_wait(c, 1);
   _animator_add(c);
   _frames_wait(c, 3);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);
   _animator_del(c);

   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);

   _canvas_free(c);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
}
EFL_END_TEST

/* What a canvas that has nothing of its own to tick with does to the source
 * of the animators is what it always did, with the offscreen canvas coming
 * and going: it neither forces the timer nor gives anything back. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_animator_source_with_buffer)
{
   Test_Canvas *c;
   Ecore_Evas *buffer;

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);
   c = _canvas_new();
   if (!c)
     {
        ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
        return;
     }
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);

   /* The buffer canvas needs the timer, with or without the other */
   buffer = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   ck_assert_ptr_nonnull(buffer);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);
   _frames_wait(c, 1);

   /* Nothing here made the source custom, so nothing gives it back */
   ecore_evas_free(buffer);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);
   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);

   /* And the other way round */
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);
   buffer = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   ck_assert_ptr_nonnull(buffer);
   c->ee = ecore_evas_gl_drm_offscreen_new(c->node, CANVAS_W, CANVAS_H, NULL, 0);
   ck_assert_ptr_nonnull(c->ee);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);
   ecore_evas_free(c->ee);
   c->ee = NULL;
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);
   ecore_evas_free(buffer);

   _canvas_free(c);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
}
EFL_END_TEST

static unsigned int _custom_ticks_begun = 0;

static void
_custom_tick_begin(void *data EINA_UNUSED)
{
   _custom_ticks_begun++;
}

static Eina_Bool
_custom_animator_cb(void *data EINA_UNUSED)
{
   return ECORE_CALLBACK_CANCEL;
}

/* A source the application chose, with ticks of its own, over a canvas that
 * needs the timer, which was there first: the offscreen canvas coming, with
 * something animating on it, and going, leaves the source as it is. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_animator_source_application)
{
   Test_Canvas *c;
   Ecore_Evas *buffer;
   Ecore_Animator *animator;

   fail_if(ecore_evas_init() == 0);
   buffer = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   fail_if(buffer == NULL);
   _custom_ticks_begun = 0;
   ecore_animator_custom_source_tick_begin_callback_set(_custom_tick_begin, NULL);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);

   c = _canvas_new();
   if (c)
     {
        ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);
        _frames_wait(c, 1);
        _animator_add(c);
        _frames_wait(c, 2);
        _animator_del(c);

        ecore_evas_free(c->ee);
        c->ee = NULL;
        ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);
        animator = ecore_animator_add(_custom_animator_cb, NULL);
        ck_assert_uint_eq(_custom_ticks_begun, 1);
        ecore_animator_del(animator);
     }

   ecore_animator_custom_source_tick_begin_callback_set(NULL, NULL);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   ecore_evas_free(buffer);
   /* The count of this test, not that of the canvas */
   ecore_evas_shutdown();
   if (c) _canvas_free(c);
}
EFL_END_TEST

/* With no pace given the canvas goes by itself, with the process animators
 * kept from ticking: it needs nothing from them. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_self_ticking)
{
   Test_Canvas *c;
   unsigned int i;

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);
   c = _canvas_new();
   if (!c)
     {
        ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
        return;
     }

   _frames_wait(c, 1);
   _animator_add(c);
   _frames_wait(c, 4);
   ck_assert_uint_ge(c->animator_ticks, 4);
   _animator_del(c);

   /* A change alone, with nothing animating, is drawn too */
   for (i = 0; i < 3; i++)
     {
        unsigned int before = c->frame_count;

        ecore_job_add(_mover_step_job, c);
        _frames_wait(c, 1);
        ck_assert_uint_eq(c->frame_count, before + 1);
     }

   _canvas_free(c);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
}
EFL_END_TEST

/* The timer of the canvas is the frame time of the animators, and not
 * faster. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_self_ticking_frametime)
{
   Test_Canvas *c;
   double frametime = ecore_animator_frametime_get(), start;

   ecore_animator_frametime_set(0.1);
   c = _canvas_new();
   if (!c)
     {
        ecore_animator_frametime_set(frametime);
        return;
     }

   _frames_wait(c, 1);
   _animator_add(c);
   start = ecore_time_get();
   _frames_wait(c, 4);
   /* Four frames take at least three of the times between ticks, and the
    * timer cannot be early; a slow machine only takes longer. */
   ck_assert_msg((ecore_time_get() - start) >= 0.25,
                 "four frames in %.3f s at a frame time of 0.1 s",
                 ecore_time_get() - start);
   _animator_del(c);

   _canvas_free(c);
   ecore_animator_frametime_set(frametime);
}
EFL_END_TEST

/* The consumer ticks: nothing comes by itself, begin comes once when the
 * canvas wants ticks, and each tick is at most one frame. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_consumer_ticks)
{
   Test_Canvas *c = _canvas_new();
   unsigned int i, frames;

   if (!c) return;

   _frames_wait(c, 1);
   _consumer_set(c);
   ck_assert_uint_eq(c->begin_calls, 0);

   _animator_add(c);
   _turn(c);
   ck_assert_uint_eq(c->begin_calls, 1);
   ck_assert_uint_eq(c->end_calls, 0);

   /* The animator is there, and the canvas waits for the consumer */
   _ticks_idle(c, 6);
   ck_assert_uint_eq(c->frame_count, 1);
   ck_assert_uint_eq(c->animator_ticks, 0);

   /* The frame rate is the consumer's */
   for (i = 0; i < 5; i++)
     {
        frames = c->frame_count;
        ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
        _frames_wait(c, 1);
        ck_assert_uint_eq(c->frame_count, frames + 1);
        ck_assert_uint_eq(c->animator_ticks, i + 1);
     }

   /* One frame at most for each tick, however many ticks come in a row */
   frames = c->frame_count;
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _turn(c);
   ck_assert_uint_eq(c->animator_ticks, 8);
   ck_assert_uint_eq(c->frame_count, frames + 1);

   /* Nothing animates any more */
   _animator_del(c);
   ck_assert_uint_eq(c->end_calls, 1);
   ck_assert_uint_eq(c->begin_calls, 1);
   frames = c->frame_count;

   /* A tick nobody asked for does nothing, whatever waits to be drawn */
   _mover_step(c);
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _turn(c);
   ck_assert_uint_eq(c->frame_count, frames);
   ck_assert_uint_eq(c->begin_calls, 2);
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, frames + 1);

   /* What waits to be drawn is asked for until a tick finds nothing */
   ck_assert_uint_eq(c->end_calls, 1);
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _turn(c);
   ck_assert_uint_eq(c->end_calls, 2);
   ck_assert_uint_eq(c->frame_count, frames + 1);

   _canvas_free(c);
}
EFL_END_TEST

/* The canvas that goes by itself ignores the ticks of a consumer it does
 * not have. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_tick_without_consumer)
{
   Test_Canvas *c = _canvas_new();
   unsigned int frames;

   if (!c) return;

   _frames_wait(c, 1);
   _animator_add(c);
   _turn(c);
   frames = c->frame_count;
   c->animator_ticks = 0;
   /* However many, the timer gives the ticks */
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   ck_assert_uint_eq(c->animator_ticks, 0);
   _animator_del(c);
   ck_assert_uint_eq(c->frame_count, frames);

   _canvas_free(c);
}
EFL_END_TEST

/* Switching the pace while the canvas wants ticks: the consumer that comes
 * is told at once, the timer stops, and back. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pace_switched)
{
   Test_Canvas *c = _canvas_new();
   unsigned int frames;

   if (!c) return;

   _frames_wait(c, 1);
   _animator_add(c);
   /* The canvas ticks itself, and wants ticks as long as it animates */
   _frames_wait(c, 2);

   _consumer_set(c);
   ck_assert_uint_eq(c->begin_calls, 1);
   ck_assert_uint_eq(c->end_calls, 0);

   /* No timer any more */
   _turn(c);
   frames = c->frame_count;
   _ticks_idle(c, 6);
   ck_assert_uint_eq(c->frame_count, frames);

   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, frames + 1);

   /* The consumer leaves, and the timer takes over */
   _consumer_unset(c);
   ck_assert_uint_eq(c->end_calls, 1);
   ck_assert_uint_eq(c->begin_calls, 1);
   _frames_wait(c, 3);
   _animator_del(c);

   _canvas_free(c);
}
EFL_END_TEST

/* One consumer replaces another while the canvas wants ticks. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_consumer_replaced)
{
   Test_Canvas *c = _canvas_new();
   unsigned int frames;

   if (!c) return;

   _frames_wait(c, 1);
   _consumer_set(c);
   _animator_add(c);
   _turn(c);
   ck_assert_uint_eq(c->begin_calls, 1);

   /* The old one ends and the new one begins, in that order, which the
    * callbacks assert; the same functions stand for both */
   _consumer_set(c);
   ck_assert_uint_eq(c->end_calls, 1);
   ck_assert_uint_eq(c->begin_calls, 2);

   frames = c->frame_count;
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, frames + 1);

   /* Only an end, or only a begin, is a consumer too */
   ecore_evas_gl_drm_tick_callbacks_set(c->ee, NULL, _tick_end_only_cb, c);
   ck_assert_uint_eq(c->end_calls, 2);
   ck_assert_uint_eq(c->begin_calls, 2);
   _ticks_idle(c, 4);
   ck_assert_uint_eq(c->frame_count, frames + 1);
   _consumer_unset(c);
   ck_assert_uint_eq(c->end_only_calls, 1);
   _frames_wait(c, 2);
   _animator_del(c);

   _canvas_free(c);
}
EFL_END_TEST

/* A canvas that is freed while it wants ticks says that it does not, with
 * nothing of it gone yet, and one that does not say nothing. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_consumer_free)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   _frames_wait(c, 1);
   _consumer_set(c);
   _animator_add(c);
   _turn(c);
   ck_assert_uint_eq(c->begin_calls, 1);

   ecore_evas_free(c->ee);
   ck_assert_uint_eq(c->end_calls, 1);
   c->ee = NULL;
   _canvas_free(c);

   c = _canvas_new();
   if (!c) return;

   _frames_wait(c, 1);
   _consumer_set(c);
   ecore_evas_free(c->ee);
   ck_assert_uint_eq(c->begin_calls, 0);
   ck_assert_uint_eq(c->end_calls, 0);
   c->ee = NULL;
   _canvas_free(c);
}
EFL_END_TEST

/* The consumer holds every buffer and goes on ticking: the canvas gives
 * up wanting ticks instead of dropping them for ever, and asks again, once,
 * when a frame is released. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_consumer_throttled)
{
   Test_Canvas *c = _canvas_new();
   unsigned int begins, held, frames;
   int i;

   if (!c) return;

   _frames_wait(c, 1);
   c->hold = EINA_TRUE;
   _consumer_set(c);

   /* Each tick is a change drawn, until no buffer is left */
   for (i = 0; i < TICKS_BLOCKED; i++)
     {
        _mover_step(c);
        _turn(c);
        ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
        _turn(c);
        if (c->end_calls) break;
     }
   ck_assert_uint_eq(c->end_calls, 1);
   held = c->held_count;
   ck_assert_uint_ge(held, 2);
   ck_assert_uint_lt(held, TICKS_BLOCKED / 2);
   ck_assert_uint_eq(_warnings, 0);

   /* Nothing spins, nothing is asked: the change is still there, and the
    * main loop wakes up over and over, but the canvas that could not draw
    * does not ask for ticks that it would drop until a frame is given
    * back. The consumer that ticks anyway is not answered. */
   frames = c->frame_count;
   begins = c->begin_calls;
   ck_assert_uint_eq(begins, c->end_calls);
   _ticks_idle(c, 5);
   for (i = 0; i < 5; i++)
     {
        _turn(c);
        ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
     }
   ck_assert_uint_eq(c->begin_calls, begins);
   ck_assert_uint_eq(c->end_calls, begins);
   ck_assert_uint_eq(c->frame_count, frames);

   /* A frame back, and the change that waited is asked to be drawn */
   ecore_evas_gl_drm_frame_release(c->held[--c->held_count]);
   _turn(c);
   ck_assert_uint_eq(c->begin_calls, c->end_calls + 1);
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, frames + 1);
   ck_assert(_damage_covers(c, &c->mover_rect));
   ck_assert_uint_eq(_warnings, 0);

   _consumer_unset(c);
   _canvas_free(c);
}
EFL_END_TEST

/* A canvas that is hidden does not draw, so a tick finds nothing and ends
 * the ticks; shown again, it wants them and draws it all. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_consumer_hidden)
{
   Test_Canvas *c = _canvas_new();
   unsigned int frames;

   if (!c) return;

   _frames_wait(c, 1);
   _consumer_set(c);
   ecore_evas_hide(c->ee);
   _mover_step(c);
   _turn(c);
   ck_assert_uint_eq(c->begin_calls, 1);

   frames = c->frame_count;
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _turn(c);
   ck_assert_uint_eq(c->frame_count, frames);
   ck_assert_uint_eq(c->end_calls, 1);

   ecore_evas_show(c->ee);
   _turn(c);
   ck_assert_uint_eq(c->begin_calls, 2);
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _frames_wait(c, 1);
   ck_assert(_damage_is_all(c));

   _canvas_free(c);
}
EFL_END_TEST

/* Another canvas of the process goes by itself while this one waits for its
 * consumer. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_consumer_alone)
{
   Test_Canvas *c = _canvas_new();
   Test_Canvas *other;
   unsigned int frames;

   if (!c) return;

   other = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(other);
   ck_assert(_canvas_open_on(other, c->node));
   _first_frame_wait(c);
   _first_frame_wait(other);

   _consumer_set(c);
   _animator_add(c);
   _animator_add(other);
   _turn(c);
   frames = c->frame_count;
   _frames_wait(other, 4);
   ck_assert_uint_eq(c->frame_count, frames);
   ck_assert_uint_ge(other->animator_ticks, 4);
   _animator_del(c);
   _animator_del(other);

   _canvas_close(other);
   free(other);
   _canvas_free(c);
}
EFL_END_TEST

/* The frame has the time of the tick the consumer gave, and the animators
 * see it as the loop time of the process. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_frame_time_consumer)
{
   Test_Canvas *c = _canvas_new();
   double first, second;

   if (!c) return;

   _frames_wait(c, 1);
   _consumer_set(c);
   _animator_add(c);
   _turn(c);

   first = ecore_time_get();
   ecore_evas_gl_drm_tick(c->ee, first);
   _frames_wait(c, 1);
   ck_assert(c->frame_time == first);
   ck_assert(c->animator_loop_time == first);

   second = ecore_time_get();
   ck_assert(second > first);
   ecore_evas_gl_drm_tick(c->ee, second);
   _frames_wait(c, 1);
   ck_assert(c->frame_time == second);
   ck_assert(c->animator_loop_time == second);

   _animator_del(c);
   _consumer_unset(c);
   _canvas_free(c);
}
EFL_END_TEST

/* A tick that is not a time of the clock, or is not yet one, is refused in
 * the open, and is not the loop time of the process. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_tick_time_invalid)
{
   Test_Canvas *c = _canvas_new();
   double bad[] = { 0.0, -1.0, NAN, INFINITY, -INFINITY, 0.0 };
   double loop_time;
   unsigned int frames;
   unsigned int i;

   if (!c) return;

   _frames_wait(c, 1);
   _consumer_set(c);
   _animator_add(c);
   _turn(c);
   frames = c->frame_count;
   loop_time = ecore_loop_time_get();

   for (i = 0; i < EINA_C_ARRAY_LENGTH(bad); i++)
     {
        double t = bad[i];

        /* The last one is later than the call */
        if (i == EINA_C_ARRAY_LENGTH(bad) - 1) t = ecore_time_get() + 0.020;
        _warnings = 0;
        ecore_evas_gl_drm_tick(c->ee, t);
        ck_assert_uint_eq(_warnings, 1);
        ck_assert_ptr_nonnull(strstr(_last_log, "is not a time"));
        ck_assert(ecore_loop_time_get() == loop_time);
        ck_assert_uint_eq(c->animator_ticks, 0);
     }
   _warnings = 0;
   _turn(c);
   ck_assert_uint_eq(c->frame_count, frames);

   /* Nothing was spoiled */
   ecore_evas_gl_drm_tick(c->ee, ecore_time_get());
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->animator_ticks, 1);
   ck_assert(c->frame_time == c->animator_loop_time);

   _animator_del(c);
   _consumer_unset(c);
   _canvas_free(c);
}
EFL_END_TEST

/* The canvas that ticks itself gives the frame the loop time of its timer
 * tick, which the animators saw. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_frame_time_timer)
{
   Test_Canvas *c = _canvas_new();
   double previous;
   int i;

   if (!c) return;

   _frames_wait(c, 1);
   previous = ecore_time_get();
   _animator_add(c);
   for (i = 0; i < 3; i++)
     {
        _frames_wait(c, 1);
        ck_assert(c->frame_time == c->animator_loop_time);
        ck_assert(c->frame_time > previous);
        previous = c->frame_time;
     }
   _animator_del(c);

   _canvas_free(c);
}
EFL_END_TEST

/* The first frame has no tick before it. This only bounds its time: it is
 * made between the show and its delivery, and a time read at either end
 * cannot say more. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_frame_time_first)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return;

   c->hold = EINA_TRUE;
   _frames_wait(c, 1);
   ck_assert(c->frame_time >= c->shown_after);
   ck_assert(c->frame_time <= c->frame_received);
   _canvas_free(c);

   /* The consumer paces and has not ticked: it is the same */
   c = _canvas_new();
   if (!c) return;
   _consumer_set(c);
   _frames_wait(c, 1);
   ck_assert(c->frame_time >= c->shown_after);
   ck_assert(c->frame_time <= c->frame_received);

   _consumer_unset(c);
   _canvas_free(c);
}
EFL_END_TEST

/* A tick that finds nothing to draw gives its time to no frame: the frame
 * that a manual render makes later is the time it was made. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_frame_time_stale_manual)
{
   Test_Canvas *c = _canvas_new();
   double tick, after;
   unsigned int frames;

   if (!c) return;

   _frames_wait(c, 1);
   c->animator_quiet = EINA_TRUE;
   _consumer_set(c);
   _animator_add(c);
   _turn(c);

   frames = c->frame_count;
   tick = ecore_time_get();
   ecore_evas_gl_drm_tick(c->ee, tick);
   _turn(c);
   ck_assert_uint_eq(c->frame_count, frames);
   ck_assert_uint_eq(c->animator_ticks, 1);

   after = ecore_time_get();
   ecore_evas_manual_render_set(c->ee, EINA_TRUE);
   _mover_step(c);
   ecore_evas_manual_render(c->ee);
   ck_assert_uint_eq(c->frame_count, frames + 1);
   ck_assert(c->frame_time != tick);
   ck_assert(c->frame_time >= after);
   ck_assert(c->frame_time <= c->frame_received);

   _animator_del(c);
   _consumer_unset(c);
   _canvas_free(c);
}
EFL_END_TEST

/* With ECORE_EVAS_RENDER_NOSYNC a change is drawn with no tick: the tick
 * that found nothing before it gives it nothing. The library reads the
 * variable once and keeps it for the process, so the test is not run where
 * the suite does not fork for each test. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_frame_time_stale_nosync)
{
   Test_Canvas *c;
   double tick, after;
   unsigned int frames;

   if (eina_streq(getenv("CK_FORK"), "no")) return;

   ck_assert_int_eq(setenv("ECORE_EVAS_RENDER_NOSYNC", "1", 1), 0);
   c = _canvas_new();
   unsetenv("ECORE_EVAS_RENDER_NOSYNC");
   if (!c) return;

   _frames_wait(c, 1);
   c->animator_quiet = EINA_TRUE;
   _consumer_set(c);
   _animator_add(c);
   _turn(c);

   frames = c->frame_count;
   tick = ecore_time_get();
   ecore_evas_gl_drm_tick(c->ee, tick);
   _turn(c);
   ck_assert_uint_eq(c->animator_ticks, 1);
   ck_assert_uint_eq(c->frame_count, frames);

   after = ecore_time_get();
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->animator_ticks, 1);
   ck_assert(c->frame_time != tick);
   ck_assert(c->frame_time >= after);
   ck_assert(c->frame_time <= c->frame_received);

   _animator_del(c);
   _consumer_unset(c);
   _canvas_free(c);
}
EFL_END_TEST

/* The canvas of another engine has no pace to set. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_tick_other_engine)
{
   Ecore_Evas *ee;

   fail_if(ecore_evas_init() == 0);
   eina_log_domain_level_set("ecore_evas", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, NULL);
   _warnings = 0;
   ee = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   fail_if(ee == NULL);

   ecore_evas_gl_drm_tick_callbacks_set(ee, _tick_begin_cb, _tick_end_cb, NULL);
   ck_assert_uint_eq(_warnings, 1);
   ecore_evas_gl_drm_tick(ee, ecore_time_get());
   ck_assert_uint_eq(_warnings, 2);
   ck_assert_ptr_nonnull(strstr(_last_log, "was not made by"));

   ecore_evas_free(ee);
   eina_log_print_cb_set(NULL, NULL);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* What the objects of the canvas saw of the input fed to it */
typedef struct _Input_Seen
{
   Evas_Device *down_dev, *up_dev, *move_dev, *key_down_dev, *key_up_dev;
   char key_down[16], key_up[16];
   unsigned int mouse_down, mouse_up, mouse_move;
   unsigned int key_down_count, key_up_count;
   int down_x, down_y, move_x, move_y;
   Eina_Bool down_shift, key_down_shift, key_up_shift;
} Input_Seen;

static void
_input_mouse_down_cb(void *data, Evas *e EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *info)
{
   Input_Seen *seen = data;
   Evas_Event_Mouse_Down *ev = info;

   seen->mouse_down++;
   seen->down_dev = ev->dev;
   seen->down_x = ev->canvas.x;
   seen->down_y = ev->canvas.y;
   seen->down_shift = evas_key_modifier_is_set(ev->modifiers, "Shift");
}

static void
_input_mouse_up_cb(void *data, Evas *e EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *info)
{
   Input_Seen *seen = data;
   Evas_Event_Mouse_Up *ev = info;

   seen->mouse_up++;
   seen->up_dev = ev->dev;
}

static void
_input_mouse_move_cb(void *data, Evas *e EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *info)
{
   Input_Seen *seen = data;
   Evas_Event_Mouse_Move *ev = info;

   seen->mouse_move++;
   seen->move_dev = ev->dev;
   seen->move_x = ev->cur.canvas.x;
   seen->move_y = ev->cur.canvas.y;
}

static void
_input_key_down_cb(void *data, Evas *e EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *info)
{
   Input_Seen *seen = data;
   Evas_Event_Key_Down *ev = info;

   seen->key_down_count++;
   seen->key_down_dev = ev->dev;
   snprintf(seen->key_down, sizeof(seen->key_down), "%s", ev->keyname);
   seen->key_down_shift = evas_key_modifier_is_set(ev->modifiers, "Shift");
}

static void
_input_key_up_cb(void *data, Evas *e EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *info)
{
   Input_Seen *seen = data;
   Evas_Event_Key_Up *ev = info;

   seen->key_up_count++;
   seen->key_up_dev = ev->dev;
   snprintf(seen->key_up, sizeof(seen->key_up), "%s", ev->keyname);
   seen->key_up_shift = evas_key_modifier_is_set(ev->modifiers, "Shift");
}

/* The background takes the pointer and the keys of the canvas */
static void
_input_watch(Test_Canvas *c, Input_Seen *seen)
{
   Evas_Object *o = c->background;

   evas_object_event_callback_add(o, EVAS_CALLBACK_MOUSE_DOWN, _input_mouse_down_cb, seen);
   evas_object_event_callback_add(o, EVAS_CALLBACK_MOUSE_UP, _input_mouse_up_cb, seen);
   evas_object_event_callback_add(o, EVAS_CALLBACK_MOUSE_MOVE, _input_mouse_move_cb, seen);
   evas_object_event_callback_add(o, EVAS_CALLBACK_KEY_DOWN, _input_key_down_cb, seen);
   evas_object_event_callback_add(o, EVAS_CALLBACK_KEY_UP, _input_key_up_cb, seen);
   evas_object_focus_set(o, EINA_TRUE);
}

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_input_devices)
{
   Test_Canvas *c = _canvas_new();
   Evas *evas;
   Evas_Device *seat, *mouse, *keyboard;
   const char *mods[] = { "Shift", "Control", "Alt", "Meta", "Hyper", "Super", NULL };
   const char *locks[] = { "Caps_Lock", "Num_Lock", "Scroll_Lock", NULL };
   int i;

   if (!c) return;

   evas = ecore_evas_get(c->ee);
   seat = evas_default_device_get(evas, EVAS_DEVICE_CLASS_SEAT);
   mouse = evas_default_device_get(evas, EVAS_DEVICE_CLASS_MOUSE);
   keyboard = evas_default_device_get(evas, EVAS_DEVICE_CLASS_KEYBOARD);
   ck_assert_ptr_nonnull(seat);
   ck_assert_ptr_nonnull(mouse);
   ck_assert_ptr_nonnull(keyboard);
   ck_assert_int_eq(evas_device_class_get(seat), EVAS_DEVICE_CLASS_SEAT);
   ck_assert_int_eq(evas_device_class_get(mouse), EVAS_DEVICE_CLASS_MOUSE);
   ck_assert_int_eq(evas_device_class_get(keyboard), EVAS_DEVICE_CLASS_KEYBOARD);
   ck_assert_ptr_eq(evas_device_parent_get(mouse), seat);
   ck_assert_ptr_eq(evas_device_parent_get(keyboard), seat);
   ck_assert_uint_eq(eina_list_count(evas_device_list(evas, NULL)), 3);

   for (i = 0; mods[i]; i++)
     {
        evas_key_modifier_on(evas, mods[i]);
        ck_assert(evas_key_modifier_is_set(evas_key_modifier_get(evas), mods[i]));
        evas_key_modifier_off(evas, mods[i]);
        ck_assert(!evas_key_modifier_is_set(evas_key_modifier_get(evas), mods[i]));
     }
   for (i = 0; locks[i]; i++)
     {
        evas_key_lock_on(evas, locks[i]);
        ck_assert(evas_key_lock_is_set(evas_key_lock_get(evas), locks[i]));
        evas_key_lock_off(evas, locks[i]);
     }

   _canvas_free(c);
}
EFL_END_TEST

/* The canvas of ecore_evas_buffer_new() is focused from the start, on its
 * default seat. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_input_focus)
{
   Test_Canvas *c = _canvas_new();
   Evas_Device *seat;

   if (!c) return;

   seat = evas_default_device_get(ecore_evas_get(c->ee), EVAS_DEVICE_CLASS_SEAT);
   ck_assert(ecore_evas_focus_get(c->ee));
   ck_assert(ecore_evas_focus_device_get(c->ee, seat));

   ecore_evas_focus_set(c->ee, EINA_FALSE);
   ck_assert(!ecore_evas_focus_get(c->ee));
   ecore_evas_focus_set(c->ee, EINA_TRUE);
   ck_assert(ecore_evas_focus_get(c->ee));

   _canvas_free(c);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_input_evas_feed)
{
   Test_Canvas *c = _canvas_new();
   Input_Seen seen = { 0 };
   Evas *evas;
   Evas_Device *mouse, *keyboard;

   if (!c) return;

   evas = ecore_evas_get(c->ee);
   mouse = evas_default_device_get(evas, EVAS_DEVICE_CLASS_MOUSE);
   keyboard = evas_default_device_get(evas, EVAS_DEVICE_CLASS_KEYBOARD);
   _input_watch(c, &seen);

   /* A place the other objects of the scene do not cover; the first move is
    * the pointer coming into the background */
   evas_event_feed_mouse_move(evas, 2, 50, 0, NULL);
   evas_event_feed_mouse_move(evas, 4, 52, 1, NULL);
   evas_key_modifier_on(evas, "Shift");
   evas_event_feed_mouse_down(evas, 1, EVAS_BUTTON_NONE, 2, NULL);
   evas_event_feed_mouse_up(evas, 1, EVAS_BUTTON_NONE, 3, NULL);
   evas_event_feed_key_down(evas, "a", "a", "a", NULL, 4, NULL);
   evas_event_feed_key_up(evas, "a", "a", "a", NULL, 5, NULL);

   ck_assert_uint_ge(seen.mouse_move, 1);
   ck_assert_int_eq(seen.move_x, 4);
   ck_assert_int_eq(seen.move_y, 52);
   ck_assert_ptr_eq(seen.move_dev, mouse);
   ck_assert_uint_eq(seen.mouse_down, 1);
   ck_assert_ptr_eq(seen.down_dev, mouse);
   ck_assert(seen.down_shift);
   ck_assert_uint_eq(seen.mouse_up, 1);
   ck_assert_ptr_eq(seen.up_dev, mouse);
   ck_assert_uint_eq(seen.key_down_count, 1);
   ck_assert_str_eq(seen.key_down, "a");
   ck_assert_ptr_eq(seen.key_down_dev, keyboard);
   ck_assert(seen.key_down_shift);
   ck_assert_uint_eq(seen.key_up_count, 1);
   ck_assert_str_eq(seen.key_up, "a");
   ck_assert_ptr_eq(seen.key_up_dev, keyboard);

   _canvas_free(c);
}
EFL_END_TEST

static void
_events_dispatch_done_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
}

/* Runs the main loop until the events added so far are dispatched: a job
 * added after them is dispatched after them, as both are events. */
static void
_events_dispatch(void)
{
   ecore_job_add(_events_dispatch_done_cb, NULL);
   ecore_main_loop_begin();
}

static void
_ecore_mouse_move_add(Ecore_Evas *ee, int x, int y, unsigned int modifiers,
                     Eina_Bool with_dev)
{
   Ecore_Event_Mouse_Move *ev = calloc(1, sizeof(Ecore_Event_Mouse_Move));

   ck_assert_ptr_nonnull(ev);
   ev->window = ev->event_window = ev->root_window = ecore_evas_window_get(ee);
   ev->x = ev->root.x = ev->multi.x = ev->multi.root.x = x;
   ev->y = ev->root.y = ev->multi.y = ev->multi.root.y = y;
   ev->modifiers = modifiers;
   ev->same_screen = 1;
   ev->multi.radius = ev->multi.radius_x = ev->multi.radius_y = 1;
   ev->multi.pressure = 1.0;
   if (with_dev)
     ev->dev = evas_default_device_get(ecore_evas_get(ee), EVAS_DEVICE_CLASS_MOUSE);
   ecore_event_add(ECORE_EVENT_MOUSE_MOVE, ev, NULL, NULL);
}

static void
_ecore_mouse_button_add(Ecore_Evas *ee, Eina_Bool down, int x, int y,
                        unsigned int modifiers, Eina_Bool with_dev)
{
   Ecore_Event_Mouse_Button *ev = calloc(1, sizeof(Ecore_Event_Mouse_Button));

   ck_assert_ptr_nonnull(ev);
   ev->window = ev->event_window = ev->root_window = ecore_evas_window_get(ee);
   ev->x = ev->root.x = ev->multi.x = ev->multi.root.x = x;
   ev->y = ev->root.y = ev->multi.y = ev->multi.root.y = y;
   ev->buttons = 1;
   ev->modifiers = modifiers;
   ev->same_screen = 1;
   ev->multi.radius = ev->multi.radius_x = ev->multi.radius_y = 1;
   ev->multi.pressure = 1.0;
   if (with_dev)
     ev->dev = evas_default_device_get(ecore_evas_get(ee), EVAS_DEVICE_CLASS_MOUSE);
   ecore_event_add(down ? ECORE_EVENT_MOUSE_BUTTON_DOWN : ECORE_EVENT_MOUSE_BUTTON_UP,
                   ev, NULL, NULL);
}

static void
_ecore_key_add(Ecore_Evas *ee, Eina_Bool down, const char *name,
               unsigned int modifiers, Eina_Bool with_dev)
{
   Ecore_Event_Key *ev;
   size_t len = strlen(name) + 1;
   char *str;

   ev = calloc(1, sizeof(Ecore_Event_Key) + len);
   ck_assert_ptr_nonnull(ev);
   str = (char *)(ev + 1);
   memcpy(str, name, len);
   ev->window = ev->event_window = ev->root_window = ecore_evas_window_get(ee);
   ev->keyname = ev->key = ev->string = str;
   ev->modifiers = modifiers;
   ev->same_screen = 1;
   if (with_dev)
     ev->dev = evas_default_device_get(ecore_evas_get(ee), EVAS_DEVICE_CLASS_KEYBOARD);
   ecore_event_add(down ? ECORE_EVENT_KEY_DOWN : ECORE_EVENT_KEY_UP, ev, NULL, NULL);
}

/* A consumer that hands the events of its own input source to the canvas as
 * Ecore events for ecore_evas_window_get(): no call is needed to register
 * the canvas, as for ecore_evas_buffer_new(). With no device in the event,
 * which most sources have none to put, the default ones are used. */
static void
_ecore_events_check(Eina_Bool with_dev)
{
   Test_Canvas *c = _canvas_new();
   Input_Seen seen = { 0 };
   Evas *evas;
   Evas_Device *mouse, *keyboard;

   if (!c) return;

   evas = ecore_evas_get(c->ee);
   mouse = evas_default_device_get(evas, EVAS_DEVICE_CLASS_MOUSE);
   keyboard = evas_default_device_get(evas, EVAS_DEVICE_CLASS_KEYBOARD);
   _input_watch(c, &seen);

   _ecore_mouse_move_add(c->ee, 2, 50, 0, with_dev);
   _ecore_mouse_move_add(c->ee, 4, 52, 0, with_dev);
   _ecore_mouse_button_add(c->ee, EINA_TRUE, 4, 52, ECORE_EVENT_MODIFIER_SHIFT, with_dev);
   _ecore_mouse_button_add(c->ee, EINA_FALSE, 4, 52, 0, with_dev);
   _ecore_key_add(c->ee, EINA_TRUE, "b", ECORE_EVENT_MODIFIER_SHIFT, with_dev);
   _ecore_key_add(c->ee, EINA_FALSE, "b", ECORE_EVENT_MODIFIER_SHIFT, with_dev);
   _events_dispatch();

   ck_assert_uint_ge(seen.mouse_move, 1);
   ck_assert_int_eq(seen.move_x, 4);
   ck_assert_int_eq(seen.move_y, 52);
   ck_assert_ptr_eq(seen.move_dev, mouse);
   ck_assert_uint_eq(seen.mouse_down, 1);
   ck_assert_int_eq(seen.down_x, 4);
   ck_assert_int_eq(seen.down_y, 52);
   ck_assert_ptr_eq(seen.down_dev, mouse);
   ck_assert(seen.down_shift);
   ck_assert_uint_eq(seen.mouse_up, 1);
   ck_assert_ptr_eq(seen.up_dev, mouse);
   ck_assert_uint_eq(seen.key_down_count, 1);
   ck_assert_str_eq(seen.key_down, "b");
   ck_assert_ptr_eq(seen.key_down_dev, keyboard);
   ck_assert(seen.key_down_shift);
   ck_assert_uint_eq(seen.key_up_count, 1);
   ck_assert_str_eq(seen.key_up, "b");
   ck_assert_ptr_eq(seen.key_up_dev, keyboard);

   _canvas_free(c);
}

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_input_ecore_events)
{
   _ecore_events_check(EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_input_ecore_events_no_device)
{
   _ecore_events_check(EINA_FALSE);
}
EFL_END_TEST

/* Every canvas has its window: no other canvas sees the events of one, and
 * the input of the others survives when one is freed. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_input_windows)
{
   Test_Canvas *c = _canvas_new();
   Test_Canvas *other;
   Ecore_Evas *buffer;
   Evas_Object *buffer_rect;
   Input_Seen seen = { 0 }, other_seen = { 0 }, buffer_seen = { 0 };

   if (!c) return;

   other = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(other);
   ck_assert(_canvas_open_on(other, c->node));

   buffer = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   ck_assert_ptr_nonnull(buffer);
   buffer_rect = _rect_add(ecore_evas_get(buffer), 0, 0, 255, 0, 0,
                           CANVAS_W, CANVAS_H);
   evas_object_event_callback_add(buffer_rect, EVAS_CALLBACK_KEY_DOWN,
                                 _input_key_down_cb, &buffer_seen);
   evas_object_focus_set(buffer_rect, EINA_TRUE);

   ck_assert_uint_ne(ecore_evas_window_get(c->ee), 0);
   ck_assert_uint_ne(ecore_evas_window_get(other->ee), 0);
   ck_assert_uint_ne(ecore_evas_window_get(c->ee), ecore_evas_window_get(other->ee));

   _input_watch(c, &seen);
   _input_watch(other, &other_seen);

   _ecore_key_add(c->ee, EINA_TRUE, "a", 0, EINA_TRUE);
   _ecore_key_add(other->ee, EINA_TRUE, "b", 0, EINA_TRUE);
   _ecore_key_add(buffer, EINA_TRUE, "c", 0, EINA_TRUE);
   _events_dispatch();

   ck_assert_uint_eq(seen.key_down_count, 1);
   ck_assert_str_eq(seen.key_down, "a");
   ck_assert_uint_eq(other_seen.key_down_count, 1);
   ck_assert_str_eq(other_seen.key_down, "b");
   ck_assert_uint_eq(buffer_seen.key_down_count, 1);
   ck_assert_str_eq(buffer_seen.key_down, "c");

   /* One goes, the others still get what is sent to them */
   _canvas_close(c);
   _ecore_key_add(other->ee, EINA_TRUE, "d", 0, EINA_TRUE);
   _ecore_key_add(buffer, EINA_TRUE, "e", 0, EINA_TRUE);
   _events_dispatch();
   ck_assert_uint_eq(other_seen.key_down_count, 2);
   ck_assert_str_eq(other_seen.key_down, "d");
   ck_assert_uint_eq(buffer_seen.key_down_count, 2);
   ck_assert_str_eq(buffer_seen.key_down, "e");

   /* And the other way round */
   ecore_evas_free(buffer);
   _ecore_key_add(other->ee, EINA_TRUE, "f", 0, EINA_TRUE);
   _events_dispatch();
   ck_assert_uint_eq(other_seen.key_down_count, 3);
   ck_assert_str_eq(other_seen.key_down, "f");

   _canvas_close(other);
   free(other);
   free(c);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_uint_eq(_warnings, 0);
   ck_assert_int_eq(ecore_evas_shutdown(), 0);
}
EFL_END_TEST

/* A constructor that is refused must leave the input of the other canvases
 * alone: the canvas that never was is not registered, and nothing of it is
 * taken back. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_input_refused)
{
   static const uint64_t bogus[] = { 0x00ffee0123456789ULL };
   Test_Canvas *c = _canvas_new();
   Input_Seen buffer_seen = { 0 };
   Ecore_Evas *buffer;
   Evas_Object *buffer_rect;
   char *node;

   if (!c) return;

   node = strdup(c->node);
   _canvas_close(c);

   buffer = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   ck_assert_ptr_nonnull(buffer);
   buffer_rect = _rect_add(ecore_evas_get(buffer), 0, 0, 255, 0, 0,
                           CANVAS_W, CANVAS_H);
   evas_object_event_callback_add(buffer_rect, EVAS_CALLBACK_KEY_DOWN,
                                  _input_key_down_cb, &buffer_seen);
   evas_object_focus_set(buffer_rect, EINA_TRUE);

   ck_assert_ptr_null(ecore_evas_gl_drm_offscreen_new(node, CANVAS_W, CANVAS_H,
                                                     bogus, 1));
   _warnings = 0;

   _ecore_key_add(buffer, EINA_TRUE, "c", 0, EINA_TRUE);
   _events_dispatch();
   ck_assert_uint_eq(buffer_seen.key_down_count, 1);

   ecore_evas_free(buffer);
   free(node);
   free(c);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_uint_eq(_warnings, 0);
   ck_assert_int_eq(ecore_evas_shutdown(), 0);
}
EFL_END_TEST

/* A consumer written for the canvas of ecore_evas_buffer_new() registers the
 * canvas for input again. Nothing of that may be left under the identifier
 * of the canvas once it is freed, as the next canvas can have it. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_input_registered_twice)
{
   Test_Canvas *c = _canvas_new();
   Input_Seen seen = { 0 };
   Ecore_Window window;
   char *node;

   if (!c) return;

   node = strdup(c->node);
   window = ecore_evas_window_get(c->ee);
   ecore_evas_input_event_register(c->ee);
   ecore_evas_input_event_register(c->ee);
   ck_assert_ptr_eq(ecore_event_window_match(window), c->ee);

   /* The registrations outlive the canvas only while something else keeps
    * ecore_input_evas up, as a consumer with other canvases does. */
   ck_assert_int_gt(ecore_event_evas_init(), 0);
   _canvas_close(c);
   ck_assert_ptr_null(ecore_event_window_match(window));

   /* The next canvas is likely to be at the same address */
   ck_assert(_canvas_open_on(c, node));
   _input_watch(c, &seen);
   _ecore_key_add(c->ee, EINA_TRUE, "a", 0, EINA_TRUE);
   _events_dispatch();
   ck_assert_uint_eq(seen.key_down_count, 1);

   free(node);
   ecore_event_evas_shutdown();
   _canvas_free(c);
}
EFL_END_TEST

static Eina_Bool
_warp_move_cb(void *data, int type EINA_UNUSED, void *event)
{
   Test_Canvas *c = data;
   Ecore_Event_Mouse_Move *ev = event;

   if (ev->window != ecore_evas_window_get(c->ee)) return ECORE_CALLBACK_PASS_ON;
   c->warps++;
   c->warp_x = ev->x;
   c->warp_y = ev->y;
   return ECORE_CALLBACK_PASS_ON;
}

/* As on the canvas of ecore_evas_buffer_new(), the warp is an Ecore event for
 * the window of the canvas: whoever listens to them sees it, and the pointer
 * is where it was warped once it is dispatched. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_pointer_warp)
{
   Test_Canvas *c = _canvas_new();
   Input_Seen seen = { 0 };
   Ecore_Event_Handler *handler;
   Evas_Coord x = -1, y = -1;

   if (!c) return;

   _input_watch(c, &seen);
   handler = ecore_event_handler_add(ECORE_EVENT_MOUSE_MOVE, _warp_move_cb, c);

   ck_assert(ecore_evas_pointer_warp(c->ee, 2, 50));
   ck_assert_uint_eq(c->warps, 0);
   _events_dispatch();
   ck_assert_uint_eq(c->warps, 1);
   ck_assert_int_eq(c->warp_x, 2);
   ck_assert_int_eq(c->warp_y, 50);

   ck_assert(ecore_evas_pointer_warp(c->ee, 4, 52));
   _events_dispatch();
   ck_assert_uint_eq(c->warps, 2);
   ecore_evas_pointer_xy_get(c->ee, &x, &y);
   ck_assert_int_eq(x, 4);
   ck_assert_int_eq(y, 52);
   ck_assert_uint_ge(seen.mouse_move, 1);
   ck_assert_int_eq(seen.move_x, 4);
   ck_assert_int_eq(seen.move_y, 52);

   /* Where nothing is drawn too */
   ck_assert(ecore_evas_pointer_warp(c->ee, 100, 10));
   _events_dispatch();
   ecore_evas_pointer_xy_get(c->ee, &x, &y);
   ck_assert_int_eq(x, 100);
   ck_assert_int_eq(y, 10);

   /* A canvas that ignores events leaves the pointer alone */
   ecore_evas_ignore_events_set(c->ee, EINA_TRUE);
   ck_assert(ecore_evas_pointer_warp(c->ee, 8, 9));
   _events_dispatch();
   ecore_evas_pointer_xy_get(c->ee, &x, &y);
   ck_assert_int_eq(x, 100);
   ck_assert_uint_eq(c->warps, 3);

   ecore_event_handler_del(handler);
   _canvas_free(c);
}
EFL_END_TEST

/* What a consumer of ecore_evas_gl_drm_render_into() has: buffers it made on
 * the node of the canvas, and the targets the canvas made of them. */

typedef struct _Test_Gbm Test_Gbm;

struct _Test_Gbm
{
   int fd;
   struct gbm_device *gbm;
};

struct _Test_Target
{
   struct gbm_bo *bo;
   Ecore_Evas_Gl_Drm_Target *target;
   int w, h;
};

static void
_gbm_open(const Test_Canvas *c, Test_Gbm *g)
{
   g->fd = open(c->node, O_RDWR | O_CLOEXEC);
   ck_assert_int_ge(g->fd, 0);
   g->gbm = gbm_create_device(g->fd);
   ck_assert_ptr_nonnull(g->gbm);
}

static void
_gbm_close(Test_Gbm *g)
{
   gbm_device_destroy(g->gbm);
   close(g->fd);
}

typedef struct gbm_bo *(*Gbm_Bo_Create_With_Modifiers2)
   (struct gbm_device *gbm, uint32_t w, uint32_t h, uint32_t format,
    const uint64_t *modifiers, const unsigned int count, uint32_t flags);
typedef int (*Gbm_Bo_Get_Fd_For_Plane)(struct gbm_bo *bo, int plane);

/* With no modifier, a linear buffer made with the flag. With one, as the
 * engine allocates: gbm_bo_create_with_modifiers2() only exists since Mesa
 * 21.3, so it is looked up at run time, as the other gl_drm test does.
 *
 * A driver without modifiers (radeonsi before GFX9) lists none, and gbm then
 * refuses any list, even linear alone: like the engine, linear is then made
 * with the flag. */
static struct gbm_bo *
_bo_new(Test_Gbm *g, int w, int h, const uint64_t *modifier)
{
   Gbm_Bo_Create_With_Modifiers2 create_with_modifiers2;
   struct gbm_bo *bo;

   if (!modifier)
     return gbm_bo_create(g->gbm, w, h, GBM_FORMAT_XRGB8888,
                          GBM_BO_USE_RENDERING | GBM_BO_USE_LINEAR);

   create_with_modifiers2 = (Gbm_Bo_Create_With_Modifiers2)
     dlsym(RTLD_DEFAULT, "gbm_bo_create_with_modifiers2");
   if (create_with_modifiers2)
     bo = create_with_modifiers2(g->gbm, w, h, GBM_FORMAT_XRGB8888,
                                 modifier, 1, GBM_BO_USE_RENDERING);
   else
     bo = gbm_bo_create_with_modifiers(g->gbm, w, h, GBM_FORMAT_XRGB8888,
                                       modifier, 1);
   if ((!bo) && (*modifier == DRM_FORMAT_MOD_LINEAR))
     return _bo_new(g, w, h, NULL);
   return bo;
}

/* Fresh descriptors, which the caller closes. gbm_bo_get_fd_for_plane() is
 * looked up at run time too; without it only a single plane buffer can be
 * exported, with gbm_bo_get_fd(). */
static void
_bo_dmabuf_get(struct gbm_bo *bo, Ecore_Evas_Gl_Drm_Dmabuf *dmabuf)
{
   Gbm_Bo_Get_Fd_For_Plane get_fd_for_plane;
   unsigned int i;

   get_fd_for_plane = (Gbm_Bo_Get_Fd_For_Plane)
     dlsym(RTLD_DEFAULT, "gbm_bo_get_fd_for_plane");
   memset(dmabuf, 0, sizeof(Ecore_Evas_Gl_Drm_Dmabuf));
   dmabuf->modifier = gbm_bo_get_modifier(bo);
   if (dmabuf->modifier == DRM_FORMAT_MOD_INVALID)
     dmabuf->modifier = DRM_FORMAT_MOD_LINEAR;
   dmabuf->format = DRM_FORMAT_XRGB8888;
   dmabuf->w = gbm_bo_get_width(bo);
   dmabuf->h = gbm_bo_get_height(bo);
   dmabuf->plane_count = gbm_bo_get_plane_count(bo);
   if (!get_fd_for_plane) ck_assert_uint_eq(dmabuf->plane_count, 1);
   for (i = 0; i < 4; i++) dmabuf->fd[i] = -1;
   for (i = 0; i < dmabuf->plane_count; i++)
     {
        dmabuf->fd[i] = get_fd_for_plane ? get_fd_for_plane(bo, i) :
          gbm_bo_get_fd(bo);
        dmabuf->stride[i] = gbm_bo_get_stride_for_plane(bo, i);
        dmabuf->offset[i] = gbm_bo_get_offset(bo, i);
     }
}

static Test_Target *
_target_make(Test_Canvas *c, Test_Gbm *g, int w, int h, const uint64_t *modifier)
{
   Test_Target *t = calloc(1, sizeof(Test_Target));
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

   ck_assert_ptr_nonnull(t);
   t->w = w;
   t->h = h;
   t->bo = _bo_new(g, w, h, modifier);
   ck_assert_ptr_nonnull(t->bo);
   _bo_dmabuf_get(t->bo, &dmabuf);
   t->target = ecore_evas_gl_drm_target_new(c->ee, &dmabuf);
   _dmabuf_close(&dmabuf);
   ck_assert_ptr_nonnull(t->target);
   return t;
}

static void
_target_destroy(Test_Target *t)
{
   ecore_evas_gl_drm_target_free(t->target);
   gbm_bo_destroy(t->bo);
   free(t);
}

static void
_target_rect_fill(Test_Target *t, int x, int y, int w, int h, uint32_t color)
{
   uint32_t stride;
   void *map_data = NULL;
   char *map;
   int i, j;

   map = gbm_bo_map(t->bo, 0, 0, t->w, t->h, GBM_BO_TRANSFER_READ_WRITE,
                    &stride, &map_data);
   ck_assert_ptr_nonnull(map);
   for (j = y; j < y + h; j++)
     for (i = x; i < x + w; i++)
       ((uint32_t *)(map + ((size_t)j * stride)))[i] = color;
   gbm_bo_unmap(t->bo, map_data);
}

/* Another view of the buffer, as somebody who was given it has. */
static struct gbm_bo *
_bo_reimport(struct gbm_bo *bo)
{
   struct gbm_import_fd_modifier_data import;
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;
   struct gbm_bo *imported;
   unsigned int i;

   _bo_dmabuf_get(bo, &dmabuf);
   memset(&import, 0, sizeof(import));
   import.width = dmabuf.w;
   import.height = dmabuf.h;
   import.format = dmabuf.format;
   import.num_fds = dmabuf.plane_count;
   import.modifier = dmabuf.modifier;
   for (i = 0; i < dmabuf.plane_count; i++)
     {
        import.fds[i] = dmabuf.fd[i];
        import.strides[i] = dmabuf.stride[i];
        import.offsets[i] = dmabuf.offset[i];
     }
   imported = gbm_bo_import(gbm_bo_get_device(bo), GBM_BO_IMPORT_FD_MODIFIER,
                            &import, GBM_BO_USE_RENDERING);
   _dmabuf_close(&dmabuf);
   return imported;
}

/* The pixels of the buffer, rows top to bottom.
 *
 * With a modifier that compresses, mapping the gbm_bo that made the buffer
 * gives wrong pixels: Mesa keeps track of what is compressed in it, and does
 * not know of what the engine drew through its own import. A new import makes
 * no such assumption. Linear has no compression, and may come from a driver
 * without modifiers, that can not import with one. */
static uint32_t *
_target_read(const Test_Target *t)
{
   uint64_t modifier = gbm_bo_get_modifier(t->bo);
   struct gbm_bo *bo = t->bo;
   uint32_t stride, *pixels;
   void *map_data = NULL;
   char *map;
   int j;

   if ((modifier != DRM_FORMAT_MOD_LINEAR) &&
       (modifier != DRM_FORMAT_MOD_INVALID))
     bo = _bo_reimport(t->bo);
   ck_assert_ptr_nonnull(bo);

   map = gbm_bo_map(bo, 0, 0, t->w, t->h, GBM_BO_TRANSFER_READ,
                    &stride, &map_data);
   ck_assert_ptr_nonnull(map);
   pixels = malloc((size_t)t->w * t->h * sizeof(uint32_t));
   ck_assert_ptr_nonnull(pixels);
   for (j = 0; j < t->h; j++)
     memcpy(pixels + ((size_t)j * t->w), map + ((size_t)j * stride),
            (size_t)t->w * sizeof(uint32_t));
   gbm_bo_unmap(bo, map_data);
   if (bo != t->bo) gbm_bo_destroy(bo);
   return pixels;
}

#define COLOR_MASK 0x00ffffffu

static void
_whole_set(const Test_Canvas *c, Eina_Rectangle *whole)
{
   int w, h;

   ecore_evas_geometry_get(c->ee, NULL, NULL, &w, &h);
   EINA_RECTANGLE_SET(whole, 0, 0, w, h);
}

static Eina_Bool
_rect_has(const Eina_Rectangle *rect, int x, int y)
{
   return (x >= rect->x) && (x < (rect->x + rect->w)) &&
     (y >= rect->y) && (y < (rect->y + rect->h));
}

/* The buffer holds the scene, but where the rectangles of skip are */
static void
_target_scene_check(const Test_Canvas *c, const Test_Target *t,
                    const Eina_Rectangle *skip, unsigned int skip_count)
{
   uint32_t *pixels = _target_read(t);
   int x, y;
   unsigned int i;

   for (y = 0; y < CANVAS_H; y++)
     for (x = 0; x < CANVAS_W; x++)
       {
          for (i = 0; i < skip_count; i++)
            if (_rect_has(&skip[i], x, y)) break;
          if (i < skip_count) continue;

          ck_assert_msg((pixels[(y * t->w) + x] & COLOR_MASK) ==
                        (_scene_pixel(c, x, y) & COLOR_MASK),
                        "pixel %d,%d is %#x, the scene has %#x", x, y,
                        pixels[(y * t->w) + x], _scene_pixel(c, x, y));
       }
   free(pixels);
}

/* Moves the mover, and says in changed[2] the two places that it changes */
static void
_mover_move_track(Test_Canvas *c, int x, int y, Eina_Rectangle *changed)
{
   changed[0] = c->mover_rect;
   _mover_move(c, x, y);
   changed[1] = c->mover_rect;
}

/* A canvas that has drawn its first frame, and has nothing left to draw */
static Test_Canvas *
_canvas_settled_new(void)
{
   Test_Canvas *c = _canvas_new();

   if (!c) return NULL;

   _first_frame_wait(c);
   return c;
}

/* A whole canvas drawn into a target is what a frame of it holds. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_whole)
{
   Test_Canvas *c = _canvas_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole;
   uint32_t *frame, *pixels;
   int i;

   if (!c) return;

   c->hold = EINA_TRUE;
   _first_frame_wait(c);
   frame = _pixels_new(CANVAS_W * CANVAS_H);
   ck_assert(ecore_evas_gl_drm_frame_pixels_read(c->held[0], 0, 0, CANVAS_W, CANVAS_H,
                                                 frame, CANVAS_W * 4));

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _target_rect_fill(t, 0, 0, CANVAS_W, CANVAS_H, 0xff102030);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));

   pixels = _target_read(t);
   for (i = 0; i < CANVAS_W * CANVAS_H; i++)
     ck_assert_msg((pixels[i] & COLOR_MASK) == (frame[i] & COLOR_MASK),
                   "pixel %d,%d is %#x, a frame has %#x", i % CANVAS_W, i / CANVAS_W,
                   pixels[i], frame[i]);
   free(pixels);
   free(frame);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* With no stale area what changed on the canvas is drawn, and nothing else of
 * the buffer. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_changed_only)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole, changed[2], guard;

   if (!c) return;

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
   _target_scene_check(c, t, NULL, 0);

   /* Where nothing changes, and no object is drawn but the background */
   EINA_RECTANGLE_SET(&guard, 90, 0, 30, 20);
   _target_rect_fill(t, guard.x, guard.y, guard.w, guard.h, 0xff123456);

   _mover_move_track(c, 20, 60, changed);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, NULL, 0));
   _target_scene_check(c, t, &guard, 1);
   {
      uint32_t *pixels = _target_read(t);
      int x, y;

      for (y = guard.y; y < guard.y + guard.h; y++)
        for (x = guard.x; x < guard.x + guard.w; x++)
          ck_assert_uint_eq(pixels[(y * t->w) + x] & COLOR_MASK, 0x123456);
      free(pixels);
   }

   /* The change was drawn once: nothing is left */
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, NULL, 0));
   _target_scene_check(c, t, &guard, 1);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* The Evas tiles the areas it redraws by 8, so what lies within a tile of a
 * rectangle may be drawn with it: what the canvas shows there. */
#define TILE 8

static Eina_Bool
_rect_in_tiles_has(const Eina_Rectangle *rect, int x, int y)
{
   Eina_Rectangle tiled;

   tiled.x = (rect->x / TILE) * TILE;
   tiled.y = (rect->y / TILE) * TILE;
   tiled.w = ((rect->x + rect->w + TILE - 1) / TILE) * TILE - tiled.x;
   tiled.h = ((rect->y + rect->h + TILE - 1) / TILE) * TILE - tiled.y;
   return _rect_has(&tiled, x, y);
}

/* The stale rectangle is drawn, and the rest of the buffer is left alone. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_stale)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle stale;
   uint32_t *pixels;
   int x, y;

   if (!c) return;

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _target_rect_fill(t, 0, 0, CANVAS_W, CANVAS_H, 0xff00ff00);

   EINA_RECTANGLE_SET(&stale, 20, 30, 40, 20);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &stale, 1));

   pixels = _target_read(t);
   for (y = 0; y < CANVAS_H; y++)
     for (x = 0; x < CANVAS_W; x++)
       {
          uint32_t got = pixels[(y * t->w) + x] & COLOR_MASK;

          if (_rect_has(&stale, x, y))
            ck_assert_msg(got == (_scene_pixel(c, x, y) & COLOR_MASK),
                          "pixel %d,%d is %#x, the scene has %#x", x, y, got,
                          _scene_pixel(c, x, y));
          else if (!_rect_in_tiles_has(&stale, x, y))
            ck_assert_msg(got == 0x00ff00, "pixel %d,%d is %#x, not left alone", x, y, got);
       }
   free(pixels);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* Three buffers used in turn, each given what changed since it was last used,
 * are each the scene after their turn. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_three_targets)
{
   Test_Canvas *c = _canvas_settled_new();
   static const int positions[6][2] =
     { { 20, 60 }, { 70, 10 }, { 100, 70 }, { 30, 30 }, { 90, 40 }, { 50, 70 } };
   Test_Gbm g;
   Test_Target *t[3];
   Eina_Rectangle stale[3][16], whole, changed[2];
   unsigned int count[3], k, i;
   int step;

   if (!c) return;

   _gbm_open(c, &g);
   _whole_set(c, &whole);
   for (k = 0; k < 3; k++)
     {
        t[k] = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
        _target_rect_fill(t[k], 0, 0, CANVAS_W, CANVAS_H, 0xff0000ff);
        stale[k][0] = whole;
        count[k] = 1;
     }

   for (step = 0; step < 6; step++)
     {
        k = step % 3;
        _mover_move_track(c, positions[step][0], positions[step][1], changed);
        for (i = 0; i < 3; i++)
          {
             stale[i][count[i]++] = changed[0];
             stale[i][count[i]++] = changed[1];
          }
        ck_assert(ecore_evas_gl_drm_render_into(c->ee, t[k]->target, stale[k], count[k]));
        count[k] = 0;
        _target_scene_check(c, t[k], NULL, 0);
     }

   for (k = 0; k < 3; k++) _target_destroy(t[k]);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* What the frames of the canvas took is stale for the target, and what the
 * target took is damage for the frames: with that, frames and targets
 * interleaved are all right. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_then_own)
{
   Test_Canvas *c = _canvas_settled_new();
   /* T is a render into the target, O a frame of the canvas: the frames
    * that follow runs of renders into the target are those that reach for
    * the areas that earlier frames drew, which a render into a target must
    * not make the engine forget */
   static const char sequence[] = "TTOTOOOTTTTTOOTOTTTTOOO";
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle target_pending[64], own_pending[64], changed[2], whole;
   unsigned int target_count, own_count = 0, i;
   uint32_t *frame;
   int step, x, y;

   if (!c) return;

   _gbm_open(c, &g);
   _whole_set(c, &whole);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   target_pending[0] = whole;
   target_count = 1;

   frame = _pixels_new(CANVAS_W * CANVAS_H);
   c->in_frame_pixels = frame;
   c->hold = EINA_TRUE;
   for (step = 0; sequence[step]; step++)
     {
        _mover_move_track(c, 8 + ((step * 37) % 100), 8 + ((step * 23) % 70), changed);
        target_pending[target_count++] = changed[0];
        target_pending[target_count++] = changed[1];
        own_pending[own_count++] = changed[0];
        own_pending[own_count++] = changed[1];

        if (sequence[step] == 'T')
          {
             ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, target_pending,
                                                     target_count));
             target_count = 0;
             _target_scene_check(c, t, NULL, 0);
          }
        else
          {
             for (i = 0; i < own_count; i++)
               evas_damage_rectangle_add(ecore_evas_get(c->ee), own_pending[i].x,
                                         own_pending[i].y, own_pending[i].w,
                                         own_pending[i].h);
             own_count = 0;
             c->in_frame_ok = EINA_FALSE;
             _frames_wait(c, 1);
             ck_assert(c->in_frame_ok);
             /* Two frames are held at a time, so that the engine goes
              * through its buffers and each is some frames behind */
             while (c->held_count > 2)
               {
                  ecore_evas_gl_drm_frame_release(c->held[0]);
                  memmove(c->held, c->held + 1, sizeof(c->held[0]) * (--c->held_count));
               }
             for (y = 0; y < CANVAS_H; y++)
               for (x = 0; x < CANVAS_W; x++)
                 ck_assert_msg((frame[(y * CANVAS_W) + x] & COLOR_MASK) ==
                               (_scene_pixel(c, x, y) & COLOR_MASK),
                               "step %d: pixel %d,%d of the frame is %#x, the scene has %#x",
                               step, x, y, frame[(y * CANVAS_W) + x], _scene_pixel(c, x, y));
          }
     }
   c->in_frame_pixels = NULL;
   free(frame);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* A pass that gathered the updates of the canvas without drawing them, as a
 * hidden canvas does, leaves its buffers behind: a render into a target that
 * comes before the next frame must neither be wrong nor make the frame
 * forget that its buffers missed the pass. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_after_norender)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle changed[2], whole;
   uint32_t *frame;
   int round, i, x, y;

   if (!c) return;

   _gbm_open(c, &g);
   _whole_set(c, &whole);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   frame = _pixels_new(CANVAS_W * CANVAS_H);
   c->in_frame_pixels = frame;
   c->hold = EINA_TRUE;

   for (round = 0; round < 6; round++)
     {
        _mover_move_track(c, 8 + ((round * 37) % 100), 8 + ((round * 23) % 70), changed);
        evas_norender_with_updates(ecore_evas_get(c->ee));

        ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
        _target_scene_check(c, t, NULL, 0);
        /* What the target took is damage for the frames */
        for (i = 0; i < 2; i++)
          evas_damage_rectangle_add(ecore_evas_get(c->ee), changed[i].x, changed[i].y,
                                    changed[i].w, changed[i].h);

        _mover_move_track(c, 12 + ((round * 29) % 100), 12 + ((round * 17) % 70), changed);
        c->in_frame_ok = EINA_FALSE;
        _frames_wait(c, 1);
        ck_assert(c->in_frame_ok);
        while (c->held_count > 2)
          {
             ecore_evas_gl_drm_frame_release(c->held[0]);
             memmove(c->held, c->held + 1, sizeof(c->held[0]) * (--c->held_count));
          }
        for (y = 0; y < CANVAS_H; y++)
          for (x = 0; x < CANVAS_W; x++)
            ck_assert_msg((frame[(y * CANVAS_W) + x] & COLOR_MASK) ==
                          (_scene_pixel(c, x, y) & COLOR_MASK),
                          "round %d: pixel %d,%d of the frame is %#x, the scene has %#x",
                          round, x, y, frame[(y * CANVAS_W) + x], _scene_pixel(c, x, y));
     }
   c->in_frame_pixels = NULL;
   free(frame);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* A render into a target is not a frame. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_no_frame)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole, changed[2];
   unsigned int frames;

   if (!c) return;

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   frames = c->frame_count;

   _mover_move_track(c, 20, 60, changed);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
   ck_assert_uint_eq(c->frame_count, frames);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, NULL, 0));
   ck_assert_uint_eq(c->frame_count, frames);
   _ticks_idle(c, 4);
   ck_assert_uint_eq(c->frame_count, frames);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* A target has the size of the canvas, which is what it is now and not what
 * the engine drew last; a refusal keeps the changes of the canvas. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_size)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *small, *old, *grown;
   Eina_Rectangle whole, changed[2];
   unsigned int frames;
   uint32_t *pixels;

   if (!c) return;

   _gbm_open(c, &g);
   _whole_set(c, &whole);
   small = _target_make(c, &g, CANVAS_W / 2, CANVAS_H / 2, NULL);
   old = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);

   frames = c->frame_count;
   _mover_move_track(c, 20, 60, changed);
   ck_assert(!ecore_evas_gl_drm_render_into(c->ee, small->target, &whole, 1));
   /* Nothing was drawn, and what changed is still to be drawn */
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->frame_count, frames + 1);
   ck_assert(_damage_covers(c, &changed[1]));

   evas_object_resize(c->background, 160, 120);
   ecore_evas_resize(c->ee, 160, 120);
   grown = _target_make(c, &g, 160, 120, NULL);
   EINA_RECTANGLE_SET(&whole, 0, 0, 160, 120);
   ck_assert(!ecore_evas_gl_drm_render_into(c->ee, old->target, &whole, 1));
   ck_assert(!ecore_evas_gl_drm_render_into(c->ee, small->target, &whole, 1));
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, grown->target, &whole, 1));
   pixels = _target_read(grown);
   ck_assert_uint_eq(pixels[(100 * 160) + 150] & COLOR_MASK, BLUE);
   ck_assert_uint_eq(pixels[(10 * 160) + 20] & COLOR_MASK, RED);
   free(pixels);

   /* Drawn into by the engine's own frames after that */
   _mover_move(c, 70, 10);
   _frames_wait(c, 1);

   _target_destroy(grown);
   _target_destroy(old);
   _target_destroy(small);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* The modifiers the driver draws XRGB8888 in each make a target that is drawn
 * in and reads back right. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_target_modifiers)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   uint64_t *modifiers = NULL;
   unsigned int count = 0, i, usable = 0;
   Eina_Rectangle whole;
   Eina_Bool linear = EINA_FALSE;

   if (!c) return;

   _gbm_open(c, &g);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_target_modifiers_get(c->ee, DRM_FORMAT_XRGB8888,
                                                    &modifiers, &count));
   ck_assert_uint_ge(count, 1);
   ck_assert_ptr_nonnull(modifiers);

   for (i = 0; i < count; i++)
     {
        Test_Target *t;
        struct gbm_bo *bo;
        Ecore_Evas_Gl_Drm_Target *target;
        Ecore_Evas_Gl_Drm_Dmabuf dmabuf;

        if (modifiers[i] == DRM_FORMAT_MOD_LINEAR) linear = EINA_TRUE;
        bo = _bo_new(&g, CANVAS_W, CANVAS_H, &modifiers[i]);
        if (!bo)
          {
             fprintf(stderr, "gl_drm offscreen: gbm cannot allocate modifier %#llx\n",
                     (unsigned long long)modifiers[i]);
             continue;
          }
        _bo_dmabuf_get(bo, &dmabuf);
        target = ecore_evas_gl_drm_target_new(c->ee, &dmabuf);
        _dmabuf_close(&dmabuf);
        ck_assert_msg(target != NULL, "no target for modifier %#llx",
                      (unsigned long long)modifiers[i]);

        t = calloc(1, sizeof(Test_Target));
        ck_assert_ptr_nonnull(t);
        t->bo = bo;
        t->target = target;
        t->w = CANVAS_W;
        t->h = CANVAS_H;
        ck_assert(ecore_evas_gl_drm_render_into(c->ee, target, &whole, 1));
        _target_scene_check(c, t, NULL, 0);
        _target_destroy(t);
        usable++;
     }
   ck_assert(linear);
   ck_assert_uint_ge(usable, 1);
   free(modifiers);

   /* A format that cannot be drawn into has none */
   modifiers = NULL;
   count = 0;
   ck_assert(!ecore_evas_gl_drm_target_modifiers_get(c->ee, DRM_FORMAT_NV12,
                                                     &modifiers, &count));

   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* What cannot be drawn into is no target. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_target_refused)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   struct gbm_bo *bo;
   Ecore_Evas_Gl_Drm_Dmabuf dmabuf;
   Ecore_Evas_Gl_Drm_Target *many;
   unsigned int i;

   if (!c) return;

   _gbm_open(c, &g);
   bo = _bo_new(&g, CANVAS_W, CANVAS_H, NULL);
   ck_assert_ptr_nonnull(bo);

   _bo_dmabuf_get(bo, &dmabuf);
   dmabuf.format = DRM_FORMAT_NV12;
   ck_assert_ptr_null(ecore_evas_gl_drm_target_new(c->ee, &dmabuf));
   _dmabuf_close(&dmabuf);

   _bo_dmabuf_get(bo, &dmabuf);
   dmabuf.plane_count = 0;
   ck_assert_ptr_null(ecore_evas_gl_drm_target_new(c->ee, &dmabuf));
   dmabuf.plane_count = 1;
   dmabuf.w = 0;
   ck_assert_ptr_null(ecore_evas_gl_drm_target_new(c->ee, &dmabuf));
   dmabuf.w = CANVAS_W;
   dmabuf.h = 0;
   ck_assert_ptr_null(ecore_evas_gl_drm_target_new(c->ee, &dmabuf));
   dmabuf.h = CANVAS_H;
   ck_assert_ptr_null(ecore_evas_gl_drm_target_new(NULL, &dmabuf));
   ck_assert_ptr_null(ecore_evas_gl_drm_target_new(c->ee, NULL));
   _dmabuf_close(&dmabuf);

   /* Four planes with a modifier make the longest list of attributes an
    * import takes.  Whether the driver takes such a buffer is its own
    * answer, which is a target or none, and either way the list fits. */
   _bo_dmabuf_get(bo, &dmabuf);
   ck_assert_uint_eq(dmabuf.plane_count, 1);
   for (i = 1; i < 4; i++)
     {
        dmabuf.fd[i] = dup(dmabuf.fd[0]);
        ck_assert_int_ne(dmabuf.fd[i], -1);
        dmabuf.stride[i] = dmabuf.stride[0];
        dmabuf.offset[i] = 0;
     }
   dmabuf.plane_count = 4;
   dmabuf.modifier = DRM_FORMAT_MOD_LINEAR;
   many = ecore_evas_gl_drm_target_new(c->ee, &dmabuf);
   if (many) ecore_evas_gl_drm_target_free(many);
   /* A driver that refuses it says so as an error */
   _warnings = 0;
   _dmabuf_close(&dmabuf);

   /* The descriptors stay the caller's */
   _bo_dmabuf_get(bo, &dmabuf);
   {
      Ecore_Evas_Gl_Drm_Target *target = ecore_evas_gl_drm_target_new(c->ee, &dmabuf);

      ck_assert_ptr_nonnull(target);
      ck_assert_int_ne(fcntl(dmabuf.fd[0], F_GETFD), -1);
      ecore_evas_gl_drm_target_free(target);
   }
   _dmabuf_close(&dmabuf);

   ecore_evas_gl_drm_target_free(NULL);
   {
      Eina_Rectangle whole = { 0, 0, CANVAS_W, CANVAS_H };

      ck_assert(!ecore_evas_gl_drm_render_into(c->ee, NULL, &whole, 1));
   }

   gbm_bo_destroy(bo);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* A target is the consumer's to free, with or without the canvas. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_target_outlives)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole;

   if (!c) return;

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));

   _canvas_close(c);
   _target_destroy(t);
   _gbm_close(&g);
   free(c);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_uint_eq(_warnings, 0);
   ck_assert_int_eq(ecore_evas_shutdown(), 0);
}
EFL_END_TEST

/* The node of the canvas is the one it was made on. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_target_node)
{
   Test_Canvas *c = _canvas_new();
   struct stat st;
   dev_t node = 0;

   if (!c) return;

   ck_assert_int_eq(stat(c->node, &st), 0);
   ck_assert(ecore_evas_gl_drm_node_get(c->ee, &node));
   ck_assert_uint_eq(node, st.st_rdev);
   ck_assert(!ecore_evas_gl_drm_node_get(c->ee, NULL));
   ck_assert(!ecore_evas_gl_drm_node_get(NULL, &node));

   _canvas_free(c);
}
EFL_END_TEST

static Eina_Bool
_render_node_never_called(const Ecore_Evas *ee EINA_UNUSED, char **path EINA_UNUSED)
{
   abort();
}

/* The "drm" interface of an older module is a smaller structure, which has no
 * render_node_get slot to read. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_render_node_get_old_interface)
{
   Ecore_Evas_Interface_Drm *iface;
   Ecore_Evas *ee;
   char *path = NULL;

   fail_if(ecore_evas_init() == 0);
   eina_log_domain_level_set("ecore_evas", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_log_count_cb, NULL);
   _warnings = 0;
   ee = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   fail_if(ee == NULL);

   iface = calloc(1, sizeof(Ecore_Evas_Interface_Drm));
   ck_assert_ptr_nonnull(iface);
   iface->base.name = "drm";
   iface->base.version = 5;
   iface->render_node_get = _render_node_never_called;
   ee->engine.ifaces = eina_list_append(ee->engine.ifaces, iface);

   ck_assert(!ecore_evas_gl_drm_render_node_get(ee, &path));
   ck_assert_ptr_null(path);
   ck_assert_uint_eq(_warnings, 1);

   ecore_evas_free(ee);
   eina_log_print_cb_set(NULL, NULL);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* The render node of a canvas of a device is asked of that canvas: what
 * is not one is refused and nothing is left in the path. A canvas of a
 * device needs a card and the master of its seat, which a test cannot have:
 * what it answers is not tried here. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_render_node_get_refused)
{
   Test_Canvas *c = _canvas_new();
   Ecore_Evas *other;
   char *path = NULL;

   if (!c) return;

   /* A canvas of a node is not the canvas of a device */
   _warnings = 0;
   ck_assert(!ecore_evas_gl_drm_render_node_get(c->ee, &path));
   ck_assert_ptr_null(path);
   ck_assert_uint_eq(_warnings, 1);
   _warnings = 0;

   other = ecore_evas_buffer_new(8, 8);
   ck_assert_ptr_nonnull(other);
   ck_assert(!ecore_evas_gl_drm_render_node_get(other, &path));
   ck_assert_ptr_null(path);
   ck_assert_uint_eq(_warnings, 1);
   ecore_evas_free(other);

   eina_log_print_cb_set(NULL, NULL);
   ck_assert(!ecore_evas_gl_drm_render_node_get(c->ee, NULL));
   ck_assert(!ecore_evas_gl_drm_render_node_get(NULL, &path));
   ck_assert_ptr_null(path);

   _canvas_close(c);
   free(c);
   ck_assert_int_eq(ecore_evas_shutdown(), 0);
}
EFL_END_TEST

/* Another canvas of the process draws right after a render into a target,
 * and the other way round. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_other_canvas)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Canvas *other;
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole, changed[2];
   uint32_t *pixels;
   int i;

   if (!c) return;

   other = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(other);
   ck_assert(_canvas_open_on(other, c->node));
   other->hold = EINA_TRUE;
   _first_frame_wait(other);

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   pixels = _pixels_new(CANVAS_W * CANVAS_H);
   for (i = 0; i < 4; i++)
     {
        ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
        _target_scene_check(c, t, NULL, 0);

        _held_release_all(other);
        _mover_step(other);
        _frames_wait(other, 1);
        ck_assert(ecore_evas_gl_drm_frame_pixels_read(other->held[other->held_count - 1], 0, 0,
                                                      CANVAS_W, CANVAS_H, pixels, CANVAS_W * 4));
        _scene_check(other, pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);

        _mover_move_track(c, 20 + (i * 20), 60, changed);
     }
   free(pixels);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_close(other);
   free(other);
   _canvas_free(c);
}
EFL_END_TEST

/* The canvas of the hook renders into the target of the hook, as the
 * application would from a frame callback. */
static void
_hook_render_into(Test_Canvas *c)
{
   Eina_Rectangle whole;

   _whole_set(c->hook_canvas, &whole);
   c->hook_result = ecore_evas_gl_drm_render_into(c->hook_canvas->ee,
                                                  c->hook_target->target, &whole, 1);
   c->hook_calls++;
}

/* Only what changed, as the canvas of the hook has it */
static void
_hook_render_into_changed(Test_Canvas *c)
{
   c->hook_result = ecore_evas_gl_drm_render_into(c->hook_canvas->ee,
                                                  c->hook_target->target, NULL, 0);
   c->hook_calls++;
}

static void
_target_is_all(const Test_Target *t, uint32_t color)
{
   uint32_t *pixels = _target_read(t);
   int i;

   for (i = 0; i < t->w * t->h; i++)
     ck_assert_msg((pixels[i] & COLOR_MASK) == (color & COLOR_MASK),
                   "pixel %d,%d is %#x, nothing was to be drawn: %#x",
                   i % t->w, i / t->w, pixels[i], color);
   free(pixels);
}

/* No damage of the last frame is within the rectangle */
static void
_damage_avoids(const Test_Canvas *c, const Eina_Rectangle *area)
{
   unsigned int i;

   for (i = 0; i < c->damage_count; i++)
     ck_assert_msg(!eina_rectangles_intersect(&c->damage[i], area),
                   "the frame has damage %d,%d %dx%d, away from the changes",
                   c->damage[i].x, c->damage[i].y, c->damage[i].w, c->damage[i].h);
}

/* A canvas does not render into a target while it renders: the call refuses,
 * draws nothing and adds nothing, and the frame that was being delivered and
 * the next ones of the canvas are right. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_from_frame_cb)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole, away;

   if (!c) return;

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
   _target_scene_check(c, t, NULL, 0);
   _target_rect_fill(t, 0, 0, CANVAS_W, CANVAS_H, 0xff102030);

   EINA_RECTANGLE_SET(&away, 0, 80, 16, 16);
   c->in_frame_pixels = _pixels_new(CANVAS_W * CANVAS_H);
   c->in_frame_ok = EINA_FALSE;
   c->frame_hook = _hook_render_into;
   c->hook_canvas = c;
   c->hook_target = t;
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_eq(c->hook_calls, 1);
   ck_assert(!c->hook_result);
   ck_assert(c->in_frame_ok);
   _scene_check(c, c->in_frame_pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
   _target_is_all(t, 0xff102030);

   /* The refused call took nothing from the canvas, and added nothing */
   c->in_frame_ok = EINA_FALSE;
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert(c->in_frame_ok);
   _scene_check(c, c->in_frame_pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);
   _damage_avoids(c, &away);

   /* And a render into the target is right once the canvas is idle */
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
   _target_scene_check(c, t, NULL, 0);

   free(c->in_frame_pixels);
   c->in_frame_pixels = NULL;
   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* The frame callback of another canvas is not a render of this one: the
 * render into a target works from it, and both canvases draw right. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_from_other_frame_cb)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Canvas *other;
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole, changed[2];

   if (!c) return;

   other = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(other);
   ck_assert(_canvas_open_on(other, c->node));
   _first_frame_wait(other);

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
   _target_scene_check(c, t, NULL, 0);

   /* Only the callback of the other canvas renders c */
   ecore_evas_manual_render_set(c->ee, EINA_TRUE);
   _mover_move_track(c, 20, 60, changed);
   other->in_frame_pixels = _pixels_new(CANVAS_W * CANVAS_H);
   other->frame_hook = _hook_render_into_changed;
   other->hook_canvas = c;
   other->hook_target = t;
   _mover_step(other);
   _frames_wait(other, 1);
   ck_assert_uint_eq(other->hook_calls, 1);
   ck_assert(other->hook_result);
   _target_scene_check(c, t, NULL, 0);
   ck_assert(other->in_frame_ok);
   _scene_check(other, other->in_frame_pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);

   /* And the other canvas still draws right after it */
   other->in_frame_ok = EINA_FALSE;
   _mover_step(other);
   _frames_wait(other, 1);
   ck_assert(other->in_frame_ok);
   _scene_check(other, other->in_frame_pixels, CANVAS_W * 4, 0, 0, CANVAS_W, CANVAS_H);

   free(other->in_frame_pixels);
   _target_destroy(t);
   _gbm_close(&g);
   _canvas_close(other);
   free(other);
   _canvas_free(c);
}
EFL_END_TEST

/* A target is of the canvas that made it: another canvas refuses it, draws
 * nothing and keeps its changes for its next render. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_foreign_target)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Canvas *other;
   Test_Gbm g;
   Test_Target *own, *foreign;
   Eina_Rectangle whole, changed[2];

   if (!c) return;

   other = calloc(1, sizeof(Test_Canvas));
   ck_assert_ptr_nonnull(other);
   ck_assert(_canvas_open_on(other, c->node));
   _first_frame_wait(other);

   _gbm_open(c, &g);
   own = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   foreign = _target_make(other, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, own->target, &whole, 1));
   _target_scene_check(c, own, NULL, 0);

   ecore_evas_manual_render_set(c->ee, EINA_TRUE);
   _mover_move_track(c, 20, 60, changed);
   _target_rect_fill(foreign, 0, 0, CANVAS_W, CANVAS_H, 0xff102030);
   ck_assert(!ecore_evas_gl_drm_render_into(c->ee, foreign->target, &whole, 1));
   _target_is_all(foreign, 0xff102030);

   /* The other way round too */
   ck_assert(!ecore_evas_gl_drm_render_into(other->ee, own->target, &whole, 1));

   /* The refusal took nothing: the change is there for the render that works */
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, own->target, NULL, 0));
   _target_scene_check(c, own, NULL, 0);

   _target_destroy(foreign);
   _target_destroy(own);
   _gbm_close(&g);
   _canvas_close(other);
   free(other);
   _canvas_free(c);
}
EFL_END_TEST

/* What of a stale rectangle lies outside the canvas is cut off, and a
 * rectangle that is wholly outside, or empty, is ignored: the call still
 * succeeds, and nothing of the target is drawn for them. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_stale_outside)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle partly = { -20, -20, 40, 40 };
   Eina_Rectangle outside[] = {
        { CANVAS_W, 0, 10, 10 },
        { -50, -50, 50, 50 },
        { 0, CANVAS_H + 4, 10, 10 },
        { INT_MAX - 2, 0, 100, 10 },
        { INT_MIN, INT_MIN, 10, 10 },
        { 0, 0, INT_MAX, 0 },
        { 5, 5, -3, 4 },
        { 5, 5, 4, -3 },
   };
   uint32_t *pixels;

   if (!c) return;

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);

   _target_rect_fill(t, 0, 0, CANVAS_W, CANVAS_H, 0xff102030);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, outside,
                                           sizeof(outside) / sizeof(outside[0])));
   _target_is_all(t, 0xff102030);

   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &partly, 1));
   pixels = _target_read(t);
   /* The part that is inside is drawn, and what is far from it is not */
   ck_assert_uint_eq(pixels[(5 * t->w) + 5] & COLOR_MASK,
                     _scene_pixel(c, 5, 5) & COLOR_MASK);
   ck_assert_uint_eq(pixels[(19 * t->w) + 19] & COLOR_MASK,
                     _scene_pixel(c, 19, 19) & COLOR_MASK);
   ck_assert_uint_eq(pixels[(60 * t->w) + 90] & COLOR_MASK, 0x102030);
   ck_assert_uint_eq(pixels[((CANVAS_H - 1) * t->w) + CANVAS_W - 1] & COLOR_MASK, 0x102030);
   free(pixels);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

static void
_hook_render_pre_cb(void *data, Evas *evas EINA_UNUSED, void *event_info EINA_UNUSED)
{
   _hook_render_into(data);
}

/* An application callback of the render event, added after the canvas was
 * made, is inside the render as well: the call refuses there too. */
EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_from_render_pre_cb)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole;

   if (!c) return;

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
   _target_rect_fill(t, 0, 0, CANVAS_W, CANVAS_H, 0xff102030);

   c->hook_canvas = c;
   c->hook_target = t;
   evas_event_callback_add(ecore_evas_get(c->ee), EVAS_CALLBACK_RENDER_PRE,
                           _hook_render_pre_cb, c);
   _mover_step(c);
   _frames_wait(c, 1);
   ck_assert_uint_ge(c->hook_calls, 1);
   ck_assert(!c->hook_result);
   _target_is_all(t, 0xff102030);
   evas_event_callback_del_full(ecore_evas_get(c->ee), EVAS_CALLBACK_RENDER_PRE,
                                _hook_render_pre_cb, c);

   /* Nothing was taken from the canvas */
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
   _target_scene_check(c, t, NULL, 0);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

/* A render that replaces the output of the canvas, as a change of its depth
 * does, did not draw into the target: the call says so, and what the canvas
 * changed is not lost: a target made after it holds the whole scene when it
 * is given no stale area. */
static void
_output_replace_cb(void *data, Evas *evas, void *event_info EINA_UNUSED)
{
   Test_Canvas *c = data;
   Evas_Engine_Info_GL_Drm *info = (Evas_Engine_Info_GL_Drm *)evas_engine_info_get(evas);

   evas_event_callback_del_full(evas, EVAS_CALLBACK_RENDER_PRE, _output_replace_cb, c);
   info->info.depth = 32;
   c->hook_result = evas_engine_info_set(evas, (Evas_Engine_Info *)info);
   c->hook_calls++;
}

EFL_START_TEST(ecore_test_ecore_evas_gl_drm_offscreen_render_into_output_replaced)
{
   Test_Canvas *c = _canvas_settled_new();
   Test_Gbm g;
   Test_Target *t;
   Eina_Rectangle whole, changed[2];

   if (!c) return;

   _gbm_open(c, &g);
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _whole_set(c, &whole);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));

   _mover_move_track(c, 20, 60, changed);
   evas_event_callback_add(ecore_evas_get(c->ee), EVAS_CALLBACK_RENDER_PRE,
                           _output_replace_cb, c);
   ck_assert(!ecore_evas_gl_drm_render_into(c->ee, t->target, NULL, 0));
   ck_assert_uint_eq(c->hook_calls, 1);
   ck_assert(c->hook_result);

   /* The target is of the canvas that was, which is gone with its output */
   ck_assert(!ecore_evas_gl_drm_render_into(c->ee, t->target, &whole, 1));
   _target_destroy(t);

   /* What the failed render took is drawn again, with the rest */
   t = _target_make(c, &g, CANVAS_W, CANVAS_H, NULL);
   _target_rect_fill(t, 0, 0, CANVAS_W, CANVAS_H, 0xff102030);
   ck_assert(ecore_evas_gl_drm_render_into(c->ee, t->target, NULL, 0));
   _target_scene_check(c, t, NULL, 0);

   _target_destroy(t);
   _gbm_close(&g);
   _canvas_free(c);
}
EFL_END_TEST

void
ecore_test_ecore_evas_gl_drm(TCase *tc)
{
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_node_required);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_card_node_refused);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_first_frame);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_ticks);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_one_callback_per_frame);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_throttle);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_throttle_released_in_order);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_ids);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_resize);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_resize_throttled);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_free_with_frames_held);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_release_before_free);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_resize_then_free);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_two_canvases);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_other_node);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_no_card_node);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_no_screen);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_input_devices);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_input_focus);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_input_evas_feed);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_input_ecore_events);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_input_ecore_events_no_device);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_input_windows);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_input_refused);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_input_registered_twice);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pointer_warp);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_hidden);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_callback_unset);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_other_engine);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_interface_version);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_callback_replaced);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_callback_unset_with_frames_held);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_hidden_throttled);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_resize);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_canvas_free);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_frames_held);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_then_release);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_evas_referenced);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_consumer_replaced);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_consumer_removed);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_buffer_free_none_wanted);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_linear);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_listed);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_modifiers);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_copied);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus_alone);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus_and_linear);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_driver);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_engine_name);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_count_without_list);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_animator_source_kept);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_animator_source_with_buffer);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_animator_source_application);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_self_ticking);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_self_ticking_frametime);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_consumer_ticks);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_tick_without_consumer);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_frame_time_consumer);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_tick_time_invalid);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_frame_time_timer);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_frame_time_first);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_frame_time_stale_manual);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_frame_time_stale_nosync);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pace_switched);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_consumer_replaced);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_consumer_free);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_consumer_throttled);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_consumer_hidden);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_consumer_alone);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_tick_other_engine);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_layout);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_pixels);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_import);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_buffer_identity);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_outlives);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_gone);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_whole);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_stride);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_stride_unaligned);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_refused);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_resize);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_gone);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_then_draw);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_in_callback);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_pixels_read_two_canvases);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_whole);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_changed_only);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_stale);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_three_targets);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_then_own);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_no_frame);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_after_norender);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_size);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_target_modifiers);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_target_refused);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_target_outlives);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_target_node);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_render_node_get_refused);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_render_node_get_old_interface);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_other_canvas);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_from_render_pre_cb);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_from_frame_cb);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_from_other_frame_cb);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_foreign_target);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_stale_outside);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_render_into_output_replaced);
}
