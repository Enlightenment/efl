#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <math.h>

#include <Efl_Core.h>

#include "ecore_internal.h"

/* A described order, and how to apply it.
 *
 * This is shared between the model that sorts from outside and any model that
 * sorts its own children, so that the two put the same list in the same
 * order: the comparison itself must not be able to disagree between them,
 * which is why it lives here and not in either.
 */

void
_efl_model_sort_keys_append(Eina_Array *keys, const char *property,
                            Eina_Bool descending, Eina_Bool natural)
{
   Efl_Model_Sort_Key *key;

   if (!keys || !property) return;

   key = calloc(1, sizeof (Efl_Model_Sort_Key));
   if (!key) return;

   key->property = eina_stringshare_add(property);
   key->descending = !!descending;
   key->natural = !!natural;

   eina_array_push(keys, key);
}

Eina_Array *
_efl_model_sort_keys_new(void)
{
   return eina_array_new(4);
}

/* A copy that can be changed or freed without touching the original, or NULL
 * for NULL. */
Eina_Array *
_efl_model_sort_keys_copy(const Eina_Array *keys)
{
   Eina_Array *copy;
   Efl_Model_Sort_Key *key;
   Eina_Array_Iterator it;
   unsigned int i;

   if (!keys) return NULL;

   copy = _efl_model_sort_keys_new();
   EINA_ARRAY_ITER_NEXT(keys, i, key, it)
     {
        _efl_model_sort_keys_append(copy, key->property, key->descending, key->natural);
     }

   return copy;
}

void
_efl_model_sort_keys_clear(Eina_Array *keys)
{
   Efl_Model_Sort_Key *key;

   if (!keys) return;
   while (eina_array_count(keys))
     {
        key = eina_array_pop(keys);
        eina_stringshare_del(key->property);
        free(key);
     }
}

void
_efl_model_sort_keys_free(Eina_Array *keys)
{
   if (!keys) return;
   _efl_model_sort_keys_clear(keys);
   eina_array_free(keys);
}

/* Whether a value is a number that is not one: it has no place in an order
 * that is made of "less", "greater" and "equal", and is compared as a value
 * that is not there is. */
static Eina_Bool
_value_is_nan(Eina_Value *value)
{
   const Eina_Value_Type *type = eina_value_type_get(value);
   double d = 0;
   float f = 0;

   if (type == EINA_VALUE_TYPE_DOUBLE) return eina_value_get(value, &d) && isnan(d);
   if (type == EINA_VALUE_TYPE_FLOAT) return eina_value_get(value, &f) && isnan(f);
   return EINA_FALSE;
}

/* Two values under one key.
 *
 * A value that is not there, or that is a NaN, compares equal to every other
 * value that is not there and after one that is, whichever way the key runs,
 * so a key a model knows nothing about leaves the order to the keys after it
 * rather than scrambling it, and what has no value is never in front of what
 * has one.
 *
 * Values of different types have no honest order, but they need one, and the
 * same one whichever way round they are asked: they go by the name of their
 * type. Text is one type here, whether it is a string or a stringshare. */
int
efl_model_sort_values_compare(const Efl_Model_Sort_Key *key,
                              Eina_Value *va, Eina_Value *vb)
{
   Eina_Bool ea = (!va || eina_value_type_get(va) == EINA_VALUE_TYPE_ERROR || _value_is_nan(va));
   Eina_Bool eb = (!vb || eina_value_type_get(vb) == EINA_VALUE_TYPE_ERROR || _value_is_nan(vb));
   const Eina_Value_Type *ta, *tb;
   Eina_Bool text;
   int r = 0;

   if (ea || eb)
     {
        if (ea && eb) return 0;
        return ea ? 1 : -1;
     }

   ta = eina_value_type_get(va);
   tb = eina_value_type_get(vb);

   text = ((ta == EINA_VALUE_TYPE_STRING) || (ta == EINA_VALUE_TYPE_STRINGSHARE)) &&
          ((tb == EINA_VALUE_TYPE_STRING) || (tb == EINA_VALUE_TYPE_STRINGSHARE));

   if (text)
     {
        const char *sa = NULL;
        const char *sb = NULL;

        eina_value_get(va, &sa);
        eina_value_get(vb, &sb);
        if (!sa) sa = "";
        if (!sb) sb = "";

        r = key->natural ? eina_str_natural_cmp(sa, sb) : strcmp(sa, sb);
     }
   else if (ta != tb)
     {
        r = strcmp(eina_value_type_name_get(ta), eina_value_type_name_get(tb));
     }
   else
     {
        r = eina_value_compare(va, vb);
     }

   return key->descending ? -r : r;
}

/* The values two children have for each of the keys, as they were read
 * once: one per key, NULL where the child has none. */
int
efl_model_sort_keys_compare_values(Eina_Array *keys, Eina_Value * const *a, Eina_Value * const *b)
{
   unsigned int i;

   if (!keys) return 0;

   for (i = 0; i < eina_array_count(keys); i++)
     {
        int r = efl_model_sort_values_compare(eina_array_data_get(keys, i), a[i], b[i]);

        if (r) return r;
     }

   return 0;
}
