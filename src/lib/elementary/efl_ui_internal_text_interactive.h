#ifndef _EFL_UI_INTERNAL_TEXT_INTERACTIVE_H
#define _EFL_UI_INTERNAL_TEXT_INTERACTIVE_H

#include "efl_ui_internal_text_interactive.eo.h"

/* What the text widget needs of the text object beyond its class: the input
 * checks a paste or a drop has to pass the way typing does. */

/* Runs text through the allowed characters, the filters and the length limit.
 * Returns newly allocated text to insert, or NULL if nothing is left. The
 * caller keeps obj alive: a filter may delete it. */
char *_efl_ui_text_input_filter(Efl_Ui_Internal_Text_Interactive *obj, const char *text);

/* Whether anything restricts what the user can enter. */
Eina_Bool _efl_ui_text_input_restricted(const Efl_Ui_Internal_Text_Interactive *obj);

/* The object the filters are given as the one being edited, when it is not
 * obj itself: the widget that composites it. */
void _efl_ui_text_input_host_set(Efl_Ui_Internal_Text_Interactive *obj, Eo *host);

#endif
