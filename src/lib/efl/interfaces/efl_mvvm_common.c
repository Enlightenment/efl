#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <limits.h>
#include <stdint.h>

#include "Efl.h"
#include "Efl_MVVM_Common.h"
#include "Efl_Internal.h"

EAPI Eina_Error EFL_MODEL_ERROR_UNKNOWN = 0;
EAPI Eina_Error EFL_MODEL_ERROR_NOT_SUPPORTED = 0;
EAPI Eina_Error EFL_MODEL_ERROR_NOT_FOUND = 0;
EAPI Eina_Error EFL_MODEL_ERROR_READ_ONLY = 0;
EAPI Eina_Error EFL_MODEL_ERROR_INIT_FAILED = 0;
EAPI Eina_Error EFL_MODEL_ERROR_PERMISSION_DENIED = 0;
EAPI Eina_Error EFL_MODEL_ERROR_INCORRECT_VALUE = 0;
EAPI Eina_Error EFL_MODEL_ERROR_INVALID_OBJECT = 0;

EAPI Eina_Error EFL_FACTORY_ERROR_NOT_SUPPORTED = 0;
EAPI Eina_Error EFL_PROPERTY_ERROR_INVALID_KEY = 0;

static const char EFL_MODEL_ERROR_UNKNOWN_STR[]           = "Unknown Error";
static const char EFL_MODEL_ERROR_NOT_SUPPORTED_STR[]     = "Operation not supported";
static const char EFL_MODEL_ERROR_NOT_FOUND_STR[]         = "Value not found";
static const char EFL_MODEL_ERROR_READ_ONLY_STR[]         = "Value read only";
static const char EFL_MODEL_ERROR_INIT_FAILED_STR[]       = "Init failed";
static const char EFL_MODEL_ERROR_PERMISSION_DENIED_STR[] = "Permission denied";
static const char EFL_MODEL_ERROR_INCORRECT_VALUE_STR[]   = "Incorrect value";
static const char EFL_MODEL_ERROR_INVALID_OBJECT_STR[]    = "Object is invalid";

static const char EFL_FACTORY_ERROR_NOT_SUPPORTED_STR[]   = "Operation not supported";

static const char EFL_PROPERTY_ERROR_INVALID_KEY_STR[]    = "Incorrect key provided";


EAPI int
efl_model_init(void)
{
   /* Registering again would give the errors new ids. The message is only
    * ours while the registry that has it is alive. */
   if (eina_error_msg_get(EFL_MODEL_ERROR_UNKNOWN) == EFL_MODEL_ERROR_UNKNOWN_STR)
     return EINA_TRUE;

#define _ERROR(Name) EFL_MODEL_ERROR_##Name = eina_error_msg_static_register(EFL_MODEL_ERROR_##Name##_STR);
   _ERROR(INCORRECT_VALUE);
   _ERROR(UNKNOWN);
   _ERROR(NOT_SUPPORTED);
   _ERROR(NOT_FOUND);
   _ERROR(READ_ONLY);
   _ERROR(INIT_FAILED);
   _ERROR(PERMISSION_DENIED);
   _ERROR(INVALID_OBJECT);

#undef _ERROR
#define _ERROR(Name) EFL_FACTORY_ERROR_##Name = eina_error_msg_static_register(EFL_FACTORY_ERROR_##Name##_STR);
   _ERROR(NOT_SUPPORTED);

#undef _ERROR
#define _ERROR(Name) EFL_PROPERTY_ERROR_##Name = eina_error_msg_static_register(EFL_PROPERTY_ERROR_##Name##_STR);
   _ERROR(INVALID_KEY);

   return EINA_TRUE;
}

#undef _ERROR

EAPI void
_efl_model_properties_changed_internal(const Efl_Model *model, ...)
{
   Efl_Model_Property_Event ev = { 0 };
   Eina_Array *properties = eina_array_new(1);
   Eina_Stringshare *sp;
   const char *property;
   va_list args;

   va_start(args, model);

   while ((property = (const char*) va_arg(args, const char*)))
     {
        eina_array_push(properties, eina_stringshare_add(property));
     }

   va_end(args);

   ev.changed_properties = properties;

   efl_event_callback_call((Efl_Model *) model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, &ev);

   while ((sp = eina_array_pop(properties)))
     eina_stringshare_del(sp);
   eina_array_free(properties);
}

EAPI void
efl_model_property_invalidated_notify(Efl_Model *model, const char *property)
{
   Eina_Array *invalidated_properties = eina_array_new(1);
   EINA_SAFETY_ON_NULL_RETURN(invalidated_properties);

   Eina_Stringshare *sp = eina_stringshare_add(property);

   Eina_Bool ret = eina_array_push(invalidated_properties, sp);
   EINA_SAFETY_ON_FALSE_GOTO(ret, on_error);

   Efl_Model_Property_Event evt = {.invalidated_properties = invalidated_properties};
   efl_event_callback_call(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, &evt);

on_error:
   eina_stringshare_del(sp);
   eina_array_free(invalidated_properties);
}

static inline const Efl_Model_Children_Step *
_steps_get(const Eina_Slice *steps, unsigned int *count)
{
   *count = EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step);
   return steps->mem;
}

EAPI unsigned int
efl_model_children_steps_index_follow(const Eina_Slice *steps, unsigned int index)
{
   const Efl_Model_Children_Step *step;
   unsigned int i, count;

   EINA_SAFETY_ON_NULL_RETURN_VAL(steps, EFL_MODEL_INDEX_GONE);

   step = _steps_get(steps, &count);
   for (i = 0; i < count; i++, step++)
     {
        if ((index == EFL_MODEL_INDEX_GONE) || (index < step->index)) continue;
        if ((index - step->index) >= step->removed)
          index += step->added - step->removed;
        else if ((index - step->index) < EINA_SLICE_COUNT(step->moved, unsigned int))
          index = ((const unsigned int *) step->moved.mem)[index - step->index];
        else
          index = EFL_MODEL_INDEX_GONE;
     }

   return index;
}

/* The room needed to apply the steps and the length of the longest reorder, or
 * EINA_FALSE if a step does not fit in the children it applies to. */
static Eina_Bool
_steps_check(const Efl_Model_Children_Step *step, unsigned int steps,
             unsigned int children, unsigned int *peak, unsigned int *reordered)
{
   unsigned int i;

   *peak = children;
   *reordered = 0;
   for (i = 0; i < steps; i++, step++)
     {
        if ((step->index > children) || (step->removed > (children - step->index)))
          return EINA_FALSE;
        if (step->moved.len)
          {
             if ((step->removed != step->added) ||
                 (EINA_SLICE_COUNT(step->moved, unsigned int) != step->removed))
               return EINA_FALSE;
             if (step->removed > *reordered) *reordered = step->removed;
          }
        children -= step->removed;
        if (step->added > (UINT_MAX - children)) return EINA_FALSE;
        children += step->added;
        if (children > *peak) *peak = children;
     }

   return EINA_TRUE;
}

// `seen` has one byte per element of the reorder
static Eina_Bool
_reorder_check(unsigned int index, const unsigned int *moved, unsigned int count,
               unsigned char *seen)
{
   unsigned int i;

   memset(seen, 0, count);
   for (i = 0; i < count; i++)
     {
        if ((moved[i] < index) || ((moved[i] - index) >= count) || seen[moved[i] - index])
          return EINA_FALSE;
        seen[moved[i] - index] = 1;
     }

   return EINA_TRUE;
}

/* A run of ascending splices: each stretch of elements between two of them
 * moves once. The ones going down are moved first to last and the ones going
 * up last to first, so that none is written over before it has moved. */
static unsigned int
_run_apply(const Efl_Model_Children_Step *run, unsigned int steps,
           unsigned char *array, size_t size, unsigned int children,
           const void *fill)
{
   unsigned int i, j, from, to, stretch;
   int shift = 0, total = 0;

   for (i = 0; i < steps; i++)
     total += (int) (run[i].added - run[i].removed);

   for (i = 0; i < steps; i++)
     {
        shift += (int) (run[i].added - run[i].removed);
        if (shift >= 0) continue;
        to = run[i].index + run[i].added;
        from = to - shift;
        stretch = ((i + 1 < steps) ? run[i + 1].index : children + total) - to;
        memmove(array + (to * size), array + (from * size), stretch * size);
     }

   shift = total;
   for (i = steps; i > 0; i--)
     {
        const Efl_Model_Children_Step *step = run + i - 1;

        if (shift > 0)
          {
             to = step->index + step->added;
             from = to - shift;
             stretch = ((i < steps) ? run[i].index : children + total) - to;
             memmove(array + (to * size), array + (from * size), stretch * size);
          }
        shift -= (int) (step->added - step->removed);
     }

   for (i = 0; i < steps; i++)
     {
        unsigned char *added = array + (run[i].index * size);

        if (!fill)
          {
             memset(added, 0, run[i].added * size);
             continue;
          }
        for (j = 0; j < run[i].added; j++)
          memcpy(added + (j * size), fill, size);
     }

   return children + total;
}

EAPI Eina_Bool
efl_model_children_steps_apply(const Eina_Slice *steps, void **array,
                               unsigned int elem_size, unsigned int *count,
                               const void *fill)
{
   const Efl_Model_Children_Step *step;
   unsigned int i, j, end, total, children, peak, reordered;
   unsigned char *elements, *scratch = NULL, *seen = NULL;
   size_t size = elem_size;

   EINA_SAFETY_ON_NULL_RETURN_VAL(steps, EINA_FALSE);
   EINA_SAFETY_ON_NULL_RETURN_VAL(array, EINA_FALSE);
   EINA_SAFETY_ON_NULL_RETURN_VAL(count, EINA_FALSE);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(elem_size > 0, EINA_FALSE);

   step = _steps_get(steps, &total);
   children = *count;
   if (!_steps_check(step, total, children, &peak, &reordered)) goto misfit;

   // All that can fail is done before the array is touched
   if (reordered)
     {
        scratch = malloc(reordered * size);
        seen = malloc(reordered);
        if (!scratch || !seen) goto on_error;
        for (i = 0; i < total; i++)
          {
             if (step[i].moved.len &&
                 !_reorder_check(step[i].index, step[i].moved.mem, step[i].removed, seen))
               goto misfit;
          }
     }

   if (peak > children)
     {
        if (peak > (SIZE_MAX / size)) goto on_error;

        elements = realloc(*array, peak * size);
        if (!elements) goto on_error;
        *array = elements;
     }
   elements = *array;

   for (i = 0; i < total; i = end)
     {
        end = i + 1;
        if (step[i].moved.len)
          {
             const unsigned int *moved = step[i].moved.mem;

             memcpy(scratch, elements + (step[i].index * size), step[i].removed * size);
             for (j = 0; j < step[i].removed; j++)
               memcpy(elements + (moved[j] * size), scratch + (j * size), size);
             continue;
          }

        while ((end < total) && !step[end].moved.len &&
               (step[end].index >= (step[end - 1].index + step[end - 1].added)))
          end++;
        children = _run_apply(step + i, end - i, elements, size, children, fill);
     }

   free(scratch);
   free(seen);
   *count = children;

   return EINA_TRUE;

 misfit:
   EINA_LOG_ERR("The steps do not fit in %u children.", *count);
 on_error:
   free(scratch);
   free(seen);

   return EINA_FALSE;
}

/* One past the last step the new splice overlaps or borders, among the ones it
 * can be merged with: the ones after the last reorder. Those are ascending, and
 * appending in order stops at the first look. */
static unsigned int
_splice_high(const Efl_Model_Children_Changes *changes, unsigned int end)
{
   unsigned int low = changes->run_start;
   unsigned int high = eina_inarray_count(changes->steps);
   const Efl_Model_Children_Step *step;

   if (high == low) return high;
   step = eina_inarray_nth(changes->steps, high - 1);
   if (step->index <= end) return high;

   while (low < high)
     {
        unsigned int middle = low + ((high - low) / 2);

        step = eina_inarray_nth(changes->steps, middle);
        if (step->index <= end)
          low = middle + 1;
        else
          high = middle;
     }

   return low;
}

static Eina_Bool
_changes_steps_make(Efl_Model_Children_Changes *changes)
{
   if (!changes->steps)
     changes->steps = eina_inarray_new(sizeof (Efl_Model_Children_Step), 0);

   return !!changes->steps;
}

EAPI Eina_Bool
_efl_model_children_changes_splice(Efl_Model_Children_Changes *changes,
                                   unsigned int index, unsigned int removed,
                                   unsigned int added)
{
   Efl_Model_Children_Step merged = { 0 };
   Efl_Model_Children_Step *step;
   unsigned int first, low, high, i, end;
   unsigned int touched_added = 0, touched_removed = 0;

   EINA_SAFETY_ON_NULL_RETURN_VAL(changes, EINA_FALSE);
   if (!removed && !added) return EINA_TRUE;
   if (!_changes_steps_make(changes)) return EINA_FALSE;

   // [low, high) are the steps that overlap or border the new one
   first = changes->run_start;
   high = _splice_high(changes, index + removed);
   merged.index = index;
   end = index + removed;
   for (low = high; low > first; low--)
     {
        step = eina_inarray_nth(changes->steps, low - 1);
        if ((step->index + step->added) < index) break;
        if (step->index < merged.index) merged.index = step->index;
        if ((step->index + step->added) > end) end = step->index + step->added;
        touched_added += step->added;
        touched_removed += step->removed;
     }

   merged.removed = (end - merged.index) - touched_added + touched_removed;
   merged.added = (end - merged.index) - removed + added;

   for (i = high; i < eina_inarray_count(changes->steps); i++)
     {
        step = eina_inarray_nth(changes->steps, i);
        step->index += added - removed;
     }

   if (low == high)
     return eina_inarray_insert_at(changes->steps, low, &merged);

   for (i = high - 1; i > low; i--)
     eina_inarray_remove_at(changes->steps, i);
   if (merged.removed || merged.added)
     return eina_inarray_replace_at(changes->steps, low, &merged);
   return eina_inarray_remove_at(changes->steps, low);
}

EAPI Eina_Bool
_efl_model_children_changes_reorder(Efl_Model_Children_Changes *changes,
                                    unsigned int index, const unsigned int *moved,
                                    unsigned int count)
{
   Efl_Model_Children_Step step = { 0 };
   Eina_Bool permutation;
   unsigned char *seen;
   unsigned int *copy;

   EINA_SAFETY_ON_NULL_RETURN_VAL(changes, EINA_FALSE);
   if (!count) return EINA_TRUE;
   EINA_SAFETY_ON_NULL_RETURN_VAL(moved, EINA_FALSE);

   seen = malloc(count);
   if (!seen) return EINA_FALSE;
   permutation = _reorder_check(index, moved, count, seen);
   free(seen);
   if (!permutation)
     {
        EINA_LOG_ERR("The new indices of the %u children from %u are not a permutation of them.",
                     count, index);
        return EINA_FALSE;
     }
   // The step starts and ends with a child that moved
   while (count && (moved[0] == index))
     {
        moved++;
        index++;
        count--;
     }
   while (count && (moved[count - 1] == (index + count - 1)))
     {
        count--;
     }
   if (!count) return EINA_TRUE;

   if (!_changes_steps_make(changes)) return EINA_FALSE;
   copy = malloc(count * sizeof (unsigned int));
   if (!copy) return EINA_FALSE;
   memcpy(copy, moved, count * sizeof (unsigned int));

   step.index = index;
   step.removed = count;
   step.added = count;
   step.moved.len = count * sizeof (unsigned int);
   step.moved.mem = copy;
   if (eina_inarray_push(changes->steps, &step) < 0)
     {
        free(copy);
        return EINA_FALSE;
     }
   changes->run_start = eina_inarray_count(changes->steps);

   return EINA_TRUE;
}

EAPI void
_efl_model_children_changes_append(Efl_Model_Children_Changes *changes,
                                   const Eina_Slice *steps)
{
   const Efl_Model_Children_Step *step;
   unsigned int i, count;

   EINA_SAFETY_ON_NULL_RETURN(changes);
   EINA_SAFETY_ON_NULL_RETURN(steps);

   step = _steps_get(steps, &count);
   for (i = 0; i < count; i++, step++)
     {
        if (step->moved.len)
          _efl_model_children_changes_reorder(changes, step->index, step->moved.mem,
                                              step->removed);
        else
          _efl_model_children_changes_splice(changes, step->index, step->removed, step->added);
     }
}

static unsigned int
_steps_count_after(Eina_Inarray *steps, unsigned int count)
{
   const Efl_Model_Children_Step *step;

   if (!steps) return count;

   EINA_INARRAY_FOREACH(steps, step)
     count += step->added - step->removed;

   return count;
}

EAPI unsigned int
_efl_model_children_changes_count(const Efl_Model_Children_Changes *changes)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(changes, 0);

   return _steps_count_after(changes->steps, changes->count);
}

static void
_changes_steps_free(Eina_Inarray *steps)
{
   Efl_Model_Children_Step *step;

   if (!steps) return;

   EINA_INARRAY_FOREACH(steps, step)
     free((void *) step->moved.mem);
   eina_inarray_free(steps);
}

EAPI Eina_Bool
_efl_model_children_changes_raise(Efl_Model_Children_Changes *changes, Eo *model)
{
   Eina_Bool dispatching, told = EINA_FALSE;

   EINA_SAFETY_ON_NULL_RETURN_VAL(changes, EINA_FALSE);
   if (!changes->steps) return EINA_FALSE;
   // Left for the call going on
   if (changes->raising) return !!eina_inarray_count(changes->steps);

   dispatching = changes->dispatching;
   changes->raising = EINA_TRUE;
   changes->dispatching = EINA_TRUE;
   // `changes` is part of the model, which a listener may delete
   efl_ref(model);

   // What a listener makes change is the next batch, once all had this one
   while (changes->steps)
     {
        Eina_Inarray *steps = changes->steps;
        unsigned int before = changes->count;

        changes->steps = NULL;
        changes->run_start = 0;
        changes->count = _steps_count_after(steps, before);
        if (eina_inarray_count(steps))
          {
             Eina_Slice slice;

             slice.len = eina_inarray_count(steps) * sizeof (Efl_Model_Children_Step);
             slice.mem = eina_inarray_nth(steps, 0);
             told = EINA_TRUE;
             efl_event_callback_call(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
             if (changes->owns_count && (changes->count != before))
               {
                  changes->count_known = EINA_TRUE;
                  efl_event_callback_call(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
               }
          }
        _changes_steps_free(steps);
     }

   changes->raising = EINA_FALSE;
   changes->dispatching = dispatching;
   efl_unref(model);

   return told;
}

EAPI void
_efl_model_children_changes_clear(Efl_Model_Children_Changes *changes)
{
   EINA_SAFETY_ON_NULL_RETURN(changes);

   _changes_steps_free(changes->steps);
   changes->steps = NULL;
   changes->run_start = 0;
}

typedef struct _Efl_Model_Value_Struct_Desc Efl_Model_Value_Struct_Desc;

struct _Efl_Model_Value_Struct_Desc
{
   Eina_Value_Struct_Desc base;
   void *data;
   Eina_Value_Struct_Member members[];
};

EAPI Eina_Value_Struct_Desc *
efl_model_value_struct_description_new(unsigned int member_count, Efl_Model_Value_Struct_Member_Setup_Cb setup_cb, void *data)
{
   Efl_Model_Value_Struct_Desc *desc;
   unsigned int offset = 0;
   size_t i;

   EINA_SAFETY_ON_FALSE_RETURN_VAL(member_count > 0, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(setup_cb, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(data, NULL);

   desc = malloc(sizeof(Efl_Model_Value_Struct_Desc) + member_count * sizeof(Eina_Value_Struct_Member));
   EINA_SAFETY_ON_NULL_RETURN_VAL(desc, NULL);

   desc->base.version = EINA_VALUE_STRUCT_DESC_VERSION;
   desc->base.ops = EINA_VALUE_STRUCT_OPERATIONS_STRINGSHARE;
   desc->base.members = desc->members;
   desc->base.member_count = member_count;
   desc->base.size = 0;
   desc->data = data;

   for (i = 0; i < member_count; ++i)
     {
        Eina_Value_Struct_Member *m = (Eina_Value_Struct_Member *)desc->members + i;
        unsigned int size;

        m->offset = offset;
        setup_cb(data, i, m);

        size = m->type->value_size;
        if (size % sizeof(void *) != 0)
          size += size - (size % sizeof(void *));

        offset += size;
     }

   desc->base.size = offset;
   return &desc->base;
}

EAPI void
efl_model_value_struct_description_free(Eina_Value_Struct_Desc *desc)
{
   size_t i;

   if (!desc) return;

   for (i = 0; i < desc->member_count; i++)
     eina_stringshare_del(desc->members[i].name);
   free(desc);
}
