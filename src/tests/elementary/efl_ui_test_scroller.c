#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "efl_ui_suite.h"
#include "suite_helpers.h"

static void
_startfinish_event_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *called = data;
   (*called)++;
   /* start/finish always come in pairs */
   if (*called == 2) ecore_main_loop_quit();
}

EFL_START_TEST(efl_ui_test_scroller_events)
{
   Eo *sc, *sc2, *sc3, *bx, *bx2, *gd, *gd2;
   int i, j, called = 0, called2 = 0, called3 = 0;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(500, 500));


   sc = efl_add(EFL_UI_SCROLLER_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_EVENT_SCROLL_STARTED, _startfinish_event_cb, &called),
                efl_event_callback_add(efl_added, EFL_UI_EVENT_SCROLL_FINISHED, _startfinish_event_cb, &called),
                efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(500, 500))
                );

   bx = efl_add(EFL_UI_BOX_CLASS, sc,
                efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
                efl_gfx_hint_weight_set(efl_added, EVAS_HINT_EXPAND, 0),
                efl_gfx_hint_align_set(efl_added, 0.5, 0),
                efl_gfx_hint_fill_set(efl_added, EINA_TRUE, EINA_FALSE),
                efl_content_set(sc, efl_added));

   efl_add(EFL_UI_SLIDER_CLASS, bx,
           efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(160, 0)),
           efl_pack(bx, efl_added));

   for (i = 0; i < 3; i++)
      {
        efl_add(EFL_UI_BUTTON_CLASS, bx,
                efl_text_set(efl_added, "Vertical"),
                efl_gfx_hint_weight_set(efl_added, EVAS_HINT_EXPAND, 0.0),
                efl_gfx_hint_fill_set(efl_added, EINA_TRUE, EINA_FALSE),
                //efl_event_callback_add(efl_added, EFL_INPUT_EVENT_CLICKED, _bt_clicked, NULL),
                efl_pack(bx, efl_added));
      }

   sc2 = efl_add(EFL_UI_SCROLLER_CLASS, bx,
                 efl_ui_scrollable_match_content_set(efl_added, EINA_FALSE, EINA_TRUE),
                 efl_event_callback_add(efl_added, EFL_UI_EVENT_SCROLL_STARTED, _startfinish_event_cb, &called2),
                 efl_event_callback_add(efl_added, EFL_UI_EVENT_SCROLL_FINISHED, _startfinish_event_cb, &called2),
                 efl_pack(bx, efl_added));

   bx2 = efl_add(EFL_UI_BOX_CLASS, sc2,
                 efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL),
                 efl_content_set(sc2, efl_added));

   for (i = 0; i < 10; i++)
      {
        efl_add(EFL_UI_BUTTON_CLASS, bx2,
                efl_text_set(efl_added, "... Horizontal scrolling ..."),
                //efl_event_callback_add(efl_added, EFL_INPUT_EVENT_CLICKED, _bt_clicked, NULL),
                efl_pack(bx2, efl_added));
      }

   for (i = 0; i < 3; i++)
      {
        efl_add(EFL_UI_BUTTON_CLASS, bx,
                efl_text_set(efl_added, "Vertical"),
                efl_gfx_hint_weight_set(efl_added, EVAS_HINT_EXPAND, 0.0),
                efl_gfx_hint_fill_set(efl_added, EINA_TRUE, EINA_FALSE),
                //efl_event_callback_add(efl_added, EFL_INPUT_EVENT_CLICKED, _bt_clicked, NULL),
                efl_pack(bx, efl_added));
      }

   gd = efl_add(EFL_UI_TABLE_CLASS, bx,
                efl_gfx_hint_weight_set(efl_added, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND),
                efl_gfx_hint_align_set(efl_added, 0.5, 0),
                efl_pack(bx, efl_added));

   efl_add(EFL_CANVAS_RECTANGLE_CLASS, win,
           efl_gfx_color_set(efl_added, 0, 0, 0, 0),
           efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(200, 120)),
           efl_pack_table(gd, efl_added, 0, 0, 1, 1));

   sc3 = efl_add(EFL_UI_SCROLLER_CLASS, win,
                 efl_gfx_hint_weight_set(efl_added, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND),
                 efl_gfx_hint_fill_set(efl_added, EINA_TRUE, EINA_TRUE),
                 efl_event_callback_add(efl_added, EFL_UI_EVENT_SCROLL_STARTED, _startfinish_event_cb, &called3),
                 efl_event_callback_add(efl_added, EFL_UI_EVENT_SCROLL_FINISHED, _startfinish_event_cb, &called3),
                 efl_pack_table(gd, efl_added, 0, 0, 1, 1));

   gd2 = efl_add(EFL_UI_TABLE_CLASS, sc3,
                 efl_content_set(sc3, efl_added));

   for (j = 0; j < 4; j++)
     {
        for (i = 0; i < 4; i++)
          {
             efl_add(EFL_UI_BUTTON_CLASS, win,
                     efl_text_set(efl_added, "Both"),
                     //efl_event_callback_add(efl_added, EFL_INPUT_EVENT_CLICKED, _bt_clicked, NULL),
                     efl_pack_table(gd2, efl_added, i, j, 1, 1));
          }
     }

   for (i = 0; i < 10; i++)
      {
        efl_add(EFL_UI_BUTTON_CLASS, bx,
                efl_text_set(efl_added, "Vertical"),
                efl_gfx_hint_weight_set(efl_added, EVAS_HINT_EXPAND, 0.0),
                efl_gfx_hint_fill_set(efl_added, EINA_TRUE, EINA_FALSE),
                //efl_event_callback_add(efl_added, EFL_INPUT_EVENT_CLICKED, _bt_clicked, NULL),
                efl_pack(bx, efl_added));
      }
    get_me_to_those_events(sc);
    /* this should only trigger the inner scroller */
    wheel_object(sc3, 0, 1);
    ecore_main_loop_begin();
    ck_assert_int_eq(called3, 2);
    ck_assert_int_eq(called2, 0);
    ck_assert_int_eq(called, 0);
    called3 = 0;

    /* this should only trigger the horizontal scroller */
    wheel_object(sc2, 1, 1);
    ecore_main_loop_begin();
    ck_assert_int_eq(called3, 0);
    ck_assert_int_eq(called2, 2);
    ck_assert_int_eq(called, 0);
    called2 = 0;

    /* this should only trigger the outer scroller */
    wheel_object_at(sc, 250, 400, 0, 1);
    ecore_main_loop_begin();
    ck_assert_int_eq(called3, 0);
    ck_assert_int_eq(called2, 0);
    ck_assert_int_eq(called, 2);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_scrollbar)
{
   Eo *sc;

   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eina_Bool hbar_visible = EINA_FALSE, vbar_visible = EINA_FALSE;
   efl_gfx_entity_size_set(win, EINA_SIZE2D(500, 500));

   sc = efl_add(EFL_UI_SCROLLER_CLASS, win,
                efl_ui_scrollbar_bar_mode_set(efl_added, EFL_UI_SCROLLBAR_MODE_AUTO, EFL_UI_SCROLLBAR_MODE_AUTO),
                efl_content_set(win, efl_added));

   /*Scrollbar auto mode test.*/
   efl_loop_iterate(efl_main_loop_get());

   efl_ui_scrollbar_bar_visibility_get(sc, &hbar_visible, &vbar_visible);
   ck_assert(hbar_visible == EINA_FALSE);
   ck_assert(vbar_visible == EINA_FALSE);

   /*Scrollbar auto mode test.*/
   efl_add(EFL_CANVAS_RECTANGLE_CLASS, evas_object_evas_get(sc),
           efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(5000, 5000)),
           efl_content_set(sc, efl_added));

   efl_loop_iterate(efl_main_loop_get());

   efl_ui_scrollbar_bar_visibility_get(sc, &hbar_visible, &vbar_visible);
   ck_assert(hbar_visible == EINA_TRUE);
   ck_assert(vbar_visible == EINA_TRUE);

   /*Scrollbar off mode test.*/
   efl_ui_scrollbar_bar_mode_set(sc, EFL_UI_SCROLLBAR_MODE_OFF, EFL_UI_SCROLLBAR_MODE_OFF);

   efl_loop_iterate(efl_main_loop_get());

   efl_ui_scrollbar_bar_visibility_get(sc, &hbar_visible, &vbar_visible);
   ck_assert(hbar_visible == EINA_FALSE);
   ck_assert(vbar_visible == EINA_FALSE);

   /*Scrollbar on mode test.*/
   efl_ui_scrollbar_bar_mode_set(sc, EFL_UI_SCROLLBAR_MODE_ON, EFL_UI_SCROLLBAR_MODE_ON);

   efl_loop_iterate(efl_main_loop_get());

   efl_ui_scrollbar_bar_visibility_get(sc, &hbar_visible, &vbar_visible);
   ck_assert(hbar_visible == EINA_TRUE);
   ck_assert(vbar_visible == EINA_TRUE);
}
EFL_END_TEST

/* A panel binds the scrollbar events of its scroll manager to its theme when it
   becomes scrollable, and unbinds them when it stops being: an event raised
   after that must not reach what the unbind freed. */
EFL_START_TEST(efl_ui_test_scroller_connector_unbind)
{
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *panel = efl_add(EFL_UI_PANEL_CLASS, win);
   unsigned int unbound;
   Eina_Size2D size = EINA_SIZE2D(1, 1);

   efl_ui_panel_scrollable_set(panel, EINA_FALSE);
   unbound = efl_event_callback_count(panel, EFL_UI_SCROLLBAR_EVENT_BAR_SIZE_CHANGED);

   efl_ui_panel_scrollable_set(panel, EINA_TRUE);
   ck_assert_uint_gt(efl_event_callback_count(panel, EFL_UI_SCROLLBAR_EVENT_BAR_SIZE_CHANGED),
                     unbound);

   efl_ui_panel_scrollable_set(panel, EINA_FALSE);
   ck_assert_uint_eq(efl_event_callback_count(panel, EFL_UI_SCROLLBAR_EVENT_BAR_SIZE_CHANGED),
                     unbound);
   efl_event_callback_call(panel, EFL_UI_SCROLLBAR_EVENT_BAR_SIZE_CHANGED, &size);
}
EFL_END_TEST

/* Private class: the library exports its getter, the tests have no header. */
EAPI const Efl_Class *efl_ui_internal_text_scroller_class_get(void);

EFL_START_TEST(efl_ui_test_internal_text_scroller_keeps_constructed_content)
{
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *content = efl_add(EFL_UI_BOX_CLASS, win);
   Eo *sc = efl_add(efl_ui_internal_text_scroller_class_get(), win,
                    efl_content_set(efl_added, content));

   ck_assert_ptr_ne(sc, NULL);
   ck_assert_ptr_eq(efl_content_get(sc), content);
   ck_assert(!efl_invalidated_get(content));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_wheel_enabled)
{
   Eo *win, *sc, *bx;
   Eina_Position2D pos;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));

   sc = efl_add(EFL_UI_SCROLLER_CLASS, win,
                efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(200, 200)));
   efl_content_set(win, sc);

   bx = efl_add(EFL_UI_BOX_CLASS, sc,
                efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
                efl_content_set(sc, efl_added));
   for (i = 0; i < 30; i++)
     efl_add(EFL_UI_BUTTON_CLASS, bx,
             efl_text_set(efl_added, "item"),
             efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 40)),
             efl_pack(bx, efl_added));

   get_me_to_those_events(sc);

   /* on by default, and the wheel moves the content */
   ck_assert(efl_ui_scrollable_wheel_enabled_get(sc));
   wheel_object(sc, 0, 1);
   wait_timer(0.5); /* the wheel scrolls with an animation */
   pos = efl_ui_scrollable_content_pos_get(sc);
   ck_assert_int_gt(pos.y, 0);

   /* turned off, the same wheel event leaves it where it was */
   efl_ui_scrollable_wheel_enabled_set(sc, EINA_FALSE);
   ck_assert(!efl_ui_scrollable_wheel_enabled_get(sc));
   wait_timer(0.5); /* let the previous scroll come fully to rest first */
   pos = efl_ui_scrollable_content_pos_get(sc);
   wheel_object(sc, 0, 1);
   wait_timer(0.5);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, pos.y);

   /* and scrolling by other means still works while the wheel is off */
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, pos.y + 20));
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, pos.y + 20);
   pos = efl_ui_scrollable_content_pos_get(sc);

   /* back on */
   efl_ui_scrollable_wheel_enabled_set(sc, EINA_TRUE);
   wheel_object(sc, 0, 1);
   wait_timer(0.5);
   ck_assert_int_gt(efl_ui_scrollable_content_pos_get(sc).y, pos.y);
}
EFL_END_TEST

/* The scroller is gone by the time its handler returns: what the manager was
 * about to do next has to notice, which valgrind sees and nothing else does. */
static void
_delete_cb(void *data, const Efl_Event *ev)
{
   int *called = data;

   (*called)++;
   efl_del(ev->object);
}

EFL_START_TEST(efl_ui_test_scroller_deleted_from_anim_finished)
{
   Eo *win, *sc, *bx, *alive = NULL;
   int i, called = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));

   sc = efl_add(EFL_UI_SCROLLER_CLASS, win,
                efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(200, 200)));
   efl_content_set(win, sc);
   efl_wref_add(sc, &alive);

   bx = efl_add(EFL_UI_BOX_CLASS, sc,
                efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
                efl_content_set(sc, efl_added));
   for (i = 0; i < 10; i++)
     efl_add(EFL_UI_BUTTON_CLASS, bx,
             efl_text_set(efl_added, "item"),
             efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
             efl_pack(bx, efl_added));
   get_me_to_those_events(sc);

   efl_event_callback_add(sc, EFL_UI_EVENT_SCROLL_ANIM_FINISHED, _delete_cb, &called);
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 300, 200, 200), EINA_TRUE);
   wait_timer(1.0);

   ck_assert_int_eq(called, 1);
   ck_assert_ptr_eq(alive, NULL);
}
EFL_END_TEST

void efl_ui_test_scroller(TCase *tc)
{
   tcase_add_test(tc, efl_ui_test_internal_text_scroller_keeps_constructed_content);
   tcase_add_test(tc, efl_ui_test_scroller_events);
   tcase_add_test(tc, efl_ui_test_scroller_scrollbar);
   tcase_add_test(tc, efl_ui_test_scroller_connector_unbind);
   tcase_add_test(tc, efl_ui_test_scroller_wheel_enabled);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_anim_finished);
}
