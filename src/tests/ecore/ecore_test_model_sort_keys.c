#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Ecore.h>
#include <Efl_Core.h>

#include "ecore_internal.h"
#include "ecore_suite.h"

/* The list of keys a model that sorts its own children shares with
 * Efl.Sorted_Model. How values compare is covered by the Efl.Sorted_Model
 * tests of the efl suite. */

static Efl_Model_Sort_Key *
_key_get(Eina_Array *keys, unsigned int i)
{
   return eina_array_data_get(keys, i);
}

EFL_START_TEST(ecore_test_model_sort_keys_list)
{
   Eina_Array *keys = _efl_model_sort_keys_new();

   fail_if(!keys);
   ck_assert_uint_eq(eina_array_count(keys), 0);

   _efl_model_sort_keys_append(keys, "filename", EINA_TRUE, EINA_FALSE);
   _efl_model_sort_keys_append(keys, "size", EINA_FALSE, EINA_TRUE);
   ck_assert_uint_eq(eina_array_count(keys), 2);
   ck_assert_str_eq(_key_get(keys, 0)->property, "filename");
   ck_assert(_key_get(keys, 0)->descending);
   ck_assert(!_key_get(keys, 0)->natural);
   ck_assert_str_eq(_key_get(keys, 1)->property, "size");
   ck_assert(!_key_get(keys, 1)->descending);
   ck_assert(_key_get(keys, 1)->natural);

   /* Nothing to describe, or nowhere to say it. */
   _efl_model_sort_keys_append(keys, NULL, EINA_FALSE, EINA_FALSE);
   _efl_model_sort_keys_append(NULL, "filename", EINA_FALSE, EINA_FALSE);
   ck_assert_uint_eq(eina_array_count(keys), 2);

   /* Empty, and used again. */
   _efl_model_sort_keys_clear(keys);
   ck_assert_uint_eq(eina_array_count(keys), 0);
   _efl_model_sort_keys_append(keys, "mtime", EINA_FALSE, EINA_FALSE);
   ck_assert_uint_eq(eina_array_count(keys), 1);

   _efl_model_sort_keys_free(keys);

   /* None of them minds having no keys. */
   _efl_model_sort_keys_clear(NULL);
   _efl_model_sort_keys_free(NULL);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_model_sort_keys_copy)
{
   Eina_Array *keys = _efl_model_sort_keys_new();
   Eina_Array *copy;

   ck_assert_ptr_eq(_efl_model_sort_keys_copy(NULL), NULL);

   /* Of nothing described, which is not the same thing as of no keys. */
   copy = _efl_model_sort_keys_copy(keys);
   fail_if(!copy);
   ck_assert_uint_eq(eina_array_count(copy), 0);
   _efl_model_sort_keys_free(copy);

   _efl_model_sort_keys_append(keys, "filename", EINA_TRUE, EINA_TRUE);
   _efl_model_sort_keys_append(keys, "size", EINA_FALSE, EINA_FALSE);
   copy = _efl_model_sort_keys_copy(keys);
   fail_if(!copy);
   ck_assert_ptr_ne(copy, keys);
   ck_assert_uint_eq(eina_array_count(copy), 2);
   ck_assert_str_eq(_key_get(copy, 0)->property, "filename");
   ck_assert(_key_get(copy, 0)->descending);
   ck_assert(_key_get(copy, 0)->natural);
   ck_assert_str_eq(_key_get(copy, 1)->property, "size");
   ck_assert_ptr_ne(_key_get(copy, 0), _key_get(keys, 0));

   /* The copy goes on being what it was when the original is changed or
      freed: that is what lets a model keep a description and apply it
      later. */
   _efl_model_sort_keys_clear(keys);
   _efl_model_sort_keys_append(keys, "path", EINA_FALSE, EINA_FALSE);
   _efl_model_sort_keys_free(keys);
   ck_assert_uint_eq(eina_array_count(copy), 2);
   ck_assert_str_eq(_key_get(copy, 0)->property, "filename");

   _efl_model_sort_keys_free(copy);
}
EFL_END_TEST

void
ecore_test_model_sort_keys(TCase *tc)
{
   tcase_add_test(tc, ecore_test_model_sort_keys_list);
   tcase_add_test(tc, ecore_test_model_sort_keys_copy);
}
