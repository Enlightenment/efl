#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifdef BUILD_ENGINE_BUFFER

#include <stdlib.h>
#include <string.h>

#include <Eina.h>
#include <Evas.h>
#include <Evas_Engine_Buffer.h>

#include "evas_suite.h"

/* With a dest_buffer of NULL the caller supplies the memory of each region
 * through new_update_region() and free_update_region(), and the engine has
 * to write the pixels there and nowhere else. */
#define CANVAS_W 100
#define CANVAS_H 60
#define ROW_PADDING 16

static unsigned char *_region_pixels;
static int _region_row_bytes;
static int _region_requests;
static int _region_released;

static void *
_region_new(int x, int y, int w EINA_UNUSED, int h EINA_UNUSED, int *row_bytes)
{
   _region_requests++;
   *row_bytes = _region_row_bytes;
   return _region_pixels + (y * _region_row_bytes) + (x * 4);
}

static void
_region_free(int x EINA_UNUSED, int y EINA_UNUSED, int w EINA_UNUSED,
             int h EINA_UNUSED, void *region EINA_UNUSED)
{
   _region_released++;
}

static Evas *
_canvas_new(int depth_type, void *dest_buffer, int row_bytes, Eina_Bool callbacks)
{
   Evas_Engine_Info_Buffer *einfo;
   Evas *e;
   Evas_Object *o;

   e = evas_new();
   fail_if(!e);
   evas_output_method_set(e, evas_render_method_lookup("buffer"));
   evas_output_size_set(e, CANVAS_W, CANVAS_H);
   evas_output_viewport_set(e, 0, 0, CANVAS_W, CANVAS_H);

   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(e);
   fail_if(!einfo);
   einfo->info.depth_type = depth_type;
   einfo->info.dest_buffer = dest_buffer;
   einfo->info.dest_buffer_row_bytes = row_bytes;
   einfo->info.use_color_key = 0;
   einfo->info.alpha_threshold = 0;
   einfo->info.func.new_update_region = callbacks ? _region_new : NULL;
   einfo->info.func.free_update_region = callbacks ? _region_free : NULL;
   fail_if(!evas_engine_info_set(e, (Evas_Engine_Info *)einfo));

   o = evas_object_rectangle_add(e);
   evas_object_color_set(o, 30, 60, 90, 255);
   evas_object_geometry_set(o, 0, 0, CANVAS_W, CANVAS_H);
   evas_object_show(o);

   o = evas_object_rectangle_add(e);
   evas_object_color_set(o, 200, 30, 10, 255);
   evas_object_geometry_set(o, 10, 10, 40, 20);
   evas_object_show(o);

   return e;
}

static void
_region_callbacks_check(int depth_type)
{
   Evas *e, *ref;
   unsigned char *expected;
   int y;

   _region_row_bytes = (CANVAS_W * 4) + ROW_PADDING;
   _region_pixels = calloc(1, _region_row_bytes * CANVAS_H);
   fail_if(!_region_pixels);
   _region_requests = 0;
   _region_released = 0;
   e = _canvas_new(depth_type, NULL, 0, EINA_TRUE);
   evas_render_updates_free(evas_render_updates(e));
   fail_unless(_region_requests > 0);
   ck_assert_int_eq(_region_requests, _region_released);

   expected = calloc(1, CANVAS_W * 4 * CANVAS_H);
   fail_if(!expected);
   ref = _canvas_new(depth_type, expected, CANVAS_W * 4, EINA_FALSE);
   evas_render_updates_free(evas_render_updates(ref));

   for (y = 0; y < CANVAS_H; y++)
     ck_assert_int_eq(memcmp(_region_pixels + (y * _region_row_bytes),
                             expected + (y * CANVAS_W * 4), CANVAS_W * 4), 0);

   evas_free(ref);
   evas_free(e);
   free(expected);
   free(_region_pixels);
}

EFL_START_TEST(evas_buffer_region_callbacks_rgb32)
{
   _region_callbacks_check(EVAS_ENGINE_BUFFER_DEPTH_RGB32);
}
EFL_END_TEST

EFL_START_TEST(evas_buffer_region_callbacks_argb32)
{
   _region_callbacks_check(EVAS_ENGINE_BUFFER_DEPTH_ARGB32);
}
EFL_END_TEST

void
evas_test_buffer_region(TCase *tc)
{
   tcase_add_test(tc, evas_buffer_region_callbacks_rgb32);
   tcase_add_test(tc, evas_buffer_region_callbacks_argb32);
}

#else

void
evas_test_buffer_region(TCase *tc EINA_UNUSED)
{
}

#endif
