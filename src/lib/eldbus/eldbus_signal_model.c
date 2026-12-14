#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "eldbus_arguments_model_private.h"
#include "eldbus_signal_model_private.h"
#include "eldbus_model_private.h"

#include <Ecore.h>
#include <Eina.h>

#define MY_CLASS ELDBUS_SIGNAL_MODEL_CLASS
#define MY_CLASS_NAME "Eldbus_Signal_Model"

static void _eldbus_signal_model_handler_cb(void *, const Eldbus_Message *);
static void _eldbus_signal_model_callback_add(Eldbus_Signal_Model_Data *);
static void _eldbus_signal_model_callback_del(Eldbus_Signal_Model_Data *);

static Efl_Object*
_eldbus_signal_model_efl_object_constructor(Eo *obj, Eldbus_Signal_Model_Data *pd)
{
   efl_constructor(efl_super(obj, MY_CLASS));

   pd->obj = obj;
   pd->handler = NULL;
   pd->signal = NULL;
   return obj;
}

static void
_eldbus_signal_model_signal_constructor(Eo *obj EINA_UNUSED,
                                 Eldbus_Signal_Model_Data *pd,
                                 Eldbus_Proxy *proxy,
                                 const Eldbus_Introspection_Signal *signal)
{
   EINA_SAFETY_ON_NULL_RETURN(proxy);
   EINA_SAFETY_ON_NULL_RETURN(signal);

   eldbus_arguments_model_custom_constructor(efl_super(obj, MY_CLASS), proxy, signal->name, signal->arguments);

   pd->signal = signal;
   _eldbus_signal_model_callback_add(pd);
}

static void
_eldbus_signal_model_efl_object_invalidate(Eo *obj, Eldbus_Signal_Model_Data *pd)
{
   _eldbus_signal_model_callback_del(pd);

   efl_invalidate(efl_super(obj, MY_CLASS));
}


static void
_eldbus_signal_model_callback_add(Eldbus_Signal_Model_Data *pd)
{
   EINA_SAFETY_ON_NULL_RETURN(pd);
   EINA_SAFETY_ON_FALSE_RETURN(NULL == pd->handler);

   Eldbus_Arguments_Model_Data *args_data = efl_data_scope_get(pd->obj, ELDBUS_ARGUMENTS_MODEL_CLASS);
   EINA_SAFETY_ON_NULL_RETURN(args_data);

   pd->handler = eldbus_proxy_signal_handler_add(args_data->proxy, pd->signal->name, _eldbus_signal_model_handler_cb, pd);
}

static void
_eldbus_signal_model_callback_del(Eldbus_Signal_Model_Data *pd)
{
   EINA_SAFETY_ON_NULL_RETURN(pd);

   if (pd->handler)
     {
        eldbus_signal_handler_unref(pd->handler);
        pd->handler = NULL;
     }
}

static void
_eldbus_signal_model_handler_cb(void *data, const Eldbus_Message *msg)
{
   Eldbus_Signal_Model_Data *pd = (Eldbus_Signal_Model_Data*)data;

   Eldbus_Arguments_Model_Data *args_data = efl_data_scope_get(pd->obj, ELDBUS_ARGUMENTS_MODEL_CLASS);

   eldbus_arguments_model_process_arguments(args_data, msg, NULL);
}

#include "eldbus_signal_model.eo.c"
