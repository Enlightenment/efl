#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#ifdef __GLIBC__
# include <malloc.h>
#endif

#include <Evas.h>
#include <Evas_Engine_Buffer.h>

#include "../../lib/evas/include/evas_common_private.h"
#include "../../lib/evas/include/evas_private.h"
#include "../../modules/evas/engines/software_generic/Evas_Engine_Software_Generic.h"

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

#define OUTPUT_W 64
#define OUTPUT_H 64

static Render_Output_Swap_Mode _swap_mode;
static Eina_Bool _decline_next_region;
static char _surface;

static Render_Output_Swap_Mode
_outbuf_swap_mode_get(Outbuf *ob EINA_UNUSED)
{
   return _swap_mode;
}

static void *
_outbuf_new_region_for_update(Outbuf *ob EINA_UNUSED, int x EINA_UNUSED, int y EINA_UNUSED,
                              int w EINA_UNUSED, int h EINA_UNUSED,
                              int *cx EINA_UNUSED, int *cy EINA_UNUSED,
                              int *cw EINA_UNUSED, int *ch EINA_UNUSED)
{
   if (_decline_next_region)
     {
        _decline_next_region = EINA_FALSE;
        return NULL;
     }
   return &_surface;
}

static Eina_Bool
_next_update_get(const Evas_Func *eng, Render_Output_Software_Generic *re)
{
   int x, y, w, h, cx, cy, cw, ch;

   return !!eng->output_redraws_next_update_get(NULL, re, &x, &y, &w, &h,
                                                &cx, &cy, &cw, &ch);
}

EFL_START_TEST(evas_render_output_skipped_update_does_not_eat_next)
{
   Render_Output_Swap_Mode modes[] = { MODE_FULL, MODE_COPY, MODE_DOUBLE };
   Render_Engine_Software_Generic engine = { 0 };
   Evas_Public_Data *evas;
   Evas *e;
   unsigned int i;

   e = evas_new();
   fail_if(!e);
   evas_output_method_set(e, evas_render_method_lookup("buffer"));
   evas = efl_data_scope_get(e, EVAS_CANVAS_CLASS);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(modes); i++)
     {
        Render_Output_Software_Generic re = { 0 };

        _swap_mode = modes[i];
        fail_if(!evas_render_engine_software_generic_init(&engine, &re, NULL,
                                                          _outbuf_swap_mode_get, NULL, NULL,
                                                          NULL, NULL,
                                                          _outbuf_new_region_for_update,
                                                          NULL, NULL, NULL, NULL, NULL,
                                                          NULL,
                                                          OUTPUT_W, OUTPUT_H));

        /* The engine declines to draw this frame. */
        evas_common_tilebuf_add_redraw(re.tb, 0, 0, 16, 16);
        _decline_next_region = EINA_TRUE;
        fail_if(_next_update_get(evas->engine.func, &re));

        /* The damage of the next frame must not be swallowed. */
        evas_common_tilebuf_add_redraw(re.tb, 0, 0, 16, 16);
        ck_assert_msg(_next_update_get(evas->engine.func, &re),
                      "swap mode %d: the frame after a declined one drew nothing",
                      modes[i]);

        evas_render_engine_software_generic_clean(&engine, &re);
     }

   evas_free(e);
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

#ifdef BUILD_ENGINE_GL_GENERIC
EFL_START_TEST(evas_render_engine_symbol_get)
{
   void *sym;

   ck_assert_int_ne(evas_render_method_lookup("gl_generic"), 0);

   sym = _evas_module_engine_symbol_get("gl_generic", "evas_gl_common_context_new");
   fail_if(!sym);

   fail_if(_evas_module_engine_symbol_get("gl_generic", "evas_gl_no_such_symbol"));
   fail_if(_evas_module_engine_symbol_get("no_such_engine", "evas_gl_common_context_new"));
}
EFL_END_TEST
#endif

static unsigned int legacy_rects, eo_rects, eo_calls;

static void
render_post_legacy(void *data EINA_UNUSED, Evas *e EINA_UNUSED, void *event_info)
{
   Evas_Event_Render_Post *post = event_info;

   ck_assert_ptr_ne(post, NULL);
   legacy_rects = eina_list_count(post->updated_area);
}

static void
render_post_eo(void *data EINA_UNUSED, const Efl_Event *ev)
{
   const Efl_Gfx_Event_Render_Post *post = ev->info;
   Eina_Rect *r;
   unsigned int i;

   ck_assert_ptr_ne(post, NULL);
   ck_assert_ptr_ne(post->updated_area, NULL);
   eo_calls++;
   eo_rects = 0;
   EINA_ACCESSOR_FOREACH(post->updated_area, i, r)
     {
        ck_assert_int_gt(r->w, 0);
        eo_rects++;
     }
}

/* Legacy callbacks get a list and Eo callbacks an accessor, over the same
 * rectangles, from one emission -- and a frame with no rectangles to report
 * still hands Eo an accessor, just an empty one. */
EFL_START_TEST(evas_render_post_payload)
{
   Evas_Object *rect;
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Engine_Info_Buffer *einfo;

   eo_calls = 0;
   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(evas);
   einfo->info.dest_buffer_row_bytes = 500 * sizeof(int);
   einfo->info.dest_buffer = malloc(einfo->info.dest_buffer_row_bytes * 500);
   ck_assert(evas_engine_info_set(evas, (Evas_Engine_Info *)einfo));
   evas_output_size_set(evas, 500, 500);
   evas_output_viewport_set(evas, 0, 0, 500, 500);

   rect = evas_object_rectangle_add(evas);
   evas_object_color_set(rect, 255, 0, 0, 255);
   evas_object_resize(rect, 100, 100);
   evas_object_show(rect);

   evas_event_callback_add(evas, EVAS_CALLBACK_RENDER_POST, render_post_legacy, NULL);
   efl_event_callback_add(evas, EFL_CANVAS_SCENE_EVENT_RENDER_POST, render_post_eo, NULL);

   evas_render_updates_free(evas_render_updates(evas));
   ck_assert_int_eq(eo_calls, 1);
   ck_assert_int_gt(eo_rects, 0);
   ck_assert_int_eq(eo_rects, legacy_rects);

   /* a render that keeps no update list still hands Eo an accessor, an
    * empty one, never NULL */
   evas_object_color_set(rect, 0, 255, 0, 255);
   evas_render(evas);
   ck_assert_int_eq(eo_calls, 2);
   ck_assert_int_eq(eo_rects, 0);
   ck_assert_int_eq(legacy_rects, 0);

   efl_event_callback_del(evas, EFL_CANVAS_SCENE_EVENT_RENDER_POST, render_post_eo, NULL);
   evas_event_callback_del(evas, EVAS_CALLBACK_RENDER_POST, render_post_legacy);
   free(einfo->info.dest_buffer);
   evas_free(evas);
}
EFL_END_TEST

/* The event is public API, so nothing stops an application emitting it with
 * the payload its type describes. The canvas hands its legacy callbacks a
 * second struct that follows that payload in its own emissions, and must not
 * go looking for one after a payload it did not build. */
EFL_START_TEST(evas_render_post_emitted_by_application)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Efl_Gfx_Event_Render_Post post = { NULL };
   Eina_Bool error = EINA_FALSE;
   Eina_Rect rect = EINA_RECT(0, 0, 10, 10);

   post.updated_area = eina_carray_length_ptr_accessor_new((void **)&rect, sizeof(rect), 1);
   legacy_rects = 0xdead;
   eo_calls = 0;
   evas_event_callback_add(evas, EVAS_CALLBACK_RENDER_POST, render_post_legacy, NULL);
   efl_event_callback_add(evas, EFL_CANVAS_SCENE_EVENT_RENDER_POST, render_post_eo, NULL);

   eina_log_print_cb_set(_efl_test_expect_error, &error);
   efl_event_callback_call(evas, EFL_CANVAS_SCENE_EVENT_RENDER_POST, &post);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   /* Eo listeners get the payload they were given, legacy ones are skipped
    * and the application is told why */
   ck_assert_int_eq(eo_calls, 1);
   ck_assert_int_eq(legacy_rects, 0xdead);
   ck_assert(error);

   eina_accessor_free(post.updated_area);
   efl_event_callback_del(evas, EFL_CANVAS_SCENE_EVENT_RENDER_POST, render_post_eo, NULL);
   evas_event_callback_del(evas, EVAS_CALLBACK_RENDER_POST, render_post_legacy);
   evas_free(evas);
}
EFL_END_TEST

/* A canvas that someone still holds when EFL shuts down is not deleted with
 * it, and its output stays behind. The engines are not dlclosed, so what they
 * keep across a shutdown must not point at memory that Eina frees. */
EFL_START_TEST(evas_render_buffer_canvas_alive_at_shutdown)
{
   static unsigned int dest[CANVAS_W * CANVAS_H];
   int ecore_evas_left, evas_left, eina_count, eina_left, evas_count, ecore_evas_count;
   Evas *e;

   e = _canvas_new(dest, NULL);
   fail_if(!e);
   /* Kept, and leaked on purpose: once its classes are gone with the
    * shutdown, it can not be released any more. */
   efl_ref(e);

#ifdef M_PERTURB
   /* What Eina frees is overwritten, so that a use of it is seen without
    * valgrind even when the test does not run in a process of its own. */
   mallopt(M_PERTURB, 0xa5);
#endif
   ecore_evas_left = ecore_evas_shutdown();
   evas_left = evas_shutdown();
   /* Nothing else holds Eina: its mempools are gone with the last shutdown. */
   eina_count = eina_init();
   eina_left = eina_shutdown();
   evas_count = evas_init();
   ecore_evas_count = ecore_evas_init();
#ifdef M_PERTURB
   mallopt(M_PERTURB, 0);
#endif
   ck_assert_int_eq(ecore_evas_left, 0);
   ck_assert_int_eq(evas_left, 0);
   ck_assert_int_eq(eina_count, 1);
   ck_assert_int_eq(eina_left, 0);
   ck_assert_int_eq(evas_count, 1);
   ck_assert_int_eq(ecore_evas_count, 1);

   e = _canvas_new(dest, NULL);
   evas_free(e);
}
EFL_END_TEST

#define CTX_THREADS 8
#define CTX_ROUNDS 100000
#define CTX_DRAIN 4096
#define CTX_SPARES 8
#define CTX_FILL (2 * CTX_DRAIN)
#define CTX_PROBE 64

static void *
_draw_context_churn(void *data EINA_UNUSED, Eina_Thread tid EINA_UNUSED)
{
   int i;

   for (i = 0; i < CTX_ROUNDS; i++)
     {
        RGBA_Draw_Context *dc = evas_common_draw_context_new();

        if (dc) evas_common_draw_context_free(dc);
     }
   return NULL;
}

/* Threads take and give back the few draw contexts kept as spares, then no
 * more than that may still be kept. */
EFL_START_TEST(evas_render_draw_context_spares)
{
   static RGBA_Draw_Context *dc[CTX_DRAIN];
   static void *filler[CTX_FILL];
   RGBA_Draw_Context *probe[CTX_PROBE];
   Eina_Thread threads[CTX_THREADS];
   int i, j, kept = 0;

   evas_common_init();
   for (i = 0; i < CTX_THREADS; i++)
     {
        ck_assert(eina_thread_create(&threads[i], EINA_THREAD_NORMAL, -1,
                                     _draw_context_churn, NULL));
     }
   for (i = 0; i < CTX_THREADS; i++)
     {
        eina_thread_join(threads[i]);
     }

   /* empties the spares, the contexts given back then fill them */
   for (i = 0; i < CTX_DRAIN; i++)
     {
        dc[i] = evas_common_draw_context_new();
     }
   for (i = 0; i < CTX_DRAIN; i++)
     {
        evas_common_draw_context_free(dc[i]);
     }
   /* takes back the memory of those not kept, so that only a kept one can be
    * handed out at its old address again */
   for (i = 0; i < CTX_FILL; i++)
     {
        filler[i] = malloc(sizeof(RGBA_Draw_Context));
     }
   for (i = 0; i < CTX_PROBE; i++)
     {
        probe[i] = evas_common_draw_context_new();
        for (j = 0; j < CTX_DRAIN; j++)
          {
             if (probe[i] == dc[j]) kept++;
          }
     }
   ck_assert_int_eq(kept, CTX_SPARES);

   for (i = 0; i < CTX_PROBE; i++)
     {
        evas_common_draw_context_free(probe[i]);
     }
   for (i = 0; i < CTX_FILL; i++)
     {
        free(filler[i]);
     }
   evas_common_shutdown();
}
EFL_END_TEST

void evas_test_render_engines(TCase *tc)
{
   tcase_add_test(tc, evas_render_engines);
   tcase_add_test(tc, evas_render_draw_context_spares);
   tcase_add_test(tc, evas_render_output_skipped_update_does_not_eat_next);
   tcase_add_test(tc, evas_render_lookup);
   tcase_add_test(tc, evas_render_lookup_keeps_egl_platform);
   tcase_add_test(tc, evas_render_callbacks);
   tcase_add_test(tc, evas_norender_with_updates_keeps_damage);
#ifdef BUILD_ENGINE_GL_GENERIC
   tcase_add_test(tc, evas_render_engine_symbol_get);
#endif
   tcase_add_test(tc, evas_render_post_payload);
   tcase_add_test(tc, evas_render_post_emitted_by_application);
   tcase_add_test(tc, evas_render_buffer_canvas_alive_at_shutdown);
}
