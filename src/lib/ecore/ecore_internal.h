// Internal header are to be used only inside efl itself.
#ifndef _ECORE_INTERNAL_H
#define _ECORE_INTERNAL_H

#ifdef EAPI
# undef EAPI
#endif

#ifdef _WIN32
# ifdef EFL_BUILD
#  ifdef DLL_EXPORT
#   define EAPI __declspec(dllexport)
#  else
#   define EAPI
#  endif
# else
#  define EAPI __declspec(dllimport)
# endif
#else
# ifdef __GNUC__
#  if __GNUC__ >= 4
#   define EAPI __attribute__ ((visibility("default")))
#  else
#   define EAPI
#  endif
# else
#  define EAPI
# endif
#endif

EAPI void ecore_loop_arguments_send(int argc, const char **argv);

/* The exit code of an Efl.Thread that the parent of a fork started, in the
 * child after ecore_fork_reset(): it did not finish there, and must not look
 * like a success. */
#define EFL_THREAD_EXIT_CODE_FORKED 255

/**
 * ecore_fork_reset_callback_add(), for a callback to run before the ones
 * already added, whatever the order of the libraries is: eldbus uses it to
 * deal with the inherited connections before the services that hold them.
 *
 * @internal
 */
EAPI Eina_Bool ecore_fork_reset_callback_prepend(Ecore_Cb func, const void *data);

EAPI Eina_Bool efl_loop_message_process(Eo *obj);

static inline Eina_Value
efl_model_list_value_get(Eina_List *childrens,
                         unsigned int start,
                         unsigned int count)
{
   Eina_Value v = EINA_VALUE_EMPTY;
   Eina_List *l;
   Eo *child;

   if (eina_list_count(childrens) < start + count)
     return eina_value_error_init(EFL_MODEL_ERROR_INCORRECT_VALUE);

   eina_value_array_setup(&v, EINA_VALUE_TYPE_OBJECT, 4);

   childrens = eina_list_nth_list(childrens, start);

   EINA_LIST_FOREACH(childrens, l, child)
     {
        if (count == 0)
          break;
        count--;

        eina_value_array_append(&v, child);
     }

   return v;
}

#define EFL_COMPOSITE_MODEL_CHILD_INDEX "child.index"

#define EFL_COMPOSITE_MODEL_PROPERTIES(name, dyn, sta, ...) \
  EFL_COMPOSITE_MODEL_PROPERTIES_SUPER(name, NULL, NULL, (dyn), sta, ##__VA_ARGS__)

#define EFL_COMPOSITE_MODEL_PROPERTIES_SUPER(name, obj, klass, dyn, ...)       \
  Eina_Iterator *name;                                                         \
  do                                                                           \
    {                                                                          \
       static const char *static_props__[] = {                                 \
         __VA_ARGS__                                                           \
       };                                                                      \
       name = _efl_composite_model_properties_mix(                             \
         ((obj) ? efl_model_properties_get(efl_super((obj), (klass))) : NULL), \
         (dyn),                                                                \
         EINA_C_ARRAY_ITERATOR_NEW(static_props__));                           \
    }                                                                          \
  while (0)


static inline Eina_Iterator *
_efl_composite_model_properties_mix(Eina_Iterator *super, Eina_Iterator *dyn, Eina_Iterator *sta)
{
   Eina_Iterator *its[3];
   int i = 0;

   if (sta)   its[i++] = sta;
   if (dyn)   its[i++] = dyn;
   if (super) its[i++] = super;

   switch (i)
     {
      case 1: return its[0];
      case 2: return eina_multi_iterator_new(its[0], its[1]);
      case 3: return eina_multi_iterator_new(its[0], its[1], its[2]);
      default: return NULL;
     };
}

#define EFL_COMPOSITE_LOOKUP_RETURN(Remember, Parent, View, Base)       \
  Efl_Model *Remember;                                                  \
  char buf[1024];                                                       \
                                                                        \
  snprintf(buf, sizeof (buf), Base"-%p", Parent);                       \
  Remember = efl_key_wref_get(View, buf);                               \
  /* One that was deleted while someone held it is not one to give out */ \
  if (Remember && efl_alive_get(Remember))                              \
    {                                                                   \
       efl_ref(Remember);                                               \
       return Remember;                                                 \
    }

#define EFL_COMPOSITE_REMEMBER_RETURN(Remember, View)  \
  efl_key_wref_set(View, buf, Remember);               \
  return Remember;


/* For a composite class that raises children,changed itself, with its own
 * indices: the composite under it stops raising the batches of the source, and
 * its count events too when `count` is set. */
void _efl_composite_model_announces_own(Eo *obj, Eina_Bool count);
/* For such a class that answers where the children are from its own order,
 * which it follows a batch of the source with after the composite has: it calls
 * _efl_composite_model_renumbered_tell() once it has, to have the children
 * the batch moved told where they are. */
void _efl_composite_model_renumbered_defer(Eo *obj);
void _efl_composite_model_renumbered_tell(Eo *obj);

/* The row shown at index, as the object it resolves a slice of one with. */
typedef Eina_Future *(*Efl_Composite_Model_Row_Get)(Eo *obj, unsigned int index);

/* A slice of the children as announced, for a model that has changed them
 * since, from a listener of the batch being raised: `pending` are the steps
 * not raised yet. A row that is gone by now is answered as one that left. */
Eina_Future *_efl_composite_model_announced_slice(Eo *obj, Eina_Inarray *pending,
                                                  unsigned int start, unsigned int count,
                                                  Efl_Composite_Model_Row_Get row);

static inline Efl_Model *
_efl_composite_lookup(const Efl_Class *self, Eo *parent, Efl_Model *view, unsigned int index)
{
   EFL_COMPOSITE_LOOKUP_RETURN(remember, parent, view, "_efl.composite_model");

   remember = efl_add_ref(self, parent,
                          efl_ui_view_model_set(efl_added, view),
                          efl_composite_model_index_set(efl_added, index),
                          efl_loop_model_volatile_make(efl_added));
   if (!remember) return NULL;

   EFL_COMPOSITE_REMEMBER_RETURN(remember, view);
}

/* Result from eina_future_all_* is an EINA_VALUE_TYPE_ARRAY that contain Eina_Value of
   Eo Model. It is expected that children slice get return an EINA_VALUE_TYPE_ARRAY that
   contain Eo Model directly.
*/
static inline Eina_Value
_efl_future_all_repack(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eina_Value created = EINA_VALUE_EMPTY;
   Eina_Value r = EINA_VALUE_EMPTY;

   eina_value_array_setup(&r, EINA_VALUE_TYPE_OBJECT, 4);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, created)
     {
        Eo *target = NULL;

        if (eina_value_type_get(&created) != EINA_VALUE_TYPE_OBJECT)
          goto on_error;

        target = eina_value_object_get(&created);
        if (!target) goto on_error;

        eina_value_array_append(&r, target);
        // Reading a value out of an array of values copies it, and the copy
        // holds a reference of its own on the object.
        eina_value_flush(&created);
     }

   return r;

 on_error:
   eina_value_flush(&created);
   eina_value_flush(&r);
   return eina_value_error_init(EFL_MODEL_ERROR_UNKNOWN);
}

/* One step of a described order: which property, which way round, and whether
 * text is compared the way a reader would read it. Shared so that a model
 * sorting its own children and Efl.Sorted_Model sorting them from outside
 * cannot put the same list in two different orders. */
typedef struct _Efl_Model_Sort_Key Efl_Model_Sort_Key;
struct _Efl_Model_Sort_Key
{
   Eina_Stringshare *property;
   Eina_Bool         descending : 1;
   Eina_Bool         natural : 1;
};

/* The first five are exported for the models of other EFL libraries that sort
 * their own children, Efl.Io.Model in Eio first of all. They carry a leading
 * underscore as _efl_model_properties_changed_internal() does: efl_model_* is
 * the namespace of the Efl.Model class and what Eolian generates in it. The
 * comparisons stay inside Ecore. */
EAPI Eina_Array *_efl_model_sort_keys_new(void);
EAPI void _efl_model_sort_keys_append(Eina_Array *keys, const char *property,
                                      Eina_Bool descending, Eina_Bool natural);
EAPI Eina_Array *_efl_model_sort_keys_copy(const Eina_Array *keys);
EAPI void _efl_model_sort_keys_clear(Eina_Array *keys);
EAPI void _efl_model_sort_keys_free(Eina_Array *keys);
int efl_model_sort_keys_compare_values(Eina_Array *keys, Eina_Value * const *a,
                                       Eina_Value * const *b);
int efl_model_sort_values_compare(const Efl_Model_Sort_Key *key,
                                  Eina_Value *va, Eina_Value *vb);

#undef EAPI
#define EAPI

#endif
