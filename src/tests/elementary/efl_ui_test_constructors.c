#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "efl_ui_suite.h"

/* What the constructors {} blocks of the .eo files promise: the properties
 * marked there can be set inside efl_add(), before the object is finalized,
 * and are in effect once it is. Every case builds a widget with its
 * properties set from the efl_add() arguments and looks at the object only
 * after that. */

typedef struct
{
   const char *name;
   Eo *(*make)(Eo *win);
   void (*check)(Eo *obj);
} Ctor_Case;

#define CTOR_MAKE(_n, _class, ...) \
   static Eo * \
   _make_##_n(Eo *win) \
   { \
      return efl_add(_class, win, __VA_ARGS__); \
   }

#define CTOR_CHECK(_n) \
   static void \
   _check_##_n(Eo *obj)

#define CTOR_ENTRY(_n) { #_n, _make_##_n, _check_##_n }

#define CTOR_NEAR(_a, _b) ck_assert(fabs((_a) - (_b)) < 0.001)

/* Efl.Gfx.Hint, listed on Efl.Canvas.Object: reaches every widget. */
CTOR_MAKE(hints, EFL_UI_BUTTON_CLASS,
          efl_gfx_hint_weight_set(efl_added, 0.3, 0.7),
          efl_gfx_hint_align_set(efl_added, 0.2, 0.8),
          efl_gfx_hint_fill_set(efl_added, EINA_TRUE, EINA_FALSE),
          efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(30, 40)))
CTOR_CHECK(hints)
{
   double x, y;
   Eina_Bool fx, fy;
   Eina_Size2D sz;

   efl_gfx_hint_weight_get(obj, &x, &y);
   CTOR_NEAR(x, 0.3);
   CTOR_NEAR(y, 0.7);
   efl_gfx_hint_align_get(obj, &x, &y);
   CTOR_NEAR(x, 0.2);
   CTOR_NEAR(y, 0.8);
   efl_gfx_hint_fill_get(obj, &fx, &fy);
   ck_assert(fx);
   ck_assert(!fy);
   sz = efl_gfx_hint_size_min_get(obj);
   ck_assert_int_eq(sz.w, 30);
   ck_assert_int_eq(sz.h, 40);
}

/* Text, after the style: the text of every widget that lists it. */
CTOR_MAKE(button_text, EFL_UI_BUTTON_CLASS,
          efl_ui_widget_style_set(efl_added, "default"),
          efl_text_set(efl_added, "Press"))
CTOR_CHECK(button_text)
{
   ck_assert_str_eq(efl_text_get(obj), "Press");
}

CTOR_MAKE(label_text, EFL_UI_LABEL_CLASS, efl_text_set(efl_added, "Hello"))
CTOR_CHECK(label_text)
{
   ck_assert_str_eq(efl_text_get(obj), "Hello");
}

CTOR_MAKE(textbox, EFL_UI_TEXTBOX_CLASS,
          efl_text_set(efl_added, "Typed"),
          efl_text_interactive_editable_set(efl_added, EINA_FALSE),
          efl_text_multiline_set(efl_added, EINA_TRUE))
CTOR_CHECK(textbox)
{
   ck_assert_str_eq(efl_text_get(obj), "Typed");
   ck_assert(!efl_text_interactive_editable_get(obj));
   ck_assert(efl_text_multiline_get(obj));
}

CTOR_MAKE(list_item_text, EFL_UI_LIST_DEFAULT_ITEM_CLASS, efl_text_set(efl_added, "Row"))
CTOR_CHECK(list_item_text)
{
   ck_assert_str_eq(efl_text_get(obj), "Row");
}

/* Orientation. */
CTOR_MAKE(box, EFL_UI_BOX_CLASS,
          efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL))
CTOR_CHECK(box)
{
   ck_assert_int_eq(efl_ui_layout_orientation_get(obj), EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);
}

/* Range: the limits before the value, which a value outside the limits
 * would otherwise be refused against. */
CTOR_MAKE(slider, EFL_UI_SLIDER_CLASS,
          efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
          efl_ui_range_limits_set(efl_added, 100.0, 300.0),
          efl_ui_range_value_set(efl_added, 250.0),
          efl_ui_range_step_set(efl_added, 5.0))
CTOR_CHECK(slider)
{
   double min, max;

   ck_assert_int_eq(efl_ui_layout_orientation_get(obj), EFL_UI_LAYOUT_ORIENTATION_VERTICAL);
   efl_ui_range_limits_get(obj, &min, &max);
   CTOR_NEAR(min, 100.0);
   CTOR_NEAR(max, 300.0);
   CTOR_NEAR(efl_ui_range_value_get(obj), 250.0);
   CTOR_NEAR(efl_ui_range_step_get(obj), 5.0);
}

CTOR_MAKE(spin_button, EFL_UI_SPIN_BUTTON_CLASS,
          efl_ui_range_limits_set(efl_added, 10.0, 90.0),
          efl_ui_range_value_set(efl_added, 40.0),
          efl_ui_range_step_set(efl_added, 2.0))
CTOR_CHECK(spin_button)
{
   double min, max;

   efl_ui_range_limits_get(obj, &min, &max);
   CTOR_NEAR(min, 10.0);
   CTOR_NEAR(max, 90.0);
   CTOR_NEAR(efl_ui_range_value_get(obj), 40.0);
   CTOR_NEAR(efl_ui_range_step_get(obj), 2.0);
}

/* Selectable and radio. */
CTOR_MAKE(check, EFL_UI_CHECK_CLASS,
          efl_text_set(efl_added, "Option"),
          efl_ui_selectable_selected_set(efl_added, EINA_TRUE))
CTOR_CHECK(check)
{
   ck_assert_str_eq(efl_text_get(obj), "Option");
   ck_assert(efl_ui_selectable_selected_get(obj));
}

CTOR_MAKE(radio, EFL_UI_RADIO_CLASS,
          efl_ui_radio_state_value_set(efl_added, 7))
CTOR_CHECK(radio)
{
   ck_assert_int_eq(efl_ui_radio_state_value_get(obj), 7);
}

/* File. */
CTOR_MAKE(image, EFL_UI_IMAGE_CLASS,
          efl_file_set(efl_added, ELM_IMAGE_DATA_DIR"/images/logo.png"))
CTOR_CHECK(image)
{
   ck_assert_str_eq(efl_file_get(obj), ELM_IMAGE_DATA_DIR"/images/logo.png");
   ck_assert(efl_file_loaded_get(obj));
}

static const char *_layout_file = ELM_TEST_DATA_DIR"/objects/test.edj";

CTOR_MAKE(layout, EFL_UI_LAYOUT_CLASS,
          efl_file_set(efl_added, _layout_file),
          efl_file_key_set(efl_added, "layout"))
CTOR_CHECK(layout)
{
   const char *group = NULL;

   ck_assert_str_eq(efl_file_get(obj), _layout_file);
   ck_assert_str_eq(efl_file_key_get(obj), "layout");
   /* The edje behind it is the one loaded: the layout's own loaded flag is
    * not what the load at finalize sets. */
   edje_object_file_get(elm_layout_edje_get(obj), NULL, &group);
   ck_assert_str_eq(group, "layout");
}

#define LOGO ELM_IMAGE_DATA_DIR"/images/logo.png"

CTOR_MAKE(image_icon, EFL_UI_IMAGE_CLASS, efl_ui_image_icon_set(efl_added, "folder"))
CTOR_CHECK(image_icon)
{
   ck_assert_str_eq(efl_ui_image_icon_get(obj), "folder");
}

/* Image_Zoomable inherits the file and the icon of Image, and keeps the
 * loaded state itself. */
CTOR_MAKE(zoomable_file, EFL_UI_IMAGE_ZOOMABLE_CLASS, efl_file_set(efl_added, LOGO))
CTOR_CHECK(zoomable_file)
{
   Eina_Size2D sz = efl_gfx_image_size_get(obj);

   ck_assert_str_eq(efl_file_get(obj), LOGO);
   ck_assert_int_gt(sz.w, 0);
   ck_assert_int_gt(sz.h, 0);
}

CTOR_MAKE(zoomable_icon, EFL_UI_IMAGE_ZOOMABLE_CLASS, efl_ui_image_icon_set(efl_added, "folder"))
CTOR_CHECK(zoomable_icon)
{
   ck_assert_str_eq(efl_ui_image_icon_get(obj), "folder");
}

CTOR_MAKE(bg, EFL_UI_BG_CLASS, efl_file_set(efl_added, LOGO))
CTOR_CHECK(bg)
{
   /* The background does not report the state of the image it holds. */
   Eo *img = efl_content_get(efl_part(obj, "efl.background"));

   ck_assert_str_eq(efl_file_get(obj), LOGO);
   ck_assert_ptr_ne(img, NULL);
   ck_assert(efl_file_loaded_get(img));
}

#ifdef BUILD_VG_LOADER_JSON
CTOR_MAKE(vg_animation, EFL_UI_VG_ANIMATION_CLASS, efl_file_set(efl_added, TESTS_SRC_DIR"/emoji_wink.json"))
CTOR_CHECK(vg_animation)
{
   ck_assert_str_eq(efl_file_get(obj), TESTS_SRC_DIR"/emoji_wink.json");
   ck_assert(efl_file_loaded_get(obj));
}
#endif

CTOR_MAKE(textbox_scrollable, EFL_UI_TEXTBOX_CLASS, efl_ui_textbox_scrollable_set(efl_added, EINA_TRUE))
CTOR_CHECK(textbox_scrollable)
{
   ck_assert(efl_ui_textbox_scrollable_get(obj));
}

CTOR_MAKE(spin, EFL_UI_SPIN_CLASS,
          efl_ui_range_limits_set(efl_added, 5.0, 50.0),
          efl_ui_range_value_set(efl_added, 20.0))
CTOR_CHECK(spin)
{
   double min, max;

   efl_ui_range_limits_get(obj, &min, &max);
   CTOR_NEAR(min, 5.0);
   CTOR_NEAR(max, 50.0);
   CTOR_NEAR(efl_ui_range_value_get(obj), 20.0);
}

/* Collections. */
CTOR_MAKE(list_view, EFL_UI_LIST_VIEW_CLASS,
          efl_ui_multi_selectable_select_mode_set(efl_added, EFL_UI_SELECT_MODE_MULTI))
CTOR_CHECK(list_view)
{
   ck_assert_int_eq(efl_ui_multi_selectable_select_mode_get(obj), EFL_UI_SELECT_MODE_MULTI);
}

static Efl_Model *
_model_make(Eo *win)
{
   Efl_Model *model = efl_add(EFL_GENERIC_MODEL_CLASS, win);

   return efl_add(EFL_UI_VIEW_MODEL_CLASS, model,
                  efl_ui_view_model_set(efl_added, model));
}

/* The selection of a view is kept by a model of its chain: the mode can be
 * asked for before the model, or after it. */
CTOR_MAKE(list_view_mode_then_model, EFL_UI_LIST_VIEW_CLASS,
          efl_ui_multi_selectable_select_mode_set(efl_added, EFL_UI_SELECT_MODE_MULTI),
          efl_ui_collection_view_factory_set(efl_added,
             efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win)),
          efl_ui_view_model_set(efl_added, _model_make(win)))
CTOR_CHECK(list_view_mode_then_model)
{
   ck_assert_int_eq(efl_ui_multi_selectable_select_mode_get(obj), EFL_UI_SELECT_MODE_MULTI);
   ck_assert_ptr_ne(efl_ui_view_model_get(obj), NULL);
   ck_assert_ptr_ne(efl_ui_collection_view_factory_get(obj), NULL);
}

CTOR_MAKE(list_view_model_then_mode, EFL_UI_LIST_VIEW_CLASS,
          efl_ui_view_model_set(efl_added, _model_make(win)),
          efl_ui_multi_selectable_select_mode_set(efl_added, EFL_UI_SELECT_MODE_NONE))
CTOR_CHECK(list_view_model_then_mode)
{
   ck_assert_int_eq(efl_ui_multi_selectable_select_mode_get(obj), EFL_UI_SELECT_MODE_NONE);
   ck_assert_ptr_ne(efl_ui_view_model_get(obj), NULL);
}

CTOR_MAKE(list, EFL_UI_LIST_CLASS,
          efl_ui_multi_selectable_select_mode_set(efl_added, EFL_UI_SELECT_MODE_NONE))
CTOR_CHECK(list)
{
   ck_assert_int_eq(efl_ui_multi_selectable_select_mode_get(obj), EFL_UI_SELECT_MODE_NONE);
}

static const Ctor_Case _cases[] = {
   CTOR_ENTRY(hints),
   CTOR_ENTRY(button_text),
   CTOR_ENTRY(label_text),
   CTOR_ENTRY(textbox),
   CTOR_ENTRY(list_item_text),
   CTOR_ENTRY(box),
   CTOR_ENTRY(slider),
   CTOR_ENTRY(spin_button),
   CTOR_ENTRY(check),
   CTOR_ENTRY(radio),
   CTOR_ENTRY(image),
   CTOR_ENTRY(image_icon),
   CTOR_ENTRY(zoomable_file),
   CTOR_ENTRY(zoomable_icon),
   CTOR_ENTRY(bg),
#ifdef BUILD_VG_LOADER_JSON
   CTOR_ENTRY(vg_animation),
#endif
   CTOR_ENTRY(textbox_scrollable),
   CTOR_ENTRY(spin),
   CTOR_ENTRY(layout),
   CTOR_ENTRY(list_view),
   CTOR_ENTRY(list_view_mode_then_model),
   CTOR_ENTRY(list_view_model_then_mode),
   CTOR_ENTRY(list),
};

EFL_START_TEST(efl_ui_test_constructors_table)
{
   Eo *win = win_add(NULL, "constructors", EFL_UI_WIN_TYPE_BASIC);
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(_cases); i++)
     {
        Eo *obj = _cases[i].make(win);

        ck_assert_msg(obj != NULL, "%s: not created", _cases[i].name);
        _cases[i].check(obj);
        /* And still in effect once the main loop has run. */
        get_me_to_those_events(win);
        _cases[i].check(obj);
     }
}
EFL_END_TEST

/* Image_Zoomable keeps the loaded state itself: what an icon, a key or a
 * file set after another does to it. */
EFL_START_TEST(efl_ui_test_constructors_zoomable_icon_then_file)
{
   Eo *win = win_add(NULL, "zoomable", EFL_UI_WIN_TYPE_BASIC);
   Eo *z = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win,
                   efl_ui_image_icon_set(efl_added, "folder"),
                   efl_file_set(efl_added, LOGO));
   Eina_Size2D sz = efl_gfx_image_size_get(z);

   ck_assert_str_eq(efl_file_get(z), LOGO);
   ck_assert(efl_file_loaded_get(z));
   ck_assert_int_gt(sz.w, 0);
   ck_assert_int_gt(sz.h, 0);
}
EFL_END_TEST

static void
_clicked_count(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

static int
_click_a_button(Eo *win, Eo *button)
{
   int count = 0;

   efl_event_callback_add(button, EFL_INPUT_EVENT_CLICKED, _clicked_count, &count);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(300, 200));
   efl_gfx_entity_size_set(button, EINA_SIZE2D(100, 50));
   get_me_to_those_events(win);
   click_object(button);
   ecore_main_loop_iterate();
   return count;
}

/* Efl.Ui.Widget.disabled: a widget created disabled refuses the click that
 * an enabled one takes. */
EFL_START_TEST(efl_ui_test_constructors_disabled_refuses_input)
{
   Eo *win = win_add(NULL, "disabled", EFL_UI_WIN_TYPE_BASIC);
   Eo *enabled = efl_add(EFL_UI_BUTTON_CLASS, win, efl_text_set(efl_added, "Press"));
   Eo *disabled;

   ck_assert_int_eq(_click_a_button(win, enabled), 1);
   efl_del(enabled);

   disabled = efl_add(EFL_UI_BUTTON_CLASS, win,
                      efl_text_set(efl_added, "Press"),
                      efl_ui_widget_disabled_set(efl_added, EINA_TRUE));
   ck_assert(efl_ui_widget_disabled_get(disabled));
   ck_assert_int_eq(_click_a_button(win, disabled), 0);
}
EFL_END_TEST

/* A radio created selected, joining its group: the group follows it. */
EFL_START_TEST(efl_ui_test_constructors_radio_group)
{
   Eo *win = win_add(NULL, "radio", EFL_UI_WIN_TYPE_BASIC);
   Eo *box = efl_add(EFL_UI_RADIO_BOX_CLASS, win);
   Eo *r1 = efl_add(EFL_UI_RADIO_CLASS, box,
                    efl_ui_radio_state_value_set(efl_added, 1),
                    efl_ui_selectable_selected_set(efl_added, EINA_TRUE));
   Eo *r2 = efl_add(EFL_UI_RADIO_CLASS, box,
                    efl_ui_radio_state_value_set(efl_added, 2));

   efl_pack_end(box, r1);
   efl_pack_end(box, r2);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(box), 1);
   ck_assert(efl_ui_selectable_selected_get(r1));
   ck_assert(!efl_ui_selectable_selected_get(r2));

   efl_ui_selectable_selected_set(r2, EINA_TRUE);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(box), 2);
   ck_assert(!efl_ui_selectable_selected_get(r1));
   ck_assert(efl_ui_selectable_selected_get(r2));
}
EFL_END_TEST

void efl_ui_test_constructors(TCase *tc)
{
   tcase_add_test(tc, efl_ui_test_constructors_table);
   tcase_add_test(tc, efl_ui_test_constructors_radio_group);
   tcase_add_test(tc, efl_ui_test_constructors_disabled_refuses_input);
   tcase_add_test(tc, efl_ui_test_constructors_zoomable_icon_then_file);
}
