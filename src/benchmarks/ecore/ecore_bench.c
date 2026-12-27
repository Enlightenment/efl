/* Efl.Sorted_Model: what ordering the children of a model costs, for a
 * model of 1000 and of 10000 rows.
 *
 * Three numbers are printed for each size: the first order, which has to
 * read every row; what a row that comes costs, from the moment the source
 * adds it to the moment the sorted model tells of it; and what a row that
 * goes costs, up to the answer to the next request for the children. Then
 * what a burst of rows costs, up to the batch that tells of them all.
 *
 * efl_model_children_steps_apply: what moving an array with one element per
 * child through a batch of rows added or removed all over, or a reorder,
 * costs, against one row at a time. And what building such a batch costs.
 *
 * Efl.Composite_Model.index: what reading the index of a row costs, for a
 * row of a composite over another composite, which asks the one it is
 * over, for a row at the top of a stack of composites, and for a row of a
 * composite over a plain model, which keeps its own. A row of
 * Efl.Boolean_Model over a composite is read for a boolean property as
 * well, which reads the index of the row first. */

#define EFL_BETA_API_SUPPORT 1
#include <Efl_Core.h>
/* Not installed: the builder the models raise their events with. */
#include "Efl_Internal.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BENCH_EVENTS 20
#define BENCH_INDEX_READS 1000000
#define BENCH_STACK_DEPTH 6

static unsigned int _heard;

static void
_children_changed_cb(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   _heard++;
}

static Eina_Value
_answered_cb(void *data EINA_UNUSED, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   _heard++;
   return v;
}

static void
_wait_heard(void)
{
   while (!_heard)
     {
        ecore_main_loop_iterate();
     }
   _heard = 0;
}

static Eo *
_row_add(Eo *base, int k)
{
   Eina_Value v = eina_value_int_init(k);
   Eo *row = efl_model_child_add(base);

   efl_model_property_set(row, "k", &v);
   eina_value_flush(&v);

   return row;
}

static void
_children_ask(Eo *model)
{
   eina_future_then(efl_model_children_slice_get(model, 0, 1), _answered_cb, NULL, NULL);
   _wait_heard();
}

static void
_bench(unsigned int n)
{
   Eo *base, *sorted, **rows;
   double t0, t1, t2, t3;
   unsigned int i;

   rows = malloc(n * sizeof (Eo *));
   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < n; i++)
     {
        rows[i] = _row_add(base, (int) ((i * 7919) % n));
     }

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base));
   efl_sortable_model_sort_key_append(sorted, "k", EINA_FALSE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);

   t0 = ecore_time_get();
   _children_ask(sorted);
   t1 = ecore_time_get();

   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _children_changed_cb, NULL);
   for (i = 0; i < BENCH_EVENTS; i++)
     {
        _row_add(base, (int) (n / 2));
        _wait_heard();
     }
   t2 = ecore_time_get();

   for (i = 0; i < BENCH_EVENTS; i++)
     {
        efl_model_child_del(base, rows[(n / 2) + i]);
        _children_ask(sorted);
     }
   t3 = ecore_time_get();

   printf("sorted model, %u rows: first order %.2f ms, per row added %.3f ms, "
          "per row removed %.3f ms\n", n, (t1 - t0) * 1000.0,
          ((t2 - t1) * 1000.0) / BENCH_EVENTS, ((t3 - t2) * 1000.0) / BENCH_EVENTS);

   efl_unref(sorted);
   efl_unref(base);
   free(rows);
}

/* What a burst of `m` rows into `n` costs: the source adds them all before
 * the sorted model can order any. */
static void
_bench_burst(unsigned int n, unsigned int m)
{
   Eo *base, *sorted;
   double t0, t1;
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < n; i++)
     {
        _row_add(base, (int) ((i * 7919) % n));
     }

   sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base));
   efl_sortable_model_sort_key_append(sorted, "k", EINA_FALSE, EINA_FALSE);
   efl_sortable_model_sort_update(sorted);
   _children_ask(sorted);
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _children_changed_cb, NULL);

   t0 = ecore_time_get();
   for (i = 0; i < m; i++)
     {
        _row_add(base, (int) ((i * 104729) % n));
     }
   _wait_heard();
   t1 = ecore_time_get();

   if (efl_model_children_count_get(sorted) != (n + m))
     {
        printf("sorted model burst: the rows are not all told of\n");
        exit(1);
     }
   printf("sorted model, burst of %u rows into %u: %.2f ms\n", m, n, (t1 - t0) * 1000.0);

   efl_unref(sorted);
   efl_unref(base);
}

static Eina_Value
_row_keep_cb(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **row = data;
   unsigned int i, len;
   Eo *child = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        *row = efl_ref(child);
        break;
     }
   _heard++;

   return v;
}

static Eo *
_row_get(Eo *model, unsigned int n)
{
   Eo *row = NULL;

   eina_future_then(efl_model_children_slice_get(model, n, 1), _row_keep_cb, &row, NULL);
   _wait_heard();

   return row;
}

static double
_read_time(Eo *row, const char *property)
{
   double t0 = ecore_time_get();
   unsigned int i;

   for (i = 0; i < BENCH_INDEX_READS; i++)
     {
        if (property)
          eina_value_free(efl_model_property_get(row, property));
        else
          efl_composite_model_index_get(row);
     }

   return ((ecore_time_get() - t0) * 1000000000.0) / BENCH_INDEX_READS;
}

static void
_bench_index(void)
{
   Eo *base, *middle, *top, *picks, *own, *stacked, *picked;
   Eo *level[BENCH_STACK_DEPTH], *deep;
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   _row_add(base, 0);
   _row_add(base, 1);
   middle = efl_add_ref(EFL_COMPOSITE_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base));
   top = efl_add_ref(EFL_COMPOSITE_MODEL_CLASS, efl_main_loop_get(),
                     efl_ui_view_model_set(efl_added, middle));
   picks = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, middle),
                       efl_boolean_model_boolean_add(efl_added, "picked", EINA_FALSE));

   for (i = 0; i < BENCH_STACK_DEPTH; i++)
     {
        level[i] = efl_add_ref(EFL_COMPOSITE_MODEL_CLASS, efl_main_loop_get(),
                               efl_ui_view_model_set(efl_added, (i == 0) ? base : level[i - 1]));
     }

   own = _row_get(middle, 1);
   deep = _row_get(level[BENCH_STACK_DEPTH - 1], 1);
   stacked = _row_get(top, 1);
   picked = _row_get(picks, 1);

   printf("composite index: row that keeps its own %.1f ns, "
          "row over a composite %.1f ns, per read\n",
          _read_time(own, NULL), _read_time(stacked, NULL));
   printf("composite index: row %u composites deep %.1f ns per read\n",
          BENCH_STACK_DEPTH, _read_time(deep, NULL));
   printf("boolean model: property read of a row over a composite %.1f ns\n",
          _read_time(picked, "picked"));

   efl_unref(own);
   efl_unref(deep);
   efl_unref(stacked);
   efl_unref(picked);
   efl_unref(picks);
   efl_unref(top);
   efl_unref(middle);
   for (i = BENCH_STACK_DEPTH; i > 0; i--)
     efl_unref(level[i - 1]);
   efl_unref(base);
}

/* Efl.Boolean_Model: `m` rows inserted all over a model of `n` with a row marked
 * at the end, told of one by one or in one batch, as an emitter does: a
 * child,added for each, and children,changed. */
static void
_bench_boolean_inserts(unsigned int n, unsigned int m, Eina_Bool one_batch)
{
   Efl_Model_Children_Step *steps = calloc(m, sizeof (Efl_Model_Children_Step));
   Eo *base, *picks, *marked;
   Eina_Value *v = eina_value_bool_new(EINA_TRUE);
   double t0, t1;
   unsigned int i;

   base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < n + m; i++)
     efl_model_child_add(base);
   picks = efl_add_ref(EFL_BOOLEAN_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base),
                       efl_boolean_model_boolean_add(efl_added, "picked", EINA_FALSE));
   marked = _row_get(picks, n - 1);
   eina_future_cancel(efl_model_property_set(marked, "picked", v));

   for (i = 0; i < m; i++)
     {
        steps[i].index = (i * (n / m)) + i;
        steps[i].added = 1;
     }

   t0 = ecore_time_get();
   for (i = 0; i < m; i++)
     {
        Efl_Model_Children_Event ev = { .index = steps[i].index };
        Eina_Slice slice = { sizeof (Efl_Model_Children_Step), { steps + i } };

        efl_event_callback_call(base, EFL_MODEL_EVENT_CHILD_ADDED, &ev);
        if (!one_batch)
          efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
     }
   if (one_batch)
     {
        Eina_Slice slice = { m * sizeof (Efl_Model_Children_Step), { steps } };

        efl_event_callback_call(base, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
     }
   t1 = ecore_time_get();

   printf("boolean model, %u rows inserted into %u, %s: %.2f ms\n", m, n,
          one_batch ? "one batch" : "one event each", (t1 - t0) * 1000.0);

   efl_unref(marked);
   efl_unref(picks);
   efl_unref(base);
   free(steps);
}

#define BENCH_APPLY_ROUNDS 200
#define BENCH_BUILD_ROUNDS 20

/* The same steps one row at a time, moving everything behind it each time,
 * and a reorder through a copy of the range. */
static int *
_steps_apply_by_rows(const Efl_Model_Children_Step *step, unsigned int steps,
                     int *rows, unsigned int *count)
{
   unsigned int i, j, k;

   for (i = 0; i < steps; i++)
     {
        if (step[i].moved.len)
          {
             const unsigned int *moved = step[i].moved.mem;
             int *range = malloc(step[i].removed * sizeof (int));

             memcpy(range, rows + step[i].index, step[i].removed * sizeof (int));
             for (j = 0; j < step[i].removed; j++)
               {
                  rows[moved[j]] = range[j];
               }
             free(range);
             continue;
          }

        for (k = 0; k < step[i].removed; k++)
          {
             (*count)--;
             memmove(rows + step[i].index, rows + step[i].index + 1,
                     (*count - step[i].index) * sizeof (int));
          }
        for (k = 0; k < step[i].added; k++)
          {
             unsigned int at = step[i].index + k;

             rows = realloc(rows, (*count + 1) * sizeof (int));
             memmove(rows + at + 1, rows + at, (*count - at) * sizeof (int));
             rows[at] = 0;
             (*count)++;
          }
     }

   return rows;
}

static int *
_rows_new(unsigned int n)
{
   int *rows = malloc(n * sizeof (int));
   unsigned int i;

   for (i = 0; i < n; i++)
     {
        rows[i] = i + 1;
     }

   return rows;
}

static void
_bench_steps_apply_one(const char *what, unsigned int n,
                       const Efl_Model_Children_Step *step, unsigned int steps)
{
   Eina_Slice slice = { steps * sizeof (Efl_Model_Children_Step), { step } };
   double t0, t1, apply = 0.0, one_by_one = 0.0;
   unsigned int round;

   for (round = 0; round < BENCH_APPLY_ROUNDS; round++)
     {
        unsigned int count = n, rows_count = n;
        void *array = _rows_new(n);
        int *rows;

        t0 = ecore_time_get();
        efl_model_children_steps_apply(&slice, &array, sizeof (int), &count, NULL);
        t1 = ecore_time_get();
        apply += t1 - t0;

        // Allocated after, so that either array has room to grow in place
        rows = _rows_new(n);
        t0 = ecore_time_get();
        rows = _steps_apply_by_rows(step, steps, rows, &rows_count);
        t1 = ecore_time_get();
        one_by_one += t1 - t0;

        if ((count != rows_count) || memcmp(array, rows, count * sizeof (int)))
          {
             printf("children steps apply, %s: the two disagree\n", what);
             exit(1);
          }
        free(array);
        free(rows);
     }

   printf("children steps apply, %s: %.1f us, one row at a time %.1f us\n", what,
          (apply * 1000000.0) / BENCH_APPLY_ROUNDS,
          (one_by_one * 1000000.0) / BENCH_APPLY_ROUNDS);
}

/* One row in `n / m` of the old ones gets a new one in front of it, or goes. */
static void
_bench_steps_apply(unsigned int n, unsigned int m)
{
   Efl_Model_Children_Step *steps;
   unsigned int i, spread = n / m;
   char what[64];

   steps = calloc(m, sizeof (Efl_Model_Children_Step));
   for (i = 0; i < m; i++)
     {
        steps[i].index = (i * spread) + i;
        steps[i].added = 1;
     }
   snprintf(what, sizeof (what), "%u rows added into %u", m, n);
   _bench_steps_apply_one(what, n, steps, m);

   for (i = 0; i < m; i++)
     {
        steps[i].index = (i * spread) - i;
        steps[i].added = 0;
        steps[i].removed = 1;
     }
   snprintf(what, sizeof (what), "%u rows removed from %u", m, n);
   _bench_steps_apply_one(what, n, steps, m);

   free(steps);
}

static void
_bench_steps_apply_reorder(unsigned int n)
{
   Efl_Model_Children_Step step = { 0 };
   unsigned int *moved = malloc(n * sizeof (unsigned int));
   unsigned int i;
   char what[64];

   for (i = 0; i < n; i++)
     {
        moved[i] = n - 1 - i;
     }
   step.removed = n;
   step.added = n;
   step.moved.len = n * sizeof (unsigned int);
   step.moved.mem = moved;
   snprintf(what, sizeof (what), "%u rows reordered", n);
   _bench_steps_apply_one(what, n, &step, 1);

   free(moved);
}

/* What appending `m` rows into `m * 10` to a batch costs: all over in order,
 * or in no order at all. The batch is applied to check it is the same change
 * as the rows made one at a time. */
static void
_bench_steps_build(unsigned int m, Eina_Bool ascending)
{
   unsigned int n = m * 10, i, round;
   unsigned int *at = malloc(m * sizeof (unsigned int));
   double t0, t1, build = 0.0;

   srand(1);
   for (i = 0; i < m; i++)
     {
        at[i] = ascending ? (i * 11) : ((unsigned int) rand() % (n + i + 1));
     }

   for (round = 0; round < BENCH_BUILD_ROUNDS; round++)
     {
        Efl_Model_Children_Changes changes = { 0 };
        unsigned int count = n;
        void *array = _rows_new(n);
        int *rows;
        Eina_Slice slice;

        t0 = ecore_time_get();
        for (i = 0; i < m; i++)
          {
             _efl_model_children_changes_splice(&changes, at[i], 0, 1);
          }
        t1 = ecore_time_get();
        build += t1 - t0;

        if (!round)
          {
             slice.len = eina_inarray_count(changes.steps) * sizeof (Efl_Model_Children_Step);
             slice.mem = eina_inarray_nth(changes.steps, 0);
             efl_model_children_steps_apply(&slice, &array, sizeof (int), &count, NULL);

             rows = _rows_new(n);
             rows = realloc(rows, (n + m) * sizeof (int));
             for (i = 0; i < m; i++)
               {
                  memmove(rows + at[i] + 1, rows + at[i], (n + i - at[i]) * sizeof (int));
                  rows[at[i]] = 0;
               }
             if ((count != n + m) || memcmp(array, rows, count * sizeof (int)))
               {
                  printf("children steps build: the batch is not the change made\n");
                  exit(1);
               }
             free(rows);
          }

        free(array);
        _efl_model_children_changes_clear(&changes);
     }

   printf("children steps build, %u rows %s into %u: %.2f ms\n", m,
          ascending ? "in order" : "at random", n, (build * 1000.0) / BENCH_BUILD_ROUNDS);

   free(at);
}

int
main(void)
{
   efl_object_init();
   ecore_init();

   _bench(1000);
   _bench(10000);
   _bench_burst(10000, 100);
   _bench_burst(10000, 1000);
   _bench_burst(10000, 10000);
   _bench_burst(100000, 1000);
   _bench_index();
   _bench_steps_apply(1000, 10);
   _bench_steps_apply(10000, 10);
   _bench_steps_apply(10000, 100);
   _bench_steps_apply(10000, 1000);
   _bench_steps_apply(100000, 1000);
   _bench_boolean_inserts(10000, 100, EINA_FALSE);
   _bench_boolean_inserts(10000, 100, EINA_TRUE);
   _bench_boolean_inserts(100000, 100, EINA_FALSE);
   _bench_boolean_inserts(100000, 100, EINA_TRUE);
   _bench_boolean_inserts(100000, 1000, EINA_FALSE);
   _bench_boolean_inserts(100000, 1000, EINA_TRUE);
   _bench_steps_apply_reorder(1000);
   _bench_steps_apply_reorder(100000);
   _bench_steps_build(1000, EINA_TRUE);
   _bench_steps_build(10000, EINA_TRUE);
   _bench_steps_build(50000, EINA_TRUE);
   _bench_steps_build(1000, EINA_FALSE);
   _bench_steps_build(10000, EINA_FALSE);

   ecore_shutdown();
   efl_object_shutdown();

   return 0;
}
