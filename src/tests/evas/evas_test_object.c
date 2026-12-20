#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>

#include <Evas.h>
#define EFL_LOOP_PROTECTED //needed to set the loop time, we need that to simulate time passing for animation,tick
#include <Ecore.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

static int called_changed;
static Efl_Canvas_Animation *animation_changed_ev;
static int called_running;
static double animation_running_position;

EFL_START_TEST(evas_object_various)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();

   Evas_Object *obj = evas_object_rectangle_add(evas);

   evas_object_ref(obj);
   evas_free(evas);
   evas_object_unref(obj);

   evas = EVAS_TEST_INIT_EVAS();
   obj = evas_object_rectangle_add(evas);
   efl_ref(obj);
   evas_free(evas);
   efl_unref(obj);


   /* Twice because EVAS_TEST_INIT_EVAS inits it twice. */
}
EFL_END_TEST

static void
_mouse_down_count(void *data, Evas *e EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

/* Event rectangles narrow an object's input surface: they are copied in,
 * read back, cleared by NULL, and a press only reaches the object where one
 * of them is. */
EFL_START_TEST(evas_object_event_rects)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eina_Rect region[] = {
      EINA_RECT(10, 10, 20, 20),
      EINA_RECT(0, 0, 0, 0)
   };
   const Eina_Rect *got;
   Evas_Object *obj;
   int down = 0;

   obj = evas_object_rectangle_add(evas);
   evas_object_geometry_set(obj, 0, 0, 100, 100);
   evas_object_show(obj);
   evas_object_event_callback_add(obj, EVAS_CALLBACK_MOUSE_DOWN, _mouse_down_count, &down);

   ck_assert_ptr_eq(evas_object_event_rects_get(obj), NULL);
   evas_object_event_rects_set(obj, region);
   got = evas_object_event_rects_get(obj);
   ck_assert_ptr_ne(got, NULL);
   ck_assert_ptr_ne(got, region);
   ck_assert_int_eq(got[0].x, 10);
   ck_assert_int_eq(got[0].w, 20);
   ck_assert_int_eq(got[1].w, 0);

   evas_event_feed_mouse_in(evas, 0, NULL);
   /* outside every rect, though inside the object */
   evas_event_feed_mouse_move(evas, 50, 50, 0, NULL);
   evas_event_feed_mouse_down(evas, 1, 0, 0, NULL);
   evas_event_feed_mouse_up(evas, 1, 0, 0, NULL);
   ck_assert_int_eq(down, 0);
   /* inside the first rect */
   evas_event_feed_mouse_move(evas, 15, 15, 0, NULL);
   evas_event_feed_mouse_down(evas, 1, 0, 0, NULL);
   evas_event_feed_mouse_up(evas, 1, 0, 0, NULL);
   ck_assert_int_eq(down, 1);

   evas_object_event_rects_set(obj, NULL);
   ck_assert_ptr_eq(evas_object_event_rects_get(obj), NULL);

   evas_free(evas);
}
EFL_END_TEST

static int _del_errors;

static void
_mark_destructed(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *destructed = data;

   (*destructed)++;
}

static void
_count_efl_del_errors(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                      const char *file EINA_UNUSED, const char *fnc, int line EINA_UNUSED,
                      const char *fmt EINA_UNUSED, void *data EINA_UNUSED,
                      va_list args EINA_UNUSED)
{
   if ((level == EINA_LOG_LEVEL_ERR) && fnc && !strcmp(fnc, "efl_del"))
     _del_errors++;
}

/* Tearing down a canvas that still holds an object nobody parents.
 *
 * A canvas object can outlive its parent: the widget that owned it goes first
 * and sets it loose, while something else -- a language binding holding a
 * reference for as long as its wrapper is reachable -- keeps it alive. The
 * object is then still on a layer with no parent when the canvas is freed,
 * and efl_del is the wrong way to let go of it: it is deprecated for a
 * parentless object and does nothing there but unref while complaining.
 *
 * The legacy half of this is evas_object_various above. This is the Eo half,
 * which is the one every binding goes through.
 */
EFL_START_TEST(evas_object_del_without_parent_at_canvas_free)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *obj = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas);
   int destructed = 0;

   ck_assert_ptr_ne(obj, NULL);

   /* Hold it the way a binding does, then let the parent go. */
   efl_ref(obj);
   efl_parent_set(obj, NULL);
   ck_assert_ptr_eq(efl_parent_get(obj), NULL);

   efl_event_callback_add(obj, EFL_EVENT_DESTRUCT, _mark_destructed, &destructed);

   _del_errors = 0;
   eina_log_print_cb_set(_count_efl_del_errors, NULL);
   evas_free(evas);
   eina_log_print_cb_set(NULL, NULL);

   ck_assert_int_eq(_del_errors, 0);

   /* The canvas still takes it along, reference or no reference: a canvas
      object cannot outlive its canvas, so the holder is told rather than
      obeyed. That is what it was before this and what it stays -- efl_del on
      a parentless object did nothing but this unref anyway. */
   ck_assert_int_eq(destructed, 1);

   /* Twice because EVAS_TEST_INIT_EVAS inits it twice. */
   evas_free(EVAS_TEST_INIT_EVAS());
}
EFL_END_TEST

EFL_START_TEST(evas_object_freeze_events)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *obj = evas_object_rectangle_add(evas);

   evas_object_freeze_events_set(obj, EINA_TRUE);
   ck_assert_int_eq(evas_object_freeze_events_get(obj), EINA_TRUE);
   evas_object_freeze_events_set(obj, EINA_FALSE);
   ck_assert_int_eq(evas_object_freeze_events_get(obj), EINA_FALSE);

   evas_object_freeze_events_set(obj, EINA_TRUE);
   evas_object_freeze_events_set(obj, EINA_TRUE);
   ck_assert_int_eq(evas_object_freeze_events_get(obj), EINA_TRUE);
   evas_object_freeze_events_set(obj, EINA_FALSE);
   ck_assert_int_eq(evas_object_freeze_events_get(obj), EINA_FALSE);
   evas_object_freeze_events_set(obj, EINA_FALSE);
   evas_object_freeze_events_set(obj, EINA_TRUE);
   ck_assert_int_eq(evas_object_freeze_events_get(obj), EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(evas_object_animation_simple)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *obj = evas_object_rectangle_add(evas);
   Efl_Canvas_Animation *animation = efl_add(EFL_CANVAS_ANIMATION_CLASS, evas);

   ck_assert_ptr_eq(efl_canvas_object_animation_get(obj) , NULL);
   ck_assert(EINA_DBL_EQ(efl_canvas_object_animation_progress_get(obj), -1.0));

   efl_canvas_object_animation_start(obj, animation, 1.0, 0.0);
   ck_assert_ptr_eq(efl_canvas_object_animation_get(obj) , animation);
   ck_assert(EINA_DBL_EQ(efl_canvas_object_animation_progress_get(obj), 0.0));

   efl_canvas_object_animation_stop(obj);
   ck_assert_ptr_eq(efl_canvas_object_animation_get(obj) , NULL);
   ck_assert(EINA_DBL_EQ(efl_canvas_object_animation_progress_get(obj), -1.0));

   efl_canvas_object_animation_start(obj, animation, 1.0, 0.0);
   efl_canvas_object_animation_stop(obj);

   efl_canvas_object_animation_start(obj, animation, -1.0, 1.0);
   efl_canvas_object_animation_stop(obj);
   efl_canvas_object_animation_stop(obj);
}
EFL_END_TEST

EFL_START_TEST(evas_object_animation_progress)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *obj = evas_object_rectangle_add(evas);
   Efl_Canvas_Animation *animation = efl_add(EFL_CANVAS_ANIMATION_CLASS, evas, efl_animation_duration_set(efl_added, 1.0));

   efl_canvas_object_animation_start(obj, animation, 1.0, 0.0);
   efl_loop_time_set(efl_main_loop_get(), efl_loop_time_get(efl_main_loop_get()) + 0.5);
   efl_event_callback_call(obj, EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK, NULL);
   ck_assert(EINA_DBL_EQ(efl_canvas_object_animation_progress_get(obj), 0.5));
   efl_canvas_object_animation_stop(obj);
}
EFL_END_TEST

static inline void
_simulate_time_passing(Eo *obj, double start, double jump)
{
   efl_loop_time_set(efl_main_loop_get(), start + jump);
   efl_event_callback_call(obj, EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK, NULL);
}

static inline void
_simulate_assert_time_passing(Eo *obj, double start, double jump, double expected_position)
{
   _simulate_time_passing(obj, start, jump);
   ck_assert_int_eq((efl_canvas_object_animation_progress_get(obj)-expected_position)*10000, 0);
}

EFL_START_TEST(evas_object_animation_pause)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *obj = evas_object_rectangle_add(evas);
   double start = efl_loop_time_get(efl_main_loop_get());
   Efl_Canvas_Animation *animation = efl_add(EFL_CANVAS_ANIMATION_CLASS, evas, efl_animation_duration_set(efl_added, 1.0));

   efl_canvas_object_animation_start(obj, animation, 1.0, 0.0);

   _simulate_assert_time_passing(obj, start, 0.2, 0.2);
   efl_canvas_object_animation_pause_set(obj, EINA_TRUE);

   _simulate_assert_time_passing(obj, start, 0.5, 0.2);
   efl_canvas_object_animation_pause_set(obj, EINA_FALSE);

   _simulate_assert_time_passing(obj, start, 0.7, 0.4);
   efl_canvas_object_animation_stop(obj);
}
EFL_END_TEST

EFL_START_TEST(evas_object_animation_error)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *obj = evas_object_rectangle_add(evas);
   Efl_Canvas_Animation *animation = efl_add(EFL_CANVAS_ANIMATION_CLASS, evas);
   EXPECT_ERROR_START;
   efl_canvas_object_animation_start(obj, NULL, 1.0, 0.0);
   EXPECT_ERROR_END;

   EXPECT_ERROR_START;
   efl_canvas_object_animation_start(obj, animation, 0.0, 0.0);
   EXPECT_ERROR_END;
   efl_canvas_object_animation_stop(obj);

   EXPECT_ERROR_START;
   efl_canvas_object_animation_start(obj, animation, 1.0, 2.0);
   EXPECT_ERROR_END;
   efl_canvas_object_animation_stop(obj);

   EXPECT_ERROR_START;
   efl_canvas_object_animation_start(obj, animation, 1.0, -1.0);
   EXPECT_ERROR_END;
   efl_canvas_object_animation_stop(obj);
}
EFL_END_TEST

static void
_anim_changed_cb(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   animation_changed_ev = event->info;
   called_changed ++;
}

static void
_anim_running_cb(void *data EINA_UNUSED, const Efl_Event *event)
{
   animation_running_position = *((double*) event->info);
   called_running ++;
}

EFL_CALLBACKS_ARRAY_DEFINE(animation_stats_cb,
  {EFL_CANVAS_OBJECT_ANIMATION_EVENT_ANIMATION_CHANGED, _anim_changed_cb },
  {EFL_CANVAS_OBJECT_ANIMATION_EVENT_ANIMATION_PROGRESS_UPDATED, _anim_running_cb },
)

EFL_START_TEST(evas_object_animation_events)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *obj = evas_object_rectangle_add(evas);
   double start = efl_loop_time_get(efl_main_loop_get());
   Efl_Canvas_Animation *animation = efl_add(EFL_CANVAS_ANIMATION_CLASS, evas, efl_animation_duration_set(efl_added, 1.0));

   efl_event_callback_array_add(obj, animation_stats_cb(), NULL);

   efl_canvas_object_animation_start(obj, animation, 1.0, 0.0);

   ck_assert_int_eq(called_changed, 1);
   ck_assert_ptr_eq(animation_changed_ev, animation);
   ck_assert_int_eq(called_running, 1);
   ck_assert(EINA_DBL_EQ(animation_running_position, 0.0));

   _simulate_time_passing(obj, start, 1.0);

   ck_assert_int_eq(called_changed, 2);
   ck_assert_ptr_eq(animation_changed_ev, NULL);
   ck_assert_int_eq(called_running, 2);
   ck_assert(EINA_DBL_EQ(animation_running_position, 1.0));
   ck_assert_ptr_eq(efl_canvas_object_animation_get(obj), NULL);
   ck_assert(EINA_DBL_EQ(efl_canvas_object_animation_progress_get(obj), -1.0));
}
EFL_END_TEST

/* The table cell hint: no cell, spans of one, until it is set. */
EFL_START_TEST(evas_object_hint_cell)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *obj, *made;
   int col, row, colspan, rowspan;

   obj = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas);
   efl_gfx_hint_cell_get(obj, &col, &row, &colspan, &rowspan);
   ck_assert_int_eq(col, -1);
   ck_assert_int_eq(row, -1);
   ck_assert_int_eq(colspan, 1);
   ck_assert_int_eq(rowspan, 1);

   // The default is not stored, whatever the way it is set.
   efl_gfx_hint_cell_set(obj, -1, -1, 1, 1);
   efl_gfx_hint_cell_set(obj, -7, -3, 0, -2);
   efl_gfx_hint_cell_get(obj, &col, &row, &colspan, &rowspan);
   ck_assert_int_eq(col, -1);
   ck_assert_int_eq(row, -1);
   ck_assert_int_eq(colspan, 1);
   ck_assert_int_eq(rowspan, 1);

   efl_gfx_hint_cell_set(obj, 2, 3, 4, 5);
   efl_gfx_hint_cell_get(obj, &col, &row, &colspan, &rowspan);
   ck_assert_int_eq(col, 2);
   ck_assert_int_eq(row, 3);
   ck_assert_int_eq(colspan, 4);
   ck_assert_int_eq(rowspan, 5);

   // Unset is one value; spans are 1 or more.
   efl_gfx_hint_cell_set(obj, -9, 3, 0, -1);
   efl_gfx_hint_cell_get(obj, &col, &row, &colspan, &rowspan);
   ck_assert_int_eq(col, -1);
   ck_assert_int_eq(row, 3);
   ck_assert_int_eq(colspan, 1);
   ck_assert_int_eq(rowspan, 1);

   // Whatever the size of the numbers.
   efl_gfx_hint_cell_set(obj, INT_MAX, INT_MAX, INT_MAX, INT_MAX);
   efl_gfx_hint_cell_get(obj, &col, &row, &colspan, &rowspan);
   ck_assert_int_eq(col, INT_MAX);
   ck_assert_int_eq(row, INT_MAX);
   ck_assert_int_eq(colspan, INT_MAX);
   ck_assert_int_eq(rowspan, INT_MAX);
   efl_gfx_hint_cell_set(obj, INT_MIN, INT_MIN, INT_MIN, INT_MIN);
   efl_gfx_hint_cell_get(obj, &col, &row, &colspan, &rowspan);
   ck_assert_int_eq(col, -1);
   ck_assert_int_eq(row, -1);
   ck_assert_int_eq(colspan, 1);
   ck_assert_int_eq(rowspan, 1);

   made = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas,
                  efl_gfx_hint_cell_set(efl_added, 1, 2, 3, 4));
   efl_gfx_hint_cell_get(made, &col, &row, &colspan, &rowspan);
   ck_assert_int_eq(col, 1);
   ck_assert_int_eq(row, 2);
   ck_assert_int_eq(colspan, 3);
   ck_assert_int_eq(rowspan, 4);

   evas_free(evas);
}
EFL_END_TEST

/* The hints and the colour a caller gives inside efl_add() are the ones the
 * object has when it comes back, as if they had been set right after. */
EFL_START_TEST(evas_object_hints_and_color_at_construction)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *built = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas,
                       efl_gfx_color_set(efl_added, 128, 64, 32, 200),
                       efl_gfx_hint_weight_set(efl_added, 1.0, 0.5),
                       efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(10, 20)),
                       efl_gfx_hint_align_set(efl_added, 0.25, 0.75),
                       efl_gfx_hint_fill_set(efl_added, EINA_FALSE, EINA_TRUE));
   Eo *later = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas);
   int r, g, b, a;
   double wx, wy, ax, ay;
   Eina_Bool fx, fy;
   Eina_Size2D min;

   efl_gfx_color_set(later, 128, 64, 32, 200);
   efl_gfx_hint_weight_set(later, 1.0, 0.5);
   efl_gfx_hint_size_min_set(later, EINA_SIZE2D(10, 20));
   efl_gfx_hint_align_set(later, 0.25, 0.75);
   efl_gfx_hint_fill_set(later, EINA_FALSE, EINA_TRUE);

   efl_gfx_color_get(built, &r, &g, &b, &a);
   ck_assert_int_eq(r, 128);
   ck_assert_int_eq(g, 64);
   ck_assert_int_eq(b, 32);
   ck_assert_int_eq(a, 200);
   efl_gfx_hint_weight_get(built, &wx, &wy);
   ck_assert(EINA_DBL_EQ(wx, 1.0));
   ck_assert(EINA_DBL_EQ(wy, 0.5));
   min = efl_gfx_hint_size_min_get(built);
   ck_assert_int_eq(min.w, 10);
   ck_assert_int_eq(min.h, 20);
   efl_gfx_hint_align_get(built, &ax, &ay);
   ck_assert(EINA_DBL_EQ(ax, 0.25));
   ck_assert(EINA_DBL_EQ(ay, 0.75));
   efl_gfx_hint_fill_get(built, &fx, &fy);
   ck_assert(!fx);
   ck_assert(fy);

   efl_gfx_color_get(later, &r, &g, &b, &a);
   ck_assert_int_eq(r, 128);
   ck_assert_int_eq(a, 200);
   efl_gfx_hint_weight_get(later, &wx, &wy);
   ck_assert(EINA_DBL_EQ(wx, 1.0));
   ck_assert(EINA_DBL_EQ(wy, 0.5));

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* What was not given is what a plain object has. */
EFL_START_TEST(evas_object_hints_default_at_construction)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *plain = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas);
   Eo *obj = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas,
                     efl_gfx_hint_weight_set(efl_added, 0.75, 0.25));
   double wx, wy, ax, ay, plain_ax, plain_ay;
   Eina_Bool fx, fy, plain_fx, plain_fy;
   Eina_Size2D min, plain_min;
   int r, g, b, a, plain_r, plain_g, plain_b, plain_a;

   efl_gfx_hint_weight_get(obj, &wx, &wy);
   ck_assert(EINA_DBL_EQ(wx, 0.75));
   ck_assert(EINA_DBL_EQ(wy, 0.25));

   min = efl_gfx_hint_size_min_get(obj);
   plain_min = efl_gfx_hint_size_min_get(plain);
   ck_assert_int_eq(min.w, plain_min.w);
   ck_assert_int_eq(min.h, plain_min.h);
   efl_gfx_hint_align_get(obj, &ax, &ay);
   efl_gfx_hint_align_get(plain, &plain_ax, &plain_ay);
   ck_assert(EINA_DBL_EQ(ax, plain_ax));
   ck_assert(EINA_DBL_EQ(ay, plain_ay));
   efl_gfx_hint_fill_get(obj, &fx, &fy);
   efl_gfx_hint_fill_get(plain, &plain_fx, &plain_fy);
   ck_assert_int_eq(fx, plain_fx);
   ck_assert_int_eq(fy, plain_fy);
   efl_gfx_color_get(obj, &r, &g, &b, &a);
   efl_gfx_color_get(plain, &plain_r, &plain_g, &plain_b, &plain_a);
   ck_assert_int_eq(r, plain_r);
   ck_assert_int_eq(g, plain_g);
   ck_assert_int_eq(b, plain_b);
   ck_assert_int_eq(a, plain_a);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

void evas_test_object(TCase *tc)
{
   tcase_add_test(tc, evas_object_various);
   tcase_add_test(tc, evas_object_del_without_parent_at_canvas_free);
   tcase_add_test(tc, evas_object_event_rects);
   tcase_add_test(tc, evas_object_freeze_events);
   tcase_add_test(tc, evas_object_hint_cell);
   tcase_add_test(tc, evas_object_animation_simple);
   tcase_add_test(tc, evas_object_animation_progress);
   tcase_add_test(tc, evas_object_animation_pause);
   tcase_add_test(tc, evas_object_animation_error);
   tcase_add_test(tc, evas_object_animation_events);
   tcase_add_test(tc, evas_object_hints_and_color_at_construction);
   tcase_add_test(tc, evas_object_hints_default_at_construction);
}
