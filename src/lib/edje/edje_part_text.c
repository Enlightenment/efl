#include "edje_private.h"
#include "edje_part_helper.h"
#include "efl_canvas_layout_part_text.eo.h"
#define MY_CLASS EFL_CANVAS_LAYOUT_PART_TEXT_CLASS

PROXY_IMPLEMENTATION(text, MY_CLASS, EINA_FALSE)
#undef PROXY_IMPLEMENTATION

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_text_set(Eo *obj,
      void *_pd EINA_UNUSED, const char *text)
{
   PROXY_DATA_GET(obj, pd);
   _edje_efl_text_text_set(obj, pd->ed, pd->part, text, EINA_FALSE, EINA_FALSE);
}

EOLIAN static const char *
_efl_canvas_layout_part_text_efl_text_text_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{
   PROXY_DATA_GET(obj, pd);
   return _edje_efl_text_text_get(obj, pd->ed, pd->part, EINA_FALSE, EINA_FALSE);
}

EOLIAN static const char *
_efl_canvas_layout_part_text_efl_text_markup_markup_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{
   PROXY_DATA_GET(obj, pd);
   return _edje_efl_text_text_get(obj, pd->ed, pd->part, EINA_FALSE, EINA_TRUE);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_markup_markup_set(Eo *obj,
      void *_pd EINA_UNUSED, const char *text)
{
   PROXY_DATA_GET(obj, pd);
   _edje_efl_text_text_set(obj, pd->ed, pd->part, text, EINA_FALSE, EINA_TRUE);
}

static Eina_Bool
_text_part_refuses(const Efl_Canvas_Layout_Part_Data *pd, const char *function)
{
   if (pd->rp->part->type != EDJE_PART_TYPE_TEXT) return EINA_FALSE;

   ERR("Part '%s' in group '%s' is a TEXT part, %s() needs a TEXTBLOCK one.",
       pd->part, pd->ed->group, function);
   return EINA_TRUE;
}

static void
_user_text_prop_record(Edje *ed, const char *part, Edje_Part_Text_Prop_Type type)
{
   Edje_User_Defined *eud;

   eud = _edje_user_text_style_definition_fetch(ed, part);
   if (!eud) return;

   /* a gap in pixels replaces a relative one, but is applied again before it */
   if (type == EDJE_PART_TEXT_PROP_LINE_GAP)
     eud->u.text_style.types &= ~EDJE_PART_TEXT_PROP_BIT(LINE_REL_GAP);
   /* setting the alignment ends the automatic one, unless the value is the
      current one: apply again whichever the textblock kept */
   else if (type == EDJE_PART_TEXT_PROP_HALIGN)
     eud->u.text_style.types |= EDJE_PART_TEXT_PROP_BIT(HALIGN_AUTO_TYPE);

   eud->u.text_style.types |= 1ULL << type;
}

/* More Efl.Text.* API (@since 1.22) */

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_style_text_background_type_set(Eo *obj,
      void *_pd EINA_UNUSED,
      Efl_Text_Style_Background_Type type)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_background_type_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_BACKING_TYPE);
   efl_text_background_type_set(pd->rp->object, type);
}

EOLIAN static Efl_Text_Style_Background_Type
_efl_canvas_layout_part_text_efl_text_style_text_background_type_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{

   PROXY_DATA_GET(obj, pd);
   if (pd->rp->part->type == EDJE_PART_TYPE_TEXT)
      return EFL_TEXT_STYLE_BACKGROUND_TYPE_NONE;

   return efl_text_background_type_get(pd->rp->object);
}

#define TEXT_COLOR_IMPL(x, X) \
EOLIAN static void \
_efl_canvas_layout_part_text_efl_text_style_ ##x ##_color_set(Eo *obj, \
      void *_pd EINA_UNUSED, \
      unsigned char r, unsigned char g, unsigned char b, unsigned char a) \
{ \
   PROXY_DATA_GET(obj, pd); \
   if (_text_part_refuses(pd, "efl_" #x "_color_set")) return; \
 \
   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_COLOR_ ##X); \
   efl_ ##x ##_color_set(pd->rp->object, r, g, b, a); \
} \
\
EOLIAN static void \
_efl_canvas_layout_part_text_efl_text_style_ ##x ##_color_get(const Eo *obj, \
      void *_pd EINA_UNUSED, \
      unsigned char *r, unsigned char *g, unsigned char *b, unsigned char *a) \
{ \
   PROXY_DATA_GET(obj, pd); \
   *r = *g = *b = *a = 0; \
   if (pd->rp->part->type == EDJE_PART_TYPE_TEXT) return; \
   efl_ ##x ##_color_get(pd->rp->object, r, g, b, a); \
}

TEXT_COLOR_IMPL(text_background, BACKING)
TEXT_COLOR_IMPL(text_glow, GLOW)
TEXT_COLOR_IMPL(text_secondary_glow, GLOW2)
TEXT_COLOR_IMPL(text, NORMAL)
TEXT_COLOR_IMPL(text_outline, OUTLINE)
TEXT_COLOR_IMPL(text_shadow, SHADOW)
TEXT_COLOR_IMPL(text_strikethrough, STRIKETHROUGH)
TEXT_COLOR_IMPL(text_underline, UNDERLINE)
TEXT_COLOR_IMPL(text_secondary_underline, UNDERLINE2)
TEXT_COLOR_IMPL(text_underline_dashed, UNDERLINE_DASHED)

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_style_text_effect_type_set(Eo *obj,
      void *_pd EINA_UNUSED,
      Efl_Text_Style_Effect_Type type)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_effect_type_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_EFFECT_TYPE);
   efl_text_effect_type_set(pd->rp->object, type);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_format_ellipsis_set(Eo *obj,
      void *_pd EINA_UNUSED, double value)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_ellipsis_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_ELLIPSIS);
   efl_text_ellipsis_set(pd->rp->object, value);
}

EOLIAN static double
_efl_canvas_layout_part_text_efl_text_format_ellipsis_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{
   PROXY_DATA_GET(obj, pd);
   if (pd->rp->part->type == EDJE_PART_TYPE_TEXT) return 0.0;

   return efl_text_ellipsis_get(pd->rp->object);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_font_properties_font_family_set(Eo *obj,
      void *_pd EINA_UNUSED, const char *font)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_font_family_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_FONT);
   efl_text_font_family_set(pd->rp->object, font);
}

EOLIAN static const char *
_efl_canvas_layout_part_text_efl_text_font_properties_font_family_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{
   PROXY_DATA_GET(obj, pd);
   if (pd->rp->part->type == EDJE_PART_TYPE_TEXT) return NULL;

   return efl_text_font_family_get(pd->rp->object);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_font_properties_font_size_set(Eo *obj,
      void *_pd EINA_UNUSED, Efl_Font_Size size)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_font_size_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_FONT);
   efl_text_font_size_set(pd->rp->object, size);
}

EOLIAN static Efl_Font_Size
_efl_canvas_layout_part_text_efl_text_font_properties_font_size_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{
   PROXY_DATA_GET(obj, pd);
   if (pd->rp->part->type == EDJE_PART_TYPE_TEXT) return 0;

   return efl_text_font_size_get(pd->rp->object);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_style_text_shadow_direction_set(Eo *obj,
      void *_pd EINA_UNUSED,
      Efl_Text_Style_Shadow_Direction type)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_shadow_direction_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_SHADOW_DIRECTION);
   efl_text_shadow_direction_set(pd->rp->object, type);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_style_text_strikethrough_type_set(Eo *obj,
      void *_pd EINA_UNUSED,
      Efl_Text_Style_Strikethrough_Type type)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_strikethrough_type_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_STRIKETHROUGH_TYPE);
   efl_text_strikethrough_type_set(pd->rp->object, type);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_style_text_underline_type_set(Eo *obj,
      void *_pd EINA_UNUSED,
      Efl_Text_Style_Underline_Type type)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_underline_type_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_UNDERLINE_TYPE);
   efl_text_underline_type_set(pd->rp->object, type);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_style_text_underline_height_set(Eo *obj,
      void *_pd EINA_UNUSED,
      double value)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_underline_height_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_UNDERLINE_HEIGHT);
   efl_text_underline_height_set(pd->rp->object, value);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_style_text_underline_dashed_width_set(Eo *obj,
      void *_pd EINA_UNUSED,
      int value)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_underline_dashed_width_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_UNDERLINE_DASHED_WIDTH);
   efl_text_underline_dashed_width_set(pd->rp->object, value);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_style_text_underline_dashed_gap_set(Eo *obj,
      void *_pd EINA_UNUSED,
      int value)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_underline_dashed_gap_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_UNDERLINE_DASHED_GAP);
   efl_text_underline_dashed_gap_set(pd->rp->object, value);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_format_wrap_set(Eo *obj,
      void *_pd EINA_UNUSED, Efl_Text_Format_Wrap wrap)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_wrap_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_WRAP);
   efl_text_wrap_set(pd->rp->object, wrap);
}

EOLIAN static Efl_Text_Format_Wrap
_efl_canvas_layout_part_text_efl_text_format_wrap_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{
   PROXY_DATA_GET(obj, pd);

   if (pd->rp->part->type == EDJE_PART_TYPE_TEXT)
      return EFL_TEXT_FORMAT_WRAP_NONE;

   return efl_text_wrap_get(pd->rp->object);
}

static Edje_Part_Text_Prop *
_prop_new(Eina_List **props, Edje_Part_Text_Prop_Type type)
{
   Edje_Part_Text_Prop *prop;

   prop = malloc(sizeof(*prop));
   prop->type = type;

   *props = eina_list_append(*props, prop);

   return prop;
}

void
_canvas_layout_user_text_collect(Edje *ed, Edje_User_Defined *eud)
{
   Edje_Real_Part *rp;
   Eina_List **props = &eud->u.text_style.props;

   rp = _edje_real_part_recursive_get(&ed, eud->part);
   if (!rp) return;

   if (!eud->u.text_style.types) return;

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(BACKING_TYPE))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_BACKING_TYPE);
        prop->val.backing = efl_text_background_type_get(rp->object);
     }
#define STYLE_COLOR_COLLECT(x, X) \
   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(COLOR_ ##X)) \
     { \
        Edje_Part_Text_Prop *prop; \
        prop = _prop_new(props, EDJE_PART_TEXT_PROP_COLOR_ ##X); \
        efl_ ##x ##_color_get(rp->object, \
              &prop->val.color.r, &prop->val.color.g, \
              &prop->val.color.b, &prop->val.color.a); \
     } \

      STYLE_COLOR_COLLECT(text_background, BACKING)
      STYLE_COLOR_COLLECT(text_glow, GLOW)
      STYLE_COLOR_COLLECT(text_secondary_glow, GLOW2)
      STYLE_COLOR_COLLECT(text, NORMAL)
      STYLE_COLOR_COLLECT(text_outline, OUTLINE)
      STYLE_COLOR_COLLECT(text_shadow, SHADOW)
      STYLE_COLOR_COLLECT(text_strikethrough, STRIKETHROUGH)
      STYLE_COLOR_COLLECT(text_underline, UNDERLINE)
      STYLE_COLOR_COLLECT(text_secondary_underline, UNDERLINE2)
      STYLE_COLOR_COLLECT(text_underline_dashed, UNDERLINE_DASHED)
#undef STYLE_COLOR_COLLECT

      if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(EFFECT_TYPE))
        {
           Edje_Part_Text_Prop *prop;

           prop = _prop_new(props, EDJE_PART_TEXT_PROP_EFFECT_TYPE);
           prop->val.effect = efl_text_effect_type_get(rp->object);
        }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(ELLIPSIS))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_ELLIPSIS);
        prop->val.nd = efl_text_ellipsis_get(rp->object);
     }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(FONT))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_FONT);
        prop->val.font.font = efl_text_font_family_get(rp->object);
        prop->val.font.size = efl_text_font_size_get(rp->object);
     }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(SHADOW_DIRECTION))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_SHADOW_DIRECTION);
        prop->val.shadow = efl_text_shadow_direction_get(rp->object);
     }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(STRIKETHROUGH_TYPE))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_STRIKETHROUGH_TYPE);
        prop->val.strikethrough_type = efl_text_strikethrough_type_get(rp->object);
     }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(UNDERLINE_DASHED_GAP))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_UNDERLINE_DASHED_GAP);
        prop->val.ni = efl_text_underline_dashed_gap_get(rp->object);
     }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(UNDERLINE_DASHED_WIDTH))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_UNDERLINE_DASHED_WIDTH);
        prop->val.ni = efl_text_underline_dashed_width_get(rp->object);
     }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(UNDERLINE_TYPE))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_UNDERLINE_TYPE);
        prop->val.ni = efl_text_underline_type_get(rp->object);
     }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(UNDERLINE_HEIGHT))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_UNDERLINE_HEIGHT);
        prop->val.nd = efl_text_underline_height_get(rp->object);
     }

   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(WRAP))
     {
        Edje_Part_Text_Prop *prop;

        prop = _prop_new(props, EDJE_PART_TEXT_PROP_WRAP);
        prop->val.wrap = efl_text_wrap_get(rp->object);

     }

#define TEXT_PROP_COLLECT(NAME, field, value) \
   if (eud->u.text_style.types & EDJE_PART_TEXT_PROP_BIT(NAME)) \
     { \
        Edje_Part_Text_Prop *prop; \
        prop = _prop_new(props, EDJE_PART_TEXT_PROP_ ##NAME); \
        prop->val.field = value; \
     }
/* the textblock holding the string is about to be deleted */
#define TEXT_STRING_COLLECT(NAME, capi) \
   TEXT_PROP_COLLECT(NAME, str, eina_stringshare_add(capi ##_get(rp->object)))

   TEXT_STRING_COLLECT(FONT_SOURCE, efl_text_font_source)
   TEXT_STRING_COLLECT(FONT_FALLBACKS, efl_text_font_fallbacks)
   TEXT_PROP_COLLECT(FONT_WEIGHT, ni, efl_text_font_weight_get(rp->object))
   TEXT_PROP_COLLECT(FONT_SLANT, ni, efl_text_font_slant_get(rp->object))
   TEXT_PROP_COLLECT(FONT_WIDTH, ni, efl_text_font_width_get(rp->object))
   TEXT_STRING_COLLECT(FONT_LANG, efl_text_font_lang)
   TEXT_PROP_COLLECT(FONT_BITMAP_SCALABLE, ni, efl_text_font_bitmap_scalable_get(rp->object))
   TEXT_PROP_COLLECT(MULTILINE, ni, efl_text_multiline_get(rp->object))
   /* HALIGN_AUTO_TYPE comes after HALIGN: applying the latter ends it */
   TEXT_PROP_COLLECT(HALIGN, nd, efl_text_horizontal_align_get(rp->object))
   TEXT_PROP_COLLECT(HALIGN_AUTO_TYPE, ni, efl_text_horizontal_align_auto_type_get(rp->object))
   TEXT_PROP_COLLECT(VALIGN, nd, efl_text_vertical_align_get(rp->object))
   TEXT_PROP_COLLECT(LINE_GAP, nd, efl_text_line_gap_get(rp->object))
   TEXT_PROP_COLLECT(LINE_REL_GAP, nd, efl_text_line_rel_gap_get(rp->object))
   TEXT_PROP_COLLECT(TAB_STOPS, ni, efl_text_tab_stops_get(rp->object))
   TEXT_PROP_COLLECT(PASSWORD, ni, efl_text_password_get(rp->object))
   TEXT_STRING_COLLECT(REPLACEMENT_CHAR, efl_text_replacement_char)
   TEXT_STRING_COLLECT(GFX_FILTER, efl_text_gfx_filter)
#undef TEXT_STRING_COLLECT
#undef TEXT_PROP_COLLECT
}

void
_canvas_layout_user_text_prop_free(Edje_Part_Text_Prop *prop)
{
   switch (prop->type)
     {
      case EDJE_PART_TEXT_PROP_FONT_SOURCE:
      case EDJE_PART_TEXT_PROP_FONT_FALLBACKS:
      case EDJE_PART_TEXT_PROP_FONT_LANG:
      case EDJE_PART_TEXT_PROP_REPLACEMENT_CHAR:
      case EDJE_PART_TEXT_PROP_GFX_FILTER:
        eina_stringshare_del(prop->val.str);
        break;

      default:
        break;
     }
   free(prop);
}

void
_canvas_layout_user_text_apply(Edje_User_Defined *eud, Eo *obj,
      Edje_Part_Text_Prop *prop)
{
   switch (prop->type)
     {

      case EDJE_PART_TEXT_PROP_BACKING_TYPE:
        efl_text_background_type_set(
              efl_part(obj,
                 eud->part),
              prop->val.backing);
        break;

#define STYLE_COLOR_CASE(x, X) \
      case EDJE_PART_TEXT_PROP_COLOR_##X : \
        efl_##x ##_color_set(efl_part(obj, \
                 eud->part), \
                 prop->val.color.r, \
                 prop->val.color.g, \
                 prop->val.color.b, \
                 prop->val.color.a); \
        break;

      STYLE_COLOR_CASE(text_background, BACKING)
      STYLE_COLOR_CASE(text_glow, GLOW)
      STYLE_COLOR_CASE(text_secondary_glow, GLOW2)
      STYLE_COLOR_CASE(text, NORMAL)
      STYLE_COLOR_CASE(text_outline, OUTLINE)
      STYLE_COLOR_CASE(text_shadow, SHADOW)
      STYLE_COLOR_CASE(text_strikethrough, STRIKETHROUGH)
      STYLE_COLOR_CASE(text_underline, UNDERLINE)
      STYLE_COLOR_CASE(text_secondary_underline, UNDERLINE2)
      STYLE_COLOR_CASE(text_underline_dashed, UNDERLINE_DASHED)
#undef STYLE_COLOR_CASE

      case EDJE_PART_TEXT_PROP_EFFECT_TYPE:
        efl_text_effect_type_set(
              efl_part(obj,
                 eud->part),
              prop->val.effect);
        break;

      case EDJE_PART_TEXT_PROP_ELLIPSIS:
        efl_text_ellipsis_set(efl_part(obj,
                 eud->part),
              prop->val.nd);
        break;

      case EDJE_PART_TEXT_PROP_FONT:
        if (prop->val.font.font)
          efl_text_font_family_set(efl_part(obj,
                   eud->part),
                prop->val.font.font);
        if (prop->val.font.size > 0)
          efl_text_font_size_set(efl_part(obj,
                   eud->part),
                prop->val.font.size);
        break;

      case EDJE_PART_TEXT_PROP_SHADOW_DIRECTION:
        efl_text_shadow_direction_set(
              efl_part(obj,
                 eud->part),
              prop->val.shadow);
        break;

      case EDJE_PART_TEXT_PROP_STRIKETHROUGH_TYPE:
        efl_text_strikethrough_type_set(
              efl_part(obj,
                 eud->part),
              prop->val.strikethrough_type);
        break;

      case EDJE_PART_TEXT_PROP_UNDERLINE_DASHED_WIDTH:
        efl_text_underline_dashed_width_set(
              efl_part(obj,
                 eud->part),
              prop->val.ni);
        break;

      case EDJE_PART_TEXT_PROP_UNDERLINE_DASHED_GAP:
        efl_text_underline_dashed_gap_set(
              efl_part(obj,
                 eud->part),
              prop->val.ni);
        break;

      case EDJE_PART_TEXT_PROP_UNDERLINE_TYPE:
        efl_text_underline_type_set(
              efl_part(obj,
                 eud->part),
              prop->val.underline_type);
        break;

      case EDJE_PART_TEXT_PROP_UNDERLINE_HEIGHT:
        efl_text_underline_height_set(
              efl_part(obj,
                 eud->part),
              prop->val.nd);
        break;

      case EDJE_PART_TEXT_PROP_WRAP:
        efl_text_wrap_set(efl_part(obj,
                 eud->part),
              prop->val.wrap);
        break;

#define TEXT_PROP_CASE(NAME, field, capi) \
      case EDJE_PART_TEXT_PROP_ ##NAME: \
        capi ##_set(efl_part(obj, eud->part), prop->val.field); \
        break;

      TEXT_PROP_CASE(FONT_SOURCE, str, efl_text_font_source)
      TEXT_PROP_CASE(FONT_FALLBACKS, str, efl_text_font_fallbacks)
      TEXT_PROP_CASE(FONT_WEIGHT, ni, efl_text_font_weight)
      TEXT_PROP_CASE(FONT_SLANT, ni, efl_text_font_slant)
      TEXT_PROP_CASE(FONT_WIDTH, ni, efl_text_font_width)
      TEXT_PROP_CASE(FONT_LANG, str, efl_text_font_lang)
      TEXT_PROP_CASE(FONT_BITMAP_SCALABLE, ni, efl_text_font_bitmap_scalable)
      TEXT_PROP_CASE(MULTILINE, ni, efl_text_multiline)
      TEXT_PROP_CASE(HALIGN, nd, efl_text_horizontal_align)
      TEXT_PROP_CASE(HALIGN_AUTO_TYPE, ni, efl_text_horizontal_align_auto_type)
      TEXT_PROP_CASE(VALIGN, nd, efl_text_vertical_align)
      TEXT_PROP_CASE(LINE_GAP, nd, efl_text_line_gap)
      TEXT_PROP_CASE(LINE_REL_GAP, nd, efl_text_line_rel_gap)
      TEXT_PROP_CASE(TAB_STOPS, ni, efl_text_tab_stops)
      TEXT_PROP_CASE(PASSWORD, ni, efl_text_password)
      TEXT_PROP_CASE(REPLACEMENT_CHAR, str, efl_text_replacement_char)
      TEXT_PROP_CASE(GFX_FILTER, str, efl_text_gfx_filter)
#undef TEXT_PROP_CASE

      default:
        break;
     }
}


EOLIAN static void
_efl_canvas_layout_part_text_text_expand_set(Eo *obj,
      void *_pd EINA_UNUSED,
      Efl_Canvas_Layout_Part_Text_Expand type)
{
   Edje_User_Defined *eud;

   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_canvas_layout_part_text_expand_set")) return;

   eud = _edje_user_text_expand_definition_fetch(pd->ed, pd->part);
   eud->u.text_expand.expand = type;
   pd->rp->typedata.text->expand = type;

}

EOLIAN static Efl_Canvas_Layout_Part_Text_Expand
_efl_canvas_layout_part_text_text_expand_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{
   PROXY_DATA_GET(obj, pd);
   return pd->rp->typedata.text->expand;
}

#define TEXT_PROP_GET(impl, capi, vtype, unset) \
EOLIAN static vtype \
_efl_canvas_layout_part_text_ ##impl ##_get(const Eo *obj, void *_pd EINA_UNUSED) \
{ \
   PROXY_DATA_GET(obj, pd); \
   if (pd->rp->part->type == EDJE_PART_TYPE_TEXT) return unset; \
\
   return capi ##_get(pd->rp->object); \
}

#define TEXT_PROP_IMPL(impl, capi, NAME, vtype, unset) \
EOLIAN static void \
_efl_canvas_layout_part_text_ ##impl ##_set(Eo *obj, void *_pd EINA_UNUSED, vtype value) \
{ \
   PROXY_DATA_GET(obj, pd); \
   if (_text_part_refuses(pd, #capi "_set")) return; \
\
   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_ ##NAME); \
   capi ##_set(pd->rp->object, value); \
} \
\
TEXT_PROP_GET(impl, capi, vtype, unset)

TEXT_PROP_GET(efl_text_style_text_underline_type, efl_text_underline_type,
              Efl_Text_Style_Underline_Type, 0)
TEXT_PROP_GET(efl_text_style_text_underline_height, efl_text_underline_height, double, 0.0)
TEXT_PROP_GET(efl_text_style_text_underline_dashed_width, efl_text_underline_dashed_width, int, 0)
TEXT_PROP_GET(efl_text_style_text_underline_dashed_gap, efl_text_underline_dashed_gap, int, 0)
TEXT_PROP_GET(efl_text_style_text_strikethrough_type, efl_text_strikethrough_type,
              Efl_Text_Style_Strikethrough_Type, 0)
TEXT_PROP_GET(efl_text_style_text_effect_type, efl_text_effect_type,
              Efl_Text_Style_Effect_Type, 0)
TEXT_PROP_GET(efl_text_style_text_shadow_direction, efl_text_shadow_direction,
              Efl_Text_Style_Shadow_Direction, 0)

TEXT_PROP_IMPL(efl_text_style_text_gfx_filter, efl_text_gfx_filter,
               GFX_FILTER, const char *, NULL)
TEXT_PROP_IMPL(efl_text_font_properties_font_source, efl_text_font_source,
               FONT_SOURCE, const char *, NULL)
TEXT_PROP_IMPL(efl_text_font_properties_font_fallbacks, efl_text_font_fallbacks,
               FONT_FALLBACKS, const char *, NULL)
TEXT_PROP_IMPL(efl_text_font_properties_font_weight, efl_text_font_weight,
               FONT_WEIGHT, Efl_Text_Font_Weight, 0)
TEXT_PROP_IMPL(efl_text_font_properties_font_slant, efl_text_font_slant,
               FONT_SLANT, Efl_Text_Font_Slant, 0)
TEXT_PROP_IMPL(efl_text_font_properties_font_width, efl_text_font_width,
               FONT_WIDTH, Efl_Text_Font_Width, 0)
TEXT_PROP_IMPL(efl_text_font_properties_font_lang, efl_text_font_lang,
               FONT_LANG, const char *, NULL)
TEXT_PROP_IMPL(efl_text_font_properties_font_bitmap_scalable, efl_text_font_bitmap_scalable,
               FONT_BITMAP_SCALABLE, Efl_Text_Font_Bitmap_Scalable, 0)
TEXT_PROP_IMPL(efl_text_format_multiline, efl_text_multiline,
               MULTILINE, Eina_Bool, EINA_FALSE)
TEXT_PROP_IMPL(efl_text_format_text_horizontal_align_auto_type, efl_text_horizontal_align_auto_type,
               HALIGN_AUTO_TYPE, Efl_Text_Format_Horizontal_Alignment_Auto_Type, 0)
TEXT_PROP_IMPL(efl_text_format_text_horizontal_align, efl_text_horizontal_align,
               HALIGN, double, 0.0)
TEXT_PROP_GET(efl_text_format_text_vertical_align, efl_text_vertical_align, double, 0.0)
TEXT_PROP_IMPL(efl_text_format_line_gap, efl_text_line_gap,
               LINE_GAP, double, 0.0)
TEXT_PROP_IMPL(efl_text_format_line_rel_gap, efl_text_line_rel_gap,
               LINE_REL_GAP, double, 0.0)
TEXT_PROP_IMPL(efl_text_format_tab_stops, efl_text_tab_stops,
               TAB_STOPS, int, 0)
TEXT_PROP_GET(efl_text_format_replacement_char, efl_text_replacement_char, const char *, NULL)

#undef TEXT_PROP_IMPL
#undef TEXT_PROP_GET

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_format_text_vertical_align_set(Eo *obj,
      void *_pd EINA_UNUSED, double value)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_vertical_align_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_VALIGN);
   /* every recalc would otherwise put the theme's back */
   pd->rp->typedata.text->valign_override = EINA_TRUE;
   efl_text_vertical_align_set(pd->rp->object, value);
}

/* A legacy textblock starts as a password one, which masks nothing until it
 * gets a replacement character. Password entries and legacy callers of
 * evas_object_textblock_replace_char_set() rely on that, so it is only undone
 * for what is asked through efl_part(). */
EOLIAN static void
_efl_canvas_layout_part_text_efl_text_format_password_set(Eo *obj,
      void *_pd EINA_UNUSED, Eina_Bool value)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_password_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_PASSWORD);
   pd->rp->typedata.text->password_override = EINA_TRUE;
   efl_text_password_set(pd->rp->object, value);
}

EOLIAN static Eina_Bool
_efl_canvas_layout_part_text_efl_text_format_password_get(const Eo *obj,
      void *_pd EINA_UNUSED)
{
   PROXY_DATA_GET(obj, pd);
   if (pd->rp->part->type == EDJE_PART_TYPE_TEXT) return EINA_FALSE;

   if ((!pd->rp->typedata.text->password_override) &&
       (!efl_text_replacement_char_get(pd->rp->object)))
     return EINA_FALSE;

   return efl_text_password_get(pd->rp->object);
}

EOLIAN static void
_efl_canvas_layout_part_text_efl_text_format_replacement_char_set(Eo *obj,
      void *_pd EINA_UNUSED, const char *value)
{
   PROXY_DATA_GET(obj, pd);
   if (_text_part_refuses(pd, "efl_text_replacement_char_set")) return;

   _user_text_prop_record(pd->ed, pd->part, EDJE_PART_TEXT_PROP_REPLACEMENT_CHAR);
   if (value && (!pd->rp->typedata.text->password_override) &&
       (pd->rp->part->entry_mode != EDJE_ENTRY_EDIT_MODE_PASSWORD) &&
       (!efl_text_replacement_char_get(pd->rp->object)))
     efl_text_password_set(pd->rp->object, EINA_FALSE);
   efl_text_replacement_char_set(pd->rp->object, value);
}

#include "efl_canvas_layout_part_text.eo.c"

