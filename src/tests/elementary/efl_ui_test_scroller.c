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

typedef struct _Scroll_Counts
{
   Eina_Position2D page;
   int anim_started, anim_finished;
   int scroll_started, scroll_finished;
   int page_changed;
} Scroll_Counts;

static void
_count_cb(void *data, const Efl_Event *ev)
{
   Scroll_Counts *counts = data;

   if (ev->desc == EFL_UI_EVENT_SCROLL_ANIM_STARTED) counts->anim_started++;
   else if (ev->desc == EFL_UI_EVENT_SCROLL_ANIM_FINISHED) counts->anim_finished++;
   else if (ev->desc == EFL_UI_EVENT_SCROLL_STARTED) counts->scroll_started++;
   else if (ev->desc == EFL_UI_EVENT_SCROLL_FINISHED) counts->scroll_finished++;
   else if (ev->desc == EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED)
     {
        counts->page = *((Eina_Position2D *) ev->info);
        counts->page_changed++;
     }
}

static void
_counts_watch(Eo *sc, Scroll_Counts *counts)
{
   efl_event_callback_add(sc, EFL_UI_EVENT_SCROLL_ANIM_STARTED, _count_cb, counts);
   efl_event_callback_add(sc, EFL_UI_EVENT_SCROLL_ANIM_FINISHED, _count_cb, counts);
   efl_event_callback_add(sc, EFL_UI_EVENT_SCROLL_STARTED, _count_cb, counts);
   efl_event_callback_add(sc, EFL_UI_EVENT_SCROLL_FINISHED, _count_cb, counts);
   efl_event_callback_add(sc, EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED, _count_cb, counts);
}

/* Whatever moved it, a scroll that ends is one animation and one scroll, each
 * announced once and finished once. */
static void
_assert_one_scroll(const Scroll_Counts *counts)
{
   ck_assert_int_eq(counts->anim_started, 1);
   ck_assert_int_eq(counts->anim_finished, 1);
   ck_assert_int_eq(counts->scroll_started, 1);
   ck_assert_int_eq(counts->scroll_finished, 1);
}

/* A scroller 200 by 200 holding "full" buttons 100 long and then, unless it
 * is zero, one of last: full * 100 + last of content, down the scroller or
 * along it. */
static Eo *
_paged_scroller_along(Eo **win_out, Eina_Bool horiz, int full, int last)
{
   Eo *win, *sc, *bx;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));

   sc = efl_add(EFL_UI_SCROLLER_CLASS, win,
                efl_gfx_entity_size_set(efl_added, EINA_SIZE2D(200, 200)));
   efl_content_set(win, sc);

   bx = efl_add(EFL_UI_BOX_CLASS, sc,
                efl_ui_layout_orientation_set(efl_added,
                                              horiz ? EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL
                                                    : EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
                efl_content_set(sc, efl_added));
   for (i = 0; i <= full; i++)
     {
        int len = (i < full) ? 100 : last;

        if (!len) break;
        efl_add(EFL_UI_BUTTON_CLASS, bx,
                efl_text_set(efl_added, "item"),
                efl_gfx_hint_size_min_set(efl_added,
                                          horiz ? EINA_SIZE2D(len, 100) : EINA_SIZE2D(100, len)),
                efl_pack(bx, efl_added));
     }

   get_me_to_those_events(sc);
   *win_out = win;
   return sc;
}

static Eo *
_paged_scroller_with(Eo **win_out, int full, int last_h)
{
   return _paged_scroller_along(win_out, EINA_FALSE, full, last_h);
}

/* 1000 of content over a 200 viewport: five pages, 0 through 4. */
static Eo *
_paged_scroller_setup(Eo **win_out)
{
   return _paged_scroller_with(win_out, 10, 0);
}

/* One notch of the wheel over the scroller, far enough from the previous one
 * that no acceleration builds up. */
static void
_wheel_feed(Eo *obj, int z)
{
   static unsigned int ts = 100000;
   Evas *e = evas_object_evas_get(obj);

   ts += 1000;
   evas_event_feed_mouse_move(e, 100, 100, ts, NULL);
   evas_event_feed_mouse_wheel(e, 0, z, ts, NULL);
}

/* One notch, and the time to come to rest. */
static void
_wheel_notch(Eo *obj, int z)
{
   _wheel_feed(obj, z);
   wait_timer(1.0);
}

static void
_press(Eo *obj)
{
   Evas *e = evas_object_evas_get(obj);

   evas_event_feed_mouse_move(e, 100, 100, 300000, NULL);
   evas_event_feed_mouse_down(e, 1, 0, 300000, NULL);
}

static void
_release(Eo *obj)
{
   evas_event_feed_mouse_up(evas_object_evas_get(obj), 1, 0, 300050, NULL);
}

EFL_START_TEST(efl_ui_test_scroller_paging)
{
   Eina_Position2D page;
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   /* paging is off until asked for */
   page = efl_ui_scrollable_last_page_get(sc);
   ck_assert_int_eq(page.x, 0);
   ck_assert_int_eq(page.y, 0);

   /* one page per viewport, vertically */
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   {
      double relx = 0, rely = 0;
      efl_ui_scrollable_page_relative_get(sc, &relx, &rely);
      ck_assert(EINA_DBL_EQ(rely, 1.0));
      ck_assert(EINA_DBL_EQ(relx, 0.0));
   }

   /* 1000 of content over a 200 viewport is five pages: 0..4 */
   page = efl_ui_scrollable_last_page_get(sc);
   ck_assert_int_eq(page.y, 4);
   ck_assert_int_eq(page.x, 0);

   page = efl_ui_scrollable_current_page_get(sc);
   ck_assert_int_eq(page.y, 0);

   _counts_watch(sc, &counts);

   /* jumping to a page puts the content where that page starts */
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 2), EINA_FALSE);
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   page = efl_ui_scrollable_current_page_get(sc);
   ck_assert_int_eq(page.y, 2);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 2);

   /* asking for a page past the end lands on the last one */
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 99), EINA_FALSE);
   ecore_main_loop_iterate();
   page = efl_ui_scrollable_current_page_get(sc);
   ck_assert_int_eq(page.y, 4);

   /* an absolute page size is read back as given. The viewport is 200, so the
    * furthest the content goes is 800: pages of 100 start at 0, 100 ... 800,
    * which makes nine of them, 0..8 */
   efl_ui_scrollable_page_relative_set(sc, 0.0, 0.0);
   efl_ui_scrollable_page_size_set(sc, EINA_SIZE2D(0, 100));
   ck_assert_int_eq(efl_ui_scrollable_page_size_get(sc).h, 100);
   page = efl_ui_scrollable_last_page_get(sc);
   ck_assert_int_eq(page.y, 8);

   /* and turning paging off again reports a single page */
   efl_ui_scrollable_page_size_set(sc, EINA_SIZE2D(0, 0));
   page = efl_ui_scrollable_last_page_get(sc);
   ck_assert_int_eq(page.y, 0);

   /* a page size too big for an int is a page that is never left, not a
    * wrapped around one */
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1e12);
   ck_assert_int_eq(efl_ui_scrollable_last_page_get(sc).y, 1);
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 1), EINA_FALSE);
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 800);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_last_partial)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   /* 1050 of content over a 200 viewport: pages start at 0, 200 ... 800, and
    * the content ends 850 in, so the last page is the one that starts there */
   sc = _paged_scroller_with(&win, 10, 50);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);
   ck_assert_int_eq(efl_ui_scrollable_last_page_get(sc).y, 5);

   /* it is reached by a jump and nothing slides back from it */
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 99), EINA_FALSE);
   wait_timer(0.5);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 850);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 5);
   ck_assert_int_eq(counts.anim_started, 0);

   /* the wheel walks the pages back and forth, the partial one included */
   _wheel_notch(sc, -1);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 800);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 4);
   _wheel_notch(sc, 1);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 850);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 5);

   /* and a page slides there as it slides anywhere else */
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 0), EINA_FALSE);
   counts = (Scroll_Counts) { 0 };
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 5), EINA_TRUE);
   wait_timer(1.0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 850);
   _assert_one_scroll(&counts);
}
EFL_END_TEST

/* A scroller that has nothing to be measured against yet: no viewport, so a
 * page "one viewport" long has no size, and no content. */
static Eo *
_scroller_before_layout(Eo **win_out)
{
   Eo *win, *sc;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   sc = efl_add(EFL_UI_SCROLLER_CLASS, win);
   efl_content_set(win, sc);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);

   *win_out = win;
   return sc;
}

static void
_layout_scroller(Eo *win, Eo *sc)
{
   Eo *bx;
   int i;

   bx = efl_add(EFL_UI_BOX_CLASS, sc,
                efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
                efl_content_set(sc, efl_added));
   for (i = 0; i < 10; i++)
     efl_add(EFL_UI_BUTTON_CLASS, bx,
             efl_text_set(efl_added, "item"),
             efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
             efl_pack(bx, efl_added));

   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
   efl_gfx_entity_size_set(sc, EINA_SIZE2D(200, 200));
   get_me_to_those_events(sc);
   wait_timer(0.3);
}

/* The wish to be on the third page waits for the layout, animated or not:
 * an animated one has nowhere to slide to before it. */
static void
_assert_page_show_before_layout(Eina_Bool animation)
{
   Eo *win, *sc;

   sc = _scroller_before_layout(&win);
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 2), animation);
   _layout_scroller(win, sc);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 2);
}

EFL_START_TEST(efl_ui_test_scroller_page_show_before_layout)
{
   _assert_page_show_before_layout(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_show_before_layout_animated)
{
   _assert_page_show_before_layout(EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap)
{
   Eina_Bool horiz = EINA_TRUE, vert = EINA_FALSE;
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   efl_ui_scrollable_page_snap_get(sc, &horiz, &vert);
   ck_assert(!horiz);
   ck_assert(vert);

   /* content_pos_set is direct positioning and is left exactly where it is
    * put -- snapping is about where a released scroll comes to rest */
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 330));
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 330);

   /* an animated scroll that snaps heads for the page it will rest on, in the
    * one animation (from somewhere else, so there is a scroll to run) */
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 0));
   ecore_main_loop_iterate();
   _counts_watch(sc, &counts);
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 330, 200, 200), EINA_TRUE);
   wait_timer(1.0);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 2);
   _assert_one_scroll(&counts);

   /* with snapping off, the same scroll stays where it landed */
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_FALSE);
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 0));
   ecore_main_loop_iterate();
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 130, 200, 200), EINA_TRUE);
   wait_timer(1.0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 130);
}
EFL_END_TEST

/* Press, drag by dy in steps a frame apart, stay still for hold seconds, then
 * release: a long hold leaves no flick behind, none at all keeps all of it. */
static void
_drag_and_release(Eo *obj, int x, int y, int dy, double hold)
{
   Evas *e = evas_object_evas_get(obj);
   unsigned int ts = 100000;
   int i;

   evas_event_feed_mouse_move(e, x, y, ts, NULL);
   evas_event_feed_mouse_down(e, 1, 0, ts, NULL);
   for (i = 1; i <= 13; i++)
     {
        ts += 16;
        evas_event_feed_mouse_move(e, x, y + (i * dy / 13), ts, NULL);
        wait_timer(0.016);
     }
   if (hold > 0.0) wait_timer(hold);
   ts += (unsigned int) (hold * 1000);
   evas_event_feed_mouse_up(e, 1, 0, ts, NULL);
}

/* A drag that is let go while the scroller is held, the hold released after. */
static void
_drag_and_release_held(Eo *obj, int x, int y, int dy)
{
   Evas *e = evas_object_evas_get(obj);
   unsigned int ts = 500000;
   int i;

   evas_event_feed_mouse_move(e, x, y, ts, NULL);
   evas_event_feed_mouse_down(e, 1, 0, ts, NULL);
   for (i = 1; i <= 13; i++)
     {
        ts += 16;
        evas_event_feed_mouse_move(e, x, y - (i * dy / 13), ts, NULL);
        wait_timer(0.016);
     }
   wait_timer(0.4);
   ts += 400;
   efl_ui_scrollable_scroll_hold_set(obj, EINA_TRUE);
   evas_event_feed_mouse_up(e, 1, 0, ts, NULL);
   efl_ui_scrollable_scroll_hold_set(obj, EINA_FALSE);
   wait_timer(1.0);
}

EFL_START_TEST(efl_ui_test_scroller_page_snap_wheel)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   /* a notch of the wheel is smaller than half a page: it must still be able
    * to leave the page it is on, or a snapping scroller ignores the wheel */
   _wheel_notch(sc, 1);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 1);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 200);
   _assert_one_scroll(&counts);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 1);

   _wheel_notch(sc, -1);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_wheel_midpage)
{
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);

   /* a notch goes to the next page boundary in its direction, not to the page
    * after the nearest one: from 330 down is 400, and up is 200 */
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 330));
   ecore_main_loop_iterate();
   _wheel_notch(sc, 1);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);

   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 330));
   ecore_main_loop_iterate();
   _wheel_notch(sc, -1);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 200);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_drag)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   /* a drag released between two pages comes to rest on a page boundary */
   _drag_and_release(sc, 100, 150, -160, 0.4);
   wait_timer(1.5);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 200);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 1);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 1);
   ck_assert_int_eq(counts.scroll_started, 1);
   ck_assert_int_eq(counts.scroll_finished, 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_flick)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;
   int y;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   /* a flick keeps the content moving after the release, and the momentum
    * ends on a page boundary all the same: in one animation */
   _drag_and_release(sc, 100, 190, -180, 0.0);
   wait_timer(2.0);
   y = efl_ui_scrollable_content_pos_get(sc).y;
   ck_assert_int_gt(y, 0);
   ck_assert_int_eq(y % 200, 0);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, y / 200);
   ck_assert_int_eq(counts.page_changed, 1);
   _assert_one_scroll(&counts);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_short_flick)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   /* a flick is a gesture towards the next page however short the distance it
    * would have covered: it does not snap back to where it came from */
   _drag_and_release(sc, 100, 190, -60, 0.0);
   wait_timer(2.0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 200);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 1);
   ck_assert_int_eq(counts.page_changed, 1);
   _assert_one_scroll(&counts);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_changed_at_rest)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   /* no snapping here: the page is reported, the content left alone */
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   _counts_watch(sc, &counts);

   /* the momentum carries on after the release, and the page is the one it
    * comes to rest on, so it is reported then and not at the release */
   _drag_and_release(sc, 100, 190, -180, 0.0);
   ck_assert_int_eq(counts.scroll_finished, 0);
   ck_assert_int_eq(counts.page_changed, 0);

   wait_timer(2.0);
   ck_assert_int_eq(counts.scroll_finished, 1);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y,
                    efl_ui_scrollable_current_page_get(sc).y);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_changed_direct)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   /* direct positioning reports nothing, and what is reported is relative to
    * where the content was put: 330 is on the third page, which is where the
    * scroll to 400 that follows ends, so there is nothing to report */
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 330));
   ecore_main_loop_iterate();
   ck_assert_int_eq(counts.page_changed, 0);

   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 400, 200, 200), EINA_TRUE);
   wait_timer(1.0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   ck_assert_int_eq(counts.anim_finished, 1);
   ck_assert_int_eq(counts.page_changed, 0);

   _wheel_notch(sc, 1);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 3);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_mirrored)
{
   Eo *win, *sc;

   /* 1050 of content along a mirrored scroller: reading right to left, the
    * pages start at the right end, and the partial one is the one on the left */
   elm_config_mirrored_set(EINA_TRUE);
   sc = _paged_scroller_along(&win, EINA_TRUE, 10, 50);
   efl_ui_scrollable_page_relative_set(sc, 1.0, 0.0);

   ck_assert_int_eq(efl_ui_scrollable_last_page_get(sc).x, 5);

   /* the first page is where the content starts being read: the right end */
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 0), EINA_FALSE);
   wait_timer(0.3);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).x, 850);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).x, 0);

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(1, 0), EINA_FALSE);
   wait_timer(0.3);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).x, 650);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).x, 1);

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(99, 0), EINA_FALSE);
   wait_timer(0.3);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).x, 0);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).x, 5);

   elm_config_mirrored_set(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_looping)
{
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   efl_ui_scrollable_looping_set(sc, EINA_FALSE, EINA_TRUE);

   /* a loop has no edge for a scroll to settle against, so it does not snap;
    * the pages are still counted, over one period of the content */
   ck_assert_int_eq(efl_ui_scrollable_last_page_get(sc).y, 4);
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 330, 200, 200), EINA_TRUE);
   wait_timer(1.0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 330);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 2);

   /* and it is the loop that does it: the same scroll snaps without it */
   efl_ui_scrollable_looping_set(sc, EINA_FALSE, EINA_FALSE);
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 130, 200, 200), EINA_TRUE);
   wait_timer(1.0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 200);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_tap)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;
   int y;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 4), EINA_TRUE);
   wait_timer(0.1);
   y = efl_ui_scrollable_content_pos_get(sc).y;
   ck_assert_int_gt(y, 0);
   ck_assert_int_lt(y, 800);
   ck_assert_int_ne(y % 200, 0);

   /* a finger that stops the slide and lifts without dragging leaves the
    * content between two pages, unless the release settles it */
   _press(sc);
   _release(sc);
   ck_assert_int_eq(counts.scroll_finished, 0);
   wait_timer(1.5);

   y = efl_ui_scrollable_content_pos_get(sc).y;
   ck_assert_int_gt(y, 0);
   ck_assert_int_eq(y % 200, 0);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, y / 200);
   ck_assert_int_eq(counts.scroll_started, 1);
   ck_assert_int_eq(counts.scroll_finished, 1);
   ck_assert_int_eq(counts.anim_started, counts.anim_finished);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, y / 200);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_tap_ends_scroll)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;
   int y;

   sc = _paged_scroller_setup(&win);
   _counts_watch(sc, &counts);

   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 800, 200, 200), EINA_TRUE);
   wait_timer(0.1);

   /* the finger stops the slide, and the scroll is over when it lifts: not
    * while it is still down and might drag the content somewhere else */
   _press(sc);
   y = efl_ui_scrollable_content_pos_get(sc).y;
   ck_assert_int_eq(counts.anim_finished, 1);
   ck_assert_int_eq(counts.scroll_finished, 0);
   _release(sc);
   ck_assert_int_eq(counts.scroll_finished, 1);
   wait_timer(0.5);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, y);
   ck_assert_int_eq(counts.scroll_started, 1);
   ck_assert_int_eq(counts.scroll_finished, 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_wheel_interrupt)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   /* a second notch in the middle of the slide of the first takes over: the
    * scroll is the one, and it ends, and reports the page, where it rests */
   _wheel_feed(sc, 1);
   wait_timer(0.1);
   _wheel_feed(sc, 1);
   ck_assert_int_eq(counts.scroll_finished, 0);
   ck_assert_int_eq(counts.page_changed, 0);
   wait_timer(1.5);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 2);
   ck_assert_int_eq(counts.scroll_started, 1);
   ck_assert_int_eq(counts.scroll_finished, 1);
   ck_assert_int_eq(counts.anim_started, 2);
   ck_assert_int_eq(counts.anim_finished, 2);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 2);
}
EFL_END_TEST

/* The slide to the last page, caught between two pages. */
static void
_slide_to_last_page_until_between_pages(Eo *sc)
{
   int i, y;

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 4), EINA_TRUE);
   for (i = 0; i < 100; i++)
     {
        y = efl_ui_scrollable_content_pos_get(sc).y;
        if ((y > 0) && (y < 800) && (y % 200)) return;
        wait_timer(0.01);
     }
   ck_abort_msg("the slide never went between two pages");
}

/* A held or frozen scroller takes no notch, and no input settles it on a page,
 * as on the legacy scrollers: the notch ends the slide it stopped where it
 * is, and that is the end of the scroll. */
static void
_assert_wheel_ends_scroll_where_it_is(Eina_Bool freeze)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;
   int y;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   _slide_to_last_page_until_between_pages(sc);
   if (freeze) efl_ui_scrollable_scroll_freeze_set(sc, EINA_TRUE);
   else efl_ui_scrollable_scroll_hold_set(sc, EINA_TRUE);

   _wheel_feed(sc, 1);
   y = efl_ui_scrollable_content_pos_get(sc).y;
   ck_assert_int_gt(y, 0);
   ck_assert_int_lt(y, 800);
   ck_assert_int_ne(y % 200, 0);
   ck_assert_int_eq(counts.scroll_finished, 1);

   wait_timer(1.0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, y);
   ck_assert_int_eq(counts.scroll_started, 1);
   ck_assert_int_eq(counts.scroll_finished, 1);
   ck_assert_int_eq(counts.anim_started, 1);
   ck_assert_int_eq(counts.anim_finished, 1);
}

EFL_START_TEST(efl_ui_test_scroller_page_snap_wheel_held)
{
   _assert_wheel_ends_scroll_where_it_is(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_wheel_frozen)
{
   _assert_wheel_ends_scroll_where_it_is(EINA_TRUE);
}
EFL_END_TEST

/* Same for a tap: while held, it does not take the content to a page. */
EFL_START_TEST(efl_ui_test_scroller_page_snap_tap_held)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;
   int y;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   _slide_to_last_page_until_between_pages(sc);
   efl_ui_scrollable_scroll_hold_set(sc, EINA_TRUE);

   _press(sc);
   y = efl_ui_scrollable_content_pos_get(sc).y;
   _release(sc);
   wait_timer(1.0);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, y);
   ck_assert_int_ne(y % 200, 0);
   ck_assert_int_eq(counts.scroll_started, 1);
   ck_assert_int_eq(counts.scroll_finished, 1);
}
EFL_END_TEST

/* The window would size its content back to its own size. */
static void
_viewport_height_set(Eo *win, Eo *sc, int h)
{
   efl_content_unset(win);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, h + 50));
   efl_gfx_entity_size_set(sc, EINA_SIZE2D(200, h));
   wait_timer(1.0);
}

/* The viewport changes size, and the window lays it out, without the main loop
 * getting to run what that asks for. */
static void
_viewport_height_calc(Eo *win, Eo *sc, int h)
{
   efl_content_unset(win);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, h + 50));
   efl_gfx_entity_size_set(sc, EINA_SIZE2D(200, h));
   evas_smart_objects_calculate(evas_object_evas_get(sc));
   evas_smart_objects_calculate(evas_object_evas_get(sc));
}

/* Pages are a viewport long and only the vertical axis snaps: three notches of
 * the wheel put the scroller on its fourth page, at 600. */
static Eo *
_paged_scroller_at_page_3(Eo **win_out)
{
   Eo *sc = _paged_scroller_setup(win_out);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _wheel_notch(sc, 1);
   _wheel_notch(sc, 1);
   _wheel_notch(sc, 1);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 600);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);

   return sc;
}

/* The wheel and the page of the same viewport: a notch is a page, then the
 * viewport changes size, and the page is the one it was. */
static void
_assert_page_kept_on_resize(Eina_Bool by_page_show)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   if (by_page_show)
     {
        efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 3), EINA_FALSE);
        wait_timer(0.3);
     }
   else
     {
        _wheel_notch(sc, 1);
        _wheel_notch(sc, 1);
        _wheel_notch(sc, 1);
     }
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 600);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);

   _counts_watch(sc, &counts);
   _viewport_height_set(win, sc, 250);

   /* pages are 250 long now: the fourth starts at 750 */
   ck_assert_int_eq(efl_ui_scrollable_viewport_geometry_get(sc).h, 250);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 750);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);
   ck_assert_int_eq(counts.page_changed, 0);

   /* and when the page is no longer there, the last one is, and says so */
   _viewport_height_set(win, sc, 400);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 600);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 2);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 2);
}

EFL_START_TEST(efl_ui_test_scroller_page_resize_wheel)
{
   _assert_page_kept_on_resize(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_resize_page_show)
{
   _assert_page_kept_on_resize(EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_resize_content)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc, *bx;

   /* 1050 of content, and the scroll is on the last page, which starts 850 in */
   sc = _paged_scroller_with(&win, 10, 50);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 850, 200, 200), EINA_TRUE);
   wait_timer(1.0);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 850);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 5);

   /* more content: the last page starts 100 further on, and it is the page
    * that is kept, not the 850 pixels, which have become the page before */
   _counts_watch(sc, &counts);
   bx = efl_content_get(sc);
   efl_add(EFL_UI_BUTTON_CLASS, bx,
           efl_text_set(efl_added, "item"),
           efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
           efl_pack(bx, efl_added));
   wait_timer(0.5);

   ck_assert_int_eq(efl_ui_scrollable_content_size_get(sc).h, 1150);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 950);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 5);
   ck_assert_int_eq(counts.page_changed, 0);
}
EFL_END_TEST

/* The viewport changes size while a slide to a page runs: the slide was
 * heading for that page, which is where the scroll ends. */
EFL_START_TEST(efl_ui_test_scroller_page_resize_during_slide)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 2), EINA_TRUE);
   wait_timer(0.05);
   efl_content_unset(win);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));
   efl_gfx_entity_size_set(sc, EINA_SIZE2D(200, 250));
   wait_timer(0.05);

   /* the resize waits: the slide it found is still the scroll under way */
   ck_assert_int_eq(efl_ui_scrollable_viewport_geometry_get(sc).h, 250);
   ck_assert_int_eq(counts.anim_started, 1);
   ck_assert_int_eq(counts.anim_finished, 0);
   ck_assert_int_eq(counts.scroll_finished, 0);
   ck_assert_int_lt(efl_ui_scrollable_content_pos_get(sc).y, 500);
   wait_timer(1.5);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 500);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 2);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 2);
   _assert_one_scroll(&counts);
}
EFL_END_TEST

/* A finger that is down while the viewport changes size keeps the page it
 * found: where it lifts, the content is on the start of that page. */
EFL_START_TEST(efl_ui_test_scroller_page_resize_while_pressed)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _wheel_notch(sc, 1);
   _wheel_notch(sc, 1);
   _wheel_notch(sc, 1);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 600);
   _counts_watch(sc, &counts);

   _press(sc);
   efl_content_unset(win);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));
   efl_gfx_entity_size_set(sc, EINA_SIZE2D(200, 250));
   wait_timer(0.5);

   /* the content stays under the finger until it lifts */
   ck_assert_int_eq(efl_ui_scrollable_viewport_geometry_get(sc).h, 250);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 600);
   _release(sc);
   wait_timer(1.0);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 750);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);
   ck_assert_int_eq(counts.page_changed, 0);
}
EFL_END_TEST

/* The viewport grows under a slide, and the slide is interrupted by a jump:
 * the jump is where the scroller is from then on, and the page it names the
 * one that is kept. The slide, which was heading for the page that the
 * resize waited with, has nothing left to say. */
static void
_assert_jump_during_resized_slide(Eina_Bool by_page_show)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 3), EINA_TRUE);
   wait_timer(0.05);
   efl_content_unset(win);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));
   efl_gfx_entity_size_set(sc, EINA_SIZE2D(200, 250));
   wait_timer(0.05);
   ck_assert_int_eq(counts.scroll_finished, 0);

   if (by_page_show)
     efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 1), EINA_FALSE);
   else
     efl_ui_scrollable_scroll(sc, EINA_RECT(0, 250, 200, 250), EINA_FALSE);
   wait_timer(1.0);

   ck_assert_int_eq(efl_ui_scrollable_viewport_geometry_get(sc).h, 250);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 250);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 1);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 1);
   ck_assert_int_eq(counts.scroll_finished, 1);

   /* and it is the page that the next resize keeps */
   _viewport_height_set(win, sc, 200);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 200);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 1);
}

EFL_START_TEST(efl_ui_test_scroller_page_resize_during_slide_page_show)
{
   _assert_jump_during_resized_slide(EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_resize_during_slide_scroll)
{
   _assert_jump_during_resized_slide(EINA_FALSE);
}
EFL_END_TEST

/* Between the layout that learns of the new size and the job that keeps the
 * page, the pixels are measured against pages that are gone: the page that
 * will be kept is the one to answer with. */
EFL_START_TEST(efl_ui_test_scroller_page_resize_current_page)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_at_page_3(&win);
   _counts_watch(sc, &counts);

   _viewport_height_calc(win, sc, 250);
   ck_assert_int_eq(efl_ui_scrollable_viewport_geometry_get(sc).h, 250);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 600);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);

   wait_timer(0.5);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 750);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);
   ck_assert_int_eq(counts.page_changed, 0);
}
EFL_END_TEST

/* Setting the position directly in that gap is not undone by the job: where
 * the content was put is the page that is kept. */
EFL_START_TEST(efl_ui_test_scroller_page_resize_content_pos)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_at_page_3(&win);
   _counts_watch(sc, &counts);

   _viewport_height_calc(win, sc, 250);
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 0));
   wait_timer(0.5);

   ck_assert_int_eq(efl_ui_scrollable_viewport_geometry_get(sc).h, 250);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 0);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 0);
   ck_assert_int_eq(counts.page_changed, 0);
}
EFL_END_TEST

/* Pages are a viewport long, and no axis snaps: a resize still keeps the
 * page the content was on, but a jump to a place that is not the start of a
 * page is where the content is from then on. */
static Eo *
_unsnapped_scroller_at_600(Eo **win_out)
{
   Eo *sc = _paged_scroller_setup(win_out);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_FALSE);
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 600));
   wait_timer(0.3);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);

   return sc;
}

EFL_START_TEST(efl_ui_test_scroller_page_resize_jump_unaligned)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _unsnapped_scroller_at_600(&win);
   _counts_watch(sc, &counts);

   _viewport_height_calc(win, sc, 250);
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 330, 200, 250), EINA_FALSE);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 330);
   wait_timer(0.5);

   ck_assert_int_eq(efl_ui_scrollable_viewport_geometry_get(sc).h, 250);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 330);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 1);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_resize_jump_unaligned_during_slide)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _unsnapped_scroller_at_600(&win);
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 0));
   wait_timer(0.3);
   _counts_watch(sc, &counts);

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 3), EINA_TRUE);
   wait_timer(0.05);
   efl_content_unset(win);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));
   efl_gfx_entity_size_set(sc, EINA_SIZE2D(200, 250));
   wait_timer(0.05);
   ck_assert_int_eq(counts.scroll_finished, 0);

   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 330, 200, 250), EINA_FALSE);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 330);
   wait_timer(1.0);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 330);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 1);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 1);
   ck_assert_int_eq(counts.scroll_finished, 1);
}
EFL_END_TEST

/* Turning the scroller over is not a position that the caller chose: the
 * resize that waited is applied all the same. */
EFL_START_TEST(efl_ui_test_scroller_page_resize_mirrored)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_at_page_3(&win);
   _counts_watch(sc, &counts);

   _viewport_height_calc(win, sc, 250);
   efl_ui_mirrored_automatic_set(sc, EINA_FALSE);
   efl_ui_mirrored_set(sc, EINA_TRUE);
   wait_timer(0.5);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 750);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);
   ck_assert_int_eq(counts.page_changed, 0);
}
EFL_END_TEST

/* The user takes hold of the scrollbar while a resize waits for its job: the
 * bar is where the content is from then on. */
EFL_START_TEST(efl_ui_test_scroller_page_resize_bar_drag)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc, *edje;

   sc = _paged_scroller_at_page_3(&win);
   edje = elm_layout_edje_get(sc);
   ck_assert_ptr_ne(edje, NULL);
   _counts_watch(sc, &counts);

   _viewport_height_calc(win, sc, 250);
   edje_object_signal_emit(edje, "drag,start", "efl.draggable.vertical_bar");
   edje_object_part_drag_value_set(edje, "efl.draggable.vertical_bar", 0.0, 0.0);
   edje_object_message_signal_process(edje);
   edje_object_signal_emit(edje, "drag,stop", "efl.draggable.vertical_bar");
   edje_object_message_signal_process(edje);
   wait_timer(0.5);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 0);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 0);
}
EFL_END_TEST

/* A drag let go while the scroller is held is the end of that scroll: the
 * pages are followed again afterwards, and a resize keeps the page. */
EFL_START_TEST(efl_ui_test_scroller_page_resize_after_held_release)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   _drag_and_release_held(sc, 100, 150, 100);
   ck_assert_int_eq(counts.scroll_started, 1);

   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 600));
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);
   _viewport_height_set(win, sc, 250);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 750);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 3);
}
EFL_END_TEST

/* The pages are measured against the size of the viewport: where it is on the
 * screen is none of their business. */
EFL_START_TEST(efl_ui_test_scroller_page_not_resized_by_move)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 330));
   wait_timer(0.3);
   _counts_watch(sc, &counts);

   efl_content_unset(win);
   efl_gfx_entity_position_set(sc, EINA_POSITION2D(40, 30));
   wait_timer(0.5);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 330);
   ck_assert_int_eq(counts.page_changed, 0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_scroll_jump)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   _counts_watch(sc, &counts);

   /* a scroll without animation ends on the page nearest to what was asked
    * for, and reports it, there being nothing for it to slide through */
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 430, 200, 200), EINA_FALSE);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 2);
   ck_assert_int_eq(counts.page_changed, 1);
   ck_assert_int_eq(counts.page.y, 2);
   ck_assert_int_eq(counts.anim_started, 0);

   /* a region that is in view already is settled on a page too */
   efl_ui_scrollable_content_pos_set(sc, EINA_POSITION2D(0, 330));
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 330, 200, 200), EINA_FALSE);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   ck_assert_int_eq(counts.page_changed, 1);

   /* where nothing snaps it goes where it was asked to, and still reports */
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_FALSE);
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 130, 200, 200), EINA_FALSE);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 130);
   ck_assert_int_eq(counts.page_changed, 2);
   ck_assert_int_eq(counts.page.y, 1);
}
EFL_END_TEST

static void
_key_feed(Eo *obj, const char *key)
{
   Evas *e = evas_object_evas_get(obj);

   evas_event_feed_key_down(e, key, key, key, key, 0, NULL);
   evas_event_feed_key_up(e, key, key, key, key, 0, NULL);
   wait_timer(1.0);
}

EFL_START_TEST(efl_ui_test_scroller_page_snap_keyboard)
{
   Scroll_Counts counts = { 0 };
   Eo *win, *sc;

   sc = _paged_scroller_setup(&win);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   /* the keys go to the focus first, so there has to be nothing to focus */
   efl_ui_widget_disabled_set(efl_content_get(sc), EINA_TRUE);
   efl_ui_focus_util_focus(sc);
   _counts_watch(sc, &counts);

   /* a step of the keyboard would be undone by the snap: it turns the page */
   _key_feed(sc, "Down");
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 200);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 1);
   ck_assert_int_eq(counts.page_changed, 1);
   _assert_one_scroll(&counts);

   _key_feed(sc, "Down");
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   _key_feed(sc, "Up");
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 200);

   /* where it does not snap, it steps as it always did */
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_FALSE);
   _key_feed(sc, "Down");
   ck_assert_int_gt(efl_ui_scrollable_content_pos_get(sc).y, 200);
   ck_assert_int_lt(efl_ui_scrollable_content_pos_get(sc).y, 400);
}
EFL_END_TEST

/* A key that repeats while the page of the first press slides in goes on from
 * the page that slide is heading for, not from the one it has left behind. */
EFL_START_TEST(efl_ui_test_scroller_page_snap_keyboard_repeat)
{
   Eo *win, *sc;
   Evas *e;

   sc = _paged_scroller_setup(&win);
   e = evas_object_evas_get(sc);

   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   efl_ui_widget_disabled_set(efl_content_get(sc), EINA_TRUE);
   efl_ui_focus_util_focus(sc);

   evas_event_feed_key_down(e, "Down", "Down", "Down", "Down", 0, NULL);
   evas_event_feed_key_up(e, "Down", "Down", "Down", "Down", 0, NULL);
   evas_event_feed_key_down(e, "Down", "Down", "Down", "Down", 0, NULL);
   evas_event_feed_key_up(e, "Down", "Down", "Down", "Down", 0, NULL);
   wait_timer(1.5);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).y, 400);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).y, 2);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_page_snap_keyboard_mirrored)
{
   Eo *win, *sc;

   /* the page after the first is further left when mirrored, which is where
    * the left key goes: towards the start of the content */
   elm_config_mirrored_set(EINA_TRUE);
   sc = _paged_scroller_along(&win, EINA_TRUE, 10, 50);
   efl_ui_scrollable_page_relative_set(sc, 1.0, 0.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_TRUE, EINA_FALSE);
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 0), EINA_FALSE);
   wait_timer(0.3);
   efl_ui_widget_disabled_set(efl_content_get(sc), EINA_TRUE);
   efl_ui_focus_util_focus(sc);

   _key_feed(sc, "Left");
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).x, 650);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).x, 1);
   _key_feed(sc, "Right");
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(sc).x, 850);
   ck_assert_int_eq(efl_ui_scrollable_current_page_get(sc).x, 0);

   elm_config_mirrored_set(EINA_FALSE);
}
EFL_END_TEST

static void
_assert_deleted_from(const Efl_Event_Description *desc)
{
   Eo *win, *sc, *alive = NULL;
   int called = 0;

   sc = _paged_scroller_setup(&win);
   efl_wref_add(sc, &alive);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);
   efl_event_callback_add(sc, desc, _delete_cb, &called);

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 2), EINA_TRUE);
   wait_timer(1.0);

   ck_assert_int_eq(called, 1);
   ck_assert_ptr_eq(alive, NULL);
}

EFL_START_TEST(efl_ui_test_scroller_deleted_from_page_changed)
{
   _assert_deleted_from(EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_deleted_from_page_changed_release)
{
   Eo *win, *sc, *alive = NULL;
   int called = 0;

   sc = _paged_scroller_setup(&win);
   efl_wref_add(sc, &alive);

   /* pages only report here: the release comes to rest where it is, and the
    * page is reported from inside the release itself */
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_event_callback_add(sc, EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED, _delete_cb, &called);

   _drag_and_release(sc, 100, 150, -160, 0.4);
   wait_timer(0.5);

   ck_assert_int_eq(called, 1);
   ck_assert_ptr_eq(alive, NULL);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_deleted_from_scroll_finished)
{
   _assert_deleted_from(EFL_UI_EVENT_SCROLL_FINISHED);
}
EFL_END_TEST

/* Whatever interrupts a slide to the last page, a handler of what that
 * reports may delete the scroller, and the interrupter has to notice. */
static void
_interrupt_by_wheel(Eo *sc)
{
   _wheel_feed(sc, 1);
}

static void
_interrupt_by_press(Eo *sc)
{
   _press(sc);
}

static void
_interrupt_by_scroll(Eo *sc)
{
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 0, 200, 200), EINA_TRUE);
}

static void
_interrupt_by_jump(Eo *sc)
{
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 430, 200, 200), EINA_FALSE);
}

static void
_assert_deleted_when_interrupted(const Efl_Event_Description *desc,
                                 void (*interrupt)(Eo *sc))
{
   Eo *win, *sc, *alive = NULL;
   int called = 0;

   sc = _paged_scroller_setup(&win);
   efl_wref_add(sc, &alive);
   efl_ui_scrollable_page_relative_set(sc, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(sc, EINA_FALSE, EINA_TRUE);

   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 4), EINA_TRUE);
   wait_timer(0.1);
   efl_event_callback_add(sc, desc, _delete_cb, &called);
   interrupt(sc);
   wait_timer(1.5);

   ck_assert_int_eq(called, 1);
   ck_assert_ptr_eq(alive, NULL);
}

EFL_START_TEST(efl_ui_test_scroller_deleted_from_anim_finished_by_wheel)
{
   _assert_deleted_when_interrupted(EFL_UI_EVENT_SCROLL_ANIM_FINISHED, _interrupt_by_wheel);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_deleted_from_anim_finished_by_press)
{
   _assert_deleted_when_interrupted(EFL_UI_EVENT_SCROLL_ANIM_FINISHED, _interrupt_by_press);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_deleted_from_anim_finished_by_scroll)
{
   _assert_deleted_when_interrupted(EFL_UI_EVENT_SCROLL_ANIM_FINISHED, _interrupt_by_scroll);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_deleted_from_anim_finished_by_jump)
{
   _assert_deleted_when_interrupted(EFL_UI_EVENT_SCROLL_ANIM_FINISHED, _interrupt_by_jump);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_deleted_from_page_changed_by_wheel)
{
   _assert_deleted_when_interrupted(EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED, _interrupt_by_wheel);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_deleted_from_page_changed_by_jump)
{
   _assert_deleted_when_interrupted(EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED, _interrupt_by_jump);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_scroller_deleted_from_scroll_finished_by_jump)
{
   _assert_deleted_when_interrupted(EFL_UI_EVENT_SCROLL_FINISHED, _interrupt_by_jump);
}
EFL_END_TEST

/* A held scroller takes no notch, but the notch ends the slide it stopped,
 * and that end is reported from inside the post event callback of the wheel,
 * which carries on with the manager. */
EFL_START_TEST(efl_ui_test_scroller_deleted_from_scroll_finished_by_held_wheel)
{
   Eo *win, *sc, *alive = NULL;
   int called = 0;

   sc = _paged_scroller_setup(&win);
   efl_wref_add(sc, &alive);
   efl_ui_scrollable_scroll(sc, EINA_RECT(0, 800, 200, 200), EINA_TRUE);
   wait_timer(0.1);
   efl_ui_scrollable_scroll_hold_set(sc, EINA_TRUE);
   efl_event_callback_add(sc, EFL_UI_EVENT_SCROLL_FINISHED, _delete_cb, &called);
   _wheel_feed(sc, 1);
   wait_timer(0.5);

   ck_assert_int_eq(called, 1);
   ck_assert_ptr_eq(alive, NULL);
}
EFL_END_TEST

/* The page that waited for the layout is shown from inside the callbacks of
 * the pan that resize the content, which carry on with the manager. */
EFL_START_TEST(efl_ui_test_scroller_deleted_from_deferred_page_show)
{
   Eo *win, *sc, *alive = NULL;
   int called = 0;

   sc = _scroller_before_layout(&win);
   efl_wref_add(sc, &alive);
   efl_event_callback_add(sc, EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED, _delete_cb, &called);
   efl_ui_scrollable_page_show(sc, EINA_POSITION2D(0, 2), EINA_FALSE);
   _layout_scroller(win, sc);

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
   tcase_add_test(tc, efl_ui_test_scroller_paging);
   tcase_add_test(tc, efl_ui_test_scroller_page_last_partial);
   tcase_add_test(tc, efl_ui_test_scroller_page_show_before_layout);
   tcase_add_test(tc, efl_ui_test_scroller_page_show_before_layout_animated);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_wheel);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_wheel_midpage);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_drag);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_flick);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_short_flick);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_tap);
   tcase_add_test(tc, efl_ui_test_scroller_tap_ends_scroll);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_wheel_interrupt);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_wheel_held);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_wheel_frozen);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_tap_held);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_wheel);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_page_show);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_content);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_during_slide);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_during_slide_page_show);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_during_slide_scroll);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_current_page);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_content_pos);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_jump_unaligned);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_jump_unaligned_during_slide);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_mirrored);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_bar_drag);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_while_pressed);
   tcase_add_test(tc, efl_ui_test_scroller_page_resize_after_held_release);
   tcase_add_test(tc, efl_ui_test_scroller_page_not_resized_by_move);
   tcase_add_test(tc, efl_ui_test_scroller_page_scroll_jump);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_keyboard);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_keyboard_repeat);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_keyboard_mirrored);
   tcase_add_test(tc, efl_ui_test_scroller_page_changed_at_rest);
   tcase_add_test(tc, efl_ui_test_scroller_page_changed_direct);
   tcase_add_test(tc, efl_ui_test_scroller_page_mirrored);
   tcase_add_test(tc, efl_ui_test_scroller_page_snap_looping);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_page_changed);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_page_changed_release);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_scroll_finished);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_anim_finished_by_wheel);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_anim_finished_by_press);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_anim_finished_by_scroll);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_anim_finished_by_jump);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_page_changed_by_wheel);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_page_changed_by_jump);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_scroll_finished_by_jump);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_scroll_finished_by_held_wheel);
   tcase_add_test(tc, efl_ui_test_scroller_deleted_from_deferred_page_show);
}
