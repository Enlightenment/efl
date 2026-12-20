#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_ACCESS_OBJECT_PROTECTED

#include <Elementary.h>
#include "elm_priv.h"

#define MY_CLASS EFL_UI_BUSY_MIXIN

typedef struct
{
   Eina_Bool busy : 1;
} Efl_Ui_Busy_Data;

static void
_busy_signal(Eo *obj, Eina_Bool busy)
{
   if (efl_isa(obj, EFL_LAYOUT_SIGNAL_INTERFACE))
     efl_layout_signal_emit(obj, busy ? "efl,state,busy,on" : "efl,state,busy,off", "efl");
}

void
_efl_ui_busy_signal_resend(Eo *obj)
{
   if (efl_ui_busy_get(obj)) _busy_signal(obj, EINA_TRUE);
}

EOLIAN static void
_efl_ui_busy_busy_set(Eo *obj, Efl_Ui_Busy_Data *pd, Eina_Bool busy)
{
   busy = !!busy;
   if (pd->busy == busy) return;
   pd->busy = busy;

   _busy_signal(obj, busy);
   if (_elm_config->atspi_mode)
     efl_access_state_changed_signal_emit(obj, EFL_ACCESS_STATE_TYPE_BUSY, busy);
   efl_event_callback_call(obj, EFL_UI_BUSY_EVENT_BUSY_CHANGED, &busy);
}

EOLIAN static Eina_Bool
_efl_ui_busy_busy_get(const Eo *obj EINA_UNUSED, Efl_Ui_Busy_Data *pd)
{
   return pd->busy;
}

/* A theme that is applied again starts from its own default: a busy widget
   has to say so again, or it would look idle while it is not. */
EOLIAN static Eina_Error
_efl_ui_busy_efl_ui_widget_theme_apply(Eo *obj, Efl_Ui_Busy_Data *pd)
{
   Eina_Error err = efl_ui_widget_theme_apply(efl_super(obj, MY_CLASS));

   if ((err != EFL_UI_THEME_APPLY_ERROR_GENERIC) && pd->busy)
     _busy_signal(obj, EINA_TRUE);
   return err;
}

EOLIAN static Efl_Access_State_Set
_efl_ui_busy_efl_access_object_state_set_get(const Eo *obj, Efl_Ui_Busy_Data *pd)
{
   Efl_Access_State_Set states = efl_access_object_state_set_get(efl_super(obj, MY_CLASS));

   if (pd->busy) STATE_TYPE_SET(states, EFL_ACCESS_STATE_TYPE_BUSY);
   return states;
}

#include "efl_ui_busy.eo.c"
