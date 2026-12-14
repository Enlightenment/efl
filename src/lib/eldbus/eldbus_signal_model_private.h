#ifndef _ELDBUS_SIGNAL_MODEL_PRIVATE_H
#define _ELDBUS_SIGNAL_MODEL_PRIVATE_H

#include "Eldbus_Model.h"

typedef struct _Eldbus_Signal_Model_Data Eldbus_Signal_Model_Data;

/**
 * eldbus_signal_model
 */
struct _Eldbus_Signal_Model_Data
{
   Eo *obj;
   Eldbus_Signal_Handler *handler;
   const Eldbus_Introspection_Signal *signal;
};

#endif

