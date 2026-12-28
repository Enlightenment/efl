#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_UI_L10N_PROTECTED

#include <math.h>
#include <Efl_Ui.h>
#include <Elementary.h>
#include "efl_ui_suite.h"

#define TEXT "around the bend"
#define RADIUS 80

static Eo *win, *textpath;

static void
textpath_setup(void)
{
   win = win_add(NULL, "textpath", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(500, 500));

   textpath = efl_add(EFL_UI_TEXTPATH_CLASS, win);
   efl_gfx_entity_size_set(textpath, EINA_SIZE2D(300, 300));
}

/* The widget draws its text with an edje object of its own, bent by a map. */
static Evas_Object *
_text_object_get(void)
{
   Eina_List *members = evas_object_smart_members_get(textpath);
   Evas_Object *member, *found = NULL;

   EINA_LIST_FREE(members, member)
     {
        const char *text;

        if (found || !eina_streq(evas_object_type_get(member), "edje")) continue;
        text = edje_object_part_text_get(member, "efl.text");
        if (text && text[0]) found = member;
     }
   ck_assert_ptr_ne(found, NULL);
   return found;
}

static int
_text_width_get(void)
{
   return efl_gfx_entity_size_get(_text_object_get()).w;
}

static Eina_Position2D
_map_edge_middle(const Evas_Map *map, int top, int bottom)
{
   int x1, y1, x2, y2, z;

   evas_map_point_coord_get(map, top, &x1, &y1, &z);
   evas_map_point_coord_get(map, bottom, &x2, &y2, &z);
   return EINA_POSITION2D((x1 + x2) / 2, (y1 + y2) / 2);
}

/* Where the drawn text begins and ends on its path, in canvas coordinates. */
static void
_text_ends_get(Eina_Position2D *first, Eina_Position2D *last)
{
   Evas_Object *text;
   const Evas_Map *map;
   double u, max_u = 0;
   int i;

   force_render(win);
   text = _text_object_get();
   ck_assert(evas_object_map_enable_get(text));
   map = evas_object_map_get(text);
   ck_assert_ptr_ne(map, NULL);

   *first = _map_edge_middle(map, 0, 3);
   *last = *first;
   for (i = 0; i < evas_map_count_get(map); i += 4)
     {
        evas_map_point_image_uv_get(map, i + 1, &u, NULL);
        if (u > max_u)
          {
             max_u = u;
             *last = _map_edge_middle(map, i + 1, i + 2);
          }
     }
}

static void
_assert_near(Eina_Position2D pos, int x, int y)
{
   ck_assert_int_le(abs(pos.x - x), 2);
   ck_assert_int_le(abs(pos.y - y), 2);
}

/* Nothing else on the canvas changes between these renders. */
EFL_START_TEST(textpath_redraws_new_circle)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 + RADIUS, 150);

   efl_ui_textpath_circular_set(textpath, RADIUS, 180, EFL_UI_TEXTPATH_DIRECTION_CW);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 - RADIUS, 150);
}
EFL_END_TEST

EFL_START_TEST(textpath_redraws_new_path)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_line_to(textpath, 290, 50);
   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);

   efl_gfx_path_reset(textpath);
   efl_gfx_path_append_move_to(textpath, 10, 200);
   efl_gfx_path_append_line_to(textpath, 290, 200);
   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);
   ck_assert_int_gt(first.y, 150);
}
EFL_END_TEST

EFL_START_TEST(textpath_circle_direction)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);

   /* angles grow counter-clockwise from 3 o'clock */
   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 + RADIUS, 150);
   ck_assert_int_gt(last.y, first.y + 20);

   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CCW);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 + RADIUS, 150);
   ck_assert_int_lt(last.y, first.y - 20);
}
EFL_END_TEST

/* The text is as far to one side of the start angle as to the other, on the
 * circle around cx, cy, and reads from left to right. */
static void
_assert_centered(int cx, int cy, Eina_Bool top)
{
   Eina_Position2D first, last;

   _text_ends_get(&first, &last);
   ck_assert_int_lt(first.x, cx - 20);
   ck_assert_int_gt(last.x, cx + 20);
   ck_assert_int_le(abs((first.x + last.x) - (2 * cx)), 6);
   ck_assert_int_le(abs(first.y - last.y), 4);
   ck_assert_int_le(abs((int)hypot(first.x - cx, first.y - cy) - RADIUS), 3);
   ck_assert_int_le(abs((int)hypot(last.x - cx, last.y - cy) - RADIUS), 3);
   if (top)
     ck_assert_int_lt(first.y, cy - 40);
   else
     ck_assert_int_gt(first.y, cy + 40);
}

EFL_START_TEST(textpath_circle_direction_centered)
{
   efl_text_set(textpath, TEXT);

   efl_ui_textpath_circular_set(textpath, RADIUS, 90, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
   _assert_centered(150, 150, EINA_TRUE);

   efl_ui_textpath_circular_set(textpath, RADIUS, 270, EFL_UI_TEXTPATH_DIRECTION_CCW_CENTER);
   _assert_centered(150, 150, EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(textpath_circle_follows_widget)
{
   /* the circle comes first, when there is no text to measure yet */
   efl_ui_textpath_circular_set(textpath, RADIUS, 90, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
   efl_text_set(textpath, TEXT);
   _assert_centered(150, 150, EINA_TRUE);

   efl_gfx_entity_size_set(textpath, EINA_SIZE2D(400, 400));
   _assert_centered(200, 200, EINA_TRUE);

   efl_text_set(textpath, TEXT "f");
   _assert_centered(200, 200, EINA_TRUE);

   efl_gfx_entity_position_set(textpath, EINA_POSITION2D(50, 50));
   _assert_centered(250, 250, EINA_TRUE);

   efl_text_set(textpath, TEXT);
   _assert_centered(250, 250, EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(textpath_circle_set_before_text)
{
   Eina_Position2D first, last;
   Eina_Size2D min;

   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   efl_text_set(textpath, TEXT);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 + RADIUS, 150);

   min = efl_gfx_hint_size_restricted_min_get(textpath);
   ck_assert_int_eq(min.w, (2 * RADIUS) + efl_gfx_entity_size_get(_text_object_get()).h);
   ck_assert_int_eq(min.h, min.w);
}
EFL_END_TEST

EFL_START_TEST(textpath_ellipsis_cuts_to_current_circle)
{
   int full;

   efl_text_set(textpath, TEXT);
   full = _text_width_get();

   efl_ui_textpath_ellipsis_set(textpath, EINA_TRUE);
   ck_assert_int_eq(_text_width_get(), full);

   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   ck_assert_int_eq(_text_width_get(), full);

   efl_ui_textpath_circular_set(textpath, 10, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   ck_assert_int_gt(_text_width_get(), 0);
   /* the length of the arc as its curves measure it, near 2 * pi * r */
   ck_assert_int_lt(_text_width_get(), 70);

   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   ck_assert_int_eq(_text_width_get(), full);
}
EFL_END_TEST

static void
_line_path_commit(int x1, int x2)
{
   efl_gfx_path_reset(textpath);
   efl_gfx_path_append_move_to(textpath, x1, 50);
   efl_gfx_path_append_line_to(textpath, x2, 50);
   efl_gfx_path_commit(textpath);
}

EFL_START_TEST(textpath_ellipsis_cuts_to_current_path)
{
   int full;

   efl_text_set(textpath, TEXT);
   full = _text_width_get();
   efl_ui_textpath_ellipsis_set(textpath, EINA_TRUE);

   _line_path_commit(10, 50);
   ck_assert_int_eq(_text_width_get(), 40);

   _line_path_commit(10, 290);
   ck_assert_int_eq(_text_width_get(), full);
}
EFL_END_TEST

EFL_START_TEST(textpath_path_replaces_circle)
{
   Eina_Position2D first, last;
   Eina_Size2D min;

   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
   efl_text_set(textpath, TEXT);

   _line_path_commit(10, 290);
   _text_ends_get(&first, &last);
   _assert_near(first, 10, 50);
   ck_assert_int_eq(last.y, first.y);

   min = efl_gfx_hint_size_restricted_min_get(textpath);
   ck_assert_int_eq(min.w, 0);
   ck_assert_int_eq(min.h, 0);

   efl_text_set(textpath, "other words");
   _text_ends_get(&first, &last);
   _assert_near(first, 10, 50);
   ck_assert_int_eq(last.y, first.y);
}
EFL_END_TEST

EFL_START_TEST(textpath_path_in_widget_coordinates)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_cubic_to(textpath, 100, 50, 200, 50, 290, 50);
   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);
   _assert_near(first, 10, 50);

   efl_gfx_entity_size_set(textpath, EINA_SIZE2D(400, 400));
   _text_ends_get(&first, &last);
   _assert_near(first, 10, 50);

   efl_gfx_entity_position_set(textpath, EINA_POSITION2D(50, 60));
   _text_ends_get(&first, &last);
   _assert_near(first, 60, 110);

   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);
   _assert_near(first, 60, 110);
}
EFL_END_TEST

EFL_START_TEST(textpath_slice_number_range)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   efl_ui_textpath_slice_number_set(textpath, 24);

   EXPECT_ERROR_START;
   efl_ui_textpath_slice_number_set(textpath, 0);
   efl_ui_textpath_slice_number_set(textpath, -5);
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_ui_textpath_slice_number_get(textpath), 24);

   efl_ui_textpath_slice_number_set(textpath, 1);
   ck_assert_int_eq(efl_ui_textpath_slice_number_get(textpath), 1);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 + RADIUS, 150);
}
EFL_END_TEST

EFL_START_TEST(textpath_part_names)
{
   efl_text_set(efl_part(textpath, "text"), TEXT);
   ck_assert_str_eq(efl_text_get(textpath), TEXT);
   ck_assert_str_eq(efl_text_get(efl_part(textpath, "text")), TEXT);

   ck_assert_str_ne(efl_class_name_get(efl_part(textpath, "no.such.part")),
                    "Efl.Ui.Textpath_Part");
}
EFL_END_TEST

EFL_START_TEST(textpath_part_markup)
{
   const char *markup;

   efl_text_markup_set(efl_part(textpath, "text"), "one <b>two</b>");
   ck_assert_str_eq(efl_text_get(textpath), "one two");
   markup = efl_text_markup_get(efl_part(textpath, "text"));
   ck_assert_str_eq(markup, "one <b>two</b>");

   efl_text_set(textpath, "a <b> & c\n\td");
   ck_assert_str_eq(efl_text_get(textpath), "a <b> & c\n\td");
   ck_assert_str_eq(efl_text_get(efl_part(textpath, "text")), "a <b> & c\n\td");
   markup = efl_text_markup_get(efl_part(textpath, "text"));
   ck_assert_str_eq(markup, "a &lt;b&gt; &amp; c<br/><tab/>d");

   efl_text_set(textpath, "");
   ck_assert_str_eq(efl_text_get(textpath), "");
   efl_text_set(textpath, NULL);
   ck_assert_str_eq(efl_text_get(textpath), "");
}
EFL_END_TEST

EFL_START_TEST(textpath_part_markup_is_laid_out)
{
   efl_ui_textpath_circular_set(textpath, RADIUS, 90, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
   efl_text_markup_set(efl_part(textpath, "text"), "around <b>the</b> bend");
   _assert_centered(150, 150, EINA_TRUE);
}
EFL_END_TEST

/* circular_set() needs no commit, and one does no harm */
EFL_START_TEST(textpath_commit_keeps_circle)
{
   efl_ui_textpath_circular_set(textpath, RADIUS, 90, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
   efl_gfx_path_commit(textpath);
   efl_text_set(textpath, TEXT);
   efl_gfx_path_commit(textpath);
   _assert_centered(150, 150, EINA_TRUE);

   efl_gfx_entity_size_set(textpath, EINA_SIZE2D(400, 400));
   _assert_centered(200, 200, EINA_TRUE);
   ck_assert_int_gt(efl_gfx_hint_size_restricted_min_get(textpath).w, 2 * RADIUS);
}
EFL_END_TEST

/* The circle is laid anew on a resize, but not over a path being built. */
EFL_START_TEST(textpath_resize_keeps_uncommitted_path)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   efl_gfx_path_reset(textpath);
   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_cubic_to(textpath, 290, 50, 100, 50, 200, 50);
   efl_gfx_entity_size_set(textpath, EINA_SIZE2D(400, 400));
   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);
   _assert_near(first, 10, 50);
}
EFL_END_TEST

/* The path reads back in the coordinates it is drawn in. */
EFL_START_TEST(textpath_circle_points_in_widget_coordinates)
{
   Eina_Slice commands = { 0 }, points = { 0 };
   const double *p;

   efl_gfx_entity_position_set(textpath, EINA_POSITION2D(20, 30));
   efl_text_set(textpath, TEXT);
   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   efl_gfx_path_get(textpath, &commands, &points);
   p = points.mem;
   ck_assert_ptr_ne(p, NULL);
   ck_assert(fabs(p[0] - (150 + RADIUS)) <= 1);
   ck_assert(fabs(p[1] - 150) <= 1);
}
EFL_END_TEST

/* "text" and "efl.text" are one part, with one text to translate */
EFL_START_TEST(textpath_part_translatable_text)
{
   efl_ui_l10n_text_set(textpath, "widget", NULL);
   efl_ui_l10n_text_set(efl_part(textpath, "text"), "part", NULL);
   ck_assert_str_eq(efl_ui_l10n_text_get(textpath, NULL), "part");

   efl_ui_l10n_translation_update(textpath);
   ck_assert_str_eq(efl_text_get(textpath), "part");
}
EFL_END_TEST

EFL_START_TEST(textpath_path_of_lines)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_line_to(textpath, 60, 50);
   efl_gfx_path_append_line_to(textpath, 60, 250);
   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);
   ck_assert_int_le(abs(last.x - 60), 2);
   ck_assert_int_gt(last.y, 60);
}
EFL_END_TEST

/* A curve starts where it is, whatever came before it. */
EFL_START_TEST(textpath_curve_after_line_or_move)
{
   const Evas_Map *map;
   Evas_Object *text;
   double u;
   int i, k, x, y, z;

   efl_text_set(textpath, TEXT);
   for (k = 0; k < 2; k++)
     {
        efl_gfx_path_reset(textpath);
        efl_gfx_path_append_move_to(textpath, 10, 100);
        efl_gfx_path_append_line_to(textpath, 40, 100);
        if (k) efl_gfx_path_append_move_to(textpath, 60, 100);
        efl_gfx_path_append_cubic_to(textpath, 140, 250, 90, 100, 140, 150);
        efl_gfx_path_commit(textpath);
        force_render(win);
        text = _text_object_get();
        map = evas_object_map_get(text);
        ck_assert_ptr_ne(map, NULL);
        for (i = 0; i < evas_map_count_get(map); i++)
          {
             /* the points past the end of the text are left unused */
             evas_map_point_image_uv_get(map, (i / 4 * 4) + 1, &u, NULL);
             if (u <= 0) continue;
             evas_map_point_coord_get(map, i, &x, &y, &z);
             ck_assert_int_ge(x, 5);
             ck_assert_int_ge(y, 80);
          }
     }
}
EFL_END_TEST

/* The side which closes a path is as much of it as the others. */
EFL_START_TEST(textpath_closed_path)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_gfx_path_append_move_to(textpath, 100, 100);
   efl_gfx_path_append_line_to(textpath, 130, 100);
   efl_gfx_path_append_line_to(textpath, 130, 130);
   efl_gfx_path_append_close(textpath);
   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);
   ck_assert_int_lt(last.x, 126);
   ck_assert_int_le(abs(last.x - last.y), 3);
}
EFL_END_TEST

EFL_START_TEST(textpath_circle_radius_above_zero)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);

   EXPECT_ERROR_START;
   efl_ui_textpath_circular_set(textpath, 0, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   efl_ui_textpath_circular_set(textpath, -20, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   EXPECT_ERROR_END;
   ck_assert_int_gt(efl_gfx_hint_size_restricted_min_get(textpath).w, 2 * RADIUS);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 + RADIUS, 150);
}
EFL_END_TEST

EFL_START_TEST(textpath_slice_number_maximum)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
   efl_ui_textpath_circular_set(textpath, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW);
   efl_ui_textpath_slice_number_set(textpath, 10000);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 + RADIUS, 150);

   EXPECT_ERROR_START;
   efl_ui_textpath_slice_number_set(textpath, 10001);
   efl_ui_textpath_slice_number_set(textpath, 30000000);
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_ui_textpath_slice_number_get(textpath), 10000);
   _text_ends_get(&first, &last);
   _assert_near(first, 150 + RADIUS, 150);
}
EFL_END_TEST

/* The same for the circle of elm_textpath_circle_set() and its centered
 * directions, which a new text starts elsewhere. */
EFL_START_TEST(textpath_placed_circle_keeps_uncommitted_path)
{
   Eina_Position2D first, last;

   efl_text_set(textpath, TEXT);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
   elm_textpath_circle_set(textpath, 150, 150, RADIUS, 0,
                           EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
#pragma GCC diagnostic pop
   efl_gfx_path_reset(textpath);
   efl_gfx_path_append_move_to(textpath, 10, 50);
   efl_gfx_path_append_cubic_to(textpath, 290, 50, 100, 50, 200, 50);
   efl_text_set(textpath, "around");
   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);
   _assert_near(first, 10, 50);
}
EFL_END_TEST

/* Points made of no direction are far outside of anything. */
static void
_assert_map_within_widget(void)
{
   const Evas_Map *map;
   int i, x, y, z;

   force_render(win);
   map = evas_object_map_get(_text_object_get());
   ck_assert_ptr_ne(map, NULL);
   for (i = 0; i < evas_map_count_get(map); i++)
     {
        evas_map_point_coord_get(map, i, &x, &y, &z);
        ck_assert_int_ge(x, 0);
        ck_assert_int_le(x, 300);
        ck_assert_int_ge(y, 0);
        ck_assert_int_le(y, 300);
     }
}

EFL_START_TEST(textpath_curve_under_a_pixel)
{
   int k;

   efl_text_set(textpath, TEXT);
   for (k = 0; k < 2; k++)
     {
        efl_gfx_path_reset(textpath);
        efl_gfx_path_append_move_to(textpath, 10, 100);
        if (k)
          {
             efl_gfx_path_append_line_to(textpath, 40, 100);
          }
        else
          {
             efl_gfx_path_append_move_to(textpath, 40, 100);
          }
        efl_gfx_path_append_cubic_to(textpath, 40.3, 100, 40.1, 100, 40.2, 100);
        efl_gfx_path_append_cubic_to(textpath, 140, 250, 90, 100, 140, 150);
        efl_gfx_path_commit(textpath);
        _assert_map_within_widget();
     }
}
EFL_END_TEST

EFL_START_TEST(textpath_closed_where_it_started)
{
   efl_text_set(textpath, TEXT);
   efl_gfx_path_append_move_to(textpath, 100, 100);
   efl_gfx_path_append_line_to(textpath, 120, 100);
   efl_gfx_path_append_line_to(textpath, 120, 120);
   efl_gfx_path_append_line_to(textpath, 100, 100);
   efl_gfx_path_append_close(textpath);
   efl_gfx_path_commit(textpath);
   _assert_map_within_widget();
}
EFL_END_TEST

/* A path of nothing but steps under a pixel is followed all the same. */
EFL_START_TEST(textpath_lines_under_a_pixel)
{
   Eina_Position2D first, last;
   int i;

   efl_text_set(textpath, TEXT);
   efl_gfx_path_append_move_to(textpath, 100, 50);
   for (i = 1; i <= 300; i++)
     efl_gfx_path_append_line_to(textpath, 100, 50 + (i * 0.5));
   efl_gfx_path_commit(textpath);
   _text_ends_get(&first, &last);
   ck_assert_int_le(abs(last.x - 100), 2);
   ck_assert_int_gt(last.y, 100);
}
EFL_END_TEST

EFL_START_TEST(textpath_placed_circle_before_text)
{
   Eo *empty = efl_add(EFL_UI_TEXTPATH_CLASS, win);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
   elm_textpath_circle_set(empty, 0, 0, RADIUS, 0, EFL_UI_TEXTPATH_DIRECTION_CW_CENTER);
#pragma GCC diagnostic pop
   force_render(win);
}
EFL_END_TEST

/* Steps of less than two pixels, whose lengths lose much of one when cut to
 * whole pixels. */
EFL_START_TEST(textpath_short_lines_without_gaps)
{
   const Evas_Map *map;
   double u;
   int i, x, y, z, end_x = 0, quads = 0;

   efl_text_set(textpath, TEXT);
   efl_gfx_path_append_move_to(textpath, 20, 100);
   for (i = 1; i <= 70; i++)
     efl_gfx_path_append_line_to(textpath, 20 + (i * 0.9), 100);
   efl_gfx_path_commit(textpath);
   force_render(win);
   map = evas_object_map_get(_text_object_get());
   ck_assert_ptr_ne(map, NULL);
   for (i = 0; i < evas_map_count_get(map); i += 4)
     {
        evas_map_point_image_uv_get(map, i + 1, &u, NULL);
        if (u <= 0) continue;
        evas_map_point_coord_get(map, i, &x, &y, &z);
        if (quads) ck_assert_int_eq(x, end_x);
        evas_map_point_coord_get(map, i + 1, &end_x, &y, &z);
        quads++;
     }
   ck_assert_int_gt(quads, 10);

   /* and the path is as long as they are, for the ellipsis to fill */
   efl_ui_textpath_ellipsis_set(textpath, EINA_TRUE);
   ck_assert_int_ge(_text_width_get(), 62);
}
EFL_END_TEST

void efl_ui_test_textpath(TCase *tc)
{
   tcase_add_checked_fixture(tc, fail_on_errors_setup, fail_on_errors_teardown);
   tcase_add_checked_fixture(tc, textpath_setup, NULL);
   tcase_add_test(tc, textpath_circle_direction);
   tcase_add_test(tc, textpath_circle_direction_centered);
   tcase_add_test(tc, textpath_circle_follows_widget);
   tcase_add_test(tc, textpath_circle_set_before_text);
   tcase_add_test(tc, textpath_placed_circle_before_text);
   tcase_add_test(tc, textpath_ellipsis_cuts_to_current_circle);
   tcase_add_test(tc, textpath_ellipsis_cuts_to_current_path);
   tcase_add_test(tc, textpath_path_replaces_circle);
   tcase_add_test(tc, textpath_commit_keeps_circle);
   tcase_add_test(tc, textpath_resize_keeps_uncommitted_path);
   tcase_add_test(tc, textpath_placed_circle_keeps_uncommitted_path);
   tcase_add_test(tc, textpath_path_in_widget_coordinates);
   tcase_add_test(tc, textpath_circle_points_in_widget_coordinates);
   tcase_add_test(tc, textpath_slice_number_range);
   tcase_add_test(tc, textpath_path_of_lines);
   tcase_add_test(tc, textpath_curve_after_line_or_move);
   tcase_add_test(tc, textpath_curve_under_a_pixel);
   tcase_add_test(tc, textpath_closed_path);
   tcase_add_test(tc, textpath_closed_where_it_started);
   tcase_add_test(tc, textpath_lines_under_a_pixel);
   tcase_add_test(tc, textpath_short_lines_without_gaps);
   tcase_add_test(tc, textpath_circle_radius_above_zero);
   tcase_add_test(tc, textpath_slice_number_maximum);
   tcase_add_test(tc, textpath_part_names);
   tcase_add_test(tc, textpath_part_translatable_text);
   tcase_add_test(tc, textpath_part_markup);
   tcase_add_test(tc, textpath_part_markup_is_laid_out);
   tcase_add_test(tc, textpath_redraws_new_circle);
   tcase_add_test(tc, textpath_redraws_new_path);
}
