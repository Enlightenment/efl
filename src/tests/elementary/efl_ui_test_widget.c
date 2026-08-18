//#define EFL_NOLEGACY_API_SUPPORT
#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#include <Elementary.h>
#include "elm_widget.h"
#include <Efl_Ui.h>
#include "efl_ui_suite.h"
#include "eo_internal.h"
#include "widget_third_party.eo.h"

typedef struct {
   Efl_Ui_Widget *btn1, *btn2;
   Efl_Ui_Widget *box;
   Efl_Ui_Widget *win;
   Efl_Ui_Widget *ic;
} State;

static void
_small_ui(State *s)
{
   s->win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                                  efl_text_set(efl_added, "Hello World"));

   s->ic = efl_add(EFL_UI_IMAGE_CLASS, s->win,
                 efl_ui_win_icon_object_set(s->win, efl_added));

   s->box = efl_add(EFL_UI_BOX_CLASS, s->win,
                efl_content_set(s->win, efl_added));

   s->btn1 = efl_add(EFL_UI_BUTTON_CLASS, s->box,
                efl_text_set(efl_added, "Quit1"),
                efl_pack(s->box, efl_added));

   s->btn2 = efl_add(EFL_UI_BUTTON_CLASS, s->box,
                efl_text_set(efl_added, "Quit"),
                efl_pack(s->box, efl_added));

}

EFL_START_TEST(efl_ui_test_widget_parent_iterator)
{
   Eina_Iterator *it;
   Efl_Ui_Widget *o;
   Eina_Array *a;
   State s;

   a = eina_array_new(10);
   _small_ui(&s);
   eina_array_push(a, s.win);
   eina_array_push(a, s.box);
   eina_array_push(a, s.btn1);

   it = efl_ui_widget_parent_iterator(s.btn1);
   EINA_ITERATOR_FOREACH(it, o)
     {
        ck_assert_ptr_eq(eina_array_pop(a), o);
     }
   eina_iterator_free(it);
   ck_assert_int_eq(eina_array_count(a), 0);
   eina_array_free(a);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_widget_iterator)
{
   Eina_Iterator *it;
   Efl_Ui_Widget *o;
   Eina_Array *a;
   State s;

   a = eina_array_new(10);
   _small_ui(&s);
   eina_array_push(a, s.btn2);
   eina_array_push(a, s.btn1);
   eina_array_push(a, s.box);
   eina_array_push(a, s.ic); //Hack arround the icon of the window
   eina_array_push(a, s.win);

   it = efl_ui_widget_tree_widget_iterator(s.win);
   EINA_ITERATOR_FOREACH(it, o)
     {
        Eo *c = eina_array_pop(a);
        ck_assert_ptr_eq(c, o);
     }
   eina_iterator_free(it);
   ck_assert_int_eq(eina_array_count(a), 0);
   eina_array_free(a);
}
EFL_END_TEST

static Evas_Object*
resize_object(Efl_Canvas_Object *o)
{
   Efl_Ui_Widget_Data *pd = efl_data_scope_safe_get(o, EFL_UI_WIDGET_CLASS);

   return eina_array_data_get(pd->children, 0);
}

EFL_START_TEST(efl_ui_test_widget_widget_sub_iterator)
{
   Eina_Iterator *it;
   Efl_Ui_Widget *o;
   Eina_Array *a;
   State s;

   a = eina_array_new(10);
   _small_ui(&s);
   eina_array_push(a, s.btn2);
   eina_array_push(a, s.btn1);
   eina_array_push(a, s.box);

   it = efl_ui_widget_tree_widget_iterator(s.box);
   EINA_ITERATOR_FOREACH(it, o)
     {
        ck_assert_ptr_eq(eina_array_pop(a), o);
     }
   eina_iterator_free(it);
   ck_assert_int_eq(eina_array_count(a), 0);
   eina_array_free(a);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_iterator)
{
   Eina_Iterator *it;
   Efl_Ui_Widget *o;
   Eina_Array *a;
   State s;

   a = eina_array_new(10);
   _small_ui(&s);
   eina_array_push(a, resize_object(s.btn2));
   eina_array_push(a, s.btn2);
   eina_array_push(a, resize_object(s.btn1));
   eina_array_push(a, s.btn1);
   eina_array_push(a, resize_object(s.box));
   eina_array_push(a, s.box);
   eina_array_push(a, resize_object(s.ic));
   eina_array_push(a, s.ic);
   eina_array_push(a, s.win);

   it = efl_ui_widget_tree_iterator(s.win);
   EINA_ITERATOR_FOREACH(it, o)
     {
        ck_assert_ptr_eq(eina_array_pop(a), o);
     }
   eina_iterator_free(it);
   ck_assert_int_eq(eina_array_count(a), 0);
   eina_array_free(a);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_sub_iterator)
{
   Eina_Iterator *it;
   Efl_Ui_Widget *o;
   Eina_Array *a;
   State s;

   a = eina_array_new(10);
   _small_ui(&s);
   eina_array_push(a, resize_object(s.btn2));
   eina_array_push(a, s.btn2);
   eina_array_push(a, resize_object(s.btn1));
   eina_array_push(a, s.btn1);
   eina_array_push(a, resize_object(s.box));
   eina_array_push(a, s.box);

   it = efl_ui_widget_tree_iterator(s.box);
   EINA_ITERATOR_FOREACH(it, o)
     {
        ck_assert_ptr_eq(eina_array_pop(a), o);
     }
   eina_iterator_free(it);
   ck_assert_int_eq(eina_array_count(a), 0);
   eina_array_free(a);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_sub_object_add_del)
{
   State s;

   _small_ui(&s);
   EXPECT_ERROR_START;
   ck_assert(!efl_ui_widget_sub_object_add(s.btn1, s.btn1));
   EXPECT_ERROR_END;
   ck_assert(efl_ui_widget_sub_object_add(s.box, s.btn1));
   EXPECT_ERROR_START;
   ck_assert(!efl_ui_widget_sub_object_add(s.box, NULL));
   ck_assert(!efl_ui_widget_sub_object_del(s.btn1, s.btn1));
   ck_assert(!efl_ui_widget_sub_object_del(s.box, NULL));
   ck_assert(!efl_ui_widget_sub_object_del(s.btn1, s.box));
   EXPECT_ERROR_END;
   ck_assert(efl_ui_widget_sub_object_del(s.box, s.btn1));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_sub_object_theme_sync)
{
   State s;
   Efl_Canvas_Layout *edje;

   _small_ui(&s);
   edje = elm_widget_resize_object_get(s.btn1);

   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(s.btn1), 1.0));
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(edje), 1.0));
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(s.btn2), 1.0));

   efl_gfx_entity_scale_set(s.win, 0.123);
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(s.btn1), 0.123));
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(edje), 0.123));
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(s.btn2), 0.123));

   efl_ui_widget_sub_object_del(s.box, s.btn1);
   efl_gfx_entity_scale_set(s.win, 0.456);
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(s.btn1), 1.0));
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(edje), 0.123));
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(s.btn2), 0.456));

   efl_gfx_entity_scale_set(s.win, 0.789);
   efl_ui_widget_sub_object_add(s.box, s.btn1);
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(s.btn1), 0.789));
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(edje), 0.789));
   ck_assert(EINA_DBL_EQ(efl_gfx_entity_scale_get(s.btn2), 0.789));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_parent_relation)
{
   Efl_Ui_Win *win, *w1, *w2, *w3;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                                  efl_text_set(efl_added, "Hello World"));
   //first check the initial state
   w1 = efl_add(efl_ui_widget_realized_class_get(), win);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(w1), win);
   w2 = efl_add(efl_ui_widget_realized_class_get(), w1);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(w2), w1);
   w3 = efl_add(efl_ui_widget_realized_class_get(), w1);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(w3), w1);

   //check if widget_parent is working correctly
   efl_ui_widget_sub_object_add(w2, w3);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(w3), w2);

   efl_del(win);
}
EFL_END_TEST


EFL_START_TEST(efl_ui_test_widget_disabled_parent)
{
   Efl_Ui_Win *win, *w1, *w2, *t;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                                  efl_text_set(efl_added, "Hello World"));
   //first check the initial state
   w1 = efl_add(efl_ui_widget_realized_class_get(), win);
   efl_ui_widget_disabled_set(w1, EINA_TRUE);
   w2 = efl_add(efl_ui_widget_realized_class_get(), win);
   efl_ui_widget_disabled_set(w2, EINA_FALSE);
   ck_assert_int_eq(efl_ui_widget_disabled_get(w1), EINA_TRUE);
   ck_assert_int_eq(efl_ui_widget_disabled_get(w2), EINA_FALSE);

   //check if disalbed gets correctly setted on reparent
   t = efl_add(efl_ui_widget_realized_class_get(), win);
   efl_ui_widget_sub_object_add(w2, t);
   ck_assert_int_eq(efl_ui_widget_disabled_get(t), EINA_FALSE);
   efl_ui_widget_sub_object_add(w1, t);
   ck_assert_int_eq(efl_ui_widget_disabled_get(t), EINA_TRUE);
   efl_del(t);

   t = efl_add(efl_ui_widget_realized_class_get(), w2);
   ck_assert_int_eq(efl_ui_widget_disabled_get(t), EINA_FALSE);
   efl_del(t);

   t = efl_add(efl_ui_widget_realized_class_get(), w1);
   ck_assert_int_eq(efl_ui_widget_disabled_get(t), EINA_TRUE);
   efl_del(t);


   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_disabled_behaviour)
{
   Efl_Ui_Win *win, *w1, *w2, *t;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                                  efl_text_set(efl_added, "Hello World"));
   //first check the initial state
   w1 = efl_add(efl_ui_widget_realized_class_get(), win);
   efl_ui_widget_disabled_set(w1, EINA_TRUE);
   w2 = efl_add(efl_ui_widget_realized_class_get(), win);
   efl_ui_widget_disabled_set(w2, EINA_FALSE);


   t = efl_add(efl_ui_widget_realized_class_get(), win);
   efl_ui_widget_sub_object_add(w1, t);
   //check that we never enable something under disabled parent
   DISABLE_ABORT_ON_CRITICAL_START;
   efl_ui_widget_disabled_set(t, EINA_FALSE);
   DISABLE_ABORT_ON_CRITICAL_END;
   ck_assert_int_eq(efl_ui_widget_disabled_get(t), EINA_TRUE);
   efl_del(t);

   t = efl_add(efl_ui_widget_realized_class_get(), win);
   efl_ui_widget_sub_object_add(w1, t);
   //check that we can disable something with a disabled tree
   efl_ui_widget_disabled_set(t, EINA_TRUE);
   ck_assert_int_eq(efl_ui_widget_disabled_get(t), EINA_TRUE);
   efl_ui_widget_sub_object_add(w2, t);
   ck_assert_int_eq(efl_ui_widget_disabled_get(t), EINA_TRUE);
   efl_del(t);

   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_win_provider_find)
{
   State s;

   _small_ui(&s);
   ck_assert_ptr_eq(efl_provider_find(s.btn1, EFL_UI_WIN_CLASS), s.win);
   efl_ui_widget_sub_object_del(s.box, s.btn1);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(s.btn1), NULL);
   ck_assert_ptr_eq(efl_provider_find(s.btn1, EFL_UI_WIN_CLASS), s.win);
}
EFL_END_TEST

#define CHECK_UNFOCUSABLE_STATE(x) \
   CHECK_UNFOCUSABLE_STATE_VEC(x, x, x, x, x)

#define CHECK_UNFOCUSABLE_STATE_VEC(x1, x2, x3, x4, x5) \
   ck_assert_int_eq(elm_widget_tree_unfocusable_get(s.win),  x1); \
   ck_assert_int_eq(elm_widget_tree_unfocusable_get(s.ic),   x2); \
   ck_assert_int_eq(elm_widget_tree_unfocusable_get(s.box),  x3); \
   ck_assert_int_eq(elm_widget_tree_unfocusable_get(s.btn1), x4); \
   ck_assert_int_eq(elm_widget_tree_unfocusable_get(s.btn2), x5)


EFL_START_TEST(efl_ui_test_widget_tree_unfocusable)
{
   State s;

   _small_ui(&s);
   CHECK_UNFOCUSABLE_STATE(0);

   elm_widget_tree_unfocusable_set(s.win, EINA_TRUE);
   CHECK_UNFOCUSABLE_STATE(1);

   elm_widget_tree_unfocusable_set(s.win, EINA_FALSE);
   CHECK_UNFOCUSABLE_STATE(0);

   elm_widget_tree_unfocusable_set(s.win, EINA_TRUE);
   CHECK_UNFOCUSABLE_STATE(1);

   elm_widget_tree_unfocusable_set(s.win, EINA_TRUE);
   CHECK_UNFOCUSABLE_STATE(1);

   elm_widget_tree_unfocusable_set(s.win, EINA_FALSE);
   CHECK_UNFOCUSABLE_STATE(0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_tree_unfocusable_nested_calls)
{
   State s;

   _small_ui(&s);
   CHECK_UNFOCUSABLE_STATE(0);

   elm_widget_tree_unfocusable_set(s.win, EINA_TRUE);
   CHECK_UNFOCUSABLE_STATE(1);

   elm_widget_tree_unfocusable_set(s.box, EINA_TRUE);
   CHECK_UNFOCUSABLE_STATE(1);

   elm_widget_tree_unfocusable_set(s.win, EINA_FALSE);
   CHECK_UNFOCUSABLE_STATE_VEC(0, 0, 1, 1, 1);

   elm_widget_tree_unfocusable_set(s.box, EINA_FALSE);
   CHECK_UNFOCUSABLE_STATE(0);
}
EFL_END_TEST

#define CHECK_DISABLED_STATE(x) CHECK_DISABLED_STATE_VEC(x,x,x,x,x)

#define CHECK_DISABLED_STATE_VEC(x1,x2,x3,x4,x5) \
   ck_assert_int_eq(efl_ui_widget_disabled_get(s.win), x1); \
   ck_assert_int_eq(efl_ui_widget_disabled_get(s.ic), x2); \
   ck_assert_int_eq(efl_ui_widget_disabled_get(s.box), x3); \
   ck_assert_int_eq(efl_ui_widget_disabled_get(s.btn1), x4); \
   ck_assert_int_eq(efl_ui_widget_disabled_get(s.btn2), x5)

EFL_START_TEST(efl_ui_test_widget_disabled_repeat_call)
{
   State s;

   _small_ui(&s);
   CHECK_DISABLED_STATE(0);

   efl_ui_widget_disabled_set(s.win, EINA_TRUE);
   CHECK_DISABLED_STATE(1);

   efl_ui_widget_disabled_set(s.win, EINA_FALSE);
   CHECK_DISABLED_STATE(0);

   efl_ui_widget_disabled_set(s.win, EINA_TRUE);
   CHECK_DISABLED_STATE(1);

   efl_ui_widget_disabled_set(s.win, EINA_TRUE);
   CHECK_DISABLED_STATE(1);

   efl_ui_widget_disabled_set(s.win, EINA_FALSE);
   CHECK_DISABLED_STATE(0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_disabled_nested_calls)
{
   State s;

   _small_ui(&s);
   CHECK_DISABLED_STATE(0);

   efl_ui_widget_disabled_set(s.win, EINA_TRUE);
   CHECK_DISABLED_STATE(1);

   efl_ui_widget_disabled_set(s.box, EINA_TRUE);
   CHECK_DISABLED_STATE(1);

   efl_ui_widget_disabled_set(s.win, EINA_FALSE);
   CHECK_DISABLED_STATE_VEC(0, 0, 1, 1, 1);

   efl_ui_widget_disabled_set(s.box, EINA_FALSE);
   CHECK_DISABLED_STATE(0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_scroll_hold)
{
   Efl_Ui_Widget *win, *scroller, *box, *child;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));

   scroller = efl_add(EFL_UI_SCROLLER_CLASS, win);
   efl_content_set(win, scroller);
   box = efl_add(EFL_UI_BOX_CLASS, scroller);
   efl_content_set(scroller, box);
   child = efl_add(EFL_UI_BUTTON_CLASS, box);
   efl_pack_end(box, child);

   ck_assert(!efl_ui_scrollable_scroll_hold_get(scroller));

   /* a push from deep in the tree holds the scrollable above it */
   efl_ui_widget_scroll_hold_push(child);
   ck_assert(efl_ui_scrollable_scroll_hold_get(scroller));

   /* holds nest: one pop of two does not release */
   efl_ui_widget_scroll_hold_push(child);
   efl_ui_widget_scroll_hold_pop(child);
   ck_assert(efl_ui_scrollable_scroll_hold_get(scroller));

   efl_ui_widget_scroll_hold_pop(child);
   ck_assert(!efl_ui_scrollable_scroll_hold_get(scroller));

   /* an unbalanced pop must not drive the count negative -- if it did, the
    * next push would reach zero rather than one and never hold again. It
    * complains, which is right, so let it: the suite otherwise aborts on ERR */
   fail_on_errors_teardown();
   efl_ui_widget_scroll_hold_pop(child);
   fail_on_errors_setup();

   efl_ui_widget_scroll_hold_push(child);
   ck_assert(efl_ui_scrollable_scroll_hold_get(scroller));
   efl_ui_widget_scroll_hold_pop(child);
   ck_assert(!efl_ui_scrollable_scroll_hold_get(scroller));

   /* a widget that dies while holding releases what it took, rather than
    * leaving the scroller held with nothing left to pop it */
   efl_ui_widget_scroll_hold_push(child);
   efl_ui_widget_scroll_hold_push(child);
   ck_assert(efl_ui_scrollable_scroll_hold_get(scroller));
   efl_del(child);
   ck_assert(!efl_ui_scrollable_scroll_hold_get(scroller));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_scroll_freeze)
{
   Efl_Ui_Widget *win, *scroller, *box, *child;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));

   scroller = efl_add(EFL_UI_SCROLLER_CLASS, win);
   efl_content_set(win, scroller);
   box = efl_add(EFL_UI_BOX_CLASS, scroller);
   efl_content_set(scroller, box);
   child = efl_add(EFL_UI_BUTTON_CLASS, box);
   efl_pack_end(box, child);

   ck_assert(!efl_ui_scrollable_scroll_freeze_get(scroller));

   efl_ui_widget_scroll_freeze_push(child);
   ck_assert(efl_ui_scrollable_scroll_freeze_get(scroller));

   efl_ui_widget_scroll_freeze_push(child);
   efl_ui_widget_scroll_freeze_pop(child);
   ck_assert(efl_ui_scrollable_scroll_freeze_get(scroller));

   /* and the same unwind on delete */
   efl_del(child);
   ck_assert(!efl_ui_scrollable_scroll_freeze_get(scroller));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_widget_enum_reflection)
{
   Efl_Ui_Widget *win, *btn;
   Eina_Value v;
   int64_t got = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   btn = efl_add(EFL_UI_BUTTON_CLASS, win);

   /* an enum property has no eina_value type of its own; reflection carries it
    * as an int64 in both directions */
   efl_ui_widget_focus_move_policy_set(btn, EFL_UI_FOCUS_MOVE_POLICY_KEY_ONLY);

   v = efl_property_reflection_get(btn, "focus_move_policy");
   ck_assert_ptr_eq(eina_value_type_get(&v), EINA_VALUE_TYPE_INT64);
   ck_assert(eina_value_int64_get(&v, &got));
   ck_assert_int_eq(got, EFL_UI_FOCUS_MOVE_POLICY_KEY_ONLY);
   eina_value_flush(&v);

   v = eina_value_int64_init(EFL_UI_FOCUS_MOVE_POLICY_MOVE_IN);
   ck_assert_int_eq(efl_property_reflection_set(btn, "focus_move_policy", v), 0);
   ck_assert_int_eq(efl_ui_widget_focus_move_policy_get(btn),
                    EFL_UI_FOCUS_MOVE_POLICY_MOVE_IN);
}
EFL_END_TEST

/* Efl.Ui.Widget.style and Efl.Ui.Layout_Base.theme are construction only for
 * the unified API, while the legacy Elementary API has always been able to
 * change them at any time. */
EFL_START_TEST(efl_ui_test_widget_style_construct_only)
{
   Efl_Ui_Widget *win, *btn, *lay;
   Eina_Error err;

   win = win_add(NULL, "widget", EFL_UI_WIN_TYPE_BASIC);

   /* unified: given at construction it sticks */
   btn = efl_add(EFL_UI_BUTTON_CLASS, win,
                 err = efl_ui_widget_style_set(efl_added, "anchor"));
   ck_assert_int_eq(err, EFL_UI_THEME_APPLY_ERROR_NONE);
   ck_assert_str_eq(efl_ui_widget_style_get(btn), "anchor");

   /* refused once finalized, through the Eo API and the legacy functions
    * alike, because the widget is a unified one */
   EXPECT_ERROR_START;
   err = efl_ui_widget_style_set(btn, "default");
   EXPECT_ERROR_END;
   ck_assert_int_eq(err, EPERM);
   ck_assert_str_eq(efl_ui_widget_style_get(btn), "anchor");

   EXPECT_ERROR_START;
   ck_assert(!elm_object_style_set(btn, "default"));
   EXPECT_ERROR_END;
   ck_assert_str_eq(efl_ui_widget_style_get(btn), "anchor");

   /* same for the theme of a unified layout */
   lay = efl_add(EFL_UI_LAYOUT_CLASS, win,
                 err = efl_ui_layout_theme_set(efl_added, "button", NULL, "anchor"));
   ck_assert_int_eq(err, EFL_UI_THEME_APPLY_ERROR_NONE);
   EXPECT_ERROR_START;
   err = efl_ui_layout_theme_set(lay, "button", NULL, "default");
   EXPECT_ERROR_END;
   ck_assert_int_eq(err, EPERM);
   ck_assert_str_eq(efl_ui_widget_style_get(lay), "anchor");

   /* and the legacy function does not get it past the guard either */
   EXPECT_ERROR_START;
   ck_assert(!elm_layout_theme_set(lay, "button", "base", "default"));
   EXPECT_ERROR_END;
   ck_assert_str_eq(efl_ui_widget_style_get(lay), "anchor");

   /* legacy: still works after the widget is made */
   btn = elm_button_add(win);
   ck_assert(elm_object_style_set(btn, "anchor"));
   ck_assert_str_eq(elm_object_style_get(btn), "anchor");
   ck_assert(elm_object_style_set(btn, "default"));
   ck_assert_str_eq(elm_object_style_get(btn), "default");

   lay = elm_layout_add(win);
   ck_assert(elm_layout_theme_set(lay, "button", "base", "anchor"));
   ck_assert_str_eq(elm_object_style_get(lay), "anchor");
}
EFL_END_TEST

#include "widget_third_party.eo.c"

EFL_START_TEST(efl_ui_test_widget_third_party_subclass)
{
   Eo *win = win_add(NULL, "third party", EFL_UI_WIN_TYPE_BASIC);
   Eo *w = efl_add(WIDGET_THIRD_PARTY_CLASS, win);
   const char *domain = "unset";

   ck_assert_ptr_ne(w, NULL);
   ck_assert(efl_isa(w, EFL_UI_I18N_INTERFACE));
   ck_assert(efl_isa(w, EFL_UI_L10N_INTERFACE));

   /* a widget that does not carry text has no language and no text to
    * translate; asking is not an error */
   efl_ui_language_set(w, "fr");
   ck_assert_ptr_eq(efl_ui_language_get(w), NULL);
   efl_ui_l10n_text_set(w, "Hello", "domain");
   ck_assert_ptr_eq(efl_ui_l10n_text_get(w, &domain), NULL);
}
EFL_END_TEST

void efl_ui_test_widget(TCase *tc)
{
   tcase_add_checked_fixture(tc, fail_on_errors_setup, fail_on_errors_teardown);
   tcase_add_test(tc, efl_ui_test_widget_scroll_hold);
   tcase_add_test(tc, efl_ui_test_widget_scroll_freeze);
   tcase_add_test(tc, efl_ui_test_widget_enum_reflection);
   tcase_add_test(tc, efl_ui_test_widget_style_construct_only);
   tcase_add_test(tc, efl_ui_test_widget_parent_iterator);
   tcase_add_test(tc, efl_ui_test_widget_widget_iterator);
   tcase_add_test(tc, efl_ui_test_widget_third_party_subclass);
   tcase_add_test(tc, efl_ui_test_widget_widget_sub_iterator);
   tcase_add_test(tc, efl_ui_test_widget_iterator);
   tcase_add_test(tc, efl_ui_test_widget_sub_iterator);
   tcase_add_test(tc, efl_ui_test_widget_sub_object_add_del);
   tcase_add_test(tc, efl_ui_test_widget_sub_object_theme_sync);
   tcase_add_test(tc, efl_ui_test_widget_parent_relation);
   tcase_add_test(tc, efl_ui_test_widget_disabled_parent);
   tcase_add_test(tc, efl_ui_test_widget_disabled_behaviour);
   tcase_add_test(tc, efl_ui_test_widget_win_provider_find);
   tcase_add_test(tc, efl_ui_test_widget_tree_unfocusable);
   tcase_add_test(tc, efl_ui_test_widget_tree_unfocusable_nested_calls);
   tcase_add_test(tc, efl_ui_test_widget_disabled_repeat_call);
   tcase_add_test(tc, efl_ui_test_widget_disabled_nested_calls);
}
