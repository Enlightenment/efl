#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#include <Efl_Ui.h>
#include <Elementary.h>

static const char *long_text =
   "A label is a piece of text to look at: it takes no focus, has no cursor "
   "and cannot be edited. How it looks comes from the text interfaces it "
   "composites, so wrapping and ellipsis are set on the label itself.";

static void
_wrap_toggle(void *data, const Efl_Event *ev)
{
   Eina_Bool wrapped = efl_text_wrap_get(data) != EFL_TEXT_FORMAT_WRAP_NONE;

   efl_text_wrap_set(data, wrapped ? EFL_TEXT_FORMAT_WRAP_NONE
                                   : EFL_TEXT_FORMAT_WRAP_WORD);
   efl_text_set(ev->object, wrapped ? "Wrap: none" : "Wrap: word");
}

static void
_ellipsis_toggle(void *data, const Efl_Event *ev)
{
   Eina_Bool on = efl_text_ellipsis_get(data) >= 0.0;

   /* Below zero means never ellipsize; 1.0 keeps the start and cuts the end. */
   efl_text_ellipsis_set(data, on ? -1.0 : 1.0);
   efl_text_set(ev->object, on ? "Ellipsis: off" : "Ellipsis: on");
}

void
test_ui_label(void *data EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Eo *win, *box, *buttons, *paragraph;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_text_set(efl_added, "Efl.Ui.Label"),
                 efl_ui_win_autodel_set(efl_added, EINA_TRUE));

   box = efl_add(EFL_UI_BOX_CLASS, win,
                 efl_ui_layout_orientation_set(efl_added,
                                               EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
                 efl_content_set(win, efl_added));

   /* Plain text: set it and it is shown, themed and sized like any widget. */
   efl_add(EFL_UI_LABEL_CLASS, box,
           efl_text_set(efl_added, "Plain text"),
           efl_gfx_hint_weight_set(efl_added, 1, 0),
           efl_pack_end(box, efl_added));

   /* Markup, through the same widget. */
   efl_add(EFL_UI_LABEL_CLASS, box,
           efl_text_markup_set(efl_added,
                               "Markup: <b>bold</b>, <i>italic</i>, "
                               "<color=#c00>coloured</color>"),
           efl_gfx_hint_weight_set(efl_added, 1, 0),
           efl_pack_end(box, efl_added));

   paragraph = efl_add(EFL_UI_LABEL_CLASS, box,
                       efl_text_set(efl_added, long_text),
                       efl_text_wrap_set(efl_added, EFL_TEXT_FORMAT_WRAP_WORD),
                       efl_gfx_hint_weight_set(efl_added, 1, 1),
                       efl_pack_end(box, efl_added));

   buttons = efl_add(EFL_UI_BOX_CLASS, box,
                     efl_ui_layout_orientation_set(efl_added,
                                                   EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL),
                     efl_gfx_hint_weight_set(efl_added, 1, 0),
                     efl_pack_end(box, efl_added));

   efl_add(EFL_UI_BUTTON_CLASS, buttons,
           efl_text_set(efl_added, "Wrap: word"),
           efl_event_callback_add(efl_added, EFL_INPUT_EVENT_CLICKED,
                                  _wrap_toggle, paragraph),
           efl_pack_end(buttons, efl_added));

   efl_add(EFL_UI_BUTTON_CLASS, buttons,
           efl_text_set(efl_added, "Ellipsis: off"),
           efl_event_callback_add(efl_added, EFL_INPUT_EVENT_CLICKED,
                                  _ellipsis_toggle, paragraph),
           efl_pack_end(buttons, efl_added));

   efl_gfx_entity_size_set(win, EINA_SIZE2D(360, 280));
}
