#define EFL_NOLEGACY_API_SUPPORT
#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#define EFL_LAYOUT_CALC_PROTECTED
#include <Efl_Ui.h>
#include "efl_ui_suite.h"

static Eina_Value
_propagated_cb(void *data EINA_UNUSED,
               const Eina_Value v,
               const Eina_Future *dead_future EINA_UNUSED)
{
   ecore_main_loop_quit();

   fprintf(stderr, "delivered '%s'\n", eina_value_to_string(&v));

   return v;
}

EFL_START_TEST(efl_ui_layout_test_property_bind)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly;
   Efl_Generic_Model *model;
   Eina_Value vt, vs;
   Eina_Future *f, *f1, *f2;
   int r = 0, g = 0, b = 0, a = 0;
   const char *part_text;
   const char text_value[] = "A random string for elm_layout_property_bind test";

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);

   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "layout"));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);

   vt = eina_value_string_init(text_value);
   f1 = efl_model_property_set(model, "text_property", &vt);

   vs = eina_value_string_init("#0A0D0EFF");
   f2 = efl_model_property_set(model, "background_color", &vs);

   f = eina_future_all(f1, f2);
   eina_future_then(f, _propagated_cb, NULL, NULL);

   efl_ui_property_bind(ly, "text", "text_property");
   efl_ui_property_bind(efl_part(ly, "background"), "color_code", "background_color");
   efl_ui_view_model_set(ly, model);

   ecore_main_loop_begin();

   part_text = efl_text_get(efl_part(ly, "text"));
   ck_assert_str_eq(part_text, text_value);

   efl_gfx_color_get(efl_part(ly, "background"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 0xA);
   ck_assert_int_eq(g, 0xD);
   ck_assert_int_eq(b, 0xE);
   ck_assert_int_eq(a, 0xFF);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_property_bind_provider)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly;
   Efl_Generic_Model *model;
   Efl_Model_Provider *provider;
   Eina_Value vt, vs;
   Eina_Future *f, *f1, *f2;
   int r = 0, g = 0, b = 0, a = 0;
   const char *part_text;
   const char text_value[] = "A random string for elm_layout_property_bind test";

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);

   provider = efl_add(EFL_MODEL_PROVIDER_CLASS, win);
   efl_provider_register(win, EFL_MODEL_PROVIDER_CLASS, provider);

   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "layout"));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);

   vt = eina_value_string_init(text_value);
   f1 = efl_model_property_set(model, "text_property", &vt);

   vs = eina_value_string_init("#0A0D0EFF");
   f2 = efl_model_property_set(model, "background_color", &vs);

   f = eina_future_all(f1, f2);
   eina_future_then(f, _propagated_cb, NULL, NULL);

   efl_ui_property_bind(ly, "text", "text_property");
   efl_ui_property_bind(efl_part(ly, "background"), "color_code", "background_color");
   efl_ui_view_model_set(provider, model);

   ecore_main_loop_begin();

   part_text = efl_text_get(efl_part(ly, "text"));
   ck_assert_str_eq(part_text, text_value);

   efl_gfx_color_get(efl_part(ly, "background"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 0xA);
   ck_assert_int_eq(g, 0xD);
   ck_assert_int_eq(b, 0xE);
   ck_assert_int_eq(a, 0xFF);
}
EFL_END_TEST

static unsigned int _theme_changed_count;
static int _theme_changed_version;

static void
_theme_changed_cb(void *data, const Efl_Event *ev)
{
   Eo *ly = data;

   EINA_SAFETY_ON_FALSE_RETURN(ev->object == ly);
   _theme_changed_count++;
   _theme_changed_version = efl_ui_layout_theme_version_get(ly);
}

// theme,changed is emitted once the theme is applied, so a listener that
// reads the theme version sees the one of the theme just loaded.
EFL_START_TEST(efl_ui_layout_test_theme_changed_sees_new_version)
{
   Eo *win, *ly, *def;
   char first[PATH_MAX], second[PATH_MAX];

   snprintf(first, sizeof(first), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   snprintf(second, sizeof(second), "%s/objects/test_theme_version.edj", ELM_TEST_DATA_DIR);
   def = efl_ui_theme_default_get();
   efl_ui_theme_extension_add(def, first);

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = efl_add(EFL_UI_LAYOUT_CLASS, win,
                efl_ui_layout_theme_set(efl_added, "version_test", NULL, NULL));
   ck_assert_int_eq(efl_ui_layout_theme_version_get(ly), 123);

   _theme_changed_count = 0;
   _theme_changed_version = 0;
   efl_event_callback_add(ly, EFL_UI_LAYOUT_EVENT_THEME_CHANGED, _theme_changed_cb, ly);

   // The overlay answers before the extension: the same group, a version
   // later. Widgets apply their theme again when the theme changes.
   efl_ui_theme_overlay_add(def, second);

   ck_assert_uint_eq(_theme_changed_count, 1);
   ck_assert_int_eq(_theme_changed_version, 124);
   ck_assert_int_eq(efl_ui_layout_theme_version_get(ly), 124);

   efl_event_callback_del(ly, EFL_UI_LAYOUT_EVENT_THEME_CHANGED, _theme_changed_cb, ly);
   efl_ui_theme_overlay_del(def, second);
   efl_ui_theme_extension_del(def, first);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_part_geometry)
{
   char buf[PATH_MAX];
   Eo *win, *ly;
   Eina_Rect r;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "layout"));
   efl_gfx_entity_geometry_set(ly, EINA_RECT(30, 40, 1000, 1000));

   /* relative to the layout, not to the canvas */
   r = efl_gfx_entity_geometry_get(efl_part(ly, "text"));
   ck_assert_int_eq(r.x, 300);
   ck_assert_int_eq(r.y, 20);
   ck_assert_int_eq(r.w, 300);
   ck_assert_int_eq(r.h, 100);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_nested_part_geometry_pending_state)
{
   char buf[PATH_MAX];
   Eo *win, *ly;
   Eina_Rect r;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "nested_parent"));
   efl_gfx_entity_size_set(ly, EINA_SIZE2D(200, 200));

   r = efl_gfx_entity_geometry_get(efl_part(ly, "sub:leaf"));
   ck_assert_int_eq(r.x, 20);
   ck_assert_int_eq(r.w, 80);

   /* the new state is applied, but nothing has calculated the group yet */
   efl_layout_signal_emit(ly, "sub:grow", "test");
   efl_layout_signal_process(ly, EINA_TRUE);

   r = efl_gfx_entity_geometry_get(efl_part(ly, "sub:leaf"));
   ck_assert_int_eq(r.x, 0);
   ck_assert_int_eq(r.y, 0);
   ck_assert_int_eq(r.w, 200);
   ck_assert_int_eq(r.h, 200);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_layout_api_size_min)
{
   Evas_Object *win;
   Eina_Size2D res;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   /* this is just a test to not get segfaults in those calls */
   Eo *layout = efl_add(EFL_UI_LAYOUT_CLASS, win);
   res = efl_layout_calc_size_min(layout, EINA_SIZE2D(2, 2));
   ck_assert_int_eq(res.w, 2);
   ck_assert_int_eq(res.h, 2);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_layout_api_update_hints)
{
   Evas_Object *win;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   /* this is just a test to not get segfaults in those calls */
   Eo *layout = efl_add(EFL_UI_LAYOUT_CLASS, win);
   efl_layout_calc_auto_update_hints_set(layout, EINA_TRUE);
   ck_assert_int_eq(efl_layout_calc_auto_update_hints_get(layout), EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_layout_force)
{
   Evas_Object *win;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   /* this is just a test to not get segfaults in those calls */
   Eo *layout = efl_add(EFL_UI_LAYOUT_CLASS, win);
   efl_layout_calc_force(layout);
}
EFL_END_TEST

/* private */
EAPI Eina_Bool elm_widget_theme_klass_set(Evas_Object *obj, const char *name);
EAPI Eina_Bool elm_widget_theme_style_set(Evas_Object *obj, const char *name);

EFL_START_TEST(efl_ui_layout_test_callback)
{
   Evas_Object *win;
   int called = 0;
   Eina_Bool klass, style;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   efl_add(EFL_UI_LAYOUT_CLASS, win,
     efl_event_callback_add(efl_added, EFL_UI_LAYOUT_EVENT_THEME_CHANGED, (void*)event_callback_single_call_int_data, &called),
     klass = elm_widget_theme_klass_set(efl_added, "button"),
     style = elm_widget_theme_style_set(efl_added, "anchor")
   );
   ck_assert_int_eq(klass, 1);
   ck_assert_int_eq(style, 1);
   ck_assert_int_eq(called, 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_layout_theme)
{
   Evas_Object *win;
   const char *klass, *group, *style;
   Eina_Error err;
   int called = 0;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   Eo *layout = efl_add(EFL_UI_LAYOUT_CLASS, win,
     efl_event_callback_add(efl_added, EFL_UI_LAYOUT_EVENT_THEME_CHANGED, (void*)event_callback_single_call_int_data, &called),
     err = efl_ui_layout_theme_set(efl_added, "button", NULL, "anchor")
   );
   ck_assert_int_eq(err, 0);
   efl_ui_layout_theme_get(layout, &klass, &group, &style);
   ck_assert_str_eq(klass, "button");
   ck_assert(!group);
   ck_assert_str_eq(style, "anchor");
   ck_assert_int_eq(called, 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_api_ordering)
{
   Evas_Object *win, *box;
   int count = 0;
   const char text_text[] = "test text";

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   box = efl_add(EFL_UI_BOX_CLASS, win);
   Eo *layout = efl_add(EFL_UI_BUTTON_CLASS, win,
     efl_layout_signal_callback_add(efl_added, "efl,content,set", "efl", &count, (void*)event_callback_single_call_int_data, NULL),
     efl_ui_widget_style_set(efl_added, "anchor"),
     efl_content_set(efl_added, box),
     efl_text_set(efl_added, text_text)
   );
   ecore_main_loop_iterate();
   ck_assert_int_eq(count, 1);
   ck_assert_ptr_eq(efl_content_get(layout), box);
   ck_assert_str_eq(efl_text_get(layout), text_text);
}
EFL_END_TEST

typedef struct
{
   Eo *from;
   int heard;
   int freed;
} Signal_Probe;

static void
_probe_signal_cb(void *data, Efl_Layout_Signal *obj, const char *emission EINA_UNUSED, const char *source EINA_UNUSED)
{
   Signal_Probe *probe = data;

   ck_assert_int_eq(probe->freed, 0);
   probe->from = obj;
   probe->heard++;
}

static void
_probe_free(void *data)
{
   Signal_Probe *probe = data;

   probe->freed++;
}

/* A signal callback added to a widget is called with the widget -- not with
 * the edje object inside it, which the caller has never seen -- can be
 * deleted with what it was added with, and has its data freed once: when it
 * is deleted, or when the widget goes away. */
EFL_START_TEST(efl_ui_layout_test_signal_callback_object)
{
   Signal_Probe kept = { 0 }, dropped = { 0 };
   Eo *win, *layout;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   layout = efl_add(EFL_UI_BUTTON_CLASS, win);

   ck_assert(efl_layout_signal_callback_add(layout, "ego,test", "ego", &kept, _probe_signal_cb, _probe_free));
   ck_assert(efl_layout_signal_callback_add(layout, "ego,test", "ego", &dropped, _probe_signal_cb, _probe_free));
   efl_layout_signal_emit(layout, "ego,test", "ego");
   efl_layout_signal_process(layout, EINA_TRUE);
   ck_assert_int_eq(kept.heard, 1);
   ck_assert_ptr_eq(kept.from, layout);

   ck_assert(efl_layout_signal_callback_del(layout, "ego,test", "ego", &dropped, _probe_signal_cb, _probe_free));
   ck_assert_int_eq(dropped.freed, 1);
   ck_assert(!efl_layout_signal_callback_del(layout, "ego,test", "ego", &dropped, _probe_signal_cb, _probe_free));
   efl_layout_signal_emit(layout, "ego,test", "ego");
   efl_layout_signal_process(layout, EINA_TRUE);
   ck_assert_int_eq(kept.heard, 2);
   ck_assert_int_eq(dropped.heard, 1);

   efl_del(layout);
   ck_assert_int_eq(kept.freed, 1);
   ck_assert_int_eq(dropped.freed, 1);
}
EFL_END_TEST

static void
_orient_signal_cb(void *data, Evas_Object *obj EINA_UNUSED, const char *emission,
                  const char *source EINA_UNUSED)
{
   Eina_Stringshare **last = data;

   eina_stringshare_replace(last, emission);
}

/* A layout that follows the window's rotation tells its theme each new angle;
 * one that does not, does not. Turning the flag off tells it nothing. */
EFL_START_TEST(efl_ui_layout_test_theme_rotation)
{
   Evas_Object *win;
   Eina_Stringshare *last = NULL, *ignored = NULL;
   Eo *follows, *ignores, *box;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   box = efl_add(EFL_UI_BOX_CLASS, win);
   efl_content_set(win, box);
   follows = efl_add(EFL_UI_BUTTON_CLASS, box,
                     efl_ui_layout_automatic_theme_rotation_set(efl_added, EINA_TRUE),
                     efl_pack_end(box, efl_added));
   ignores = efl_add(EFL_UI_BUTTON_CLASS, box,
                     efl_pack_end(box, efl_added));
   ck_assert_int_eq(efl_ui_layout_automatic_theme_rotation_get(follows), EINA_TRUE);
   ck_assert_int_eq(efl_ui_layout_automatic_theme_rotation_get(ignores), EINA_FALSE);

   efl_layout_signal_callback_add(follows, "efl,state,orient,*", "efl", &last,
                                  _orient_signal_cb, NULL);
   efl_ui_win_rotation_set(win, 90);
   ecore_main_loop_iterate();
   ck_assert_ptr_ne(last, NULL);
   ck_assert_str_eq(last, "efl,state,orient,90");

   efl_layout_signal_callback_add(ignores, "efl,state,orient,*", "efl", &ignored,
                                  _orient_signal_cb, NULL);
   efl_ui_win_rotation_set(win, 180);
   ecore_main_loop_iterate();
   ck_assert_str_eq(last, "efl,state,orient,180");
   ck_assert_ptr_eq(ignored, NULL);

   /* turning it off does not send the rotation, as turning it on does */
   eina_stringshare_del(last);
   last = NULL;
   efl_ui_layout_automatic_theme_rotation_set(follows, EINA_FALSE);
   ecore_main_loop_iterate();
   ck_assert_ptr_eq(last, NULL);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_versioning)
{
   Evas_Object *win;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   Eo *layout = efl_add(EFL_UI_BUTTON_CLASS, win);
   ck_assert_int_eq(efl_ui_layout_theme_version_get(layout), 123);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_freeze)
{
   Evas_Object *win;
   int count = 0;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   Eo *layout = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_gfx_entity_size_set(layout, EINA_SIZE2D(100, 100));
   efl_text_set(layout, "button");
   get_me_to_those_events(layout);

   efl_event_callback_add(win, EFL_CANVAS_SCENE_EVENT_RENDER_PRE, (void*)event_callback_single_call_int_data, &count);
   efl_layout_calc_freeze(layout);
   efl_layout_calc_thaw(layout);
   force_render(win);
   ck_assert_int_eq(count, 0);
}
EFL_END_TEST

/* One binding is as good as two.
 *
 * A widget subscribes to its model when something is bound to it, and the
 * subscription used to be attempted before the first binding was recorded --
 * so the first binding on a widget listened to nothing, and a widget with
 * exactly one bound property never heard the value arrive. Two bindings
 * worked, because the second registered what the first had set up. Any model
 * that answers later than it is asked, which is every asynchronous one, was
 * therefore never read at all through a single binding.
 */
EFL_START_TEST(efl_ui_layout_test_property_bind_alone)
{
   Evas_Object *win, *one, *two;
   Efl_Generic_Model *model;
   Eina_Value v;
   int spins;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);

   one = efl_add(EFL_UI_BUTTON_CLASS, win, efl_ui_view_model_set(efl_added, model));
   efl_ui_property_bind(one, "text", "greeting");

   two = efl_add(EFL_UI_BUTTON_CLASS, win, efl_ui_view_model_set(efl_added, model));
   efl_ui_property_bind(two, "text", "greeting");
   efl_ui_property_bind(two, "tooltip", "greeting");

   /* Set after binding, which is the order an asynchronous model imposes. */
   v = eina_value_string_init("hello");
   efl_model_property_set(model, "greeting", &v);

   for (spins = 0; spins < 200; spins++) ecore_main_loop_iterate();

   ck_assert_str_eq(efl_text_get(two) ?: "", "hello");
   ck_assert_str_eq(efl_text_get(one) ?: "", "hello");
}
EFL_END_TEST

/* A part asked about before the theme has arrived.
 *
 * Which kind of part something is comes from the group, and a widget still
 * being built has none -- so part_get used to answer "not text, not swallow"
 * and hand back the plain part class, which implements neither Efl.Text nor
 * Efl.Content. Everything written through it was dropped without a word.
 *
 * The classes it bit were the ones whose text goes to a named theme part:
 * Efl.Ui.Check and everything built on Efl.Ui.Default_Item. Button and
 * Textbox route theirs elsewhere and always worked, which is what made it
 * look like the callers were holding it wrong.
 */
EFL_START_TEST(efl_ui_layout_text_set_while_building)
{
   Eo *win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   const Efl_Class *klasses[] = {
      EFL_UI_BUTTON_CLASS, EFL_UI_CHECK_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS,
      EFL_UI_GRID_DEFAULT_ITEM_CLASS,
   };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(klasses); i++)
     {
        Eo *inside, *after;

        /* The idiomatic way round: everything in one efl_add. */
        inside = efl_add(klasses[i], win, efl_text_set(efl_added, "IN"));
        ck_assert_ptr_ne(inside, NULL);
        ck_assert_ptr_ne(efl_text_get(inside), NULL);
        ck_assert_str_eq(efl_text_get(inside), "IN");

        /* And the long way round, which always worked. */
        after = efl_add(klasses[i], win);
        efl_text_set(after, "AFTER");
        ck_assert_str_eq(efl_text_get(after), "AFTER");

        efl_del(inside);
        efl_del(after);
     }

   efl_del(win);
}
EFL_END_TEST

/* Content set the same way, which never had the problem -- a swallow is
   remembered as the object it is -- and must go on not having it. */
EFL_START_TEST(efl_ui_layout_content_set_while_building)
{
   Eo *win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   Eo *item, *icon;

   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win);
   icon = efl_add(EFL_UI_IMAGE_CLASS, item);
   efl_content_set(efl_part(item, "icon"), icon);
   ck_assert_ptr_eq(efl_content_get(efl_part(item, "icon")), icon);

   efl_del(item);
   efl_del(win);
}
EFL_END_TEST

/* A part handle is only something alongside the widget it belongs to, which
 * efl_part() attaches before finalize. Built directly -- which efl_add()
 * allows, and which anything walking every class will do -- there is no
 * widget, and the part used to work off NULL and take the process down. It
 * is refused instead. */
EFL_START_TEST(efl_ui_layout_part_without_widget)
{
   Eo *win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   const Efl_Class *klasses[] = {
      EFL_UI_WIDGET_PART_CLASS, EFL_UI_WIDGET_PART_BG_CLASS,
      EFL_UI_LAYOUT_PART_CLASS, EFL_UI_LAYOUT_PART_TEXT_CLASS,
      EFL_UI_LAYOUT_PART_CONTENT_CLASS, EFL_UI_LAYOUT_PART_BG_CLASS,
   };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(klasses); i++)
     ck_assert_ptr_eq(efl_add(klasses[i], win), NULL);

   /* and a part handed out by its widget still works */
   efl_text_set(efl_part(efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win), "text"), "works");
}
EFL_END_TEST

/* Content replaced in a part is the content the part then has, even while
   something -- a binding, an application -- still holds a reference to what
   it replaced: the replaced object is taken out of the layout, not just
   deleted and left to be forgotten once it is freed. */
EFL_START_TEST(efl_ui_layout_content_replaced_while_held)
{
   Eo *win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   Eo *item, *a, *b;

   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win);
   a = efl_add(EFL_UI_IMAGE_CLASS, item);
   b = efl_add(EFL_UI_IMAGE_CLASS, item);
   efl_ref(a);

   efl_content_set(efl_part(item, "extra"), a);
   ck_assert_ptr_eq(efl_content_get(efl_part(item, "extra")), a);
   efl_content_set(efl_part(item, "extra"), b);
   ck_assert_ptr_eq(efl_content_get(efl_part(item, "extra")), b);

   /* Emptying the part leaves nothing behind in it. */
   efl_content_set(efl_part(item, "extra"), NULL);
   ck_assert_ptr_eq(efl_content_get(efl_part(item, "extra")), NULL);

   efl_unref(a);
   efl_del(item);
   efl_del(win);
}
EFL_END_TEST

/* A content packed inside the one it replaces is taken out of it before the
   old content goes: it survives as the content of the part, and only what
   remains of the old content is deleted. */
EFL_START_TEST(efl_ui_layout_content_replaced_by_its_child)
{
   Eo *win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   Eo *item, *box, *inner, *x, *y;
   Eo *box_gone = NULL, *x_alive = NULL, *y_gone = NULL;

   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win);
   box = efl_add(EFL_UI_BOX_CLASS, item);
   x = efl_add(EFL_UI_BUTTON_CLASS, box);
   y = efl_add(EFL_UI_BUTTON_CLASS, box);
   efl_wref_add(box, &box_gone);
   efl_wref_add(x, &x_alive);
   efl_wref_add(y, &y_gone);
   efl_pack_end(box, x);
   efl_pack_end(box, y);
   ck_assert(efl_content_set(efl_part(item, "extra"), box));

   ck_assert(efl_content_set(efl_part(item, "extra"), x));
   ck_assert_ptr_eq(efl_content_get(efl_part(item, "extra")), x);
   ck_assert_ptr_ne(x_alive, NULL);
   ck_assert(efl_alive_get(x));
   ck_assert_ptr_eq(box_gone, NULL);
   ck_assert_ptr_eq(y_gone, NULL);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(x), item);

   /* the same from deeper in the old content */
   box = efl_add(EFL_UI_BOX_CLASS, item);
   inner = efl_add(EFL_UI_BOX_CLASS, box);
   y = efl_add(EFL_UI_BUTTON_CLASS, inner);
   efl_pack_end(box, inner);
   efl_pack_end(inner, y);
   ck_assert(efl_content_set(efl_part(item, "extra"), box));
   ck_assert(efl_content_set(efl_part(item, "extra"), y));
   ck_assert_ptr_eq(efl_content_get(efl_part(item, "extra")), y);
   ck_assert(efl_alive_get(y));

   efl_del(item);
   efl_del(win);
}
EFL_END_TEST

static void
_count_errors(const Eina_Log_Domain *d, Eina_Log_Level level,
              const char *file, const char *fnc, int line,
              const char *fmt, void *data, va_list args)
{
   int *errors = data;

   if (level <= EINA_LOG_LEVEL_ERR)
     (*errors)++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, NULL, args);
}

/* A panel calculates its sub-objects when it is told to calculate, and one of
   them is a plain rectangle that has no calculation to run. */
EFL_START_TEST(efl_ui_layout_calc_subobjs_without_calc)
{
   Eo *win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   Eo *panel;
   int errors = 0;

   panel = efl_add(EFL_UI_PANEL_CLASS, win);

   eina_log_print_cb_set(_count_errors, &errors);
   efl_canvas_group_calculate(panel);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   ck_assert_int_eq(errors, 0);
}
EFL_END_TEST

static void
_building_count(void *data, const Efl_Event *ev EINA_UNUSED)
{
   unsigned int *count = data;

   (*count)++;
}

/* Binding a part again to the factory it is bound to leaves the content it
 * has: nothing is unset, released or asked of the factory a second time. */
EFL_START_TEST(efl_ui_layout_test_factory_bind_same_factory)
{
   Eo *win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   Eo *model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   Eo *factory, *item, *content;
   unsigned int building = 0;
   int i;

   factory = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                     efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_BUTTON_CLASS),
                     efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                            _building_count, &building));
   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win,
                  efl_ui_view_model_set(efl_added, model));

   efl_ui_factory_bind(item, "icon", factory);
   for (i = 0; (i < 100) && !efl_content_get(efl_part(item, "icon")); i++)
     {
        ecore_main_loop_iterate();
     }
   content = efl_content_get(efl_part(item, "icon"));
   ck_assert_ptr_ne(content, NULL);
   ck_assert_uint_eq(building, 1);

   efl_ui_factory_bind(item, "icon", factory);
   for (i = 0; i < 10; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_ptr_eq(efl_content_get(efl_part(item, "icon")), content);
   ck_assert_uint_eq(building, 1);
}
EFL_END_TEST

/* What a part had when its content is made again goes back to the factory
 * out of the part: setting the new content deletes whatever the part still
 * holds, and a caching factory would keep that to hand out. */
EFL_START_TEST(efl_ui_layout_test_rebuilt_content_is_alive_in_the_cache)
{
   Eo *win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   Eo *model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   Eo *factory, *item, *content = NULL;
   int i, j;

   factory = efl_add(EFL_UI_CACHING_FACTORY_CLASS, win,
                     efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_BUTTON_CLASS));
   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win,
                  efl_ui_view_model_set(efl_added, model));
   efl_ui_factory_bind(item, "icon", factory);

   /* The model saying its property changed makes the content again. */
   for (i = 0; i < 4; i++)
     {
        Eina_Value v = eina_value_int_init(i);

        eina_future_cancel(efl_model_property_set(model, "icon", &v));
        for (j = 0; j < 100; j++) ecore_main_loop_iterate();
        content = efl_content_get(efl_part(item, "icon"));
        ck_assert_ptr_ne(content, NULL);
        ck_assert(!efl_invalidated_get(content));
     }
}
EFL_END_TEST

/* The table part of a layout answers for the children packed in it. */
EFL_START_TEST(efl_ui_layout_test_table_part_getters)
{
   char buf[PATH_MAX];
   Eo *win, *ly, *a;
   int c, cs, r, rs;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "table_layout"));

   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   ck_assert(efl_pack_table(efl_part(ly, "table"), a, 3, 2, 2, 1));

   ck_assert_int_eq(efl_content_count(efl_part(ly, "table")), 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 3, 2), a);
   ck_assert(efl_pack_table_cell_column_get(efl_part(ly, "table"), a, &c, &cs));
   ck_assert(efl_pack_table_cell_row_get(efl_part(ly, "table"), a, &r, &rs));
   ck_assert_int_eq(c, 3);
   ck_assert_int_eq(cs, 2);
   ck_assert_int_eq(r, 2);
   ck_assert_int_eq(rs, 1);
}
EFL_END_TEST

// The box part of a layout reaches the evas box inside the edje, not the
// layout widget: counting, iterating and indexing work on it. A part proxy
// is temporary, so each call asks for a new one.
EFL_START_TEST(efl_ui_layout_test_box_part)
{
   char buf[PATH_MAX];
   Eo *win, *ly, *a, *b, *c;
   Eina_Iterator *it;
   Eo *content;
   int n = 0;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "box_layout"));

   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   c = efl_add(EFL_UI_BUTTON_CLASS, win);
   ck_assert(efl_pack_end(efl_part(ly, "box"), a));
   ck_assert(efl_pack_end(efl_part(ly, "box"), b));
   ck_assert_int_eq(efl_content_count(efl_part(ly, "box")), 2);

   it = efl_content_iterate(efl_part(ly, "box"));
   EINA_ITERATOR_FOREACH(it, content)
     {
        ck_assert_ptr_eq(content, (n == 0) ? a : b);
        n++;
     }
   eina_iterator_free(it);
   ck_assert_int_eq(n, 2);

   // The theme asks for a vertical box.
   ck_assert_int_eq(efl_ui_layout_orientation_get(efl_part(ly, "box")),
                    EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   ck_assert_int_eq(efl_pack_index_get(efl_part(ly, "box"), b), 1);
   ck_assert_ptr_eq(efl_pack_content_get(efl_part(ly, "box"), 0), a);
   ck_assert_ptr_eq(efl_pack_content_get(efl_part(ly, "box"), 1), b);

   // After goes through the real box too.
   ck_assert(efl_pack_after(efl_part(ly, "box"), c, a));
   ck_assert_ptr_eq(efl_pack_content_get(efl_part(ly, "box"), 1), c);
   ck_assert_int_eq(efl_content_count(efl_part(ly, "box")), 3);

   ck_assert_ptr_eq(efl_pack_unpack_at(efl_part(ly, "box"), 1), c);
   ck_assert_int_eq(efl_content_count(efl_part(ly, "box")), 2);

   // After the last one is the end.
   c = efl_add(EFL_UI_BUTTON_CLASS, win);
   ck_assert(efl_pack_after(efl_part(ly, "box"), c, b));
   ck_assert_int_eq(efl_pack_index_get(efl_part(ly, "box"), c), 2);
}
EFL_END_TEST

// Indices of the box part follow Efl.Ui.Box: negative ones count from the end
// and out of range ones are clamped (content_get, unpack_at) or go to an end
// (pack_at). Both containers get the same calls and must agree.
static Eo *
_box_part_fill(Eo *win, Eo *ly, Eo *box, Eo **items, int n)
{
   int i;

   for (i = 0; i < n; i++)
     {
        items[i] = efl_add(EFL_UI_BUTTON_CLASS, win);
        if (ly) ck_assert(efl_pack_end(efl_part(ly, "box"), items[i]));
        else ck_assert(efl_pack_end(box, items[i]));
     }
   return box;
}

EFL_START_TEST(efl_ui_layout_test_box_part_indices)
{
   static const int idx[] = { 0, 2, 3, -1, -2, -3, -4, 5, 7, -9 };
   char buf[PATH_MAX];
   Eo *win, *ly, *box, *a[3], *b[3];
   unsigned int i;
   int k;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "box_layout"));
   box = efl_add(EFL_UI_BOX_CLASS, win);
   _box_part_fill(win, ly, NULL, a, 3);
   _box_part_fill(win, NULL, box, b, 3);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(idx); i++)
     {
        Eo *ra = efl_pack_content_get(efl_part(ly, "box"), idx[i]);
        Eo *rb = efl_pack_content_get(box, idx[i]);

        ck_assert_ptr_ne(rb, NULL);
        for (k = 0; (k < 3) && (b[k] != rb); k++)
          {
             continue;
          }
        ck_assert_msg(ra == a[k], "content_get(%d) differs from Efl.Ui.Box (%d)",
                      idx[i], k);
     }

   // pack_at: where does a new child land?
   for (i = 0; i < EINA_C_ARRAY_LENGTH(idx); i++)
     {
        Eo *na = efl_add(EFL_UI_BUTTON_CLASS, win);
        Eo *nb = efl_add(EFL_UI_BUTTON_CLASS, win);

        ck_assert(efl_pack_at(efl_part(ly, "box"), na, idx[i]));
        ck_assert(efl_pack_at(box, nb, idx[i]));
        ck_assert_msg(efl_pack_index_get(efl_part(ly, "box"), na) ==
                      efl_pack_index_get(box, nb),
                      "pack_at(%d) differs from Efl.Ui.Box", idx[i]);
        ck_assert_int_eq(efl_content_count(efl_part(ly, "box")),
                         efl_content_count(box));
        // Take it out again, from where it is.
        ck_assert(efl_pack_unpack(efl_part(ly, "box"), na));
        ck_assert(efl_pack_unpack(box, nb));
        efl_del(na);
        efl_del(nb);
     }

   // unpack_at: which one comes out?
   for (i = 0; i < EINA_C_ARRAY_LENGTH(idx); i++)
     {
        Eo *ra = efl_pack_unpack_at(efl_part(ly, "box"), idx[i]);
        Eo *rb = efl_pack_unpack_at(box, idx[i]);
        int ia = -1, ib = -1;

        ck_assert_ptr_ne(rb, NULL);
        ck_assert_ptr_ne(ra, NULL);
        for (k = 0; k < 3; k++)
          {
             if (a[k] == ra) ia = k;
             if (b[k] == rb) ib = k;
          }
        ck_assert_int_eq(ia, ib);
        // Put it back at the same place.
        ck_assert(efl_pack_at(efl_part(ly, "box"), ra, ia));
        ck_assert(efl_pack_at(box, rb, ib));
        ck_assert_int_eq(efl_pack_index_get(efl_part(ly, "box"), ra),
                         efl_pack_index_get(box, rb));
     }
}
EFL_END_TEST

static int _bind_errors = 0;

static void
_count_bind_errors(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                   const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                   int line EINA_UNUSED, const char *fmt EINA_UNUSED,
                   void *data EINA_UNUSED, va_list args EINA_UNUSED)
{
   if (level == EINA_LOG_LEVEL_ERR) _bind_errors++;
}

/* A key that is neither a property nor a part of the theme is refused, and
 * said once. */
EFL_START_TEST(efl_ui_layout_test_property_bind_unknown_key)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly, *item;
   Eina_Error err;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);

   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "layout"));

   _bind_errors = 0;
   eina_log_print_cb_set(_count_bind_errors, NULL);
   err = efl_ui_property_bind(ly, "txet", "text_property");
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_int_eq(err, EFL_PROPERTY_ERROR_INVALID_KEY);
   ck_assert_int_eq(_bind_errors, 1);

   /* A part of the theme, a property of the widget, and a signal bind */
   _bind_errors = 0;
   eina_log_print_cb_set(_count_bind_errors, NULL);
   ck_assert_int_eq(efl_ui_property_bind(ly, "text", "text_property"), 0);
   ck_assert_int_eq(efl_ui_property_bind(ly, "element1", "text_property"), 0);
   ck_assert_int_eq(efl_ui_property_bind(ly, "signal/emit", "text_property"), 0);
   ck_assert_int_eq(efl_ui_property_bind(ly, "style", "style_property"), 0);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_int_eq(_bind_errors, 0);

   /* The names a list item answers to for the parts of its theme */
   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win);
   _bind_errors = 0;
   eina_log_print_cb_set(_count_bind_errors, NULL);
   ck_assert_int_eq(efl_ui_property_bind(item, "text", "t"), 0);
   ck_assert_int_eq(efl_ui_property_bind(item, "icon", "i"), 0);
   ck_assert_int_eq(efl_ui_property_bind(item, "extra", "e"), 0);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_int_eq(_bind_errors, 0);
}
EFL_END_TEST

/* The content parts of an item can be filled in the efl_add() that makes it:
 * the item answers part_get by itself and has to bring its theme forward
 * first, or there is no group to swallow the content into. */
EFL_START_TEST(efl_ui_layout_test_item_content_at_construction)
{
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *icon = efl_add(EFL_UI_BOX_CLASS, win);
   Eo *content = efl_add(EFL_UI_BOX_CLASS, win);
   Eo *item, *placeholder;

   item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win,
                  efl_content_set(efl_part(efl_added, "icon"), icon));
   ck_assert_ptr_eq(efl_content_get(efl_part(item, "icon")), icon);

   placeholder = efl_add(EFL_UI_LIST_PLACEHOLDER_ITEM_CLASS, win,
                         efl_content_set(efl_part(efl_added, "content"), content));
   ck_assert_ptr_eq(efl_content_get(efl_part(placeholder, "content")), content);
}
EFL_END_TEST

/* The side contents of a navigation bar read back. */
EFL_START_TEST(efl_ui_layout_test_navigation_bar_side_content)
{
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *bar = efl_add(EFL_UI_NAVIGATION_BAR_CLASS, win);
   Eo *left = efl_add(EFL_UI_BOX_CLASS, win);
   Eo *right = efl_add(EFL_UI_BOX_CLASS, win);

   efl_content_set(efl_part(bar, "left_content"), left);
   efl_content_set(efl_part(bar, "right_content"), right);
   ck_assert_ptr_eq(efl_content_get(efl_part(bar, "left_content")), left);
   ck_assert_ptr_eq(efl_content_get(efl_part(bar, "right_content")), right);
}
EFL_END_TEST

/* The fill order of a table part is Efl.Ui.Table's: after the last cell
 * covered, and an empty table starts at 0,0. The cell setters only act on
 * children of the part, and a pack_table with a negative cell is clamped. */
EFL_START_TEST(efl_ui_layout_test_table_part_fill_order)
{
   char buf[PATH_MAX];
   Eo *win, *ly, *a, *b, *c, *foreign;
   int col, row;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "table_layout"));

   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   c = efl_add(EFL_UI_BUTTON_CLASS, win);
   foreign = efl_add(EFL_UI_BUTTON_CLASS, win);

   /* an empty table starts at 0,0 */
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   ck_assert(efl_pack_table_cell_column_get(efl_part(ly, "table"), a, &col, NULL));
   ck_assert(efl_pack_table_cell_row_get(efl_part(ly, "table"), a, &row, NULL));
   ck_assert_int_eq(col, 0);
   ck_assert_int_eq(row, 0);

   /* the next one goes after the last cell covered, spans included */
   ck_assert(efl_pack_table(efl_part(ly, "table"), b, 1, 0, 3, 1));
   ck_assert(efl_pack(efl_part(ly, "table"), c));
   ck_assert(efl_pack_table_cell_column_get(efl_part(ly, "table"), c, &col, NULL));
   ck_assert(efl_pack_table_cell_row_get(efl_part(ly, "table"), c, &row, NULL));
   ck_assert_int_eq(col, 4);
   ck_assert_int_eq(row, 0);

   /* a child that is not the part's has no cell to change here */
   efl_pack_table_cell_column_set(efl_part(ly, "table"), foreign, 2, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 1, 0), b);
   ck_assert_int_eq(efl_content_count(efl_part(ly, "table")), 3);

   /* a negative cell is clamped, as Efl.Ui.Table does */
   ck_assert(efl_pack_unpack(efl_part(ly, "table"), c));
   ck_assert(efl_pack_table(efl_part(ly, "table"), c, -3, -1, 0, 0));
   ck_assert(efl_pack_table_cell_column_get(efl_part(ly, "table"), c, &col, NULL));
   ck_assert_int_eq(col, 0);
}
EFL_END_TEST

static void
_part_cell_check(Eo *ly, Eo *child, int col, int colspan, int row, int rowspan)
{
   int c, cs, r, rs;

   ck_assert(efl_pack_table_cell_column_get(efl_part(ly, "table"), child, &c, &cs));
   ck_assert(efl_pack_table_cell_row_get(efl_part(ly, "table"), child, &r, &rs));
   ck_assert_int_eq(c, col);
   ck_assert_int_eq(cs, colspan);
   ck_assert_int_eq(r, row);
   ck_assert_int_eq(rs, rowspan);
}

static void
_hint_cell_check(Eo *child, int col, int row, int colspan, int rowspan)
{
   int c, r, cs, rs;

   efl_gfx_hint_cell_get(child, &c, &r, &cs, &rs);
   ck_assert_int_eq(c, col);
   ck_assert_int_eq(r, row);
   ck_assert_int_eq(cs, colspan);
   ck_assert_int_eq(rs, rowspan);
}

static Eo *
_table_layout_add(Eo *win)
{
   char buf[PATH_MAX];
   Eo *ly = efl_add(EFL_UI_LAYOUT_CLASS, win);

   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "table_layout"));
   return ly;
}

/* A child that carries a cell packs at it in a table part of a layout, and
 * one that does not fills in order like Efl.Ui.Table does. */
EFL_START_TEST(efl_ui_layout_test_table_part_hint_cell)
{
   Eo *win, *ly, *a, *b, *c, *d;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);

   // An empty part starts at 0,0.
   c = efl_add(EFL_UI_BUTTON_CLASS, win);
   ck_assert(efl_pack(efl_part(ly, "table"), c));
   _part_cell_check(ly, c, 0, 1, 0, 1);
   ck_assert(efl_pack_unpack(efl_part(ly, "table"), c));

   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   efl_gfx_hint_cell_set(a, 3, 2, 2, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   _part_cell_check(ly, a, 3, 2, 2, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 3, 2), a);

   // The unhinted one fills after the last cell the span covers.
   ck_assert(efl_pack(efl_part(ly, "table"), b));
   _part_cell_check(ly, b, 5, 1, 2, 1);
   _hint_cell_check(b, -1, -1, 1, 1);

   // The cell given by pack_table is the hint, clamped like Efl.Ui.Table.
   d = efl_add(EFL_UI_BUTTON_CLASS, win);
   ck_assert(efl_pack_table(efl_part(ly, "table"), d, -4, 1, 0, 1));
   _part_cell_check(ly, d, 0, 1, 1, 1);
   _hint_cell_check(d, 0, 1, 1, 1);
}
EFL_END_TEST

/* Changing the hint of a packed child moves it in the part too. */
EFL_START_TEST(efl_ui_layout_test_table_part_hint_cell_move)
{
   Eo *win, *ly, *a;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_gfx_hint_cell_set(a, 1, 1, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   efl_gfx_hint_cell_set(a, 4, 3, 2, 2);
   _part_cell_check(ly, a, 4, 2, 3, 2);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 4, 3), a);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 1, 1), NULL);

   // Unset leaves it where it is.
   efl_gfx_hint_cell_set(a, -1, -1, 1, 1);
   _part_cell_check(ly, a, 4, 2, 3, 2);
}
EFL_END_TEST

/* The cell setters of a part only touch the part's own children, and a
 * negative value is clamped as Efl.Ui.Table does. */
EFL_START_TEST(efl_ui_layout_test_table_part_cell_setters)
{
   Eo *win, *ly, *a, *foreign, *other;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   other = efl_add(EFL_UI_TABLE_CLASS, win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   foreign = efl_add(EFL_UI_BUTTON_CLASS, win);

   ck_assert(efl_pack_table(efl_part(ly, "table"), a, 2, 1, 1, 1));
   ck_assert(efl_pack_table(other, foreign, 7, 7, 1, 1));

   efl_pack_table_cell_column_set(efl_part(ly, "table"), foreign, 1, 1);
   efl_pack_table_cell_row_set(efl_part(ly, "table"), foreign, 1, 1);
   _hint_cell_check(foreign, 7, 7, 1, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(other, 7, 7), foreign);

   efl_pack_table_cell_column_set(efl_part(ly, "table"), a, -3, 0);
   _part_cell_check(ly, a, 0, 1, 1, 1);
   _hint_cell_check(a, 0, 1, 1, 1);
   efl_pack_table_cell_row_set(efl_part(ly, "table"), a, -3, -1);
   _part_cell_check(ly, a, 0, 1, 0, 1);
   _hint_cell_check(a, 0, 0, 1, 1);
}
EFL_END_TEST

/* A hint beyond what a table part holds is cut to it, when the child is
 * packed, when it is moved, and in the hint, so the three agree. */
EFL_START_TEST(efl_ui_layout_test_table_part_hint_cell_range)
{
   Eo *win, *ly, *a, *b, *c;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   c = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_gfx_hint_cell_set(a, 70000, 2, 3, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   _part_cell_check(ly, a, 65534, 1, 2, 1);
   _hint_cell_check(a, 65534, 2, 1, 1);

   efl_gfx_hint_cell_set(b, 5, 1, INT_MAX, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), b));
   _part_cell_check(ly, b, 5, 65530, 1, 1);
   _hint_cell_check(b, 5, 1, 65530, 1);

   efl_gfx_hint_cell_set(c, 0, 4, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), c));
   efl_gfx_hint_cell_set(c, 100000, 4, 1, INT_MAX);
   _part_cell_check(ly, c, 65534, 1, 4, 65531);
   _hint_cell_check(c, 65534, 4, 1, 65531);
}
EFL_END_TEST

/* pack_table and the cell setters of a part cut a span that would not fit
 * the same way, whatever its size. */
EFL_START_TEST(efl_ui_layout_test_table_part_span_overflow)
{
   Eo *win, *ly, *a, *b;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);

   ck_assert(efl_pack_table(efl_part(ly, "table"), a, 5, 0, INT_MAX, 1));
   _part_cell_check(ly, a, 5, 65530, 0, 1);

   ck_assert(efl_pack_table(efl_part(ly, "table"), b, 0, 0, 1, 1));
   efl_pack_table_cell_row_set(efl_part(ly, "table"), b, 7, INT_MAX);
   _part_cell_check(ly, b, 0, 1, 7, 65528);
}
EFL_END_TEST

/* The hint goes with the child from a table part to an Efl.Ui.Table and
 * back, and only the container that holds the child follows it. */
EFL_START_TEST(efl_ui_layout_test_table_part_hint_cell_between_tables)
{
   Eo *win, *ly, *table, *a;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   table = efl_add(EFL_UI_TABLE_CLASS, win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_gfx_hint_cell_set(a, 2, 1, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   ck_assert(efl_pack_unpack(efl_part(ly, "table"), a));
   _hint_cell_check(a, 2, 1, 1, 1);
   ck_assert(efl_pack(table, a));
   ck_assert_ptr_eq(efl_pack_table_content_get(table, 2, 1), a);

   efl_gfx_hint_cell_set(a, 4, 3, 1, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(table, 4, 3), a);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 4, 3), NULL);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 2, 1), NULL);

   ck_assert(efl_pack_unpack(table, a));
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   _part_cell_check(ly, a, 4, 1, 3, 1);
}
EFL_END_TEST

static void
_table_layout_other_load(Eo *ly)
{
   char buf[PATH_MAX];

   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "table_layout_other"));
}

/* Edje packs its table children again, at the cell it first packed them at,
 * whenever its file is set again. A child must stay at the cell it was moved
 * to, spans included, by its hint or by a cell setter. */
EFL_START_TEST(efl_ui_layout_test_table_part_cell_kept_on_file_change)
{
   Eo *win, *ly, *a, *b, *c;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);
   c = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_gfx_hint_cell_set(a, 1, 1, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   efl_gfx_hint_cell_set(a, 4, 3, 2, 2);

   efl_gfx_hint_cell_set(b, 0, 0, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), b));
   efl_pack_table_cell_column_set(efl_part(ly, "table"), b, 6, 1);

   ck_assert(efl_pack(efl_part(ly, "table"), c));
   _part_cell_check(ly, c, 6, 1, 4, 1);

   _table_layout_other_load(ly);

   _part_cell_check(ly, a, 4, 2, 3, 2);
   _hint_cell_check(a, 4, 3, 2, 2);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 1, 1), NULL);
   _part_cell_check(ly, b, 6, 1, 0, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 0, 0), NULL);
   _part_cell_check(ly, c, 6, 1, 4, 1);
}
EFL_END_TEST

/* A child taken out of the part before the file is set again is not put
 * back, and keeps the cell of its hint for the next table. */
EFL_START_TEST(efl_ui_layout_test_table_part_unpacked_before_file_change)
{
   Eo *win, *ly, *a, *b;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);
   b = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_gfx_hint_cell_set(a, 1, 1, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   efl_gfx_hint_cell_set(a, 4, 3, 1, 1);
   efl_gfx_hint_cell_set(b, 2, 0, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), b));
   ck_assert(efl_pack_unpack(efl_part(ly, "table"), a));

   _table_layout_other_load(ly);

   ck_assert(!efl_pack_table_cell_column_get(efl_part(ly, "table"), a, NULL, NULL));
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 1, 1), NULL);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 4, 3), NULL);
   ck_assert_int_eq(efl_content_count(efl_part(ly, "table")), 1);
   _part_cell_check(ly, b, 2, 1, 0, 1);
   _hint_cell_check(a, 4, 3, 1, 1);

   ck_assert(efl_pack(efl_part(ly, "table"), a));
   _part_cell_check(ly, a, 4, 1, 3, 1);
}
EFL_END_TEST

/* Clearing the hint leaves the child where it is, and so does the file. */
EFL_START_TEST(efl_ui_layout_test_table_part_cleared_hint_on_file_change)
{
   Eo *win, *ly, *a;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_gfx_hint_cell_set(a, 1, 1, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   efl_gfx_hint_cell_set(a, 4, 3, 2, 2);
   efl_gfx_hint_cell_set(a, -1, -1, 1, 1);

   _table_layout_other_load(ly);

   _part_cell_check(ly, a, 4, 2, 3, 2);
   _hint_cell_check(a, -1, -1, 1, 1);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(ly, "table"), 1, 1), NULL);
}
EFL_END_TEST

/* Packing a child the part already holds moves it: the layout keeps one
 * record of it, so the reload puts it where it was moved last, and one
 * unpack takes it out. */
EFL_START_TEST(efl_ui_layout_test_table_part_packed_twice_one_record)
{
   char buf[PATH_MAX];
   Eo *win, *ly, *a;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);

   ck_assert(efl_pack_table(efl_part(ly, "table"), a, 1, 0, 1, 1));
   ck_assert(efl_pack_table(efl_part(ly, "table"), a, 3, 0, 1, 1));
   _part_cell_check(ly, a, 3, 1, 0, 1);
   efl_gfx_hint_cell_set(a, 5, 0, 1, 1);

   _table_layout_other_load(ly);

   _part_cell_check(ly, a, 5, 1, 0, 1);
   ck_assert_int_eq(efl_content_count(efl_part(ly, "table")), 1);
   ck_assert(efl_pack_unpack(efl_part(ly, "table"), a));
   ck_assert_int_eq(efl_content_count(efl_part(ly, "table")), 0);

   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "table_layout"));

   ck_assert_int_eq(efl_content_count(efl_part(ly, "table")), 0);
   ck_assert_ptr_ne(efl_parent_get(a), ly);
}
EFL_END_TEST

/* The same through pack, which a hint turns into pack_table. */
EFL_START_TEST(efl_ui_layout_test_table_part_pack_of_packed_child)
{
   Eo *win, *ly, *a;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   ly = _table_layout_add(win);
   a = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_gfx_hint_cell_set(a, 1, 1, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   efl_gfx_hint_cell_set(a, 4, 3, 1, 1);
   ck_assert(efl_pack(efl_part(ly, "table"), a));
   _part_cell_check(ly, a, 4, 1, 3, 1);
   efl_gfx_hint_cell_set(a, 6, 0, 2, 1);

   _table_layout_other_load(ly);

   _part_cell_check(ly, a, 6, 2, 0, 1);
   ck_assert_int_eq(efl_content_count(efl_part(ly, "table")), 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_layout_test_property_bind_unknown_key_once)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly;
   int i;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);

   _bind_errors = 0;
   eina_log_print_cb_set(_count_bind_errors, NULL);
   for (i = 0; i < 3; i++)
     {
        ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
        ck_assert(efl_file_simple_load(ly, buf, "layout"));
        ck_assert_int_eq(efl_ui_property_bind(ly, "typo_twice", "p"), EFL_PROPERTY_ERROR_INVALID_KEY);
        ck_assert_int_eq(efl_ui_property_bind(ly, "typo_twice", "p"), EFL_PROPERTY_ERROR_INVALID_KEY);
     }
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_int_eq(_bind_errors, 1);
}
EFL_END_TEST

/* Taking a binding away is not binding: the part may be gone with a theme that changed, and
 * the binding of it still has to go. */
EFL_START_TEST(efl_ui_layout_test_property_unbind_after_theme_change)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);

   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "layout"));
   ck_assert_int_eq(efl_ui_property_bind(ly, "element3", "text_property"), 0);

   /* the group that has no "element3" */
   ck_assert(efl_file_simple_load(ly, buf, "launcher_page"));

   _bind_errors = 0;
   eina_log_print_cb_set(_count_bind_errors, NULL);
   ck_assert_int_eq(efl_ui_property_bind(ly, "element3", NULL), 0);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_int_eq(_bind_errors, 0);
}
EFL_END_TEST

static Eina_Value
_made_row_cb(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   Eo **rows = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        if (i < 8) rows[i] = efl_ref(c);
     }
   return v;
}

/* Makes count rows with a factory and gives them back */
static unsigned int
_factory_rows_make(Eo *win, Eo *factory, unsigned int count)
{
   Eo *model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   Eo *rows[8] = { NULL };
   Eina_Array arr;
   unsigned int i, made = 0;

   ck_assert_uint_le(count, 8);
   eina_array_step_set(&arr, sizeof(arr), 1);
   for (i = 0; i < count; i++)
     {
        eina_array_push(&arr, efl_model_child_add(model));
     }
   efl_future_then(factory,
                   efl_ui_view_factory_create_with_event(factory,
                                                         eina_array_iterator_new(&arr)),
                   .success = _made_row_cb,
                   .success_type = EINA_VALUE_TYPE_ARRAY, .data = rows);
   eina_array_flush(&arr);
   for (i = 0; !rows[count - 1] && (i < 100); i++)
     {
        ecore_main_loop_iterate();
     }
   for (i = 0; i < count; i++)
     {
        if (rows[i]) made++;
        efl_unref(rows[i]);
     }
   return made;
}

/* A typo bound by a factory makes every row it builds refuse the key: the rows are made all
 * the same, and the log says it once, not once per row. */
EFL_START_TEST(efl_ui_layout_test_factory_typo_says_once)
{
   Evas_Object *win, *factory;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);
   factory = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                     efl_ui_property_bind(efl_added, "typo_in_factory", "title"),
                     efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));

   _bind_errors = 0;
   eina_log_print_cb_set(_count_bind_errors, NULL);
   ck_assert_int_eq(_factory_rows_make(win, factory, 6), 6);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_int_eq(_bind_errors, 1);
}
EFL_END_TEST

/* A $null property takes the binding of a part away (the doc of
 * Efl.Ui.Property_Bind says so): the part keeps what it shows and follows the
 * model no more. */
EFL_START_TEST(efl_ui_layout_test_property_bind_null_unbinds)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly;
   Efl_Generic_Model *model;
   Eina_Value vs;
   int spins;

   win = win_add(NULL, "layout", EFL_UI_WIN_TYPE_BASIC);

   ly = efl_add(EFL_UI_LAYOUT_CLASS, win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ck_assert(efl_file_simple_load(ly, buf, "layout"));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   vs = eina_value_string_init("first");
   eina_future_cancel(efl_model_property_set(model, "text_property", &vs));
   eina_value_flush(&vs);

   efl_ui_property_bind(ly, "text", "text_property");
   efl_ui_view_model_set(ly, model);
   for (spins = 0; spins < 50; spins++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_str_eq(efl_text_get(efl_part(ly, "text")), "first");

   // unbound: the part keeps what it shows and the model does not reach it any more
   ck_assert_int_eq(efl_ui_property_bind(ly, "text", NULL), 0);
   vs = eina_value_string_init("second");
   eina_future_cancel(efl_model_property_set(model, "text_property", &vs));
   eina_value_flush(&vs);
   for (spins = 0; spins < 50; spins++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_str_eq(efl_text_get(efl_part(ly, "text")), "first");

   // a key that is not bound (any more) is no error
   ck_assert_int_eq(efl_ui_property_bind(ly, "text", NULL), 0);
   ck_assert_int_eq(efl_ui_property_bind(ly, "text", "text_property"), 0);
   for (spins = 0; spins < 50; spins++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_str_eq(efl_text_get(efl_part(ly, "text")), "second");
}
EFL_END_TEST

void efl_ui_test_layout(TCase *tc)
{
   tcase_add_test(tc, efl_ui_layout_calc_subobjs_without_calc);
   tcase_add_test(tc, efl_ui_layout_test_box_part_indices);
   tcase_add_test(tc, efl_ui_layout_content_replaced_while_held);
   tcase_add_test(tc, efl_ui_layout_content_replaced_by_its_child);
   tcase_add_test(tc, efl_ui_layout_part_without_widget);
   tcase_add_test(tc, efl_ui_layout_text_set_while_building);
   tcase_add_test(tc, efl_ui_layout_content_set_while_building);
   tcase_add_test(tc, efl_ui_layout_test_property_bind);
   tcase_add_test(tc, efl_ui_layout_test_theme_changed_sees_new_version);
   tcase_add_test(tc, efl_ui_layout_test_part_geometry);
   tcase_add_test(tc, efl_ui_layout_test_nested_part_geometry_pending_state);
   tcase_add_test(tc, efl_ui_layout_test_layout_api_size_min);
   tcase_add_test(tc, efl_ui_layout_test_layout_api_update_hints);
   tcase_add_test(tc, efl_ui_layout_test_layout_force);
   tcase_add_test(tc, efl_ui_layout_test_layout_theme);
   tcase_add_test(tc, efl_ui_layout_test_api_ordering);
   tcase_add_test(tc, efl_ui_layout_test_callback);
   tcase_add_test(tc, efl_ui_layout_test_property_bind_provider);
   tcase_add_test(tc, efl_ui_layout_test_signal_callback_object);
   tcase_add_test(tc, efl_ui_layout_test_property_bind_alone);
   tcase_add_test(tc, efl_ui_layout_test_property_bind_null_unbinds);
   tcase_add_test(tc, efl_ui_layout_test_theme_rotation);
   tcase_add_test(tc, efl_ui_layout_test_versioning);
   tcase_add_test(tc, efl_ui_layout_test_freeze);
   tcase_add_test(tc, efl_ui_layout_test_factory_bind_same_factory);
   tcase_add_test(tc, efl_ui_layout_test_rebuilt_content_is_alive_in_the_cache);
   tcase_add_test(tc, efl_ui_layout_test_item_content_at_construction);
   tcase_add_test(tc, efl_ui_layout_test_navigation_bar_side_content);
   tcase_add_test(tc, efl_ui_layout_test_property_bind_unknown_key);
   tcase_add_test(tc, efl_ui_layout_test_property_bind_unknown_key_once);
   tcase_add_test(tc, efl_ui_layout_test_property_unbind_after_theme_change);
   tcase_add_test(tc, efl_ui_layout_test_factory_typo_says_once);
   tcase_add_test(tc, efl_ui_layout_test_table_part_getters);
   tcase_add_test(tc, efl_ui_layout_test_table_part_fill_order);
   tcase_add_test(tc, efl_ui_layout_test_table_part_hint_cell);
   tcase_add_test(tc, efl_ui_layout_test_table_part_hint_cell_move);
   tcase_add_test(tc, efl_ui_layout_test_table_part_cell_setters);
   tcase_add_test(tc, efl_ui_layout_test_table_part_hint_cell_range);
   tcase_add_test(tc, efl_ui_layout_test_table_part_span_overflow);
   tcase_add_test(tc, efl_ui_layout_test_table_part_hint_cell_between_tables);
   tcase_add_test(tc, efl_ui_layout_test_table_part_cell_kept_on_file_change);
   tcase_add_test(tc, efl_ui_layout_test_table_part_unpacked_before_file_change);
   tcase_add_test(tc, efl_ui_layout_test_table_part_cleared_hint_on_file_change);
   tcase_add_test(tc, efl_ui_layout_test_table_part_packed_twice_one_record);
   tcase_add_test(tc, efl_ui_layout_test_table_part_pack_of_packed_child);
   tcase_add_test(tc, efl_ui_layout_test_box_part);
}
