#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Ecore.h>
#include <ctype.h>

#include "ecore_private.h"

#define MY_CLASS EFL_CORE_ENV_CLASS

typedef struct {
   Eina_Hash *env;
} Efl_Core_Env_Data;

static inline Eina_Bool
str_valid(const char *var)
{
   return var && var[0] != '\0';
}

static inline Eina_Bool
key_valid(const char *key)
{
   if (!key || key[0] == '\0') return EINA_FALSE;

   if (isdigit(key[0])) return EINA_FALSE;

   for (int i = 0; key[i] != '\0'; ++i) {
     if (!isalnum(key[i]) && key[i] != '_') return EINA_FALSE;
   }

   return EINA_TRUE;
}

static inline Eina_Bool
_key_known(const Efl_Core_Env_Data *pd, const char *key)
{
   return str_valid(key) && eina_hash_find(pd->env, key);
}

static void
_value_set(Efl_Core_Env_Data *pd, const char *var, const char *value)
{
   if (str_valid(value))
     {
        Eina_Stringshare *share;
        share = eina_hash_set(pd->env, var, eina_stringshare_add(value));
        if (share) eina_stringshare_del(share);
     }
   else
     eina_hash_del(pd->env, var, NULL);
}

void
_efl_core_env_import(Efl_Core_Env *env, const char *var, const char *value)
{
   if (!str_valid(var)) return;
   _value_set(efl_data_scope_get(env, MY_CLASS), var, value);
}

EOLIAN static void
_efl_core_env_env_set(Eo *obj EINA_UNUSED, Efl_Core_Env_Data *pd, const char *var, const char *value)
{
   EINA_SAFETY_ON_FALSE_RETURN(key_valid(var));
   _value_set(pd, var, value);
}

EOLIAN static const char*
_efl_core_env_env_get(const Eo *obj EINA_UNUSED, Efl_Core_Env_Data *pd, const char *var)
{
   EINA_SAFETY_ON_FALSE_RETURN_VAL(_key_known(pd, var) || key_valid(var), NULL);

   return eina_hash_find(pd->env, var);
}

EOLIAN static void
_efl_core_env_unset(Eo *obj EINA_UNUSED, Efl_Core_Env_Data *pd, const char *var)
{
   EINA_SAFETY_ON_FALSE_RETURN(_key_known(pd, var) || key_valid(var));
   eina_hash_del_by_key(pd->env, var);
}

EOLIAN static void
_efl_core_env_clear(Eo *obj EINA_UNUSED, Efl_Core_Env_Data *pd)
{
   eina_hash_free_buckets(pd->env);
}

EOLIAN static Efl_Core_Env*
_efl_core_env_efl_duplicate_duplicate(const Eo *obj EINA_UNUSED, Efl_Core_Env_Data *pd)
{
   Efl_Core_Env *fork = efl_add_ref(MY_CLASS, NULL);
   Eina_Iterator *iter;
   Eina_Hash_Tuple *tuple;

   iter = eina_hash_iterator_tuple_new(pd->env);

   EINA_ITERATOR_FOREACH(iter, tuple)
     {
        _efl_core_env_import(fork, tuple->key, tuple->data);
     }

   eina_iterator_free(iter);
   return fork;
}

#ifdef _WIN32
/* The system ignores the case of the names, but keeps it. */
static unsigned int
_name_length(const char *name)
{
   return strlen(name) + 1;
}

static int
_name_cmp(const char *a, int a_length EINA_UNUSED, const char *b, int b_length EINA_UNUSED)
{
   return EFL_CORE_ENV_NAME_CMP(a, b);
}

static int
_name_hash(const char *name, int length EINA_UNUSED)
{
   unsigned int hash = 5381;

   for (; *name; name++) hash = (hash * 33) ^ (unsigned int)tolower((unsigned char)*name);
   return hash;
}
#endif

EOLIAN static Efl_Object*
_efl_core_env_efl_object_constructor(Eo *obj, Efl_Core_Env_Data *pd)
{
#ifdef _WIN32
   pd->env = eina_hash_new(EINA_KEY_LENGTH(_name_length), EINA_KEY_CMP(_name_cmp),
                           EINA_KEY_HASH(_name_hash), (Eina_Free_Cb)eina_stringshare_del, 5);
#else
   pd->env = eina_hash_string_superfast_new((Eina_Free_Cb)eina_stringshare_del);
#endif

   return efl_constructor(efl_super(obj, MY_CLASS));
}

EOLIAN static void
_efl_core_env_efl_object_destructor(Eo *obj, Efl_Core_Env_Data *pd)
{
   eina_hash_free(pd->env);
   pd->env = NULL;

   efl_destructor(efl_super(obj, MY_CLASS));
}

EOLIAN static Eina_Iterator*
_efl_core_env_content_get(const Eo *obj EINA_UNUSED, Efl_Core_Env_Data *pd)
{
   Eina_Iterator *iter = eina_hash_iterator_key_new(pd->env);
   return iter;
}


#include "efl_core_env.eo.c"
