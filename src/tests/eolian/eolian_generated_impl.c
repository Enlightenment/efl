#ifdef HAVE_CONFIG_H
#include "config.h"
#endif

#include <Efl_Core.h>

#include "eolian_suite.h"

#include "generated_impl.eo.h"

/* The class comes from generated_impl.c, built as eolian_gen wrote it. */
EFL_START_TEST(eolian_generated_impl_usable)
{
   Eo *obj;

   ck_assert_int_eq(efl_object_init(), 1);
   obj = efl_add_ref(GENERATED_IMPL_CLASS, NULL);
   ck_assert_ptr_ne(obj, NULL);
   ck_assert_str_eq(efl_class_name_get(obj), "Generated_Impl");
   generated_impl_touch(obj);

   efl_unref(obj);
   ck_assert_int_eq(efl_object_shutdown(), 0);
}
EFL_END_TEST

void
eolian_generated_impl_test(TCase *tc)
{
   tcase_add_test(tc, eolian_generated_impl_usable);
}
