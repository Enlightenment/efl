#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_ACCESS_OBJECT_BETA
#include <Elementary.h>
#include "elm_suite.h"

EFL_START_TEST(elm_layout_test_legacy_type_check)
{
   Evas_Object *win, *layout;
   const char *type;

   win = win_add(NULL, "layout", ELM_WIN_BASIC);

   layout = elm_layout_add(win);

   type = elm_object_widget_type_get(layout);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "Elm_Layout"));

   type = evas_object_type_get(layout);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "elm_layout"));

}
EFL_END_TEST

EFL_START_TEST(elm_atspi_role_get)
{
   Evas_Object *win, *layout;
   Efl_Access_Role role;

   win = win_add(NULL, "layout", ELM_WIN_BASIC);

   layout = elm_layout_add(win);
   role = efl_access_object_role_get(layout);

   ck_assert(role == EFL_ACCESS_ROLE_FILLER);

}
EFL_END_TEST

/* Orientation mode is on by default and the setter's argument says
 * "disabled", as it did before rotation moved to the layout. */
EFL_START_TEST(elm_layout_test_orientation_mode)
{
   Evas_Object *win, *ly;

   win = win_add(NULL, "layout", ELM_WIN_BASIC);
   ly = elm_layout_add(win);

   ck_assert_int_eq(elm_object_orientation_mode_disabled_get(ly), EINA_FALSE);
   elm_object_orientation_mode_disabled_set(ly, EINA_TRUE);
   ck_assert_int_eq(elm_object_orientation_mode_disabled_get(ly), EINA_TRUE);
   elm_object_orientation_mode_disabled_set(ly, EINA_FALSE);
   ck_assert_int_eq(elm_object_orientation_mode_disabled_get(ly), EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(elm_layout_test_swallows)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly, *bt, *bt2;

   win = win_add(NULL, "layout", ELM_WIN_BASIC);

   ly = elm_layout_add(win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   elm_layout_file_set(ly, buf, "layout");
   evas_object_show(ly);

   bt = elm_button_add(ly);
   fail_if(!elm_layout_content_set(ly, "element1", bt));
   ck_assert_ptr_eq(efl_parent_get(bt), ly);

   bt = elm_object_part_content_unset(ly, "element1");
   ck_assert_ptr_eq(efl_parent_get(bt), evas_object_evas_get(bt));

   fail_if(!elm_layout_content_set(ly, "element1", bt));
   ck_assert_ptr_eq(efl_parent_get(bt), ly);

   bt2 = elm_button_add(ly);
   fail_if(!elm_layout_content_set(ly, "element1", bt2));
   ck_assert_ptr_eq(efl_parent_get(bt2), ly);

}
EFL_END_TEST

/* A content packed inside the one it replaces survives it: the legacy box
   and table keep what is packed in them as members of their canvas group,
   and delete it with the group, whoever its parent is. */
static void
_swallow_replaced_by_its_packed_child(const char *container, Eina_Bool parent_is_layout)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly, *old, *x;
   Evas_Object *old_gone = NULL, *x_alive = NULL;

   win = win_add(NULL, "layout", ELM_WIN_BASIC);
   ly = elm_layout_add(win);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   elm_layout_file_set(ly, buf, "layout");

   if (!strcmp(container, "table")) old = elm_table_add(ly);
   else if (!strcmp(container, "grid")) old = elm_grid_add(ly);
   else old = elm_box_add(ly);
   x = elm_button_add(parent_is_layout ? ly : old);
   efl_wref_add(old, &old_gone);
   efl_wref_add(x, &x_alive);
   if (!strcmp(container, "table")) elm_table_pack(old, x, 0, 0, 1, 1);
   else if (!strcmp(container, "grid")) elm_grid_pack(old, x, 0, 0, 10, 10);
   else elm_box_pack_end(old, x);
   ck_assert(elm_layout_content_set(ly, "element1", old));

   ck_assert(elm_layout_content_set(ly, "element1", x));
   ck_assert_ptr_eq(elm_layout_content_get(ly, "element1"), x);
   ck_assert_ptr_ne(x_alive, NULL);
   ck_assert(efl_alive_get(x));
   ck_assert_ptr_eq(old_gone, NULL);
   ck_assert_ptr_eq(efl_parent_get(x), ly);

   /* the weak references point into this frame: they go before it does */
   efl_del(win);
}

EFL_START_TEST(elm_layout_test_swallow_replaced_by_its_box_child)
{
   _swallow_replaced_by_its_packed_child("box", EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(elm_layout_test_swallow_replaced_by_its_box_child_layout_parent)
{
   _swallow_replaced_by_its_packed_child("box", EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(elm_layout_test_swallow_replaced_by_its_table_child)
{
   _swallow_replaced_by_its_packed_child("table", EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(elm_layout_test_swallow_replaced_by_its_grid_child)
{
   _swallow_replaced_by_its_packed_child("grid", EINA_FALSE);
}
EFL_END_TEST

/* A content swallowed in a layout that is itself the content being replaced
   is taken out of it as well. */
EFL_START_TEST(elm_layout_test_swallow_replaced_by_its_nested_layout_child)
{
   char buf[PATH_MAX];
   Evas_Object *win, *ly, *old, *x;
   Evas_Object *old_gone = NULL, *x_alive = NULL;

   win = win_add(NULL, "layout", ELM_WIN_BASIC);
   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   ly = elm_layout_add(win);
   elm_layout_file_set(ly, buf, "layout");
   old = elm_layout_add(ly);
   elm_layout_file_set(old, buf, "layout");
   x = elm_button_add(old);
   efl_wref_add(old, &old_gone);
   efl_wref_add(x, &x_alive);
   ck_assert(elm_layout_content_set(old, "element1", x));
   ck_assert(elm_layout_content_set(ly, "element1", old));

   ck_assert(elm_layout_content_set(ly, "element1", x));
   ck_assert_ptr_eq(elm_layout_content_get(ly, "element1"), x);
   ck_assert_ptr_ne(x_alive, NULL);
   ck_assert(efl_alive_get(x));
   ck_assert_ptr_eq(old_gone, NULL);
   ck_assert_ptr_eq(efl_parent_get(x), ly);

   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(elm_layout_test_sizing)
{
   Evas_Object *win, *ly, *rect;
   int w, h;

   win = win_add(NULL, "layout", ELM_WIN_BASIC);
   evas_object_show(win);

   rect = evas_object_rectangle_add(evas_object_evas_get(win));

   ly = elm_button_add(win);
   elm_object_text_set(ly, "test");
   elm_object_content_set(ly, rect);
   evas_object_show(ly);

   /* verify that the button calc is the size of the text */
   evas_object_smart_need_recalculate_set(ly, 1);
   evas_object_smart_calculate(ly);
   evas_object_size_hint_min_get(ly, &w, &h);
   ck_assert_int_lt(w, 100);
   ck_assert_int_gt(w, 0);
   ck_assert_int_lt(h, 100);
   ck_assert_int_gt(h, 0);

   /* verify that the button calc is the size of the text + minsize of rect */
   evas_object_size_hint_min_set(rect, 100, 100);
   evas_object_smart_need_recalculate_set(ly, 1);
   evas_object_smart_calculate(ly);
   evas_object_size_hint_min_get(ly, &w, &h);
   ck_assert_int_ge(w, 100);
   ck_assert_int_ge(h, 100);

   /* verify that the button calc is once again the size of the text */
   evas_object_size_hint_min_set(rect, 0, 0);
   evas_object_smart_need_recalculate_set(ly, 1);
   evas_object_smart_calculate(ly);
   evas_object_size_hint_min_get(ly, &w, &h);
   ck_assert_int_lt(w, 100);
   ck_assert_int_gt(w, 0);
   ck_assert_int_lt(h, 100);
   ck_assert_int_gt(h, 0);
}
EFL_END_TEST

EFL_START_TEST(elm_layout_test_theme_changed_callback)
{
   Evas_Object *win, *ly;
   int called = 0;

   win = win_add(NULL, "layout", ELM_WIN_BASIC);
   evas_object_show(win);

   ly = elm_button_add(win);
   evas_object_smart_callback_add(ly, "theme,changed", event_callback_single_call_int_data, &called);
   evas_object_show(ly);
   elm_object_style_set(ly, "anchor");
   ck_assert_int_eq(called, 1);
}
EFL_END_TEST

/* A style change sets the edje group again, and edje replays its own record
 * of every pack, which names the first cell. A child must stay at the cell
 * its hint names, whether it moved with the hint or with a cell setter. */
EFL_START_TEST(elm_layout_test_table_hint_cell_style_change)
{
   Evas_Object *win, *layout, *a, *b;
   char buf[PATH_MAX];
   int c, r, cs, rs;

   snprintf(buf, sizeof(buf), "%s/objects/test.edj", ELM_TEST_DATA_DIR);
   elm_theme_extension_add(NULL, buf);

   win = win_add(NULL, "layout", ELM_WIN_BASIC);
   layout = elm_layout_add(win);
   ck_assert(elm_layout_theme_set(layout, "table_test", "base", "default"));
   a = elm_button_add(win);
   b = elm_button_add(win);

   efl_gfx_hint_cell_set(a, 1, 1, 1, 1);
   ck_assert(efl_pack(efl_part(layout, "table"), a));
   efl_gfx_hint_cell_set(a, 4, 3, 2, 2);

   efl_gfx_hint_cell_set(b, 0, 0, 1, 1);
   ck_assert(efl_pack(efl_part(layout, "table"), b));
   efl_pack_table_cell_column_set(efl_part(layout, "table"), b, 6, 1);

   ck_assert(elm_layout_theme_set(layout, "table_test", "base", "other"));

   ck_assert(efl_pack_table_cell_column_get(efl_part(layout, "table"), a, &c, &cs));
   ck_assert(efl_pack_table_cell_row_get(efl_part(layout, "table"), a, &r, &rs));
   ck_assert_int_eq(c, 4);
   ck_assert_int_eq(cs, 2);
   ck_assert_int_eq(r, 3);
   ck_assert_int_eq(rs, 2);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(layout, "table"), 1, 1), NULL);

   ck_assert(efl_pack_table_cell_column_get(efl_part(layout, "table"), b, &c, &cs));
   ck_assert(efl_pack_table_cell_row_get(efl_part(layout, "table"), b, &r, &rs));
   ck_assert_int_eq(c, 6);
   ck_assert_int_eq(r, 0);
   ck_assert_ptr_eq(efl_pack_table_content_get(efl_part(layout, "table"), 0, 0), NULL);

   elm_theme_extension_del(NULL, buf);
}
EFL_END_TEST

void elm_test_layout(TCase *tc)
{
   tcase_add_test(tc, elm_layout_test_legacy_type_check);
   tcase_add_test(tc, elm_atspi_role_get);
   tcase_add_test(tc, elm_layout_test_swallows);
   tcase_add_test(tc, elm_layout_test_swallow_replaced_by_its_box_child);
   tcase_add_test(tc, elm_layout_test_swallow_replaced_by_its_box_child_layout_parent);
   tcase_add_test(tc, elm_layout_test_swallow_replaced_by_its_table_child);
   tcase_add_test(tc, elm_layout_test_swallow_replaced_by_its_grid_child);
   tcase_add_test(tc, elm_layout_test_swallow_replaced_by_its_nested_layout_child);
   tcase_add_test(tc, elm_layout_test_orientation_mode);
   tcase_add_test(tc, elm_layout_test_sizing);
   tcase_add_test(tc, elm_layout_test_theme_changed_callback);
   tcase_add_test(tc, elm_layout_test_table_hint_cell_style_change);
}
