#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifdef _WIN32
# include <evil_private.h> /* setenv unsetenv */
#endif
#if defined(__GLIBC__) && defined(__GLIBC_PREREQ)
# if __GLIBC_PREREQ(2, 33)
#  include <malloc.h>
#  define HAVE_MALLINFO2
# endif
#endif
#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include "efl_app_suite.h"
#include "../efl_check.h"

EFL_START_TEST(efl_core_env_test_set_get)
{
   Efl_Core_Env *env = efl_add_ref(EFL_CORE_ENV_CLASS, NULL);

   efl_core_env_set(env, "FOO", "bar");
   efl_core_env_set(env, "going", "home");
   efl_core_env_set(env, "Merry", "christmas");

   ck_assert_str_eq(efl_core_env_get(env, "FOO"), "bar");
   ck_assert_str_eq(efl_core_env_get(env, "going"), "home");
   ck_assert_str_eq(efl_core_env_get(env, "Merry"), "christmas");

   efl_core_env_unset(env, "Merry");

   ck_assert_str_eq(efl_core_env_get(env, "FOO"), "bar");
   ck_assert_str_eq(efl_core_env_get(env, "going"), "home");
   ck_assert_ptr_eq(efl_core_env_get(env, "Merry"), NULL);

   efl_unref(env);
}
EFL_END_TEST

EFL_START_TEST(efl_core_env_test_invalid_keys)
{
   Efl_Core_Env *env = efl_add_ref(EFL_CORE_ENV_CLASS, NULL);

#define CHECK(val) \
   efl_core_env_set(env, val, "TEST"); \
   ck_assert_ptr_eq(efl_core_env_get(env, val), NULL);

   CHECK("0foo");
   CHECK("foo bar");
   CHECK("foo!bar");

#undef CHECK


#define CHECK(val) \
   efl_core_env_set(env, val, "TEST"); \
   ck_assert_str_eq(efl_core_env_get(env, val), "TEST");

   CHECK("foo0");
   CHECK("foo_bar");

#undef CHECK

}
EFL_END_TEST

EFL_START_TEST(efl_core_env_test_clear)
{
   Efl_Core_Env *env = efl_add_ref(EFL_CORE_ENV_CLASS, NULL);

   efl_core_env_set(env, "FOO", "bar");
   efl_core_env_set(env, "going", "home");
   efl_core_env_set(env, "Merry", "christmas");

   efl_core_env_clear(env);

   ck_assert_ptr_eq(efl_core_env_get(env, "FOO"), NULL);
   ck_assert_ptr_eq(efl_core_env_get(env, "going"), NULL);
   ck_assert_ptr_eq(efl_core_env_get(env, "Merry"), NULL);

   efl_unref(env);
}
EFL_END_TEST

EFL_START_TEST(efl_core_env_test_fork)
{
   Efl_Core_Env *env_fork, *env = efl_add_ref(EFL_CORE_ENV_CLASS, NULL);

   efl_core_env_set(env, "FOO", "bar");
   efl_core_env_set(env, "going", "home");
   efl_core_env_set(env, "Merry", "christmas");

   env_fork = efl_duplicate(env);

   ck_assert_str_eq(efl_core_env_get(env_fork, "FOO"), "bar");
   ck_assert_str_eq(efl_core_env_get(env_fork, "going"), "home");
   ck_assert_str_eq(efl_core_env_get(env_fork, "Merry"), "christmas");

   efl_unref(env);
}
EFL_END_TEST

EFL_START_TEST(efl_core_env_test_process)
{
   Efl_Core_Env *env_fork, *env = efl_env_self();

   ck_assert(env);

   ck_assert_str_eq(efl_core_env_get(env, "PATH"), getenv("PATH"));
   env_fork = efl_duplicate(env);
   ck_assert_str_eq(efl_core_env_get(env_fork, "PATH"), getenv("PATH"));

   efl_unref(env);
}
EFL_END_TEST

EFL_START_TEST(efl_core_env_test_undepend_fork)
{
   Efl_Core_Env *env_fork, *env = efl_env_self();

   ck_assert(env);

   ck_assert_str_eq(efl_core_env_get(env, "PATH"), getenv("PATH"));
   env_fork = efl_duplicate(env);
   efl_core_env_set(env_fork, "PATH", "abc");
   ck_assert_str_eq(efl_core_env_get(env, "PATH"), getenv("PATH"));

   efl_unref(env);
   efl_unref(env_fork);
}
EFL_END_TEST

/* The system takes names that env_set() does not: a copy of the environment of
 * this process has them nevertheless, and they can be read and removed. */
EFL_START_TEST(efl_core_env_test_process_any_name)
{
   Efl_Core_Env *env = efl_env_self(), *copy;
   const char *name = "EFL_TEST(x86)";
   Eina_Bool logged_error = EINA_FALSE, found = EINA_FALSE;
   Eina_Iterator *it;
   const char *key;

   ck_assert_int_eq(setenv(name, "value", 1), 0);
   eina_log_print_cb_set(_efl_test_expect_error, &logged_error);
   ck_assert_str_eq(efl_core_env_get(env, name), "value");
   copy = efl_duplicate(env);
   ck_assert_str_eq(efl_core_env_get(copy, name), "value");
   it = efl_core_env_content_get(copy);
   EINA_ITERATOR_FOREACH(it, key)
     {
        if (!strcmp(key, name)) found = EINA_TRUE;
     }
   eina_iterator_free(it);
   ck_assert(found);

   efl_core_env_unset(copy, name);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert(!logged_error);
   ck_assert_ptr_null(efl_core_env_get(copy, name));
   ck_assert_str_eq(getenv(name), "value");

   unsetenv(name);
   ck_assert_ptr_null(efl_core_env_get(env, name));
   efl_unref(copy);
}
EFL_END_TEST

#ifdef _WIN32
/* Path and PATH are the same variable here. */
EFL_START_TEST(efl_core_env_test_names_ignore_case)
{
   Efl_Core_Env *env = efl_env_self(), *copy;
   Eina_Iterator *it;
   const char *key;
   int count = 0;

   setenv("Efl_Test_Case", "process", 1);
   ck_assert_str_eq(efl_core_env_get(env, "EFL_TEST_CASE"), "process");
   copy = efl_duplicate(env);
   efl_core_env_set(copy, "EFL_TEST_CASE", "changed");
   ck_assert_str_eq(efl_core_env_get(copy, "Efl_Test_Case"), "changed");
   it = efl_core_env_content_get(copy);
   EINA_ITERATOR_FOREACH(it, key)
     {
        if (!strcasecmp(key, "EFL_TEST_CASE")) count++;
     }
   eina_iterator_free(it);
   ck_assert_int_eq(count, 1);

   /* the same variable comes back with another case */
   unsetenv("Efl_Test_Case");
   setenv("EFL_TEST_CASE", "again", 1);
   ck_assert_str_eq(efl_core_env_get(env, "efl_test_case"), "again");
   unsetenv("EFL_TEST_CASE");
   ck_assert_ptr_null(efl_core_env_get(env, "Efl_Test_Case"));
   efl_unref(copy);
}
EFL_END_TEST
#endif

/* 200 environments of 16 variables of a kilobyte each, and a duplicate of each,
 * made and deleted. */
static void
_env_churn(void)
{
   char name[32], value[1024];
   int n, i;

   memset(value, 'v', sizeof(value) - 1);
   value[sizeof(value) - 1] = '\0';
   for (n = 0; n < 200; n++)
     {
        Efl_Core_Env *env = efl_add_ref(EFL_CORE_ENV_CLASS, NULL), *copy;

        for (i = 0; i < 16; i++)
          {
             snprintf(name, sizeof(name), "VAR_%d_%d", n, i);
             value[0] = 'a' + i;
             efl_core_env_set(env, name, value);
          }
        copy = efl_duplicate(env);
        snprintf(name, sizeof(name), "VAR_%d_3", n);
        ck_assert_int_eq(efl_core_env_get(copy, name)[0], 'd');
        efl_unref(env);
        efl_unref(copy);
     }
}

EFL_START_TEST(efl_core_env_test_destroyed_with_values)
{
#ifdef HAVE_MALLINFO2
   size_t before, after;

   /* A deleted environment gives its variables back. What a leak keeps shows in
    * the heap: 200 environments with 16 values of a kilobyte, twice over, are
    * megabytes, and the heap must not grow by a fraction of that. */
   _env_churn();
   before = mallinfo2().uordblks;
   _env_churn();
   after = mallinfo2().uordblks;
   ck_assert_msg(after < before + 256 * 1024, "the heap grew by %zu bytes", after - before);
#else
   _env_churn();
#endif
}
EFL_END_TEST

#ifdef HAVE_MALLINFO2
/* Variables that come and go behind the back of the process environment. */
static void
_proc_env_churn(Efl_Core_Env *env, int count)
{
   int i;

   for (i = 0; i < count; i++)
     {
        setenv("EFL_TEST_ENV_SYNC", "1", 1);
        ck_assert_str_eq(efl_core_env_get(env, "EFL_TEST_ENV_SYNC"), "1");
        unsetenv("EFL_TEST_ENV_SYNC");
        ck_assert_ptr_eq(efl_core_env_get(env, "EFL_TEST_ENV_SYNC"), NULL);
     }
}
#endif

EFL_START_TEST(efl_core_env_test_process_reads_free_all)
{
#ifdef HAVE_MALLINFO2
   Efl_Core_Env *env = efl_env_self();
   size_t before, after;

   /* first fills the caches and the free queue of eina */
   _proc_env_churn(env, 8000);
   before = mallinfo2().uordblks;
   _proc_env_churn(env, 2000);
   after = mallinfo2().uordblks;
   ck_assert_msg(after < before + 256 * 1024, "the heap grew by %zu bytes", after - before);
#endif
}
EFL_END_TEST

void efl_test_efl_env(TCase *tc)
{
   tcase_add_test(tc, efl_core_env_test_set_get);
   tcase_add_test(tc, efl_core_env_test_invalid_keys);
   tcase_add_test(tc, efl_core_env_test_clear);
   tcase_add_test(tc, efl_core_env_test_fork);
   tcase_add_test(tc, efl_core_env_test_process);
   tcase_add_test(tc, efl_core_env_test_undepend_fork);
   tcase_add_test(tc, efl_core_env_test_process_any_name);
#ifdef _WIN32
   tcase_add_test(tc, efl_core_env_test_names_ignore_case);
#endif
   tcase_add_test(tc, efl_core_env_test_destroyed_with_values);
   tcase_add_test(tc, efl_core_env_test_process_reads_free_all);
}
