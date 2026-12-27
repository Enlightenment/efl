#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <limits.h>

#include <Eina.h>
#include <Efl.h>
#include <Ecore.h>

#include "ecore_private.h"
#include "Efl_Internal.h"
#include "efl_composite_model.eo.h"

typedef struct _Efl_Composite_Model_Data Efl_Composite_Model_Data;
typedef struct _Efl_Composite_Model_Slice_Request Efl_Composite_Model_Slice_Request;

struct _Efl_Composite_Model_Data
{
   EINA_RBTREE;

   Efl_Composite_Model *self;
   Efl_Model *source;
   Eina_Rbtree *indexed;
   Eina_Inlist *pending; // Efl_Composite_Model_Slice_Request not answered yet

   unsigned int index;
   unsigned int child_events; // child,added and removed applied since the last batch
   int child_events_grown; // how many more children they left

   Eina_Bool need_index : 1;
   Eina_Bool set_index : 1;
   Eina_Bool inserted : 1;
   Eina_Bool detached : 1; // never in the parent's index tree
   Eina_Bool retired : 1; // left the tree with a batch, may be handed out again
   Eina_Bool renumbered : 1; // waiting for its "child.index" notification
   Eina_Bool told : 1; // of the change the next count event of the source is about
   Eina_Bool own_batches : 1; // the class raises its own children,changed
   Eina_Bool own_count : 1; // and its own children,count,changed
};

struct _Efl_Composite_Model_Slice_Request
{
   EINA_INLIST;

   const Efl_Class *self;
   Eo *parent;
   Efl_Composite_Model_Data *pd;
   unsigned int start;
   unsigned int count; // rows asked for, dummies included
   unsigned int dummy_need;
   // Where each row asked for is now. The source answers with the rows it had when it
   // was asked, so rows that come or go in front of them before the answer move them.
   unsigned int index[];
};

static inline unsigned int
_request_index(const Efl_Composite_Model_Slice_Request *req, unsigned int i)
{
   // (a source may answer more than was asked for, a count of 0 being all of it to some)
   return (i < req->count) ? req->index[i] : (req->start + i);
}

static Eina_Rbtree_Direction
_children_indexed_cmp(const Efl_Composite_Model_Data *left,
                      const Efl_Composite_Model_Data *right,
                      void *data EINA_UNUSED)
{
   if (left->index < right->index)
     return EINA_RBTREE_LEFT;
   return EINA_RBTREE_RIGHT;
}

static int
_children_indexed_key(const Efl_Composite_Model_Data *node,
                      const int *key, int length EINA_UNUSED, void *data EINA_UNUSED)
{
   if (node->index > (unsigned int) *key) return 1;
   if (node->index < (unsigned int) *key) return -1;
   return 0;
}

// Marks every child whose index is at or above lower.
static void
_mark_from(Efl_Composite_Model_Data *root, Eina_Array *mark, const unsigned int lower)
{
   if (!root) return ;

   if (root->index >= lower)
     {
        eina_array_push(mark, root);
        _mark_from((void*) EINA_RBTREE_GET(root)->son[1], mark, lower);
     }
   _mark_from((void*) EINA_RBTREE_GET(root)->son[0], mark, lower);
}

// Whether a model lists "child.index" among its properties: it is a composite, or a model
// that knows where it is in its parent, and nothing here needs to keep that for it.
static Eina_Bool
_provides_index(Efl_Model *model)
{
   Eina_Iterator *properties;
   const char *property;
   Eina_Bool found = EINA_FALSE;

   properties = efl_model_properties_get(model);
   EINA_ITERATOR_FOREACH(properties, property)
     {
        if (eina_streq(property, EFL_COMPOSITE_MODEL_CHILD_INDEX))
          {
             found = EINA_TRUE;
             break;
          }
     }
   eina_iterator_free(properties);

   return found;
}

// The data of the callbacks on the source is this one's: none may outlive it
static void
_source_listen_stop(Efl_Composite_Model_Data *pd);

static void
_efl_composite_model_efl_object_invalidate(Eo *obj, Efl_Composite_Model_Data *pd)
{
   if (pd->inserted)
     {
        Eo *parent;

        parent = efl_parent_get(obj);
        if (efl_isa(parent, EFL_COMPOSITE_MODEL_CLASS))
          {
             Efl_Composite_Model_Data *ppd;

             ppd = efl_data_scope_get(parent, EFL_COMPOSITE_MODEL_CLASS);
             ppd->indexed = eina_rbtree_inline_remove(ppd->indexed, EINA_RBTREE_GET(pd),
                                                      EINA_RBTREE_CMP_NODE_CB(_children_indexed_cmp), NULL);
             pd->inserted = EINA_FALSE;
          }
        else
          {
             ERR("Unexpected parent change during the life of object: %s this might lead to crash.", efl_debug_name_get(obj));
          }
     }

   efl_invalidate(efl_super(obj, EFL_COMPOSITE_MODEL_CLASS));
}

static void
_proxy_insert(Efl_Composite_Model_Data *ppd, Efl_Composite_Model_Data *pd)
{
   Efl_Composite_Model_Data *lookup;

   lookup = (void*) eina_rbtree_inline_lookup(ppd->indexed, &pd->index, sizeof (int),
                                              EINA_RBTREE_CMP_KEY_CB(_children_indexed_key), NULL);
   if (lookup)
     {
        // The index is taken: this one stays out of the tree, and the one there
        // keeps following inserts and removals. (Eo keeps the object built here
        // whatever finalize returns, so returning the other one never replaced
        // it.) A model stacked on a composite without an index of its own, at 0,
        // is the usual case.
        pd->detached = EINA_TRUE;
        return;
     }

   ppd->indexed = eina_rbtree_inline_insert(ppd->indexed, EINA_RBTREE_GET(pd),
                                            EINA_RBTREE_CMP_NODE_CB(_children_indexed_cmp), NULL);
   pd->inserted = EINA_TRUE;
}

static Efl_Object *
_efl_composite_model_efl_object_finalize(Eo *obj, Efl_Composite_Model_Data *pd)
{
   Eo *parent;

   if (pd->source == NULL)
     {
        ERR("Source of the composite model wasn't defined at construction time.");
        return NULL;
     }

   pd->self = obj;

   parent = efl_parent_get(obj);
   // (a row whose source tells where it is has no index of its own to keep in step)
   if (efl_isa(parent, EFL_COMPOSITE_MODEL_CLASS) && pd->need_index &&
       !pd->inserted && !pd->detached)
     {
        _proxy_insert(efl_data_scope_get(parent, EFL_COMPOSITE_MODEL_CLASS), pd);
     }

   return obj;
}

static void
_efl_composite_model_index_set(Eo *obj EINA_UNUSED, Efl_Composite_Model_Data *pd, unsigned int index)
{
   if (pd->set_index || !pd->source)
     return ;
   pd->index = index;
   pd->set_index = EINA_TRUE;
}

static unsigned int
_efl_composite_model_index_get(const Eo *obj EINA_UNUSED, Efl_Composite_Model_Data *pd)
{
   Eina_Value *fetch;
   unsigned int r = EFL_MODEL_INDEX_GONE;

   // A row that keeps its own index, or that has left its source, is where it was put.
   if (pd->need_index || !pd->source)
     return pd->set_index ? pd->index : EFL_MODEL_INDEX_GONE;

   // The source says where it is, and the index of an event is a hint that does not
   // always say where it went: ask it every time. A composite answers its own property
   // from index_get, so for one the value need not be made.
   if (efl_isa(pd->source, EFL_COMPOSITE_MODEL_CLASS))
     return efl_composite_model_index_get(pd->source);

   fetch = efl_model_property_get(pd->source, EFL_COMPOSITE_MODEL_CHILD_INDEX);
   if (!eina_value_uint_convert(fetch, &r)) r = EFL_MODEL_INDEX_GONE;
   eina_value_free(fetch);

   return r;
}

/* The proxy of a row, as _efl_composite_lookup() finds or makes it. One that left the
 * tree with a batch and is asked for again takes the index it is now asked for at. */
static Efl_Model *
_efl_composite_model_row_proxy(const Efl_Class *klass, Eo *parent, Efl_Model *view,
                               unsigned int index)
{
   Efl_Composite_Model_Data *pd;
   Efl_Model *proxy;

   proxy = _efl_composite_lookup(klass, parent, view, index);
   if (!proxy || (index == EFL_MODEL_INDEX_GONE)) return proxy;

   pd = efl_data_scope_get(proxy, EFL_COMPOSITE_MODEL_CLASS);
   if (pd->retired)
     {
        pd->retired = EINA_FALSE;
        pd->index = index;
        _proxy_insert(efl_data_scope_get(parent, EFL_COMPOSITE_MODEL_CLASS), pd);
     }

   return proxy;
}

// A row came (added) or went at index at: move the rows that pending slices hold.
static void
_pending_shift(Efl_Composite_Model_Data *pd, unsigned int at, Eina_Bool added)
{
   Efl_Composite_Model_Slice_Request *req;
   unsigned int i;

   EINA_INLIST_FOREACH(pd->pending, req)
     {
        for (i = 0; i < req->count; i++)
          {
             unsigned int *index = &req->index[i];

             if ((*index == EFL_MODEL_INDEX_GONE) || (*index < at)) continue;
             if (added) (*index)++;
             else if (*index == at) *index = EFL_MODEL_INDEX_GONE;
             else (*index)--;
          }
     }
}

static void
_efl_composite_model_child_event(Efl_Composite_Model_Data *pd,
                                 const Efl_Model_Children_Event *ev,
                                 const Efl_Event_Description *description)
{
   Efl_Composite_Model_Data *cpd;
   Efl_Model_Children_Event cev = { 0 };
   Eina_Array mark;
   Eina_Array_Iterator iterator;
   unsigned int i;

   eina_array_step_set(&mark, sizeof (Eina_Array), 8);

   pd->child_events++;
   pd->child_events_grown += (description == EFL_MODEL_EVENT_CHILD_ADDED) ? 1 : -1;
   pd->told = EINA_TRUE;

   _pending_shift(pd, ev->index, description == EFL_MODEL_EVENT_CHILD_ADDED);

   // A child added at an index pushes the one that was there, and all above it, one further.
   // This has to be done before looking for the new child, or the old one at that index is it.
   if (description == EFL_MODEL_EVENT_CHILD_ADDED)
     {
        _mark_from((void*) pd->indexed, &mark, ev->index);
        EINA_ARRAY_ITER_NEXT(&mark, i, cpd, iterator)
          {
             cpd->index++;
             efl_ref(cpd->self);
          }
     }

   cev.index = ev->index;
   if (ev->child)
     {
        cev.child = _efl_composite_model_row_proxy(efl_class_get(pd->self),
                                                   pd->self, ev->child, ev->index);
     }
   else
     {
        cpd = (void*) eina_rbtree_inline_lookup(pd->indexed, &cev.index, sizeof (unsigned int),
                                                EINA_RBTREE_CMP_KEY_CB(_children_indexed_key), NULL);
        if (cpd) cev.child = efl_ref(cpd->self);
     }

   if (description == EFL_MODEL_EVENT_CHILD_REMOVED)
     {
        if (cev.child)
          {
             cpd = efl_data_scope_get(cev.child, EFL_COMPOSITE_MODEL_CLASS);

             // Remove child from lookup tree if it exist before triggering anything further
             pd->indexed = eina_rbtree_inline_remove(pd->indexed, EINA_RBTREE_GET(cpd),
                                                     EINA_RBTREE_CMP_NODE_CB(_children_indexed_cmp), NULL);
             cpd->inserted = EINA_FALSE;
             _source_listen_stop(cpd);
             efl_replace(&cpd->source, NULL);
          }

        // Everything above the removed one is one closer
        _mark_from((void*) pd->indexed, &mark, ev->index + 1);
        EINA_ARRAY_ITER_NEXT(&mark, i, cpd, iterator)
          {
             cpd->index--;
             efl_ref(cpd->self);
          }
     }

   efl_event_callback_call(pd->self, description, &cev);

   // The row that went has no place in the model any more. Its index would
   // still be the one of the row that is now there, and what is written
   // under it would be written to that one. (Only after the event, whose
   // listeners may still ask which row it was.)
   if ((description == EFL_MODEL_EVENT_CHILD_REMOVED) && (cev.child))
     {
        cpd = efl_data_scope_get(cev.child, EFL_COMPOSITE_MODEL_CLASS);
        if (cpd->set_index) cpd->index = EFL_MODEL_INDEX_GONE;
     }

   // Notify of the index change only after notifying of the removal top avoid overlap
   EINA_ARRAY_ITER_NEXT(&mark, i, cpd, iterator)
      {
         efl_model_properties_changed(cpd->self, EFL_COMPOSITE_MODEL_CHILD_INDEX);
         efl_unref(cpd->self);
      }
   eina_array_flush(&mark);

   efl_unref(cev.child);
}

static void
_efl_composite_model_child_added(void *data, const Efl_Event *event)
{
   Efl_Composite_Model_Data *pd = data;
   Efl_Model_Children_Event *ev = event->info;

   _efl_composite_model_child_event(pd, ev, EFL_MODEL_EVENT_CHILD_ADDED);
}

static void
_efl_composite_model_child_removed(void *data, const Efl_Event *event)
{
   Efl_Composite_Model_Data *pd = data;
   Efl_Model_Children_Event *ev = event->info;

   _efl_composite_model_child_event(pd, ev, EFL_MODEL_EVENT_CHILD_REMOVED);
}

// The proxies with an index in [lower, upper), by ascending index
static void
_proxies_collect(Efl_Composite_Model_Data *root, Eina_Array *proxies,
                 unsigned int lower, unsigned int upper)
{
   if (!root) return;

   // The greater indices are in son[0]
   if (root->index >= lower)
     _proxies_collect((void*) EINA_RBTREE_GET(root)->son[1], proxies, lower, upper);
   if ((root->index >= lower) && (root->index < upper))
     eina_array_push(proxies, root);
   if (root->index < upper)
     _proxies_collect((void*) EINA_RBTREE_GET(root)->son[0], proxies, lower, upper);
}

static void
_proxy_tree_remove(Efl_Composite_Model_Data *ppd, Efl_Composite_Model_Data *pd)
{
   ppd->indexed = eina_rbtree_inline_remove(ppd->indexed, EINA_RBTREE_GET(pd),
                                            EINA_RBTREE_CMP_NODE_CB(_children_indexed_cmp), NULL);
   pd->inserted = EINA_FALSE;
}

// The row left: it has no index any more, until it is asked for again
static void
_proxy_retire(Efl_Composite_Model_Data *ppd, Efl_Composite_Model_Data *pd)
{
   _proxy_tree_remove(ppd, pd);
   pd->index = EFL_MODEL_INDEX_GONE;
   pd->set_index = EINA_TRUE;
   pd->retired = EINA_TRUE;
}

static void
_proxy_renumber(Efl_Composite_Model_Data *pd, unsigned int index, Eina_Array *renumbered)
{
   pd->index = index;
   if (pd->renumbered) return;
   pd->renumbered = EINA_TRUE;
   efl_ref(pd->self);
   eina_array_push(renumbered, pd);
}

/* A run of ascending splices, in one pass over the proxies it can touch. */
static void
_proxies_splice(Efl_Composite_Model_Data *pd, const Efl_Model_Children_Step *run,
                unsigned int steps, Eina_Array *renumbered)
{
   Efl_Composite_Model_Data *cpd;
   Eina_Array proxies;
   unsigned int *indices;
   unsigned int i, step = 0, count, at;
   int shift = 0;

   eina_array_step_set(&proxies, sizeof (Eina_Array), 32);
   _proxies_collect((void*) pd->indexed, &proxies, run[0].index, EFL_MODEL_INDEX_GONE);
   count = eina_array_count(&proxies);
   indices = malloc(count * sizeof (unsigned int));
   if (!indices) goto end;

   for (i = 0; i < count; i++)
     {
        cpd = eina_array_data_get(&proxies, i);
        indices[i] = EFL_MODEL_INDEX_GONE;

        // `at` is where the step is in the indices the proxies still have
        while (step < steps)
          {
             at = run[step].index - shift;
             if ((cpd->index < at) || ((cpd->index - at) < run[step].removed)) break;
             shift += (int) (run[step].added - run[step].removed);
             step++;
          }
        if ((step == steps) || (cpd->index < (run[step].index - shift)))
          indices[i] = cpd->index + shift;
     }

   // Removed while the tree is still sorted, and the others keep their order
   for (i = 0; i < count; i++)
     {
        if (indices[i] == EFL_MODEL_INDEX_GONE)
          _proxy_retire(pd, eina_array_data_get(&proxies, i));
     }
   for (i = 0; i < count; i++)
     {
        cpd = eina_array_data_get(&proxies, i);
        if ((indices[i] != EFL_MODEL_INDEX_GONE) && (indices[i] != cpd->index))
          _proxy_renumber(cpd, indices[i], renumbered);
     }

   free(indices);
 end:
   eina_array_flush(&proxies);
}

static void
_proxies_reorder(Efl_Composite_Model_Data *pd, const Efl_Model_Children_Step *step,
                 Eina_Array *renumbered)
{
   const unsigned int *moved = step->moved.mem;
   Efl_Composite_Model_Data *cpd;
   Eina_Array proxies;
   Eina_Array_Iterator iterator;
   unsigned int i;

   eina_array_step_set(&proxies, sizeof (Eina_Array), 32);
   _proxies_collect((void*) pd->indexed, &proxies, step->index, step->index + step->removed);

   EINA_ARRAY_ITER_NEXT(&proxies, i, cpd, iterator)
     _proxy_tree_remove(pd, cpd);
   EINA_ARRAY_ITER_NEXT(&proxies, i, cpd, iterator)
     {
        if (moved[cpd->index - step->index] != cpd->index)
          _proxy_renumber(cpd, moved[cpd->index - step->index], renumbered);
        _proxy_insert(pd, cpd);
     }

   eina_array_flush(&proxies);
}

static void
_pending_follow(Efl_Composite_Model_Data *pd, const Efl_Model_Children_Step *run,
                unsigned int steps)
{
   Efl_Composite_Model_Slice_Request *req;
   Eina_Slice slice;
   unsigned int i;

   slice.len = steps * sizeof (Efl_Model_Children_Step);
   slice.mem = run;
   EINA_INLIST_FOREACH(pd->pending, req)
     {
        for (i = 0; i < req->count; i++)
          req->index[i] = efl_model_children_steps_index_follow(&slice, req->index[i]);
     }
}

static void
_proxies_retire_all(Efl_Composite_Model_Data *pd)
{
   while (pd->indexed)
     _proxy_retire(pd, (void*) pd->indexed);
}

/* Whether the child,added and child,removed that came before a batch are the whole of
 * its splices, all before any reorder. A batch says what they come to: a row
 * that came and left is in two events and in no step, so it may have fewer rows
 * than there were events, and grows the model by as much. */
static Eina_Bool
_child_events_cover(unsigned int events, int grown, const Efl_Model_Children_Step *step,
                    unsigned int count)
{
   unsigned int i, rows = 0;
   Eina_Bool reordered = EINA_FALSE;

   for (i = 0; i < count; i++)
     {
        if (step[i].moved.len)
          {
             reordered = EINA_TRUE;
             continue;
          }
        if (reordered) return EINA_FALSE;
        rows += step[i].removed + step[i].added;
        grown -= (int) step[i].added - (int) step[i].removed;
     }

   return !grown && (rows <= events);
}

/* The batch of the source, applied to the proxies and the pending slices, then raised
 * on this model. The splices a source also raised child,added or child,removed for are
 * applied already: only its reorders are left. Where those events and the batch do not
 * tell of the same rows, none of the proxies can be trusted. */
static void
_efl_composite_model_source_children_changed(void *data, const Efl_Event *event)
{
   Efl_Composite_Model_Data *pd = data;
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int i, end, count = EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step);
   Eina_Bool applied = !!pd->child_events;
   Efl_Composite_Model_Data *cpd;
   Eina_Array renumbered;
   Eina_Array_Iterator iterator;
   Eo *obj = pd->self;

   if (applied && !_child_events_cover(pd->child_events, pd->child_events_grown, step, count))
     {
        // Replacing everything is how a model says it, any other batch is a bug
        if ((count == 1) && !step->index)
          DBG("The batch of %p replaces more than its child events told of.", event->object);
        else
          ERR("The batch of %p is not what its child events told of.", event->object);
        _proxies_retire_all(pd);
     }
   pd->child_events = 0;
   pd->child_events_grown = 0;
   pd->told = _efl_model_children_steps_count_changed(steps);

   eina_array_step_set(&renumbered, sizeof (Eina_Array), 8);
   for (i = 0; i < count; i = end)
     {
        end = i + 1;
        if (step[i].moved.len)
          {
             _proxies_reorder(pd, step + i, &renumbered);
             _pending_follow(pd, step + i, 1);
             continue;
          }

        while ((end < count) && !step[end].moved.len &&
               (step[end].index >= (step[end - 1].index + step[end - 1].added)))
          end++;
        if (applied) continue;
        _proxies_splice(pd, step + i, end - i, &renumbered);
        _pending_follow(pd, step + i, end - i);
     }

   efl_ref(obj);
   // (a class that raises its own batches does so from a listener of its own)
   if (!pd->own_batches)
     efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILDREN_CHANGED, event->info);

   EINA_ARRAY_ITER_NEXT(&renumbered, i, cpd, iterator)
     {
        cpd->renumbered = EINA_FALSE;
        efl_model_properties_changed(cpd->self, EFL_COMPOSITE_MODEL_CHILD_INDEX);
        efl_unref(cpd->self);
     }
   eina_array_flush(&renumbered);
   efl_unref(obj);
}

/* A count event that no batch or child event came before: the source cannot say how its
 * children changed, so every row it had is taken to have left. */
static void
_efl_composite_model_source_count_changed(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Composite_Model_Data *pd = data;
   Eina_Bool told = pd->told;

   pd->told = EINA_FALSE;
   pd->child_events = 0;
   pd->child_events_grown = 0;
   if (!told) _proxies_retire_all(pd);

   if (!pd->own_count)
     efl_event_callback_call(pd->self, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

void
_efl_composite_model_announces_own(Eo *obj, Eina_Bool count)
{
   Efl_Composite_Model_Data *pd = efl_data_scope_get(obj, EFL_COMPOSITE_MODEL_CLASS);

   pd->own_batches = EINA_TRUE;
   pd->own_count = !!count;
}

EFL_CALLBACKS_ARRAY_DEFINE(composite_callbacks,
                           { EFL_MODEL_EVENT_CHILD_ADDED, _efl_composite_model_child_added },
                           { EFL_MODEL_EVENT_CHILD_REMOVED, _efl_composite_model_child_removed });

EFL_CALLBACKS_ARRAY_DEFINE(composite_change_callbacks,
                           { EFL_MODEL_EVENT_CHILDREN_CHANGED,
                             _efl_composite_model_source_children_changed },
                           { EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                             _efl_composite_model_source_count_changed });

static void
_source_listen_stop(Efl_Composite_Model_Data *pd)
{
   if (!pd->source) return;
   efl_event_callback_array_del(pd->source, composite_callbacks(), pd);
   efl_event_callback_array_del(pd->source, composite_change_callbacks(), pd);
}

static void
_efl_composite_model_efl_ui_view_model_set(Eo *obj EINA_UNUSED, Efl_Composite_Model_Data *pd, Efl_Model *model)
{
   if (pd->source == model) return;
   if (pd->source != NULL)
     {
        ERR("Source already set for composite model. It can only be set once.");
        return ;
     }
   pd->source = efl_ref(model);
   pd->self = obj;

   efl_event_callback_array_add(model, composite_callbacks(), pd);
   // Ahead of the source's other listeners, and of those a class adds after this one,
   // so that the proxies are in place when those are told
   efl_event_callback_array_priority_add(model, composite_change_callbacks(),
                                         EFL_CALLBACK_PRIORITY_BEFORE - 1, pd);
   efl_event_callback_forwarder_priority_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, EFL_CALLBACK_PRIORITY_BEFORE, obj);

   pd->need_index = !_provides_index(model);
}

static Efl_Model *
_efl_composite_model_efl_ui_view_model_get(const Eo *obj EINA_UNUSED, Efl_Composite_Model_Data *pd)
{
   return pd->source;
}

static Eina_Future *
_efl_composite_model_efl_model_property_set(Eo *obj, Efl_Composite_Model_Data *pd,
                                            const char *property, Eina_Value *value)
{
   if (pd->need_index && eina_streq(property, EFL_COMPOSITE_MODEL_CHILD_INDEX))
     {
        if (pd->set_index || !pd->source)
          return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_READ_ONLY);
        if (!eina_value_uint_convert(value, &pd->index))
          return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_UNKNOWN);
        pd->set_index = EINA_TRUE;
        return efl_loop_future_resolved(obj, eina_value_uint_init(pd->index));
     }
   return efl_model_property_set(pd->source, property, value);
}

static Eina_Value *
_efl_composite_model_efl_model_property_get(const Eo *obj EINA_UNUSED, Efl_Composite_Model_Data *pd,
                                            const char *property)
{
   Eina_Value *try;
   if (pd->need_index && eina_streq(property, EFL_COMPOSITE_MODEL_CHILD_INDEX))
     {
        if (pd->set_index)
          return eina_value_uint_new(pd->index);
        return eina_value_error_new(EAGAIN);
     }
   /* The source first: this model is a view on it, and what it would find
      on itself through Efl.Loop_Model's reflection is its own Eo properties,
      such as Efl.Object's "name" and "comment", which would hide a source's
      data of the same name. Only what the source does not have falls back
      to them. */
   if (!pd->source)
     return efl_model_property_get(efl_super(obj, EFL_COMPOSITE_MODEL_CLASS), property);
   try = efl_model_property_get(pd->source, property);
   if (eina_value_type_get(try) == EINA_VALUE_TYPE_ERROR)
     {
        Eina_Error err = EINA_ERROR_NOT_IMPLEMENTED;

        if (eina_value_error_get(try, &err) &&
            ((err == EINA_ERROR_NOT_IMPLEMENTED) || (err == EFL_MODEL_ERROR_NOT_FOUND)))
          {
             Eina_Value *own;

             own = efl_model_property_get(efl_super(obj, EFL_COMPOSITE_MODEL_CLASS), property);
             /* Neither has it: what the source said is the answer. */
             if (eina_value_type_get(own) == EINA_VALUE_TYPE_ERROR)
               {
                  eina_value_free(own);
                  return try;
               }
             eina_value_free(try);
             return own;
          }
     }
   return try;
}

static Eina_Iterator *
_efl_composite_model_efl_model_properties_get(const Eo *obj EINA_UNUSED, Efl_Composite_Model_Data *pd)
{
   if (pd->need_index)
     {
        static const char *composite_properties[] = {
          EFL_COMPOSITE_MODEL_CHILD_INDEX
        };

        return eina_multi_iterator_new(efl_model_properties_get(pd->source),
                                       EINA_C_ARRAY_ITERATOR_NEW(composite_properties));
     }
   return efl_model_properties_get(pd->source);
}

static unsigned int
_efl_composite_model_efl_model_children_count_get(const Eo *obj EINA_UNUSED, Efl_Composite_Model_Data *pd)
{
   return efl_model_children_count_get(pd->source);
}

static void
_efl_composite_model_detach(Eo *obj)
{
   Efl_Composite_Model_Data *pd = efl_data_scope_get(obj, EFL_COMPOSITE_MODEL_CLASS);

   pd->detached = EINA_TRUE;
}

// A row that left before the slice holding it was answered: still the row, at no index,
// and out of the index tree, so nothing that comes later at its old index is mistaken
// for it.
static Eo *
_efl_composite_gone_add(const Efl_Class *klass, Eo *parent, Efl_Model *view)
{
   return efl_add_ref(klass, parent,
                      _efl_composite_model_detach(efl_added),
                      efl_ui_view_model_set(efl_added, view),
                      efl_composite_model_index_set(efl_added, EFL_MODEL_INDEX_GONE),
                      efl_loop_model_volatile_make(efl_added));
}

Eina_Future *
_efl_composite_model_announced_slice(Eo *obj, Eina_Inarray *pending,
                                     unsigned int start, unsigned int count,
                                     Efl_Composite_Model_Row_Get row)
{
   Eina_Slice steps;
   Eina_Future **r;
   Eina_Future *f;
   unsigned int i, at;

   steps.len = eina_inarray_count(pending) * sizeof (Efl_Model_Children_Step);
   steps.mem = eina_inarray_nth(pending, 0);

   r = calloc(count + 1, sizeof (Eina_Future *));
   if (!r) return efl_loop_future_rejected(obj, ENOMEM);

   for (i = 0; i < count; i++)
     {
        at = efl_model_children_steps_index_follow(&steps, start + i);
        if (at == EFL_MODEL_INDEX_GONE)
          {
             Eo *dummy, *proxy;

             dummy = efl_add(EFL_GENERIC_MODEL_CLASS, obj);
             proxy = _efl_composite_gone_add(efl_class_get(obj), obj, dummy);
             efl_parent_set(dummy, proxy);
             r[i] = efl_loop_future_resolved(obj, eina_value_object_init(proxy));
             efl_unref(proxy);
          }
        else
          {
             r[i] = row(obj, at);
          }
     }
   r[i] = EINA_FUTURE_SENTINEL;

   f = efl_future_then(obj, eina_future_all_array(r), .success = _efl_future_all_repack);
   free(r);

   return f;
}

static Eina_Value
_efl_composite_model_then(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   Efl_Composite_Model_Slice_Request *req = data;
   unsigned int i, len;
   Eina_Value r = EINA_VALUE_EMPTY;
   Eo *target = NULL;

   eina_value_array_setup(&r, EINA_VALUE_TYPE_OBJECT, 4);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        Eo *composite;

        // Fetch an existing composite model for this model or create a new one if none exist.
        // A row that tells where it is says so itself when it left, and the index of the
        // event that put this one here may only have been a hint.
        if ((_request_index(req, i) == EFL_MODEL_INDEX_GONE) && !_provides_index(target))
          composite = _efl_composite_gone_add(req->self, req->parent, target);
        else
          composite = _efl_composite_model_row_proxy(req->self, req->parent, target,
                                                     _request_index(req, i));
        if (!composite) continue;

        eina_value_array_append(&r, composite);
        // Dropping this scope reference
        efl_unref(composite);
     }

   while (req->dummy_need)
     {
        Eo *dummy, *dummy_proxy;

        // Create a dummy object and its proxy
        dummy = efl_add(EFL_GENERIC_MODEL_CLASS, req->parent);
        dummy_proxy = efl_add_ref(req->self, req->parent,
                                  efl_ui_view_model_set(efl_added, dummy),
                                  efl_composite_model_index_set(efl_added, _request_index(req, i)),
                                  efl_loop_model_volatile_make(efl_added));
        efl_parent_set(dummy, dummy_proxy);

        eina_value_array_append(&r, dummy_proxy);
        efl_unref(dummy_proxy);

        req->dummy_need--;
        i++;
     }

   return r;
}

static void
_efl_composite_model_clean(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead_future EINA_UNUSED)
{
   Efl_Composite_Model_Slice_Request *req = data;

   req->pd->pending = eina_inlist_remove(req->pd->pending, EINA_INLIST_GET(req));
   efl_unref(req->parent);
   free(data);
}

static Eina_Future *
_efl_composite_model_efl_model_children_slice_get(Eo *obj,
                                                  Efl_Composite_Model_Data *pd,
                                                  unsigned int start,
                                                  unsigned int count)
{
   Efl_Composite_Model_Slice_Request *req;
   Eina_Future *f;
   unsigned int source_count, self_count;
   unsigned int req_count, i;

   // A count that wraps start + count around asks for nothing that exists (it would pass the
   // check below, and size what the answer is waited for with)
   if (count > UINT_MAX - start)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   source_count = efl_model_children_count_get(pd->source);
   self_count = efl_model_children_count_get(obj);

   if (start + count > source_count &&
       start + count > self_count)
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   if (start > source_count)
     {
        Eina_Value r = EINA_VALUE_EMPTY;

        i = 0;
        eina_value_array_setup(&r, EINA_VALUE_TYPE_OBJECT, 4);

        while (count)
          {
             Eo *dummy, *dummy_proxy;

             // Create a dummy object and its proxy
             dummy = efl_add(EFL_GENERIC_MODEL_CLASS, obj);
             dummy_proxy = efl_add_ref(efl_class_get(obj), obj,
                                       efl_ui_view_model_set(efl_added, dummy),
                                       efl_composite_model_index_set(efl_added, start + i),
                                       efl_loop_model_volatile_make(efl_added));
             efl_parent_set(dummy, dummy_proxy);

             eina_value_array_append(&r, dummy_proxy);
             efl_unref(dummy_proxy);

             count--;
             i++;
          }

        return efl_loop_future_resolved(obj, r);
     }

   req_count = start + count > source_count ? source_count - start : count;
   f = efl_model_children_slice_get(pd->source, start, req_count);
   if (!f) return NULL;

   req = malloc(sizeof (Efl_Composite_Model_Slice_Request) + count * sizeof (unsigned int));
   if (!req)
     {
        eina_future_cancel(f);
        return efl_loop_future_rejected(obj, ENOMEM);
     }

   req->self = efl_class_get(obj);
   req->parent = efl_ref(obj);
   req->pd = pd;
   req->start = start;
   req->count = count;
   for (i = 0; i < count; i++)
     {
        req->index[i] = start + i;
     }
   if (start + count < source_count)
     req->dummy_need = 0;
   else
     req->dummy_need = count - (source_count - start);
   pd->pending = eina_inlist_append(pd->pending, EINA_INLIST_GET(req));

   return efl_future_then(obj, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                          .success = _efl_composite_model_then,
                          .free = _efl_composite_model_clean,
                          .data = req);
}

static Efl_Object *
_efl_composite_model_efl_model_child_add(Eo *obj EINA_UNUSED,
                                         Efl_Composite_Model_Data *pd)
{
   return efl_model_child_add(pd->source);
}

static void
_efl_composite_model_efl_model_child_del(Eo *obj EINA_UNUSED,
                                         Efl_Composite_Model_Data *pd,
                                         Efl_Object *child)
{
   efl_model_child_del(pd->source, efl_ui_view_model_get(child));
}

static void
_efl_composite_model_efl_object_destructor(Eo *obj, Efl_Composite_Model_Data *pd)
{
   if (pd->source)
     {
        _source_listen_stop(pd);
        efl_event_callback_forwarder_del(pd->source, EFL_MODEL_EVENT_PROPERTIES_CHANGED, obj);
        efl_replace(&pd->source, NULL);
     }

   efl_destructor(efl_super(obj, EFL_COMPOSITE_MODEL_CLASS));
}

#include "efl_composite_model.eo.c"
