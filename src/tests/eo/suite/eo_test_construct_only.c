#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>

#include <Eo.h>

#include "eo_suite.h"
#include "eo_error_msgs.h"

/* A class written the way eolian_gen writes one whose .eo has
 *    constructors { .value @construct_only; .reset @construct_only; }
 * with a finalize that configures itself, as the classes using it will. */

typedef struct
{
   int value;
   int resets;
   Eina_Bool finalize_set;
} Co_Data;

#define CO_CLASS co_class_get()
const Efl_Class *co_class_get(void);
#define CO_CHILD_CLASS co_child_class_get()
const Efl_Class *co_child_class_get(void);

static struct log_ctx ctx;

Eina_Bool co_value_set(Eo *obj, int value);
int co_value_get(const Eo *obj);
void co_reset(Eo *obj);
void co_free_set(Eo *obj, Eina_List *list);

EFL_FUNC_BODYV_CONSTRUCT_ONLY(co_value_set, Eina_Bool, EINA_FALSE, EFL_FUNC_CALL(value), int value);
EFL_FUNC_BODY_CONST(co_value_get, int, -1);
EFL_VOID_FUNC_BODY_CONSTRUCT_ONLY(co_reset);

static Eina_Bool fallback_called;

static void
_co_free_set_fallback(Eina_List *list)
{
   fallback_called = EINA_TRUE;
   eina_list_free(list);
}

EFL_VOID_FUNC_BODYV_CONSTRUCT_ONLY_FALLBACK(co_free_set, _co_free_set_fallback(list);, EFL_FUNC_CALL(list), Eina_List *list);

static Eina_Bool
_co_value_set(Eo *obj EINA_UNUSED, Co_Data *pd, int value)
{
   pd->value = value;
   return EINA_TRUE;
}

static int
_co_value_get(const Eo *obj EINA_UNUSED, Co_Data *pd)
{
   return pd->value;
}

static void
_co_reset(Eo *obj EINA_UNUSED, Co_Data *pd)
{
   pd->resets++;
}

static void
_co_free_set(Eo *obj EINA_UNUSED, Co_Data *pd EINA_UNUSED, Eina_List *list)
{
   eina_list_free(list);
}

static Eo *
_co_finalize(Eo *obj, Co_Data *pd)
{
   /* finalize runs before the object is flagged as finalized */
   if (!pd->value) pd->finalize_set = co_value_set(obj, 7);
   return efl_finalize(efl_super(obj, CO_CLASS));
}

static Eina_Bool
_co_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
         EFL_OBJECT_OP_FUNC(co_value_set, _co_value_set),
         EFL_OBJECT_OP_FUNC(co_value_get, _co_value_get),
         EFL_OBJECT_OP_FUNC(co_reset, _co_reset),
         EFL_OBJECT_OP_FUNC(co_free_set, _co_free_set),
         EFL_OBJECT_OP_FUNC(efl_finalize, _co_finalize),
   );

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description _co_class_desc = {
     EO_VERSION,
     "Construct_Only_Test",
     EFL_CLASS_TYPE_REGULAR,
     sizeof(Co_Data),
     _co_class_initializer,
     NULL,
     NULL
};

EFL_DEFINE_CLASS(co_class_get, &_co_class_desc, EFL_OBJECT_CLASS, NULL)

static Eo *
_co_add_with_value(Eo *obj, void *data)
{
   Eina_Bool *ok = data;
   *ok = co_value_set(obj, 42);
   co_reset(obj);
   return obj;
}

EFL_START_TEST(eo_test_construct_only_in_add)
{
   Eina_Bool ok = EINA_FALSE;
   Eo *obj = efl_add_ref(CO_CLASS, NULL, _co_add_with_value(efl_added, &ok));

   fail_if(!obj);
   fail_if(!ok);
   ck_assert_int_eq(co_value_get(obj), 42);
   /* the class own finalize left a value that was given alone */
   fail_if(((Co_Data *)efl_data_scope_get(obj, CO_CLASS))->finalize_set);
   ck_assert_int_eq(((Co_Data *)efl_data_scope_get(obj, CO_CLASS))->resets, 1);

   efl_unref(obj);
}
EFL_END_TEST

EFL_START_TEST(eo_test_construct_only_own_finalize)
{
   Eo *obj = efl_add_ref(CO_CLASS, NULL);

   fail_if(!obj);
   /* the setter was accepted from the finalize of the class itself */
   fail_if(!((Co_Data *)efl_data_scope_get(obj, CO_CLASS))->finalize_set);
   ck_assert_int_eq(co_value_get(obj), 7);

   efl_unref(obj);
}
EFL_END_TEST

EFL_START_TEST(eo_test_construct_only_after_finalize)
{
   Eo *obj = efl_add_ref(CO_CLASS, NULL);
   Eina_List *list;

   fail_if(!obj);
   fail_if(!efl_finalized_get(obj));
   eina_log_print_cb_set(eo_test_print_cb, &ctx);

   /* refused: logged, nothing changed, the default is returned */
   TEST_EO_ERROR("_efl_object_call_construct_only_check", NULL);
   fail_if(co_value_set(obj, 99));
   fail_unless(ctx.did);
   ck_assert_int_eq(co_value_get(obj), 7);

   TEST_EO_ERROR("_efl_object_call_construct_only_check", NULL);
   co_reset(obj);
   fail_unless(ctx.did);
   ck_assert_int_eq(((Co_Data *)efl_data_scope_get(obj, CO_CLASS))->resets, 0);

   /* the fallback still releases what the call would have owned */
   fallback_called = EINA_FALSE;
   list = eina_list_append(NULL, "a");
   TEST_EO_ERROR("_efl_object_call_construct_only_check", NULL);
   co_free_set(obj, list);
   fail_unless(ctx.did);
   fail_unless(fallback_called);

   /* a getter is never refused */
   ck_assert_int_eq(co_value_get(obj), 7);

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   efl_unref(obj);
}
EFL_END_TEST

/* A subclass that chains up to the construct-only setter of its parent: the
 * guard must not eat the efl_super() state of the call. */
static int _child_depth;

static Eina_Bool
_co_child_value_set(Eo *obj, void *pd EINA_UNUSED, int value)
{
   _child_depth++;
   ck_assert_int_lt(_child_depth, 4);
   return co_value_set(efl_super(obj, CO_CHILD_CLASS), value + 1);
}

static Eina_Bool
_co_child_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
         EFL_OBJECT_OP_FUNC(co_value_set, _co_child_value_set),
   );

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description _co_child_class_desc = {
     EO_VERSION,
     "Construct_Only_Test_Child",
     EFL_CLASS_TYPE_REGULAR,
     0,
     _co_child_class_initializer,
     NULL,
     NULL
};

EFL_DEFINE_CLASS(co_child_class_get, &_co_child_class_desc, CO_CLASS, NULL)

static Eo *
_co_child_add(Eo *obj, void *data)
{
   Eina_Bool *ok = data;
   *ok = co_value_set(obj, 10);
   return obj;
}

EFL_START_TEST(eo_test_construct_only_super)
{
   Eina_Bool ok = EINA_FALSE;
   Eo *obj;

   _child_depth = 0;
   obj = efl_add_ref(CO_CHILD_CLASS, NULL, _co_child_add(efl_added, &ok));
   fail_if(!obj);
   fail_if(!ok);
   /* during construction the override ran once and reached the base */
   ck_assert_int_eq(_child_depth, 1);
   ck_assert_int_eq(co_value_get(obj), 11);

   /* after finalize the override is refused once, before it runs */
   eina_log_print_cb_set(eo_test_print_cb, &ctx);
   TEST_EO_ERROR("_efl_object_call_construct_only_check", NULL);
   fail_if(co_value_set(obj, 50));
   fail_unless(ctx.did);
   ck_assert_int_eq(_child_depth, 1);
   ck_assert_int_eq(co_value_get(obj), 11);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   efl_unref(obj);
}
EFL_END_TEST

static int _null_logs;

static void
_null_print_cb(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level, const char *file EINA_UNUSED, const char *fnc EINA_UNUSED, int line EINA_UNUSED, const char *fmt EINA_UNUSED, void *data EINA_UNUSED, va_list args EINA_UNUSED)
{
   if (level <= EINA_LOG_LEVEL_WARN) _null_logs++;
}

EFL_START_TEST(eo_test_construct_only_null)
{
   eina_log_print_cb_set(_null_print_cb, NULL);

   /* one message from the failed resolve, none from the guard, no crash */
   _null_logs = 0;
   fail_if(co_value_set(NULL, 1));
   ck_assert_int_le(_null_logs, 1);
   _null_logs = 0;
   co_reset(NULL);
   ck_assert_int_le(_null_logs, 1);

   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
}
EFL_END_TEST

void eo_test_construct_only(TCase *tc)
{
   tcase_add_test(tc, eo_test_construct_only_in_add);
   tcase_add_test(tc, eo_test_construct_only_own_finalize);
   tcase_add_test(tc, eo_test_construct_only_after_finalize);
   tcase_add_test(tc, eo_test_construct_only_super);
   tcase_add_test(tc, eo_test_construct_only_null);
}
