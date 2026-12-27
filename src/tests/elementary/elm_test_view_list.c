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
EFL_START_TEST(elm_view_list_row_leaves)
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
   for (i = 0; (i < 20) && (elm_genlist_items_count(genlist) != 2); i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 2);
   item = elm_genlist_first_item_get(genlist);
   elm_genlist_item_selected_set(item, EINA_TRUE);
   ck_assert_ptr_eq(selected, rows[0]);
   elm_genlist_item_selected_set(elm_genlist_item_next_get(item), EINA_TRUE);
   ck_assert_ptr_eq(selected, rows[2]);

   efl_model_child_del(model, rows[0]);
   for (i = 0; (i < 20) && (elm_genlist_items_count(genlist) != 1); i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 1);

   efl_del(view);
}
EFL_END_TEST

static void
_row_add(Eo *model, const char *name)
{
   Eo *row = efl_model_child_add(model);

   efl_model_property_set(row, "name", eina_value_string_new(name));
}

static const char *
_item_name(Elm_Object_Item *item, Eo **selected)
{
   static char name[64];
   Eina_Value *value;
   char *str;

   *selected = NULL;
   elm_genlist_item_selected_set(item, EINA_TRUE);
   ck_assert_ptr_ne(*selected, NULL);
   value = efl_model_property_get(*selected, "name");
   str = eina_value_to_string(value);
   eina_strlcpy(name, str, sizeof (name));
   free(str);
   eina_value_free(value);

   return name;
}

/* A child that comes in front of others is listed there. */
EFL_START_TEST(elm_view_list_child_placed)
{
   Evas_Object *win, *genlist;
   Eo *view, *model, *sorted, *selected = NULL;
   Elm_Object_Item *item;
   int i;

   win = win_add(NULL, "view_list", ELM_WIN_BASIC);
   genlist = elm_genlist_add(win);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   _row_add(model, "b");
   _row_add(model, "c");
   sorted = efl_add(EFL_SORTED_MODEL_CLASS, win,
                    efl_ui_view_model_set(efl_added, model));
   efl_sortable_model_sort_key_append(sorted, "name", EINA_FALSE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   view = efl_add(ELM_VIEW_LIST_CLASS, win,
                  elm_view_list_genlist_set(efl_added, genlist, ELM_GENLIST_ITEM_NONE,
                                            "default"));
   elm_view_list_model_set(view, sorted);
   for (i = 0; (i < 20) && (elm_genlist_items_count(genlist) < 2); i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 2);

   _row_add(model, "a");
   for (i = 0; (i < 20) && (elm_genlist_items_count(genlist) < 3); i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 3);

   efl_event_callback_add(view, ELM_VIEW_LIST_EVENT_MODEL_SELECTED, _model_selected,
                          &selected);
   item = elm_genlist_first_item_get(genlist);
   ck_assert_str_eq(_item_name(item, &selected), "a");
   item = elm_genlist_item_next_get(item);
   ck_assert_str_eq(_item_name(item, &selected), "b");

   efl_del(view);
}
EFL_END_TEST

// A model showing the rows of a list, so that a test can tell of several
// changes in one batch
static Eina_List *_batch_rows;

static Eina_Future *
_batch_slice_get(Eo *obj, void *pd EINA_UNUSED, unsigned int start, unsigned int count)
{
   Eina_Value v = EINA_VALUE_EMPTY;
   unsigned int i;

   eina_value_array_setup(&v, EINA_VALUE_TYPE_OBJECT, 4);
   for (i = start; i < start + count; i++)
     {
        eina_value_array_append(&v, eina_list_nth(_batch_rows, i));
     }
   return efl_loop_future_resolved(obj, v);
}

static unsigned int
_batch_count_get(const Eo *obj EINA_UNUSED, void *pd EINA_UNUSED)
{
   return eina_list_count(_batch_rows);
}

static Eina_Bool
_batch_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
                  EFL_OBJECT_OP_FUNC(efl_model_children_slice_get, _batch_slice_get),
                  EFL_OBJECT_OP_FUNC(efl_model_children_count_get, _batch_count_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description batch_desc = {
   EO_VERSION, "Test_Batch_Model", EFL_CLASS_TYPE_REGULAR, 0, _batch_initializer, NULL, NULL
};

static Eo *
_batch_row_new(Eo *model, const char *name)
{
   Eo *row = efl_add(EFL_GENERIC_MODEL_CLASS, model);

   efl_model_property_set(row, "name", eina_value_string_new(name));
   return row;
}

static void
_batch_raise(Eo *model, const Efl_Model_Children_Step *steps, unsigned int count)
{
   Eina_Slice slice = { .len = count * sizeof (Efl_Model_Children_Step), .mem = steps };

   efl_event_callback_call(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
   efl_event_callback_call(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

static void
_names_wait(Evas_Object *genlist, Eo **selected, const char *expected)
{
   Elm_Object_Item *item;
   char names[64];
   int i;

   for (i = 0; i < 20; i++)
     {
        names[0] = 0;
        ecore_main_loop_iterate();
        for (item = elm_genlist_first_item_get(genlist); item;
             item = elm_genlist_item_next_get(item))
          {
             elm_genlist_item_selected_set(item, EINA_FALSE);
             eina_strlcat(names, _item_name(item, selected), sizeof (names));
          }
        if (!strcmp(names, expected)) return;
     }
   ck_assert_str_eq(names, expected);
}

/* The rows of a batch that adds in front of the rows it removes are found
 * where they are, the added one not being listed yet. */
EFL_START_TEST(elm_view_list_mixed_batch)
{
   const char *names[] = { "a", "b", "c", "d", "e", "f", "g" };
   Efl_Model_Children_Step mixed[2] = { { .index = 0, .added = 1 },
                                        { .index = 6, .removed = 1 } };
   Efl_Model_Children_Step all = { .index = 0, .removed = 7 };
   Evas_Object *win, *genlist;
   Eo *view, *model, *selected = NULL;
   unsigned int i;

   win = win_add(NULL, "view_list", ELM_WIN_BASIC);
   genlist = elm_genlist_add(win);
   model = efl_add(efl_class_new(&batch_desc, EFL_GENERIC_MODEL_CLASS, NULL), win);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(names); i++)
     {
        _batch_rows = eina_list_append(_batch_rows, _batch_row_new(model, names[i]));
     }
   view = efl_add(ELM_VIEW_LIST_CLASS, win,
                  elm_view_list_genlist_set(efl_added, genlist, ELM_GENLIST_ITEM_NONE,
                                            "default"));
   efl_event_callback_add(view, ELM_VIEW_LIST_EVENT_MODEL_SELECTED, _model_selected,
                          &selected);
   elm_view_list_model_set(view, model);
   _names_wait(genlist, &selected, "abcdefg");

   _batch_rows = eina_list_prepend(_batch_rows, _batch_row_new(model, "n"));
   _batch_rows = eina_list_remove_list(_batch_rows, eina_list_nth_list(_batch_rows, 6));
   _batch_raise(model, mixed, 2);
   _names_wait(genlist, &selected, "nabcdeg");

   _batch_rows = eina_list_free(_batch_rows);
   _batch_raise(model, &all, 1);
   _names_wait(genlist, &selected, "");

   efl_del(view);
}
EFL_END_TEST

/* What was asked for is dropped with the row it was to go under, or with the
 * view: the answers come after both are gone. */
EFL_START_TEST(elm_view_list_del_while_asking)
{
   Evas_Object *win, *genlist;
   Eo *view, *model;
   int i;

   win = win_add(NULL, "view_list", ELM_WIN_BASIC);
   genlist = elm_genlist_add(win);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   _row_add(model, "a");
   view = efl_add(ELM_VIEW_LIST_CLASS, win,
                  elm_view_list_genlist_set(efl_added, genlist, ELM_GENLIST_ITEM_TREE,
                                            "default"));
   elm_view_list_model_set(view, model);
   for (i = 0; (i < 20) && (elm_genlist_items_count(genlist) < 1); i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 1);

   evas_object_smart_callback_call(genlist, "expand,request",
                                   elm_genlist_first_item_get(genlist));
   elm_object_item_del(elm_genlist_first_item_get(genlist));
   _row_add(model, "b");
   efl_del(view);
   for (i = 0; i < 10; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(elm_genlist_items_count(genlist), 0);
}
EFL_END_TEST

void elm_test_view_list(TCase *tc)
{
   tcase_add_test(tc, elm_view_list_row_leaves);
   tcase_add_test(tc, elm_view_list_child_placed);
   tcase_add_test(tc, elm_view_list_mixed_batch);
   tcase_add_test(tc, elm_view_list_del_while_asking);
}
