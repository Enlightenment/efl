#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#define EFL_CORE_COMMAND_LINE_PROTECTED

#include <stdio.h>
#include <unistd.h>
#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include "efl_app_suite.h"
#include "../efl_check.h"

typedef struct {

} Efl_App_Test_CML_Data;

#include "efl_app_test_cml.eo.h"
#include "efl_app_test_cml.eo.c"

static Eina_Array*
_construct_array(void)
{
   Eina_Array *array = eina_array_new(16);

   eina_array_push(array, eina_stringshare_add("/bin/sh"));
   eina_array_push(array, eina_stringshare_add("-C"));
   eina_array_push(array, eina_stringshare_add("foo"));
   eina_array_push(array, eina_stringshare_add("--test"));
   eina_array_push(array, eina_stringshare_add("--option=done"));
   eina_array_push(array, eina_stringshare_add("--"));
   eina_array_push(array, eina_stringshare_add("asdf --test"));
   return array;
}

static const char*
_construct_string(void)
{
   return "/bin/sh -C foo --test --option=done -- \"asdf --test\"";
}

EFL_START_TEST(efl_core_cml_string)
{
   Efl_App_Test_CML *cml = efl_add_ref(EFL_APP_TEST_CML_CLASS, NULL);
   Eina_Array *content = _construct_array();
   Eina_Stringshare *str;
   Eina_Bool b;
   int i = 0;

   b = efl_core_command_line_command_string_set(cml, _construct_string());
   ck_assert_int_ne(b, 0);

   EINA_ACCESSOR_FOREACH(efl_core_command_line_command_access(cml), i, str)
     {
        ck_assert_str_eq(eina_array_data_get(content, i), str);
     }
   ck_assert_str_eq(efl_core_command_line_command_get(cml), _construct_string());
}
EFL_END_TEST

EFL_START_TEST(efl_core_cml_array)
{
   Efl_App_Test_CML *cml = efl_add_ref(EFL_APP_TEST_CML_CLASS, NULL);
   Eina_Array *content1 = _construct_array();
   Eina_Array *content2 = _construct_array();
   Eina_Stringshare *str;
   Eina_Bool b;
   int i = 0;

   b = efl_core_command_line_command_array_set(cml, content1);
   ck_assert_int_ne(b, 0);

   EINA_ACCESSOR_FOREACH(efl_core_command_line_command_access(cml), i, str)
     {
        ck_assert_str_eq(eina_array_data_get(content2, i), str);
     }
   ck_assert_str_eq(efl_core_command_line_command_get(cml), _construct_string());
}
EFL_END_TEST

/* The string is for a shell, which must not expand nor run any of it. */
EFL_START_TEST(efl_core_cml_array_escape)
{
   static const struct
   {
      const char *argument, *escaped;
   } cases[] = {
      { "plain", "plain" },
      { "", "\"\"" },
      { "it's", "\"it's\"" },
      { "a\"b", "\"a\\\"b\"" },
      { "a\\b", "a\\\\b" },
      { "$HOME", "\"\\$HOME\"" },
      { "`id`", "\"\\`id\\`\"" },
      { "*", "\"*\"" },
      { "?", "\"?\"" },
      { "~", "\"~\"" }
   };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(cases); i++)
     {
        Efl_App_Test_CML *cml = efl_add_ref(EFL_APP_TEST_CML_CLASS, NULL);
        Eina_Array *array = eina_array_new(1);

        eina_array_push(array, eina_stringshare_add(cases[i].argument));
        ck_assert(efl_core_command_line_command_array_set(cml, array));
        ck_assert_str_eq(efl_core_command_line_command_get(cml), cases[i].escaped);
        efl_unref(cml);
     }
}
EFL_END_TEST

void efl_test_efl_cml(TCase *tc)
{
   tcase_add_test(tc, efl_core_cml_string);
   tcase_add_test(tc, efl_core_cml_array);
   tcase_add_test(tc, efl_core_cml_array_escape);
}
