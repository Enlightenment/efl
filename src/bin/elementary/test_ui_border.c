#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#include <Efl_Ui.h>
#include <Elementary.h>

static void
_mirror_toggle(void *data, const Efl_Event *ev EINA_UNUSED)
{
   /* Start and end swap sides when the border is mirrored. */
   efl_ui_mirrored_automatic_set(data, EINA_FALSE);
   efl_ui_mirrored_set(data, !efl_ui_mirrored_get(data));
}

static Eo *
_button(Eo *parent, const char *text)
{
   return efl_add(EFL_UI_BUTTON_CLASS, parent,
                  efl_text_set(efl_added, text));
}

void
test_ui_border(void *data EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Eo *win, *border, *mirror;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_text_set(efl_added, "Efl.Ui.Border"),
                 efl_ui_win_autodel_set(efl_added, EINA_TRUE));

   border = efl_add(EFL_UI_BORDER_CLASS, win,
                    efl_content_set(win, efl_added));

   /* The bars ask for their own size, the center gets what is left. */
   efl_content_set(efl_part(border, "top"), _button(border, "Top"));
   efl_content_set(efl_part(border, "start"), _button(border, "Start"));
   efl_content_set(efl_part(border, "end"), _button(border, "End"));
   efl_content_set(border, _button(border, "Center"));

   mirror = _button(border, "Mirror");
   efl_event_callback_add(mirror, EFL_INPUT_EVENT_CLICKED, _mirror_toggle, border);
   efl_content_set(efl_part(border, "bottom"), mirror);

   efl_gfx_entity_size_set(win, EINA_SIZE2D(360, 280));
}
