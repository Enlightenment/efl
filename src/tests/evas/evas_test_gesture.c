#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#define EFL_BETA_API_SUPPORT 1

#include <stdio.h>

#include <Evas.h>
#include <Ecore_Evas.h>
#include <Efl_Canvas.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

/* Gestures are canvas API: Efl.Canvas.Object emits them, and nothing about
 * recognising a tap needs a widget, a theme or elementary's main loop. The
 * elementary suite has covered them since they were written, which meant the
 * stable surface was only ever tested from above. These exercise it where it
 * lives, by feeding the canvas the same events elementary feeds it.
 */

typedef struct
{
   int count[5];             /* indexed by Efl_Canvas_Gesture_State */
   Efl_Canvas_Gesture_State last;
   const Efl_Class *klass;
   Eina_Position2D hotspot;
} Gesture_Record;

static void
_gesture_cb(void *data, const Efl_Event *ev)
{
   Efl_Canvas_Gesture *g = ev->info;
   Gesture_Record *rec = data;

   rec->last = efl_gesture_state_get(g);
   rec->count[rec->last]++;
   rec->klass = efl_class_get(g);
   rec->hotspot = efl_gesture_hotspot_get(g);
}

static unsigned int ts = 0;

static void
_click_at(Evas *e, int x, int y)
{
   evas_event_feed_mouse_move(e, x, y, ts++, NULL);
   evas_event_feed_mouse_down(e, 1, 0, ts++, NULL);
   evas_event_feed_mouse_up(e, 1, 0, ts++, NULL);
}

EFL_START_TEST(evas_test_gesture_tap)
{
   Gesture_Record rec = { { 0 }, 0, NULL, { 0, 0 } };
   Evas_Object *rect;
   Evas *e;

   e = EVAS_TEST_INIT_EVAS();
   rect = efl_add(EFL_CANVAS_RECTANGLE_CLASS, e,
                  efl_gfx_entity_geometry_set(efl_added,
                                              EINA_RECT(0, 0, 500, 500)),
                  efl_gfx_entity_visible_set(efl_added, EINA_TRUE));

   /* Efl.Canvas.Object declares Efl.Canvas.Gesture_Events, so a plain canvas
    * object is a gesture source without anything else being involved */
   fail_if(!efl_isa(rect, EFL_CANVAS_GESTURE_EVENTS_INTERFACE));

   efl_event_callback_add(rect, EFL_EVENT_GESTURE_TAP, _gesture_cb, &rec);

   ts = 100;
   _click_at(e, 250, 250);

   /* a tap starts and finishes, and never reports an update in between */
   fail_if(rec.count[EFL_CANVAS_GESTURE_STATE_STARTED] != 1);
   fail_if(rec.count[EFL_CANVAS_GESTURE_STATE_FINISHED] != 1);
   fail_if(rec.count[EFL_CANVAS_GESTURE_STATE_UPDATED] != 0);
   fail_if(rec.count[EFL_CANVAS_GESTURE_STATE_CANCELED] != 0);
   fail_if(rec.last != EFL_CANVAS_GESTURE_STATE_FINISHED);

   /* the payload arrives as the class the event declares, and knows where it
    * happened */
   fail_if(rec.klass != EFL_CANVAS_GESTURE_TAP_CLASS);
   fail_if(!efl_isa(EFL_CANVAS_GESTURE_TAP_CLASS, EFL_CANVAS_GESTURE_CLASS));
   fail_if((rec.hotspot.x != 250) || (rec.hotspot.y != 250));

   efl_del(rect);
   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_test_gesture_long_press_cancels_on_release)
{
   Gesture_Record tap = { { 0 }, 0, NULL, { 0, 0 } };
   Gesture_Record lp = { { 0 }, 0, NULL, { 0, 0 } };
   Evas_Object *rect;
   Evas *e;

   e = EVAS_TEST_INIT_EVAS();
   rect = efl_add(EFL_CANVAS_RECTANGLE_CLASS, e,
                  efl_gfx_entity_geometry_set(efl_added,
                                              EINA_RECT(0, 0, 500, 500)),
                  efl_gfx_entity_visible_set(efl_added, EINA_TRUE));

   efl_event_callback_add(rect, EFL_EVENT_GESTURE_TAP, _gesture_cb, &tap);
   efl_event_callback_add(rect, EFL_EVENT_GESTURE_LONG_PRESS, _gesture_cb, &lp);

   ts = 100;
   _click_at(e, 100, 100);

   /* a quick press and release is a tap, so the long press that was also
    * being watched for is cancelled rather than finished */
   fail_if(tap.count[EFL_CANVAS_GESTURE_STATE_FINISHED] != 1);
   fail_if(lp.count[EFL_CANVAS_GESTURE_STATE_STARTED] != 1);
   fail_if(lp.count[EFL_CANVAS_GESTURE_STATE_CANCELED] != 1);
   fail_if(lp.count[EFL_CANVAS_GESTURE_STATE_FINISHED] != 0);

   efl_del(rect);
   evas_free(e);
}
EFL_END_TEST

static void
_count_errors(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
              const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
              int line EINA_UNUSED, const char *fmt EINA_UNUSED, void *data,
              va_list args EINA_UNUSED)
{
   int *errors = data;

   if (level <= EINA_LOG_LEVEL_ERR) (*errors)++;
}

/* A canvas on its own has no Efl.Config provider: elementary installs one and
 * evas does not. The recognizers read their thresholds through it and fall back
 * to compiled defaults, so a plain canvas recognising a tap is a supported
 * setup and must not log an error for it.
 */
EFL_START_TEST(evas_test_gesture_without_config_provider_logs_no_error)
{
   Gesture_Record rec = { { 0 }, 0, NULL, { 0, 0 } };
   int errors = 0;
   Evas_Object *rect;
   Evas *e;

   e = EVAS_TEST_INIT_EVAS();
   rect = efl_add(EFL_CANVAS_RECTANGLE_CLASS, e,
                  efl_gfx_entity_geometry_set(efl_added,
                                              EINA_RECT(0, 0, 500, 500)),
                  efl_gfx_entity_visible_set(efl_added, EINA_TRUE));
   fail_if(efl_provider_find(rect, EFL_CONFIG_INTERFACE) != NULL);

   /* a tap needs no configuration, but the long press and double tap
    * recognizers read their timeouts from it */
   efl_event_callback_add(rect, EFL_EVENT_GESTURE_LONG_PRESS, _gesture_cb, &rec);
   efl_event_callback_add(rect, EFL_EVENT_GESTURE_DOUBLE_TAP, _gesture_cb, &rec);

   eina_log_print_cb_set(_count_errors, &errors);
   ts = 100;
   _click_at(e, 250, 250);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   fail_if(rec.count[EFL_CANVAS_GESTURE_STATE_STARTED] == 0);
   fail_if(errors != 0);

   efl_del(rect);
   evas_free(e);
}
EFL_END_TEST

void evas_test_gesture(TCase *tc)
{
   tcase_add_test(tc, evas_test_gesture_tap);
   tcase_add_test(tc, evas_test_gesture_long_press_cancels_on_release);
   tcase_add_test(tc, evas_test_gesture_without_config_provider_logs_no_error);
}
