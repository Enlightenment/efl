#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Ecore_Input_Evas.h>
#include <Efl_Core.h>

#include "ecore_private.h"
#include "ecore_evas_private.h"

#include <limits.h>
#include <stdint.h>
#include <string.h>

#include "ecore_suite.h"

#define WINDOW_HEIGHT 200
#define WINDOW_WIDTH 200

EFL_START_TEST(ecore_test_ecore_evas_associate)
{
   Ecore_Evas *ee;
   Evas *canvas;
   Evas_Object *bg;
   int ret;

   ret = ecore_evas_init();
   fail_if(ret == 0);

   ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(ee == NULL);

   canvas = ecore_evas_get(ee);
   fail_if(ecore_evas_ecore_evas_get(canvas) != ee);

   bg = evas_object_rectangle_add(canvas);
   ret = ecore_evas_object_associate(ee, bg, ECORE_EVAS_OBJECT_ASSOCIATE_BASE);
   fail_if(ret == 0);

   ecore_evas_free(ee);

   ret = ecore_evas_shutdown();
   fail_if(ret != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_cocoa)
{
   int ret;
   Ecore_Evas *ee;
   Ecore_Cocoa_Window *win;

   ret = ecore_evas_init();
   fail_if(ret != 1);

   ret = ecore_evas_engine_type_supported_get(ECORE_EVAS_ENGINE_OPENGL_COCOA);
   if (ret == EINA_TRUE)
     {
        /* Engine supported. Shall not fail... */
        ee = ecore_evas_cocoa_new(NULL, 0, 0, WINDOW_WIDTH, WINDOW_HEIGHT);
        fail_if(ee == NULL);
        win = ecore_evas_cocoa_window_get(ee);
        fail_if(win == NULL);
     }
   else
     {
        /* Engine not supported. Shall not succeed... */
        ee = ecore_evas_cocoa_new(NULL, 0, 0, WINDOW_WIDTH, WINDOW_HEIGHT);
        fail_if(ee != NULL);
        win = ecore_evas_cocoa_window_get(ee);
        fail_if(win != NULL);
     }

   ecore_evas_free(ee);

   ret = ecore_evas_shutdown();
   fail_if(ret != 0);
}
EFL_END_TEST

static Eina_Value
_verify_and_exit(void *data, const Eina_Value value, const Eina_Future *dead_future EINA_UNUSED)
{
   ck_assert_ptr_eq(eina_value_type_get(&value), EINA_VALUE_TYPE_CONTENT);
   Eina_Content *content = eina_value_to_content(&value);
   Eina_Content *reference = data;

   ck_assert_int_eq(eina_content_data_get(content).len, eina_content_data_get(reference).len);
   ck_assert_str_eq(eina_content_data_get(content).mem, eina_content_data_get(reference).mem);
   ck_assert_str_eq(eina_content_type_get(content), eina_content_type_get(reference));
   eina_content_free(content);

   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));

   return EINA_VALUE_EMPTY;
}

EFL_START_TEST(ecore_test_ecore_evas_fallback_selection)
{
   Ecore_Evas *ee;
   ecore_evas_init();

   ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(ee == NULL);

   for (int i = 0; i < ECORE_EVAS_SELECTION_BUFFER_LAST; ++i)
     {
        ck_assert_int_eq(ecore_evas_selection_exists(ee, 0, i), EINA_FALSE);
     }
   Eina_Content *content = eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL("asdf"), "text/plain");
   Eina_Content *ref = eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL("asdf"), "text/plain");
   ecore_evas_selection_set(ee, 0, ECORE_EVAS_SELECTION_BUFFER_SELECTION_BUFFER, content);

   const char *types[] = {eina_stringshare_add("text/plain")};

   Eina_Future *f = ecore_evas_selection_get(ee, 0, ECORE_EVAS_SELECTION_BUFFER_SELECTION_BUFFER, EINA_C_ARRAY_ITERATOR_NEW(types));
   ck_assert_ptr_ne(f, NULL);
   eina_future_then(f, _verify_and_exit, ref);
   efl_task_run(efl_main_loop_get());
   ecore_evas_shutdown();
}
EFL_END_TEST

static Eina_Value
_no_matching_type_and_exit(void *data, const Eina_Value value, const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Bool *failed = data;
   Eina_Error err = 0;

   ck_assert_ptr_eq(eina_value_type_get(&value), EINA_VALUE_TYPE_ERROR);
   eina_value_error_get(&value, &err);
   ck_assert_int_eq(err, ecore_evas_no_matching_type);
   *failed = EINA_TRUE;

   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));

   return EINA_VALUE_EMPTY;
}

// A selection nobody set, or set to none of the types asked for, is an error
// the future delivers: neither a value of another type nor no future at all.
EFL_START_TEST(ecore_test_ecore_evas_fallback_selection_no_match)
{
   const char *plain[] = {"text/plain"};
   const char *png[] = {"image/png"};
   Eina_Bool failed = EINA_FALSE;
   Ecore_Evas *ee;
   Eina_Future *f;

   ecore_evas_init();

   ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(ee == NULL);

   f = ecore_evas_selection_get(ee, 0, ECORE_EVAS_SELECTION_BUFFER_COPY_AND_PASTE_BUFFER, EINA_C_ARRAY_ITERATOR_NEW(plain));
   ck_assert_ptr_ne(f, NULL);
   eina_future_then(f, _no_matching_type_and_exit, &failed);
   efl_task_run(efl_main_loop_get());
   ck_assert_int_eq(failed, EINA_TRUE);

   ecore_evas_selection_set(ee, 0, ECORE_EVAS_SELECTION_BUFFER_COPY_AND_PASTE_BUFFER,
                            eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL("asdf"), "text/plain"));

   failed = EINA_FALSE;
   f = ecore_evas_selection_get(ee, 0, ECORE_EVAS_SELECTION_BUFFER_COPY_AND_PASTE_BUFFER, EINA_C_ARRAY_ITERATOR_NEW(png));
   ck_assert_ptr_ne(f, NULL);
   eina_future_then(f, _no_matching_type_and_exit, &failed);
   efl_task_run(efl_main_loop_get());
   ck_assert_int_eq(failed, EINA_TRUE);

   ecore_evas_free(ee);
   ecore_evas_shutdown();
}
EFL_END_TEST

static Eina_Content *
_shout_converter(Eina_Content *from, const char *to_type)
{
   return eina_content_new(eina_content_data_get(from), to_type);
}

static Eina_Value
_type_and_exit(void *data, const Eina_Value value, const Eina_Future *dead_future EINA_UNUSED)
{
   const char **type = data;

   if (eina_value_type_get(&value) == EINA_VALUE_TYPE_CONTENT)
     {
        Eina_Content *content = eina_value_to_content(&value);

        *type = eina_stringshare_add(eina_content_type_get(content));
        eina_content_free(content);
     }
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));

   return EINA_VALUE_EMPTY;
}

// Asking for a selection leaves the types it is offered in alone: the types
// not asked for used to lose a reference at each request, until the type a
// conversion leads to was gone and could no longer be asked for.
EFL_START_TEST(ecore_test_ecore_evas_fallback_selection_types_kept)
{
   const char *whisper[] = {"application/x-ecore-test-whisper"};
   const char *shout[] = {"application/x-ecore-test-shout"};
   const char *got = NULL;
   Eina_Bool abort_on_critical;
   int abort_level;
   Ecore_Evas *ee;
   int i;

   ecore_evas_init();
   /* Giving up a string that is already gone is logged, not returned. */
   abort_on_critical = eina_log_abort_on_critical_get();
   abort_level = eina_log_abort_on_critical_level_get();
   eina_log_abort_on_critical_level_set(EINA_LOG_LEVEL_CRITICAL);
   eina_log_abort_on_critical_set(EINA_TRUE);
   eina_content_converter_conversion_register(whisper[0], shout[0], _shout_converter);

   ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(ee == NULL);
   ecore_evas_selection_set(ee, 0, ECORE_EVAS_SELECTION_BUFFER_COPY_AND_PASTE_BUFFER,
                            eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL("asdf"), whisper[0]));

   for (i = 0; i < 4; i++)
     {
        got = NULL;
        eina_future_then(ecore_evas_selection_get(ee, 0, ECORE_EVAS_SELECTION_BUFFER_COPY_AND_PASTE_BUFFER,
                                                  EINA_C_ARRAY_ITERATOR_NEW(whisper)),
                         _type_and_exit, &got);
        efl_task_run(efl_main_loop_get());
        ck_assert_str_eq(got, whisper[0]);
        eina_stringshare_del(got);
     }

   got = NULL;
   eina_future_then(ecore_evas_selection_get(ee, 0, ECORE_EVAS_SELECTION_BUFFER_COPY_AND_PASTE_BUFFER,
                                             EINA_C_ARRAY_ITERATOR_NEW(shout)),
                    _type_and_exit, &got);
   efl_task_run(efl_main_loop_get());
   ck_assert_str_eq(got, shout[0]);
   eina_stringshare_del(got);

   eina_log_abort_on_critical_set(abort_on_critical);
   eina_log_abort_on_critical_level_set(abort_level);
   ecore_evas_free(ee);
   ecore_evas_shutdown();
}
EFL_END_TEST

// Resizing a buffer canvas while an asynchronous render is in flight must not
// free the output buffer the draw thread is still writing to.
EFL_START_TEST(ecore_test_ecore_evas_buffer_resize_async)
{
   Ecore_Evas *ee;
   Evas *canvas;
   int i, j;

   fail_if(ecore_evas_init() == 0);

   ee = ecore_evas_buffer_new(400, 400);
   fail_if(ee == NULL);
   ecore_evas_show(ee);
   canvas = ecore_evas_get(ee);

   for (j = 0; j < 16; j++)
     {
        Evas_Object *r = evas_object_rectangle_add(canvas);

        evas_object_color_set(r, 20 * j, 255 - 10 * j, 128, 255);
        evas_object_move(r, j * 4, j * 4);
        evas_object_resize(r, 400, 400);
        evas_object_show(r);
     }

   for (i = 0; i < 20; i++)
     {
        int s = 400 + ((i & 1) ? 37 : 0);

        // Queue an asynchronous render, then resize before it completes.
        ecore_evas_render(ee);
        ecore_evas_resize(ee, s, s);
        ecore_evas_render_wait(ee);
        ecore_main_loop_iterate();
     }

   ecore_evas_free(ee);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* No backend that runs headless has animator functions of its own, which
 * the choice of the source of the animators is about: a buffer canvas that
 * is given some stands for one, a window system canvas that supplies the
 * source or one that ticks its own window only. */
typedef struct
{
   Ecore_Evas *ee;
   Ecore_Evas_Engine_Func func;
} Fake_Canvas;

static void
_fake_animator_function(Ecore_Evas *ee EINA_UNUSED)
{
}

static void
_fake_animator_cb(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
}

static void
_fake_canvas_new(Fake_Canvas *fake, Eina_Bool local)
{
   fake->ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(fake->ee == NULL);

   fake->func = *fake->ee->engine.func;
   fake->func.fn_animator_register = _fake_animator_function;
   fake->func.fn_animator_unregister = _fake_animator_function;
   fake->ee->engine.func = &fake->func;
   fake->ee->animator_tick_local = local;

   /* Something animates on it, which is what makes freeing it look at the
    * source again */
   efl_event_callback_add(ecore_evas_get(fake->ee),
                          EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK,
                          _fake_animator_cb, NULL);
}

// The source that this made custom is given back when the last canvas that
// has a say in it goes, whatever the ones that tick themselves only do.
EFL_START_TEST(ecore_test_ecore_evas_tick_source_given_back)
{
   Fake_Canvas local, other, source;

   fail_if(ecore_evas_init() == 0);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);

   _fake_canvas_new(&local, EINA_TRUE);
   _fake_canvas_new(&other, EINA_FALSE);
   _fake_canvas_new(&source, EINA_FALSE);

   // The canvas that goes sees to it that the source is looked for again:
   // another canvas supplies it, and the one that ticks itself does not
   // matter.
   ecore_evas_free(other.ee);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);

   ecore_evas_free(source.ee);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);

   ecore_evas_free(local.ee);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);

   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

// What the application chose is not given back, nor taken, by canvases that
// tick themselves only.
EFL_START_TEST(ecore_test_ecore_evas_tick_source_application_kept)
{
   Fake_Canvas local, other;

   fail_if(ecore_evas_init() == 0);

   _fake_canvas_new(&local, EINA_TRUE);
   _fake_canvas_new(&other, EINA_TRUE);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);

   ecore_evas_free(other.ee);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);
   ecore_evas_free(local.ee);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   fail_if(ecore_evas_shutdown() != 0);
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

// A source that the application chose, with ticks of its own, is not
// touched by a canvas that ticks itself only going, whatever other canvas
// is there: it has no say, so its going cannot change what is found.
EFL_START_TEST(ecore_test_ecore_evas_tick_source_local_freed)
{
   Fake_Canvas local;
   Ecore_Evas *buffer;
   Ecore_Animator *animator;

   fail_if(ecore_evas_init() == 0);

   _fake_canvas_new(&local, EINA_TRUE);
   buffer = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(buffer == NULL);

   _custom_ticks_begun = 0;
   ecore_animator_custom_source_tick_begin_callback_set(_custom_tick_begin, NULL);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);

   ecore_evas_free(local.ee);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_CUSTOM);

   // Its ticks are still the application's
   animator = ecore_animator_add(_custom_animator_cb, NULL);
   ck_assert_uint_eq(_custom_ticks_begun, 1);
   ecore_animator_del(animator);

   ecore_evas_free(buffer);
   ecore_animator_custom_source_tick_begin_callback_set(NULL, NULL);
   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

// A canvas with nothing of its own to tick with still needs the timer, over
// what the application chose, as before.
EFL_START_TEST(ecore_test_ecore_evas_tick_source_timer_forced)
{
   Ecore_Evas *ee;

   fail_if(ecore_evas_init() == 0);

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_CUSTOM);
   ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(ee == NULL);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);

   ecore_evas_free(ee);
   ck_assert_int_eq(ecore_animator_source_get(), ECORE_ANIMATOR_SOURCE_TIMER);

   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* A canvas finished by its engine is registered for input again by the
 * consumers written for ecore_evas_buffer_new(). Doing it again must leave
 * one callback on the Evas and one window entry. The extra callbacks are
 * dropped one by one when the canvas is freed, which leaves some behind
 * with the freed canvas as their data: they are not run when the Evas goes
 * with the canvas, but can be when it goes first, as events are emitted
 * from the newest callback and removed from the oldest. */
EFL_START_TEST(ecore_test_ecore_evas_input_register_twice_callback)
{
   Ecore_Evas *ee;
   Evas *evas;
   unsigned int callbacks;

   fail_if(ecore_evas_init() == 0);

   ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(ee == NULL);
   evas = ecore_evas_get(ee);
   callbacks = efl_event_callback_count(evas, EFL_EVENT_INVALIDATE);

   ecore_evas_input_event_register(ee);
   ecore_evas_input_event_register(ee);
   ck_assert_uint_eq(efl_event_callback_count(evas, EFL_EVENT_INVALIDATE), callbacks);

   efl_ref(evas);
   ecore_evas_free(ee);
   ck_assert_uint_eq(efl_event_callback_count(evas, EFL_EVENT_INVALIDATE), callbacks - 1);
   efl_unref(evas);

   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_input_register_twice_window)
{
   Ecore_Evas *ee;
   Ecore_Window window;

   fail_if(ecore_evas_init() == 0);
   /* The table of windows goes with the last canvas otherwise */
   ecore_event_evas_init();

   ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(ee == NULL);
   window = ecore_evas_window_get(ee);
   ck_assert_ptr_eq(ecore_event_window_match(window), ee);

   ecore_evas_input_event_register(ee);
   ecore_evas_input_event_register(ee);
   ecore_evas_free(ee);
   ck_assert_ptr_null(ecore_event_window_match(window));

   ecore_event_evas_shutdown();
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_input_unregister_then_register)
{
   Ecore_Evas *ee;
   Ecore_Window window;

   fail_if(ecore_evas_init() == 0);
   ecore_event_evas_init();

   ee = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(ee == NULL);
   window = ecore_evas_window_get(ee);

   ecore_evas_input_event_unregister(ee);
   ck_assert_ptr_null(ecore_event_window_match(window));
   ecore_evas_input_event_register(ee);
   ck_assert_ptr_eq(ecore_event_window_match(window), ee);

   ecore_evas_free(ee);
   ck_assert_ptr_null(ecore_event_window_match(window));

   ecore_event_evas_shutdown();
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* Buffer, image and extn canvases all have the window 0, and freeing a canvas
 * that never registered must not remove the entry of one that did. */
static void
_unregistered_image_free_keeps_registered(Eina_Bool image_first)
{
   Ecore_Evas *registered, *target;
   Evas_Object *image = NULL;

   fail_if(ecore_evas_init() == 0);
   ecore_event_evas_init();

   target = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(target == NULL);
   ecore_evas_input_event_unregister(target);
   if (image_first)
     {
        image = ecore_evas_object_image_new(target);
        fail_if(image == NULL);
     }
   registered = ecore_evas_buffer_new(WINDOW_WIDTH, WINDOW_HEIGHT);
   fail_if(registered == NULL);
   if (!image_first)
     {
        image = ecore_evas_object_image_new(target);
        fail_if(image == NULL);
     }
   ck_assert_ptr_eq(ecore_event_window_match(0), registered);

   evas_object_del(image);
   ck_assert_ptr_eq(ecore_event_window_match(0), registered);

   ecore_evas_free(registered);
   ecore_evas_free(target);
   ecore_event_evas_shutdown();
   fail_if(ecore_evas_shutdown() != 0);
}

EFL_START_TEST(ecore_test_ecore_evas_input_unregister_unregistered)
{
   _unregistered_image_free_keeps_registered(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_input_unregister_unregistered_first)
{
   _unregistered_image_free_keeps_registered(EINA_TRUE);
}
EFL_END_TEST

/* ecore_evas_buffer_render_into() */

#define INTO_W 320
#define INTO_H 240
#define INTO_FILL 0x11223344u
#define INTO_GUARD 0xaabbccddu
#define INTO_TILE_MARGIN 16

typedef struct
{
   Ecore_Evas *ee;
   Evas_Object *mover;
   Eina_Rectangle at;
   int steps;
} Into_Scene;

typedef struct
{
   uint32_t *pixels;
   int stride;
} Into_Block;

static const int _into_positions[][2] =
{
   { 20, 20 }, { 250, 170 }, { 100, 100 }, { 30, 180 },
   { 220, 30 }, { 150, 60 }, { 60, 120 }
};

static Into_Scene *
_into_scene_new(Eina_Bool alpha)
{
   Into_Scene *sc = calloc(1, sizeof(Into_Scene));
   Evas *e;
   Evas_Object *o;

   ck_assert(sc != NULL);
   sc->ee = ecore_evas_buffer_new(INTO_W, INTO_H);
   ck_assert(sc->ee != NULL);
   if (alpha) ecore_evas_alpha_set(sc->ee, EINA_TRUE);
   e = ecore_evas_get(sc->ee);

   if (!alpha)
     {
        o = evas_object_rectangle_add(e);
        evas_object_color_set(o, 30, 60, 90, 255);
        evas_object_resize(o, INTO_W, INTO_H);
        evas_object_show(o);
     }

   o = evas_object_rectangle_add(e);
   if (alpha) evas_object_color_set(o, 0, 100, 0, 100);
   else evas_object_color_set(o, 200, 180, 20, 255);
   evas_object_move(o, 200, 20);
   evas_object_resize(o, 60, 40);
   evas_object_show(o);

   o = evas_object_rectangle_add(e);
   if (alpha) evas_object_color_set(o, 128, 0, 0, 128);
   else evas_object_color_set(o, 250, 10, 10, 255);
   evas_object_resize(o, 40, 40);
   evas_object_show(o);
   sc->mover = o;
   EINA_RECTANGLE_SET(&sc->at, 0, 0, 40, 40);
   return sc;
}

static void
_into_scene_free(Into_Scene *sc)
{
   ecore_evas_free(sc->ee);
   free(sc);
}

/* Moves the mover to its place for the step, and tells the two rectangles of
 * the canvas that changed. */
static void
_into_scene_step(Into_Scene *sc, int step, Eina_Rectangle changed[2])
{
   int n = sizeof(_into_positions) / sizeof(_into_positions[0]);
   int x = _into_positions[step % n][0];
   int y = _into_positions[step % n][1];

   changed[0] = sc->at;
   EINA_RECTANGLE_SET(&changed[1], x, y, 40, 40);
   evas_object_move(sc->mover, x, y);
   sc->at = changed[1];
   sc->steps++;
}

static const uint32_t *
_into_ref(Into_Scene *sc)
{
   return ecore_evas_buffer_pixels_get(sc->ee);
}

static Into_Block
_into_block_new(int extra_stride_bytes, uint32_t fill)
{
   Into_Block b;
   int i;

   b.stride = INTO_W * 4 + extra_stride_bytes;
   b.pixels = malloc((size_t)b.stride * INTO_H);
   ck_assert(b.pixels != NULL);
   if (extra_stride_bytes)
     {
        memset(b.pixels, 0xa5, (size_t)b.stride * INTO_H);
        return b;
     }
   for (i = 0; i < INTO_W * INTO_H; i++) b.pixels[i] = fill;
   return b;
}

static uint32_t *
_into_row(const Into_Block *b, int y)
{
   return (uint32_t *)((char *)b->pixels + (size_t)y * b->stride);
}

/* Distance, in the Chebyshev sense, from a pixel to a rectangle. */
static int
_into_distance(int x, int y, const Eina_Rectangle *r)
{
   int dx = 0, dy = 0;

   if (x < r->x) dx = r->x - x;
   else if (x >= r->x + r->w) dx = x - (r->x + r->w - 1);
   if (y < r->y) dy = r->y - y;
   else if (y >= r->y + r->h) dy = y - (r->y + r->h - 1);
   return (dx > dy) ? dx : dy;
}

/* Pixels of the block that differ from the expected, all of them. */
static int
_into_mismatches(const Into_Block *b, const uint32_t *expected)
{
   int x, y, n = 0;

   for (y = 0; y < INTO_H; y++)
     for (x = 0; x < INTO_W; x++)
       if (_into_row(b, y)[x] != expected[y * INTO_W + x]) n++;
   return n;
}

/* Pixels in the rectangle that differ from the canvas. */
static int
_into_mismatches_in(const Into_Block *b, const uint32_t *expected, const Eina_Rectangle *r)
{
   int x, y, n = 0;

   for (y = r->y; y < r->y + r->h; y++)
     for (x = r->x; x < r->x + r->w; x++)
       if (_into_row(b, y)[x] != expected[y * INTO_W + x]) n++;
   return n;
}

/* Pixels that are not the fill although they are farther from every
 * rectangle than the grain of the render. */
static int
_into_touched_far(const Into_Block *b, const Eina_Rectangle *rects, int count)
{
   int x, y, i, n = 0;

   for (y = 0; y < INTO_H; y++)
     for (x = 0; x < INTO_W; x++)
       {
          Eina_Bool is_far = EINA_TRUE;

          for (i = 0; i < count; i++)
            if (_into_distance(x, y, &rects[i]) <= INTO_TILE_MARGIN) is_far = EINA_FALSE;
          if (is_far && (_into_row(b, y)[x] != INTO_FILL)) n++;
       }
   return n;
}

static void
_into_whole(Eina_Rectangle *r)
{
   EINA_RECTANGLE_SET(r, 0, 0, INTO_W, INTO_H);
}

EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_whole)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle whole, changed[2];

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 3, changed);
   _into_scene_step(ref, 3, changed);

   b = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_changed_only)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle whole, changed[2], guard;
   uint32_t *expected;
   int x, y;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 0, changed);
   _into_scene_step(ref, 0, changed);

   b = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   _into_ref(ref);

   /* The mover goes from (20, 20) to (250, 170); a pattern far from both */
   EINA_RECTANGLE_SET(&guard, 110, 90, 24, 24);
   for (y = guard.y; y < guard.y + guard.h; y++)
     for (x = guard.x; x < guard.x + guard.w; x++)
       _into_row(&b, y)[x] = INTO_GUARD;

   _into_scene_step(sc, 1, changed);
   _into_scene_step(ref, 1, changed);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, NULL, 0));

   expected = malloc(INTO_W * INTO_H * sizeof(uint32_t));
   ck_assert(expected != NULL);
   memcpy(expected, _into_ref(ref), INTO_W * INTO_H * sizeof(uint32_t));
   for (y = guard.y; y < guard.y + guard.h; y++)
     for (x = guard.x; x < guard.x + guard.w; x++)
       expected[y * INTO_W + x] = INTO_GUARD;
   ck_assert_int_eq(_into_mismatches(&b, expected), 0);

   free(expected);
   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_stale)
{
   Into_Scene *sc, *ref;
   Into_Block a, b;
   Eina_Rectangle whole, changed[2], stale;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 2, changed);
   _into_scene_step(ref, 2, changed);

   a = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, a.pixels, a.stride, &whole, 1));

   /* Nothing changed since: only what is stale is drawn */
   b = _into_block_new(0, INTO_FILL);
   EINA_RECTANGLE_SET(&stale, 90, 90, 80, 60);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &stale, 1));
   ck_assert_int_eq(_into_mismatches_in(&b, _into_ref(ref), &stale), 0);
   ck_assert_int_eq(_into_touched_far(&b, &stale, 1), 0);

   free(a.pixels);
   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_stale_clipped)
{
   Into_Scene *sc, *ref;
   Into_Block a, b;
   Eina_Rectangle whole, changed[2], stale[5], inside;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 0, changed);
   _into_scene_step(ref, 0, changed);

   a = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, a.pixels, a.stride, &whole, 1));

   /* Past the top left, wholly outside past the int range, empty, negative
    * size, and past the bottom right in 64 bits */
   EINA_RECTANGLE_SET(&stale[0], -50, -50, 100, 100);
   EINA_RECTANGLE_SET(&stale[1], INT_MAX - 5, 0, 100, 10);
   EINA_RECTANGLE_SET(&stale[2], 5, 5, 0, 0);
   EINA_RECTANGLE_SET(&stale[3], 5, 5, -3, 10);
   EINA_RECTANGLE_SET(&stale[4], INT_MAX - 100, 200, INT_MAX, INT_MAX);
   b = _into_block_new(0, INTO_FILL);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, stale, 5));

   EINA_RECTANGLE_SET(&inside, 0, 0, 50, 50);
   ck_assert_int_eq(_into_mismatches_in(&b, _into_ref(ref), &inside), 0);
   /* Nothing else is stale: the corner that ends past the canvas is cut to
    * nothing, as it starts beyond it */
   stale[1] = inside;
   ck_assert_int_eq(_into_touched_far(&b, stale + 1, 1), 0);

   free(a.pixels);
   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_stride)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle whole, changed[2];
   int x, y;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 4, changed);
   _into_scene_step(ref, 4, changed);

   b = _into_block_new(16, 0);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);
   for (y = 0; y < INTO_H; y++)
     for (x = INTO_W * 4; x < b.stride; x++)
       ck_assert_int_eq(((unsigned char *)_into_row(&b, y))[x], 0xa5);

   /* And one step later, with only what changed */
   _into_scene_step(sc, 5, changed);
   _into_scene_step(ref, 5, changed);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, NULL, 0));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);
   for (y = 0; y < INTO_H; y++)
     for (x = INTO_W * 4; x < b.stride; x++)
       ck_assert_int_eq(((unsigned char *)_into_row(&b, y))[x], 0xa5);

   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_three_buffers)
{
   Into_Scene *sc, *ref;
   Into_Block blocks[3];
   Eina_Rectangle whole, changed[8][2];
   int step, i;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   for (i = 0; i < 3; i++) blocks[i] = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);

   for (step = 0; step < 6; step++)
     {
        Eina_Rectangle stale[4];
        Into_Block *b = &blocks[step % 3];
        int count = 0;

        _into_scene_step(sc, step, changed[step]);
        _into_scene_step(ref, step, changed[step]);
        if (step < 3)
          {
             /* Never drawn in */
             stale[count++] = whole;
          }
        else
          {
             /* What the two renders since this block's last turn changed */
             stale[count++] = changed[step - 2][0];
             stale[count++] = changed[step - 2][1];
             stale[count++] = changed[step - 1][0];
             stale[count++] = changed[step - 1][1];
          }
        ck_assert(ecore_evas_buffer_render_into(sc->ee, b->pixels, b->stride, stale, count));
        ck_assert_int_eq(_into_mismatches(b, _into_ref(ref)), 0);
     }

   for (i = 0; i < 3; i++) free(blocks[i].pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_alpha)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle whole, changed[2];

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_TRUE);
   ref = _into_scene_new(EINA_TRUE);
   _into_scene_step(sc, 0, changed);
   _into_scene_step(ref, 0, changed);

   /* What the memory held is not what shows through the object */
   b = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   /* Again over a block that is not yet transparent, rows with no padding */
   free(b.pixels);
   b = _into_block_new(0, INTO_FILL);
   _into_scene_step(sc, 1, changed);
   _into_scene_step(ref, 1, changed);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   free(b.pixels);
   b = _into_block_new(16, 0);
   _into_scene_step(sc, 2, changed);
   _into_scene_step(ref, 2, changed);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_bad)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle whole, changed[2];
   Evas_Object *image;
   Ecore_Evas *image_ee, *other;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 0, changed);
   _into_scene_step(ref, 0, changed);
   b = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   _into_ref(ref);

   _into_scene_step(sc, 1, changed);
   _into_scene_step(ref, 1, changed);

   ck_assert(!ecore_evas_buffer_render_into(sc->ee, NULL, b.stride, NULL, 0));
   ck_assert(!ecore_evas_buffer_render_into(sc->ee, b.pixels, INTO_W * 4 - 4, NULL, 0));
   ck_assert(!ecore_evas_buffer_render_into(sc->ee, b.pixels, INTO_W * 4 + 2, NULL, 0));
   ck_assert(!ecore_evas_buffer_render_into(sc->ee, (char *)b.pixels + 2, b.stride, NULL, 0));
   ck_assert(!ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, NULL, 1));
   ck_assert(!ecore_evas_buffer_render_into(NULL, b.pixels, b.stride, NULL, 0));

   /* Rows that an int cannot count are refused, whatever the memory is */
   ck_assert(!ecore_evas_buffer_render_into(sc->ee, b.pixels,
                                            (INT_MAX / INTO_H / 4 + 1) * 4, NULL, 0));

   /* A canvas that is the image of another is not one it can render */
   image = ecore_evas_object_image_new(sc->ee);
   ck_assert(image != NULL);
   image_ee = ecore_evas_object_ecore_evas_get(image);
   ck_assert(image_ee != NULL);
   ck_assert(!ecore_evas_buffer_render_into(image_ee, b.pixels, b.stride, NULL, 0));

   /* Nor is a canvas of another engine, with the buffer engine under it */
   other = ecore_evas_extn_socket_new(INTO_W, INTO_H);
   if (other)
     {
        ck_assert(!ecore_evas_buffer_render_into(other, b.pixels, b.stride, NULL, 0));
        ecore_evas_free(other);
     }

   /* Refused, so the changes are still there for a call that is right */
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)) > 0, 1);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, NULL, 0));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* The canvas keeps its own buffer, and what it knows of it: a render into
 * memory of the caller does not draw there, and the canvas's own render that
 * follows draws what it is told is stale. */
EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_own_buffer_kept)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle whole, changed[2];
   const uint32_t *own;
   uint32_t *snapshot;
   int i;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 0, changed);
   _into_scene_step(ref, 0, changed);

   own = _into_ref(sc);
   snapshot = malloc(INTO_W * INTO_H * sizeof(uint32_t));
   ck_assert(snapshot != NULL);
   memcpy(snapshot, own, INTO_W * INTO_H * sizeof(uint32_t));
   _into_ref(ref);

   _into_scene_step(sc, 1, changed);
   _into_scene_step(ref, 1, changed);
   b = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);
   ck_assert_int_eq(memcmp(own, snapshot, INTO_W * INTO_H * sizeof(uint32_t)), 0);

   /* The own render takes what it is told the other render took */
   for (i = 0; i < 2; i++)
     evas_damage_rectangle_add(ecore_evas_get(sc->ee), changed[i].x, changed[i].y,
                               changed[i].w, changed[i].h);
   own = _into_ref(sc);
   ck_assert_int_eq(memcmp(own, _into_ref(ref), INTO_W * INTO_H * sizeof(uint32_t)), 0);

   free(snapshot);
   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* A canvas that was never rendered has its own first render whole, whatever
 * went to the caller before. */
EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_first)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle changed[2];

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 0, changed);
   _into_scene_step(ref, 0, changed);

   b = _into_block_new(0, INTO_FILL);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, NULL, 0));
   _into_scene_step(sc, 1, changed);
   _into_scene_step(ref, 1, changed);
   ck_assert_int_eq(memcmp(_into_ref(sc), _into_ref(ref), INTO_W * INTO_H * sizeof(uint32_t)), 0);

   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

typedef struct
{
   Ecore_Evas *target;
   Into_Block *block;
   Eina_Bool result;
   int calls;
} Into_Hook;

static void
_into_hook_cb(void *data, Evas *e EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Into_Hook *hook = data;

   hook->calls++;
   hook->result = ecore_evas_buffer_render_into(hook->target, hook->block->pixels,
                                                hook->block->stride, NULL, 0);
}

/* From a callback of the canvas's own render: refused, nothing drawn, and the
 * render that was under way is as it would have been. */
EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_refused_in_render)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle whole, changed[2];
   Into_Hook pre = { 0 }, post = { 0 };
   Evas *e;
   int i;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   b = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   e = ecore_evas_get(sc->ee);

   pre.target = post.target = sc->ee;
   pre.block = post.block = &b;
   pre.result = post.result = EINA_TRUE;
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_PRE, _into_hook_cb, &pre);
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, _into_hook_cb, &post);

   /* The canvas's own render, which may be an asynchronous one */
   _into_scene_step(sc, 0, changed);
   _into_scene_step(ref, 0, changed);
   ck_assert_int_eq(memcmp(_into_ref(sc), _into_ref(ref), INTO_W * INTO_H * sizeof(uint32_t)), 0);
   ck_assert_int_ge(pre.calls, 1);
   ck_assert_int_ge(post.calls, 1);
   ck_assert(!pre.result);
   ck_assert(!post.result);
   for (i = 0; i < INTO_W * INTO_H; i++)
     ck_assert_int_eq(b.pixels[i], INTO_FILL);

   evas_event_callback_del_full(e, EVAS_CALLBACK_RENDER_PRE, _into_hook_cb, &pre);
   evas_event_callback_del_full(e, EVAS_CALLBACK_RENDER_POST, _into_hook_cb, &post);

   /* And the same from the render into: not the render of an other call */
   pre.calls = post.calls = 0;
   pre.result = post.result = EINA_TRUE;
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, _into_hook_cb, &post);
   _into_scene_step(sc, 1, changed);
   _into_scene_step(ref, 1, changed);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   ck_assert_int_eq(post.calls, 1);
   ck_assert(!post.result);
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   /* Outside of a render it works again */
   evas_event_callback_del_full(e, EVAS_CALLBACK_RENDER_POST, _into_hook_cb, &post);
   _into_scene_step(sc, 2, changed);
   _into_scene_step(ref, 2, changed);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* From a callback of another canvas it works. */
EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_from_other_canvas)
{
   Into_Scene *sc, *ref, *other;
   Into_Block b;
   Eina_Rectangle whole, changed[2];
   Into_Hook post = { 0 };

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   other = _into_scene_new(EINA_FALSE);
   b = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   _into_scene_step(sc, 3, changed);
   _into_scene_step(ref, 3, changed);

   post.target = sc->ee;
   post.block = &b;
   evas_event_callback_add(ecore_evas_get(other->ee), EVAS_CALLBACK_RENDER_POST,
                           _into_hook_cb, &post);
   _into_scene_step(other, 1, changed);
   _into_ref(other);
   ck_assert_int_eq(post.calls, 1);
   ck_assert(post.result);
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   _into_scene_free(other);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* A resize that the canvas has not rendered yet reaches its output in the
 * render into memory, which goes on with the new size in the caller's rows,
 * and leaves the clearing of the canvas's own buffer to it. */
EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_resized)
{
   Into_Scene *sc, *ref;
   Eina_Rectangle changed[2];
   const uint32_t *expected;
   uint32_t *mem;
   int x, y, w = 200, h = 120, stride = w * 4 + 8, bad = 0;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 5, changed);
   _into_scene_step(ref, 5, changed);
   ecore_evas_resize(sc->ee, w, h);
   ecore_evas_resize(ref->ee, w, h);

   mem = malloc((size_t)stride * h);
   ck_assert(mem != NULL);
   memset(mem, 0xa5, (size_t)stride * h);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, mem, stride, NULL, 0));

   expected = ecore_evas_buffer_pixels_get(ref->ee);
   for (y = 0; y < h; y++)
     {
        const uint32_t *row = (const uint32_t *)((const char *)mem + (size_t)y * stride);

        for (x = 0; x < w; x++)
          if (row[x] != expected[y * w + x]) bad++;
        for (x = w * 4; x < stride; x++)
          if (((const unsigned char *)row)[x] != 0xa5) bad++;
     }
   ck_assert_int_eq(bad, 0);

   /* The canvas's own first render is whole, at the new size, for whatever
    * made it render */
   evas_damage_rectangle_add(ecore_evas_get(sc->ee), 0, 0, 1, 1);
   ck_assert_int_eq(memcmp(ecore_evas_buffer_pixels_get(sc->ee), expected,
                           (size_t)w * h * sizeof(uint32_t)), 0);

   /* A stride that is short for the new size is refused */
   ck_assert(!ecore_evas_buffer_render_into(sc->ee, mem, w * 4 - 4, NULL, 0));

   free(mem);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* A stale rectangle that ends past the bottom right of the canvas is cut
 * there, and what is past it is not written. */
EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_stale_clipped_corner)
{
   Into_Scene *sc, *ref;
   Into_Block a, b;
   Eina_Rectangle whole, stale, clipped;

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   /* The mover is half out of the canvas, at its bottom right corner */
   evas_object_move(sc->mover, INTO_W - 20, INTO_H - 20);
   evas_object_move(ref->mover, INTO_W - 20, INTO_H - 20);

   a = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, a.pixels, a.stride, &whole, 1));

   b = _into_block_new(0, INTO_FILL);
   EINA_RECTANGLE_SET(&stale, INTO_W - 30, INTO_H - 30, 100, 100);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &stale, 1));
   EINA_RECTANGLE_SET(&clipped, INTO_W - 30, INTO_H - 30, 30, 30);
   ck_assert_int_eq(_into_mismatches_in(&b, _into_ref(ref), &clipped), 0);
   ck_assert_int_eq(_into_touched_far(&b, &clipped, 1), 0);

   free(a.pixels);
   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

/* With rows that are not tight the areas are drawn in images of their own
 * with alpha and copied, whatever the canvas: what no object covers in them
 * is transparent black, not what the memory held. */
EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_padded_clears)
{
   Ecore_Evas *ee;
   Evas_Object *o;
   Into_Block padded, tight;
   Eina_Rectangle whole;
   int x, y;

   fail_if(ecore_evas_init() == 0);
   ee = ecore_evas_buffer_new(INTO_W, INTO_H);
   ck_assert(ee != NULL);
   o = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_color_set(o, 250, 10, 10, 255);
   evas_object_move(o, 50, 50);
   evas_object_resize(o, 40, 40);
   evas_object_show(o);
   _into_whole(&whole);

   padded = _into_block_new(16, 0);
   for (y = 0; y < INTO_H; y++)
     for (x = 0; x < INTO_W; x++)
       _into_row(&padded, y)[x] = INTO_FILL;
   ck_assert(ecore_evas_buffer_render_into(ee, padded.pixels, padded.stride, &whole, 1));
   ck_assert_uint_eq(_into_row(&padded, 0)[0], 0);
   ck_assert_uint_eq(_into_row(&padded, 200)[300], 0);
   ck_assert_uint_eq(_into_row(&padded, 60)[60], 0xfffa0a0au);
   for (y = 0; y < INTO_H; y++)
     for (x = INTO_W * 4; x < padded.stride; x++)
       ck_assert_int_eq(((unsigned char *)_into_row(&padded, y))[x], 0xa5);

   /* An RGB32 canvas with tight rows leaves what no object covers alone */
   tight = _into_block_new(0, INTO_FILL);
   ck_assert(ecore_evas_buffer_render_into(ee, tight.pixels, tight.stride, &whole, 1));
   ck_assert_uint_eq(_into_row(&tight, 0)[0], INTO_FILL);
   ck_assert_uint_eq(_into_row(&tight, 60)[60], 0xfffa0a0au);

   free(padded.pixels);
   free(tight.pixels);
   ecore_evas_free(ee);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

static void
_into_depth_cb(void *data, Evas *e EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Into_Hook *hook = data;

   hook->calls++;
   evas_event_callback_del_full(e, EVAS_CALLBACK_RENDER_PRE, _into_depth_cb, data);
   ecore_evas_alpha_set(hook->target, EINA_TRUE);
}

/* A render that replaces the output of the canvas (a change of its depth
 * does) did not draw into the memory: the call says so, and what it changed
 * is not lost. */
EFL_START_TEST(ecore_test_ecore_evas_buffer_render_into_output_replaced)
{
   Into_Scene *sc, *ref;
   Into_Block b;
   Eina_Rectangle whole, changed[2];
   Into_Hook hook = { 0 };

   fail_if(ecore_evas_init() == 0);
   sc = _into_scene_new(EINA_FALSE);
   ref = _into_scene_new(EINA_FALSE);
   _into_scene_step(sc, 0, changed);
   _into_scene_step(ref, 0, changed);
   b = _into_block_new(0, INTO_FILL);
   _into_whole(&whole);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, &whole, 1));

   hook.target = sc->ee;
   evas_event_callback_add(ecore_evas_get(sc->ee), EVAS_CALLBACK_RENDER_PRE,
                           _into_depth_cb, &hook);
   _into_scene_step(sc, 1, changed);
   ck_assert(!ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, NULL, 0));
   ck_assert_int_eq(hook.calls, 1);

   /* What the failed render took is not lost: the memory is stale whole, and
    * the canvas draws all of it again with no stale area given */
   ecore_evas_alpha_set(ref->ee, EINA_TRUE);
   _into_scene_step(ref, 1, changed);
   ck_assert(ecore_evas_buffer_render_into(sc->ee, b.pixels, b.stride, NULL, 0));
   ck_assert_int_eq(_into_mismatches(&b, _into_ref(ref)), 0);

   free(b.pixels);
   _into_scene_free(sc);
   _into_scene_free(ref);
   fail_if(ecore_evas_shutdown() != 0);
}
EFL_END_TEST

void ecore_test_ecore_evas(TCase *tc)
{
   tcase_add_test(tc, ecore_test_ecore_evas_associate);
   tcase_add_test(tc, ecore_test_ecore_evas_cocoa);
   tcase_add_test(tc, ecore_test_ecore_evas_fallback_selection);
   tcase_add_test(tc, ecore_test_ecore_evas_fallback_selection_no_match);
   tcase_add_test(tc, ecore_test_ecore_evas_fallback_selection_types_kept);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_resize_async);
   tcase_add_test(tc, ecore_test_ecore_evas_tick_source_given_back);
   tcase_add_test(tc, ecore_test_ecore_evas_tick_source_application_kept);
   tcase_add_test(tc, ecore_test_ecore_evas_tick_source_local_freed);
   tcase_add_test(tc, ecore_test_ecore_evas_tick_source_timer_forced);
   tcase_add_test(tc, ecore_test_ecore_evas_input_register_twice_callback);
   tcase_add_test(tc, ecore_test_ecore_evas_input_register_twice_window);
   tcase_add_test(tc, ecore_test_ecore_evas_input_unregister_then_register);
   tcase_add_test(tc, ecore_test_ecore_evas_input_unregister_unregistered);
   tcase_add_test(tc, ecore_test_ecore_evas_input_unregister_unregistered_first);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_whole);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_changed_only);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_stale);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_stale_clipped);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_stride);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_three_buffers);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_alpha);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_bad);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_own_buffer_kept);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_first);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_refused_in_render);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_from_other_canvas);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_output_replaced);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_resized);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_stale_clipped_corner);
   tcase_add_test(tc, ecore_test_ecore_evas_buffer_render_into_padded_clears);
}
