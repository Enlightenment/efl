#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#define EFL_ACCESS_OBJECT_PROTECTED
#include <Efl_Ui.h>
#include <Elementary.h>
#include "efl_ui_suite.h"

#define BUSY_STATE (1ULL << EFL_ACCESS_STATE_TYPE_BUSY)

typedef struct
{
   Eina_Stringshare *last;
   int on;
   int off;
} Busy_Signals;

static void
_signal_cb(void *data, Efl_Layout_Signal *obj EINA_UNUSED, const char *emission,
           const char *source EINA_UNUSED)
{
   Busy_Signals *signals = data;

   eina_stringshare_replace(&signals->last, emission);
   if (!strcmp(emission, "efl,state,busy,on")) signals->on++;
   else signals->off++;
}

static void
_changed_cb(void *data, const Efl_Event *ev)
{
   int *changes = data;

   (*changes)++;
   ck_assert_int_eq(*(Eina_Bool *)ev->info, efl_ui_busy_get(ev->object));
}

static void
_clicked_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *clicks = data;

   (*clicks)++;
}

static Eina_Bool
_state_busy(Eo *obj)
{
   return !!(efl_access_object_state_set_get(obj) & BUSY_STATE);
}

/* The widgets something is waited on behind have the mixin, and the ones
   with nothing to wait on do not. */
EFL_START_TEST(busy_is_on_the_widgets_waited_on)
{
   const Efl_Class *with[] = {
      EFL_UI_BUTTON_CLASS, EFL_UI_COLLECTION_VIEW_CLASS, EFL_UI_LIST_VIEW_CLASS,
      EFL_UI_GRID_VIEW_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS, EFL_UI_GRID_DEFAULT_ITEM_CLASS,
      EFL_UI_IMAGE_CLASS, EFL_UI_LAYOUT_CLASS, EFL_UI_TEXTBOX_CLASS,
   };
   const Efl_Class *without[] = {
      EFL_UI_CHECK_CLASS, EFL_UI_SLIDER_CLASS, EFL_UI_LABEL_CLASS, EFL_UI_BOX_CLASS,
   };
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   unsigned int i;

   ck_assert(efl_isa(win, EFL_UI_BUSY_MIXIN));
   for (i = 0; i < EINA_C_ARRAY_LENGTH(with); i++)
     {
        Eo *obj = efl_add(with[i], win);

        ck_assert_msg(efl_isa(obj, EFL_UI_BUSY_MIXIN), "%s is not busy-capable",
                      efl_class_name_get(with[i]));
     }
   for (i = 0; i < EINA_C_ARRAY_LENGTH(without); i++)
     {
        Eo *obj = efl_add(without[i], win);

        ck_assert_msg(!efl_isa(obj, EFL_UI_BUSY_MIXIN), "%s should have nothing to wait on",
                      efl_class_name_get(without[i]));
     }
}
EFL_END_TEST

/* The same property, event and accessibility state on every class: idle to
   begin with, one event per change and none for a repeat, idle again once
   cleared. */
EFL_START_TEST(busy_property_event_and_state)
{
   const Efl_Class *classes[] = {
      EFL_UI_BUTTON_CLASS, EFL_UI_COLLECTION_VIEW_CLASS, EFL_UI_LIST_VIEW_CLASS,
      EFL_UI_GRID_VIEW_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS, EFL_UI_GRID_DEFAULT_ITEM_CLASS,
      EFL_UI_IMAGE_CLASS, EFL_UI_LAYOUT_CLASS, EFL_UI_TEXTBOX_CLASS,
   };
   unsigned int i;
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);

   for (i = 0; i <= EINA_C_ARRAY_LENGTH(classes); i++)
     {
        const Efl_Class *klass = (i < EINA_C_ARRAY_LENGTH(classes)) ? classes[i] : EFL_UI_WIN_CLASS;
        Eo *obj = (klass == EFL_UI_WIN_CLASS) ? win : efl_add(klass, win);
        int changes = 0;

        ck_assert_msg(obj != NULL, "could not make a %s", efl_class_name_get(klass));
        efl_event_callback_add(obj, EFL_UI_BUSY_EVENT_BUSY_CHANGED, _changed_cb, &changes);
        ck_assert(!efl_ui_busy_get(obj));
        ck_assert(!_state_busy(obj));

        efl_ui_busy_set(obj, EINA_TRUE);
        efl_ui_busy_set(obj, EINA_TRUE);
        ck_assert(efl_ui_busy_get(obj));
        ck_assert(_state_busy(obj));
        ck_assert_int_eq(changes, 1);

        efl_ui_busy_set(obj, EINA_FALSE);
        efl_ui_busy_set(obj, EINA_FALSE);
        ck_assert(!efl_ui_busy_get(obj));
        ck_assert(!_state_busy(obj));
        ck_assert_int_eq(changes, 2);
     }
}
EFL_END_TEST

static Eo *
_make(const Efl_Class *klass, Eo *win)
{
   Eo *obj = efl_add(klass, win);
   char buf[PATH_MAX];

   /* A layout with no file loaded has no theme to tell. */
   if (klass == EFL_UI_LAYOUT_CLASS)
     {
        snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
        ck_assert(efl_file_simple_load(obj, buf, "layout"));
     }
   return obj;
}

/* A layout tells its theme once per change, tells it again to a theme applied
   anew while busy, and nothing to one applied anew while idle. */
EFL_START_TEST(busy_tells_the_theme)
{
   const Efl_Class *classes[] = {
      EFL_UI_BUTTON_CLASS, EFL_UI_COLLECTION_VIEW_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS,
      EFL_UI_LAYOUT_CLASS, EFL_UI_TEXTBOX_CLASS,
   };
   unsigned int i;
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(classes); i++)
     {
        Busy_Signals signals = { 0 };
        Eo *obj = _make(classes[i], win);

        efl_layout_signal_callback_add(obj, "efl,state,busy,*", "efl", &signals, _signal_cb, NULL);
        efl_ui_widget_theme_apply(obj);
        ecore_main_loop_iterate();
        ck_assert_int_eq(signals.on + signals.off, 0);

        efl_ui_busy_set(obj, EINA_TRUE);
        efl_ui_busy_set(obj, EINA_TRUE);
        ecore_main_loop_iterate();
        ck_assert_msg(signals.on == 1, "%s: %d on", efl_class_name_get(classes[i]), signals.on);
        ck_assert_int_eq(signals.off, 0);
        ck_assert_str_eq(signals.last, "efl,state,busy,on");

        /* An Efl.Ui.Layout holds a file of the application's, not a theme
           group: there is no theme to apply anew. */
        if (classes[i] != EFL_UI_LAYOUT_CLASS)
          {
             efl_ui_widget_theme_apply(obj);
             ecore_main_loop_iterate();
             ck_assert_msg(signals.on == 2, "%s: %d on", efl_class_name_get(classes[i]), signals.on);
          }
        ck_assert(efl_ui_busy_get(obj));

        efl_ui_busy_set(obj, EINA_FALSE);
        ecore_main_loop_iterate();
        ck_assert_int_eq(signals.off, 1);
        ck_assert_str_eq(signals.last, "efl,state,busy,off");

        efl_ui_widget_theme_apply(obj);
        ecore_main_loop_iterate();
        ck_assert_int_eq(signals.on, (classes[i] == EFL_UI_LAYOUT_CLASS) ? 1 : 2);
        ck_assert_int_eq(signals.off, 1);
        eina_stringshare_del(signals.last);
     }
}
EFL_END_TEST

/* Busy belongs to the widget it is set on: a busy parent does not make what
   it holds busy, a busy child does not make its parent busy, and each clears
   on its own. */
EFL_START_TEST(busy_is_not_inherited_by_nesting)
{
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   Eo *outer = efl_add(EFL_UI_LAYOUT_CLASS, win);
   Eo *inner = efl_add(EFL_UI_BUTTON_CLASS, outer);

   efl_ui_busy_set(outer, EINA_TRUE);
   ck_assert(!efl_ui_busy_get(inner));
   ck_assert(!_state_busy(inner));

   efl_ui_busy_set(inner, EINA_TRUE);
   efl_ui_busy_set(outer, EINA_FALSE);
   ck_assert(efl_ui_busy_get(inner));
   ck_assert(_state_busy(inner));
   ck_assert(!_state_busy(outer));

   efl_ui_busy_set(outer, EINA_TRUE);
   efl_ui_busy_set(inner, EINA_FALSE);
   ck_assert(efl_ui_busy_get(outer));
   ck_assert(_state_busy(outer));
   ck_assert(!efl_ui_busy_get(inner));

   efl_ui_busy_set(win, EINA_TRUE);
   ck_assert(!efl_ui_busy_get(inner));
}
EFL_END_TEST

/* Busy and disabled are two things: a disabled widget can be made busy and
   told so, enabling it changes neither the busy state nor what its theme was
   told, and clearing it leaves the widget disabled. */
EFL_START_TEST(busy_while_disabled)
{
   Busy_Signals signals = { 0 };
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   Eo *btn = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_layout_signal_callback_add(btn, "efl,state,busy,*", "efl", &signals, _signal_cb, NULL);
   efl_ui_widget_disabled_set(btn, EINA_TRUE);
   efl_ui_busy_set(btn, EINA_TRUE);
   ecore_main_loop_iterate();
   ck_assert(efl_ui_widget_disabled_get(btn));
   ck_assert(efl_ui_busy_get(btn));
   ck_assert(_state_busy(btn));
   ck_assert_int_eq(signals.on, 1);

   efl_ui_widget_disabled_set(btn, EINA_FALSE);
   ecore_main_loop_iterate();
   ck_assert(efl_ui_busy_get(btn));
   ck_assert(_state_busy(btn));
   ck_assert_int_eq(signals.on, 1);
   ck_assert_int_eq(signals.off, 0);

   efl_ui_widget_disabled_set(btn, EINA_TRUE);
   efl_ui_busy_set(btn, EINA_FALSE);
   ecore_main_loop_iterate();
   ck_assert(efl_ui_widget_disabled_get(btn));
   ck_assert(!efl_ui_busy_get(btn));
   ck_assert(!_state_busy(btn));
   ck_assert_int_eq(signals.off, 1);

   efl_ui_widget_disabled_set(btn, EINA_FALSE);
   ck_assert(!efl_ui_widget_disabled_get(btn));
   ck_assert(!efl_ui_busy_get(btn));
   eina_stringshare_del(signals.last);
}
EFL_END_TEST

/* Busy is a hint, not a lock: a busy button is still clicked, a busy
   textbox still takes what is typed, and clearing busy changes neither. */
EFL_START_TEST(busy_does_not_refuse_input)
{
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   Eo *btn = efl_add(EFL_UI_BUTTON_CLASS, win,
                     efl_text_set(efl_added, "Go"),
                     efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(100, 50)),
                     efl_gfx_entity_visible_set(efl_added, EINA_TRUE));
   Eo *txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                     efl_text_interactive_editable_set(efl_added, EINA_TRUE),
                     efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(300, 300)),
                     efl_gfx_entity_visible_set(efl_added, EINA_TRUE));
   Evas *e = evas_object_evas_get(txt);
   int clicks = 0;

   efl_gfx_entity_position_set(txt, EINA_POSITION2D(0, 100));
   efl_gfx_entity_size_set(win, EINA_SIZE2D(400, 400));
   efl_gfx_entity_visible_set(win, EINA_TRUE);
   efl_event_callback_add(btn, EFL_INPUT_EVENT_CLICKED, _clicked_cb, &clicks);
   get_me_to_those_events(win);

   efl_ui_busy_set(btn, EINA_TRUE);
   click_object_at(btn, 50, 25);
   ecore_main_loop_iterate();
   ck_assert_int_eq(clicks, 1);
   ck_assert(efl_ui_busy_get(btn));

   efl_ui_busy_set(txt, EINA_TRUE);
   efl_ui_focus_util_focus(txt);
   evas_event_feed_key_down(e, "a", "a", "a", "a", time(NULL), NULL);
   evas_event_feed_key_up(e, "a", "a", "a", "a", time(NULL), NULL);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(txt), "a");
   ck_assert(efl_ui_busy_get(txt));

   efl_ui_busy_set(txt, EINA_FALSE);
   evas_event_feed_key_down(e, "b", "b", "b", "b", time(NULL), NULL);
   evas_event_feed_key_up(e, "b", "b", "b", "b", time(NULL), NULL);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(txt), "ab");
}
EFL_END_TEST

/* The mixin sits before Efl.Ui.Widget's implementations: a theme applied anew
   keeps working for a widget that is not busy, and the accessibility state
   set keeps what the class already reports. */
EFL_START_TEST(busy_keeps_the_other_states)
{
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   Eo *btn = efl_add(EFL_UI_BUTTON_CLASS, win);
   Efl_Access_State_Set before, during;

   efl_ui_widget_disabled_set(btn, EINA_TRUE);
   before = efl_access_object_state_set_get(btn);
   ck_assert(!(before & BUSY_STATE));

   efl_ui_busy_set(btn, EINA_TRUE);
   during = efl_access_object_state_set_get(btn);
   ck_assert(during & BUSY_STATE);
   ck_assert(((during & ~BUSY_STATE) == before));

   efl_ui_busy_set(btn, EINA_FALSE);
   ck_assert(efl_access_object_state_set_get(btn) == before);
   ck_assert_int_eq(efl_ui_widget_theme_apply(btn), EFL_UI_THEME_APPLY_ERROR_NONE);
}
EFL_END_TEST

/* What a file loaded into a busy widget brings is a theme of its own, idle to
   begin with: the widget tells it again. */
EFL_START_TEST(busy_tells_a_file_loaded_while_busy)
{
   const Efl_Class *classes[] = { EFL_UI_LAYOUT_CLASS, EFL_UI_IMAGE_CLASS };
   char buf[PATH_MAX];
   unsigned int i;
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);

   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(classes); i++)
     {
        Busy_Signals signals = { 0 };
        Eo *obj = efl_add(classes[i], win);

        ck_assert(efl_file_simple_load(obj, buf, "layout"));
        ck_assert(efl_layout_signal_callback_add(obj, "efl,state,busy,*", "efl", &signals,
                                                 _signal_cb, NULL));

        efl_ui_busy_set(obj, EINA_TRUE);
        ecore_main_loop_iterate();
        ck_assert_int_eq(signals.on, 1);

        ck_assert(efl_file_simple_load(obj, buf, "layout2"));
        ecore_main_loop_iterate();
        ck_assert_msg(signals.on == 2, "%s: %d on", efl_class_name_get(classes[i]), signals.on);
        ck_assert_int_eq(signals.off, 0);

        efl_ui_busy_set(obj, EINA_FALSE);
        ecore_main_loop_iterate();
        ck_assert_int_eq(signals.off, 1);

        ck_assert(efl_file_simple_load(obj, buf, "layout"));
        ecore_main_loop_iterate();
        ck_assert_int_eq(signals.on, 2);
        ck_assert_int_eq(signals.off, 1);
        eina_stringshare_del(signals.last);
     }
}
EFL_END_TEST

/* A window, and an image that shows a file that is not an edje one, have no
   theme object to tell: they have the accessibility state and the event. */
EFL_START_TEST(busy_without_a_theme_object)
{
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   Eo *img = efl_add(EFL_UI_IMAGE_CLASS, win);
   Busy_Signals signals = { 0 };
   Eo *objs[] = { win, img };
   int changes = 0;
   unsigned int i;

   ck_assert(!efl_isa(win, EFL_LAYOUT_SIGNAL_INTERFACE));
   ck_assert(!efl_layout_signal_callback_add(img, "efl,state,busy,*", "efl", &signals,
                                             _signal_cb, NULL));
   for (i = 0; i < EINA_C_ARRAY_LENGTH(objs); i++)
     {
        efl_event_callback_add(objs[i], EFL_UI_BUSY_EVENT_BUSY_CHANGED, _changed_cb, &changes);
        efl_ui_busy_set(objs[i], EINA_TRUE);
        ck_assert(_state_busy(objs[i]));
     }
   ck_assert_int_eq(changes, 2);
   ck_assert_int_eq(signals.on + signals.off, 0);
}
EFL_END_TEST

/* Efl.Ui.Image_Zoomable loads no theme in the unified API, so it has nothing
   to tell: the state and the event are all there is. Its spinner for its own
   loading is another thing, which busy neither turns nor follows. */
EFL_START_TEST(busy_on_a_zoomable_image)
{
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   Eo *img = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win);
   int changes = 0;

   ck_assert(efl_isa(img, EFL_UI_BUSY_MIXIN));
   efl_event_callback_add(img, EFL_UI_BUSY_EVENT_BUSY_CHANGED, _changed_cb, &changes);
   efl_ui_busy_set(img, EINA_TRUE);
   efl_ui_busy_set(img, EINA_TRUE);
   ck_assert(efl_ui_busy_get(img));
   ck_assert(_state_busy(img));
   ck_assert_int_eq(changes, 1);

   efl_ui_busy_set(img, EINA_FALSE);
   ck_assert(!efl_ui_busy_get(img));
   ck_assert(!_state_busy(img));
   ck_assert_int_eq(changes, 2);
}
EFL_END_TEST

static Eina_Bool
_stop_waiting_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_wait(double seconds)
{
   ecore_timer_add(seconds, _stop_waiting_cb, NULL);
   ecore_main_loop_begin();
}

/* The same when the file is opened by a thread: the theme it brings is told
   once the file is in. */
EFL_START_TEST(busy_tells_a_file_opened_asynchronously)
{
   Busy_Signals signals = { 0 };
   char buf[PATH_MAX];
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   Eo *img = efl_add(EFL_UI_IMAGE_CLASS, win);

   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(img, buf, "layout"));
   ck_assert(efl_layout_signal_callback_add(img, "efl,state,busy,*", "efl", &signals,
                                            _signal_cb, NULL));
   efl_ui_busy_set(img, EINA_TRUE);
   ecore_main_loop_iterate();
   ck_assert_int_eq(signals.on, 1);

   elm_image_async_open_set(img, EINA_TRUE);
   efl_file_simple_load(img, buf, "layout2");
   _wait(0.5);
   ck_assert_int_eq(signals.on, 2);
   ck_assert_int_eq(signals.off, 0);
   eina_stringshare_del(signals.last);
}
EFL_END_TEST

static Eo *
_styled_textbox(Eo *win, const char *style)
{
   Eina_Error err = -1;
   Eo *txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                     err = efl_ui_widget_style_set(efl_added, style));

   ck_assert_int_eq(err, EFL_UI_THEME_APPLY_ERROR_NONE);
   ck_assert_str_eq(efl_ui_widget_style_get(txt), style);
   return txt;
}

static const char *
_part_state(Eo *obj, const char *part)
{
   return edje_object_part_state_get(elm_layout_edje_get(obj), part, NULL);
}

/* The styles Efl.Ui.Textbox declares are in the default theme, and busy moves
   what they draw: the spinner makes room for itself, the bar runs and is put
   away again. The default style shows nothing. */
EFL_START_TEST(busy_textbox_styles)
{
   Eo *win = win_add(NULL, "busy", EFL_UI_WIN_TYPE_BASIC);
   Eo *spinner = _styled_textbox(win, EFL_UI_TEXTBOX_STYLE_BUSY_SPINNER);
   Eo *bar = _styled_textbox(win, EFL_UI_TEXTBOX_STYLE_BUSY_BAR);
   Eo *plain = efl_add(EFL_UI_TEXTBOX_CLASS, win);

   get_me_to_those_events(win);
   ck_assert_str_eq(_part_state(spinner, "efl.text"), "default");
   ck_assert_str_eq(_part_state(bar, "busy_track"), "default");

   efl_ui_busy_set(spinner, EINA_TRUE);
   efl_ui_busy_set(bar, EINA_TRUE);
   efl_ui_busy_set(plain, EINA_TRUE);
   get_me_to_those_events(win);
   ck_assert_str_eq(_part_state(spinner, "efl.text"), "busy");
   ck_assert_str_eq(_part_state(spinner, "efl.text_guide"), "busy");
   ck_assert_str_eq(_part_state(bar, "busy_track"), "busy");
   ck_assert_ptr_eq(edje_object_part_object_get(elm_layout_edje_get(plain), "busy_track"), NULL);

   /* the spinner survives a theme applied anew while busy */
   efl_ui_widget_theme_apply(spinner);
   get_me_to_those_events(win);
   ck_assert_str_eq(_part_state(spinner, "efl.text"), "busy");

   efl_ui_busy_set(spinner, EINA_FALSE);
   get_me_to_those_events(win);
   ck_assert_str_eq(_part_state(spinner, "efl.text"), "default");
   ck_assert_str_eq(_part_state(spinner, "efl.text_guide"), "default");

   /* the bar fills the edge and fades away: 0.15 s, then 0.4 s */
   ck_assert_str_eq(_part_state(bar, "busy_track"), "busy");
   efl_ui_busy_set(bar, EINA_FALSE);
   _wait(1.0);
   ck_assert_str_eq(_part_state(bar, "busy_track"), "default");
}
EFL_END_TEST

void
efl_ui_test_busy(TCase *tc)
{
   tcase_add_test(tc, busy_is_on_the_widgets_waited_on);
   tcase_add_test(tc, busy_property_event_and_state);
   tcase_add_test(tc, busy_tells_the_theme);
   tcase_add_test(tc, busy_is_not_inherited_by_nesting);
   tcase_add_test(tc, busy_while_disabled);
   tcase_add_test(tc, busy_does_not_refuse_input);
   tcase_add_test(tc, busy_keeps_the_other_states);
   tcase_add_test(tc, busy_tells_a_file_loaded_while_busy);
   tcase_add_test(tc, busy_without_a_theme_object);
   tcase_add_test(tc, busy_on_a_zoomable_image);
   tcase_add_test(tc, busy_tells_a_file_opened_asynchronously);
   tcase_add_test(tc, busy_textbox_styles);
}
