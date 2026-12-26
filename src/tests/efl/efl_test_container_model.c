/* EFL - EFL library
 * Copyright (C) 2013 Cedric Bail
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library;
 * if not, see <http://www.gnu.org/licenses/>.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "efl_suite.h"

#include <Efl.h>
#include <Ecore.h>
/* Not installed: Efl.Container_Model is built for ecore and this test only. */
#include "efl_container_model.eo.h"

typedef struct _Test_Container_Item_Data {
   unsigned int index;
} Test_Container_Item_Data;

const int base_int[7]  = {10, 11, 12, 13, 14, 0, 16};
const char * const base_str[7] = {"A", "B", "C", "D", "E", "", "GH"};

static Eina_Value
_children_slice_future_then(void *data EINA_UNUSED,
                            const Eina_Value v, const Eina_Future *dead_future EINA_UNUSED)
{
   unsigned int i, len;
   Efl_Model *child = NULL;

   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *value_int = NULL;
        Eina_Value *value_str = NULL;
        const char *cmp_str = NULL;
        int cmp_int = 0;

        value_int = efl_model_property_get(child, "test_p_int");
        value_str = efl_model_property_get(child, "test_p_str");

        fail_if(eina_value_type_get(value_int) != EINA_VALUE_TYPE_INT);
        fail_if(eina_value_type_get(value_str) != EINA_VALUE_TYPE_STRING);

        eina_value_get(value_int, &cmp_int);
        eina_value_get(value_str, &cmp_str);

         if (cmp_int != base_int[i] ||
             strcmp(cmp_str, base_str[i]) != 0)
           {
              abort();
           }
     }

   fail_if(len != 7);

   ecore_main_loop_quit();

   return v;
}

EFL_START_TEST(efl_test_container_model_values)
{
   Efl_Container_Model* model;
   Eina_Future *future;
   int **cmp_int;
   const char **cmp_str;
   int i;

   cmp_int = calloc(8, sizeof(int*));
   cmp_str = calloc(8, sizeof(const char*));
   for (i = 0; i < 7; ++i)
     {
        cmp_int[i] = calloc(1, sizeof(int));
        *(cmp_int[i]) = base_int[i];
        cmp_str[i] = strdup(base_str[i]);
     }

   model = efl_add(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get());

   efl_container_model_child_property_add(model, "test_p_int", EINA_VALUE_TYPE_INT,
                                          eina_carray_iterator_new((void**)cmp_int));

   efl_container_model_child_property_add(model, "test_p_str", EINA_VALUE_TYPE_STRING,
                                          eina_carray_iterator_new((void**)cmp_str));

   for (i = 0; i < 7; ++i)
     {
        free(cmp_int[i]);
        free((void*)cmp_str[i]);
     }
   free(cmp_int);
   free(cmp_str);

   future = efl_model_children_slice_get(model, 0, efl_model_children_count_get(model));

   eina_future_then(future, _children_slice_future_then, NULL, NULL);

   ecore_main_loop_begin();

   efl_del(model);
}
EFL_END_TEST


// A row that left while the slice holding it was pending has no index (0xFFFFFFFF):
// it takes no value, and the values of the others do not grow to reach it.
static Eina_Value
_gone_kids_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **kids = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        if (i < 2) kids[i] = efl_ref(c);
     }
   return v;
}

static Eina_Value
_gone_set_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eina_Error *err = data;

   *err = 0;
   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR) eina_value_error_get(&v, err);
   return v;
}

EFL_START_TEST(efl_test_container_model_gone_row)
{
   Efl_Model *base, *model, *rows[3];
   Eo *kids[2] = { NULL, NULL };
   Eina_Error err = -1;
   int values[3] = { 10, 11, 12 };
   int *pv[4] = { &values[0], &values[1], &values[2], NULL };
   Eina_Value *v;
   int got = 0;
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; i++)
     {
        rows[i] = efl_model_child_add(base);
        ck_assert(!!rows[i]);
     }
   model = efl_add_ref(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   efl_container_model_child_property_add(model, "p", EINA_VALUE_TYPE_INT,
                                          eina_carray_iterator_new((void **) pv));

   eina_future_then(efl_model_children_slice_get(model, 0, 2), _gone_kids_then, kids, NULL);
   efl_model_child_del(base, rows[0]);
   for (i = 0; (i < 8) && !kids[1]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!kids[0]);
   ck_assert_int_eq(efl_composite_model_index_get(kids[0]), 0xFFFFFFFF);

   eina_future_then(efl_model_property_set(kids[0], "p", eina_value_int_new(99)),
                    _gone_set_then, &err, NULL);
   for (i = 0; (i < 8) && (err == -1); i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(err, EFL_MODEL_ERROR_INCORRECT_VALUE);

   // row 1 is at 0 now (the values stay by index: that is how this model keeps them)
   ck_assert_int_eq(efl_composite_model_index_get(kids[1]), 0);
   v = efl_model_property_get(kids[1], "p");
   ck_assert(eina_value_int_get(v, &got));
   eina_value_free(v);
   ck_assert_int_eq(got, 10);

   efl_unref(kids[0]);
   efl_unref(kids[1]);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

// A container that is not the child of another has no property of its own to list
EFL_START_TEST(efl_test_container_model_root_properties)
{
   Efl_Model *base, *model, *wrapper;
   Eina_Iterator *it;
   const char *property;
   unsigned int names = 0;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   efl_model_property_set(base, "name", eina_value_int_new(1));
   model = efl_add_ref(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));

   it = efl_model_properties_get(model);
   EINA_ITERATOR_FOREACH(it, property)
     {
        if (!strcmp(property, "name")) names++;
     }
   eina_iterator_free(it);
   ck_assert_uint_eq(names, 1);

   // What composites it asks for its properties as soon as it is set
   wrapper = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                         efl_ui_view_model_set(efl_added, model));
   ck_assert(!!wrapper);

   efl_unref(wrapper);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

static void
_container_ints_add(Eo *model, const char *name, unsigned int count)
{
   static int value = 0;
   int *values[8] = { NULL };
   unsigned int i;

   ck_assert_uint_lt(count, EINA_C_ARRAY_LENGTH(values));
   for (i = 0; i < count; i++)
     {
        values[i] = &value;
     }

   efl_container_model_child_property_add(model, name, EINA_VALUE_TYPE_INT,
                                          eina_carray_iterator_new((void **) values));
}

typedef struct _Container_Seen Container_Seen;
struct _Container_Seen
{
   unsigned int index[4];
   unsigned int added[4];
   unsigned int events;
};

/* Gives one child more values from inside the first announcement. */
static void
_container_changed_cb(void *data, const Efl_Event *event)
{
   Container_Seen *seen = data;
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;
   unsigned int count = efl_model_children_count_get(event->object);

   ck_assert_uint_eq(EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step), 1);
   ck_assert_uint_eq(step->removed, 0);
   ck_assert_uint_lt(seen->events, EINA_C_ARRAY_LENGTH(seen->index));
   ck_assert_uint_eq(count, step->index + step->added);
   seen->index[seen->events] = step->index;
   seen->added[seen->events] = step->added;

   if (seen->events++) return;

   _container_ints_add(event->object, "more", 7);
   ck_assert_uint_eq(efl_model_children_count_get(event->object), count);
}

EFL_START_TEST(efl_test_container_model_children_changed)
{
   Container_Seen seen = { { 0 }, { 0 }, 0 };
   Eo *model;

   model = efl_add_ref(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get());
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _container_changed_cb, &seen);

   _container_ints_add(model, "p", 5);
   ck_assert_uint_eq(seen.events, 2);
   ck_assert_uint_eq(seen.index[0], 0);
   ck_assert_uint_eq(seen.added[0], 5);
   ck_assert_uint_eq(seen.index[1], 5);
   ck_assert_uint_eq(seen.added[1], 2);
   ck_assert_uint_eq(efl_model_children_count_get(model), 7);

   // Fewer values add no child
   _container_ints_add(model, "q", 3);
   ck_assert_uint_eq(seen.events, 2);

   efl_unref(model);
}
EFL_END_TEST

static void
_container_child_added_cb(void *data, const Efl_Event *event)
{
   unsigned int *children = data;

   ck_assert_uint_eq(efl_model_children_count_get(event->object), 5);
   (*children)++;
}

static void
_container_rows_changed_cb(void *data, const Efl_Event *event)
{
   Efl_Model_Children_Step *seen = data;
   const Eina_Slice *slice = event->info;

   ck_assert_uint_eq(EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step), 1);
   *seen = *(const Efl_Model_Children_Step *) slice->mem;
}

// The rows of the source are children before the values reach past them
EFL_START_TEST(efl_test_container_model_grow_over_rows)
{
   Efl_Model_Children_Step seen = { 0 };
   unsigned int children = 0;
   Eo *base, *model;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!efl_model_child_add(base));
   ck_assert(!!efl_model_child_add(base));
   model = efl_add_ref(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _container_child_added_cb,
                          &children);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _container_rows_changed_cb,
                          &seen);

   _container_ints_add(model, "p", 5);
   // The child events are about the rows the batch is about
   ck_assert_uint_eq(children, 3);
   ck_assert_uint_eq(seen.index, 2);
   ck_assert_uint_eq(seen.removed, 0);
   ck_assert_uint_eq(seen.added, 3);
   ck_assert_uint_eq(efl_model_children_count_get(model), 5);

   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

static void
_container_events_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   unsigned int *events = data;

   (*events)++;
}

// Values for the rows of the source change no count: nothing says it did
EFL_START_TEST(efl_test_container_model_values_over_rows)
{
   unsigned int added = 0, batches = 0, counts = 0, i;
   Eo *base, *model;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; i++)
     {
        ck_assert(!!efl_model_child_add(base));
     }
   model = efl_add_ref(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _container_events_cb, &batches);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _container_events_cb, &counts);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _container_events_cb, &added);

   _container_ints_add(model, "p", 2);
   ck_assert_uint_eq(added, 0);
   ck_assert_uint_eq(batches, 0);
   ck_assert_uint_eq(counts, 0);
   ck_assert_uint_eq(efl_model_children_count_get(model), 3);

   _container_ints_add(model, "q", 4);
   ck_assert_uint_eq(batches, 1);
   ck_assert_uint_eq(counts, 1);

   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* Every batch a model raised, against what it says of its count. */
typedef struct _Container_Batches Container_Batches;
struct _Container_Batches
{
   Efl_Model_Children_Step step[4];
   unsigned int count; // the children the batches describe
   unsigned int events;
};

static void
_container_batches_cb(void *data, const Efl_Event *event)
{
   Container_Batches *seen = data;
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;

   ck_assert_uint_eq(EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step), 1);
   ck_assert_uint_lt(seen->events, EINA_C_ARRAY_LENGTH(seen->step));
   seen->step[seen->events++] = *step;
   seen->count = seen->count - step->removed + step->added;
   ck_assert_uint_eq(efl_model_children_count_get(event->object), seen->count);
}

static void
_container_step_check(const Container_Batches *seen, unsigned int event,
                      unsigned int index, unsigned int removed, unsigned int added)
{
   ck_assert_uint_gt(seen->events, event);
   ck_assert_uint_eq(seen->step[event].index, index);
   ck_assert_uint_eq(seen->step[event].removed, removed);
   ck_assert_uint_eq(seen->step[event].added, added);
}

// Without values the children are the ones of the source, and so are the batches
EFL_START_TEST(efl_test_container_model_source_batch)
{
   Container_Batches seen = { 0 }, source = { 0 };
   Eo *base, *model, *rows[2];

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   rows[0] = efl_model_child_add(base);
   rows[1] = efl_model_child_add(base);
   model = efl_add_ref(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   seen.count = source.count = 2;
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _container_batches_cb, &seen);
   efl_event_callback_add(base, EFL_MODEL_EVENT_CHILDREN_CHANGED, _container_batches_cb, &source);

   efl_model_child_del(base, rows[1]);
   _container_step_check(&seen, 0, 1, 1, 0);
   _container_step_check(&source, 0, 1, 1, 0);

   // With values past its rows, the source cannot say what changed here
   _container_ints_add(model, "p", 3);
   _container_step_check(&seen, 1, 1, 0, 2);
   efl_model_child_del(base, rows[0]);
   ck_assert_uint_eq(efl_model_children_count_get(base), 0);
   ck_assert_uint_eq(efl_model_children_count_get(model), 3);
   _container_step_check(&seen, 2, 0, 3, 3);
   _container_step_check(&source, 1, 0, 1, 0);

   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

static void
_container_change_source_cb(void *data, const Efl_Event *event)
{
   unsigned int *calls = data;

   if ((*calls)++) return;
   ck_assert(!!efl_model_child_add(event->object));
}

// A change made from a batch is the next one, once every listener had this one
EFL_START_TEST(efl_test_container_model_nested_batch)
{
   Container_Batches seen = { 0 };
   unsigned int calls = 0;
   Eo *model;

   model = efl_add_ref(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get());
   efl_event_callback_priority_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED,
                                   EFL_CALLBACK_PRIORITY_BEFORE,
                                   _container_change_source_cb, &calls);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _container_batches_cb, &seen);

   _container_ints_add(model, "p", 5);
   ck_assert_uint_eq(seen.events, 2);
   _container_step_check(&seen, 0, 0, 0, 5);
   _container_step_check(&seen, 1, 0, 5, 5);

   efl_unref(model);
}
EFL_END_TEST

// A sorted model over a source that counts its new children before telling of
// each: what it replaced is what it had told of
EFL_START_TEST(efl_test_container_model_sorted_over)
{
   Container_Batches seen = { 0 };
   Eo *base, *sorted;

   base = efl_add_ref(EFL_CONTAINER_MODEL_CLASS, efl_main_loop_get());
   _container_ints_add(base, "k", 1);
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "k", EINA_FALSE, EINA_FALSE));
   efl_sortable_model_sort_update(sorted);
   ck_assert_uint_eq(efl_model_children_count_get(sorted), 1);
   seen.count = 1;
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _container_batches_cb, &seen);

   _container_ints_add(base, "k2", 3);
   _container_step_check(&seen, 0, 0, 1, 3);
   ck_assert_uint_eq(seen.events, 1);
   ck_assert_uint_eq(efl_model_children_count_get(sorted), 3);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

void
efl_test_case_container_model(TCase *tc)
{
   tcase_add_test(tc, efl_test_container_model_values);
   tcase_add_test(tc, efl_test_container_model_gone_row);
   tcase_add_test(tc, efl_test_container_model_root_properties);
   tcase_add_test(tc, efl_test_container_model_children_changed);
   tcase_add_test(tc, efl_test_container_model_grow_over_rows);
   tcase_add_test(tc, efl_test_container_model_values_over_rows);
   tcase_add_test(tc, efl_test_container_model_source_batch);
   tcase_add_test(tc, efl_test_container_model_nested_batch);
   tcase_add_test(tc, efl_test_container_model_sorted_over);
}
