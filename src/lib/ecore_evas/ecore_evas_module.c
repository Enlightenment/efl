#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Eina.h>
#include "eina_private.h"

#include <Ecore.h>
#include "ecore_private.h"

#include "Ecore_Evas.h"
#include "ecore_evas_private.h"
#include <unistd.h>

#include "../../static_libs/buildsystem/buildsystem.h"

static Eina_Hash *_registered_engines = NULL;
#ifndef ECORE_EVAS_BUILTIN_MODULES
static Eina_List *_engines_paths = NULL;
#endif
static Eina_List *_engines_available = NULL;
static Eina_Module *_ecore_evas_vnc = NULL;

#ifdef _WIN32
# define ECORE_EVAS_ENGINE_NAME "module.dll"
#else
# define ECORE_EVAS_ENGINE_NAME "module.so"
#endif


#ifdef ECORE_EVAS_BUILTIN_MODULES
static Eina_Module *
_ecore_evas_builtin_module_load(const char *type, const char *name)
{
   Eina_Module *em = eina_module_builtin_new(type, name);

   if (!em) return NULL;
   if (!eina_module_load(em))
     {
        eina_module_free(em);
        return NULL;
     }
   return em;
}
#endif

#ifndef ECORE_EVAS_BUILTIN_MODULES
static Eina_Module *
_ecore_evas_vnc_server_module_try_load(const char *prefix,
                                       Eina_Bool use_prefix_only)
{
   Eina_Module *m;

   if (use_prefix_only)
     m = eina_module_new(prefix);
   else
     {
        char path[PATH_MAX];

        snprintf(path, sizeof(path), "%s/vnc_server/%s/%s", prefix,
                 MODULE_ARCH, ECORE_EVAS_ENGINE_NAME);
        m = eina_module_new(path);
     }

   if (!m)
     return NULL;
   if (!eina_module_load(m))
     {
        eina_module_free(m);
        _ecore_evas_vnc = NULL;
        return NULL;
     }

   return m;
}

#endif

Eina_Module *
_ecore_evas_vnc_server_module_load(void)
{
#ifndef ECORE_EVAS_BUILTIN_MODULES
   char *prefix;
   char buf[PATH_MAX];
#endif

   if (_ecore_evas_vnc)
     return _ecore_evas_vnc;

#ifdef ECORE_EVAS_BUILTIN_MODULES
   _ecore_evas_vnc = _ecore_evas_builtin_module_load("ecore_evas/vnc_server", "vnc_server");
   if (!_ecore_evas_vnc)
     ERR("Could not find a valid VNC module to load!");
   return _ecore_evas_vnc;
#else
   if (bs_mod_get(buf, sizeof(buf), "ecore_evas", "vnc_server"))
     {
#if defined(HAVE_GETUID) && defined(HAVE_GETEUID)
        if (getuid() == geteuid())
#endif
          {
             _ecore_evas_vnc = _ecore_evas_vnc_server_module_try_load(buf,
                                                                      EINA_TRUE);
             if (_ecore_evas_vnc)
               return _ecore_evas_vnc;
          }
     }

   prefix = eina_module_symbol_path_get(_ecore_evas_vnc_server_module_load,
                                        "/ecore_evas");
   _ecore_evas_vnc = _ecore_evas_vnc_server_module_try_load(prefix, EINA_FALSE);
   free(prefix);
   //Last try...
   if (!_ecore_evas_vnc)
     {
        _ecore_evas_vnc = _ecore_evas_vnc_server_module_try_load(PACKAGE_LIB_DIR"/ecore_evas",
                                                                 EINA_FALSE);
        if (!_ecore_evas_vnc)
          ERR("Could not find a valid VNC module to load!");
     }
   return _ecore_evas_vnc;
#endif
}

Eina_Module *
_ecore_evas_engine_load(const char *engine)
{
#ifndef ECORE_EVAS_BUILTIN_MODULES
   const char *path;
   Eina_List *l;
   char tmp[PATH_MAX] = "";
#endif
   Eina_Module *em = NULL;

   EINA_SAFETY_ON_NULL_RETURN_VAL(engine, NULL);

   em =  (Eina_Module *)eina_hash_find(_registered_engines, engine);
   if (em) return em;

#ifdef ECORE_EVAS_BUILTIN_MODULES
   em = _ecore_evas_builtin_module_load("ecore_evas/engines", engine);
   if (em)
     {
        if (eina_hash_add(_registered_engines, engine, em))
          return em;
        eina_module_free(em);
     }
#else
   if (bs_mod_get(tmp, sizeof(tmp), "ecore_evas/engines", engine))
     {
        em = eina_module_new(tmp);
        if (!em) return NULL;

        if (!eina_module_load(em))
          {
             eina_module_free(em);
             return NULL;
          }
        if (eina_hash_add(_registered_engines, engine, em))
          return em;
     }

   EINA_LIST_FOREACH(_engines_paths, l, path)
     {
        snprintf(tmp, sizeof(tmp), "%s/%s/%s/%s",
                 path, engine, MODULE_ARCH, ECORE_EVAS_ENGINE_NAME);

        em = eina_module_new(tmp);
        if (!em) continue;

        if (!eina_module_load(em))
          {
             eina_module_free(em);
             continue;
          }
        if (eina_hash_add(_registered_engines, engine, em))
          return em;
     }
#endif

   return NULL;
}

void
_ecore_evas_engine_init(void)
{
#ifndef ECORE_EVAS_BUILTIN_MODULES
   char *paths[2] = { NULL, NULL };
   unsigned int i;
   unsigned int j;
#endif

/* avoid freeing modules ever to avoid deferred cb symbol problems */
//   _registered_engines = eina_hash_string_small_new(EINA_FREE_CB(eina_module_free));
   if (!_registered_engines)
     _registered_engines = eina_hash_string_small_new(NULL);

#ifdef ECORE_EVAS_BUILTIN_MODULES
   /* every engine is linked in: one found on disk would be built against
    * another copy of the libraries */
   eina_module_builtin_register(_ecore_evas_builtin_modules);
#else
   /* 1. libecore_evas.so/../ecore_evas/engines/ */
   paths[0] = eina_module_symbol_path_get(_ecore_evas_engine_init, "/ecore_evas/engines");
#ifndef _WIN32
   /* 3. PREFIX/ecore_evas/engines/ */
   paths[1] = strdup(PACKAGE_LIB_DIR "/ecore_evas/engines");
#else
   paths[1] = eina_module_symbol_path_get(_ecore_evas_engine_init, "/../lib/ecore_evas/engines");
#endif

   for (j = 0; j < ((sizeof (paths) / sizeof (char*)) - 1); ++j)
     for (i = j + 1; i < sizeof (paths) / sizeof (char*); ++i)
       if (paths[i] && paths[j] && !strcmp(paths[i], paths[j]))
         {
            free(paths[i]);
            paths[i] = NULL;
         }

   for (i = 0; i < sizeof (paths) / sizeof (char*); ++i)
     if (paths[i])
       _engines_paths = eina_list_append(_engines_paths, paths[i]);
#endif
}

void
_ecore_evas_engine_shutdown(void)
{
   char *path;

/* don't free modules to avoid fn callback deferred symbol problems
   if (_registered_engines)
     {
       eina_hash_free(_registered_engines);
       _registered_engines = NULL;
     }
 */

#ifndef ECORE_EVAS_BUILTIN_MODULES
   EINA_LIST_FREE(_engines_paths, path)
     free(path);
#endif

   EINA_LIST_FREE(_engines_available, path)
     eina_stringshare_del(path);
}

/* name is the module directory, one module can provide several engines */
static Eina_List *
_ecore_evas_module_engines_add(Eina_List *result, const char *name)
{
#define ADDENG(x) result = eina_list_append(result, eina_stringshare_add(x))
   if (!strcmp(name, "fb"))
     {
#ifdef BUILD_ECORE_EVAS_FB
        ADDENG("fb");
#endif
     }
   else if (!strcmp(name, "x"))
     {
#ifdef BUILD_ECORE_EVAS_OPENGL_X11
        ADDENG("opengl_x11");
#endif
#ifdef BUILD_ECORE_EVAS_SOFTWARE_XLIB
        ADDENG("software_x11");
#endif
     }
   else if (!strcmp(name, "buffer"))
     {
#ifdef BUILD_ECORE_EVAS_BUFFER
        ADDENG("buffer");
#endif
     }
   else if (!strcmp(name, "cocoa"))
     {
#ifdef BUILD_ECORE_EVAS_OPENGL_COCOA
        ADDENG("opengl_cocoa");
#endif
     }
   else if (!strcmp(name, "sdl"))
     {
#ifdef BUILD_ECORE_EVAS_OPENGL_SDL
        ADDENG("opengl_sdl");
#endif
#ifdef BUILD_ECORE_EVAS_SOFTWARE_SDL
        ADDENG("sdl");
#endif
     }
   else if (!strcmp(name, "wayland"))
     {
#ifdef BUILD_ECORE_EVAS_WAYLAND_SHM
        ADDENG("wayland_shm");
#endif
#ifdef BUILD_ECORE_EVAS_WAYLAND_EGL
        ADDENG("wayland_egl");
#endif
     }
   else if (!strcmp(name, "win32"))
     {
#ifdef BUILD_ECORE_EVAS_SOFTWARE_GDI
        ADDENG("software_gdi");
#endif
#ifdef BUILD_ECORE_EVAS_DIRECT3D
        ADDENG("direct3d");
#endif
#ifdef BUILD_ECORE_EVAS_OPENGL_WIN32
        ADDENG("opengl_win32");
#endif
     }
   else if (!strcmp(name, "drm"))
     {
#ifdef BUILD_ECORE_EVAS_DRM
        ADDENG("drm");
#endif
#ifdef BUILD_ECORE_EVAS_GL_DRM
        ADDENG("gl_drm");
        ADDENG("gl_drm_offscreen");
#endif
     }

   return result;
}

const Eina_List *
_ecore_evas_available_engines_get(void)
{
   Eina_List *result = NULL;
#ifdef ECORE_EVAS_BUILTIN_MODULES
   Eina_Array *builtin_engines;
   Eina_Array_Iterator iterator;
   Eina_Module *em;
   unsigned int i;
#else
   Eina_File_Direct_Info *info;
   Eina_Iterator *it;
   Eina_List *l;
   Eina_Strbuf *buf;
   const char *path;
#endif

   if (_engines_available) return _engines_available;

#ifndef ECORE_EVAS_BUILTIN_MODULES
   buf = eina_strbuf_new();
   EINA_LIST_FOREACH(_engines_paths, l, path)
     {
        it = eina_file_direct_ls(path);

        EINA_ITERATOR_FOREACH(it, info)
          {
             eina_strbuf_append_printf(buf, "%s/%s/" ECORE_EVAS_ENGINE_NAME,
                                       info->path, MODULE_ARCH);

             if (eina_file_access(eina_strbuf_string_get(buf), EINA_FILE_ACCESS_MODE_EXIST))
               {
                  const char *name;

#ifdef _WIN32
                  EINA_PATH_TO_UNIX(info->path); // only fdefined on win32
#endif
                  name = strrchr(info->path, '/');
                  if (name) name++;
                  else name = info->path;
                  result = _ecore_evas_module_engines_add(result, name);
               }
             eina_strbuf_reset(buf);
          }
        eina_iterator_free(it);
     }
   eina_strbuf_free(buf);
#else
   builtin_engines = eina_module_builtin_list_get(NULL, "ecore_evas/engines");
   if (builtin_engines)
     {
        EINA_ARRAY_ITER_NEXT(builtin_engines, i, em, iterator)
          {
             const char *name = strrchr(eina_module_file_get(em), '/') + 1;

             result = _ecore_evas_module_engines_add(result, name);
          }
        eina_module_list_free(builtin_engines);
        eina_array_free(builtin_engines);
     }
#endif

   _engines_available = result;
   return result;
}
