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

#include <limits.h>
#include <math.h>

#include "efl_suite.h"

#include <Efl.h>
#include <Ecore.h>

static const int child_number = 7;
static const int base_ints[] = { 41, 42, 43, 44, 45, 46, 47 };

static void
_cleanup(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Future *dead_future EINA_UNUSED)
{
   ecore_main_loop_quit();
}

static Eina_Value
_children_slice_get_then(Eo *o EINA_UNUSED,
                         void *data EINA_UNUSED,
                         const Eina_Value v)
{
   unsigned int i, len;
   Efl_Model *child;
   Eina_Future **all;

   all = alloca(sizeof (Eina_Future *) * (eina_value_array_count(&v) + 1));

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p_int = NULL;
        Eina_Value *p_true = NULL;
        Eina_Value *p_false = NULL;
        int v_int = -1;
        Eina_Bool v_true = EINA_FALSE;
        Eina_Bool v_false = EINA_TRUE;

        p_int = efl_model_property_get(child, "test_p_int");
        p_true = efl_model_property_get(child, "test_p_true");
        p_false = efl_model_property_get(child, "test_p_false");

        fail_if(!eina_value_int_get(p_int, &v_int));
        fail_if(!eina_value_bool_get(p_true, &v_true));
        fail_if(!eina_value_bool_get(p_false, &v_false));

        all[i] = efl_model_property_set(child, "test_odd_even", v_int & 0x1 ? p_true : p_false);

        fail_if(v_int != base_ints[i]);
        fail_if(v_true != EINA_TRUE);
        fail_if(v_false != EINA_FALSE);

        eina_value_free(p_int);
        eina_value_free(p_true);
        eina_value_free(p_false);
     }
   all[i] = EINA_FUTURE_SENTINEL;

   return eina_future_as_value(eina_future_all_array(all));
}

static Eina_Value
_children_odd_even_ready(Eo *model, void *data EINA_UNUSED, const Eina_Value v EINA_UNUSED)
{
   return eina_future_as_value(efl_model_children_slice_get(model, 0, child_number));
}

static Eina_Value
_children_odd_even_check(Eo *model, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Efl_Model *child, *first_child = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p_odd_even = NULL;
        Eina_Value *p_int = NULL;
        Eina_Bool v_odd_even = EINA_TRUE;
        int v_int = -1;

        if (!first_child) first_child = child;

        p_int = efl_model_property_get(child, "test_p_int");
        p_odd_even = efl_model_property_get(child, "test_odd_even");

        fail_if(!eina_value_bool_get(p_odd_even, &v_odd_even));
        fail_if(!eina_value_int_get(p_int, &v_int));

        fail_if(v_int & 0x1 ? !v_odd_even : v_odd_even);

        eina_value_free(p_int);
        eina_value_free(p_odd_even);
     }

   efl_model_child_del(model, first_child);

   return eina_future_as_value(efl_model_children_slice_get(model, 0, child_number - 1));
}

static Eina_Value
_children_odd_even_check_after_removal(Eo *model EINA_UNUSED, void *data EINA_UNUSED,
                                       const Eina_Value v)
{
   unsigned int i, len;
   Efl_Model *child;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p_odd_even = NULL;
        Eina_Value *p_int = NULL;
        Eina_Bool v_odd_even = EINA_TRUE;
        int v_int = -1;

        p_int = efl_model_property_get(child, "test_p_int");
        p_odd_even = efl_model_property_get(child, "test_odd_even");

        fail_if(!eina_value_bool_get(p_odd_even, &v_odd_even));
        fail_if(!eina_value_int_get(p_int, &v_int));

        fail_if(v_int & 0x1 ? !v_odd_even : v_odd_even);
        fail_if(v_int != base_ints[i + 1]);

        eina_value_free(p_int);
        eina_value_free(p_odd_even);
     }

   return v;
}

static Eina_Value
_assert_on_error(Eo *o EINA_UNUSED, void *data EINA_UNUSED, Eina_Error error)
{
   ck_abort_msg("Assert on error triggered duing Boolean Model test with error '%s'.\n",
                eina_error_msg_get(error));
   return eina_value_error_init(error);
}

static unsigned int request[3] = { 3, 1, 5 };

static Eina_Value
_children_random_index(Eo *model EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Efl_Model *child;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        unsigned int index;

        index = efl_composite_model_index_get(child);
        ck_assert_int_eq(index, request[i]);
     }

   return v;
}

EFL_START_TEST(efl_test_boolean_model)
{
   Efl_Generic_Model *base_model, *child;
   int i;
   Eina_Value v = { 0 };
   Efl_Boolean_Model *model;
   Eina_Future *future;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);

   for (i = 0; i < child_number; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        ck_assert(eina_value_set(&v, base_ints[i]));
        efl_model_property_set(child, "test_p_int", &v);
     }

   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model),
                       efl_boolean_model_boolean_add(efl_added, "test_p_true", EINA_TRUE),
                       efl_boolean_model_boolean_add(efl_added, "test_p_false", EINA_FALSE),
                       efl_boolean_model_boolean_add(efl_added, "test_odd_even", EINA_FALSE));
   ck_assert(!!model);

   future = efl_model_children_slice_get(model, 0, efl_model_children_count_get(model));
   future = efl_future_then(model, future,
                            .success = _children_slice_get_then,
                            .success_type = EINA_VALUE_TYPE_ARRAY);
   future = efl_future_then(model, future,
                            .success = _children_odd_even_ready,
                            .success_type = EINA_VALUE_TYPE_ARRAY);
   future = efl_future_then(model, future,
                            .success = _children_odd_even_check,
                            .success_type = EINA_VALUE_TYPE_ARRAY);
   future = efl_future_then(model, future,
                            .success = _children_odd_even_check_after_removal,
                            .success_type = EINA_VALUE_TYPE_ARRAY);
   future = efl_future_then(model, future, .error = _assert_on_error, .free = _cleanup);

   ecore_main_loop_begin();

   future = efl_model_children_index_get(model, EINA_C_ARRAY_ITERATOR_NEW(request));
   future = efl_future_then(model, future,
                            .success = _children_random_index,
                            .success_type = EINA_VALUE_TYPE_ARRAY);
   future = efl_future_then(model, future, .error = _assert_on_error, .free = _cleanup);

   ecore_main_loop_begin();
}
EFL_END_TEST

typedef struct _Efl_Filter_Model_Wait Efl_Filter_Model_Wait;
struct _Efl_Filter_Model_Wait
{
   Efl_Model *child;
   Efl_Model *parent;
   Eina_Promise *p;
};

static void _wait_for_it(void *data, const Efl_Event *event);

static void
_wait_cleanup(Efl_Filter_Model_Wait *mw)
{
   efl_event_callback_del(mw->child, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _wait_for_it, mw);
   efl_unref(mw->child);
   efl_unref(mw->parent);
   free(mw);
}

static void
_wait_for_it(void *data, const Efl_Event *event)
{
   Efl_Model_Property_Event *ev = event->info;
   Efl_Filter_Model_Wait *mw = data;
   const char *property;
   unsigned int i;
   Eina_Array_Iterator it;

   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, it)
     {
        if (!strcmp(property, "ready"))
          {
             Eina_Value *value = efl_model_property_get(event->object, "ready");
             Eina_Bool r;
             Eina_Error err = 0;

             if (eina_value_type_get(value) == EINA_VALUE_TYPE_BOOL &&
                 eina_value_bool_get(value, &r) &&
                 r)
               {
                  eina_value_free(value);
                  eina_promise_resolve(mw->p, eina_value_bool_init(EINA_TRUE));
                  _wait_cleanup(mw);
                  return ;
               }
             if (eina_value_type_get(value) == EINA_VALUE_TYPE_ERROR &&
                 eina_value_error_get(value, &err) &&
                 err != EAGAIN)
               {
                  eina_value_free(value);
                  eina_promise_reject(mw->p, err);
                  _wait_cleanup(mw);
                  return ;
               }
             eina_value_free(value);
             break;
          }
     }
}

static void
_wait_cancel(void *data, const Eina_Promise *dead_ptr EINA_UNUSED)
{
   _wait_cleanup(data);
}

static Eina_Future *
_wait_ready_true(Efl_Model *parent, Efl_Model *child)
{
   Efl_Filter_Model_Wait *mw;
   Eina_Value *value = efl_model_property_get(child, "ready");
   Eina_Bool r = EINA_FALSE;
   Eina_Error err = 0;

   if (eina_value_type_get(value) == EINA_VALUE_TYPE_BOOL &&
       eina_value_bool_get(value, &r) &&
       r)
     {
        eina_value_free(value);
        return efl_loop_future_resolved(parent, eina_value_bool_init(EINA_TRUE));
     }
   if (eina_value_type_get(value) == EINA_VALUE_TYPE_ERROR &&
       eina_value_error_get(value, &err) &&
       err != EAGAIN)
     {
        eina_value_free(value);
        return efl_loop_future_rejected(parent, err);
     }

   eina_value_free(value);

   mw = calloc(1, sizeof (Efl_Filter_Model_Wait));
   if (!mw) return efl_loop_future_rejected(parent, ENOMEM);

   mw->p = eina_promise_new(efl_loop_future_scheduler_get(parent), _wait_cancel, mw);
   mw->child = efl_ref(child);
   mw->parent = efl_ref(parent);

   efl_event_callback_add(child, EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _wait_for_it, mw);

   return efl_future_then(child, eina_future_new(mw->p));
}

static Eina_Future *
_filter_cb(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child)
{
   return _wait_ready_true(parent, child);
}

static Eina_Value
_fetch_and_switch(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eo *target = NULL;
   Eina_Future **all;

   all = calloc(1, sizeof (Eina_Future *) * (eina_value_array_count(&v) + 1));
   if (!all) return eina_value_error_init(ENOMEM);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        all[i] = efl_model_property_set(target, "ready", eina_value_bool_new(EINA_TRUE));
     }
   all[i] = EINA_FUTURE_SENTINEL;

   return eina_future_as_value(eina_future_all_array(all));
}

static void
_count_changed(void *data, const Efl_Event *ev)
{
   Eina_Promise *p = data;

   if (efl_model_children_count_get(ev->object) != (unsigned int)child_number) return ;

   efl_event_callback_del(ev->object, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _count_changed, p);
   eina_promise_resolve(p, eina_value_bool_init(EINA_TRUE));
}

static void
_wait_count_cancel(void *data, const Eina_Promise *dead_ptr EINA_UNUSED)
{
   Eo *filter = data;

   efl_unref(filter);
}

static Eina_Value
_wait_count(Eo *filter, void *data EINA_UNUSED, const Eina_Value v EINA_UNUSED)
{
   Eina_Promise *p;
   Eina_Future *racing[3];
   Eina_Future *race;

   p = eina_promise_new(efl_loop_future_scheduler_get(filter),
                        _wait_count_cancel, efl_ref(filter));
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _count_changed, p);

   racing[0] = eina_future_new(p);
   racing[1] = efl_loop_timeout(efl_loop_get(filter), 0.3);
   racing[2] = EINA_FUTURE_SENTINEL;

   race = eina_future_race_array(racing);

   return eina_future_as_value(race);
}

static Eina_Value
_count_and_fetch(Eo *filter, void *data EINA_UNUSED, const Eina_Value v EINA_UNUSED)
{
   ck_assert_int_eq(efl_model_children_count_get(filter), child_number);

   return eina_future_as_value(efl_model_children_slice_get(filter, 0, child_number));
}

static Eina_Value
_check_index(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eo *target = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        Eina_Value *p_original;
        uint64_t idx, original;

        idx = efl_composite_model_index_get(target);
        p_original = efl_model_property_get(target, "original");
        fail_if(!eina_value_uint64_convert(p_original, &original));
        ck_assert(original < (uint64_t)child_number);
        ck_assert(idx < (uint64_t)child_number);

        eina_value_free(p_original);
     }

   return v;
}

EFL_START_TEST(efl_test_filter_model)
{
   Efl_Generic_Model *base_model, *child;
   int i;
   Eina_Value v = { 0 };
   Efl_Boolean_Model *model;
   Efl_Boolean_Model *filter;
   Eina_Future *future;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);

   for (i = 0; i < child_number; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        ck_assert(eina_value_set(&v, base_ints[i]));
        efl_model_property_set(child, "test_p_int", &v);
        efl_model_property_set(child, "original", eina_value_int_new(i));
     }

   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model),
                       efl_boolean_model_boolean_add(efl_added, "test_p_true", EINA_TRUE),
                       efl_boolean_model_boolean_add(efl_added, "test_p_false", EINA_FALSE),
                       efl_boolean_model_boolean_add(efl_added, "ready", EINA_FALSE));
   ck_assert(!!model);

   filter = efl_add_ref(EFL_FILTER_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, model),
                        efl_filter_model_filter_set(efl_added, NULL, _filter_cb, NULL));
   ck_assert(!!filter);
   ck_assert_int_eq(efl_model_children_count_get(filter), 0);

   future = efl_model_children_slice_get(model, 0, efl_model_children_count_get(model));
   future = efl_future_then(model, future,
                            .success = _fetch_and_switch);
   future = efl_future_then(filter, future,
                            .success = _wait_count);
   future = efl_future_then(filter, future,
                            .success = _count_and_fetch);
   future = efl_future_then(filter, future,
                            .success = _check_index,
                            .free = _cleanup);

   ecore_main_loop_begin();

   efl_unref(filter);
   efl_del(filter);
}
EFL_END_TEST

static Eina_Value
_names_check(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   int *checked = data;
   unsigned int i, len;
   Efl_Model *child;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *name = efl_model_property_get(child, "name");
        Eina_Value *comment = efl_model_property_get(child, "comment");
        char *n = eina_value_to_string(name);
        char *c = eina_value_to_string(comment);

        ck_assert_str_eq(n, i ? "pear" : "apple");
        ck_assert_str_eq(c, "ripe");
        free(n);
        free(c);
        eina_value_free(name);
        eina_value_free(comment);
        (*checked)++;
     }
   return v;
}

/* A composite model is a view on its source: a property the source has is
   the source's, even when the wrapper is an Eo object with a property of the
   same name -- "name" and "comment" are Efl.Object's, and among the most
   common names a data model has. */
EFL_START_TEST(efl_test_composite_model_source_properties_first)
{
   Efl_Generic_Model *base_model, *child;
   Efl_Boolean_Model *model;
   Eina_Future *future;
   const char *names[] = { "apple", "pear" };
   int checked = 0;
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 2; i++)
     {
        Eina_Value *v;

        child = efl_model_child_add(base_model);
        v = eina_value_string_new(names[i]);
        efl_model_property_set(child, "name", v);
        eina_value_free(v);
        v = eina_value_string_new("ripe");
        efl_model_property_set(child, "comment", v);
        eina_value_free(v);
     }

   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model),
                       efl_boolean_model_boolean_add(efl_added, "selected", EINA_FALSE));

   future = efl_model_children_slice_get(model, 0, efl_model_children_count_get(model));
   future = efl_future_then(model, future,
                            .success = _names_check,
                            .success_type = EINA_VALUE_TYPE_ARRAY,
                            .data = &checked,
                            .free = _cleanup);
   ecore_main_loop_begin();

   ck_assert_int_eq(checked, 2);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

static void
_child_added_cb(void *data, const Efl_Event *event)
{
   Efl_Model_Children_Event *cevt = event->info;
   Efl_Model_Children_Event *seen = data;

   *seen = *cevt;
}

EFL_START_TEST(efl_test_generic_model_child_added)
{
   Efl_Generic_Model *model, *child;
   Efl_Model_Children_Event seen = { 0 };

   model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _child_added_cb, &seen);

   efl_model_child_add(model);
   child = efl_model_child_add(model);

   ck_assert_int_eq(seen.index, 1);
   ck_assert_ptr_eq(seen.child, child);

   efl_unref(model);
}
EFL_END_TEST

/* The steps of every children,changed heard, and the number of children they
 * add up to, which the model has to agree with while it tells of them. */
typedef struct _Children_Seen Children_Seen;
struct _Children_Seen
{
   struct {
      unsigned int index, removed, added;
   } step[32];
   unsigned int steps;
   unsigned int events;
   unsigned int count;
};

static void
_children_seen_cb(void *data, const Efl_Event *event)
{
   Children_Seen *seen = data;
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;
   unsigned int i;

   for (i = 0; i < EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step); i++)
     {
        ck_assert_uint_lt(seen->steps, EINA_C_ARRAY_LENGTH(seen->step));
        ck_assert_uint_eq(step[i].moved.len, 0);
        seen->step[seen->steps].index = step[i].index;
        seen->step[seen->steps].removed = step[i].removed;
        seen->step[seen->steps].added = step[i].added;
        seen->steps++;
        seen->count += step[i].added - step[i].removed;
     }
   seen->events++;

   ck_assert_uint_eq(efl_model_children_count_get(event->object), seen->count);
}

static void
_children_seen_watch(Eo *model, Children_Seen *seen, unsigned int count)
{
   memset(seen, 0, sizeof (*seen));
   seen->count = count;
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _children_seen_cb, seen);
}

static void
_children_seen_check(const Children_Seen *seen, unsigned int step,
                     unsigned int index, unsigned int removed, unsigned int added)
{
   ck_assert_uint_lt(step, seen->steps);
   ck_assert_uint_eq(seen->step[step].index, index);
   ck_assert_uint_eq(seen->step[step].removed, removed);
   ck_assert_uint_eq(seen->step[step].added, added);
}

EFL_START_TEST(efl_test_generic_model_children_changed)
{
   Children_Seen seen;
   Eo *model, *first;

   model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   _children_seen_watch(model, &seen, 0);

   first = efl_model_child_add(model);
   efl_model_child_add(model);
   efl_model_child_del(model, first);
   // Not one of its children any more: nothing to tell
   efl_model_child_del(model, model);

   ck_assert_uint_eq(seen.events, 3);
   _children_seen_check(&seen, 0, 0, 0, 1);
   _children_seen_check(&seen, 1, 1, 0, 1);
   _children_seen_check(&seen, 2, 0, 1, 0);

   efl_unref(model);
}
EFL_END_TEST

typedef struct _Children_Changer Children_Changer;
struct _Children_Changer
{
   Eo                          *model;
   Eo                          *victim;
   Eo                          *added;
   const Efl_Event_Description *on;
   Eina_Bool                    done : 1;
};

/* Asks for a child to come and one to go, once, from inside an announcement. */
static void
_children_change_cb(void *data, const Efl_Event *event)
{
   Children_Changer *changer = data;
   unsigned int count;

   if ((event->desc != changer->on) || changer->done) return;
   changer->done = EINA_TRUE;

   count = efl_model_children_count_get(changer->model);
   changer->added = efl_model_child_add(changer->model);
   if (changer->victim) efl_model_child_del(changer->model, changer->victim);

   // Neither is done yet: everybody still sees what is being announced
   ck_assert_ptr_nonnull(changer->added);
   ck_assert_uint_eq(efl_model_children_count_get(changer->model), count);
}

static void
_generic_model_change_from_handler(const Efl_Event_Description *on)
{
   Children_Changer changer = { NULL };
   Children_Seen seen;
   Eo *model;

   model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   changer.model = model;
   changer.victim = efl_model_child_add(model);
   changer.on = on;
   efl_ref(changer.victim);

   // Added first, so it hears the event before the listener below does
   efl_event_callback_priority_add(model, on, EFL_CALLBACK_PRIORITY_BEFORE,
                                   _children_change_cb, &changer);
   _children_seen_watch(model, &seen, 1);

   efl_model_child_add(model);

   ck_assert(changer.done);
   ck_assert_uint_eq(seen.events, 3);
   _children_seen_check(&seen, 0, 1, 0, 1);
   _children_seen_check(&seen, 1, 2, 0, 1);
   _children_seen_check(&seen, 2, 0, 1, 0);
   ck_assert_uint_eq(efl_model_children_count_get(model), 2);
   ck_assert_ptr_null(efl_parent_get(changer.victim));
   ck_assert_ptr_eq(efl_parent_get(changer.added), model);

   efl_unref(changer.victim);
   efl_unref(model);
}

EFL_START_TEST(efl_test_generic_model_change_from_children_changed)
{
   _generic_model_change_from_handler(EFL_MODEL_EVENT_CHILDREN_CHANGED);
}
EFL_END_TEST

EFL_START_TEST(efl_test_generic_model_change_from_child_added)
{
   _generic_model_change_from_handler(EFL_MODEL_EVENT_CHILD_ADDED);
}
EFL_END_TEST

EFL_START_TEST(efl_test_composite_model_children_changed)
{
   Children_Changer changer = { NULL };
   Children_Seen middle_seen, top_seen;
   Eo *base, *middle, *top;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   efl_model_child_add(base);
   middle = efl_add_ref(EFL_COMPOSITE_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base));
   top = efl_add_ref(EFL_COMPOSITE_MODEL_CLASS, efl_main_loop_get(),
                     efl_ui_view_model_set(efl_added, middle));
   efl_model_child_add(base);
   changer.model = top;
   changer.on = EFL_MODEL_EVENT_CHILDREN_CHANGED;
   _children_seen_watch(middle, &middle_seen, 2);
   _children_seen_watch(top, &top_seen, 2);

   efl_event_callback_priority_add(top, EFL_MODEL_EVENT_CHILDREN_CHANGED,
                                   EFL_CALLBACK_PRIORITY_AFTER, _children_change_cb, &changer);
   efl_model_child_add(base);

   // The change asked from the top waits for the whole stack to have heard
   ck_assert(changer.done);
   ck_assert_uint_eq(top_seen.events, 2);
   ck_assert_uint_eq(middle_seen.events, 2);
   _children_seen_check(&top_seen, 0, 2, 0, 1);
   _children_seen_check(&top_seen, 1, 3, 0, 1);
   ck_assert_uint_eq(efl_model_children_count_get(top), 4);

   efl_unref(top);
   efl_unref(middle);
   efl_unref(base);
}
EFL_END_TEST

/* Efl.Sorted_Model: the same children under different indices.
 *
 * The children are given "test_p_int" descending from the fixture's order, so
 * an ascending sort has to move every one of them -- a comparison that did
 * nothing would pass a test built on data that was already in order. */
static Eina_Value
_sorted_check(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eo *target = NULL;
   int previous = -1;
   int seen = 0;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        Eina_Value *p;
        int value = 0;
        uint64_t idx;

        p = efl_model_property_get(target, "test_p_int");
        fail_if(!eina_value_int_convert(p, &value));
        eina_value_free(p);

        /* Ascending, and every one of them strictly greater than the last:
           the fixture has no duplicates. */
        ck_assert_int_gt(value, previous);
        previous = value;

        /* A child answers with where it is shown, not where it came from. */
        idx = efl_composite_model_index_get(target);
        ck_assert_int_eq((int) idx, seen);

        seen++;
     }

   ck_assert_int_eq(seen, child_number);

   ecore_main_loop_quit();
   return v;
}

EFL_START_TEST(efl_test_sorted_model)
{
   Efl_Generic_Model *base_model, *child;
   Efl_Sorted_Model *sorted;
   Eina_Future *future;
   Eina_Value v = { 0 };
   int i;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);

   /* Backwards, so that sorting has something to do. */
   for (i = 0; i < child_number; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        ck_assert(eina_value_set(&v, base_ints[child_number - 1 - i]));
        efl_model_property_set(child, "test_p_int", &v);
     }

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base_model),
                        efl_sortable_model_sort_key_append(efl_added, "test_p_int",
                                                           EINA_FALSE, EINA_FALSE));
   ck_assert(!!sorted);
   efl_sortable_model_sort_update(sorted);

   /* Reordering neither adds nor removes, so the count is the source's and is
      answerable before anything has been sorted. */
   ck_assert_int_eq(efl_model_children_count_get(sorted), child_number);

   future = efl_model_children_slice_get(sorted, 0, child_number);
   efl_future_then(sorted, future, .success_type = EINA_VALUE_TYPE_ARRAY,
                   .success = _sorted_check);

   ecore_main_loop_begin();

   efl_unref(sorted);
   efl_unref(base_model);
   eina_value_flush(&v);
}
EFL_END_TEST

/* Keys other than a plain ascending number: text read the way a reader would,
 * forwards and backwards. "page2" has to come before "page10", and "Page1"
 * before both whatever its case; a strcmp would put them the other way round. */
static const char *_natural_names_unsorted[] = { "page10", "page2", "Page1", "page20" };
static const char *_natural_names_ascending[] = { "Page1", "page2", "page10", "page20" };
static const char *_natural_names_descending[] = { "page20", "page10", "page2", "Page1" };

static Eina_Value
_natural_names_order_check(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   const char **expected = data;
   unsigned int i, len;
   Eo *target = NULL;
   int seen = 0;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        Eina_Value *p = efl_model_property_get(target, "name");
        char *name = eina_value_to_string(p);

        eina_value_free(p);
        ck_assert_str_eq(name, expected[seen]);
        free(name);
        seen++;
     }

   ck_assert_int_eq(seen, EINA_C_ARRAY_LENGTH(_natural_names_unsorted));

   ecore_main_loop_quit();
   return v;
}

static void
_sorted_names_check(Eina_Bool descending, const char **expected)
{
   Efl_Generic_Model *base_model, *child;
   Efl_Sorted_Model *sorted;
   Eina_Future *future;
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(_natural_names_unsorted); ++i)
     {
        Eina_Value v = eina_value_string_init(_natural_names_unsorted[i]);

        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        efl_model_property_set(child, "name", &v);
        eina_value_flush(&v);
     }

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base_model),
                        efl_sortable_model_sort_key_append(efl_added, "name",
                                                           descending, EINA_TRUE));
   ck_assert(!!sorted);
   efl_sortable_model_sort_update(sorted);

   future = efl_model_children_slice_get(sorted, 0, EINA_C_ARRAY_LENGTH(_natural_names_unsorted));
   efl_future_then(sorted, future, .success_type = EINA_VALUE_TYPE_ARRAY,
                   .success = _natural_names_order_check, .data = expected);

   ecore_main_loop_begin();

   efl_unref(sorted);
   efl_unref(base_model);
}

EFL_START_TEST(efl_test_sorted_model_natural_ascending)
{
   _sorted_names_check(EINA_FALSE, _natural_names_ascending);
}
EFL_END_TEST

EFL_START_TEST(efl_test_sorted_model_natural_descending)
{
   _sorted_names_check(EINA_TRUE, _natural_names_descending);
}
EFL_END_TEST

/* Without a comparison it is a composite model and no more: the children come
 * back in the order the source has them. */
static Eina_Value
_unsorted_check(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eo *target = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        Eina_Value *p = efl_model_property_get(target, "test_p_int");
        int value = 0;

        fail_if(!eina_value_int_convert(p, &value));
        eina_value_free(p);
        ck_assert_int_eq(value, base_ints[child_number - 1 - i]);
     }

   ecore_main_loop_quit();
   return v;
}

EFL_START_TEST(efl_test_sorted_model_without_a_sort)
{
   Efl_Generic_Model *base_model, *child;
   Efl_Sorted_Model *sorted;
   Eina_Future *future;
   Eina_Value v = { 0 };
   int i;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < child_number; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(eina_value_set(&v, base_ints[child_number - 1 - i]));
        efl_model_property_set(child, "test_p_int", &v);
     }

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base_model),
                        efl_sortable_model_sort_keys_clear(efl_added));
   ck_assert(!!sorted);
   ck_assert_int_eq(efl_model_children_count_get(sorted), child_number);

   future = efl_model_children_slice_get(sorted, 0, child_number);
   efl_future_then(sorted, future, .success_type = EINA_VALUE_TYPE_ARRAY,
                   .success = _unsorted_check);

   ecore_main_loop_begin();

   efl_unref(sorted);
   efl_unref(base_model);
   eina_value_flush(&v);
}
EFL_END_TEST

/* A value type that counts: every setup must meet a flush, and it is larger than
 * eight bytes, so Eina gives it memory of its own as it does an array. */
static int _counted_live = 0;

static Eina_Bool
_counted_setup(const Eina_Value_Type *type EINA_UNUSED, void *mem)
{
   memset(mem, 0, 16);
   _counted_live++;
   return EINA_TRUE;
}

static Eina_Bool
_counted_flush(const Eina_Value_Type *type EINA_UNUSED, void *mem EINA_UNUSED)
{
   _counted_live--;
   return EINA_TRUE;
}

static Eina_Bool
_counted_copy(const Eina_Value_Type *type EINA_UNUSED, const void *src, void *dst)
{
   memcpy(dst, src, 16);
   return EINA_TRUE;
}

static int
_counted_compare(const Eina_Value_Type *type EINA_UNUSED, const void *a, const void *b)
{
   return memcmp(a, b, 16);
}

static Eina_Bool
_counted_pset(const Eina_Value_Type *type EINA_UNUSED, void *mem, const void *ptr)
{
   memcpy(mem, ptr, 16);
   return EINA_TRUE;
}

static Eina_Bool
_counted_pget(const Eina_Value_Type *type EINA_UNUSED, const void *mem, void *ptr)
{
   memcpy(ptr, mem, 16);
   return EINA_TRUE;
}

static const Eina_Value_Type _counted_type =
{
   EINA_VALUE_TYPE_VERSION, 16, "counted", _counted_setup, _counted_flush, _counted_copy,
   _counted_compare, NULL, NULL, NULL, _counted_pset, _counted_pget
};

static void
_set_counted(Efl_Generic_Model *model, const char *name, int tag)
{
   Eina_Value *v = eina_value_new(&_counted_type);
   int raw[4] = { tag, 0, 0, 0 };
   Eina_Future *f;

   ck_assert(v != NULL);
   ck_assert(eina_value_pset(v, raw));
   f = efl_model_property_set(model, name, v);
   eina_future_cancel(f);
   eina_value_free(v);
}

static void
_properties_changed(void *data, const Efl_Event *ev)
{
   Efl_Model_Property_Event *event = ev->info;
   Eina_Bool *invalidated_unset = data;

   *invalidated_unset = (event->invalidated_properties == NULL);
}

/* An event that carries a list of changed properties does not carry a stray
 * list of invalidated ones. The stray value is the stack's, so only an
 * uninitialized-read checker tells it reliably. */
EFL_START_TEST(efl_test_generic_model_properties_changed_event)
{
   Efl_Generic_Model *model;
   Eina_Bool invalidated_unset = EINA_FALSE;
   Eina_Value *v;

   model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _properties_changed, &invalidated_unset);

   v = eina_value_int_new(42);
   eina_future_cancel(efl_model_property_set(model, "p", v));
   eina_value_free(v);
   ck_assert(invalidated_unset);

   efl_unref(model);
}
EFL_END_TEST

EFL_START_TEST(efl_test_generic_model_property_replaced)
{
   Efl_Generic_Model *model;
   Eina_Value *got;
   int i, raw[4];

   model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   _counted_live = 0;

   /* One value in the model: set it again and again, whatever it is. */
   for (i = 0; i < 4; i++)
     {
        _set_counted(model, "p", i);
        ck_assert_int_eq(_counted_live, 1);
        got = efl_model_property_get(model, "p");
        ck_assert(eina_value_type_get(got) == &_counted_type);
        ck_assert(eina_value_pget(got, raw));
        ck_assert_int_eq(raw[0], i);
        eina_value_free(got);
        ck_assert_int_eq(_counted_live, 1);
     }
   /* Another property: one more value. */
   _set_counted(model, "q", 7);
   ck_assert_int_eq(_counted_live, 2);

   /* What the model held goes with it (its parent, the loop, lets go first). */
   efl_del(model);
   efl_unref(model);
   ck_assert_int_eq(_counted_live, 0);
}
EFL_END_TEST

static Eina_Bool
_marked_named_get(Eo *child, const char *name)
{
   Eina_Value *r = efl_model_property_get(child, name);
   Eina_Bool b = EINA_FALSE;

   ck_assert(eina_value_bool_convert(r, &b));
   eina_value_free(r);
   return b;
}

static Eina_Bool
_marked_get(Eo *child)
{
   return _marked_named_get(child, "marked");
}

static void
_added_child_keep(void *data, const Efl_Event *ev)
{
   Efl_Model_Children_Event *cev = ev->info;
   Eo **kept = data;

   // Volatile children go once nobody holds them
   *kept = efl_ref(cev->child);
}

/* What a source that can name every change raises: a batch of steps. */
static void
_batch_raise(Eo *model, const Efl_Model_Children_Step *steps, unsigned int count)
{
   Eina_Slice slice;

   slice.len = count * sizeof (Efl_Model_Children_Step);
   slice.mem = steps;
   efl_event_callback_call(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
}

/* A row inserted (removed < added) or gone at index, as a model that can do it
 * announces it: the event of the row, then the batch. */
static void
_row_change_raise(Eo *model, Efl_Model_Children_Event *ev, unsigned int removed,
                  unsigned int added)
{
   Efl_Model_Children_Step step = { .index = ev->index, .removed = removed, .added = added };

   efl_event_callback_call(model, added ? EFL_MODEL_EVENT_CHILD_ADDED :
                           EFL_MODEL_EVENT_CHILD_REMOVED, ev);
   _batch_raise(model, &step, 1);
}

static Eina_Value
_insert_check(Eo *model, void *data EINA_UNUSED, const Eina_Value v)
{
   Efl_Model_Children_Event ev = { 0 };
   Eo *base = efl_ui_view_model_get(model);
   Eo *kids[5] = { NULL };
   Eo *sources[5] = { NULL };
   Eo *row, *added = NULL;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        ck_assert_int_lt(i, 5);
        kids[i] = c;
        sources[i] = efl_ui_view_model_get(c);
     }
   ck_assert_int_eq(len, 5);

   efl_model_property_set(kids[2], "marked", eina_value_bool_new(EINA_TRUE));
   ck_assert(_marked_get(kids[2]));

   // A new row in the middle, announced the way a model that can insert does it
   row = efl_add(EFL_GENERIC_MODEL_CLASS, base);
   ev.index = 2;
   ev.child = row;
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _added_child_keep, &added);
   _row_change_raise(base, &ev, 0, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_CHILD_ADDED, _added_child_keep, &added);

   // The new row is the one at 2, unmarked, and is not the one that was there
   ck_assert_ptr_ne(added, NULL);
   ck_assert_ptr_ne(added, kids[2]);
   ck_assert_ptr_eq(efl_ui_view_model_get(added), row);
   ck_assert_int_eq(efl_composite_model_index_get(added), 2);
   ck_assert(!_marked_get(added));

   // The old 2 is 3 now, still its own row, and keeps its mark
   ck_assert_int_eq(efl_composite_model_index_get(kids[2]), 3);
   ck_assert_ptr_eq(efl_ui_view_model_get(kids[2]), sources[2]);
   ck_assert(_marked_get(kids[2]));

   // Those before are where they were, and those after are one further
   ck_assert_int_eq(efl_composite_model_index_get(kids[1]), 1);
   ck_assert(!_marked_get(kids[1]));
   ck_assert_int_eq(efl_composite_model_index_get(kids[3]), 4);
   ck_assert(!_marked_get(kids[3]));

   efl_unref(added);
   ecore_main_loop_quit();
   return v;
}

/* A child inserted in front of the others pushes them one index further, and
 * the marks go with the children rather than staying at their index.
 * Efl.Generic_Model only appends, so the insertion is announced the way a
 * model that can insert does it. */
EFL_START_TEST(efl_test_boolean_model_insert)
{
   Efl_Generic_Model *base_model;
   Efl_Boolean_Model *model;
   Eina_Future *future;
   int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 5; i++)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }

   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model),
                       efl_boolean_model_boolean_add(efl_added, "marked", EINA_FALSE));
   ck_assert(!!model);

   future = efl_model_children_slice_get(model, 0, 5);
   efl_future_then(model, future, .success_type = EINA_VALUE_TYPE_ARRAY,
                   .success = _insert_check);

   ecore_main_loop_begin();

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Value
_true_default_check(Eo *model EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        // Changing the first child allocates the buffer the others share
        if (!i) efl_model_property_set(c, "marked", eina_value_bool_new(EINA_FALSE));
        ck_assert(_marked_get(c) == !!i);
     }
   ck_assert_int_eq(len, 10);

   ecore_main_loop_quit();
   return v;
}

/* Marks across several storage ranges: 5000 children are three ranges of 2048
 * bits, and the marks sit on both sides of each border. Then a child is
 * inserted before the first border and another removed after it, and every
 * mark must still be on its row. Two booleans, one default false and one
 * default true, so that neither a missing nor a filled bit goes unnoticed. */
#define MANY 5000

static const unsigned int many_marks[] = { 0, 2047, 2048, 2049, 4500 };

static Eina_Bool
_many_is_mark(unsigned int id)
{
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(many_marks); i++)
     {
        if (many_marks[i] == id) return EINA_TRUE;
     }
   return EINA_FALSE;
}

static void
_many_set(Eo *child, const char *name, Eina_Bool value)
{
   eina_future_cancel(efl_model_property_set(child, name, eina_value_bool_new(value)));
}

static Eina_Value
_many_check(Eo *model, void *data EINA_UNUSED, const Eina_Value v)
{
   Efl_Model_Children_Event ev = { 0 };
   Eo *base = efl_ui_view_model_get(model);
   Eo **kids = calloc(MANY, sizeof (Eo *));
   Eo *row;
   Eo *added = NULL;
   unsigned int i, len, id;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        kids[i] = c;
     }
   ck_assert_int_eq(len, MANY);

   // "a" starts false and the marks make it true, "b" starts true and they make it false
   for (i = 0; i < EINA_C_ARRAY_LENGTH(many_marks); i++)
     {
        _many_set(kids[many_marks[i]], "a", EINA_TRUE);
        _many_set(kids[many_marks[i]], "b", EINA_FALSE);
     }

   // In front of the first border
   row = efl_add(EFL_GENERIC_MODEL_CLASS, base);
   ev.index = 100;
   ev.child = row;
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _added_child_keep, &added);
   _row_change_raise(base, &ev, 0, 1);
   efl_event_callback_del(model, EFL_MODEL_EVENT_CHILD_ADDED, _added_child_keep, &added);
   ck_assert_ptr_ne(added, NULL);
   ck_assert_int_eq(efl_composite_model_index_get(added), 100);
   ck_assert(!_marked_named_get(added, "a"));
   ck_assert(_marked_named_get(added, "b"));

   // After it, on the child that is now at 2050 (it was 2049, which carried a mark)
   ev.index = 2050;
   ev.child = NULL;
   _row_change_raise(base, &ev, 1, 0);

   for (id = 0; id < MANY; id++)
     {
        unsigned int index = (id < 100) ? id : (id + 1);

        if (id == 2049) continue; // gone, with its mark
        if (id > 2049) index--;
        ck_assert_int_eq(efl_composite_model_index_get(kids[id]), index);
        ck_assert(_marked_named_get(kids[id], "a") == _many_is_mark(id));
        ck_assert(_marked_named_get(kids[id], "b") == !_many_is_mark(id));
     }
   ck_assert(!_marked_named_get(added, "a"));
   ck_assert(_marked_named_get(added, "b"));

   efl_unref(added);
   free(kids);
   ecore_main_loop_quit();
   return v;
}

/* A boolean that is true by default is true for every child sharing a buffer
 * with one that was changed, not only for the first of each byte. */
EFL_START_TEST(efl_test_boolean_model_true_default)
{
   Efl_Generic_Model *base_model;
   Efl_Boolean_Model *model;
   int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 10; i++)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }

   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model),
                       efl_boolean_model_boolean_add(efl_added, "marked", EINA_TRUE));
   ck_assert(!!model);

   efl_future_then(model, efl_model_children_slice_get(model, 0, 10),
                   .success_type = EINA_VALUE_TYPE_ARRAY,
                   .success = _true_default_check);
   ecore_main_loop_begin();

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

EFL_START_TEST(efl_test_boolean_model_many)
{
   Efl_Generic_Model *base_model;
   Efl_Boolean_Model *model;
   Eina_Future *future;
   int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < MANY; i++)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }

   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model),
                       efl_boolean_model_boolean_add(efl_added, "a", EINA_FALSE),
                       efl_boolean_model_boolean_add(efl_added, "b", EINA_TRUE));
   ck_assert(!!model);

   future = efl_model_children_slice_get(model, 0, MANY);
   efl_future_then(model, future, .success_type = EINA_VALUE_TYPE_ARRAY,
                   .success = _many_check);

   ecore_main_loop_begin();

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// Rows taken out from the front of a list, the marks sit close to it. Every mark
// must stay on its row, and the rows that were never marked must not get one.
// Two booleans, one default false and one default true. The bits past the last
// stored range are the default and are not moved, so the marks sit in the first
// range, on both sides of the border of the second, and past the last stored one
// nothing is marked.
#define FRONT_TOTAL 5000
#define FRONT_GONE 300

static const unsigned int front_marks[] = { 0, 299, 300, 1500, 2047, 2048, 2049 };
static Eo **front_rows;
static unsigned int front_total;

static Eina_Bool
_front_is_mark(unsigned int id)
{
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(front_marks); i++)
     {
        if (front_marks[i] == id) return EINA_TRUE;
     }
   return EINA_FALSE;
}

static Eina_Value
_front_check(Eo *model, void *data EINA_UNUSED, const Eina_Value v)
{
   Eo *base = efl_ui_view_model_get(model);
   Eo **kids = calloc(front_total, sizeof (Eo *));
   unsigned int i, len, id;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        kids[i] = c;
     }
   ck_assert_int_eq(len, front_total);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(front_marks); i++)
     {
        _many_set(kids[front_marks[i]], "a", EINA_TRUE);
        _many_set(kids[front_marks[i]], "b", EINA_FALSE);
     }

   for (id = 0; id < FRONT_GONE; id++)
     {
        efl_model_child_del(base, front_rows[id]);
     }

   for (id = FRONT_GONE; id < front_total; id++)
     {
        ck_assert_int_eq(efl_composite_model_index_get(kids[id]), id - FRONT_GONE);
        ck_assert(_marked_named_get(kids[id], "a") == _front_is_mark(id));
        ck_assert(_marked_named_get(kids[id], "b") == !_front_is_mark(id));
     }
   ck_assert(_marked_named_get(kids[front_total - 1], "b"));
   ck_assert(!_marked_named_get(kids[front_total - 1], "a"));

   free(kids);
   ecore_main_loop_quit();
   return v;
}

static void
_front_run(unsigned int total)
{
   Efl_Generic_Model *base_model;
   Efl_Boolean_Model *model;
   Eina_Future *future;
   unsigned int i;

   front_total = total;
   front_rows = calloc(total, sizeof (Eo *));
   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < total; i++)
     {
        front_rows[i] = efl_model_child_add(base_model);
        ck_assert(!!front_rows[i]);
     }

   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model),
                       efl_boolean_model_boolean_add(efl_added, "a", EINA_FALSE),
                       efl_boolean_model_boolean_add(efl_added, "b", EINA_TRUE));
   ck_assert(!!model);

   future = efl_model_children_slice_get(model, 0, total);
   efl_future_then(model, future, .success_type = EINA_VALUE_TYPE_ARRAY,
                   .success = _front_check);

   ecore_main_loop_begin();

   efl_unref(model);
   efl_unref(base_model);
   free(front_rows);
}

EFL_START_TEST(efl_test_boolean_model_remove_front)
{
   _front_run(FRONT_TOTAL);
}
EFL_END_TEST

// A slice that was asked for before rows came or went in front of it. The source
// answers with the rows it had when asked, so their composites must take the index
// those rows have now, not the one they had when the slice was asked for.
#define PENDING_MAX 8

typedef struct _Pending_Slice Pending_Slice;
struct _Pending_Slice
{
   Eo *kids[PENDING_MAX];
   unsigned int len;
   Eina_Bool done;
};

static Eina_Value
_pending_slice_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Pending_Slice *ps = data;
   unsigned int i, len;
   Eo *c;

   ps->done = EINA_TRUE;
   if (eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY) return v;
   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        if (i < PENDING_MAX) ps->kids[i] = efl_ref(c);
     }
   ps->len = len;
   return v;
}

static void
_pending_slice_get(Eo *model, unsigned int start, unsigned int count, Pending_Slice *ps)
{
   memset(ps, 0, sizeof (*ps));
   eina_future_then(efl_model_children_slice_get(model, start, count),
                    _pending_slice_then, ps, NULL);
   // Not answered yet: the source answers on the loop
   ck_assert(!ps->done);
}

static void
_pending_slice_wait(Pending_Slice *ps)
{
   unsigned int i;

   for (i = 0; (i < 20) && !ps->done; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(ps->done);
}

static void
_pending_slice_unref(Pending_Slice *ps)
{
   unsigned int i;

   for (i = 0; i < PENDING_MAX; i++)
     {
        efl_unref(ps->kids[i]);
     }
   memset(ps, 0, sizeof (*ps));
}

static Eo *
_pending_setup(Eo **base, Eo **rows, unsigned int n)
{
   Pending_Slice ps;
   unsigned int i;

   *base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < n; i++)
     {
        rows[i] = efl_model_child_add(*base);
        ck_assert(!!rows[i]);
     }
   // (the rows themselves, as the generic model gives them)
   _pending_slice_get(*base, 0, n, &ps);
   _pending_slice_wait(&ps);
   _pending_slice_unref(&ps);

   return efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                      efl_ui_view_model_set(efl_added, *base),
                      efl_boolean_model_boolean_add(efl_added, "marked", EINA_FALSE));
}

static unsigned int
_marked_indexes(Eo *model, unsigned int *out, unsigned int max)
{
   Eina_Iterator *it = efl_boolean_model_boolean_iterator_get(model, "marked", EINA_TRUE);
   unsigned int *index, n = 0;

   EINA_ITERATOR_FOREACH(it, index)
     {
        if (n < max) out[n] = *index;
        n++;
     }
   eina_iterator_free(it);
   return n;
}

EFL_START_TEST(efl_test_composite_model_pending_slice_insert)
{
   Efl_Model_Children_Event ev = { 0 };
   Pending_Slice held, ps;
   Eo *base, *model, *rows[6], *row;
   unsigned int marked[4];

   model = _pending_setup(&base, rows, 6);

   // Row 4 already has its composite
   _pending_slice_get(model, 4, 1, &held);
   _pending_slice_wait(&held);
   ck_assert_int_eq(efl_composite_model_index_get(held.kids[0]), 4);

   // Rows 3 and 4 are asked for, then a row comes in front of them
   _pending_slice_get(model, 3, 2, &ps);
   row = efl_add(EFL_GENERIC_MODEL_CLASS, base);
   ev.index = 0;
   ev.child = row;
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILD_ADDED, &ev);
   ck_assert_int_eq(efl_composite_model_index_get(held.kids[0]), 5);
   _pending_slice_wait(&ps);

   ck_assert_int_eq(ps.len, 2);
   ck_assert_ptr_eq(efl_ui_view_model_get(ps.kids[0]), rows[3]);
   ck_assert_int_eq(efl_composite_model_index_get(ps.kids[0]), 4);
   ck_assert_ptr_eq(ps.kids[1], held.kids[0]);
   ck_assert_int_eq(efl_composite_model_index_get(ps.kids[1]), 5);

   // A mark on the row lands on its own index, and on nobody else
   eina_future_cancel(efl_model_property_set(ps.kids[0], "marked", eina_value_bool_new(EINA_TRUE)));
   ck_assert(_marked_get(ps.kids[0]));
   ck_assert(!_marked_get(held.kids[0]));
   ck_assert_int_eq(_marked_indexes(model, marked, 4), 1);
   ck_assert_int_eq(marked[0], 4);

   _pending_slice_unref(&ps);
   _pending_slice_unref(&held);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

EFL_START_TEST(efl_test_composite_model_pending_slice_remove)
{
   Pending_Slice held, ps;
   Eo *base, *model, *rows[6];

   model = _pending_setup(&base, rows, 6);

   // Row 4 has its composite; after the removal it sits at 3, where row 3 was asked for
   _pending_slice_get(model, 4, 1, &held);
   _pending_slice_wait(&held);

   _pending_slice_get(model, 3, 1, &ps);
   efl_model_child_del(base, rows[0]);
   ck_assert_int_eq(efl_composite_model_index_get(held.kids[0]), 3);
   _pending_slice_wait(&ps);

   // Row 3 is its own composite at 2, not row 4's
   ck_assert_int_eq(ps.len, 1);
   ck_assert_ptr_ne(ps.kids[0], held.kids[0]);
   ck_assert_ptr_eq(efl_ui_view_model_get(ps.kids[0]), rows[3]);
   ck_assert_int_eq(efl_composite_model_index_get(ps.kids[0]), 2);
   ck_assert_ptr_eq(efl_ui_view_model_get(held.kids[0]), rows[4]);
   ck_assert_int_eq(efl_composite_model_index_get(held.kids[0]), 3);

   _pending_slice_unref(&ps);
   _pending_slice_unref(&held);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

EFL_START_TEST(efl_test_composite_model_pending_slice_removed_row)
{
   Pending_Slice ps;
   Eo *base, *model, *rows[4];
   unsigned int marked[4];

   model = _pending_setup(&base, rows, 4);

   // Row 0 is asked for and goes before the answer
   _pending_slice_get(model, 0, 2, &ps);
   efl_model_child_del(base, rows[0]);
   _pending_slice_wait(&ps);

   // The answer keeps its length: the removed row has no index, row 1 is at 0
   ck_assert_int_eq(ps.len, 2);
   ck_assert_ptr_eq(efl_ui_view_model_get(ps.kids[0]), rows[0]);
   ck_assert_int_eq(efl_composite_model_index_get(ps.kids[0]), 0xFFFFFFFF);
   ck_assert_ptr_eq(efl_ui_view_model_get(ps.kids[1]), rows[1]);
   ck_assert_int_eq(efl_composite_model_index_get(ps.kids[1]), 0);

   // Marking a row that is gone marks nothing
   eina_future_cancel(efl_model_property_set(ps.kids[0], "marked", eina_value_bool_new(EINA_TRUE)));
   ck_assert_int_eq(_marked_indexes(model, marked, 4), 0);
   ck_assert(!_marked_get(ps.kids[1]));

   _pending_slice_unref(&ps);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* A composite over a composite does not keep the index of its rows: the rows
 * it is made of say it. The index that comes with an event is a hint, which a
 * model that orders its rows may give as 0 for "from here on", so it moves
 * nothing and finds nobody. */
static void
_stacked_hint_check(const Efl_Event_Description *description)
{
   Efl_Model_Children_Event ev = { 0 };
   Pending_Slice lower, ps;
   Eo *base, *model, *upper, *rows[4];
   unsigned int i;

   model = _pending_setup(&base, rows, 4);
   upper = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, model));
   _pending_slice_get(model, 0, 3, &lower);
   _pending_slice_wait(&lower);
   _pending_slice_get(upper, 0, 3, &ps);
   _pending_slice_wait(&ps);
   ck_assert_uint_eq(ps.len, 3);

   /* Nothing changed in the rows, and a hint that everything may have. */
   efl_event_callback_call(model, description, &ev);

   for (i = 0; i < 3; i++)
     {
        Eina_Value *p = efl_model_property_get(ps.kids[i], "child.index");
        unsigned int idx = 0xFFFFFFFF;

        ck_assert_ptr_eq(efl_ui_view_model_get(ps.kids[i]), lower.kids[i]);
        ck_assert_uint_eq(efl_composite_model_index_get(lower.kids[i]), i);
        ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[i]), i);
        ck_assert(eina_value_uint_convert(p, &idx));
        ck_assert_uint_eq(idx, i);
        eina_value_free(p);
     }

   _pending_slice_unref(&ps);
   _pending_slice_unref(&lower);
   efl_unref(upper);
   efl_unref(model);
   efl_unref(base);
}

EFL_START_TEST(efl_test_composite_model_stacked_asks_its_source_added)
{
   _stacked_hint_check(EFL_MODEL_EVENT_CHILD_ADDED);
}
EFL_END_TEST

EFL_START_TEST(efl_test_composite_model_stacked_asks_its_source_removed)
{
   _stacked_hint_check(EFL_MODEL_EVENT_CHILD_REMOVED);
}
EFL_END_TEST

// A slice whose count wraps start + count around asks for nothing that exists.
static Eina_Value
_wrap_error(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eina_Error *err = data;

   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR)
     eina_value_error_get(&v, err);
   else
     *err = 0;
   return v;
}

EFL_START_TEST(efl_test_composite_model_slice_count_wraps)
{
   Eina_Error err = -1;
   Eo *base, *model, *rows[6];
   unsigned int i;

   model = _pending_setup(&base, rows, 6);
   eina_future_then(efl_model_children_slice_get(model, 10, UINT_MAX - 5),
                    _wrap_error, &err, NULL);
   for (i = 0; (i < 8) && (err == -1); i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(err, EFL_MODEL_ERROR_INCORRECT_VALUE);

   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* The data given to filter_set is the model's: it is freed when the filter is
 * replaced and when the model goes, through the callback given with it. */
static int filter_data_freed;

static void
_filter_data_free(void *data EINA_UNUSED)
{
   filter_data_freed++;
}

static Eina_Future *
_filter_never_asked(void *data EINA_UNUSED, Efl_Filter_Model *parent EINA_UNUSED,
                    Efl_Model *child EINA_UNUSED)
{
   return NULL;
}

EFL_START_TEST(efl_test_filter_model_frees_filter_data)
{
   Efl_Generic_Model *base;
   Efl_Filter_Model *filter;

   filter_data_freed = 0;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base);

   filter = efl_add_ref(EFL_FILTER_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_filter_model_filter_set(efl_added, &filter_data_freed,
                                                    _filter_never_asked, _filter_data_free));
   ck_assert(!!filter);
   ck_assert_int_eq(filter_data_freed, 0);

   efl_filter_model_filter_set(filter, &filter_data_freed,
                               _filter_never_asked, _filter_data_free);
   ck_assert_int_eq(filter_data_freed, 1);

   efl_unref(filter);
   efl_del(filter);
   ck_assert_int_eq(filter_data_freed, 2);

   efl_unref(base);
   efl_del(base);
}
EFL_END_TEST

// A row that leaves is still the row it was while the removal is told, and has
// no place in the model after it, for every model that wraps another one.
typedef struct _Gone_Watch Gone_Watch;
struct _Gone_Watch
{
   Eo *row;
   unsigned int during;
   unsigned int told;
};

static void
_gone_watch_removed(void *data, const Efl_Event *event EINA_UNUSED)
{
   Gone_Watch *gw = data;

   gw->during = efl_composite_model_index_get(gw->row);
   gw->told++;
}

static Eina_Future *
_gone_filter_cb(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child EINA_UNUSED)
{
   return efl_loop_future_resolved(parent, eina_value_bool_init(EINA_TRUE));
}

static void
_gone_remove_check(Eo *model, Eo *base, Eo **rows, Pending_Slice *ps,
                   unsigned int at, unsigned int shown)
{
   Gone_Watch gw = { 0 };

   gw.row = ps->kids[shown];
   ck_assert_ptr_ne(gw.row, NULL);
   ck_assert_uint_eq(efl_composite_model_index_get(gw.row), shown);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_REMOVED, _gone_watch_removed, &gw);
   efl_model_child_del(base, rows[at]);
   efl_event_callback_del(model, EFL_MODEL_EVENT_CHILD_REMOVED, _gone_watch_removed, &gw);

   ck_assert_uint_eq(gw.told, 1);
   ck_assert_uint_eq(gw.during, shown);
   ck_assert_uint_eq(efl_composite_model_index_get(gw.row), 0xFFFFFFFF);
}

EFL_START_TEST(efl_test_filter_model_removed_row_gone)
{
   Pending_Slice ps;
   Eo *base, *filter, *rows[6];
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; i++)
     {
        rows[i] = efl_model_child_add(base);
        ck_assert(!!rows[i]);
     }
   filter = efl_add_ref(EFL_FILTER_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_filter_model_filter_set(efl_added, NULL, _gone_filter_cb, NULL));
   ck_assert(!!filter);
   // (the filter counts when asked, and the rows come as the loop runs)
   efl_model_children_count_get(filter);
   for (i = 0; (i < 50) && efl_model_children_count_get(filter) < 6; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(efl_model_children_count_get(filter), 6);

   _pending_slice_get(filter, 0, 6, &ps);
   _pending_slice_wait(&ps);
   ck_assert_uint_eq(ps.len, 6);

   _gone_remove_check(filter, base, rows, &ps, 2, 2);
   // The one after it is one closer
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[3]), 2);

   _pending_slice_unref(&ps);
   efl_unref(filter);
   efl_unref(base);
}
EFL_END_TEST

// A batch that changes no count, then a count that nothing came before
static void
_replace_then_count_raise(Eo *base)
{
   // (no step brings as many as it takes, the batch as a whole does)
   const Efl_Model_Children_Step steps[2] = { { .removed = 1 }, { .index = 1, .added = 1 } };
   Eina_Slice slice = { sizeof (steps), { &steps } };

   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

static void
_count_heard(void *data, const Efl_Event *event EINA_UNUSED)
{
   unsigned int *counts = data;

   (*counts)++;
}

EFL_START_TEST(efl_test_filter_model_count_after_replace)
{
   unsigned int counts = 0, i;
   Eo *base, *filter;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; i++)
     {
        ck_assert(!!efl_model_child_add(base));
     }
   filter = efl_add_ref(EFL_FILTER_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_filter_model_filter_set(efl_added, NULL, _gone_filter_cb, NULL));
   efl_model_children_count_get(filter);
   for (i = 0; (i < 50) && efl_model_children_count_get(filter) < 3; i++)
     {
        ecore_main_loop_iterate();
     }

   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _count_heard, &counts);
   _replace_then_count_raise(base);
   ck_assert_uint_eq(counts, 1);

   efl_unref(filter);
   efl_unref(base);
}
EFL_END_TEST

static unsigned int errors_logged;

static void
_count_errors(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
              const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
              int line EINA_UNUSED, const char *fmt EINA_UNUSED,
              void *data EINA_UNUSED, va_list args EINA_UNUSED)
{
   if (level <= EINA_LOG_LEVEL_ERR) errors_logged++;
}

// A composite model takes its source once. The source it has is no error to
// be given again, and another one is refused and leaves the model alone.
EFL_START_TEST(efl_test_composite_model_same_source_again)
{
   Efl_Generic_Model *source, *other;
   Efl_Boolean_Model *model;

   source = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   other = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   efl_model_child_add(source);
   efl_model_child_add(source);
   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, source));

   eina_log_print_cb_set(_count_errors, NULL);
   errors_logged = 0;
   efl_ui_view_model_set(model, source);
   ck_assert_uint_eq(errors_logged, 0);
   ck_assert_ptr_eq(efl_ui_view_model_get(model), source);
   ck_assert_uint_eq(efl_model_children_count_get(model), 2);

   efl_ui_view_model_set(model, other);
   ck_assert_uint_eq(errors_logged, 1);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_ptr_eq(efl_ui_view_model_get(model), source);
   ck_assert_uint_eq(efl_model_children_count_get(model), 2);

   efl_unref(model);
   efl_unref(other);
   efl_unref(source);
}
EFL_END_TEST

typedef struct _Counted_Index_Iterator Counted_Index_Iterator;
struct _Counted_Index_Iterator
{
   Eina_Iterator iterator;
   const unsigned int *indexes;
   unsigned int *freed;
   unsigned int count;
   unsigned int next;
};

static Eina_Bool
_counted_index_next(Eina_Iterator *it, void **data)
{
   Counted_Index_Iterator *ci = (Counted_Index_Iterator *)it;

   if (ci->next >= ci->count) return EINA_FALSE;
   memcpy(data, &ci->indexes[ci->next++], sizeof (unsigned int));
   return EINA_TRUE;
}

static void *
_counted_index_container(Eina_Iterator *it EINA_UNUSED)
{
   return NULL;
}

static void
_counted_index_free(Eina_Iterator *it)
{
   Counted_Index_Iterator *ci = (Counted_Index_Iterator *)it;

   (*ci->freed)++;
   free(ci);
}

static Eina_Iterator *
_counted_index_iterator_new(const unsigned int *indexes, unsigned int count,
                            unsigned int *freed)
{
   Counted_Index_Iterator *ci = calloc(1, sizeof (Counted_Index_Iterator));

   ck_assert_ptr_ne(ci, NULL);
   EINA_MAGIC_SET(&ci->iterator, EINA_MAGIC_ITERATOR);
   ci->iterator.version = EINA_ITERATOR_VERSION;
   ci->iterator.next = _counted_index_next;
   ci->iterator.get_container = _counted_index_container;
   ci->iterator.free = _counted_index_free;
   ci->indexes = indexes;
   ci->count = count;
   ci->freed = freed;
   return &ci->iterator;
}

static Eo *index_rows[4];
static Eina_Error index_error;
static unsigned int index_picked;

static Eina_Value
_children_index_picked(Eo *model EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   static const unsigned int picks[] = { 3, 1, 2 };
   unsigned int i;

   ck_assert_uint_eq(eina_value_array_count(&v), EINA_C_ARRAY_LENGTH(picks));
   for (i = 0; i < EINA_C_ARRAY_LENGTH(picks); i++)
     {
        Eo *child = NULL;

        eina_value_array_get(&v, i, &child);
        ck_assert_ptr_eq(child, index_rows[picks[i]]);
        index_picked++;
     }
   return v;
}

static Eina_Value
_children_index_failed(Eo *model EINA_UNUSED, void *data EINA_UNUSED, Eina_Error error)
{
   index_error = error;
   return eina_value_error_init(error);
}

static Eo *
_children_index_base_new(void)
{
   Eo *base;
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert_ptr_ne(base, NULL);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(index_rows); i++)
     {
        index_rows[i] = efl_model_child_add(base);
        ck_assert_ptr_ne(index_rows[i], NULL);
     }
   return base;
}

// The model owns the iterator of indices it is given: it must be freed,
// once, by the time the call returns.
EFL_START_TEST(efl_test_loop_model_children_index_get)
{
   static const unsigned int picks[] = { 3, 1, 2 };
   Eina_Future *future;
   unsigned int freed = 0;
   Eo *base;

   base = _children_index_base_new();
   index_picked = 0;

   future = efl_model_children_index_get(base, _counted_index_iterator_new(picks, 3, &freed));
   ck_assert_ptr_ne(future, NULL);
   ck_assert_uint_eq(freed, 1);

   efl_future_then(base, future,
                   .success = _children_index_picked,
                   .success_type = EINA_VALUE_TYPE_ARRAY,
                   .error = _assert_on_error,
                   .free = _cleanup);
   ecore_main_loop_begin();

   ck_assert_uint_eq(index_picked, 3);
   ck_assert_uint_eq(freed, 1);
   efl_unref(base);
}
EFL_END_TEST

EFL_START_TEST(efl_test_sorted_model_removed_row_gone)
{
   Pending_Slice ps;
   Eo *base, *sorted, *rows[6];
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   // Backwards, so that the row i is shown at 5 - i
   for (i = 0; i < 6; i++)
     {
        rows[i] = efl_model_child_add(base);
        ck_assert(!!rows[i]);
        efl_model_property_set(rows[i], "test_p_int", eina_value_int_new(100 - i));
     }
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "test_p_int",
                                                           EINA_FALSE, EINA_FALSE));
   ck_assert(!!sorted);
   efl_sortable_model_sort_update(sorted);

   _pending_slice_get(sorted, 0, 6, &ps);
   _pending_slice_wait(&ps);
   ck_assert_uint_eq(ps.len, 6);

   _gone_remove_check(sorted, base, rows, &ps, 1, 4);

   _pending_slice_unref(&ps);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

#define SORTED_ROWS_MAX 64

typedef struct _Sorted_Rows Sorted_Rows;
struct _Sorted_Rows
{
   const char  *property;
   int          values[SORTED_ROWS_MAX];
   unsigned int len;
   Eina_Bool    failed;
};

static Eina_Value
_sorted_rows_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Sorted_Rows *rows = data;
   unsigned int i, len;
   Eo *child;

   if (eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY)
     {
        rows->failed = EINA_TRUE;
        ecore_main_loop_quit();
        return v;
     }

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p = efl_model_property_get(child, rows->property);

        fail_if(!eina_value_int_convert(p, &rows->values[i]));
        eina_value_free(p);
     }
   rows->len = len;

   ecore_main_loop_quit();
   return v;
}

/* What the first `count` children of the model read in `property`, in the
 * order the model gives them. */
static void
_sorted_rows_get(Eo *model, unsigned int count, const char *property, Sorted_Rows *rows)
{
   memset(rows, 0, sizeof (*rows));
   rows->property = property;
   eina_future_then(efl_model_children_slice_get(model, 0, count),
                    _sorted_rows_then, rows, NULL);
   ecore_main_loop_begin();
}

static Eo *
_sorted_row_add(Eo *base, const char *property, Eina_Value *value, int pos)
{
   Eo *row = efl_model_child_add(base);
   Eina_Value p = EINA_VALUE_EMPTY;

   ck_assert(!!row);
   efl_model_property_set(row, property, value);
   eina_value_setup(&p, EINA_VALUE_TYPE_INT);
   eina_value_set(&p, pos);
   efl_model_property_set(row, "pos", &p);
   eina_value_flush(&p);

   return row;
}

/* Rows a key does not tell apart come back in the order the source has them.
 * Plenty of rows over few values, since a sort is only free to scramble ties
 * once it has something to scramble. */
EFL_START_TEST(efl_test_sorted_model_ties_keep_source_order)
{
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int expected[40];
   unsigned int i, g, p, n = 0;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 40; i++)
     {
        Eina_Value v = EINA_VALUE_EMPTY;

        eina_value_setup(&v, EINA_VALUE_TYPE_INT);
        eina_value_set(&v, (int) (i % 3));
        _sorted_row_add(base, "group", &v, i);
        eina_value_flush(&v);
     }
   for (g = 0; g < 3; g++)
     {
        for (p = g; p < 40; p += 3)
          {
             expected[n++] = p;
          }
     }

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "group",
                                                           EINA_FALSE, EINA_FALSE));
   ck_assert(!!sorted);
   efl_sortable_model_sort_update(sorted);

   _sorted_rows_get(sorted, 40, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 40);
   for (i = 0; i < 40; i++)
     {
        ck_assert_int_eq(rows.values[i], (int) expected[i]);
     }

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* Values of different types have no order of their own. They still get one,
 * the same whichever way round the source holds them, and asking for it is
 * no error. */
static void
_sorted_mixed_check(Eina_Bool descending, const int *expected)
{
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i, k;
   /* by identity: 0 is 5, 1 is "five", 2 is 3, 3 is "apple", 4 is 9 */
   static const int order_forward[] = { 0, 1, 2, 3, 4 };
   static const int order_backward[] = { 4, 3, 2, 1, 0 };

   for (k = 0; k < 2; k++)
     {
        const int *order = (k == 0) ? order_forward : order_backward;

        base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
        for (i = 0; i < 5; i++)
          {
             Eina_Value v = EINA_VALUE_EMPTY;
             int id = order[i];

             if (id % 2)
               {
                  eina_value_setup(&v, EINA_VALUE_TYPE_STRING);
                  eina_value_set(&v, (id == 1) ? "five" : "apple");
               }
             else
               {
                  eina_value_setup(&v, EINA_VALUE_TYPE_INT);
                  eina_value_set(&v, (id == 0) ? 5 : ((id == 2) ? 3 : 9));
               }
             _sorted_row_add(base, "k", &v, id);
             eina_value_flush(&v);
          }

        sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                             efl_ui_view_model_set(efl_added, base),
                             efl_sortable_model_sort_key_append(efl_added, "k",
                                                                descending, EINA_FALSE));
        ck_assert(!!sorted);
        efl_sortable_model_sort_update(sorted);

        eina_log_print_cb_set(_count_errors, NULL);
        errors_logged = 0;
        _sorted_rows_get(sorted, 5, "pos", &rows);
        eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

        ck_assert_uint_eq(errors_logged, 0);
        ck_assert(!rows.failed);
        ck_assert_uint_eq(rows.len, 5);
        for (i = 0; i < 5; i++)
          {
             ck_assert_int_eq(rows.values[i], expected[i]);
          }

        efl_unref(sorted);
        efl_unref(base);
     }
}

EFL_START_TEST(efl_test_sorted_model_mixed_types)
{
   /* ints first, as "int" is before "string", then the strings */
   static const int ascending[] = { 2, 0, 4, 3, 1 };
   static const int descending[] = { 1, 3, 4, 0, 2 };

   _sorted_mixed_check(EINA_FALSE, ascending);
   _sorted_mixed_check(EINA_TRUE, descending);
}
EFL_END_TEST

/* A row added to the source is part of the order from then on, even when
 * nobody ever asked the sorted model how many rows it has. */
EFL_START_TEST(efl_test_sorted_model_sees_added_row)
{
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 5; i++)
     {
        Eina_Value v = EINA_VALUE_EMPTY;

        eina_value_setup(&v, EINA_VALUE_TYPE_INT);
        eina_value_set(&v, (int) (50 - (i * 10)));
        _sorted_row_add(base, "k", &v, i);
        eina_value_flush(&v);
     }

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "k",
                                                           EINA_FALSE, EINA_FALSE));
   ck_assert(!!sorted);
   efl_sortable_model_sort_update(sorted);

   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 5);
   ck_assert_int_eq(rows.values[0], 4);

   /* Smaller than all of them, so it has to come first. */
   {
      Eina_Value v = EINA_VALUE_EMPTY;

      eina_value_setup(&v, EINA_VALUE_TYPE_INT);
      eina_value_set(&v, 1);
      _sorted_row_add(base, "k", &v, 5);
      eina_value_flush(&v);
   }

   _sorted_rows_get(sorted, 6, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 6);
   ck_assert_int_eq(rows.values[0], 5);
   ck_assert_int_eq(rows.values[1], 4);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static void
_count_changed_heard(void *data, const Efl_Event *ev EINA_UNUSED)
{
   unsigned int *heard = data;

   (*heard)++;
}

static Eo *
_sorted_ints_base_rows(unsigned int n, Eo **rows)
{
   Eo *base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   unsigned int i;

   /* Backwards, so that the source's order is not the sorted one. */
   for (i = 0; i < n; i++)
     {
        Eina_Value v = EINA_VALUE_EMPTY;
        Eo *row;

        eina_value_setup(&v, EINA_VALUE_TYPE_INT);
        eina_value_set(&v, (int) (50 - (i * 10)));
        row = _sorted_row_add(base, "k", &v, i);
        if (rows) rows[i] = row;
        eina_value_flush(&v);
     }

   return base;
}

static Eo *
_sorted_ints_base(unsigned int n)
{
   return _sorted_ints_base_rows(n, NULL);
}

static void
_reorder_heard(void *data, const Efl_Event *event)
{
   unsigned int *heard = data;
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;

   if ((EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step) == 1) && step->moved.len)
     (*heard)++;
}

// sort_update, and the loop run until the model has told of the new order
static void
_sorted_update_wait(Eo *sorted)
{
   unsigned int i, heard = 0;

   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _reorder_heard, &heard);
   efl_sortable_model_sort_update(sorted);
   for (i = 0; (i < 1000) && !heard; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_event_callback_del(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _reorder_heard, &heard);
   ck_assert_uint_eq(heard, 1);
}

/* Describing an order orders nothing: it is sort_update that applies it, and
 * what is described afterwards waits for the next one. */
EFL_START_TEST(efl_test_sorted_model_keys_apply_at_update)
{
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int heard = 0;
   unsigned int i;
   static const int source_order[] = { 0, 1, 2, 3, 4 };
   static const int ascending[] = { 4, 3, 2, 1, 0 };

   base = _sorted_ints_base(5);
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "k",
                                                           EINA_FALSE, EINA_FALSE));
   ck_assert(!!sorted);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _reorder_heard, &heard);

   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 5);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], source_order[i]);
     }
   ck_assert_uint_eq(heard, 0);

   _sorted_update_wait(sorted);
   ck_assert_uint_eq(heard, 1);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 5);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], ascending[i]);
     }

   /* Another key, and clearing, change nothing until the next update. */
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_TRUE, EINA_FALSE);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], ascending[i]);
     }

   _sorted_update_wait(sorted);
   ck_assert_uint_eq(heard, 2);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], source_order[i]);
     }

   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_FALSE, EINA_FALSE);
   _sorted_update_wait(sorted);
   efl_sortable_model_sort_keys_clear(sorted);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], ascending[i]);
     }

   efl_sortable_model_sort_update(sorted);
   ck_assert_uint_eq(heard, 4);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], source_order[i]);
     }

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

// An index that has no child makes the whole request fail, and still
// leaves nothing behind.
EFL_START_TEST(efl_test_loop_model_children_index_missing_child)
{
   static const unsigned int picks[] = { 1, 40 };
   Eina_Future *future;
   unsigned int freed = 0;
   Eo *base;

   base = _children_index_base_new();
   index_error = 0;

   future = efl_model_children_index_get(base, _counted_index_iterator_new(picks, 2, &freed));
   ck_assert_ptr_ne(future, NULL);
   ck_assert_uint_eq(freed, 1);

   efl_future_then(base, future,
                   .error = _children_index_failed,
                   .free = _cleanup);
   ecore_main_loop_begin();

   ck_assert_uint_ne(index_error, 0);
   efl_unref(base);
}
EFL_END_TEST

/* A row added while the rows are still being fetched to be ordered is in the
 * order that follows, not left out of it for good. */
EFL_START_TEST(efl_test_sorted_model_row_added_while_fetching)
{
   Sorted_Rows rows;
   Eo *base, *sorted;
   Eina_Value v = EINA_VALUE_EMPTY;

   base = _sorted_ints_base(5);
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "k",
                                                           EINA_FALSE, EINA_FALSE));
   ck_assert(!!sorted);
   efl_sortable_model_sort_update(sorted);

   memset(&rows, 0, sizeof (rows));
   rows.property = "pos";
   eina_future_then(efl_model_children_slice_get(sorted, 0, 5),
                    _sorted_rows_then, &rows, NULL);

   /* Smaller than all of them, and before the fetch has answered. */
   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   eina_value_set(&v, 1);
   _sorted_row_add(base, "k", &v, 5);
   eina_value_flush(&v);
   ecore_main_loop_begin();

   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 5);
   ck_assert_int_eq(rows.values[0], 5);
   ck_assert_int_eq(rows.values[1], 4);

   _sorted_rows_get(sorted, 6, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 6);
   ck_assert_int_eq(rows.values[0], 5);
   ck_assert_int_eq(rows.values[1], 4);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* Text is text whether it is held as a string or as a stringshare: with no
 * natural order asked for, it is ordered by what it says and not by which of
 * the two types holds it. */
EFL_START_TEST(efl_test_sorted_model_string_and_stringshare)
{
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i;
   /* by position: 0 is the string "b", 1 the stringshare "a", 2 the string
      "d" and 3 the stringshare "c" */
   static const char *text[] = { "b", "a", "d", "c" };
   static const int ascending[] = { 1, 0, 3, 2 };

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < EINA_C_ARRAY_LENGTH(text); i++)
     {
        Eina_Value v = EINA_VALUE_EMPTY;

        eina_value_setup(&v, (i % 2) ? EINA_VALUE_TYPE_STRINGSHARE : EINA_VALUE_TYPE_STRING);
        eina_value_set(&v, text[i]);
        _sorted_row_add(base, "k", &v, i);
        eina_value_flush(&v);
     }

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "k",
                                                           EINA_FALSE, EINA_FALSE));
   ck_assert(!!sorted);
   efl_sortable_model_sort_update(sorted);

   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 4);
   for (i = 0; i < 4; i++)
     {
        ck_assert_int_eq(rows.values[i], ascending[i]);
     }

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Sorted_Events Sorted_Events;
struct _Sorted_Events
{
   Sorted_Rows  rows;            /* the slice asked for from the handler */
   unsigned int added_heard;
   unsigned int added_index;
   unsigned int added_count;     /* the count, read from the handler */
   unsigned int removed_heard;
   unsigned int removed_index;
   Eina_Bool    slice_in_added;
};

static void
_sorted_event_added(void *data, const Efl_Event *ev)
{
   Sorted_Events *heard = data;
   Efl_Model_Children_Event *ce = ev->info;

   heard->added_heard++;
   heard->added_index = ce->index;
   heard->added_count = efl_model_children_count_get(ev->object);
   if (heard->slice_in_added)
     {
        memset(&heard->rows, 0, sizeof (heard->rows));
        heard->rows.property = "pos";
        eina_future_then(efl_model_children_slice_get(ev->object, 0, heard->added_count),
                         _sorted_rows_then, &heard->rows, NULL);
     }
}

static void
_sorted_event_removed(void *data, const Efl_Event *ev)
{
   Sorted_Events *heard = data;
   Efl_Model_Children_Event *ce = ev->info;

   heard->removed_heard++;
   heard->removed_index = ce->index;
}

static Eo *
_sorted_ascending_k(Eo *base)
{
   Eo *sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                            efl_ui_view_model_set(efl_added, base),
                            efl_sortable_model_sort_key_append(efl_added, "k",
                                                               EINA_FALSE, EINA_FALSE));

   ck_assert(!!sorted);
   return sorted;
}

static void
_sorted_turns(void)
{
   unsigned int i;

   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
}

static void
_sorted_add_k(Eo *base, int k, int pos)
{
   Eina_Value v = EINA_VALUE_EMPTY;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   eina_value_set(&v, k);
   _sorted_row_add(base, "k", &v, pos);
   eina_value_flush(&v);
}

/* A row is announced at the index it is shown at, whatever place the source
 * gave it, and once the order that places it is known: the index of the
 * event is the one a view of the sorted model uses. */
EFL_START_TEST(efl_test_sorted_model_child_added_shown_index)
{
   Sorted_Events heard = { 0 };
   Sorted_Rows rows;
   Eo *base, *sorted;

   base = _sorted_ints_base(4);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_event_added, &heard);

   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert(!rows.failed);

   /* The source appends it, at 4, and it is shown between the 30 and the
      40: 20, 30, 35, 40 and 50. */
   _sorted_add_k(base, 35, 4);
   ck_assert_uint_eq(heard.added_heard, 0);
   _sorted_turns();
   ck_assert_uint_eq(heard.added_heard, 1);
   ck_assert_uint_eq(heard.added_index, 2);

   /* Behind all of them. */
   _sorted_add_k(base, 100, 5);
   _sorted_turns();
   ck_assert_uint_eq(heard.added_heard, 2);
   ck_assert_uint_eq(heard.added_index, 5);

   /* In front of all of them. */
   _sorted_add_k(base, 1, 6);
   _sorted_turns();
   ck_assert_uint_eq(heard.added_heard, 3);
   ck_assert_uint_eq(heard.added_index, 0);

   _sorted_rows_get(sorted, 7, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_int_eq(rows.values[0], 6);
   ck_assert_int_eq(rows.values[3], 4);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Sorted_Told Sorted_Told;
struct _Sorted_Told
{
   char         what[16];
   unsigned int index[16];
   unsigned int len;
};

static void
_sorted_told_added(void *data, const Efl_Event *ev)
{
   Sorted_Told *told = data;
   Efl_Model_Children_Event *ce = ev->info;

   told->what[told->len] = 'a';
   told->index[told->len++] = ce->index;
}

static void
_sorted_told_removed(void *data, const Efl_Event *ev)
{
   Sorted_Told *told = data;
   Efl_Model_Children_Event *ce = ev->info;

   told->what[told->len] = 'r';
   told->index[told->len++] = ce->index;
}

/* Everything that comes and goes in one turn is told one at a time, each at
 * the index it has once the ones told before it are counted: a listener that
 * moves its own state by those indices ends up with the shown order. A row
 * that comes and goes before it was told of is not told of at all. */
EFL_START_TEST(efl_test_sorted_model_events_in_a_burst)
{
   Sorted_Told told = { { 0 }, { 0 }, 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[4], *gone;
   Eina_Value v = EINA_VALUE_EMPTY;

   base = _sorted_ints_base_rows(4, kids);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_told_added, &told);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_REMOVED, _sorted_told_removed, &told);

   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert(!rows.failed);

   /* 20, 30, 40 and 50 are shown. 45 and 25 come, 35 comes and goes, and
      the 30 and the 20 leave: 25, 40, 45 and 50 are left. */
   _sorted_add_k(base, 45, 4);
   _sorted_add_k(base, 25, 5);
   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   eina_value_set(&v, 35);
   gone = _sorted_row_add(base, "k", &v, 6);
   eina_value_flush(&v);
   efl_model_child_del(base, gone);
   efl_model_child_del(base, kids[2]);
   efl_model_child_del(base, kids[3]);
   _sorted_turns();

   /* The 30 and the 20 are told at once, where they were shown, and the
      rows that came are told when the order is known, after them and in the
      order they are shown: the 25 in front of all of them, then the 45
      between the 40 and the 50. */
   ck_assert_uint_eq(told.len, 4);
   ck_assert(told.what[0] == 'r');
   ck_assert_uint_eq(told.index[0], 1);
   ck_assert(told.what[1] == 'r');
   ck_assert_uint_eq(told.index[1], 0);
   ck_assert(told.what[2] == 'a');
   ck_assert_uint_eq(told.index[2], 0);
   ck_assert(told.what[3] == 'a');
   ck_assert_uint_eq(told.index[3], 2);

   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_int_eq(rows.values[0], 5);
   ck_assert_int_eq(rows.values[1], 1);
   ck_assert_int_eq(rows.values[2], 4);
   ck_assert_int_eq(rows.values[3], 0);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* The batches are in the order shown, and a burst of rows that waited for the
 * order is one. */
EFL_START_TEST(efl_test_sorted_model_children_changed)
{
   Sorted_Rows rows;
   Children_Seen seen;
   Eo *base, *sorted, *kids[4];

   base = _sorted_ints_base_rows(4, kids);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _children_seen_watch(sorted, &seen, 4);
   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert(!rows.failed);

   /* 20, 30, 40 and 50 are shown; 45 and 25 come: 20, 25, 30, 40, 45, 50 */
   _sorted_add_k(base, 45, 4);
   _sorted_add_k(base, 25, 5);
   ck_assert_uint_eq(seen.events, 0);
   _sorted_turns();
   ck_assert_uint_eq(seen.events, 1);
   ck_assert_uint_eq(seen.steps, 2);
   _children_seen_check(&seen, 0, 1, 0, 1);
   _children_seen_check(&seen, 1, 4, 0, 1);

   // The 30 is shown third
   efl_model_child_del(base, kids[2]);
   ck_assert_uint_eq(seen.events, 2);
   _children_seen_check(&seen, 2, 2, 1, 0);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* Keys but no order yet: there is no index to be exact about, and all the
 * children are told of as replaced. */
EFL_START_TEST(efl_test_sorted_model_children_changed_unordered)
{
   Children_Seen seen;
   Eo *base, *sorted, *kids[2];

   base = _sorted_ints_base_rows(2, kids);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _children_seen_watch(sorted, &seen, 2);

   _sorted_add_k(base, 45, 2);
   ck_assert_uint_eq(seen.events, 1);
   _children_seen_check(&seen, 0, 0, 2, 3);
   efl_model_child_del(base, kids[0]);
   ck_assert_uint_eq(seen.events, 2);
   _children_seen_check(&seen, 1, 0, 3, 2);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* With nothing to order by, the children are the source's and so are their
 * indices: nothing is rewritten before the first sort_update, or after the
 * keys were cleared and applied. */
EFL_START_TEST(efl_test_sorted_model_events_without_keys)
{
   Sorted_Events heard = { 0 };
   Eina_Value v = EINA_VALUE_EMPTY;
   Eo *base, *sorted;

   base = _sorted_ints_base(4);
   sorted = _sorted_ascending_k(base);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_event_added, &heard);

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   eina_value_set(&v, 1);
   _sorted_row_add(base, "k", &v, 4);
   ck_assert_uint_eq(heard.added_heard, 1);
   ck_assert_uint_eq(heard.added_index, 4);

   efl_sortable_model_sort_update(sorted);
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_update(sorted);
   _sorted_row_add(base, "k", &v, 5);
   eina_value_flush(&v);
   ck_assert_uint_eq(heard.added_heard, 2);
   ck_assert_uint_eq(heard.added_index, 5);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

// A count after a batch that changed no count drops the order
EFL_START_TEST(efl_test_sorted_model_count_after_replace)
{
   Children_Seen seen;
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[2];

   base = _sorted_ints_base_rows(2, kids);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _children_seen_watch(sorted, &seen, 2);
   _sorted_rows_get(sorted, 2, "pos", &rows);

   _replace_then_count_raise(base);
   ck_assert_uint_eq(seen.events, 1);
   _children_seen_check(&seen, 0, 0, 2, 2);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* The row that goes is reported where the sorted model showed it, whatever
 * went before it and whether or not anybody asked for the rows since. */
EFL_START_TEST(efl_test_sorted_model_child_removed_shown_index)
{
   Sorted_Events heard = { 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[4];

   base = _sorted_ints_base_rows(4, kids);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_REMOVED, _sorted_event_removed, &heard);

   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert(!rows.failed);

   /* The source's first, the biggest, shown last. */
   efl_model_child_del(base, kids[0]);
   ck_assert_uint_eq(heard.removed_heard, 1);
   ck_assert_uint_eq(heard.removed_index, 3);

   /* Nobody asked for the children since, and the next one is told where
      it was shown among the ones that are left: 20, 30 and 40. */
   efl_model_child_del(base, kids[1]);
   ck_assert_uint_eq(heard.removed_heard, 2);
   ck_assert_uint_eq(heard.removed_index, 2);

   /* Two rows are left, the source has the bigger one first. */
   _sorted_rows_get(sorted, 2, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_int_eq(rows.values[0], 3);
   ck_assert_int_eq(rows.values[1], 2);
   efl_model_child_del(base, kids[2]);
   ck_assert_uint_eq(heard.removed_heard, 3);
   ck_assert_uint_eq(heard.removed_index, 1);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A view bound once the order is in force hears the event before anything
 * the model registered for itself, unless that is made to come first: what
 * the view asks for from there is answered with the order and the count the
 * model has now. */
EFL_START_TEST(efl_test_sorted_model_slice_from_child_added)
{
   Sorted_Events heard = { 0 };
   Eina_Value v = EINA_VALUE_EMPTY;
   Sorted_Rows rows;
   Eo *base, *sorted;

   base = _sorted_ints_base(4);
   sorted = _sorted_ascending_k(base);
   heard.slice_in_added = EINA_TRUE;
   efl_sortable_model_sort_update(sorted);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_event_added, &heard);

   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert(!rows.failed);

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   eina_value_set(&v, 1);
   _sorted_row_add(base, "k", &v, 4);
   eina_value_flush(&v);
   ecore_main_loop_begin();

   ck_assert_uint_eq(heard.added_count, 5);
   ck_assert(!heard.rows.failed);
   ck_assert_uint_eq(heard.rows.len, 5);
   ck_assert_int_eq(heard.rows.values[0], 4);
   ck_assert_int_eq(heard.rows.values[1], 3);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Sorted_Held Sorted_Held;
struct _Sorted_Held
{
   Eo          *kids[8];
   unsigned int len;
   unsigned int index_changed; /* child.index announced, over all the kids */
};

static Eina_Value
_sorted_held_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Sorted_Held *held = data;
   unsigned int i, len;
   Eo *child;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        held->kids[i] = efl_ref(child);
     }
   held->len = len;

   ecore_main_loop_quit();
   return v;
}

static void
_sorted_index_announced(void *data, const Efl_Event *ev)
{
   Sorted_Held *held = data;
   Efl_Model_Property_Event *pe = ev->info;
   const char *property;
   Eina_Array_Iterator it;
   unsigned int i;

   EINA_ARRAY_ITER_NEXT(pe->changed_properties, i, property, it)
     {
        if (eina_streq(property, "child.index"))
          held->index_changed++;
     }
}

static void
_sorted_held_get(Eo *sorted, unsigned int count, Sorted_Held *held)
{
   eina_future_then(efl_model_children_slice_get(sorted, 0, count),
                    _sorted_held_then, held, NULL);
   ecore_main_loop_begin();
}

static void
_sorted_held_release(Sorted_Held *held)
{
   unsigned int i;

   for (i = 0; i < held->len; i++)
     {
        efl_unref(held->kids[i]);
     }
   held->len = 0;
}

/* A child that was handed out is the one that is shown wherever the order
 * puts it later: asked where it is, it says where it is now. */
EFL_START_TEST(efl_test_sorted_model_held_child_follows_resort)
{
   Sorted_Held held = { 0 };
   Sorted_Held again = { 0 };
   Eo *base, *sorted;
   unsigned int i;

   base = _sorted_ints_base(4);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);

   _sorted_held_get(sorted, 4, &held);
   ck_assert_uint_eq(held.len, 4);
   for (i = 0; i < 4; i++)
     {
        efl_event_callback_add(held.kids[i], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                               _sorted_index_announced, &held);
        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), i);
     }

   /* The other way round: what was first is last. */
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_TRUE, EINA_FALSE);
   _sorted_update_wait(sorted);
   _sorted_held_get(sorted, 4, &again);
   ck_assert_uint_eq(again.len, 4);

   for (i = 0; i < 4; i++)
     {
        Eina_Value *p = efl_model_property_get(held.kids[i], "child.index");
        unsigned int idx = 0xFFFFFFFF;

        ck_assert_ptr_eq(again.kids[3 - i], held.kids[i]);
        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), 3 - i);
        ck_assert(eina_value_uint_convert(p, &idx));
        ck_assert_uint_eq(idx, 3 - i);
        eina_value_free(p);
     }
   /* Every one of them moved, and was told so. */
   ck_assert_uint_eq(held.index_changed, 4);

   /* Ascending again, which puts them where they were first. */
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_FALSE, EINA_FALSE);
   _sorted_update_wait(sorted);
   _sorted_held_release(&again);
   _sorted_held_get(sorted, 4, &again);
   for (i = 0; i < 4; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), i);
     }

   /* Nothing is sorted any more: the children are where the source has them,
      the ones that were handed out included. The first one is the smallest,
      and the source has it last. */
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_update(sorted);
   for (i = 0; i < 4; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), 3 - i);
     }

   _sorted_held_release(&again);
   _sorted_held_release(&held);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A child handed out before there was an order to put it anywhere is told
 * when the order does, and when the keys go and it is back where the source
 * has it: it reports another index than it did, and says so. */
EFL_START_TEST(efl_test_sorted_model_held_child_told_of_every_move)
{
   Sorted_Held held = { 0 };
   Sorted_Held again = { 0 };
   Eo *base, *sorted;
   unsigned int i;

   base = _sorted_ints_base(4);
   sorted = _sorted_ascending_k(base);

   /* Not applied: the children are the source's, the smallest is last. */
   _sorted_held_get(sorted, 4, &held);
   ck_assert_uint_eq(held.len, 4);
   for (i = 0; i < 4; i++)
     {
        efl_event_callback_add(held.kids[i], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                               _sorted_index_announced, &held);
        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), i);
     }

   efl_sortable_model_sort_update(sorted);
   _sorted_held_get(sorted, 4, &again);
   _sorted_held_release(&again);
   for (i = 0; i < 4; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), 3 - i);
     }
   ck_assert_uint_eq(held.index_changed, 4);

   /* The keys are gone: the source's order again, and not unnoticed. */
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_update(sorted);
   _sorted_held_get(sorted, 4, &again);
   _sorted_held_release(&again);
   for (i = 0; i < 4; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), i);
     }
   ck_assert_uint_eq(held.index_changed, 8);

   _sorted_held_release(&held);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* Where a held row of a composite over a sorted model is, is where the
 * sorted row under it is. */
static void
_sorted_stacked_check(Sorted_Held *held, const unsigned int *expected)
{
   unsigned int i, j;

   for (i = 0; i < held->len; i++)
     {
        Eo *under = efl_ui_view_model_get(held->kids[i]);
        unsigned int index = efl_composite_model_index_get(held->kids[i]);
        Eina_Value *p;
        unsigned int shown = 0xFFFFFFFF;

        ck_assert_uint_eq(index, expected[i]);
        /* A row that left has no place to be asked for. */
        if (index == 0xFFFFFFFF) continue;
        ck_assert_ptr_ne(under, NULL);
        ck_assert_uint_eq(index, efl_composite_model_index_get(under));
        p = efl_model_property_get(held->kids[i], "child.index");
        ck_assert(eina_value_uint_convert(p, &shown));
        eina_value_free(p);
        ck_assert_uint_eq(shown, expected[i]);
        for (j = 0; j < i; j++)
          {
             ck_assert_uint_ne(index, efl_composite_model_index_get(held->kids[j]));
          }
     }
}

EFL_START_TEST(efl_test_sorted_model_stacked_rows_follow_the_order)
{
   Sorted_Held held = { 0 };
   Sorted_Held again = { 0 };
   Eina_Value v = EINA_VALUE_EMPTY;
   Eo *base, *sorted, *stacked, *kids[4];
   /* Held in the order they were first fetched, the smallest first. */
   static const unsigned int started[] = { 0, 1, 2, 3 };
   static const unsigned int added[] = { 0, 1, 3, 4 };
   static const unsigned int removed[] = { 0xFFFFFFFF, 0xFFFFFFFF, 1, 2 };

   base = _sorted_ints_base_rows(4, kids);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   stacked = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                         efl_ui_view_model_set(efl_added, sorted));
   ck_assert(!!stacked);

   _sorted_held_get(stacked, 4, &held);
   ck_assert_uint_eq(held.len, 4);
   _sorted_stacked_check(&held, started);

   /* It sorts in the middle, and the source appends it. */
   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   eina_value_set(&v, 35);
   _sorted_row_add(base, "k", &v, 4);
   eina_value_flush(&v);
   // It is counted once it has its place
   _sorted_turns();
   _sorted_held_get(stacked, 5, &again);
   ck_assert_uint_eq(again.len, 5);
   _sorted_stacked_check(&held, added);
   _sorted_held_release(&again);

   /* The smallest and the second go, before anybody asked for the rows: the
      ones that are left say where they are now. */
   efl_model_child_del(base, kids[3]);
   efl_model_child_del(base, kids[2]);
   _sorted_stacked_check(&held, removed);
   _sorted_held_get(stacked, 3, &again);
   ck_assert_uint_eq(again.len, 3);
   _sorted_stacked_check(&held, removed);

   _sorted_held_release(&again);
   _sorted_held_release(&held);
   efl_unref(stacked);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static Eina_Future *
_empty_slice_get(Eo *obj, void *pd EINA_UNUSED,
                 unsigned int start EINA_UNUSED, unsigned int count EINA_UNUSED)
{
   Eina_Value v = EINA_VALUE_EMPTY;

   eina_value_array_setup(&v, EINA_VALUE_TYPE_OBJECT, 0);
   return efl_loop_future_resolved(obj, v);
}

static Eina_Bool
_empty_slice_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops, EFL_OBJECT_OP_FUNC(efl_model_children_slice_get, _empty_slice_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

/* A model that counts children and answers a request for them with none. */
static const Efl_Class *
_empty_slice_class_get(void)
{
   static const Efl_Class_Description desc = {
      EO_VERSION,
      "Test_Empty_Slice_Model",
      EFL_CLASS_TYPE_REGULAR,
      0,
      _empty_slice_initializer,
      NULL,
      NULL
   };
   static const Efl_Class *klass = NULL;

   if (!klass)
     klass = efl_class_new(&desc, EFL_GENERIC_MODEL_CLASS, NULL);
   return klass;
}

/* Asked for children and given none, the sorted model has nothing to
 * answer with: it is an error, as for any other range outside its children,
 * and not an empty answer that a caller takes for the rows it asked for. */
EFL_START_TEST(efl_test_sorted_model_source_answers_nothing)
{
   Sorted_Rows rows;
   Eo *base, *sorted;

   base = efl_add_ref(_empty_slice_class_get(), efl_main_loop_get());
   efl_model_child_add(base);
   efl_model_child_add(base);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);

   _sorted_rows_get(sorted, 2, "pos", &rows);
   ck_assert(rows.failed);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* What a listener that adds or removes rows from the event it hears is told:
 * everything is told in the order it was announced, each at the index the
 * listener has by then, and nothing is told of a row it never heard of. */
typedef struct _Sorted_Reenter Sorted_Reenter;
struct _Sorted_Reenter
{
   Sorted_Told  told;
   Eo          *base;
   Eo          *victim;   /* leaves when the first row is told of */
   int          k;        /* comes when the first row is told of, 0 for none */
   unsigned int heard;
};

static void
_sorted_reenter_added(void *data, const Efl_Event *ev)
{
   Sorted_Reenter *heard = data;
   Efl_Model_Children_Event *ce = ev->info;

   heard->told.what[heard->told.len] = 'a';
   heard->told.index[heard->told.len++] = ce->index;
   if (heard->heard++) return;
   if (heard->k) _sorted_add_k(heard->base, heard->k, 6);
   if (heard->victim) efl_model_child_del(heard->base, heard->victim);
}

/* The shown rows are 10, 20, 30, 40 and 50, and `pos` is where the source
 * has each: 4, 3, 2, 1 and 0. */
static Eo *
_sorted_reenter_setup(Sorted_Reenter *heard, Eo **kids, Eo **sorted)
{
   Sorted_Rows rows;
   Eo *base = _sorted_ints_base_rows(5, kids);

   *sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(*sorted);
   _sorted_rows_get(*sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);

   heard->base = base;
   efl_event_callback_add(*sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_reenter_added, heard);
   efl_event_callback_add(*sorted, EFL_MODEL_EVENT_CHILD_REMOVED, _sorted_told_removed, heard);
   return base;
}

/* A listener that adds a row while it is told of another: the new one waits
 * for its turn, and is told at the index it has once the first is in. */
EFL_START_TEST(efl_test_sorted_model_row_added_from_child_added)
{
   Sorted_Reenter heard = { { { 0 }, { 0 }, 0 }, NULL, NULL, 45, 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[5];

   base = _sorted_reenter_setup(&heard, kids, &sorted);

   _sorted_add_k(base, 35, 5);
   _sorted_turns();

   ck_assert_uint_eq(heard.told.len, 2);
   ck_assert(heard.told.what[0] == 'a');
   ck_assert_uint_eq(heard.told.index[0], 3);
   ck_assert(heard.told.what[1] == 'a');
   ck_assert_uint_eq(heard.told.index[1], 5);

   _sorted_rows_get(sorted, 7, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 7);
   ck_assert_int_eq(rows.values[3], 5);
   ck_assert_int_eq(rows.values[5], 6);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static void
_sorted_order_heard(void *data, const Efl_Event *event)
{
   char *order = data;

   strcat(order, (event->desc == EFL_MODEL_EVENT_CHILDREN_CHANGED) ? "b" : "a");
}

// The batch of a child comes after all the listeners had its child,added
EFL_START_TEST(efl_test_sorted_model_batch_after_reentrant_child_added)
{
   Sorted_Reenter heard = { { { 0 }, { 0 }, 0 }, NULL, NULL, 45, 0 };
   Sorted_Rows rows;
   char order[8] = "";
   Eo *base, *sorted, *kids[5];

   base = _sorted_ints_base_rows(5, kids);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _sorted_rows_get(sorted, 5, "pos", &rows);

   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_order_heard, order);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _sorted_order_heard, order);
   // Added last, so that it is heard first
   heard.base = base;
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_reenter_added, &heard);

   _sorted_add_k(base, 35, 5);
   _sorted_turns();
   ck_assert_int_eq(order[0], 'a');

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A listener that removes a row nobody has been told of yet: it is gone
 * before it was announced, and nothing is said about it. */
EFL_START_TEST(efl_test_sorted_model_unannounced_row_removed_from_child_added)
{
   Sorted_Reenter heard = { { { 0 }, { 0 }, 0 }, NULL, NULL, 0, 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[5];
   Eina_Value v = EINA_VALUE_EMPTY;

   base = _sorted_reenter_setup(&heard, kids, &sorted);

   _sorted_add_k(base, 25, 5);
   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   eina_value_set(&v, 35);
   heard.victim = _sorted_row_add(base, "k", &v, 6);
   eina_value_flush(&v);
   _sorted_turns();

   ck_assert_uint_eq(heard.told.len, 1);
   ck_assert(heard.told.what[0] == 'a');
   ck_assert_uint_eq(heard.told.index[0], 2);

   _sorted_rows_get(sorted, 6, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 6);
   ck_assert_int_eq(rows.values[2], 5);
   ck_assert_int_eq(rows.values[3], 2);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A listener that removes a row it knows while another waits to be told of:
 * the row that goes is told where the listener has it, which does not count
 * the one it was not told of yet. */
EFL_START_TEST(efl_test_sorted_model_known_row_removed_from_child_added)
{
   Sorted_Reenter heard = { { { 0 }, { 0 }, 0 }, NULL, NULL, 0, 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[5];

   base = _sorted_reenter_setup(&heard, kids, &sorted);

   /* 15 is told first and 35 after it, and the 50 leaves from the first. */
   _sorted_add_k(base, 35, 5);
   _sorted_add_k(base, 15, 6);
   heard.victim = kids[0];
   _sorted_turns();

   ck_assert_uint_eq(heard.told.len, 3);
   ck_assert(heard.told.what[0] == 'a');
   ck_assert_uint_eq(heard.told.index[0], 1);
   ck_assert(heard.told.what[1] == 'r');
   ck_assert_uint_eq(heard.told.index[1], 5);
   ck_assert(heard.told.what[2] == 'a');
   ck_assert_uint_eq(heard.told.index[2], 4);

   _sorted_rows_get(sorted, 6, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 6);
   ck_assert_int_eq(rows.values[1], 6);
   ck_assert_int_eq(rows.values[4], 5);
   ck_assert_int_eq(rows.values[5], 1);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static void
_sorted_burst_heard(void *data, const Efl_Event *event)
{
   unsigned int *added = data;
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int i, end = 0;

   // One batch, its splices ascending and not overlapping
   ck_assert_uint_eq(*added, 0);
   for (i = 0; i < EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step); i++)
     {
        ck_assert_uint_eq(step[i].removed, 0);
        ck_assert_uint_eq(step[i].moved.len, 0);
        ck_assert_uint_ge(step[i].index, end);
        end = step[i].index + step[i].added;
        *added += step[i].added;
     }
}

// Rows added all at once are one batch, and each goes where its key says
EFL_START_TEST(efl_test_sorted_model_burst_merges)
{
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i, added = 0;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 20; i++)
     {
        _sorted_add_k(base, (int) (i * 6), i);
     }
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _sorted_rows_get(sorted, 20, "pos", &rows);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _sorted_burst_heard, &added);

   // Keys falling between, before and after the ones there are
   for (i = 0; i < 44; i++)
     {
        int k = (int) ((i * 29) % 131) - 7;

        if (!(k % 6) && (k >= 0) && (k < 120)) k += 131;
        _sorted_add_k(base, k, 100 + i);
     }
   _sorted_turns();

   ck_assert_uint_eq(added, 44);
   _sorted_rows_get(sorted, 64, "k", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 64);
   for (i = 1; i < rows.len; i++)
     {
        ck_assert_int_lt(rows.values[i - 1], rows.values[i]);
     }

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Sorted_Resorted Sorted_Resorted;
struct _Sorted_Resorted
{
   Sorted_Rows   during;       /* asked from the handler of the reorder */
   unsigned int  moved[8];
   unsigned int  moved_count;
   unsigned int  batches;
   unsigned int  counts;
   unsigned int  count_during;
   Eina_Bool     ask;
};

static void
_resorted_heard(void *data, const Efl_Event *event)
{
   Sorted_Resorted *heard = data;
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;

   heard->batches++;
   if (!step->moved.len) return;

   ck_assert_uint_eq(EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step), 1);
   ck_assert_uint_eq(step->index, 0);
   heard->moved_count = EINA_SLICE_COUNT(step->moved, unsigned int);
   ck_assert_uint_le(heard->moved_count, EINA_C_ARRAY_LENGTH(heard->moved));
   memcpy(heard->moved, step->moved.mem, step->moved.len);

   heard->count_during = efl_model_children_count_get(event->object);
   if (heard->ask)
     {
        memset(&heard->during, 0, sizeof (heard->during));
        heard->during.property = "pos";
        eina_future_then(efl_model_children_slice_get(event->object, 0, heard->count_during),
                         _sorted_rows_then, &heard->during, NULL);
     }
}

static void
_resorted_watch(Eo *sorted, Sorted_Resorted *heard)
{
   memset(heard, 0, sizeof (*heard));
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _resorted_heard, heard);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _count_changed_heard, &heard->counts);
}

/* Another order is worked out before it is told of, as one reorder: until
 * then the children are the ones the listeners know. */
EFL_START_TEST(efl_test_sorted_model_resort_is_one_reorder)
{
   Sorted_Resorted heard;
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i;

   base = _sorted_ints_base(5);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   _resorted_watch(sorted, &heard);

   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   ck_assert_uint_eq(heard.batches, 0);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert_int_eq(rows.values[0], 4);

   _sorted_turns();
   ck_assert_uint_eq(heard.batches, 1);
   ck_assert_uint_eq(heard.counts, 0);
   ck_assert_uint_eq(heard.moved_count, 5);
   for (i = 0; i < 5; i++)
     {
        ck_assert_uint_eq(heard.moved[i], 4 - i);
     }
   _sorted_rows_get(sorted, 5, "pos", &rows);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], i);
     }

   // The keys cleared put the children back where the source has them
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_FALSE, EINA_FALSE);
   _sorted_update_wait(sorted);
   heard.batches = 0;
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_update(sorted);
   ck_assert_uint_eq(heard.batches, 1);
   ck_assert_uint_eq(heard.counts, 0);
   for (i = 0; i < 5; i++)
     {
        ck_assert_uint_eq(heard.moved[i], 4 - i);
     }

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A row that waits to be told of does not show in the children while the
 * reorder is, and is told after it. */
EFL_START_TEST(efl_test_sorted_model_resort_with_a_row_waiting)
{
   Sorted_Resorted heard;
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i;

   base = _sorted_ints_base(4);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _sorted_rows_get(sorted, 4, "pos", &rows);
   _resorted_watch(sorted, &heard);
   heard.ask = EINA_TRUE;

   // 25 comes, shown in the middle, and the order turns around
   _sorted_add_k(base, 25, 4);
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   _sorted_turns();

   ck_assert_uint_eq(heard.batches, 2);
   ck_assert_uint_eq(heard.count_during, 4);
   ck_assert_uint_eq(heard.during.len, 4);
   for (i = 0; i < 4; i++)
     {
        ck_assert_int_eq(heard.during.values[i], i);
     }
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert_int_eq(rows.values[3], 4);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

// A sorted model of rows with these keys, all of them seen
static Eo *
_sorted_shown(const int *keys, unsigned int count, Eo **base)
{
   Sorted_Rows rows;
   Eo *sorted;
   unsigned int i;

   *base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < count; i++)
     {
        _sorted_add_k(*base, keys[i], i);
     }
   sorted = _sorted_ascending_k(*base);
   efl_sortable_model_sort_update(sorted);
   _sorted_rows_get(sorted, count, "k", &rows);
   ck_assert(!rows.failed);

   return sorted;
}

// The rows asked for are the ones shown, whatever waits for its place
EFL_START_TEST(efl_test_sorted_model_slice_with_a_row_waiting)
{
   static const int keys[] = { 10, 20, 30, 40 };
   Sorted_Rows rows;
   Eo *base, *sorted;

   sorted = _sorted_shown(keys, 4, &base);
   _sorted_add_k(base, 15, 4);
   _sorted_rows_get(sorted, 4, "k", &rows);
   ck_assert_uint_eq(rows.len, 4);
   ck_assert_int_eq(rows.values[1], 20);
   ck_assert_int_eq(rows.values[2], 30);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

EFL_START_TEST(efl_test_sorted_model_slice_with_a_row_waiting_resorted)
{
   static const int keys[] = { 10, 15, 20, 30, 40 };
   Sorted_Rows rows = { .property = "k" };
   Eo *base, *sorted;

   sorted = _sorted_shown(keys, 5, &base);
   _sorted_add_k(base, 25, 5);
   eina_future_then(efl_model_children_slice_get(sorted, 3, 2), _sorted_rows_then, &rows, NULL);
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   ecore_main_loop_begin();
   _sorted_turns();

   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 2);
   ck_assert_int_eq(rows.values[0], 30);
   ck_assert_int_eq(rows.values[1], 40);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static Eina_Future *
_all_filter_cb(void *data, Efl_Filter_Model *parent, Efl_Model *child);

/* Keys cleared while a row waits: the order goes back first, then the row is
 * told of, and the count with it. */
EFL_START_TEST(efl_test_sorted_model_keys_cleared_with_a_row_waiting)
{
   static const int keys[] = { 30, 10, 20 };
   Sorted_Events heard = { 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *filter;
   unsigned int i, counts = 0;

   sorted = _sorted_shown(keys, 3, &base);
   filter = efl_add_ref(EFL_FILTER_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, sorted),
                        efl_filter_model_filter_set(efl_added, NULL, _all_filter_cb, NULL));
   efl_model_children_count_get(filter);
   _sorted_turns();
   ck_assert_uint_eq(efl_model_children_count_get(filter), 3);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_event_added, &heard);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _count_changed_heard, &counts);

   _sorted_add_k(base, 5, 3);
   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_update(sorted);
   _sorted_turns();

   ck_assert_uint_eq(counts, 1);
   ck_assert_uint_eq(efl_model_children_count_get(sorted), 4);
   ck_assert_uint_eq(efl_model_children_count_get(filter), 4);
   _sorted_rows_get(filter, 4, "k", &rows);
   ck_assert(!rows.failed);
   for (i = 0; i < 3; i++)
     {
        ck_assert_int_eq(rows.values[i], keys[i]);
     }
   ck_assert_int_eq(rows.values[3], 5);

   // And it is ordered again when asked to
   efl_sortable_model_sort_key_append(sorted, "k", EINA_FALSE, EINA_FALSE);
   _sorted_update_wait(sorted);
   _sorted_rows_get(sorted, 4, "k", &rows);
   ck_assert_int_eq(rows.values[0], 5);
   ck_assert_int_eq(rows.values[3], 30);

   efl_unref(filter);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static void
_one_added_del_cb(void *data, const Efl_Event *event)
{
   Eo **base = data;
   const Efl_Model_Children_Event *ev = event->info;
   Eo *row = ev->child;

   if (!*base) return;
   // Down to the row of the model everything else is over
   while (efl_isa(row, EFL_COMPOSITE_MODEL_CLASS))
     {
        row = efl_ui_view_model_get(row);
     }
   efl_model_child_del(*base, row);
   *base = NULL;
}

static void
_errors_count(const Eina_Log_Domain *d, Eina_Log_Level level,
              const char *file, const char *fnc, int line, const char *fmt,
              void *data, va_list args)
{
   unsigned int *errors = data;

   if (level <= EINA_LOG_LEVEL_ERR) (*errors)++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, NULL, args);
}

/* Rows come to a sorted model under a composite, and a listener removes one of
 * them as it is told of it: what is left of the batch is less than the child
 * events told of, or nothing, and the composite keeps the rows it had. */
static void
_added_row_removed_under_a_composite(unsigned int added)
{
   static const int keys[] = { 10, 30 };
   Pending_Slice before;
   Eo *base, *sorted, *top, *victim;
   unsigned int i, errors = 0;

   sorted = _sorted_shown(keys, 2, &base);
   top = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                     efl_ui_view_model_set(efl_added, sorted),
                     efl_boolean_model_boolean_add(efl_added, "marked", EINA_FALSE));
   efl_model_children_count_get(top);
   _pending_slice_get(top, 0, 2, &before);
   _pending_slice_wait(&before);
   victim = base;
   efl_event_callback_add(top, EFL_MODEL_EVENT_CHILD_ADDED, _one_added_del_cb, &victim);
   eina_log_print_cb_set(_errors_count, &errors);

   for (i = 0; i < added; i++)
     {
        _sorted_add_k(base, 40 + (int) i, 2 + i);
     }
   _sorted_turns();
   ck_assert_ptr_null(victim);
   // Another one, told of by a batch that says no more than its child event
   _sorted_add_k(base, 20, 2 + added);
   _sorted_turns();

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_uint_eq(errors, 0);
   ck_assert_uint_eq(efl_model_children_count_get(top), 2 + added);
   ck_assert_uint_eq(efl_composite_model_index_get(before.kids[0]), 0);
   ck_assert_uint_eq(efl_composite_model_index_get(before.kids[1]), 2);

   _pending_slice_unref(&before);
   efl_unref(top);
   efl_unref(sorted);
   efl_unref(base);
}

EFL_START_TEST(efl_test_sorted_model_added_row_removed_under_a_composite)
{
   _added_row_removed_under_a_composite(1);
}
EFL_END_TEST

EFL_START_TEST(efl_test_sorted_model_burst_row_removed_under_a_composite)
{
   _added_row_removed_under_a_composite(2);
}
EFL_END_TEST

static void
_clear_on_batch(void *data EINA_UNUSED, const Efl_Event *event)
{
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;

   if (!step->moved.len) return;
   efl_sortable_model_sort_keys_clear(event->object);
   efl_sortable_model_sort_update(event->object);
}

// Keys cleared from the handler of a reorder are cleared after it
EFL_START_TEST(efl_test_sorted_model_keys_cleared_from_a_batch)
{
   Sorted_Resorted heard;
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i;

   base = _sorted_ints_base(3);
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base));
   _sorted_rows_get(sorted, 3, "pos", &rows);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _clear_on_batch, NULL);
   _resorted_watch(sorted, &heard);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_FALSE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   _sorted_turns();

   ck_assert_uint_eq(heard.batches, 2);
   _sorted_rows_get(sorted, 3, "pos", &rows);
   for (i = 0; i < 3; i++)
     {
        ck_assert_int_eq(rows.values[i], i);
     }

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* The source of this sorted model is another, whose order changes: it keeps
 * its own, and each row it gave out is still the one the source has. */
EFL_START_TEST(efl_test_sorted_model_follows_source_reorder)
{
   Sorted_Rows rows;
   Eo *base, *inner, *outer;
   unsigned int i, heard = 0;

   base = _sorted_ints_base(5);
   inner = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(inner);
   outer = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, inner),
                       efl_sortable_model_sort_key_append(efl_added, "k",
                                                          EINA_TRUE, EINA_FALSE));
   efl_sortable_model_sort_update(outer);
   _sorted_rows_get(inner, 5, "pos", &rows);
   _sorted_rows_get(outer, 5, "k", &rows);
   efl_event_callback_add(outer, EFL_MODEL_EVENT_CHILDREN_CHANGED, _reorder_heard, &heard);

   // The source turns around: nothing moves here
   efl_sortable_model_sort_keys_clear(inner);
   efl_sortable_model_sort_key_append(inner, "k", EINA_TRUE, EINA_FALSE);
   _sorted_update_wait(inner);
   ck_assert_uint_eq(heard, 0);
   _sorted_rows_get(outer, 5, "k", &rows);
   ck_assert(!rows.failed);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], 50 - (10 * (int) i));
     }

   // And the rows that come and go are still placed from the right ones
   _sorted_add_k(base, 35, 5);
   _sorted_turns();
   _sorted_rows_get(outer, 6, "k", &rows);
   ck_assert(!rows.failed);
   ck_assert_int_eq(rows.values[2], 35);
   ck_assert_int_eq(rows.values[3], 30);
   efl_model_child_del(base, efl_model_child_add(base));
   _sorted_turns();
   _sorted_rows_get(outer, 6, "k", &rows);
   for (i = 1; i < 6; i++)
     {
        ck_assert_int_lt(rows.values[i], rows.values[i - 1]);
     }

   efl_unref(outer);
   efl_unref(inner);
   efl_unref(base);
}
EFL_END_TEST

static void
_sorted_set_k(Eo *row, int k)
{
   Eina_Value v = EINA_VALUE_EMPTY;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   eina_value_set(&v, k);
   efl_model_property_set(row, "k", &v);
   eina_value_flush(&v);
}

/* A key that changed is not looked at before sort_update says so, whatever
 * else comes in between: a row that comes goes where the order the listeners
 * were told of puts it, and the rows they were told of stay where they were. */
EFL_START_TEST(efl_test_sorted_model_changed_key_waits_for_update)
{
   Sorted_Reenter heard = { { { 0 }, { 0 }, 0 }, NULL, NULL, 0, 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[5];

   base = _sorted_reenter_setup(&heard, kids, &sorted);

   /* The 30 becomes a 5, and nothing else is said about it. */
   _sorted_set_k(kids[2], 5);
   _sorted_add_k(base, 25, 5);
   _sorted_turns();

   /* In between the 20 and the 30 it was, and not behind the 20 and the 5. */
   ck_assert_uint_eq(heard.told.len, 1);
   ck_assert(heard.told.what[0] == 'a');
   ck_assert_uint_eq(heard.told.index[0], 2);

   _sorted_rows_get(sorted, 6, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 6);
   ck_assert_int_eq(rows.values[0], 4);
   ck_assert_int_eq(rows.values[1], 3);
   ck_assert_int_eq(rows.values[2], 5);
   ck_assert_int_eq(rows.values[3], 2);

   /* Now it is asked to, and the 5 comes first. */
   _sorted_update_wait(sorted);
   _sorted_rows_get(sorted, 6, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 6);
   ck_assert_int_eq(rows.values[0], 2);
   ck_assert_int_eq(rows.values[1], 4);
   ck_assert_int_eq(rows.values[2], 3);
   ck_assert_int_eq(rows.values[3], 5);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A row that comes in the turn sort_update is called is not forgotten: it is
 * told of where the listeners had room for it, which is what they would
 * have been told had the turn been waited for. */
EFL_START_TEST(efl_test_sorted_model_row_added_then_updated)
{
   Sorted_Reenter heard = { { { 0 }, { 0 }, 0 }, NULL, NULL, 0, 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[5];

   base = _sorted_reenter_setup(&heard, kids, &sorted);

   _sorted_add_k(base, 35, 5);
   efl_sortable_model_sort_update(sorted);
   _sorted_turns();

   ck_assert_uint_eq(heard.told.len, 1);
   ck_assert(heard.told.what[0] == 'a');
   ck_assert_uint_eq(heard.told.index[0], 3);

   _sorted_rows_get(sorted, 6, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 6);
   ck_assert_int_eq(rows.values[2], 2);
   ck_assert_int_eq(rows.values[3], 5);
   ck_assert_int_eq(rows.values[4], 1);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* The model puts itself ahead of every listener, whenever they came: one
 * that asked for the front of the line after the order was in force still
 * hears the index the row is shown at, and only that. */
EFL_START_TEST(efl_test_sorted_model_comes_before_the_first_listener)
{
   Sorted_Told told = { { 0 }, { 0 }, 0 };
   Sorted_Rows rows;
   Eo *base, *sorted;

   base = _sorted_ints_base(5);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);

   efl_event_callback_priority_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED,
                                   EFL_CALLBACK_PRIORITY_BEFORE, _sorted_told_added, &told);

   /* The last of the source's, and the first of the shown ones. */
   _sorted_add_k(base, 1, 5);
   _sorted_turns();

   ck_assert_uint_eq(told.len, 1);
   ck_assert_uint_eq(told.index[0], 0);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A value that is not there, and one that is not a number, belong at the
 * end of the list whichever way it runs, and the rows that have nothing to
 * say are in the order the source has them. */
static Eo *
_sorted_gaps_base(Eina_Bool numbers)
{
   static const int present[] = { 30, 0, 10, 0, 20 };
   Eo *base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(present); i++)
     {
        Eo *row = efl_model_child_add(base);
        Eina_Value v = EINA_VALUE_EMPTY;

        ck_assert(!!row);
        if (numbers)
          {
             eina_value_setup(&v, EINA_VALUE_TYPE_DOUBLE);
             eina_value_set(&v, present[i] ? (double) present[i] : (double) NAN);
             efl_model_property_set(row, "k", &v);
             eina_value_flush(&v);
          }
        else if (present[i])
          {
             _sorted_set_k(row, present[i]);
          }
        eina_value_setup(&v, EINA_VALUE_TYPE_INT);
        eina_value_set(&v, (int) i);
        efl_model_property_set(row, "pos", &v);
        eina_value_flush(&v);
     }

   return base;
}

static void
_sorted_gaps_check(Eina_Bool numbers, Eina_Bool descending, const int *expected)
{
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i;

   base = _sorted_gaps_base(numbers);
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "k",
                                                           descending, EINA_FALSE));
   ck_assert(!!sorted);
   efl_sortable_model_sort_update(sorted);

   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 5);
   for (i = 0; i < 5; i++)
     {
        ck_assert_int_eq(rows.values[i], expected[i]);
     }

   efl_unref(sorted);
   efl_unref(base);
}

EFL_START_TEST(efl_test_sorted_model_missing_values_last)
{
   static const int ascending[] = { 2, 4, 0, 1, 3 };
   static const int descending[] = { 0, 4, 2, 1, 3 };

   _sorted_gaps_check(EINA_FALSE, EINA_FALSE, ascending);
   _sorted_gaps_check(EINA_FALSE, EINA_TRUE, descending);
}
EFL_END_TEST

/* NaN is not less than, greater than or equal to anything, and a sort that
 * is asked to put it somewhere on those terms gives a different answer
 * every time the rows come in another order. It goes last, always. */
EFL_START_TEST(efl_test_sorted_model_nan_last)
{
   static const int ascending[] = { 2, 4, 0, 1, 3 };
   static const int descending[] = { 0, 4, 2, 1, 3 };

   _sorted_gaps_check(EINA_TRUE, EINA_FALSE, ascending);
   _sorted_gaps_check(EINA_TRUE, EINA_TRUE, descending);
}
EFL_END_TEST

/* A source that answers for its key rows with error:EAGAIN until it has
 * them, as a file system model does for what it still has to stat. Sorting
 * what it says so far would put every row where a missing value goes, and
 * nothing would put them right when the values come in: the order is made
 * once they all are. */
static Eina_Bool _eagain_released;
static unsigned int _eagain_k_reads;
static Eo *_eagain_rows[3];

/* Made again for each test, as the counting root is: see there. */
static const Efl_Class *_eagain_row_klass;
static const Efl_Class *_eagain_root_klass;

static void
_eagain_classes_forget(void)
{
   _eagain_row_klass = NULL;
   _eagain_root_klass = NULL;
}

static Eina_Value *
_eagain_row_property_get(const Eo *obj, void *pd EINA_UNUSED, const char *property);

static Eina_Bool
_eagain_row_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops, EFL_OBJECT_OP_FUNC(efl_model_property_get, _eagain_row_property_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class *
_eagain_row_class_get(void)
{
   static const Efl_Class_Description desc = {
      EO_VERSION,
      "Test_Eagain_Row_Model",
      EFL_CLASS_TYPE_REGULAR,
      0,
      _eagain_row_initializer,
      NULL,
      NULL
   };

   if (!_eagain_row_klass)
     _eagain_row_klass = efl_class_new(&desc, EFL_GENERIC_MODEL_CLASS, NULL);
   return _eagain_row_klass;
}

static Eina_Value *
_eagain_row_property_get(const Eo *obj, void *pd EINA_UNUSED, const char *property)
{
   if (eina_streq(property, "k")) _eagain_k_reads++;
   if (!_eagain_released && eina_streq(property, "k"))
     return eina_value_error_new(EAGAIN);
   return efl_model_property_get(efl_super(obj, _eagain_row_class_get()), property);
}

static unsigned int
_eagain_root_count_get(const Eo *obj EINA_UNUSED, void *pd EINA_UNUSED)
{
   return EINA_C_ARRAY_LENGTH(_eagain_rows);
}

static Eina_Future *
_eagain_root_slice_get(Eo *obj, void *pd EINA_UNUSED, unsigned int start, unsigned int count)
{
   Eina_Value v = EINA_VALUE_EMPTY;
   unsigned int i;

   eina_value_array_setup(&v, EINA_VALUE_TYPE_OBJECT, count);
   for (i = start; i < start + count; i++)
     {
        eina_value_array_append(&v, _eagain_rows[i]);
     }
   return efl_loop_future_resolved(obj, v);
}

static Eina_Bool
_eagain_root_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
                  EFL_OBJECT_OP_FUNC(efl_model_children_count_get, _eagain_root_count_get),
                  EFL_OBJECT_OP_FUNC(efl_model_children_slice_get, _eagain_root_slice_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class *
_eagain_root_class_get(void)
{
   static const Efl_Class_Description desc = {
      EO_VERSION,
      "Test_Eagain_Root_Model",
      EFL_CLASS_TYPE_REGULAR,
      0,
      _eagain_root_initializer,
      NULL,
      NULL
   };

   if (!_eagain_root_klass)
     _eagain_root_klass = efl_class_new(&desc, EFL_GENERIC_MODEL_CLASS, NULL);
   return _eagain_root_klass;
}

/* Three rows that do not know their key yet, and a root that has them. */
static Eo *
_eagain_root_make(void)
{
   static const int k[] = { 30, 10, 20 };
   Eo *root;
   unsigned int i;

   _eagain_released = EINA_FALSE;
   _eagain_k_reads = 0;
   root = efl_add_ref(_eagain_root_class_get(), efl_main_loop_get());
   for (i = 0; i < EINA_C_ARRAY_LENGTH(_eagain_rows); i++)
     {
        Eina_Value v = EINA_VALUE_EMPTY;

        _eagain_rows[i] = efl_add_ref(_eagain_row_class_get(), root);
        _sorted_set_k(_eagain_rows[i], k[i]);
        eina_value_setup(&v, EINA_VALUE_TYPE_INT);
        eina_value_set(&v, (int) i);
        efl_model_property_set(_eagain_rows[i], "pos", &v);
        eina_value_flush(&v);
     }

   return root;
}

/* The rows know their key from now on, and say so. */
static void
_eagain_rows_release(void)
{
   unsigned int i;

   _eagain_released = EINA_TRUE;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(_eagain_rows); i++)
     {
        efl_model_properties_changed(_eagain_rows[i], "k");
     }
}

static void
_eagain_rows_unref(void)
{
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(_eagain_rows); i++)
     {
        efl_unref(_eagain_rows[i]);
     }
}

static Eina_Value
_sorted_rows_quiet_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Sorted_Rows *rows = data;
   unsigned int i, len;
   Eo *child;

   if (eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY)
     {
        rows->failed = EINA_TRUE;
        return v;
     }

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p = efl_model_property_get(child, rows->property);

        fail_if(!eina_value_int_convert(p, &rows->values[i]));
        eina_value_free(p);
     }
   rows->len = len;

   return v;
}

EFL_START_TEST(efl_test_sorted_model_waits_for_keys)
{
   Sorted_Rows rows;
   Eo *root, *sorted;

   root = _eagain_root_make();
   sorted = _sorted_ascending_k(root);
   efl_sortable_model_sort_update(sorted);

   memset(&rows, 0, sizeof (rows));
   rows.property = "pos";
   eina_future_then(efl_model_children_slice_get(sorted, 0, 3),
                    _sorted_rows_quiet_then, &rows, NULL);
   _sorted_turns();

   /* No key is known yet: there is nothing to order by, and no answer. */
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 0);

   _eagain_rows_release();
   _sorted_turns();

   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 3);
   ck_assert_int_eq(rows.values[0], 1);
   ck_assert_int_eq(rows.values[1], 2);
   ck_assert_int_eq(rows.values[2], 0);

   _eagain_rows_unref();
   efl_unref(sorted);
   efl_unref(root);
}
EFL_END_TEST

/* A source asked for its children that is asked twice before it answers
 * is asked once: the second request waits for the order the first makes.
 * _counted_slices is how many slices of more than one child it was asked
 * for, _counted_singles how many of one. */
static unsigned int _counted_slices;
static unsigned int _counted_singles;

static Eina_Future *
_counting_root_slice_get(Eo *obj, void *pd EINA_UNUSED, unsigned int start, unsigned int count)
{
   if (count > 1) _counted_slices++;
   else _counted_singles++;
   return efl_model_children_slice_get(efl_super(obj, efl_class_get(obj)), start, count);
}

static Eina_Bool
_counting_root_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops, EFL_OBJECT_OP_FUNC(efl_model_children_slice_get, _counting_root_slice_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

/* The classes do not outlive the test that runs them when the tests do not
 * run in a process of their own, so this one is made again for each. */
static const Efl_Class *_counting_root_klass;

static void
_counting_root_class_forget(void)
{
   _counting_root_klass = NULL;
}

static const Efl_Class *
_counting_root_class_get(void)
{
   static const Efl_Class_Description desc = {
      EO_VERSION,
      "Test_Counting_Root_Model",
      EFL_CLASS_TYPE_REGULAR,
      0,
      _counting_root_initializer,
      NULL,
      NULL
   };

   if (!_counting_root_klass)
     _counting_root_klass = efl_class_new(&desc, EFL_GENERIC_MODEL_CLASS, NULL);
   return _counting_root_klass;
}

EFL_START_TEST(efl_test_sorted_model_requests_share_a_build)
{
   Sorted_Rows first, second;
   Eo *base, *sorted;
   unsigned int i;

   base = efl_add_ref(_counting_root_class_get(), efl_main_loop_get());
   for (i = 0; i < 5; i++)
     {
        Eina_Value v = EINA_VALUE_EMPTY;

        eina_value_setup(&v, EINA_VALUE_TYPE_INT);
        eina_value_set(&v, (int) (50 - (i * 10)));
        _sorted_row_add(base, "k", &v, i);
        eina_value_flush(&v);
     }
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _counted_slices = 0;

   memset(&first, 0, sizeof (first));
   memset(&second, 0, sizeof (second));
   first.property = "pos";
   second.property = "pos";
   eina_future_then(efl_model_children_slice_get(sorted, 0, 5),
                    _sorted_rows_quiet_then, &first, NULL);
   eina_future_then(efl_model_children_slice_get(sorted, 1, 3),
                    _sorted_rows_quiet_then, &second, NULL);
   _sorted_turns();

   ck_assert(!first.failed);
   ck_assert(!second.failed);
   ck_assert_uint_eq(first.len, 5);
   ck_assert_int_eq(first.values[0], 4);
   ck_assert_int_eq(first.values[4], 0);
   ck_assert_uint_eq(second.len, 3);
   ck_assert_int_eq(second.values[0], 3);
   ck_assert_int_eq(second.values[2], 1);
   ck_assert_uint_eq(_counted_slices, 1);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static void
_sorted_row_k_set(Eo *row, int k)
{
   Eina_Value v = eina_value_int_init(k);

   efl_model_property_set(row, "k", &v);
   eina_value_flush(&v);
}

/* A row that comes or goes after the order was worked out is put in it, or
 * taken out, with what is already known: the source is not asked for the
 * other children again. Only the request that makes the order fetches them
 * all, which the source sees as a request for more than one child. */
EFL_START_TEST(efl_test_sorted_model_row_comes_and_goes_without_fetching)
{
   Sorted_Rows rows;
   Eo *base, *sorted, *kids[5];
   unsigned int i;

   base = efl_add_ref(_counting_root_class_get(), efl_main_loop_get());
   for (i = 0; i < 5; i++)
     {
        Eina_Value v = eina_value_int_init((int) (50 - (i * 10)));

        kids[i] = _sorted_row_add(base, "k", &v, i);
        eina_value_flush(&v);
     }
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _counted_slices = 0;

   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert_uint_eq(rows.len, 5);
   ck_assert_uint_eq(_counted_slices, 1);

   _sorted_add_k(base, 25, 5);
   _sorted_turns();
   _sorted_rows_get(sorted, 6, "pos", &rows);
   ck_assert_uint_eq(rows.len, 6);
   ck_assert_int_eq(rows.values[0], 4);
   ck_assert_int_eq(rows.values[1], 3);
   ck_assert_int_eq(rows.values[2], 5);
   ck_assert_int_eq(rows.values[3], 2);
   ck_assert_int_eq(rows.values[5], 0);
   ck_assert_uint_eq(_counted_slices, 1);

   efl_model_child_del(base, kids[3]);
   _sorted_rows_get(sorted, 5, "pos", &rows);
   ck_assert_uint_eq(rows.len, 5);
   ck_assert_int_eq(rows.values[0], 4);
   ck_assert_int_eq(rows.values[1], 5);
   ck_assert_int_eq(rows.values[2], 2);
   ck_assert_uint_eq(_counted_slices, 1);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static void
_sorted_told_index(void *data, const Efl_Event *ev)
{
   unsigned int *told = data;
   Efl_Model_Property_Event *pe = ev->info;
   const char *property;
   Eina_Array_Iterator it;
   unsigned int i;

   EINA_ARRAY_ITER_NEXT(pe->changed_properties, i, property, it)
     {
        if (eina_streq(property, "child.index")) (*told)++;
     }
}

/* The children that were handed out follow the rows that come and go in
 * front of them without being asked for again: where each says it is, and
 * what it is told, is where the order has it. */
EFL_START_TEST(efl_test_sorted_model_held_rows_follow_rows_that_come_and_go)
{
   Sorted_Held held = { 0 };
   Sorted_Rows rows;
   unsigned int told[4] = { 0 }, before[4];
   Eo *base, *sorted, *source[4];
   unsigned int i;

   /* 50, 40, 30 and 20 at the source: 20 is shown first. */
   base = _sorted_ints_base_rows(4, source);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);

   _sorted_held_get(sorted, 4, &held);
   ck_assert_uint_eq(held.len, 4);
   for (i = 0; i < 4; i++)
     {
        efl_event_callback_add(held.kids[i], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                               _sorted_told_index, &told[i]);
        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), i);
     }

   /* In front of all of them: each is one further, and was told. */
   _sorted_add_k(base, 15, 4);
   _sorted_turns();
   for (i = 0; i < 4; i++)
     {
        Eina_Value *p = efl_model_property_get(held.kids[i], "child.index");
        unsigned int shown = 0xFFFFFFFF;

        ck_assert_uint_eq(efl_composite_model_index_get(held.kids[i]), i + 1);
        ck_assert(eina_value_uint_convert(p, &shown));
        ck_assert_uint_eq(shown, i + 1);
        eina_value_free(p);
        ck_assert_uint_gt(told[i], 0);
        before[i] = told[i];
     }

   /* The 30 goes. The 40 and the 50 are in front of it at the source, which
      does not tell them, and are one closer in the order: they are told
      once the children are asked for. */
   efl_model_child_del(base, source[2]);
   ck_assert_uint_eq(efl_composite_model_index_get(held.kids[1]), 0xFFFFFFFF);
   ck_assert_uint_eq(efl_composite_model_index_get(held.kids[0]), 1);
   ck_assert_uint_eq(efl_composite_model_index_get(held.kids[2]), 2);
   ck_assert_uint_eq(efl_composite_model_index_get(held.kids[3]), 3);
   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert_uint_eq(rows.len, 4);
   ck_assert_uint_gt(told[2], before[2]);
   ck_assert_uint_gt(told[3], before[3]);

   _sorted_held_release(&held);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* What comes and goes in a long run, put where the keys say each time: the
 * order is the one a sort of what is there gives, and the index every row
 * says it is shown at is the place it has in it. */
EFL_START_TEST(efl_test_sorted_model_many_rows_come_and_go)
{
   Sorted_Rows rows;
   Eo *base, *sorted, *source[32] = { NULL };
   int k[32] = { 0 };
   int expected[32];
   unsigned int alive, next = 0, seed = 12345, i, j, step;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);

   for (i = 0; i < 8; i++)
     {
        Eina_Value v = eina_value_int_init((int) ((i * 37) % 101));

        k[next] = (int) ((i * 37) % 101);
        source[next] = _sorted_row_add(base, "k", &v, (int) next);
        eina_value_flush(&v);
        next++;
     }
   _sorted_rows_get(sorted, 8, "pos", &rows);
   ck_assert_uint_eq(rows.len, 8);

   for (step = 0; step < 24; step++)
     {
        seed = (seed * 1103515245U) + 12345U;
        if ((next < 32) && ((seed >> 16) & 1))
          {
             Eina_Value v;

             /* The values differ from every other: 1 to 100 are taken. */
             k[next] = 200 + (int) ((seed >> 8) % 700);
             for (i = 0; i < next; i++)
               {
                  if (source[i] && (k[i] == k[next])) k[next]++;
               }
             v = eina_value_int_init(k[next]);
             source[next] = _sorted_row_add(base, "k", &v, (int) next);
             eina_value_flush(&v);
             next++;
          }
        else
          {
             unsigned int pick = (seed >> 12) % next;

             for (i = 0; (i < next) && !source[pick]; i++)
               {
                  pick = (pick + 1) % next;
               }
             if (!source[pick]) continue;
             efl_model_child_del(base, source[pick]);
             source[pick] = NULL;
          }
        _sorted_turns();

        alive = 0;
        for (i = 0; i < next; i++)
          {
             if (source[i]) alive++;
          }
        if (!alive) break;

        /* What a sort of what is there says: by key, and the position of
           the row is the one it was given when it was added. */
        j = 0;
        for (i = 0; i < next; i++)
          {
             if (source[i]) expected[j++] = (int) i;
          }
        for (i = 0; i < alive; i++)
          {
             for (j = i + 1; j < alive; j++)
               {
                  if (k[expected[j]] < k[expected[i]])
                    {
                       int t = expected[i];

                       expected[i] = expected[j];
                       expected[j] = t;
                    }
               }
          }

        _sorted_rows_get(sorted, alive, "pos", &rows);
        ck_assert(!rows.failed);
        ck_assert_uint_eq(rows.len, alive);
        for (i = 0; i < alive; i++)
          {
             ck_assert_int_eq(rows.values[i], expected[i]);
          }
     }

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Sorted_Announced Sorted_Announced;
struct _Sorted_Announced
{
   unsigned int heard;
   unsigned int index;
};

static void
_sorted_announced_cb(void *data, const Efl_Event *ev)
{
   Sorted_Announced *announced = data;
   Efl_Model_Children_Event *ce = ev->info;

   announced->heard++;
   announced->index = ce->index;
}

/* A row that comes with a value that is not known yet is told of when the
 * value is, at the index it has then, and not before. The other children are
 * not fetched for it either way. */
EFL_START_TEST(efl_test_sorted_model_added_row_waits_for_its_key)
{
   Sorted_Announced announced = { 0, 0 };
   Sorted_Rows rows;
   Eo *base, *sorted, *added;
   Eina_Value v = eina_value_error_init(EAGAIN);

   base = efl_add_ref(_counting_root_class_get(), efl_main_loop_get());
   _sorted_add_k(base, 30, 0);
   _sorted_add_k(base, 10, 1);
   _sorted_add_k(base, 20, 2);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_announced_cb, &announced);

   _sorted_rows_get(sorted, 3, "pos", &rows);
   ck_assert_uint_eq(rows.len, 3);
   _counted_slices = 0;

   added = _sorted_row_add(base, "k", &v, 3);
   eina_value_flush(&v);
   _sorted_turns();
   ck_assert_uint_eq(announced.heard, 0);

   _sorted_row_k_set(added, 25);
   _sorted_turns();
   ck_assert_uint_eq(announced.heard, 1);
   ck_assert_uint_eq(announced.index, 2);
   ck_assert_uint_eq(_counted_slices, 0);

   _sorted_rows_get(sorted, 4, "pos", &rows);
   ck_assert_uint_eq(rows.len, 4);
   ck_assert_int_eq(rows.values[0], 1);
   ck_assert_int_eq(rows.values[1], 2);
   ck_assert_int_eq(rows.values[2], 3);
   ck_assert_int_eq(rows.values[3], 0);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A key that a row does not know yet, until the test says it. The model
 * waits for it without a limit, and the wait ends when the value arrives,
 * when the keys or the children it was made for change, or when the caller
 * or the model goes away. */
typedef struct _Sorted_Outcome Sorted_Outcome;
struct _Sorted_Outcome
{
   int          pos[SORTED_ROWS_MAX];
   unsigned int len;
   Eina_Error   error;
   Eina_Bool    settled;
};

static Eina_Value
_sorted_outcome_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Sorted_Outcome *out = data;
   unsigned int i, len;
   Eo *child;

   out->settled = EINA_TRUE;
   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR)
     {
        eina_value_get(&v, &out->error);
        return v;
     }

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p = efl_model_property_get(child, "pos");

        fail_if(!eina_value_int_convert(p, &out->pos[i]));
        eina_value_free(p);
     }
   out->len = len;

   return v;
}

static Eina_Future *
_sorted_ask(Eo *model, unsigned int start, unsigned int count, Sorted_Outcome *out)
{
   memset(out, 0, sizeof (*out));
   return eina_future_then(efl_model_children_slice_get(model, start, count),
                           _sorted_outcome_then, out, NULL);
}

/* Three rows, ordered by "k" they are pos 2, then 0, with pos 1 in the
 * middle of the wait for its value. */
static Eo *
_sorted_pending_base(Eo **rows)
{
   static const int k[] = { 30, 0, 10 };
   Eo *base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(k); i++)
     {
        Eina_Value v = (i == 1) ? eina_value_error_init(EAGAIN) : eina_value_int_init(k[i]);

        rows[i] = _sorted_row_add(base, "k", &v, i);
        eina_value_flush(&v);
     }

   return base;
}

/* The model going away takes the wait with it: the request is told it is
 * cancelled, and nothing is read from the rows when the values that were
 * waited for turn up, nor while the model is being invalidated, which is
 * when the cancelled wait is settled: it finds the request over. */
EFL_START_TEST(efl_test_sorted_model_deleted_while_waiting_for_keys)
{
   Sorted_Outcome out;
   Eo *root, *sorted;
   unsigned int reads;

   root = _eagain_root_make();
   sorted = _sorted_ascending_k(root);
   efl_sortable_model_sort_update(sorted);

   _sorted_ask(sorted, 0, 3, &out);
   _sorted_turns();
   ck_assert(!out.settled);
   ck_assert_uint_gt(_eagain_k_reads, 0);

   reads = _eagain_k_reads;
   efl_del(sorted);
   ck_assert_uint_eq(_eagain_k_reads, reads);
   _sorted_turns();
   ck_assert(out.settled);
   ck_assert_uint_eq(out.error, ECANCELED);

   _eagain_rows_release();
   _sorted_turns();
   ck_assert_uint_eq(_eagain_k_reads, reads);

   _eagain_rows_unref();
   efl_unref(sorted);
   efl_unref(root);
}
EFL_END_TEST

/* A row that leaves while its value is waited for is not waited for any
 * more: what asked for the children before it left is answered with the ones
 * that are there, and so is what asks after. */
EFL_START_TEST(efl_test_sorted_model_waiting_row_removed)
{
   Sorted_Outcome open, joined, later;
   Eo *rows[3], *base, *sorted;

   base = _sorted_pending_base(rows);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);

   _sorted_ask(sorted, 0, 2, &open);
   _sorted_ask(sorted, 0, 2, &joined);
   _sorted_turns();
   ck_assert(!open.settled);
   ck_assert(!joined.settled);

   efl_model_child_del(base, rows[1]);
   _sorted_turns();
   ck_assert(open.settled);
   ck_assert_uint_eq(open.error, 0);
   ck_assert_uint_eq(open.len, 2);
   ck_assert_int_eq(open.pos[0], 2);
   ck_assert_int_eq(open.pos[1], 0);
   ck_assert(joined.settled);
   ck_assert_uint_eq(joined.len, 2);
   ck_assert_int_eq(joined.pos[0], 2);

   _sorted_ask(sorted, 0, 2, &later);
   _sorted_turns();
   ck_assert(later.settled);
   ck_assert_uint_eq(later.error, 0);
   ck_assert_uint_eq(later.len, 2);
   ck_assert_int_eq(later.pos[0], 2);
   ck_assert_int_eq(later.pos[1], 0);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* A row that comes while a value is waited for is in the order that is
 * made once it is known, and the wait goes on for that value. */
EFL_START_TEST(efl_test_sorted_model_waiting_row_added)
{
   Sorted_Outcome open;
   Eo *rows[3], *base, *sorted;

   base = _sorted_pending_base(rows);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);

   _sorted_ask(sorted, 0, 3, &open);
   _sorted_turns();
   ck_assert(!open.settled);

   _sorted_add_k(base, 5, 3);
   _sorted_turns();
   ck_assert(!open.settled);

   _sorted_row_k_set(rows[1], 20);
   _sorted_turns();
   ck_assert(open.settled);
   ck_assert_uint_eq(open.error, 0);
   ck_assert_uint_eq(open.len, 3);
   ck_assert_int_eq(open.pos[0], 3);
   ck_assert_int_eq(open.pos[1], 2);
   ck_assert_int_eq(open.pos[2], 1);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* The keys that are waited for are the ones of the last sort_update: with
 * other keys, the value that never comes is not asked for. */
EFL_START_TEST(efl_test_sorted_model_waiting_keys_replaced)
{
   Sorted_Outcome open, later;
   Eo *rows[3], *base, *sorted;

   base = _sorted_pending_base(rows);
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);

   _sorted_ask(sorted, 0, 3, &open);
   _sorted_turns();
   ck_assert(!open.settled);

   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "pos", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   _sorted_ask(sorted, 0, 3, &later);
   _sorted_turns();

   ck_assert(open.settled);
   ck_assert_uint_eq(open.error, 0);
   ck_assert_uint_eq(open.len, 3);
   ck_assert_int_eq(open.pos[0], 2);
   ck_assert_int_eq(open.pos[2], 0);
   ck_assert(later.settled);
   ck_assert_uint_eq(later.error, 0);
   ck_assert_uint_eq(later.len, 3);
   ck_assert_int_eq(later.pos[0], 2);
   ck_assert_int_eq(later.pos[2], 0);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* What a wrapper made for the caller does is not a reason to keep it: the
 * caller letting go of it is the end of it, and of the request that waited
 * for a value. */
EFL_START_TEST(efl_test_sorted_model_wrapper_released_while_waiting)
{
   Sorted_Outcome out;
   Eo *rows[3], *base, *sorted, *weak = NULL;

   base = _sorted_pending_base(rows);
   sorted = efl_sorted_model_wrap(efl_main_loop_get(), base);
   ck_assert(!!sorted);
   efl_sortable_model_sort_key_append(sorted, "k", EINA_FALSE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);

   _sorted_ask(sorted, 0, 3, &out);
   _sorted_turns();
   ck_assert(!out.settled);

   efl_wref_add(sorted, &weak);
   efl_unref(sorted);
   _sorted_turns();
   ck_assert_ptr_eq(weak, NULL);
   ck_assert(out.settled);
   ck_assert_uint_eq(out.error, ECANCELED);

   efl_unref(base);
}
EFL_END_TEST

/* A caller that gives up on its request does not leave the model waiting
 * for it: nothing is read for it once it is gone, and the next one builds
 * the order as if the first never was. */
EFL_START_TEST(efl_test_sorted_model_waiting_request_cancelled)
{
   Sorted_Outcome out;
   Sorted_Rows rows_got;
   Eina_Future *f;
   Eo *root, *sorted;
   unsigned int reads;

   root = _eagain_root_make();
   sorted = _sorted_ascending_k(root);
   efl_sortable_model_sort_update(sorted);

   f = _sorted_ask(sorted, 0, 3, &out);
   _sorted_turns();
   ck_assert(!out.settled);
   ck_assert_uint_gt(_eagain_k_reads, 0);

   reads = _eagain_k_reads;
   eina_future_cancel(f);
   ck_assert(out.settled);
   ck_assert_uint_eq(out.error, ECANCELED);
   _sorted_turns();
   ck_assert_uint_eq(_eagain_k_reads, reads);

   /* The rows say their key is there, and the properties that were asked to
      be waited for look it up once each; the request that was given up is
      not one more reader. */
   _eagain_rows_release();
   _sorted_turns();
   ck_assert_uint_le(_eagain_k_reads - reads, EINA_C_ARRAY_LENGTH(_eagain_rows));

   _sorted_rows_get(sorted, 3, "pos", &rows_got);
   ck_assert(!rows_got.failed);
   ck_assert_uint_eq(rows_got.len, 3);
   ck_assert_int_eq(rows_got.values[0], 1);
   ck_assert_int_eq(rows_got.values[1], 2);
   ck_assert_int_eq(rows_got.values[2], 0);

   _eagain_rows_unref();
   efl_unref(sorted);
   efl_unref(root);
}
EFL_END_TEST

static void
_sorted_event_child_drop(void *data EINA_UNUSED, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;

   ev->child = NULL;
}

/* The child of child,added is optional, and Efl.Io.Model leaves it out: the
 * row is still put where its key says, announced there, and the source is
 * asked for that one child, once for each row added that did not name it:
 * what a row that named its child costs is what the others cost less one. */
EFL_START_TEST(efl_test_sorted_model_child_added_without_child)
{
   Sorted_Events heard = { 0 };
   Sorted_Rows rows;
   Eo *base, *sorted;
   unsigned int i, named;

   base = efl_add_ref(_counting_root_class_get(), efl_main_loop_get());
   for (i = 0; i < 4; i++)
     {
        Eina_Value v = eina_value_int_init((int) (50 - (i * 10)));

        _sorted_row_add(base, "k", &v, i);
        eina_value_flush(&v);
     }
   sorted = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(sorted);
   _sorted_rows_get(sorted, 4, "k", &rows);
   ck_assert(!rows.failed);
   ck_assert_int_eq(rows.values[0], 20);
   _counted_slices = 0;
   _counted_singles = 0;

   /* A row that names its child: the request that drives the placement
      asks for a row of its own, and that is all there is. */
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILD_ADDED, _sorted_event_added, &heard);
   _sorted_add_k(base, 45, 4);
   _sorted_turns();
   ck_assert_uint_eq(heard.added_heard, 1);
   ck_assert_uint_eq(heard.added_index, 3);
   named = _counted_singles;
   ck_assert_uint_eq(named, 1);

   efl_event_callback_priority_add(base, EFL_MODEL_EVENT_CHILD_ADDED,
                                   EFL_CALLBACK_PRIORITY_BEFORE,
                                   _sorted_event_child_drop, NULL);
   _sorted_add_k(base, 0, 5);
   _sorted_turns();
   ck_assert_uint_eq(heard.added_heard, 2);
   ck_assert_uint_eq(heard.added_index, 0);
   ck_assert_uint_eq(_counted_singles, (2 * named) + 1);

   _sorted_add_k(base, 35, 6);
   _sorted_turns();
   ck_assert_uint_eq(heard.added_heard, 3);
   ck_assert_uint_eq(heard.added_index, 3);
   ck_assert_uint_eq(_counted_singles, (3 * named) + 2);
   ck_assert_uint_eq(_counted_slices, 0);

   _sorted_rows_get(sorted, 7, "k", &rows);
   ck_assert(!rows.failed);
   ck_assert_uint_eq(rows.len, 7);
   ck_assert_int_eq(rows.values[0], 0);
   ck_assert_int_eq(rows.values[1], 20);
   ck_assert_int_eq(rows.values[2], 30);
   ck_assert_int_eq(rows.values[3], 35);
   ck_assert_int_eq(rows.values[4], 40);
   ck_assert_int_eq(rows.values[5], 45);
   ck_assert_int_eq(rows.values[6], 50);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static Eo *_victim_base;
static Eo *_victim_row;

static void
_victim_remove(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   Eo *row = _victim_row;

   _victim_row = NULL;
   if (row) efl_model_child_del(_victim_base, row);
}

/* A model above one that orders its rows hears child,added of the inner
 * model while the new row is not placed yet, and the source indices then
 * reach past the number of rows it has. A row that leaves in that moment is
 * still announced where it is shown. */
EFL_START_TEST(efl_test_sorted_model_row_removed_before_new_one_is_placed)
{
   Sorted_Events heard = { 0 };
   Sorted_Rows rows;
   Eo *base, *inner, *outer, *kids[4];

   base = _sorted_ints_base_rows(4, kids);
   inner = _sorted_ascending_k(base);
   efl_sortable_model_sort_update(inner);
   outer = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, inner),
                       efl_sortable_model_sort_key_append(efl_added, "pos",
                                                          EINA_TRUE, EINA_FALSE));
   efl_sortable_model_sort_update(outer);
   _sorted_rows_get(outer, 4, "pos", &rows);
   ck_assert(!rows.failed);
   ck_assert_int_eq(rows.values[0], 3);
   ck_assert_int_eq(rows.values[3], 0);

   efl_event_callback_add(outer, EFL_MODEL_EVENT_CHILD_REMOVED, _sorted_event_removed, &heard);
   _victim_base = base;
   _victim_row = kids[0];
   efl_event_callback_priority_add(inner, EFL_MODEL_EVENT_CHILD_ADDED,
                                   EFL_CALLBACK_PRIORITY_AFTER, _victim_remove, NULL);
   _sorted_add_k(base, 10, 4);
   _sorted_turns();

   ck_assert_uint_eq(heard.removed_heard, 1);
   ck_assert_uint_eq(heard.removed_index, 3);

   efl_unref(outer);
   efl_unref(inner);
   efl_unref(base);
}
EFL_END_TEST

/* A source that inserts and removes rows anywhere, which Efl.Generic_Model,
 * only appending, cannot. */
static Eina_List *list_rows;

static Eina_Future *
_list_model_slice_get(Eo *obj, void *pd EINA_UNUSED, unsigned int start, unsigned int count)
{
   Eina_Value v = EINA_VALUE_EMPTY;
   unsigned int i;

   eina_value_array_setup(&v, EINA_VALUE_TYPE_OBJECT, 4);
   for (i = start; i < start + count; i++)
     {
        eina_value_array_append(&v, eina_list_nth(list_rows, i));
     }
   return efl_loop_future_resolved(obj, v);
}

static unsigned int
_list_model_count_get(const Eo *obj EINA_UNUSED, void *pd EINA_UNUSED)
{
   return eina_list_count(list_rows);
}

static Eina_Bool
_list_model_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
                  EFL_OBJECT_OP_FUNC(efl_model_children_slice_get, _list_model_slice_get),
                  EFL_OBJECT_OP_FUNC(efl_model_children_count_get, _list_model_count_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description list_model_desc = {
   EO_VERSION, "Test_List_Model", EFL_CLASS_TYPE_REGULAR, 0, _list_model_initializer, NULL, NULL
};

static void
_list_row_insert(Eo *base, unsigned int at, int value, Eina_Bool named)
{
   Efl_Model_Children_Event ev = { 0 };
   Eina_Value v = eina_value_int_init(value);
   Eo *row;

   row = efl_add(EFL_GENERIC_MODEL_CLASS, base);
   efl_model_property_set(row, "value", &v);
   eina_value_flush(&v);

   if (at < eina_list_count(list_rows))
     list_rows = eina_list_prepend_relative_list(list_rows, row,
                                                 eina_list_nth_list(list_rows, at));
   else
     list_rows = eina_list_append(list_rows, row);

   ev.index = at;
   ev.child = named ? row : NULL;
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILD_ADDED, &ev);
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

static void
_list_row_remove(Eo *base, unsigned int at)
{
   Efl_Model_Children_Event ev = { 0 };

   list_rows = eina_list_remove_list(list_rows, eina_list_nth_list(list_rows, at));
   ev.index = at;
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILD_REMOVED, &ev);
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

static Eo *
_list_base_new(const int *values, unsigned int count)
{
   Eo *base;
   unsigned int i;

   eina_list_free(list_rows);
   list_rows = NULL;
   base = efl_add_ref(efl_class_new(&list_model_desc, EFL_GENERIC_MODEL_CLASS, NULL),
                      efl_main_loop_get());
   ck_assert_ptr_ne(base, NULL);
   for (i = 0; i < count; i++)
     {
        _list_row_insert(base, i, values[i], EINA_TRUE);
     }
   return base;
}

static void
_list_base_del(Eo *base)
{
   eina_list_free(list_rows);
   list_rows = NULL;
   efl_unref(base);
}

static int
_value_get(Eo *row)
{
   Eina_Value *p = efl_model_property_get(row, "value");
   int value = -1;

   ck_assert(eina_value_int_convert(p, &value));
   eina_value_free(p);
   return value;
}

static unsigned int
_child_index_property_get(Eo *row)
{
   Eina_Value *p = efl_model_property_get(row, "child.index");
   unsigned int index = 0;

   ck_assert(eina_value_uint_convert(p, &index));
   eina_value_free(p);
   return index;
}

static Eina_Future *
_odd_filter_cb(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child)
{
   return efl_loop_future_resolved(parent, eina_value_bool_init(_value_get(child) & 1));
}

static void
_settle(void)
{
   int i;

   for (i = 0; i < 20; i++)
     {
        ecore_main_loop_iterate();
     }
}

static Eo *
_filter_new(Eo *base, Efl_Filter_Model_Filter_Func cb)
{
   Eo *filter;

   filter = efl_add_ref(EFL_FILTER_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_filter_model_filter_set(efl_added, NULL, cb, NULL));
   ck_assert_ptr_ne(filter, NULL);
   // (the filter counts when asked, and the rows come as the loop runs)
   efl_model_children_count_get(filter);
   return filter;
}

static void
_filter_expect(Eo *filter, const int *values, unsigned int count)
{
   Pending_Slice ps;
   unsigned int i;

   ck_assert_uint_eq(efl_model_children_count_get(filter), count);
   _pending_slice_get(filter, 0, count, &ps);
   _pending_slice_wait(&ps);
   ck_assert_uint_eq(ps.len, count);
   for (i = 0; i < count; i++)
     {
        ck_assert_int_eq(_value_get(ps.kids[i]), values[i]);
        ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[i]), i);
        ck_assert_uint_eq(_child_index_property_get(ps.kids[i]), i);
     }
   _pending_slice_unref(&ps);
}

#define FILTER_EVENTS_MAX 8

typedef struct _Filter_Events Filter_Events;
struct _Filter_Events
{
   Eo *child[FILTER_EVENTS_MAX];
   unsigned int index[FILTER_EVENTS_MAX];
   unsigned int count;
};

static void
_filter_event_cb(void *data, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;
   Filter_Events *seen = data;

   ck_assert_uint_lt(seen->count, FILTER_EVENTS_MAX);
   seen->index[seen->count] = ev->index;
   seen->child[seen->count] = efl_ref(ev->child);
   seen->count++;
}

static void
_filter_events_clear(Filter_Events *seen)
{
   unsigned int i;

   for (i = 0; i < seen->count; i++)
     {
        efl_unref(seen->child[i]);
     }
   seen->count = 0;
}

EFL_START_TEST(efl_test_filter_model_remove_row)
{
   const int values[] = { 10, 11, 12, 13, 14, 15 };
   const int without_13[] = { 11, 15 };
   const int without_11[] = { 15 };
   Filter_Events removed = { 0 };
   Eo *base, *filter;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _odd_filter_cb);
   _settle();
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILD_REMOVED, _filter_event_cb, &removed);

   // 13 is the second of those kept: told at its index in the filter
   _list_row_remove(base, 3);
   ck_assert_uint_eq(removed.count, 1);
   ck_assert_uint_eq(removed.index[0], 1);
   _filter_expect(filter, without_13, EINA_C_ARRAY_LENGTH(without_13));

   // 10 was not kept: nobody is told, and those kept are still found
   _list_row_remove(base, 0);
   ck_assert_uint_eq(removed.count, 1);
   _filter_expect(filter, without_13, EINA_C_ARRAY_LENGTH(without_13));

   _list_row_remove(base, 0);
   ck_assert_uint_eq(removed.count, 2);
   ck_assert_uint_eq(removed.index[1], 0);
   _filter_expect(filter, without_11, EINA_C_ARRAY_LENGTH(without_11));

   _filter_events_clear(&removed);
   efl_unref(filter);
   _list_base_del(base);
}
EFL_END_TEST

EFL_START_TEST(efl_test_filter_model_insert_row)
{
   const int values[] = { 11, 13 };
   const int kept[] = { 9, 11, 13 };
   Eo *base, *filter;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _odd_filter_cb);
   _settle();

   // Rows come in front of those kept, one not kept and one that is
   _list_row_insert(base, 0, 12, EINA_TRUE);
   _settle();
   _filter_expect(filter, values, EINA_C_ARRAY_LENGTH(values));
   _list_row_insert(base, 0, 9, EINA_TRUE);
   _settle();
   _filter_expect(filter, kept, EINA_C_ARRAY_LENGTH(kept));

   efl_unref(filter);
   _list_base_del(base);
}
EFL_END_TEST

EFL_START_TEST(efl_test_filter_model_children_changed)
{
   const int values[] = { 11, 12, 13, 15 };
   const int kept[] = { 9, 11, 15 };
   Children_Seen seen;
   Eo *base, *filter, *top;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _odd_filter_cb);
   top = efl_add_ref(EFL_COMPOSITE_MODEL_CLASS, efl_main_loop_get(),
                     efl_ui_view_model_set(efl_added, filter));
   _children_seen_watch(top, &seen, 0);
   _settle();

   // The first listing is one batch of the three rows kept
   ck_assert_uint_eq(seen.events, 1);
   _children_seen_check(&seen, 0, 0, 0, 3);

   // A row not kept comes and goes: nothing is told
   _list_row_insert(base, 1, 14, EINA_TRUE);
   _settle();
   _list_row_remove(base, 1);
   ck_assert_uint_eq(seen.events, 1);

   // 9 is kept in front of them, then 13 goes, at its index in the filter
   _list_row_insert(base, 0, 9, EINA_TRUE);
   _settle();
   _list_row_remove(base, 3);
   ck_assert_uint_eq(seen.events, 3);
   _children_seen_check(&seen, 1, 0, 0, 1);
   _children_seen_check(&seen, 2, 2, 1, 0);
   _filter_expect(filter, kept, EINA_C_ARRAY_LENGTH(kept));

   efl_unref(top);
   efl_unref(filter);
   _list_base_del(base);
}
EFL_END_TEST

/* A source that raises children,changed itself: what is heard is the batch in
 * the indices of the filter, once. */
EFL_START_TEST(efl_test_filter_model_source_batch)
{
   const int values[] = { 12, 11, 13 };
   Children_Seen seen;
   Eo *base, *filter, *rows[3];
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < EINA_C_ARRAY_LENGTH(values); i++)
     {
        Eina_Value v = eina_value_int_init(values[i]);

        rows[i] = efl_model_child_add(base);
        efl_model_property_set(rows[i], "value", &v);
     }
   filter = _filter_new(base, _odd_filter_cb);
   _children_seen_watch(filter, &seen, 0);
   _settle();

   // 13 is the second of those kept
   efl_model_child_del(base, rows[2]);
   ck_assert_uint_eq(seen.events, 2);
   _children_seen_check(&seen, 0, 0, 0, 2);
   _children_seen_check(&seen, 1, 1, 1, 0);
   efl_model_child_del(base, rows[0]);
   ck_assert_uint_eq(seen.events, 2);

   efl_unref(filter);
   efl_unref(base);
}
EFL_END_TEST

static void
_events_count_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   unsigned int *count = data;

   (*count)++;
}

// Another listener of the source, which the filter must not cut off
EFL_START_TEST(efl_test_filter_model_source_listeners)
{
   unsigned int batches = 0, counts = 0;
   Eo *base, *filter, *row;

   base = _list_base_new(NULL, 0);
   row = efl_model_child_add(base);
   filter = _filter_new(base, _odd_filter_cb);
   _settle();

   efl_event_callback_add(base, EFL_MODEL_EVENT_CHILDREN_CHANGED, _events_count_cb, &batches);
   efl_event_callback_add(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _events_count_cb, &counts);
   efl_model_child_del(base, row);
   efl_model_child_add(base);
   _settle();

   ck_assert_uint_eq(batches, 2);
   ck_assert_uint_eq(counts, 2);

   efl_unref(filter);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Count_Seen Count_Seen;
struct _Count_Seen
{
   const Children_Seen *children;
   unsigned int batches; // heard when the last count event was
   unsigned int events;
};

/* A count event tells of the batch that came before it, and of its count. */
static void
_count_after_batch_cb(void *data, const Efl_Event *event)
{
   Count_Seen *seen = data;

   ck_assert_uint_gt(seen->children->events, seen->batches);
   seen->batches = seen->children->events;
   seen->events++;
   ck_assert_uint_eq(efl_model_children_count_get(event->object), seen->children->count);
}

typedef struct _Row_Removal Row_Removal;
struct _Row_Removal
{
   Eo *base, *row;
};

static Eina_Future *
_all_filter_cb(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child EINA_UNUSED)
{
   return efl_loop_future_resolved(parent, eina_value_bool_init(EINA_TRUE));
}

static void
_row_remove_once_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   Row_Removal *removal = data;
   Eo *row = removal->row;

   if (!row) return;
   removal->row = NULL;
   efl_model_child_del(removal->base, row);
}

// A row removed while the filter tells of another: the next batch, and both
// listeners and count read what the batch they have describes
EFL_START_TEST(efl_test_filter_model_nested_batch)
{
   Children_Seen seen;
   Count_Seen counted = { &seen, 0, 0 };
   Row_Removal removal;
   Eo *base, *filter, *row;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   row = efl_model_child_add(base);
   filter = _filter_new(base, _all_filter_cb);
   _settle();
   ck_assert_uint_eq(efl_model_children_count_get(filter), 1);

   removal.base = base;
   removal.row = row;
   efl_event_callback_priority_add(filter, EFL_MODEL_EVENT_CHILDREN_CHANGED,
                                   EFL_CALLBACK_PRIORITY_BEFORE,
                                   _row_remove_once_cb, &removal);
   _children_seen_watch(filter, &seen, 1);
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _count_after_batch_cb, &counted);

   efl_model_child_add(base);
   _settle();

   ck_assert_uint_eq(seen.events, 2);
   _children_seen_check(&seen, 0, 1, 0, 1);
   _children_seen_check(&seen, 1, 0, 1, 0);
   ck_assert_uint_eq(counted.events, 2);
   ck_assert_uint_eq(efl_model_children_count_get(filter), 1);

   efl_unref(filter);
   efl_unref(base);
}
EFL_END_TEST

// The same for a sorted model, which raises its batches from the loop
EFL_START_TEST(efl_test_sorted_model_nested_batch)
{
   Children_Seen seen;
   Count_Seen counted = { &seen, 0, 0 };
   Row_Removal removal;
   Eo *base, *sorted, *row;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   row = efl_model_child_add(base);
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "value", EINA_FALSE, EINA_FALSE));
   efl_sortable_model_sort_update(sorted);
   efl_future_then(sorted, efl_model_children_slice_get(sorted, 0, 1));
   _settle();

   removal.base = base;
   removal.row = row;
   efl_event_callback_priority_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED,
                                   EFL_CALLBACK_PRIORITY_BEFORE,
                                   _row_remove_once_cb, &removal);
   _children_seen_watch(sorted, &seen, 1);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _count_after_batch_cb, &counted);

   efl_model_child_add(base);
   // Not told of before it has its place
   ck_assert_uint_eq(efl_model_children_count_get(sorted), 1);
   _settle();

   ck_assert_uint_eq(seen.events, 2);
   _children_seen_check(&seen, 0, 1, 0, 1);
   _children_seen_check(&seen, 1, 0, 1, 0);
   ck_assert_uint_eq(counted.events, 2);
   ck_assert_uint_eq(efl_model_children_count_get(sorted), 1);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static Eina_Value
_sorted_dropped_then(void *data EINA_UNUSED, const Eina_Value v,
                     const Eina_Future *dead EINA_UNUSED)
{
   return v;
}

static Eina_Future *
_none_filter_cb(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child EINA_UNUSED)
{
   return efl_loop_future_resolved(parent, eina_value_bool_init(EINA_FALSE));
}

// A view waits for the count of a listing, even one the filter keeps nothing of
EFL_START_TEST(efl_test_filter_model_count_known)
{
   unsigned int listed = 0, filled = 0, i;
   Eo *base, *filter;

   // Rows the source has when the filter starts to count
   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; i++)
     {
        ck_assert(!!efl_model_child_add(base));
     }
   filter = _filter_new(base, _none_filter_cb);
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _events_count_cb, &listed);
   _settle();
   ck_assert_uint_eq(listed, 1);
   // Known already: another row not kept is not news
   ck_assert(!!efl_model_child_add(base));
   _settle();
   ck_assert_uint_eq(listed, 1);
   efl_unref(filter);
   efl_unref(base);

   // Rows that come to a filter that counts already
   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   filter = _filter_new(base, _none_filter_cb);
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _events_count_cb, &filled);
   for (i = 0; i < 3; i++)
     {
        ck_assert(!!efl_model_child_add(base));
     }
   ck_assert_uint_eq(filled, 0);
   _settle();
   ck_assert_uint_eq(filled, 1);
   ck_assert_uint_eq(efl_model_children_count_get(filter), 0);
   efl_unref(filter);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Nested_Slice Nested_Slice;
struct _Nested_Slice
{
   unsigned int events, asked, answered, removed_heard;
};

static Eina_Value
_nested_slice_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Nested_Slice *seen = data;

   ck_assert_ptr_eq(eina_value_type_get(&v), EINA_VALUE_TYPE_ARRAY);
   seen->answered += eina_value_array_count(&v);
   return v;
}

static void
_nested_removed_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   Nested_Slice *seen = data;

   // Heard with the batch it goes with, not in the middle of the one before
   ck_assert_uint_eq(seen->events, 1);
   seen->removed_heard++;
}

static void
_nested_slice_cb(void *data, const Efl_Event *event)
{
   Nested_Slice *seen = data;
   unsigned int count = efl_model_children_count_get(event->object);

   seen->events++;
   seen->asked += count;
   eina_future_then(efl_model_children_slice_get(event->object, 0, count),
                    _nested_slice_then, seen);
}

/* A listener removes a row from a batch: the ones after it can still ask for
 * the children they are told of. */
static void
_nested_slice_check(Eo *base, Eo *model, Eo *row)
{
   Row_Removal removal = { base, row };
   Nested_Slice seen = { 0 };

   efl_event_callback_priority_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED,
                                   EFL_CALLBACK_PRIORITY_BEFORE,
                                   _row_remove_once_cb, &removal);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _nested_slice_cb, &seen);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_REMOVED, _nested_removed_cb, &seen);

   efl_model_child_add(base);
   _settle();

   ck_assert_uint_eq(seen.events, 2);
   ck_assert_uint_eq(seen.removed_heard, 1);
   ck_assert_uint_eq(seen.answered, seen.asked);
}

EFL_START_TEST(efl_test_filter_model_nested_slice)
{
   Eo *base, *filter, *row;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   row = efl_model_child_add(base);
   efl_model_child_add(base);
   filter = _filter_new(base, _all_filter_cb);
   _settle();

   _nested_slice_check(base, filter, row);

   efl_unref(filter);
   efl_unref(base);
}
EFL_END_TEST

static Eo *
_sorted_by_value(Eo *base)
{
   Eo *sorted;

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "value", EINA_FALSE, EINA_FALSE));
   efl_sortable_model_sort_update(sorted);
   return sorted;
}

EFL_START_TEST(efl_test_sorted_model_nested_slice)
{
   Eo *base, *sorted, *row;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   row = efl_model_child_add(base);
   efl_model_child_add(base);
   sorted = _sorted_by_value(base);
   eina_future_then(efl_model_children_slice_get(sorted, 0, 2), _sorted_dropped_then, NULL);
   _settle();

   _nested_slice_check(base, sorted, row);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

// Keys and their update given before the model to sort
EFL_START_TEST(efl_test_sorted_model_update_before_source)
{
   Eo *base, *sorted;
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; i++)
     {
        ck_assert(!!efl_model_child_add(base));
     }
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_sortable_model_sort_key_append(efl_added, "value", EINA_FALSE, EINA_FALSE),
                        efl_sortable_model_sort_update(efl_added),
                        efl_ui_view_model_set(efl_added, base));
   ck_assert_uint_eq(efl_model_children_count_get(sorted), 3);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

// A count event of the source with no batch: anything may have changed
EFL_START_TEST(efl_test_sorted_model_source_count_alone)
{
   Children_Seen seen;
   unsigned int counts = 0;
   Eo *base, *sorted;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   efl_model_child_add(base);
   efl_model_child_add(base);
   sorted = _sorted_by_value(base);
   eina_future_then(efl_model_children_slice_get(sorted, 0, 2), _sorted_dropped_then, NULL);
   _settle();

   _children_seen_watch(sorted, &seen, 2);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _events_count_cb, &counts);
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   _settle();

   ck_assert_uint_eq(seen.events, 1);
   _children_seen_check(&seen, 0, 0, 2, 2);
   ck_assert_uint_eq(counts, 1);

   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

// Another listener of the source, which neither way of sorting must cut off
EFL_START_TEST(efl_test_sorted_model_source_listeners)
{
   unsigned int batches = 0, counts = 0;
   Eo *base, *ordered, *unordered, *row;

   base = _list_base_new(NULL, 0);
   row = efl_model_child_add(base);
   unordered = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                           efl_ui_view_model_set(efl_added, base));
   ordered = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                         efl_ui_view_model_set(efl_added, base),
                         efl_sortable_model_sort_key_append(efl_added, "value", EINA_FALSE, EINA_FALSE));
   efl_sortable_model_sort_update(ordered);
   _settle();

   efl_event_callback_add(base, EFL_MODEL_EVENT_CHILDREN_CHANGED, _events_count_cb, &batches);
   efl_event_callback_add(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _events_count_cb, &counts);
   efl_model_child_del(base, row);
   efl_model_child_add(base);
   _settle();

   ck_assert_uint_eq(batches, 2);
   ck_assert_uint_eq(counts, 2);

   efl_unref(ordered);
   efl_unref(unordered);
   efl_unref(base);
}
EFL_END_TEST

static void
_filter_kept_row(void *data, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;
   Eo **rows = data;

   rows[ev->index] = efl_ref(ev->child);
}

/* Removing a row the filter does not show leaves the rows it shows alone. */
EFL_START_TEST(efl_test_filter_model_remove_hidden_row)
{
   const int values[] = { 10, 11, 13, 15 };
   Eo *base, *filter, *rows[3] = { NULL };
   unsigned int i;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _odd_filter_cb);
   // Hold the rows the filter made as it went through its source
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILD_ADDED, _filter_kept_row, rows);
   _settle();
   efl_event_callback_del(filter, EFL_MODEL_EVENT_CHILD_ADDED, _filter_kept_row, rows);

   _list_row_remove(base, 0);
   for (i = 0; i < 3; i++)
     {
        ck_assert_ptr_ne(rows[i], NULL);
        ck_assert_int_eq(_value_get(rows[i]), values[i + 1]);
        ck_assert_uint_eq(efl_composite_model_index_get(rows[i]), i);
        efl_unref(rows[i]);
     }

   efl_unref(filter);
   _list_base_del(base);
}
EFL_END_TEST

static void
_filter_child_added_check(Eina_Bool named)
{
   const int values[] = { 11 };
   Filter_Events added = { 0 }, removed = { 0 };
   Pending_Slice ps;
   Eo *base, *filter;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _odd_filter_cb);
   _settle();
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILD_ADDED, _filter_event_cb, &added);
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILD_REMOVED, _filter_event_cb, &removed);

   // The source says 2 for the kept one, the filter shows it at 1
   _list_row_insert(base, 0, 12, named);
   _settle();
   _list_row_insert(base, 2, 13, named);
   _settle();
   ck_assert_uint_eq(added.count, 1);
   ck_assert_uint_eq(added.index[0], 1);
   ck_assert_ptr_ne(added.child[0], NULL);
   ck_assert_int_eq(_value_get(added.child[0]), 13);

   // The row it told of is the one it gives out, and the one that leaves
   _pending_slice_get(filter, 1, 1, &ps);
   _pending_slice_wait(&ps);
   ck_assert_ptr_eq(ps.kids[0], added.child[0]);
   _list_row_remove(base, 2);
   ck_assert_uint_eq(removed.count, 1);
   ck_assert_uint_eq(removed.index[0], 1);
   ck_assert_ptr_eq(removed.child[0], added.child[0]);
   ck_assert_uint_eq(efl_composite_model_index_get(added.child[0]), 0xFFFFFFFF);

   _pending_slice_unref(&ps);
   _filter_events_clear(&added);
   _filter_events_clear(&removed);
   efl_unref(filter);
   _list_base_del(base);
}

EFL_START_TEST(efl_test_filter_model_child_added_index)
{
   _filter_child_added_check(EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(efl_test_filter_model_child_added_unnamed)
{
   _filter_child_added_check(EINA_FALSE);
}
EFL_END_TEST

static Eina_Value
_odd_later_then(Eo *o EINA_UNUSED, void *data, const Eina_Value v EINA_UNUSED)
{
   return eina_value_bool_init(_value_get(data) & 1);
}

static void
_odd_later_free(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead EINA_UNUSED)
{
   efl_unref(data);
}

// Decides on the next turn of the loop, as a filter waiting for a property does
static Eina_Future *
_odd_later_filter_cb(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child)
{
   return efl_future_then(parent, efl_loop_job(efl_loop_get(parent)),
                          .success = _odd_later_then,
                          .free = _odd_later_free,
                          .data = efl_ref(child));
}

/* The source changes while the filter is still deciding about its rows. */
EFL_START_TEST(efl_test_filter_model_source_changes_while_deciding)
{
   const int values[] = { 10, 11, 12, 13 };
   const int kept[] = { 11, 13 };
   Eo *base, *filter;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _odd_later_filter_cb);
   // One turn: the source answered, the filter did not
   ecore_main_loop_iterate();
   ck_assert_uint_eq(efl_model_children_count_get(filter), 0);
   _list_row_remove(base, 0);
   _settle();
   _filter_expect(filter, kept, EINA_C_ARRAY_LENGTH(kept));

   // A row that leaves before it is decided on is not shown
   _list_row_insert(base, 3, 15, EINA_TRUE);
   _list_row_remove(base, 3);
   _settle();
   _filter_expect(filter, kept, EINA_C_ARRAY_LENGTH(kept));

   efl_unref(filter);
   _list_base_del(base);
}
EFL_END_TEST

/* A row removed while a slice holding it is on its way. */
EFL_START_TEST(efl_test_filter_model_remove_pending_slice)
{
   const int values[] = { 11, 13, 15 };
   Pending_Slice ps;
   Eo *base, *filter;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _odd_filter_cb);
   _settle();

   _pending_slice_get(filter, 0, 1, &ps);
   _list_row_remove(base, 0);
   _pending_slice_wait(&ps);
   ck_assert_uint_eq(ps.len, 1);
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[0]), 0xFFFFFFFF);
   ck_assert_uint_eq(_child_index_property_get(ps.kids[0]), 0xFFFFFFFF);

   _pending_slice_unref(&ps);
   efl_unref(filter);
   _list_base_del(base);
}
EFL_END_TEST

static void
_index_changed_count(void *data, const Efl_Event *event)
{
   Efl_Model_Property_Event *ev = event->info;
   unsigned int *count = data;
   Eina_Array_Iterator it;
   const char *property;
   unsigned int i;

   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, it)
     {
        if (eina_streq(property, "child.index")) (*count)++;
     }
}

// Keeps the index the row has at the time it says its index changed
static void
_index_told_cb(void *data, const Efl_Event *event)
{
   unsigned int *told = data;
   unsigned int count = 0;

   _index_changed_count(&count, event);
   if (count) *told = _child_index_property_get(event->object);
}

/* A row kept in front of or between those shown takes its place among them,
 * and those after it are told they moved. */
EFL_START_TEST(efl_test_filter_model_insert_in_order)
{
   const int values[] = { 11, 12, 15, 19 };
   const int in_front[] = { 9, 11, 15, 19 };
   const int between[] = { 9, 11, 13, 15, 19 };
   const int after_removal[] = { 7, 9, 13, 17, 19 };
   Filter_Events added = { 0 };
   Pending_Slice ps;
   unsigned int told[3] = { 0, 1, 2 };
   Eo *base, *filter;
   unsigned int i;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _odd_filter_cb);
   _settle();
   _pending_slice_get(filter, 0, 3, &ps);
   _pending_slice_wait(&ps);
   for (i = 0; i < 3; i++)
     {
        efl_event_callback_add(ps.kids[i], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                               _index_told_cb, &told[i]);
     }
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILD_ADDED, _filter_event_cb, &added);

   _list_row_insert(base, 0, 9, EINA_TRUE);
   _settle();
   ck_assert_uint_eq(added.count, 1);
   ck_assert_uint_eq(added.index[0], 0);
   ck_assert_int_eq(_value_get(added.child[0]), 9);
   for (i = 0; i < 3; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[i]), i + 1);
        ck_assert_uint_eq(_child_index_property_get(ps.kids[i]), i + 1);
        ck_assert_uint_eq(told[i], i + 1);
     }
   _filter_expect(filter, in_front, EINA_C_ARRAY_LENGTH(in_front));

   // Source: 9 11 12 13 15 19, the row dropped is just before the new one
   _list_row_insert(base, 3, 13, EINA_TRUE);
   _settle();
   ck_assert_uint_eq(added.count, 2);
   ck_assert_uint_eq(added.index[1], 2);
   ck_assert_uint_eq(told[0], 1);
   ck_assert_uint_eq(told[1], 3);
   ck_assert_uint_eq(told[2], 4);
   _filter_expect(filter, between, EINA_C_ARRAY_LENGTH(between));

   // Source: 9 12 13 19, then 7 9 12 13 17 19
   _list_row_remove(base, 4);
   _list_row_remove(base, 1);
   _settle();
   _list_row_insert(base, 3, 17, EINA_TRUE);
   _list_row_insert(base, 0, 7, EINA_TRUE);
   _settle();
   ck_assert_uint_eq(added.count, 4);
   _filter_expect(filter, after_removal, EINA_C_ARRAY_LENGTH(after_removal));

   _pending_slice_unref(&ps);
   _filter_events_clear(&added);
   efl_unref(filter);
   _list_base_del(base);
}
EFL_END_TEST

// Each row is decided when the test says so
static Eina_Promise *_held_promises[32];

static void
_held_cancel(void *data, const Eina_Promise *dead EINA_UNUSED)
{
   _held_promises[(uintptr_t) data] = NULL;
}

static Eina_Future *
_held_filter_cb(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child)
{
   uintptr_t value = _value_get(child);

   ck_assert_uint_lt(value, EINA_C_ARRAY_LENGTH(_held_promises));
   _held_promises[value] = eina_promise_new(efl_loop_future_scheduler_get(parent),
                                            _held_cancel, (void *) value);
   return efl_future_then(parent, eina_future_new(_held_promises[value]));
}

static void
_held_decide(int value, Eina_Bool keep)
{
   ck_assert_ptr_ne(_held_promises[value], NULL);
   eina_promise_resolve(_held_promises[value], eina_value_bool_init(keep));
   _held_promises[value] = NULL;
   _settle();
}

static void
_value_add(Eo *base, int value)
{
   Eina_Value v = eina_value_int_init(value);
   Eo *row = efl_model_child_add(base);

   efl_model_property_set(row, "value", &v);
   eina_value_flush(&v);
}

static Eo *
_value_sorted_new(Eo *base)
{
   Eo *sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                            efl_ui_view_model_set(efl_added, base),
                            efl_sortable_model_sort_key_append(efl_added, "value",
                                                               EINA_FALSE, EINA_FALSE));

   efl_sortable_model_sort_update(sorted);
   return sorted;
}

typedef struct _Filter_Batches Filter_Batches;
struct _Filter_Batches
{
   unsigned int batches, added, reorders;
};

static void
_filter_batches_cb(void *data, const Efl_Event *event)
{
   Filter_Batches *seen = data;
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int i;

   seen->batches++;
   for (i = 0; i < EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step); i++)
     {
        if (step[i].moved.len) seen->reorders++;
        else seen->added += step[i].added;
     }
}

static const int _by_tens[] = { 1, 2, 3, 4, 5 };

/* The rows of one batch of the source are one batch of the filter, once it has
 * answered for all of them, and in the order of the source whatever the order
 * of the answers. */
EFL_START_TEST(efl_test_filter_model_one_batch_per_source_batch)
{
   Filter_Batches seen = { 0 };
   Eo *base, *sorted, *filter;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   _value_add(base, 2);
   _value_add(base, 4);
   sorted = _value_sorted_new(base);
   filter = _filter_new(sorted, _held_filter_cb);
   _settle();
   _held_decide(4, EINA_TRUE);
   _held_decide(2, EINA_TRUE);
   _settle();
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_CHANGED, _filter_batches_cb, &seen);

   _value_add(base, 3);
   _value_add(base, 5);
   _value_add(base, 1);
   _settle();
   // Answered the last one first
   _held_decide(5, EINA_TRUE);
   _held_decide(3, EINA_TRUE);
   _settle();
   ck_assert_uint_eq(seen.batches, 0);
   ck_assert_uint_eq(efl_model_children_count_get(filter), 2);
   _held_decide(1, EINA_TRUE);
   _settle();
   ck_assert_uint_eq(seen.batches, 1);
   ck_assert_uint_eq(seen.added, 3);
   _filter_expect(filter, _by_tens, 5);

   efl_unref(filter);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

/* The source changes the order of its rows: the filter shows the ones it keeps
 * in the new order, as one reorder, and goes on from where they are. */
EFL_START_TEST(efl_test_filter_model_follows_source_reorder)
{
   const int up[] = { 1, 3, 5 };
   const int down[] = { 5, 3, 1 };
   Filter_Batches seen = { 0 };
   Eo *base, *sorted, *filter, *gone;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   _value_add(base, 3);
   gone = efl_model_child_add(base);
   efl_model_property_set(gone, "value", eina_value_int_new(2));
   _value_add(base, 5);
   _value_add(base, 1);
   sorted = _value_sorted_new(base);
   filter = _filter_new(sorted, _odd_filter_cb);
   _settle();
   _filter_expect(filter, up, 3);
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_CHANGED, _filter_batches_cb, &seen);

   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "value", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   _settle();
   ck_assert_uint_eq(seen.batches, 1);
   ck_assert_uint_eq(seen.reorders, 1);
   _filter_expect(filter, down, 3);

   // The one the source has where a kept one was
   efl_model_child_del(base, gone);
   _settle();
   _filter_expect(filter, down, 3);
   _value_add(base, 4);
   _settle();
   _filter_expect(filter, down, 3);
   gone = efl_model_child_add(base);
   efl_model_property_set(gone, "value", eina_value_int_new(7));
   _settle();
   efl_model_child_del(base, gone);
   _settle();
   _filter_expect(filter, down, 3);

   efl_unref(filter);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Filter_Index_Heard Filter_Index_Heard;
struct _Filter_Index_Heard
{
   Filter_Batches seen;
   unsigned int told_early, told;
};

static void
_filter_index_cb(void *data, const Efl_Event *event)
{
   const Efl_Model_Property_Event *ev = event->info;
   Filter_Index_Heard *heard = data;
   Eina_Array_Iterator iterator;
   const char *property;
   unsigned int i;

   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, iterator)
     {
        if (!eina_streq(property, "child.index")) continue;
        if (!heard->seen.batches) heard->told_early++;
        heard->told++;
     }
}

// A child hears of its new index once the filter has told of the reorder
EFL_START_TEST(efl_test_filter_model_index_told_after_reorder)
{
   Filter_Index_Heard heard = { 0 };
   Pending_Slice first;
   Eo *base, *sorted, *filter;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   _value_add(base, 3);
   _value_add(base, 5);
   _value_add(base, 1);
   sorted = _value_sorted_new(base);
   filter = _filter_new(sorted, _odd_filter_cb);
   _settle();
   _pending_slice_get(filter, 0, 1, &first);
   _pending_slice_wait(&first);
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_CHANGED, _filter_batches_cb, &heard.seen);
   efl_event_callback_add(first.kids[0], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _filter_index_cb, &heard);

   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "value", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   _settle();

   ck_assert_uint_ge(heard.told, 1);
   ck_assert_uint_eq(heard.told_early, 0);

   _pending_slice_unref(&first);
   efl_unref(filter);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

// Rows the filter has not answered for follow the source as well
EFL_START_TEST(efl_test_filter_model_reorder_while_answering)
{
   const int down[] = { 3, 2 };
   Eo *base, *sorted, *filter;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   _value_add(base, 2);
   sorted = _value_sorted_new(base);
   filter = _filter_new(sorted, _held_filter_cb);
   _settle();
   _value_add(base, 1);
   _value_add(base, 3);
   _settle();

   efl_sortable_model_sort_keys_clear(sorted);
   efl_sortable_model_sort_key_append(sorted, "value", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   _settle();
   _held_decide(3, EINA_TRUE);
   _held_decide(2, EINA_TRUE);
   _held_decide(1, EINA_FALSE);
   _settle();
   _filter_expect(filter, down, 2);

   efl_unref(filter);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

typedef struct _Filter_Reentry Filter_Reentry;
struct _Filter_Reentry
{
   Eo *base, *victim;
   char order[16];
};

static void
_reentry_order_cb(void *data, const Efl_Event *event)
{
   Filter_Reentry *seen = data;

   if (strlen(seen->order) < (sizeof (seen->order) - 1))
     strcat(seen->order, (event->desc == EFL_MODEL_EVENT_CHILDREN_CHANGED) ? "b" : "a");
}

static void
_reentry_remove_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   Filter_Reentry *seen = data;
   Eo *victim = seen->victim;

   if (!victim) return;
   seen->victim = NULL;
   efl_model_child_del(seen->base, victim);
}

/* A listener that removes a row from the child,added of another does not get
 * the batch told of before all have had that event. */
EFL_START_TEST(efl_test_filter_model_row_removed_from_child_added)
{
   const int left[] = { 20 };
   Filter_Reentry seen = { 0 };
   Eo *base, *filter, *victim;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   _value_add(base, 20);
   victim = efl_model_child_add(base);
   efl_model_property_set(victim, "value", eina_value_int_new(30));
   filter = _filter_new(base, _all_filter_cb);
   seen.base = base;
   seen.victim = victim;
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILD_ADDED, _reentry_order_cb, &seen);
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILDREN_CHANGED, _reentry_order_cb, &seen);
   // Added last, so that it is heard first
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILD_ADDED, _reentry_remove_cb, &seen);
   _settle();

   ck_assert_str_eq(seen.order, "ab");
   _filter_expect(filter, left, 1);

   efl_unref(filter);
   efl_unref(base);
}
EFL_END_TEST


/* Rows decided in another order than the source has them. */
EFL_START_TEST(efl_test_filter_model_decided_out_of_order)
{
   const int values[] = { 1, 2 };
   const int appended[] = { 9 };
   const int initial[] = { 1, 9 };
   const int partly[] = { 1, 5, 9 };
   const int all[] = { 3, 1, 5, 7, 9 };
   const int after_removal[] = { 3, 5, 9 };
   Filter_Events added = { 0 };
   Pending_Slice ps;
   unsigned int told = 0;
   Eo *base, *filter;

   base = _list_base_new(values, EINA_C_ARRAY_LENGTH(values));
   filter = _filter_new(base, _held_filter_cb);
   _settle();

   // A row added at the end is decided before the rows there at the start
   _list_row_insert(base, 2, 9, EINA_TRUE);
   _settle();
   _held_decide(9, EINA_TRUE);
   _filter_expect(filter, appended, EINA_C_ARRAY_LENGTH(appended));
   _pending_slice_get(filter, 0, 1, &ps);
   _pending_slice_wait(&ps);
   efl_event_callback_add(ps.kids[0], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _index_told_cb, &told);
   efl_event_callback_add(filter, EFL_MODEL_EVENT_CHILD_ADDED, _filter_event_cb, &added);
   _held_decide(2, EINA_FALSE);
   _held_decide(1, EINA_TRUE);
   ck_assert_uint_eq(told, 1);
   ck_assert_uint_eq(added.count, 1);
   ck_assert_uint_eq(added.index[0], 0);
   _filter_expect(filter, initial, EINA_C_ARRAY_LENGTH(initial));

   // Source: 3 1 2 4 5 7 9, decided from the middle out
   _list_row_insert(base, 0, 3, EINA_TRUE);
   _list_row_insert(base, 3, 4, EINA_TRUE);
   _list_row_insert(base, 4, 5, EINA_TRUE);
   _list_row_insert(base, 5, 7, EINA_TRUE);
   _settle();
   _held_decide(5, EINA_TRUE);
   ck_assert_uint_eq(added.index[1], 1);
   _filter_expect(filter, partly, EINA_C_ARRAY_LENGTH(partly));
   _held_decide(7, EINA_TRUE);
   ck_assert_uint_eq(added.index[2], 2);
   _held_decide(4, EINA_FALSE);
   _held_decide(3, EINA_TRUE);
   ck_assert_uint_eq(added.count, 4);
   ck_assert_uint_eq(added.index[3], 0);
   _filter_expect(filter, all, EINA_C_ARRAY_LENGTH(all));

   // Source: 3 2 4 5 9
   _list_row_remove(base, 5);
   _list_row_remove(base, 1);
   _settle();
   _filter_expect(filter, after_removal, EINA_C_ARRAY_LENGTH(after_removal));

   _pending_slice_unref(&ps);
   _filter_events_clear(&added);
   efl_unref(filter);
   _list_base_del(base);
}
EFL_END_TEST

static Eo *
_sorted_value_row_add(Eo *base, int value)
{
   Eina_Value v = eina_value_int_init(value);
   Eo *row = efl_model_child_add(base);

   efl_model_property_set(row, "value", &v);
   eina_value_flush(&v);
   return row;
}

/* A row asked for is at the index the order has for it when it is answered,
 * not when it was asked: the next change of it is told of. */
EFL_START_TEST(efl_test_sorted_model_remove_while_slice_pending)
{
   Pending_Slice all, ps;
   unsigned int told = 0;
   Eo *base, *sorted, *rows[4];
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 4; i++)
     {
        rows[i] = _sorted_value_row_add(base, (i + 1) * 10);
     }
   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base),
                        efl_sortable_model_sort_key_append(efl_added, "value",
                                                           EINA_FALSE, EINA_FALSE));
   efl_sortable_model_sort_update(sorted);
   // (the rows stay held, as a view that shows them holds them)
   _pending_slice_get(sorted, 0, 4, &all);
   _pending_slice_wait(&all);

   // The third row is asked for, and the first one leaves before the answer
   _pending_slice_get(sorted, 2, 1, &ps);
   efl_model_child_del(base, rows[0]);
   _pending_slice_wait(&ps);
   ck_assert_uint_eq(ps.len, 1);
   ck_assert_ptr_eq(ps.kids[0], all.kids[2]);
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[0]), 1);

   // A row sorted before all the others brings it back to 2
   efl_event_callback_add(ps.kids[0], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _index_changed_count, &told);
   _sorted_value_row_add(base, 5);
   _settle();
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[0]), 2);
   ck_assert_uint_eq(told, 1);

   _pending_slice_unref(&ps);
   _pending_slice_unref(&all);
   efl_unref(sorted);
   efl_unref(base);
}
EFL_END_TEST

static void
_child_index_count_cb(void *data, const Efl_Event *event)
{
   Efl_Model_Property_Event *ev = event->info;
   unsigned int *count = data;
   Eina_Array_Iterator iterator;
   const char *property;
   unsigned int i;

   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, iterator)
     {
        if (eina_streq(property, "child.index")) (*count)++;
     }
}

/* The rows of a composite follow the splices and reorders of a batch, a removed one
 * has no index, and each moved one is told of its index once. */
EFL_START_TEST(efl_test_composite_model_batch_follows)
{
   const unsigned int moved[] = { 4, 2, 3 };
   Efl_Model_Children_Step steps[2] = {
      { .index = 1, .removed = 2, .added = 1 },
      { .index = 2, .removed = 3, .added = 3 },
   };
   Pending_Slice ps;
   unsigned int told[6] = { 0 };
   unsigned int i;
   Eo *base, *model, *rows[6];

   steps[1].moved.len = sizeof (moved);
   steps[1].moved.mem = moved;

   model = _pending_setup(&base, rows, 6);
   _pending_slice_get(model, 0, 6, &ps);
   _pending_slice_wait(&ps);
   for (i = 0; i < 6; i++)
     {
        efl_event_callback_add(ps.kids[i], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                               _child_index_count_cb, &told[i]);
     }

   _batch_raise(base, steps, 2);

   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[0]), 0);
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[1]), EFL_MODEL_INDEX_GONE);
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[2]), EFL_MODEL_INDEX_GONE);
   // Rows 3 to 5 came to 2 to 4 with the splice, and were then reordered
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[3]), 4);
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[4]), 2);
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[5]), 3);

   ck_assert_uint_eq(told[0], 0);
   ck_assert_uint_eq(told[1] + told[2], 0);
   for (i = 3; i < 6; i++)
     {
        ck_assert_uint_eq(told[i], 1);
     }

   _pending_slice_unref(&ps);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

// A slice asked for before a reorder answers the rows asked for, where they went
EFL_START_TEST(efl_test_composite_model_batch_pending_slice)
{
   const unsigned int moved[] = { 3, 2, 1, 0 };
   Efl_Model_Children_Step step = { .removed = 4, .added = 4 };
   Pending_Slice ps;
   Eo *base, *model, *rows[4];

   step.moved.len = sizeof (moved);
   step.moved.mem = moved;

   model = _pending_setup(&base, rows, 4);
   _pending_slice_get(model, 0, 2, &ps);
   _batch_raise(base, &step, 1);
   _pending_slice_wait(&ps);

   ck_assert_uint_eq(ps.len, 2);
   ck_assert_ptr_eq(efl_ui_view_model_get(ps.kids[0]), rows[0]);
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[0]), 3);
   ck_assert_ptr_eq(efl_ui_view_model_get(ps.kids[1]), rows[1]);
   ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[1]), 2);

   _pending_slice_unref(&ps);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

static void
_stop_cb(void *data EINA_UNUSED, const Efl_Event *event)
{
   efl_event_callback_stop(event->object);
}

// Stopping the batch on the composite does not stop it on its source
EFL_START_TEST(efl_test_composite_model_batch_stop_is_local)
{
   Efl_Model_Children_Step step = { .added = 1 };
   unsigned int heard = 0;
   Eo *base, *model;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   efl_event_callback_add(base, EFL_MODEL_EVENT_CHILDREN_CHANGED, _events_count_cb, &heard);
   efl_event_callback_add(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _events_count_cb, &heard);
   model = efl_add_ref(EFL_COMPOSITE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _stop_cb, NULL);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _stop_cb, NULL);

   _batch_raise(base, &step, 1);
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   ck_assert_uint_eq(heard, 2);

   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* A source that only says its count changed cannot say how: the rows it had are gone,
 * until they are asked for again. A count after a batch changes nothing. */
EFL_START_TEST(efl_test_composite_model_bare_count)
{
   Pending_Slice ps, again;
   Eo *base, *model, *rows[4], *row;
   unsigned int i;

   model = _pending_setup(&base, rows, 4);
   _pending_slice_get(model, 0, 4, &ps);
   _pending_slice_wait(&ps);

   row = efl_model_child_add(base);
   ck_assert_ptr_nonnull(row);
   for (i = 0; i < 4; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[i]), i);
     }

   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   for (i = 0; i < 4; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[i]), EFL_MODEL_INDEX_GONE);
     }

   _pending_slice_get(model, 1, 2, &again);
   _pending_slice_wait(&again);
   ck_assert_ptr_eq(again.kids[0], ps.kids[1]);
   ck_assert_uint_eq(efl_composite_model_index_get(again.kids[0]), 1);
   ck_assert_uint_eq(efl_composite_model_index_get(again.kids[1]), 2);

   _pending_slice_unref(&again);
   _pending_slice_unref(&ps);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

// A count after a batch that changed no count is about something else
static void
_count_preserving_batch_check(const Efl_Model_Children_Step *batch)
{
   Pending_Slice ps;
   Eo *base, *model, *rows[4];
   unsigned int i;

   model = _pending_setup(&base, rows, 4);
   _pending_slice_get(model, 0, 4, &ps);
   _pending_slice_wait(&ps);

   _batch_raise(base, batch, 1);
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   for (i = 0; i < 4; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[i]), EFL_MODEL_INDEX_GONE);
     }

   _pending_slice_unref(&ps);
   efl_unref(model);
   efl_unref(base);
}

EFL_START_TEST(efl_test_composite_model_bare_count_after_reorder)
{
   unsigned int moved[2] = { 1, 0 };
   const Efl_Model_Children_Step step =
     { .removed = 2, .added = 2, .moved = { .len = sizeof (moved), .mem = moved } };

   _count_preserving_batch_check(&step);
}
EFL_END_TEST

EFL_START_TEST(efl_test_composite_model_bare_count_after_replace)
{
   const Efl_Model_Children_Step step = { .index = 1, .removed = 1, .added = 1 };

   _count_preserving_batch_check(&step);
}
EFL_END_TEST

// A retired proxy that was deleted while held is not given out again
EFL_START_TEST(efl_test_composite_model_deleted_proxy)
{
   const Efl_Model_Children_Step step = { .added = 1 };
   Pending_Slice ps, again, last;
   Eo *base, *model, *rows[4], *deleted;

   model = _pending_setup(&base, rows, 4);
   _pending_slice_get(model, 0, 4, &ps);
   _pending_slice_wait(&ps);

   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   deleted = efl_ref(ps.kids[1]);
   efl_del(deleted);
   ck_assert(efl_invalidated_get(deleted));

   _pending_slice_get(model, 1, 1, &again);
   _pending_slice_wait(&again);
   ck_assert_ptr_ne(again.kids[0], deleted);
   ck_assert(efl_alive_get(again.kids[0]));
   ck_assert_uint_eq(efl_composite_model_index_get(again.kids[0]), 1);

   // Nothing that is freed is left in the index
   _pending_slice_unref(&again);
   _pending_slice_unref(&ps);
   efl_unref(deleted);
   _batch_raise(base, &step, 1);

   _pending_slice_get(model, 2, 1, &last);
   _pending_slice_wait(&last);
   ck_assert_uint_eq(efl_composite_model_index_get(last.kids[0]), 2);

   _pending_slice_unref(&last);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* A child event and then a batch that do not tell of the same rows: none of the
 * rows can be told where it is. */
static void
_divergent_batch_check(Efl_Model_Children_Event *ev, const Efl_Event_Description *event,
                       const Efl_Model_Children_Step *steps, unsigned int count)
{
   Pending_Slice ps;
   Eo *base, *model, *rows[4];
   unsigned int i;

   model = _pending_setup(&base, rows, 4);
   _pending_slice_get(model, 0, 4, &ps);
   _pending_slice_wait(&ps);

   efl_event_callback_call(base, event, ev);
   _batch_raise(base, steps, count);
   for (i = 0; i < 4; i++)
     {
        ck_assert_uint_eq(efl_composite_model_index_get(ps.kids[i]), EFL_MODEL_INDEX_GONE);
     }

   _pending_slice_unref(&ps);
   efl_unref(model);
   efl_unref(base);
}

// As a model that gives an index of no use with its event, then replaces all
EFL_START_TEST(efl_test_composite_model_batch_replaces_past_events)
{
   const Efl_Model_Children_Step step = { .removed = 4, .added = 5 };
   Efl_Model_Children_Event ev = { 0 };

   _divergent_batch_check(&ev, EFL_MODEL_EVENT_CHILD_ADDED, &step, 1);
}
EFL_END_TEST

// No child event can have been about rows as they are after a reorder
EFL_START_TEST(efl_test_composite_model_batch_splices_after_reorder)
{
   unsigned int moved[2] = { 1, 0 };
   const Efl_Model_Children_Step steps[2] =
     {
        { .removed = 2, .added = 2, .moved = { .len = sizeof (moved), .mem = moved } },
        { .index = 3, .removed = 1 }
     };
   Efl_Model_Children_Event ev = { .index = 3 };

   _divergent_batch_check(&ev, EFL_MODEL_EVENT_CHILD_REMOVED, steps, 2);
}
EFL_END_TEST

/* A removed row's source may go on changing: the proxy of the row hears none of it. */
EFL_START_TEST(efl_test_composite_model_removed_proxy_source)
{
   Pending_Slice ps;
   Eo *base, *model, *rows[2], *proxy;
   unsigned int events = 0;

   model = _pending_setup(&base, rows, 2);
   _pending_slice_get(model, 0, 2, &ps);
   _pending_slice_wait(&ps);
   efl_ref(rows[0]);
   proxy = efl_ref(ps.kids[0]);
   efl_model_child_del(base, rows[0]);
   _pending_slice_unref(&ps);
   efl_loop_iterate(efl_main_loop_get());

   efl_event_callback_add(proxy, EFL_MODEL_EVENT_CHILD_ADDED, _events_count_cb, &events);
   efl_event_callback_add(proxy, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _events_count_cb, &events);
   efl_model_child_add(rows[0]);
   efl_event_callback_call(rows[0], EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   ck_assert_uint_eq(events, 0);

   efl_unref(proxy);
   efl_unref(rows[0]);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

#define BITS_ROWS 6000
#define BITS_ROOM (BITS_ROWS * 2)

/* What the booleans of rows that are followed through steps have to be: an array
 * with one element per row, moved one row at a time. */
static void
_bits_reference_apply(Eina_Bool *bits, const Efl_Model_Children_Step *step, Eina_Bool fill)
{
   unsigned int i, j;

   if (step->moved.len)
     {
        const unsigned int *moved = step->moved.mem;
        Eina_Bool *copy = malloc(step->removed * sizeof (Eina_Bool));

        memcpy(copy, bits + step->index, step->removed * sizeof (Eina_Bool));
        for (i = 0; i < step->removed; i++)
          {
             bits[moved[i]] = copy[i];
          }
        free(copy);
        return;
     }

   for (i = 0; i < step->removed; i++)
     {
        memmove(bits + step->index, bits + step->index + 1,
                (BITS_ROOM - step->index - 1) * sizeof (Eina_Bool));
        bits[BITS_ROOM - 1] = fill;
     }
   for (j = 0; j < step->added; j++)
     {
        memmove(bits + step->index + 1, bits + step->index,
                (BITS_ROOM - step->index - 1) * sizeof (Eina_Bool));
        bits[step->index] = fill;
     }
}

static void
_bits_check(Eo *model, const char *name, const Eina_Bool *bits, Eina_Bool fill)
{
   Eina_Iterator *it;
   unsigned int *index;
   unsigned int i, expected = 0, found = 0;

   for (i = 0; i < BITS_ROWS; i++)
     {
        if (bits[i] != fill) expected++;
     }

   it = efl_boolean_model_boolean_iterator_get(model, name, !fill);
   EINA_ITERATOR_FOREACH(it, index)
     {
        ck_assert(bits[*index] != fill);
        found++;
     }
   eina_iterator_free(it);
   ck_assert_uint_eq(found, expected);
}

/* The booleans of the rows move with them: through batches of splices anywhere in
 * the storage, and reorders of any range. */
static void
_boolean_batches_check(Eina_Bool fill)
{
   Efl_Model_Children_Step steps[8] = { 0 };
   Eina_Bool *bits;
   unsigned int *moved;
   unsigned int round, i, n, count, at;
   Eo *base, *model;

   bits = malloc(BITS_ROOM * sizeof (Eina_Bool));
   moved = malloc(BITS_ROWS * sizeof (unsigned int));
   for (i = 0; i < BITS_ROOM; i++)
     {
        bits[i] = fill;
     }

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < BITS_ROWS; i++)
     {
        efl_model_child_add(base);
     }
   model = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base),
                       efl_boolean_model_boolean_add(efl_added, "a", fill));
   {
      Pending_Slice ps;

      for (i = 0; i < 4200; i += 37)
        {
           _pending_slice_get(model, i, 1, &ps);
           _pending_slice_wait(&ps);
           _many_set(ps.kids[0], "a", !fill);
           bits[i] = !fill;
           _pending_slice_unref(&ps);
        }
   }
   _bits_check(model, "a", bits, fill);

   srand(1);
   for (round = 0; round < 300; round++)
     {
        // A run of ascending splices
        n = 1 + (rand() % 6);
        at = rand() % 700;
        for (count = 0; count < n; count++)
          {
             steps[count] = (Efl_Model_Children_Step) { 0 };
             steps[count].index = at;
             steps[count].removed = rand() % 40;
             steps[count].added = rand() % 40;
             at += steps[count].added + (rand() % 700);
             if (at >= BITS_ROWS) { count++; break; }
          }
        // And a reorder of some range
        at = rand() % 4000;
        steps[count] = (Efl_Model_Children_Step) { 0 };
        steps[count].index = at;
        steps[count].removed = steps[count].added = 1 + (rand() % 1000);
        for (i = 0; i < steps[count].removed; i++)
          {
             moved[i] = at + i;
          }
        for (i = steps[count].removed - 1; i > 0; i--)
          {
             unsigned int j = rand() % (i + 1), swap = moved[i];

             moved[i] = moved[j];
             moved[j] = swap;
          }
        steps[count].moved.len = steps[count].removed * sizeof (unsigned int);
        steps[count].moved.mem = moved;
        count++;

        for (i = 0; i < count; i++)
          {
             _bits_reference_apply(bits, &steps[i], fill);
          }
        _batch_raise(base, steps, count);
        _bits_check(model, "a", bits, fill);
     }

   efl_unref(model);
   efl_unref(base);
   free(moved);
   free(bits);
}

EFL_START_TEST(efl_test_boolean_model_batches_false_default)
{
   _boolean_batches_check(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_test_boolean_model_batches_true_default)
{
   _boolean_batches_check(EINA_TRUE);
}
EFL_END_TEST

// A count that no batch came before says nothing of where the rows went
EFL_START_TEST(efl_test_boolean_model_bare_count)
{
   unsigned int marked[4];
   Pending_Slice ps;
   Eo *base, *model, *rows[4];

   model = _pending_setup(&base, rows, 4);
   _pending_slice_get(model, 1, 1, &ps);
   _pending_slice_wait(&ps);
   _many_set(ps.kids[0], "marked", EINA_TRUE);

   efl_model_child_add(base);
   ck_assert_uint_eq(_marked_indexes(model, marked, 4), 1);
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   ck_assert_uint_eq(_marked_indexes(model, marked, 4), 0);

   _pending_slice_unref(&ps);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

// The booleans are reset by a count after a batch that changed no count
EFL_START_TEST(efl_test_boolean_model_bare_count_after_reorder)
{
   unsigned int moved[2] = { 1, 0 }, marked[4];
   const Efl_Model_Children_Step step =
     { .removed = 2, .added = 2, .moved = { .len = sizeof (moved), .mem = moved } };
   Pending_Slice ps;
   Eo *base, *model, *rows[4];

   model = _pending_setup(&base, rows, 4);
   _pending_slice_get(model, 1, 1, &ps);
   _pending_slice_wait(&ps);
   _many_set(ps.kids[0], "marked", EINA_TRUE);

   _batch_raise(base, &step, 1);
   ck_assert_uint_eq(_marked_indexes(model, marked, 4), 1);
   ck_assert_uint_eq(marked[0], 0);
   efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   ck_assert_uint_eq(_marked_indexes(model, marked, 4), 0);

   _pending_slice_unref(&ps);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

void
efl_test_case_boolean_model(TCase *tc)
{
   tcase_add_checked_fixture(tc, _counting_root_class_forget, NULL);
   tcase_add_checked_fixture(tc, _eagain_classes_forget, NULL);
   tcase_add_test(tc, efl_test_boolean_model);
   tcase_add_test(tc, efl_test_boolean_model_insert);
   tcase_add_test(tc, efl_test_boolean_model_true_default);
   tcase_add_test(tc, efl_test_boolean_model_many);
   tcase_add_test(tc, efl_test_boolean_model_remove_front);
   tcase_add_test(tc, efl_test_filter_model);
   tcase_add_test(tc, efl_test_generic_model_child_added);
   tcase_add_test(tc, efl_test_generic_model_children_changed);
   tcase_add_test(tc, efl_test_generic_model_change_from_children_changed);
   tcase_add_test(tc, efl_test_generic_model_change_from_child_added);
   tcase_add_test(tc, efl_test_composite_model_children_changed);
   tcase_add_test(tc, efl_test_composite_model_source_properties_first);
   tcase_add_test(tc, efl_test_composite_model_same_source_again);
   tcase_add_test(tc, efl_test_generic_model_properties_changed_event);
   tcase_add_test(tc, efl_test_generic_model_property_replaced);
   tcase_add_test(tc, efl_test_composite_model_pending_slice_insert);
   tcase_add_test(tc, efl_test_composite_model_pending_slice_remove);
   tcase_add_test(tc, efl_test_composite_model_pending_slice_removed_row);
   tcase_add_test(tc, efl_test_composite_model_batch_follows);
   tcase_add_test(tc, efl_test_composite_model_batch_pending_slice);
   tcase_add_test(tc, efl_test_composite_model_batch_stop_is_local);
   tcase_add_test(tc, efl_test_composite_model_bare_count);
   tcase_add_test(tc, efl_test_composite_model_bare_count_after_reorder);
   tcase_add_test(tc, efl_test_composite_model_bare_count_after_replace);
   tcase_add_test(tc, efl_test_composite_model_deleted_proxy);
   tcase_add_test(tc, efl_test_composite_model_batch_replaces_past_events);
   tcase_add_test(tc, efl_test_composite_model_batch_splices_after_reorder);
   tcase_add_test(tc, efl_test_composite_model_removed_proxy_source);
   tcase_add_test(tc, efl_test_boolean_model_batches_false_default);
   tcase_add_test(tc, efl_test_boolean_model_batches_true_default);
   tcase_add_test(tc, efl_test_boolean_model_bare_count);
   tcase_add_test(tc, efl_test_boolean_model_bare_count_after_reorder);
   tcase_add_test(tc, efl_test_composite_model_stacked_asks_its_source_added);
   tcase_add_test(tc, efl_test_composite_model_stacked_asks_its_source_removed);
   tcase_add_test(tc, efl_test_composite_model_slice_count_wraps);
   tcase_add_test(tc, efl_test_filter_model_removed_row_gone);
   tcase_add_test(tc, efl_test_filter_model_count_after_replace);
   tcase_add_test(tc, efl_test_filter_model_remove_row);
   tcase_add_test(tc, efl_test_filter_model_insert_row);
   tcase_add_test(tc, efl_test_filter_model_remove_hidden_row);
   tcase_add_test(tc, efl_test_filter_model_child_added_index);
   tcase_add_test(tc, efl_test_filter_model_child_added_unnamed);
   tcase_add_test(tc, efl_test_filter_model_source_changes_while_deciding);
   tcase_add_test(tc, efl_test_filter_model_remove_pending_slice);
   tcase_add_test(tc, efl_test_filter_model_insert_in_order);
   tcase_add_test(tc, efl_test_filter_model_decided_out_of_order);
   tcase_add_test(tc, efl_test_filter_model_children_changed);
   tcase_add_test(tc, efl_test_filter_model_source_batch);
   tcase_add_test(tc, efl_test_filter_model_source_listeners);
   tcase_add_test(tc, efl_test_filter_model_nested_batch);
   tcase_add_test(tc, efl_test_filter_model_count_known);
   tcase_add_test(tc, efl_test_filter_model_nested_slice);
   tcase_add_test(tc, efl_test_filter_model_one_batch_per_source_batch);
   tcase_add_test(tc, efl_test_filter_model_follows_source_reorder);
   tcase_add_test(tc, efl_test_filter_model_index_told_after_reorder);
   tcase_add_test(tc, efl_test_filter_model_reorder_while_answering);
   tcase_add_test(tc, efl_test_filter_model_row_removed_from_child_added);
   tcase_add_test(tc, efl_test_sorted_model_removed_row_gone);
   tcase_add_test(tc, efl_test_sorted_model_remove_while_slice_pending);
   tcase_add_test(tc, efl_test_filter_model_frees_filter_data);
   tcase_add_test(tc, efl_test_loop_model_children_index_get);
   tcase_add_test(tc, efl_test_loop_model_children_index_missing_child);
   tcase_add_test(tc, efl_test_sorted_model);
   tcase_add_test(tc, efl_test_sorted_model_without_a_sort);
   tcase_add_test(tc, efl_test_sorted_model_natural_ascending);
   tcase_add_test(tc, efl_test_sorted_model_natural_descending);
   tcase_add_test(tc, efl_test_sorted_model_ties_keep_source_order);
   tcase_add_test(tc, efl_test_sorted_model_mixed_types);
   tcase_add_test(tc, efl_test_sorted_model_sees_added_row);
   tcase_add_test(tc, efl_test_sorted_model_keys_apply_at_update);
   tcase_add_test(tc, efl_test_sorted_model_row_added_while_fetching);
   tcase_add_test(tc, efl_test_sorted_model_string_and_stringshare);
   tcase_add_test(tc, efl_test_sorted_model_child_added_shown_index);
   tcase_add_test(tc, efl_test_sorted_model_events_in_a_burst);
   tcase_add_test(tc, efl_test_sorted_model_burst_merges);
   tcase_add_test(tc, efl_test_sorted_model_follows_source_reorder);
   tcase_add_test(tc, efl_test_sorted_model_resort_is_one_reorder);
   tcase_add_test(tc, efl_test_sorted_model_resort_with_a_row_waiting);
   tcase_add_test(tc, efl_test_sorted_model_slice_with_a_row_waiting);
   tcase_add_test(tc, efl_test_sorted_model_slice_with_a_row_waiting_resorted);
   tcase_add_test(tc, efl_test_sorted_model_keys_cleared_with_a_row_waiting);
   tcase_add_test(tc, efl_test_sorted_model_added_row_removed_under_a_composite);
   tcase_add_test(tc, efl_test_sorted_model_burst_row_removed_under_a_composite);
   tcase_add_test(tc, efl_test_sorted_model_keys_cleared_from_a_batch);
   tcase_add_test(tc, efl_test_sorted_model_events_without_keys);
   tcase_add_test(tc, efl_test_sorted_model_children_changed);
   tcase_add_test(tc, efl_test_sorted_model_children_changed_unordered);
   tcase_add_test(tc, efl_test_sorted_model_source_listeners);
   tcase_add_test(tc, efl_test_sorted_model_nested_batch);
   tcase_add_test(tc, efl_test_sorted_model_nested_slice);
   tcase_add_test(tc, efl_test_sorted_model_update_before_source);
   tcase_add_test(tc, efl_test_sorted_model_source_count_alone);
   tcase_add_test(tc, efl_test_sorted_model_child_removed_shown_index);
   tcase_add_test(tc, efl_test_sorted_model_count_after_replace);
   tcase_add_test(tc, efl_test_sorted_model_slice_from_child_added);
   tcase_add_test(tc, efl_test_sorted_model_held_child_follows_resort);
   tcase_add_test(tc, efl_test_sorted_model_held_child_told_of_every_move);
   tcase_add_test(tc, efl_test_sorted_model_stacked_rows_follow_the_order);
   tcase_add_test(tc, efl_test_sorted_model_source_answers_nothing);
   tcase_add_test(tc, efl_test_sorted_model_row_added_from_child_added);
   tcase_add_test(tc, efl_test_sorted_model_batch_after_reentrant_child_added);
   tcase_add_test(tc, efl_test_sorted_model_unannounced_row_removed_from_child_added);
   tcase_add_test(tc, efl_test_sorted_model_known_row_removed_from_child_added);
   tcase_add_test(tc, efl_test_sorted_model_changed_key_waits_for_update);
   tcase_add_test(tc, efl_test_sorted_model_row_added_then_updated);
   tcase_add_test(tc, efl_test_sorted_model_comes_before_the_first_listener);
   tcase_add_test(tc, efl_test_sorted_model_missing_values_last);
   tcase_add_test(tc, efl_test_sorted_model_nan_last);
   tcase_add_test(tc, efl_test_sorted_model_waits_for_keys);
   tcase_add_test(tc, efl_test_sorted_model_requests_share_a_build);
   tcase_add_test(tc, efl_test_sorted_model_row_comes_and_goes_without_fetching);
   tcase_add_test(tc, efl_test_sorted_model_held_rows_follow_rows_that_come_and_go);
   tcase_add_test(tc, efl_test_sorted_model_many_rows_come_and_go);
   tcase_add_test(tc, efl_test_sorted_model_added_row_waits_for_its_key);
   tcase_add_test(tc, efl_test_sorted_model_deleted_while_waiting_for_keys);
   tcase_add_test(tc, efl_test_sorted_model_waiting_row_removed);
   tcase_add_test(tc, efl_test_sorted_model_waiting_row_added);
   tcase_add_test(tc, efl_test_sorted_model_waiting_keys_replaced);
   tcase_add_test(tc, efl_test_sorted_model_wrapper_released_while_waiting);
   tcase_add_test(tc, efl_test_sorted_model_waiting_request_cancelled);
   tcase_add_test(tc, efl_test_sorted_model_child_added_without_child);
   tcase_add_test(tc, efl_test_sorted_model_row_removed_before_new_one_is_placed);
}
