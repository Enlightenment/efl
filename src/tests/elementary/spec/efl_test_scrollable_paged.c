#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include "efl_ui_spec_suite.h"
#include "suite_helpers.h"

/* spec-meta-start
      {"test-interface":"Efl.Ui.Scrollable_Paged",
       "test-widgets": ["Efl.Ui.Scroller"]}
   spec-meta-end */

static void
_fill(void)
{
   Eo *box;
   int i;

   box = efl_add(EFL_UI_BOX_CLASS, widget,
                 efl_ui_layout_orientation_set(efl_added,
                                               EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   for (i = 0; i < 20; i++)
     efl_pack_end(box, efl_add(EFL_UI_BUTTON_CLASS, box,
                               efl_gfx_hint_size_min_set(efl_added,
                                                         EINA_SIZE2D(80, 80))));
   efl_content_set(widget, box);

   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
   get_me_to_those_events(widget);
}

EFL_START_TEST(paged_off_by_default)
{
   Eina_Position2D page;
   Eina_Size2D size;

   _fill();

   /* nothing pages until it is asked to */
   size = efl_ui_scrollable_page_size_get(widget);
   ck_assert_int_eq(size.w, 0);
   ck_assert_int_eq(size.h, 0);

   page = efl_ui_scrollable_last_page_get(widget);
   ck_assert_int_eq(page.x, 0);
   ck_assert_int_eq(page.y, 0);
}
EFL_END_TEST

EFL_START_TEST(paged_page_size)
{
   Eina_Size2D size;

   _fill();

   efl_ui_scrollable_page_size_set(widget, EINA_SIZE2D(0, 100));
   size = efl_ui_scrollable_page_size_get(widget);
   ck_assert_int_eq(size.h, 100);

   /* 1600 of content in a viewport of 200 goes no further than 1400, and a
    * page starts every 100 up to there: fifteen pages, 0..14 */
   ck_assert_int_eq(efl_ui_scrollable_last_page_get(widget).y, 14);

   /* doubling the page halves the count */
   efl_ui_scrollable_page_size_set(widget, EINA_SIZE2D(0, 200));
   ck_assert_int_eq(efl_ui_scrollable_last_page_get(widget).y, 7);
}
EFL_END_TEST

EFL_START_TEST(paged_page_relative)
{
   double x = 0, y = 0;

   _fill();

   /* one page per viewport: 1400 is as far as 1600 of content goes over a
    * viewport of 200, which is seven pages on, 0..7 */
   efl_ui_scrollable_page_relative_set(widget, 0.0, 1.0);
   efl_ui_scrollable_page_relative_get(widget, &x, &y);
   ck_assert(EINA_DBL_EQ(x, 0.0));
   ck_assert(EINA_DBL_EQ(y, 1.0));

   ck_assert_int_eq(efl_ui_scrollable_last_page_get(widget).y, 7);
}
EFL_END_TEST

EFL_START_TEST(paged_page_show)
{
   Eina_Position2D page;

   _fill();
   efl_ui_scrollable_page_relative_set(widget, 0.0, 1.0);

   efl_ui_scrollable_page_show(widget, EINA_POSITION2D(0, 3), EINA_FALSE);
   ecore_main_loop_iterate();
   page = efl_ui_scrollable_current_page_get(widget);
   ck_assert_int_eq(page.y, 3);

   /* out of range lands on the last page rather than nowhere */
   efl_ui_scrollable_page_show(widget, EINA_POSITION2D(0, 999), EINA_FALSE);
   ecore_main_loop_iterate();
   page = efl_ui_scrollable_current_page_get(widget);
   ck_assert_int_eq(page.y, efl_ui_scrollable_last_page_get(widget).y);
}
EFL_END_TEST

EFL_START_TEST(paged_last_page_reachable)
{
   Eina_Position2D pos;
   Eina_Size2D content;
   Eina_Rect viewport;

   _fill();

   /* pages of 150 in 1600 of content: the content ends 1400 in, which no
    * multiple of 150 meets. The last page is the one that starts there, and
    * showing it puts the content at its end */
   efl_ui_scrollable_page_size_set(widget, EINA_SIZE2D(0, 150));
   efl_ui_scrollable_page_show(widget,
                               efl_ui_scrollable_last_page_get(widget),
                               EINA_FALSE);
   ecore_main_loop_iterate();

   content = efl_ui_scrollable_content_size_get(widget);
   viewport = efl_ui_scrollable_viewport_geometry_get(widget);
   pos = efl_ui_scrollable_content_pos_get(widget);
   ck_assert_int_eq(pos.y, content.h - viewport.h);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(widget).y,
                    efl_ui_scrollable_last_page_get(widget).y);
}
EFL_END_TEST

EFL_START_TEST(paged_page_snap)
{
   Eina_Bool horiz = EINA_TRUE, vert = EINA_TRUE;

   _fill();

   efl_ui_scrollable_page_snap_set(widget, EINA_FALSE, EINA_TRUE);
   efl_ui_scrollable_page_snap_get(widget, &horiz, &vert);
   ck_assert(!horiz);
   ck_assert(vert);
}
EFL_END_TEST

void
efl_ui_scrollable_paged_behavior_test(TCase *tc)
{
   tcase_add_test(tc, paged_off_by_default);
   tcase_add_test(tc, paged_page_size);
   tcase_add_test(tc, paged_page_relative);
   tcase_add_test(tc, paged_page_show);
   tcase_add_test(tc, paged_last_page_reachable);
   tcase_add_test(tc, paged_page_snap);
}
