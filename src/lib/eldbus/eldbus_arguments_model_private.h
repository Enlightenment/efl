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

/* The property name standing for the argument at @p i of @p arguments: the
 * name the interface declared for it, or argN when it declared none. D-Bus
 * makes the name attribute of <arg> optional, so the positional spelling has
 * to stay reachable.
 *
 * Every argument of a member gets a name of its own, because they are keys of
 * one table: a declared name is used only by the first argument to declare it
 * (an input and an output may well share one) and only when it does not read
 * as the argN of some argument. The others are spelled argN.
 *
 * The returned string is valid for the current loop iteration at least: it is
 * either owned by the introspection data the model holds or an Eina_Slstr.
 */
const char *eldbus_arguments_model_argument_name(const Eina_List *arguments, unsigned int i);

#define ARGUMENT_FORMAT "arg%u"

#endif
