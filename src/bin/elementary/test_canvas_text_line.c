#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#include <Efl_Ui.h>
#include <Elementary.h>

static Eo *
_line_add(Eo *box, const char *text, Efl_Canvas_Text_Line_Effect effect)
{
   return efl_add(EFL_CANVAS_TEXT_LINE_CLASS, box,
                  efl_text_font_family_set(efl_added, "Sans"),
                  efl_text_font_size_set(efl_added, 24),
                  efl_text_set(efl_added, text),
                  efl_canvas_text_line_effect_set(efl_added, effect),
                  efl_gfx_color_set(efl_added, 220, 220, 220, 255),
                  efl_gfx_hint_weight_set(efl_added, 1, 0));
}

/* A canvas primitive carries no size hints, and a container that is told
   nothing gives it nothing: every line is drawn on top of the last. The
   object sizes itself to its text plus the room its effect needs, so that
   size is the minimum to hint. Call this once the effect is fully set. */
static void
_line_pack(Eo *box, Eo *line)
{
   efl_gfx_hint_size_min_set(line, efl_gfx_entity_size_get(line));
   efl_pack_end(box, line);
}

void
test_canvas_text_line(void *data EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Eo *win, *box, *plain, *shadow, *outline, *glow;
   Efl_Canvas_Text_Line_Metrics metrics;
   int l, r, t, b;
   char buf[200];

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_text_set(efl_added, "Efl.Canvas.Text_Line"),
                 efl_ui_win_autodel_set(efl_added, EINA_TRUE));

   box = efl_add(EFL_UI_BOX_CLASS, win,
                 efl_ui_layout_orientation_set(efl_added,
                                               EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
                 efl_content_set(win, efl_added));

   plain = _line_add(box, "plain", EFL_CANVAS_TEXT_LINE_EFFECT_PLAIN);
   _line_pack(box, plain);

   /* The effect and the direction the shadow falls are two properties here;
      the legacy style_set packed both into one value. */
   shadow = _line_add(box, "shadow", EFL_CANVAS_TEXT_LINE_EFFECT_SHADOW);
   efl_canvas_text_line_shadow_direction_set(shadow,
                                             EFL_CANVAS_TEXT_LINE_SHADOW_DIRECTION_BOTTOM_RIGHT);
   efl_canvas_text_line_shadow_color_set(shadow, 20, 20, 20, 255);
   _line_pack(box, shadow);

   outline = _line_add(box, "outline", EFL_CANVAS_TEXT_LINE_EFFECT_OUTLINE);
   efl_canvas_text_line_outline_color_set(outline, 200, 60, 60, 255);
   _line_pack(box, outline);

   glow = _line_add(box, "glow", EFL_CANVAS_TEXT_LINE_EFFECT_GLOW);
   efl_canvas_text_line_glow_color_set(glow, 60, 120, 220, 255);
   efl_canvas_text_line_glow_inner_color_set(glow, 220, 220, 255, 255);
   _line_pack(box, glow);

   metrics = efl_canvas_text_line_metrics_get(shadow);
   efl_canvas_text_line_style_padding_get(shadow, &l, &r, &t, &b);
   snprintf(buf, sizeof(buf),
            "\"shadow\" measures: ascent %d, descent %d, advance %d x %d,"
            " style padding %d %d %d %d",
            metrics.ascent, metrics.descent,
            metrics.horizontal_advance, metrics.vertical_advance,
            l, r, t, b);

   efl_add(EFL_UI_LABEL_CLASS, box,
           efl_text_set(efl_added, buf),
           efl_gfx_hint_weight_set(efl_added, 1, 0),
           efl_pack_end(box, efl_added));

   efl_gfx_entity_size_set(win, EINA_SIZE2D(480, 300));
}
