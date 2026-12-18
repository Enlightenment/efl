#define EFL_NOLEGACY_API_SUPPORT
#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include "efl_ui_suite.h"

/* Efl.Ui.Border: four edge areas around a center. The children are empty
 * boxes, which are themeless and so have no minimum size but the one set
 * here. The border is laid out by calling its group_calculate directly, as
 * the box and table tests do, so no test waits on the main loop. */

#define RECT_EQ(_o, _x, _y, _w, _h) \
   do { \
      Eina_Rect _g = efl_gfx_entity_geometry_get(_o); \
      ck_assert_msg(_g.x == (_x) && _g.y == (_y) && _g.w == (_w) && _g.h == (_h), \
                    "%s is (%d, %d, %d, %d), expected (%d, %d, %d, %d)", #_o, \
                    _g.x, _g.y, _g.w, _g.h, (int)(_x), (int)(_y), (int)(_w), (int)(_h)); \
   } while (0)

static Eo *
_child(Eo *parent, int w, int h)
{
   Eo *c = efl_add(EFL_UI_BOX_CLASS, parent);

   efl_gfx_hint_size_min_set(c, EINA_SIZE2D(w, h));
   return c;
}

static Eo *
_part(Eo *border, const char *name)
{
   return efl_part(border, name);
}

static void
_layout(Eo *border, int x, int y, int w, int h)
{
   efl_gfx_entity_geometry_set(border, EINA_RECT(x, y, w, h));
   efl_canvas_group_calculate(border);
}

typedef struct { int count; Eo *last; } Changed;

static void
_changed_cb(void *data, const Efl_Event *ev)
{
   Changed *c = data;

   c->count++;
   c->last = ev->info;
}

typedef struct
{
   Eo *win, *border, *top, *bottom, *start, *end, *center;
} Frame;

/* top 50x30, bottom 50x20, start 60x10, end 40x10, center 10x10 */
static Frame
_frame(void)
{
   Frame f;

   f.win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   f.border = efl_add(EFL_UI_BORDER_CLASS, f.win);
   ck_assert(f.border != NULL);
   f.top = _child(f.win, 50, 30);
   f.bottom = _child(f.win, 50, 20);
   f.start = _child(f.win, 60, 10);
   f.end = _child(f.win, 40, 10);
   f.center = _child(f.win, 10, 10);
   ck_assert(efl_content_set(_part(f.border, "top"), f.top));
   ck_assert(efl_content_set(_part(f.border, "bottom"), f.bottom));
   ck_assert(efl_content_set(_part(f.border, "start"), f.start));
   ck_assert(efl_content_set(_part(f.border, "end"), f.end));
   ck_assert(efl_content_set(f.border, f.center));
   return f;
}

EFL_START_TEST(efl_ui_border_test_all_five)
{
   Frame f = _frame();

   _layout(f.border, 10, 20, 400, 300);

   RECT_EQ(f.top, 10, 20, 400, 30);
   RECT_EQ(f.bottom, 10, 300, 400, 20);
   RECT_EQ(f.start, 10, 50, 60, 250);
   RECT_EQ(f.end, 370, 50, 40, 250);
   RECT_EQ(f.center, 70, 50, 300, 250);

   ck_assert_ptr_eq(efl_content_get(f.border), f.center);
   ck_assert_ptr_eq(efl_content_get(_part(f.border, "top")), f.top);
   ck_assert_ptr_eq(efl_content_get(_part(f.border, "end")), f.end);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_empty_areas_take_no_room)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Eo *center = _child(border, 10, 10), *bottom = _child(border, 50, 20);
   Eo *end = _child(border, 40, 10);

   /* only a center */
   efl_content_set(border, center);
   _layout(border, 0, 0, 200, 100);
   RECT_EQ(center, 0, 0, 200, 100);

   /* a bottom bar and an end bar: nothing above, nothing before */
   efl_content_set(_part(border, "bottom"), bottom);
   efl_content_set(_part(border, "end"), end);
   _layout(border, 0, 0, 200, 100);
   RECT_EQ(bottom, 0, 80, 200, 20);
   RECT_EQ(end, 160, 0, 40, 80);
   RECT_EQ(center, 0, 0, 160, 80);

   /* no center: the edges keep their own sizes, the middle is left empty */
   efl_content_unset(border);
   _layout(border, 0, 0, 200, 100);
   RECT_EQ(end, 160, 0, 40, 80);
   ck_assert_ptr_eq(efl_content_get(border), NULL);
   efl_del(center);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_start_end_follow_mirroring)
{
   Frame f = _frame();

   _layout(f.border, 0, 0, 400, 300);
   RECT_EQ(f.start, 0, 30, 60, 250);
   RECT_EQ(f.end, 360, 30, 40, 250);
   RECT_EQ(f.center, 60, 30, 300, 250);

   efl_ui_mirrored_automatic_set(f.border, EINA_FALSE);
   efl_ui_mirrored_set(f.border, EINA_TRUE);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.start, 340, 30, 60, 250);
   RECT_EQ(f.end, 0, 30, 40, 250);
   RECT_EQ(f.center, 40, 30, 300, 250);
   /* top and bottom do not care */
   RECT_EQ(f.top, 0, 0, 400, 30);
   RECT_EQ(f.bottom, 0, 280, 400, 20);

   efl_ui_mirrored_set(f.border, EINA_FALSE);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.start, 0, 30, 60, 250);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_minimum_size)
{
   Frame f = _frame();
   Eina_Size2D min;

   _layout(f.border, 0, 0, 400, 300);
   /* width: max(50, 50, 60 + 10 + 40); height: 30 + max(10, 10, 10) + 20 */
   min = efl_gfx_hint_size_combined_min_get(f.border);
   ck_assert_int_eq(min.w, 110);
   ck_assert_int_eq(min.h, 60);

   /* a tall start bar, and a wide top bar */
   efl_gfx_hint_size_min_set(f.start, EINA_SIZE2D(60, 100));
   efl_gfx_hint_size_min_set(f.top, EINA_SIZE2D(300, 30));
   efl_canvas_group_calculate(f.border);
   min = efl_gfx_hint_size_combined_min_get(f.border);
   ck_assert_int_eq(min.w, 300);
   ck_assert_int_eq(min.h, 30 + 100 + 20);

   /* margins of the children, and of the border, count; here the center is
      what decides the height, and the top bar the width */
   efl_gfx_hint_size_min_set(f.center, EINA_SIZE2D(10, 200));
   efl_gfx_hint_margin_set(f.center, 4, 6, 1, 2);
   efl_gfx_hint_margin_set(f.border, 10, 10, 5, 5);
   efl_canvas_group_calculate(f.border);
   min = efl_gfx_hint_size_combined_min_get(f.border);
   ck_assert_int_eq(min.w, 300 + 20);
   ck_assert_int_eq(min.h, 30 + (200 + 3) + 20 + 10);

   /* and when the center decides the width as well */
   efl_gfx_hint_size_min_set(f.center, EINA_SIZE2D(400, 200));
   efl_canvas_group_calculate(f.border);
   min = efl_gfx_hint_size_combined_min_get(f.border);
   ck_assert_int_eq(min.w, 60 + (400 + 10) + 40 + 20);

   /* an empty border needs nothing */
   efl_del(f.top);
   efl_del(f.bottom);
   efl_del(f.start);
   efl_del(f.end);
   efl_del(f.center);
   efl_canvas_group_calculate(f.border);
   min = efl_gfx_hint_size_combined_min_get(f.border);
   ck_assert_int_eq(min.w, 20);
   ck_assert_int_eq(min.h, 10);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_align_fill_max_margin_in_area)
{
   Frame f = _frame();

   /* the start child does not fill, and sits at the bottom of its area */
   efl_gfx_hint_fill_set(f.start, EINA_FALSE, EINA_FALSE);
   efl_gfx_hint_align_set(f.start, 0.0, 1.0);
   /* the end child fills only the width, centered in the height */
   efl_gfx_hint_fill_set(f.end, EINA_TRUE, EINA_FALSE);
   efl_gfx_hint_align_set(f.end, 0.5, 0.5);
   /* the center child fills but is held to a maximum width, in the middle */
   efl_gfx_hint_size_max_set(f.center, EINA_SIZE2D(100, -1));
   efl_gfx_hint_align_set(f.center, 0.5, 0.5);
   efl_gfx_hint_fill_set(f.center, EINA_TRUE, EINA_TRUE);
   /* the top child has margins; its area grows by them */
   efl_gfx_hint_margin_set(f.top, 5, 5, 2, 3);

   _layout(f.border, 10, 20, 400, 300);

   /* top area 400x35 at (10, 20), the child inside the margins */
   RECT_EQ(f.top, 15, 22, 390, 30);
   /* middle starts at 20 + 35 and ends at 320 - 20 */
   RECT_EQ(f.start, 10, 55 + 245 - 10, 60, 10);
   RECT_EQ(f.end, 370, 55 + (245 - 10) / 2, 40, 10);
   /* the center area is 300x245 at (70, 55) */
   RECT_EQ(f.center, 70 + 100, 55, 100, 245);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_weight_is_ignored)
{
   Frame f = _frame();

   efl_gfx_hint_weight_set(f.top, 5.0, 5.0);
   efl_gfx_hint_weight_set(f.bottom, 5.0, 5.0);
   efl_gfx_hint_weight_set(f.start, 5.0, 5.0);
   efl_gfx_hint_weight_set(f.center, 0.0, 0.0);
   _layout(f.border, 0, 0, 400, 300);

   RECT_EQ(f.top, 0, 0, 400, 30);
   RECT_EQ(f.bottom, 0, 280, 400, 20);
   RECT_EQ(f.start, 0, 30, 60, 250);
   RECT_EQ(f.center, 60, 30, 300, 250);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_hints_change_relayouts)
{
   Frame f = _frame();

   _layout(f.border, 0, 0, 400, 300);
   RECT_EQ(f.center, 60, 30, 300, 250);

   /* no explicit calculate: a hint change asks for one, and the pass the
      canvas does when it renders (here forced) does it */
   efl_gfx_hint_size_min_set(f.top, EINA_SIZE2D(50, 60));
   ck_assert(efl_canvas_group_need_recalculate_get(f.border));
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.top, 0, 0, 400, 60);
   RECT_EQ(f.center, 60, 60, 300, 220);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_deleted_child_leaves_area_empty)
{
   Frame f = _frame();

   _layout(f.border, 0, 0, 400, 300);
   RECT_EQ(f.center, 60, 30, 300, 250);

   efl_del(f.top);
   ck_assert_ptr_eq(efl_content_get(_part(f.border, "top")), NULL);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.start, 0, 0, 60, 280);
   RECT_EQ(f.center, 60, 0, 300, 280);

   efl_del(f.start);
   ck_assert_ptr_eq(efl_content_get(_part(f.border, "start")), NULL);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.center, 0, 0, 360, 280);
   RECT_EQ(f.end, 360, 0, 40, 280);

   efl_del(f.center);
   ck_assert_ptr_eq(efl_content_get(f.border), NULL);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.end, 360, 0, 40, 280);

   /* and an area can be filled again */
   f.top = _child(f.border, 50, 40);
   ck_assert(efl_content_set(_part(f.border, "top"), f.top));
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.top, 0, 0, 400, 40);
   RECT_EQ(f.end, 360, 40, 40, 240);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_delete_border_deletes_children)
{
   Frame f = _frame();
   Eo *children[5] = { f.top, f.bottom, f.start, f.end, f.center };
   int i;

   for (i = 0; i < 5; i++) efl_ref(children[i]);
   efl_del(f.border);
   for (i = 0; i < 5; i++)
     {
        ck_assert(efl_invalidated_get(children[i]));
        efl_unref(children[i]);
     }
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_center_content_and_event)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Eo *a = _child(border, 10, 10), *b = _child(border, 10, 10);
   Changed c = { 0, NULL };

   efl_event_callback_add(border, EFL_CONTENT_EVENT_CONTENT_CHANGED, _changed_cb, &c);

   ck_assert(efl_content_set(border, a));
   ck_assert_int_eq(c.count, 1);
   ck_assert_ptr_eq(c.last, a);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(a), border);

   /* replacing deletes the former content */
   efl_ref(a);
   ck_assert(efl_content_set(border, b));
   ck_assert_int_eq(c.count, 2);
   ck_assert_ptr_eq(c.last, b);
   ck_assert(efl_invalidated_get(a));
   efl_unref(a);

   /* unsetting hands it back alive */
   ck_assert_ptr_eq(efl_content_unset(border), b);
   ck_assert_int_eq(c.count, 3);
   ck_assert_ptr_eq(c.last, NULL);
   ck_assert(!efl_invalidated_get(b));
   ck_assert_ptr_eq(efl_content_get(border), NULL);

   /* and a deleted content tells it too */
   ck_assert(efl_content_set(border, b));
   ck_assert_int_eq(c.count, 4);
   efl_del(b);
   ck_assert_int_eq(c.count, 5);
   ck_assert_ptr_eq(efl_content_get(border), NULL);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_parts_set_get_unset)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Eo *a = _child(border, 10, 10), *b = _child(border, 10, 10);
   const char *names[] = { "top", "bottom", "start", "end" };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(names); i++)
     {
        Eo *part = _part(border, names[i]);
        Eo *w = _child(border, 10, 10);

        ck_assert(part != NULL);
        ck_assert_ptr_eq(efl_content_get(part), NULL);
        ck_assert(efl_content_set(_part(border, names[i]), w));
        ck_assert_ptr_eq(efl_content_get(_part(border, names[i])), w);
        ck_assert_ptr_eq(efl_ui_widget_parent_get(w), border);
        ck_assert_ptr_eq(efl_content_unset(_part(border, names[i])), w);
        ck_assert_ptr_eq(efl_content_get(_part(border, names[i])), NULL);
        ck_assert(!efl_invalidated_get(w));
        efl_del(w);
     }

   /* setting again replaces, and deletes, what was there */
   efl_ref(a);
   ck_assert(efl_content_set(_part(border, "top"), a));
   ck_assert(efl_content_set(_part(border, "top"), b));
   ck_assert(efl_invalidated_get(a));
   efl_unref(a);
   ck_assert_ptr_eq(efl_content_get(_part(border, "top")), b);

   /* setting NULL empties and deletes */
   efl_ref(b);
   ck_assert(efl_content_set(_part(border, "top"), NULL));
   ck_assert(efl_invalidated_get(b));
   efl_unref(b);
   ck_assert_ptr_eq(efl_content_get(_part(border, "top")), NULL);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_widget_moves_between_areas)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Eo *a = _child(border, 10, 10);

   ck_assert(efl_content_set(_part(border, "top"), a));
   ck_assert(efl_content_set(border, a));
   ck_assert_ptr_eq(efl_content_get(border), a);
   ck_assert_ptr_eq(efl_content_get(_part(border, "top")), NULL);
   ck_assert(!efl_invalidated_get(a));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_content_at_construction)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *c = efl_add(EFL_UI_BOX_CLASS, win);
   Eo *border;

   efl_gfx_hint_size_min_set(c, EINA_SIZE2D(30, 40));
   border = efl_add(EFL_UI_BORDER_CLASS, win, efl_content_set(efl_added, c));
   ck_assert_ptr_eq(efl_content_get(border), c);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(c), border);

   _layout(border, 0, 0, 100, 100);
   RECT_EQ(c, 0, 0, 100, 100);
   ck_assert_int_eq(efl_gfx_hint_size_combined_min_get(border).w, 30);
   ck_assert_int_eq(efl_gfx_hint_size_combined_min_get(border).h, 40);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_deleted_but_referenced_child_is_forgotten)
{
   Frame f = _frame();
   Changed c = { 0, NULL };
   Eo *n;

   _layout(f.border, 0, 0, 400, 300);
   efl_event_callback_add(f.border, EFL_CONTENT_EVENT_CONTENT_CHANGED, _changed_cb, &c);

   /* deleted, yet kept alive by a reference of the user */
   efl_ref(f.center);
   efl_del(f.center);
   ck_assert(efl_invalidated_get(f.center));
   ck_assert_ptr_eq(efl_content_get(f.border), NULL);
   ck_assert_int_eq(c.count, 1);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.start, 0, 30, 60, 250);

   efl_ref(f.top);
   efl_del(f.top);
   ck_assert_ptr_eq(efl_content_get(_part(f.border, "top")), NULL);
   ck_assert_int_eq(efl_content_count(f.border), 3);

   /* setting new content must not delete the dead one a second time */
   n = _child(f.win, 10, 10);
   ck_assert(efl_content_set(f.border, n));
   ck_assert(efl_content_set(_part(f.border, "top"), _child(f.win, 10, 10)));
   efl_unref(f.center);
   efl_unref(f.top);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_child_taken_by_another_container)
{
   Frame f = _frame();
   Eo *other = efl_add(EFL_UI_BORDER_CLASS, f.win);
   Eo *box = efl_add(EFL_UI_BOX_CLASS, f.win);
   Changed c = { 0, NULL };

   _layout(f.border, 0, 0, 400, 300);
   efl_event_callback_add(f.border, EFL_CONTENT_EVENT_CONTENT_CHANGED, _changed_cb, &c);

   /* another border takes the top, then the center */
   ck_assert(efl_content_set(_part(other, "top"), f.top));
   ck_assert_ptr_eq(efl_content_get(_part(f.border, "top")), NULL);
   ck_assert_ptr_eq(efl_content_get(_part(other, "top")), f.top);
   ck_assert(efl_content_set(other, f.center));
   ck_assert_ptr_eq(efl_content_get(f.border), NULL);
   ck_assert_int_eq(c.count, 1);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.start, 0, 0, 60, 280);
   ck_assert_int_eq(efl_gfx_hint_size_combined_min_get(f.border).h, 20 + 10);

   /* a box packs the start */
   ck_assert(efl_pack(box, f.start));
   ck_assert_ptr_eq(efl_content_get(_part(f.border, "start")), NULL);
   ck_assert_int_eq(efl_content_count(f.border), 2);

   /* what the border still holds is its own to delete */
   ck_assert(efl_content_set(_part(f.border, "top"), _child(f.win, 10, 10)));
   ck_assert(!efl_invalidated_get(f.top));
   ck_assert(!efl_invalidated_get(f.center));
   ck_assert(!efl_invalidated_get(f.start));
}
EFL_END_TEST

/* A child another container takes is let go of the way a box lets go of
 * one: it is no longer a member of the border, is not clipped by it, and
 * does not carry its "leave me alone" mark. */
EFL_START_TEST(efl_ui_border_test_child_taken_by_a_frame_is_released)
{
   Frame f = _frame();
   Eo *frame = efl_add(EFL_UI_FRAME_CLASS, f.win);
   Eo *border_clipper = efl_canvas_object_clipper_get(f.center);

   ck_assert_ptr_eq(efl_key_data_get(f.center, "_elm_leaveme"), f.border);
   ck_assert_ptr_ne(border_clipper, NULL);

   ck_assert(efl_content_set(frame, f.center));
   ck_assert_ptr_eq(efl_content_get(f.border), NULL);
   ck_assert_ptr_ne(efl_key_data_get(f.center, "_elm_leaveme"), f.border);
   ck_assert_ptr_ne(efl_canvas_object_clipper_get(f.center), border_clipper);
   ck_assert_ptr_ne(efl_canvas_object_render_parent_get(f.center), f.border);
}
EFL_END_TEST

/* The widget parent changing is enough to take a child away from the border,
 * with no container on the other side to put it somewhere else. */
EFL_START_TEST(efl_ui_border_test_child_reparented_is_released)
{
   Frame f = _frame();
   Eo *frame = efl_add(EFL_UI_FRAME_CLASS, f.win);

   ck_assert(efl_ui_widget_sub_object_add(frame, f.start));
   ck_assert_ptr_eq(efl_content_get(_part(f.border, "start")), NULL);
   ck_assert_ptr_eq(efl_key_data_get(f.start, "_elm_leaveme"), NULL);
   ck_assert_ptr_eq(efl_canvas_object_clipper_get(f.start), NULL);
   ck_assert_ptr_ne(efl_canvas_object_render_parent_get(f.start), f.border);

   /* what is left is laid out without it, and it is not drawn clipped by
    * the border or placed by it any more */
   _layout(f.border, 0, 0, 400, 300);
   RECT_EQ(f.center, 0, 30, 360, 250);
}
EFL_END_TEST

typedef struct { int added, removed, changed; } Counts;

static void
_added_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   ((Counts *)data)->added++;
}

static void
_removed_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   ((Counts *)data)->removed++;
}

static void
_changed_count_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   ((Counts *)data)->changed++;
}

static void
_count_events(Eo *border, Counts *n)
{
   efl_event_callback_add(border, EFL_CONTAINER_EVENT_CONTENT_ADDED, _added_cb, n);
   efl_event_callback_add(border, EFL_CONTAINER_EVENT_CONTENT_REMOVED, _removed_cb, n);
   efl_event_callback_add(border, EFL_CONTENT_EVENT_CONTENT_CHANGED, _changed_count_cb, n);
}

EFL_START_TEST(efl_ui_border_test_no_events_while_destroyed)
{
   Frame f = _frame();
   Counts n = { 0 };

   _count_events(f.border, &n);
   efl_del(f.border);
   ck_assert_int_eq(n.added, 0);
   ck_assert_int_eq(n.removed, 0);
   ck_assert_int_eq(n.changed, 0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_container)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Eo *top = _child(win, 10, 10), *center = _child(win, 10, 10), *end = _child(win, 10, 10);
   Eina_Iterator *it;
   Eo *got, *expected[3];
   Counts n = { 0 };
   int i = 0;

   ck_assert(efl_isa(border, EFL_CONTAINER_INTERFACE));
   ck_assert_int_eq(efl_content_count(border), 0);
   _count_events(border, &n);

   /* set out of reading order; iterated in reading order */
   efl_content_set(_part(border, "end"), end);
   efl_content_set(border, center);
   efl_content_set(_part(border, "top"), top);
   ck_assert_int_eq(n.added, 3);
   ck_assert_int_eq(efl_content_count(border), 3);

   expected[0] = top; expected[1] = center; expected[2] = end;
   it = efl_content_iterate(border);
   EINA_ITERATOR_FOREACH(it, got)
     {
        ck_assert(i < 3);
        ck_assert_ptr_eq(got, expected[i++]);
     }
   eina_iterator_free(it);
   ck_assert_int_eq(i, 3);

   ck_assert_ptr_eq(efl_content_unset(border), center);
   ck_assert_int_eq(n.removed, 1);
   ck_assert_int_eq(efl_content_count(border), 2);

   /* replacing is a removal and an addition */
   efl_content_set(_part(border, "top"), _child(win, 10, 10));
   ck_assert_int_eq(n.removed, 2);
   ck_assert_int_eq(n.added, 4);
   ck_assert_int_eq(efl_content_count(border), 2);

   /* moving inside the border is neither */
   efl_content_set(_part(border, "bottom"), end);
   ck_assert_int_eq(n.removed, 2);
   ck_assert_int_eq(n.added, 4);
   ck_assert_int_eq(efl_content_count(border), 2);
   efl_del(center);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_unset_lets_go_of_child)
{
   Frame f = _frame();
   Eo *c;

   _layout(f.border, 0, 0, 400, 300);
   ck_assert_ptr_ne(efl_canvas_object_clipper_get(f.top), NULL);

   c = efl_content_unset(_part(f.border, "top"));
   ck_assert_ptr_eq(c, f.top);
   ck_assert_ptr_eq(efl_canvas_object_clipper_get(c), NULL);
   ck_assert_ptr_ne(efl_canvas_object_render_parent_get(c), f.border);

   /* it no longer moves with the border, nor counts in its minimum */
   efl_gfx_entity_geometry_set(c, EINA_RECT(1, 2, 3, 4));
   efl_gfx_hint_size_min_set(c, EINA_SIZE2D(300, 300));
   efl_canvas_group_calculate(f.border);
   RECT_EQ(c, 1, 2, 3, 4);
   ck_assert_int_eq(efl_gfx_hint_size_combined_min_get(f.border).w, 110);

   c = efl_content_unset(f.border);
   ck_assert_ptr_eq(efl_canvas_object_clipper_get(c), NULL);
   ck_assert_ptr_ne(efl_canvas_object_render_parent_get(c), f.border);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_replaced_child_still_referenced)
{
   Frame f = _frame();
   Eo *n = _child(f.win, 10, 10);

   efl_ref(f.top);
   ck_assert(efl_content_set(_part(f.border, "top"), n));
   ck_assert(efl_invalidated_get(f.top));
   ck_assert_ptr_eq(efl_canvas_object_clipper_get(f.top), NULL);
   ck_assert_int_eq(efl_content_count(f.border), 5);
   /* the border knows nothing of it any more: deleting what it holds must
      leave the user with their one reference to give back */
   efl_unref(f.top);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_unknown_part_is_refused)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Eo *c = _child(win, 10, 10);
   Eo *p;

   EXPECT_ERROR_START;
   p = efl_part(border, "middle");
   if (p) ck_assert(!efl_content_set(p, c));
   EXPECT_ERROR_END;
   ck_assert_ptr_eq(efl_content_get(border), NULL);
   ck_assert_int_eq(efl_content_count(border), 0);
   ck_assert(!efl_invalidated_get(c));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_max_size_on_an_edge)
{
   Frame f = _frame();

   /* the top bar fills, but not past its maximum width, and sits at the end */
   efl_gfx_hint_size_max_set(f.top, EINA_SIZE2D(150, -1));
   efl_gfx_hint_align_set(f.top, 1.0, 0.5);
   efl_gfx_hint_fill_set(f.top, EINA_TRUE, EINA_TRUE);
   _layout(f.border, 0, 0, 400, 300);
   RECT_EQ(f.top, 250, 0, 150, 30);
   /* the center is not narrowed by it */
   RECT_EQ(f.center, 60, 30, 300, 250);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_smaller_than_minimum)
{
   Frame f = _frame();

   /* the minimum is 110x60: give less. The top is satisfied first, then
      the start; a child never gets less than its own minimum, so the ones
      left without room overflow their (empty) area. */
   _layout(f.border, 0, 0, 100, 40);
   RECT_EQ(f.top, 0, 0, 100, 30);

   _layout(f.border, 0, 0, 70, 60);
   RECT_EQ(f.start, 0, 30, 60, 10);
   ck_assert_int_eq(efl_gfx_hint_size_combined_min_get(f.border).w, 110);

   /* mirrored, the start still wins, now on the right */
   efl_ui_mirrored_automatic_set(f.border, EINA_FALSE);
   efl_ui_mirrored_set(f.border, EINA_TRUE);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.start, 10, 30, 60, 10);
   RECT_EQ(f.top, 0, 0, 70, 30);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_automatic_mirroring_follows_config)
{
   Eo *cfg = efl_provider_find(efl_main_loop_get(), EFL_CONFIG_INTERFACE);
   Frame f = _frame();

   ck_assert_ptr_ne(cfg, NULL);
   ck_assert(!efl_config_bool_get(cfg, "mirrored"));
   _layout(f.border, 0, 0, 400, 300);
   RECT_EQ(f.start, 0, 30, 60, 250);

   ck_assert(efl_config_bool_set(cfg, "mirrored", EINA_TRUE));
   efl_ui_widget_theme_apply(f.border);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.start, 340, 30, 60, 250);
   RECT_EQ(f.end, 0, 30, 40, 250);

   ck_assert(efl_config_bool_set(cfg, "mirrored", EINA_FALSE));
   efl_ui_widget_theme_apply(f.border);
   efl_canvas_group_calculate(f.border);
   RECT_EQ(f.start, 0, 30, 60, 250);
}
EFL_END_TEST

/* Efl.Content says that when an invalid content is set the object becomes
 * empty: the former child is gone, and nothing half done is left behind. */
EFL_START_TEST(efl_ui_border_test_failed_set_empties_the_area)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Eo *top = _child(border, 10, 10), *center = _child(border, 10, 10);
   Changed c = { 0, NULL };

   ck_assert(efl_content_set(_part(border, "top"), top));
   ck_assert(efl_content_set(border, center));
   efl_event_callback_add(border, EFL_CONTENT_EVENT_CONTENT_CHANGED, _changed_cb, &c);

   /* a border cannot be its own child */
   EXPECT_ERROR_START;
   ck_assert(!efl_content_set(_part(border, "top"), border));
   EXPECT_ERROR_END;

   ck_assert_ptr_eq(efl_content_get(_part(border, "top")), NULL);
   ck_assert_ptr_eq(efl_content_get(border), center);
   ck_assert_int_eq(efl_content_count(border), 1);
   ck_assert_int_eq(c.count, 0);

   EXPECT_ERROR_START;
   ck_assert(!efl_content_set(border, border));
   EXPECT_ERROR_END;

   ck_assert_ptr_eq(efl_content_get(border), NULL);
   ck_assert_int_eq(efl_content_count(border), 0);
   ck_assert_int_eq(c.count, 1);
   ck_assert_ptr_eq(c.last, NULL);

   _layout(border, 0, 0, 100, 100);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_border_test_emptying_an_empty_area_changes_nothing)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Changed c = { 0, NULL };

   efl_event_callback_add(border, EFL_CONTENT_EVENT_CONTENT_CHANGED, _changed_cb, &c);

   ck_assert(efl_content_set(border, NULL));
   ck_assert(efl_content_set(_part(border, "top"), NULL));
   ck_assert_ptr_eq(efl_content_unset(border), NULL);
   ck_assert_int_eq(c.count, 0);
}
EFL_END_TEST

/* Tab goes through the areas as they are read, whatever order they were
 * filled in. */
EFL_START_TEST(efl_ui_border_test_focus_order)
{
   Eo *win = win_add(NULL, "border", EFL_UI_WIN_TYPE_BASIC);
   Eo *border = efl_add(EFL_UI_BORDER_CLASS, win);
   Eo *top, *start, *center, *end, *bottom;

   efl_content_set(win, border);
   top = efl_add(EFL_UI_BUTTON_CLASS, border);
   start = efl_add(EFL_UI_BUTTON_CLASS, border);
   center = efl_add(EFL_UI_BUTTON_CLASS, border);
   end = efl_add(EFL_UI_BUTTON_CLASS, border);
   bottom = efl_add(EFL_UI_BUTTON_CLASS, border);
   efl_content_set(border, center);
   efl_content_set(_part(border, "bottom"), bottom);
   efl_content_set(_part(border, "top"), top);
   efl_content_set(_part(border, "end"), end);
   efl_content_set(_part(border, "start"), start);
   get_me_to_those_events(win);

   efl_ui_focus_util_focus(top);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_NEXT), start);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_NEXT), center);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_NEXT), end);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_NEXT), bottom);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_PREVIOUS), end);
}
EFL_END_TEST

void efl_ui_test_border(TCase *tc)
{
   tcase_add_test(tc, efl_ui_border_test_all_five);
   tcase_add_test(tc, efl_ui_border_test_empty_areas_take_no_room);
   tcase_add_test(tc, efl_ui_border_test_start_end_follow_mirroring);
   tcase_add_test(tc, efl_ui_border_test_minimum_size);
   tcase_add_test(tc, efl_ui_border_test_align_fill_max_margin_in_area);
   tcase_add_test(tc, efl_ui_border_test_weight_is_ignored);
   tcase_add_test(tc, efl_ui_border_test_hints_change_relayouts);
   tcase_add_test(tc, efl_ui_border_test_deleted_child_leaves_area_empty);
   tcase_add_test(tc, efl_ui_border_test_delete_border_deletes_children);
   tcase_add_test(tc, efl_ui_border_test_center_content_and_event);
   tcase_add_test(tc, efl_ui_border_test_parts_set_get_unset);
   tcase_add_test(tc, efl_ui_border_test_widget_moves_between_areas);
   tcase_add_test(tc, efl_ui_border_test_content_at_construction);
   tcase_add_test(tc, efl_ui_border_test_deleted_but_referenced_child_is_forgotten);
   tcase_add_test(tc, efl_ui_border_test_child_taken_by_another_container);
   tcase_add_test(tc, efl_ui_border_test_child_taken_by_a_frame_is_released);
   tcase_add_test(tc, efl_ui_border_test_child_reparented_is_released);
   tcase_add_test(tc, efl_ui_border_test_no_events_while_destroyed);
   tcase_add_test(tc, efl_ui_border_test_container);
   tcase_add_test(tc, efl_ui_border_test_unset_lets_go_of_child);
   tcase_add_test(tc, efl_ui_border_test_replaced_child_still_referenced);
   tcase_add_test(tc, efl_ui_border_test_unknown_part_is_refused);
   tcase_add_test(tc, efl_ui_border_test_max_size_on_an_edge);
   tcase_add_test(tc, efl_ui_border_test_smaller_than_minimum);
   tcase_add_test(tc, efl_ui_border_test_automatic_mirroring_follows_config);
   tcase_add_test(tc, efl_ui_border_test_failed_set_empties_the_area);
   tcase_add_test(tc, efl_ui_border_test_emptying_an_empty_area_changes_nothing);
   tcase_add_test(tc, efl_ui_border_test_focus_order);
}
