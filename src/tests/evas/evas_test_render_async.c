#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifdef BUILD_ENGINE_BUFFER

#include <sys/mman.h>

#include <Evas.h>
#include <Evas_Engine_Buffer.h>
#include <Ecore.h>

#include "evas_suite.h"

/* What a canvas lets go of while an asynchronous render still draws is
 * memory the render thread reads or writes: the pixels of its output, those
 * of an image, the buffers an engine keeps between two frames. Each call
 * that frees or replaces such memory waits for the render to end first, and
 * must wait for as long as the render takes: a frame is slow on a loaded
 * machine, or when most of the screen is redrawn without GL.
 *
 * Each test starts a render that takes about a second, makes one such call
 * and checks that the render was over when the call returned. The memory
 * the render used is then unmapped, as its owner is free to do, so a render
 * thread that still draws faults in the span function it is in, which is
 * what this looks like in the field:
 *
 *   _op_blend_c_dp_avx2
 *   evas_common_rectangle_rgba_draw
 *   _draw_thread_rectangle_draw
 *   evas_thread_worker_func
 */

#define CANVAS_W 2048
#define CANVAS_H 2048
#define CANVAS_BYTES (CANVAS_W * CANVAS_H * sizeof(int))
// how long the render under test lasts, in seconds
#define RENDER_TIME 1.0

static void *
_pixels_new(void)
{
   void *pixels = mmap(NULL, CANVAS_BYTES, PROT_READ | PROT_WRITE,
                       MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);

   ck_assert_ptr_ne(pixels, MAP_FAILED);
   return pixels;
}

static void
_pixels_free(void *pixels)
{
   munmap(pixels, CANVAS_BYTES);
}

static void
_canvas_pixels_set(Evas *e, void *pixels)
{
   Evas_Engine_Info_Buffer *einfo;

   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(e);
   ck_assert_ptr_nonnull(einfo);
   einfo->info.depth_type = EVAS_ENGINE_BUFFER_DEPTH_ARGB32;
   einfo->info.dest_buffer = pixels;
   einfo->info.dest_buffer_row_bytes = CANVAS_W * sizeof(int);
   einfo->info.use_color_key = 0;
   einfo->info.alpha_threshold = 0;
   einfo->info.func.new_update_region = NULL;
   einfo->info.func.free_update_region = NULL;
   ck_assert(evas_engine_info_set(e, (Evas_Engine_Info *)einfo));
}

static Evas *
_canvas_new(void *pixels)
{
   Evas *e = evas_new();
   int method = evas_render_method_lookup("buffer");

   ck_assert_ptr_nonnull(e);
   ck_assert_int_gt(method, 0);
   evas_output_method_set(e, method);
   evas_output_size_set(e, CANVAS_W, CANVAS_H);
   evas_output_viewport_set(e, 0, 0, CANVAS_W, CANVAS_H);
   _canvas_pixels_set(e, pixels);
   return e;
}

static void
_rects_add(Evas *e, int count)
{
   Evas_Object *rect;
   int i;

   for (i = 0; i < count; i++)
     {
        rect = evas_object_rectangle_add(e);
        // translucent: none hides those under it, so each one is drawn
        evas_object_color_set(rect, 0, 0, 32, 64);
        evas_object_resize(rect, CANVAS_W, CANVAS_H);
        evas_object_show(rect);
     }
}

/* Fills the canvas with as many rectangles as take RENDER_TIME to draw
 * here, measured on a synchronous render of some of them. */
static void
_slow_scene_add(Evas *e)
{
   const int probe = 32;
   double start, took;

   _rects_add(e, probe);
   start = ecore_time_get();
   evas_render(e);
   took = ecore_time_get() - start;
   ck_assert_double_gt(took, 0.0);
   if (took < RENDER_TIME)
     _rects_add(e, (int)((RENDER_TIME - took) * probe / took) + 1);
   evas_damage_rectangle_add(e, 0, 0, CANVAS_W, CANVAS_H);
}

static void
_render_post_cb(void *data, Evas *e EINA_UNUSED, void *event_info EINA_UNUSED)
{
   int *renders_done = data;

   (*renders_done)++;
}

static void
_render_start(Evas *e, int *renders_done)
{
   *renders_done = 0;
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, _render_post_cb,
                           renders_done);
   ck_assert(evas_render_async(e));
}

/* The probe of these tests holds: a call that waits for a render returns
 * after EVAS_CALLBACK_RENDER_POST was called. */
EFL_START_TEST(evas_render_async_sync_ends_the_render)
{
   void *pixels = _pixels_new();
   Evas *e = _canvas_new(pixels);
   int renders_done;

   _rects_add(e, 1);
   _render_start(e, &renders_done);
   evas_sync(e);
   ck_assert_int_eq(renders_done, 1);

   evas_free(e);
   _pixels_free(pixels);
}
EFL_END_TEST

static void
_sync_cb(void *data, Evas *e, void *event_info EINA_UNUSED)
{
   int *synced = data;

   evas_sync(e);
   (*synced)++;
}

/* A callback of the end of a render that waits for the render is not
 * waiting for itself. */
EFL_START_TEST(evas_render_async_sync_in_its_callbacks)
{
   void *pixels = _pixels_new();
   Evas *e = _canvas_new(pixels);
   int renders_done, synced = 0;

   _rects_add(e, 1);
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_FLUSH_PRE, _sync_cb, &synced);
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_FLUSH_POST, _sync_cb, &synced);
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, _sync_cb, &synced);
   _render_start(e, &renders_done);
   evas_sync(e);
   ck_assert_int_eq(renders_done, 1);
   ck_assert_int_eq(synced, 3);

   evas_free(e);
   _pixels_free(pixels);
}
EFL_END_TEST

EFL_START_TEST(evas_render_async_output_pixels_replaced)
{
   void *pixels = _pixels_new(), *pixels_after = _pixels_new();
   Evas *e = _canvas_new(pixels);
   int renders_done;

   _slow_scene_add(e);
   _render_start(e, &renders_done);

   _canvas_pixels_set(e, pixels_after);
   ck_assert_int_eq(renders_done, 1);
   _pixels_free(pixels);

   evas_sync(e);
   evas_free(e);
   _pixels_free(pixels_after);
}
EFL_END_TEST

EFL_START_TEST(evas_render_async_image_data_replaced)
{
   void *pixels = _pixels_new();
   void *data = _pixels_new(), *data_after = _pixels_new();
   Evas *e = _canvas_new(pixels);
   Evas_Object *image;
   int renders_done;

   _slow_scene_add(e);
   // above the rectangles: drawn last, when its first data is long gone
   image = evas_object_image_filled_add(e);
   evas_object_image_alpha_set(image, EINA_TRUE);
   evas_object_image_size_set(image, CANVAS_W, CANVAS_H);
   evas_object_image_data_set(image, data);
   evas_object_resize(image, CANVAS_W, CANVAS_H);
   evas_object_show(image);
   _render_start(e, &renders_done);

   evas_object_image_data_set(image, data_after);
   ck_assert_int_eq(renders_done, 1);
   _pixels_free(data);

   evas_sync(e);
   evas_free(e);
   _pixels_free(data_after);
   _pixels_free(pixels);
}
EFL_END_TEST

/* What a window that stays idle for half a second does, through
 * ecore_evas: the software X11 engine frees the buffers of its output in
 * it. */
EFL_START_TEST(evas_render_async_idle_flush)
{
   void *pixels = _pixels_new();
   Evas *e = _canvas_new(pixels);
   int renders_done;

   _slow_scene_add(e);
   _render_start(e, &renders_done);

   evas_render_idle_flush(e);
   ck_assert_int_eq(renders_done, 1);

   evas_sync(e);
   evas_free(e);
   _pixels_free(pixels);
}
EFL_END_TEST

#endif // BUILD_ENGINE_BUFFER

void evas_test_render_async(TCase *tc)
{
#ifdef BUILD_ENGINE_BUFFER
   tcase_add_test(tc, evas_render_async_sync_ends_the_render);
   tcase_add_test(tc, evas_render_async_sync_in_its_callbacks);
   tcase_add_test(tc, evas_render_async_output_pixels_replaced);
   tcase_add_test(tc, evas_render_async_image_data_replaced);
   tcase_add_test(tc, evas_render_async_idle_flush);
#else
   (void)tc;
#endif
}
