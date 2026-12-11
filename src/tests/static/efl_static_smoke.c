#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>

#include <Elementary.h>
#include <Ecore_Evas.h>

static void
_check(const char *name, Eina_Bool ok)
{
   printf("check:%s:%s\n", name, ok ? "ok" : "fail");
   fflush(stdout);
}

static Eina_Bool
_pixel_drawn(Evas_Object *win)
{
   Ecore_Evas *ee = ecore_evas_ecore_evas_get(evas_object_evas_get(win));
   const unsigned int *pixels;
   int w;
   int h;

   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   if (!pixels) return EINA_FALSE;
   ecore_evas_geometry_get(ee, NULL, NULL, &w, &h);
   if ((w <= 32) || (h <= 32)) return EINA_FALSE;
   return pixels[(32 * w) + 32] != 0x00000000;
}

int
main(int argc, char **argv)
{
   Evas_Object *win;
   Evas_Object *icon;

   if (elm_init(argc, argv) <= 0)
     {
        _check("init", EINA_FALSE);
        return 0;
     }
   _check("init", EINA_TRUE);

   elm_config_preferred_engine_set("buffer");
   win = elm_win_util_standard_add("smoke", "smoke");
   _check("window", !!win);

   if (win)
     {
        evas_object_resize(win, 64, 64);
        evas_object_show(win);
     }

   _check("theme", !!elm_theme_group_path_find(NULL, "elm/button/base/default"));

   icon = win ? elm_icon_add(win) : NULL;
   _check("icon", icon && elm_icon_standard_set(icon, "go-home"));

   _check("render", win && _pixel_drawn(win));

   elm_shutdown();
   return 0;
}
