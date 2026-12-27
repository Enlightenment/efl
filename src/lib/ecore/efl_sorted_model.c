#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <limits.h>

#include <Eina.h>
#include <Efl.h>
#include <Ecore.h>

#include "ecore_private.h"
#include "ecore_internal.h"
#include "Efl_Internal.h"

/* What Efl.Composite_Model answers for a row that left. */
#define SORTED_NO_INDEX 0xFFFFFFFF

/* The events of the source are heard before any other callback of this
 * object, whenever the other was added: callbacks of one priority run newest
 * first, so no priority above this one is safe from one added later, and the
 * lowest there is cannot be preceded. */
#define SORTED_FIRST SHRT_MIN

/* A permutation of another model's children.
 *
 * Each child has a row, in the order they are shown: the index the source
 * has it at, and what it said for each of the keys when the order was last
 * worked out. A child that comes or goes afterwards is placed by those
 * values, and not by what its siblings say now, so that an order keeps
 * meaning what the listeners were told until sort_update says otherwise.
 *
 * Everything is fetched before anything is handed out the first time. The
 * child that sorts first is not known until the last has been looked at, so
 * there is no cheaper way, and the class documentation says so rather than
 * pretending otherwise.
 */
typedef struct _Efl_Sorted_Model_Data Efl_Sorted_Model_Data;
typedef struct _Efl_Sorted_Row Efl_Sorted_Row;
typedef struct _Efl_Sorted_Added Efl_Sorted_Added;
typedef struct _Efl_Sorted_Request Efl_Sorted_Request;
typedef struct _Efl_Sorted_Removed Efl_Sorted_Removed;

struct _Efl_Sorted_Removed
{
   Eo           *child;
   unsigned int  index;
};

struct _Efl_Sorted_Row
{
   Eina_Value  **values;      /* one per key, NULL for a key the child has no value for */
   unsigned int  source;      /* where the source has it now */
   Eina_Bool     announced : 1; /* the listeners were told it is there */
};

/* A child that came to the source and is not announced yet, because where it
 * is shown is not known before it is ordered with the others. */
struct _Efl_Sorted_Added
{
   EINA_INLIST;

   Eo           *child;
   unsigned int  source;      /* where the source has it now */
   Eina_Bool     placed : 1;  /* it has a row, and waits for its turn to be told of */
};

struct _Efl_Sorted_Model_Data
{
   EINA_INLIST;               /* in `handed` of the model above, for a child that was given out */

   /* Efl_Sorted_Row, in the order shown. The listeners know the rows that are
      announced; they are kept in step with every child that comes or goes,
      so that a child that goes is announced where it was shown whatever else
      changed before the children were asked for again. NULL while there is
      no order to speak of. */
   Eina_Inarray *rows;
   Eina_Inlist  *added;       /* Efl_Sorted_Added, in the order they came */
   Eina_Inlist  *handed;      /* Efl_Sorted_Model_Data, of the children given out */
   Eo           *self;        /* a child: the object this is the data of */
   unsigned int *positions;   /* where each source index is shown, when valid */
   Eina_List    *waiting;     /* Efl_Sorted_Waiter, for the order being built */
   Efl_Sorted_Request *awaiting; /* the build, while it waits for values nobody has yet */
   const Efl_Model_Children_Event *announcing; /* the event this model raises */
   Efl_Model_Children_Changes changes; /* what the children shown changed by, not told of yet */
   Eina_List    *removed;     /* Efl_Sorted_Removed, made while a batch was raised */

   /* Efl_Model_Sort_Key *, most significant first. What the children are
      ordered by is `keys`, as they were when sort_update was last called;
      `described` is what has been asked for since, which changes nothing
      until the next sort_update. */
   Eina_Array   *keys;
   Eina_Array   *described;

   unsigned int  row_width;   /* how many values a row has: the keys it was made with */
   unsigned int  unannounced; /* how many rows the listeners were not told of */
   unsigned int  positions_count; /* how many source indices `positions` has room for */
   unsigned int  source_span; /* no row or added child is at or past this source index */
   unsigned int  told_prefix; /* the rows before this one are all announced */

   /* The index this child is presented at, when this object is one of the
      children rather than the model doing the sorting. */
   unsigned int  mapped;

   /* Changes whenever the children stop being the ones an order is being
      worked out for, so that an order being built can tell it was built from
      a set that has since changed. */
   unsigned int  generation;

   Eina_Bool     is_child : 1;
   Eina_Bool     moved : 1;      /* the last order put this child somewhere else */
   Eina_Bool     ordered : 1;    /* the rows fit the children and have stamped them */
   Eina_Bool     resort : 1;     /* sort_update was called: the next order is made from scratch */
   Eina_Bool     stamped : 1;    /* children were given an index by an order */
   Eina_Bool     watching : 1;
   Eina_Bool     positions_valid : 1;
   Eina_Bool     registered : 1; /* a child that is in `handed` of the model above */
   Eina_Bool     restamp : 1;    /* children given out may be elsewhere than they were told */
   Eina_Bool     building : 1;   /* the children are being fetched to be ordered */
   Eina_Bool     source_batched : 1; /* the source's batch told of its next count event */
   Eina_Bool     rebuilding : 1; /* the order is being worked out for the added or resorted children */
   Eina_Bool     source_shown : 1; /* children were handed out in the order of the source */
   Eina_Bool     unsorting : 1;  /* the keys are being cleared */
};

static unsigned int
_keys_count(Efl_Sorted_Model_Data *pd)
{
   return pd->keys ? eina_array_count(pd->keys) : 0;
}

/* qsort_r is not portable enough to rely on, so the comparison's context
 * travels in a file-scope pointer around a call that cannot yield. Sorting is
 * synchronous by construction -- every value is already read by the time
 * this runs -- so nothing can re-enter between the assignment and the sort. */
static Eina_Array *_sorting_keys;

/* Children the keys do not tell apart stay in the order the source has them,
 * so the same source always gives the same order. */
static int
_sort_rows_cb(const void *a, const void *b)
{
   const Efl_Sorted_Row *ra = a;
   const Efl_Sorted_Row *rb = b;
   int r;

   r = efl_model_sort_keys_compare_values(_sorting_keys, ra->values, rb->values);
   if (r) return r;

   return (ra->source > rb->source) - (ra->source < rb->source);
}

static void
_values_free(Eina_Value **values, unsigned int width)
{
   unsigned int i;

   if (!values) return;
   for (i = 0; i < width; i++)
     {
        eina_value_free(values[i]);
     }
   free(values);
}

static void
_rows_free(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Row *row;
   unsigned int i;

   if (!pd->rows) return;

   for (i = 0; i < eina_inarray_count(pd->rows); i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        _values_free(row->values, pd->row_width);
     }
   eina_inarray_free(pd->rows);
   pd->rows = NULL;
   pd->positions_valid = EINA_FALSE;
   pd->unannounced = 0;
   pd->told_prefix = 0;
}

static unsigned int
_rows_count(Efl_Sorted_Model_Data *pd)
{
   return pd->rows ? eina_inarray_count(pd->rows) : 0;
}

/* The order in hand stops being good: the next request for the children
 * puts it right, and until then the rows say what the listeners know. */
static void
_sorted_awaiting_kick(Efl_Sorted_Model_Data *pd);

static void
_order_stale(Efl_Sorted_Model_Data *pd)
{
   pd->ordered = EINA_FALSE;
   pd->generation++;
   _sorted_awaiting_kick(pd);
}

static void
_added_free(Efl_Sorted_Added *added)
{
   efl_unref(added->child);
   free(added);
}

static void
_added_flush(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Added *added;

   while (pd->added)
     {
        added = EINA_INLIST_CONTAINER_GET(pd->added, Efl_Sorted_Added);
        pd->added = eina_inlist_remove(pd->added, pd->added);
        _added_free(added);
     }
}

/* There is no order the listeners could be told the changes of: whatever is
 * announced from here on says 0, and the next request starts over. */
static void
_rows_drop(Efl_Sorted_Model_Data *pd)
{
   _rows_free(pd);
   _added_flush(pd);
   _order_stale(pd);
}

/* Where each source index is shown, as one pass over the rows: asking for
 * the row of one child is then a lookup, and not a walk over all of them.
 * What changes the rows or the source indices makes it be made again. */
static Eina_Bool
_rows_positions_make(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Row *row;
   unsigned int *positions;
   unsigned int i, span = 1, count = _rows_count(pd);

   if (pd->positions_valid) return EINA_TRUE;

   /* A child that came is behind the rows that were there, but not
      necessarily at the end of the source: the source indices reach past
      the number of rows until it is placed. */
   for (i = 0; i < count; i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        if (row->source >= span) span = row->source + 1;
     }

   positions = realloc(pd->positions, span * sizeof (unsigned int));
   if (!positions) return EINA_FALSE;

   for (i = 0; i < span; i++)
     {
        positions[i] = SORTED_NO_INDEX;
     }
   for (i = 0; i < count; i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        positions[row->source] = i;
     }

   pd->positions = positions;
   pd->positions_count = span;
   pd->positions_valid = EINA_TRUE;
   return EINA_TRUE;
}

static Efl_Sorted_Row *
_rows_find(Efl_Sorted_Model_Data *pd, unsigned int source, unsigned int *position)
{
   Efl_Sorted_Row *row;
   unsigned int i;

   if (_rows_positions_make(pd))
     {
        if (source >= pd->positions_count) return NULL;

        *position = pd->positions[source];
        if (*position == SORTED_NO_INDEX) return NULL;
        return eina_inarray_nth(pd->rows, *position);
     }

   for (i = 0; i < _rows_count(pd); i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        if (row->source != source) continue;

        *position = i;
        return row;
     }

   return NULL;
}

/* The index the row shown at `position` has for the listeners, which count
 * the rows they were told of and none of the others. */
static unsigned int
_rows_told_before(Efl_Sorted_Model_Data *pd, unsigned int position)
{
   Efl_Sorted_Row *row;
   unsigned int i, told = 0;

   if (!pd->unannounced) return position;

   // Rows are announced from the front, so the prefix only moves forward
   while (pd->told_prefix < position)
     {
        row = eina_inarray_nth(pd->rows, pd->told_prefix);
        if (!row->announced) break;
        pd->told_prefix++;
     }

   told = (pd->told_prefix < position) ? pd->told_prefix : position;
   for (i = told; i < position; i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        if (row->announced) told++;
     }

   return told;
}

// Where in the rows the one the listeners have at `index` is
static unsigned int
_rows_position_of_told(Efl_Sorted_Model_Data *pd, unsigned int index)
{
   Efl_Sorted_Row *row;
   unsigned int position, told = 0;

   if (!pd->unannounced) return index;

   for (position = 0; position < _rows_count(pd); position++)
     {
        row = eina_inarray_nth(pd->rows, position);
        if (!row->announced) continue;
        if (told++ == index) break;
     }

   return position;
}

/* A child came to or left the source at `source`: every child behind it is
 * one further or one closer. */
static void
_sources_shift(Efl_Sorted_Model_Data *pd, unsigned int source, int by, Eina_Bool inclusive)
{
   Efl_Sorted_Row *row;
   Efl_Sorted_Added *added;
   unsigned int i;

   // Nothing is at or behind it: a source filled row by row is followed in linear time
   if (source >= pd->source_span)
     {
        if (by > 0) pd->source_span = source + 1;
        return;
     }
   pd->source_span += by;

   pd->positions_valid = EINA_FALSE;
   for (i = 0; i < _rows_count(pd); i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        if ((row->source > source) || (inclusive && (row->source == source)))
          row->source += by;
     }
   EINA_INLIST_FOREACH(pd->added, added)
     {
        if ((added->source > source) || (inclusive && (added->source == source)))
          added->source += by;
     }
}

static void
_sorted_rebuild_start(Eo *obj, Efl_Sorted_Model_Data *pd);

static void
_added_announce(Eo *obj, Efl_Sorted_Model_Data *pd);

static unsigned int *
_rows_told_sources(Efl_Sorted_Model_Data *pd, unsigned int total, unsigned int *told);

static void
_rows_reorder_append(Efl_Sorted_Model_Data *pd, const unsigned int *sources,
                     unsigned int told, unsigned int total);

static void
_sorted_handed_announce(Efl_Sorted_Model_Data *pd);

static void
_sorted_stamp_child(Eo *child, unsigned int mapped);

/* The model that gave a child out lists it, so that the children it gave out
 * can be told where they are without being fetched again. */
static void
_sorted_handed_add(Eo *child, Efl_Sorted_Model_Data *cpd)
{
   Efl_Sorted_Model_Data *ppd;
   Eo *parent;

   if (cpd->registered) return;

   parent = efl_parent_get(child);
   if (!efl_isa(parent, EFL_SORTED_MODEL_CLASS)) return;

   ppd = efl_data_scope_get(parent, EFL_SORTED_MODEL_CLASS);
   cpd->self = child;
   ppd->handed = eina_inlist_append(ppd->handed, EINA_INLIST_GET(cpd));
   cpd->registered = EINA_TRUE;
}

/* The listeners have no index to go by for what changed: everything from the
 * first child on is told of as replaced. `by` is the number of children that
 * came, or went when negative. The source may count them already before it
 * tells of each, so what was told of is what the batches say. */
static void
_sorted_all_changed(Efl_Sorted_Model_Data *pd, int by)
{
   unsigned int count = _efl_model_children_changes_count(&pd->changes);

   if ((by < 0) && !count) return;
   _efl_model_children_changes_splice(&pd->changes, 0, count, count + by);
}

/* A child came to the source, so whatever order was worked out is about a
 * set that no longer exists.
 *
 * The event comes with the index the source uses, and whoever listens counts
 * the children as this model shows them. Where a child is shown is only
 * known once it is ordered with the others, so this model holds the event
 * back, and raises it itself from there (_added_announce) at the index
 * the child has by then. It is stopped here, before any other listener
 * hears it, which is why this runs ahead of all of them.
 *
 * With no order the listeners know of, there is no index to be exact about:
 * the event goes on at 0, and a listener takes it that everything from there
 * on may have moved. */
static void
_efl_sorted_model_child_added(void *data, const Efl_Event *event)
{
   Efl_Sorted_Model_Data *pd = data;
   Efl_Model_Children_Event *ev = event->info;
   Efl_Sorted_Added *added;

   if (ev == pd->announcing) return;

   _order_stale(pd);
   if (!_keys_count(pd)) return;

   if (!pd->rows)
     {
        ev->index = 0;
        _sorted_all_changed(pd, 1);
        return;
     }

   added = calloc(1, sizeof (Efl_Sorted_Added));
   if (!added)
     {
        _rows_drop(pd);
        ev->index = 0;
        _sorted_all_changed(pd, 1);
        return;
     }

   _sources_shift(pd, ev->index, 1, EINA_TRUE);

   added->child = efl_ref(ev->child);
   added->source = ev->index;
   pd->added = eina_inlist_append(pd->added, EINA_INLIST_GET(added));

   efl_event_callback_stop(event->object);
   _sorted_rebuild_start(event->object, pd);
}

/* A child left the source. A child the listeners were told of goes where they
 * know it, and the order they know is kept in step for the next one. One they
 * were not told of yet goes without a word: they never heard of it.
 *
 * The order is still the right one for the children that are left, so it is
 * not worked out again: the children given out are told where they are the
 * next time they are asked for. What is being worked out at the moment is
 * about children of which one is gone, and starts over. */
static void
_efl_sorted_model_child_removed(void *data, const Efl_Event *event)
{
   Efl_Sorted_Model_Data *pd = data;
   Efl_Model_Children_Event *ev = event->info;
   Efl_Sorted_Row *row;
   Efl_Sorted_Added *added;
   unsigned int source = ev->index;
   unsigned int position = 0;
   Eina_Bool waiting = EINA_FALSE;

   if (ev == pd->announcing) return;

   pd->generation++;
   _sorted_awaiting_kick(pd);
   if (!_keys_count(pd)) return;

   if (!pd->rows)
     {
        ev->index = 0;
        _sorted_all_changed(pd, -1);
        return;
     }

   row = _rows_find(pd, source, &position);
   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (added->source != source) continue;
        pd->added = eina_inlist_remove(pd->added, EINA_INLIST_GET(added));
        _added_free(added);
        waiting = EINA_TRUE;
        break;
     }

   if (row && row->announced)
     {
        ev->index = _rows_told_before(pd, position);
        _sorted_stamp_child(ev->child, ev->index);
        _efl_model_children_changes_splice(&pd->changes, ev->index, 1, 0);
     }
   else if (row || waiting)
     {
        efl_event_callback_stop(event->object);
     }
   else
     {
        ev->index = 0;
        _sorted_all_changed(pd, -1);
     }

   if (row)
     {
        if (!row->announced) pd->unannounced--;
        _values_free(row->values, pd->row_width);
        eina_inarray_remove_at(pd->rows, position);
        pd->positions_valid = EINA_FALSE;
        if (position < pd->told_prefix) pd->told_prefix--;
     }

   _sources_shift(pd, source, -1, EINA_FALSE);
   if (pd->handed) pd->restamp = EINA_TRUE;

   // In the middle of a batch: told of just before the one it goes with
   if (pd->changes.raising && pd->changes.steps)
     {
        Efl_Sorted_Removed *later = malloc(sizeof (Efl_Sorted_Removed));

        if (!later) return;
        later->child = efl_ref(ev->child);
        later->index = ev->index;
        pd->removed = eina_list_append(pd->removed, later);
        efl_event_callback_stop(event->object);
     }
}

/* Ahead of the listeners of a batch: the rows removed while the one before
 * was raised are told of one by one, as the others were. */
static void
_efl_sorted_model_removed_replay(void *data, const Efl_Event *event)
{
   Efl_Sorted_Model_Data *pd = data;
   Efl_Sorted_Removed *later;

   while (pd->removed)
     {
        const Efl_Model_Children_Event *outer = pd->announcing;
        Efl_Model_Children_Event ev;

        later = eina_list_data_get(pd->removed);
        pd->removed = eina_list_remove_list(pd->removed, pd->removed);
        ev.child = later->child;
        ev.index = later->index;

        pd->announcing = &ev;
        efl_event_callback_call(event->object, EFL_MODEL_EVENT_CHILD_REMOVED, &ev);
        pd->announcing = outer;

        efl_unref(later->child);
        free(later);
     }
}

static unsigned int
_efl_sorted_model_efl_model_children_count_get(const Eo *obj, Efl_Sorted_Model_Data *pd)
{
   if (!_keys_count(pd))
     return efl_model_children_count_get(efl_super(obj, EFL_SORTED_MODEL_CLASS));

   // While a batch is raised, the children it describes
   if (pd->changes.raising) return pd->changes.count;
   return _efl_model_children_changes_count(&pd->changes);
}

/* A change from a listener of a child,added must not raise the batch that child
 * is part of before all the listeners had the event: _added_announce() does,
 * once they did, with the change in it. */
static Eina_Bool
_sorted_changes_raise(Efl_Sorted_Model_Data *pd, Eo *obj)
{
   if (pd->announcing && !pd->changes.raising) return EINA_FALSE;
   return _efl_model_children_changes_raise(&pd->changes, obj);
}

// The children the source had at these indices are elsewhere in it now
static void
_sources_reorder(Efl_Sorted_Model_Data *pd, const Efl_Model_Children_Step *step)
{
   const unsigned int *moved = step->moved.mem;
   Efl_Sorted_Row *row;
   Efl_Sorted_Added *added;
   unsigned int i;

   for (i = 0; i < _rows_count(pd); i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        if ((row->source >= step->index) && ((row->source - step->index) < step->removed))
          row->source = moved[row->source - step->index];
     }
   EINA_INLIST_FOREACH(pd->added, added)
     {
        if ((added->source >= step->index) && ((added->source - step->index) < step->removed))
          added->source = moved[added->source - step->index];
     }
   pd->positions_valid = EINA_FALSE;

   // What is being worked out was read from the children where they were
   pd->generation++;
   _sorted_awaiting_kick(pd);
}

/* With an order, the batch of the source is in its indices and not passed on:
 * the one in this model's indices is raised in its place. Without one, this
 * model shows the children where the source has them, and the batch is its
 * own. */
static void
_efl_sorted_model_source_children_changed(void *data, const Efl_Event *event)
{
   Eo *obj = data;
   Efl_Sorted_Model_Data *pd = efl_data_scope_get(obj, EFL_SORTED_MODEL_CLASS);

   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int i;

   pd->source_batched = _efl_model_children_steps_count_changed(steps);

   if (!_keys_count(pd))
     {
        _efl_model_children_changes_append(&pd->changes, steps);
     }
   else
     {
        // The splices were followed one by one already, the reorders are only here
        for (i = 0; i < EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step); i++)
          {
             if (step[i].moved.len) _sources_reorder(pd, step + i);
          }
     }
   _sorted_changes_raise(pd, obj);
}

/* With an order, the count is this model's own, and told of with its batches.
 * An event of the source that no batch came before means its children changed
 * in an unknown way: the order is dropped and they are all told of as
 * replaced, or, with no order yet, the count becomes known. Without an order
 * the count is the one of the source, and so is the event. */
static void
_efl_sorted_model_source_count_changed(void *data, const Efl_Event *event EINA_UNUSED)
{
   Eo *obj = data;
   Efl_Sorted_Model_Data *pd = efl_data_scope_get(obj, EFL_SORTED_MODEL_CLASS);
   Eina_Bool batched = pd->source_batched;
   unsigned int count, told;

   pd->source_batched = EINA_FALSE;
   if (!_keys_count(pd))
     {
        _sorted_changes_raise(pd, obj);
     }
   else
     {
        // A source without batches: what is pending is raised here, count and all
        if (_sorted_changes_raise(pd, obj)) return;
        // Rows waiting for their place are told of by the batch placing them
        if (batched || pd->added) return;

        count = efl_model_children_count_get(efl_super(obj, EFL_SORTED_MODEL_CLASS));
        if (pd->rows)
          {
             told = _efl_model_children_changes_count(&pd->changes);
             _rows_drop(pd);
             _efl_model_children_changes_splice(&pd->changes, 0, told, count);
             // A count that changes is told of with the batch
             if (_efl_model_children_changes_raise(&pd->changes, obj) && (told != count))
               return;
          }
        else
          {
             pd->changes.count = count;
          }
     }

   efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

EFL_CALLBACKS_ARRAY_DEFINE(sorted_callbacks,
                           { EFL_MODEL_EVENT_CHILD_ADDED, _efl_sorted_model_child_added },
                           { EFL_MODEL_EVENT_CHILD_REMOVED, _efl_sorted_model_child_removed });

EFL_CALLBACKS_ARRAY_DEFINE(sorted_source_callbacks,
                           { EFL_MODEL_EVENT_CHILDREN_CHANGED, _efl_sorted_model_source_children_changed },
                           { EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _efl_sorted_model_source_count_changed });

static void
_efl_sorted_model_efl_ui_view_model_set(Eo *obj, Efl_Sorted_Model_Data *pd,
                                        Efl_Model *model)
{
   Eina_Bool unset = !efl_ui_view_model_get(obj);

   efl_ui_view_model_set(efl_super(obj, EFL_SORTED_MODEL_CLASS), model);
   if (!unset || !model || (efl_ui_view_model_get(obj) != model)) return;

   // Keys given before there was a source: what is counted is what it has
   if (_keys_count(pd))
     pd->changes.count = efl_model_children_count_get(efl_super(obj, EFL_SORTED_MODEL_CLASS));

   // Heard from here, not passed on by the composite this model is
   _efl_composite_model_announces_own(obj, EINA_TRUE);
   efl_event_callback_array_priority_add(model, sorted_source_callbacks(),
                                         EFL_CALLBACK_PRIORITY_BEFORE, obj);
}

static void
_efl_sorted_model_efl_object_invalidate(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   if (pd->registered)
     {
        Eo *parent = efl_parent_get(obj);

        if (efl_isa(parent, EFL_SORTED_MODEL_CLASS))
          {
             Efl_Sorted_Model_Data *ppd = efl_data_scope_get(parent, EFL_SORTED_MODEL_CLASS);

             ppd->handed = eina_inlist_remove(ppd->handed, EINA_INLIST_GET(pd));
          }
        pd->registered = EINA_FALSE;
     }

   efl_invalidate(efl_super(obj, EFL_SORTED_MODEL_CLASS));
}

static Efl_Object *
_efl_sorted_model_efl_object_constructor(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   obj = efl_constructor(efl_super(obj, EFL_SORTED_MODEL_CLASS));
   if (!obj) return NULL;

   pd->watching = efl_event_callback_array_priority_add(obj, sorted_callbacks(),
                                                        SORTED_FIRST, pd);
   efl_event_callback_priority_add(obj, EFL_MODEL_EVENT_CHILDREN_CHANGED, SORTED_FIRST,
                                   _efl_sorted_model_removed_replay, pd);
   return obj;
}

static void
_efl_sorted_model_efl_sortable_model_sort_key_append(Eo *obj EINA_UNUSED,
                                                     Efl_Sorted_Model_Data *pd,
                                                     const char *property,
                                                     Eina_Bool descending,
                                                     Eina_Bool natural)
{
   if (!pd->described) pd->described = _efl_model_sort_keys_new();
   _efl_model_sort_keys_append(pd->described, property, descending, natural);
}

static void
_efl_sorted_model_efl_sortable_model_sort_keys_clear(Eo *obj EINA_UNUSED,
                                                     Efl_Sorted_Model_Data *pd)
{
   _efl_model_sort_keys_clear(pd->described);
}

static Eina_Value
_sorted_update_deferred(Eo *obj, void *data EINA_UNUSED, const Eina_Value v)
{
   efl_sortable_model_sort_update(obj);
   return v;
}

static int
_rows_source_cmp(const void *a, const void *b)
{
   const Efl_Sorted_Row *ra = a;
   const Efl_Sorted_Row *rb = b;

   return (ra->source > rb->source) - (ra->source < rb->source);
}

/* The rows go back to the order of the source, told of as a re-sort is: the
 * reorder on its own, then the rows that were waiting for their place. The
 * keys are still the old ones meanwhile, so that whoever asks from a listener
 * of the reorder is answered what was told. */
static void
_sorted_source_order(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Added *added;
   Efl_Sorted_Row *row;
   unsigned int *sources;
   unsigned int i, known;

   sources = _rows_told_sources(pd, pd->source_span, &known);
   eina_inarray_sort(pd->rows, _rows_source_cmp);
   pd->positions_valid = EINA_FALSE;
   pd->told_prefix = 0;
   if (sources)
     {
        _rows_reorder_append(pd, sources, known, pd->source_span);
        // They know the order of the source from here on
        pd->source_shown = EINA_TRUE;
        free(sources);
     }
   pd->ordered = EINA_TRUE;
   _efl_model_children_changes_raise(&pd->changes, obj);
   // A listener asked for another order, which has the rows now
   if (!pd->unsorting) return;

   EINA_INLIST_FOREACH(pd->added, added)
     {
        Efl_Sorted_Row new_row = { .source = added->source };

        if (added->placed) continue;
        for (i = 0; i < _rows_count(pd); i++)
          {
             row = eina_inarray_nth(pd->rows, i);
             if (row->source > added->source) break;
          }
        if (i < _rows_count(pd))
          {
             if (!eina_inarray_insert_at(pd->rows, i, &new_row)) continue;
          }
        else if (eina_inarray_push(pd->rows, &new_row) < 0)
          {
             continue;
          }
        added->placed = EINA_TRUE;
        pd->unannounced++;
        pd->positions_valid = EINA_FALSE;
        pd->told_prefix = 0;
     }
   _added_announce(obj, pd);
}

// The order asked for is the one the model goes by from here on
static void
_sorted_keys_take(Efl_Sorted_Model_Data *pd)
{
   _efl_model_sort_keys_free(pd->keys);
   pd->keys = _efl_model_sort_keys_copy(pd->described);
   pd->changes.owns_count = !!_keys_count(pd);
}

/* The keys are gone: the model shows the children where the source has
 * them. */
static void
_sorted_unsort(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Model_Data *cpd;

   _order_stale(pd);
   pd->resort = EINA_FALSE;
   if (pd->rows)
     {
        pd->unsorting = EINA_TRUE;
        _sorted_source_order(obj, pd);
        if (!pd->unsorting)
          {
             if (pd->resort || pd->added) _sorted_rebuild_start(obj, pd);
             return;
          }
        pd->unsorting = EINA_FALSE;
     }
   _sorted_keys_take(pd);
   _rows_drop(pd);

   EINA_INLIST_FOREACH(pd->handed, cpd)
     {
        unsigned int source = efl_composite_model_index_get(efl_super(cpd->self, EFL_SORTED_MODEL_CLASS));

        cpd->moved = (source != SORTED_NO_INDEX) && (source != cpd->mapped);
        cpd->is_child = EINA_FALSE;
     }
   _sorted_handed_announce(pd);
   pd->stamped = EINA_FALSE;
}

static void
_efl_sorted_model_efl_sortable_model_sort_update(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   // A change asked while a batch is raised is made once it is over
   if (pd->changes.raising && (!pd->described || !eina_array_count(pd->described)))
     {
        efl_future_then(obj, efl_loop_job(efl_loop_get(obj)),
                        .success = _sorted_update_deferred);
        return;
     }

   pd->unsorting = EINA_FALSE;
   if (!_keys_count(pd))
     {
        // What the listeners count, from here on kept by the batches
        if (efl_ui_view_model_get(obj))
          pd->changes.count = efl_model_children_count_get(efl_super(obj, EFL_SORTED_MODEL_CLASS));
        // (a build that lost its keys on the way may have left rows)
        _rows_free(pd);
     }

   if (!pd->described || !eina_array_count(pd->described))
     {
        _sorted_unsort(obj, pd);
        return;
     }

   _sorted_keys_take(pd);
   _order_stale(pd);

   /* The rows stay what the listeners know until the new order is worked out,
      which tells them where each child went. If they know none, it is worked
      out when the children are asked for. */
   pd->resort = EINA_TRUE;
   if ((pd->rows || pd->source_shown) && _efl_model_children_changes_count(&pd->changes))
     _sorted_rebuild_start(obj, pd);
}

/* Whichever of the two applies, and a reference to it.
 *
 * A model that can order its own children says so by implementing the
 * interface, and then it is its own answer -- there is nothing for a wrapper
 * to add, and a wrapper would make it fetch every child through a second
 * layer to do what it could have done itself. One that cannot gets wrapped.
 * The caller does not find out which, which is the point: a model gaining the
 * interface later is then an improvement everywhere rather than a change
 * every caller has to make. */
static Efl_Model *
_efl_sorted_model_wrap(Efl_Object *parent, Efl_Model *model)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(model, NULL);

   if (efl_isa(model, EFL_SORTABLE_MODEL_INTERFACE))
     return efl_ref(model);

   /* Volatile, so the reference handed back is the one that matters: letting
      go of it takes the wrapper with it rather than leaving it parented to
      something longer-lived and still pointing at a listing that has been
      replaced. */
   return efl_add_ref(EFL_SORTED_MODEL_CLASS, parent,
                      efl_ui_view_model_set(efl_added, model),
                      efl_loop_model_volatile_make(efl_added));
}

/* A request for children that arrived while the order was being built, and
 * waits for it rather than building it a second time. */
typedef struct _Efl_Sorted_Waiter Efl_Sorted_Waiter;
struct _Efl_Sorted_Waiter
{
   Eina_Promise          *promise;
   Efl_Sorted_Model_Data *pd;
};

static void
_efl_sorted_model_efl_object_destructor(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Waiter *waiter;
   Eo *source = efl_ui_view_model_get(obj);

   if (source)
     efl_event_callback_array_del(source, sorted_source_callbacks(), obj);

   if (pd->watching)
     efl_event_callback_array_del(obj, sorted_callbacks(), pd);

   _efl_model_sort_keys_free(pd->keys);
   pd->keys = NULL;
   _efl_model_sort_keys_free(pd->described);
   pd->described = NULL;

   while (pd->removed)
     {
        Efl_Sorted_Removed *later = eina_list_data_get(pd->removed);

        pd->removed = eina_list_remove_list(pd->removed, pd->removed);
        efl_unref(later->child);
        free(later);
     }
   _rows_free(pd);
   free(pd->positions);
   pd->positions = NULL;
   _added_flush(pd);
   _efl_model_children_changes_clear(&pd->changes);
   EINA_LIST_FREE(pd->waiting, waiter)
     {
        eina_promise_reject(waiter->promise, ECANCELED);
        free(waiter);
     }

   efl_destructor(efl_super(obj, EFL_SORTED_MODEL_CLASS));
}

/* What a build is made of, and which of the futures it is made of still
 * need it: it lives until the last of them is gone, whichever way each ends,
 * and `ended` says the build is over for the ones that are not. */
struct _Efl_Sorted_Request
{
   Eo                    *obj;
   Efl_Sorted_Model_Data *pd;
   Eina_Promise          *kick;       /* ends the wait for values, while there is one */
   Efl_Sorted_Row        *work;       /* the rows that need their values read */
   Eo                   **work_child; /* the child of each row of work, when none was fetched */
   Eina_Value             children;   /* every child of the source, once they arrived */
   unsigned int           start;
   unsigned int           count;
   unsigned int           total;      /* how many children the source has */
   unsigned int           work_count;
   unsigned int           width;      /* how many values each of the rows has */
   unsigned int           generation;
   unsigned int           refs;
   Eina_Error             error;
   Eina_Bool              full : 1;   /* every row is made again, and not only the added ones: the
                                          children are fetched, and fetched only then */
   Eina_Bool              done : 1;
   Eina_Bool              ended : 1;  /* what waited for the build has been told */
};

/* Attach the presented index to a child, so that it can answer "which one am
 * I" with the position it is shown at rather than the one it came from.
 * Whether that moved it is left in the child for whoever tells it: it moved
 * when it is not where it last reported itself, which is the position it
 * was stamped with, or the one its source has it at if it never was. */
static void
_sorted_stamp_child(Eo *child, unsigned int mapped)
{
   Efl_Sorted_Model_Data *cpd;
   unsigned int shown;

   if (!child || !efl_isa(child, EFL_SORTED_MODEL_CLASS)) return;

   cpd = efl_data_scope_get(child, EFL_SORTED_MODEL_CLASS);
   if (!cpd) return;

   _sorted_handed_add(child, cpd);
   if (cpd->is_child)
     shown = cpd->mapped;
   else
     shown = efl_composite_model_index_get(efl_super(child, EFL_SORTED_MODEL_CLASS));
   if ((shown != SORTED_NO_INDEX) && (shown != mapped)) cpd->moved = EINA_TRUE;
   cpd->is_child = EINA_TRUE;
   cpd->mapped = mapped;
}

static void
_sorted_announce_moved(Eo *child)
{
   Efl_Sorted_Model_Data *cpd = efl_data_scope_get(child, EFL_SORTED_MODEL_CLASS);

   if (!cpd || !cpd->moved) return;
   cpd->moved = EINA_FALSE;
   efl_model_properties_changed(child, EFL_COMPOSITE_MODEL_CHILD_INDEX);
}

/* Every child that was given out is where the rows show it, whether it
 * moved or not: the ones that are elsewhere than they last said are marked,
 * and _sorted_handed_announce tells of them. Nothing is fetched. */
static void
_sorted_handed_restamp(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Model_Data *cpd;
   Efl_Sorted_Row *row;
   unsigned int source, position;

   pd->restamp = EINA_FALSE;
   EINA_INLIST_FOREACH(pd->handed, cpd)
     {
        source = efl_composite_model_index_get(efl_super(cpd->self, EFL_SORTED_MODEL_CLASS));
        if (source == SORTED_NO_INDEX) continue;

        row = _rows_find(pd, source, &position);
        if (!row || !row->announced) continue;

        _sorted_stamp_child(cpd->self, _rows_told_before(pd, position));
     }
}

/* A listener may do anything to the children it is told of, so the ones to
 * tell are held first. */
static void
_sorted_handed_announce(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Model_Data *cpd;
   Eina_Array moved;
   Eo *child;
   unsigned int i;

   eina_array_step_set(&moved, sizeof (Eina_Array), 8);
   EINA_INLIST_FOREACH(pd->handed, cpd)
     {
        if (!cpd->moved) continue;
        eina_array_push(&moved, efl_ref(cpd->self));
     }

   for (i = 0; i < eina_array_count(&moved); i++)
     {
        child = eina_array_data_get(&moved, i);
        _sorted_announce_moved(child);
        efl_unref(child);
     }
   eina_array_flush(&moved);
}

static Eina_Value
_sorted_stamp_index(Eo *o, void *data, const Eina_Value v)
{
   Efl_Sorted_Model_Data *pd = efl_data_scope_get(o, EFL_SORTED_MODEL_CLASS);
   unsigned int mapped = (unsigned int)(uintptr_t) data;
   unsigned int i, len;
   Eo *target = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        break;
     }

   /* Children may have come or gone since this one was asked for: where it
    * is shown is what the rows say now. */
   if (target && efl_isa(target, EFL_SORTED_MODEL_CLASS))
     {
        unsigned int source, position;
        Efl_Sorted_Row *row;

        source = efl_composite_model_index_get(efl_super(target, EFL_SORTED_MODEL_CLASS));
        if (source != SORTED_NO_INDEX)
          {
             row = _rows_find(pd, source, &position);
             if (row && row->announced) mapped = _rows_told_before(pd, position);
          }
     }

   _sorted_stamp_child(target, mapped);

   return eina_value_object_init(target);
}

/* The keys are gone, and the children answered are where the source has
 * them: the ones an order had put elsewhere are no longer there. */
static Eina_Value
_sorted_unstamp(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eo *child = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Efl_Sorted_Model_Data *cpd;
        unsigned int source;

        if (!child || !efl_isa(child, EFL_SORTED_MODEL_CLASS)) continue;
        cpd = efl_data_scope_get(child, EFL_SORTED_MODEL_CLASS);
        if (!cpd || !cpd->is_child) continue;

        cpd->is_child = EINA_FALSE;
        source = efl_composite_model_index_get(efl_super(child, EFL_SORTED_MODEL_CLASS));
        if ((source != SORTED_NO_INDEX) && (source != cpd->mapped))
          efl_model_properties_changed(child, EFL_COMPOSITE_MODEL_CHILD_INDEX);
     }

   return v;
}

/* Hand back the slice the caller asked for, translated through the order.
 * `told` says that start counts the children the listeners were told of, and
 * not the ones that wait for their child,added. */
static Eina_Future *
_slice_fetch(Eo *obj, Efl_Sorted_Model_Data *pd,
             unsigned int start, unsigned int count, Eina_Bool told)
{
   Efl_Sorted_Row *row;
   Eina_Future **r;
   Eina_Future *f;
   unsigned int i, position, rows = _rows_count(pd);

   if (told) rows -= pd->unannounced;
   if ((uint64_t) start + (uint64_t) count > (uint64_t) rows)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   r = calloc(count + 1, sizeof (Eina_Future *));
   if (!r) return efl_loop_future_rejected(obj, ENOMEM);

   position = told ? _rows_position_of_told(pd, start) : start;
   for (i = 0; i < count; i++, position++)
     {
        row = eina_inarray_nth(pd->rows, position);
        while (told && !row->announced)
          {
             row = eina_inarray_nth(pd->rows, ++position);
          }
        r[i] = efl_model_children_slice_get(efl_super(obj, EFL_SORTED_MODEL_CLASS),
                                            row->source, 1);
        r[i] = efl_future_then(obj, r[i], .success_type = EINA_VALUE_TYPE_ARRAY,
                               .success = _sorted_stamp_index,
                               .data = (void *)(uintptr_t)(start + i));
     }
   r[i] = EINA_FUTURE_SENTINEL;

   f = efl_future_then(obj, eina_future_all_array(r), .success = _efl_future_all_repack);
   free(r);

   return f;
}

/* The next child that came without the source saying which it is (the child
 * of an event is optional), from `from` on: the ones the order is made for
 * and that are not placed yet. */
static Efl_Sorted_Added *
_added_unnamed_next(Eina_Inlist *from)
{
   Efl_Sorted_Added *added;

   EINA_INLIST_FOREACH(from, added)
     {
        if (!added->placed && !added->child) return added;
     }

   return NULL;
}

static unsigned int
_added_unnamed_count(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Added *added;
   unsigned int n = 0;

   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (!added->placed && !added->child) n++;
     }

   return n;
}

static Efl_Sorted_Added *
_added_next_placed(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Added *added;

   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (added->placed) return added;
     }

   return NULL;
}

static const unsigned int *_sorting_positions;

static int
_added_position_cmp(const void *a, const void *b)
{
   const Efl_Sorted_Added *aa = EINA_INLIST_CONTAINER_GET(a, Efl_Sorted_Added);
   const Efl_Sorted_Added *ab = EINA_INLIST_CONTAINER_GET(b, Efl_Sorted_Added);
   unsigned int pa, pb;

   // The ones without a place keep theirs, behind the ones that have one
   pa = aa->placed ? _sorting_positions[aa->source] : SORTED_NO_INDEX;
   pb = ab->placed ? _sorting_positions[ab->source] : SORTED_NO_INDEX;

   return (pa > pb) - (pa < pb);
}

/* The children that wait are told of in the order they are shown, so that
 * each splice of the batch goes behind the ones before it. */
static void
_added_sort(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Added *added;

   if (!pd->added || !_rows_positions_make(pd)) return;

   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (added->placed && (added->source >= pd->positions_count)) return;
     }

   _sorting_positions = pd->positions;
   pd->added = eina_inlist_sort(pd->added, _added_position_cmp);
   _sorting_positions = NULL;
}

/* Raises child,added for every child that waits for it, one after the other:
 * each at the index it has among the children that were told of before it,
 * which is looked at as its turn comes, as a listener that adds or removes
 * a child in between changes it. A listener may ask for the children from
 * here, so this is done once nothing is half done. */
static void
_added_announce(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   const Efl_Model_Children_Event *outer = pd->announcing;
   Efl_Sorted_Added *added;
   Efl_Sorted_Row *row;
   unsigned int position;

   _added_sort(pd);
   while ((added = _added_next_placed(pd)))
     {
        Efl_Model_Children_Event ev;

        pd->added = eina_inlist_remove(pd->added, EINA_INLIST_GET(added));

        row = _rows_find(pd, added->source, &position);
        if (!row)
          {
             ERR("A child that waits to be announced has no place in the order.");
             _added_free(added);
             continue;
          }

        ev.child = added->child;
        ev.index = _rows_told_before(pd, position);
        row->announced = EINA_TRUE;
        pd->unannounced--;
        _efl_model_children_changes_splice(&pd->changes, ev.index, 0, 1);

        pd->announcing = &ev;
        efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILD_ADDED, &ev);
        pd->announcing = outer;

        _added_free(added);
     }

   _efl_model_children_changes_raise(&pd->changes, obj);
}

/* Reads what a child says for each key. A key whose value is not known yet
 * (error:EAGAIN) is waited for through `ready`, when there is one; every
 * other error, and a property the child does not have, leave it NULL. */
static void
_row_values_read(Eina_Array *keys, Eo *child, Eina_Value **values, Eina_Array *ready)
{
   Efl_Model_Sort_Key *key;
   Eina_Array_Iterator it;
   unsigned int i;

   EINA_ARRAY_ITER_NEXT(keys, i, key, it)
     {
        Eina_Value *value;
        Eina_Error err = 0;

        if (values[i]) continue;

        value = efl_model_property_get(child, key->property);
        if (eina_value_type_get(value) != EINA_VALUE_TYPE_ERROR)
          {
             values[i] = value;
             continue;
          }

        eina_value_get(value, &err);
        eina_value_free(value);
        if ((err == EAGAIN) && ready)
          eina_array_push(ready, efl_model_property_ready_get(child, key->property));
     }
}

/* Whatever way a wait for a property ends, it is over: the value is read
 * again once all of them are, and what is not there then is not there. */
static Eina_Value
_sorted_key_settled(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Error error EINA_UNUSED)
{
   return eina_value_uint_init(0);
}

static void
_request_work_child_free(Efl_Sorted_Request *req)
{
   unsigned int i;

   if (!req->work_child) return;

   for (i = 0; i < req->work_count; i++)
     {
        efl_unref(req->work_child[i]);
     }
   free(req->work_child);
   req->work_child = NULL;
}

static void
_request_work_free(Efl_Sorted_Request *req)
{
   unsigned int i;

   for (i = 0; i < req->work_count; i++)
     {
        _values_free(req->work[i].values, req->width);
     }
   _request_work_child_free(req);
   free(req->work);
   req->work = NULL;
   req->work_count = 0;
}

static void
_sorted_request_unref(Efl_Sorted_Request *req)
{
   if (--req->refs) return;

   _request_work_free(req);
   eina_value_flush(&req->children);
   free(req);
}

static void
_sorted_request_release(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead EINA_UNUSED)
{
   _sorted_request_unref(data);
}

/* Whether the order is made from scratch, or the children that came are put
 * in the one there is: from scratch when there is no order to add to, or
 * sort_update was called, or what is there does not fit the children. */
static Eina_Bool
_request_is_full(Efl_Sorted_Model_Data *pd, unsigned int total)
{
   Efl_Sorted_Added *added;
   Efl_Sorted_Row *row;
   unsigned int i, n = 0;

   if (!pd->rows || pd->resort) return EINA_TRUE;

   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (!added->placed) n++;
     }

   if (_rows_count(pd) + n != total) return EINA_TRUE;
   for (i = 0; i < _rows_count(pd); i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        if (row->source >= total) return EINA_TRUE;
     }

   return EINA_FALSE;
}

/* Which rows have to be made, and with what values: all of them when the
 * order is made from scratch, and the ones that wait to be announced
 * otherwise. */
static Eina_Bool
_request_work_prepare(Efl_Sorted_Request *req, unsigned int total)
{
   Efl_Sorted_Model_Data *pd = req->pd;
   Efl_Sorted_Added *added;
   unsigned int i, n = 0;

   req->width = _keys_count(pd);

   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (!added->placed) n++;
     }

   req->work_count = req->full ? total : n;
   if (!req->work_count) return EINA_TRUE;

   req->work = calloc(req->work_count, sizeof (Efl_Sorted_Row));
   if (!req->work)
     {
        req->work_count = 0;
        return EINA_FALSE;
     }

   n = 0;
   if (req->full)
     {
        for (i = 0; i < total; i++)
          {
             req->work[i].source = i;
          }
     }
   else
     {
        EINA_INLIST_FOREACH(pd->added, added)
          {
             if (!added->placed) req->work[n++].source = added->source;
          }
     }

   for (i = 0; i < req->work_count; i++)
     {
        req->work[i].values = calloc(req->width, sizeof (Eina_Value *));
        if (!req->work[i].values)
          {
             /* Only what was made is given back */
             req->work_count = i;
             return EINA_FALSE;
          }
     }

   if (req->full) return EINA_TRUE;

   /* The children are the ones the source told of, which are held. */
   req->work_child = calloc(req->work_count, sizeof (Eo *));
   if (!req->work_child) return EINA_FALSE;

   n = 0;
   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (!added->placed) req->work_child[n++] = efl_ref(added->child);
     }

   return EINA_TRUE;
}

/* The children of the source, as a plain array. */
static Eo **
_request_children_array(Efl_Sorted_Request *req, unsigned int *total)
{
   unsigned int i, len;
   Eo *target = NULL;
   Eo **children;

   *total = eina_value_array_count(&req->children);
   children = calloc(*total ? *total : 1, sizeof (Eo *));
   if (!children) return NULL;

   EINA_VALUE_ARRAY_FOREACH(&req->children, len, i, target)
     {
        children[i] = target;
     }

   return children;
}

/* The child a row to make is for: the source has it at the index the row
 * has, unless the children were not fetched, and the source told of it. */
static Eo *
_request_work_child(Efl_Sorted_Request *req, Eo **children, unsigned int i)
{
   return req->full ? children[req->work[i].source] : req->work_child[i];
}

/* Read what the rows to make say for each key. A future for the ones that
 * are not known yet, or NULL when there is nothing to wait for. */
static Eina_Future *
_request_work_read(Efl_Sorted_Request *req, Eo **children)
{
   Eina_Future **all;
   Eina_Future *f;
   Eina_Array *ready;
   unsigned int i;

   ready = eina_array_new(16);
   if (!ready) return NULL;

   for (i = 0; i < req->work_count; i++)
     {
        _row_values_read(req->pd->keys, _request_work_child(req, children, i),
                         req->work[i].values, ready);
     }

   if (!eina_array_count(ready))
     {
        eina_array_free(ready);
        return NULL;
     }

   all = calloc(eina_array_count(ready) + 1, sizeof (Eina_Future *));
   if (!all)
     {
        /* No way to wait: what is not known is not there. */
        while (eina_array_count(ready))
          {
             eina_future_cancel(eina_array_pop(ready));
          }
        eina_array_free(ready);
        return NULL;
     }

   for (i = 0; i < eina_array_count(ready); i++)
     {
        all[i] = efl_future_then(req->obj, eina_array_data_get(ready, i),
                                 .error = _sorted_key_settled);
     }
   all[i] = EINA_FUTURE_SENTINEL;

   f = eina_future_all_array(all);
   free(all);
   eina_array_free(ready);

   return f;
}

/* The sources of the rows the listeners know, in the order they know them,
 * which is the one of the source as long as there was no other. NULL when
 * there is nothing they could tell a new order by. */
static unsigned int *
_rows_told_sources(Efl_Sorted_Model_Data *pd, unsigned int total, unsigned int *told)
{
   Efl_Sorted_Row *row;
   unsigned int *sources;
   unsigned int i, n = 0;

   *told = _efl_model_children_changes_count(&pd->changes);
   if (!*told) return NULL;
   if (!pd->rows && (!pd->source_shown || (*told != total))) return NULL;
   if (pd->rows && (*told != (_rows_count(pd) - pd->unannounced))) return NULL;

   sources = malloc(*told * sizeof (unsigned int));
   if (!sources) return NULL;

   if (!pd->rows)
     {
        for (i = 0; i < *told; i++)
          {
             sources[i] = i;
          }
        return sources;
     }

   for (i = 0; i < _rows_count(pd); i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        if (row->announced) sources[n++] = row->source;
     }

   return sources;
}

// Appends the reorder from the order the listeners knew to the one of the rows
static void
_rows_reorder_append(Efl_Sorted_Model_Data *pd, const unsigned int *sources,
                     unsigned int told, unsigned int total)
{
   Efl_Sorted_Row *row;
   unsigned int *now, *moved;
   unsigned int i, n = 0;

   now = malloc(total * sizeof (unsigned int));
   moved = malloc(told * sizeof (unsigned int));
   if (!now || !moved) goto end;

   for (i = 0; i < _rows_count(pd); i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        if (row->announced) now[row->source] = n++;
     }
   for (i = 0; i < told; i++)
     {
        moved[i] = now[sources[i]];
     }
   _efl_model_children_changes_reorder(&pd->changes, 0, moved, told);

 end:
   free(now);
   free(moved);
}

/* Every row is made again, in the order the keys say. The ones that were
 * announced stay so, wherever the new order puts them. */
static Eina_Bool
_rows_replace(Efl_Sorted_Model_Data *pd, Efl_Sorted_Request *req, unsigned int total)
{
   Efl_Sorted_Added *added;
   Efl_Sorted_Row *row;
   Eina_Inarray *rows;
   Eina_Bool *known = NULL;
   unsigned int i;

   rows = eina_inarray_new(sizeof (Efl_Sorted_Row), 0);
   if (!rows) return EINA_FALSE;

   if (pd->rows)
     {
        known = calloc(total ? total : 1, sizeof (Eina_Bool));
        if (!known)
          {
             eina_inarray_free(rows);
             return EINA_FALSE;
          }

        for (i = 0; i < _rows_count(pd); i++)
          {
             row = eina_inarray_nth(pd->rows, i);
             if (row->announced && (row->source < total)) known[row->source] = EINA_TRUE;
          }
     }

   _sorting_keys = pd->keys;
   qsort(req->work, total, sizeof (Efl_Sorted_Row), _sort_rows_cb);
   _sorting_keys = NULL;

   for (i = 0; i < total; i++)
     {
        /* With no order before this one, the listeners know all there is. */
        req->work[i].announced = known ? known[req->work[i].source] : EINA_TRUE;
        eina_inarray_push(rows, req->work + i);
     }
   free(known);

   _rows_free(pd);
   pd->rows = rows;
   pd->row_width = req->width;
   pd->source_span = total;
   for (i = 0; i < total; i++)
     {
        if (!req->work[i].announced) pd->unannounced++;
     }

   free(req->work);
   req->work = NULL;
   req->work_count = 0;

   EINA_INLIST_FOREACH(pd->added, added)
     {
        added->placed = EINA_TRUE;
     }

   return EINA_TRUE;
}

/* Merges `count` sorted rows into the ones there are, from the back so that
 * each row moves once. */
static Eina_Bool
_rows_merge(Efl_Sorted_Model_Data *pd, const Efl_Sorted_Row *work, unsigned int count)
{
   Efl_Sorted_Row *rows;
   unsigned int old = _rows_count(pd);

   if (!eina_inarray_resize(pd->rows, old + count)) return EINA_FALSE;
   rows = eina_inarray_nth(pd->rows, 0);

   while (count)
     {
        unsigned int low = 0, high = old;

        while (low < high)
          {
             unsigned int middle = low + ((high - low) / 2);

             if (_sort_rows_cb(rows + middle, work + count - 1) > 0)
               high = middle;
             else
               low = middle + 1;
          }

        memmove(rows + low + count, rows + low, (old - low) * sizeof (Efl_Sorted_Row));
        rows[low + count - 1] = work[count - 1];
        old = low;
        count--;
     }

   return EINA_TRUE;
}

/* The rows that waited are put where the values the order was made with say. */
static void
_rows_insert(Efl_Sorted_Model_Data *pd, Efl_Sorted_Request *req)
{
   Efl_Sorted_Added *added;
   unsigned int i, n = 0;

   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (added->placed) continue;
        req->work[n++].announced = EINA_FALSE;
        added->placed = EINA_TRUE;
     }

   if (n)
     {
        _sorting_keys = pd->keys;
        qsort(req->work, n, sizeof (Efl_Sorted_Row), _sort_rows_cb);
        if (_rows_merge(pd, req->work, n))
          pd->unannounced += n;
        else
          {
             for (i = 0; i < n; i++)
               {
                  _values_free(req->work[i].values, req->width);
               }
          }
        _sorting_keys = NULL;
     }
   pd->positions_valid = EINA_FALSE;
   pd->told_prefix = 0;

   _request_work_child_free(req);
   free(req->work);
   req->work = NULL;
   req->work_count = 0;
}

/* The children that came have their values and go where they belong in the
 * order there is. Nothing else is looked at: the children that were given
 * out are told where they are from what the rows say, and the slice asked
 * for is fetched from the order, as it is for any request that finds one. */
static Eina_Value
_sorted_order_insert(Eo *o, Efl_Sorted_Request *req)
{
   Efl_Sorted_Model_Data *pd = req->pd;
   Eina_Future *slice;

   _rows_insert(pd, req);
   pd->ordered = EINA_TRUE;
   pd->resort = EINA_FALSE;

   slice = _slice_fetch(o, pd, req->start, req->count, EINA_FALSE);

   /* Only once nothing is half done: what hears this may ask for children. */
   _added_announce(o, pd);
   _sorted_handed_restamp(pd);
   _sorted_handed_announce(pd);

   return eina_future_as_value(slice);
}

/* Everything has arrived: order it, and answer out of what is already in
 * hand.
 *
 * The children in this array are the composited model's, wrapped by
 * Efl.Composite_Model on the way through, which is the same thing a second
 * fetch would produce -- so the slice is assembled here rather than asked for
 * again, which would be another round trip through a model that may have
 * changed since the first.
 */
static Eina_Value
_sorted_order_build(Eo *o, Efl_Sorted_Request *req)
{
   Efl_Sorted_Model_Data *pd = req->pd;
   Efl_Sorted_Row *row;
   Eina_Value r = EINA_VALUE_EMPTY;
   Eo **children;
   unsigned int *sources;
   unsigned int i, total, told, known;
   Eina_Bool first;

   if (!req->full) return _sorted_order_insert(o, req);

   children = _request_children_array(req, &total);
   if (!children) return eina_value_error_init(ENOMEM);

   first = !pd->rows;
   sources = _rows_told_sources(pd, total, &known);
   if (!_rows_replace(pd, req, total))
     {
        free(sources);
        free(children);
        return eina_value_error_init(ENOMEM);
     }
   // With no order before this one, all the children there are are now told of
   told = _efl_model_children_changes_count(&pd->changes);
   if (first && (total != told))
     _efl_model_children_changes_splice(&pd->changes, 0, told, total);
   else if (sources)
     _rows_reorder_append(pd, sources, known, total);
   free(sources);

   pd->ordered = EINA_TRUE;
   pd->resort = EINA_FALSE;
   pd->restamp = EINA_FALSE;

   /* Every child is stamped, not just the ones asked for: those handed out
      before are somewhere else now, and the order that put them there is the
      one thing that knows. */
   for (i = 0; i < total; i++)
     {
        row = eina_inarray_nth(pd->rows, i);
        _sorted_stamp_child(children[row->source], i);
     }

   eina_value_array_setup(&r, EINA_VALUE_TYPE_OBJECT, req->count);
   for (i = 0; i < req->count; i++)
     {
        row = eina_inarray_nth(pd->rows, req->start + i);
        eina_value_array_append(&r, children[row->source]);
     }

   pd->stamped = EINA_TRUE;

   /* Only once nothing is half done: what hears this may ask for children.
      The new order is told on its own, before the rows that wait to be: a
      batch that reorders tells of no child after it. */
   _efl_model_children_changes_raise(&pd->changes, o);
   _added_announce(o, pd);
   for (i = 0; i < total; i++)
     {
        _sorted_announce_moved(children[i]);
     }

   free(children);

   return r;
}

static Eina_Future *
_sorted_fetch(Efl_Sorted_Request *req);

static void
_sorted_kick_cancel(void *data, const Eina_Promise *dead EINA_UNUSED)
{
   Efl_Sorted_Request *req = data;

   req->kick = NULL;
   _sorted_request_unref(req);
}

/* The children or the keys are not the ones the values are waited for: the
 * wait ends, and the build starts over from what is there now. A value
 * that never comes is waited for until then, or until whoever asked or the
 * model is gone. */
static void
_sorted_awaiting_kick(Efl_Sorted_Model_Data *pd)
{
   Efl_Sorted_Request *req = pd->awaiting;
   Eina_Promise *kick;

   if (!req || !req->kick) return;

   kick = req->kick;
   req->kick = NULL;
   eina_promise_resolve(kick, eina_value_uint_init(0));
   _sorted_request_unref(req);
}

/* The values that were not known have come in, or the wait for them was
 * ended because what they are for changed.
 *
 * Cancelling the futures that wait resolves the wait as well, with every
 * value cancelled: when the model or the request that waits is going away,
 * this is called all the same, with nothing left to build an order for. */
static Eina_Value
_sorted_values_ready(Eo *o, void *data, const Eina_Value v EINA_UNUSED)
{
   Efl_Sorted_Request *req = data;
   Eo **children;
   unsigned int i, total;

   if (req->ended) return eina_value_error_init(ECANCELED);

   if (req->pd->awaiting == req) req->pd->awaiting = NULL;

   if (req->generation != req->pd->generation)
     return eina_future_as_value(_sorted_fetch(req));

   children = req->full ? _request_children_array(req, &total) : NULL;
   if (req->full && !children) return eina_value_error_init(ENOMEM);

   for (i = 0; i < req->work_count; i++)
     {
        _row_values_read(req->pd->keys, _request_work_child(req, children, i),
                         req->work[i].values, NULL);
     }
   free(children);

   return _sorted_order_build(o, req);
}

/* Waits for every value in `ready`, or for the wait to be ended by
 * _sorted_awaiting_kick, whichever comes first: the one that does not is
 * cancelled, and so are the properties that are still waited for. */
static Eina_Future *
_sorted_values_wait(Efl_Sorted_Request *req, Eina_Future *ready)
{
   Eo *obj = req->obj;
   Eina_Future *race;

   req->kick = eina_promise_new(efl_loop_future_scheduler_get(obj),
                                _sorted_kick_cancel, req);
   if (!req->kick)
     {
        eina_future_cancel(ready);
        return efl_loop_future_rejected(obj, ENOMEM);
     }
   req->refs++;

   race = eina_future_race(ready, eina_future_new(req->kick));
   if (!race) return efl_loop_future_rejected(obj, ENOMEM);

   req->refs++;
   req->pd->awaiting = req;

   return efl_future_then(obj, race, .success = _sorted_values_ready,
                          .free = _sorted_request_release, .data = req);
}

/* The children that were fetched for the ones that came without a name, in
 * the order they were asked for, are the ones the source has there. */
static Eina_Bool
_added_children_attach(Efl_Sorted_Model_Data *pd, const Eina_Value *fetched)
{
   Efl_Sorted_Added *added;
   unsigned int i, len;
   Eo *child = NULL;

   if (eina_value_array_count(fetched) != _added_unnamed_count(pd)) return EINA_FALSE;

   added = _added_unnamed_next(pd->added);
   EINA_VALUE_ARRAY_FOREACH(fetched, len, i, child)
     {
        added->child = efl_ref(child);
        added = _added_unnamed_next(EINA_INLIST_GET(added)->next);
     }

   return EINA_TRUE;
}

static Eina_Value
_sorted_children_arrived(Eo *o, void *data, const Eina_Value v)
{
   Efl_Sorted_Request *req = data;
   Efl_Sorted_Model_Data *pd = req->pd;
   Eina_Future *ready;
   Eo **children = NULL;
   unsigned int total = req->full ? eina_value_array_count(&v) : req->total;

   /* A child came or went while the others were on their way, so what has
      arrived is about a set that no longer exists: ask again rather than
      keep an order that does not fit what is there. */
   if (req->generation != pd->generation)
     return eina_future_as_value(_sorted_fetch(req));

   if ((uint64_t) req->start + (uint64_t) req->count > (uint64_t) total)
     return eina_value_error_init(EFL_MODEL_ERROR_INCORRECT_VALUE);

   if (!req->full && !_added_children_attach(pd, &v))
     return eina_value_error_init(EFL_MODEL_ERROR_INCORRECT_VALUE);

   _request_work_free(req);
   eina_value_flush(&req->children);
   if (req->full && !eina_value_copy(&v, &req->children)) return eina_value_error_init(ENOMEM);

   if (!_request_work_prepare(req, total)) return eina_value_error_init(ENOMEM);

   if (req->full)
     {
        children = _request_children_array(req, &total);
        if (!children) return eina_value_error_init(ENOMEM);
     }
   ready = _request_work_read(req, children);
   free(children);

   if (!ready) return _sorted_order_build(o, req);

   return eina_future_as_value(_sorted_values_wait(req, ready));
}

/* The child of a slice of one, as the value a fetch of several is made of. */
static Eina_Value
_sorted_slice_child(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eo *target = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        break;
     }
   if (!target) return eina_value_error_init(EFL_MODEL_ERROR_INCORRECT_VALUE);

   return eina_value_object_init(target);
}

/* What a build that fetches no child is handed in place of them: one fetch
 * for each child the source did not name, and none at all when it named
 * them all. */
static Eina_Future *
_sorted_children_unfetched(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   Eina_Value none = EINA_VALUE_EMPTY;
   Efl_Sorted_Added *added;
   Eina_Future **slices;
   Eina_Future *f;
   unsigned int i = 0, n = _added_unnamed_count(pd);

   if (!n)
     {
        eina_value_array_setup(&none, EINA_VALUE_TYPE_OBJECT, 0);
        return efl_loop_future_resolved(obj, none);
     }

   slices = calloc(n + 1, sizeof (Eina_Future *));
   if (!slices) return efl_loop_future_rejected(obj, ENOMEM);

   EINA_INLIST_FOREACH(pd->added, added)
     {
        if (added->placed || added->child) continue;
        slices[i] = efl_model_children_slice_get(efl_super(obj, EFL_SORTED_MODEL_CLASS),
                                                 added->source, 1);
        slices[i] = efl_future_then(obj, slices[i], .success_type = EINA_VALUE_TYPE_ARRAY,
                                    .success = _sorted_slice_child);
        i++;
     }
   slices[i] = EINA_FUTURE_SENTINEL;

   f = efl_future_then(obj, eina_future_all_array(slices), .success = _efl_future_all_repack);
   free(slices);

   return f;
}

/* The children of the source are fetched when the order is made from scratch.
 * To put in the children that came only these are needed, and the event that
 * told of them handed them over, or the source is asked for that one: the
 * others are not asked for. */
static Eina_Future *
_sorted_fetch(Efl_Sorted_Request *req)
{
   Eo *obj = req->obj;
   Eina_Future *children;
   unsigned int total;

   total = efl_model_children_count_get(efl_super(obj, EFL_SORTED_MODEL_CLASS));
   req->generation = req->pd->generation;
   if (!total)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   req->total = total;
   req->full = _request_is_full(req->pd, total);
   if (req->full)
     children = efl_model_children_slice_get(efl_super(obj, EFL_SORTED_MODEL_CLASS), 0, total);
   else
     children = _sorted_children_unfetched(obj, req->pd);

   req->refs++;
   return efl_future_then(obj, children,
                          .success_type = EINA_VALUE_TYPE_ARRAY,
                          .success = _sorted_children_arrived,
                          .free = _sorted_request_release,
                          .data = req);
}

static Eina_Value
_sorted_build_done(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   Efl_Sorted_Request *req = data;

   req->done = EINA_TRUE;
   return v;
}

static Eina_Value
_sorted_build_failed(Eo *o EINA_UNUSED, void *data, const Eina_Error error)
{
   Efl_Sorted_Request *req = data;

   req->error = error;
   return eina_value_error_init(error);
}

/* The build is over, however it ended: what waited for it is told so, and
 * what it made is there for it, or it failed with the same reason. */
static void
_sorted_order_free(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead EINA_UNUSED)
{
   Efl_Sorted_Request *req = data;
   Efl_Sorted_Model_Data *pd = req->pd;
   Efl_Sorted_Waiter *waiter;

   req->ended = EINA_TRUE;
   if (pd->awaiting == req) pd->awaiting = NULL;
   pd->building = EINA_FALSE;
   EINA_LIST_FREE(pd->waiting, waiter)
     {
        if (req->done)
          eina_promise_resolve(waiter->promise, eina_value_uint_init(0));
        else
          eina_promise_reject(waiter->promise, req->error ? req->error : ECANCELED);
        free(waiter);
     }

   _sorted_request_unref(req);
}

typedef struct _Efl_Sorted_Resume Efl_Sorted_Resume;
struct _Efl_Sorted_Resume
{
   unsigned int start;
   unsigned int count;
};

static Eina_Value
_sorted_resume(Eo *o, void *data, const Eina_Value v EINA_UNUSED)
{
   Efl_Sorted_Resume *resume = data;

   return eina_future_as_value(efl_model_children_slice_get(o, resume->start, resume->count));
}

static void
_sorted_resume_free(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead EINA_UNUSED)
{
   free(data);
}

static void
_sorted_waiter_cancel(void *data, const Eina_Promise *dead EINA_UNUSED)
{
   Efl_Sorted_Waiter *waiter = data;

   waiter->pd->waiting = eina_list_remove(waiter->pd->waiting, waiter);
   free(waiter);
}

/* The order is being built for a request that came before this one, and
 * building it once is all it takes: this one is answered from it once it is
 * there. */
static Eina_Future *
_sorted_request_wait(Eo *obj, Efl_Sorted_Model_Data *pd,
                     unsigned int start, unsigned int count)
{
   Efl_Sorted_Waiter *waiter;
   Efl_Sorted_Resume *resume;

   waiter = calloc(1, sizeof (Efl_Sorted_Waiter));
   resume = calloc(1, sizeof (Efl_Sorted_Resume));
   if (!waiter || !resume)
     {
        free(waiter);
        free(resume);
        return efl_loop_future_rejected(obj, ENOMEM);
     }

   waiter->pd = pd;
   waiter->promise = eina_promise_new(efl_loop_future_scheduler_get(obj),
                                      _sorted_waiter_cancel, waiter);
   resume->start = start;
   resume->count = count;
   pd->waiting = eina_list_append(pd->waiting, waiter);

   return efl_future_then(obj, eina_future_new(waiter->promise),
                          .success = _sorted_resume,
                          .free = _sorted_resume_free,
                          .data = resume);
}

/* Children left since the children were last asked for: the ones that were
 * given out are told where they are now, once the answer is on its way. */
static Eina_Value
_sorted_restamped(Eo *o, void *data EINA_UNUSED, const Eina_Value v)
{
   Efl_Sorted_Model_Data *pd = efl_data_scope_get(o, EFL_SORTED_MODEL_CLASS);

   if (pd->restamp && pd->rows)
     {
        _sorted_handed_restamp(pd);
        _sorted_handed_announce(pd);
     }

   return v;
}

// The row shown at index now, as the object a slice of one resolves with
static Eina_Future *
_sorted_row_slice(Eo *obj, unsigned int index)
{
   Efl_Sorted_Model_Data *pd = efl_data_scope_get(obj, EFL_SORTED_MODEL_CLASS);
   Efl_Sorted_Row *row = eina_inarray_nth(pd->rows, _rows_position_of_told(pd, index));
   Eina_Future *f;

   if (!row) return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   f = efl_model_children_slice_get(efl_super(obj, EFL_SORTED_MODEL_CLASS), row->source, 1);
   return efl_future_then(obj, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                          .success = _sorted_stamp_index,
                          .data = (void *)(uintptr_t) index);
}

/* The children of a model ordered by keys, working the order out first when
 * there is none. */
static Eina_Future *
_sorted_order_slice(Eo *obj, Efl_Sorted_Model_Data *pd,
                    unsigned int start, unsigned int count)
{
   Efl_Sorted_Request *req;
   Eina_Future *f;
   unsigned int total;

   if (pd->ordered)
     {
        f = _slice_fetch(obj, pd, start, count, EINA_TRUE);
        if (!pd->restamp) return f;

        return efl_future_then(obj, f, .success = _sorted_restamped);
     }

   if (pd->building)
     return _sorted_request_wait(obj, pd, start, count);

   total = efl_model_children_count_get(efl_super(obj, EFL_SORTED_MODEL_CLASS));
   if ((uint64_t) start + (uint64_t) count > (uint64_t) total)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);
   if (!total)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   req = calloc(1, sizeof (Efl_Sorted_Request));
   if (!req) return efl_loop_future_rejected(obj, ENOMEM);

   req->obj = obj;
   req->refs = 1;
   req->pd = pd;
   req->start = start;
   req->count = count;

   pd->building = EINA_TRUE;
   f = _sorted_fetch(req);
   return efl_future_then(obj, f,
                          .success = _sorted_build_done,
                          .error = _sorted_build_failed,
                          .free = _sorted_order_free,
                          .data = req);
}

static Eina_Future *
_efl_sorted_model_efl_model_children_slice_get(Eo *obj, Efl_Sorted_Model_Data *pd,
                                               unsigned int start, unsigned int count)
{
   Eina_Future *f;

   if (count == 0)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   /* Nothing to order by: this is a composite model and no more, but for the
      children an earlier order put somewhere else, which are where the
      source has them from now on and are told so. */
   if (!_keys_count(pd))
     {
        pd->source_shown = EINA_TRUE;
        f = efl_model_children_slice_get(efl_super(obj, EFL_SORTED_MODEL_CLASS),
                                         start, count);
        if (!pd->stamped) return f;

        return efl_future_then(obj, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                               .success = _sorted_unstamp);
     }

   // Changed by a listener of the batch being raised
   if (pd->changes.raising && pd->changes.steps && pd->rows)
     {
        if ((uint64_t) start + (uint64_t) count > pd->changes.count)
          return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);
        return _efl_composite_model_announced_slice(obj, pd->changes.steps, start, count,
                                                    _sorted_row_slice);
     }

   /* A new order was asked for, or a child that came has no place yet: the
      listeners have the order there was, and are answered in it. */
   if (((pd->resort && (pd->rows || pd->source_shown)) || (pd->added && pd->rows)) &&
       ((uint64_t) start + (uint64_t) count <= _efl_model_children_changes_count(&pd->changes)))
     {
        _sorted_rebuild_start(obj, pd);

        if (!pd->rows)
          return efl_model_children_slice_get(efl_super(obj, EFL_SORTED_MODEL_CLASS),
                                              start, count);

        f = _slice_fetch(obj, pd, start, count, EINA_TRUE);
        if (!pd->restamp) return f;

        return efl_future_then(obj, f, .success = _sorted_restamped);
     }

   return _sorted_order_slice(obj, pd, start, count);
}

static Eina_Value
_sorted_rebuilt(Eo *obj, void *data EINA_UNUSED, const Eina_Value v)
{
   Efl_Sorted_Model_Data *pd = efl_data_scope_get(obj, EFL_SORTED_MODEL_CLASS);

   pd->rebuilding = EINA_FALSE;
   /* A child came or another order was asked for after the order was worked
      out, and before this was told. */
   if (pd->added || pd->resort) _sorted_rebuild_start(obj, pd);

   return v;
}

/* The children could not be had: what waits for the order is told at 0, as
 * a model that has no order to go by would, and the order is made again from
 * the start when they are asked for next. A model that is going away tells
 * nobody. */
static Eina_Value
_sorted_rebuild_failed(Eo *obj, void *data EINA_UNUSED, const Eina_Error error)
{
   Efl_Sorted_Model_Data *pd = efl_data_scope_get(obj, EFL_SORTED_MODEL_CLASS);
   const Efl_Model_Children_Event *outer = pd->announcing;
   Efl_Sorted_Added *added;

   pd->rebuilding = EINA_FALSE;
   // Without a child waiting, the order there is stays the one the listeners have
   if (!pd->added) return eina_value_error_init(error);

   while ((error != ECANCELED) && pd->added)
     {
        Efl_Model_Children_Event ev;

        added = EINA_INLIST_CONTAINER_GET(pd->added, Efl_Sorted_Added);
        pd->added = eina_inlist_remove(pd->added, pd->added);

        ev.child = added->child;
        ev.index = 0;
        _efl_model_children_changes_splice(&pd->changes, 0, 0, 1);

        pd->announcing = &ev;
        efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILD_ADDED, &ev);
        pd->announcing = outer;

        _added_free(added);
     }
   _efl_model_children_changes_raise(&pd->changes, obj);
   _rows_drop(pd);

   return eina_value_error_init(error);
}

/* A child that waits to be announced, or a new order, waits for the order to
 * be worked out, and nobody may ask for it: ask for the children the way a
 * view would, and the order is worked out with it. */
static void
_sorted_rebuild_start(Eo *obj, Efl_Sorted_Model_Data *pd)
{
   // (rows without keys are on their way out)
   if (pd->rebuilding || pd->unsorting) return;

   pd->rebuilding = EINA_TRUE;
   efl_future_then(obj, _sorted_order_slice(obj, pd, 0, 1),
                   .success = _sorted_rebuilt,
                   .error = _sorted_rebuild_failed);
}

/* Where a child of this model is shown: where the order puts it when the
 * model has one, and where the source has it when it does not. A child that
 * left has no place whatever it was mapped to. */
static unsigned int
_sorted_child_index(const Eo *obj, Efl_Sorted_Model_Data *pd, unsigned int source)
{
   Efl_Sorted_Model_Data *ppd;
   Efl_Sorted_Row *row;
   unsigned int position;
   Eo *parent;

   if (!pd->is_child || (source == SORTED_NO_INDEX)) return source;

   /* It is leaving, and is where the removal says it was. */
   if (!efl_ui_view_model_get(obj)) return pd->mapped;

   parent = efl_parent_get(obj);
   if (!efl_isa(parent, EFL_SORTED_MODEL_CLASS)) return source;
   ppd = efl_data_scope_get(parent, EFL_SORTED_MODEL_CLASS);
   if (!_keys_count(ppd)) return source;

   /* The rows the listeners know are kept in step with what comes and goes,
      and say where this child is; the order it was last stamped with does
      not, until the children are asked for again. */
   row = _rows_find(ppd, source, &position);
   if (row && row->announced) return _rows_told_before(ppd, position);

   return pd->mapped;
}

static Eina_Value *
_efl_sorted_model_efl_model_property_get(const Eo *obj, Efl_Sorted_Model_Data *pd,
                                         const char *property)
{
   if (pd->is_child && eina_streq(property, EFL_COMPOSITE_MODEL_CHILD_INDEX))
     {
        unsigned int source = efl_composite_model_index_get(efl_super(obj, EFL_SORTED_MODEL_CLASS));

        return eina_value_uint_new(_sorted_child_index(obj, pd, source));
     }

   return efl_model_property_get(efl_super(obj, EFL_SORTED_MODEL_CLASS), property);
}

static unsigned int
_efl_sorted_model_efl_composite_model_index_get(const Eo *obj, Efl_Sorted_Model_Data *pd)
{
   unsigned int source;

   source = efl_composite_model_index_get(efl_super(obj, EFL_SORTED_MODEL_CLASS));
   return _sorted_child_index(obj, pd, source);
}

#include "efl_sorted_model.eo.c"
