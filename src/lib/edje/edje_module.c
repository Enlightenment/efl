#include "edje_private.h"
#include <buildsystem.h>

Eina_Hash *_registered_modules = NULL;
Eina_List *_modules_paths = NULL;

Eina_List *_modules_found = NULL;

#if _WIN32
# define EDJE_MODULE_NAME "module.dll"
#else
# define EDJE_MODULE_NAME "module.so"
#endif

static Eina_Module *
_edje_module_register(const char *module, const char *file)
{
   Eina_Module *em;

   em = eina_module_new(file);
   if (!em) return NULL;

   if (eina_module_load(em) && eina_hash_add(_registered_modules, module, em))
     return em;

   eina_module_free(em);
   return NULL;
}

static Eina_Bool
_edje_module_in_tree_path_get(char *path, size_t maxlen, const char *module)
{
#if defined(NEED_RUN_IN_TREE) && !defined(EFL_STATIC)
#if defined(HAVE_GETUID) && defined(HAVE_GETEUID)
   if (getuid() != geteuid()) return EINA_FALSE;
#endif
   return bs_edje_external_get(path, maxlen, module);
#else
   (void)path;
   (void)maxlen;
   (void)module;
   return EINA_FALSE;
#endif
}

EAPI Eina_Bool
edje_module_load(const char *module)
{
   if (_edje_module_handle_load(module)) return EINA_TRUE;
   return EINA_FALSE;
}

Eina_Module *
_edje_module_handle_load(const char *module)
{
   char in_tree[PATH_MAX];
   const char *path;
   Eina_List *l;
   Eina_Module *em = NULL;

   EINA_SAFETY_ON_NULL_RETURN_VAL(module, NULL);

   em = (Eina_Module *)eina_hash_find(_registered_modules, module);
   if (em) return em;

   /* the installed one is made for the installed EFL */
   if (_edje_module_in_tree_path_get(in_tree, sizeof(in_tree), module))
     return _edje_module_register(module, in_tree);

   EINA_LIST_FOREACH(_modules_paths, l, path)
     {
        char tmp[PATH_MAX];

        snprintf(tmp, sizeof(tmp), "%s/%s/%s/%s",
                 path, module, MODULE_ARCH, EDJE_MODULE_NAME);

        em = _edje_module_register(module, tmp);
        if (em) return em;
     }

   return NULL;
}

static void
module_free(void *mod)
{
   eina_module_free(mod);
}

void
_edje_module_init(void)
{
#ifndef EFL_STATIC
   char *paths[2] = { NULL, NULL };
   unsigned int i;
   unsigned int j;
#endif

   _registered_modules = eina_hash_string_small_new(module_free);

   /* No edje module is linked into a full-static EFL, and none is looked
    * for on the disk: loading one fails. */
#ifndef EFL_STATIC
   /* 1. libedje.so/../edje/modules/ */
   paths[0] = eina_module_symbol_path_get(_edje_module_init, "/edje/modules");
   /* 2. PREFIX/edje/modules/ */
   paths[1] = strdup(PACKAGE_LIB_DIR "/edje/modules");

   for (j = 0; j < ((sizeof (paths) / sizeof (char *)) - 1); ++j)
     for (i = j + 1; i < sizeof (paths) / sizeof (char *); ++i)
       if (paths[i] && paths[j] && !strcmp(paths[i], paths[j]))
         {
            free(paths[i]);
            paths[i] = NULL;
         }

   for (i = 0; i < sizeof (paths) / sizeof (char *); ++i)
     if (paths[i])
       _modules_paths = eina_list_append(_modules_paths, paths[i]);
#endif
}

void
_edje_module_shutdown(void)
{
   char *path;

   if (_registered_modules)
     {
        eina_hash_free(_registered_modules);
        _registered_modules = NULL;
     }

   EINA_LIST_FREE(_modules_paths, path)
     free(path);

   EINA_LIST_FREE(_modules_found, path)
     eina_stringshare_del(path);
}

EAPI const Eina_List *
edje_available_modules_get(void)
{
   static const char *const efl_modules[] = { "elm", "emotion" };
   char in_tree[PATH_MAX];
   unsigned int i;
   Eina_File_Direct_Info *info;
   Eina_Iterator *it;
   Eina_List *l;
   const char *path;
   Eina_Strbuf *buf;
   Eina_List *result = NULL;

   /* FIXME: Stat each possible dir and check if they did change, before starting a huge round of readdir/stat */
   if (_modules_found)
     {
        EINA_LIST_FREE(_modules_found, path)
          eina_stringshare_del(path);
     }

   for (i = 0; i < EINA_C_ARRAY_LENGTH(efl_modules); i++)
     {
        if (_edje_module_in_tree_path_get(in_tree, sizeof(in_tree), efl_modules[i]) &&
            ecore_file_exists(in_tree))
          result = eina_list_append(result, eina_stringshare_add(efl_modules[i]));
     }

   buf = eina_strbuf_new();
   EINA_LIST_FOREACH(_modules_paths, l, path)
     {
        it = eina_file_direct_ls(path);

        EINA_ITERATOR_FOREACH(it, info)
          {
             if (_edje_module_in_tree_path_get(in_tree, sizeof(in_tree),
                                               info->path + info->name_start))
               continue;

             eina_strbuf_append_printf(buf, "%s/%s/" EDJE_MODULE_NAME, info->path, MODULE_ARCH);

             if (ecore_file_exists(eina_strbuf_string_get(buf)))
               result = eina_list_append(result, eina_stringshare_add(info->path + info->name_start));
             eina_strbuf_reset(buf);
          }

        eina_iterator_free(it);
     }
   eina_strbuf_free(buf);

   _modules_found = result;

   return result;
}
