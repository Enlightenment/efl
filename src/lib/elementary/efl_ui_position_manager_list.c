#ifdef HAVE_CONFIG_H
#include "elementary_config.h"
#endif


#include <limits.h>
#include <Efl_Ui.h>
#include <Elementary.h>
#include "elm_widget.h"
#include "elm_priv.h"
#include "efl_ui_position_manager_common.h"

#define MY_CLASS      EFL_UI_POSITION_MANAGER_LIST_CLASS
#define MY_DATA_GET(obj, pd) \
  Efl_Ui_Position_Manager_List_Data *pd = efl_data_scope_get(obj, MY_CLASS);

typedef struct {
   Api_Callbacks callbacks;

   Eina_Future *rebuild_absolut_size;
   int *size_cache;
   Efl_Gfx_Entity *last_group;
   Efl_Ui_Win *window;
   Evas *canvas;

   Vis_Segment prev_run;

   Eina_Rect viewport;
   Eina_Size2D abs_size;
   Eina_Vector2 scroll_position;

   Efl_Ui_Layout_Orientation dir;

   unsigned int size;
   unsigned int cache_size;
   // Items of the cache that are to be asked for again (dirty_lo <= dirty_hi), once it is needed
   unsigned int dirty_lo;
   unsigned int dirty_hi;
   int average_item_size;
   int maximum_min_size;
   // The version of what the provider estimated when the cache was built
   unsigned int estimate_version;
   Eina_Bool dirty : 1;
   // Some of what the cache holds is an estimate of the provider: no change is
   // known to leave the rest of it as it is
   Eina_Bool estimated : 1;
   // A change was told since, and it is not known yet if what is estimated is the same
   Eina_Bool estimate_check : 1;
} Efl_Ui_Position_Manager_List_Data;

/*
 * The here used cache is a sum map
 * Every element in the cache contains the sum of the previous element, and the size of the current item
 * This is usefull as a lookup of all previous items is O(1).
 * The tradeoff that makes the cache performant here is, that we only need to walk the whole list of items once in the beginning.
 * Every other walk of the items is at max the maximum number of items you get into the maximum distance between the average item size and a actaul item size.
 */

static void
cache_invalidate(Eo *obj EINA_UNUSED, Efl_Ui_Position_Manager_List_Data *pd)
{
   if (pd->size_cache)
     free(pd->size_cache);
   pd->size_cache = NULL;
   pd->cache_size = 0;
   pd->dirty = EINA_FALSE;
   pd->estimated = EINA_FALSE;
   pd->estimate_check = EINA_FALSE;
}

static void _cache_changes_apply(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd);

static void
cache_require(Eo *obj EINA_UNUSED, Efl_Ui_Position_Manager_List_Data *pd)
{
   unsigned int i;
   const unsigned int len = 100;
   Efl_Ui_Position_Manager_Size_Batch_Entity size_buffer[len];
   Efl_Ui_Position_Manager_Size_Batch_Result size_result;
   unsigned int batch_start = 0, filled = 0;

   if (pd->size_cache)
     {
        // What changed since is asked for now, all at once
        if ((pd->dirty) || (pd->size != pd->cache_size) || (pd->estimate_check))
          {
             _cache_changes_apply(obj, pd);
          }
        if (pd->size_cache) return;
     }

   if (pd->size == 0)
     {
        pd->size_cache = NULL;
        pd->average_item_size = 0;
        return;
     }

   pd->size_cache = calloc(pd->size + 1, sizeof(int));
   if (!pd->size_cache) return;
   pd->size_cache[0] = 0;
   pd->maximum_min_size = 0;
   pd->estimated = EINA_FALSE;
   pd->estimate_check = EINA_FALSE;

   for (i = 0; i < pd->size; ++i)
     {
        Eina_Size2D size;
        int step;
        int min;

        // A provider may fill fewer than it was asked for: what it did not is asked again
        if (i >= batch_start + filled)
          {
             size_result = _batch_request_size(pd->callbacks, i, pd->size, MIN(len, pd->size - i),
                                               EINA_TRUE, size_buffer);
             filled = MIN(size_result.filled_items, len);
             batch_start = i;
             if (size_result.estimated) pd->estimated = EINA_TRUE;
             pd->estimate_version = size_result.estimate_version;
             if (!filled)
               {
                  // Not a cache of what is not known
                  cache_invalidate(obj, pd);
                  return;
               }
          }
        size = size_buffer[i - batch_start].size;

        if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
          {
             step = size.h;
             min = size.w;
          }
        else
          {
             step = size.w;
             min = size.h;
          }
        pd->size_cache[i + 1] = pd->size_cache[i] + step;
        pd->maximum_min_size = MAX(pd->maximum_min_size, min);
        /* no point iterating further if size calc can't be done yet */
        //if ((!i) && (!pd->maximum_min_size)) break;
     }
   pd->cache_size = pd->size;
   pd->average_item_size = pd->size_cache[pd->size]/pd->size;
   if ((!pd->average_item_size) && (!pd->maximum_min_size))
     cache_invalidate(obj, pd);
}

/*
 * A change to a few items does not make the rest of the cache wrong, only
 * shifted: the sum of every item after the change moves by what the change
 * added. Asking again for all of the items to learn that is what made a list
 * that grows by one item at a time ask for every item it had at each addition.
 *
 * What changed is not asked for at once but when the cache is next needed (the
 * job that follows a change), everything that came in the meantime together:
 * asking a provider about an item it has not got yet can be a request for that
 * item, and a request for each of a thousand items added in a row is not the
 * same as a request for a thousand items, and what a provider says in the
 * middle of a change is not what it says once the change is done.
 *
 * What is not known about the other items is whether they are the same, if
 * the answer of the provider is something that changes under them. A provider
 * that gives an estimate (the average of what was measured, say) says so with
 * the result of the size callback, and gives a version of it that is another
 * when the estimate is. What the cache has of the items that were not told of
 * is then as good as the version is the same, which is asked again after any
 * change (once, for all that came together), and the cache is built again when
 * it is not.
 *
 * For one that does not say so but whose answer changes still (the size of the
 * view before anything was measured, which a shared size replaces when the
 * first item is: measuring the last of three items makes the other two the
 * size it has), the first and the last item the cache had, which are asked
 * again if they were not among those just asked, must be the size the cache
 * has, or the incremental update is given up for a full one. That catches the
 * providers that change all of their answers, not those that change some.
 *
 * The maximum of the minimum size is only ever raised by these updates: an
 * item that leaves does not tell its own, and it is a bound that stays
 * until the next full build.
 */
static Eina_Bool
_cache_range_ask(Efl_Ui_Position_Manager_List_Data *pd, unsigned int start, unsigned int end,
                 int *steps, int *max_min, Eina_Bool *estimated, unsigned int *version)
{
   Efl_Ui_Position_Manager_Size_Batch_Entity size_buffer[100];
   Efl_Ui_Position_Manager_Size_Batch_Result size_result;
   unsigned int i, batch_start = start, filled = 0;

   for (i = start; i < end; i++)
     {
        Eina_Size2D size;
        int min, step;

        // A provider may fill fewer than it was asked for: what it did not is asked again
        if (i >= batch_start + filled)
          {
             size_result = _batch_request_size(pd->callbacks, i, end, MIN(100, end - i),
                                               EINA_TRUE, size_buffer);
             filled = MIN(size_result.filled_items, 100);
             batch_start = i;
             if (size_result.estimated) *estimated = EINA_TRUE;
             *version = size_result.estimate_version;
             if (filled == 0) return EINA_FALSE;
          }
        size = size_buffer[i - batch_start].size;
        if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
          {
             step = size.h;
             min = size.w;
          }
        else
          {
             step = size.w;
             min = size.h;
          }
        steps[i - start] = step;
        *max_min = MAX(*max_min, min);
     }
   return EINA_TRUE;
}

// The item of the cache is of the size the cache has for it.
static Eina_Bool
_cache_probe(Efl_Ui_Position_Manager_List_Data *pd, unsigned int item)
{
   int step = 0, max_min = 0;
   unsigned int version = 0;
   Eina_Bool estimated = EINA_FALSE;

   if (item >= pd->cache_size) return EINA_TRUE;
   if (!_cache_range_ask(pd, item, item + 1, &step, &max_min, &estimated, &version))
     {
        return EINA_FALSE;
     }
   // (the cache is not as it was if what is estimated is not, whatever this item is)
   if ((pd->estimated) && (version != pd->estimate_version)) return EINA_FALSE;
   return (pd->size_cache[item + 1] - pd->size_cache[item]) == step;
}

// What the cache holds is checked after it was changed, on the first and the
// last of its items, if they are not among those that were just asked.
static void
_cache_checked(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd,
               unsigned int lo1, unsigned int hi1, unsigned int lo2, unsigned int hi2)
{
   unsigned int probes[2];
   unsigned int i;

   if (!pd->cache_size) goto full;
   pd->average_item_size = pd->size_cache[pd->cache_size] / pd->cache_size;
   if (!pd->average_item_size && !pd->maximum_min_size) goto full;

   probes[0] = 0;
   probes[1] = pd->cache_size - 1;
   for (i = 0; i < 2; i++)
     {
        if (((probes[i] >= lo1) && (probes[i] <= hi1)) ||
            ((probes[i] >= lo2) && (probes[i] <= hi2)) ||
            (i && (probes[0] == probes[1])))
          continue;
        if (!_cache_probe(pd, probes[i])) goto full;
     }
   return;

 full:
   cache_invalidate(obj, pd);
}

static void
_cache_dirty(Efl_Ui_Position_Manager_List_Data *pd, unsigned int start, unsigned int end)
{
   if (!pd->dirty)
     {
        pd->dirty_lo = start;
        pd->dirty_hi = end;
        pd->dirty = EINA_TRUE;
        return;
     }
   pd->dirty_lo = MIN(pd->dirty_lo, start);
   pd->dirty_hi = MAX(pd->dirty_hi, end);
}

// The items that changed are asked for, then those appended
static void
_cache_changes_apply(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd)
{
   unsigned int from, to, i;
   // What is asked here (nothing, when the low one is above the high one)
   unsigned int dirty_lo = 1, dirty_hi = 0, new_lo = 1, new_hi = 0;
   int *cache, *steps;
   int max_min = pd->maximum_min_size;
   int old_end, delta;
   unsigned int version = pd->estimate_version;
   Eina_Bool estimated = EINA_FALSE;

   if (pd->size < pd->cache_size) goto full;
   // Any change may have changed what the provider estimates for the items it was not told of:
   // if it did, those are asked for again, which is the cache built again
   if (pd->estimated && pd->estimate_check)
     {
        int step = 0, none = 0;
        Eina_Bool ignored = EINA_FALSE;

        pd->estimate_check = EINA_FALSE;
        if (pd->cache_size &&
            (!_cache_range_ask(pd, 0, 1, &step, &none, &ignored, &version) ||
             version != pd->estimate_version))
          goto full;
     }
   pd->estimate_check = EINA_FALSE;

   if (pd->dirty)
     {
        from = pd->dirty_lo;
        to = MIN(pd->dirty_hi + 1, pd->cache_size);
        pd->dirty = EINA_FALSE;
        if (from < to)
          {
             steps = malloc((to - from) * sizeof (int));
             if (!steps) goto full;
             if (!_cache_range_ask(pd, from, to, steps, &max_min, &estimated, &version))
               {
                  free(steps);
                  goto full;
               }
             dirty_lo = from;
             dirty_hi = to - 1;
             old_end = pd->size_cache[to];
             for (i = from; i < to; i++)
               {
                  pd->size_cache[i + 1] = pd->size_cache[i] + steps[i - from];
               }
             free(steps);
             // What is after the range moves by what the range gained
             delta = pd->size_cache[to] - old_end;
             if (delta)
               {
                  for (i = to + 1; i <= pd->cache_size; i++)
                    {
                       pd->size_cache[i] += delta;
                    }
               }
          }
     }

   from = pd->cache_size;
   to = pd->size;
   if (to > from)
     {
        steps = malloc((to - from) * sizeof (int));
        if (!steps) goto full;
        if (!_cache_range_ask(pd, from, to, steps, &max_min, &estimated, &version))
          {
             free(steps);
             goto full;
          }
        cache = realloc(pd->size_cache, (to + 1) * sizeof (int));
        if (!cache)
          {
             free(steps);
             goto full;
          }
        pd->size_cache = cache;
        for (i = from; i < to; i++)
          {
             cache[i + 1] = cache[i] + steps[i - from];
          }
        free(steps);
        pd->cache_size = to;
        new_lo = from;
        new_hi = to - 1;
     }

   // What was asked is told with the estimate the others have, or they are not what they were
   if ((pd->estimated) && (version != pd->estimate_version)) goto full;
   pd->maximum_min_size = max_min;
   if (estimated && !pd->estimated)
     {
        pd->estimated = EINA_TRUE;
        pd->estimate_version = version;
     }
   _cache_checked(obj, pd, dirty_lo, dirty_hi, new_lo, new_hi);
   return;

 full:
   cache_invalidate(obj, pd);
}

// A size the provider is to be asked for, while a batch is applied
#define SIZE_UNKNOWN INT_MIN

// What splices done in place may cost before unfolding costs less, counted in
// moves of the tail. A removal also takes what left out of the sums after it.
#define SPLICES_IN_PLACE_COST_MAX 56
#define SPLICE_REMOVAL_COST 7

/*
 * One splice of the cache in place: what follows it moves in one go, and its
 * sums only change when something left. The items that came are of no size
 * until they are asked for.
 */
static Eina_Bool
_cache_splice(Efl_Ui_Position_Manager_List_Data *pd, const Efl_Model_Children_Step *step)
{
   unsigned int i, index = step->index, added = step->added;
   unsigned int covered, kept, new_size;
   int *cache = pd->size_cache;
   int gone;

   // Past what the cache has: asked for with the others that came, when it is needed
   if (index >= pd->cache_size) return EINA_TRUE;

   covered = MIN(step->removed, pd->cache_size - index);
   kept = pd->cache_size - index - covered;
   new_size = index + added + kept;
   if (!new_size) return EINA_FALSE;
   gone = cache[index + covered] - cache[index];

   if (new_size > pd->cache_size)
     {
        cache = realloc(cache, (new_size + 1) * sizeof (int));
        if (!cache) return EINA_FALSE;
        pd->size_cache = cache;
     }
   memmove(cache + index + added + 1, cache + index + covered + 1, kept * sizeof (int));
   for (i = index + 1; i <= index + added; i++)
     cache[i] = cache[index];
   if (gone)
     for (i = index + added + 1; i <= new_size; i++)
       cache[i] -= gone;
   pd->cache_size = new_size;

   if (pd->dirty)
     {
        if (pd->dirty_lo >= index + covered)
          pd->dirty_lo = pd->dirty_lo - covered + added;
        else if (pd->dirty_lo >= index)
          pd->dirty_lo = index + added;

        if (pd->dirty_hi >= index + covered)
          pd->dirty_hi = pd->dirty_hi - covered + added;
        else if (pd->dirty_hi >= index)
          {
             // Nothing before the splice is left to ask when it starts the list
             if (!index) pd->dirty = EINA_FALSE;
             else pd->dirty_hi = index - 1;
          }
        if (pd->dirty_lo > pd->dirty_hi) pd->dirty = EINA_FALSE;
     }
   if (added) _cache_dirty(pd, index, index + added - 1);
   return EINA_TRUE;
}

/*
 * The items of the cache follow a batch. A few splices are done in place one
 * after the other. Otherwise the sizes from the first item the batch touches
 * on are unfolded from the running sum, moved all at once and summed again:
 * those that came are to be asked for, as are those that were and had not
 * been asked for again yet.
 */
static void
_cache_batch_apply(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd,
                   const Eina_Slice *steps, unsigned int old_size)
{
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int i, count = EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step);
   unsigned int first = UINT_MAX, children = old_size;
   unsigned int lo = UINT_MAX, hi = 0;
   unsigned int cost = 0;
   const int unknown = SIZE_UNKNOWN;
   int *cache = pd->size_cache;
   int base, sum, previous, size;

   // Not built: the first build will have the items
   if (!cache) return;
   // What is estimated for the others may not be the same
   if (pd->estimated) pd->estimate_check = EINA_TRUE;
   for (i = 0; i < count; i++)
     first = MIN(first, step[i].index);
   // Nothing the cache has moves: what came is asked for when it is needed
   if (first >= pd->cache_size) return;
   if (!pd->size) goto full;

   for (i = 0; (i < count) && (cost <= SPLICES_IN_PLACE_COST_MAX); i++)
     {
        if (step[i].moved.len) break;
        cost += step[i].removed ? SPLICE_REMOVAL_COST : 1;
     }
   if ((i == count) && (cost <= SPLICES_IN_PLACE_COST_MAX))
     {
        for (i = 0; i < count; i++)
          if (!_cache_splice(pd, &step[i])) goto full;
        return;
     }

   if (old_size > pd->cache_size)
     {
        cache = realloc(cache, old_size * sizeof (int));
        if (!cache) goto full;
        pd->size_cache = cache;
     }
   base = previous = cache[first];
   for (i = first; i < pd->cache_size; i++)
     {
        int next = cache[i + 1];

        cache[i] = next - previous;
        previous = next;
        if (pd->dirty && (i >= pd->dirty_lo) && (i <= pd->dirty_hi))
          cache[i] = SIZE_UNKNOWN;
     }
   for (i = pd->cache_size; i < old_size; i++)
     cache[i] = SIZE_UNKNOWN;

   if (!efl_model_children_steps_apply(steps, (void **) &pd->size_cache, sizeof (int),
                                       &children, &unknown))
     goto full;
   cache = pd->size_cache;

   // What is unknown at the end is asked for with what is appended
   while ((children > first) && (cache[children - 1] == SIZE_UNKNOWN))
     children--;
   cache = realloc(cache, (children + 1) * sizeof (int));
   if (!cache) goto full;
   pd->size_cache = cache;
   pd->cache_size = children;
   if (!children) goto full;

   // (what is before the first is summed as it was, and dirty as it was)
   if (pd->dirty && (pd->dirty_lo < first))
     {
        lo = pd->dirty_lo;
        hi = MIN(pd->dirty_hi, first - 1);
     }
   // Summed front to back: the size at i is read before the sum takes its place
   sum = base;
   size = cache[first];
   for (i = first; i < children; i++)
     {
        int next = (i + 1 < children) ? cache[i + 1] : 0;

        if (size == SIZE_UNKNOWN)
          {
             size = 0;
             lo = MIN(lo, i);
             hi = i;
          }
        sum += size;
        cache[i + 1] = sum;
        size = next;
     }
   cache[first] = base;

   pd->dirty = (lo <= hi);
   pd->dirty_lo = lo;
   pd->dirty_hi = hi;
   return;

 full:
   cache_invalidate(obj, pd);
}

// The items from start to end (included) have another size now.
static void
_cache_item_size_changed(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd,
                         unsigned int start, unsigned int end)
{
   if (!pd->size_cache) return;
   if (start > end)
     {
        cache_invalidate(obj, pd);
        return;
     }
   // Whatever changed, what is estimated for the others may have too
   if (pd->estimated) pd->estimate_check = EINA_TRUE;
   // The items not asked for yet will be, as they are then
   if (start >= pd->cache_size) return;
   _cache_dirty(pd, start, MIN(end, pd->cache_size - 1));
}

static int
cache_access(Eo *obj EINA_UNUSED, Efl_Ui_Position_Manager_List_Data *pd, unsigned int idx)
{
   EINA_SAFETY_ON_FALSE_RETURN_VAL(idx <= pd->size, 0);
   return pd->size_cache[idx];
}

static void
recalc_absolut_size(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd)
{
   Eina_Size2D min_size = EINA_SIZE2D(-1, -1);
   Eina_Size2D pabs_size = pd->abs_size;
   int pmin_size = pd->maximum_min_size;

   cache_require(obj, pd);
   /* deferred */
   if (!pd->size_cache) return;

   pd->abs_size = pd->viewport.size;

   if (pd->size)
     {
        if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
          pd->abs_size.h = MAX(cache_access(obj, pd, pd->size), pd->abs_size.h);
        else
          pd->abs_size.w = MAX(cache_access(obj, pd, pd->size), pd->abs_size.w);
     }
   if ((pabs_size.w != pd->abs_size.w) || (pabs_size.h != pd->abs_size.h))
     efl_event_callback_call(obj, EFL_UI_POSITION_MANAGER_ENTITY_EVENT_CONTENT_SIZE_CHANGED, &pd->abs_size);

   if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
     {
        min_size.w = pd->maximum_min_size;
     }
   else
     {
        min_size.h = pd->maximum_min_size;
     }
   if ((pd->maximum_min_size > 0) && (pd->maximum_min_size != pmin_size))
     efl_event_callback_call(obj, EFL_UI_POSITION_MANAGER_ENTITY_EVENT_CONTENT_MIN_SIZE_CHANGED, &min_size);
}

static inline Vis_Segment
_search_visual_segment(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd, int relevant_space_size, int relevant_viewport)
{
   Vis_Segment cur;
   //based on the average item size, we jump somewhere into the sum cache.
   //After beeing in there, we are walking back, until we have less space then viewport size
   cur.start_id = MIN((unsigned int)(relevant_space_size / pd->average_item_size), pd->size);
   for (; cache_access(obj, pd, cur.start_id) >= relevant_space_size && cur.start_id > 0; cur.start_id --) { }

   //starting on the start id, we are walking down until the sum of elements is bigger than the lower part of the viewport.
   cur.end_id = cur.start_id;
   for (; cur.end_id <= pd->size && cache_access(obj, pd, cur.end_id) <= relevant_space_size + relevant_viewport ; cur.end_id ++) { }
   cur.end_id = MAX(cur.end_id, cur.start_id + 1);
   cur.end_id = MIN(cur.end_id, pd->size);

   #ifdef DEBUG
   printf("space_size %d : starting point : %d : cached_space_starting_point %d end point : %d cache_space_end_point %d\n", space_size.h, cur.start_id, pd->size_cache[cur.start_id], cur.end_id, pd->size_cache[cur.end_id]);
   #endif
   if (relevant_space_size > 0)
     EINA_SAFETY_ON_FALSE_GOTO(cache_access(obj, pd, cur.start_id) <= relevant_space_size, err);
   if (cur.end_id != pd->size)
     EINA_SAFETY_ON_FALSE_GOTO(cache_access(obj, pd, cur.end_id) >= relevant_space_size + relevant_viewport, err);
   EINA_SAFETY_ON_FALSE_GOTO(cur.start_id <= cur.end_id, err);

   return cur;

err:
   cur.start_id = cur.end_id = 0;

   return cur;
}

static inline void
_position_items(Eo *obj EINA_UNUSED, Efl_Ui_Position_Manager_List_Data *pd, Vis_Segment new, int relevant_space_size)
{
   Efl_Gfx_Entity *first_group = NULL, *first_fully_visual_group = NULL;
   Eina_Size2D first_group_size;
   Eina_Rect geom;
   const unsigned int len = 100;
   Efl_Ui_Position_Manager_Size_Batch_Entity size_buffer[len];
   Efl_Ui_Position_Manager_Size_Batch_Result size_result;
   Efl_Ui_Position_Manager_Object_Batch_Entity obj_buffer[len];
   Efl_Ui_Position_Manager_Object_Batch_Result object_result;
   unsigned int i;

   //placement of the plain items
   geom = pd->viewport;

   if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
     geom.y -= (relevant_space_size - cache_access(obj, pd, new.start_id));
   else
     geom.x -= (relevant_space_size - cache_access(obj, pd, new.start_id));

   evas_event_freeze(pd->canvas);

   for (i = new.start_id; i < new.end_id; ++i)
     {
        Eina_Size2D size;
        Efl_Gfx_Entity *ent = NULL;
        int buffer_id = (i-new.start_id) % len;

        if (buffer_id == 0)
          {
             BATCH_ACCESS_SIZE(pd->callbacks, i, new.end_id, len, EINA_FALSE, size_buffer);
             BATCH_ACCESS_OBJECT(pd->callbacks, i, new.end_id, len, obj_buffer);

             if (i == new.start_id)
               {
                  first_group = object_result.group;
                  first_group_size = size_result.parent_size;
                  if (obj_buffer[0].depth_leader)
                    {
                       first_group = obj_buffer[0].entity;
                       first_group_size = size_buffer[0].size;
                    }
               }
          }

        size = size_buffer[buffer_id].size;
        ent = obj_buffer[buffer_id].entity;

        int diff = cache_access(obj, pd, i + 1) - cache_access(obj, pd, i);
        int real_diff = 0;
        if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
          real_diff = size.h;
        else
          real_diff = size.w;
        if (real_diff != diff)
          ERR("Reported sizes changed during caching and placement %d %d %d", i, real_diff, diff);

        if (ent == pd->last_group)
          {
             pd->last_group = NULL;
          }

        if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
          geom.h = size.h;
        else
          geom.w = size.w;

        if (!first_fully_visual_group && obj_buffer[buffer_id].depth_leader &&
             eina_spans_intersect(geom.x, geom.w, pd->viewport.x, pd->viewport.w) &&
             eina_spans_intersect(geom.y, geom.h, pd->viewport.y, pd->viewport.h))
          {
             first_fully_visual_group = obj_buffer[buffer_id].entity;
          }

        if (ent)
          {
             const char *signal;
             efl_gfx_entity_visible_set(ent, EINA_TRUE);
             efl_gfx_entity_geometry_set(ent, geom);
             if (i % 2 == 0)
               signal = "efl,state,even";
             else
               signal = "efl,state,odd";
             efl_layout_signal_emit(ent, signal, "efl");
          }
        if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
          geom.y += size.h;
        else
          geom.x += size.w;
     }
   //Now place group items
   if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
     first_group_size.w = pd->viewport.w;
   else
     first_group_size.h = pd->viewport.h;

   //if there is a new group item, display the new one, and hide the old one
   if (first_group != pd->last_group)
     {
        efl_gfx_entity_visible_set(pd->last_group, EINA_FALSE);
        efl_gfx_stack_raise_to_top(first_group);
        pd->last_group = first_group;
     }
   //we have to set the visibility again here, as changing the visual segments might overwrite our visibility state
   efl_gfx_entity_visible_set(first_group, EINA_TRUE);

   //in case there is another group item coming in, the new group item (which is placed as normal item) moves the group item to the top
   Eina_Position2D first_group_pos = EINA_POSITION2D(pd->viewport.x, pd->viewport.y);
   if (first_fully_visual_group && first_fully_visual_group != first_group)
     {
        Eina_Position2D first_visual_group;
        first_visual_group = efl_gfx_entity_position_get(first_fully_visual_group);
        if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
          first_group_pos.y = MIN(first_group_pos.y, first_visual_group.y - first_group_size.h);
        else
          first_group_pos.x = MIN(first_group_pos.x, first_visual_group.x - first_group_size.w);
     }

   efl_gfx_entity_position_set(first_group, first_group_pos);
   efl_gfx_entity_size_set(first_group, first_group_size);

   evas_event_thaw(pd->canvas);
   evas_event_thaw_eval(pd->canvas);
}


static void
position_content(Eo *obj EINA_UNUSED, Efl_Ui_Position_Manager_List_Data *pd)
{
   Eina_Size2D space_size;
   Vis_Segment cur;
   int relevant_space_size, relevant_viewport;
   Efl_Ui_Position_Manager_Range_Update ev;

   if (!pd->size) return;
   if (pd->average_item_size <= 0) return;

   cache_require(obj, pd);
   // No size is known yet (every item reported none): nothing to lay out until one is.
   if (!pd->size_cache) return;

   //space size contains the amount of space that is outside the viewport (either to the top or to the left)
   space_size.w = (MAX(pd->abs_size.w - pd->viewport.w, 0))*pd->scroll_position.x;
   space_size.h = (MAX(pd->abs_size.h - pd->viewport.h, 0))*pd->scroll_position.y;

   if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
     {
        relevant_space_size = space_size.h;
        relevant_viewport = pd->viewport.h;
     }
   else
     {
        relevant_space_size = space_size.w;
        relevant_viewport = pd->viewport.w;
     }

   cur = _search_visual_segment(obj, pd, relevant_space_size, relevant_viewport);
   //to performance optimize the whole widget, we are setting the objects that are outside the viewport to visibility false
   //The code below ensures that things outside the viewport are always hidden, and things inside the viewport are visible
   vis_segment_swap(pd->callbacks, cur, pd->prev_run);

   _position_items(obj, pd, cur, relevant_space_size);

   if (pd->prev_run.start_id != cur.start_id || pd->prev_run.end_id != cur.end_id)
     {
        ev.start_id = pd->prev_run.start_id = cur.start_id;
        ev.end_id = pd->prev_run.end_id = cur.end_id;
        efl_event_callback_call(obj, EFL_UI_POSITION_MANAGER_ENTITY_EVENT_VISIBLE_RANGE_CHANGED, &ev);
     }

}

static Eina_Value
_rebuild_job_cb(Eo *obj, void *data, const Eina_Value v)
{
   Efl_Ui_Position_Manager_List_Data *pd = data;

   cache_require(obj, pd);
   recalc_absolut_size(obj, pd);
   position_content(obj, pd);

   return v;
}

static void
_rebuild_job_free(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead_future EINA_UNUSED)
{
   Efl_Ui_Position_Manager_List_Data *pd = data;

   pd->rebuild_absolut_size = NULL;
}

static void
schedule_recalc_absolut_size(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd)
{
   if (pd->rebuild_absolut_size) return;

   pd->rebuild_absolut_size = efl_future_then(obj, efl_loop_job(efl_app_main_get()),
                                              .success = _rebuild_job_cb,
                                              .data = pd,
                                              .free = _rebuild_job_free);
}

EOLIAN static void
_efl_ui_position_manager_list_efl_ui_position_manager_entity_viewport_set(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd, Eina_Rect size)
{
   if (pd->viewport.x == size.x &&
       pd->viewport.y == size.y &&
       pd->viewport.w == size.w &&
       pd->viewport.h == size.h)
     return;

   pd->viewport = size;

   recalc_absolut_size(obj, pd);
   position_content(obj, pd);
}

EOLIAN static void
_efl_ui_position_manager_list_efl_ui_position_manager_entity_scroll_position_set(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd, double x, double y)
{
   pd->scroll_position.x = x;
   pd->scroll_position.y = y;
   position_content(obj, pd);
}

EOLIAN static void
_efl_ui_position_manager_list_efl_ui_position_manager_entity_items_changed(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd, Eina_Slice steps)
{
   unsigned int old_size = pd->size, new_size;

   EINA_SAFETY_ON_FALSE_RETURN(efl_ui_position_manager_steps_fit(&steps, old_size, &new_size));

   if (!old_size)
     {
        pd->prev_run.start_id = 0;
        pd->prev_run.end_id = 0;
     }
   pd->size = new_size;
   _cache_batch_apply(obj, pd, &steps, old_size);
   schedule_recalc_absolut_size(obj, pd);
}

EOLIAN static Eina_Rect
_efl_ui_position_manager_list_efl_ui_position_manager_entity_position_single_item(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd, unsigned int idx)
{
   Eina_Rect geom;
   Eina_Size2D space_size;
   int relevant_space_size;
   Eina_Size2D size;
   Efl_Ui_Position_Manager_Size_Batch_Entity size_buffer[1];
   Efl_Ui_Position_Manager_Size_Batch_Result size_result;

   if (idx >= pd->size) return EINA_RECT(0,0,0,0);

   cache_require(obj, pd);
   // No size is known yet (every item reported none): nothing to lay out until one is.
   if (!pd->size_cache) return EINA_RECT(0,0,0,0);

   //space size contains the amount of space that is outside the viewport (either to the top or to the left)
   space_size.w = (MAX(pd->abs_size.w - pd->viewport.w, 0))*pd->scroll_position.x;
   space_size.h = (MAX(pd->abs_size.h - pd->viewport.h, 0))*pd->scroll_position.y;

   EINA_SAFETY_ON_FALSE_RETURN_VAL(space_size.w >= 0 && space_size.h >= 0, EINA_RECT(0, 0, 0, 0));
   if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
     {
        relevant_space_size = space_size.h;
     }
   else
     {
        relevant_space_size = space_size.w;
     }

   geom = pd->viewport;

   BATCH_ACCESS_SIZE_VAL(pd->callbacks, idx, idx + 1, 1, EINA_FALSE, size_buffer, EINA_RECT_EMPTY());

   size = size_buffer[0].size;

   if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
     {
        geom.y -= (relevant_space_size - cache_access(obj, pd, idx));
        geom.h = size.h;
     }
   else
     {
        geom.x -= (relevant_space_size - cache_access(obj, pd, idx));
        geom.w = size.w;
     }
   return geom;
}

EOLIAN static void
_efl_ui_position_manager_list_efl_ui_position_manager_entity_item_size_changed(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd, unsigned int start_id, unsigned int end_id)
{
   _cache_item_size_changed(obj, pd, start_id, end_id);
   schedule_recalc_absolut_size(obj, pd);
}

EOLIAN static void
_efl_ui_position_manager_list_efl_ui_layout_orientable_orientation_set(Eo *obj EINA_UNUSED, Efl_Ui_Position_Manager_List_Data *pd, Efl_Ui_Layout_Orientation dir)
{
   pd->dir = dir;
   //in order to reset the state of the visible items, just hide everything and set the old segment accordingly
   vis_change_segment(pd->callbacks, pd->prev_run.start_id, pd->prev_run.end_id, EINA_FALSE);
   pd->prev_run.start_id = 0;
   pd->prev_run.end_id = 0;

   cache_invalidate(obj, pd);
   cache_require(obj,pd);
   if (!efl_finalized_get(obj)) return;
   recalc_absolut_size(obj, pd);
   position_content(obj, pd);
}

EOLIAN static Efl_Ui_Layout_Orientation
_efl_ui_position_manager_list_efl_ui_layout_orientable_orientation_get(const Eo *obj EINA_UNUSED, Efl_Ui_Position_Manager_List_Data *pd)
{
   return pd->dir;
}

EOLIAN static void
_efl_ui_position_manager_list_efl_object_invalidate(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd)
{
   if (pd->rebuild_absolut_size)
     eina_future_cancel(pd->rebuild_absolut_size);

   efl_ui_position_manager_entity_data_access_set(obj, NULL, NULL, NULL, NULL, NULL, NULL, NULL, 0);

   efl_invalidate(efl_super(obj, MY_CLASS));
}

EOLIAN static Eina_Bool
_efl_ui_position_manager_list_efl_ui_position_manager_entity_relative_item(Eo *obj EINA_UNUSED, Efl_Ui_Position_Manager_List_Data *pd, unsigned int current_id, Efl_Ui_Focus_Direction direction, unsigned int *index)
{
   switch(direction)
     {
        case EFL_UI_FOCUS_DIRECTION_RIGHT:
        case EFL_UI_FOCUS_DIRECTION_NEXT:
        case EFL_UI_FOCUS_DIRECTION_DOWN:
           if (current_id + 1 >= pd->size) return EINA_FALSE;
           current_id +=  1;
           break;
        case EFL_UI_FOCUS_DIRECTION_LEFT:
        case EFL_UI_FOCUS_DIRECTION_PREVIOUS:
        case EFL_UI_FOCUS_DIRECTION_UP:
           if (current_id == 0) return EINA_FALSE;
           current_id -=  1;
           break;
        default:
           ERR("Uncaught case!");
           return EINA_FALSE;
     }

   if (index) *index = current_id;
   return EINA_TRUE;
}

EOLIAN static void
_efl_ui_position_manager_list_efl_ui_position_manager_entity_data_access_set(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd, Efl_Ui_Win *canvas, void *obj_access_data, Efl_Ui_Position_Manager_Object_Batch_Callback obj_access, Eina_Free_Cb obj_access_free_cb, void *size_access_data, Efl_Ui_Position_Manager_Size_Batch_Callback size_access, Eina_Free_Cb size_access_free_cb, unsigned int size)
{
   // Cleanup cache first
   cache_invalidate(obj, pd);

   // Clean callback if they were set
   if (pd->callbacks.object.free_cb)
     pd->callbacks.object.free_cb(pd->callbacks.object.data);
   if (pd->callbacks.size.free_cb)
     pd->callbacks.size.free_cb(pd->callbacks.size.data);

   // Set them
   efl_replace(&pd->window, canvas);
   efl_replace(&pd->canvas, canvas ? evas_object_evas_get(canvas) : NULL);

   pd->callbacks.object.data = obj_access_data;
   pd->callbacks.object.access = obj_access;
   pd->callbacks.object.free_cb = obj_access_free_cb;
   pd->callbacks.size.data = size_access_data;
   pd->callbacks.size.access = size_access;
   pd->callbacks.size.free_cb = size_access_free_cb;
   pd->size = size;
}


EOLIAN static void
_efl_ui_position_manager_list_efl_ui_position_manager_entity_entities_ready(Eo *obj, Efl_Ui_Position_Manager_List_Data *pd, unsigned int start_id, unsigned int end_id)
{
   Eina_Size2D space_size;
   int relevant_space_size;

   if (end_id < pd->prev_run.start_id || start_id > pd->prev_run.end_id)
     return;

   if (!pd->size) return;
   if (pd->average_item_size <= 0) return;

   cache_require(obj, pd);
   // No size is known yet (every item reported none): nothing to lay out until one is.
   if (!pd->size_cache) return;

   //space size contains the amount of space that is outside the viewport (either to the top or to the left)
   space_size.w = (MAX(pd->abs_size.w - pd->viewport.w, 0))*pd->scroll_position.x;
   space_size.h = (MAX(pd->abs_size.h - pd->viewport.h, 0))*pd->scroll_position.y;

   if (pd->dir == EFL_UI_LAYOUT_ORIENTATION_VERTICAL)
     {
        relevant_space_size = space_size.h;
     }
   else
     {
        relevant_space_size = space_size.w;
     }
   _position_items(obj, pd, pd->prev_run, relevant_space_size);
}


#include "efl_ui_position_manager_list.eo.c"
