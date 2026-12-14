#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdbool.h>
#include <libgen.h> /* basename() */

#include <Eina.h>
#include <Ecore.h>
#include <Eldbus_Model.h>

#include "eldbus_fake_server.h"
#include "eldbus_test_eldbus_model.h"
#include "eldbus_suite.h"

/* The fake server declares its Sum arguments as a, b and result, and a
 * method's properties are named after the arguments rather than by
 * position. An interface that names nothing still gets arg0, arg1 -- see the
 * Pong signal in the signal model test. */
#define ARGUMENT_A "a"
#define ARGUMENT_B "b"
#define ARGUMENT_RESULT "result"

static Eo *fake_server_object = NULL;
static Eo *fake_server_proxy = NULL;
static Eldbus_Service_Interface *fake_server = NULL;
static Fake_Server_Data fake_server_data = {0};
static Eo *method = NULL;
static Eo *div_mod_method = NULL;

static void
_setup(void)
{
   char buf[1024];
   snprintf(buf, sizeof(buf), FAKE_SERVER_BUS ".%s", basename(__FILE__));
   fake_server = fake_server_start(&fake_server_data, buf);

   fake_server_object = efl_add(ELDBUS_OBJECT_MODEL_CLASS, efl_main_loop_get(),
                                eldbus_model_connect(efl_added, ELDBUS_CONNECTION_TYPE_SESSION, NULL, EINA_FALSE),
                                eldbus_object_model_bus_set(efl_added, buf),
                                eldbus_object_model_path_set(efl_added, FAKE_SERVER_PATH));
   ck_assert_ptr_ne(NULL, fake_server_object);

   fake_server_proxy = eldbus_proxy_model_from_object_get(fake_server_object, FAKE_SERVER_INTERFACE);
   ck_assert_ptr_ne(NULL, fake_server_proxy);

   method = eldbus_method_model_from_proxy_get(fake_server_proxy, FAKE_SERVER_SUM_METHOD_NAME);
   ck_assert_ptr_ne(NULL, method);

   div_mod_method = eldbus_method_model_from_proxy_get(fake_server_proxy, FAKE_SERVER_DIV_MOD_METHOD_NAME);
   ck_assert_ptr_ne(NULL, div_mod_method);
}

static void
_teardown(void)
{
   if (fake_server_object) efl_del(fake_server_object);
   fake_server_object = NULL;

   fake_server_stop(fake_server);
}

EFL_START_TEST(properties_get)
{
   Eina_Iterator *properties = NULL;
   properties = efl_model_properties_get(method);
   ck_assert_ptr_ne(NULL, properties);

   const unsigned int expected_properties_count = 3; // a, b and result arguments of 'sum' method
   unsigned int actual_properties_count = 0;
   const char *prop;

   EINA_ITERATOR_FOREACH(properties, prop)
     actual_properties_count++;
   eina_iterator_free(properties);
   ck_assert_int_eq(expected_properties_count, actual_properties_count);
}
EFL_END_TEST

EFL_START_TEST(property_get)
{
   // Input only property returns error
   Eina_Value *v;
   Eina_Value i = EINA_VALUE_EMPTY;
   int iv = -1;

   v = efl_model_property_get(method, ARGUMENT_A);
   fail_if(eina_value_type_get(v) != EINA_VALUE_TYPE_ERROR);
   eina_value_free(v);

   v = efl_model_property_get(method, ARGUMENT_RESULT);
   eina_value_setup(&i, EINA_VALUE_TYPE_INT);
   fail_if(eina_value_convert(v, &i) != EINA_TRUE);
   fail_if(eina_value_int_get(&i, &iv) != EINA_TRUE);
   fail_if(iv != 0);
   eina_value_flush(&i);
   eina_value_free(v);

   // Nonexistent property returns error
   v = efl_model_property_get(method, "nonexistent");
   fail_if(eina_value_type_get(v) != EINA_VALUE_TYPE_ERROR);
   eina_value_free(v);
}
EFL_END_TEST

static Eina_Value
_expected_error(void *data,
                const Eina_Value v,
                const Eina_Future *dead_future EINA_UNUSED)
{
   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ERROR);

   if (data)
     {
        Eina_Error *expected = data;
        Eina_Error error;

        eina_value_error_get(&v, &error);

        fail_if(*expected != error);
     }

   ecore_main_loop_quit();

   return v;
}

EFL_START_TEST(property_set)
{
   // Output argument returns error
   Eina_Future *future;
   Eina_Value dummy = EINA_VALUE_EMPTY;

   future = efl_model_property_set(method, ARGUMENT_RESULT, &dummy);
   eina_future_then(future, _expected_error, NULL, NULL);
}
EFL_END_TEST

static void
_test_method_children_count(Eo *efl_model)
{
   check_efl_model_children_count_eq(efl_model, 0);
}

EFL_START_TEST(children_count)
{
   _test_method_children_count(method);
}
EFL_END_TEST

EFL_START_TEST(children_slice_get)
{
   Eina_Future *future;

   future = efl_model_children_slice_get(method, 1, 1);
   eina_future_then(future, _expected_error, &EFL_MODEL_ERROR_NOT_SUPPORTED, NULL);

   ecore_main_loop_begin();
}
EFL_END_TEST

EFL_START_TEST(child_add)
{
   Eo *child;
   child = efl_model_child_add(method);
   ck_assert_ptr_eq(NULL, child);
}
EFL_END_TEST

EFL_START_TEST(child_del)
{
   // efl_model_child_del always returns ERROR
   Eo *child = NULL;
   efl_model_child_del(method, child);
   //ck_assert_int_eq(EFL_MODEL_LOAD_STATUS_ERROR, status);
}
EFL_END_TEST

EFL_START_TEST(call)
{
   Eina_Value *result;
   Eina_Value member = EINA_VALUE_EMPTY;
   int sum = 0;

   check_efl_model_property_int_set(method, ARGUMENT_A, 12345678);
   check_efl_model_property_int_set(method, ARGUMENT_B, 87654321);

   /* The future is the whole outcome channel */
   result = efl_model_future_then(eldbus_method_model_call(method));
   ck_assert_ptr_ne(NULL, result);
   ck_assert_ptr_eq(EINA_VALUE_TYPE_ARRAY, eina_value_type_get(result));
   ck_assert_int_eq(1, eina_value_array_count(result));

   /* the output arguments, in the order the interface declares them */
   ck_assert(eina_value_array_get(result, 0, &member));
   ck_assert(eina_value_get(&member, &sum));
   ck_assert_int_eq(99999999, sum);
   eina_value_flush(&member);
   eina_value_free(result);

   /* and readable as properties too, which is what a bound view sees */
   check_efl_model_property_int_eq(method, ARGUMENT_RESULT, 99999999);
}
EFL_END_TEST

/* A call that fails resolves to an error named after the D-Bus one, so a
   caller can tell a failed call from a slow one. */
EFL_START_TEST(call_error)
{
   Eo *failing;
   Eina_Error err;

   /* Registered here so the test knows the number the name maps to; the
      library finds this same one rather than registering a second. */
   err = eina_error_find(FAKE_SERVER_FAIL_ERROR_NAME);
   if (!err) err = eina_error_msg_register(FAKE_SERVER_FAIL_ERROR_NAME);

   failing = eldbus_method_model_from_proxy_get(fake_server_proxy,
                                                FAKE_SERVER_FAIL_METHOD_NAME);
   ck_assert_ptr_ne(NULL, failing);

   check_efl_model_future_error(eldbus_method_model_call(failing), &err);
   ck_assert_int_ne(0, err);

   /* The error is named after the one the peer sent, not flattened to a
      generic failure: telling ServiceUnknown from AccessDenied is the whole
      reason a caller looks. */
   ck_assert_str_eq(FAKE_SERVER_FAIL_ERROR_NAME, eina_error_msg_get(err));
}
EFL_END_TEST

/* One output argument, the sum, out of a resolved call; frees the value. */
static int
_sum_of(Eina_Value *result)
{
   Eina_Value member = EINA_VALUE_EMPTY;
   int sum = -1;

   ck_assert_ptr_ne(NULL, result);
   ck_assert_int_eq(1, eina_value_array_count(result));
   ck_assert(eina_value_array_get(result, 0, &member));
   ck_assert(eina_value_get(&member, &sum));
   eina_value_flush(&member);
   eina_value_free(result);
   return sum;
}

/* A future that was cancelled leaves nothing behind for the next call to
 * trip over: the next call gets its own answer. */
EFL_START_TEST(call_cancelled_then_called)
{
   Eina_Future *future;

   check_efl_model_property_int_set(method, ARGUMENT_A, 1);
   check_efl_model_property_int_set(method, ARGUMENT_B, 2);
   future = eldbus_method_model_call(method);
   eina_future_cancel(future);

   check_efl_model_property_int_set(method, ARGUMENT_A, 10);
   check_efl_model_property_int_set(method, ARGUMENT_B, 20);
   ck_assert_int_eq(30, _sum_of(efl_model_future_then(eldbus_method_model_call(method))));
}
EFL_END_TEST

/* A call made while another is still waiting is answered by its own reply,
 * not by the one that happens to arrive first. */
EFL_START_TEST(call_overlapping)
{
   Eina_Future *first;

   check_efl_model_property_int_set(method, ARGUMENT_A, 1);
   check_efl_model_property_int_set(method, ARGUMENT_B, 2);
   first = eldbus_method_model_call(method);
   ck_assert_ptr_ne(NULL, first);

   check_efl_model_property_int_set(method, ARGUMENT_A, 10);
   check_efl_model_property_int_set(method, ARGUMENT_B, 20);
   ck_assert_int_eq(30, _sum_of(efl_model_future_then(eldbus_method_model_call(method))));
}
EFL_END_TEST

/* A peer may spell an argument with a dot in it, and the models keep those
 * names for themselves: the properties fall back to their position, as they
 * do for an argument with no name. */
EFL_START_TEST(reserved_argument_names)
{
   Eo *reserved;
   Eina_Iterator *properties;
   const char *prop;
   const char *expected[] = { "arg0", "arg1", "arg2" };
   Eina_Bool seen[3] = { EINA_FALSE, EINA_FALSE, EINA_FALSE };
   unsigned int i, count = 0;

   reserved = eldbus_method_model_from_proxy_get(fake_server_proxy,
                                                 FAKE_SERVER_RESERVED_METHOD_NAME);
   ck_assert_ptr_ne(NULL, reserved);

   /* In whatever order the properties are kept in: it is the set that counts. */
   properties = efl_model_properties_get(reserved);
   ck_assert_ptr_ne(NULL, properties);
   EINA_ITERATOR_FOREACH(properties, prop)
     {
        for (i = 0; i < 3; i++)
          {
             if (!strcmp(expected[i], prop)) seen[i] = EINA_TRUE;
          }
        count++;
     }
   eina_iterator_free(properties);
   ck_assert_int_eq(3, count);
   for (i = 0; i < 3; i++)
     {
        ck_assert_msg(seen[i], "no property called %s", expected[i]);
     }

   check_efl_model_property_int_set(reserved, "arg0", 20);
   check_efl_model_property_int_set(reserved, "arg1", 22);
   ck_assert_int_eq(42, _sum_of(efl_model_future_then(eldbus_method_model_call(reserved))));
   check_efl_model_property_int_eq(reserved, "arg2", 42);
}
EFL_END_TEST

static Eina_Value
_canceled_counted(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   unsigned int *done = data;
   Eina_Error err = 0;

   ck_assert_ptr_eq(EINA_VALUE_TYPE_ERROR, eina_value_type_get(&v));
   eina_value_error_get(&v, &err);
   ck_assert_int_eq(ECANCELED, err);

   (*done)++;
   if (*done == 2) ecore_main_loop_quit();

   return v;
}

/* Deleting the model while calls are still waiting rejects every one of them
 * with ECANCELED, rather than leaving them to wait for an answer nobody is
 * left to give. */
EFL_START_TEST(call_deleted_while_pending)
{
   Eina_Future *first, *second;
   unsigned int done = 0;

   check_efl_model_property_int_set(method, ARGUMENT_A, 1);
   check_efl_model_property_int_set(method, ARGUMENT_B, 2);
   first = eldbus_method_model_call(method);
   ck_assert_ptr_ne(NULL, first);
   eina_future_then(first, _canceled_counted, &done, NULL);

   check_efl_model_property_int_set(method, ARGUMENT_A, 10);
   check_efl_model_property_int_set(method, ARGUMENT_B, 20);
   second = eldbus_method_model_call(method);
   ck_assert_ptr_ne(NULL, second);
   eina_future_then(second, _canceled_counted, &done, NULL);

   efl_del(fake_server_object);
   fake_server_object = NULL;

   if (done < 2) ecore_main_loop_begin();
   ck_assert_uint_eq(2, done);
}
EFL_END_TEST

/* Every argument gets a name of its own, as they are keys of one table. An
 * input and an output may declare the same name, and a declared name may be
 * the positional spelling of another argument: only the first to declare a
 * name keeps it, and a declared "argN" is only a name like another. */
EFL_START_TEST(shadowed_argument_names)
{
   Eo *shadowed;
   Eina_Iterator *properties;
   const char *prop;
   const char *expected[] = { "a", "arg1", "arg2" };
   Eina_Bool seen[3] = { EINA_FALSE, EINA_FALSE, EINA_FALSE };
   unsigned int i, count = 0;

   shadowed = eldbus_method_model_from_proxy_get(fake_server_proxy,
                                                 FAKE_SERVER_SHADOWED_METHOD_NAME);
   ck_assert_ptr_ne(NULL, shadowed);

   properties = efl_model_properties_get(shadowed);
   ck_assert_ptr_ne(NULL, properties);
   EINA_ITERATOR_FOREACH(properties, prop)
     {
        for (i = 0; i < 3; i++)
          {
             if (!strcmp(expected[i], prop)) seen[i] = EINA_TRUE;
          }
        count++;
     }
   eina_iterator_free(properties);
   ck_assert_int_eq(3, count);
   for (i = 0; i < 3; i++)
     {
        ck_assert_msg(seen[i], "no property called %s", expected[i]);
     }

   check_efl_model_property_int_set(shadowed, "a", 20);
   check_efl_model_property_int_set(shadowed, "arg1", 22);
   ck_assert_int_eq(42, _sum_of(efl_model_future_then(eldbus_method_model_call(shadowed))));
   check_efl_model_property_int_eq(shadowed, "arg2", 42);
}
EFL_END_TEST

/* Two inputs then two outputs: the properties are arg2 and arg3, while the
 * reply carries the outputs alone, as its own arg0 and arg1. */
EFL_START_TEST(call_with_two_outputs)
{
   Eina_Value *result;
   Eina_Value member = EINA_VALUE_EMPTY;
   int quotient = -1, remainder = -1;

   check_efl_model_property_int_set(div_mod_method, "arg0", 17);
   check_efl_model_property_int_set(div_mod_method, "arg1", 5);

   result = efl_model_future_then(eldbus_method_model_call(div_mod_method));
   ck_assert_ptr_ne(NULL, result);
   ck_assert_int_eq(2, eina_value_array_count(result));

   ck_assert(eina_value_array_get(result, 0, &member));
   ck_assert(eina_value_get(&member, &quotient));
   eina_value_flush(&member);
   ck_assert(eina_value_array_get(result, 1, &member));
   ck_assert(eina_value_get(&member, &remainder));
   eina_value_flush(&member);
   eina_value_free(result);
   ck_assert_int_eq(3, quotient);
   ck_assert_int_eq(2, remainder);

   check_efl_model_property_int_eq(div_mod_method, "arg2", 3);
   check_efl_model_property_int_eq(div_mod_method, "arg3", 2);
}
EFL_END_TEST

void eldbus_test_eldbus_method_model(TCase *tc)
{
   tcase_add_checked_fixture(tc, _setup, _teardown);
   tcase_add_test(tc, properties_get);
   tcase_add_test(tc, property_get);
   tcase_add_test(tc, property_set);
   tcase_add_test(tc, children_count);
   tcase_add_test(tc, children_slice_get);
   tcase_add_test(tc, child_add);
   tcase_add_test(tc, child_del);
   tcase_add_test(tc, call);
   tcase_add_test(tc, call_error);
   tcase_add_test(tc, call_cancelled_then_called);
   tcase_add_test(tc, call_overlapping);
   tcase_add_test(tc, reserved_argument_names);
   tcase_add_test(tc, shadowed_argument_names);
   tcase_add_test(tc, call_deleted_while_pending);
   tcase_add_test(tc, call_with_two_outputs);
}
