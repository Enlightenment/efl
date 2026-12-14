#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "elm_widget.h"
#include "efl_ui_suite.h"

/* A widget bound to a property of its model must write what the user did
 * back to that model, and must not do it for what the model told it. */

static Eo *
_model_new(const char *property, Eina_Value *value)
{
   Eo *model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   Eina_Future *f;

   ck_assert_ptr_ne(model, NULL);
   f = efl_model_property_set(model, property, value);
   eina_future_cancel(f);
   return model;
}

static void
_model_set(Eo *model, const char *property, Eina_Value *value)
{
   eina_future_cancel(efl_model_property_set(model, property, value));
}

static Eina_Value *
_model_get(Eo *model, const char *property)
{
   Eina_Value *value = efl_model_property_get(model, property);

   ck_assert_ptr_ne(value, NULL);
   return value;
}

static unsigned int model_changes;

static void
_model_changed(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   model_changes++;
}

static Eo *
_window(void)
{
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   efl_gfx_entity_size_set(win, EINA_SIZE2D(400, 200));
   return win;
}

EFL_START_TEST(textbox_user_edit_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("Hello"));
   Eo *txt;
   Eina_Value *v;
   char *s;

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_ui_view_model_set(efl_added, model),
                 efl_ui_property_bind(efl_added, "text", "t"),
                 efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(300, 100)));
   ck_assert_str_eq(efl_text_get(txt), "Hello");

   efl_gfx_entity_visible_set(txt, EINA_TRUE);
   efl_ui_focus_util_focus(txt);
   efl_text_cursor_object_move(efl_text_interactive_main_cursor_get(txt),
                               EFL_TEXT_CURSOR_MOVE_TYPE_LAST);
   evas_event_feed_key_down(evas_object_evas_get(txt), "s", "s", "s", "s", time(NULL), NULL);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(txt), "Hellos");

   v = _model_get(model, "t");
   ck_assert_ptr_eq(eina_value_type_get(v), EINA_VALUE_TYPE_STRING);
   s = eina_value_to_string(v);
   ck_assert_str_eq(s, "Hellos");
   free(s);
   eina_value_free(v);
}
EFL_END_TEST

/* A NULL property takes the binding of the key away: the widget keeps what it
 * showed and no longer follows the model (and the model is left alone too). */
EFL_START_TEST(property_bind_null_unbinds)
{
   Eo *win = _window();
   Eina_Value *value = eina_value_string_new("Hello");
   Eo *model = _model_new("t", value);
   Eo *txt;
   int i;

   eina_value_free(value);

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_ui_view_model_set(efl_added, model),
                 efl_ui_property_bind(efl_added, "text", "t"),
                 efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(300, 100)));
   ck_assert_str_eq(efl_text_get(txt), "Hello");

   value = eina_value_string_new("Bound");
   _model_set(model, "t", value);
   eina_value_free(value);
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_str_eq(efl_text_get(txt), "Bound");

   ck_assert_int_eq(efl_ui_property_bind(txt, "text", NULL), 0);
   value = eina_value_string_new("Unbound");
   _model_set(model, "t", value);
   eina_value_free(value);
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_str_eq(efl_text_get(txt), "Bound");

   // and a key that was never bound is no error
   ck_assert_int_eq(efl_ui_property_bind(txt, "text", NULL), 0);

   efl_unref(model);
}
EFL_END_TEST

EFL_START_TEST(textbox_model_change_does_not_loop)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("one"));
   Eo *txt;

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_ui_view_model_set(efl_added, model),
                 efl_ui_property_bind(efl_added, "text", "t"));
   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);

   _model_set(model, "t", eina_value_string_new("two"));
   ecore_main_loop_iterate();

   ck_assert_str_eq(efl_text_get(txt), "two");
   // Only the set made above: the widget must not have answered the model.
   ck_assert_uint_eq(model_changes, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

static Eo *
_typing_textbox(Eo *win, Eo *model)
{
   Eo *txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                     efl_ui_view_model_set(efl_added, model),
                     efl_ui_property_bind(efl_added, "text", "t"),
                     efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(300, 100)));

   efl_gfx_entity_visible_set(txt, EINA_TRUE);
   efl_ui_focus_util_focus(txt);
   return txt;
}

static void
_type_s(Eo *txt)
{
   evas_event_feed_key_down(evas_object_evas_get(txt), "s", "s", "s", "s", time(NULL), NULL);
   ecore_main_loop_iterate();
}

static void
_assert_model_text(Eo *model, const char *expected)
{
   Eina_Value *v = _model_get(model, "t");
   char *s = eina_value_to_string(v);

   ck_assert_str_eq(s, expected);
   free(s);
   eina_value_free(v);
}

EFL_START_TEST(textbox_typing_in_the_middle_keeps_the_cursor)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("Hello"));
   Eo *txt = _typing_textbox(win, model);
   Eo *cur = efl_text_interactive_main_cursor_get(txt);

   efl_text_cursor_object_position_set(cur, 2);
   _type_s(txt);
   ck_assert_str_eq(efl_text_get(txt), "Hesllo");
   ck_assert_int_eq(efl_text_cursor_object_position_get(cur), 3);
   _assert_model_text(model, "Hesllo");
}
EFL_END_TEST

EFL_START_TEST(textbox_typing_at_the_start_keeps_the_cursor)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("Hello"));
   Eo *txt = _typing_textbox(win, model);
   Eo *cur = efl_text_interactive_main_cursor_get(txt);

   efl_text_cursor_object_position_set(cur, 0);
   _type_s(txt);
   ck_assert_str_eq(efl_text_get(txt), "sHello");
   ck_assert_int_eq(efl_text_cursor_object_position_get(cur), 1);
   _assert_model_text(model, "sHello");
}
EFL_END_TEST

EFL_START_TEST(textbox_typing_keeps_the_selection)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("Hello"));
   Eo *txt = _typing_textbox(win, model);
   Eo *start, *end;

   efl_text_interactive_all_select(txt);
   // Typing over a selection replaces it; select again afterwards to see the echo leave it alone.
   _type_s(txt);
   ck_assert_str_eq(efl_text_get(txt), "s");
   _assert_model_text(model, "s");

   efl_text_interactive_all_select(txt);
   efl_text_interactive_selection_cursors_get(txt, &start, &end);
   _model_set(model, "t", eina_value_string_new("s"));
   ck_assert(efl_text_interactive_have_selection_get(txt));
   ck_assert_int_eq(efl_text_cursor_object_position_get(end)
                    - efl_text_cursor_object_position_get(start), 1);
}
EFL_END_TEST

EFL_START_TEST(textbox_cut_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("Hello"));
   Eo *txt = _typing_textbox(win, model);

   efl_text_interactive_all_select(txt);
   efl_ui_textbox_selection_cut(txt);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(txt), "");
   _assert_model_text(model, "");
}
EFL_END_TEST

EFL_START_TEST(textbox_paste_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("Hello"));
   Eo *txt = _typing_textbox(win, model);
   int i;

   efl_text_interactive_all_select(txt);
   efl_ui_textbox_selection_copy(txt);
   efl_text_interactive_all_unselect(txt);
   efl_text_cursor_object_move(efl_text_interactive_main_cursor_get(txt),
                               EFL_TEXT_CURSOR_MOVE_TYPE_LAST);
   efl_ui_textbox_selection_paste(txt);
   // The clipboard answers from the loop.
   for (i = 0; (i < 50) && strcmp(efl_text_get(txt), "HelloHello"); i++)
     ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(txt), "HelloHello");
   _assert_model_text(model, "HelloHello");
}
EFL_END_TEST

EFL_START_TEST(part_binding_does_not_swallow_the_widget_write_back)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("Hello"));
   Eo *txt;

   eina_future_cancel(efl_model_property_set(model, "hint", eina_value_string_new("Type here")));
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_ui_view_model_set(efl_added, model),
                 efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(300, 100)));
   // The part is bound first: it must not take the widget's key.
   ck_assert_int_eq(efl_ui_property_bind(efl_part(txt, "efl.text_guide"), "text", "hint"), 0);
   ck_assert_int_eq(efl_ui_property_bind(txt, "text", "t"), 0);
   efl_gfx_entity_visible_set(txt, EINA_TRUE);
   efl_ui_focus_util_focus(txt);
   efl_text_cursor_object_move(efl_text_interactive_main_cursor_get(txt),
                               EFL_TEXT_CURSOR_MOVE_TYPE_LAST);
   _type_s(txt);
   _assert_model_text(model, "Hellos");
}
EFL_END_TEST

EFL_START_TEST(check_click_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("on", eina_value_bool_new(EINA_FALSE));
   Eo *check;
   Eina_Value *v;
   Eina_Bool b = EINA_FALSE;

   check = efl_add(EFL_UI_CHECK_CLASS, win,
                   efl_ui_view_model_set(efl_added, model),
                   efl_ui_property_bind(efl_added, "selected", "on"),
                   efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(100, 50)));
   efl_gfx_entity_visible_set(check, EINA_TRUE);
   ck_assert(!efl_ui_selectable_selected_get(check));

   click_object(check);
   ecore_main_loop_iterate();
   ck_assert(efl_ui_selectable_selected_get(check));
   v = _model_get(model, "on");
   ck_assert_ptr_eq(eina_value_type_get(v), EINA_VALUE_TYPE_UCHAR);
   eina_value_bool_get(v, &b);
   ck_assert(b);
   eina_value_free(v);

   click_object(check);
   ecore_main_loop_iterate();
   v = _model_get(model, "on");
   eina_value_bool_get(v, &b);
   ck_assert(!b);
   eina_value_free(v);
}
EFL_END_TEST

EFL_START_TEST(check_model_change_does_not_loop)
{
   Eo *win = _window();
   Eo *model = _model_new("on", eina_value_bool_new(EINA_FALSE));
   Eo *check;

   check = efl_add(EFL_UI_CHECK_CLASS, win,
                   efl_ui_view_model_set(efl_added, model),
                   efl_ui_property_bind(efl_added, "selected", "on"));
   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);

   _model_set(model, "on", eina_value_bool_new(EINA_TRUE));
   ecore_main_loop_iterate();
   ck_assert(efl_ui_selectable_selected_get(check));
   ck_assert_uint_eq(model_changes, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

EFL_START_TEST(slider_key_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("level", eina_value_double_new(0.5));
   Eo *slider;
   Eina_Value *v;
   double d = 0;

   slider = efl_add(EFL_UI_SLIDER_CLASS, win,
                    efl_ui_view_model_set(efl_added, model),
                    efl_ui_property_bind(efl_added, "range_value", "level"),
                    efl_ui_range_limits_set(efl_added, 0.0, 1.0),
                    efl_ui_range_step_set(efl_added, 0.1),
                    efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(300, 50)));
   efl_gfx_entity_visible_set(slider, EINA_TRUE);
   ck_assert(EINA_DBL_EQ(efl_ui_range_value_get(slider), 0.5));
   efl_ui_focus_util_focus(slider);

   evas_event_feed_key_down(evas_object_evas_get(slider), "Right", "Right", "", "",
                            time(NULL), NULL);
   ecore_main_loop_iterate();
   ck_assert(efl_ui_range_value_get(slider) > 0.55);

   v = _model_get(model, "level");
   ck_assert_ptr_eq(eina_value_type_get(v), EINA_VALUE_TYPE_DOUBLE);
   eina_value_double_get(v, &d);
   ck_assert(EINA_DBL_EQ(d, efl_ui_range_value_get(slider)));
   eina_value_free(v);
}
EFL_END_TEST

EFL_START_TEST(slider_model_change_does_not_loop)
{
   Eo *win = _window();
   Eo *model = _model_new("level", eina_value_double_new(0.5));
   Eo *slider;

   slider = efl_add(EFL_UI_SLIDER_CLASS, win,
                    efl_ui_view_model_set(efl_added, model),
                    efl_ui_property_bind(efl_added, "range_value", "level"));
   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);

   _model_set(model, "level", eina_value_double_new(0.25));
   ecore_main_loop_iterate();
   ck_assert(EINA_DBL_EQ(efl_ui_range_value_get(slider), 0.25));
   ck_assert_uint_eq(model_changes, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

EFL_START_TEST(spin_button_wheel_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("count", eina_value_double_new(3.0));
   Eo *spin;
   Eina_Value *v;
   double d = 0;
   Evas *e;

   spin = efl_add(EFL_UI_SPIN_BUTTON_CLASS, win,
                  efl_ui_view_model_set(efl_added, model),
                  efl_ui_property_bind(efl_added, "range_value", "count"),
                  efl_ui_range_limits_set(efl_added, 0, 10),
                  efl_ui_range_step_set(efl_added, 1),
                  efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(200, 50)));
   efl_gfx_entity_visible_set(spin, EINA_TRUE);
   ck_assert(EINA_DBL_EQ(efl_ui_range_value_get(spin), 3.0));

   e = evas_object_evas_get(spin);
   get_me_to_those_events(spin);
   evas_event_feed_mouse_in(e, 0, NULL);
   evas_event_feed_mouse_move(e, 100, 25, 0, NULL);
   evas_event_feed_mouse_wheel(e, 0, -1, 0, NULL);
   ecore_main_loop_iterate();
   ck_assert(!EINA_DBL_EQ(efl_ui_range_value_get(spin), 3.0));

   v = _model_get(model, "count");
   ck_assert_ptr_eq(eina_value_type_get(v), EINA_VALUE_TYPE_DOUBLE);
   eina_value_double_get(v, &d);
   ck_assert(EINA_DBL_EQ(d, efl_ui_range_value_get(spin)));
   eina_value_free(v);
}
EFL_END_TEST

EFL_START_TEST(check_toggle_style_emits_once)
{
   Eo *win = _window();
   Eo *model = _model_new("on", eina_value_bool_new(EINA_FALSE));
   Eo *check;
   int i;

   check = efl_add(EFL_UI_CHECK_CLASS, win,
                   efl_ui_widget_style_set(efl_added, "toggle"),
                   efl_ui_view_model_set(efl_added, model),
                   efl_ui_property_bind(efl_added, "selected", "on"),
                   efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(200, 100)));
   efl_gfx_entity_visible_set(check, EINA_TRUE);
   for (i = 0; i < 3; i++)
     {
        efl_layout_signal_process(check, EINA_TRUE);
        ecore_main_loop_iterate();
     }

   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
   click_object(check);
   for (i = 0; i < 5; i++)
     {
        efl_layout_signal_process(check, EINA_TRUE);
        ecore_main_loop_iterate();
     }
   ck_assert(efl_ui_selectable_selected_get(check));
   ck_assert_uint_eq(model_changes, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

EFL_START_TEST(slider_refused_value_does_not_reach_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("level", eina_value_double_new(1.0));
   Eo *slider;

   slider = efl_add(EFL_UI_SLIDER_CLASS, win,
                    efl_ui_view_model_set(efl_added, model),
                    efl_ui_property_bind(efl_added, "range_value", "level"),
                    efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(300, 50)));
   efl_gfx_entity_visible_set(slider, EINA_TRUE);
   efl_ui_focus_util_focus(slider);
   ck_assert(EINA_DBL_EQ(efl_ui_range_value_get(slider), 1.0));

   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
   // Already at the maximum: the key moves nothing.
   evas_event_feed_key_down(evas_object_evas_get(slider), "Right", "Right", "", "",
                            time(NULL), NULL);
   ecore_main_loop_iterate();
   ck_assert_uint_eq(model_changes, 0);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

static Eo *
_spin_button(Eo *win, Eo *model)
{
   Eo *spin = efl_add(EFL_UI_SPIN_BUTTON_CLASS, win,
                      efl_ui_view_model_set(efl_added, model),
                      efl_ui_property_bind(efl_added, "range_value", "count"),
                      efl_ui_range_limits_set(efl_added, 0, 10),
                      efl_ui_range_step_set(efl_added, 1),
                      efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(200, 50)));

   efl_gfx_entity_visible_set(spin, EINA_TRUE);
   return spin;
}

static double
_model_double(Eo *model, const char *property)
{
   Eina_Value *v = _model_get(model, property);
   double d = -1;

   eina_value_double_get(v, &d);
   eina_value_free(v);
   return d;
}

EFL_START_TEST(spin_button_model_change_does_not_loop)
{
   Eo *win = _window();
   Eo *model = _model_new("count", eina_value_double_new(3.0));
   Eo *spin = _spin_button(win, model);

   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
   _model_set(model, "count", eina_value_double_new(7.0));
   ecore_main_loop_iterate();
   ck_assert(EINA_DBL_EQ(efl_ui_range_value_get(spin), 7.0));
   ck_assert_uint_eq(model_changes, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

static Eo *
_open_entry(Eo *spin)
{
   Eo *entry;

   efl_ui_spin_button_direct_text_input_set(spin, EINA_TRUE);
   efl_ui_focus_util_focus(efl_content_get(efl_part(spin, "efl.text_button")));
   get_me_to_those_events(spin);
   entry = efl_content_get(efl_part(spin, "efl.entry"));
   ck_assert_ptr_ne(entry, NULL);
   efl_ui_focus_util_focus(entry);
   get_me_to_those_events(spin);
   return entry;
}

static void
_leave_entry(Eo *spin)
{
   efl_ui_focus_util_focus(efl_content_get(efl_part(spin, "efl.inc_button")));
   get_me_to_those_events(spin);
}

EFL_START_TEST(spin_button_entry_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("count", eina_value_double_new(3.0));
   Eo *spin = _spin_button(win, model);
   Eo *entry;

   get_me_to_those_events(spin);
   entry = _open_entry(spin);
   elm_object_text_set(entry, "");
   write_key_sequence(spin, "8");
   get_me_to_those_events(spin);
   _leave_entry(spin);
   ck_assert_msg(EINA_DBL_EQ(efl_ui_range_value_get(spin), 8.0), "value %f entry %s",
                 efl_ui_range_value_get(spin), elm_object_text_get(entry));
   ck_assert(EINA_DBL_EQ(_model_double(model, "count"), 8.0));
}
EFL_END_TEST

EFL_START_TEST(spin_button_stale_entry_is_not_written_back)
{
   Eo *win = _window();
   Eo *model = _model_new("count", eina_value_double_new(3.0));
   Eo *spin = _spin_button(win, model);

   get_me_to_those_events(spin);
   _open_entry(spin);
   // The model moves on while the entry shows the value it opened with.
   _model_set(model, "count", eina_value_double_new(7.0));
   ecore_main_loop_iterate();
   _leave_entry(spin);
   ck_assert(EINA_DBL_EQ(efl_ui_range_value_get(spin), 7.0));
   ck_assert(EINA_DBL_EQ(_model_double(model, "count"), 7.0));
}
EFL_END_TEST

EFL_START_TEST(radio_click_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("on", eina_value_bool_new(EINA_FALSE));
   Eo *radio;
   Eina_Value *v;
   Eina_Bool b = EINA_FALSE;

   radio = efl_add(EFL_UI_RADIO_CLASS, win,
                   efl_ui_view_model_set(efl_added, model),
                   efl_ui_property_bind(efl_added, "selected", "on"),
                   efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(100, 50)));
   efl_gfx_entity_visible_set(radio, EINA_TRUE);

   click_object(radio);
   ecore_main_loop_iterate();
   ck_assert(efl_ui_selectable_selected_get(radio));
   v = _model_get(model, "on");
   eina_value_bool_get(v, &b);
   eina_value_free(v);
   ck_assert(b);
}
EFL_END_TEST

/* A radio box shows and edits the value of its group: binding
 * "selected_value" follows the model both ways. Radios are packed before the
 * binding exists, as the group refuses a value none of its radios holds. */
static Eo *
_unit_box(Eo *win, Eo *model, Eo **radios)
{
   Eo *box = efl_add(EFL_UI_RADIO_BOX_CLASS, win,
                     efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(300, 150)));
   int i;

   for (i = 0; i < 3; i++)
     {
        radios[i] = efl_add(EFL_UI_RADIO_CLASS, box,
                            efl_ui_radio_state_value_set(efl_added, i + 1),
                            efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 40)));
        efl_pack_end(box, radios[i]);
        efl_gfx_entity_visible_set(radios[i], EINA_TRUE);
     }
   efl_ui_view_model_set(box, model);
   efl_ui_property_bind(box, "selected_value", "unit");
   efl_gfx_entity_visible_set(box, EINA_TRUE);
   efl_canvas_group_calculate(box);
   ecore_main_loop_iterate();
   return box;
}

static int
_model_int(Eo *model, const char *property)
{
   Eina_Value *v = _model_get(model, property);
   int i = -1;

   eina_value_int_convert(v, &i);
   eina_value_free(v);
   return i;
}

EFL_START_TEST(radio_box_shows_the_model_value)
{
   Eo *win = _window();
   Eo *model = _model_new("unit", eina_value_int_new(2));
   Eo *radios[3];
   Eo *box = _unit_box(win, model, radios);

   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(box), 2);
   ck_assert(efl_ui_selectable_selected_get(radios[1]));
   ck_assert(!efl_ui_selectable_selected_get(radios[0]));
}
EFL_END_TEST

EFL_START_TEST(radio_box_follows_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("unit", eina_value_int_new(1));
   Eo *radios[3];
   Eo *box = _unit_box(win, model, radios);

   _model_set(model, "unit", eina_value_int_new(3));
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(box), 3);
   ck_assert(efl_ui_selectable_selected_get(radios[2]));
   ck_assert(!efl_ui_selectable_selected_get(radios[0]));
}
EFL_END_TEST

EFL_START_TEST(radio_box_press_reaches_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("unit", eina_value_int_new(1));
   Eo *radios[3];
   Eo *box = _unit_box(win, model, radios);

   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
   click_object(radios[2]);
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(box), 3);
   ck_assert_int_eq(_model_int(model, "unit"), 3);
   // The box's own write comes back through the model and must stop there
   ck_assert_uint_eq(model_changes, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

EFL_START_TEST(radio_box_programmatic_value_does_not_reach_the_model)
{
   Eo *win = _window();
   Eo *model = _model_new("unit", eina_value_int_new(1));
   Eo *radios[3];
   Eo *box = _unit_box(win, model, radios);

   efl_ui_radio_group_selected_value_set(box, 2);
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(box), 2);
   ck_assert_int_eq(_model_int(model, "unit"), 1);
}
EFL_END_TEST

EFL_START_TEST(radio_box_model_change_does_not_loop)
{
   Eo *win = _window();
   Eo *model = _model_new("unit", eina_value_int_new(1));
   Eo *radios[3];

   _unit_box(win, model, radios);
   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
   _model_set(model, "unit", eina_value_int_new(2));
   ecore_main_loop_iterate();
   ck_assert_uint_eq(model_changes, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

EFL_START_TEST(radio_box_pressing_the_selected_radio_writes_nothing)
{
   Eo *win = _window();
   Eo *model = _model_new("unit", eina_value_int_new(2));
   Eo *radios[3];
   Eo *box = _unit_box(win, model, radios);

   model_changes = 0;
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
   click_object(radios[1]);
   ecore_main_loop_iterate();
   ck_assert(efl_ui_selectable_selected_get(radios[1]));
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(box), 2);
   ck_assert_int_eq(_model_int(model, "unit"), 2);
   ck_assert_uint_eq(model_changes, 0);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _model_changed, NULL);
}
EFL_END_TEST

EFL_START_TEST(radio_box_deselecting_press_writes_minus_one)
{
   Eo *win = _window();
   Eo *model = _model_new("unit", eina_value_int_new(2));
   Eo *radios[3];
   Eo *box = _unit_box(win, model, radios);

   efl_ui_selectable_allow_manual_deselection_set(box, EINA_TRUE);
   click_object(radios[1]);
   ecore_main_loop_iterate();
   ck_assert(!efl_ui_selectable_selected_get(radios[1]));
   ck_assert_int_eq(_model_int(model, "unit"), -1);
}
EFL_END_TEST

EFL_START_TEST(radio_box_shows_a_model_value_of_minus_one)
{
   Eo *win = _window();
   Eo *model = _model_new("unit", eina_value_int_new(2));
   Eo *radios[3];
   Eo *box = _unit_box(win, model, radios);

   _model_set(model, "unit", eina_value_int_new(-1));
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(box), -1);
   ck_assert(!efl_ui_selectable_selected_get(radios[1]));
}
EFL_END_TEST

/* A widget that finds its model through a provider follows the provider to a
 * new model, and then hears that model change as it heard the first. */
EFL_START_TEST(efl_ui_model_provider_live_edit)
{
   Eo *win = _window();
   Eo *m1 = _model_new("t", eina_value_string_new("one"));
   Eo *m2 = _model_new("t", eina_value_string_new("two"));
   Eo *box, *provider, *label;

   box = efl_add(EFL_UI_BOX_CLASS, win);
   provider = efl_add(EFL_MODEL_PROVIDER_CLASS, box);
   efl_provider_register(box, EFL_MODEL_PROVIDER_CLASS, provider);
   label = efl_add(EFL_UI_TEXTBOX_CLASS, box,
                   efl_ui_property_bind(efl_added, "text", "t"));
   efl_pack_end(box, label);
   efl_content_set(win, box);

   efl_ui_view_model_set(provider, m1);
   ck_assert_str_eq(efl_text_get(label), "one");
   _model_set(m1, "t", eina_value_string_new("one again"));
   ck_assert_str_eq(efl_text_get(label), "one again");

   // The provider moves on to another model
   efl_ui_view_model_set(provider, m2);
   ck_assert_str_eq(efl_text_get(label), "two");

   _model_set(m2, "t", eina_value_string_new("live edit"));
   ck_assert_str_eq(efl_text_get(label), "live edit");

   // What the old model does is not the label's business any more
   _model_set(m1, "t", eina_value_string_new("stale"));
   ck_assert_str_eq(efl_text_get(label), "live edit");

   efl_unref(m1);
   efl_unref(m2);
}
EFL_END_TEST

static unsigned int view_model_changes;

static void
_view_model_changed(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   view_model_changes++;
}

// Setting the model a widget already has changes nothing: no model,changed,
// and the binding keeps showing what the model holds. Another model is told.
EFL_START_TEST(same_model_set_again_emits_nothing)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("kept"));
   Eo *other = _model_new("t", eina_value_string_new("other"));
   Eo *label;

   label = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                   efl_ui_view_model_set(efl_added, model),
                   efl_ui_property_bind(efl_added, "text", "t"));
   ck_assert_str_eq(efl_text_get(label), "kept");

   view_model_changes = 0;
   efl_event_callback_add(label, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _view_model_changed, NULL);
   efl_ui_view_model_set(label, model);
   ck_assert_uint_eq(view_model_changes, 0);
   ck_assert_ptr_eq(efl_ui_view_model_get(label), model);
   ck_assert_str_eq(efl_text_get(label), "kept");

   _model_set(model, "t", eina_value_string_new("still bound"));
   ck_assert_str_eq(efl_text_get(label), "still bound");

   efl_ui_view_model_set(label, other);
   ck_assert_uint_eq(view_model_changes, 1);
   ck_assert_str_eq(efl_text_get(label), "other");

   efl_event_callback_del(label, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _view_model_changed, NULL);
   efl_unref(model);
   efl_unref(other);
}
EFL_END_TEST

// A provider set to the model it already has tells nobody, so the widgets it
// feeds are not made to start over; a model found through a provider and then
// set explicitly is still announced, as the widget stops following it.
EFL_START_TEST(provider_set_to_same_model_emits_nothing)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("one"));
   Eo *other = _model_new("t", eina_value_string_new("other"));
   Eo *box, *provider, *label;

   box = efl_add(EFL_UI_BOX_CLASS, win);
   provider = efl_add(EFL_MODEL_PROVIDER_CLASS, box);
   efl_provider_register(box, EFL_MODEL_PROVIDER_CLASS, provider);
   label = efl_add(EFL_UI_TEXTBOX_CLASS, box,
                   efl_ui_property_bind(efl_added, "text", "t"));
   efl_pack_end(box, label);
   efl_content_set(win, box);

   efl_ui_view_model_set(provider, model);
   ck_assert_str_eq(efl_text_get(label), "one");

   view_model_changes = 0;
   efl_event_callback_add(provider, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _view_model_changed, NULL);
   efl_event_callback_add(label, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _view_model_changed, NULL);
   efl_ui_view_model_set(provider, model);
   ck_assert_uint_eq(view_model_changes, 0);
   ck_assert_str_eq(efl_text_get(label), "one");

   efl_ui_view_model_set(label, model);
   ck_assert_uint_eq(view_model_changes, 1);

   // It no longer follows the provider
   efl_ui_view_model_set(provider, other);
   ck_assert_ptr_eq(efl_ui_view_model_get(label), model);
   ck_assert_str_eq(efl_text_get(label), "one");

   efl_event_callback_del(provider, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _view_model_changed, NULL);
   efl_event_callback_del(label, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _view_model_changed, NULL);
   efl_unref(model);
   efl_unref(other);
}
EFL_END_TEST

// A widget whose model was set explicitly, and then set to NULL, looks for the
// model of its provider again and shows it.
EFL_START_TEST(model_set_null_finds_the_provider_model)
{
   Eo *win = _window();
   Eo *own = _model_new("t", eina_value_string_new("own"));
   Eo *provided = _model_new("t", eina_value_string_new("provided"));
   Eo *box, *provider, *label;

   box = efl_add(EFL_UI_BOX_CLASS, win);
   provider = efl_add(EFL_MODEL_PROVIDER_CLASS, box);
   efl_provider_register(box, EFL_MODEL_PROVIDER_CLASS, provider);
   efl_ui_view_model_set(provider, provided);
   label = efl_add(EFL_UI_TEXTBOX_CLASS, box,
                   efl_ui_view_model_set(efl_added, own),
                   efl_ui_property_bind(efl_added, "text", "t"));
   efl_pack_end(box, label);
   efl_content_set(win, box);
   ck_assert_ptr_eq(efl_ui_view_model_get(label), own);
   ck_assert_str_eq(efl_text_get(label), "own");

   efl_ui_view_model_set(label, NULL);
   ck_assert_ptr_eq(efl_ui_view_model_get(label), provided);
   ck_assert_str_eq(efl_text_get(label), "provided");

   efl_unref(own);
   efl_unref(provided);
}
EFL_END_TEST

/* A factory binds every item again each time it hands one out, reused or
 * not. Binding the same key again replaces the binding: nothing piles up. */
EFL_START_TEST(rebinding_a_key_replaces_the_binding)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("first"));
   Eo *txt;
   Efl_Ui_Widget_Data *pd;
   int i;

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_ui_view_model_set(efl_added, model));
   for (i = 0; i < 6; i++)
     ck_assert_int_eq(efl_ui_property_bind(txt, "text", "t"), 0);

   pd = efl_data_scope_get(txt, EFL_UI_WIDGET_CLASS);
   ck_assert_int_eq(eina_hash_population(pd->properties.model_lookup), 1);
   ck_assert_int_eq(eina_hash_population(pd->properties.view_lookup), 1);
   ck_assert_str_eq(efl_text_get(txt), "first");

   _model_set(model, "t", eina_value_string_new("second"));
   ck_assert_str_eq(efl_text_get(txt), "second");
   efl_unref(model);
}
EFL_END_TEST

// Binding a key to no property takes the binding away, and adds none.
EFL_START_TEST(binding_to_no_property_unbinds)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("first"));
   Eo *txt;

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_ui_view_model_set(efl_added, model),
                 efl_ui_property_bind(efl_added, "text", "t"));
   ck_assert_str_eq(efl_text_get(txt), "first");

   ck_assert_int_eq(efl_ui_property_bind(txt, "text", NULL), 0);

   _model_set(model, "t", eina_value_string_new("second"));
   ck_assert_str_eq(efl_text_get(txt), "first");
   efl_unref(model);
}
EFL_END_TEST

// Binding a part again replaces what it was bound to: it follows the new
// property only, and the old one has no hold on it any more.
EFL_START_TEST(rebinding_a_layout_part_replaces_the_binding)
{
   Eo *win = _window();
   Eo *model = _model_new("title", eina_value_string_new("T"));
   Eo *ly;
   char buf[PATH_MAX];

   _model_set(model, "name", eina_value_string_new("N"));

   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "layout"));

   ck_assert_int_eq(efl_ui_property_bind(ly, "text", "title"), 0);
   ck_assert_int_eq(efl_ui_property_bind(ly, "text", "name"), 0);
   // The same binding again, as a factory does for a reused item
   ck_assert_int_eq(efl_ui_property_bind(ly, "text", "name"), 0);
   efl_ui_view_model_set(ly, model);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(efl_part(ly, "text")), "N");

   _model_set(model, "title", eina_value_string_new("T2"));
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(efl_part(ly, "text")), "N");

   _model_set(model, "name", eina_value_string_new("N2"));
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(efl_part(ly, "text")), "N2");
   efl_unref(model);
}
EFL_END_TEST

// A part bound to no property is not bound any more: it keeps what it shows
// and stops following the model.
EFL_START_TEST(rebinding_a_layout_part_to_nothing_unbinds_it)
{
   Eo *win = _window();
   Eo *model = _model_new("title", eina_value_string_new("T"));
   Eo *ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   char buf[PATH_MAX];

   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "bind_parts_layout"));
   ck_assert_int_eq(efl_ui_property_bind(ly, "t1", "title"), 0);
   efl_ui_view_model_set(ly, model);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(efl_part(ly, "t1")), "T");

   ck_assert_int_eq(efl_ui_property_bind(ly, "t1", NULL), 0);
   _model_set(model, "title", eina_value_string_new("T2"));
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(efl_part(ly, "t1")), "T");
   efl_unref(model);
}
EFL_END_TEST

// Several parts bound to one property: rebinding one of them takes only that
// one away from the property, the others keep following it. Each part takes
// its turn, as the order the stale entries are found in is not defined.
EFL_START_TEST(rebinding_one_of_several_parts_keeps_the_others)
{
   static const char *const parts[] = { "t1", "t2", "t3" };
   Eo *win = _window();
   Eo *m1 = _model_new("title", eina_value_string_new("T"));
   Eo *m2 = _model_new("title", eina_value_string_new("T2"));
   char buf[PATH_MAX];
   unsigned int i, j;

   _model_set(m1, "name", eina_value_string_new("N"));
   _model_set(m2, "name", eina_value_string_new("N2"));
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(parts); i++)
     {
        Eo *ly = efl_add(EFL_UI_LAYOUT_CLASS, win);

        ck_assert(efl_file_simple_load(ly, buf, "bind_parts_layout"));
        for (j = 0; j < EINA_C_ARRAY_LENGTH(parts); j++)
          {
             ck_assert_int_eq(efl_ui_property_bind(ly, parts[j], "title"), 0);
          }
        ck_assert_int_eq(efl_ui_property_bind(ly, parts[i], "name"), 0);

        // Binding a model updates every bound part from scratch
        efl_ui_view_model_set(ly, m1);
        ecore_main_loop_iterate();
        efl_ui_view_model_set(ly, m2);
        ecore_main_loop_iterate();
        for (j = 0; j < EINA_C_ARRAY_LENGTH(parts); j++)
          {
             ck_assert_str_eq(efl_text_get(efl_part(ly, parts[j])), (i == j) ? "N2" : "T2");
          }
     }
   efl_unref(m1);
   efl_unref(m2);
}
EFL_END_TEST

/* A model outlives the provider that handed it to a widget. The widget has
 * to stop listening to it with the provider, or the model calls into a widget
 * that has since been freed. */
EFL_START_TEST(efl_ui_model_provider_dies_first)
{
   Eo *win = _window();
   Eo *model = _model_new("t", eina_value_string_new("one"));
   Eo *box, *provider, *label;
   unsigned int before = efl_event_callback_count(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED);

   box = efl_add(EFL_UI_BOX_CLASS, win);
   provider = efl_add(EFL_MODEL_PROVIDER_CLASS, box);
   efl_provider_register(box, EFL_MODEL_PROVIDER_CLASS, provider);
   label = efl_add(EFL_UI_TEXTBOX_CLASS, box,
                   efl_ui_property_bind(efl_added, "text", "t"));
   efl_pack_end(box, label);
   efl_ui_view_model_set(provider, model);
   ck_assert_str_eq(efl_text_get(label), "one");
   ck_assert_int_gt(efl_event_callback_count(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED), before);

   efl_del(provider);
   ck_assert_int_eq(efl_event_callback_count(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED), before);

   // Nothing is called, now or after the widget is gone
   _model_set(model, "t", eina_value_string_new("two"));
   efl_del(label);
   _model_set(model, "t", eina_value_string_new("three"));
   efl_unref(model);
}
EFL_END_TEST

void
efl_ui_test_property_bind(TCase *tc)
{
   tcase_add_test(tc, textbox_user_edit_reaches_the_model);
   tcase_add_test(tc, property_bind_null_unbinds);
   tcase_add_test(tc, efl_ui_model_provider_live_edit);
   tcase_add_test(tc, efl_ui_model_provider_dies_first);
   tcase_add_test(tc, rebinding_a_key_replaces_the_binding);
   tcase_add_test(tc, rebinding_a_layout_part_replaces_the_binding);
   tcase_add_test(tc, rebinding_one_of_several_parts_keeps_the_others);
   tcase_add_test(tc, binding_to_no_property_unbinds);
   tcase_add_test(tc, rebinding_a_layout_part_to_nothing_unbinds_it);
   tcase_add_test(tc, textbox_model_change_does_not_loop);
   tcase_add_test(tc, textbox_typing_in_the_middle_keeps_the_cursor);
   tcase_add_test(tc, textbox_typing_at_the_start_keeps_the_cursor);
   tcase_add_test(tc, textbox_typing_keeps_the_selection);
   tcase_add_test(tc, textbox_cut_reaches_the_model);
   tcase_add_test(tc, textbox_paste_reaches_the_model);
   tcase_add_test(tc, part_binding_does_not_swallow_the_widget_write_back);
   tcase_add_test(tc, check_toggle_style_emits_once);
   tcase_add_test(tc, slider_refused_value_does_not_reach_the_model);
   tcase_add_test(tc, spin_button_model_change_does_not_loop);
   tcase_add_test(tc, spin_button_entry_reaches_the_model);
   tcase_add_test(tc, spin_button_stale_entry_is_not_written_back);
   tcase_add_test(tc, radio_click_reaches_the_model);
   tcase_add_test(tc, radio_box_shows_the_model_value);
   tcase_add_test(tc, radio_box_follows_the_model);
   tcase_add_test(tc, radio_box_press_reaches_the_model);
tcase_add_test(tc, same_model_set_again_emits_nothing);
tcase_add_test(tc, provider_set_to_same_model_emits_nothing);
tcase_add_test(tc, model_set_null_finds_the_provider_model);
   tcase_add_test(tc, radio_box_programmatic_value_does_not_reach_the_model);
   tcase_add_test(tc, radio_box_model_change_does_not_loop);
   tcase_add_test(tc, radio_box_pressing_the_selected_radio_writes_nothing);
   tcase_add_test(tc, radio_box_deselecting_press_writes_minus_one);
   tcase_add_test(tc, radio_box_shows_a_model_value_of_minus_one);
   tcase_add_test(tc, check_click_reaches_the_model);
   tcase_add_test(tc, check_model_change_does_not_loop);
   tcase_add_test(tc, slider_key_reaches_the_model);
   tcase_add_test(tc, slider_model_change_does_not_loop);
   tcase_add_test(tc, spin_button_wheel_reaches_the_model);
}
