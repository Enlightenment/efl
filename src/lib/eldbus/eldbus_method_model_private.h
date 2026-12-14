#ifndef _ELDBUS_METHOD_MODEL_PRIVATE_H
#define _ELDBUS_METHOD_MODEL_PRIVATE_H

#include "Eldbus_Model.h"

typedef struct _Eldbus_Method_Model_Data Eldbus_Method_Model_Data;

/**
 * eldbus_method_model
 */
struct _Eldbus_Method_Model_Data
{
   Eo *obj;

   const Eldbus_Introspection_Method *method;

   Eldbus_Proxy *proxy;

   /* Eldbus_Method_Call, one for each call waiting for its answer. */
   Eina_List *calls;
};

#endif
