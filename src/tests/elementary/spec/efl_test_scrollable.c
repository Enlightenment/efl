#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include "efl_ui_spec_suite.h"
#include "suite_helpers.h"

/* spec-meta-start
      {"test-interface":"Efl.Ui.Scrollable",
       "test-widgets": ["Efl.Ui.Scroller", "Efl.Ui.List", "Efl.Ui.Grid"],
       "custom-mapping" : {
          "Efl.Ui.Grid" : "EFL_UI_GRID_DEFAULT_ITEM_CLASS",
          "Efl.Ui.List" : "EFL_UI_LIST_DEFAULT_ITEM_CLASS"
       }
      }
   spec-meta-end */

/* Fill the widget with more than it can show, so there is somewhere to scroll
 * to. Containers take items; a plain scroller takes one content object.
 */
static void
_fill(void)
{
   int i;

   if (efl_isa(widget, EFL_UI_COLLECTION_CLASS))
     {
        /* each collection has its own item class; the harness knows which from
         * the custom-mapping above */
        for (i = 0; i < 20; i++)
          {
             Eo *item = create_test_widget();

             efl_gfx_hint_size_min_set(item, EINA_SIZE2D(80, 80));
             efl_pack_end(widget, item);
          }
     }
   else
     {
        Eo *box = efl_add(EFL_UI_BOX_CLASS, widget,
                          efl_ui_layout_orientation_set(efl_added,
                                                        EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
        for (i = 0; i < 20; i++)
          efl_pack_end(box, efl_add(EFL_UI_BUTTON_CLASS, box,
                                    efl_gfx_hint_size_min_set(efl_added,
                                                              EINA_SIZE2D(80, 80))));
        efl_content_set(widget, box);
     }

   /* the widget is the window's content, so its viewport follows the window */
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
   get_me_to_those_events(widget);
   /* collections lay out through their position manager on the loop */
   wait_timer(0.2);
}

/* Which way this widget has room to scroll. A list stacks vertically, a grid
 * defaults to horizontally, and the interface says nothing about either -- so
 * the tests ask rather than assume.
 */
static Eina_Bool
_scrolls_vertically(void)
{
   Eina_Size2D content = efl_ui_scrollable_content_size_get(widget);
   Eina_Rect vp = efl_ui_scrollable_viewport_geometry_get(widget);

   return (content.h > vp.h);
}

EFL_START_TEST(scrollable_content_pos)
{
   Eina_Bool vert;
   Eina_Position2D pos;

   _fill();
   vert = _scrolls_vertically();

   /* content_pos round-trips: whatever is set is what is reported back */
   efl_ui_scrollable_content_pos_set(widget,
                                     vert ? EINA_POSITION2D(0, 100)
                                          : EINA_POSITION2D(100, 0));
   ecore_main_loop_iterate();
   pos = efl_ui_scrollable_content_pos_get(widget);
   ck_assert_int_eq(vert ? pos.y : pos.x, 100);

   efl_ui_scrollable_content_pos_set(widget, EINA_POSITION2D(0, 0));
   ecore_main_loop_iterate();
   pos = efl_ui_scrollable_content_pos_get(widget);
   ck_assert_int_eq(pos.x, 0);
   ck_assert_int_eq(pos.y, 0);
}
EFL_END_TEST

EFL_START_TEST(scrollable_content_size)
{
   Eina_Size2D content;
   Eina_Rect viewport;

   _fill();

   /* the content is bigger than the window onto it, which is what makes a
    * scrollable a scrollable -- on whichever axis this widget stacks */
   content = efl_ui_scrollable_content_size_get(widget);
   viewport = efl_ui_scrollable_viewport_geometry_get(widget);

   ck_assert_int_gt(viewport.w, 0);
   ck_assert_int_gt(viewport.h, 0);
   ck_assert((content.w > viewport.w) || (content.h > viewport.h));
}
EFL_END_TEST

EFL_START_TEST(scrollable_scroll)
{
   Eina_Rect target;
   Eina_Bool vert;
   Eina_Position2D pos;

   _fill();
   vert = _scrolls_vertically();
   target = vert ? EINA_RECT(0, 300, 200, 200) : EINA_RECT(300, 0, 200, 200);

   /* scroll() without animation lands immediately */
   efl_ui_scrollable_scroll(widget, target, EINA_FALSE);
   ecore_main_loop_iterate();
   pos = efl_ui_scrollable_content_pos_get(widget);
   ck_assert_int_gt(vert ? pos.y : pos.x, 0);

   /* and with animation it gets there in its own time */
   efl_ui_scrollable_content_pos_set(widget, EINA_POSITION2D(0, 0));
   ecore_main_loop_iterate();
   efl_ui_scrollable_scroll(widget, target, EINA_TRUE);
   wait_timer(1.0);
   pos = efl_ui_scrollable_content_pos_get(widget);
   ck_assert_int_gt(vert ? pos.y : pos.x, 0);
}
EFL_END_TEST

void
efl_ui_scrollable_behavior_test(TCase *tc)
{
   tcase_add_test(tc, scrollable_content_pos);
   tcase_add_test(tc, scrollable_content_size);
   tcase_add_test(tc, scrollable_scroll);
}
