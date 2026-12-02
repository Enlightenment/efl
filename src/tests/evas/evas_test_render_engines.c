#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>

#include <Evas.h>
#include <Evas_Engine_Buffer.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

static Eina_Bool
_find_list(const Eina_List *lst, const char *item)
{
   const Eina_List *n;
   const char *s;
   EINA_LIST_FOREACH(lst, n, s)
     {
        if (strcmp(s, item) == 0)
          return EINA_TRUE;
     }
   return EINA_FALSE;
}

static const char *built_engines[] = {
  "software_generic",
  "buffer",
#ifdef BUILD_ENGINE_FB
  "fb",
#endif
#ifdef BUILD_ENGINE_GL_X11
  "gl_x11",
#endif
#ifdef BUILD_ENGINE_GL_DRM
  "gl_drm",
#endif
#ifdef BUILD_ENGINE_SOFTWARE_GDI
  "software_gdi",
#endif
#ifdef BUILD_ENGINE_SOFTWARE_X11
  "software_x11",
#endif
#ifdef BUILD_ENGINE_WAYLAND_EGL
  "wayland_egl",
#endif
#ifdef BUILD_ENGINE_WAYLAND_SHM
  "wayland_shm",
#endif
  NULL
};

EFL_START_TEST(evas_render_engines)
{
   Eina_List *lst = evas_render_method_list();
   const char **itr;

   for (itr = built_engines; *itr != NULL; itr++)
     {
        Eina_Bool found = _find_list(lst, *itr);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
       fail_if(!found, "module should be built, but was not found: %s", *itr);
#pragma GCC diagnostic pop
     }

   evas_render_method_list_free(lst);
}
EFL_END_TEST

EFL_START_TEST(evas_render_lookup)
{
   const char **itr;

   for (itr = built_engines; *itr != NULL; itr++)
     {
        int id = evas_render_method_lookup(*itr);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        fail_if(id == 0, "could not load engine: %s", *itr);
#pragma GCC diagnostic pop
     }
}
EFL_END_TEST

EFL_START_TEST(evas_render_lookup_keeps_egl_platform)
{
   const char **itr;

   unsetenv("EGL_PLATFORM");
   for (itr = built_engines; *itr != NULL; itr++)
     {
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        fail_if(evas_render_method_lookup(*itr) == 0, "could not load engine: %s", *itr);
        fail_if(getenv("EGL_PLATFORM") != NULL,
                "loading engine %s set EGL_PLATFORM for the whole process", *itr);
#pragma GCC diagnostic pop
     }
}
EFL_END_TEST

static unsigned int counter;

static void
render_post(void *data EINA_UNUSED, Evas *e EINA_UNUSED, void *event_info EINA_UNUSED)
{
   counter++;
}

static void
render_flush_post(void *data EINA_UNUSED, Evas *e, void *event_info EINA_UNUSED)
{
   counter++;
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, render_post, NULL);
}

static void
render_flush_pre(void *data EINA_UNUSED, Evas *e, void *event_info EINA_UNUSED)
{
   counter++;
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_FLUSH_POST, render_flush_post, NULL);
}

static void
render_pre(void *data EINA_UNUSED, Evas *e, void *event_info EINA_UNUSED)
{
   counter++;
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_FLUSH_PRE, render_flush_pre, NULL);
}

EFL_START_TEST(evas_render_callbacks)
{
   Evas_Object *rect;
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Engine_Info_Buffer *einfo;

   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(evas);
   /* 500 x 500 */
   einfo->info.dest_buffer_row_bytes = 500 * sizeof(int);
   einfo->info.dest_buffer = malloc(einfo->info.dest_buffer_row_bytes * 500);
   ck_assert(evas_engine_info_set(evas, (Evas_Engine_Info *)einfo));

   rect = evas_object_rectangle_add(evas);
   evas_object_color_set(rect, 255, 0, 0, 255);
   evas_object_resize(rect, 500, 500);
   evas_object_show(rect);

   evas_event_callback_add(evas, EVAS_CALLBACK_RENDER_PRE, render_pre, NULL);
   evas_render(evas);
   ck_assert_int_eq(counter, 4);
   evas_free(evas);
}
EFL_END_TEST

#define CANVAS_W 64
#define CANVAS_H 64

#define C_BG 0xff202020
#define C_A  0xffff0000
#define C_B  0xff00ff00

typedef struct
{
   unsigned int pixels[2][CANVAS_W * CANVAS_H];
   unsigned int *last_drawn;
} Double_Buffer;

static void *
_switch_buffer(void *data, void *dest_buffer)
{
   Double_Buffer *db = data;

   db->last_drawn = dest_buffer;
   return (dest_buffer == db->pixels[0]) ? db->pixels[1] : db->pixels[0];
}

/* With a switch_buffer callback the buffer engine reports MODE_DOUBLE, so it
 * keeps the rects of the previous frames and only a flush drops them. */
static Evas *
_canvas_new(unsigned int *dest, Double_Buffer *db)
{
   Evas_Engine_Info_Buffer *einfo;
   Evas *e;
   int method;

   method = evas_render_method_lookup("buffer");
   fail_if(method <= 0);

   e = evas_new();
   fail_if(!e);
   evas_output_method_set(e, method);
   evas_output_size_set(e, CANVAS_W, CANVAS_H);
   evas_output_viewport_set(e, 0, 0, CANVAS_W, CANVAS_H);

   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(e);
   fail_if(!einfo);
   einfo->info.depth_type = EVAS_ENGINE_BUFFER_DEPTH_ARGB32;
   einfo->info.dest_buffer = dest;
   einfo->info.dest_buffer_row_bytes = CANVAS_W * sizeof(int);
   einfo->info.use_color_key = 0;
   einfo->info.alpha_threshold = 0;
   einfo->info.func.new_update_region = NULL;
   einfo->info.func.free_update_region = NULL;
   einfo->info.func.switch_buffer = db ? _switch_buffer : NULL;
   einfo->info.switch_data = db;
   fail_if(!evas_engine_info_set(e, (Evas_Engine_Info *)einfo));
   return e;
}

static Evas_Object *
_rect_add(Evas *e, int x, int y, unsigned int color)
{
   Evas_Object *o = evas_object_rectangle_add(e);

   evas_object_color_set(o, (color >> 16) & 0xff, (color >> 8) & 0xff,
                         color & 0xff, 0xff);
   evas_object_move(o, x, y);
   evas_object_resize(o, 16, 16);
   evas_object_show(o);
   return o;
}

static void
_updates_free_count(Eina_List *updates, unsigned int *count)
{
   if (count) *count = eina_list_count(updates);
   evas_render_updates_free(updates);
}

EFL_START_TEST(evas_norender_with_updates_keeps_damage)
{
   Double_Buffer *db = calloc(1, sizeof(Double_Buffer));
   unsigned int *ref_pixels = calloc(CANVAS_W * CANVAS_H, sizeof(int));
   Evas *e, *ref;
   Evas_Object *bg, *a, *b, *ref_a, *ref_b;
   unsigned int count;

   fail_if(!db || !ref_pixels);
   e = _canvas_new(db->pixels[0], db);
   ref = _canvas_new(ref_pixels, NULL);

   bg = _rect_add(e, 0, 0, C_BG);
   evas_object_resize(bg, CANVAS_W, CANVAS_H);
   bg = _rect_add(ref, 0, 0, C_BG);
   evas_object_resize(bg, CANVAS_W, CANVAS_H);
   a = _rect_add(e, 0, 0, C_BG);
   ref_a = _rect_add(ref, 0, 0, C_BG);
   b = _rect_add(e, 32, 32, C_BG);
   ref_b = _rect_add(ref, 32, 32, C_BG);

   _updates_free_count(evas_render_updates(e), &count);
   fail_if(count == 0);

   /* A changes and its update is only asked for, nothing is drawn. */
   evas_object_color_set(a, 0xff, 0, 0, 0xff);
   evas_norender_with_updates(e);

   /* B changes afterwards: the next render has to see it. */
   evas_object_color_set(b, 0, 0xff, 0, 0xff);
   _updates_free_count(evas_render_updates(e), &count);
   ck_assert_msg(count > 0, "the damage added after a norender was not reported");

   evas_object_color_set(ref_a, 0xff, 0, 0, 0xff);
   evas_object_color_set(ref_b, 0, 0xff, 0, 0xff);
   _updates_free_count(evas_render_updates(ref), NULL);

   fail_if(!db->last_drawn);
   ck_assert_uint_eq(db->last_drawn[(32 * CANVAS_W) + 32], C_B);
   ck_assert_uint_eq(db->last_drawn[(8 * CANVAS_W) + 8], C_A);
   ck_assert_int_eq(memcmp(db->last_drawn, ref_pixels,
                           CANVAS_W * CANVAS_H * sizeof(int)), 0);

   evas_free(e);
   evas_free(ref);
   free(db);
   free(ref_pixels);
}
EFL_END_TEST

void evas_test_render_engines(TCase *tc)
{
   tcase_add_test(tc, evas_render_engines);
   tcase_add_test(tc, evas_render_lookup);
   tcase_add_test(tc, evas_render_lookup_keeps_egl_platform);
   tcase_add_test(tc, evas_render_callbacks);
   tcase_add_test(tc, evas_norender_with_updates_keeps_damage);
}
