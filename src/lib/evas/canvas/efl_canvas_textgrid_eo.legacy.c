static_assert((int) EFL_CANVAS_TEXTGRID_PALETTE_STANDARD == (int) EVAS_TEXTGRID_PALETTE_STANDARD,
              "textgrid palette enums must agree");
static_assert((int) EFL_CANVAS_TEXTGRID_PALETTE_EXTENDED == (int) EVAS_TEXTGRID_PALETTE_EXTENDED,
              "textgrid palette enums must agree");

/* "None", and anything else that is not one of the two palettes, names no
 * palette: the legacy calls ignored it, so this says so.
 */
static Eina_Bool
_palette_from_legacy(Evas_Textgrid_Palette pal, Efl_Canvas_Textgrid_Palette *palette)
{
   if ((pal != EVAS_TEXTGRID_PALETTE_STANDARD) && (pal != EVAS_TEXTGRID_PALETTE_EXTENDED))
     return EINA_FALSE;

   *palette = (Efl_Canvas_Textgrid_Palette) pal;
   return EINA_TRUE;
}

EVAS_API void
evas_obj_textgrid_supported_font_styles_set(Eo *obj EINA_UNUSED, Evas_Textgrid_Font_Style styles EINA_UNUSED)
{
   /* Never did anything: the setter was empty and the getter always answered
    * "normal". Kept so the symbol does not vanish. */
}

EVAS_API Evas_Textgrid_Font_Style
evas_obj_textgrid_supported_font_styles_get(const Eo *obj EINA_UNUSED)
{
   return EVAS_TEXTGRID_FONT_STYLE_NORMAL;
}

EVAS_API void
evas_obj_textgrid_grid_size_set(Eo *obj, int w, int h)
{
   efl_canvas_textgrid_grid_size_set(obj, EINA_SIZE2D(w, h));
}

EVAS_API void
evas_obj_textgrid_grid_size_get(const Eo *obj, int *w, int *h)
{
   Eina_Size2D sz = efl_canvas_textgrid_grid_size_get(obj);

   if (w) *w = sz.w;
   if (h) *h = sz.h;
}

EVAS_API void
evas_obj_textgrid_cell_size_get(const Eo *obj, int *width, int *height)
{
   Eina_Size2D sz = efl_canvas_textgrid_cell_size_get(obj);

   if (width) *width = sz.w;
   if (height) *height = sz.h;
}

EVAS_API void
evas_obj_textgrid_update_add(Eo *obj, int x, int y, int w, int h)
{
   efl_canvas_textgrid_cells_update(obj, x, y, w, h);
}

EVAS_API void
evas_obj_textgrid_cellrow_set(Eo *obj EINA_UNUSED, int y EINA_UNUSED,
                              const Evas_Textgrid_Cell *row EINA_UNUSED)
{
   /* Always was validation and nothing else: the row returned by cellrow_get
    * is the grid's own storage, so there is nothing to write back. */
}

EVAS_API Evas_Textgrid_Cell *
evas_obj_textgrid_cellrow_get(const Eo *obj, int y)
{
   Eina_Rw_Slice slice = efl_canvas_textgrid_cell_row_get((Eo *)obj, y);

   return slice.mem;
}

EVAS_API void
evas_obj_textgrid_palette_set(Eo *obj, Evas_Textgrid_Palette pal, int idx, int r, int g, int b, int a)
{
   Efl_Canvas_Textgrid_Palette palette;

   if (!_palette_from_legacy(pal, &palette)) return;
   efl_canvas_textgrid_palette_set(obj, palette, idx, r, g, b, a);
}

EVAS_API void
evas_obj_textgrid_palette_get(const Eo *obj, Evas_Textgrid_Palette pal, int idx, int *r, int *g, int *b, int *a)
{
   Efl_Canvas_Textgrid_Palette palette;

   if (!_palette_from_legacy(pal, &palette)) return;
   efl_canvas_textgrid_palette_get((Eo *)obj, palette, idx, r, g, b, a);
}

EVAS_API void
evas_object_textgrid_supported_font_styles_set(Evas_Textgrid *obj EINA_UNUSED, Evas_Textgrid_Font_Style styles EINA_UNUSED)
{
}

EVAS_API Evas_Textgrid_Font_Style
evas_object_textgrid_supported_font_styles_get(const Evas_Textgrid *obj EINA_UNUSED)
{
   return EVAS_TEXTGRID_FONT_STYLE_NORMAL;
}

EVAS_API void
evas_object_textgrid_size_set(Evas_Textgrid *obj, int w, int h)
{
   efl_canvas_textgrid_grid_size_set(obj, EINA_SIZE2D(w, h));
}

EVAS_API void
evas_object_textgrid_size_get(const Evas_Textgrid *obj, int *w, int *h)
{
   Eina_Size2D sz = efl_canvas_textgrid_grid_size_get(obj);

   if (w) *w = sz.w;
   if (h) *h = sz.h;
}

EVAS_API void
evas_object_textgrid_cell_size_get(const Evas_Textgrid *obj, int *width, int *height)
{
   Eina_Size2D sz = efl_canvas_textgrid_cell_size_get(obj);

   if (width) *width = sz.w;
   if (height) *height = sz.h;
}

EVAS_API void
evas_object_textgrid_update_add(Evas_Textgrid *obj, int x, int y, int w, int h)
{
   efl_canvas_textgrid_cells_update(obj, x, y, w, h);
}

EVAS_API void
evas_object_textgrid_cellrow_set(Evas_Textgrid *obj EINA_UNUSED, int y EINA_UNUSED,
                                 const Evas_Textgrid_Cell *row EINA_UNUSED)
{
   /* Always was validation and nothing else: the row returned by cellrow_get
    * is the grid's own storage, so there is nothing to write back. */
}

EVAS_API Evas_Textgrid_Cell *
evas_object_textgrid_cellrow_get(const Evas_Textgrid *obj, int y)
{
   Eina_Rw_Slice slice = efl_canvas_textgrid_cell_row_get((Eo *)obj, y);

   return slice.mem;
}

EVAS_API void
evas_object_textgrid_palette_set(Evas_Textgrid *obj, Evas_Textgrid_Palette pal, int idx, int r, int g, int b, int a)
{
   Efl_Canvas_Textgrid_Palette palette;

   if (!_palette_from_legacy(pal, &palette)) return;
   efl_canvas_textgrid_palette_set(obj, palette, idx, r, g, b, a);
}

EVAS_API void
evas_object_textgrid_palette_get(const Evas_Textgrid *obj, Evas_Textgrid_Palette pal, int idx, int *r, int *g, int *b, int *a)
{
   Efl_Canvas_Textgrid_Palette palette;

   if (!_palette_from_legacy(pal, &palette)) return;
   efl_canvas_textgrid_palette_get((Eo *)obj, palette, idx, r, g, b, a);
}

/* ABI compat: old class name before Eolian migration */
EVAS_API const Efl_Class *
evas_textgrid_class_get(void)
{
   return efl_canvas_textgrid_class_get();
}
