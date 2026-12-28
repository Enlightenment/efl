#include "edje_private.h"
#include "edje_part_helper.h"
#define MY_CLASS EFL_CANVAS_LAYOUT_PART_INVALID_CLASS

PROXY_IMPLEMENTATION(invalid, MY_CLASS, EINA_FALSE)
#undef PROXY_IMPLEMENTATION

static void
_edje_part_invalid_call(const Eo *proxy, const char *function)
{
   PROXY_DATA_GET(proxy, pd);

   WRN("No such part '%s' in group '%s' in call to %s(). Ignored.",
       pd->part, pd->ed ? pd->ed->group : NULL, function);
   efl_event_callback_call(pd->obj, EFL_LAYOUT_EVENT_PART_INVALID, (void *) pd->part);
}

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-parameter"

#define EDJE_PART_INVALID_VOID(api, impl, ...) \
   EOLIAN static void impl(Eo *proxy, void *_pd EINA_UNUSED, ## __VA_ARGS__) { _edje_part_invalid_call(proxy, #api); }

#define EDJE_PART_INVALID_VOID_CONST(api, impl, ...) \
   EOLIAN static void impl(const Eo *proxy, void *_pd EINA_UNUSED, ## __VA_ARGS__) { _edje_part_invalid_call(proxy, #api); }

#define EDJE_PART_INVALID(type, ret, api, impl, ...) \
   EOLIAN static type impl(Eo *proxy, void *_pd EINA_UNUSED, ## __VA_ARGS__) { _edje_part_invalid_call(proxy, #api); return (type)ret; }

#define EDJE_PART_INVALID_CONST(type, ret, api, impl, ...) \
   EOLIAN static type impl(const Eo *proxy, void *_pd EINA_UNUSED, ## __VA_ARGS__) { _edje_part_invalid_call(proxy, #api); return (type)ret; }

EOLIAN static void
_efl_canvas_layout_part_invalid_efl_canvas_layout_part_state_get(const Eo *proxy, void *_pd EINA_UNUSED, const char **state, double *val)
{
   if (state) *state = "";
   if (val) *val = 0.0;
}

EOLIAN static Efl_Canvas_Layout_Part_Type
_efl_canvas_layout_part_invalid_efl_canvas_layout_part_type_provider_part_type_get(const Eo *proxy EINA_UNUSED, void *_pd EINA_UNUSED)
{
   return EFL_CANVAS_LAYOUT_PART_TYPE_NONE;
}

EDJE_PART_INVALID(Eina_Bool, 0, efl_ui_drag_value_set, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_value_set, double dx, double dy)
EDJE_PART_INVALID_CONST(Eina_Bool, 0, efl_ui_drag_value_get, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_value_get, double *dx, double *dy)
EDJE_PART_INVALID(Eina_Bool, 0, efl_ui_drag_size_set, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_size_set, double dw, double dh)
EDJE_PART_INVALID_CONST(Eina_Bool, 0, efl_ui_drag_size_get, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_size_get, double *dw, double *dh)
EDJE_PART_INVALID_CONST(Efl_Ui_Drag_Dir, 0, efl_ui_drag_dir_get, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_dir_get)
EDJE_PART_INVALID(Eina_Bool, 0, efl_ui_drag_step_set, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_step_set, double dx, double dy)
EDJE_PART_INVALID_CONST(Eina_Bool, 0, efl_ui_drag_step_get, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_step_get, double *dx, double *dy)
EDJE_PART_INVALID(Eina_Bool, 0, efl_ui_drag_step_move, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_step_move, double dx, double dy)
EDJE_PART_INVALID(Eina_Bool, 0, efl_ui_drag_page_set, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_page_set, double dx, double dy)
EDJE_PART_INVALID_CONST(Eina_Bool, 0, efl_ui_drag_page_get, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_page_get, double *dx, double *dy)
EDJE_PART_INVALID(Eina_Bool, 0, efl_ui_drag_page_move, _efl_canvas_layout_part_invalid_efl_ui_drag_drag_page_move, double dx, double dy)
EDJE_PART_INVALID(Eina_Bool, 0, efl_content_set, _efl_canvas_layout_part_invalid_efl_content_content_set, Efl_Gfx_Entity *content)
EDJE_PART_INVALID_CONST(Eo *, 0, efl_content_get, _efl_canvas_layout_part_invalid_efl_content_content_get)
EDJE_PART_INVALID(Eo *, 0, efl_content_unset, _efl_canvas_layout_part_invalid_efl_content_content_unset)
EDJE_PART_INVALID_VOID(efl_text_set, _efl_canvas_layout_part_invalid_efl_text_text_set, const char *text)
EDJE_PART_INVALID_CONST(const char *, 0, efl_text_get, _efl_canvas_layout_part_invalid_efl_text_text_get)
EDJE_PART_INVALID_VOID(efl_text_markup_set, _efl_canvas_layout_part_invalid_efl_text_markup_markup_set, const char *text)
EDJE_PART_INVALID_CONST(const char *, 0, efl_text_markup_get, _efl_canvas_layout_part_invalid_efl_text_markup_markup_get)
EDJE_PART_INVALID(Eina_Iterator *, 0, efl_content_iterate, _efl_canvas_layout_part_invalid_efl_container_content_iterate)
EDJE_PART_INVALID(int, 0, efl_content_count, _efl_canvas_layout_part_invalid_efl_container_content_count)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_clear, _efl_canvas_layout_part_invalid_efl_pack_pack_clear)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_unpack_all, _efl_canvas_layout_part_invalid_efl_pack_unpack_all)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_unpack, _efl_canvas_layout_part_invalid_efl_pack_unpack, Efl_Gfx_Entity *subobj)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack, _efl_canvas_layout_part_invalid_efl_pack_pack, Efl_Gfx_Entity *subobj)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_begin, _efl_canvas_layout_part_invalid_efl_pack_linear_pack_begin, Efl_Gfx_Entity *subobj)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_end, _efl_canvas_layout_part_invalid_efl_pack_linear_pack_end, Efl_Gfx_Entity *subobj)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_before, _efl_canvas_layout_part_invalid_efl_pack_linear_pack_before, Efl_Gfx_Entity *subobj, const Efl_Gfx_Entity *existing)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_after, _efl_canvas_layout_part_invalid_efl_pack_linear_pack_after, Efl_Gfx_Entity *subobj, const Efl_Gfx_Entity *existing)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_at, _efl_canvas_layout_part_invalid_efl_pack_linear_pack_at, Efl_Gfx_Entity *subobj, int index)
EDJE_PART_INVALID(Efl_Gfx_Entity *, 0, efl_pack_content_get, _efl_canvas_layout_part_invalid_efl_pack_linear_pack_content_get, int index)
EDJE_PART_INVALID(Efl_Gfx_Entity *, 0, efl_pack_unpack_at, _efl_canvas_layout_part_invalid_efl_pack_linear_pack_unpack_at, int index)
EDJE_PART_INVALID(int, 0, efl_pack_index_get, _efl_canvas_layout_part_invalid_efl_pack_linear_pack_index_get, const Efl_Gfx_Entity *subobj)
EDJE_PART_INVALID_CONST(Efl_Ui_Layout_Orientation, 0, efl_ui_layout_orientation_get, _efl_canvas_layout_part_invalid_efl_ui_layout_orientable_orientation_get)
EDJE_PART_INVALID(Eina_Bool, 0, efl_pack_table, _efl_canvas_layout_part_invalid_efl_pack_table_pack_table, Efl_Gfx_Entity *subobj, int col, int row, int colspan, int rowspan)
EDJE_PART_INVALID(Efl_Gfx_Entity *, 0, efl_pack_table_content_get, _efl_canvas_layout_part_invalid_efl_pack_table_table_content_get, int col, int row)
EDJE_PART_INVALID(Eina_Iterator *, 0, efl_pack_table_contents_get, _efl_canvas_layout_part_invalid_efl_pack_table_table_contents_get, int col, int row, Eina_Bool below)
EDJE_PART_INVALID_CONST(Eina_Bool, 0, efl_pack_table_cell_column_get, _efl_canvas_layout_part_invalid_efl_pack_table_table_cell_column_get, Efl_Gfx_Entity *subobj, int *col, int *colspan)
EDJE_PART_INVALID_VOID(efl_pack_table_cell_column_set, _efl_canvas_layout_part_invalid_efl_pack_table_table_cell_column_set, Efl_Gfx_Entity *subobj, int col, int colspan)
EDJE_PART_INVALID_CONST(Eina_Bool, 0, efl_pack_table_cell_row_get, _efl_canvas_layout_part_invalid_efl_pack_table_table_cell_row_get, Efl_Gfx_Entity *subobj, int *row, int *rowspan)
EDJE_PART_INVALID_VOID(efl_pack_table_cell_row_set, _efl_canvas_layout_part_invalid_efl_pack_table_table_cell_row_set, Efl_Gfx_Entity *subobj, int row, int rowspan)
EDJE_PART_INVALID_VOID_CONST(efl_pack_table_size_get, _efl_canvas_layout_part_invalid_efl_pack_table_table_size_get, int *cols, int *rows)
EDJE_PART_INVALID_CONST(int, 0, efl_pack_table_columns_get, _efl_canvas_layout_part_invalid_efl_pack_table_table_columns_get)
EDJE_PART_INVALID_CONST(int, 0, efl_pack_table_rows_get, _efl_canvas_layout_part_invalid_efl_pack_table_table_rows_get)
/* The setters complain like everything else here. A real table part refuses
   them because its shape is the theme's; this one refuses them because there
   is no part. */
EDJE_PART_INVALID_VOID(efl_pack_table_size_set, _efl_canvas_layout_part_invalid_efl_pack_table_table_size_set, int cols, int rows)
EDJE_PART_INVALID_VOID(efl_pack_table_columns_set, _efl_canvas_layout_part_invalid_efl_pack_table_table_columns_set, int cols)
EDJE_PART_INVALID_VOID(efl_pack_table_rows_set, _efl_canvas_layout_part_invalid_efl_pack_table_table_rows_set, int rows)

EDJE_PART_INVALID_VOID(efl_text_background_type_set, _efl_canvas_layout_part_invalid_efl_text_style_text_background_type_set, Efl_Text_Style_Background_Type value)
EDJE_PART_INVALID_CONST(Efl_Text_Style_Background_Type, 0, efl_text_background_type_get, _efl_canvas_layout_part_invalid_efl_text_style_text_background_type_get)
EDJE_PART_INVALID_VOID(efl_text_underline_type_set, _efl_canvas_layout_part_invalid_efl_text_style_text_underline_type_set, Efl_Text_Style_Underline_Type value)
EDJE_PART_INVALID_CONST(Efl_Text_Style_Underline_Type, 0, efl_text_underline_type_get, _efl_canvas_layout_part_invalid_efl_text_style_text_underline_type_get)
EDJE_PART_INVALID_VOID(efl_text_underline_height_set, _efl_canvas_layout_part_invalid_efl_text_style_text_underline_height_set, double value)
EDJE_PART_INVALID_CONST(double, 0, efl_text_underline_height_get, _efl_canvas_layout_part_invalid_efl_text_style_text_underline_height_get)
EDJE_PART_INVALID_VOID(efl_text_underline_dashed_width_set, _efl_canvas_layout_part_invalid_efl_text_style_text_underline_dashed_width_set, int value)
EDJE_PART_INVALID_CONST(int, 0, efl_text_underline_dashed_width_get, _efl_canvas_layout_part_invalid_efl_text_style_text_underline_dashed_width_get)
EDJE_PART_INVALID_VOID(efl_text_underline_dashed_gap_set, _efl_canvas_layout_part_invalid_efl_text_style_text_underline_dashed_gap_set, int value)
EDJE_PART_INVALID_CONST(int, 0, efl_text_underline_dashed_gap_get, _efl_canvas_layout_part_invalid_efl_text_style_text_underline_dashed_gap_get)
EDJE_PART_INVALID_VOID(efl_text_strikethrough_type_set, _efl_canvas_layout_part_invalid_efl_text_style_text_strikethrough_type_set, Efl_Text_Style_Strikethrough_Type value)
EDJE_PART_INVALID_CONST(Efl_Text_Style_Strikethrough_Type, 0, efl_text_strikethrough_type_get, _efl_canvas_layout_part_invalid_efl_text_style_text_strikethrough_type_get)
EDJE_PART_INVALID_VOID(efl_text_effect_type_set, _efl_canvas_layout_part_invalid_efl_text_style_text_effect_type_set, Efl_Text_Style_Effect_Type value)
EDJE_PART_INVALID_CONST(Efl_Text_Style_Effect_Type, 0, efl_text_effect_type_get, _efl_canvas_layout_part_invalid_efl_text_style_text_effect_type_get)
EDJE_PART_INVALID_VOID(efl_text_shadow_direction_set, _efl_canvas_layout_part_invalid_efl_text_style_text_shadow_direction_set, Efl_Text_Style_Shadow_Direction value)
EDJE_PART_INVALID_CONST(Efl_Text_Style_Shadow_Direction, 0, efl_text_shadow_direction_get, _efl_canvas_layout_part_invalid_efl_text_style_text_shadow_direction_get)
EDJE_PART_INVALID_VOID(efl_text_gfx_filter_set, _efl_canvas_layout_part_invalid_efl_text_style_text_gfx_filter_set, const char *value)
EDJE_PART_INVALID_CONST(const char *, 0, efl_text_gfx_filter_get, _efl_canvas_layout_part_invalid_efl_text_style_text_gfx_filter_get)
EDJE_PART_INVALID_VOID(efl_text_font_family_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_family_set, const char *value)
EDJE_PART_INVALID_CONST(const char *, 0, efl_text_font_family_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_family_get)
EDJE_PART_INVALID_VOID(efl_text_font_size_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_size_set, Efl_Font_Size value)
EDJE_PART_INVALID_CONST(Efl_Font_Size, 0, efl_text_font_size_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_size_get)
EDJE_PART_INVALID_VOID(efl_text_font_source_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_source_set, const char *value)
EDJE_PART_INVALID_CONST(const char *, 0, efl_text_font_source_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_source_get)
EDJE_PART_INVALID_VOID(efl_text_font_fallbacks_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_fallbacks_set, const char *value)
EDJE_PART_INVALID_CONST(const char *, 0, efl_text_font_fallbacks_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_fallbacks_get)
EDJE_PART_INVALID_VOID(efl_text_font_weight_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_weight_set, Efl_Text_Font_Weight value)
EDJE_PART_INVALID_CONST(Efl_Text_Font_Weight, 0, efl_text_font_weight_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_weight_get)
EDJE_PART_INVALID_VOID(efl_text_font_slant_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_slant_set, Efl_Text_Font_Slant value)
EDJE_PART_INVALID_CONST(Efl_Text_Font_Slant, 0, efl_text_font_slant_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_slant_get)
EDJE_PART_INVALID_VOID(efl_text_font_width_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_width_set, Efl_Text_Font_Width value)
EDJE_PART_INVALID_CONST(Efl_Text_Font_Width, 0, efl_text_font_width_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_width_get)
EDJE_PART_INVALID_VOID(efl_text_font_lang_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_lang_set, const char *value)
EDJE_PART_INVALID_CONST(const char *, 0, efl_text_font_lang_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_lang_get)
EDJE_PART_INVALID_VOID(efl_text_font_bitmap_scalable_set, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_bitmap_scalable_set, Efl_Text_Font_Bitmap_Scalable value)
EDJE_PART_INVALID_CONST(Efl_Text_Font_Bitmap_Scalable, 0, efl_text_font_bitmap_scalable_get, _efl_canvas_layout_part_invalid_efl_text_font_properties_font_bitmap_scalable_get)
EDJE_PART_INVALID_VOID(efl_text_ellipsis_set, _efl_canvas_layout_part_invalid_efl_text_format_ellipsis_set, double value)
EDJE_PART_INVALID_CONST(double, 0, efl_text_ellipsis_get, _efl_canvas_layout_part_invalid_efl_text_format_ellipsis_get)
EDJE_PART_INVALID_VOID(efl_text_wrap_set, _efl_canvas_layout_part_invalid_efl_text_format_wrap_set, Efl_Text_Format_Wrap value)
EDJE_PART_INVALID_CONST(Efl_Text_Format_Wrap, 0, efl_text_wrap_get, _efl_canvas_layout_part_invalid_efl_text_format_wrap_get)
EDJE_PART_INVALID_VOID(efl_text_multiline_set, _efl_canvas_layout_part_invalid_efl_text_format_multiline_set, Eina_Bool value)
EDJE_PART_INVALID_CONST(Eina_Bool, 0, efl_text_multiline_get, _efl_canvas_layout_part_invalid_efl_text_format_multiline_get)
EDJE_PART_INVALID_VOID(efl_text_horizontal_align_auto_type_set, _efl_canvas_layout_part_invalid_efl_text_format_text_horizontal_align_auto_type_set, Efl_Text_Format_Horizontal_Alignment_Auto_Type value)
EDJE_PART_INVALID_CONST(Efl_Text_Format_Horizontal_Alignment_Auto_Type, 0, efl_text_horizontal_align_auto_type_get, _efl_canvas_layout_part_invalid_efl_text_format_text_horizontal_align_auto_type_get)
EDJE_PART_INVALID_VOID(efl_text_horizontal_align_set, _efl_canvas_layout_part_invalid_efl_text_format_text_horizontal_align_set, double value)
EDJE_PART_INVALID_CONST(double, 0, efl_text_horizontal_align_get, _efl_canvas_layout_part_invalid_efl_text_format_text_horizontal_align_get)
EDJE_PART_INVALID_VOID(efl_text_vertical_align_set, _efl_canvas_layout_part_invalid_efl_text_format_text_vertical_align_set, double value)
EDJE_PART_INVALID_CONST(double, 0, efl_text_vertical_align_get, _efl_canvas_layout_part_invalid_efl_text_format_text_vertical_align_get)
EDJE_PART_INVALID_VOID(efl_text_line_gap_set, _efl_canvas_layout_part_invalid_efl_text_format_line_gap_set, double value)
EDJE_PART_INVALID_CONST(double, 0, efl_text_line_gap_get, _efl_canvas_layout_part_invalid_efl_text_format_line_gap_get)
EDJE_PART_INVALID_VOID(efl_text_line_rel_gap_set, _efl_canvas_layout_part_invalid_efl_text_format_line_rel_gap_set, double value)
EDJE_PART_INVALID_CONST(double, 0, efl_text_line_rel_gap_get, _efl_canvas_layout_part_invalid_efl_text_format_line_rel_gap_get)
EDJE_PART_INVALID_VOID(efl_text_tab_stops_set, _efl_canvas_layout_part_invalid_efl_text_format_tab_stops_set, int value)
EDJE_PART_INVALID_CONST(int, 0, efl_text_tab_stops_get, _efl_canvas_layout_part_invalid_efl_text_format_tab_stops_get)
EDJE_PART_INVALID_VOID(efl_text_password_set, _efl_canvas_layout_part_invalid_efl_text_format_password_set, Eina_Bool value)
EDJE_PART_INVALID_CONST(Eina_Bool, 0, efl_text_password_get, _efl_canvas_layout_part_invalid_efl_text_format_password_get)
EDJE_PART_INVALID_VOID(efl_text_replacement_char_set, _efl_canvas_layout_part_invalid_efl_text_format_replacement_char_set, const char *value)
EDJE_PART_INVALID_CONST(const char *, 0, efl_text_replacement_char_get, _efl_canvas_layout_part_invalid_efl_text_format_replacement_char_get)

#define EDJE_PART_INVALID_COLOR(x) \
   EDJE_PART_INVALID_VOID(efl_ ##x ##_color_set, _efl_canvas_layout_part_invalid_efl_text_style_ ##x ##_color_set, unsigned char r, unsigned char g, unsigned char b, unsigned char a) \
   EOLIAN static void \
   _efl_canvas_layout_part_invalid_efl_text_style_ ##x ##_color_get(const Eo *proxy, void *_pd EINA_UNUSED, \
         unsigned char *r, unsigned char *g, unsigned char *b, unsigned char *a) \
   { \
      if (r) *r = 0; \
      if (g) *g = 0; \
      if (b) *b = 0; \
      if (a) *a = 0; \
      _edje_part_invalid_call(proxy, "efl_" #x "_color_get"); \
   }

EDJE_PART_INVALID_COLOR(text_background)
EDJE_PART_INVALID_COLOR(text_glow)
EDJE_PART_INVALID_COLOR(text_secondary_glow)
EDJE_PART_INVALID_COLOR(text)
EDJE_PART_INVALID_COLOR(text_outline)
EDJE_PART_INVALID_COLOR(text_shadow)
EDJE_PART_INVALID_COLOR(text_strikethrough)
EDJE_PART_INVALID_COLOR(text_underline)
EDJE_PART_INVALID_COLOR(text_secondary_underline)
EDJE_PART_INVALID_COLOR(text_underline_dashed)


#pragma GCC diagnostic pop

#include "efl_canvas_layout_part_invalid.eo.c"
