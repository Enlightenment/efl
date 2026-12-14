#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Elementary.h>
#include "elm_priv.h"

#include "efl_ui_state_model.eo.h"

typedef struct _Efl_Ui_State_Model_Data Efl_Ui_State_Model_Data;
struct _Efl_Ui_State_Model_Data
{
   // Set on a child of a State_Model, not on the root: only a child has the
   // states, the root answers for the model it wraps.
   Eina_Bool child : 1;
};

// Not "selected": that one belongs to Efl.Ui.Select_Model, so a State_Model
// stacked with it, either way up, never reads or writes the other's bit.
#define STATE_VISIBLE "visible"
#define STATE_DISABLED "disabled"
#define STATE_MARKED  "marked"

static Eo *
_efl_ui_state_model_efl_object_constructor(Eo *obj, Efl_Ui_State_Model_Data *pd)
{
   Eo *parent;

   obj = efl_constructor(efl_super(obj, EFL_UI_STATE_MODEL_CLASS));
   if (!obj) return NULL;

   // A child reads the states its root declares, it has none of its own
   parent = efl_parent_get(obj);
   if (efl_isa(parent, EFL_UI_STATE_MODEL_CLASS))
     {
        pd->child = EINA_TRUE;
        return obj;
     }

   efl_boolean_model_boolean_add(obj, STATE_VISIBLE, EINA_TRUE);
   efl_boolean_model_boolean_add(obj, STATE_DISABLED, EINA_FALSE);
   efl_boolean_model_boolean_add(obj, STATE_MARKED, EINA_FALSE);

   return obj;
}

static Eina_Bool
_state_property_is(const char *property)
{
   return eina_streq(property, STATE_VISIBLE) ||
     eina_streq(property, STATE_DISABLED) ||
     eina_streq(property, STATE_MARKED);
}

static Eina_Future *
_efl_ui_state_model_efl_model_property_set(Eo *obj, Efl_Ui_State_Model_Data *pd,
                                           const char *property, Eina_Value *value)
{
   Eina_Value *current;
   Eina_Bool flag = EINA_FALSE, before = EINA_FALSE, same = EINA_FALSE;

   if (!pd->child || !property || !_state_property_is(property))
     return efl_model_property_set(efl_super(obj, EFL_UI_STATE_MODEL_CLASS),
                                   property, value);

   // Anything that converts to a boolean is one, as for Select_Model
   if (!value || !eina_value_bool_convert(value, &flag))
     return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);

   // Efl.Boolean_Model raises properties,changed on every set, so an equal
   // value is answered here, before it gets there.
   current = efl_model_property_get(obj, property);
   if (current)
     {
        same = eina_value_bool_get(current, &before) && (!!before == !!flag);
        eina_value_free(current);
     }
   if (same)
     return efl_loop_future_resolved(obj, eina_value_bool_init(flag));

   return efl_model_property_set(efl_super(obj, EFL_UI_STATE_MODEL_CLASS),
                                 property, value);
}

#include "efl_ui_state_model.eo.c"
