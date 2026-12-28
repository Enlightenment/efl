#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Elementary.h>
#include "elm_suite.h"

#define TEXT "around the bend"

/* elm_textpath keeps the geometry of EFL 1.29, which its applications may have
 * made up for, and gets the fixes that only make it draw what it was asked. */

static Evas_Object *win, *textpath;

static void
_textpath_add(void)
{
   textpath = elm_textpath_add(win);
   evas_object_resize(textpath, 300, 300);
   evas_object_show(textpath);
   elm_object_part_text_set(textpath, "elm.text", TEXT);
}

static Evas_Object *
_text_object_get(void)
{
   Eina_List *members = evas_object_smart_members_get(textpath);
   Evas_Object *member, *found = NULL;

   EINA_LIST_FREE(members, member)
     {
        const char *text;

        if (found || !eina_streq(evas_object_type_get(member), "edje")) continue;
        text = edje_object_part_text_get(member, "elm.text");
        if (text && text[0]) found = member;
     }
   ck_assert_ptr_ne(found, NULL);
   return found;
}

static void
textpath_setup(void)
{
   win = win_add(NULL, "textpath", ELM_WIN_BASIC);
   evas_object_resize(win, 500, 500);
   _textpath_add();
}

static int
_text_first_x_get(void)
{
   const Evas_Map *map;
   int x, y, z;

   force_render(win);
   map = evas_object_map_get(_text_object_get());
   ck_assert_ptr_ne(map, NULL);
   evas_map_point_coord_get(map, 0, &x, &y, &z);
   return x;
}

/* How far down the drawn text goes from where it starts: positive on the
 * right of a circle when the text runs clockwise. */
static int
_text_drop_get(void)
{
   const Evas_Map *map;
   double u, max_u = 0;
   int i, x, y, z, first_y, last_y;

   force_render(win);
   map = evas_object_map_get(_text_object_get());
   ck_assert_ptr_ne(map, NULL);

   evas_map_point_coord_get(map, 0, &x, &first_y, &z);
   last_y = first_y;
   for (i = 0; i < evas_map_count_get(map); i += 4)
     {
        evas_map_point_image_uv_get(map, i + 1, &u, NULL);
        if (u > max_u)
          {
             max_u = u;
             evas_map_point_coord_get(map, i + 1, &x, &y, &z);
             last_y = y;
          }
     }
   return last_y - first_y;
}

EFL_START_TEST(elm_textpath_circular_direction)
{
   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   ck_assert_int_lt(_text_drop_get(), -20);

   /* a textpath of its own, so that this also holds against EFL 1.29 */
   evas_object_del(textpath);
   _textpath_add();
   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CCW);
   ck_assert_int_gt(_text_drop_get(), 20);
}
EFL_END_TEST

EFL_START_TEST(elm_textpath_part_text_is_markup)
{
   elm_object_part_text_set(textpath, "elm.text", "one <b>two</b>");
   ck_assert_str_eq(elm_object_part_text_get(textpath, "elm.text"), "one <b>two</b>");
}
EFL_END_TEST

/* Nothing else on the canvas changes between these renders. */
EFL_START_TEST(elm_textpath_redraws_new_circle)
{
   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   ck_assert_int_gt(_text_first_x_get(), 200);

   elm_textpath_circular_set(textpath, 80, 180, EFL_UI_TEXTPATH_DIRECTION_CW);
   ck_assert_int_lt(_text_first_x_get(), 100);
}
EFL_END_TEST

static int
_text_width_get(void)
{
   int w;

   evas_object_geometry_get(_text_object_get(), NULL, NULL, &w, NULL);
   return w;
}

EFL_START_TEST(elm_textpath_ellipsis_before_path)
{
   int full = _text_width_get();

   elm_textpath_ellipsis_set(textpath, EINA_TRUE);
   ck_assert_int_eq(_text_width_get(), full);

   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   ck_assert_int_eq(_text_width_get(), full);

   elm_textpath_circular_set(textpath, 10, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   ck_assert_int_gt(_text_width_get(), 0);
   ck_assert_int_lt(_text_width_get(), 70);

   efl_gfx_path_reset(textpath);
   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_line_to(textpath, 50, 50);
   efl_gfx_path_commit(textpath);
   ck_assert_int_eq(_text_width_get(), 40);
}
EFL_END_TEST

void elm_test_textpath(TCase *tc)
{
   tcase_add_checked_fixture(tc, textpath_setup, NULL);
   tcase_add_test(tc, elm_textpath_redraws_new_circle);
   tcase_add_test(tc, elm_textpath_ellipsis_before_path);
   tcase_add_test(tc, elm_textpath_circular_direction);
   tcase_add_test(tc, elm_textpath_part_text_is_markup);
}
