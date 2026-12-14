/* Legacy entry points for Efl.Canvas.Text_Line.
 *
 * Every evas_object_text_* symbol keeps its name, signature and behaviour. The
 * class behind them was renamed and its API reshaped; these bridge the two, so
 * nothing that was compiled against the old surface notices.
 */

/* the class used to be called Evas.Text */
EVAS_API const Efl_Class *
evas_text_class_get(void)
{
   return EFL_CANVAS_TEXT_LINE_CLASS;
}

EVAS_API void
evas_object_text_shadow_color_set(Evas_Text *obj, int r, int g, int b, int a)
{
   efl_canvas_text_line_shadow_color_set(obj, r, g, b, a);
}

EVAS_API void
evas_object_text_shadow_color_get(const Evas_Text *obj, int *r, int *g, int *b, int *a)
{
   efl_canvas_text_line_shadow_color_get(obj, r, g, b, a);
}

EVAS_API void
evas_object_text_glow2_color_set(Evas_Text *obj, int r, int g, int b, int a)
{
   efl_canvas_text_line_glow_inner_color_set(obj, r, g, b, a);
}

EVAS_API void
evas_object_text_glow2_color_get(const Evas_Text *obj, int *r, int *g, int *b, int *a)
{
   efl_canvas_text_line_glow_inner_color_get(obj, r, g, b, a);
}

EVAS_API void
evas_object_text_glow_color_set(Evas_Text *obj, int r, int g, int b, int a)
{
   efl_canvas_text_line_glow_color_set(obj, r, g, b, a);
}

EVAS_API void
evas_object_text_glow_color_get(const Evas_Text *obj, int *r, int *g, int *b, int *a)
{
   efl_canvas_text_line_glow_color_get(obj, r, g, b, a);
}

EVAS_API void
evas_object_text_outline_color_set(Evas_Text *obj, int r, int g, int b, int a)
{
   efl_canvas_text_line_outline_color_set(obj, r, g, b, a);
}

EVAS_API void
evas_object_text_outline_color_get(const Evas_Text *obj, int *r, int *g, int *b, int *a)
{
   efl_canvas_text_line_outline_color_get(obj, r, g, b, a);
}

EVAS_API void
evas_object_text_ellipsis_set(Evas_Text *obj, double ellipsis)
{
   efl_canvas_text_line_ellipsis_set(obj, ellipsis);
}

EVAS_API double
evas_object_text_ellipsis_get(const Evas_Text *obj)
{
   return efl_canvas_text_line_ellipsis_get(obj);
}

EVAS_API void
evas_object_text_bidi_delimiters_set(Evas_Text *obj, const char *delim)
{
   efl_canvas_text_line_bidi_delimiters_set(obj, delim);
}

EVAS_API const char *
evas_object_text_bidi_delimiters_get(const Evas_Text *obj)
{
   return efl_canvas_text_line_bidi_delimiters_get(obj);
}

/* Legacy packed the effect and the shadow direction into one value, and kept
 * whatever it was given. */
EVAS_API void
evas_object_text_style_set(Evas_Text *obj, Evas_Text_Style_Type style)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return;
   _text_line_style_set(obj, o, style);
}

EVAS_API Evas_Text_Style_Type
evas_object_text_style_get(const Evas_Text *obj)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return EVAS_TEXT_STYLE_PLAIN;
   return _text_line_style_get(obj, o);
}

EVAS_API void
evas_object_text_style_pad_get(const Evas_Text *obj, int *l, int *r, int *t, int *b)
{
   efl_canvas_text_line_style_padding_get(obj, l, r, t, b);
}

EVAS_API Efl_Text_Bidirectional_Type
evas_object_text_direction_get(const Evas_Text *obj)
{
   return efl_canvas_text_line_direction_get(obj);
}

EVAS_API int
evas_object_text_ascent_get(const Evas_Text *obj)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return 0;
   return _text_line_ascent_get(obj, o);
}

EVAS_API int
evas_object_text_descent_get(const Evas_Text *obj)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return 0;
   return _text_line_descent_get(obj, o);
}

EVAS_API int
evas_object_text_max_ascent_get(const Evas_Text *obj)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return 0;
   return _text_line_max_ascent_get(obj, o);
}

EVAS_API int
evas_object_text_max_descent_get(const Evas_Text *obj)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return 0;
   return _text_line_max_descent_get(obj, o);
}

EVAS_API int
evas_object_text_horiz_advance_get(const Evas_Text *obj)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return 0;
   return _text_line_horiz_advance_get(obj, o);
}

EVAS_API int
evas_object_text_vert_advance_get(const Evas_Text *obj)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return 0;
   return _text_line_vert_advance_get(obj, o);
}

EVAS_API int
evas_object_text_inset_get(const Evas_Text *obj)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return 0;
   return _text_line_inset_get(obj, o);
}

EVAS_API int
evas_object_text_last_up_to_pos(const Evas_Text *obj, int x, int y)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return -1;
   return _text_line_last_up_to_pos(obj, o, x, y);
}

EVAS_API int
evas_object_text_char_coords_get(const Evas_Text *obj, int x, int y, int *cx, int *cy, int *cw, int *ch)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return 0;
   return _text_line_char_coords_get(obj, o, x, y, cx, cy, cw, ch);
}

EVAS_API Eina_Bool
evas_object_text_char_pos_get(const Evas_Text *obj, int pos, int *cx, int *cy, int *cw, int *ch)
{
   Evas_Text_Data *o = efl_data_scope_safe_get(obj, MY_CLASS);

   if (!o) return EINA_FALSE;
   return _text_line_char_pos_get(obj, o, pos, cx, cy, cw, ch);
}

/* The Eo-level names. They are in no installed header, but they are exported
 * and programs may link against them.
 */
EVAS_API void
evas_obj_text_shadow_color_set(Eo *obj, int r, int g, int b, int a)
{
   efl_canvas_text_line_shadow_color_set(obj, r, g, b, a);
}

EVAS_API void
evas_obj_text_shadow_color_get(const Eo *obj, int *r, int *g, int *b, int *a)
{
   efl_canvas_text_line_shadow_color_get(obj, r, g, b, a);
}

EVAS_API void
evas_obj_text_glow2_color_set(Eo *obj, int r, int g, int b, int a)
{
   efl_canvas_text_line_glow_inner_color_set(obj, r, g, b, a);
}

EVAS_API void
evas_obj_text_glow2_color_get(const Eo *obj, int *r, int *g, int *b, int *a)
{
   efl_canvas_text_line_glow_inner_color_get(obj, r, g, b, a);
}

EVAS_API void
evas_obj_text_glow_color_set(Eo *obj, int r, int g, int b, int a)
{
   efl_canvas_text_line_glow_color_set(obj, r, g, b, a);
}

EVAS_API void
evas_obj_text_glow_color_get(const Eo *obj, int *r, int *g, int *b, int *a)
{
   efl_canvas_text_line_glow_color_get(obj, r, g, b, a);
}

EVAS_API void
evas_obj_text_outline_color_set(Eo *obj, int r, int g, int b, int a)
{
   efl_canvas_text_line_outline_color_set(obj, r, g, b, a);
}

EVAS_API void
evas_obj_text_outline_color_get(const Eo *obj, int *r, int *g, int *b, int *a)
{
   efl_canvas_text_line_outline_color_get(obj, r, g, b, a);
}

EVAS_API void
evas_obj_text_ellipsis_set(Eo *obj, double ellipsis)
{
   efl_canvas_text_line_ellipsis_set(obj, ellipsis);
}

EVAS_API double
evas_obj_text_ellipsis_get(const Eo *obj)
{
   return efl_canvas_text_line_ellipsis_get(obj);
}

EVAS_API void
evas_obj_text_bidi_delimiters_set(Eo *obj, const char *delim)
{
   efl_canvas_text_line_bidi_delimiters_set(obj, delim);
}

EVAS_API const char *
evas_obj_text_bidi_delimiters_get(const Eo *obj)
{
   return efl_canvas_text_line_bidi_delimiters_get(obj);
}

EVAS_API void
evas_obj_text_style_set(Eo *obj, Evas_Text_Style_Type style)
{
   evas_object_text_style_set(obj, style);
}

EVAS_API Evas_Text_Style_Type
evas_obj_text_style_get(const Eo *obj)
{
   return evas_object_text_style_get(obj);
}

EVAS_API void
evas_obj_text_style_pad_get(const Eo *obj, int *l, int *r, int *t, int *b)
{
   efl_canvas_text_line_style_padding_get(obj, l, r, t, b);
}

EVAS_API Efl_Text_Bidirectional_Type
evas_obj_text_direction_get(const Eo *obj)
{
   return efl_canvas_text_line_direction_get(obj);
}

EVAS_API int
evas_obj_text_ascent_get(const Eo *obj)
{
   return efl_canvas_text_line_metrics_get(obj).ascent;
}

EVAS_API int
evas_obj_text_descent_get(const Eo *obj)
{
   return efl_canvas_text_line_metrics_get(obj).descent;
}

EVAS_API int
evas_obj_text_max_ascent_get(const Eo *obj)
{
   return efl_canvas_text_line_metrics_get(obj).max_ascent;
}

EVAS_API int
evas_obj_text_max_descent_get(const Eo *obj)
{
   return efl_canvas_text_line_metrics_get(obj).max_descent;
}

EVAS_API int
evas_obj_text_horiz_advance_get(const Eo *obj)
{
   return efl_canvas_text_line_metrics_get(obj).horizontal_advance;
}

EVAS_API int
evas_obj_text_vert_advance_get(const Eo *obj)
{
   return efl_canvas_text_line_metrics_get(obj).vertical_advance;
}

EVAS_API int
evas_obj_text_inset_get(const Eo *obj)
{
   return efl_canvas_text_line_metrics_get(obj).inset;
}

EVAS_API int
evas_obj_text_last_up_to_pos(const Eo *obj, int x, int y)
{
   return evas_object_text_last_up_to_pos(obj, x, y);
}

EVAS_API int
evas_obj_text_char_coords_get(const Eo *obj, int x, int y, int *cx, int *cy, int *cw, int *ch)
{
   return evas_object_text_char_coords_get(obj, x, y, cx, cy, cw, ch);
}

EVAS_API Eina_Bool
evas_obj_text_char_pos_get(const Eo *obj, int pos, int *cx, int *cy, int *cw, int *ch)
{
   return evas_object_text_char_pos_get(obj, pos, cx, cy, cw, ch);
}
