#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_INPUT_CLICKABLE_PROTECTED 1

#include <Efl_Ui.h>
#include "efl_ui_spec_suite.h"
#include "suite_helpers.h"

/* spec-meta-start
      {"test-interface":"Efl.Ui.Item_Clickable",
       "test-widgets": ["Efl.Ui.Grid", "Efl.Ui.List"],
       "custom-mapping" : {
          "Efl.Ui.Grid" : "EFL_UI_GRID_DEFAULT_ITEM_CLASS",
          "Efl.Ui.List" : "EFL_UI_LIST_DEFAULT_ITEM_CLASS"
        }
      }

   spec-meta-end */

typedef struct {
   int calls;
   Eo *item;
   int button;
   unsigned int repeated;
} Item_Event_Result;

static void
_setup(void)
{
   for (int i = 0; i < 3; ++i)
     efl_pack_end(widget, create_test_widget());
}

static void
_pressed_cb(void *data, const Efl_Event *ev)
{
   Efl_Ui_Item_Clickable_Pressed *pressed = ev->info;
   Item_Event_Result *res = data;

   res->calls++;
   res->item = pressed->item;
   res->button = pressed->button;
}

static void
_clicked_cb(void *data, const Efl_Event *ev)
{
   Efl_Ui_Item_Clickable_Clicked *clicked = ev->info;
   Item_Event_Result *res = data;

   res->calls++;
   res->item = clicked->item;
   res->button = clicked->clicked.button;
   res->repeated = clicked->clicked.repeated;
}

EFL_START_TEST(item_pressed_unpressed)
{
   Item_Event_Result pressed = { 0 }, unpressed = { 0 };
   Eo *item = efl_pack_content_get(widget, 1);

   efl_event_callback_add(widget, EFL_UI_EVENT_ITEM_PRESSED, _pressed_cb, &pressed);
   efl_event_callback_add(widget, EFL_UI_EVENT_ITEM_UNPRESSED, _pressed_cb, &unpressed);

   efl_input_clickable_press(item, 1);
   ck_assert_int_eq(pressed.calls, 1);
   ck_assert_ptr_eq(pressed.item, item);
   ck_assert_int_eq(pressed.button, 1);
   ck_assert_int_eq(unpressed.calls, 0);

   efl_input_clickable_unpress(item, 1);
   ck_assert_int_eq(unpressed.calls, 1);
   ck_assert_ptr_eq(unpressed.item, item);
   ck_assert_int_eq(unpressed.button, 1);
   ck_assert_int_eq(pressed.calls, 1);

   efl_event_callback_del(widget, EFL_UI_EVENT_ITEM_PRESSED, _pressed_cb, &pressed);
   efl_event_callback_del(widget, EFL_UI_EVENT_ITEM_UNPRESSED, _pressed_cb, &unpressed);
}
EFL_END_TEST

EFL_START_TEST(item_clicked)
{
   Item_Event_Result clicked = { 0 }, clicked_any = { 0 };
   Eo *item = efl_pack_content_get(widget, 2);

   efl_event_callback_add(widget, EFL_UI_EVENT_ITEM_CLICKED, _clicked_cb, &clicked);
   efl_event_callback_add(widget, EFL_UI_EVENT_ITEM_CLICKED_ANY, _clicked_cb, &clicked_any);

   efl_input_clickable_press(item, 1);
   efl_input_clickable_unpress(item, 1);

   ck_assert_int_eq(clicked.calls, 1);
   ck_assert_ptr_eq(clicked.item, item);
   ck_assert_int_eq(clicked.button, 1);
   ck_assert_int_eq(clicked.repeated, 0);
   ck_assert_int_eq(clicked_any.calls, 1);
   ck_assert_ptr_eq(clicked_any.item, item);

   /* only the first button is a click, every button is a click,any */
   efl_input_clickable_press(item, 2);
   efl_input_clickable_unpress(item, 2);

   ck_assert_int_eq(clicked.calls, 1);
   ck_assert_int_eq(clicked_any.calls, 2);
   ck_assert_int_eq(clicked_any.button, 2);

   efl_event_callback_del(widget, EFL_UI_EVENT_ITEM_CLICKED, _clicked_cb, &clicked);
   efl_event_callback_del(widget, EFL_UI_EVENT_ITEM_CLICKED_ANY, _clicked_cb, &clicked_any);
}
EFL_END_TEST

EFL_START_TEST(item_longpressed)
{
   Item_Event_Result longpressed = { 0 };
   Eo *item = efl_pack_content_get(widget, 0);

   efl_event_callback_add(widget, EFL_UI_EVENT_ITEM_LONGPRESSED, _pressed_cb, &longpressed);
   efl_event_callback_add(widget, EFL_UI_EVENT_ITEM_LONGPRESSED, event_callback_that_quits_the_main_loop_when_called_efl, NULL);

   efl_input_clickable_press(item, 1);
   if (longpressed.calls == 0) efl_loop_begin(efl_main_loop_get());
   efl_input_clickable_unpress(item, 1);

   ck_assert_int_eq(longpressed.calls, 1);
   ck_assert_ptr_eq(longpressed.item, item);
   ck_assert_int_eq(longpressed.button, 1);

   efl_event_callback_del(widget, EFL_UI_EVENT_ITEM_LONGPRESSED, _pressed_cb, &longpressed);
   efl_event_callback_del(widget, EFL_UI_EVENT_ITEM_LONGPRESSED, event_callback_that_quits_the_main_loop_when_called_efl, NULL);
}
EFL_END_TEST

void
efl_ui_item_clickable_behavior_test(TCase *tc)
{
   tcase_add_checked_fixture(tc, _setup, NULL);
   tcase_add_test(tc, item_pressed_unpressed);
   tcase_add_test(tc, item_clicked);
   tcase_add_test(tc, item_longpressed);
}
