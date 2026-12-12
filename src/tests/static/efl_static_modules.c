#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>

#include <Eina.h>
#include <Eet.h>
#include <Evas.h>
#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Ecore_IMF.h>

#ifndef EFL_STATIC_LOADERS
# define EFL_STATIC_LOADERS ""
#endif

#ifndef EFL_STATIC_GL_ENGINES
# define EFL_STATIC_GL_ENGINES ""
#endif

#ifndef EFL_STATIC_ECORE_IMF_MODULES
# define EFL_STATIC_ECORE_IMF_MODULES ""
#endif

#ifndef EFL_STATIC_ECORE_EVAS_ENGINES
# define EFL_STATIC_ECORE_EVAS_ENGINES ""
#endif

#ifndef EFL_STATIC_ECORE_EVAS_MODULES
# define EFL_STATIC_ECORE_EVAS_MODULES ""
#endif

static int _failures = 0;

static void
_check(const char *name, Eina_Bool ok)
{
   printf("check:%s:%s\n", name, ok ? "ok" : "fail");
   fflush(stdout);
   if (!ok) _failures++;
}

static Eina_Bool
_image_loads(Evas *e, const char *path, const char *key)
{
   Evas_Object *img = evas_object_image_add(e);
   Eina_Bool ok;

   evas_object_image_file_set(img, path, key);
   ok = (evas_object_image_load_error_get(img) == EVAS_LOAD_ERROR_NONE);
   evas_object_del(img);
   return ok;
}

static Eina_Bool
_eet_image_loads(Evas *e)
{
   char path[] = "/tmp/efl-static-modules-XXXXXX";
   unsigned int pixels[16 * 16];
   Eet_File *ef;
   Eina_Bool ok = EINA_FALSE;
   int fd;
   int i;

   fd = mkstemp(path);
   if (fd < 0) return EINA_FALSE;
   close(fd);

   for (i = 0; i < 16 * 16; i++) pixels[i] = 0xff336699;
   ef = eet_open(path, EET_FILE_MODE_WRITE);
   if (ef)
     {
        eet_data_image_write(ef, "image/0", pixels, 16, 16, 0, 0, 0, EET_IMAGE_LOSSLESS);
        eet_close(ef);
        ok = _image_loads(e, path, "image/0");
     }
   unlink(path);
   return ok;
}

static Eina_Bool
_engine_listed(const Eina_List *engines, const char *name)
{
   const Eina_List *l;
   const char *engine;

   EINA_LIST_FOREACH(engines, l, engine)
     {
        if (!strcmp(engine, name)) return EINA_TRUE;
     }
   return EINA_FALSE;
}

static Ecore_Evas_Engine_Type
_engine_type_get(const char *name)
{
   if (!strcmp(name, "software_x11")) return ECORE_EVAS_ENGINE_SOFTWARE_XLIB;
   if (!strcmp(name, "opengl_x11")) return ECORE_EVAS_ENGINE_OPENGL_X11;
   if (!strcmp(name, "wayland_shm")) return ECORE_EVAS_ENGINE_WAYLAND_SHM;
   if (!strcmp(name, "wayland_egl")) return ECORE_EVAS_ENGINE_WAYLAND_EGL;
   if (!strcmp(name, "drm")) return ECORE_EVAS_ENGINE_DRM;
   if (!strcmp(name, "gl_drm")) return ECORE_EVAS_ENGINE_OPENGL_DRM;
   if (!strcmp(name, "fb")) return ECORE_EVAS_ENGINE_SOFTWARE_FB;
   return ECORE_EVAS_ENGINE_SOFTWARE_BUFFER;
}

static void
_check_ecore_evas_engines(void)
{
   Eina_List *engines = ecore_evas_engines_get();
   char *names = strdup(EFL_STATIC_ECORE_EVAS_ENGINES);
   char *name;
   char *save = NULL;

   for (name = strtok_r(names, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];

        if (!strcmp(name, "extn"))
          {
             /* not an engine ecore_evas_engines_get() lists: ask the module */
             Ecore_Evas *socket = ecore_evas_extn_socket_new(64, 64);

             _check("ecore-evas-extn", !!socket);
             if (socket) ecore_evas_free(socket);
             continue;
          }
        snprintf(label, sizeof(label), "ecore-evas-engine-%s", name);
        _check(label, _engine_listed(engines, name));
        snprintf(label, sizeof(label), "ecore-evas-supported-%s", name);
        _check(label, !!ecore_evas_engine_type_supported_get(_engine_type_get(name)));
     }
   free(names);
   ecore_evas_engines_free(engines);
}

/* entry is <dir>=<symbol>,<symbol>...: the module is found, loads, and
 * gives every symbol ecore_evas looks up in it */
static Eina_Bool
_ecore_evas_module_resolves(char *entry)
{
   Eina_Module *module;
   char *dir = entry;
   char *symbols = strchr(entry, '=');
   char *symbol;
   char *save = NULL;
   Eina_Bool ok = EINA_TRUE;

   *symbols++ = '\0';
   module = eina_module_builtin_new("ecore_evas/engines", dir);
   if (!module) return EINA_FALSE;
   if (!eina_module_load(module))
     {
        eina_module_free(module);
        return EINA_FALSE;
     }
   for (symbol = strtok_r(symbols, ",", &save); symbol; symbol = strtok_r(NULL, ",", &save))
     {
        if (!eina_module_symbol_get(module, symbol)) ok = EINA_FALSE;
     }
   eina_module_free(module);
   return ok;
}

static void
_check_ecore_evas_modules(void)
{
   char *entries = strdup(EFL_STATIC_ECORE_EVAS_MODULES);
   char *entry;
   char *save = NULL;

   for (entry = strtok_r(entries, " ", &save); entry; entry = strtok_r(NULL, " ", &save))
     {
        char label[64];
        char *equal = strchr(entry, '=');

        snprintf(label, sizeof(label), "ecore-evas-module-%.*s", (int)(equal - entry), entry);
        _check(label, _ecore_evas_module_resolves(entry));
     }
   free(entries);
}

static Eina_Bool
_imf_id_listed(const char *id)
{
   Eina_List *ids = ecore_imf_context_available_ids_get();
   Eina_List *l;
   const char *listed;
   Eina_Bool found = EINA_FALSE;

   EINA_LIST_FOREACH(ids, l, listed)
     {
        if (!strcmp(listed, id)) found = EINA_TRUE;
     }
   eina_list_free(ids);
   return found;
}

/* a module whose init needs the display of its kind is only registered
 * when it is there: the X one only looks at DISPLAY, the Wayland one
 * connects, so the modules are also checked for being linked in */
static void
_check_ecore_imf(void)
{
   char *modules = strdup(EFL_STATIC_ECORE_IMF_MODULES);
   char *name;
   char *save = NULL;
   Eina_Bool xim = !!strstr(EFL_STATIC_ECORE_IMF_MODULES, "xim");
   Eina_Bool fake_display = (xim && !getenv("DISPLAY"));
   int life;

   if (fake_display) setenv("DISPLAY", ":0", 1);
   for (life = 0; life < 2; life++)
     {
        char label[64];

        snprintf(label, sizeof(label), "ecore-imf-init-%d", life);
        _check(label, ecore_imf_init() > 0);
        if (xim)
          {
             snprintf(label, sizeof(label), "ecore-imf-xim-%d", life);
             _check(label, _imf_id_listed("xim"));
          }
        ecore_imf_shutdown();
     }
   if (fake_display) unsetenv("DISPLAY");

   for (name = strtok_r(modules, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];
        Eina_Module *module = eina_module_builtin_new("ecore_imf/modules", name);

        snprintf(label, sizeof(label), "ecore-imf-module-%s", name);
        _check(label, !!module);
        if (module) eina_module_free(module);
     }
   free(modules);
}

int
main(void)
{
   Ecore_Evas *ee;
   Evas *e;
   char *loaders;
   char *engines;
   char *name;
   char *save = NULL;
   char path[PATH_MAX];

   if (!ecore_evas_init()) return 1;

   _check("engine", evas_render_method_lookup("buffer") != 0);

   engines = strdup(EFL_STATIC_GL_ENGINES);
   for (name = strtok_r(engines, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];

        snprintf(label, sizeof(label), "engine-%s", name);
        _check(label, evas_render_method_lookup(name) != 0);
     }
   free(engines);
   save = NULL;

   _check_ecore_evas_engines();
   _check_ecore_evas_modules();
   _check_ecore_imf();

   ee = ecore_evas_buffer_new(64, 64);
   _check("canvas", !!ee);
   if (!ee) return 1;
   e = ecore_evas_get(ee);

   loaders = strdup(EFL_STATIC_LOADERS);
   for (name = strtok_r(loaders, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];
        Eina_Bool ok;

        snprintf(label, sizeof(label), "loader-%s", name);
        if (!strcmp(name, "eet"))
          {
             ok = _eet_image_loads(e);
          }
        else
          {
             snprintf(path, sizeof(path), "%s/src/tests/evas/images/Pic4.%s",
                      TESTS_ROOT_DIR, name);
             ok = _image_loads(e, path, NULL);
          }
        _check(label, ok);
     }
   free(loaders);

   ecore_evas_free(ee);

   /* a second evas life with eina still alive must find its modules again */
   eina_init();
   ecore_evas_shutdown();
   _check("reinit", ecore_evas_init() && (evas_render_method_lookup("buffer") != 0));
   ee = ecore_evas_buffer_new(64, 64);
   snprintf(path, sizeof(path), "%s/src/tests/evas/images/Pic4.png", TESTS_ROOT_DIR);
   _check("reinit-loader", ee && _image_loads(ecore_evas_get(ee), path, NULL));
   if (ee) ecore_evas_free(ee);

   ecore_evas_shutdown();
   eina_shutdown();
   return _failures ? 1 : 0;
}
