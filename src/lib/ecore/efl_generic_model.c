#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Efl.h>
#include <Ecore.h>

#include "Efl_Internal.h"

#include "ecore_internal.h"

#define MY_CLASS EFL_GENERIC_MODEL_CLASS

typedef struct _Efl_Generic_Model_Data Efl_Generic_Model_Data;
struct _Efl_Generic_Model_Data
{
   Eina_Hash                        *properties;
   Eina_List                        *childrens;
   Eina_List                        *deferred; /* Efl_Generic_Model_Change, in order */
   Efl_Model_Children_Changes        changes;
};

/* A child_add or child_del asked while the children were being announced. */
typedef struct _Efl_Generic_Model_Change Efl_Generic_Model_Change;
struct _Efl_Generic_Model_Change
{
   Eo        *child;
   Eina_Bool  removal : 1;
};

static void
_item_value_free_cb(void *data)
{
   eina_value_free(data);
}

static Eina_Bool
_stringshared_keys_free(const Eina_Hash *hash EINA_UNUSED, const void *key, void *data EINA_UNUSED, void *fdata EINA_UNUSED)
{
   eina_stringshare_del(key);
   return EINA_TRUE;
}

static Efl_Object *
_efl_generic_model_efl_object_constructor(Eo *obj, Efl_Generic_Model_Data *sd)
{
   obj = efl_constructor(efl_super(obj, MY_CLASS));
   if (!obj)
     return NULL;

   sd->properties = eina_hash_stringshared_new(_item_value_free_cb);

   return obj;
}

static void
_efl_generic_model_efl_object_destructor(Eo *obj, Efl_Generic_Model_Data *sd)
{
   Efl_Generic_Model_Change *change;

   EINA_LIST_FREE(sd->deferred, change)
     {
        efl_unref(change->child);
        free(change);
     }
   _efl_model_children_changes_clear(&sd->changes);
   eina_list_free(sd->childrens);
   eina_hash_foreach(sd->properties, _stringshared_keys_free, NULL);
   eina_hash_free(sd->properties);

   efl_destructor(efl_super(obj, MY_CLASS));
}

static Eina_Iterator *
_efl_generic_model_efl_model_properties_get(const Eo *obj EINA_UNUSED, Efl_Generic_Model_Data *pd)
{
   return eina_hash_iterator_key_new(pd->properties);
}

static Eina_Future *
_efl_generic_model_efl_model_property_set(Eo *obj, Efl_Generic_Model_Data *pd, const char *property, Eina_Value *value)
{
   Eina_Stringshare *prop;
   Eina_Value *exist, next = EINA_VALUE_EMPTY;
   Efl_Model_Property_Event evt = { 0 };

   prop = eina_stringshare_add(property);
   exist = eina_hash_find(pd->properties, prop);

   /* The new value is made first, and swapped in: a copy that fails leaves
    * what the model held, and the old value's memory is released once. */
   if (!eina_value_copy(value, &next))
     goto value_failed;

   if (!exist)
     {
        exist = eina_value_new(EINA_VALUE_TYPE_UCHAR);
        if (!exist)
          {
             eina_value_flush(&next);
             goto value_failed;
          }

        if (!eina_hash_direct_add(pd->properties, eina_stringshare_ref(prop), exist))
          {
             eina_stringshare_del(prop);
             eina_value_flush(&next);
             goto hash_failed;
          }
     }

   eina_value_flush(exist);
   *exist = next;

   evt.changed_properties = eina_array_new(1);
   eina_array_push(evt.changed_properties, prop);

   efl_event_callback_call(obj, EFL_MODEL_EVENT_PROPERTIES_CHANGED, &evt);

   eina_stringshare_del(prop);
   eina_array_free(evt.changed_properties);

   return efl_loop_future_resolved(obj,
                               eina_value_reference_copy(value));

 hash_failed:
   eina_value_free(exist);
 value_failed:
   eina_stringshare_del(prop);

   return efl_loop_future_rejected(obj,
                               ENOMEM);
}

static Eina_Value *
_efl_generic_model_efl_model_property_get(const Eo *obj EINA_UNUSED,
                                          Efl_Generic_Model_Data *pd,
                                          const char *property)
{
   Eina_Stringshare *prop;
   Eina_Value *value;

   prop = eina_stringshare_add(property);
   value = eina_hash_find(pd->properties, prop);
   eina_stringshare_del(prop);

   if (!value)
     return eina_value_error_new(EFL_MODEL_ERROR_NOT_FOUND);

   return eina_value_dup(value);
}

static Eina_Future *
_efl_generic_model_efl_model_children_slice_get(Eo *obj, Efl_Generic_Model_Data *pd, unsigned int start, unsigned int count)
{
   Eina_Value v;

   v = efl_model_list_value_get(pd->childrens, start, count);
   return efl_loop_future_resolved(obj, v);
}

static unsigned int
_efl_generic_model_efl_model_children_count_get(const Eo *obj EINA_UNUSED, Efl_Generic_Model_Data *pd)
{
   return eina_list_count(pd->childrens);
}

/* Tells of one child that came or went: child,added or child,removed, then
 * children,changed. A change asked from either waits, so that the listeners of
 * both see the same children. children,count,changed comes last, as it always
 * did, and what is asked from there is done at once. */
static void
_efl_generic_model_announce(Eo *obj, Efl_Generic_Model_Data *sd,
                            const Efl_Event_Description *description,
                            unsigned int index, Eo *child)
{
   Eina_Bool removal = (description == EFL_MODEL_EVENT_CHILD_REMOVED);
   Efl_Model_Children_Event cevt = { 0 };

   cevt.index = index;
   if (!removal) cevt.child = child;

   _efl_model_children_changes_splice(&sd->changes, index, removal ? 1 : 0, removal ? 0 : 1);

   sd->changes.dispatching = EINA_TRUE;
   efl_event_callback_call(obj, description, &cevt);
   _efl_model_children_changes_raise(&sd->changes, obj);
   if (removal) efl_parent_set(child, NULL);
   sd->changes.dispatching = EINA_FALSE;

   efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

static void
_efl_generic_model_child_append(Eo *obj, Efl_Generic_Model_Data *sd, Eo *child)
{
   unsigned int index = eina_list_count(sd->childrens);

   sd->childrens = eina_list_append(sd->childrens, child);
   _efl_generic_model_announce(obj, sd, EFL_MODEL_EVENT_CHILD_ADDED, index, child);
}

static void
_efl_generic_model_child_remove(Eo *obj, Efl_Generic_Model_Data *sd, Eo *child)
{
   Efl_Model *data;
   Eina_List *l;
   unsigned int i = 0;

   EINA_LIST_FOREACH(sd->childrens, l, data)
     {
        if (data == child)
          {
             sd->childrens = eina_list_remove_list(sd->childrens, l);
             _efl_generic_model_announce(obj, sd, EFL_MODEL_EVENT_CHILD_REMOVED, i, child);
             break;
          }
        ++i;
     }
}

static Eina_Bool
_efl_generic_model_change_defer(Efl_Generic_Model_Data *sd, Eo *child, Eina_Bool removal)
{
   Efl_Generic_Model_Change *change;

   change = calloc(1, sizeof (Efl_Generic_Model_Change));
   if (!change) return EINA_FALSE;

   change->child = efl_ref(child);
   change->removal = removal;
   sd->deferred = eina_list_append(sd->deferred, change);

   return EINA_TRUE;
}

/* Makes the changes that waited, one announcement each. */
static void
_efl_generic_model_deferred_run(Eo *obj, Efl_Generic_Model_Data *sd)
{
   Efl_Generic_Model_Change *change;

   // A listener may delete the model
   efl_ref(obj);
   while (sd->deferred && !sd->changes.dispatching)
     {
        change = eina_list_data_get(sd->deferred);
        sd->deferred = eina_list_remove_list(sd->deferred, sd->deferred);

        if (efl_invalidating_get(obj) || efl_invalidated_get(obj))
          ;
        else if (change->removal)
          _efl_generic_model_child_remove(obj, sd, change->child);
        else if (efl_parent_get(change->child) == obj)
          _efl_generic_model_child_append(obj, sd, change->child);

        efl_unref(change->child);
        free(change);
     }
   efl_unref(obj);
}

static Eo *
_efl_generic_model_efl_model_child_add(Eo *obj, Efl_Generic_Model_Data *sd)
{
   Efl_Model *child;

   child = efl_add(EFL_GENERIC_MODEL_CLASS, obj);
   if (!child)
     {
        EINA_LOG_ERR("Could not allocate Efl.Generic_Model");
        eina_error_set(EFL_MODEL_ERROR_UNKNOWN);
        return NULL;
     }

   // What waits goes first, so the children stay in the order they were asked in
   if (sd->changes.dispatching || sd->deferred)
     {
        if (!_efl_generic_model_change_defer(sd, child, EINA_FALSE))
          {
             efl_del(child);
             eina_error_set(EFL_MODEL_ERROR_UNKNOWN);
             return NULL;
          }
        return child;
     }

   efl_ref(obj);
   _efl_generic_model_child_append(obj, sd, child);
   _efl_generic_model_deferred_run(obj, sd);
   efl_unref(obj);

   return child;
}

static void
_efl_generic_model_efl_model_child_del(Eo *obj, Efl_Generic_Model_Data *sd, Eo *child)
{
   if (sd->changes.dispatching || sd->deferred)
     {
        if (!_efl_generic_model_change_defer(sd, child, EINA_TRUE))
          eina_error_set(EFL_MODEL_ERROR_UNKNOWN);
        return;
     }

   efl_ref(obj);
   _efl_generic_model_child_remove(obj, sd, child);
   _efl_generic_model_deferred_run(obj, sd);
   efl_unref(obj);
}

#include "efl_generic_model.eo.c"
