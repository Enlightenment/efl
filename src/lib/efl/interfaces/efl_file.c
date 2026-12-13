#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Efl.h>

typedef struct _Efl_File_Data Efl_File_Data;
struct _Efl_File_Data
{
   Eina_Stringshare *vpath; /* efl_file_set */
   Eina_Stringshare *key; /* efl_file_key_set */
   Eina_File *file; /* efl_file_mmap_set */
   Eina_Bool file_opened : 1; /* if `file` was opened implicitly from the name */
   Eina_Bool loaded : 1; /* whether the currently set file properties have been loaded */
   Eina_Bool no_io : 1; /* i/o will be avoided on file_set */
};

/* Maps f, but keeps name as the file name instead of the one of f. */
static Eina_Error
_efl_file_mmap_set_named(Eo *obj, Efl_File_Data *pd, const Eina_File *f, const char *name)
{
   Eina_Stringshare *keep = eina_stringshare_add(name);
   Eina_Error err;

   err = efl_file_mmap_set(obj, f);
   eina_stringshare_replace(&pd->vpath, keep);
   eina_stringshare_del(keep);
   return err;
}

/* Drops the mapping and keeps the name. The classes that override mmap_set
 * hear about it while the old file is still set. */
static void
_efl_file_mapping_drop(Eo *obj, Efl_File_Data *pd)
{
   _efl_file_mmap_set_named(obj, pd, NULL, pd->vpath);
   pd->loaded = EINA_FALSE;
}

EOLIAN static void
_efl_file_unload(Eo *obj, Efl_File_Data *pd)
{
   if (!pd->loaded) return;
   if (pd->file && pd->file_opened)
     _efl_file_mapping_drop(obj, pd);
   else
     pd->loaded = EINA_FALSE;
}

EOLIAN static Eina_Error
_efl_file_load(Eo *obj, Efl_File_Data *pd)
{
   Eina_Error ret = 0;

   if (pd->loaded) return 0;
   EINA_SAFETY_ON_NULL_RETURN_VAL(pd->vpath, ENOENT);
   errno = 0;
   if (!pd->file)
     {
        Eina_File *f;
        f = eina_file_open(pd->vpath, EINA_FALSE);
        if (!f) return errno ?: ENOENT;
        ret = _efl_file_mmap_set_named(obj, pd, f, pd->vpath);
        pd->file_opened = !ret;
        eina_file_close(f); // close matching open OK
     }
   pd->loaded = !ret;
   return ret;
}

EOLIAN static Eina_Error
_efl_file_mmap_set(Eo *obj EINA_UNUSED, Efl_File_Data *pd, const Eina_File *f)
{
   Eina_File *file = NULL;

   if (f && (f == pd->file)) return 0;
   if (f)
     {
        file = eina_file_dup(f);
        if (!file) return errno;
     }
   if (pd->file) eina_file_close(pd->file); // close matching open (dup above) OK
   pd->file = file;
   pd->file_opened = EINA_FALSE;
   pd->loaded = EINA_FALSE;
   eina_stringshare_replace(&pd->vpath, file ? eina_file_filename_get(file) : NULL);
   return 0;
}

EOLIAN static const Eina_File *
_efl_file_mmap_get(const Eo *obj EINA_UNUSED, Efl_File_Data *pd)
{
   return pd->file;
}

EOLIAN static Eina_Error
_efl_file_file_set(Eo *obj, Efl_File_Data *pd, const char *file)
{
   Eina_Stringshare *name;
   Eina_File *f;
   Eina_Error err;
   char *tmp;

   if (!file)
     {
        _efl_file_mapping_drop(obj, pd);
        eina_stringshare_replace(&pd->vpath, NULL);
        return 0;
     }

   tmp = eina_vpath_resolve(file);
   name = eina_stringshare_add(tmp ?: file);
   free(tmp);

   /* A name that is not a file (a URI) or that must not be probed is only
    * remembered, load() opens it. */
   if (pd->no_io || strstr(name, "://"))
     {
        _efl_file_mapping_drop(obj, pd);
        eina_stringshare_replace(&pd->vpath, name);
        eina_stringshare_del(name);
        return 0;
     }

   errno = 0;
   f = eina_file_open(name, EINA_FALSE);
   if (f)
     {
        Eina_Bool changed = (f != pd->file);

        err = _efl_file_mmap_set_named(obj, pd, f, name);
        if (changed) pd->file_opened = !err;
        eina_file_close(f); // close matching open OK
     }
   else if (pd->file && (!strcmp(eina_file_filename_get(pd->file), name)))
     {
        /* a virtual file mapped with mmap_set and set again by its name */
        err = 0;
     }
   else
     {
        err = errno ?: ENOENT;
        _efl_file_mapping_drop(obj, pd);
        eina_stringshare_replace(&pd->vpath, name);
     }
   eina_stringshare_del(name);
   return err;
}

EOLIAN static Eina_Stringshare *
_efl_file_file_get(const Eo *obj EINA_UNUSED, Efl_File_Data *pd)
{
   return pd->vpath;
}

EOLIAN static void
_efl_file_file_io_set(Eo *obj EINA_UNUSED, Efl_File_Data *pd, Eina_Bool enabled)
{
  pd->no_io = !!!enabled;
}

EOLIAN static Eina_Bool
_efl_file_file_io_get(const Eo *obj EINA_UNUSED, Efl_File_Data *pd)
{
  return !pd->no_io;
}

EOLIAN static void
_efl_file_key_set(Eo *obj EINA_UNUSED, Efl_File_Data *pd, const char *key)
{
   if (eina_stringshare_replace(&pd->key, key))
     pd->loaded = 0;
}

EOLIAN static Eina_Stringshare *
_efl_file_key_get(const Eo *obj EINA_UNUSED, Efl_File_Data *pd)
{
   return pd->key;
}

EOLIAN static Eina_Bool
_efl_file_loaded_get(const Eo *obj EINA_UNUSED, Efl_File_Data *pd)
{
   return pd->loaded;
}

EOLIAN static void
_efl_file_efl_object_destructor(Eo *obj, Efl_File_Data *pd)
{
   eina_stringshare_del(pd->vpath);
   eina_stringshare_del(pd->key);
   eina_file_close(pd->file); // close matching open (dup in _efl_file_mmap_set) OK
   pd->vpath = NULL;
   pd->key = NULL;
   pd->file = NULL;
   efl_destructor(efl_super(obj, EFL_FILE_MIXIN));
}

EOLIAN static Eo *
_efl_file_efl_object_finalize(Eo *obj, Efl_File_Data *pd)
{
   obj = efl_finalize(efl_super(obj, EFL_FILE_MIXIN));
   if (!obj) return NULL;
   if (pd->file || pd->vpath) efl_file_load(obj);
   return obj;
}

////////////////////////////////////////////////////////////////////////////

EAPI Eina_Bool
efl_file_simple_load(Eo *obj, const char *file, const char *key)
{
   Eina_Error err;

   EINA_SAFETY_ON_NULL_RETURN_VAL(obj, EINA_FALSE);
   efl_ref(obj);
   err = efl_file_set(obj, file);
   if (err && (err != ENOENT))
     EINA_LOG_ERR("File set to '%s' on '%s' failed.", file, efl_debug_name_get(obj));
   efl_file_key_set(obj, key);
   if (file)
     {
        /* load also after a failed set: the classes undo their state there */
        if (efl_file_load(obj) || err) goto fail;
        efl_unref(obj);
        return EINA_TRUE;
     }
   efl_file_unload(obj);
   efl_unref(obj);
   return EINA_TRUE;
fail:
   efl_unref(obj);
   return EINA_FALSE;
}

EAPI Eina_Bool
efl_file_simple_mmap_load(Eo *obj, const Eina_File *file, const char *key)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(obj, EINA_FALSE);
   efl_ref(obj);
   EINA_SAFETY_ON_TRUE_GOTO(efl_file_mmap_set(obj, file), fail);
   efl_file_key_set(obj, key);
   if (file)
     {
        if (efl_file_load(obj)) goto fail;
        efl_unref(obj);
        return EINA_TRUE;
     }
   efl_file_unload(obj);
   efl_unref(obj);
   return EINA_TRUE;
fail:
   efl_unref(obj);
   return EINA_FALSE;
}

EAPI void
efl_file_simple_get(const Eo *obj, const char **file, const char **key)
{
   efl_ref((Eo*)obj);
   if (file) *file = efl_file_get(obj);
   if (key) *key = efl_file_key_get(obj);
   efl_unref((Eo*)obj);
}

EAPI void
efl_file_simple_mmap_get(const Eo *obj, const Eina_File **file, const char **key)
{
   efl_ref((Eo*)obj);
   if (file) *file = efl_file_mmap_get(obj);
   if (key) *key = efl_file_key_get(obj);
   efl_unref((Eo*)obj);
}

#include "interfaces/efl_file.eo.c"
#include "interfaces/efl_file_save.eo.c"
