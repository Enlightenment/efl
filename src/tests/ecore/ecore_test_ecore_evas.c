#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Ecore_Input_Evas.h>
#include <Efl_Core.h>

#include "ecore_private.h"
#include "ecore_evas_private.h"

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

void ecore_test_ecore_evas(TCase *tc)
{
   tcase_add_test(tc, ecore_test_ecore_evas_associate);
   tcase_add_test(tc, ecore_test_ecore_evas_cocoa);
   tcase_add_test(tc, ecore_test_ecore_evas_fallback_selection);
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
}
