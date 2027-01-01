#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Elementary.h>
#include "efl_ui_suite.h"

static void
_boolean_flag_set(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Eina_Bool *flag = data;
   *flag = EINA_TRUE;

   efl_loop_quit(efl_main_loop_get(), EINA_VALUE_EMPTY);
}

EFL_START_TEST(efl_ui_win_test_scene_focus)
{
   Efl_Ui_Win *win1;
   Ecore_Evas *ee;

   Eina_Bool win1_focus_in = EINA_FALSE;
   Eina_Bool win1_focus_out = EINA_FALSE;

   win1 = efl_new(EFL_UI_WIN_CLASS);

   //we want to test here the correct propagation of events from ecore_evas to the win object
   //in order to ensure that we are resetting ee focus first here.
   ee = ecore_evas_ecore_evas_get(evas_object_evas_get(win1));
   ecore_evas_focus_set(ee, EINA_TRUE);
   ecore_evas_focus_set(ee, EINA_FALSE);
   efl_event_callback_add(win1, EFL_CANVAS_SCENE_EVENT_SCENE_FOCUS_IN, _boolean_flag_set, &win1_focus_in);
   efl_event_callback_add(win1, EFL_CANVAS_SCENE_EVENT_SCENE_FOCUS_OUT, _boolean_flag_set, &win1_focus_out);

   //focus in check
   ecore_evas_focus_set(ee, EINA_TRUE);
   if (!win1_focus_in)
     efl_loop_begin(efl_main_loop_get());
   ck_assert_int_eq(win1_focus_in, EINA_TRUE);
   ck_assert_int_eq(win1_focus_out, EINA_FALSE);
   win1_focus_in = EINA_FALSE;

   //focus out check
   ecore_evas_focus_set(ee, EINA_FALSE);
   if (!win1_focus_out)
     efl_loop_begin(efl_main_loop_get());

   ck_assert_int_eq(win1_focus_out, EINA_TRUE);
   ck_assert_int_eq(win1_focus_in, EINA_FALSE);

   efl_unref(win1);
}
EFL_END_TEST

static void
_check_focus_event(void *data, const Efl_Event *ev)
{
   void **tmp = data;

   *tmp = efl_input_focus_object_get(ev->info);
}

EFL_START_TEST(efl_ui_win_test_object_focus)
{
   Efl_Ui_Win *win1;

   void *win1_focus_in = NULL;
   void *win1_focus_out = NULL;

   win1 = efl_new(EFL_UI_WIN_CLASS);

   efl_event_callback_add(win1, EFL_CANVAS_SCENE_EVENT_OBJECT_FOCUS_IN, _check_focus_event, &win1_focus_in);
   efl_event_callback_add(win1, EFL_CANVAS_SCENE_EVENT_OBJECT_FOCUS_OUT, _check_focus_event, &win1_focus_out);

   Eo *r1 = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(win1));
   efl_canvas_object_seat_focus_add(r1, NULL);
   ck_assert_ptr_eq(win1_focus_in, r1);
   ck_assert_ptr_eq(win1_focus_out, NULL);
   win1_focus_in = NULL;
   win1_focus_out = NULL;

   Eo *r2 = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(win1));
   efl_canvas_object_seat_focus_add(r2, NULL);
   ck_assert_ptr_eq(win1_focus_in, r2);
   ck_assert_ptr_eq(win1_focus_out, r1);
   win1_focus_in = NULL;
   win1_focus_out = NULL;

   efl_canvas_object_seat_focus_del(r2, NULL);
   ck_assert_ptr_eq(win1_focus_in, NULL);
   ck_assert_ptr_eq(win1_focus_out, r2);

   efl_unref(win1);
}
EFL_END_TEST


static void
create_environment(Eo **win, Eo **rect)
{
   *win = efl_new(EFL_UI_WIN_CLASS);
   *rect = efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(*win));
   efl_canvas_object_seat_focus_add(*rect, NULL);
   efl_gfx_entity_geometry_set(*win, EINA_RECT(0, 0, 200, 200));
   efl_gfx_entity_geometry_set(*rect, EINA_RECT(0, 0, 200, 200));
   get_me_to_those_events(evas_object_evas_get(*win));
}

EFL_START_TEST(efl_ui_win_test_efl_input_interface_focus)
{
   Efl_Ui_Win *win;
   Efl_Canvas_Object *rect, *focus_in = NULL, *focus_out = NULL;
   create_environment(&win, &rect);
   efl_canvas_object_seat_focus_del(rect, NULL);

   efl_event_callback_add(rect, EFL_EVENT_FOCUS_IN , _check_focus_event, &focus_in);
   efl_event_callback_add(rect, EFL_EVENT_FOCUS_OUT, _check_focus_event, &focus_out);

   efl_canvas_object_seat_focus_add(rect, NULL);
   ck_assert_ptr_eq(focus_out, NULL);
   ck_assert_ptr_eq(focus_in, rect);
   focus_out = NULL;
   focus_in = NULL;

   efl_canvas_object_seat_focus_del(rect, NULL);
   ck_assert_ptr_eq(focus_out, rect);
   ck_assert_ptr_eq(focus_in, NULL);
   focus_out = NULL;
   focus_in = NULL;
}
EFL_END_TEST

#define TIMESTAMP 1337

static void
_check_key_event(void *data, const Efl_Event *ev)
{
   Eina_Bool *pressed = data;

   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_str_eq(efl_input_key_name_get(ev->info), "odiaeresis");
   ck_assert_str_eq(efl_input_key_sym_get(ev->info), "ö");
   ck_assert_str_eq(efl_input_key_string_get(ev->info), "Ö");
   ck_assert_str_eq(efl_input_key_compose_string_get(ev->info), "Ö");
   ck_assert_int_eq(efl_input_key_code_get(ev->info), 0xffe1);
   *pressed = efl_input_key_pressed_get(ev->info);
}

EFL_START_TEST(efl_ui_win_test_efl_input_interface_key_down)
{
   Efl_Ui_Win *win;
   Eina_Bool pressed = EINA_FALSE;
   Efl_Canvas_Object *rect;
   create_environment(&win, &rect);

   efl_event_callback_add(rect, EFL_EVENT_KEY_DOWN , _check_key_event, &pressed);
   efl_event_callback_add(rect, EFL_EVENT_KEY_UP, _check_key_event, &pressed);

   evas_event_feed_key_down_with_keycode(evas_object_evas_get(win), "odiaeresis", "ö", "Ö", "Ö", TIMESTAMP, NULL, 0xffe1);
   ck_assert_int_eq(pressed, EINA_TRUE);

   evas_event_feed_key_up_with_keycode(evas_object_evas_get(win), "odiaeresis", "ö", "Ö", "Ö", TIMESTAMP, NULL, 0xffe1);
   ck_assert_int_eq(pressed, EINA_FALSE);
}
EFL_END_TEST

static void
position_eq(Eina_Position2D a, Eina_Position2D b)
{
   ck_assert_int_eq(a.x, b.x);
   ck_assert_int_eq(a.y, b.y);
}

static void
_check_ptr_move_event(void *data, const Efl_Event *ev)
{
   Eina_Bool *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_previous_position_get(ev->info), EINA_POSITION2D(20, 20));
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(25, 25));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_MOVE);
   *called = EINA_TRUE;
}

EFL_START_TEST(efl_ui_win_test_efl_input_interface_pointer_move)
{
   Efl_Ui_Win *win;
   Eina_Bool called = EINA_FALSE;
   Efl_Canvas_Object *rect;
   create_environment(&win, &rect);

   evas_event_feed_mouse_move(evas_object_evas_get(win), 20, 20, TIMESTAMP - 1, NULL);
   efl_event_callback_add(rect, EFL_EVENT_POINTER_MOVE , _check_ptr_move_event, &called);
   evas_event_feed_mouse_move(evas_object_evas_get(win), 25, 25, TIMESTAMP, NULL);
   ck_assert_int_eq(called, EINA_TRUE);
}
EFL_END_TEST

static void
_check_ptr_down_event(void *data, const Efl_Event *ev)
{
   Eina_Bool *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), EINA_TRUE);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), EVAS_BUTTON_TRIPLE_CLICK);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(20, 20));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 1);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_DOWN);
   *called = EINA_TRUE;
}

EFL_START_TEST(efl_ui_win_test_efl_input_interface_pointer_down)
{
   Efl_Ui_Win *win;
   Eina_Bool called = EINA_FALSE;
   Efl_Canvas_Object *rect;
   create_environment(&win, &rect);

   evas_event_feed_mouse_move(evas_object_evas_get(win), 20, 20, TIMESTAMP - 1, NULL);
   efl_event_callback_add(rect, EFL_EVENT_POINTER_DOWN , _check_ptr_down_event, &called);
   evas_event_feed_mouse_down(evas_object_evas_get(win), 1, EVAS_BUTTON_TRIPLE_CLICK, TIMESTAMP, NULL);
   ck_assert_int_eq(called, EINA_TRUE);
}
EFL_END_TEST

static void
_check_ptr_up_event(void *data, const Efl_Event *ev)
{
   Eina_Bool *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), EINA_TRUE);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), EVAS_BUTTON_TRIPLE_CLICK);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(20, 20));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 1);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_UP);
   *called = EINA_TRUE;
}

EFL_START_TEST(efl_ui_win_test_efl_input_interface_pointer_up)
{
   Efl_Ui_Win *win;
   Eina_Bool called = EINA_FALSE;
   Efl_Canvas_Object *rect;
   create_environment(&win, &rect);

   evas_event_feed_mouse_move(evas_object_evas_get(win), 20, 20, TIMESTAMP - 1, NULL);
   evas_event_feed_mouse_down(evas_object_evas_get(win), 1, EVAS_BUTTON_TRIPLE_CLICK, TIMESTAMP, NULL);
   efl_event_callback_add(rect, EFL_EVENT_POINTER_UP , _check_ptr_up_event, &called);
   evas_event_feed_mouse_up(evas_object_evas_get(win), 1, EVAS_BUTTON_TRIPLE_CLICK, TIMESTAMP, NULL);
   ck_assert_int_eq(called, EINA_TRUE);
}
EFL_END_TEST

static void
_check_pointer_in_cb(void *data, const Efl_Event *ev)
{
   Eina_Bool *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(20, 20));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_IN );
   *called = EINA_TRUE;
}

static void
_check_pointer_out_cb(void *data, const Efl_Event *ev)
{
   Eina_Bool *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(5, 5));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_OUT );
   *called = EINA_TRUE;
}

EFL_START_TEST(efl_ui_win_test_efl_input_interface_pointer_in_out)
{
   Efl_Ui_Win *win;
   Eina_Bool pointer_in = EINA_FALSE, pointer_out = EINA_FALSE;
   Efl_Canvas_Object *rect;

   create_environment(&win, &rect);
   evas_event_feed_mouse_move(evas_object_evas_get(win), 5, 5, TIMESTAMP - 1, NULL);
   evas_object_geometry_set(rect, 10, 10, 20, 20);

   evas_event_feed_mouse_move(evas_object_evas_get(win), 5, 5, TIMESTAMP - 1, NULL);
   efl_event_callback_add(rect, EFL_EVENT_POINTER_IN, _check_pointer_in_cb, &pointer_in);
   efl_event_callback_add(rect, EFL_EVENT_POINTER_OUT, _check_pointer_out_cb, &pointer_out);

   evas_event_feed_mouse_move(evas_object_evas_get(win), 20, 20, TIMESTAMP, NULL);
   ck_assert_int_eq(pointer_in, EINA_TRUE);
   ck_assert_int_eq(pointer_out, EINA_FALSE);
   pointer_in = EINA_FALSE;
   pointer_out = EINA_FALSE;

   evas_event_feed_mouse_move(evas_object_evas_get(win), 5, 5, TIMESTAMP, NULL);
   ck_assert_int_eq(pointer_in, EINA_FALSE);
   ck_assert_int_eq(pointer_out, EINA_TRUE);
}
EFL_END_TEST

static void
_check_pointer_wheel_cb(void *data, const Efl_Event *ev)
{
   Eina_Bool *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 2);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 1);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(20, 20));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_WHEEL );
   *called = EINA_TRUE;
}

EFL_START_TEST(efl_ui_win_test_efl_input_interface_pointer_wheel)
{
   Efl_Ui_Win *win;
   Eina_Bool pointer_wheel = EINA_FALSE;
   Efl_Canvas_Object *rect;

   create_environment(&win, &rect);

   efl_event_callback_add(rect, EFL_EVENT_POINTER_WHEEL, _check_pointer_wheel_cb, &pointer_wheel);

   evas_event_feed_mouse_move(evas_object_evas_get(win), 20, 20, TIMESTAMP, NULL);
   evas_event_feed_mouse_wheel(evas_object_evas_get(win), 1, 2, TIMESTAMP, NULL);
   ck_assert_int_eq(pointer_wheel, EINA_TRUE);
}
EFL_END_TEST


static void
_check_ptr_cancel_down_event(void *data, const Efl_Event *ev)
{
   Eina_Bool *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(20, 20));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 1);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_DOWN);
   *called = EINA_TRUE;
}

static void
_check_ptr_cancel_event(void *data, const Efl_Event *ev)
{
   int *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(20, 20));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 1);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_CANCEL );
   ck_assert_int_eq(*called, 0);
   *called = 1;
}

static void
_check_ptr_cancel_up_event(void *data, const Efl_Event *ev)
{
   Eina_Bool *called = data;
   ck_assert_int_eq(efl_input_timestamp_get(ev->info), TIMESTAMP);
   ck_assert_int_eq(efl_input_pointer_wheel_delta_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_wheel_horizontal_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_double_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_triple_click_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_button_flags_get(ev->info), 0);
   ck_assert_int_eq(efl_input_pointer_touch_id_get(ev->info), 0);
   position_eq(efl_input_pointer_position_get(ev->info), EINA_POSITION2D(20, 20));
   ck_assert_int_eq(efl_input_pointer_button_get(ev->info), 1);
   ck_assert_int_eq(efl_input_pointer_action_get(ev->info), EFL_POINTER_ACTION_UP);
   ck_assert_int_eq(*called, 1);
   *called = 2;
}

EFL_START_TEST(efl_ui_win_test_efl_input_interface_pointer_cancel)
{
   Efl_Ui_Win *win;
   Eina_Bool called_down = EINA_FALSE;
   int called;
   Efl_Canvas_Object *rect;
   create_environment(&win, &rect);

   evas_event_feed_mouse_move(evas_object_evas_get(win), 20, 20, TIMESTAMP - 1, NULL);
   efl_event_callback_add(rect, EFL_EVENT_POINTER_DOWN, _check_ptr_cancel_down_event, &called_down);
   evas_event_feed_mouse_down(evas_object_evas_get(win), 1, 0, TIMESTAMP, NULL);
   ck_assert_int_eq(called_down, EINA_TRUE);
   called = EINA_FALSE;

   efl_event_callback_add(rect, EFL_EVENT_POINTER_CANCEL, _check_ptr_cancel_event, &called);
   efl_event_callback_add(rect, EFL_EVENT_POINTER_UP, _check_ptr_cancel_up_event, &called);
   evas_event_feed_mouse_cancel(evas_object_evas_get(win), TIMESTAMP, NULL);
   ck_assert_int_eq(called, 2);
}
EFL_END_TEST

static void
_count_event(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

/* The window is a scene, so it says when a device comes and goes on its
 * canvas, as it already did for device,changed. */
EFL_START_TEST(efl_ui_win_test_device_added_removed)
{
   Efl_Ui_Win *win;
   Evas_Device *dev;
   int added = 0, removed = 0;

   win = efl_new(EFL_UI_WIN_CLASS);
   efl_event_callback_add(win, EFL_CANVAS_SCENE_EVENT_DEVICE_ADDED, _count_event, &added);
   efl_event_callback_add(win, EFL_CANVAS_SCENE_EVENT_DEVICE_REMOVED, _count_event, &removed);

   dev = evas_device_add_full(evas_object_evas_get(win), "test-seat", "a seat",
                              NULL, NULL, EVAS_DEVICE_CLASS_SEAT,
                              EVAS_DEVICE_SUBCLASS_NONE);
   ck_assert_ptr_ne(dev, NULL);
   ck_assert_int_eq(added, 1);

   evas_device_del(dev);
   ck_assert_int_eq(removed, 1);

   efl_event_callback_del(win, EFL_CANVAS_SCENE_EVENT_DEVICE_ADDED, _count_event, &added);
   efl_event_callback_del(win, EFL_CANVAS_SCENE_EVENT_DEVICE_REMOVED, _count_event, &removed);
   efl_unref(win);
}
EFL_END_TEST

static void
_touch_feed(Efl_Ui_Win *win, Efl_Input_Device *dev, Efl_Pointer_Action action,
            int id, double x, double y)
{
   const Efl_Event_Description *desc;
   Efl_Input_Pointer *ptr;

   switch (action)
     {
      case EFL_POINTER_ACTION_IN: desc = EFL_EVENT_POINTER_IN; break;
      case EFL_POINTER_ACTION_DOWN: desc = EFL_EVENT_POINTER_DOWN; break;
      case EFL_POINTER_ACTION_UP: desc = EFL_EVENT_POINTER_UP; break;
      default: desc = EFL_EVENT_POINTER_MOVE; break;
     }

   ptr = efl_add(EFL_INPUT_POINTER_CLASS, win);
   efl_input_device_set(ptr, dev);
   efl_input_pointer_touch_id_set(ptr, id);
   efl_input_pointer_position_set(ptr, EINA_POSITION2D(x, y));
   efl_input_pointer_action_set(ptr, action);
   efl_event_callback_call(win, desc, ptr);
   efl_del(ptr);
}

static Evas_Device *
_touch_seat_add(Efl_Ui_Win *win, const char *name, Evas_Device **mouse)
{
   Evas *evas = evas_object_evas_get(win);
   Evas_Device *seat;

   seat = evas_device_add_full(evas, name, "a test seat", NULL, NULL,
                               EVAS_DEVICE_CLASS_SEAT,
                               EVAS_DEVICE_SUBCLASS_NONE);
   ck_assert_ptr_ne(seat, NULL);
   *mouse = evas_device_add_full(evas, name, "a test mouse", seat, NULL,
                                 EVAS_DEVICE_CLASS_MOUSE,
                                 EVAS_DEVICE_SUBCLASS_NONE);
   ck_assert_ptr_ne(*mouse, NULL);
   _touch_feed(win, *mouse, EFL_POINTER_ACTION_IN, 0, 0, 0);
   return seat;
}

/* Returns how many fingers the seat has, and checks each one: the id it was
 * fed with, where it is, and the seat as its device. */
static unsigned int
_touch_seat_check(Efl_Ui_Win *win, Efl_Input_Device *seat, Efl_Input_Device *expected,
                  const int *ids, const Eina_Position2D *pos, unsigned int n)
{
   Efl_Input_Pointer *ptr;
   Eina_Iterator *it;
   unsigned int count = 0, i;

   it = efl_ui_win_pointer_iterate(win, seat);
   EINA_ITERATOR_FOREACH(it, ptr)
     {
        Eina_Position2D p = efl_input_pointer_position_get(ptr);
        int id = efl_input_pointer_touch_id_get(ptr);

        for (i = 0; i < n; i++)
          if (ids[i] == id) break;
        ck_assert_int_lt(i, n);
        ck_assert_int_eq(p.x, pos[i].x);
        ck_assert_int_eq(p.y, pos[i].y);
        ck_assert_ptr_eq(efl_input_device_get(ptr), expected);
        count++;
     }
   if (it) eina_iterator_free(it);
   return count;
}

/* The fingers of two seats come out apart, even with the same touch ids. */
EFL_START_TEST(efl_ui_win_test_pointer_iterate_seats)
{
   const int ids_a[] = { 1 }, ids_b[] = { 1, 2 };
   const Eina_Position2D pos_a[] = { { 10, 10 } },
                         pos_b[] = { { 50, 60 }, { 80, 90 } },
                         pos_a2[] = { { 15, 25 } },
                         pos_d[] = { { 30, 40 } };
   Evas_Device *seat_a, *seat_b, *mouse_a, *mouse_b, *def;
   Efl_Ui_Win *win;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get());
   def = efl_canvas_scene_seat_default_get(win);
   seat_a = _touch_seat_add(win, "seat-a", &mouse_a);
   seat_b = _touch_seat_add(win, "seat-b", &mouse_b);

   /* nothing down yet */
   ck_assert_ptr_eq(efl_ui_win_pointer_iterate(win, seat_a), NULL);
   ck_assert_ptr_eq(efl_ui_win_pointer_iterate(win, NULL), NULL);

   _touch_feed(win, mouse_a, EFL_POINTER_ACTION_DOWN, 1, 10, 10);
   _touch_feed(win, mouse_b, EFL_POINTER_ACTION_DOWN, 1, 50, 60);
   _touch_feed(win, mouse_b, EFL_POINTER_ACTION_DOWN, 2, 80, 90);
   _touch_feed(win, NULL, EFL_POINTER_ACTION_DOWN, 1, 30, 40);

   ck_assert_uint_eq(_touch_seat_check(win, seat_a, seat_a, ids_a, pos_a, 1), 1);
   ck_assert_uint_eq(_touch_seat_check(win, seat_b, seat_b, ids_b, pos_b, 2), 2);
   /* $null is the default seat, which is also what a device-less event is */
   ck_assert_uint_eq(_touch_seat_check(win, NULL, def, ids_a, pos_d, 1), 1);
   ck_assert_uint_eq(_touch_seat_check(win, def, def, ids_a, pos_d, 1), 1);

   /* a finger moved on one seat is not moved on the other */
   _touch_feed(win, mouse_a, EFL_POINTER_ACTION_MOVE, 1, 15, 25);
   ck_assert_uint_eq(_touch_seat_check(win, seat_a, seat_a, ids_a, pos_a2, 1), 1);
   ck_assert_uint_eq(_touch_seat_check(win, seat_b, seat_b, ids_b, pos_b, 2), 2);

   /* and one that goes up leaves the other seats alone */
   _touch_feed(win, mouse_a, EFL_POINTER_ACTION_UP, 1, 15, 25);
   ck_assert_ptr_eq(efl_ui_win_pointer_iterate(win, seat_a), NULL);
   ck_assert_uint_eq(_touch_seat_check(win, seat_b, seat_b, ids_b, pos_b, 2), 2);

   /* a seat that goes away takes its fingers along */
   evas_device_del(mouse_b);
   evas_device_del(seat_b);
   ck_assert_uint_eq(_touch_seat_check(win, NULL, def, ids_a, pos_d, 1), 1);

   evas_device_del(mouse_a);
   evas_device_del(seat_a);
   efl_del(win);
}
EFL_END_TEST

/* Any angle is taken, and kept as the same angle between 0 and 359. */
EFL_START_TEST(efl_ui_win_test_rotation_normalized)
{
   Efl_Ui_Win *win;

   win = efl_new(EFL_UI_WIN_CLASS);
   efl_ui_win_rotation_set(win, 90);
   ck_assert_int_eq(efl_ui_win_rotation_get(win), 90);
   efl_ui_win_rotation_set(win, 360);
   ck_assert_int_eq(efl_ui_win_rotation_get(win), 0);
   efl_ui_win_rotation_set(win, -90);
   ck_assert_int_eq(efl_ui_win_rotation_get(win), 270);
   efl_ui_win_rotation_set(win, 450);
   ck_assert_int_eq(efl_ui_win_rotation_get(win), 90);
   efl_unref(win);
}
EFL_END_TEST

/* Loading an image as the window's background says it worked when it did. */
EFL_START_TEST(efl_ui_win_test_background_load)
{
   Efl_Ui_Win *win;

   win = efl_new(EFL_UI_WIN_CLASS);
   ck_assert(efl_file_simple_load(efl_part(win, "background"),
                                  ELM_IMAGE_DATA_DIR"/images/logo.png", NULL));
   ck_assert(efl_isa(efl_content_get(efl_part(win, "background")), EFL_GFX_IMAGE_INTERFACE));
   efl_unref(win);
}
EFL_END_TEST

static Eo *_bg_other = NULL;

static void
_bg_replace_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Eo *win = data;
   Eo *other = efl_add(EFL_CANVAS_RECTANGLE_CLASS, win);

   efl_wref_add(other, &_bg_other);
   // (a callback of the background that goes sets another one)
   efl_content_set(efl_part(win, "background"), other);
}

// Setting a background deletes the one there, a refused one leaves the part
// empty, and what a callback of the deleted one sets does not outlive the one
// that is set.
EFL_START_TEST(efl_ui_win_test_background_replace)
{
   Efl_Ui_Win *win;
   Eo *a, *b, *c, *got_a = NULL, *got_b = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   a = efl_add(EFL_CANVAS_RECTANGLE_CLASS, win);
   efl_wref_add(a, &got_a);
   ck_assert(efl_content_set(efl_part(win, "background"), a));

   // refused: empty, the old one gone, and nothing is left half attached
   EXPECT_ERROR_START;
   ck_assert(!efl_content_set(efl_part(win, "background"), win));
   EXPECT_ERROR_END;
   ck_assert_ptr_eq(efl_content_get(efl_part(win, "background")), NULL);
   ck_assert_ptr_eq(got_a, NULL);

   // a callback of the replaced one sets another background: that one goes too
   b = efl_add(EFL_CANVAS_RECTANGLE_CLASS, win);
   efl_wref_add(b, &got_b);
   efl_event_callback_add(b, EFL_EVENT_DEL, _bg_replace_cb, win);
   ck_assert(efl_content_set(efl_part(win, "background"), b));
   c = efl_add(EFL_CANVAS_RECTANGLE_CLASS, win);
   ck_assert(efl_content_set(efl_part(win, "background"), c));
   ck_assert_ptr_eq(got_b, NULL);
   ck_assert_ptr_eq(efl_content_get(efl_part(win, "background")), c);
   ck_assert_ptr_eq(_bg_other, NULL);
   efl_unref(win);
}
EFL_END_TEST

// A part proxy that no call ever used: efl_part() armed it to drop its extra ref
// at the end of its next call, and the next call is its own deletion with the
// window. It must be released once, not twice.
EFL_START_TEST(efl_ui_win_test_part_proxy_unused)
{
   Efl_Ui_Win *win;

   win = efl_new(EFL_UI_WIN_CLASS);
   ck_assert_ptr_ne(efl_part(win, "background"), NULL);
   fail_on_errors_setup();
   evas_object_del(win);
   fail_on_errors_teardown();
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_type)
{
   Efl_Ui_Win *win;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   ck_assert_int_eq(efl_ui_win_type_get(win), EFL_UI_WIN_TYPE_BASIC);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_content_replaced)
{
   Efl_Ui_Win *win;
   Eo *a, *b;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_content_set(win, a);
   ck_assert_ptr_eq(efl_content_get(win), a);
   efl_content_set(win, b);
   ck_assert_ptr_eq(efl_content_get(win), b);

   // the replaced content is deleted, as Efl.Ui.Layout does
   ck_assert(!efl_alive_get(a));
   ck_assert_ptr_eq(efl_content_get(win), b);

   efl_content_set(win, NULL);
   ck_assert_ptr_eq(efl_content_get(win), NULL);
}
EFL_END_TEST

static void
_count_inc(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *count = data;
   (*count)++;
}

static void
_feed_render(Efl_Ui_Win *win)
{
   Evas *e = evas_object_evas_get(win);
   Eo *r = efl_add(EFL_CANVAS_RECTANGLE_CLASS, e);

   efl_gfx_entity_size_set(r, EINA_SIZE2D(10, 10));
   efl_gfx_entity_visible_set(r, EINA_TRUE);
   evas_render(e);
   efl_del(r);
   evas_render(e);
}

static void
_canvas_pointer_emit(Evas *e, const Efl_Event_Description *desc,
                     Efl_Pointer_Action action, int touch_id)
{
   Eo *p = efl_add_ref(EFL_INPUT_POINTER_CLASS, e);

   efl_input_pointer_action_set(p, action);
   efl_input_pointer_touch_id_set(p, touch_id);
   efl_input_pointer_position_set(p, EINA_POSITION2D(50, 50));
   efl_input_pointer_button_set(p, 1);
   efl_event_callback_call(e, desc, p);
   efl_unref(p);
}

static void
_canvas_key_emit(Evas *e, const Efl_Event_Description *desc, Eina_Bool down)
{
   Eo *k = efl_add_ref(EFL_INPUT_KEY_CLASS, e);

   efl_input_key_pressed_set(k, down);
   efl_input_key_name_set(k, "a");
   efl_input_key_sym_set(k, "a");
   efl_input_key_string_set(k, "a");
   efl_input_key_code_set(k, 0x61);
   efl_event_callback_call(e, desc, k);
   efl_unref(k);
}

EFL_START_TEST(efl_ui_win_test_event_added_at_construction)
{
   int render = 0, focus = 0, key = 0, pdown = 0, fdown = 0;
   Efl_Ui_Win *win;
   Ecore_Evas *ee;
   Evas *e;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC),
                 efl_event_callback_add(efl_added, EFL_CANVAS_SCENE_EVENT_RENDER_PRE, _count_inc, &render),
                 efl_event_callback_add(efl_added, EFL_CANVAS_SCENE_EVENT_SCENE_FOCUS_IN, _count_inc, &focus),
                 efl_event_callback_add(efl_added, EFL_EVENT_POINTER_DOWN, _count_inc, &pdown),
                 efl_event_callback_add(efl_added, EFL_EVENT_FINGER_DOWN, _count_inc, &fdown),
                 efl_event_callback_add(efl_added, EFL_EVENT_KEY_DOWN, _count_inc, &key));
   ck_assert_ptr_ne(win, NULL);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   e = evas_object_evas_get(win);
   ee = ecore_evas_ecore_evas_get(e);

   _feed_render(win);
   ck_assert_int_gt(render, 0);

   ecore_evas_focus_set(ee, EINA_FALSE);
   ecore_evas_focus_set(ee, EINA_TRUE);
   ck_assert_int_eq(focus, 1);

   _canvas_pointer_emit(e, EFL_EVENT_POINTER_DOWN, EFL_POINTER_ACTION_DOWN, 0);
   ck_assert_int_eq(pdown, 1);
   _canvas_pointer_emit(e, EFL_EVENT_FINGER_DOWN, EFL_POINTER_ACTION_DOWN, 1);
   ck_assert_int_eq(fdown, 1);

   /* emitted on the canvas, as ecore_evas does, with the window not focused */
   evas_object_focus_set(win, EINA_FALSE);
   _canvas_key_emit(e, EFL_EVENT_KEY_DOWN, EINA_TRUE);
   ck_assert_int_eq(key, 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_event_add_del_before_finalize)
{
   int first = 0, second = 0;
   Efl_Ui_Win *win;
   Ecore_Evas *ee;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC),
                 efl_event_callback_add(efl_added, EFL_CANVAS_SCENE_EVENT_SCENE_FOCUS_IN, _count_inc, &first));
   ck_assert_ptr_ne(win, NULL);
   ee = ecore_evas_ecore_evas_get(evas_object_evas_get(win));

   /* removing a construction-time callback must keep the counter sane */
   efl_event_callback_del(win, EFL_CANVAS_SCENE_EVENT_SCENE_FOCUS_IN, _count_inc, &first);
   efl_event_callback_add(win, EFL_CANVAS_SCENE_EVENT_SCENE_FOCUS_IN, _count_inc, &second);

   ecore_evas_focus_set(ee, EINA_FALSE);
   ecore_evas_focus_set(ee, EINA_TRUE);
   ck_assert_int_eq(first, 0);
   ck_assert_int_eq(second, 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_event_forward_fires_once)
{
   int pout = 0, fdown = 0, fup = 0, fmove = 0;
   Efl_Ui_Win *win;
   Evas *e;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC));
   e = evas_object_evas_get(win);

   efl_event_callback_add(win, EFL_EVENT_POINTER_OUT, _count_inc, &pout);
   efl_event_callback_add(win, EFL_EVENT_FINGER_DOWN, _count_inc, &fdown);
   efl_event_callback_add(win, EFL_EVENT_FINGER_UP, _count_inc, &fup);
   efl_event_callback_add(win, EFL_EVENT_FINGER_MOVE, _count_inc, &fmove);

   _canvas_pointer_emit(e, EFL_EVENT_POINTER_OUT, EFL_POINTER_ACTION_OUT, 0);
   _canvas_pointer_emit(e, EFL_EVENT_FINGER_DOWN, EFL_POINTER_ACTION_DOWN, 1);
   _canvas_pointer_emit(e, EFL_EVENT_FINGER_MOVE, EFL_POINTER_ACTION_MOVE, 1);
   _canvas_pointer_emit(e, EFL_EVENT_FINGER_UP, EFL_POINTER_ACTION_UP, 1);
   ck_assert_int_eq(pout, 1);
   ck_assert_int_eq(fdown, 1);
   ck_assert_int_eq(fmove, 1);
   ck_assert_int_eq(fup, 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_event_forward_no_leak)
{
   static const Efl_Event_Description *descs[4];
   unsigned int before[4], i;
   Efl_Ui_Win *win;
   Evas *e;

   descs[0] = EFL_EVENT_POINTER_DOWN;
   descs[1] = EFL_EVENT_POINTER_MOVE;
   descs[2] = EFL_EVENT_FINGER_DOWN;
   descs[3] = EFL_EVENT_KEY_DOWN;

   win = efl_add_ref(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                     efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC));
   e = evas_object_evas_get(win);
   efl_ref(e);

   /* nobody listens on the window: the canvas must not be forwarding.
    * Compare with a window nobody touched after creation. */
   for (i = 0; i < 4; i++)
     before[i] = efl_event_callback_count(e, descs[i]);
   {
      int n = 0;
      efl_event_callback_add(win, descs[0], _count_inc, &n);
      efl_event_callback_add(win, descs[2], _count_inc, &n);
      /* one forwarder for the user's handler, whatever the window itself
       * registers for */
      ck_assert_int_eq(efl_event_callback_count(e, descs[2]), before[2] + 1);
      efl_event_callback_del(win, descs[0], _count_inc, &n);
      efl_event_callback_del(win, descs[2], _count_inc, &n);
   }
   for (i = 0; i < 4; i++)
     ck_assert_int_eq(efl_event_callback_count(e, descs[i]), before[i]);

   efl_unref(e);
   efl_unref(win);
}
EFL_END_TEST

// As Efl.Content says: a content that replaces another one removes it first
// and deletes it (as a layout does; the slot is the new one's), and the
// content that is unset is given back alive and alone, holding nothing of the
// window's, so that deleting it frees it.
EFL_START_TEST(efl_ui_win_test_content_replace_and_unset)
{
   Efl_Ui_Win *win;
   Eo *a, *b, *c, *gone = NULL, *got = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   c = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_wref_add(a, &gone);
   efl_wref_add(c, &got);

   ck_assert(efl_content_set(win, a));
   ck_assert_ptr_eq(efl_content_get(win), a);
   ck_assert(efl_content_set(win, b));
   ck_assert_ptr_eq(efl_content_get(win), b);
   // the replaced content is deleted, as Efl.Ui.Layout does
   ck_assert_ptr_eq(gone, NULL);
   ck_assert_ptr_eq(efl_content_get(win), b);

   ck_assert(efl_content_set(win, c));
   ck_assert_ptr_eq(efl_content_get(win), c);
   ck_assert_ptr_eq(efl_content_unset(win), c);
   ck_assert_ptr_eq(efl_content_get(win), NULL);
   // alive, and nobody has a reference but its parent
   ck_assert_ptr_ne(got, NULL);
   ck_assert_int_eq(efl_ref_count(c), 1);
   ck_assert_ptr_ne(efl_parent_get(c), win);
   efl_del(c);
   ck_assert_ptr_eq(got, NULL);

   // and a window that has none gives none
   ck_assert_ptr_eq(efl_content_unset(win), NULL);

   // setting nothing is a replace by nothing: the content is deleted
   gone = NULL;
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_wref_add(a, &gone);
   ck_assert(efl_content_set(win, a));
   ck_assert(efl_content_set(win, NULL));
   ck_assert_ptr_eq(efl_content_get(win), NULL);
   ck_assert_ptr_eq(gone, NULL);
   efl_unref(win);
}
EFL_END_TEST

static Eo *_reenter_win, *_reenter_other;

static void
_reenter_del_cb(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   // a callback of the content that goes sets another one
   efl_content_set(_reenter_win, _reenter_other);
}

// Setting the same content twice does nothing, and an old content parented to
// another widget is deleted with no harm to that widget.
EFL_START_TEST(efl_ui_win_test_content_same_and_foreign_parent)
{
   Efl_Ui_Win *win;
   Eo *a, *b, *holder, *gone = NULL, *hold = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_wref_add(a, &gone);
   ck_assert(efl_content_set(win, a));
   ck_assert(efl_content_set(win, a));
   ck_assert_ptr_eq(efl_content_get(win), a);
   ck_assert_ptr_ne(gone, NULL);
   ck_assert(efl_alive_get(a));

   holder = efl_add(EFL_UI_BOX_CLASS, win);
   efl_wref_add(holder, &hold);
   b = efl_add(EFL_UI_BUTTON_CLASS, holder);
   ck_assert(efl_content_set(win, b));
   ck_assert_ptr_eq(gone, NULL);
   gone = NULL;
   efl_wref_add(b, &gone);
   ck_assert(efl_content_set(win, a = efl_add(EFL_UI_BUTTON_CLASS, win)));
   ck_assert_ptr_eq(gone, NULL);
   ck_assert_ptr_ne(hold, NULL);
   ck_assert_ptr_eq(efl_content_get(win), a);
   efl_weak_unref(&hold);
   efl_unref(win);
}
EFL_END_TEST

// A content that is a child of the current one (packed in it) is taken out of
// it before the old content goes: it survives as the new content, and only
// what remains of the old one is deleted.
EFL_START_TEST(efl_ui_win_test_content_replaced_by_its_child)
{
   Efl_Ui_Win *win;
   Eo *box, *inner, *x, *y, *box_gone = NULL, *x_alive = NULL, *y_gone = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   box = efl_add(EFL_UI_BOX_CLASS, win);
   x = efl_add(EFL_UI_BUTTON_CLASS, box);
   y = efl_add(EFL_UI_BUTTON_CLASS, box);
   efl_wref_add(box, &box_gone);
   efl_wref_add(x, &x_alive);
   efl_wref_add(y, &y_gone);
   efl_pack_end(box, x);
   efl_pack_end(box, y);
   ck_assert(efl_content_set(win, box));

   ck_assert(efl_content_set(win, x));
   ck_assert_ptr_eq(efl_content_get(win), x);
   ck_assert(efl_alive_get(x));
   ck_assert_ptr_ne(x_alive, NULL);
   ck_assert_ptr_eq(box_gone, NULL);
   ck_assert_ptr_eq(y_gone, NULL);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(x), win);

   ck_assert_ptr_eq(efl_content_unset(win), x);
   ck_assert(efl_alive_get(x));
   efl_del(x);

   // the same from deeper in the old content
   box = efl_add(EFL_UI_BOX_CLASS, win);
   inner = efl_add(EFL_UI_BOX_CLASS, box);
   x = efl_add(EFL_UI_BUTTON_CLASS, inner);
   efl_pack_end(box, inner);
   efl_pack_end(inner, x);
   ck_assert(efl_content_set(win, box));
   ck_assert(efl_content_set(win, x));
   ck_assert_ptr_eq(efl_content_get(win), x);
   ck_assert(efl_alive_get(x));
   efl_unref(win);
}
EFL_END_TEST

// The legacy box and table keep what is packed in them as members of their
// own canvas group, which deletes its members with the box: a content packed
// there must be taken out of it too, whoever its Eo parent is.
static void
_content_replaced_by_its_legacy_child(Eina_Bool use_table, Eina_Bool parent_is_win)
{
   Efl_Ui_Win *win;
   Eo *old, *x, *old_gone = NULL, *x_alive = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   old = use_table ? elm_table_add(win) : elm_box_add(win);
   x = elm_button_add(parent_is_win ? win : old);
   efl_wref_add(old, &old_gone);
   efl_wref_add(x, &x_alive);
   if (use_table) elm_table_pack(old, x, 0, 0, 1, 1);
   else elm_box_pack_end(old, x);
   ck_assert(efl_content_set(win, old));

   ck_assert(efl_content_set(win, x));
   ck_assert_ptr_eq(efl_content_get(win), x);
   ck_assert_ptr_ne(x_alive, NULL);
   ck_assert(efl_alive_get(x));
   ck_assert_ptr_eq(old_gone, NULL);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(x), win);
   efl_weak_unref(&x_alive);
   efl_unref(win);
}

EFL_START_TEST(efl_ui_win_test_content_replaced_by_its_legacy_box)
{
   _content_replaced_by_its_legacy_child(EINA_FALSE, EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_content_replaced_by_its_legacy_box_win_parent)
{
   _content_replaced_by_its_legacy_child(EINA_FALSE, EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_content_replaced_by_its_legacy_table)
{
   _content_replaced_by_its_legacy_child(EINA_TRUE, EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_content_replaced_by_its_legacy_table_win_parent)
{
   _content_replaced_by_its_legacy_child(EINA_TRUE, EINA_TRUE);
}
EFL_END_TEST

static void
_count_errors(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
              const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
              int line EINA_UNUSED, const char *fmt EINA_UNUSED,
              void *data, va_list args EINA_UNUSED)
{
   int *errors = data;

   if (level <= EINA_LOG_LEVEL_ERR) (*errors)++;
}

// The legacy grid keeps its children in its canvas group as well: taking one
// out of it as window content must not leave the dying grid holding it.
EFL_START_TEST(efl_ui_win_test_content_replaced_by_its_legacy_grid)
{
   Efl_Ui_Win *win;
   Eo *old, *x, *old_gone = NULL, *x_alive = NULL;
   int errors = 0;

   win = efl_new(EFL_UI_WIN_CLASS);
   old = elm_grid_add(win);
   x = elm_button_add(old);
   efl_wref_add(old, &old_gone);
   efl_wref_add(x, &x_alive);
   elm_grid_pack(old, x, 0, 0, 10, 10);
   ck_assert(efl_content_set(win, old));

   eina_log_print_cb_set(_count_errors, &errors);
   ck_assert(efl_content_set(win, x));
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
   ck_assert_ptr_eq(efl_content_get(win), x);
   ck_assert_ptr_ne(x_alive, NULL);
   ck_assert_ptr_eq(old_gone, NULL);
   efl_weak_unref(&x_alive);
   efl_unref(win);
}
EFL_END_TEST

// A callback holding an Evas reference on the content keeps it alive while the
// window replaces it, and it goes when the reference is dropped.
EFL_START_TEST(efl_ui_win_test_content_replace_keeps_evas_ref)
{
   Efl_Ui_Win *win;
   Eo *a, *b, *gone = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_wref_add(a, &gone);
   ck_assert(efl_content_set(win, a));
   evas_object_ref(a);
   ck_assert(efl_content_set(win, b));
   ck_assert_ptr_eq(efl_content_get(win), b);
   ck_assert_ptr_ne(gone, NULL);
   ck_assert(!efl_invalidated_get(a));
   evas_object_unref(a);
   ck_assert_ptr_eq(gone, NULL);
   efl_unref(win);
}
EFL_END_TEST

// A callback of the content that goes may set another content: the window
// ends with one content, the last one set, held once.
EFL_START_TEST(efl_ui_win_test_content_replace_reentrant)
{
   Efl_Ui_Win *win;
   Eo *a, *b, *c, *gone = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   c = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_wref_add(b, &gone);
   ck_assert(efl_content_set(win, a));
   _reenter_win = win;
   _reenter_other = b;
   efl_event_callback_add(a, EFL_EVENT_DEL, _reenter_del_cb, NULL);
   efl_event_callback_add(a, EFL_EVENT_INVALIDATE, _reenter_del_cb, NULL);
   ck_assert(efl_content_set(win, c));
   ck_assert_ptr_eq(efl_content_get(win), c);
   // what the callback set went, and left nothing behind
   ck_assert_ptr_eq(gone, NULL);
   ck_assert_ptr_eq(efl_content_unset(win), c);
   ck_assert_ptr_eq(efl_content_get(win), NULL);
   efl_unref(win);
}
EFL_END_TEST

static void
_del_other_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   efl_del(data);
}

// A callback of the content that goes may delete the content that replaces
// it: the call fails, and the window is left empty rather than holding a dead
// object.
EFL_START_TEST(efl_ui_win_test_content_replace_by_a_deleted_one)
{
   Efl_Ui_Win *win;
   Eo *a, *b;

   win = efl_new(EFL_UI_WIN_CLASS);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   ck_assert(efl_content_set(win, a));
   efl_event_callback_add(a, EFL_EVENT_INVALIDATE, _del_other_cb, b);

   EXPECT_ERROR_START;
   ck_assert(!efl_content_set(win, b));
   EXPECT_ERROR_END;
   ck_assert_ptr_eq(efl_content_get(win), NULL);
   efl_unref(win);
}
EFL_END_TEST

// The background part follows the same contract: unset, it comes back alive
// and holding nothing of the window's, so that deleting it frees it.
EFL_START_TEST(efl_ui_win_test_background_unset)
{
   Efl_Ui_Win *win;
   Eo *rect, *got = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   rect = efl_add(EFL_CANVAS_RECTANGLE_CLASS, win);
   efl_wref_add(rect, &got);
   ck_assert(efl_content_set(efl_part(win, "background"), rect));
   ck_assert_ptr_eq(efl_content_get(efl_part(win, "background")), rect);

   ck_assert_ptr_eq(efl_content_unset(efl_part(win, "background")), rect);
   ck_assert_ptr_eq(efl_content_get(efl_part(win, "background")), NULL);
   // alive, and nobody has a reference but its parent, which is not the window
   ck_assert_ptr_ne(got, NULL);
   ck_assert(!efl_invalidating_get(rect));
   ck_assert(!efl_invalidated_get(rect));
   ck_assert_int_eq(efl_ref_count(rect), 1);
   ck_assert_ptr_ne(efl_parent_get(rect), win);
   efl_del(rect);
   ck_assert_ptr_eq(got, NULL);

   // and a window that has none gives none
   ck_assert_ptr_eq(efl_content_unset(efl_part(win, "background")), NULL);
   efl_unref(win);
}
EFL_END_TEST

// A content the window cannot take (itself) is refused: the window is left empty,
// the previous content having been replaced first.
EFL_START_TEST(efl_ui_win_test_content_replace_refused)
{
   Efl_Ui_Win *win;
   Eo *a, *gone = NULL;

   win = efl_new(EFL_UI_WIN_CLASS);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_wref_add(a, &gone);
   ck_assert(efl_content_set(win, a));

   // a content that is refused leaves the window empty, as the contract says
   // and as Efl.Ui.Layout does: the one it had is gone
   EXPECT_ERROR_START;
   ck_assert(!efl_content_set(win, win));
   EXPECT_ERROR_END;
   ck_assert_ptr_eq(efl_content_get(win), NULL);
   ck_assert_ptr_eq(gone, NULL);
   efl_unref(win);
}
EFL_END_TEST

/* The window's background is the background part every widget has, with a
 * window's extras: a colour, an image file, image calls on that image, and
 * a content of its own. */
EFL_START_TEST(efl_ui_win_test_background_part)
{
   Efl_Ui_Win *win;
   Eo *bg, *rect;
   int r, g, b, a;

   win = efl_new(EFL_UI_WIN_CLASS);
   ck_assert(efl_isa(efl_part(win, "background"), EFL_UI_WIDGET_PART_BG_CLASS));

   efl_gfx_color_set(efl_part(win, "background"), 10, 20, 30, 255);
   efl_gfx_color_get(efl_part(win, "background"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 10);
   ck_assert_int_eq(b, 30);

   ck_assert(efl_file_simple_load(efl_part(win, "background"),
                                  ELM_IMAGE_DATA_DIR"/images/logo.png", NULL));
   bg = efl_content_get(efl_part(win, "background"));
   ck_assert(efl_isa(bg, EFL_GFX_IMAGE_INTERFACE));
   efl_gfx_image_scale_method_set(efl_part(win, "background"),
                                  EFL_GFX_IMAGE_SCALE_METHOD_FIT);
   ck_assert_int_eq(efl_gfx_image_scale_method_get(bg), EFL_GFX_IMAGE_SCALE_METHOD_FIT);

   rect = efl_add(EFL_CANVAS_RECTANGLE_CLASS, win);
   ck_assert(efl_content_set(efl_part(win, "background"), rect));
   ck_assert_ptr_eq(efl_content_get(efl_part(win, "background")), rect);

   efl_unref(win);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_autodel)
{
   Efl_Ui_Win *win;

   win = efl_new(EFL_UI_WIN_CLASS);
   ck_assert_int_eq(efl_ui_win_autodel_get(win), EINA_FALSE);
   efl_ui_win_autodel_set(win, EINA_TRUE);
   ck_assert_int_eq(efl_ui_win_autodel_get(win), EINA_TRUE);
   ck_assert_int_eq(elm_win_autodel_get(win), EINA_TRUE);
   efl_ui_win_autodel_set(win, EINA_FALSE);
   ck_assert_int_eq(efl_ui_win_autodel_get(win), EINA_FALSE);
   ck_assert_int_eq(elm_win_autodel_get(win), EINA_FALSE);
   efl_unref(win);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_construction_options)
{
   Efl_Ui_Win *win;

   win = efl_add_ref(EFL_UI_WIN_CLASS, NULL,
                     efl_ui_win_name_set(efl_added, "construction"),
                     efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_DIALOG_BASIC),
                     efl_text_set(efl_added, "Title"),
                     efl_ui_win_autodel_set(efl_added, EINA_TRUE),
                     efl_ui_win_autohide_set(efl_added, EINA_TRUE));
   ck_assert_ptr_ne(win, NULL);
   ck_assert_str_eq(efl_ui_win_name_get(win), "construction");
   ck_assert_int_eq(efl_ui_win_type_get(win), EFL_UI_WIN_TYPE_DIALOG_BASIC);
   ck_assert_str_eq(efl_text_get(win), "Title");
   ck_assert_int_eq(efl_ui_win_autodel_get(win), EINA_TRUE);
   ck_assert_int_eq(efl_ui_win_autohide_get(win), EINA_TRUE);
   efl_unref(win);

   win = efl_add_ref(EFL_UI_WIN_CLASS, NULL,
                     efl_ui_win_name_set(efl_added, "plain"));
   ck_assert_int_eq(efl_ui_win_type_get(win), EFL_UI_WIN_TYPE_BASIC);
   ck_assert_int_eq(efl_ui_win_autodel_get(win), EINA_FALSE);
   ck_assert_int_eq(efl_ui_win_autohide_get(win), EINA_FALSE);
   efl_unref(win);
}
EFL_END_TEST

/* The acceleration properties, and what they come to in the configuration's
 * syntax, which is what legacy code still reads back. */
EFL_START_TEST(efl_ui_win_test_accel)
{
   Efl_Ui_Win *win;

   win = efl_add_ref(EFL_UI_WIN_CLASS, NULL,
                     efl_ui_win_name_set(efl_added, "accel"),
                     efl_ui_win_accel_set(efl_added, EFL_UI_WIN_ACCEL_HARDWARE),
                     efl_ui_win_gl_depth_set(efl_added, 24),
                     efl_ui_win_gl_stencil_set(efl_added, 8),
                     efl_ui_win_gl_msaa_set(efl_added, EFL_UI_WIN_GL_MSAA_MID));
   ck_assert_ptr_ne(win, NULL);
   ck_assert_int_eq(efl_ui_win_accel_get(win), EFL_UI_WIN_ACCEL_HARDWARE);
   ck_assert_int_eq(efl_ui_win_gl_depth_get(win), 24);
   ck_assert_int_eq(efl_ui_win_gl_stencil_get(win), 8);
   ck_assert_int_eq(efl_ui_win_gl_msaa_get(win), EFL_UI_WIN_GL_MSAA_MID);
   ck_assert_str_eq(elm_win_accel_preference_get(win), "hw:depth24:stencil8:msaa_mid");

   EXPECT_ERROR_START;
   efl_ui_win_accel_set(win, EFL_UI_WIN_ACCEL_SOFTWARE);
   efl_ui_win_gl_depth_set(win, 16);
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_ui_win_accel_get(win), EFL_UI_WIN_ACCEL_HARDWARE);
   ck_assert_int_eq(efl_ui_win_gl_depth_get(win), 24);
   efl_unref(win);

   win = efl_add_ref(EFL_UI_WIN_CLASS, NULL,
                     efl_ui_win_name_set(efl_added, "soft"),
                     efl_ui_win_accel_set(efl_added, EFL_UI_WIN_ACCEL_SOFTWARE),
                     efl_ui_win_gl_depth_set(efl_added, 24));
   ck_assert_str_eq(elm_win_accel_preference_get(win), "none");
   efl_unref(win);

   win = efl_add_ref(EFL_UI_WIN_CLASS, NULL,
                     efl_ui_win_name_set(efl_added, "negative"),
                     efl_ui_win_accel_set(efl_added, EFL_UI_WIN_ACCEL_HARDWARE),
                     efl_ui_win_gl_depth_set(efl_added, -1),
                     efl_ui_win_gl_stencil_set(efl_added, -1));
   ck_assert_int_eq(efl_ui_win_gl_depth_get(win), 0);
   ck_assert_int_eq(efl_ui_win_gl_stencil_get(win), 0);
   ck_assert_str_eq(elm_win_accel_preference_get(win), "hw");
   efl_unref(win);

   /* nothing asked for: the configuration decides, no buffers, no multisampling */
   win = efl_add_ref(EFL_UI_WIN_CLASS, NULL, efl_ui_win_name_set(efl_added, "plain"));
   ck_assert_int_eq(efl_ui_win_accel_get(win), EFL_UI_WIN_ACCEL_DEFAULT);
   ck_assert_int_eq(efl_ui_win_gl_depth_get(win), 0);
   ck_assert_int_eq(efl_ui_win_gl_stencil_get(win), 0);
   ck_assert_int_eq(efl_ui_win_gl_msaa_get(win), EFL_UI_WIN_GL_MSAA_NONE);
   efl_unref(win);
}
EFL_END_TEST

/* One level of multisampling, one suffix: a table of suffixes indexed the
 * wrong way round would still give back what was set. */
EFL_START_TEST(efl_ui_win_test_accel_msaa_string)
{
   static const struct
   {
      Efl_Ui_Win_Gl_Msaa msaa;
      const char *pref;
   } levels[] = {
      { EFL_UI_WIN_GL_MSAA_NONE, "hw" },
      { EFL_UI_WIN_GL_MSAA_LOW, "hw:msaa_low" },
      { EFL_UI_WIN_GL_MSAA_MID, "hw:msaa_mid" },
      { EFL_UI_WIN_GL_MSAA_HIGH, "hw:msaa_high" },
   };
   Efl_Ui_Win *win;
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(levels); i++)
     {
        win = efl_add_ref(EFL_UI_WIN_CLASS, NULL,
                          efl_ui_win_name_set(efl_added, "msaa"),
                          efl_ui_win_accel_set(efl_added, EFL_UI_WIN_ACCEL_HARDWARE),
                          efl_ui_win_gl_msaa_set(efl_added, levels[i].msaa));
        ck_assert_int_eq(efl_ui_win_gl_msaa_get(win), levels[i].msaa);
        ck_assert_str_eq(elm_win_accel_preference_get(win), levels[i].pref);
        efl_unref(win);
     }
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_accel_out_of_range)
{
   Efl_Ui_Win *win;

   EXPECT_ERROR_START;
   win = efl_add_ref(EFL_UI_WIN_CLASS, NULL,
                     efl_ui_win_name_set(efl_added, "range"),
                     efl_ui_win_accel_set(efl_added, EFL_UI_WIN_ACCEL_HARDWARE),
                     efl_ui_win_gl_msaa_set(efl_added, EFL_UI_WIN_GL_MSAA_LOW),
                     efl_ui_win_accel_set(efl_added, (Efl_Ui_Win_Accel)-1),
                     efl_ui_win_gl_msaa_set(efl_added, (Efl_Ui_Win_Gl_Msaa)7));
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_ui_win_accel_get(win), EFL_UI_WIN_ACCEL_HARDWARE);
   ck_assert_int_eq(efl_ui_win_gl_msaa_get(win), EFL_UI_WIN_GL_MSAA_LOW);
   ck_assert_str_eq(elm_win_accel_preference_get(win), "hw:msaa_low");
   efl_unref(win);
}
EFL_END_TEST

/* With the buffer engine forced, the engine named by ELM_ENGINE is only
 * tried first when the window ends up hardware accelerated. Otherwise the
 * list starts with the X11 engine, which is not a buffer. */
EFL_START_TEST(efl_ui_win_test_accel_environment_wins)
{
   Efl_Ui_Win *win;
   Eina_Stringshare *preferred;
   Ecore_Evas *ee;

   if (eina_streq(getenv("ELM_ENGINE"), "buffer"))
     {
        preferred = eina_stringshare_add(elm_config_preferred_engine_get());
        elm_config_preferred_engine_set(NULL);
        setenv("ELM_ACCEL", "hw", 1);

        win = efl_add_ref(EFL_UI_WIN_CLASS, NULL,
                          efl_ui_win_name_set(efl_added, "environment"),
                          efl_ui_win_accel_set(efl_added, EFL_UI_WIN_ACCEL_SOFTWARE));

        unsetenv("ELM_ACCEL");
        elm_config_preferred_engine_set(preferred);
        eina_stringshare_del(preferred);

        ck_assert_ptr_ne(win, NULL);
        ck_assert_str_eq(elm_win_accel_preference_get(win), "none");
        ee = ecore_evas_ecore_evas_get(evas_object_evas_get(win));
        ck_assert_str_eq(ecore_evas_engine_name_get(ee), "buffer");
        efl_unref(win);
     }
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_focus_skip)
{
   Efl_Ui_Win *win;

   win = efl_new(EFL_UI_WIN_CLASS);
   ck_assert_int_eq(efl_ui_win_focus_skip_get(win), EINA_FALSE);
   efl_ui_win_focus_skip_set(win, EINA_TRUE);
   ck_assert_int_eq(efl_ui_win_focus_skip_get(win), EINA_TRUE);
   efl_ui_win_focus_skip_set(win, EINA_FALSE);
   ck_assert_int_eq(efl_ui_win_focus_skip_get(win), EINA_FALSE);
   efl_unref(win);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_win_test_config)
{
   Eo *win;
   Eina_Value *v;
   int threshold = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   /* Efl.Ui.Win composites Efl.Config, so the window answers configuration
    * queries itself rather than the application having to find the global
    * config object. This is the round trip an application would do.
    */
   v = eina_value_util_int_new(42);
   ck_assert(efl_config_set(win, "scroll_thumbscroll_threshold", v));
   eina_value_free(v);

   v = efl_config_get(win, "scroll_thumbscroll_threshold");
   ck_assert_ptr_ne(v, NULL);
   ck_assert(eina_value_int_get(v, &threshold));
   ck_assert_int_eq(threshold, 42);
   eina_value_free(v);

   /* a name nothing knows about is refused rather than misbehaving */
   v = eina_value_util_int_new(1);
   ck_assert(!efl_config_set(win, "a-config-key-that-does-not-exist", v));
   eina_value_free(v);
}
EFL_END_TEST

void
efl_ui_test_win(TCase *tc)
{
   tcase_add_test(tc, efl_ui_win_test_event_added_at_construction);
   tcase_add_test(tc, efl_ui_win_test_event_add_del_before_finalize);
   tcase_add_test(tc, efl_ui_win_test_event_forward_fires_once);
   tcase_add_test(tc, efl_ui_win_test_event_forward_no_leak);
   tcase_add_test(tc, efl_ui_win_test_scene_focus);
   tcase_add_test(tc, efl_ui_win_test_object_focus);
   tcase_add_test(tc, efl_ui_win_test_object_focus);
   tcase_add_test(tc, efl_ui_win_test_efl_input_interface_focus);
   tcase_add_test(tc, efl_ui_win_test_efl_input_interface_key_down);
   tcase_add_test(tc, efl_ui_win_test_efl_input_interface_pointer_move);
   tcase_add_test(tc, efl_ui_win_test_efl_input_interface_pointer_down);
   tcase_add_test(tc, efl_ui_win_test_efl_input_interface_pointer_up);
   tcase_add_test(tc, efl_ui_win_test_efl_input_interface_pointer_in_out);
   tcase_add_test(tc, efl_ui_win_test_efl_input_interface_pointer_wheel);
   tcase_add_test(tc, efl_ui_win_test_efl_input_interface_pointer_cancel);
   tcase_add_test(tc, efl_ui_win_test_background_load);
   tcase_add_test(tc, efl_ui_win_test_device_added_removed);
   tcase_add_test(tc, efl_ui_win_test_pointer_iterate_seats);
   tcase_add_test(tc, efl_ui_win_test_rotation_normalized);
   tcase_add_test(tc, efl_ui_win_test_focus_skip);
   tcase_add_test(tc, efl_ui_win_test_type);
   tcase_add_test(tc, efl_ui_win_test_content_replaced);
   tcase_add_test(tc, efl_ui_win_test_part_proxy_unused);
   tcase_add_test(tc, efl_ui_win_test_background_replace);
   tcase_add_test(tc, efl_ui_win_test_content_replace_and_unset);
   tcase_add_test(tc, efl_ui_win_test_content_same_and_foreign_parent);
   tcase_add_test(tc, efl_ui_win_test_content_replaced_by_its_child);
   tcase_add_test(tc, efl_ui_win_test_content_replaced_by_its_legacy_box);
   tcase_add_test(tc, efl_ui_win_test_content_replaced_by_its_legacy_box_win_parent);
   tcase_add_test(tc, efl_ui_win_test_content_replaced_by_its_legacy_table);
   tcase_add_test(tc, efl_ui_win_test_content_replaced_by_its_legacy_table_win_parent);
   tcase_add_test(tc, efl_ui_win_test_content_replaced_by_its_legacy_grid);
   tcase_add_test(tc, efl_ui_win_test_content_replace_keeps_evas_ref);
   tcase_add_test(tc, efl_ui_win_test_content_replace_reentrant);
   tcase_add_test(tc, efl_ui_win_test_content_replace_by_a_deleted_one);
   tcase_add_test(tc, efl_ui_win_test_background_unset);
   tcase_add_test(tc, efl_ui_win_test_content_replace_refused);
   tcase_add_test(tc, efl_ui_win_test_background_part);
   tcase_add_test(tc, efl_ui_win_test_autodel);
   tcase_add_test(tc, efl_ui_win_test_construction_options);
   tcase_add_test(tc, efl_ui_win_test_accel);
   tcase_add_test(tc, efl_ui_win_test_accel_msaa_string);
   tcase_add_test(tc, efl_ui_win_test_accel_out_of_range);
   tcase_add_test(tc, efl_ui_win_test_accel_environment_wins);
   tcase_add_test(tc, efl_ui_win_test_config);
}
