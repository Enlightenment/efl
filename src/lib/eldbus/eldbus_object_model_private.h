#ifndef _ELDBUS_OBJECT_MODEL_PRIVATE_H
#define _ELDBUS_OBJECT_MODEL_PRIVATE_H

#include "Eldbus_Model.h"

#include <stdbool.h>

/**
 * eldbus_object_model
 */
typedef struct _Eldbus_Object_Model_Data Eldbus_Object_Model_Data;
struct _Eldbus_Object_Model_Data
{
   Eo *obj;

   Eina_List *objects;
   Eina_List *childrens;
   Eina_List *requests;
   Eina_List *pendings;

   Eina_Stringshare *bus;
   Eina_Stringshare *path;

   Eldbus_Introspection_Node *introspection;

   Eina_Bool is_listed : 1;
};

#endif
