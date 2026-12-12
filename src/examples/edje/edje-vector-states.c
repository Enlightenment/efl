/**
 * Edje vector state animation example.
 *
 * Shows the "ui/logo" group of vector_states.edj in a window.  Moving the
 * mouse over the logo plays the hover transition: the square morphs into
 * the Enlightenment logo, the stroke widens and the gradient turns.  Each
 * transition prints a line on stdout.
 *
 * @verbatim
 * edje_cc vector_states.edc && \
 * gcc -o edje-vector-states edje-vector-states.c \
 *   `pkg-config --libs --cflags evas ecore ecore-evas edje`
 * @endverbatim
 */

#ifdef HAVE_CONFIG_H
#include "config.h"
#else
#define PACKAGE_EXAMPLES_DIR "."
#define EINA_UNUSED
#endif

#ifndef PACKAGE_DATA_DIR
#define PACKAGE_DATA_DIR "."
#endif

#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Edje.h>
#include <stdio.h>

#define WIDTH  (400)
#define HEIGHT (400)

static const char commands[] =
  "commands:\n"
  "\tMove mouse over the shape to trigger hover transition\n"
  "\tEsc - exit\n"
  "\th   - print this help\n";

static void
_on_delete(Ecore_Evas *ee EINA_UNUSED)
{
   ecore_main_loop_quit();
}

static void
_on_keydown(void        *data EINA_UNUSED,
            Evas        *evas EINA_UNUSED,
            Evas_Object *o EINA_UNUSED,
            void        *einfo)
{
   Evas_Event_Key_Down *ev = (Evas_Event_Key_Down *)einfo;

   if (!strcmp(ev->key, "h"))
     printf("%s", commands);
   else if (!strcmp(ev->key, "Escape"))
     ecore_main_loop_quit();
   else
     {
        printf("unhandled key: %s\n", ev->key);
        printf("%s", commands);
     }
}

static void
_on_hover_in(void        *data EINA_UNUSED,
             Evas_Object *obj EINA_UNUSED,
             const char  *emission,
             const char  *source)
{
   printf("signal received: emission=\"%s\" source=\"%s\"  "
          "-> transitioning to hover state\n", emission, source);
}

static void
_on_hover_out(void        *data EINA_UNUSED,
              Evas_Object *obj EINA_UNUSED,
              const char  *emission,
              const char  *source)
{
   printf("signal received: emission=\"%s\" source=\"%s\"  "
          "-> transitioning to default state\n", emission, source);
}

int
main(int argc EINA_UNUSED, char *argv[] EINA_UNUSED)
{
   const char  *edje_file = PACKAGE_DATA_DIR"/vector_states.edj";
   Ecore_Evas  *ee;
   Evas        *evas;
   Evas_Object *bg;
   Evas_Object *edje_obj;

   if (!ecore_evas_init())
     return EXIT_FAILURE;

   if (!edje_init())
     goto shutdown_ecore_evas;

   ee = ecore_evas_new(NULL, 0, 0, WIDTH, HEIGHT, NULL);
   if (!ee)
     goto shutdown_edje;

   ecore_evas_callback_delete_request_set(ee, _on_delete);
   ecore_evas_title_set(ee, "Edje Vector State Animation Example");

   evas = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(evas);
   evas_object_color_set(bg, 240, 240, 240, 255);
   evas_object_move(bg, 0, 0);
   evas_object_resize(bg, WIDTH, HEIGHT);
   evas_object_show(bg);
   evas_object_focus_set(bg, EINA_TRUE);

   edje_obj = edje_object_add(evas);

   if (!edje_object_file_set(edje_obj, edje_file, "ui/logo"))
     {
        int         err    = edje_object_load_error_get(edje_obj);
        const char *errmsg = edje_load_error_str(err);
        fprintf(stderr, "Could not load 'ui/logo' from %s: %s\n",
                edje_file, errmsg);
        evas_object_del(edje_obj);
        goto shutdown_edje;
     }

   /* The theme plays the transitions itself; these only report them. */
   edje_object_signal_callback_add(edje_obj, "mouse,in",  "logo",
                                   _on_hover_in,  NULL);
   edje_object_signal_callback_add(edje_obj, "mouse,out", "logo",
                                   _on_hover_out, NULL);

   evas_object_move(edje_obj, 40, 40);
   evas_object_resize(edje_obj, WIDTH - 80, HEIGHT - 80);
   evas_object_show(edje_obj);

   evas_object_event_callback_add(bg, EVAS_CALLBACK_KEY_DOWN,
                                  _on_keydown, edje_obj);

   printf("%s", commands);
   printf("Loaded: %s  group: ui/logo\n", edje_file);
   printf("Move the mouse over the shape to see the hover transition.\n");
   printf("Runtime theming: call edje_object_color_class_set(obj, \"logo_fill\", ...)\n"
          "to retint the fill without recompiling the theme.\n\n");

   ecore_evas_show(ee);
   ecore_main_loop_begin();

   ecore_evas_free(ee);
   ecore_evas_shutdown();
   edje_shutdown();

   return EXIT_SUCCESS;

 shutdown_edje:
   edje_shutdown();
 shutdown_ecore_evas:
   ecore_evas_shutdown();

   return EXIT_FAILURE;
}
