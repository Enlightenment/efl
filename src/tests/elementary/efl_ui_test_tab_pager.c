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

static Eina_Bool
_tab_selected(Eo *page)
{
   return efl_ui_selectable_selected_get(efl_ui_tab_page_tab_bar_item_get(page));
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

EFL_START_TEST(efl_ui_tab_pager_selection_follows_pages)
{
   Eo *p = _page_add(), *q = _page_add(), *r = _page_add();

   efl_pack_end(pager, p);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), p);
   efl_pack_end(pager, q);
   efl_pack_end(pager, r);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), p);

   efl_ui_selectable_selected_set(q, EINA_TRUE);
   efl_pack_unpack(pager, q);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), p);
   ck_assert(!_tab_selected(q));
   efl_pack_end(pager, q);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), p);

   // the selected page deleted, not unpacked first
   efl_ui_selectable_selected_set(r, EINA_TRUE);
   efl_del(r);
   ck_assert_ptr_nonnull(efl_ui_selectable_last_selected_get(pager));
   ck_assert(_tab_selected(efl_ui_selectable_last_selected_get(pager)));

   efl_pack_unpack_at(pager, 0);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), q);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_tab_pager_deselection_stands)
{
   Eo *p = _page_add(), *q = _page_add(), *r = _page_add();

   efl_pack_end(pager, p);
   efl_pack_end(pager, q);
   efl_ui_selectable_selected_set(p, EINA_FALSE);
   efl_pack_end(pager, r);
   efl_pack_unpack(pager, q);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), NULL);

   // until another page is shown
   efl_pack_unpack(pager, p);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), r);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_tab_pager_deselected_in_transition)
{
   Eo *p = _page_add(), *q = _page_add();

   efl_ui_tab_pager_spotlight_manager_set(pager, efl_new(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS));
   efl_pack_end(pager, p);
   efl_pack_end(pager, q);
   efl_ui_selectable_selected_set(q, EINA_TRUE);
   suite_main_loop_begin_for(0.1);
   efl_ui_selectable_selected_set(q, EINA_FALSE);
   suite_main_loop_begin_for(1.0);

   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), NULL);
}
EFL_END_TEST

// The fallback takes the place of the selected page, however it is removed.
EFL_START_TEST(efl_ui_tab_pager_fallback_on_removal)
{
   for (int how = 0; how < 3; how++)
     {
        Eo *p = _page_add(), *q = _page_add(), *r = _page_add(), *s = _page_add();

        efl_pack_end(pager, p);
        efl_pack_end(pager, q);
        efl_pack_end(pager, s);
        efl_pack_end(pager, r);
        efl_ui_selectable_fallback_selection_set(pager, r);
        efl_ui_selectable_selected_set(q, EINA_TRUE);

        if (how == 0) efl_pack_unpack(pager, q);
        else if (how == 1) efl_pack_unpack_at(pager, 1);
        else efl_del(q);

        ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), r);
        ck_assert(efl_gfx_entity_visible_get(r));
        efl_pack_clear(pager);
     }
}
EFL_END_TEST

EFL_START_TEST(efl_ui_tab_pager_emptied)
{
   for (int how = 0; how < 4; how++)
     {
        Eo *p = _page_add();
        int changes = 0;

        efl_pack_end(pager, p);
        efl_event_callback_add(pager, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                               _count_events, &changes);
        if (how == 0) efl_pack_unpack(pager, p);
        else if (how == 1) efl_pack_unpack_all(pager);
        else if (how == 2) efl_pack_clear(pager);
        else efl_del(p);

        ck_assert_int_eq(changes, 1);
        ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), NULL);
        efl_event_callback_del(pager, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                               _count_events, &changes);
     }
}
EFL_END_TEST

// A page packed as selected is the one selected, and shown.
EFL_START_TEST(efl_ui_tab_pager_pack_selected)
{
   Eo *p = _page_add(), *q = _page_add();

   efl_pack_end(pager, p);
   efl_ui_selectable_selected_set(q, EINA_TRUE);
   efl_pack_end(pager, q);

   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(pager), q);
   ck_assert(!_tab_selected(p));
   ck_assert(efl_gfx_entity_visible_get(q));
   ck_assert(!efl_gfx_entity_visible_get(p));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_tab_pager_no_manager)
{
   efl_ui_tab_pager_spotlight_manager_set(pager, efl_new(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS));
   efl_ui_tab_pager_spotlight_manager_set(pager, NULL);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_tab_bar_default_item_icon)
{
   Eo *item = efl_add(EFL_UI_TAB_BAR_DEFAULT_ITEM_CLASS, win);

   efl_ui_tab_bar_default_item_icon_set(item, "home");
   efl_ui_tab_bar_default_item_icon_set(item, "folder");
   ck_assert_str_eq(efl_ui_tab_bar_default_item_icon_get(item), "folder");
   efl_del(item);
}
EFL_END_TEST

void efl_ui_test_tab_pager(TCase *tc)
{
   tcase_add_checked_fixture(tc, fail_on_errors_setup, fail_on_errors_teardown);
   tcase_add_checked_fixture(tc, _tab_pager_setup, NULL);
   tcase_add_test(tc, efl_ui_tab_pager_pack_adds_tab);
   tcase_add_test(tc, efl_ui_tab_pager_selection_changed);
   tcase_add_test(tc, efl_ui_tab_pager_page_selectable);
   tcase_add_test(tc, efl_ui_tab_pager_selection_follows_pages);
   tcase_add_test(tc, efl_ui_tab_pager_deselection_stands);
   tcase_add_test(tc, efl_ui_tab_pager_deselected_in_transition);
   tcase_add_test(tc, efl_ui_tab_pager_fallback_on_removal);
   tcase_add_test(tc, efl_ui_tab_pager_emptied);
   tcase_add_test(tc, efl_ui_tab_pager_pack_selected);
   tcase_add_test(tc, efl_ui_tab_pager_no_manager);
   tcase_add_test(tc, efl_ui_tab_bar_default_item_icon);
}
