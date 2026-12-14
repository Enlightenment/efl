/* Stable-API consumer gate: Eldbus.Model.*
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined. Names the seven model classes
 * and walks the tree they make without a C handle: a bus is said by
 * description with connect(), an object by its bus name and path, and
 * everything below is reached as the children of the model above, down to
 * calling a method.
 *
 * Both headers are included, so neither may gate what the other exposes.
 *
 * Nothing here runs. Naming the whole walk is the point.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Eldbus.h>
#include <Eldbus_Model.h>

static const void * volatile classes[] = {
   (const void *) eldbus_model_class_get,
   (const void *) eldbus_connection_model_class_get,
   (const void *) eldbus_object_model_class_get,
   (const void *) eldbus_proxy_model_class_get,
   (const void *) eldbus_arguments_model_class_get,
   (const void *) eldbus_method_model_class_get,
   (const void *) eldbus_signal_model_class_get,
};

static Eina_Value
call_answered(void *data EINA_UNUSED, const Eina_Value v,
              const Eina_Future *dead EINA_UNUSED)
{
   Eina_Value member = EINA_VALUE_EMPTY;

   if ((eina_value_type_get(&v) == EINA_VALUE_TYPE_ARRAY) &&
       eina_value_array_count(&v) &&
       eina_value_array_get(&v, 0, &member))
     eina_value_flush(&member);

   return v;
}

static Eina_Value
members_reached(void *data EINA_UNUSED, const Eina_Value v,
                const Eina_Future *dead EINA_UNUSED)
{
   unsigned int i, len;
   Eo *member;

   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR) return v;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, member)
     {
        (void) eldbus_arguments_model_member_name_get(member);
        if (efl_isa(member, ELDBUS_METHOD_MODEL_CLASS))
          eina_future_then(eldbus_method_model_call(member), call_answered, NULL, NULL);
     }

   return v;
}

static Eina_Value
proxies_reached(void *data EINA_UNUSED, const Eina_Value v,
                const Eina_Future *dead EINA_UNUSED)
{
   unsigned int i, len;
   Eo *proxy;

   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR) return v;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, proxy)
     {
        (void) eldbus_proxy_model_interface_name_get(proxy);
        eina_future_then(efl_model_children_slice_get(proxy, 0, efl_model_children_count_get(proxy)),
                         members_reached, NULL, NULL);
     }

   return v;
}

static Eina_Value
objects_reached(void *data EINA_UNUSED, const Eina_Value v,
                const Eina_Future *dead EINA_UNUSED)
{
   unsigned int i, len;
   Eo *object;

   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR) return v;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, object)
     {
        (void) eldbus_object_model_bus_get(object);
        (void) eldbus_object_model_path_get(object);
        eina_future_then(efl_model_children_slice_get(object, 0, efl_model_children_count_get(object)),
                         proxies_reached, NULL, NULL);
     }

   return v;
}

static void
never_called(Eo *parent)
{
   Eo *bus, *object;

   /* a bus, said by description rather than by handle, whose children are
      the names on it */
   bus = efl_add(ELDBUS_CONNECTION_MODEL_CLASS, parent,
                 eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_SESSION,
                                      NULL, EINA_FALSE));
   (void) eldbus_model_type_get(bus);
   (void) eldbus_model_address_get(bus);
   (void) eldbus_model_private_get(bus);
   eina_future_then(efl_model_children_slice_get(bus, 0, efl_model_children_count_get(bus)),
                    objects_reached, NULL, NULL);

   /* or an object on it, by name and path */
   object = efl_add(ELDBUS_OBJECT_MODEL_CLASS, parent,
                    eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_SESSION,
                                         NULL, EINA_FALSE),
                    eldbus_object_model_bus_set(efl_added, "org.freedesktop.DBus"),
                    eldbus_object_model_path_set(efl_added, "/org/freedesktop/DBus"));
   eina_future_then(efl_model_children_slice_get(object, 0, efl_model_children_count_get(object)),
                    proxies_reached, NULL, NULL);
}

int
main(void)
{
   (void) classes;
   (void) never_called;

   return 0;
}
