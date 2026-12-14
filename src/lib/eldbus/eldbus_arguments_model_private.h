#ifndef _ELDBUS_ARGUMENTS_MODEL_PRIVATE_H
#define _ELDBUS_ARGUMENTS_MODEL_PRIVATE_H

#include "Eldbus_Model.h"

#include <stdbool.h>

typedef struct _Eldbus_Arguments_Model_Data Eldbus_Arguments_Model_Data;

/**
 * eldbus_arguments_model
 */
struct _Eldbus_Arguments_Model_Data
{
   Eo *obj;
   Eldbus_Proxy *proxy;
   Eina_Hash *properties;
   Eina_Stringshare *name;
   Eina_List *pending_list;
   const Eina_List *arguments;
   Eina_Value tmp_value;
};

Eina_Bool eldbus_arguments_model_process_arguments(Eldbus_Arguments_Model_Data *, const Eldbus_Message *, Eldbus_Pending *);

#define ARGUMENT_FORMAT "arg%u"

#endif
