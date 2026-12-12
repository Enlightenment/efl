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

#ifndef EFL_STATIC_LOADERS
# define EFL_STATIC_LOADERS ""
#endif

#ifndef EFL_STATIC_GL_ENGINES
# define EFL_STATIC_GL_ENGINES ""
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
