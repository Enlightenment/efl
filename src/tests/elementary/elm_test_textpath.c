#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <math.h>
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

/* A path given to an elm_textpath moves by half of what its size changes. */
EFL_START_TEST(elm_textpath_resize_shifts_path)
{
   const Evas_Map *map;
   int x, y, z;

   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_line_to(textpath, 290, 50);
   efl_gfx_path_commit(textpath);
   evas_object_resize(textpath, 400, 400);
   force_render(win);

   map = evas_object_map_get(_text_object_get());
   ck_assert_ptr_ne(map, NULL);
   evas_map_point_coord_get(map, 0, &x, &y, &z);
   ck_assert_int_eq(x, 60);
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

EFL_START_TEST(elm_textpath_slice_number_below_one)
{
   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   elm_textpath_slice_number_set(textpath, 24);

   EXPECT_ERROR_START;
   elm_textpath_slice_number_set(textpath, 0);
   elm_textpath_slice_number_set(textpath, -5);
   EXPECT_ERROR_END;
   ck_assert_int_eq(elm_textpath_slice_number_get(textpath), 24);
   ck_assert_int_gt(_text_first_x_get(), 200);
}
EFL_END_TEST

EFL_START_TEST(elm_textpath_circle_radius_above_zero)
{
   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CW);

   EXPECT_ERROR_START;
   elm_textpath_circular_set(textpath, 0, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   elm_textpath_circular_set(textpath, -20, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
   elm_textpath_circle_set(textpath, 150, 150, -20, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
#pragma GCC diagnostic pop
   EXPECT_ERROR_END;
   ck_assert_int_gt(_text_first_x_get(), 200);
}
EFL_END_TEST

EFL_START_TEST(elm_textpath_slice_number_maximum)
{
   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   elm_textpath_slice_number_set(textpath, 24);

   EXPECT_ERROR_START;
   elm_textpath_slice_number_set(textpath, 30000000);
   EXPECT_ERROR_END;
   ck_assert_int_eq(elm_textpath_slice_number_get(textpath), 24);
   ck_assert_int_gt(_text_first_x_get(), 200);
}
EFL_END_TEST

/* Without a text, a centered direction starts and ends on one point. */
EFL_START_TEST(elm_textpath_centered_circle_before_text)
{
   Evas_Object *empty = elm_textpath_add(win);

   evas_object_resize(empty, 200, 213);
   evas_object_show(empty);
   elm_textpath_circular_set(empty, 40, 0, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
   elm_textpath_circular_set(empty, 40, 0, EFL_UI_TEXTPATH_DIRECTION_CCW_CENTER);
   elm_object_text_set(empty, TEXT);
   force_render(win);
}
EFL_END_TEST

/* The inset of a circle is no part of the path elm_textpath reads back ... */
EFL_START_TEST(elm_textpath_circle_path_without_inset)
{
   Eina_Slice commands = { 0 }, points = { 0 };
   const double *p;
   int h;

   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   evas_object_geometry_get(_text_object_get(), NULL, NULL, NULL, &h);
   efl_gfx_path_get(textpath, &commands, &points);
   p = points.mem;
   ck_assert_ptr_ne(p, NULL);
   ck_assert(fabs(p[0] - (((300 - h) * 0.5) + 80)) <= 0.5);
   ck_assert(fabs(p[1] - ((300 - h) * 0.5)) <= 0.5);
}
EFL_END_TEST

/* ... it is added to whatever path is read after circular_set(). */
EFL_START_TEST(elm_textpath_path_after_circle_is_inset)
{
   const Evas_Map *map;
   int h, x0, y0, x3, y3, z;

   elm_textpath_circular_set(textpath, 80, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   efl_gfx_path_reset(textpath);
   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_cubic_to(textpath, 290, 50, 100, 50, 200, 50);
   efl_gfx_path_commit(textpath);
   force_render(win);
   evas_object_geometry_get(_text_object_get(), NULL, NULL, NULL, &h);
   map = evas_object_map_get(_text_object_get());
   ck_assert_ptr_ne(map, NULL);
   evas_map_point_coord_get(map, 0, &x0, &y0, &z);
   evas_map_point_coord_get(map, 3, &x3, &y3, &z);
   ck_assert_int_le(abs(((x0 + x3) / 2) - (10 + (h / 2))), 2);
   ck_assert_int_le(abs(((y0 + y3) / 2) - (50 + (h / 2))), 2);
}
EFL_END_TEST

/* Nor size, which leaves both ends on the center of the circle. */
EFL_START_TEST(elm_textpath_centered_circle_unsized)
{
   Evas_Object *empty = elm_textpath_add(win);

   elm_textpath_circular_set(empty, 40, 0, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
   elm_textpath_circular_set(empty, 40, 0, EFL_UI_TEXTPATH_DIRECTION_CCW_CENTER);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
   elm_textpath_circle_set(empty, 0, 0, 40, 0, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
#pragma GCC diagnostic pop
   force_render(win);
}
EFL_END_TEST

static void
_map_copy(int *coords, int count)
{
   const Evas_Map *map;
   int i, z;

   force_render(win);
   map = evas_object_map_get(_text_object_get());
   ck_assert_ptr_ne(map, NULL);
   ck_assert_int_ge(evas_map_count_get(map), count);
   for (i = 0; i < count; i++)
     evas_map_point_coord_get(map, i, &coords[i * 2], &coords[(i * 2) + 1], &z);
}

/* The circle from 89 degrees begins with a piece under a pixel, up to 90, after
 * which it is the circle from 90 degrees. */
EFL_START_TEST(elm_textpath_circle_piece_under_a_pixel)
{
   int from_90[40 * 2], from_89[40 * 2];
   int i;

   elm_textpath_circular_set(textpath, 40, 90, EFL_UI_TEXTPATH_DIRECTION_CW);
   _map_copy(from_90, 40);
   elm_textpath_circular_set(textpath, 40, 89, EFL_UI_TEXTPATH_DIRECTION_CW);
   _map_copy(from_89, 40);
   for (i = 0; i < 40 * 2; i++)
     ck_assert_int_eq(from_89[i], from_90[i]);
}
EFL_END_TEST

/* The circle of a centered direction starts half the angle of the text before
 * the start angle, also when a line has replaced it. */
EFL_START_TEST(elm_textpath_centered_start_from_line)
{
   Eina_Slice commands = { 0 }, points = { 0 };
   const double *p;
   double center, x, y, angle;
   int w, h;

   elm_textpath_circular_set(textpath, 60, 20, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
   efl_gfx_path_reset(textpath);
   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_line_to(textpath, 290, 50);
   efl_gfx_path_commit(textpath);
   elm_object_text_set(textpath, "changed");
   evas_object_geometry_get(_text_object_get(), NULL, NULL, &w, &h);
   ck_assert_int_lt(w, 140);

   /* the line is read half a text height in, the center of the circle is not */
   center = (300 - h) * 0.5;
   x = 10 + (h / 2) - center;
   y = 50 + (h / 2) - center;
   angle = (20 * M_PI / 180) + (fabs(atan2(y, x + w) - atan2(y, x)) / 2);

   efl_gfx_path_get(textpath, &commands, &points);
   p = points.mem;
   ck_assert_ptr_ne(p, NULL);
   ck_assert(fabs(p[0] - (center + (60 * cos(angle)))) <= 0.5);
   ck_assert(fabs(p[1] - (center - (60 * sin(angle)))) <= 0.5);
}
EFL_END_TEST

void elm_test_textpath(TCase *tc)
{
   tcase_add_checked_fixture(tc, textpath_setup, NULL);
   tcase_add_test(tc, elm_textpath_redraws_new_circle);
   tcase_add_test(tc, elm_textpath_ellipsis_before_path);
   tcase_add_test(tc, elm_textpath_circle_path_without_inset);
   tcase_add_test(tc, elm_textpath_path_after_circle_is_inset);
   tcase_add_test(tc, elm_textpath_circle_piece_under_a_pixel);
   tcase_add_test(tc, elm_textpath_slice_number_below_one);
   tcase_add_test(tc, elm_textpath_circle_radius_above_zero);
   tcase_add_test(tc, elm_textpath_slice_number_maximum);
   tcase_add_test(tc, elm_textpath_centered_circle_before_text);
   tcase_add_test(tc, elm_textpath_centered_circle_unsized);
   tcase_add_test(tc, elm_textpath_centered_start_from_line);
   tcase_add_test(tc, elm_textpath_circular_direction);
   tcase_add_test(tc, elm_textpath_part_text_is_markup);
   tcase_add_test(tc, elm_textpath_resize_shifts_path);
}
