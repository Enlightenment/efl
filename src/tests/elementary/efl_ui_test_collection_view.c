#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "efl_ui_suite.h"
#include "efl_ui_homogeneous_model.eo.h"
#include "efl_ui_exact_model.eo.h"
#include "efl_ui_average_model.eo.h"

#define NUM_ITEMS 50
#define SINGLE_ADDS 2000

static Efl_Model*
_make_model(Efl_Ui_Win *win)
{
   Eina_Value vi;
   Efl_Generic_Model *model, *child;
   unsigned int i;

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   model = efl_add(EFL_UI_VIEW_MODEL_CLASS, model,
                   efl_ui_view_model_set(efl_added, model));
   eina_value_setup(&vi, EINA_VALUE_TYPE_INT);

   efl_ui_view_model_property_string_add(model, "relative", "Relative index ${child.index}", "WRONG", "WRONG");
   efl_ui_view_model_property_string_add(model, "title", "Initial index ${initial}", "WRONG", "WRONG");


   for (i = 0; i < (NUM_ITEMS); i++)
     {
        child = efl_model_child_add(model);
        eina_value_set(&vi, i);
        efl_model_property_set(child, "initial", &vi);
     }

   eina_value_flush(&vi);
   return model;
}

static Eina_Value
_quit(Eo *obj, void *data EINA_UNUSED, const Eina_Value v)
{
   efl_loop_quit(efl_loop_get(obj), v);
   return v;
}

static Eina_Value
_children_get(Eo *obj EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   Efl_Model *child;
   unsigned int i, len;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *rel_val, *title_val;
        char *relative, *title;
        if (i != 5) continue;
        rel_val = efl_model_property_get(child, "relative");
        title_val = efl_model_property_get(child, "title");
        relative = eina_value_to_string(rel_val);
        title = eina_value_to_string(title_val);

        ck_assert(eina_streq(relative, "Relative index 5"));
        ck_assert(eina_streq(title, "Initial index 5"));
        free(relative);
        free(title);
        break;
     }
   return EINA_VALUE_EMPTY;
}

/* A collection view nobody gave a position manager lists its items. */
EFL_START_TEST(efl_ui_collection_view_bare)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_Collection_View *cv;
   Efl_Ui_Factory *fl;
   int count_realize = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));

   model = _make_model(win);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));

   cv = efl_add(EFL_UI_COLLECTION_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       (void*)event_callback_that_increments_an_int_when_called,
                                       &count_realize));
   ck_assert_ptr_ne(cv, NULL);
   ck_assert(efl_isa(efl_ui_collection_view_position_manager_get(cv),
                     EFL_UI_POSITION_MANAGER_LIST_CLASS));
   efl_content_set(win, cv);

   get_me_to_those_events(cv);
   ck_assert_int_gt(count_realize, 0);
   efl_event_callback_del(cv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          (void*)event_callback_that_increments_an_int_when_called,
                          &count_realize);
}
EFL_END_TEST

/* A position asked for past the end of the content is not a place the view
   can get stuck at: asking for the top afterwards goes there. */
EFL_START_TEST(efl_ui_collection_view_scroll_past_max)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Size2D content;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = _make_model(win);
   for (i = 0; i < 450; i++)
     {
        efl_model_child_add(model);
     }
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   wait_timer(0.3);

   content = efl_ui_scrollable_content_size_get(lv);
   ck_assert_int_gt(content.h, 100);

   efl_ui_scrollable_content_pos_set(lv, EINA_POSITION2D(0, content.h));
   wait_timer(0.3);
   ck_assert_int_gt(efl_ui_scrollable_content_pos_get(lv).y, 0);

   efl_ui_scrollable_content_pos_set(lv, EINA_POSITION2D(0, 0));
   wait_timer(0.3);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(lv).y, 0);
}
EFL_END_TEST

EFL_START_TEST(test_efl_ui_collection_view_basic)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Future *f;
   int count_realize = 0;
   int count_unrealize = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = _make_model(win);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));

   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                  (void*)event_callback_that_increments_an_int_when_called, &count_realize),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                  (void*)event_callback_that_increments_an_int_when_called, &count_unrealize)
               );
   efl_content_set(win, lv);

   get_me_to_those_events(lv);
   ck_assert_int_gt(count_realize, 0);
   /* FIXME: this should eventually be eq(0) */
   ck_assert_int_gt(count_unrealize, 0);

   f = efl_model_children_slice_get(lv, 0, efl_model_children_count_get(lv));
   f = efl_future_then(lv, f, .success_type = EINA_VALUE_TYPE_ARRAY, .success = _children_get);
   ecore_main_loop_iterate();
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, (void*)event_callback_that_increments_an_int_when_called, &count_realize);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, (void*)event_callback_that_increments_an_int_when_called, &count_unrealize);
}
EFL_END_TEST

typedef struct {
   int realized;
   int wrong;
} Index_Check;

static void
_index_check(void *data, const Efl_Event *ev)
{
   Index_Check *check = data;
   Efl_Model *model = efl_ui_view_model_get(ev->info);
   Eina_Value *v = efl_model_property_get(model, "initial");
   int initial = -2;

   eina_value_int_get(v, &initial);
   eina_value_free(v);
   check->realized++;
   if (efl_ui_item_index_get(ev->info) != initial) check->wrong++;
}

/* An item a view built knows where it is: its index is the position of its
   model among the view's, as a packed item's is its position in the box. */
EFL_START_TEST(test_efl_ui_collection_view_item_index)
{
   Index_Check check = { 0, 0 };
   Efl_Ui_Win *win;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, _make_model(win)),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _index_check, &check));
   efl_content_set(win, lv);

   get_me_to_those_events(lv);
   ck_assert_int_gt(check.realized, 0);
   ck_assert_int_eq(check.wrong, 0);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _index_check, &check);
}
EFL_END_TEST

EFL_START_TEST(test_efl_ui_collection_view_select)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Value *sel_val;
   unsigned long sel = 10000;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = _make_model(win);
   model = efl_add(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(), efl_ui_view_model_set(efl_added, model));
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));

   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model)
               );
   efl_content_set(win, lv);

   get_me_to_those_events(lv);

   /* nothing selected yet */
   sel_val = efl_model_property_get(model, "child.selected");
   ck_assert(eina_value_type_get(sel_val) == EINA_VALUE_TYPE_ERROR);

   efl_future_then(model, efl_model_property_ready_get(model, "child.selected"), .success = _quit);

   click_object_at(lv, 50, 5);
   ecore_main_loop_begin();

   sel_val = efl_model_property_get(model, "child.selected");
   ck_assert(eina_value_type_get(sel_val) == EINA_VALUE_TYPE_ULONG);
   ck_assert(eina_value_ulong_get(sel_val, &sel));
   ck_assert_int_eq(sel, 0);
}
EFL_END_TEST

/* A view answers for the selection of its model, by index. */
EFL_START_TEST(test_efl_ui_collection_view_selected_indexes)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Iterator *it;
   unsigned int *index, selected = 0, unselected = 0, rows;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = _make_model(win);
   model = efl_add(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(), efl_ui_view_model_set(efl_added, model));
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_multi_selectable_select_mode_set(efl_added, EFL_UI_SELECT_MODE_MULTI),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);

   efl_ui_multi_selectable_index_range_select(lv, 1, 2);
   for (i = 0; i < 8; i++) ecore_main_loop_iterate();
   rows = efl_model_children_count_get(model);

   it = efl_ui_multi_selectable_selected_indexes_iterator_new(lv);
   EINA_ITERATOR_FOREACH(it, index)
     {
        ck_assert((*index == 1) || (*index == 2));
        selected++;
     }
   eina_iterator_free(it);

   it = efl_ui_multi_selectable_unselected_indexes_iterator_new(lv);
   EINA_ITERATOR_FOREACH(it, index) unselected++;
   eina_iterator_free(it);

   ck_assert_int_eq(selected, 2);
   ck_assert_int_eq(unselected, rows - 2);

   /* and by the names used before 1.30 */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
   selected = 0;
   it = efl_ui_multi_selectable_selected_ndx_iterator_new(lv);
   EINA_ITERATOR_FOREACH(it, index)
     {
        ck_assert((*index == 1) || (*index == 2));
        selected++;
     }
   eina_iterator_free(it);

   unselected = 0;
   it = efl_ui_multi_selectable_unselected_ndx_iterator_new(lv);
   EINA_ITERATOR_FOREACH(it, index)
     {
        ck_assert((*index != 1) && (*index != 2));
        unselected++;
     }
   eina_iterator_free(it);
#pragma GCC diagnostic pop

   ck_assert_int_eq(selected, 2);
   ck_assert_int_eq(unselected, rows - 2);
}
EFL_END_TEST

static void
_count_size_disagreements(const Eina_Log_Domain *d, Eina_Log_Level level,
                          const char *file, const char *fnc, int line,
                          const char *fmt, void *data, va_list args)
{
   int *disagreements = data;

   if (eina_str_has_prefix(fmt, "Reported sizes changed"))
     (*disagreements)++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, NULL, args);
}

/* The row an item shows: the item sits in a view, not in a pack, so it has
   no index of its own, but its model is the row. */
static int
_item_row(Eo *item)
{
   Efl_Model *model = NULL;

   if (efl_isa(item, EFL_UI_VIEW_INTERFACE)) model = efl_ui_view_model_get(item);
   return (model && efl_isa(model, EFL_COMPOSITE_MODEL_CLASS)) ?
     (int) efl_composite_model_index_get(model) : -1;
}

static Eina_Value
_select_child(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   Efl_Model *child = NULL;
   Eina_Value set = eina_value_bool_init(EINA_TRUE);

   eina_value_array_get(&v, 0, &child);
   efl_model_property_set(child, "self.selected", &set);
   eina_value_flush(&set);
   return v;
}

/* Turns the loop until last_selected is an item showing row index, or gives
   up; returns the item. */
static Eo *
_wait_last_selected(Eo *lv, int index)
{
   int i;

   for (i = 0; i < 500; i++)
     {
        Eo *item = efl_ui_selectable_last_selected_get(lv);

        if (item && (_item_row(item) == index)) return item;
        ecore_main_loop_iterate();
     }
   return efl_ui_selectable_last_selected_get(lv);
}

/* What a view says was selected last is an item, as for any other widget,
   and it stays that item while its row is scrolled away: the view keeps it
   aside, out of sight, rather than letting it go. A row selected without
   ever being shown gets an item too. */
EFL_START_TEST(test_efl_ui_collection_view_last_selected_is_an_item)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eo *item, *later;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = _make_model(win);
   model = efl_add(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                   efl_ui_view_model_set(efl_added, model));
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);

   click_object_at(lv, 50, 5);
   item = _wait_last_selected(lv, 0);
   ck_assert_ptr_nonnull(item);
   ck_assert(efl_isa(item, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   ck_assert_int_eq(_item_row(item), 0);
   ck_assert(efl_ui_selectable_selected_get(item));

   /* far away, and long enough for the view to let rows' items go */
   efl_ui_scrollable_content_pos_set(lv, EINA_POSITION2D(0, 100000));
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(lv), item);
   ck_assert_int_eq(_item_row(item), 0);
   ck_assert(efl_ui_selectable_selected_get(item));
   ck_assert(!efl_gfx_entity_visible_get(item));

   /* a row nobody scrolled to, chosen from code */
   efl_future_then(model, efl_model_children_slice_get(model, 25, 1),
                   .success = _select_child, .success_type = EINA_VALUE_TYPE_ARRAY);
   later = _wait_last_selected(lv, 25);
   ck_assert_ptr_nonnull(later);
   ck_assert_int_eq(_item_row(later), 25);
}
EFL_END_TEST

static void
_realized_track(void *data, const Efl_Event *ev)
{
   Eina_List **realized = data;

   *realized = eina_list_append(*realized, ev->info);
}

static void
_unrealized_track(void *data, const Efl_Event *ev)
{
   Eina_List **realized = data;

   *realized = eina_list_remove(*realized, ev->info);
}

/* The item showing row index, among those the view has realized and not let
   go of. */
static Eo *
_realized_row(Eina_List *realized, int index)
{
   Eina_List *l;
   Eo *item;

   EINA_LIST_FOREACH(realized, l, item)
     {
        if (_item_row(item) == index) return item;
     }
   return NULL;
}

static void
_count_model_changed(void *data, const Efl_Event *ev EINA_UNUSED)
{
   unsigned int *count = data;

   (*count)++;
}

/* Setting the model a view already has changes nothing: the selection
   stays, and so do the items, whether the view wraps the model in a
   selection model of its own or the model brings one. */
static void
_same_model_keeps_selection(Eina_Bool view_wraps)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *shown;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eo *item, *after;
   Eina_List *realized = NULL;
   unsigned int changed = 0;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = shown = _make_model(win);
   if (!view_wraps)
     model = shown = efl_add(EFL_UI_SELECT_MODEL_CLASS, win,
                             efl_ui_view_model_set(efl_added, model));
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   efl_gfx_entity_visible_set(win, EINA_TRUE);
   get_me_to_those_events(lv);

   click_object_at(lv, 50, 5);
   item = _wait_last_selected(lv, 0);
   ck_assert_ptr_nonnull(item);
   ck_assert(efl_ui_selectable_selected_get(item));
   ck_assert_ptr_nonnull(realized);

   efl_event_callback_add(lv, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _count_model_changed, &changed);
   efl_ui_view_model_set(lv, model);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++) ecore_main_loop_iterate();

   ck_assert_uint_eq(changed, 0);
   ck_assert_ptr_eq(efl_ui_view_model_get(lv), shown);
   ck_assert_ptr_nonnull(realized);
   ck_assert_ptr_nonnull(_realized_row(realized, 0));
   after = efl_ui_selectable_last_selected_get(lv);
   ck_assert_ptr_nonnull(after);
   ck_assert_int_eq(_item_row(after), 0);
   ck_assert(efl_ui_selectable_selected_get(after));

   /* a different model still resets the view */
   efl_ui_view_model_set(lv, _make_model(win));
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++) ecore_main_loop_iterate();
   ck_assert_uint_eq(changed, 1);
   ck_assert_ptr_ne(efl_ui_view_model_get(lv), shown);
   ck_assert_ptr_null(efl_ui_selectable_last_selected_get(lv));
   ck_assert_ptr_nonnull(realized);

   efl_event_callback_del(lv, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _count_model_changed, &changed);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                         _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                         _unrealized_track, &realized);
   eina_list_free(realized);
}

/* A collection view fed by a provider keeps its selection when the provider
   is set to the model it already has, and hears nothing. */
EFL_START_TEST(test_efl_ui_collection_view_provider_same_model_keeps_selection)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Model_Provider *provider;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eo *item, *after;
   unsigned int changed = 0;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = _make_model(win);
   provider = efl_add(EFL_MODEL_PROVIDER_CLASS, win);
   efl_provider_register(win, EFL_MODEL_PROVIDER_CLASS, provider);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl));
   /* A widget starts listening to its provider when something is bound. */
   ck_assert_int_eq(efl_ui_property_bind(lv, "visible", "shown"), 0);
   efl_content_set(win, lv);
   efl_ui_view_model_set(provider, model);
   efl_gfx_entity_visible_set(win, EINA_TRUE);
   get_me_to_those_events(lv);

   click_object_at(lv, 50, 5);
   item = _wait_last_selected(lv, 0);
   ck_assert_ptr_nonnull(item);

   efl_event_callback_add(lv, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _count_model_changed, &changed);
   efl_ui_view_model_set(provider, model);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++) ecore_main_loop_iterate();

   ck_assert_uint_eq(changed, 0);
   after = efl_ui_selectable_last_selected_get(lv);
   ck_assert_ptr_nonnull(after);
   ck_assert_int_eq(_item_row(after), 0);
   ck_assert(efl_ui_selectable_selected_get(after));
   efl_event_callback_del(lv, EFL_UI_VIEW_EVENT_MODEL_CHANGED,
                          _count_model_changed, &changed);
}
EFL_END_TEST

EFL_START_TEST(test_efl_ui_collection_view_same_model_keeps_selection)
{
   _same_model_keeps_selection(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(test_efl_ui_collection_view_same_plain_model_keeps_selection)
{
   _same_model_keeps_selection(EINA_TRUE);
}
EFL_END_TEST

/* Focus coming into a view from below lands on its last row, so the view
   keeps an item for that row, out of sight while the top is shown -- and
   for the new last row once rows are added. */
EFL_START_TEST(test_efl_ui_collection_view_last_row_kept)
{
   Eina_List *realized = NULL;
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eo *last;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = _make_model(win);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _realized_track, &realized),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                                       _unrealized_track, &realized),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   last = _realized_row(realized, NUM_ITEMS - 1);
   ck_assert_ptr_nonnull(last);
   ck_assert(!efl_gfx_entity_visible_get(last));

   efl_model_child_add(model);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_ptr_nonnull(_realized_row(realized, NUM_ITEMS));

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* The last row of a view is taken away while it is out of sight, with the
   item the view kept for it: the row that is the last one now gets its own,
   each time, and the item of the row that left is not kept as the last. */
EFL_START_TEST(test_efl_ui_collection_view_last_row_removed_offscreen)
{
   Eina_List *realized = NULL;
   Efl_Ui_Win *win;
   Efl_Model *model, *rows[NUM_ITEMS];
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Value v;
   int i, n;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   eina_value_setup(&v, EINA_VALUE_TYPE_STRING);
   eina_value_set(&v, "Row");
   for (i = 0; i < NUM_ITEMS; i++)
     {
        rows[i] = efl_model_child_add(model);
        efl_model_property_set(rows[i], "title", &v);
     }
   eina_value_flush(&v);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _realized_track, &realized),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                                       _unrealized_track, &realized),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_ptr_nonnull(_realized_row(realized, NUM_ITEMS - 1));
   ck_assert(!efl_gfx_entity_visible_get(_realized_row(realized, NUM_ITEMS - 1)));

   for (n = 1; n <= 3; n++)
     {
        efl_model_child_del(model, rows[NUM_ITEMS - n]);
        for (i = 0; i < 50; i++)
          {
             ecore_main_loop_iterate();
          }
        ck_assert_int_eq(efl_model_children_count_get(model), NUM_ITEMS - n);
        ck_assert_ptr_nonnull(_realized_row(realized, NUM_ITEMS - n - 1));
        ck_assert_ptr_null(_realized_row(realized, NUM_ITEMS - n));
     }

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* A list whose model sorts it the other way round shows the new order, with
   its last row realized as it is once the view has loaded. */
EFL_START_TEST(test_efl_ui_collection_view_sort_update)
{
   Eina_List *realized = NULL, *l;
   Efl_Ui_Win *win;
   Efl_Model *model, *sorted, *row;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eo *item, *top = NULL;
   Eina_Value *value;
   int i, number = 0, y = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 600));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   for (i = 0; i < 4; i++)
     {
        Eina_Value v = eina_value_int_init(i);

        row = efl_model_child_add(model);
        efl_model_property_set(row, "number", &v);
        eina_value_flush(&v);
     }
   sorted = efl_add(EFL_SORTED_MODEL_CLASS, win,
                    efl_ui_view_model_set(efl_added, model),
                    efl_sortable_model_sort_key_append(efl_added, "number",
                                                       EINA_FALSE, EINA_FALSE));
   efl_sortable_model_sort_update(sorted);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _realized_track, &realized),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                                       _unrealized_track, &realized),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, sorted));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "number", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   // The item at the top shows the last number
   EINA_LIST_FOREACH(realized, l, item)
     {
        Eina_Rect g = efl_gfx_entity_geometry_get(item);

        if (!efl_gfx_entity_visible_get(item)) continue;
        if (top && (g.y >= y)) continue;
        top = item;
        y = g.y;
     }
   ck_assert_ptr_nonnull(top);
   value = efl_model_property_get(efl_ui_view_model_get(top), "number");
   ck_assert(eina_value_int_convert(value, &number));
   eina_value_free(value);
   ck_assert_int_eq(number, 3);

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* A list emptied and filled again, as a whole new set of rows replaces the
   old one, shows the new rows. The view asks for its last row each time
   the count changes, and those asked for while the old rows went away are
   answered once the new ones are in: they must not be shown as them. */
EFL_START_TEST(test_efl_ui_collection_view_refill)
{
   Eina_List *realized = NULL;
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Value v;
   Eo *item, *rows[3];
   char text[16];
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 300));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   eina_value_setup(&v, EINA_VALUE_TYPE_STRING);
   for (i = 0; i < 3; i++)
     {
        snprintf(text, sizeof(text), "Row %d", i);
        eina_value_set(&v, text);
        rows[i] = efl_model_child_add(model);
        efl_model_property_set(rows[i], "title", &v);
     }

   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _realized_track, &realized),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                                       _unrealized_track, &realized),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   /* Taken out from the last, then new ones appended. */
   for (i = 2; i >= 0; i--)
     {
        efl_model_child_del(model, rows[i]);
     }
   for (i = 0; i < 3; i++)
     {
        snprintf(text, sizeof(text), "Row %d", 10 + i);
        eina_value_set(&v, text);
        efl_model_property_set(efl_model_child_add(model), "title", &v);
     }
   eina_value_flush(&v);
   for (i = 0; i < 100; i++)
     {
        ecore_main_loop_iterate();
     }

   for (i = 0; i < 3; i++)
     {
        snprintf(text, sizeof(text), "Row %d", 10 + i);
        item = _realized_row(realized, i);
        ck_assert_ptr_nonnull(item);
        ck_assert_str_eq(efl_text_get(item), text);
     }

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* The selection mode is kept by a model of the chain, which only exists once
   a model has been set: asked for first, it must still be there. */
EFL_START_TEST(test_efl_ui_collection_view_select_mode_before_model)
{
   Efl_Ui_Win *win;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_multi_selectable_select_mode_set(efl_added, EFL_UI_SELECT_MODE_MULTI),
                efl_ui_collection_view_factory_set(efl_added, fl));
   ck_assert_int_eq(efl_ui_multi_selectable_select_mode_get(lv), EFL_UI_SELECT_MODE_MULTI);

   efl_ui_view_model_set(lv, _make_model(win));
   ck_assert_int_eq(efl_ui_multi_selectable_select_mode_get(lv), EFL_UI_SELECT_MODE_MULTI);

   efl_ui_view_model_set(lv, _make_model(win));
   ck_assert_int_eq(efl_ui_multi_selectable_select_mode_get(lv), EFL_UI_SELECT_MODE_MULTI);
}
EFL_END_TEST

static void
_count_err_cri(const Eina_Log_Domain *d, Eina_Log_Level level,
               const char *file, const char *fnc, int line,
               const char *fmt, void *data, va_list args)
{
   int *n = data;

   if (level <= EINA_LOG_LEVEL_ERR) (*n)++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, NULL, args);
}

// Rows are as high as their index says, set when the factory has built the item
// and before the view has it: odd rows 40, even rows 90.
static void
_row_height_on_build(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Efl_Gfx_Entity *item = ev->info;
   Efl_Model *m = efl_ui_view_model_get(item);

   if (!m) return;
   efl_gfx_hint_size_min_set(item,
                             EINA_SIZE2D(0, (efl_composite_model_index_get(m) % 2) ? 40 : 90));
}

static Eina_Value
_zero_sizes(Efl_Model *model EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   Efl_Model *child;
   unsigned int i, len;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value zero = eina_value_uint_init(0);

        // (a size of 0x0 that was measured, which is not a row nobody measured)
        efl_model_property_set(child, "self.width", &zero);
        efl_model_property_set(child, "self.height", &zero);
     }
   return v;
}

static Efl_Ui_List_View *
_exact_list(Efl_Ui_Win *win, Efl_Model **sizes)
{
   Efl_Model *model = _make_model(win);
   Efl_Ui_Factory *fl;
   Efl_Ui_List_View *lv;

   *sizes = efl_add(EFL_UI_EXACT_MODEL_CLASS, win, efl_ui_view_model_set(efl_added, model));
   fl = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_PLACEHOLDER_ITEM_CLASS),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                       _row_height_on_build, NULL));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, *sizes));
   efl_content_set(win, lv);
   return lv;
}

/* A list over an Exact_Model measures its rows, each its own height. An
   unmeasured row is not ready (EAGAIN), not a size of 0. */
EFL_START_TEST(test_efl_ui_collection_view_exact_model)
{
   Efl_Ui_Win *win;
   Efl_Model *sizes;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL, *l;
   Efl_Gfx_Entity *item;
   int errors = 0, i, tall = 0, short_ = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 100));
   eina_log_print_cb_set(_count_err_cri, &errors);

   lv = _exact_list(win, &sizes);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   ck_assert_int_ge(eina_list_count(realized), 2);
   EINA_LIST_FOREACH(realized, l, item)
     {
        Eina_Rect g = efl_gfx_entity_geometry_get(item);

        // the one kept for the focus is not placed
        if (g.h == 0) continue;
        if (g.h >= 90) tall++;
        else if (g.h >= 40) short_++;
        ck_assert_int_ge(g.h, 40);
     }
   ck_assert_int_gt(tall, 0);
   ck_assert_int_gt(short_, 0);

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* Every row measured as 0x0: no size is known to the position manager, which
   must lay out nothing (it used to crash on its missing cache), and the view
   must not complain about a size that is nothing. */
EFL_START_TEST(test_efl_ui_collection_view_exact_model_zero_size)
{
   Efl_Ui_Win *win;
   Efl_Model *sizes;
   Efl_Ui_List_View *lv;
   int errors = 0, i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));
   eina_log_print_cb_set(_count_err_cri, &errors);

   lv = _exact_list(win, &sizes);
   efl_future_then(sizes, efl_model_children_slice_get(sizes, 0, NUM_ITEMS),
                   .success = _zero_sizes);
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   ck_assert(efl_alive_get(lv));

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
}
EFL_END_TEST

/* A row whose model says 0x0 has no size: the view measures its item, as it
   does for a row that says nothing, instead of laying out an item of 0x0. */
EFL_START_TEST(test_efl_ui_collection_view_zero_size_row_is_measured)
{
   Efl_Ui_Win *win;
   Efl_Model *sizes;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL, *l;
   Efl_Gfx_Entity *item;
   int i, tall = 0, short_ = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 100));

   lv = _exact_list(win, &sizes);
   efl_future_then(sizes, efl_model_children_slice_get(sizes, 0, NUM_ITEMS),
                   .success = _zero_sizes);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   ck_assert_int_ge(eina_list_count(realized), 2);
   EINA_LIST_FOREACH(realized, l, item)
     {
        Eina_Rect g = efl_gfx_entity_geometry_get(item);

        // the one kept for the focus is not placed
        if (g.h == 0) continue;
        if (g.h >= 90) tall++;
        else if (g.h >= 40) short_++;
        ck_assert_int_ge(g.h, 40);
     }
   ck_assert_int_gt(tall, 0);
   ck_assert_int_gt(short_, 0);

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* A row whose item genuinely measures 0x0 has a size: 0x0. The view must not
   take its model, which says 0x0 as it does for a row nobody measured, for a
   missing size and complain of it for every batch. An image that has no file
   to show is such an item. */
EFL_START_TEST(test_efl_ui_collection_view_zero_size_item)
{
   Efl_Ui_Win *win;
   Efl_Ui_Factory *fl;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL;
   Eina_Size2D min;
   int errors = 0, i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 100));
   eina_log_print_cb_set(_count_err_cri, &errors);

   fl = efl_add(EFL_UI_IMAGE_FACTORY_CLASS, win);
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _realized_track, &realized),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, _make_model(win)));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   ck_assert_ptr_nonnull(realized);
   min = efl_gfx_hint_size_combined_min_get(eina_list_data_get(realized));
   ck_assert_int_eq(min.w, 0);
   ck_assert_int_eq(min.h, 0);

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* The sizes the position manager caches and the sizes it places must agree
   while the window resizes the view. */
EFL_START_TEST(test_efl_ui_collection_view_sizes_agree)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   int disagreements = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   eina_log_print_cb_set(_count_size_disagreements, &disagreements);

   model = _make_model(win);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);

   get_me_to_those_events(lv);

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(disagreements, 0);
}
EFL_END_TEST

static void
_manager_del(void *data, const Efl_Event *ev EINA_UNUSED)
{
   *(Eina_Bool *)data = EINA_TRUE;
}

// A manager set again stays: it is not the one that is replaced.
EFL_START_TEST(efl_ui_collection_view_manager_twice)
{
   Eina_Bool gone = EINA_FALSE;
   Efl_Ui_Win *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *cv = efl_add(EFL_UI_COLLECTION_VIEW_CLASS, win);
   Eo *grid = efl_new(EFL_UI_POSITION_MANAGER_GRID_CLASS);

   efl_event_callback_add(grid, EFL_EVENT_DEL, _manager_del, &gone);
   efl_ui_collection_view_position_manager_set(cv, grid);
   efl_ref(grid);
   efl_ui_collection_view_position_manager_set(cv, grid);
   ck_assert(!gone);
   ck_assert_ptr_eq(efl_ui_collection_view_position_manager_get(cv), grid);
   ck_assert_int_eq(efl_ref_count(grid), 1);
   efl_del(cv);
   ck_assert(gone);
}
EFL_END_TEST

// A manager that has only its parent's ref passes no ref of its own, and a manager
// set again stays (see the collection).
EFL_START_TEST(efl_ui_collection_view_manager_parented)
{
   Eina_Bool gone = EINA_FALSE;
   Efl_Ui_Win *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *cv = efl_add(EFL_UI_COLLECTION_VIEW_CLASS, win);
   Eo *grid = efl_add(EFL_UI_POSITION_MANAGER_GRID_CLASS, cv);

   efl_event_callback_add(grid, EFL_EVENT_DEL, _manager_del, &gone);
   ck_assert_int_eq(efl_ref_count(grid), 1);
   efl_ui_collection_view_position_manager_set(cv, grid);
   ck_assert(!gone);
   ck_assert_ptr_eq(efl_ui_collection_view_position_manager_get(cv), grid);
   ck_assert_int_eq(efl_ref_count(grid), 1);

   efl_ui_collection_view_position_manager_set(cv, grid);
   ck_assert(!gone);
   ck_assert_ptr_eq(efl_ui_collection_view_position_manager_get(cv), grid);
   efl_del(cv);
   ck_assert(gone);
}
EFL_END_TEST

/* A Homogeneous_Model is made from C and given to a view as its model. */
EFL_START_TEST(test_efl_ui_collection_view_homogeneous_model)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *sizes;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Iterator *it;
   Eina_Value *w = NULL;
   const char *property;
   Eina_Bool has_width = EINA_FALSE;
   int width = 0, i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = _make_model(win);
   sizes = efl_add(EFL_UI_HOMOGENEOUS_MODEL_CLASS, win,
                   efl_ui_view_model_set(efl_added, model));
   ck_assert_ptr_ne(sizes, NULL);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, sizes));
   efl_content_set(win, lv);

   get_me_to_those_events(lv);
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }

   ck_assert_ptr_eq(efl_ui_view_model_get(lv), sizes);
   ck_assert_uint_eq(efl_model_children_count_get(sizes), NUM_ITEMS);

   // It says it has sizes, which the view looks for to know it need not
   // make a size model of its own over it.
   it = efl_model_properties_get(sizes);
   EINA_ITERATOR_FOREACH(it, property)
     {
        if (property && !strcmp(property, "item.width")) has_width = EINA_TRUE;
     }
   eina_iterator_free(it);
   ck_assert(has_width);

   // Nothing told it a size: the view measures a realized item and gives
   // the answer back to the model it was given.
   for (i = 0; i < 2000; i++)
     {
        w = efl_model_property_get(sizes, "item.width");
        if (w && (eina_value_type_get(w) != EINA_VALUE_TYPE_ERROR)) break;
        eina_value_free(w);
        w = NULL;
        ecore_main_loop_iterate();
     }
   ck_assert(!!w);
   ck_assert(eina_value_int_convert(w, &width));
   eina_value_free(w);
   ck_assert_int_gt(width, 0);
}
EFL_END_TEST

static void
_view_item_clicked_cb(void *data, const Efl_Event *ev)
{
   const Efl_Ui_Item_Clickable_Clicked *c = ev->info;
   int *n = data;

   ck_assert_int_eq(c->clicked.button, 1);
   ck_assert_ptr_ne(c->item, NULL);
   (*n)++;
}

static void
_view_item_pressed_cb(void *data, const Efl_Event *ev)
{
   const Efl_Ui_Item_Clickable_Pressed *p = ev->info;
   int *n = data;

   ck_assert_int_eq(p->button, 1);
   ck_assert_ptr_ne(p->item, NULL);
   (*n)++;
}

/* An application may raise the click or the press of an item with nothing
   attached: the view takes the primary button. */
EFL_START_TEST(test_efl_ui_collection_view_item_events_without_info)
{
   Eina_List *realized = NULL;
   Efl_Ui_Win *win;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eo *item;
   int clicked = 0, pressed = 0, i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _realized_track, &realized),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, _make_model(win)));
   efl_content_set(win, lv);
   efl_event_callback_add(lv, EFL_UI_EVENT_ITEM_CLICKED, _view_item_clicked_cb, &clicked);
   efl_event_callback_add(lv, EFL_UI_EVENT_ITEM_PRESSED, _view_item_pressed_cb, &pressed);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   item = _realized_row(realized, 0);
   ck_assert_ptr_nonnull(item);
   efl_event_callback_call(item, EFL_INPUT_EVENT_CLICKED, NULL);
   efl_event_callback_call(item, EFL_INPUT_EVENT_PRESSED, NULL);
   ck_assert_int_eq(clicked, 1);
   ck_assert_int_eq(pressed, 1);

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

static void
_min_size_on_build(void *data EINA_UNUSED, const Efl_Event *ev)
{
   efl_gfx_hint_size_min_set(ev->info, EINA_SIZE2D(40, 40));
}

/* What a factory builds need not be an Efl.Ui.Item: an Efl.Ui.Image_Factory
   builds images, which have no container to be told of. */
EFL_START_TEST(test_efl_ui_collection_view_image_factory)
{
   Eina_List *realized = NULL;
   Efl_Ui_Win *win;
   Efl_Generic_Model *model;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   unsigned int i;
   int errors = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   eina_log_print_cb_set(_count_err_cri, &errors);

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   for (i = 0; i < NUM_ITEMS; i++)
     {
        Efl_Model *child = efl_model_child_add(model);
        Eina_Value *path = eina_value_string_new(ELM_IMAGE_DATA_DIR"/images/logo.png");

        efl_model_property_set(child, "path", path);
        eina_value_free(path);
     }

   fl = efl_add(EFL_UI_IMAGE_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "", "path"),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                       _min_size_on_build, NULL));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _realized_track, &realized),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   ck_assert_ptr_nonnull(realized);
   ck_assert(efl_isa(eina_list_data_get(realized), EFL_UI_IMAGE_CLASS));
   ck_assert(!efl_isa(eina_list_data_get(realized), EFL_UI_ITEM_CLASS));

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* A list between two buttons, its rows more than it shows. */
static Eo *
_list_between(Eo **above, Eo **below)
{
   Efl_Ui_Win *win;
   Efl_Ui_Factory *fl;
   Eo *box, *lv;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));
   box = efl_add(EFL_UI_BOX_CLASS, win);
   efl_content_set(win, box);
   *above = efl_add(EFL_UI_BUTTON_CLASS, box, efl_pack_end(box, efl_added));
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, box,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, _make_model(win)),
                efl_pack_end(box, efl_added));
   *below = efl_add(EFL_UI_BUTTON_CLASS, box, efl_pack_end(box, efl_added));
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }
   return lv;
}

/* Moves focus as a key would, then lets the view catch up, and says which
   row has focus in the view, or -1 if it is not in the view. */
static int
_tab(Eo *lv, Efl_Ui_Focus_Direction direction)
{
   Eo *win = efl_provider_find(lv, EFL_UI_WIN_CLASS);
   Eo *focus;
   int i;

   efl_ui_focus_manager_move(win, direction);
   for (i = 0; i < 10; i++)
     {
        ecore_main_loop_iterate();
     }
   focus = efl_ui_focus_manager_focus_get(win);
   if (focus != lv) return -1;
   focus = efl_ui_focus_manager_focus_get(lv);
   return efl_isa(focus, EFL_UI_ITEM_CLASS) ? _item_row(focus) : -1;
}

/* Tab enters a list on its first row and goes through its rows in order,
   past those it shows -- the list scrolls to each -- and out of it after
   the last one. Shift+Tab on the first row leaves it upwards. */
EFL_START_TEST(test_efl_ui_collection_view_tab)
{
   Eo *win, *lv, *above, *below;
   int i;

   lv = _list_between(&above, &below);
   win = efl_provider_find(lv, EFL_UI_WIN_CLASS);
   efl_ui_focus_util_focus(above);
   ck_assert_int_eq(_tab(lv, EFL_UI_FOCUS_DIRECTION_NEXT), 0);
   ck_assert_int_eq(_tab(lv, EFL_UI_FOCUS_DIRECTION_PREVIOUS), -1);
   ck_assert_ptr_eq(efl_ui_focus_manager_focus_get(win), above);

   for (i = 0; i < NUM_ITEMS; i++)
     {
        ck_assert_int_eq(_tab(lv, EFL_UI_FOCUS_DIRECTION_NEXT), i);
        if (i == 10) ck_assert_int_gt(efl_ui_scrollable_content_pos_get(lv).y, 0);
     }
   ck_assert_int_eq(_tab(lv, EFL_UI_FOCUS_DIRECTION_NEXT), -1);
   ck_assert_ptr_eq(efl_ui_focus_manager_focus_get(win), below);
}
EFL_END_TEST

/* Shift+Tab from below enters a list on its last row, though it shows the
   top, and goes back through the rows; focus coming back to the list
   comes back to the row it left. */
EFL_START_TEST(test_efl_ui_collection_view_shift_tab)
{
   Eo *lv, *above, *below;
   int i;

   lv = _list_between(&above, &below);
   efl_ui_focus_util_focus(below);
   for (i = NUM_ITEMS - 1; i > NUM_ITEMS - 10; i--)
     {
        ck_assert_int_eq(_tab(lv, EFL_UI_FOCUS_DIRECTION_PREVIOUS), i);
     }

   efl_ui_focus_util_focus(above);
   ck_assert_int_eq(_tab(lv, EFL_UI_FOCUS_DIRECTION_NEXT), NUM_ITEMS - 9);
}
EFL_END_TEST

// The ownership of a position manager is passed to the view: it holds the
// only ref once it is set, and ends the manager it replaces.
EFL_START_TEST(efl_ui_collection_view_manager_ownership)
{
   Eina_Bool gone = EINA_FALSE, gone2 = EINA_FALSE;
   Efl_Ui_Win *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *cv = efl_add(EFL_UI_COLLECTION_VIEW_CLASS, win);
   Eo *grid = efl_new(EFL_UI_POSITION_MANAGER_GRID_CLASS);
   Eo *list = efl_new(EFL_UI_POSITION_MANAGER_LIST_CLASS);

   efl_event_callback_add(grid, EFL_EVENT_DEL, _manager_del, &gone);
   efl_event_callback_add(list, EFL_EVENT_DEL, _manager_del, &gone2);
   efl_ui_collection_view_position_manager_set(cv, grid);
   ck_assert_ptr_eq(efl_ui_collection_view_position_manager_get(cv), grid);
   ck_assert_int_eq(efl_ref_count(grid), 1);
   efl_ui_collection_view_position_manager_set(cv, list);
   ck_assert(gone);
   ck_assert(!gone2);
   efl_del(cv);
   ck_assert(gone2);
}
EFL_END_TEST

/* The last row of a model bound to a live view is removed: the view
   must not find an item or an entity left for a row that is gone. */
EFL_START_TEST(test_efl_ui_collection_view_remove_last_row)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *rows[NUM_ITEMS];
   int total = 4;
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Value v;
   int errors = 0, i, n;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   eina_value_setup(&v, EINA_VALUE_TYPE_STRING);
   eina_value_set(&v, "Row");
   for (i = 0; i < total; i++)
     {
        rows[i] = efl_model_child_add(model);
        efl_model_property_set(rows[i], "title", &v);
     }
   eina_value_flush(&v);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   eina_log_print_cb_set(_count_err_cri, &errors);
   for (n = 0; n < 3; n++)
     {
        efl_model_child_del(model, rows[total - 1 - n]);
        for (i = 0; i < 50; i++)
          {
             ecore_main_loop_iterate();
          }
     }
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
}
EFL_END_TEST

/* A list of rows measured, jumped far away and back, beyond the rows kept
   around the visible ones: the rows let go of are still of the size they
   were measured at, and the position manager must not be told otherwise
   (it logs the sizes changing under it) nor place the rows by it. */
EFL_START_TEST(test_efl_ui_collection_view_exact_model_jump)
{
   Efl_Ui_Win *win;
   Efl_Model *sizes;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL;
   Efl_Gfx_Entity *item;
   Eina_Rect g;
   int errors = 0, i, y = 0;
   const int target = 40;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 100));
   eina_log_print_cb_set(_count_err_cri, &errors);

   lv = _exact_list(win, &sizes);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   for (i = 0; i < target; i++)
     {
        y += (i % 2) ? 40 : 90;
     }
   efl_ui_scrollable_content_pos_set(lv, EINA_POSITION2D(0, y));
   wait_timer(0.5);
   efl_ui_scrollable_content_pos_set(lv, EINA_POSITION2D(0, 0));
   wait_timer(0.5);
   efl_ui_scrollable_content_pos_set(lv, EINA_POSITION2D(0, y));
   wait_timer(0.5);

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);

   item = _realized_row(realized, target);
   ck_assert_ptr_nonnull(item);
   g = efl_gfx_entity_geometry_get(item);
   ck_assert_int_eq(g.h, 90);
   ck_assert_int_eq(g.y, efl_gfx_entity_position_get(lv).y);

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* A model whose rows come, go and change order in any way, told by
   children,changed batches alone, and whose listing can be held back. */
typedef struct
{
   Eina_List *rows;
   Eina_List *held; // of Held_Listing
   Eina_Bool hold;
} Rows_Model_Data;

typedef struct
{
   Eina_Promise *promise;
   Eina_Value rows;
} Held_Listing;

static const Efl_Class *_rows_model_class_get(void);

static unsigned int
_rows_model_count_get(const Eo *obj EINA_UNUSED, Rows_Model_Data *pd)
{
   return eina_list_count(pd->rows);
}

static void
_held_cancel(void *data, const Eina_Promise *dead EINA_UNUSED)
{
   Held_Listing *held = data;

   held->promise = NULL;
}

static Eina_Future *
_rows_model_slice_get(Eo *obj, Rows_Model_Data *pd, unsigned int start, unsigned int count)
{
   Held_Listing *held;
   Eina_Value v;
   unsigned int i;

   eina_value_array_setup(&v, EINA_VALUE_TYPE_OBJECT, 4);
   for (i = 0; i < count; i++)
     {
        Eo *row = eina_list_nth(pd->rows, start + i);

        if (row) eina_value_array_append(&v, row);
     }
   if (!pd->hold) return efl_loop_future_resolved(obj, v);

   held = calloc(1, sizeof (Held_Listing));
   held->rows = v;
   held->promise = eina_promise_new(efl_loop_future_scheduler_get(obj), _held_cancel, held);
   pd->held = eina_list_append(pd->held, held);
   return eina_future_new(held->promise);
}

static Eina_Bool
_rows_model_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(efl_model_children_count_get, _rows_model_count_get),
      EFL_OBJECT_OP_FUNC(efl_model_children_slice_get, _rows_model_slice_get),
   );

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description _rows_model_class_desc = {
   EO_VERSION,
   "Rows_Model",
   EFL_CLASS_TYPE_REGULAR,
   sizeof (Rows_Model_Data),
   _rows_model_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(_rows_model_class_get, &_rows_model_class_desc, EFL_GENERIC_MODEL_CLASS, NULL)

static void
_rows_release(Rows_Model_Data *pd)
{
   Held_Listing *held;

   EINA_LIST_FREE(pd->held, held)
     {
        if (held->promise) eina_promise_resolve(held->promise, held->rows);
        else eina_value_flush(&held->rows);
        free(held);
     }
   pd->hold = EINA_FALSE;
}

static Eo *
_rows_new(Efl_Model *model, int number)
{
   Eina_Value v;
   char title[16];
   Eo *row;

   row = efl_add(EFL_GENERIC_MODEL_CLASS, model);
   snprintf(title, sizeof (title), "Row %d", number);
   eina_value_setup(&v, EINA_VALUE_TYPE_STRING);
   eina_value_set(&v, title);
   efl_model_property_set(row, "title", &v);
   eina_value_flush(&v);
   return row;
}

static void
_rows_told(Efl_Model *model, Efl_Model_Children_Step step, Eina_Bool counted)
{
   Eina_Slice steps = { .len = sizeof (step), .mem = &step };

   efl_event_callback_call(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, &steps);
   if (counted)
     efl_event_callback_call(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

static void
_rows_insert(Efl_Model *model, unsigned int index, int number)
{
   Rows_Model_Data *pd = efl_data_scope_get(model, _rows_model_class_get());
   Efl_Model_Children_Step step = { .index = index, .added = 1 };
   Eina_List *l = eina_list_nth_list(pd->rows, index);

   if (l) pd->rows = eina_list_prepend_relative_list(pd->rows, _rows_new(model, number), l);
   else pd->rows = eina_list_append(pd->rows, _rows_new(model, number));
   _rows_told(model, step, EINA_TRUE);
}

static void
_rows_remove(Efl_Model *model, unsigned int index)
{
   Rows_Model_Data *pd = efl_data_scope_get(model, _rows_model_class_get());
   Efl_Model_Children_Step step = { .index = index, .removed = 1 };

   pd->rows = eina_list_remove_list(pd->rows, eina_list_nth_list(pd->rows, index));
   _rows_told(model, step, EINA_TRUE);
}

static void
_rows_reverse(Efl_Model *model)
{
   Rows_Model_Data *pd = efl_data_scope_get(model, _rows_model_class_get());
   unsigned int i, count = eina_list_count(pd->rows);
   unsigned int moved[NUM_ITEMS];
   Efl_Model_Children_Step step = { .removed = count, .added = count };

   for (i = 0; i < count; i++)
     {
        moved[i] = count - 1 - i;
     }
   step.moved.len = count * sizeof (unsigned int);
   step.moved.mem = moved;
   pd->rows = eina_list_reverse(pd->rows);
   _rows_told(model, step, EINA_FALSE);
}

typedef struct
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_List_View *lv;
   Eina_List *realized;
   int errors;
} Rows_View;

static void
_rows_view_loop(void)
{
   int i;

   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }
}

// A list of the rows "Row 0" to "Row count - 1"
static void
_rows_view_setup(Rows_View *view, int count, Eina_Bool hold)
{
   Efl_Ui_Factory *fl;
   Rows_Model_Data *pd;
   int i;

   memset(view, 0, sizeof (Rows_View));
   view->win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(view->win, EINA_SIZE2D(100, 300));

   view->model = efl_add(_rows_model_class_get(), view->win);
   pd = efl_data_scope_get(view->model, _rows_model_class_get());
   for (i = 0; i < count; i++)
     {
        pd->rows = eina_list_append(pd->rows, _rows_new(view->model, i));
     }
   pd->hold = hold;

   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, view->win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   view->lv = efl_add(EFL_UI_LIST_VIEW_CLASS, view->win,
                      efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                             _realized_track, &view->realized),
                      efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                                             _unrealized_track, &view->realized),
                      efl_ui_collection_view_factory_set(efl_added, fl),
                      efl_ui_view_model_set(efl_added, view->model));
   efl_content_set(view->win, view->lv);
   eina_log_print_cb_set(_count_err_cri, &view->errors);
   get_me_to_those_events(view->lv);
   _rows_view_loop();
}

static void
_rows_view_shutdown(Rows_View *view)
{
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(view->errors, 0);
   efl_event_callback_del(view->lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &view->realized);
   efl_event_callback_del(view->lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &view->realized);
   eina_list_free(view->realized);
}

static int
_item_y_cmp(const void *a, const void *b)
{
   return efl_gfx_entity_geometry_get(a).y - efl_gfx_entity_geometry_get(b).y;
}

/* The view shows the first rows of the model, in order, one under the other:
   the items it shows are those of the rows, and no other. */
static void
_rows_view_shown_check(Rows_View *view)
{
   Rows_Model_Data *pd = efl_data_scope_get(view->model, _rows_model_class_get());
   Eina_List *l, *shown = NULL;
   unsigned int row = 0;
   int bottom = 0;
   Eo *item;

   EINA_LIST_FOREACH(view->realized, l, item)
     {
        Eina_Rect g = efl_gfx_entity_geometry_get(item);

        if (!efl_gfx_entity_visible_get(item) || (g.y >= 300) || (g.y + g.h <= 0))
          continue;
        shown = eina_list_sorted_insert(shown, _item_y_cmp, item);
     }
   EINA_LIST_FREE(shown, item)
     {
        Eina_Rect g = efl_gfx_entity_geometry_get(item);
        Eina_Value *v;
        char *title;

        ck_assert_int_eq(g.y, bottom);
        bottom = g.y + g.h;
        v = efl_model_property_get(eina_list_nth(pd->rows, row), "title");
        title = eina_value_to_string(v);
        ck_assert_str_eq(efl_text_get(item), title);
        ck_assert_int_eq(_item_row(item), row);
        free(title);
        eina_value_free(v);
        row++;
     }
   // Down to the bottom of the view, or of the rows
   ck_assert((bottom >= 300) || (row == eina_list_count(pd->rows)));
}

static Eo *
_rows_view_item(Rows_View *view, const char *title)
{
   Eina_List *l;
   Eo *item;

   EINA_LIST_FOREACH(view->realized, l, item)
     {
        if (eina_streq(efl_text_get(item), title)) return item;
     }
   return NULL;
}

/* The item that has the focus keeps it, and its row, when rows come in front
   of it, leave, or change order. */
EFL_START_TEST(test_efl_ui_collection_view_focus_follows_batches)
{
   Rows_View view;
   Eo *focused;

   _rows_view_setup(&view, 6, EINA_FALSE);
   _rows_view_shown_check(&view);
   focused = _rows_view_item(&view, "Row 2");
   ck_assert_ptr_nonnull(focused);
   efl_ui_focus_util_focus(focused);
   _rows_view_loop();
   ck_assert(efl_ui_focus_object_focus_get(focused));

   _rows_insert(view.model, 0, 100);
   _rows_view_loop();
   _rows_view_shown_check(&view);
   ck_assert_ptr_eq(_rows_view_item(&view, "Row 2"), focused);
   ck_assert_int_eq(_item_row(focused), 3);
   ck_assert(efl_ui_focus_object_focus_get(focused));

   _rows_reverse(view.model);
   _rows_view_loop();
   _rows_view_shown_check(&view);
   ck_assert_ptr_eq(_rows_view_item(&view, "Row 2"), focused);
   ck_assert_int_eq(_item_row(focused), 3);
   ck_assert(efl_ui_focus_object_focus_get(focused));

   _rows_remove(view.model, 0);
   _rows_view_loop();
   _rows_view_shown_check(&view);
   ck_assert_ptr_eq(_rows_view_item(&view, "Row 2"), focused);
   ck_assert_int_eq(_item_row(focused), 2);

   _rows_view_shutdown(&view);
}
EFL_END_TEST

/* The row with the focus leaves: its item does, and the row that takes its
   place is shown. */
EFL_START_TEST(test_efl_ui_collection_view_focused_row_removed)
{
   Rows_View view;
   Eo *focused, *next;

   _rows_view_setup(&view, 6, EINA_FALSE);
   focused = _rows_view_item(&view, "Row 2");
   next = _rows_view_item(&view, "Row 3");
   ck_assert_ptr_nonnull(focused);
   ck_assert_ptr_nonnull(next);
   efl_ui_focus_util_focus(focused);
   _rows_view_loop();

   _rows_remove(view.model, 2);
   _rows_view_loop();
   _rows_view_shown_check(&view);
   ck_assert_ptr_null(_rows_view_item(&view, "Row 2"));
   ck_assert_ptr_eq(_rows_view_item(&view, "Row 3"), next);

   _rows_view_shutdown(&view);
}
EFL_END_TEST

/* A reorder shows the new order, also where the rows that are now in view
   were far out of it, and the items of those that left the view are hidden. */
EFL_START_TEST(test_efl_ui_collection_view_reorder_viewport)
{
   Rows_View view;

   _rows_view_setup(&view, NUM_ITEMS, EINA_FALSE);
   _rows_view_shown_check(&view);

   _rows_reverse(view.model);
   _rows_view_loop();
   _rows_view_shown_check(&view);

   _rows_reverse(view.model);
   _rows_view_loop();
   _rows_view_shown_check(&view);

   _rows_view_shutdown(&view);
}
EFL_END_TEST

/* A reorder that takes the focused row out of the view leaves its item with
 * the focus, and keys move from where the row is now. */
EFL_START_TEST(test_efl_ui_collection_view_focus_reordered_off_screen)
{
   Rows_View view;
   Eo *win, *focused;

   _rows_view_setup(&view, NUM_ITEMS, EINA_FALSE);
   win = efl_provider_find(view.lv, EFL_UI_WIN_CLASS);
   focused = _rows_view_item(&view, "Row 2");
   ck_assert_ptr_nonnull(focused);
   efl_ui_focus_util_focus(focused);
   _rows_view_loop();

   _rows_reverse(view.model);
   _rows_view_loop();
   _rows_view_shown_check(&view);
   ck_assert(efl_ui_focus_object_focus_get(focused));
   ck_assert_ptr_eq(efl_ui_focus_manager_focus_get(view.lv), focused);
   ck_assert_int_eq(_item_row(focused), NUM_ITEMS - 3);

   // Row 1 comes after it now, and one Tab goes there
   efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_NEXT);
   _rows_view_loop();
   ck_assert_str_eq(efl_text_get(efl_ui_focus_manager_focus_get(view.lv)), "Row 1");

   _rows_view_shutdown(&view);
}
EFL_END_TEST

/* Rows asked for and not answered yet move before they are: they are shown
   where they are once they come. */
EFL_START_TEST(test_efl_ui_collection_view_pending_across_splice)
{
   Rows_View view;
   Rows_Model_Data *pd;

   _rows_view_setup(&view, 20, EINA_TRUE);
   pd = efl_data_scope_get(view.model, _rows_model_class_get());
   ck_assert_ptr_nonnull(pd->held);
   ck_assert_ptr_null(view.realized);

   pd->hold = EINA_FALSE;
   _rows_insert(view.model, 0, 100);
   _rows_insert(view.model, 3, 101);
   _rows_remove(view.model, 2);
   _rows_view_loop();
   _rows_release(pd);
   _rows_view_loop();
   _rows_view_shown_check(&view);

   _rows_view_shutdown(&view);
}
EFL_END_TEST

/* Rows asked for and not answered yet change order before they are: the view
   asks for what it shows again, and shows each row once, where it is. */
EFL_START_TEST(test_efl_ui_collection_view_pending_across_reorder)
{
   Rows_View view;
   Rows_Model_Data *pd;

   _rows_view_setup(&view, 20, EINA_TRUE);
   pd = efl_data_scope_get(view.model, _rows_model_class_get());
   ck_assert_ptr_nonnull(pd->held);

   pd->hold = EINA_FALSE;
   _rows_reverse(view.model);
   _rows_view_loop();
   _rows_release(pd);
   _rows_view_loop();
   _rows_view_shown_check(&view);

   _rows_view_shutdown(&view);
}
EFL_END_TEST

typedef struct
{
   Efl_Model *model;
   Eo *row;
} Row_Removal;

static void
_remove_on_unrealized(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Row_Removal *removal = data;
   Eo *row = removal->row;

   removal->row = NULL;
   if (row) efl_model_child_del(removal->model, row);
}

/* A handler of the view changes the model while the view is following a batch
   of it: the view follows that change once it is done with the first one. */
EFL_START_TEST(test_efl_ui_collection_view_model_changed_in_batch)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *rows[NUM_ITEMS];
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_List *realized = NULL;
   Row_Removal removal;
   Eina_Value v;
   char text[16];
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 300));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   eina_value_setup(&v, EINA_VALUE_TYPE_STRING);
   for (i = 0; i < NUM_ITEMS; i++)
     {
        snprintf(text, sizeof (text), "Row %d", i);
        eina_value_set(&v, text);
        rows[i] = efl_model_child_add(model);
        efl_model_property_set(rows[i], "title", &v);
     }
   eina_value_flush(&v);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                       _realized_track, &realized),
                efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                                       _unrealized_track, &realized),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   _rows_view_loop();

   // Row 1 leaves, and its item going takes row 3 away with it
   removal.model = model;
   removal.row = rows[3];
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _remove_on_unrealized, &removal);
   efl_model_child_del(model, rows[1]);
   _rows_view_loop();
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _remove_on_unrealized, &removal);
   ck_assert_ptr_null(removal.row);
   ck_assert_uint_eq(efl_model_children_count_get(model), NUM_ITEMS - 2);

   for (i = 0; i < 4; i++)
     {
        // Rows 0, 2, 4 and 5 are the first ones now
        static const int number[] = { 0, 2, 4, 5 };
        Eo *item;

        snprintf(text, sizeof (text), "Row %d", number[i]);
        item = _realized_row(realized, i);
        ck_assert_ptr_nonnull(item);
        ck_assert_str_eq(efl_text_get(item), text);
        ck_assert(efl_gfx_entity_visible_get(item));
     }

   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* The cache of the list position manager follows rows that are added,
   removed or measured again without being built again: each time it is
   needed, the place of every row must be where the sizes of the rows before
   say it is, whatever happened in between. */
#define CACHE_MAX_ROWS 400
static int _cache_sizes[CACHE_MAX_ROWS];
static unsigned int _cache_count = 0;
// The most rows the provider fills in a call
static unsigned int _cache_fill_cap = 0xffffffff;

static Efl_Ui_Position_Manager_Size_Batch_Result
_cache_size_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Size_Call_Config conf,
               Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Size_Batch_Entity *sizes = memory.mem;
   Efl_Ui_Position_Manager_Size_Batch_Result result = { 0 };
   unsigned int i, limit = conf.range.end_id - conf.range.start_id;

   for (i = 0;
        (i < limit) && (i < _cache_fill_cap) && ((conf.range.start_id + i) < _cache_count);
        i++)
     {
        sizes[i].size = EINA_SIZE2D(20, _cache_sizes[conf.range.start_id + i]);
        sizes[i].element_depth = 0;
        sizes[i].depth_leader = EINA_FALSE;
     }
   result.filled_items = i;
   return result;
}

static Efl_Gfx_Entity *_cache_dummy = NULL;

// The position manager is told that one item came or left at index
static void
_splice_tell(Efl_Ui_Position_Manager_Entity *manager, unsigned int index,
             unsigned int removed, unsigned int added)
{
   Efl_Model_Children_Step step = { .index = index, .removed = removed, .added = added };
   Eina_Slice steps = { .len = sizeof (step), .mem = &step };

   efl_ui_position_manager_entity_items_changed(manager, steps);
}

static void
_item_added(Efl_Ui_Position_Manager_Entity *manager, unsigned int index)
{
   _splice_tell(manager, index, 0, 1);
}

static void
_item_removed(Efl_Ui_Position_Manager_Entity *manager, unsigned int index)
{
   _splice_tell(manager, index, 1, 0);
}

// Every item is shown by the same object, which is all there is to move
static Efl_Ui_Position_Manager_Object_Batch_Result
_cache_object_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Request_Range range,
                 Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Object_Batch_Entity *entities = memory.mem;
   Efl_Ui_Position_Manager_Object_Batch_Result result = { 0 };
   unsigned int i, limit = range.end_id - range.start_id;

   for (i = 0; (i < limit) && range.start_id + i < _cache_count; i++)
     {
        entities[i].entity = _cache_dummy;
        entities[i].depth_leader = EINA_FALSE;
     }
   result.filled_items = i;
   return result;
}

static int _cache_content_h = -1;

static void
_cache_content_size(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Size2D *size = ev->info;

   _cache_content_h = size->h;
}

static void
_cache_places_check(Efl_Ui_Position_Manager_Entity *manager)
{
   unsigned int i;
   int y = 0;

   // The job that follows the changes gives the size of the content
   ecore_main_loop_iterate();

   for (i = 0; i < _cache_count; i++)
     {
        Eina_Rect g = efl_ui_position_manager_entity_position_single_item(manager, i);

        ck_assert_int_eq(g.y, y);
        ck_assert_int_eq(g.h, _cache_sizes[i]);
        y += _cache_sizes[i];
     }
   ck_assert_int_eq(_cache_content_h, y);
}

EFL_START_TEST(test_efl_ui_position_manager_list_cache_follows)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   unsigned int seed = 7, i, step;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   manager = efl_add(EFL_UI_POSITION_MANAGER_LIST_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_event_callback_add(manager, EFL_UI_POSITION_MANAGER_ENTITY_EVENT_CONTENT_SIZE_CHANGED,
                          _cache_content_size, NULL);
   _cache_content_h = -1;
   for (i = 0; i < 6; i++)
     {
        _cache_sizes[i] = 10 * (i + 1);
     }
   _cache_count = 6;
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _cache_size_cb, NULL, _cache_count);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 100, 1));
   _cache_places_check(manager);

   for (step = 0; step < 600; step++)
     {
        unsigned int idx;

        seed = seed * 1103515245 + 12345;
        idx = (seed >> 8) % 8;
        seed = seed * 1103515245 + 12345;
        switch ((seed >> 8) % 6)
          {
           case 0: /* added in front */
           case 1: /* added somewhere */
           case 2: /* appended */
             {
                unsigned int at;

                if (_cache_count >= CACHE_MAX_ROWS - 1) break;
                at = ((seed >> 8) % 6 == 0) ? 0 :
                  (((seed >> 8) % 6 == 2) ? _cache_count : (idx % (_cache_count + 1)));
                memmove(_cache_sizes + at + 1, _cache_sizes + at,
                        (_cache_count - at) * sizeof (int));
                _cache_sizes[at] = 5 + (seed >> 16) % 60;
                _cache_count++;
                _item_added(manager, at);
                break;
             }
           case 3: /* removed */
             {
                unsigned int at;

                if (_cache_count < 2) break;
                at = idx % _cache_count;
                memmove(_cache_sizes + at, _cache_sizes + at + 1,
                        (_cache_count - at - 1) * sizeof (int));
                _cache_count--;
                _item_removed(manager, at);
                break;
             }
           default: /* measured again */
             {
                unsigned int start = idx % _cache_count;
                unsigned int end = MIN(start + (seed >> 12) % 3, _cache_count - 1);
                unsigned int j;

                for (j = start; j <= end; j++)
                  {
                     _cache_sizes[j] = 5 + (seed >> (4 + j % 8)) % 60;
                  }
                efl_ui_position_manager_entity_item_size_changed(manager, start, end);
                break;
             }
          }
        // Not after every change: some are to pile up
        if (!((seed >> 20) % 3)) _cache_places_check(manager);
     }
   _cache_places_check(manager);
   efl_del(manager);
}
EFL_END_TEST

/* Batches of several splices and of reorders, as a model raises them, mixed
   with rows measured again: the list places every row where it is. */
EFL_START_TEST(test_efl_ui_position_manager_list_batches)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   unsigned int seed = 5, i, round;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   manager = efl_add(EFL_UI_POSITION_MANAGER_LIST_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_event_callback_add(manager, EFL_UI_POSITION_MANAGER_ENTITY_EVENT_CONTENT_SIZE_CHANGED,
                          _cache_content_size, NULL);
   _cache_content_h = -1;
   _cache_count = 40;
   for (i = 0; i < _cache_count; i++)
     {
        _cache_sizes[i] = 10 + i;
     }
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _cache_size_cb, NULL, _cache_count);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 100, 1));
   _cache_places_check(manager);

   for (round = 0; round < 300; round++)
     {
        Efl_Model_Children_Step steps[16];
        unsigned int moved[16];
        unsigned int n = 0, at = 0, k;
        Eina_Slice slice;

        seed = seed * 1103515245 + 12345;
        if (!((seed >> 8) % 3))
          {
             unsigned int start = (seed >> 12) % _cache_count;

             i = (seed >> 16) % MIN(_cache_count - start, 3);
             for (k = start; k <= start + i; k++)
               {
                  _cache_sizes[k] = 5 + (seed >> 4) % 70;
               }
             efl_ui_position_manager_entity_item_size_changed(manager, start, start + i);
          }
        seed = seed * 1103515245 + 12345;
        if (!((seed >> 8) % 4) && (_cache_count >= 2))
          {
             int old[16];
             unsigned int len = 2 + (seed >> 12) % MIN(_cache_count - 1, 14);
             unsigned int start = (seed >> 20) % (_cache_count - len + 1);

             for (k = 0; k < len; k++)
               {
                  // rotated by one and more
                  moved[k] = start + ((k + 1 + (seed >> 4) % (len - 1)) % len);
                  old[k] = _cache_sizes[start + k];
               }
             for (k = 0; k < len; k++)
               {
                  _cache_sizes[moved[k]] = old[k];
               }
             memset(steps, 0, sizeof (steps[0]));
             steps[0].index = start;
             steps[0].removed = steps[0].added = len;
             steps[0].moved.len = len * sizeof (unsigned int);
             steps[0].moved.mem = moved;
             n = 1;
          }
        else
          {
             while ((n < EINA_C_ARRAY_LENGTH(steps)) && (at <= _cache_count))
               {
                  unsigned int removed, added;

                  seed = seed * 1103515245 + 12345;
                  at += (seed >> 8) % 8;
                  if (at > _cache_count) break;
                  removed = MIN((seed >> 16) % 3, _cache_count - at);
                  added = (_cache_count < CACHE_MAX_ROWS - 8) ? (seed >> 20) % 3 : 0;
                  if (!removed && !added) added = (_cache_count < CACHE_MAX_ROWS - 8);
                  if (!removed && !added) break;
                  memmove(_cache_sizes + at + added, _cache_sizes + at + removed,
                          (_cache_count - at - removed) * sizeof (int));
                  for (k = 0; k < added; k++)
                    {
                       _cache_sizes[at + k] = 5 + (seed >> (k + 3)) % 60;
                    }
                  _cache_count += added - removed;
                  memset(steps + n, 0, sizeof (steps[0]));
                  steps[n].index = at;
                  steps[n].removed = removed;
                  steps[n].added = added;
                  n++;
                  at += added;
               }
          }
        if (!n) continue;
        slice.len = n * sizeof (steps[0]);
        slice.mem = steps;
        efl_ui_position_manager_entity_items_changed(manager, slice);
        // Not after every batch: some are to pile up
        if (!((seed >> 20) % 3)) _cache_places_check(manager);
     }
   _cache_places_check(manager);
   efl_del(manager);
}
EFL_END_TEST

/* Steps about items a manager does not have are refused, and change nothing. */
EFL_START_TEST(test_efl_ui_position_manager_unfit_steps)
{
   const Efl_Class *klasses[] = { EFL_UI_POSITION_MANAGER_LIST_CLASS,
                                  EFL_UI_POSITION_MANAGER_GRID_CLASS };
   const Efl_Model_Children_Step unfit[] = {
     { .index = 0, .removed = 11 },
     { .index = 11, .added = 1 },
     { .index = 8, .removed = 3, .added = 3 },
   };
   Efl_Ui_Win *win;
   unsigned int i, k;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   _cache_count = 10;
   for (i = 0; i < _cache_count; i++)
     {
        _cache_sizes[i] = 10;
     }

   for (k = 0; k < EINA_C_ARRAY_LENGTH(klasses); k++)
     {
        Efl_Ui_Position_Manager_Entity *manager;
        Eina_Rect last;

        manager = efl_add(klasses[k], win,
                          efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
        efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                       NULL, _cache_size_cb, NULL, _cache_count);
        efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 10, 100));
        last = efl_ui_position_manager_entity_position_single_item(manager, 9);
        for (i = 0; i < EINA_C_ARRAY_LENGTH(unfit); i++)
          {
             Eina_Slice steps = { .len = sizeof (unfit[i]), .mem = unfit + i };
             Eina_Rect now;

             EXPECT_ERROR_START;
             efl_ui_position_manager_entity_items_changed(manager, steps);
             EXPECT_ERROR_END;
             now = efl_ui_position_manager_entity_position_single_item(manager, 9);
             ck_assert_int_eq(now.y, last.y);
             ck_assert_int_eq(now.h, last.h);
          }
        efl_del(manager);
     }
}
EFL_END_TEST

/* A provider may fill fewer rows than it was asked for: those it did not fill
   are asked for again, and none is placed by what the buffer held before. */
EFL_START_TEST(test_efl_ui_position_manager_list_partial_fill)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   unsigned int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   manager = efl_add(EFL_UI_POSITION_MANAGER_LIST_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_event_callback_add(manager, EFL_UI_POSITION_MANAGER_ENTITY_EVENT_CONTENT_SIZE_CHANGED,
                          _cache_content_size, NULL);
   _cache_content_h = -1;
   _cache_count = 250;
   for (i = 0; i < _cache_count; i++)
     {
        _cache_sizes[i] = 10 + (i * 13) % 50;
     }
   _cache_fill_cap = 7;
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _cache_size_cb, NULL, _cache_count);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 100, 1));
   _cache_places_check(manager);

   // The changes asked for are filled by as few as well
   _cache_sizes[20] = 77;
   _cache_sizes[21] = 78;
   _cache_sizes[22] = 79;
   efl_ui_position_manager_entity_item_size_changed(manager, 20, 22);
   _cache_places_check(manager);
   for (i = 0; i < 30; i++)
     {
        memmove(_cache_sizes + 5, _cache_sizes + 4, (_cache_count - 4) * sizeof (int));
        _cache_sizes[5] = 30 + i;
        _cache_count++;
        _item_added(manager, 5);
     }
   _cache_places_check(manager);

   _cache_fill_cap = 0xffffffff;
   efl_del(manager);
}
EFL_END_TEST

/* A provider that gives one size to the rows nobody measured (the size of
   the view, then the shared size of a Homogeneous_Model once there is one)
   changes the size of rows it was not told about when one of them is
   measured: the first one reported was the last, and the others were still
   cached at what they had been. The cache must find that out, or items are
   placed by sizes that are not theirs. */
EFL_START_TEST(test_efl_ui_position_manager_list_cache_shared_size)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   unsigned int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   manager = efl_add(EFL_UI_POSITION_MANAGER_LIST_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_event_callback_add(manager, EFL_UI_POSITION_MANAGER_ENTITY_EVENT_CONTENT_SIZE_CHANGED,
                          _cache_content_size, NULL);
   _cache_content_h = -1;
   _cache_count = 3;
   for (i = 0; i < _cache_count; i++)
     {
        _cache_sizes[i] = 384;
     }
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _cache_size_cb, NULL, _cache_count);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 100, 1));
   _cache_places_check(manager);

   // Every row is now of the shared size, and the manager is told of the last
   for (i = 0; i < _cache_count; i++)
     {
        _cache_sizes[i] = 23;
     }
   efl_ui_position_manager_entity_item_size_changed(manager, 2, 2);
   _cache_places_check(manager);

   efl_del(manager);
}
EFL_END_TEST

/* The list position manager, told of every change by a provider whose answers
   are not the same from one time to the next, must place every item where a
   manager that is given the final items places it. The provider here gives the
   rows that nobody measured the average of those that were (so that measuring
   a row changes the size of all the others, which is not told), and fills only
   a few rows of what it is asked for at a time. Rows are changed anywhere,
   added, removed down to none, and measured past the end of the list. */
#define DIFF_MAX_ROWS 3000
static unsigned int _diff_measured[DIFF_MAX_ROWS]; // 0: not measured
static unsigned int _diff_count = 0;
static unsigned int _diff_cap = 7;
// The rows the provider was asked for, all told
static unsigned int _diff_asked = 0;
// Whether the rows nobody measured get the average (and are said to be an estimate), or 40
static Eina_Bool _diff_estimates = EINA_TRUE;

static Efl_Ui_Position_Manager_Size_Batch_Result
_diff_size_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Size_Call_Config conf,
              Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Size_Batch_Entity *sizes = memory.mem;
   Efl_Ui_Position_Manager_Size_Batch_Result result = { 0 };
   unsigned int i, limit = conf.range.end_id - conf.range.start_id;
   unsigned int sum = 0, seen = 0, average;

   for (i = 0; i < _diff_count; i++)
     {
        if (!_diff_measured[i]) continue;
        sum += _diff_measured[i];
        seen++;
     }
   average = (seen && _diff_estimates) ? sum / seen : 40;

   for (i = 0; (i < limit) && i < _diff_cap && conf.range.start_id + i < _diff_count; i++)
     {
        unsigned int measured = _diff_measured[conf.range.start_id + i];

        sizes[i].size = EINA_SIZE2D(20, measured ? measured : average);
        sizes[i].element_depth = 0;
        sizes[i].depth_leader = EINA_FALSE;
        if (!measured && _diff_estimates) result.estimated = EINA_TRUE;
     }
   result.filled_items = i;
   // (the estimate is the average: it is another when that is)
   if (_diff_estimates) result.estimate_version = average;
   _diff_asked += i;
   return result;
}

static Efl_Ui_Position_Manager_Entity *
_diff_manager_add(Efl_Ui_Win *win)
{
   Efl_Ui_Position_Manager_Entity *manager;

   manager = efl_add(EFL_UI_POSITION_MANAGER_LIST_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _diff_size_cb, NULL, _diff_count);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 100, 1));
   return manager;
}

static void
_diff_check(Efl_Ui_Win *win, Efl_Ui_Position_Manager_Entity *manager, unsigned int step)
{
   Efl_Ui_Position_Manager_Entity *fresh;
   unsigned int i;

   // The job that follows the changes
   ecore_main_loop_iterate();
   fresh = _diff_manager_add(win);
   for (i = 0; i < _diff_count; i++)
     {
        Eina_Rect a = efl_ui_position_manager_entity_position_single_item(manager, i);
        Eina_Rect b = efl_ui_position_manager_entity_position_single_item(fresh, i);

        ck_assert_msg(a.y == b.y, "step %u item %u: y %d against %d", step, i, a.y, b.y);
        ck_assert_msg(a.h == b.h, "step %u item %u: h %d against %d", step, i, a.h, b.h);
     }
   efl_del(fresh);
}

static void
_diff_run(unsigned int seed, unsigned int steps, unsigned int range)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   unsigned int i, step;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   _diff_count = 40;
   memset(_diff_measured, 0, sizeof (_diff_measured));
   for (i = 0; i < _diff_count; i += 5)
     {
        _diff_measured[i] = 10 + i;
     }
   manager = _diff_manager_add(win);
   _diff_check(win, manager, 0);

   for (step = 1; step <= steps; step++)
     {
        unsigned int idx, kind;

        seed = seed * 1103515245 + 12345;
        // Anywhere in the whole list
        idx = ((seed >> 8) & 0xffff) % (_diff_count ? _diff_count : 1);
        seed = seed * 1103515245 + 12345;
        kind = (seed >> 8) % 12;
        switch (kind)
          {
           case 0:
           case 1: /* added */
             {
                unsigned int at;

                if (_diff_count >= range) break;
                at = _diff_count ? (idx % (_diff_count + 1)) : 0;
                memmove(_diff_measured + at + 1, _diff_measured + at,
                        (_diff_count - at) * sizeof (unsigned int));
                _diff_measured[at] = (seed >> 20) % 3 ? 0 : 5 + (seed >> 16) % 60;
                _diff_count++;
                _item_added(manager, at);
                break;
             }
           case 2:
           case 3: /* removed */
             {
                if (!_diff_count) break;
                memmove(_diff_measured + idx, _diff_measured + idx + 1,
                        (_diff_count - idx - 1) * sizeof (unsigned int));
                _diff_count--;
                _item_removed(manager, idx);
                break;
             }
           case 4: /* all removed, then some come */
             {
                if ((seed >> 20) % 8) break;
                while (_diff_count)
                  {
                     _diff_count--;
                     _item_removed(manager, _diff_count);
                  }
                _diff_check(win, manager, step);
                for (i = 0; i < 3; i++)
                  {
                     _diff_measured[i] = 0;
                     _diff_count++;
                     _item_added(manager, i);
                  }
                break;
             }
           case 5: /* told of a change past the end */
             efl_ui_position_manager_entity_item_size_changed(manager, _diff_count + idx % 3,
                                                              _diff_count + 2 + idx % 3);
             break;
           default: /* measured, and only that row is told, wherever it is */
             if (!_diff_count) break;
             _diff_measured[idx] = 5 + (seed >> 16) % 60;
             efl_ui_position_manager_entity_item_size_changed(manager, idx, idx);
             break;
          }
        if (!((seed >> 20) % 4)) _diff_check(win, manager, step);
     }
   _diff_check(win, manager, step);
   efl_del(manager);
}

EFL_START_TEST(test_efl_ui_position_manager_list_differential)
{
   _diff_estimates = EINA_TRUE;
   _diff_run(3, 300, 40);
   // The long list: most of it is far from what changes
   _diff_run(17, 500, 400);
   // Answers that only change for the rows that were told of: the cache follows without asking for all
   _diff_estimates = EINA_FALSE;
   _diff_run(5, 400, 40);
   _diff_run(29, 600, 400);
}
EFL_END_TEST

/* An estimate that stays the same is not a reason to ask for every item again:
   a row that comes with the average as it was costs the rows that changed, and a
   row that is measured and changes the average makes all of them be asked
   again, and the result is what a manager that is given the final rows has. */
EFL_START_TEST(test_efl_ui_position_manager_list_estimate_stable)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   const unsigned int rows = 600;
   unsigned int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   _diff_estimates = EINA_TRUE;
   _diff_cap = 100;
   _diff_count = rows;
   memset(_diff_measured, 0, sizeof (_diff_measured));
   // (all as high as 20: the average is, whichever of them are measured)
   for (i = 0; i < _diff_count; i += 5)
     {
        _diff_measured[i] = 20;
     }
   manager = _diff_manager_add(win);
   _diff_check(win, manager, 0);

   // One more row, nobody measured it: the average is what it was
   _diff_asked = 0;
   memmove(_diff_measured + 301, _diff_measured + 300, (_diff_count - 300) * sizeof (unsigned int));
   _diff_measured[300] = 0;
   _diff_count++;
   _item_added(manager, 300);
   ecore_main_loop_iterate();
   efl_ui_position_manager_entity_position_single_item(manager, 0);
   ck_assert_uint_lt(_diff_asked, rows / 4);
   _diff_check(win, manager, 1);

   // One that was measured as the average is still the average
   _diff_asked = 0;
   _diff_measured[10] = 20;
   efl_ui_position_manager_entity_item_size_changed(manager, 11, 11);
   _diff_measured[11] = 20;
   efl_ui_position_manager_entity_item_size_changed(manager, 11, 11);
   ecore_main_loop_iterate();
   efl_ui_position_manager_entity_position_single_item(manager, 0);
   ck_assert_uint_lt(_diff_asked, rows / 4);
   _diff_check(win, manager, 2);

   // One that was measured another: the average is another, and so is every row that has it
   _diff_asked = 0;
   _diff_measured[5] = 500;
   efl_ui_position_manager_entity_item_size_changed(manager, 5, 5);
   ecore_main_loop_iterate();
   efl_ui_position_manager_entity_position_single_item(manager, 0);
   ck_assert_uint_ge(_diff_asked, rows);
   _diff_check(win, manager, 3);

   // And the same for a measured one that leaves
   _diff_asked = 0;
   memmove(_diff_measured + 5, _diff_measured + 6, (_diff_count - 6) * sizeof (unsigned int));
   _diff_count--;
   _item_removed(manager, 5);
   ecore_main_loop_iterate();
   efl_ui_position_manager_entity_position_single_item(manager, 0);
   ck_assert_uint_ge(_diff_asked, rows);
   _diff_check(win, manager, 4);

   efl_del(manager);
   _diff_cap = 7;
}
EFL_END_TEST

/* The groups of the grid position manager follow items that are added or
   removed, with the sizes that are asked for only once: a grid told of every
   change must place every item where a grid that is given the final items
   places it. Items are plain, headers of groups, or members of the group
   before them. */
static unsigned char _grid_kinds[2048];
static unsigned int _grid_asked = 0;

static Efl_Ui_Position_Manager_Size_Batch_Result
_grid_size_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Size_Call_Config conf,
              Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Size_Batch_Entity *sizes = memory.mem;
   Efl_Ui_Position_Manager_Size_Batch_Result result = { 0 };
   unsigned int i, limit = conf.range.end_id - conf.range.start_id;

   for (i = 0; (i < limit) && conf.range.start_id + i < _cache_count; i++)
     {
        unsigned char kind = _grid_kinds[conf.range.start_id + i];

        sizes[i].size = kind == 1 ? EINA_SIZE2D(200, 20) : EINA_SIZE2D(40, 30);
        sizes[i].element_depth = kind == 2 ? 1 : 0;
        sizes[i].depth_leader = kind == 1;
     }
   result.filled_items = i;
   _grid_asked += i;
   return result;
}

static Efl_Ui_Position_Manager_Entity *
_grid_manager_add(Efl_Ui_Win *win)
{
   Efl_Ui_Position_Manager_Entity *manager;

   manager = efl_add(EFL_UI_POSITION_MANAGER_GRID_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _grid_size_cb, NULL, _cache_count);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 200, 300));
   return manager;
}

static void
_grid_groups_follow(Eina_Bool plain_after_group)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager, *fresh;
   Efl_Gfx_Entity *item;
   unsigned int seed = 11, i, step;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   item = _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   {
      static const unsigned char start[] = { 0, 0, 1, 2, 2, 1, 2, 2, 2, 1, 2, 2 };

      memcpy(_grid_kinds, start, sizeof (start));
      _cache_count = sizeof (start);
   }
   manager = _grid_manager_add(win);

   for (step = 0; step < 400; step++)
     {
        unsigned int idx;
        Eina_Bool check;

        seed = seed * 1103515245 + 12345;
        idx = (seed >> 8) % 400;
        seed = seed * 1103515245 + 12345;
        if (((seed >> 8) % 3) && _cache_count < CACHE_MAX_ROWS - 1)
          {
             unsigned char kind = (seed >> 12) % 4;

             idx %= _cache_count + 1;
             // Mostly members and plain items, a header makes a group. A member
             // is after a header or a member. A plain item is not after a group,
             // unless it is asked to be (the item that ends a group is the one
             // that the layout does not count in a line, see _group_cache_require).
             kind = (kind == 3) ? 1 : ((kind == 2) ? 2 : 0);
             if (kind == 1 && idx < _cache_count && _grid_kinds[idx] == 0)
               kind = 0;
             if (kind != 1)
               kind = (idx > 0 && _grid_kinds[idx - 1] != 0 &&
                       !(plain_after_group && kind == 0)) ? 2 : 0;
             // (a member in front of a plain item would make it one: they are not in a group)
             if (kind == 2 && idx < _cache_count && _grid_kinds[idx] == 0) kind = 0;
             memmove(_grid_kinds + idx + 1, _grid_kinds + idx, _cache_count - idx);
             _grid_kinds[idx] = kind;
             _cache_count++;
             _item_added(manager, idx);
          }
        else if (_cache_count > 4)
          {
             idx %= _cache_count;
             memmove(_grid_kinds + idx, _grid_kinds + idx + 1, _cache_count - idx - 1);
             _cache_count--;
             _item_removed(manager, idx);
          }

        check = !((seed >> 20) % 2);
        if (!check) continue;
        // The same items, given to another one at once
        fresh = _grid_manager_add(win);
        for (i = 0; i < _cache_count; i++)
          {
             Eina_Rect a, b;

             // (the manager does not place the header of a group by itself)
             if (_grid_kinds[i] == 1) continue;
             a = efl_ui_position_manager_entity_position_single_item(manager, i);
             b = efl_ui_position_manager_entity_position_single_item(fresh, i);
             ck_assert_int_eq(a.x, b.x);
             ck_assert_int_eq(a.y, b.y);
             ck_assert_int_eq(a.w, b.w);
             ck_assert_int_eq(a.h, b.h);
          }
        efl_del(fresh);
     }
   efl_del(manager);
}

EFL_START_TEST(test_efl_ui_position_manager_grid_groups_follow)
{
   _grid_groups_follow(EINA_FALSE);
}
EFL_END_TEST

// The same, with plain items after a group as well
EFL_START_TEST(test_efl_ui_position_manager_grid_groups_follow_plain_after_group)
{
   _grid_groups_follow(EINA_TRUE);
}
EFL_END_TEST

// A grid given the final items at once places every item as this one does
static void
_grid_same_as_fresh(Efl_Ui_Win *win, Efl_Ui_Position_Manager_Entity *manager)
{
   Efl_Ui_Position_Manager_Entity *fresh = _grid_manager_add(win);
   unsigned int i;

   for (i = 0; i < _cache_count; i++)
     {
        Eina_Rect a, b;

        if (_grid_kinds[i] == 1) continue;
        a = efl_ui_position_manager_entity_position_single_item(manager, i);
        b = efl_ui_position_manager_entity_position_single_item(fresh, i);
        ck_assert_int_eq(a.x, b.x);
        ck_assert_int_eq(a.y, b.y);
        ck_assert_int_eq(a.w, b.w);
        ck_assert_int_eq(a.h, b.h);
     }
   efl_del(fresh);
}

static void
_grid_tell(Efl_Ui_Position_Manager_Entity *manager, const Efl_Model_Children_Step *steps,
           unsigned int count)
{
   Eina_Slice slice = { .len = count * sizeof (Efl_Model_Children_Step), .mem = steps };

   efl_ui_position_manager_entity_items_changed(manager, slice);
}

/* A batch of several steps, and reorders that keep or break the groups */
EFL_START_TEST(test_efl_ui_position_manager_grid_batches)
{
   static const unsigned char start[] = { 0, 0, 1, 2, 2, 2, 1, 2, 2, 2, 2, 2 };
   static const unsigned char swapped[] = { 0, 0, 1, 2, 2, 2, 2, 2, 1, 2, 2, 2 };
   // The two groups trade places: 4 items, then 6
   const unsigned int groups[] = { 8, 9, 10, 11, 2, 3, 4, 5, 6, 7 };
   const unsigned int members[] = { 5, 3, 4 };
   const Efl_Model_Children_Step group_swap =
     { .index = 2, .removed = 10, .added = 10, .moved = { sizeof (groups), { groups } } };
   const Efl_Model_Children_Step member_turn =
     { .index = 3, .removed = 3, .added = 3, .moved = { sizeof (members), { members } } };
   const Efl_Model_Children_Step splices[] =
     {
        { .index = 0, .removed = 1, .added = 0 },
        { .index = 2, .removed = 0, .added = 2 },
        { .index = 10, .removed = 2, .added = 0 },
     };
   Efl_Ui_Position_Manager_Entity *manager;
   Efl_Ui_Win *win;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   memcpy(_grid_kinds, start, sizeof (start));
   _cache_count = sizeof (start);
   manager = _grid_manager_add(win);
   _grid_same_as_fresh(win, manager);

   // Members of one group changing places ask for no size
   ecore_main_loop_iterate();
   _grid_asked = 0;
   _grid_tell(manager, &member_turn, 1);
   ck_assert_uint_eq(_grid_asked, 0);
   ecore_main_loop_iterate();
   _grid_same_as_fresh(win, manager);

   memcpy(_grid_kinds, swapped, sizeof (swapped));
   _grid_tell(manager, &group_swap, 1);
   _grid_same_as_fresh(win, manager);

   // One plain item goes, two members come in the first group, two leave the second
   {
      static const unsigned char after[] = { 0, 1, 2, 2, 2, 2, 2, 2, 2, 1, 2 };

      memcpy(_grid_kinds, after, sizeof (after));
      _cache_count = sizeof (after);
   }
   _grid_tell(manager, splices, EINA_C_ARRAY_LENGTH(splices));
   _grid_same_as_fresh(win, manager);
   efl_del(manager);
}
EFL_END_TEST

/* The minimum size the grid knows is stale when it is asked to place or find
   an item, and what it is rebuilt from is nothing that is measured: the
   rebuild leaves it at 0x0, and nothing the request then does may divide by
   it. */
static Eina_Bool _sizes_unmeasured;

static Efl_Ui_Position_Manager_Size_Batch_Result
_unmeasured_size_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Size_Call_Config conf,
                    Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Size_Batch_Entity *sizes = memory.mem;
   Efl_Ui_Position_Manager_Size_Batch_Result result = { 0 };
   unsigned int i, limit = conf.range.end_id - conf.range.start_id;

   for (i = 0; i < limit && conf.range.start_id + i < _cache_count; i++)
     {
        sizes[i].size = _sizes_unmeasured ? EINA_SIZE2D(0, 0) : EINA_SIZE2D(40, 30);
        sizes[i].element_depth = 0;
        sizes[i].depth_leader = (conf.range.start_id + i) == 0;
     }
   result.filled_items = i;
   return result;
}

EFL_START_TEST(test_efl_ui_position_manager_grid_group_header_unmeasured)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   Eina_Rect geom;
   int step;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   _cache_count = 0;
   _sizes_unmeasured = EINA_FALSE;
   manager = efl_add(EFL_UI_POSITION_MANAGER_GRID_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _unmeasured_size_cb, NULL, 0);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 200, 300));
   _cache_count = 1;
   _item_added(manager, 0);
   for (step = 0; step < 5; step++)
     {
        ecore_main_loop_iterate();
     }
   geom = efl_ui_position_manager_entity_position_single_item(manager, 0);
   ck_assert_int_gt(geom.w, 0);

   _sizes_unmeasured = EINA_TRUE;
   _cache_count = 2;
   _item_added(manager, 0);
   geom = efl_ui_position_manager_entity_position_single_item(manager, 0);
   ck_assert_int_eq(geom.x, 0);
   ck_assert_int_eq(geom.y, 0);
   ck_assert_int_eq(geom.w, 0);
   ck_assert_int_eq(geom.h, 0);
   for (step = 0; step < 5; step++)
     {
        ecore_main_loop_iterate();
     }

   efl_del(manager);
}
EFL_END_TEST

// Items appended to a grid with a group followed by plain items are put in the groups that
// are known, and the sizes of the others are not asked for again: asking for the sizes of
// twice the items costs twice, not four times.
static unsigned int
_grid_appends_asked(unsigned int appends, Efl_Ui_Win *win, Efl_Gfx_Entity *item)
{
   Efl_Ui_Position_Manager_Entity *manager, *fresh;
   unsigned int i;
   static const unsigned char start[] = { 1, 2, 2, 0, 0, 0 };

   memcpy(_grid_kinds, start, sizeof (start));
   _cache_count = sizeof (start);
   manager = _grid_manager_add(win);
   // (the groups are known)
   efl_ui_position_manager_entity_position_single_item(manager, 3);

   _grid_asked = 0;
   for (i = 0; i < appends; i++)
     {
        _grid_kinds[_cache_count] = 0;
        _cache_count++;
        _item_added(manager, _cache_count - 1);
        efl_ui_position_manager_entity_position_single_item(manager, _cache_count - 1);
     }
   i = _grid_asked;

   // what it placed is what a grid that is given the items at once places
   fresh = _grid_manager_add(win);
   for (appends = 3; appends < _cache_count; appends += 97)
     {
        Eina_Rect a = efl_ui_position_manager_entity_position_single_item(manager, appends);
        Eina_Rect b = efl_ui_position_manager_entity_position_single_item(fresh, appends);

        ck_assert_int_eq(a.x, b.x);
        ck_assert_int_eq(a.y, b.y);
     }
   efl_del(fresh);
   efl_del(manager);
   return i;
}

EFL_START_TEST(test_efl_ui_position_manager_grid_group_appends_linear)
{
   Efl_Ui_Win *win;
   Efl_Gfx_Entity *item;
   unsigned int n = 500, asked_n, asked_2n;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   item = _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);

   asked_n = _grid_appends_asked(n, win, item);
   asked_2n = _grid_appends_asked(2 * n, win, item);
   // (linear is 2 times, a full build for each is 4 times)
   ck_assert_uint_lt(asked_2n, asked_n * 3);
}
EFL_END_TEST

/* A position manager that counts the rows the view is asked the size of on
   its behalf: the size callback the view gave it is wrapped by one that counts
   what goes through. The rows asked for to be fetched (measured, built) and
   the ones asked only as far as they are known (no_fetch) are not the same cost,
   and are counted apart. */
static Efl_Ui_Position_Manager_Size_Batch_Callback _counted_size_access = NULL;
static unsigned int _counted_calls = 0;
static unsigned int _counted_rows = 0;
static unsigned int _counted_known_rows = 0;

static Efl_Ui_Position_Manager_Size_Batch_Result
_counting_size_cb(void *data, Efl_Ui_Position_Manager_Size_Call_Config conf, Eina_Rw_Slice memory)
{
   _counted_calls++;
   if (conf.no_fetch)
     {
        _counted_known_rows += conf.range.end_id - conf.range.start_id;
     }
   else
     {
        _counted_rows += conf.range.end_id - conf.range.start_id;
     }
   return _counted_size_access(data, conf, memory);
}

static void
_counting_data_access_set(Eo *obj, void *pd EINA_UNUSED, Efl_Ui_Win *canvas,
                          void *obj_access_data,
                          Efl_Ui_Position_Manager_Object_Batch_Callback obj_access,
                          Eina_Free_Cb obj_access_free_cb,
                          void *size_access_data,
                          Efl_Ui_Position_Manager_Size_Batch_Callback size_access,
                          Eina_Free_Cb size_access_free_cb, int size)
{
   _counted_size_access = size_access;
   efl_ui_position_manager_entity_data_access_set(efl_super(obj, efl_class_get(obj)),
                                                  canvas, obj_access_data, obj_access,
                                                  obj_access_free_cb, size_access_data,
                                                  size_access ? _counting_size_cb : NULL,
                                                  size_access_free_cb, size);
}

static Eina_Bool
_counting_manager_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
                  EFL_OBJECT_OP_FUNC(efl_ui_position_manager_entity_data_access_set,
                                     _counting_data_access_set));

   return efl_class_functions_set(klass, &ops, NULL);
}

// (made at each call, and not kept in a static: a class made with efl_class_new
// is freed with the Eo shutdown, and the tests that are not forked init and shut
// the library down for each test, so a pointer kept from one test would dangle in
// the next. It is called once per test, so there is nothing to save.)
static const Efl_Class *
_counting_manager_class_get(Eina_Bool grid)
{
   static const Efl_Class_Description list_desc = {
      EO_VERSION,
      "Test_Counting_List_Position_Manager",
      EFL_CLASS_TYPE_REGULAR,
      0,
      _counting_manager_initializer,
      NULL,
      NULL
   };
   static const Efl_Class_Description grid_desc = {
      EO_VERSION,
      "Test_Counting_Grid_Position_Manager",
      EFL_CLASS_TYPE_REGULAR,
      0,
      _counting_manager_initializer,
      NULL,
      NULL
   };

   return efl_class_new(grid ? &grid_desc : &list_desc,
                        grid ? EFL_UI_POSITION_MANAGER_GRID_CLASS : EFL_UI_POSITION_MANAGER_LIST_CLASS,
                        NULL);
}

/* Rows are added one at a time to a view that is showing an Exact_Model, as a
   listing arriving does, with the loop let to idle in between or not. The
   rows the view is asked the size of while that goes on are counted. */
static unsigned int
_single_adds_rows(int rows, Eina_Bool idle, Eina_Bool grid, unsigned int *known,
                  unsigned int *half, unsigned int *known_half)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *sizes;
   Efl_Ui_Factory *fl;
   Efl_Ui_List_View *lv;
   Efl_Ui_Position_Manager_Entity *manager;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));

   model = _make_model(win);
   sizes = efl_add(EFL_UI_EXACT_MODEL_CLASS, win, efl_ui_view_model_set(efl_added, model));
   manager = efl_new(_counting_manager_class_get(grid));
   fl = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_PLACEHOLDER_ITEM_CLASS),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                       _row_height_on_build, NULL));
   lv = efl_add(grid ? EFL_UI_GRID_VIEW_CLASS : EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_position_manager_set(efl_added, manager),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, sizes));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   _counted_calls = 0;
   _counted_rows = 0;
   _counted_known_rows = 0;
   for (i = 0; i < rows; i++)
     {
        efl_model_child_add(model);
        if (idle) wait_timer(0.0);
        // (what the first half of the rows cost, to compare with the second)
        if ((i + 1 == rows / 2) && half)
          {
             *half = _counted_rows;
             *known_half = _counted_known_rows;
          }
     }
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(efl_model_children_count_get(model), NUM_ITEMS + rows);
   if (known) *known = _counted_known_rows;
   return _counted_rows;
}

/* Each addition must not cost the work of all the rows already there: the
   number of rows the view is asked the size of grows with the rows added, and
   not with the rows added times the rows there are (2000 added one by one
   used to make it two million). A few rows are asked about for each, to
   be sure what is not asked again is the same. */
EFL_START_TEST(test_efl_ui_collection_view_many_single_adds)
{
   const int rows = SINGLE_ADDS;
   unsigned int counted;

   counted = _single_adds_rows(rows, EINA_FALSE, EINA_FALSE, NULL, NULL, NULL);
   ck_assert_uint_lt(counted, rows * 20);
}
EFL_END_TEST

// The same with the loop let to idle after each row, as a listing that
// arrives slowly does.
EFL_START_TEST(test_efl_ui_collection_view_many_single_adds_idle)
{
   const int rows = SINGLE_ADDS;
   unsigned int counted;

   counted = _single_adds_rows(rows, EINA_TRUE, EINA_FALSE, NULL, NULL, NULL);
   ck_assert_uint_lt(counted, rows * 20);
}
EFL_END_TEST

// And a grid, which keeps its items in groups and asks for the size of all of
// them to build those. A screen shows many of its cells, so it is asked about more rows
// than a list: what is looked at is how that grows, which is with the rows added (the
// second half of the rows costs what the first did, where the work of all the rows there
// are for each addition would make it three times as much), for the rows that are fetched
// and for those that are asked as far as they are known.
EFL_START_TEST(test_efl_ui_collection_view_many_single_adds_grid)
{
   const int rows = SINGLE_ADDS;
   unsigned int fetched, known, fetched_half, known_half;

   fetched = _single_adds_rows(rows, EINA_TRUE, EINA_TRUE, &known, &fetched_half, &known_half);
   ck_assert_uint_gt(fetched_half, 0);
   ck_assert_uint_lt(fetched - fetched_half, fetched_half * 2);
   ck_assert_uint_lt(known - known_half, known_half * 2 + 1);
}
EFL_END_TEST

static Eina_Future *
_skip_first_row(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child)
{
   Eina_Value *initial = efl_model_property_get(child, "initial");
   int row = 0;

   eina_value_int_get(initial, &row);
   eina_value_free(initial);
   return efl_loop_future_resolved(parent, eina_value_bool_init(row != 0));
}

/* A view over a model that renumbers the rows of an Exact_Model (a
   Filter_Model that does not keep the first one) must not read a size by the
   index the row has in the view: the Exact_Model keeps it under the index of
   the row in the source. Each row has the height its own index in the view
   says. */
EFL_START_TEST(test_efl_ui_collection_view_exact_model_renumbered)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *sizes, *filtered;
   Efl_Ui_Factory *fl;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL, *l;
   Efl_Gfx_Entity *item;
   int errors = 0, i, checked = 0;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 100));
   eina_log_print_cb_set(_count_err_cri, &errors);

   model = _make_model(win);
   sizes = efl_add(EFL_UI_EXACT_MODEL_CLASS, win, efl_ui_view_model_set(efl_added, model));
   filtered = efl_add(EFL_FILTER_MODEL_CLASS, win,
                      efl_ui_view_model_set(efl_added, sizes),
                      efl_filter_model_filter_set(efl_added, NULL, _skip_first_row, NULL));
   fl = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_PLACEHOLDER_ITEM_CLASS),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                       _row_height_on_build, NULL));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, filtered));
   efl_content_set(win, lv);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   EINA_LIST_FOREACH(realized, l, item)
     {
        Eina_Rect g = efl_gfx_entity_geometry_get(item);

        if (g.h == 0) continue;
        ck_assert_int_eq(g.h, (efl_composite_model_index_get(efl_ui_view_model_get(item)) % 2) ?
                         40 : 90);
        checked++;
     }
   ck_assert_int_ge(checked, 2);

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                          _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED,
                          _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* The grid has the size of its biggest item for all of them, and an item that
   goes may have been it: what it gives once it is gone is the biggest of those
   that are left. */
static Efl_Ui_Position_Manager_Size_Batch_Result
_gridw_size_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Size_Call_Config conf,
               Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Size_Batch_Entity *sizes = memory.mem;
   Efl_Ui_Position_Manager_Size_Batch_Result result = { 0 };
   unsigned int i, limit = conf.range.end_id - conf.range.start_id;

   for (i = 0; (i < limit) && conf.range.start_id + i < _cache_count; i++)
     {
        sizes[i].size = EINA_SIZE2D(_cache_sizes[conf.range.start_id + i], 30);
        sizes[i].element_depth = 0;
        sizes[i].depth_leader = EINA_FALSE;
     }
   result.filled_items = i;
   return result;
}

static int _gridw_min_w = -1;

static void
_gridw_min_size(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Size2D *size = ev->info;

   _gridw_min_w = size->w;
}

EFL_START_TEST(test_efl_ui_position_manager_grid_min_size_goes_down)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   static const int widths[] = { 40, 90, 60, 50, 90 };
   unsigned int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   _cache_count = EINA_C_ARRAY_LENGTH(widths);
   for (i = 0; i < _cache_count; i++)
     {
        _cache_sizes[i] = widths[i];
     }
   manager = efl_add(EFL_UI_POSITION_MANAGER_GRID_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_event_callback_add(manager, EFL_UI_POSITION_MANAGER_ENTITY_EVENT_CONTENT_MIN_SIZE_CHANGED,
                          _gridw_min_size, NULL);
   _gridw_min_w = -1;
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _gridw_size_cb, NULL, _cache_count);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 200, 300));
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_position_manager_entity_position_single_item(manager, 0).w, 90);

   // One of the two biggest goes: nothing changes
   memmove(_cache_sizes + 1, _cache_sizes + 2, 3 * sizeof (int));
   _cache_count--;
   _item_removed(manager, 1);
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_position_manager_entity_position_single_item(manager, 0).w, 90);

   // The last of them
   _cache_count--;
   _item_removed(manager, _cache_count);
   ecore_main_loop_iterate();
   ck_assert_int_eq(efl_ui_position_manager_entity_position_single_item(manager, 0).w, 60);
   ck_assert_int_eq(_gridw_min_w, 60);

   efl_del(manager);
}
EFL_END_TEST

/* What the grid asks again when an item goes is only what is known: a provider
   that does not know a size says so (0x0) when it is told not to fetch, and
   is asked nothing else. */
static unsigned int _known_calls = 0;
static unsigned int _full_calls = 0;

static Efl_Ui_Position_Manager_Size_Batch_Result
_known_size_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Size_Call_Config conf,
               Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Size_Batch_Entity *sizes = memory.mem;
   Efl_Ui_Position_Manager_Size_Batch_Result result = { 0 };
   unsigned int i, limit = conf.range.end_id - conf.range.start_id;

   if (conf.no_fetch)
     {
        _known_calls++;
     }
   else if (conf.cache_request)
     {
        _full_calls++;
     }
   for (i = 0; (i < limit) && conf.range.start_id + i < _cache_count; i++)
     {
        unsigned int id = conf.range.start_id + i;

        // (only the first two items are known, when that is all that is wanted)
        sizes[i].size = (conf.no_fetch && id >= 2) ? EINA_SIZE2D(0, 0) :
          EINA_SIZE2D(_cache_sizes[id], 30);
        sizes[i].element_depth = 0;
        sizes[i].depth_leader = EINA_FALSE;
     }
   result.filled_items = i;
   return result;
}

EFL_START_TEST(test_efl_ui_position_manager_grid_min_size_known_only)
{
   Efl_Ui_Win *win;
   Efl_Ui_Position_Manager_Entity *manager;
   static const int widths[] = { 40, 95, 60, 50, 90 };
   unsigned int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   _cache_dummy = efl_add(EFL_UI_BUTTON_CLASS, win);
   _cache_count = EINA_C_ARRAY_LENGTH(widths);
   for (i = 0; i < _cache_count; i++)
     {
        _cache_sizes[i] = widths[i];
     }
   manager = efl_add(EFL_UI_POSITION_MANAGER_GRID_CLASS, win,
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_ui_position_manager_entity_data_access_set(manager, win, NULL, _cache_object_cb, NULL,
                                                  NULL, _known_size_cb, NULL, _cache_count);
   efl_ui_position_manager_entity_viewport_set(manager, EINA_RECT(0, 0, 200, 300));
   ecore_main_loop_iterate();
   // (the biggest of the known ones, which are the first two, and not the 90 that is not known)
   ck_assert_int_eq(efl_ui_position_manager_entity_position_single_item(manager, 0).w, 95);

   // The item that gave the biggest one goes: the others that are known give theirs
   _known_calls = _full_calls = 0;
   _cache_count--;
   for (i = 1; i < _cache_count; i++)
     {
        _cache_sizes[i] = widths[i + 1];
     }
   _item_removed(manager, 1);
   ecore_main_loop_iterate();
   ck_assert_uint_gt(_known_calls, 0);
   ck_assert_uint_eq(_full_calls, 0);
   ck_assert_int_eq(efl_ui_position_manager_entity_position_single_item(manager, 0).w, 60);

   efl_del(manager);
}
EFL_END_TEST

/* An Exact_Model that counts the rows that are fetched from it. */
static unsigned int _fetched_rows = 0;
static unsigned int _fetched_past_end = 0;

static Eina_Future *
_fetch_counting_slice_get(Eo *obj, void *pd EINA_UNUSED, unsigned int start, unsigned int count)
{
   _fetched_rows += count;
   if ((uint64_t) start + count > efl_model_children_count_get(obj))
     _fetched_past_end++;
   return efl_model_children_slice_get(efl_super(obj, efl_class_get(obj)), start, count);
}

static Eina_Bool
_fetch_counting_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
                  EFL_OBJECT_OP_FUNC(efl_model_children_slice_get, _fetch_counting_slice_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class *
_fetch_counting_class_get(const Efl_Class *parent)
{
   static const Efl_Class_Description desc = {
      EO_VERSION,
      "Test_Fetch_Counting_Model",
      EFL_CLASS_TYPE_REGULAR,
      0,
      _fetch_counting_initializer,
      NULL,
      NULL
   };

   // (not kept, see _counting_manager_class_get)
   return efl_class_new(&desc, parent, NULL);
}

/* The biggest minimum size of a grid is asked again when an item goes, and is
   made of what the model already knows: the rows nobody built are not fetched
   to be asked about (that would be every row of a list of a hundred thousand
   when one is removed). */
EFL_START_TEST(test_efl_ui_collection_view_grid_remove_fetches_nothing)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *sizes, *last = NULL;
   Efl_Ui_Factory *fl;
   Efl_Ui_Grid_View *gv;
   Efl_Ui_Position_Manager_Entity *manager;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));

   model = _make_model(win);
   for (i = 0; i < 700; i++)
     {
        last = efl_model_child_add(model);
     }
   sizes = efl_add(_fetch_counting_class_get(EFL_UI_EXACT_MODEL_CLASS), win,
                   efl_ui_view_model_set(efl_added, model));
   manager = efl_add(EFL_UI_POSITION_MANAGER_GRID_CLASS, win);
   fl = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_PLACEHOLDER_ITEM_CLASS),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                       _row_height_on_build, NULL));
   gv = efl_add(EFL_UI_GRID_VIEW_CLASS, win,
                efl_ui_collection_view_position_manager_set(efl_added, manager),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, sizes));
   efl_content_set(win, gv);
   get_me_to_those_events(gv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   // The last one, which nobody built
   _fetched_rows = 0;
   efl_model_child_del(efl_ui_view_model_get(model), last);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(efl_model_children_count_get(sizes), 749);
   ck_assert_uint_lt(_fetched_rows, 100);
}
EFL_END_TEST

/* A row removed far past those the view keeps asks for no row that does not
   exist. */
EFL_START_TEST(test_efl_ui_collection_view_remove_far_row)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *select, *sizes, *rows[200];
   Efl_Ui_Factory *fl;
   Efl_Ui_List_View *lv;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   for (i = 0; i < 200; i++)
     {
        rows[i] = efl_model_child_add(model);
     }
   // (selection and sizes, so the view asks this very model for its rows)
   select = efl_add(EFL_UI_SELECT_MODEL_CLASS, win, efl_ui_view_model_set(efl_added, model));
   sizes = efl_add(_fetch_counting_class_get(EFL_UI_EXACT_MODEL_CLASS), win,
                   efl_ui_view_model_set(efl_added, select));
   fl = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_PLACEHOLDER_ITEM_CLASS),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                       _row_height_on_build, NULL));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, sizes));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   _fetched_past_end = 0;
   efl_model_child_del(model, rows[150]);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(_fetched_past_end, 0);
}
EFL_END_TEST

/* A list over an Average_Model: the rows nobody measured are as high as the
   average of those that were. */
#define AVG_ROWS 300

static unsigned int _avg_row_height = 40;

static void
_row_height_avg(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Efl_Gfx_Entity *item = ev->info;

   efl_gfx_hint_size_min_set(item, EINA_SIZE2D(0, _avg_row_height));
}

static Eina_Value
_avg_rows_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **rows = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        rows[i] = efl_ref(c);
     }
   return v;
}

/* Every item is where the heights the model has for the rows say, and the rows
   nobody measured are the average of those that were. */
static void
_avg_positions_check(Efl_Ui_Position_Manager_Entity *manager, Efl_Model *sizes, unsigned int n)
{
   Eo *rows[AVG_ROWS + 8] = { NULL };
   unsigned int heights[AVG_ROWS + 8];
   unsigned int i, sum = 0, seen = 0, average, y = 0;
   int loops;

   eina_future_then(efl_model_children_slice_get(sizes, 0, n), _avg_rows_then, rows, NULL);
   for (loops = 0; (loops < 20) && !rows[n - 1]; loops++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_ptr_ne(rows[n - 1], NULL);
   for (i = 0; i < n; i++)
     {
        Eina_Value *v = efl_model_property_get(rows[i], "self.height");
        unsigned int h = 0;

        heights[i] = 0;
        if (eina_value_type_get(v) != EINA_VALUE_TYPE_ERROR && eina_value_uint_convert(v, &h))
          {
             heights[i] = h;
             sum += h;
             seen++;
          }
        eina_value_free(v);
     }
   average = seen ? sum / seen : 0;
   for (i = 0; i < n; i++)
     {
        Eina_Rect r = efl_ui_position_manager_entity_position_single_item(manager, i);
        unsigned int expected = heights[i] ? heights[i] : average;

        ck_assert_int_eq(r.y, y);
        ck_assert_int_eq(r.h, expected);
        y += expected;
        efl_unref(rows[i]);
     }
}

EFL_START_TEST(test_efl_ui_collection_view_average_model_estimates)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *sizes;
   Efl_Ui_Factory *fl;
   Efl_Ui_List_View *lv;
   Efl_Ui_Position_Manager_Entity *manager;
   Efl_Model *base;
   unsigned int count;
   int i;

   _avg_row_height = 40;
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));

   model = _make_model(win);
   for (i = NUM_ITEMS; i < AVG_ROWS - 1; i++)
     {
        efl_model_child_add(model);
     }
   base = efl_ui_view_model_get(model);
   sizes = efl_add(EFL_UI_AVERAGE_MODEL_CLASS, win, efl_ui_view_model_set(efl_added, model));
   manager = efl_new(_counting_manager_class_get(EINA_FALSE));
   fl = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_PLACEHOLDER_ITEM_CLASS),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                       _row_height_avg, NULL));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_position_manager_set(efl_added, manager),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, sizes));
   efl_content_set(win, lv);
   get_me_to_those_events(lv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }
   count = efl_model_children_count_get(sizes);
   ck_assert_uint_eq(count, AVG_ROWS - 1);
   _avg_positions_check(manager, sizes, count);

   // A row comes at the end, and is measured the same as the others: the average is what it was
   _counted_rows = 0;
   efl_model_child_add(base);
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
   count = efl_model_children_count_get(sizes);
   ck_assert_uint_eq(count, AVG_ROWS);
   ck_assert_uint_lt(_counted_rows, AVG_ROWS / 3);
   _avg_positions_check(manager, sizes, count);

   // The ones that come are higher: the average is another, and every row has it
   _avg_row_height = 200;
   _counted_rows = 0;
   for (i = 0; i < 3; i++)
     {
        efl_model_child_add(base);
     }
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
   count = efl_model_children_count_get(sizes);
   ck_assert_uint_eq(count, AVG_ROWS + 3);
   ck_assert_uint_ge(_counted_rows, count);
   _avg_positions_check(manager, sizes, count);
}
EFL_END_TEST

static void
_cell_size(void *data EINA_UNUSED, const Efl_Event *ev)
{
   efl_gfx_hint_size_min_set(ev->info, EINA_SIZE2D(60, 40));
}

// A grid over an Average_Model, scrolled down, with a row that comes at the
// start: what is said for the rows nobody measured (the size of the view) is
// not the size of a cell, and the cells are not made as wide as the view,
// which is one column.
EFL_START_TEST(test_efl_ui_collection_view_average_model_grid_prepend)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *sizes, *base;
   Efl_Ui_Factory *fl;
   Efl_Ui_Grid_View *gv;
   Efl_Ui_Position_Manager_Entity *manager;
   Eina_Rect r0, r1;
   int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 300));

   model = _make_model(win);
   for (i = NUM_ITEMS; i < AVG_ROWS; i++)
     {
        efl_model_child_add(model);
     }
   base = efl_ui_view_model_get(model);
   sizes = efl_add(EFL_UI_AVERAGE_MODEL_CLASS, win, efl_ui_view_model_set(efl_added, model));
   manager = efl_new(EFL_UI_POSITION_MANAGER_GRID_CLASS);
   fl = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_PLACEHOLDER_ITEM_CLASS),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                       _cell_size, NULL));
   gv = efl_add(EFL_UI_GRID_VIEW_CLASS, win,
                efl_ui_collection_view_position_manager_set(efl_added, manager),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, sizes));
   efl_content_set(win, gv);
   get_me_to_those_events(gv);
   for (i = 0; i < 50; i++)
     {
        ecore_main_loop_iterate();
     }

   efl_ui_scrollable_content_pos_set(gv, EINA_POSITION2D(0, 2000));
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
   r0 = efl_ui_position_manager_entity_position_single_item(manager, 0);
   r1 = efl_ui_position_manager_entity_position_single_item(manager, 1);
   ck_assert_int_eq(r0.y, r1.y);
   ck_assert_int_gt(r1.x, r0.x);

   efl_model_child_add(base);
   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(efl_model_children_count_get(sizes), AVG_ROWS + 1);
   r0 = efl_ui_position_manager_entity_position_single_item(manager, 0);
   r1 = efl_ui_position_manager_entity_position_single_item(manager, 1);
   ck_assert_int_eq(r0.y, r1.y);
   ck_assert_int_gt(r1.x, r0.x);
   ck_assert_int_le(r0.w, 100);
}
EFL_END_TEST

// A view holds on to its factory only while it lives: once it is gone the
// factory is back to the references its owner keeps, so the factory and every
// factory bound to it go away with their owner.
EFL_START_TEST(efl_ui_collection_view_lets_go_of_its_factory)
{
   Efl_Ui_Win *win;
   Efl_Ui_Factory *fl;
   Efl_Ui_Collection_View *cv;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   /* A factory needs a loop to live on: the window owns it. */
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   ck_assert_int_eq(efl_ref_count(fl), 1);

   cv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, _make_model(win)));
   efl_content_set(win, cv);
   get_me_to_those_events(cv);

   efl_del(cv);
   ck_assert_int_eq(efl_ref_count(fl), 1);
}
EFL_END_TEST

// A select model the application gives the view is reused by it, and the
// view lets go only of the references it took: the application's own is left.
EFL_START_TEST(efl_ui_collection_view_keeps_a_given_select_model)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *selection;
   Efl_Ui_Factory *fl;
   Efl_Ui_Collection_View *cv;
   int refs;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   model = _make_model(win);
   selection = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, win,
                           efl_ui_view_model_set(efl_added, model));
   refs = efl_ref_count(selection);

   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   cv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, selection));
   efl_content_set(win, cv);
   get_me_to_those_events(cv);
   ck_assert_int_gt(efl_ref_count(selection), refs);

   efl_del(cv);
   ck_assert_int_eq(efl_ref_count(selection), refs);
   efl_unref(selection);
}
EFL_END_TEST

static void
_realized_alive_cb(void *data, const Efl_Event *ev)
{
   int *counts = data;

   counts[0]++;
   if (efl_invalidated_get(ev->info)) counts[1]++;
}

/* A factory outlives the view it served, and keeps what the view gave back
 * to reuse for the next one. What it keeps must still be there: the items
 * were members of the dead view's pan, which took them down with it. */
static void
_factory_outlives_view(const Efl_Class *klass)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_Collection_View *first, *second;
   Efl_Ui_Factory *fl;
   int counts[2] = { 0, 0 };

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));

   model = _make_model(win);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   first = efl_add(klass, win,
                   efl_ui_collection_view_factory_set(efl_added, fl),
                   efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, first);
   efl_gfx_entity_visible_set(win, EINA_TRUE);
   get_me_to_those_events(first);

   efl_del(first);
   get_me_to_those_events(win);

   second = efl_add(klass, win,
                    efl_ui_collection_view_factory_set(efl_added, fl),
                    efl_ui_view_model_set(efl_added, model),
                    efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                           _realized_alive_cb, counts));
   efl_content_set(win, second);
   get_me_to_those_events(second);

   ck_assert_int_gt(counts[0], 0);
   ck_assert_int_eq(counts[1], 0);
}

EFL_START_TEST(efl_ui_collection_view_factory_outlives_a_deleted_view)
{
   _factory_outlives_view(EFL_UI_COLLECTION_VIEW_CLASS);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_list_view_factory_outlives_a_deleted_view)
{
   _factory_outlives_view(EFL_UI_LIST_VIEW_CLASS);
}
EFL_END_TEST

static void
_theme_applied_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

static void
_count_themes_cb(void *data, const Efl_Event *ev)
{
   int *counts = data;

   /* One counter per item made, in the order they are made. */
   efl_event_callback_add(ev->info, EFL_UI_LAYOUT_EVENT_THEME_CHANGED,
                          _theme_applied_cb, &counts[1 + counts[0]++]);
}

/* A row's item goes back to the factory and comes out again as the view
 * scrolls. What it is as the view's sub-object is not taken apart and put
 * together each time: with a scale or a theme of its own in the chain, that
 * is the whole theme applied again for every row that comes into view. */
static void
_scroll_does_not_apply_themes_again(double scale, Eina_Bool own_theme)
{
   Efl_Ui_Win *win;
   Efl_Model *model;
   Efl_Ui_Collection_View *lv;
   Efl_Ui_Factory *fl;
   int counts[64] = { 0 };
   int i, before, after, made;
   Elm_Theme *th = NULL;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
   model = _make_model(win);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS),
                efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_CONSTRUCTING,
                                       _count_themes_cb, counts));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_gfx_entity_scale_set(efl_added, scale),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   if (own_theme)
     {
        th = elm_theme_new();
        elm_theme_set(th, "default");
        elm_object_theme_set(lv, th);
     }
   efl_content_set(win, lv);
   efl_gfx_entity_visible_set(win, EINA_TRUE);
   get_me_to_those_events(lv);

   made = counts[0];
   ck_assert_int_gt(made, 0);
   for (i = 0, before = 0; i < made; i++) before += counts[1 + i];

   for (i = 0; i < 6; i++)
     {
        efl_ui_scrollable_content_pos_set(lv, EINA_POSITION2D(0, (i % 2) ? 0 : 400 + (i * 20)));
        get_me_to_those_events(lv);
     }

   /* Only the items made on the way count for anything: the ones that were
      there are reused and left as they are. */
   for (i = 0, after = 0; i < made; i++) after += counts[1 + i];
   ck_assert_int_eq(after, before);
   if (th) elm_theme_free(th);
}

EFL_START_TEST(efl_ui_list_view_scroll_keeps_the_themes_of_reused_items)
{
   _scroll_does_not_apply_themes_again(2.0, EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_list_view_scroll_keeps_the_themes_with_a_theme_of_its_own)
{
   _scroll_does_not_apply_themes_again(1.0, EINA_TRUE);
}
EFL_END_TEST

/* A row nobody has an item for yet can be scrolled to: the view goes where the
 * position manager puts it, and the item is made as the row comes into view. */
static Efl_Ui_Collection_View *
_scroll_view_make(Efl_Ui_Win *win, const Efl_Class *view_class, const Efl_Class *item_class,
                  Efl_Ui_Layout_Orientation dir, Eina_List **realized)
{
   Efl_Model *model = _make_model(win);
   Efl_Ui_Factory *fl;
   Efl_Ui_Collection_View *lv;
   int i;

   for (i = 0; i < 450; i++)
     {
        efl_model_child_add(model);
     }
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, item_class));
   lv = efl_add(view_class, win,
                efl_ui_layout_orientation_set(efl_added, dir),
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _realized_track, realized);
   efl_event_callback_add(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, _unrealized_track, realized);
   efl_content_set(win, lv);
   efl_gfx_entity_visible_set(win, EINA_TRUE);
   get_me_to_those_events(lv);
   wait_timer(0.3);
   return lv;
}

EFL_START_TEST(efl_ui_collection_view_item_scroll_to_an_unrealized_row)
{
   Efl_Ui_Win *win;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL;
   Eina_Rect view, shown;
   Eo *item;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   lv = _scroll_view_make(win, EFL_UI_LIST_VIEW_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS,
                          EFL_UI_LAYOUT_ORIENTATION_VERTICAL, &realized);

   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(lv).y, 0);
   ck_assert_ptr_null(_realized_row(realized, 300));

   efl_ui_collection_view_item_scroll(lv, 300, EINA_FALSE);
   wait_timer(0.3);

   ck_assert_int_gt(efl_ui_scrollable_content_pos_get(lv).y, 0);
   item = _realized_row(realized, 300);
   ck_assert_ptr_nonnull(item);
   view = efl_ui_scrollable_viewport_geometry_get(lv);
   shown = efl_gfx_entity_geometry_get(item);
   ck_assert_int_ge(shown.y, view.y);
   ck_assert_int_le(shown.y + shown.h, view.y + view.h + 1);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* Where the row lands follows align: at the start of the viewport for 0.0, at
 * its end for 1.0, and in between for the rest. */
EFL_START_TEST(efl_ui_collection_view_item_scroll_align_places_the_row)
{
   const double aligns[] = { 0.0, 0.5, 1.0 };
   Efl_Ui_Win *win;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL;
   unsigned int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   lv = _scroll_view_make(win, EFL_UI_LIST_VIEW_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS,
                          EFL_UI_LAYOUT_ORIENTATION_VERTICAL, &realized);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(aligns); i++)
     {
        Eina_Rect view, shown;
        Eo *item;
        int want;

        /* From the top each time, so that none of them is where the last
           one left the row already. */
        efl_ui_collection_view_item_scroll(lv, 0, EINA_FALSE);
        wait_timer(0.3);
        efl_ui_collection_view_item_scroll_align(lv, 200, aligns[i], EINA_FALSE);
        wait_timer(0.3);

        item = _realized_row(realized, 200);
        ck_assert_ptr_nonnull(item);
        view = efl_ui_scrollable_viewport_geometry_get(lv);
        shown = efl_gfx_entity_geometry_get(item);
        want = view.y + (int) (aligns[i] * (view.h - shown.h));
        ck_assert_msg(abs(shown.y - want) <= 2, "align %.1f: row at %d, wanted %d", aligns[i], shown.y, want);
     }
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* Where the row is along the scrolling axis, from the start of the viewport. */
static int
_row_offset(Eo *lv, Eo *item, Efl_Ui_Layout_Orientation dir, int *room)
{
   Eina_Rect view = efl_ui_scrollable_viewport_geometry_get(lv);
   Eina_Rect shown = efl_gfx_entity_geometry_get(item);

   if (dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
     {
        *room = view.h - shown.h;
        return shown.y - view.y;
     }
   *room = view.w - shown.w;
   return shown.x - view.x;
}

static void
_item_scroll_align_check(Eo *lv, Eina_List *realized, Efl_Ui_Layout_Orientation dir,
                         unsigned int row, double align, double expected)
{
   Eo *item;
   int offset, room;

   /* From the start each time, so that none of them is where the last one
      left the row already. */
   efl_ui_collection_view_item_scroll(lv, 0, EINA_FALSE);
   wait_timer(0.3);
   efl_ui_collection_view_item_scroll_align(lv, row, align, EINA_FALSE);
   wait_timer(0.3);

   item = _realized_row(realized, row);
   ck_assert_ptr_nonnull(item);
   offset = _row_offset(lv, item, dir, &room);
   ck_assert_msg(abs(offset - (int) (expected * room)) <= 2,
                 "align %.1f: row at %d of %d, wanted %.1f", align, offset, room, expected);
}

/* Along a horizontal list the row is placed by x, not by y. */
EFL_START_TEST(efl_ui_collection_view_item_scroll_align_horizontal)
{
   const double aligns[] = { 0.0, 0.5, 1.0 };
   Efl_Ui_Win *win;
   Efl_Ui_Collection_View *lv;
   Eina_List *realized = NULL;
   unsigned int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   lv = _scroll_view_make(win, EFL_UI_LIST_VIEW_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS,
                          EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL, &realized);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(aligns); i++)
     {
        _item_scroll_align_check(lv, realized, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL, 200,
                                 aligns[i], aligns[i]);
     }
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* A grid places a cell the same way, by the line it is in. */
EFL_START_TEST(efl_ui_collection_view_item_scroll_align_grid)
{
   const double aligns[] = { 0.0, 0.5, 1.0 };
   Efl_Ui_Win *win;
   Efl_Ui_Collection_View *gv;
   Eina_List *realized = NULL;
   unsigned int i;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   gv = _scroll_view_make(win, EFL_UI_GRID_VIEW_CLASS, EFL_UI_GRID_DEFAULT_ITEM_CLASS,
                          EFL_UI_LAYOUT_ORIENTATION_VERTICAL, &realized);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(aligns); i++)
     {
        _item_scroll_align_check(gv, realized, EFL_UI_LAYOUT_ORIENTATION_VERTICAL, 200,
                                 aligns[i], aligns[i]);
     }
   efl_event_callback_del(gv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _realized_track, &realized);
   efl_event_callback_del(gv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* An align past 1.0 is 1.0, and a negative one brings the row in with as
   little scrolling as it takes: none for a row that is in view already, and
   the row against the end of the viewport for one that is further on. */
EFL_START_TEST(efl_ui_collection_view_item_scroll_align_out_of_range)
{
   Efl_Ui_Win *win;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL;
   Eo *item;
   Eina_Position2D before;
   int offset, room;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   lv = _scroll_view_make(win, EFL_UI_LIST_VIEW_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS,
                          EFL_UI_LAYOUT_ORIENTATION_VERTICAL, &realized);

   _item_scroll_align_check(lv, realized, EFL_UI_LAYOUT_ORIENTATION_VERTICAL, 200, 7.5, 1.0);

   efl_ui_collection_view_item_scroll(lv, 0, EINA_FALSE);
   wait_timer(0.3);
   before = efl_ui_scrollable_content_pos_get(lv);
   efl_ui_collection_view_item_scroll_align(lv, 1, -1.0, EINA_FALSE);
   wait_timer(0.3);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(lv).y, before.y);

   efl_ui_collection_view_item_scroll_align(lv, 200, -1.0, EINA_FALSE);
   wait_timer(0.3);
   item = _realized_row(realized, 200);
   ck_assert_ptr_nonnull(item);
   offset = _row_offset(lv, item, EFL_UI_LAYOUT_ORIENTATION_VERTICAL, &room);
   ck_assert_msg(abs(offset - room) <= 2, "row at %d of %d", offset, room);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* A row past the last one is nothing to scroll to, and the align variant goes
 * to rows as well. */
EFL_START_TEST(efl_ui_collection_view_item_scroll_align_and_past_the_end)
{
   Efl_Ui_Win *win;
   Efl_Ui_List_View *lv;
   Eina_List *realized = NULL;
   int y;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));
   lv = _scroll_view_make(win, EFL_UI_LIST_VIEW_CLASS, EFL_UI_LIST_DEFAULT_ITEM_CLASS,
                          EFL_UI_LAYOUT_ORIENTATION_VERTICAL, &realized);

   efl_ui_collection_view_item_scroll(lv, 500, EINA_FALSE);
   efl_ui_collection_view_item_scroll(lv, 4000000, EINA_FALSE);
   wait_timer(0.2);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(lv).y, 0);

   efl_ui_collection_view_item_scroll_align(lv, 200, 0.0, EINA_FALSE);
   wait_timer(0.3);
   y = efl_ui_scrollable_content_pos_get(lv).y;
   ck_assert_int_gt(y, 0);
   ck_assert_ptr_nonnull(_realized_row(realized, 200));

   efl_ui_collection_view_item_scroll(lv, 0, EINA_FALSE);
   wait_timer(0.3);
   ck_assert_int_lt(efl_ui_scrollable_content_pos_get(lv).y, y);
   ck_assert_ptr_nonnull(_realized_row(realized, 0));
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED, _realized_track, &realized);
   efl_event_callback_del(lv, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_UNREALIZED, _unrealized_track, &realized);
   eina_list_free(realized);
}
EFL_END_TEST

/* An index past the model's last row does nothing, also once rows are taken
 * away from the end, and the last row is still one to scroll to. */
EFL_START_TEST(efl_ui_collection_view_item_scroll_after_rows_are_removed)
{
   Efl_Ui_Win *win;
   Efl_Model *model, *rows[NUM_ITEMS];
   Efl_Ui_List_View *lv;
   Efl_Ui_Factory *fl;
   Eina_Value v;
   int i, n;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100, 100));

   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   eina_value_setup(&v, EINA_VALUE_TYPE_STRING);
   eina_value_set(&v, "Row");
   for (i = 0; i < NUM_ITEMS; i++)
     {
        rows[i] = efl_model_child_add(model);
        efl_model_property_set(rows[i], "title", &v);
     }
   eina_value_flush(&v);
   fl = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                efl_ui_property_bind(efl_added, "text", "title"),
                efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   lv = efl_add(EFL_UI_LIST_VIEW_CLASS, win,
                efl_ui_collection_view_factory_set(efl_added, fl),
                efl_ui_view_model_set(efl_added, model));
   efl_content_set(win, lv);
   efl_gfx_entity_visible_set(win, EINA_TRUE);
   get_me_to_those_events(lv);
   wait_timer(0.3);

   for (n = 1; n <= 3; n++)
     {
        efl_model_child_del(model, rows[NUM_ITEMS - n]);
        wait_timer(0.1);
     }
   ck_assert_int_eq(efl_model_children_count_get(model), NUM_ITEMS - 3);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(lv).y, 0);

   efl_ui_collection_view_item_scroll(lv, NUM_ITEMS - 2, EINA_FALSE);
   efl_ui_collection_view_item_scroll_align(lv, NUM_ITEMS - 1, 0.0, EINA_FALSE);
   wait_timer(0.3);
   ck_assert_int_eq(efl_ui_scrollable_content_pos_get(lv).y, 0);

   efl_ui_collection_view_item_scroll(lv, NUM_ITEMS - 4, EINA_FALSE);
   wait_timer(0.3);
   ck_assert_int_gt(efl_ui_scrollable_content_pos_get(lv).y, 0);
}
EFL_END_TEST

void efl_ui_test_collection_view(TCase *tc)
{
   tcase_add_test(tc, efl_ui_list_view_scroll_keeps_the_themes_of_reused_items);
   tcase_add_test(tc, efl_ui_list_view_scroll_keeps_the_themes_with_a_theme_of_its_own);
   tcase_add_test(tc, efl_ui_collection_view_factory_outlives_a_deleted_view);
   tcase_add_test(tc, efl_ui_list_view_factory_outlives_a_deleted_view);
   tcase_add_test(tc, test_efl_ui_collection_view_basic);
   tcase_add_test(tc, efl_ui_collection_view_manager_twice);
   tcase_add_test(tc, efl_ui_collection_view_bare);
   tcase_add_test(tc, efl_ui_collection_view_manager_ownership);
   tcase_add_test(tc, efl_ui_collection_view_manager_parented);
   tcase_add_test(tc, efl_ui_collection_view_scroll_past_max);
   tcase_add_test(tc, test_efl_ui_collection_view_select);
   tcase_add_test(tc, test_efl_ui_collection_view_selected_indexes);
   tcase_add_test(tc, test_efl_ui_collection_view_last_selected_is_an_item);
   tcase_add_test(tc, test_efl_ui_collection_view_same_model_keeps_selection);
   tcase_add_test(tc, test_efl_ui_collection_view_provider_same_model_keeps_selection);
   tcase_add_test(tc, test_efl_ui_collection_view_same_plain_model_keeps_selection);
   tcase_add_test(tc, test_efl_ui_collection_view_select_mode_before_model);
   tcase_add_test(tc, test_efl_ui_collection_view_last_row_kept);
   tcase_add_test(tc, test_efl_ui_collection_view_last_row_removed_offscreen);
   tcase_add_test(tc, test_efl_ui_collection_view_refill);
   tcase_add_test(tc, test_efl_ui_collection_view_sort_update);
   tcase_add_test(tc, test_efl_ui_collection_view_tab);
   tcase_add_test(tc, test_efl_ui_collection_view_shift_tab);
   tcase_add_test(tc, test_efl_ui_collection_view_exact_model);
   tcase_add_test(tc, test_efl_ui_collection_view_exact_model_zero_size);
   tcase_add_test(tc, test_efl_ui_collection_view_zero_size_item);
   tcase_add_test(tc, test_efl_ui_collection_view_zero_size_row_is_measured);
   tcase_add_test(tc, test_efl_ui_collection_view_homogeneous_model);
   tcase_add_test(tc, test_efl_ui_collection_view_item_events_without_info);
   tcase_add_test(tc, test_efl_ui_collection_view_image_factory);
   tcase_add_test(tc, test_efl_ui_collection_view_item_index);
   tcase_add_test(tc, test_efl_ui_collection_view_sizes_agree);
   tcase_add_test(tc, test_efl_ui_collection_view_remove_last_row);
   tcase_add_test(tc, test_efl_ui_collection_view_focus_follows_batches);
   tcase_add_test(tc, test_efl_ui_collection_view_focused_row_removed);
   tcase_add_test(tc, test_efl_ui_collection_view_reorder_viewport);
   tcase_add_test(tc, test_efl_ui_collection_view_focus_reordered_off_screen);
   tcase_add_test(tc, test_efl_ui_collection_view_pending_across_splice);
   tcase_add_test(tc, test_efl_ui_collection_view_pending_across_reorder);
   tcase_add_test(tc, test_efl_ui_collection_view_model_changed_in_batch);
   tcase_add_test(tc, test_efl_ui_collection_view_exact_model_jump);
   tcase_add_test(tc, test_efl_ui_position_manager_list_cache_follows);
   tcase_add_test(tc, test_efl_ui_position_manager_list_batches);
   tcase_add_test(tc, test_efl_ui_position_manager_unfit_steps);
   tcase_add_test(tc, test_efl_ui_collection_view_many_single_adds);
   tcase_add_test(tc, test_efl_ui_position_manager_list_cache_shared_size);
   tcase_add_test(tc, test_efl_ui_position_manager_list_partial_fill);
   tcase_add_test(tc, test_efl_ui_position_manager_list_differential);
   tcase_add_test(tc, test_efl_ui_position_manager_list_estimate_stable);
   tcase_add_test(tc, test_efl_ui_position_manager_grid_batches);
   tcase_add_test(tc, test_efl_ui_position_manager_grid_groups_follow);
   tcase_add_test(tc, test_efl_ui_position_manager_grid_groups_follow_plain_after_group);
   tcase_add_test(tc, test_efl_ui_position_manager_grid_group_appends_linear);
   tcase_add_test(tc, test_efl_ui_position_manager_grid_group_header_unmeasured);
   tcase_add_test(tc, test_efl_ui_collection_view_many_single_adds_idle);
   tcase_add_test(tc, test_efl_ui_collection_view_many_single_adds_grid);
   tcase_add_test(tc, test_efl_ui_collection_view_exact_model_renumbered);
   tcase_add_test(tc, test_efl_ui_position_manager_grid_min_size_goes_down);
   tcase_add_test(tc, test_efl_ui_position_manager_grid_min_size_known_only);
   tcase_add_test(tc, test_efl_ui_collection_view_grid_remove_fetches_nothing);
   tcase_add_test(tc, test_efl_ui_collection_view_remove_far_row);
   tcase_add_test(tc, test_efl_ui_collection_view_average_model_estimates);
   tcase_add_test(tc, test_efl_ui_collection_view_average_model_grid_prepend);
   tcase_add_test(tc, efl_ui_collection_view_lets_go_of_its_factory);
   tcase_add_test(tc, efl_ui_collection_view_keeps_a_given_select_model);
   tcase_add_test(tc, efl_ui_collection_view_item_scroll_to_an_unrealized_row);
   tcase_add_test(tc, efl_ui_collection_view_item_scroll_align_and_past_the_end);
   tcase_add_test(tc, efl_ui_collection_view_item_scroll_align_places_the_row);
   tcase_add_test(tc, efl_ui_collection_view_item_scroll_align_horizontal);
   tcase_add_test(tc, efl_ui_collection_view_item_scroll_align_grid);
   tcase_add_test(tc, efl_ui_collection_view_item_scroll_align_out_of_range);
   tcase_add_test(tc, efl_ui_collection_view_item_scroll_after_rows_are_removed);
}
