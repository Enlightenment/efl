#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>

#include <Eina.h>
#include <Ecore.h>
#include <Eldbus.h>
#include <Eldbus_Model.h>

#include "eldbus_test_eldbus_model.h"
#include "eldbus_suite.h"

static Eina_Value
_future_then_quit_u_cb(void *data,
                       const Eina_Value v,
                       const Eina_Future *dead_future EINA_UNUSED)
{
   unsigned *lhs = data;
   unsigned r = 0;

   eina_value_uint_get(&v, &r);

   *lhs = r;
   ecore_main_loop_quit();

   return v;
}

static Eina_Value
_future_then_cp(void *data ,
                const Eina_Value v,
                const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Value *value = data;

   eina_value_copy(&v, value);
   ecore_main_loop_quit();

   return v;
}


static Eina_Value
_future_check_err(void *data,
                  const Eina_Value v,
                  const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Error *expected_error = data;
   Eina_Error got = 0;

   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ERROR);

   eina_value_error_get(&v, &got);

   if (expected_error)
     ck_assert_int_eq(got, *expected_error);

   ecore_main_loop_quit();

   return v;
}

static Eina_Value
_future_then_quit_cb(void* data,
                     const Eina_Value v,
                     const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Value **value = data;

   *value = eina_value_dup(&v);

   ecore_main_loop_quit();

   return v;
}

static void
_efl_event_quit_cb(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   ecore_main_loop_quit();
   efl_event_callback_stop(event->object);
}

Eina_Value *
efl_model_future_then(Eina_Future *future)
{
   Eina_Value *data = NULL;
   eina_future_then(future, &_future_then_quit_cb, &data, NULL);
   ecore_main_loop_begin();
   return data;
}

void
check_efl_model_future_error(Eina_Future *future, Eina_Error *err)
{
   eina_future_then(future, &_future_check_err, err, NULL);
   ecore_main_loop_begin();
}

int
efl_model_future_then_u(Eina_Future *future)
{
   unsigned i = -1;
   eina_future_then(future, &_future_then_quit_u_cb, &i, NULL);
   ecore_main_loop_begin();
   return i;
}

void
efl_model_wait_for_event(Eo *obj, const Efl_Event_Description* event)
{
   efl_event_callback_add(obj, event, _efl_event_quit_cb, NULL);
   ecore_main_loop_begin();
   efl_event_callback_del(obj, event, _efl_event_quit_cb, NULL);
}

Efl_Model *
efl_model_nth_child_get(Efl_Model *efl_model, unsigned int n)
{
   Eina_Future *future;
   Eina_Value *array;
   Eo *child = NULL;
   unsigned int len, i;

   future = efl_model_children_slice_get(efl_model, n, 1);

   array = efl_model_future_then(future);
   fail_if(eina_value_type_get(array) != EINA_VALUE_TYPE_ARRAY);

   EINA_VALUE_ARRAY_FOREACH(array, len, i, child)
     ;

   child = efl_ref(child);
   eina_value_free(array);

   fail_if(!child);

   return child;
}

Efl_Model *
efl_model_first_child_get(Efl_Model *efl_model)
{
   return efl_model_nth_child_get(efl_model, 0);
}

void
check_property(Eo *object, const char *property_name, const char *expected_value)
{
   Eina_Value *value;
   char *actual_value;

   value = efl_model_property_get(object, property_name);
   actual_value = eina_value_to_string(value);
   if (!actual_value)
     ck_assert_ptr_eq(expected_value, actual_value);
   else
     {
        bool is_property_equal = strcmp(expected_value, actual_value) == 0;
        ck_assert_msg(is_property_equal, "'%s' != '%s'", expected_value, actual_value);
        free(actual_value);
     }
   eina_value_free(value);
}

Eo *
create_connection(void)
{
   Eo *connection = efl_add(ELDBUS_CONNECTION_MODEL_CLASS, efl_main_loop_get(),
                            eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_SESSION, NULL, EINA_FALSE));
   ck_assert_ptr_ne(NULL, connection);
   return connection;
}

Eo *
create_object(void)
{
   Eo *object = efl_add(ELDBUS_OBJECT_MODEL_CLASS, efl_main_loop_get(),
                        eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_SESSION, NULL, EINA_FALSE),
                        eldbus_object_model_bus_set(efl_added, ELDBUS_FDO_BUS),
                        eldbus_object_model_path_set(efl_added, ELDBUS_FDO_PATH));
   ck_assert_ptr_ne(NULL, object);
   return object;
}

void
check_efl_model_children_count_eq(Efl_Model *efl_model, unsigned int expected_children_count)
{
   unsigned int actual_children_count;

   actual_children_count = efl_model_children_count_get(efl_model);
   ck_assert_int_eq(expected_children_count, actual_children_count);
}

void
check_efl_model_children_count_ge(Efl_Model *efl_model, unsigned int minimum_children_count)
{
   unsigned int actual_children_count;

   actual_children_count = efl_model_children_count_get(efl_model);
   ck_assert_int_ge(actual_children_count, minimum_children_count);
}

void
check_efl_model_children_slice_get(Efl_Model *efl_model)
{
   unsigned count;
   Eina_Future *future;
   Eina_Value *array;
   Eo *first_child = NULL;
   Eo *last_child = NULL;
   Eo *nonexistent_child = NULL;
   Eo *child = NULL;

   count = efl_model_children_count_get(efl_model);
   ck_assert_msg((int)count > 0, "There must be at least 1 child to test");

   // Test slice all
   future = efl_model_children_slice_get(efl_model, 0, count);
   array = efl_model_future_then(future);
   ck_assert_ptr_ne(NULL, array);
   fail_if(eina_value_type_get(array) != EINA_VALUE_TYPE_ARRAY);

   // Get first child
   eina_value_array_get(array, 0, &first_child);
   ck_assert_ptr_ne(NULL, first_child);

   // get last child
   eina_value_array_get(array, count - 1, &last_child);
   ck_assert_ptr_ne(NULL, last_child);

   // Test nonexistent child
   eina_value_array_get(array, count, &nonexistent_child);
   ck_assert_ptr_eq(NULL, nonexistent_child);
   eina_value_free(array);

   // Test slice first child
   future = efl_model_children_slice_get(efl_model, 0, 1);
   array = efl_model_future_then(future);
   ck_assert_ptr_ne(NULL, array);
   eina_value_array_get(array, 0, &child);
   ck_assert_ptr_ne(NULL, child);
   eina_value_array_get(array, 1, &child);
   ck_assert_ptr_eq(first_child, child);
   eina_value_free(array);

   // Test slice last child
   future = efl_model_children_slice_get(efl_model, count - 1, 1);
   array = efl_model_future_then(future);
   ck_assert_ptr_ne(NULL, array);
   eina_value_array_get(array, 0, &child);
   ck_assert_ptr_ne(NULL, child);
   eina_value_array_get(array, 1, &child);
   ck_assert_ptr_eq(last_child, child);

   // Test slice nonexistent element
   future = efl_model_children_slice_get(efl_model, count, 1);
   ck_assert_ptr_ne(NULL, future);
   array = efl_model_future_then(future);
   fail_if(eina_value_type_get(array) != EINA_VALUE_TYPE_ERROR);
   eina_value_free(array);
}

EFL_START_TEST(smoke)
{
   Eo *connection = create_connection();
   efl_del(connection);
}
EFL_END_TEST

/* A session or system bus has no address: NULL says so, and reads back as
 * NULL rather than as an empty string. */
EFL_START_TEST(connect_without_address)
{
   Eo *connection = create_connection();

   ck_assert_int_eq(ELDBUS_CONNECTION_TYPE_SESSION, eldbus_model_type_get(connection));
   ck_assert_ptr_eq(NULL, eldbus_model_address_get(connection));
   ck_assert(!eldbus_model_private_get(connection));

   efl_del(connection);
}
EFL_END_TEST

static Eo *
_create_address_connection(const char *address, Eina_Bool priv)
{
   Eo *connection = efl_add(ELDBUS_CONNECTION_MODEL_CLASS, efl_main_loop_get(),
                            eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_ADDRESS,
                                                 address, priv));
   ck_assert_ptr_ne(NULL, connection);
   return connection;
}

/* A connection to an address is the one everything asking for that address
 * shares, unless the model asked for one of its own. */
EFL_START_TEST(connect_to_address_shared_or_private)
{
   const char *address = getenv("DBUS_SESSION_BUS_ADDRESS");
   Eo *shared_a, *shared_b, *private_a, *private_b;

   ck_assert_ptr_ne(NULL, address);

   shared_a = _create_address_connection(address, EINA_FALSE);
   shared_b = _create_address_connection(address, EINA_FALSE);
   private_a = _create_address_connection(address, EINA_TRUE);
   private_b = _create_address_connection(address, EINA_TRUE);

   ck_assert(!eldbus_model_private_get(shared_a));
   ck_assert(eldbus_model_private_get(private_a));
   ck_assert_ptr_ne(NULL, eldbus_model_connection_get(shared_a));
   ck_assert_ptr_ne(NULL, eldbus_model_connection_get(private_a));

   ck_assert_ptr_eq(eldbus_model_connection_get(shared_a),
                    eldbus_model_connection_get(shared_b));
   ck_assert_ptr_ne(eldbus_model_connection_get(private_a),
                    eldbus_model_connection_get(private_b));
   ck_assert_ptr_ne(eldbus_model_connection_get(private_a),
                    eldbus_model_connection_get(shared_a));

   efl_del(private_b);
   efl_del(private_a);
   efl_del(shared_b);
   efl_del(shared_a);
}
EFL_END_TEST

/* Describing the bus twice leaves the model with the last description. */
EFL_START_TEST(connect_again_replaces_address)
{
   const char *address = getenv("DBUS_SESSION_BUS_ADDRESS");
   Eo *connection;

   ck_assert_ptr_ne(NULL, address);

   connection = efl_add(ELDBUS_CONNECTION_MODEL_CLASS, efl_main_loop_get(),
                        eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_ADDRESS,
                                             "unix:path=/nonexistent", EINA_FALSE),
                        eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_ADDRESS,
                                             address, EINA_FALSE));
   ck_assert_ptr_ne(NULL, connection);
   ck_assert_str_eq(address, eldbus_model_address_get(connection));

   efl_del(connection);
}
EFL_END_TEST

EFL_START_TEST(object)
{
   Eo *root = create_object();

   efl_del(root);

}
EFL_END_TEST

static Eina_Value
_leave(void *data EINA_UNUSED, const Eina_Value v,
       const Eina_Future *dead EINA_UNUSED)
{
   ecore_main_loop_quit();
   return v;
}
static void
_count_changed(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Future *f;
   f = efl_loop_job(efl_provider_find(ev->object, EFL_LOOP_CLASS));
   eina_future_then(f, _leave, NULL, NULL);
}

static Eina_Future *
_async_slice_get(Efl_Model *model)
{
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _count_changed, NULL);
   if (!efl_model_children_count_get(model))
     ecore_main_loop_begin();

   efl_event_callback_del(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _count_changed, NULL);

   return efl_model_children_slice_get(model, 0, efl_model_children_count_get(model));
}

EFL_START_TEST(proxy)
{
   Eina_Future *future = NULL;
   Eina_Value *array = NULL;
   Eo *proxy = NULL;
   Eo *root;
   unsigned int i, len;

   root = create_object();

   future = _async_slice_get(root);
   ck_assert_ptr_ne(NULL, future);

   array = efl_model_future_then(future);
   ck_assert_ptr_ne(NULL, array);

   EINA_VALUE_ARRAY_FOREACH(array, len, i, proxy)
     {
        ck_assert_ptr_ne(NULL, proxy);
        //efl_model_load_and_wait_for_load_status(proxy, EFL_MODEL_LOAD_STATUS_LOADED);
     }

   eina_value_free(array);

   efl_del(root);

}
EFL_END_TEST

/* The whole tree, named by string and walked by Efl.Model, with no C handle
 * anywhere. This is what the stable surface is meant to be, so it is what
 * says whether the promotion is honest: a caller that never touches an
 * Eldbus_Connection, Eldbus_Object or Eldbus_Proxy can still say which bus,
 * which path, and find out which interface and which method it has arrived at.
 */
EFL_START_TEST(walk_the_tree_by_name)
{
   Eina_Future *future;
   Eina_Value *interfaces, *members;
   Eo *root, *proxy = NULL, *member = NULL;
   unsigned int i, len;
   Eina_Bool saw_named_interface = EINA_FALSE;
   Eina_Bool saw_named_member = EINA_FALSE;

   /* the bus by description, the object by name and path */
   root = efl_add(ELDBUS_OBJECT_MODEL_CLASS, efl_main_loop_get(),
                  eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_SESSION,
                                       NULL, EINA_FALSE),
                  eldbus_object_model_bus_set(efl_added, ELDBUS_FDO_BUS),
                  eldbus_object_model_path_set(efl_added, ELDBUS_FDO_PATH));
   ck_assert_ptr_ne(NULL, root);
   ck_assert_str_eq(ELDBUS_FDO_BUS, eldbus_object_model_bus_get(root));
   ck_assert_str_eq(ELDBUS_FDO_PATH, eldbus_object_model_path_get(root));

   future = _async_slice_get(root);
   ck_assert_ptr_ne(NULL, future);
   interfaces = efl_model_future_then(future);
   ck_assert_ptr_ne(NULL, interfaces);

   EINA_VALUE_ARRAY_FOREACH(interfaces, len, i, proxy)
     {
        const char *name = eldbus_proxy_model_interface_name_get(proxy);

        ck_assert_ptr_ne(NULL, name);
        if (!strcmp(name, ELDBUS_FDO_INTERFACE)) saw_named_interface = EINA_TRUE;
     }
   ck_assert(saw_named_interface);

   /* and one level further down, where the children are methods and signals */
   proxy = eldbus_proxy_model_from_object_get(root, ELDBUS_FDO_INTERFACE);
   ck_assert_ptr_ne(NULL, proxy);

   future = _async_slice_get(proxy);
   ck_assert_ptr_ne(NULL, future);
   members = efl_model_future_then(future);
   ck_assert_ptr_ne(NULL, members);

   EINA_VALUE_ARRAY_FOREACH(members, len, i, member)
     {
        const char *name = eldbus_arguments_model_member_name_get(member);

        ck_assert_ptr_ne(NULL, name);
        /* every bus has this one */
        if (!strcmp(name, "GetId")) saw_named_member = EINA_TRUE;
     }
   ck_assert(saw_named_member);

   eina_value_free(members);
   eina_value_free(interfaces);
   efl_del(root);
}
EFL_END_TEST

static void
_listing_changed_cb(void *data, const Efl_Event *event)
{
   unsigned int *listed = data;
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;

   ck_assert_uint_eq(EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step), 1);
   ck_assert_uint_eq(step->index, 0);
   ck_assert_uint_eq(step->removed, 0);
   ck_assert_uint_eq(*listed, 0);
   *listed = step->added;
   ck_assert_uint_eq(efl_model_children_count_get(event->object), *listed);
}

/* Lists the model, which tells of all its children in one batch. */
static void
_listing_check(Eo *model)
{
   unsigned int listed = 0;
   Eina_Future *future;
   Eina_Value *array;

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _listing_changed_cb, &listed);
   future = _async_slice_get(model);
   array = efl_model_future_then(future);
   eina_value_free(array);
   efl_event_callback_del(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _listing_changed_cb, &listed);

   ck_assert_uint_gt(listed, 0);
   ck_assert_uint_eq(efl_model_children_count_get(model), listed);
}

EFL_START_TEST(listing_is_one_batch)
{
   Eo *connection, *root, *proxy;

   connection = create_connection();
   _listing_check(connection);
   efl_del(connection);

   root = create_object();
   _listing_check(root);
   proxy = eldbus_proxy_model_from_object_get(root, ELDBUS_FDO_INTERFACE);
   ck_assert_ptr_ne(NULL, proxy);
   _listing_check(proxy);
   efl_del(root);
}
EFL_END_TEST

void
eldbus_test_eldbus_model(TCase *tc)
{
   tcase_add_test(tc, smoke);
   tcase_add_test(tc, connect_without_address);
   tcase_add_test(tc, connect_to_address_shared_or_private);
   tcase_add_test(tc, connect_again_replaces_address);
   tcase_add_test(tc, object);
   tcase_add_test(tc, proxy);
   tcase_add_test(tc, walk_the_tree_by_name);
   tcase_add_test(tc, listing_is_one_batch);
}

Eldbus_Proxy_Model *
eldbus_proxy_model_from_object_get(Eldbus_Object_Model *object, const char *interface_name)
{
   Eina_Future *future = NULL;
   Eo *proxy = NULL;
   Eina_Value *array;
   unsigned int len, i;

   future = _async_slice_get(object);
   array = efl_model_future_then(future);
   ck_assert_ptr_ne(NULL, array);

   EINA_VALUE_ARRAY_FOREACH(array, len, i, proxy)
     {
        const char *name;

        name = eldbus_proxy_model_interface_name_get(proxy);
        ck_assert_ptr_ne(NULL, name);
        if (strcmp(name, interface_name) == 0)
          goto end;
     }
   proxy = NULL;

end:
   eina_value_free(array);
   return proxy;
}

static Eldbus_Arguments_Model *
_eldbus_arguments_model_from_proxy_get(Eldbus_Proxy_Model *proxy, const char *method_name, const Efl_Class *klass)
{
   Eina_Future *future = NULL;
   Eo *child = NULL;
   Eina_Value *array;
   unsigned int len, i;

   future = _async_slice_get(proxy);
   ck_assert_ptr_ne(NULL, future);
   array = efl_model_future_then(future);
   ck_assert_ptr_ne(NULL, array);

   EINA_VALUE_ARRAY_FOREACH(array, len, i, child)
     {
        const char *name;

        if (!efl_isa(child, klass))
          continue;

        name = eldbus_arguments_model_member_name_get(child);
        ck_assert_ptr_ne(NULL, name);
        if (strcmp(name, method_name) == 0)
          goto end;
     }
   child = NULL;

end:
   eina_value_free(array);
   return child;
}

Eldbus_Method_Model *
eldbus_method_model_from_proxy_get(Eldbus_Proxy_Model *proxy, const char *method_name)
{
   return _eldbus_arguments_model_from_proxy_get(proxy, method_name, ELDBUS_METHOD_MODEL_CLASS);
}

Eldbus_Signal_Model *
eldbus_signal_model_from_proxy_get(Eldbus_Proxy_Model *proxy, const char *signal_name)
{
   return _eldbus_arguments_model_from_proxy_get(proxy, signal_name, ELDBUS_SIGNAL_MODEL_CLASS);
}

void
check_efl_model_property_int_eq(Efl_Model *efl_model, const char *property, int expected_value)
{
   const Eina_Value_Type *property_type;
   Eina_Value *property_value;
   int actual_value = 0;

   property_value = efl_model_property_get(efl_model, property);
   property_type = eina_value_type_get(property_value);
   ck_assert_ptr_eq(EINA_VALUE_TYPE_INT, property_type);

   eina_value_get(property_value, &actual_value);
   ck_assert_int_eq(expected_value, actual_value);
   eina_value_free(property_value);
}

void
check_efl_model_property_int_set(Efl_Model *efl_model, const char *property, int value)
{
   Eina_Value eina_value = EINA_VALUE_EMPTY, value_ret = EINA_VALUE_EMPTY;
   Eina_Future *future;
   const Eina_Value_Type *property_type;

   eina_value_setup(&eina_value, EINA_VALUE_TYPE_INT);
   eina_value_set(&eina_value, value);
   future = efl_model_property_set(efl_model, property, &eina_value);

   eina_future_then(future, &_future_then_cp, &value_ret, NULL);
   ecore_main_loop_begin();

   property_type = eina_value_type_get(&value_ret);
   ck_assert_ptr_eq(EINA_VALUE_TYPE_INT, property_type);

   int actual_value;
   eina_value_get(&value_ret, &actual_value);
   ck_assert_int_eq(value, actual_value);
   eina_value_flush(&eina_value);
   eina_value_flush(&value_ret);
}
