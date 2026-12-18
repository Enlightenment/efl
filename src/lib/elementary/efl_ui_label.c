#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_UI_WIDGET_PROTECTED
#define EFL_PART_PROTECTED
#define EFL_UI_L10N_PROTECTED

#include <Elementary.h>
#include "elm_priv.h"
#include "elm_widget_layout.h"
#include "elm_part_helper.h"

#define MY_CLASS EFL_UI_LABEL_CLASS
#define MY_CLASS_PFX efl_ui_label

#define MY_CLASS_NAME "Efl.Ui.Label"

typedef struct _Efl_Ui_Label_Data Efl_Ui_Label_Data;

struct _Efl_Ui_Label_Data
{
   Eo *text_obj;
   /* the untranslated text and its domain, and what was last shown for them,
    * to tell a translation from text the application set since */
   Eina_Stringshare *l10n_text;
   Eina_Stringshare *l10n_domain;
   Eina_Stringshare *l10n_shown;
   /* what the application chose, which the theme must not overwrite */
   Eina_Bool color_is_set : 1;
   Eina_Bool font_family_is_set : 1;
   Eina_Bool font_size_is_set : 1;
   Eina_Bool translating : 1;
   Eina_Bool swallowing : 1;
};

static void
_text_changed_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Eo *obj = data;
   Efl_Ui_Label_Data *sd = efl_data_scope_get(obj, MY_CLASS);

   /* text set by the application replaces a translation, as it does on every
    * widget: it must not be translated back at the next language change */
   if (sd->l10n_text && !sd->translating &&
       !eina_streq(efl_text_get(sd->text_obj), sd->l10n_shown))
     {
        eina_stringshare_replace(&sd->l10n_text, NULL);
        eina_stringshare_replace(&sd->l10n_domain, NULL);
        eina_stringshare_replace(&sd->l10n_shown, NULL);
     }

   /* the size the label asks for follows its text */
   efl_canvas_group_change(obj);
}

EOLIAN static Eo *
_efl_ui_label_efl_object_constructor(Eo *obj, Efl_Ui_Label_Data *sd)
{
   if (!elm_widget_theme_klass_get(obj))
     elm_widget_theme_klass_set(obj, "label");
   obj = efl_constructor(efl_super(obj, MY_CLASS));
   efl_canvas_object_type_set(obj, MY_CLASS_NAME);

   /* The label is a themed frame around a text object. Compositing the text
    * object is what makes Efl.Text and friends resolve on the label itself,
    * rather than making callers reach through a part for every property.
    */
   sd->text_obj = efl_add(EFL_CANVAS_TEXTBLOCK_CLASS, obj);
   efl_composite_attach(obj, sd->text_obj);
   efl_event_callback_add(sd->text_obj, EFL_CANVAS_TEXTBLOCK_EVENT_CHANGED,
                          _text_changed_cb, obj);

   /* a label is something to read, not something to interact with */
   efl_ui_widget_focus_allow_set(obj, EINA_FALSE);
   efl_access_object_role_set(obj, EFL_ACCESS_ROLE_LABEL);

   return obj;
}

EOLIAN static void
_efl_ui_label_efl_object_destructor(Eo *obj, Efl_Ui_Label_Data *sd)
{
   efl_event_callback_del(sd->text_obj, EFL_CANVAS_TEXTBLOCK_EVENT_CHANGED,
                          _text_changed_cb, obj);
   eina_stringshare_del(sd->l10n_text);
   eina_stringshare_del(sd->l10n_domain);
   eina_stringshare_del(sd->l10n_shown);

   efl_destructor(efl_super(obj, MY_CLASS));
}

/* The theme names the colour it wants the same way it names the font, and for
 * the same reason: the text object is swallowed, so the theme cannot reach it.
 * Without this the text is drawn in the text object's own default colour,
 * which has nothing to do with the theme it is sitting in.
 *
 * Only the "cc:" spelling is read. It is what every theme in the tree ships,
 * and the parser for a literal colour is private to Efl.Ui.Textbox -- lift it
 * somewhere shared before writing a theme that needs one.
 */
static void
_update_text_color(Eo *obj, Efl_Ui_Label_Data *sd)
{
   const char *colorcode = NULL;
   int r, g, b, a;

   ELM_WIDGET_DATA_GET_OR_RETURN(obj, wd);

   /* A colour the application chose wins over the theme's, whatever the
    * state of the label or the theme it is in.
    */
   if (sd->color_is_set) return;

   if (efl_ui_widget_disabled_get(obj))
     colorcode = efl_layout_group_data_get(wd->resize_obj, "style.color_disabled");
   if (!colorcode)
     colorcode = efl_layout_group_data_get(wd->resize_obj, "style.color");
   if (!colorcode || strncmp(colorcode, "cc:", 3)) return;

   if (!edje_object_color_class_get(wd->resize_obj, colorcode + 3, &r, &g, &b, &a,
                                    NULL, NULL, NULL, NULL,
                                    NULL, NULL, NULL, NULL))
     return;

   /* premultiplied, which is how the canvas wants it */
   r = (r * a) / 255;
   g = (g * a) / 255;
   b = (b * a) / 255;

   efl_text_color_set(sd->text_obj, r, g, b, a);
}

/* The text object is swallowed rather than being a theme part, so the theme
 * cannot style it directly: it publishes what it wants as group data and the
 * widget applies it. Anything the caller set explicitly is left alone.
 */
static void
_update_text_theme(Eo *obj, Efl_Ui_Label_Data *sd)
{
   ELM_WIDGET_DATA_GET_OR_RETURN(obj, wd);

   if (!sd->text_obj || !wd->resize_obj) return;

   /* The theme only exists once it has been applied, so this is where the text
    * object gets put into it -- doing it in the constructor silently does
    * nothing and leaves the label blank.
    */
   sd->swallowing = EINA_TRUE;
   if (!efl_content_get(efl_part(obj, "efl.text")))
     efl_content_set(efl_part(obj, "efl.text"), sd->text_obj);
   sd->swallowing = EINA_FALSE;

   if (!sd->font_family_is_set)
     efl_text_font_family_set(sd->text_obj,
                              efl_layout_group_data_get(wd->resize_obj, "font.name"));

   if (!sd->font_size_is_set)
     {
        const char *size = efl_layout_group_data_get(wd->resize_obj, "font.size");

        efl_text_font_size_set(sd->text_obj, size ? atoi(size) : 10);
     }

   _update_text_color(obj, sd);
}

EOLIAN static Eina_Error
_efl_ui_label_efl_ui_widget_theme_apply(Eo *obj, Efl_Ui_Label_Data *sd)
{
   Eina_Error int_ret;

   int_ret = efl_ui_widget_theme_apply(efl_super(obj, MY_CLASS));
   /* A group of the label class is not always made for this widget: the one
    * the legacy tooltip label uses has no theme version, and its text is a
    * TEXTBLOCK where the text object is meant to go. The layout says what is
    * wrong with it; there is nothing to put the text in.
    */
   if ((int_ret != EFL_UI_THEME_APPLY_ERROR_NONE) &&
       (int_ret != EFL_UI_THEME_APPLY_ERROR_DEFAULT))
     return int_ret;

   _update_text_theme(obj, sd);
   efl_canvas_group_change(obj);

   return int_ret;
}

EOLIAN static void
_efl_ui_label_efl_canvas_group_group_calculate(Eo *obj, Efl_Ui_Label_Data *sd)
{
   Elm_Widget_Smart_Data *wd = efl_data_scope_get(obj, EFL_UI_WIDGET_CLASS);
   Eina_Size2D text_sz, min, edmin = { 0, 0 };
   double ellipsis;
   Eina_Bool ellipsized;

   efl_canvas_group_calculate(efl_super(obj, MY_CLASS));

   if (!sd->text_obj || !wd || !wd->resize_obj) return;

   /* What the label asks for is what the text needs plus what the theme puts
    * around it. Measuring the text means asking it at the width it has, which
    * is why the size is set and put back rather than simply read.
    */
   text_sz = efl_gfx_entity_size_get(sd->text_obj);
   edje_object_size_min_calc(wd->resize_obj, &edmin.w, &edmin.h);
   ellipsis = efl_text_ellipsis_get(sd->text_obj);
   ellipsized = ((ellipsis >= 0.0) && (ellipsis <= 1.0));

   efl_event_freeze(sd->text_obj);
   efl_gfx_entity_size_set(sd->text_obj, EINA_SIZE2D(efl_gfx_entity_size_get(obj).w, 0));

   /* wrapped text is measured at its width; unwrapped text wants its whole line */
   if (!ellipsized && (efl_text_wrap_get(sd->text_obj) == EFL_TEXT_FORMAT_WRAP_NONE))
     min = efl_canvas_textblock_size_native_get(sd->text_obj);
   else
     min = efl_canvas_textblock_size_formatted_get(sd->text_obj);

   efl_gfx_entity_size_set(sd->text_obj, text_sz);
   efl_event_thaw(sd->text_obj);

   /* Text that may be cut short is cut to the room the label is given, so
    * asking for the room of the whole line would make the cut pointless.
    */
   if (ellipsized) min.w = 0;

   min.w += edmin.w;
   min.h += edmin.h;
   efl_gfx_hint_size_restricted_min_set(obj, min);
}

EOLIAN static void
_efl_ui_label_efl_ui_widget_disabled_set(Eo *obj, Efl_Ui_Label_Data *sd, Eina_Bool disabled)
{
   efl_ui_widget_disabled_set(efl_super(obj, MY_CLASS), disabled);
   _update_text_color(obj, sd);
}

EOLIAN static void
_efl_ui_label_efl_text_style_text_color_set(Eo *obj EINA_UNUSED, Efl_Ui_Label_Data *sd,
                                            unsigned char r, unsigned char g,
                                            unsigned char b, unsigned char a)
{
   sd->color_is_set = EINA_TRUE;
   efl_text_color_set(sd->text_obj, r, g, b, a);
}

EOLIAN static void
_efl_ui_label_efl_text_font_properties_font_family_set(Eo *obj, Efl_Ui_Label_Data *sd,
                                                       const char *font)
{
   sd->font_family_is_set = !!font;
   efl_text_font_family_set(sd->text_obj, font);
   if (!font) _update_text_theme(obj, sd);
}

EOLIAN static void
_efl_ui_label_efl_text_font_properties_font_size_set(Eo *obj, Efl_Ui_Label_Data *sd,
                                                     Efl_Font_Size size)
{
   sd->font_size_is_set = !!size;
   efl_text_font_size_set(sd->text_obj, size);
   if (!size) _update_text_theme(obj, sd);
}

/* The text object is the label's own: it is swallowed by the label alone, and
 * the part it sits in does not answer content operations, so that it cannot
 * be swapped for another object or taken away.
 */
EOLIAN static Efl_Object *
_efl_ui_label_efl_part_part_get(const Eo *obj, Efl_Ui_Label_Data *sd, const char *name)
{
   if (!sd->swallowing && name && !strcmp(name, "efl.text"))
     return ELM_PART_IMPLEMENT(EFL_UI_WIDGET_PART_CLASS, obj, name);

   return efl_part_get(efl_super(obj, MY_CLASS), name);
}

EOLIAN static const char *
_efl_ui_label_efl_access_object_i18n_name_get(const Eo *obj, Efl_Ui_Label_Data *sd)
{
   const char *name;

   /* what the application gave comes first; otherwise it reads the text.
    * Going through the widget's own would look for it in the text part, which
    * is not one: the text is swallowed.
    */
   name = efl_access_object_i18n_name_get(efl_super(obj, EFL_UI_WIDGET_CLASS));
   if (name) return name;

   return efl_text_get(sd->text_obj);
}

static void
_l10n_show(Efl_Ui_Label_Data *sd)
{
   const char *shown = sd->l10n_text;

#ifdef HAVE_GETTEXT
   if (shown[0]) shown = dgettext(sd->l10n_domain, shown);
#endif
   eina_stringshare_replace(&sd->l10n_shown, shown);

   sd->translating = EINA_TRUE;
   efl_text_set(sd->text_obj, sd->l10n_shown);
   sd->translating = EINA_FALSE;
}

EOLIAN static void
_efl_ui_label_efl_ui_l10n_l10n_text_set(Eo *obj EINA_UNUSED, Efl_Ui_Label_Data *sd,
                                        const char *label, const char *domain)
{
   eina_stringshare_replace(&sd->l10n_text, label);
   eina_stringshare_replace(&sd->l10n_domain, domain);
   _l10n_show(sd);
}

EOLIAN static const char *
_efl_ui_label_efl_ui_l10n_l10n_text_get(const Eo *obj EINA_UNUSED, Efl_Ui_Label_Data *sd,
                                        const char **domain)
{
   if (domain) *domain = sd->l10n_domain;
   return sd->l10n_text ? sd->l10n_text : "";
}

EOLIAN static void
_efl_ui_label_efl_ui_l10n_translation_update(Eo *obj, Efl_Ui_Label_Data *sd)
{
   if (sd->l10n_text) _l10n_show(sd);

   efl_ui_l10n_translation_update(efl_super(obj, MY_CLASS));
}

#include "efl_ui_label.eo.c"
