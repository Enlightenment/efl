#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <limits.h>

#include <Efl_Core.h>

#include "ecore_internal.h"
#include "Efl_Internal.h"

// The source index of a row that left the source before being decided on
#define FILTER_NO_INDEX UINT_MAX

typedef struct _Efl_Filter_Model_Mapping Efl_Filter_Model_Mapping;
struct _Efl_Filter_Model_Mapping
{
   EINA_RBTREE;

   unsigned int original;
   unsigned int mapped;

   EINA_REFCOUNT;
};

typedef struct _Efl_Filter_Request Efl_Filter_Request;
typedef struct _Efl_Filter_Batch Efl_Filter_Batch;

/* The rows one batch of the source added. The filter answers for each in its
 * own time: they are told of together once it has for all of them. */
struct _Efl_Filter_Batch
{
   EINA_INLIST;

   unsigned int undecided;
   Eina_Bool closed : 1;   // the source told of all the rows of its batch
};

typedef struct _Efl_Filter_Model_Data Efl_Filter_Model_Data;
struct _Efl_Filter_Model_Data
{
   Efl_Filter_Model_Mapping *self;

   Eina_Rbtree *mapping;

   // The rows added that are not told of yet
   Eina_Inlist *requests;
   Eina_Inlist *batches; // Efl_Filter_Batch
   Efl_Filter_Batch *open; // the one the source is still adding rows to
   // Where the source now has each of the rows it had when counting started,
   // until they are decided on
   unsigned int *initial;

   struct {
      void *data;
      Efl_Filter_Model_Filter_Func cb;
      Eina_Free_Cb free_cb;
      unsigned int count;
   } filter;

   // What the children shown changed by, not told of yet
   Efl_Model_Children_Changes changes;
   // Efl_Filter_Removed, removals made while a batch was raised
   Eina_List *removed;
   const Efl_Model_Children_Event *replaying; // the one of those being raised
   // Children given out that moved, to be told so after their batch
   Eina_List *reindexed;

   unsigned int counted;
   unsigned int initial_count;
   // No row of the source at or past this one is referred to yet
   unsigned int source_known;
   Eina_Bool counting_started : 1;
   Eina_Bool source_batched : 1; // the source's batch told of its next count event
   Eina_Bool listing : 1;        // the rows the source had are being decided on
   Eina_Bool announcing : 1;     // rows are being told of one by one, ahead of their batch
   Eina_Bool processed : 1;
};

static Eina_Bool
_filter_changes_raise(Eo *obj, Efl_Filter_Model_Data *pd);

static Eina_Rbtree_Direction
_filter_mapping_cmp_cb(const Eina_Rbtree *left, const Eina_Rbtree *right, void *data EINA_UNUSED)
{
   const Efl_Filter_Model_Mapping *l, *r;

   l = (const Efl_Filter_Model_Mapping *) left;
   r = (const Efl_Filter_Model_Mapping *) right;

   if (l->mapped < r->mapped)
     return EINA_RBTREE_LEFT;
   return EINA_RBTREE_RIGHT;
}

static int
_filter_mapping_looking_cb(const Eina_Rbtree *node, const void *key,
                           int length EINA_UNUSED, void *data EINA_UNUSED)
{
   const Efl_Filter_Model_Mapping *n = (const Efl_Filter_Model_Mapping *) node;
   const unsigned int *k = key;

   return n->mapped - *k;
}

// Moves the rows shown at from or past it one further. Their order does not change, so
// the tree stays valid. The greater indexes are in son[0].
static void
_filter_mapping_make_room(Eina_Rbtree *node, unsigned int from)
{
   Efl_Filter_Model_Mapping *mapping = (Efl_Filter_Model_Mapping *) node;

   if (!node) return;

   _filter_mapping_make_room(node->son[0], from);
   if (mapping->mapped < from) return;
   mapping->mapped++;
   _filter_mapping_make_room(node->son[1], from);
}

// Shows the row the source has at original, at the place the source's order gives it
static Efl_Filter_Model_Mapping *
_filter_mapping_add(Efl_Filter_Model_Data *pd, unsigned int original)
{
   Efl_Filter_Model_Mapping *mapping;
   Eina_Rbtree *node;

   mapping = calloc(1, sizeof (Efl_Filter_Model_Mapping));
   if (!mapping) return NULL;

   EINA_REFCOUNT_INIT(mapping);
   mapping->original = original;
   mapping->mapped = pd->filter.count;

   // The tree is in the source's order too: find the first row shown after this one
   node = pd->mapping;
   while (node)
     {
        Efl_Filter_Model_Mapping *m = (Efl_Filter_Model_Mapping *) node;

        if (m->original > original)
          {
             mapping->mapped = m->mapped;
             node = node->son[1];
          }
        else
          {
             node = node->son[0];
          }
     }

   if (mapping->mapped < pd->filter.count)
     _filter_mapping_make_room(pd->mapping, mapping->mapped);
   pd->filter.count++;

   pd->mapping = eina_rbtree_inline_insert(pd->mapping, EINA_RBTREE_GET(mapping),
                                           _filter_mapping_cmp_cb, NULL);

   return mapping;
}

// The rows shown past index moved one further: those who hold them are told
static void
_filter_children_moved(Eo *obj, Efl_Filter_Model_Data *pd, unsigned int index)
{
   Eina_Iterator *it;
   Eo *child;

   it = efl_children_iterator_new(obj);
   EINA_ITERATOR_FOREACH(it, child)
     {
        Efl_Filter_Model_Data *cpd;
        unsigned int at;

        if (!efl_isa(child, EFL_FILTER_MODEL_CLASS)) continue;
        cpd = efl_data_scope_get(child, EFL_FILTER_MODEL_CLASS);
        if (!cpd->self) continue;
        at = efl_composite_model_index_get(child);
        if ((at == FILTER_NO_INDEX) || (at <= index)) continue;

        pd->reindexed = eina_list_append(pd->reindexed, efl_ref(child));
     }
   eina_iterator_free(it);

}

/* Raises what is pending, then tells the children that moved where they are:
 * whoever hears it can then ask the filter. */
static Eina_Bool
_filter_changes_raise(Eo *obj, Efl_Filter_Model_Data *pd)
{
   Eina_Bool told;
   Eo *child;

   efl_ref(obj);
   told = _efl_model_children_changes_raise(&pd->changes, obj);
   // A call further down the stack is raising, and tells once it is done
   if (!pd->changes.raising)
     {
        while (pd->reindexed)
          {
             child = eina_list_data_get(pd->reindexed);
             pd->reindexed = eina_list_remove_list(pd->reindexed, pd->reindexed);
             efl_model_properties_changed(child, EFL_COMPOSITE_MODEL_CHILD_INDEX);
             efl_unref(child);
          }
     }
   efl_unref(obj);

   return told;
}

static void
_efl_filter_model_filter_set(Eo *obj EINA_UNUSED, Efl_Filter_Model_Data *pd,
                             void *filter_data, Efl_Filter_Model_Filter_Func filter, Eina_Free_Cb filter_free_cb)
{
   if (pd->filter.free_cb)
     pd->filter.free_cb(pd->filter.data);
   pd->filter.data = filter_data;
   pd->filter.cb = filter;
   pd->filter.free_cb = filter_free_cb;
}

static void
_rbtree_free_cb(Eina_Rbtree *node, void *data EINA_UNUSED)
{
   Efl_Filter_Model_Mapping *m = (Efl_Filter_Model_Mapping*) node;

   EINA_REFCOUNT_UNREF(m)
     free(m);
}

typedef struct _Efl_Filter_Removed Efl_Filter_Removed;
struct _Efl_Filter_Removed
{
   Eo *child;
   unsigned int index;
};

struct _Efl_Filter_Request
{
   EINA_INLIST;
   Efl_Filter_Model_Data *pd;
   Efl_Filter_Batch *batch;
   Efl_Model *parent;
   Efl_Model *child;
   unsigned int index;
   Eina_Bool accepted : 1;
};

static Efl_Filter_Model *
_efl_filter_lookup(const Efl_Class *klass,
                   Efl_Model *parent, Efl_Model *view,
                   Efl_Filter_Model_Mapping *mapping)
{
   Efl_Filter_Model *child;
   Efl_Filter_Model_Data *cpd;

   // The child of an added event is already one of ours, made by the composite.
   // Otherwise index it by where the source has it: that is what the composite
   // this model is keeps in step with the source.
   if (efl_parent_get(view) == parent)
     child = efl_ref(view);
   else
     child = _efl_composite_lookup(klass, parent, view, mapping->original);
   if (!child) return NULL;

   cpd = efl_data_scope_get(child, EFL_FILTER_MODEL_CLASS);
   cpd->processed = EINA_TRUE;
   cpd->self = mapping;
   EINA_REFCOUNT_REF(mapping);

   return child;
}

static Eina_Value
_efl_filter_model_filter(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   Efl_Filter_Request *r = data;
   Eina_Bool result = EINA_FALSE;

   if (eina_value_bool_get(&v, &result)) r->accepted = result;

   return v;
}

/* A view takes the listing as done from the first count event: once all that
 * the source told of is decided on, it is raised even if no row is kept. */
static void
_filter_count_settle(Eo *obj, Efl_Filter_Model_Data *pd)
{
   if (pd->changes.count_known || pd->listing || pd->requests) return;
   if (efl_invalidating_get(obj) || efl_invalidated_get(obj)) return;

   pd->changes.count_known = EINA_TRUE;
   efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

static int
_filter_request_cmp(const void *a, const void *b)
{
   const Efl_Filter_Request *ra = *(const Efl_Filter_Request * const *) a;
   const Efl_Filter_Request *rb = *(const Efl_Filter_Request * const *) b;

   return (ra->index > rb->index) - (ra->index < rb->index);
}

static void
_filter_request_free(Efl_Filter_Model_Data *pd, Efl_Filter_Request *r)
{
   pd->requests = eina_inlist_remove(pd->requests, EINA_INLIST_GET(r));
   efl_unref(r->child);
   free(r);
}

/* All the filter answers for the rows of one batch are in: the ones it keeps
 * are told of in the order of the source, in one batch. */
static void
_filter_batch_apply(Eo *obj, Efl_Filter_Model_Data *pd, Efl_Filter_Batch *batch)
{
   Efl_Filter_Request *r, **all = NULL;
   unsigned int i, n = 0, size = 0, moved_after = FILTER_NO_INDEX;
   Eina_Bool alive = !efl_invalidating_get(obj) && !efl_invalidated_get(obj);
   Eina_Bool outer = pd->announcing;

   pd->batches = eina_inlist_remove(pd->batches, EINA_INLIST_GET(batch));
   if (pd->open == batch) pd->open = NULL;

   EINA_INLIST_FOREACH(pd->requests, r)
     {
        if (r->batch == batch) size++;
     }
   if (size) all = malloc(size * sizeof (Efl_Filter_Request *));
   EINA_INLIST_FOREACH(pd->requests, r)
     {
        if (all && (r->batch == batch)) all[n++] = r;
     }
   if (n) qsort(all, n, sizeof (Efl_Filter_Request *), _filter_request_cmp);

   if (alive)
     {
        pd->announcing = EINA_TRUE;

        // The requests stay listed, so that a listener removing rows moves them
        for (i = 0; i < n; i++)
          {
             Efl_Filter_Model_Mapping *mapping;
             Efl_Model_Children_Event cevt = { 0 };

             r = all[i];
             if (!r->accepted || (r->index == FILTER_NO_INDEX)) continue;

             mapping = _filter_mapping_add(pd, r->index);
             if (!mapping) continue;
             _efl_model_children_changes_splice(&pd->changes, mapping->mapped, 0, 1);
             r->accepted = EINA_FALSE;

             cevt.index = mapping->mapped;
             cevt.child = _efl_filter_lookup(efl_class_get(obj), obj, r->child, mapping);
             if (!cevt.child) continue;

             efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILD_ADDED, &cevt);
             if ((cevt.index + 1 < pd->filter.count) && (cevt.index < moved_after))
               moved_after = cevt.index;
             efl_unref(cevt.child);
          }
        pd->announcing = outer;
     }

   for (i = 0; i < n; i++)
     {
        _filter_request_free(pd, all[i]);
     }
   free(all);
   free(batch);

   if (!alive) return;

   // Once for the whole batch, so that filling it stays linear
   if (moved_after != FILTER_NO_INDEX)
     _filter_children_moved(obj, pd, moved_after);
   _filter_changes_raise(obj, pd);
   _filter_count_settle(obj, pd);
}

// Shot for each row, whether it was answered or not
static void
_efl_filter_model_filter_clean(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead_future EINA_UNUSED)
{
   Efl_Filter_Request *r = data;
   Efl_Filter_Model_Data *pd = r->pd;
   Efl_Filter_Batch *batch = r->batch;
   Eo *obj = r->parent;

   // What is left of it is for the batch, which must not keep the model alive
   r->parent = NULL;
   batch->undecided--;
   if (batch->closed && !batch->undecided)
     _filter_batch_apply(obj, pd, batch);
   efl_unref(obj);
}

static Eina_Value
_efl_filter_model_child_fetch(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   Efl_Filter_Request *r = data;
   unsigned int i, len;
   Eina_Future *f;
   Eo *target = NULL;

   // Get the first and only child in the array
   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     break;

   r->child = efl_ref(target);

   f = r->pd->filter.cb(r->pd->filter.data, r->parent, r->child);
   f = efl_future_then(r->parent, f,
                       .success = _efl_filter_model_filter,
                       .success_type = EINA_VALUE_TYPE_BOOL,
                       .free = _efl_filter_model_filter_clean,
                       .data = r);
   return eina_future_as_value(f);
}

static Eina_Value
_efl_filter_model_child_error(Eo *o, void *data, Eina_Error err)
{
   _efl_filter_model_filter_clean(o, data, NULL);
   return eina_value_error_init(err);
}

static void
_filter_index_source_shift(unsigned int *source, unsigned int index, Eina_Bool added)
{
   if (*source == FILTER_NO_INDEX) return;

   if (added)
     {
        if (*source >= index) (*source)++;
     }
   else if (*source == index)
     {
        *source = FILTER_NO_INDEX;
     }
   else if (*source > index)
     {
        (*source)--;
     }
}

// A row came (added) or went at index in the source: the rows of the source past it
// are one further or one closer. Returns the mapping of the row that went, if shown.
static Efl_Filter_Model_Mapping *
_filter_mapping_source_shift(Efl_Filter_Model_Data *pd, unsigned int index, Eina_Bool added)
{
   Efl_Filter_Model_Mapping *mapping, *gone = NULL;
   Efl_Filter_Request *r;
   Eina_Iterator *it;
   unsigned int i;

   // A row coming or going past every row referred to moves none of them: a
   // source filled row by row is followed in linear time
   if (index >= pd->source_known)
     {
        if (added) pd->source_known = index + 1;
        return NULL;
     }
   if (added) pd->source_known++;
   else pd->source_known--;

   EINA_INLIST_FOREACH(pd->requests, r)
     {
        _filter_index_source_shift(&r->index, index, added);
     }
   for (i = 0; i < pd->initial_count; i++)
     {
        _filter_index_source_shift(&pd->initial[i], index, added);
     }

   it = eina_rbtree_iterator_prefix(pd->mapping);
   EINA_ITERATOR_FOREACH(it, mapping)
     {
        if (added)
          {
             if (mapping->original >= index) mapping->original++;
          }
        else if (mapping->original == index)
          {
             gone = mapping;
          }
        else if (mapping->original > index)
          {
             mapping->original--;
          }
     }
   eina_iterator_free(it);

   return gone;
}

static void
_efl_filter_model_child_added(void *data, const Efl_Event *event)
{
   Efl_Filter_Model_Data *pd = data;
   Efl_Model_Children_Event *ev = event->info;
   Efl_Model *child = ev->child;
   Efl_Filter_Request *r;
   Eina_Future *f;

   if (child)
     {
        Efl_Filter_Model_Data *cpd = efl_data_scope_get(child, EFL_FILTER_MODEL_CLASS);

        if (cpd->processed) return ;
     }

   // The index of this event is the source's: the listeners are told by
   // _efl_filter_model_filter once the row is known to be shown
   efl_event_callback_stop(event->object);

   _filter_mapping_source_shift(pd, ev->index, EINA_TRUE);

   r = calloc(1, sizeof (Efl_Filter_Request));
   if (!r) return ;

   if (!pd->open)
     {
        pd->open = calloc(1, sizeof (Efl_Filter_Batch));
        if (!pd->open)
          {
             free(r);
             return ;
          }
        pd->batches = eina_inlist_append(pd->batches, EINA_INLIST_GET(pd->open));
     }

   r->pd = pd;
   r->batch = pd->open;
   r->batch->undecided++;
   r->index = ev->index;
   r->parent = efl_ref(event->object);
   pd->requests = eina_inlist_append(pd->requests, EINA_INLIST_GET(r));

   if (!child)
     {
        f = efl_model_children_slice_get(efl_ui_view_model_get(r->parent), r->index, 1);
        f = efl_future_then(event->object, f,
                            .success = _efl_filter_model_child_fetch,
                            .success_type = EINA_VALUE_TYPE_ARRAY,
                            .error = _efl_filter_model_child_error,
                            .data = r);
        return ;
     }

   r->child = efl_ref(child);

   f = pd->filter.cb(pd->filter.data, r->parent, r->child);
   f = efl_future_then(event->object, f,
                       .success = _efl_filter_model_filter,
                       .success_type = EINA_VALUE_TYPE_BOOL,
                       .free = _efl_filter_model_filter_clean,
                       .data = r);
}

static void
_efl_filter_model_child_removed(void *data, const Efl_Event *event)
{
   Efl_Filter_Model_Mapping *mapping;
   Efl_Filter_Model_Data *pd = data;
   Efl_Model_Children_Event *ev = event->info;
   unsigned int removed;

   if (ev == pd->replaying) return;

   mapping = _filter_mapping_source_shift(pd, ev->index, EINA_FALSE);
   if (!mapping)
     {
        // A row that is not shown: nothing to tell the listeners of
        efl_event_callback_stop(event->object);
        return;
     }

   // The listeners count the rows that are shown
   removed = mapping->mapped;
   ev->index = removed;
   _efl_model_children_changes_splice(&pd->changes, removed, 1, 0);

   pd->mapping = eina_rbtree_inline_remove(pd->mapping, EINA_RBTREE_GET(mapping),
                                           _filter_mapping_cmp_cb, NULL);

   EINA_REFCOUNT_UNREF(mapping)
     free(mapping);

   // Update the tree for the index to reflect the removed child
   for (removed++; removed < pd->filter.count; removed++)
     {
        mapping = (void *)eina_rbtree_inline_lookup(pd->mapping,
                                                    &removed, sizeof (uint64_t),
                                                    _filter_mapping_looking_cb, NULL);
        if (!mapping) continue;

        pd->mapping = eina_rbtree_inline_remove(pd->mapping, EINA_RBTREE_GET(mapping),
                                                _filter_mapping_cmp_cb, NULL);
        mapping->mapped--;
        pd->mapping = eina_rbtree_inline_insert(pd->mapping, EINA_RBTREE_GET(mapping),
                                                _filter_mapping_cmp_cb, NULL);
     }
   pd->filter.count--;
   pd->counted--;

   // In the middle of a batch: told of just before the one it goes with
   if (pd->changes.raising)
     {
        Efl_Filter_Removed *later = malloc(sizeof (Efl_Filter_Removed));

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
_efl_filter_model_removed_replay(void *data, const Efl_Event *event)
{
   Efl_Filter_Model_Data *pd = data;
   Efl_Filter_Removed *later;

   while (pd->removed)
     {
        Efl_Model_Children_Event ev;

        later = eina_list_data_get(pd->removed);
        pd->removed = eina_list_remove_list(pd->removed, pd->removed);
        ev.child = later->child;
        ev.index = later->index;

        pd->replaying = &ev;
        efl_event_callback_call(event->object, EFL_MODEL_EVENT_CHILD_REMOVED, &ev);
        pd->replaying = NULL;

        efl_unref(later->child);
        free(later);
     }
}

EFL_CALLBACKS_ARRAY_DEFINE(filters_callbacks,
                           { EFL_MODEL_EVENT_CHILD_ADDED, _efl_filter_model_child_added },
                           { EFL_MODEL_EVENT_CHILD_REMOVED, _efl_filter_model_child_removed });

static int
_filter_mapping_original_cmp(const void *a, const void *b)
{
   const Efl_Filter_Model_Mapping *ma = *(const Efl_Filter_Model_Mapping * const *) a;
   const Efl_Filter_Model_Mapping *mb = *(const Efl_Filter_Model_Mapping * const *) b;

   return (ma->original > mb->original) - (ma->original < mb->original);
}

// The children given out that moved are told where they are
static void
_filter_children_reordered(Eo *obj, Efl_Filter_Model_Data *pd,
                           const unsigned int *moved, unsigned int count)
{
   Eina_Bool *changed;
   Eina_Iterator *it;
   Eo *child;
   unsigned int i;

   changed = calloc(count, sizeof (Eina_Bool));
   if (!changed) return;
   for (i = 0; i < count; i++)
     {
        if (moved[i] != i) changed[moved[i]] = EINA_TRUE;
     }

   it = efl_children_iterator_new(obj);
   EINA_ITERATOR_FOREACH(it, child)
     {
        Efl_Filter_Model_Data *cpd;
        unsigned int at;

        if (!efl_isa(child, EFL_FILTER_MODEL_CLASS)) continue;
        cpd = efl_data_scope_get(child, EFL_FILTER_MODEL_CLASS);
        if (!cpd->self) continue;
        at = efl_composite_model_index_get(child);
        if ((at >= count) || !changed[at]) continue;

        pd->reindexed = eina_list_append(pd->reindexed, efl_ref(child));
     }
   eina_iterator_free(it);
   free(changed);
}

// Where the source now has the row it had at `index`
static unsigned int
_filter_source_index_follow(const Efl_Model_Children_Step *step, unsigned int index)
{
   const unsigned int *moved = step->moved.mem;

   if ((index == FILTER_NO_INDEX) || (index < step->index) ||
       ((index - step->index) >= step->removed))
     return index;

   return moved[index - step->index];
}

/* The source changed the order of its rows: the rows waiting, and the ones
 * shown, follow, and the latter are shown in the new order of the source. */
static void
_filter_source_reorder(Eo *obj, Efl_Filter_Model_Data *pd,
                       const Efl_Model_Children_Step *step)
{
   Efl_Filter_Model_Mapping *mapping, **all;
   Efl_Filter_Request *r;
   Eina_Iterator *it;
   unsigned int *moved;
   unsigned int i, n = 0, count = pd->filter.count;

   if (step->index < pd->source_known)
     {
        if (pd->source_known < (step->index + step->removed))
          pd->source_known = step->index + step->removed;
     }
   EINA_INLIST_FOREACH(pd->requests, r)
     {
        r->index = _filter_source_index_follow(step, r->index);
     }
   for (i = 0; i < pd->initial_count; i++)
     {
        pd->initial[i] = _filter_source_index_follow(step, pd->initial[i]);
     }

   if (!count) return;
   all = malloc(count * sizeof (Efl_Filter_Model_Mapping *));
   moved = malloc(count * sizeof (unsigned int));
   if (!all || !moved) goto end;

   it = eina_rbtree_iterator_prefix(pd->mapping);
   EINA_ITERATOR_FOREACH(it, mapping)
     {
        mapping->original = _filter_source_index_follow(step, mapping->original);
        all[n++] = mapping;
     }
   eina_iterator_free(it);

   qsort(all, n, sizeof (Efl_Filter_Model_Mapping *), _filter_mapping_original_cmp);
   pd->mapping = NULL;
   for (i = 0; i < n; i++)
     {
        moved[all[i]->mapped] = i;
        all[i]->mapped = i;
        pd->mapping = eina_rbtree_inline_insert(pd->mapping, EINA_RBTREE_GET(all[i]),
                                                _filter_mapping_cmp_cb, NULL);
     }

   _efl_model_children_changes_reorder(&pd->changes, 0, moved, n);
   _filter_children_reordered(obj, pd, moved, n);

 end:
   free(all);
   free(moved);
}

/* The batch of the source is in its indices: the one in the filter's is raised
 * in its place, with the rows it added once the filter has answered for them. */
static void
_efl_filter_model_source_children_changed(void *data, const Efl_Event *event)
{
   Eo *obj = data;
   Efl_Filter_Model_Data *pd = efl_data_scope_get(obj, EFL_FILTER_MODEL_CLASS);
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;
   Efl_Filter_Batch *batch = pd->open;
   unsigned int i;

   pd->source_batched = _efl_model_children_steps_count_changed(steps);
   pd->open = NULL;
   if (batch) batch->closed = EINA_TRUE;

   if (pd->counting_started)
     {
        for (i = 0; i < EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step); i++)
          {
             if (!step[i].moved.len) continue;
             _filter_source_reorder(obj, pd, step + i);
          }
     }

   // Told of by whoever is telling of rows one by one
   if (pd->announcing) return;

   /* The rows that left, and the new order of the ones there are, are told of
      now; the rows that came are once the filter has answered for them */
   _filter_changes_raise(obj, pd);
   if (batch && !batch->undecided)
     _filter_batch_apply(obj, pd, batch);
}

/* The count of the filter is its own, and told of with its batches. The event
 * of the source is only passed on where no batch says what it means: while
 * the filter does not count yet, for whoever listens to ask for the count, and
 * for a source that only raises this one. */
static void
_efl_filter_model_source_count_changed(void *data, const Efl_Event *event EINA_UNUSED)
{
   Eo *obj = data;
   Efl_Filter_Model_Data *pd = efl_data_scope_get(obj, EFL_FILTER_MODEL_CLASS);
   Eina_Bool batched = pd->source_batched;

   pd->source_batched = EINA_FALSE;
   // Told of by whoever is telling of rows one by one
   if (pd->announcing) return;
   // A source without batches: what is pending is raised here, count and all
   if (_filter_changes_raise(obj, pd)) return;

   if (pd->counting_started)
     {
        Efl_Filter_Batch *batch = pd->open;

        if (batched)
          {
             _filter_count_settle(obj, pd);
             return;
          }
        // A source without batches: its rows are told of together from here
        if (batch)
          {
             pd->open = NULL;
             batch->closed = EINA_TRUE;
             if (!batch->undecided) _filter_batch_apply(obj, pd, batch);
             return;
          }
        pd->changes.count_known = EINA_TRUE;
     }
   efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

EFL_CALLBACKS_ARRAY_DEFINE(source_callbacks,
                           { EFL_MODEL_EVENT_CHILDREN_CHANGED, _efl_filter_model_source_children_changed },
                           { EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _efl_filter_model_source_count_changed });

static void
_efl_filter_model_efl_ui_view_model_set(Eo *obj, Efl_Filter_Model_Data *pd EINA_UNUSED,
                                        Efl_Model *model)
{
   Eina_Bool unset = !efl_ui_view_model_get(obj);

   efl_ui_view_model_set(efl_super(obj, EFL_FILTER_MODEL_CLASS), model);
   if (!unset || !model || (efl_ui_view_model_get(obj) != model)) return;

   // Heard from here, not passed on by the composite this model is
   _efl_composite_model_announces_own(obj, EINA_TRUE);
   efl_event_callback_array_priority_add(model, source_callbacks(),
                                         EFL_CALLBACK_PRIORITY_BEFORE, obj);
}

static Efl_Object *
_efl_filter_model_efl_object_constructor(Eo *obj, Efl_Filter_Model_Data *pd)
{
   obj = efl_constructor(efl_super(obj, EFL_FILTER_MODEL_CLASS));
   if (!obj) return NULL;

   pd->changes.owns_count = EINA_TRUE;
   efl_event_callback_priority_add(obj, EFL_MODEL_EVENT_CHILDREN_CHANGED, SHRT_MIN,
                                   _efl_filter_model_removed_replay, pd);

   return obj;
}

static void
_efl_filter_model_initial_clear(Efl_Filter_Model_Data *pd)
{
   pd->listing = EINA_FALSE;
   free(pd->initial);
   pd->initial = NULL;
   pd->initial_count = 0;
}

static void
_efl_filter_model_efl_object_destructor(Eo *obj, Efl_Filter_Model_Data *pd)
{
   Eo *source = efl_ui_view_model_get(obj);

   if (source)
     efl_event_callback_array_del(source, source_callbacks(), obj);

   eina_rbtree_delete(pd->mapping, _rbtree_free_cb, NULL);
   while (pd->reindexed)
     {
        efl_unref(eina_list_data_get(pd->reindexed));
        pd->reindexed = eina_list_remove_list(pd->reindexed, pd->reindexed);
     }
   while (pd->removed)
     {
        Efl_Filter_Removed *later = eina_list_data_get(pd->removed);

        pd->removed = eina_list_remove_list(pd->removed, pd->removed);
        efl_unref(later->child);
        free(later);
     }
   // The batches whose answers never all came in
   while (pd->requests)
     {
        _filter_request_free(pd, EINA_INLIST_CONTAINER_GET(pd->requests, Efl_Filter_Request));
     }
   while (pd->batches)
     {
        Efl_Filter_Batch *batch = EINA_INLIST_CONTAINER_GET(pd->batches, Efl_Filter_Batch);

        pd->batches = eina_inlist_remove(pd->batches, pd->batches);
        free(batch);
     }
   _efl_filter_model_initial_clear(pd);
   _efl_model_children_changes_clear(&pd->changes);

   if (pd->self)
     {
        EINA_REFCOUNT_UNREF(pd->self)
          free(pd->self);
     }
   pd->self = NULL;

   if (pd->filter.free_cb)
     pd->filter.free_cb(pd->filter.data);
   pd->filter.data = NULL;
   pd->filter.cb = NULL;
   pd->filter.free_cb = NULL;

   efl_destructor(efl_super(obj, EFL_FILTER_MODEL_CLASS));
}

static Eina_Value
_filter_remove_array(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   Efl_Filter_Model_Mapping *mapping = data;
   unsigned int i, len;
   Eo *target = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     break;

   if (efl_isa(target, EFL_FILTER_MODEL_CLASS))
     {
        Efl_Filter_Model_Data *pd = efl_data_scope_get(target, EFL_FILTER_MODEL_CLASS);

        if (pd->self != mapping)
          {
             if (pd->self)
               {
                  EINA_REFCOUNT_UNREF(pd->self)
                    free(pd->self);
               }
             pd->self = mapping;
             EINA_REFCOUNT_REF(pd->self);
          }
     }

   return eina_value_object_init(target);
}

static void
_filter_remove_array_free(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead_future EINA_UNUSED)
{
   Efl_Filter_Model_Mapping *mapping = data;

   EINA_REFCOUNT_UNREF(mapping)
     free(mapping);
}

// The row shown at index now, as the object a slice of one resolves with
static Eina_Future *
_filter_row_slice(Eo *obj, unsigned int index)
{
   Efl_Filter_Model_Data *pd = efl_data_scope_get(obj, EFL_FILTER_MODEL_CLASS);
   Efl_Filter_Model_Mapping *mapping;
   Eina_Future *f;

   mapping = (void *)eina_rbtree_inline_lookup(pd->mapping, &index, sizeof (unsigned int),
                                               _filter_mapping_looking_cb, NULL);
   if (!mapping) return efl_loop_future_rejected(obj, ENOMEM);

   f = efl_model_children_slice_get(efl_super(obj, EFL_FILTER_MODEL_CLASS),
                                    mapping->original, 1);
   // The row may be removed before the source answers
   EINA_REFCOUNT_REF(mapping);
   return efl_future_then(obj, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                          .success = _filter_remove_array,
                          .free = _filter_remove_array_free,
                          .data = mapping);
}

static Eina_Future *
_efl_filter_model_efl_model_children_slice_get(Eo *obj, Efl_Filter_Model_Data *pd,
                                               unsigned int start, unsigned int count)
{
   Eina_Future **r;
   Eina_Future *f;
   Eina_Bool changed = pd->changes.raising && pd->changes.steps;
   unsigned int i, shown = changed ? pd->changes.count : pd->filter.count;

   if ((uint64_t) start + (uint64_t) count > shown)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);
   if (count == 0)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   if (changed)
     return _efl_composite_model_announced_slice(obj, pd->changes.steps, start, count,
                                                 _filter_row_slice);

   r = calloc(count + 1, sizeof (Eina_Future *));
   if (!r) return efl_loop_future_rejected(obj, ENOMEM);

   for (i = 0; i < count; i++)
     {
        r[i] = _filter_row_slice(obj, start + i);
     }
   r[i] = EINA_FUTURE_SENTINEL;

   f = efl_future_then(obj, eina_future_all_array(r), .success = _efl_future_all_repack);
   free(r);

   return f;
}

typedef struct _Efl_Filter_Model_Result Efl_Filter_Model_Result;
struct _Efl_Filter_Model_Result
{
   Efl_Filter_Model_Data *pd;
   unsigned int count;
   Efl_Model *targets[1];
};

// This future receive an array of boolean that indicate if a fetched object is to be kept
static Eina_Value
_efl_filter_model_array_result_request(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   Efl_Filter_Model_Result *req = data;
   Efl_Filter_Model_Data *pd = req->pd;
   unsigned int i, len;
   Eina_Value request = EINA_VALUE_EMPTY;
   unsigned int moved_after = FILTER_NO_INDEX;

   pd->announcing = EINA_TRUE;
   EINA_VALUE_ARRAY_FOREACH(&v, len, i, request)
     {
        Efl_Filter_Model_Mapping *mapping;
        Efl_Model_Children_Event cevt = { 0 };
        unsigned int source;
        Eina_Bool b;

        if (eina_value_type_get(&request) != EINA_VALUE_TYPE_BOOL)
          continue ;

        if (!eina_value_bool_get(&request, &b)) continue;
        if (!b) continue;

        source = (i < pd->initial_count) ? pd->initial[i] : i;
        if (source == FILTER_NO_INDEX) continue;

        mapping = _filter_mapping_add(pd, source);
        if (!mapping) continue;
        _efl_model_children_changes_splice(&pd->changes, mapping->mapped, 0, 1);

        cevt.index = mapping->mapped;
        cevt.child = _efl_filter_lookup(efl_class_get(o), o, req->targets[i], mapping);
        if (!cevt.child) continue;

        efl_event_callback_call(o, EFL_MODEL_EVENT_CHILD_ADDED, &cevt);
        // Rows added while the listing was being decided may be shown already
        if ((cevt.index + 1 < pd->filter.count) && (cevt.index < moved_after))
          moved_after = cevt.index;
        efl_unref(cevt.child);
     }

   pd->announcing = EINA_FALSE;

   // Once for the whole listing, so that filling it stays linear
   if (moved_after != FILTER_NO_INDEX)
     _filter_children_moved(o, pd, moved_after);

   _filter_changes_raise(o, pd);
   pd->listing = EINA_FALSE;
   _filter_count_settle(o, pd);

   return v;
}

static void
_efl_filter_model_array_result_free(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead_future EINA_UNUSED)
{
   Efl_Filter_Model_Result *req = data;
   unsigned int i;

   _efl_filter_model_initial_clear(req->pd);
   for (i = 0; i < req->count; i++)
     efl_unref(req->targets[i]);
   free(req);
}

static Eina_Value
_efl_filter_model_array_fetch_error(Eo *o EINA_UNUSED, void *data, Eina_Error err)
{
   _efl_filter_model_initial_clear(data);
   return eina_value_error_init(err);
}

// This future receive an array of children object
static Eina_Value
_efl_filter_model_array_fetch(Eo *o, void *data, const Eina_Value v)
{
   Efl_Filter_Model_Result *req;
   Efl_Filter_Model_Data *pd = data;
   unsigned int i, len;
   Eo *target = NULL;
   Eina_Future **array = NULL;
   Eina_Future *r;
   Eina_Value res = v;

   if (!eina_value_array_count(&v))
     {
        _efl_filter_model_initial_clear(pd);
        return v;
     }

   array = malloc((eina_value_array_count(&v) + 1) * sizeof (Eina_Future*));
   if (!array)
     {
        _efl_filter_model_initial_clear(pd);
        return eina_value_error_init(ENOMEM);
     }

   req = malloc(sizeof (Efl_Filter_Model_Result) +
                sizeof (Eo*) * (eina_value_array_count(&v) - 1));
   if (!req)
     {
        _efl_filter_model_initial_clear(pd);
        res = eina_value_error_init(ENOMEM);
        goto on_error;
     }

   req->pd = pd;
   req->count = eina_value_array_count(&v);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        array[i] = pd->filter.cb(pd->filter.data, o, target);
        req->targets[i] = efl_ref(target);
     }

   array[i] = EINA_FUTURE_SENTINEL;

   r = eina_future_all_array(array);
   r = efl_future_then(o, r, .success_type = EINA_VALUE_TYPE_ARRAY,
                       .success = _efl_filter_model_array_result_request,
                       .free = _efl_filter_model_array_result_free,
                       .data = req);
   res = eina_future_as_value(r);

 on_error:
   free(array);

   return res;
}

static unsigned int
_efl_filter_model_efl_model_children_count_get(const Eo *obj, Efl_Filter_Model_Data *pd)
{
   if (!pd->counting_started && pd->filter.cb)
     {
        pd->counting_started = EINA_TRUE;

        // Start watching for children now. The events come with the index of
        // the source, so this runs ahead of the listeners, whenever they were
        // added: only a SHRT_MIN one added after it could run first, as
        // callbacks of one priority run newest first.
        efl_event_callback_array_priority_add((Eo *)obj, filters_callbacks(), SHRT_MIN, pd);

        // Start counting (which may trigger filter being added asynchronously)
        pd->counted = efl_model_children_count_get(efl_super(obj, EFL_FILTER_MODEL_CLASS));
        pd->source_known = pd->counted;
        if (pd->counted > 0)
          {
             Eina_Future *f;
             unsigned int i;

             pd->listing = EINA_TRUE;
             pd->initial = malloc(pd->counted * sizeof (unsigned int));
             if (pd->initial) pd->initial_count = pd->counted;
             for (i = 0; i < pd->initial_count; i++)
               {
                  pd->initial[i] = i;
               }

             f = efl_model_children_slice_get(efl_ui_view_model_get(obj), 0, pd->counted);
             efl_future_then(obj, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                             .success = _efl_filter_model_array_fetch,
                             .error = _efl_filter_model_array_fetch_error,
                             .data = pd);
          }
     }

   // While a batch is raised, the children it describes: what a listener made
   // change since then is the next one
   if (pd->changes.raising) return pd->changes.count;
   return _efl_model_children_changes_count(&pd->changes);
}

static Eina_Value *
_efl_filter_model_efl_model_property_get(const Eo *obj, Efl_Filter_Model_Data *pd,
                                         const char *property)
{
   if (pd->self && eina_streq(property, EFL_COMPOSITE_MODEL_CHILD_INDEX))
     {
        // Not what it is mapped to: that is stale once the row is removed
        return eina_value_uint64_new(efl_composite_model_index_get(obj));
     }

   return efl_model_property_get(efl_super(obj, EFL_FILTER_MODEL_CLASS), property);
}

static unsigned int
_efl_filter_model_efl_composite_model_index_get(const Eo *obj, Efl_Filter_Model_Data *pd)
{
   unsigned int index = efl_composite_model_index_get(efl_super(obj, EFL_FILTER_MODEL_CLASS));

   // A row that was removed has no place any more, whatever it was mapped to
   if ((pd->self) && (index != 0xFFFFFFFF)) return pd->self->mapped;
   return index;
}

#include "efl_filter_model.eo.c"
