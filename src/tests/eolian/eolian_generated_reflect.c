#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <Eina.h>
#include <Eo.h>

#include "eolian_suite.h"

struct Generated_Reflect_Data
{
   char *text;
   Eina_Stringshare *shared_text;
};
typedef struct Generated_Reflect_Data Generated_Reflect_Data;

#define EOTEST_API
#define EOTEST_API_WEAK

#include "generated_reflect.eo.h"

static void
_generated_reflect_text_set(Eo *obj EINA_UNUSED, Generated_Reflect_Data *pd, const char *text)
{
   free(pd->text);
   pd->text = text ? strdup(text) : NULL;
}

static const char *
_generated_reflect_text_get(const Eo *obj EINA_UNUSED, Generated_Reflect_Data *pd)
{
   return pd->text;
}

static void
_generated_reflect_shared_text_set(Eo *obj EINA_UNUSED, Generated_Reflect_Data *pd,
                                   Eina_Stringshare *shared_text)
{
   eina_stringshare_del(pd->shared_text);
   pd->shared_text = eina_stringshare_ref(shared_text);
}

static Eina_Stringshare *
_generated_reflect_shared_text_get(const Eo *obj EINA_UNUSED, Generated_Reflect_Data *pd)
{
   return pd->shared_text;
}

static void
_generated_reflect_efl_object_destructor(Eo *obj, Generated_Reflect_Data *pd)
{
   free(pd->text);
   eina_stringshare_del(pd->shared_text);
   efl_destructor(efl_super(obj, GENERATED_REFLECT_CLASS));
}

#include "generated_reflect.eo.c"

static Eo *
_reflect_int_as_string(const char *property)
{
   Eo *obj;

   ck_assert_int_eq(efl_object_init(), 1);
   obj = efl_add_ref(GENERATED_REFLECT_CLASS, NULL);
   ck_assert_ptr_ne(obj, NULL);
   ck_assert_int_eq(efl_property_reflection_set(obj, property, eina_value_int_init(1337)), 0);
   return obj;
}

EFL_START_TEST(eolian_generated_reflect_string_converted)
{
   Eo *obj = _reflect_int_as_string("text");

   ck_assert_str_eq(generated_reflect_text_get(obj), "1337");

   efl_unref(obj);
   ck_assert_int_eq(efl_object_shutdown(), 0);
}
EFL_END_TEST

EFL_START_TEST(eolian_generated_reflect_stringshare_converted)
{
   Eo *obj = _reflect_int_as_string("shared_text");
   Eina_Stringshare *other;

   /* A share released too early is handed to the next one of its size. */
   other = eina_stringshare_add("7331");
   ck_assert_str_eq(generated_reflect_shared_text_get(obj), "1337");

   eina_stringshare_del(other);
   efl_unref(obj);
   ck_assert_int_eq(efl_object_shutdown(), 0);
}
EFL_END_TEST

void
eolian_generated_reflect_test(TCase *tc)
{
   tcase_add_test(tc, eolian_generated_reflect_string_converted);
   tcase_add_test(tc, eolian_generated_reflect_stringshare_converted);
}
