#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include "efl_ui_suite.h"

static Efl_Ui_Win *win;
static Efl_Ui_Tab_Pager *pager;

static void
_tab_pager_setup(void)
{
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   pager = efl_add(EFL_UI_TAB_PAGER_CLASS, win,
                   efl_content_set(win, efl_added));
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
}

static Eo *
_page_add(void)
{
   return efl_add(EFL_UI_TAB_PAGE_CLASS, pager);
}

static void
_count_events(void *data, const Efl_Event *ev EINA_UNUSED)
{
   (*(int *)data)++;
}

EFL_START_TEST(efl_ui_tab_pager_pack_adds_tab)
{
   Eo *page = _page_add();

   ck_assert(efl_pack(pager, page));
   ck_assert_int_eq(efl_content_count(pager), 1);
   ck_assert_int_eq(efl_content_count(efl_ui_tab_pager_tab_bar_get(pager)), 1);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_tab_pager_selection_changed)
{
   Eo *p = _page_add(), *q = _page_add();
   int changes = 0;

   efl_pack_end(pager, p);
   efl_pack_end(pager, q);
   efl_event_callback_add(pager, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                          _count_events, &changes);
   efl_ui_selectable_selected_set(efl_ui_tab_page_tab_bar_item_get(q), EINA_TRUE);

   ck_assert_int_eq(changes, 1);
}
EFL_END_TEST

// What the pager selects are its pages, and they answer as selectables.
EFL_START_TEST(efl_ui_tab_pager_page_selectable)
{
   Eo *p = _page_add(), *q = _page_add();
   int changes = 0;

   efl_pack_end(pager, p);
   efl_pack_end(pager, q);
   ck_assert(efl_isa(q, EFL_UI_SELECTABLE_INTERFACE));
   efl_event_callback_add(q, EFL_UI_EVENT_SELECTED_CHANGED, _count_events, &changes);

   efl_ui_selectable_selected_set(q, EINA_TRUE);
   ck_assert(efl_ui_selectable_selected_get(q));
   ck_assert(!efl_ui_selectable_selected_get(p));
   ck_assert_int_eq(changes, 1);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), q);
   ck_assert(efl_gfx_entity_visible_get(q));
   ck_assert(!efl_gfx_entity_visible_get(p));

   efl_ui_selectable_fallback_selection_set(pager, p);
   ck_assert_ptr_eq(efl_ui_selectable_fallback_selection_get(pager), p);
   efl_ui_selectable_selected_set(q, EINA_FALSE);
   ck_assert(efl_ui_selectable_selected_get(p));
   ck_assert_int_eq(changes, 2);
}
EFL_END_TEST

void efl_ui_test_tab_pager(TCase *tc)
{
   tcase_add_checked_fixture(tc, fail_on_errors_setup, fail_on_errors_teardown);
   tcase_add_checked_fixture(tc, _tab_pager_setup, NULL);
   tcase_add_test(tc, efl_ui_tab_pager_pack_adds_tab);
   tcase_add_test(tc, efl_ui_tab_pager_selection_changed);
   tcase_add_test(tc, efl_ui_tab_pager_page_selectable);
}
