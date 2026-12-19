#define EFL_NOLEGACY_API_SUPPORT
#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include "efl_ui_suite.h"

/* A window's canvas has exactly one seat, the default one, so what is checked
 * here is that the per-seat API answers coherently about it through the stable
 * API. Two seats behaving independently is tested on the canvas itself, in the
 * evas suite.
 */

EFL_START_TEST(efl_ui_seat_test_canvas_has_a_default_seat)
{
   Eo *win;
   Efl_Input_Device *seat;
   Eina_Iterator *seats;
   Efl_Input_Device *dev;
   int found = 0;

   win = win_add(NULL, "seat", EFL_UI_WIN_TYPE_BASIC);

   seat = efl_canvas_scene_seat_default_get(win);
   ck_assert(seat != NULL);
   ck_assert_int_eq(efl_input_device_type_get(seat), EFL_INPUT_DEVICE_TYPE_SEAT);

   /* the window forwards the seats to its canvas */
   seats = efl_canvas_scene_seats(win);
   ck_assert(seats != NULL);
   EINA_ITERATOR_FOREACH(seats, dev)
     {
        if (dev == seat) found++;
     }
   eina_iterator_free(seats);
   ck_assert_int_eq(found, 1);

   /* and the default seat is reachable by its id */
   ck_assert(efl_canvas_scene_seat_get(win, efl_input_device_seat_id_get(seat)) == seat);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_seat_test_focus_is_per_seat)
{
   Eo *win, *btn;
   Efl_Input_Device *seat;

   win = win_add(NULL, "seat", EFL_UI_WIN_TYPE_BASIC);
   btn = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_content_set(win, btn);
   efl_gfx_entity_visible_set(btn, EINA_TRUE);

   seat = efl_canvas_scene_seat_default_get(win);
   ck_assert(seat != NULL);

   /* nothing is focused for that seat to begin with */
   ck_assert(!efl_canvas_object_seat_focus_check(btn, seat));

   ck_assert(efl_canvas_object_seat_focus_add(btn, seat));
   ck_assert(efl_canvas_object_seat_focus_check(btn, seat));

   ck_assert(efl_canvas_object_seat_focus_del(btn, seat));
   ck_assert(!efl_canvas_object_seat_focus_check(btn, seat));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_seat_test_pointer_mode_per_device)
{
   Eo *win, *btn;

   win = win_add(NULL, "seat", EFL_UI_WIN_TYPE_BASIC);
   btn = efl_add(EFL_UI_BUTTON_CLASS, win);

   /* the object-wide mode, which is the default pointer's */
   ck_assert_int_eq(efl_canvas_object_pointer_mode_get(btn),
                    EFL_INPUT_OBJECT_POINTER_MODE_AUTO_GRAB);
   ck_assert(efl_canvas_object_pointer_mode_set(btn, EFL_INPUT_OBJECT_POINTER_MODE_NO_GRAB));
   ck_assert_int_eq(efl_canvas_object_pointer_mode_get(btn),
                    EFL_INPUT_OBJECT_POINTER_MODE_NO_GRAB);

   /* and the same thing said for one device rather than all of them */
   ck_assert(efl_canvas_object_pointer_mode_by_device_set(btn, NULL,
                    EFL_INPUT_OBJECT_POINTER_MODE_AUTO_GRAB));
   ck_assert_int_eq(efl_canvas_object_pointer_mode_by_device_get(btn, NULL),
                    EFL_INPUT_OBJECT_POINTER_MODE_AUTO_GRAB);
}
EFL_END_TEST

void efl_ui_test_seat(TCase *tc)
{
   tcase_add_test(tc, efl_ui_seat_test_canvas_has_a_default_seat);
   tcase_add_test(tc, efl_ui_seat_test_focus_is_per_seat);
   tcase_add_test(tc, efl_ui_seat_test_pointer_mode_per_device);
}
