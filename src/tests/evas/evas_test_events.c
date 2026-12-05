#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>

#define EFL_INTERNAL_UNSTABLE
#include <Evas.h>
#include <Evas_Internal.h>
#include <Ecore_Evas.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

static void
_mouse_down_cb(void *data, Evas *e EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   int *val = data;
   ck_assert_int_eq(*val, 0);
   *val = 1;
}

EFL_START_TEST(evas_test_events_frozen_mouse_up)
{
   Evas *evas;
   Evas_Object *rect;
   static int callback_called = 0;
   evas = EVAS_TEST_INIT_EVAS();
   rect = evas_object_rectangle_add(evas);
   evas_object_event_callback_add(rect, EVAS_CALLBACK_MOUSE_DOWN, _mouse_down_cb, &callback_called);
   evas_object_event_callback_add(rect, EVAS_CALLBACK_MOUSE_UP, _mouse_down_cb, &callback_called);
   evas_object_resize(rect, 500, 500);
   evas_object_show(rect);

   evas_event_feed_mouse_in(evas, 0, NULL);
   evas_event_feed_mouse_move(evas, 100, 100, 0, NULL);
   evas_event_feed_mouse_down(evas, 1, 0, 0, NULL);
   ck_assert_int_eq(callback_called, 1);
   callback_called = 0;
   evas_object_freeze_events_set(rect, 1);
   evas_event_feed_mouse_up(evas, 1, 0, 0, NULL);
   ck_assert_int_eq(callback_called, 0);
}
EFL_END_TEST

static void _touch_feed(Evas *evas, Efl_Input_Device *dev, Efl_Pointer_Action action, int id, double x, double y);

/* A seat with a mouse of its own, so that it has pointer data to feed. */
typedef struct
{
   Efl_Input_Device *seat;
   Efl_Input_Device *mouse;
   Efl_Input_Device *keyboard;
} Test_Seat;

static void
_test_seat_add(Evas *evas, Test_Seat *ts, const char *name)
{
   ts->seat = evas_device_add_full(evas, name, "a test seat", NULL, NULL,
                                   EVAS_DEVICE_CLASS_SEAT,
                                   EVAS_DEVICE_SUBCLASS_NONE);
   ck_assert_ptr_ne(ts->seat, NULL);
   ts->mouse = evas_device_add_full(evas, name, "a test mouse", ts->seat, NULL,
                                    EVAS_DEVICE_CLASS_MOUSE,
                                    EVAS_DEVICE_SUBCLASS_NONE);
   ck_assert_ptr_ne(ts->mouse, NULL);
   ts->keyboard = NULL;
   /* a pointer outside the canvas gets no move events */
   _touch_feed(evas, ts->mouse, EFL_POINTER_ACTION_IN, 0, 0, 0);
}

static void
_test_seat_with_keyboard_add(Evas *evas, Test_Seat *ts, const char *name)
{
   _test_seat_add(evas, ts, name);
   ts->keyboard = evas_device_add_full(evas, name, "a test keyboard", ts->seat,
                                       NULL, EVAS_DEVICE_CLASS_KEYBOARD,
                                       EVAS_DEVICE_SUBCLASS_NONE);
   ck_assert_ptr_ne(ts->keyboard, NULL);
}

static void
_test_seat_del(Test_Seat *ts)
{
   if (ts->keyboard) evas_device_del(ts->keyboard);
   evas_device_del(ts->mouse);
   evas_device_del(ts->seat);
}

static void
_touch_feed(Evas *evas, Efl_Input_Device *dev, Efl_Pointer_Action action,
            int id, double x, double y)
{
   const Efl_Event_Description *desc;
   Efl_Input_Pointer *ptr;

   switch (action)
     {
      case EFL_POINTER_ACTION_DOWN: desc = EFL_EVENT_POINTER_DOWN; break;
      case EFL_POINTER_ACTION_IN: desc = EFL_EVENT_POINTER_IN; break;
      case EFL_POINTER_ACTION_OUT: desc = EFL_EVENT_POINTER_OUT; break;
      case EFL_POINTER_ACTION_UP: desc = EFL_EVENT_POINTER_UP; break;
      case EFL_POINTER_ACTION_CANCEL: desc = EFL_EVENT_POINTER_CANCEL; break;
      default: desc = EFL_EVENT_POINTER_MOVE; break;
     }

   ptr = efl_add(EFL_INPUT_POINTER_CLASS, evas);
   efl_input_device_set(ptr, dev);
   efl_input_pointer_touch_id_set(ptr, id);
   efl_input_pointer_position_set(ptr, EINA_POSITION2D(x, y));
   efl_input_pointer_action_set(ptr, action);
   efl_event_callback_call(evas, desc, ptr);
   efl_del(ptr);
}

static void
_touch_check(Evas *evas, Efl_Input_Device *seat, unsigned int n, int id,
             double x, double y)
{
   Evas_Touch_Point_State state;
   double px, py;
   int pid;

   ck_assert(evas_canvas_seat_touch_point_nth_get(evas, seat, n, &pid, &state,
                                                  &px, &py));
   ck_assert_int_eq(pid, id);
   ck_assert_msg(px == x, "n=%u id=%d px=%f x=%f", n, id, px, x);
   ck_assert(py == y);
}

/* The same touch id on two seats is two fingers, and each one is found,
 * moved and removed by its own seat only. */
EFL_START_TEST(evas_test_events_touch_seats_distinct)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Test_Seat a, b;

   _test_seat_add(evas, &a, "seat-a");
   _test_seat_add(evas, &b, "seat-b");

   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_DOWN, 1, 10, 10);
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_DOWN, 1, 50, 50);
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_DOWN, 2, 80, 80);

   /* the legacy list spans every seat */
   ck_assert_int_eq(evas_touch_point_list_count(evas), 3);
   ck_assert_int_eq(evas_canvas_seat_touch_point_count(evas, a.seat), 1);
   ck_assert_int_eq(evas_canvas_seat_touch_point_count(evas, b.seat), 2);
   _touch_check(evas, a.seat, 0, 1, 10, 10);
   _touch_check(evas, b.seat, 0, 1, 50, 50);
   _touch_check(evas, b.seat, 1, 2, 80, 80);

   /* moving one of them leaves the other seat's finger alone */
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_MOVE, 1, 20, 30);
   _touch_check(evas, a.seat, 0, 1, 20, 30);
   _touch_check(evas, b.seat, 0, 1, 50, 50);

   /* releasing it removes that finger and no other */
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_UP, 1, 20, 30);
   ck_assert_int_eq(evas_touch_point_list_count(evas), 2);
   ck_assert_int_eq(evas_canvas_seat_touch_point_count(evas, a.seat), 0);
   ck_assert_int_eq(evas_canvas_seat_touch_point_count(evas, b.seat), 2);
   _touch_check(evas, b.seat, 0, 1, 50, 50);

   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_UP, 1, 50, 50);
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_UP, 2, 80, 80);
   ck_assert_int_eq(evas_touch_point_list_count(evas), 0);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* An event without a device is the default seat's. */
EFL_START_TEST(evas_test_events_touch_default_seat)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Test_Seat a;

   _test_seat_add(evas, &a, "seat-a");

   _touch_feed(evas, NULL, EFL_POINTER_ACTION_DOWN, 1, 10, 10);
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_DOWN, 1, 50, 50);

   ck_assert_int_eq(evas_touch_point_list_count(evas), 2);
   ck_assert_int_eq(evas_canvas_seat_touch_point_count(evas, NULL), 1);
   ck_assert_int_eq(evas_canvas_seat_touch_point_count(evas, efl_canvas_scene_seat_default_get(evas)), 1);
   _touch_check(evas, NULL, 0, 1, 10, 10);
   _touch_check(evas, a.seat, 0, 1, 50, 50);

   _touch_feed(evas, NULL, EFL_POINTER_ACTION_UP, 1, 10, 10);
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_UP, 1, 50, 50);
   ck_assert_int_eq(evas_touch_point_list_count(evas), 0);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* A seat that goes away while it still has fingers down takes them with it,
 * and the other seats keep theirs. */
EFL_START_TEST(evas_test_events_touch_seat_removed)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Test_Seat a, b;

   _test_seat_add(evas, &a, "seat-a");
   _test_seat_add(evas, &b, "seat-b");

   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_DOWN, 1, 10, 10);
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_DOWN, 1, 50, 50);
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_DOWN, 2, 80, 80);
   ck_assert_int_eq(evas_touch_point_list_count(evas), 3);

   evas_device_del(b.mouse);
   evas_device_del(b.seat);
   ck_assert_int_eq(evas_touch_point_list_count(evas), 1);
   ck_assert_int_eq(evas_touch_point_list_nth_id_get(evas, 0), 1);
   _touch_check(evas, a.seat, 0, 1, 10, 10);

   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_UP, 1, 10, 10);
   ck_assert_int_eq(evas_touch_point_list_count(evas), 0);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* Cancelling the pointer of one seat releases the fingers of that seat only. */
EFL_START_TEST(evas_test_events_touch_cancel_one_seat)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Test_Seat a, b;

   _test_seat_add(evas, &a, "seat-a");
   _test_seat_add(evas, &b, "seat-b");

   /* the other seat's finger comes first in the list, so a cancel that walks
    * every point meets it before the fingers of the seat being cancelled */
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_DOWN, 3, 80, 80);
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_DOWN, 1, 10, 10);
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_DOWN, 2, 50, 50);

   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_CANCEL, 0, 0, 0);
   ck_assert_int_eq(evas_canvas_seat_touch_point_count(evas, a.seat), 0);
   ck_assert_int_eq(evas_canvas_seat_touch_point_count(evas, b.seat), 1);
   ck_assert_int_eq(evas_touch_point_list_count(evas), 1);
   _touch_check(evas, b.seat, 0, 3, 80, 80);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* What an object saw, counted for each of two seats. An event is credited to
 * the seat of the device it carries, which is the device itself for a seat. */
typedef struct
{
   Efl_Input_Device *seat[2];
   unsigned int count[2];
   unsigned int other;
} Seat_Hits;

static void
_seat_hit_cb(void *data, const Efl_Event *ev)
{
   Seat_Hits *hits = data;
   Efl_Input_Device *seat = efl_input_device_seat_get(efl_input_device_get(ev->info));

   if (seat == hits->seat[0]) hits->count[0]++;
   else if (seat == hits->seat[1]) hits->count[1]++;
   else hits->other++;
}

#define SEAT_HITS(a, b) { { (a).seat, (b).seat }, { 0, 0 }, 0 }

static void
_key_feed(Evas *evas, Efl_Input_Device *dev, const char *name, Eina_Bool pressed)
{
   Efl_Input_Key *key;

   key = efl_add(EFL_INPUT_KEY_CLASS, evas);
   efl_input_device_set(key, dev);
   efl_input_key_pressed_set(key, pressed);
   efl_input_key_name_set(key, name);
   efl_input_key_sym_set(key, name);
   efl_event_callback_call(evas, pressed ? EFL_EVENT_KEY_DOWN : EFL_EVENT_KEY_UP, key);
   efl_del(key);
}

/* A press or a release of the first mouse button of a seat's mouse. */
static void
_button_feed(Evas *evas, Efl_Input_Device *mouse, Eina_Bool pressed, double x, double y)
{
   Efl_Input_Pointer *ptr;

   ptr = efl_add(EFL_INPUT_POINTER_CLASS, evas);
   efl_input_device_set(ptr, mouse);
   efl_input_pointer_button_set(ptr, 1);
   efl_input_pointer_position_set(ptr, EINA_POSITION2D(x, y));
   efl_input_pointer_action_set(ptr, pressed ? EFL_POINTER_ACTION_DOWN : EFL_POINTER_ACTION_UP);
   efl_event_callback_call(evas, pressed ? EFL_EVENT_POINTER_DOWN : EFL_EVENT_POINTER_UP, ptr);
   efl_del(ptr);
}

static Evas_Object *
_seat_rect_add(Evas *evas, int x, int y, int w, int h)
{
   Evas_Object *rect = evas_object_rectangle_add(evas);

   evas_object_move(rect, x, y);
   evas_object_resize(rect, w, h);
   evas_object_show(rect);
   return rect;
}

static unsigned int
_seat_count(Evas *evas)
{
   Eina_Iterator *seats = efl_canvas_scene_seats(evas);
   Efl_Input_Device *seat;
   unsigned int count = 0;

   EINA_ITERATOR_FOREACH(seats, seat)
     {
        ck_assert_int_eq(efl_input_device_type_get(seat), EFL_INPUT_DEVICE_TYPE_SEAT);
        count++;
     }
   eina_iterator_free(seats);
   return count;
}

/* Seats are found by name and by id, and only seats are enumerated. */
EFL_START_TEST(evas_test_events_seat_lookup)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Efl_Input_Device *def = efl_canvas_scene_seat_default_get(evas);
   Test_Seat a, b;

   ck_assert_ptr_ne(def, NULL);
   ck_assert_uint_eq(_seat_count(evas), 1);

   _test_seat_with_keyboard_add(evas, &a, "seat-a");
   _test_seat_with_keyboard_add(evas, &b, "seat-b");
   efl_input_device_seat_id_set(a.seat, 2);
   efl_input_device_seat_id_set(b.seat, 3);

   /* the mice and keyboards are devices of a seat, and not seats */
   ck_assert_uint_eq(_seat_count(evas), 3);
   ck_assert_ptr_eq(efl_canvas_scene_seat_default_get(evas), def);
   ck_assert_ptr_eq(efl_input_device_seat_get(a.mouse), a.seat);
   ck_assert_ptr_eq(efl_input_device_seat_get(a.keyboard), a.seat);
   ck_assert_ptr_eq(efl_input_device_seat_get(b.mouse), b.seat);
   ck_assert_ptr_eq(efl_input_device_seat_get(b.keyboard), b.seat);
   ck_assert_ptr_eq(efl_input_device_seat_get(a.seat), a.seat);

   ck_assert_ptr_eq(efl_canvas_scene_seat_get(evas, 1), def);
   ck_assert_ptr_eq(efl_canvas_scene_seat_get(evas, 2), a.seat);
   ck_assert_ptr_eq(efl_canvas_scene_seat_get(evas, 3), b.seat);
   ck_assert_ptr_eq(efl_canvas_scene_seat_get(evas, 4), NULL);

   ck_assert_ptr_eq(efl_canvas_scene_device_get(evas, "seat-a"), a.seat);
   ck_assert_ptr_eq(efl_canvas_scene_device_get(evas, "seat-b"), b.seat);
   ck_assert_ptr_eq(efl_canvas_scene_device_get(evas, "seat-c"), NULL);
   ck_assert_ptr_eq(efl_canvas_scene_device_get(evas, NULL), NULL);

   /* a seat that goes away is not found any more, and the others stay */
   evas_device_del(b.keyboard);
   evas_device_del(b.mouse);
   evas_device_del(b.seat);
   ck_assert_uint_eq(_seat_count(evas), 2);
   ck_assert_ptr_eq(efl_canvas_scene_seat_get(evas, 3), NULL);
   ck_assert_ptr_eq(efl_canvas_scene_device_get(evas, "seat-b"), NULL);
   ck_assert_ptr_eq(efl_canvas_scene_seat_get(evas, 2), a.seat);
   ck_assert_ptr_eq(efl_canvas_scene_device_get(evas, "seat-a"), a.seat);

   _test_seat_del(&a);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

typedef struct
{
   Efl_Input_Device *added[8];
   Efl_Input_Device *changed[8];
   Efl_Input_Device *removed[8];
   unsigned int added_count;
   unsigned int changed_count;
   unsigned int removed_count;
} Device_Events;

static void
_device_event_cb(void *data, const Efl_Event *ev)
{
   Device_Events *de = data;

   if (ev->desc == EFL_CANVAS_SCENE_EVENT_DEVICE_ADDED)
     de->added[de->added_count++] = ev->info;
   else if (ev->desc == EFL_CANVAS_SCENE_EVENT_DEVICE_CHANGED)
     de->changed[de->changed_count++] = ev->info;
   else if (ev->desc == EFL_CANVAS_SCENE_EVENT_DEVICE_REMOVED)
     de->removed[de->removed_count++] = ev->info;
}

/* The canvas says which device came, changed and went, one event for each. */
EFL_START_TEST(evas_test_events_seat_device_events)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Device_Events de = { { NULL }, { NULL }, { NULL }, 0, 0, 0 };
   Test_Seat a;

   efl_event_callback_add(evas, EFL_CANVAS_SCENE_EVENT_DEVICE_ADDED, _device_event_cb, &de);
   efl_event_callback_add(evas, EFL_CANVAS_SCENE_EVENT_DEVICE_CHANGED, _device_event_cb, &de);
   efl_event_callback_add(evas, EFL_CANVAS_SCENE_EVENT_DEVICE_REMOVED, _device_event_cb, &de);

   _test_seat_with_keyboard_add(evas, &a, "seat-a");
   ck_assert_uint_eq(de.added_count, 3);
   ck_assert_ptr_eq(de.added[0], a.seat);
   ck_assert_ptr_eq(de.added[1], a.mouse);
   ck_assert_ptr_eq(de.added[2], a.keyboard);
   /* adding a device is also a change of the devices of the canvas */
   ck_assert_uint_eq(de.changed_count, 3);
   ck_assert_uint_eq(de.removed_count, 0);

   evas_device_name_set(a.seat, "seat-renamed");
   ck_assert_uint_eq(de.changed_count, 4);
   ck_assert_ptr_eq(de.changed[3], a.seat);
   ck_assert_uint_eq(de.added_count, 3);
   ck_assert_ptr_eq(efl_canvas_scene_device_get(evas, "seat-renamed"), a.seat);

   evas_device_del(a.keyboard);
   ck_assert_uint_eq(de.removed_count, 1);
   ck_assert_ptr_eq(de.removed[0], a.keyboard);
   evas_device_del(a.mouse);
   evas_device_del(a.seat);
   ck_assert_uint_eq(de.removed_count, 3);
   ck_assert_ptr_eq(de.removed[1], a.mouse);
   ck_assert_ptr_eq(de.removed[2], a.seat);
   ck_assert_uint_eq(de.added_count, 3);

   efl_event_callback_del(evas, EFL_CANVAS_SCENE_EVENT_DEVICE_ADDED, _device_event_cb, &de);
   efl_event_callback_del(evas, EFL_CANVAS_SCENE_EVENT_DEVICE_CHANGED, _device_event_cb, &de);
   efl_event_callback_del(evas, EFL_CANVAS_SCENE_EVENT_DEVICE_REMOVED, _device_event_cb, &de);
   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* Each seat has a pointer of its own: where it is, whether it is inside the
 * canvas or an object, and which object it presses. */
EFL_START_TEST(evas_test_events_seat_pointers)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *left, *right;
   Eina_Position2D pos;
   Efl_Input_Device *bare;
   Test_Seat a, b;
   Seat_Hits left_down, right_down;

   _test_seat_add(evas, &a, "seat-a");
   _test_seat_add(evas, &b, "seat-b");
   left = _seat_rect_add(evas, 0, 0, 100, 100);
   right = _seat_rect_add(evas, 120, 0, 100, 100);
   left_down = (Seat_Hits) SEAT_HITS(a, b);
   right_down = (Seat_Hits) SEAT_HITS(a, b);
   efl_event_callback_add(left, EFL_EVENT_POINTER_DOWN, _seat_hit_cb, &left_down);
   efl_event_callback_add(right, EFL_EVENT_POINTER_DOWN, _seat_hit_cb, &right_down);

   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_MOVE, 0, 10, 20);
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_MOVE, 0, 150, 60);

   ck_assert(efl_canvas_scene_pointer_position_get(evas, a.seat, &pos));
   ck_assert_int_eq(pos.x, 10);
   ck_assert_int_eq(pos.y, 20);
   ck_assert(efl_canvas_scene_pointer_position_get(evas, b.seat, &pos));
   ck_assert_int_eq(pos.x, 150);
   ck_assert_int_eq(pos.y, 60);

   /* a seat that has no pointer has no position */
   bare = evas_device_add_full(evas, "seat-bare", "a seat without devices",
                               NULL, NULL, EVAS_DEVICE_CLASS_SEAT,
                               EVAS_DEVICE_SUBCLASS_NONE);
   ck_assert_ptr_ne(bare, NULL);
   ck_assert(!efl_canvas_scene_pointer_position_get(evas, bare, &pos));
   ck_assert_int_eq(pos.x, 0);
   ck_assert_int_eq(pos.y, 0);

   /* each seat's pointer is inside the object under it, and only that one */
   ck_assert(efl_canvas_pointer_inside_get(left, a.seat));
   ck_assert(!efl_canvas_pointer_inside_get(left, b.seat));
   ck_assert(!efl_canvas_pointer_inside_get(right, a.seat));
   ck_assert(efl_canvas_pointer_inside_get(right, b.seat));

   /* a press is delivered to the object under the pointer that pressed */
   _button_feed(evas, a.mouse, EINA_TRUE, 10, 20);
   ck_assert_uint_eq(left_down.count[0], 1);
   ck_assert_uint_eq(left_down.count[1], 0);
   ck_assert_uint_eq(right_down.count[0] + right_down.count[1], 0);
   _button_feed(evas, b.mouse, EINA_TRUE, 150, 60);
   ck_assert_uint_eq(right_down.count[1], 1);
   ck_assert_uint_eq(right_down.count[0], 0);
   ck_assert_uint_eq(left_down.count[0], 1);
   ck_assert_uint_eq(left_down.count[1], 0);
   ck_assert_uint_eq(left_down.other + right_down.other, 0);
   _button_feed(evas, a.mouse, EINA_FALSE, 10, 20);
   _button_feed(evas, b.mouse, EINA_FALSE, 150, 60);

   /* one pointer leaving the canvas leaves the other seat's alone */
   ck_assert(efl_canvas_pointer_inside_get(evas, a.seat));
   ck_assert(efl_canvas_pointer_inside_get(evas, b.seat));
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_OUT, 0, 10, 20);
   ck_assert(!efl_canvas_pointer_inside_get(evas, a.seat));
   ck_assert(efl_canvas_pointer_inside_get(evas, b.seat));
   ck_assert(!efl_canvas_pointer_inside_get(left, a.seat));
   ck_assert(efl_canvas_pointer_inside_get(right, b.seat));
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_IN, 0, 10, 20);
   ck_assert(efl_canvas_pointer_inside_get(evas, a.seat));

   _test_seat_del(&a);
   _test_seat_del(&b);
   evas_device_del(bare);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* $null stands for the default seat, also once its mouse is gone. */
EFL_START_TEST(evas_test_events_seat_pointer_position_default)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Efl_Input_Device *seat_default, *mouse_default;
   Eina_Position2D by_null, by_seat;
   Eina_Bool got_null, got_seat;
   Test_Seat a;

   seat_default = efl_canvas_scene_seat_default_get(evas);
   ck_assert_ptr_ne(seat_default, NULL);
   mouse_default = efl_canvas_scene_device_get(evas, "Mouse");
   ck_assert_ptr_ne(mouse_default, NULL);
   _test_seat_add(evas, &a, "seat-a");
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_MOVE, 0, 10, 20);

   got_null = efl_canvas_scene_pointer_position_get(evas, NULL, &by_null);
   got_seat = efl_canvas_scene_pointer_position_get(evas, seat_default, &by_seat);
   ck_assert(got_null);
   ck_assert(got_seat);
   ck_assert_int_eq(by_null.x, by_seat.x);
   ck_assert_int_eq(by_null.y, by_seat.y);

   evas_device_del(mouse_default);

   by_null = EINA_POSITION2D(-1, -1);
   by_seat = EINA_POSITION2D(-1, -1);
   got_null = efl_canvas_scene_pointer_position_get(evas, NULL, &by_null);
   got_seat = efl_canvas_scene_pointer_position_get(evas, seat_default, &by_seat);
   ck_assert_int_eq(got_null, got_seat);
   ck_assert_int_eq(by_null.x, by_seat.x);
   ck_assert_int_eq(by_null.y, by_seat.y);
   ck_assert(!((by_null.x == 10) && (by_null.y == 20)));

   _test_seat_del(&a);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* How a pointer grabs is set for one device and leaves the others alone. */
EFL_START_TEST(evas_test_events_seat_pointer_mode)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Seat_Hits moves = { { NULL, NULL }, { 0, 0 }, 0 };
   Evas_Object *obj;
   Test_Seat a, b;

   _test_seat_add(evas, &a, "seat-a");
   _test_seat_add(evas, &b, "seat-b");
   moves.seat[0] = a.seat;
   moves.seat[1] = b.seat;
   obj = _seat_rect_add(evas, 0, 0, 100, 100);
   efl_event_callback_add(obj, EFL_EVENT_POINTER_MOVE, _seat_hit_cb, &moves);

   ck_assert_int_eq(efl_canvas_object_pointer_mode_by_device_get(obj, a.mouse),
                    EFL_INPUT_OBJECT_POINTER_MODE_AUTO_GRAB);
   ck_assert_int_eq(efl_canvas_object_pointer_mode_by_device_get(obj, b.mouse),
                    EFL_INPUT_OBJECT_POINTER_MODE_AUTO_GRAB);
   ck_assert(efl_canvas_object_pointer_mode_by_device_set(obj, b.mouse,
                                                          EFL_INPUT_OBJECT_POINTER_MODE_NO_GRAB));
   ck_assert_int_eq(efl_canvas_object_pointer_mode_by_device_get(obj, a.mouse),
                    EFL_INPUT_OBJECT_POINTER_MODE_AUTO_GRAB);
   ck_assert_int_eq(efl_canvas_object_pointer_mode_by_device_get(obj, b.mouse),
                    EFL_INPUT_OBJECT_POINTER_MODE_NO_GRAB);
   /* the object wide mode is the default pointer's, which neither of them is */
   ck_assert_int_eq(efl_canvas_object_pointer_mode_get(obj),
                    EFL_INPUT_OBJECT_POINTER_MODE_AUTO_GRAB);

   /* both press inside the object and drag out of it: the grabbing pointer
    * keeps being followed by the object, the other one is not */
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_MOVE, 0, 10, 20);
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_MOVE, 0, 50, 60);
   _button_feed(evas, a.mouse, EINA_TRUE, 10, 20);
   _button_feed(evas, b.mouse, EINA_TRUE, 50, 60);
   moves.count[0] = moves.count[1] = 0;
   _touch_feed(evas, a.mouse, EFL_POINTER_ACTION_MOVE, 0, 300, 300);
   _touch_feed(evas, b.mouse, EFL_POINTER_ACTION_MOVE, 0, 300, 300);
   ck_assert_uint_eq(moves.count[0], 1);
   ck_assert_uint_eq(moves.count[1], 0);
   ck_assert_uint_eq(moves.other, 0);

   _test_seat_del(&a);
   _test_seat_del(&b);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* An object is focused by one seat or another, and a key goes to the object
 * its own seat focuses. */
EFL_START_TEST(evas_test_events_seat_focus)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Seat_Hits one_in, one_out, two_in, two_out, one_keys, two_keys;
   Evas_Object *one, *two;
   Test_Seat a, b;

   _test_seat_with_keyboard_add(evas, &a, "seat-a");
   _test_seat_with_keyboard_add(evas, &b, "seat-b");
   one = _seat_rect_add(evas, 0, 0, 100, 100);
   two = _seat_rect_add(evas, 120, 0, 100, 100);
   one_in = one_out = one_keys = (Seat_Hits) SEAT_HITS(a, b);
   two_in = two_out = two_keys = (Seat_Hits) SEAT_HITS(a, b);
   efl_event_callback_add(one, EFL_EVENT_FOCUS_IN, _seat_hit_cb, &one_in);
   efl_event_callback_add(one, EFL_EVENT_FOCUS_OUT, _seat_hit_cb, &one_out);
   efl_event_callback_add(two, EFL_EVENT_FOCUS_IN, _seat_hit_cb, &two_in);
   efl_event_callback_add(two, EFL_EVENT_FOCUS_OUT, _seat_hit_cb, &two_out);
   efl_event_callback_add(one, EFL_EVENT_KEY_DOWN, _seat_hit_cb, &one_keys);
   efl_event_callback_add(two, EFL_EVENT_KEY_DOWN, _seat_hit_cb, &two_keys);

   ck_assert(!efl_canvas_object_seat_focus_check(one, a.seat));
   ck_assert(!efl_canvas_object_seat_focus_check(two, b.seat));
   ck_assert(!efl_canvas_object_seat_focus_get(one));

   /* each seat focuses an object of its own */
   ck_assert(efl_canvas_object_seat_focus_add(one, a.seat));
   ck_assert(efl_canvas_object_seat_focus_add(two, b.seat));
   ck_assert(efl_canvas_object_seat_focus_check(one, a.seat));
   ck_assert(!efl_canvas_object_seat_focus_check(one, b.seat));
   ck_assert(!efl_canvas_object_seat_focus_check(two, a.seat));
   ck_assert(efl_canvas_object_seat_focus_check(two, b.seat));
   ck_assert(efl_canvas_object_seat_focus_get(one));
   ck_assert(efl_canvas_object_seat_focus_get(two));
   ck_assert_uint_eq(one_in.count[0], 1);
   ck_assert_uint_eq(one_in.count[1], 0);
   ck_assert_uint_eq(two_in.count[0], 0);
   ck_assert_uint_eq(two_in.count[1], 1);

   /* a key reaches the object focused by the seat of its keyboard */
   _key_feed(evas, a.keyboard, "x", EINA_TRUE);
   ck_assert_uint_eq(one_keys.count[0], 1);
   ck_assert_uint_eq(two_keys.count[0] + two_keys.count[1], 0);
   _key_feed(evas, b.keyboard, "x", EINA_TRUE);
   ck_assert_uint_eq(two_keys.count[1], 1);
   ck_assert_uint_eq(one_keys.count[0] + one_keys.count[1], 1);
   _key_feed(evas, b.mouse, "x", EINA_TRUE);
   ck_assert_uint_eq(two_keys.count[1], 2);
   ck_assert_uint_eq(one_keys.other + two_keys.other, 0);

   /* a seat focuses one object at a time: taking the other one moves it */
   ck_assert(efl_canvas_object_seat_focus_add(one, b.seat));
   ck_assert(efl_canvas_object_seat_focus_check(one, a.seat));
   ck_assert(efl_canvas_object_seat_focus_check(one, b.seat));
   ck_assert(!efl_canvas_object_seat_focus_check(two, b.seat));
   ck_assert(!efl_canvas_object_seat_focus_get(two));
   ck_assert_uint_eq(two_out.count[1], 1);
   ck_assert_uint_eq(two_out.count[0], 0);
   ck_assert_uint_eq(one_in.count[1], 1);
   _key_feed(evas, b.keyboard, "x", EINA_TRUE);
   ck_assert_uint_eq(one_keys.count[1], 1);
   ck_assert_uint_eq(two_keys.count[1], 2);

   /* leaving the focus is for one seat only */
   ck_assert(efl_canvas_object_seat_focus_del(one, a.seat));
   ck_assert(!efl_canvas_object_seat_focus_check(one, a.seat));
   ck_assert(efl_canvas_object_seat_focus_check(one, b.seat));
   ck_assert(!efl_canvas_object_seat_focus_del(one, a.seat));
   ck_assert_uint_eq(one_out.count[0], 1);
   ck_assert_uint_eq(one_out.count[1], 0);
   _key_feed(evas, a.keyboard, "x", EINA_TRUE);
   ck_assert_uint_eq(one_keys.count[0], 1);

   /* and a seat that goes away leaves the focus with it */
   evas_device_del(b.keyboard);
   evas_device_del(b.mouse);
   evas_device_del(b.seat);
   ck_assert(!efl_canvas_object_seat_focus_get(one));
   ck_assert_uint_eq(one_out.other, 0);

   _test_seat_del(&a);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* An object can be told which seats it takes its input from. */
EFL_START_TEST(evas_test_events_seat_event_filter)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *obj;
   Test_Seat a, b;

   _test_seat_add(evas, &a, "seat-a");
   _test_seat_add(evas, &b, "seat-b");
   obj = _seat_rect_add(evas, 0, 0, 100, 100);

   /* no filter is every seat */
   ck_assert(efl_input_seat_event_filter_get(obj, a.seat));
   ck_assert(efl_input_seat_event_filter_get(obj, b.seat));
   ck_assert(efl_canvas_object_seat_focus_add(obj, b.seat));

   /* enabling a seat restricts the object to the enabled ones, and takes the
    * focus away from the others */
   efl_input_seat_event_filter_set(obj, a.seat, EINA_TRUE);
   ck_assert(efl_input_seat_event_filter_get(obj, a.seat));
   ck_assert(!efl_input_seat_event_filter_get(obj, b.seat));
   ck_assert(!efl_canvas_object_seat_focus_check(obj, b.seat));
   ck_assert(!efl_canvas_object_seat_focus_add(obj, b.seat));
   ck_assert(efl_canvas_object_seat_focus_add(obj, a.seat));
   ck_assert(efl_canvas_object_seat_focus_check(obj, a.seat));

   efl_input_seat_event_filter_set(obj, b.seat, EINA_TRUE);
   ck_assert(efl_input_seat_event_filter_get(obj, b.seat));
   ck_assert(efl_canvas_object_seat_focus_add(obj, b.seat));

   efl_input_seat_event_filter_set(obj, a.seat, EINA_FALSE);
   ck_assert(!efl_input_seat_event_filter_get(obj, a.seat));
   ck_assert(!efl_canvas_object_seat_focus_check(obj, a.seat));
   ck_assert(efl_canvas_object_seat_focus_check(obj, b.seat));

   _test_seat_del(&a);
   _test_seat_del(&b);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

typedef struct
{
   Efl_Input_Device *seat[2];
   Eina_Bool shift[3];
   Eina_Bool caps[3];
   unsigned int count;
} Key_State;

static void
_key_state_cb(void *data, const Efl_Event *ev)
{
   Key_State *ks = data;

   /* the seat of the event first, then the two seats asked for by name */
   ks->shift[0] = efl_input_modifier_enabled_get(ev->info, EFL_INPUT_MODIFIER_SHIFT, NULL);
   ks->shift[1] = efl_input_modifier_enabled_get(ev->info, EFL_INPUT_MODIFIER_SHIFT, ks->seat[0]);
   ks->shift[2] = efl_input_modifier_enabled_get(ev->info, EFL_INPUT_MODIFIER_SHIFT, ks->seat[1]);
   ks->caps[0] = efl_input_lock_enabled_get(ev->info, EFL_INPUT_LOCK_CAPS, NULL);
   ks->caps[1] = efl_input_lock_enabled_get(ev->info, EFL_INPUT_LOCK_CAPS, ks->seat[0]);
   ks->caps[2] = efl_input_lock_enabled_get(ev->info, EFL_INPUT_LOCK_CAPS, ks->seat[1]);
   ks->count++;
}

/* Modifiers and locks are the state of one seat's keyboards. */
EFL_START_TEST(evas_test_events_seat_modifiers)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *one, *two;
   Key_State from_a, from_b;
   Test_Seat a, b;

   _test_seat_with_keyboard_add(evas, &a, "seat-a");
   _test_seat_with_keyboard_add(evas, &b, "seat-b");
   one = _seat_rect_add(evas, 0, 0, 100, 100);
   two = _seat_rect_add(evas, 120, 0, 100, 100);
   memset(&from_a, 0, sizeof(from_a));
   memset(&from_b, 0, sizeof(from_b));
   from_a.seat[0] = from_b.seat[0] = a.seat;
   from_a.seat[1] = from_b.seat[1] = b.seat;
   efl_event_callback_add(one, EFL_EVENT_KEY_DOWN, _key_state_cb, &from_a);
   efl_event_callback_add(two, EFL_EVENT_KEY_DOWN, _key_state_cb, &from_b);
   ck_assert(efl_canvas_object_seat_focus_add(one, a.seat));
   ck_assert(efl_canvas_object_seat_focus_add(two, b.seat));

   evas_seat_key_modifier_on(evas, "Shift", a.seat);
   evas_seat_key_lock_on(evas, "Caps_Lock", b.seat);

   _key_feed(evas, a.keyboard, "x", EINA_TRUE);
   ck_assert_uint_eq(from_a.count, 1);
   ck_assert(from_a.shift[0]);
   ck_assert(from_a.shift[1]);
   ck_assert(!from_a.shift[2]);
   ck_assert(!from_a.caps[0]);
   ck_assert(!from_a.caps[1]);
   ck_assert(from_a.caps[2]);

   _key_feed(evas, b.keyboard, "x", EINA_TRUE);
   ck_assert_uint_eq(from_b.count, 1);
   ck_assert(!from_b.shift[0]);
   ck_assert(from_b.shift[1]);
   ck_assert(!from_b.shift[2]);
   ck_assert(from_b.caps[0]);
   ck_assert(!from_b.caps[1]);
   ck_assert(from_b.caps[2]);

   _test_seat_del(&a);
   _test_seat_del(&b);

   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}
EFL_END_TEST

/* What the canvas takes the changes made in reaction to input to be the
 * effect of, see evas_input_cause_push() */
typedef struct
{
   Evas_Object *other;
   Eina_Bool react;
   Eina_Bool seen;
   unsigned int seen_time;
   unsigned int calls;
} Cause_React;

static void
_cause_change(Cause_React *r)
{
   int x;

   evas_object_geometry_get(r->other, &x, NULL, NULL, NULL);
   evas_object_move(r->other, x + 1, 0);
}

static void
_cause_move_cb(void *data, Evas *e, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Cause_React *r = data;

   r->calls++;
   r->seen = evas_input_cause_get(e, &r->seen_time);
   if (r->react) _cause_change(r);
}

static void
_cause_in_cb(void *data, Evas *e, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   _cause_move_cb(data, e, NULL, NULL);
}

static Evas *
_cause_canvas(Cause_React *r)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Evas_Object *rect = evas_object_rectangle_add(evas);

   evas_object_resize(rect, 500, 500);
   evas_object_show(rect);
   r->other = evas_object_rectangle_add(evas);
   evas_object_resize(r->other, 10, 10);
   evas_object_show(r->other);
   evas_object_event_callback_add(rect, EVAS_CALLBACK_MOUSE_MOVE, _cause_move_cb, r);
   evas_event_feed_mouse_in(evas, 1, NULL);
   evas_event_feed_mouse_move(evas, 10, 10, 2, NULL);
   evas_render(evas);
   return evas;
}

static void
_cause_canvas_free(Evas *evas)
{
   ecore_evas_free(ecore_evas_ecore_evas_get(evas));
}

static void
_cause_render_expect(Evas *evas, Eina_Bool reflects, unsigned int time)
{
   unsigned int got = 0;

   evas_render(evas);
   ck_assert_int_eq(evas_render_input_cause_get(evas, &got), reflects);
   if (reflects) ck_assert_uint_eq(got, time);
}

EFL_START_TEST(evas_test_events_input_cause_dispatch)
{
   Cause_React r = { 0 };
   Evas *evas = _cause_canvas(&r);
   int x = 20;

   ck_assert(!evas_input_cause_get(evas, NULL));

   r.react = EINA_TRUE;
   evas_event_feed_mouse_move(evas, x++, 10, 100, NULL);
   ck_assert(r.seen);
   ck_assert_uint_eq(r.seen_time, 100);
   _cause_render_expect(evas, EINA_TRUE, 100);

   /* A change made outside the dispatch is the effect of no input */
   r.react = EINA_FALSE;
   evas_event_feed_mouse_move(evas, x++, 10, 110, NULL);
   _cause_change(&r);
   _cause_render_expect(evas, EINA_FALSE, 0);

   /* The latest input of the changes a render takes */
   r.react = EINA_TRUE;
   evas_event_feed_mouse_move(evas, x++, 10, 120, NULL);
   evas_event_feed_mouse_move(evas, x++, 10, 130, NULL);
   _cause_render_expect(evas, EINA_TRUE, 130);

   _cause_canvas_free(evas);
}
EFL_END_TEST

EFL_START_TEST(evas_test_events_input_cause_push)
{
   Cause_React r = { 0 };
   Evas *evas = _cause_canvas(&r);

   /* Timestamps wrap around */
   evas_input_cause_push(evas, 0xfffffff0);
   _cause_change(&r);
   evas_input_cause_pop(evas);
   evas_input_cause_push(evas, 0x10);
   _cause_change(&r);
   evas_input_cause_pop(evas);
   _cause_render_expect(evas, EINA_TRUE, 0x10);

   /* An older one does not replace a newer one */
   evas_input_cause_push(evas, 0x30);
   _cause_change(&r);
   evas_input_cause_pop(evas);
   evas_input_cause_push(evas, 0x20);
   _cause_change(&r);
   evas_input_cause_pop(evas);
   _cause_render_expect(evas, EINA_TRUE, 0x30);

   /* Pushes nest */
   evas_input_cause_push(evas, 0x40);
   evas_input_cause_none_push(evas);
   ck_assert(!evas_input_cause_get(evas, NULL));
   _cause_change(&r);
   evas_input_cause_pop(evas);
   ck_assert(evas_input_cause_get(evas, NULL));
   evas_input_cause_pop(evas);
   ck_assert(!evas_input_cause_get(evas, NULL));
   _cause_render_expect(evas, EINA_FALSE, 0);

   _cause_canvas_free(evas);
}
EFL_END_TEST

/* An event dispatched while the canvas reacts to something has the cause
 * of that something: none for one made up, as evas makes up itself */
EFL_START_TEST(evas_test_events_input_cause_nested_dispatch)
{
   Cause_React r = { 0 };
   Evas *evas = _cause_canvas(&r);
   Evas_Object *target;

   r.react = EINA_TRUE;
   evas_input_cause_none_push(evas);
   evas_event_feed_mouse_move(evas, 30, 10, 400, NULL);
   evas_input_cause_pop(evas);
   ck_assert(!r.seen);
   _cause_render_expect(evas, EINA_FALSE, 0);

   evas_input_cause_push(evas, 500);
   evas_event_feed_mouse_move(evas, 40, 10, 600, NULL);
   evas_input_cause_pop(evas);
   ck_assert_uint_eq(r.seen_time, 500);
   _cause_render_expect(evas, EINA_TRUE, 500);

   /* The pointer move evas makes up for an object that comes under the
    * pointer */
   evas_event_feed_mouse_move(evas, 450, 450, 700, NULL);
   evas_render(evas);
   r.calls = 0;
   target = evas_object_rectangle_add(evas);
   evas_object_geometry_set(target, 400, 400, 100, 100);
   evas_object_event_callback_add(target, EVAS_CALLBACK_MOUSE_IN, _cause_in_cb, &r);
   evas_object_show(target);
   ck_assert_uint_eq(r.calls, 1);
   ck_assert(!r.seen);
   _cause_render_expect(evas, EINA_FALSE, 0);

   _cause_canvas_free(evas);
}
EFL_END_TEST

void evas_test_events(TCase *tc)
{
   tcase_add_test(tc, evas_test_events_frozen_mouse_up);
   tcase_add_test(tc, evas_test_events_touch_seats_distinct);
   tcase_add_test(tc, evas_test_events_touch_default_seat);
   tcase_add_test(tc, evas_test_events_touch_seat_removed);
   tcase_add_test(tc, evas_test_events_touch_cancel_one_seat);
   tcase_add_test(tc, evas_test_events_seat_lookup);
   tcase_add_test(tc, evas_test_events_seat_device_events);
   tcase_add_test(tc, evas_test_events_seat_pointers);
   tcase_add_test(tc, evas_test_events_seat_pointer_position_default);
   tcase_add_test(tc, evas_test_events_seat_pointer_mode);
   tcase_add_test(tc, evas_test_events_seat_focus);
   tcase_add_test(tc, evas_test_events_seat_event_filter);
   tcase_add_test(tc, evas_test_events_seat_modifiers);
   tcase_add_test(tc, evas_test_events_input_cause_dispatch);
   tcase_add_test(tc, evas_test_events_input_cause_push);
   tcase_add_test(tc, evas_test_events_input_cause_nested_dispatch);
}
