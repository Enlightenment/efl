#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "eldbus_arguments_model_private.h"
#include "eldbus_method_model_private.h"
#include "eldbus_model_private.h"
#include "eldbus_proxy.h"

#include <Eina.h>

#include <stdbool.h>

#define MY_CLASS ELDBUS_METHOD_MODEL_CLASS
#define MY_CLASS_NAME "Eldbus_Method_Model"

/* One call waiting for its answer. The properties carry the arguments, so
 * two calls can be in flight at once but their answers must not be mixed
 * up: each has its own promise, and the reply that matches it. */
typedef struct _Eldbus_Method_Call Eldbus_Method_Call;
struct _Eldbus_Method_Call
{
   Eldbus_Method_Model_Data *pd;
   Eina_Promise *promise;
   Eldbus_Pending *pending;
};

static void _eldbus_method_model_call_cb(void *, const Eldbus_Message *, Eldbus_Pending *);

static Efl_Object*
_eldbus_method_model_efl_object_constructor(Eo *obj, Eldbus_Method_Model_Data *pd)
{
   obj = efl_constructor(efl_super(obj, MY_CLASS));

   pd->obj = obj;
   pd->method = NULL;
   return obj;
}

static Efl_Object*
_eldbus_method_model_efl_object_finalize(Eo *obj, Eldbus_Method_Model_Data *pd)
{
   if (!pd->proxy ||
       !pd->method)
     return NULL;

   eldbus_arguments_model_custom_constructor(obj,
                                             pd->proxy,
                                             pd->method->name, pd->method->arguments);

   return efl_finalize(efl_super(obj, MY_CLASS));
}

static void
_eldbus_method_model_proxy_set(Eo *obj EINA_UNUSED,
                               Eldbus_Method_Model_Data *pd,
                               Eldbus_Proxy *proxy)
{
   pd->proxy = proxy;
}

static void
_eldbus_method_model_method_set(Eo *obj EINA_UNUSED,
                                Eldbus_Method_Model_Data *pd,
                                const Eldbus_Introspection_Method *method)
{
   pd->method = method;
}

/* Cancelling a pending call runs its callback, with an error that says so:
 * that is where the call is released, so the promise is let go of first and
 * the callback knows there is nobody left to answer. */
static void
_eldbus_method_model_call_cancel(void *data, const Eina_Promise *dead_ptr EINA_UNUSED)
{
   Eldbus_Method_Call *call = data;

   call->promise = NULL;
   eldbus_pending_cancel(call->pending);
}

static void
_eldbus_method_model_efl_object_invalidate(Eo *obj, Eldbus_Method_Model_Data *pd)
{
   while (pd->calls)
     {
        Eldbus_Method_Call *call = eina_list_data_get(pd->calls);
        Eina_Promise *promise = call->promise;

        call->promise = NULL;
        eldbus_pending_cancel(call->pending);
        eina_promise_reject(promise, ECANCELED);
     }

   efl_invalidate(efl_super(obj, MY_CLASS));
}

static Eina_Future *
_eldbus_method_model_call(Eo *obj, Eldbus_Method_Model_Data *pd)
{
   Eldbus_Arguments_Model_Data *data = efl_data_scope_get(obj, ELDBUS_ARGUMENTS_MODEL_CLASS);
   Eldbus_Message *msg = eldbus_proxy_method_call_new(data->proxy, data->name);
   Eldbus_Message_Iter *iter = eldbus_message_iter_get(msg);
   const Eldbus_Introspection_Argument *argument;
   const Eina_List *it;
   Eldbus_Method_Call *call;
   Eina_Future *future;
   unsigned int i = 0;

   /* i counts every argument, not only the input ones: the property standing
    * for an argument is named after its place in the whole list, which is
    * what properties_load and process_arguments both use. */
   EINA_LIST_FOREACH(data->arguments, it, argument)
     {
        Eina_Slstr *name;
        const Eina_Value *value;
        const char *signature;
        Eina_Bool ret;

        if (ELDBUS_INTROSPECTION_ARGUMENT_DIRECTION_IN != argument->direction)
          {
             ++i;
             continue;
          }

        name = (Eina_Slstr *)eldbus_arguments_model_argument_name(data->arguments, i);
        EINA_SAFETY_ON_NULL_GOTO(name, on_error);

        value = eina_hash_find(data->properties, name);
        EINA_SAFETY_ON_NULL_GOTO(value, on_error);

        signature = argument->type;
        if (dbus_type_is_basic(signature[0]))
          ret = _message_iter_from_eina_value(signature, iter, value);
        else
          ret = _message_iter_from_eina_value_struct(signature, iter, value);

        EINA_SAFETY_ON_FALSE_GOTO(ret, on_error);

        ++i;
     }

   call = calloc(1, sizeof(Eldbus_Method_Call));
   EINA_SAFETY_ON_NULL_GOTO(call, on_error);
   call->pd = pd;
   call->promise = eina_promise_new(efl_loop_future_scheduler_get(obj),
                                    _eldbus_method_model_call_cancel, call);
   EINA_SAFETY_ON_NULL_GOTO(call->promise, on_error_call);

   future = efl_future_then(obj, eina_future_new(call->promise));

   call->pending = eldbus_proxy_send(data->proxy, msg, _eldbus_method_model_call_cb, call, -1);
   if (!call->pending)
     {
        /* Nothing was sent, and eldbus never calls back for it. */
        eina_promise_reject(call->promise, EFL_MODEL_ERROR_UNKNOWN);
        free(call);
        return future;
     }
   pd->calls = eina_list_append(pd->calls, call);

   return future;

on_error_call:
   free(call);
on_error:
   eldbus_message_unref(msg);
   return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);
}

/* D-Bus names its errors, and the name is the useful part: a caller wants to
 * tell ServiceUnknown from AccessDenied. Eina_Error is an integer registered
 * from a string, so the name becomes one of those, looked up first so the same
 * error does not register twice. */
static Eina_Error
_eldbus_method_model_error_get(const Eldbus_Message *msg)
{
   const char *error_name, *error_text;
   Eina_Error err;

   if (!eldbus_message_error_get(msg, &error_name, &error_text))
     return 0;

   if (!error_name) return EFL_MODEL_ERROR_UNKNOWN;

   err = eina_error_find(error_name);
   if (!err) err = eina_error_msg_register(error_name);

   return err ? err : EFL_MODEL_ERROR_UNKNOWN;
}

/* The reply as an array of values. A tuple whose members need not share a
 * type has one spelling in EFL -- an array of EINA_VALUE_TYPE_VALUE, which is
 * what eina_future_all resolves to -- so use that rather than invent another. */
static Eina_Value
_eldbus_method_model_reply_value(Eldbus_Arguments_Model_Data *pd)
{
   const Eldbus_Introspection_Argument *argument;
   const Eina_List *it;
   Eina_Value v = EINA_VALUE_EMPTY;
   unsigned int i = 0;

   eina_value_array_setup(&v, EINA_VALUE_TYPE_VALUE, 0);

   EINA_LIST_FOREACH(pd->arguments, it, argument)
     {
        const Eina_Value *value;

        if (ELDBUS_INTROSPECTION_ARGUMENT_DIRECTION_IN == argument->direction)
          {
             ++i;
             continue;
          }

        value = eina_hash_find(pd->properties,
                               eldbus_arguments_model_argument_name(pd->arguments, i));
        if (value) eina_value_array_append(&v, *value);

        ++i;
     }

   return v;
}

static void
_eldbus_method_model_call_cb(void *data, const Eldbus_Message *msg, Eldbus_Pending *pending)
{
   Eldbus_Method_Call *call = data;
   Eldbus_Method_Model_Data *pd = call->pd;
   Eldbus_Arguments_Model_Data *args_data = efl_data_scope_get(pd->obj, ELDBUS_ARGUMENTS_MODEL_CLASS);
   Eina_Promise *promise = call->promise;
   Eina_Error err;

   pd->calls = eina_list_remove(pd->calls, call);
   free(call);

   /* Cancelled: the future this would have answered is gone. */
   if (!promise) return;

   /* Read before process_arguments, which drops the message's error on the
    * floor after logging it. */
   err = _eldbus_method_model_error_get(msg);

   if (!eldbus_arguments_model_process_arguments(args_data, msg, pending))
     {
        eina_promise_reject(promise, err ? err : EFL_MODEL_ERROR_UNKNOWN);
        return;
     }

   eina_promise_resolve(promise, _eldbus_method_model_reply_value(args_data));
}

#include "eldbus_method_model.eo.c"
