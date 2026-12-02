/* The offscreen canvas of the gl_drm engine: it draws on a render node and
 * gives every frame to a callback, with no display, no output and no input.
 *
 * These tests need a render node the GPU driver can draw on and return
 * quietly, saying why, when there is none or when the engine refuses it
 * (software GL is refused on purpose).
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

#include <drm_fourcc.h>
#include <gbm.h>
#include <xf86drm.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>

#include <Ecore.h>
#include <Ecore_Evas.h>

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

   unsigned int held_count;
   unsigned int id_count;
   unsigned int frame_count;
   unsigned int modifier_count;
   unsigned int freed_count;
   unsigned int other_freed_count;
   unsigned int damage_count;
   unsigned int quit_at;
   unsigned int ticks;
   unsigned int ticks_target;
   unsigned int other_calls;
   int frame_w, frame_h;

   Eina_Bool hold : 1;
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
     ecore_evas_gl_drm_frame_release(frame);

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
   ck_assert(!ecore_evas_pointer_warp(c->ee, 10, 10));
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

void
ecore_test_ecore_evas_gl_drm(TCase *tc)
{
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_node_required);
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
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_copied);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus_alone);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_bogus_and_linear);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_modifiers_count_without_list);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_layout);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_pixels);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_import);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_buffer_identity);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_outlives);
   tcase_add_test(tc, ecore_test_ecore_evas_gl_drm_offscreen_dmabuf_gone);
}
