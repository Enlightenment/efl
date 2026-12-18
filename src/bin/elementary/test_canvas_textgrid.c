#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#include <Efl_Ui.h>
#include <Elementary.h>

#define GRID_W 52
#define GRID_H 10

/* Palette entries, as a terminal would use them. */
#define PAL_BG      0
#define PAL_FG      1
#define PAL_GREEN   2
#define PAL_YELLOW  3
#define PAL_BLUE    4

static void
_row_write(Eo *tg, int row, const char *text, unsigned char fg,
           unsigned char bg, Efl_Canvas_Textgrid_Attribute attributes)
{
   Eina_Rw_Slice slice = efl_canvas_textgrid_cell_row_get(tg, row);
   Efl_Canvas_Textgrid_Cell *cells = slice.mem;
   size_t len, text_len, i;

   if (!cells) return;

   text_len = strlen(text);
   len = slice.len / sizeof(Efl_Canvas_Textgrid_Cell);
   for (i = 0; i < len; i++)
     {
        cells[i].codepoint = (i < text_len) ? (uint32_t)text[i] : ' ';
        cells[i].fg = fg;
        cells[i].bg = bg;
        cells[i].attributes = (i < text_len) ? attributes
                                             : EFL_CANVAS_TEXTGRID_ATTRIBUTE_NONE;
     }

   /* Taking the row does not mark it as changed. */
   efl_canvas_textgrid_cells_update(tg, 0, row, (int)len, 1);
}

void
test_canvas_textgrid(void *data EINA_UNUSED, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Eo *win, *box, *tg;
   Eina_Size2D cell;
   Efl_Canvas_Textgrid_Cell one;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_text_set(efl_added, "Efl.Canvas.Textgrid"),
                 efl_ui_win_autodel_set(efl_added, EINA_TRUE));

   box = efl_add(EFL_UI_BOX_CLASS, win,
                 efl_ui_layout_orientation_set(efl_added,
                                               EFL_UI_LAYOUT_ORIENTATION_VERTICAL),
                 efl_content_set(win, efl_added));

   efl_add(EFL_UI_LABEL_CLASS, box,
           efl_text_set(efl_added, "A grid of fixed-width cells: what a terminal draws into."),
           efl_gfx_hint_weight_set(efl_added, 1, 0),
           efl_pack_end(box, efl_added));

   /* The cell size follows the font, so the font comes first. */
   tg = efl_add(EFL_CANVAS_TEXTGRID_CLASS, box,
                efl_text_font_family_set(efl_added, "Mono"),
                efl_text_font_size_set(efl_added, 12));

   efl_canvas_textgrid_grid_size_set(tg, EINA_SIZE2D(GRID_W, GRID_H));

   efl_canvas_textgrid_palette_set(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD,
                                   PAL_BG, 24, 24, 32, 255);
   efl_canvas_textgrid_palette_set(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD,
                                   PAL_FG, 220, 220, 220, 255);
   efl_canvas_textgrid_palette_set(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD,
                                   PAL_GREEN, 96, 220, 96, 255);
   efl_canvas_textgrid_palette_set(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD,
                                   PAL_YELLOW, 230, 200, 80, 255);
   efl_canvas_textgrid_palette_set(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD,
                                   PAL_BLUE, 70, 110, 200, 255);

   _row_write(tg, 0, " efl@enlightenment ~ %", PAL_FG, PAL_BLUE,
              EFL_CANVAS_TEXTGRID_ATTRIBUTE_BOLD);
   _row_write(tg, 1, "", PAL_FG, PAL_BG, EFL_CANVAS_TEXTGRID_ATTRIBUTE_NONE);
   _row_write(tg, 2, "$ ls src/lib/evas/canvas", PAL_FG, PAL_BG,
              EFL_CANVAS_TEXTGRID_ATTRIBUTE_NONE);
   _row_write(tg, 3, "efl_canvas_textgrid.c   efl_canvas_text_line.c", PAL_GREEN, PAL_BG,
              EFL_CANVAS_TEXTGRID_ATTRIBUTE_NONE);
   _row_write(tg, 4, "efl_canvas_textblock.c  efl_canvas_image.c", PAL_GREEN, PAL_BG,
              EFL_CANVAS_TEXTGRID_ATTRIBUTE_NONE);
   _row_write(tg, 5, "", PAL_FG, PAL_BG, EFL_CANVAS_TEXTGRID_ATTRIBUTE_NONE);
   _row_write(tg, 6, "bold", PAL_YELLOW, PAL_BG,
              EFL_CANVAS_TEXTGRID_ATTRIBUTE_BOLD);
   _row_write(tg, 7, "underlined, italic, struck through", PAL_YELLOW, PAL_BG,
              EFL_CANVAS_TEXTGRID_ATTRIBUTE_UNDERLINE |
              EFL_CANVAS_TEXTGRID_ATTRIBUTE_ITALIC |
              EFL_CANVAS_TEXTGRID_ATTRIBUTE_STRIKETHROUGH);
   _row_write(tg, 8, "", PAL_FG, PAL_BG, EFL_CANVAS_TEXTGRID_ATTRIBUTE_NONE);

   one = efl_canvas_textgrid_cell_get(tg, 0, 9);
   one.codepoint = '_';
   one.fg = PAL_GREEN;
   one.bg = PAL_BG;
   one.attributes = EFL_CANVAS_TEXTGRID_ATTRIBUTE_BOLD;
   efl_canvas_textgrid_cell_set(tg, 0, 9, one);

   cell = efl_canvas_textgrid_cell_size_get(tg);
   efl_gfx_hint_size_min_set(tg, EINA_SIZE2D(cell.w * GRID_W, cell.h * GRID_H));
   efl_gfx_hint_weight_set(tg, 1, 1);
   efl_pack_end(box, tg);

   efl_gfx_entity_size_set(win, EINA_SIZE2D(cell.w * GRID_W + 20,
                                            cell.h * GRID_H + 80));
}
