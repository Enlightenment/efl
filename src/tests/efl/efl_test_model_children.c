#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Efl.h>
#include <Ecore.h>
/* Not installed: the builder the models raise their events with. */
#include "Efl_Internal.h"

#include "efl_suite.h"

typedef struct _Children_Record Children_Record;
struct _Children_Record
{
   Efl_Model_Children_Changes changes;
   Efl_Model_Children_Step    steps[8];
   unsigned int               moved[8];
   unsigned int               count;
   unsigned int               events;
};

static void
_count_events_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   unsigned int *counts = data;

   (*counts)++;
}

/* Keeps a copy of the steps, which only live as long as the event. */
static void
_record_cb(void *data, const Efl_Event *event)
{
   Children_Record *record = data;
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;
   unsigned int i;

   record->count = EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step);
   ck_assert_uint_le(record->count, EINA_C_ARRAY_LENGTH(record->steps));
   for (i = 0; i < record->count; i++)
     {
        record->steps[i] = step[i];
        if (step[i].moved.len)
          memcpy(record->moved, step[i].moved.mem, step[i].moved.len);
     }
   record->events++;
}

static Eo *
_record_model_add(Children_Record *record)
{
   Eo *model;

   model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _record_cb, record);

   return model;
}

static void
_step_check(const Efl_Model_Children_Step *step, unsigned int index,
            unsigned int removed, unsigned int added)
{
   ck_assert_uint_eq(step->index, index);
   ck_assert_uint_eq(step->removed, removed);
   ck_assert_uint_eq(step->added, added);
}

#define SPLICE(Index, Removed, Added) { Index, Removed, Added, { 0, { NULL } } }
#define REORDER(Index, Moved) \
   { Index, EINA_C_ARRAY_LENGTH(Moved), EINA_C_ARRAY_LENGTH(Moved), \
     { sizeof (Moved), { Moved } } }

/* Applies the steps to the letters of `from`, added ones being '+'. */
static void
_apply_check(const Efl_Model_Children_Step *steps, unsigned int count,
             const char *from, const char *to)
{
   Eina_Slice slice = { count * sizeof (Efl_Model_Children_Step), { steps } };
   unsigned int children = strlen(from);
   const char fill = '+';
   void *array = strdup(from);

   ck_assert(efl_model_children_steps_apply(&slice, &array, sizeof (char), &children, &fill));
   ck_assert_uint_eq(children, strlen(to));
   ck_assert(!memcmp(array, to, children));
   free(array);
}

#define APPLY_CHECK(Steps, From, To) \
   _apply_check(Steps, EINA_C_ARRAY_LENGTH(Steps), From, To)

EFL_START_TEST(efl_test_model_children_apply_splices)
{
   const Efl_Model_Children_Step grow[] = { SPLICE(0, 0, 2), SPLICE(3, 0, 1), SPLICE(7, 0, 1) };
   const Efl_Model_Children_Step shrink[] = { SPLICE(0, 1, 0), SPLICE(1, 2, 0), SPLICE(2, 1, 0) };
   const Efl_Model_Children_Step shrink_then_grow[] = { SPLICE(0, 3, 0), SPLICE(1, 0, 4) };
   const Efl_Model_Children_Step grow_then_shrink[] = { SPLICE(0, 0, 4), SPLICE(5, 3, 0) };
   const Efl_Model_Children_Step replace[] = { SPLICE(1, 2, 2) };
   // Not ascending: the second step is a run of its own
   const Efl_Model_Children_Step backward[] = { SPLICE(4, 0, 1), SPLICE(1, 1, 0) };
   const Efl_Model_Children_Step all_gone[] = { SPLICE(0, 6, 0) };
   const Efl_Model_Children_Step at_end[] = { SPLICE(6, 0, 2) };

   APPLY_CHECK(grow, "abcde", "++a+bcd+e");
   APPLY_CHECK(shrink, "abcdefg", "beg");
   APPLY_CHECK(shrink_then_grow, "abcdef", "d++++ef");
   APPLY_CHECK(grow_then_shrink, "abcdef", "++++aef");
   APPLY_CHECK(replace, "abcd", "a++d");
   APPLY_CHECK(backward, "abcde", "acd+e");
   APPLY_CHECK(all_gone, "abcdef", "");
   APPLY_CHECK(at_end, "abcdef", "abcdef++");
}
EFL_END_TEST

EFL_START_TEST(efl_test_model_children_apply_reorder)
{
   const unsigned int rotate[] = { 3, 1, 2 };
   const unsigned int swap[] = { 1, 0 };
   const Efl_Model_Children_Step reorder[] = { REORDER(1, rotate) };
   const Efl_Model_Children_Step mixed[] =
     { SPLICE(0, 0, 1), REORDER(0, swap), SPLICE(2, 1, 0), REORDER(0, swap) };

   // 'b' goes to 3, 'c' to 1, 'd' to 2
   APPLY_CHECK(reorder, "abcde", "acdbe");
   APPLY_CHECK(mixed, "abc", "+ac");
}
EFL_END_TEST

EFL_START_TEST(efl_test_model_children_apply_empty_and_invalid)
{
   const Efl_Model_Children_Step past_end[] = { SPLICE(4, 0, 1) };
   const Efl_Model_Children_Step too_many[] = { SPLICE(1, 3, 0) };
   const Efl_Model_Children_Step later[] = { SPLICE(0, 3, 0), SPLICE(1, 0, 1) };
   const unsigned int outside[] = { 2, 0 };
   const Efl_Model_Children_Step bad_move[] = { REORDER(0, outside) };
   const unsigned int twice[] = { 0, 0 };
   // The grow before it must not have touched the array either
   const Efl_Model_Children_Step not_permutation[] = { SPLICE(3, 0, 5), REORDER(0, twice) };
   const struct { const Efl_Model_Children_Step *steps; unsigned int count; } bad[] =
     { { past_end, 1 }, { too_many, 1 }, { later, 2 }, { bad_move, 1 },
       { not_permutation, 2 } };
   const int fill = 7;
   Eina_Slice slice = { 0, { NULL } };
   unsigned int children = 0, i;
   void *array = NULL;

   ck_assert(efl_model_children_steps_apply(&slice, &array, sizeof (int), &children, NULL));
   ck_assert_uint_eq(children, 0);
   ck_assert_ptr_null(array);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(bad); i++)
     {
        Eina_Slice invalid = { bad[i].count * sizeof (Efl_Model_Children_Step), { bad[i].steps } };
        const char *content = "abc";
        void *copy = strdup(content);
        void *given = copy;
        unsigned int size = 3;

        ck_assert(!efl_model_children_steps_apply(&invalid, &copy, 1, &size, NULL));
        ck_assert_ptr_eq(copy, given);
        ck_assert_uint_eq(size, 3);
        ck_assert(!memcmp(copy, content, size));
        free(copy);
     }

   // From nothing, without and with a value for the added ones
   {
      const Efl_Model_Children_Step add[] = { SPLICE(0, 0, 3) };
      const Efl_Model_Children_Step one[] = { SPLICE(1, 0, 1) };
      Eina_Slice first = { sizeof (add), { add } };
      Eina_Slice second = { sizeof (one), { one } };

      ck_assert(efl_model_children_steps_apply(&first, &array, sizeof (int), &children, NULL));
      ck_assert_uint_eq(children, 3);
      for (i = 0; i < children; i++)
        {
           ck_assert_int_eq(((int *) array)[i], 0);
        }

      ck_assert(efl_model_children_steps_apply(&second, &array, sizeof (int), &children, &fill));
      ck_assert_uint_eq(children, 4);
      ck_assert_int_eq(((int *) array)[1], 7);
      ck_assert_int_eq(((int *) array)[2], 0);
   }
   free(array);
}
EFL_END_TEST

EFL_START_TEST(efl_test_model_children_index_follow)
{
   const unsigned int rotate[] = { 4, 2, 3 };
   const Efl_Model_Children_Step steps[] =
     { SPLICE(0, 1, 0), SPLICE(1, 0, 2), REORDER(2, rotate) };
   Eina_Slice slice = { sizeof (steps), { steps } };
   Eina_Slice empty = { 0, { NULL } };
   // "abcd" becomes "b", "b++cd", then "b+c+d"
   const unsigned int expected[] = { EFL_MODEL_INDEX_GONE, 0, 2, 3 };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(expected); i++)
     {
        ck_assert_uint_eq(efl_model_children_steps_index_follow(&slice, i), expected[i]);
     }

   // Past the end it moves as a child would
   ck_assert_uint_eq(efl_model_children_steps_index_follow(&slice, 10), 11);
   ck_assert_uint_eq(efl_model_children_steps_index_follow(&slice, EFL_MODEL_INDEX_GONE),
                     EFL_MODEL_INDEX_GONE);
   ck_assert_uint_eq(efl_model_children_steps_index_follow(&empty, 3), 3);
}
EFL_END_TEST

// Steps that are not as a model raised them are not read past their end
EFL_START_TEST(efl_test_model_children_index_follow_short)
{
   const unsigned int one[] = { 1 };
   const Efl_Model_Children_Step steps[] = { { 0, 3, 3, { sizeof (one), { one } } } };
   Eina_Slice slice = { sizeof (steps), { steps } };

   ck_assert_uint_eq(efl_model_children_steps_index_follow(&slice, 0), 1);
   ck_assert_uint_eq(efl_model_children_steps_index_follow(&slice, 2), EFL_MODEL_INDEX_GONE);
}
EFL_END_TEST

EFL_START_TEST(efl_test_model_children_changes_splices)
{
   Children_Record record = { 0 };
   Eo *model = _record_model_add(&record);

   // Nothing appended, nothing raised
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert(_efl_model_children_changes_splice(&record.changes, 3, 0, 0));
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.events, 0);

   // Adjacent splices are one
   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 0, 1));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 1, 0, 1));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 2, 2, 0));
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.count, 1);
   _step_check(record.steps, 0, 2, 2);

   // Appended out of order, raised ascending
   ck_assert(_efl_model_children_changes_splice(&record.changes, 8, 1, 0));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 2, 0, 3));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 1, 0));
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.count, 3);
   _step_check(record.steps, 0, 1, 0);
   _step_check(record.steps + 1, 1, 0, 3);
   _step_check(record.steps + 2, 10, 1, 0);

   // A child added then removed was never there
   ck_assert(_efl_model_children_changes_splice(&record.changes, 1, 0, 1));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 1, 1, 0));
   record.events = 0;
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.events, 0);

   // A splice over two others swallows them and what is in between
   ck_assert(_efl_model_children_changes_splice(&record.changes, 1, 1, 0));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 3, 0, 1));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 5, 1));
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.count, 1);
   _step_check(record.steps, 0, 5, 1);

   efl_unref(model);
}
EFL_END_TEST

EFL_START_TEST(efl_test_model_children_changes_reorder)
{
   const unsigned int swap[] = { 3, 2 };
   const unsigned int identity[] = { 2, 3 };
   const unsigned int twice[] = { 2, 2 };
   const unsigned int outside[] = { 2, 4 };
   Children_Record record = { 0 };
   Eo *model = _record_model_add(&record);

   ck_assert(!_efl_model_children_changes_reorder(&record.changes, 2, twice, 2));
   ck_assert(!_efl_model_children_changes_reorder(&record.changes, 2, outside, 2));

   ck_assert(_efl_model_children_changes_reorder(&record.changes, 2, identity, 2));
   ck_assert(_efl_model_children_changes_reorder(&record.changes, 2, NULL, 0));
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.events, 0);

   // The children that stay at either end are left out of the step
   const unsigned int ends[] = { 2, 4, 3, 5 };
   ck_assert(_efl_model_children_changes_reorder(&record.changes, 2, ends, 4));
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.events, 1);
   ck_assert_uint_eq(record.count, 1);
   _step_check(record.steps, 3, 2, 2);
   ck_assert_uint_eq(record.steps[0].moved.len, 2 * sizeof (unsigned int));
   ck_assert_uint_eq(record.moved[0], 4);
   ck_assert_uint_eq(record.moved[1], 3);
   record.events = 0;

   // A reorder ends a run: the splices around it are not merged
   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 0, 1));
   ck_assert(_efl_model_children_changes_reorder(&record.changes, 2, swap, 2));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 1, 0, 1));
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.events, 1);
   ck_assert_uint_eq(record.count, 3);
   _step_check(record.steps, 0, 0, 1);
   _step_check(record.steps + 1, 2, 2, 2);
   ck_assert_uint_eq(record.steps[1].moved.len, sizeof (swap));
   ck_assert_uint_eq(record.moved[0], 3);
   ck_assert_uint_eq(record.moved[1], 2);
   _step_check(record.steps + 2, 1, 0, 1);

   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 0, 1));
   _efl_model_children_changes_clear(&record.changes);
   record.events = 0;
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.events, 0);

   efl_unref(model);
}
EFL_END_TEST

/* Changes the children from the first event, and looks at what it is told. */
static void
_nested_cb(void *data, const Efl_Event *event)
{
   Children_Record *record = data;
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;

   ck_assert(record->changes.dispatching);
   if (record->events++)
     {
        // Both changes made from the first one, as one batch
        ck_assert_uint_eq(EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step), 2);
        _step_check(step, 0, 1, 0);
        _step_check(step + 1, 4, 0, 1);
        return;
     }

   ck_assert(_efl_model_children_changes_splice(&record->changes, 0, 1, 0));
   _efl_model_children_changes_raise(&record->changes, event->object);
   ck_assert(_efl_model_children_changes_splice(&record->changes, 4, 0, 1));
   _efl_model_children_changes_raise(&record->changes, event->object);
   // The next event waits for this one to be over
   ck_assert_uint_eq(record->events, 1);
   _step_check(step, 0, 0, 1);
}

static void
_nested_order_cb(void *data, const Efl_Event *event)
{
   unsigned int *added = data;
   const Eina_Slice *slice = event->info;

   *added = (*added * 10) + EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step);
}

EFL_START_TEST(efl_test_model_children_changes_nested)
{
   Children_Record record = { 0 };
   unsigned int order = 0;
   Eo *model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());

   efl_event_callback_priority_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED,
                                   EFL_CALLBACK_PRIORITY_BEFORE, _nested_cb, &record);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _nested_order_cb, &order);
   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 0, 1));
   _efl_model_children_changes_raise(&record.changes, model);
   ck_assert_uint_eq(record.events, 2);
   // The later listener has the first batch before the second
   ck_assert_uint_eq(order, 12);
   ck_assert(!record.changes.dispatching);
   ck_assert(!record.changes.raising);

   efl_unref(model);
}
EFL_END_TEST

// A model that owns its count has the count event raised with each batch
EFL_START_TEST(efl_test_model_children_changes_count)
{
   Children_Record record = { 0 };
   unsigned int counts = 0;
   Eo *model = _record_model_add(&record);

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _count_events_cb, &counts);
   record.changes.owns_count = EINA_TRUE;
   record.changes.count = 3;
   ck_assert(_efl_model_children_changes_splice(&record.changes, 1, 2, 4));
   ck_assert_uint_eq(_efl_model_children_changes_count(&record.changes), 5);
   ck_assert_uint_eq(record.changes.count, 3);
   ck_assert(_efl_model_children_changes_raise(&record.changes, model));
   ck_assert_uint_eq(record.changes.count, 5);
   ck_assert_uint_eq(counts, 1);
   ck_assert(!_efl_model_children_changes_raise(&record.changes, model));

   // A child added and removed again: nothing to tell
   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 0, 1));
   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 1, 0));
   ck_assert(!_efl_model_children_changes_raise(&record.changes, model));

   // As many as before: no count event
   ck_assert(_efl_model_children_changes_splice(&record.changes, 0, 1, 1));
   ck_assert(_efl_model_children_changes_raise(&record.changes, model));
   ck_assert_uint_eq(counts, 1);

   efl_unref(model);
}
EFL_END_TEST

// Many splices, ascending and then into the middle of them
EFL_START_TEST(efl_test_model_children_changes_many)
{
   Efl_Model_Children_Changes changes = { 0 };
   const Efl_Model_Children_Step *step;
   unsigned int i;

   for (i = 0; i < 1000; i++)
     {
        ck_assert(_efl_model_children_changes_splice(&changes, i * 3, 0, 1));
     }
   for (i = 0; i < 100; i++)
     {
        ck_assert(_efl_model_children_changes_splice(&changes, ((i * 37) % 100) * 30 + 2, 0, 0));
     }
   ck_assert(_efl_model_children_changes_splice(&changes, 301, 1, 0));
   ck_assert(_efl_model_children_changes_splice(&changes, 2, 0, 1));
   ck_assert_uint_eq(eina_inarray_count(changes.steps), 1001);
   for (i = 1; i < eina_inarray_count(changes.steps); i++)
     {
        step = eina_inarray_nth(changes.steps, i);
        ck_assert_uint_ge(step->index, step[-1].index + step[-1].added);
     }
   _efl_model_children_changes_clear(&changes);
}
EFL_END_TEST

/* Several libraries call __efl_internal_init(), and the errors stored before
 * one of them does must still compare equal to the model errors after. */
EFL_START_TEST(efl_test_model_errors_registered_once)
{
   Eina_Error not_found = EFL_MODEL_ERROR_NOT_FOUND;
   Eina_Error invalid_key = EFL_PROPERTY_ERROR_INVALID_KEY;

   __efl_internal_init();

   ck_assert_int_eq(EFL_MODEL_ERROR_NOT_FOUND, not_found);
   ck_assert_int_eq(EFL_PROPERTY_ERROR_INVALID_KEY, invalid_key);
   ck_assert_str_eq(eina_error_msg_get(EFL_MODEL_ERROR_NOT_FOUND), "Value not found");
}
EFL_END_TEST

void
efl_test_case_model_children(TCase *tc)
{
   tcase_add_test(tc, efl_test_model_children_apply_splices);
   tcase_add_test(tc, efl_test_model_children_apply_reorder);
   tcase_add_test(tc, efl_test_model_children_apply_empty_and_invalid);
   tcase_add_test(tc, efl_test_model_children_index_follow);
   tcase_add_test(tc, efl_test_model_children_index_follow_short);
   tcase_add_test(tc, efl_test_model_children_changes_splices);
   tcase_add_test(tc, efl_test_model_children_changes_reorder);
   tcase_add_test(tc, efl_test_model_children_changes_nested);
   tcase_add_test(tc, efl_test_model_children_changes_count);
   tcase_add_test(tc, efl_test_model_children_changes_many);
   tcase_add_test(tc, efl_test_model_errors_registered_once);
}
