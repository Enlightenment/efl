#ifndef ELM_INTERFACE_ATSPI_WIDGET_ACTION_H
#define ELM_INTERFACE_ATSPI_WIDGET_ACTION_H

/* Only Efl.Access.Widget.Action.elm_actions, which is beta, uses it. */
#ifdef EFL_BETA_API_SUPPORT
struct _Efl_Access_Action_Data
{
   const char *name;
   const char *action;
   const char *param;
   Eina_Bool (*func)(Efl_Canvas_Object *obj, const char *params);
};

typedef struct _Efl_Access_Action_Data Efl_Access_Action_Data;
#endif

#include "efl_access_widget_action.eo.h"

#endif
