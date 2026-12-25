#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Elementary.h>
#include "elm_suite.h"

static void
_model_selected(void *data, const Efl_Event *ev)
{
   Eo **selected = data;

   *selected = ev->info;
}

/* A child that leaves the model leaves the list, and only that one does. */
EFL_START_TEST(elm_view_list_child_removed)
{
   Evas_Object *win, *genlist;
   Eo *view, *model, *rows[3], *selected = NULL;
   Elm_Object_Item *item;
   int i;

   win = win_add(NULL, "view_list", ELM_WIN_BASIC);
   genlist = elm_genlist_add(win);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   for (i = 0; i < 3; i++)
     {
        rows[i] = efl_model_child_add(model);
     }
   view = efl_add(ELM_VIEW_LIST_CLASS, win,
                  elm_view_list_genlist_set(efl_added, genlist, ELM_GENLIST_ITEM_NONE,
                                            "default"));
   elm_view_list_model_set(view, model);
   for (i = 0; (i < 20) && (elm_genlist_items_count(genlist) < 3); i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 3);
   efl_event_callback_add(view, ELM_VIEW_LIST_EVENT_MODEL_SELECTED, _model_selected,
                          &selected);

   efl_model_child_del(model, rows[1]);
   ecore_main_loop_iterate();
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 2);
   item = elm_genlist_first_item_get(genlist);
   elm_genlist_item_selected_set(item, EINA_TRUE);
   ck_assert_ptr_eq(selected, rows[0]);
   elm_genlist_item_selected_set(elm_genlist_item_next_get(item), EINA_TRUE);
   ck_assert_ptr_eq(selected, rows[2]);

   efl_model_child_del(model, rows[0]);
   ecore_main_loop_iterate();
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 1);

   efl_del(view);
}
EFL_END_TEST

void elm_test_view_list(TCase *tc)
{
   tcase_add_test(tc, elm_view_list_child_removed);
}
