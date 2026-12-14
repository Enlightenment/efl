#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifdef BUILD_ENGINE_BUFFER

#include <Evas.h>
#include <Ecore_Evas.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "evas_suite.h"
#include "evas_common_private.h"
#include "evas_private.h"
#include "evas_tests_helpers.h"
#include <Efl_Canvas.h>

/* What the textgrid does through its API: sizes, cell rows, palettes, the
 * pixels it renders and the layout of a cell.
 */

#define LEGACY_GRID_W 20
#define LEGACY_GRID_H 5

static Evas_Object *
_textgrid_setup(Evas *e)
{
   Evas_Object *tg = evas_object_textgrid_add(e);

   evas_object_textgrid_font_set(tg, "Sans", 10);
   evas_object_textgrid_size_set(tg, LEGACY_GRID_W, LEGACY_GRID_H);
   evas_object_resize(tg, 300, 100);
   evas_object_show(tg);

   return tg;
}

EFL_START_TEST(evas_textgrid_size)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Evas_Object *tg = _textgrid_setup(e);
   int w = 0, h = 0, cell_w = 0, cell_h = 0;

   evas_object_textgrid_size_get(tg, &w, &h);
   ck_assert_int_eq(w, LEGACY_GRID_W);
   ck_assert_int_eq(h, LEGACY_GRID_H);

   /* a cell has a size once there is a font */
   evas_object_textgrid_cell_size_get(tg, &cell_w, &cell_h);
   ck_assert_int_gt(cell_w, 0);
   ck_assert_int_gt(cell_h, 0);

   /* resizing the grid keeps the cell size, which follows the font */
   evas_object_textgrid_size_set(tg, LEGACY_GRID_W * 2, LEGACY_GRID_H * 2);
   evas_object_textgrid_size_get(tg, &w, &h);
   ck_assert_int_eq(w, LEGACY_GRID_W * 2);
   ck_assert_int_eq(h, LEGACY_GRID_H * 2);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_cellrow)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Evas_Object *tg = _textgrid_setup(e);
   Evas_Textgrid_Cell *row, *again;
   int i;

   row = evas_object_textgrid_cellrow_get(tg, 0);
   ck_assert_ptr_ne(row, NULL);

   /* the row is live storage: what is written stays written, and asking again
    * hands back the same memory */
   for (i = 0; i < LEGACY_GRID_W; i++)
     {
        row[i].codepoint = 'a' + (i % 26);
        row[i].fg = 1;
        row[i].bg = 2;
        row[i].bold = 1;
     }
   evas_object_textgrid_update_add(tg, 0, 0, LEGACY_GRID_W, 1);

   again = evas_object_textgrid_cellrow_get(tg, 0);
   ck_assert_ptr_eq(again, row);
   ck_assert_int_eq(again[3].codepoint, 'a' + 3);
   ck_assert_int_eq(again[3].fg, 1);
   ck_assert_int_eq(again[3].bold, 1);

   /* rows are independent */
   ck_assert_int_eq(evas_object_textgrid_cellrow_get(tg, 1)[3].codepoint, 0);

   /* out of range asks for nothing and gets nothing */
   ck_assert_ptr_eq(evas_object_textgrid_cellrow_get(tg, LEGACY_GRID_H), NULL);
   ck_assert_ptr_eq(evas_object_textgrid_cellrow_get(tg, -1), NULL);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_palette)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Evas_Object *tg = _textgrid_setup(e);
   int r = 0, g = 0, b = 0, a = 0;

   evas_object_textgrid_palette_set(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 1,
                                    255, 128, 64, 255);
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 1,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, 255);
   ck_assert_int_eq(g, 128);
   ck_assert_int_eq(b, 64);
   ck_assert_int_eq(a, 255);

   /* the two palettes are separate */
   evas_object_textgrid_palette_set(tg, EVAS_TEXTGRID_PALETTE_EXTENDED, 1,
                                    10, 20, 30, 255);
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_EXTENDED, 1,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, 10);
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 1,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, 255);

   /* "none", and numbers that are no palette at all, name nothing: setting
    * them is ignored, getting leaves the out-parameters alone, and neither
    * falls back to one of the two real palettes */
   evas_object_textgrid_palette_set(tg, EVAS_TEXTGRID_PALETTE_NONE, 1,
                                    5, 6, 7, 255);
   evas_object_textgrid_palette_set(tg, (Evas_Textgrid_Palette) 99, 1,
                                    5, 6, 7, 255);
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 1,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, 255);
   r = g = b = a = -1;
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_NONE, 1,
                                    &r, &g, &b, &a);
   evas_object_textgrid_palette_get(tg, (Evas_Textgrid_Palette) 99, 1,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, -1);
   ck_assert_int_eq(a, -1);

   /* An index that was never set says nothing at all: the getter returns
    * without touching the out-parameters, so the caller cannot tell "unset"
    * from "whatever was in my variable". Pinned here because it is the
    * behaviour the unified API has to either keep or deliberately change.
    */
   r = g = b = a = -1;
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 7,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, -1);
   ck_assert_int_eq(a, -1);

   /* setting a high index backfills the ones below it with zero: transparent black */
   evas_object_textgrid_palette_set(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 9,
                                    1, 2, 3, 255);
   r = g = b = a = -1;
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 7,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, 0);
   ck_assert_int_eq(a, 0);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_render)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Evas_Object *tg = _textgrid_setup(e);
   Evas_Textgrid_Cell *row;
   int i;

   /* a filled, damaged grid renders without complaint through the buffer
    * engine -- the path every terminal redraw takes */
   evas_object_textgrid_palette_set(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 0,
                                    0, 0, 0, 255);
   evas_object_textgrid_palette_set(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 1,
                                    255, 255, 255, 255);

   for (i = 0; i < LEGACY_GRID_H; i++)
     {
        int j;

        row = evas_object_textgrid_cellrow_get(tg, i);
        for (j = 0; j < LEGACY_GRID_W; j++)
          {
             row[j].codepoint = 'A' + ((i + j) % 26);
             row[j].fg = 1;
             row[j].bg = 0;
          }
     }
   evas_object_textgrid_update_add(tg, 0, 0, LEGACY_GRID_W, LEGACY_GRID_H);
   evas_render(e);

   /* a double-width pair: the second cell of the pair carries codepoint 0 */
   row = evas_object_textgrid_cellrow_get(tg, 0);
   row[0].codepoint = 0x4E00;   /* a CJK ideograph */
   row[0].double_width = 1;
   row[1].codepoint = 0;
   row[1].double_width = 1;
   evas_object_textgrid_update_add(tg, 0, 0, 2, 1);
   evas_render(e);

   ck_assert_int_eq(evas_object_textgrid_cellrow_get(tg, 0)[0].double_width, 1);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_cell_layout)
{
   /* The cell is eight bytes with a fixed layout, which is what lets a
    * bindings-visible view of it alias the bitfield view.
    */
   Evas_Textgrid_Cell cell;

   ck_assert_int_eq(sizeof(Evas_Textgrid_Cell), 8);
   ck_assert_int_eq(offsetof(Evas_Textgrid_Cell, codepoint), 0);
   ck_assert_int_eq(offsetof(Evas_Textgrid_Cell, fg), 4);
   ck_assert_int_eq(offsetof(Evas_Textgrid_Cell, bg), 5);

   memset(&cell, 0, sizeof(cell));
   cell.bold = 1;
   cell.double_width = 1;
   ck_assert_int_eq(cell.bold, 1);
   ck_assert_int_eq(cell.italic, 0);
   ck_assert_int_eq(cell.double_width, 1);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_eo_cell_layout)
{
   /* The bindings-visible cell and the legacy bitfield cell are two views of
    * the same eight bytes. If this ever stops holding, the row slice hands out
    * garbage, so it is checked rather than assumed.
    */
   Evas_Textgrid_Cell legacy;
   Efl_Canvas_Textgrid_Cell *view = (Efl_Canvas_Textgrid_Cell *) &legacy;

   ck_assert_int_eq(sizeof(Efl_Canvas_Textgrid_Cell), sizeof(Evas_Textgrid_Cell));
   ck_assert_int_eq(offsetof(Efl_Canvas_Textgrid_Cell, codepoint),
                    offsetof(Evas_Textgrid_Cell, codepoint));
   ck_assert_int_eq(offsetof(Efl_Canvas_Textgrid_Cell, fg),
                    offsetof(Evas_Textgrid_Cell, fg));
   ck_assert_int_eq(offsetof(Efl_Canvas_Textgrid_Cell, bg),
                    offsetof(Evas_Textgrid_Cell, bg));

   /* every attribute bit lines up with the bitfield it stands for */
#define CHECK_BIT(field, flag) \
   do { \
      memset(&legacy, 0, sizeof(legacy)); \
      legacy.field = 1; \
      ck_assert_int_eq(view->attributes, (flag)); \
      memset(&legacy, 0, sizeof(legacy)); \
      view->attributes = (flag); \
      ck_assert_int_eq(legacy.field, 1); \
   } while (0)

   CHECK_BIT(bold, EFL_CANVAS_TEXTGRID_ATTRIBUTE_BOLD);
   CHECK_BIT(italic, EFL_CANVAS_TEXTGRID_ATTRIBUTE_ITALIC);
   CHECK_BIT(underline, EFL_CANVAS_TEXTGRID_ATTRIBUTE_UNDERLINE);
   CHECK_BIT(strikethrough, EFL_CANVAS_TEXTGRID_ATTRIBUTE_STRIKETHROUGH);
   CHECK_BIT(fg_extended, EFL_CANVAS_TEXTGRID_ATTRIBUTE_FG_EXTENDED);
   CHECK_BIT(bg_extended, EFL_CANVAS_TEXTGRID_ATTRIBUTE_BG_EXTENDED);
   CHECK_BIT(double_width, EFL_CANVAS_TEXTGRID_ATTRIBUTE_DOUBLE_WIDTH);
   CHECK_BIT(overline, EFL_CANVAS_TEXTGRID_ATTRIBUTE_OVERLINE);
   CHECK_BIT(fg_truecolor, EFL_CANVAS_TEXTGRID_ATTRIBUTE_FG_TRUECOLOR);
   CHECK_BIT(bg_truecolor, EFL_CANVAS_TEXTGRID_ATTRIBUTE_BG_TRUECOLOR);
#undef CHECK_BIT

   /* and the character and colours read the same either way */
   memset(&legacy, 0, sizeof(legacy));
   legacy.codepoint = 0x4E00;
   legacy.fg = 7;
   legacy.bg = 3;
   ck_assert_int_eq(view->codepoint, 0x4E00);
   ck_assert_int_eq(view->fg, 7);
   ck_assert_int_eq(view->bg, 3);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_eo_size)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Eo *tg = efl_add(EFL_CANVAS_TEXTGRID_CLASS, e);
   Eina_Size2D sz;

   efl_text_font_family_set(tg, "Sans");
   efl_text_font_size_set(tg, 10);

   efl_canvas_textgrid_grid_size_set(tg, EINA_SIZE2D(LEGACY_GRID_W, LEGACY_GRID_H));
   sz = efl_canvas_textgrid_grid_size_get(tg);
   ck_assert_int_eq(sz.w, LEGACY_GRID_W);
   ck_assert_int_eq(sz.h, LEGACY_GRID_H);

   sz = efl_canvas_textgrid_cell_size_get(tg);
   ck_assert_int_gt(sz.w, 0);
   ck_assert_int_gt(sz.h, 0);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_eo_rows)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Eo *tg = efl_add(EFL_CANVAS_TEXTGRID_CLASS, e);
   Efl_Canvas_Textgrid_Cell *cells;
   Eina_Rw_Slice row;

   efl_text_font_family_set(tg, "Sans");
   efl_text_font_size_set(tg, 10);
   efl_canvas_textgrid_grid_size_set(tg, EINA_SIZE2D(LEGACY_GRID_W, LEGACY_GRID_H));

   /* the slice is as long as the grid is wide, and it is the grid's memory */
   row = efl_canvas_textgrid_cell_row_get(tg, 0);
   ck_assert_ptr_ne(row.mem, NULL);
   ck_assert_int_eq(row.len, LEGACY_GRID_W * sizeof(Efl_Canvas_Textgrid_Cell));

   cells = row.mem;
   cells[2].codepoint = 'Z';
   cells[2].attributes = EFL_CANVAS_TEXTGRID_ATTRIBUTE_BOLD;
   efl_canvas_textgrid_cells_update(tg, 0, 0, LEGACY_GRID_W, 1);

   row = efl_canvas_textgrid_cell_row_get(tg, 0);
   ck_assert_ptr_eq(row.mem, cells);
   ck_assert_int_eq(((Efl_Canvas_Textgrid_Cell *) row.mem)[2].codepoint, 'Z');

   /* what the legacy view sees through the same memory */
   ck_assert_int_eq(evas_object_textgrid_cellrow_get(tg, 0)[2].bold, 1);

   /* an out-of-range row is an empty slice rather than a crash */
   row = efl_canvas_textgrid_cell_row_get(tg, LEGACY_GRID_H);
   ck_assert_int_eq(row.len, 0);
   ck_assert_ptr_eq(row.mem, NULL);

   row = efl_canvas_textgrid_cell_row_get(tg, -1);
   ck_assert_int_eq(row.len, 0);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_eo_cell)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Eo *tg = efl_add(EFL_CANVAS_TEXTGRID_CLASS, e);
   Efl_Canvas_Textgrid_Cell cell = { 0, 0, 0, 0 };

   efl_text_font_family_set(tg, "Sans");
   efl_text_font_size_set(tg, 10);
   efl_canvas_textgrid_grid_size_set(tg, EINA_SIZE2D(LEGACY_GRID_W, LEGACY_GRID_H));

   cell.codepoint = 'Q';
   cell.fg = 5;
   cell.attributes = EFL_CANVAS_TEXTGRID_ATTRIBUTE_UNDERLINE;
   efl_canvas_textgrid_cell_set(tg, 3, 2, cell);

   cell = efl_canvas_textgrid_cell_get(tg, 3, 2);
   ck_assert_int_eq(cell.codepoint, 'Q');
   ck_assert_int_eq(cell.fg, 5);
   ck_assert_int_eq(cell.attributes, EFL_CANVAS_TEXTGRID_ATTRIBUTE_UNDERLINE);

   /* it went into the grid, not into a copy */
   ck_assert_int_eq(evas_object_textgrid_cellrow_get(tg, 2)[3].codepoint, 'Q');
   ck_assert_int_eq(evas_object_textgrid_cellrow_get(tg, 2)[3].underline, 1);

   /* neighbours are untouched */
   ck_assert_int_eq(efl_canvas_textgrid_cell_get(tg, 4, 2).codepoint, 0);

   /* out of range reads as an empty cell and writes nowhere */
   cell = efl_canvas_textgrid_cell_get(tg, LEGACY_GRID_W, 0);
   ck_assert_int_eq(cell.codepoint, 0);
   efl_canvas_textgrid_cell_set(tg, -1, -1, cell);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_eo_palette)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Eo *tg = efl_add(EFL_CANVAS_TEXTGRID_CLASS, e);
   int r = -1, g = -1, b = -1, a = -1;

   efl_canvas_textgrid_palette_set(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD, 2,
                                   200, 100, 50, 255);
   efl_canvas_textgrid_palette_get(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD, 2,
                                   &r, &g, &b, &a);
   ck_assert_int_eq(r, 200);
   ck_assert_int_eq(g, 100);
   ck_assert_int_eq(b, 50);
   ck_assert_int_eq(a, 255);

   /* the two palettes are separate, and the legacy view agrees with this one */
   efl_canvas_textgrid_palette_set(tg, EFL_CANVAS_TEXTGRID_PALETTE_EXTENDED, 2,
                                   1, 2, 3, 255);
   r = -1;
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_STANDARD, 2,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, 200);
   r = -1;
   evas_object_textgrid_palette_get(tg, EVAS_TEXTGRID_PALETTE_EXTENDED, 2,
                                    &r, &g, &b, &a);
   ck_assert_int_eq(r, 1);

   /* the values are the legacy ones, so a value that names no palette in one
    * names none in the other, and leaves what is stored alone */
   ck_assert_int_eq(EFL_CANVAS_TEXTGRID_PALETTE_STANDARD, EVAS_TEXTGRID_PALETTE_STANDARD);
   ck_assert_int_eq(EFL_CANVAS_TEXTGRID_PALETTE_EXTENDED, EVAS_TEXTGRID_PALETTE_EXTENDED);
   efl_canvas_textgrid_palette_set(tg, (Efl_Canvas_Textgrid_Palette) EVAS_TEXTGRID_PALETTE_NONE,
                                   2, 9, 9, 9, 255);
   efl_canvas_textgrid_palette_set(tg, (Efl_Canvas_Textgrid_Palette) EVAS_TEXTGRID_PALETTE_LAST,
                                   2, 9, 9, 9, 255);
   r = -1;
   efl_canvas_textgrid_palette_get(tg, (Efl_Canvas_Textgrid_Palette) EVAS_TEXTGRID_PALETTE_NONE,
                                   2, &r, &g, &b, &a);
   ck_assert_int_eq(r, -1);
   efl_canvas_textgrid_palette_get(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD, 2,
                                   &r, &g, &b, &a);
   ck_assert_int_eq(r, 200);

   evas_free(e);
}
EFL_END_TEST

/* The cell width a font gets through the legacy spelling, asked on a canvas of
 * its own: freeing it empties the font cache, so what is measured is what a
 * cold cache hands out. */
static int
_legacy_cell_width(const char *font)
{
   Evas *e = EVAS_TEST_INIT_EVAS();
   Evas_Object *tg = evas_object_textgrid_add(e);
   int w = 0;

   evas_object_textgrid_font_set(tg, font, 100);
   evas_object_textgrid_size_set(tg, 4, 2);
   evas_object_textgrid_cell_size_get(tg, &w, NULL);
   evas_free(e);

   return w;
}

/* Setting the weight or the width must give the grid that face, and must not
 * touch the description the font cache holds for the face it was loaded from:
 * the cache matches requests against it, so the grid would be handed its own
 * regular face back, and an object that asks for the bold face afterwards
 * would be handed it emboldened by hand. */
EFL_START_TEST(evas_textgrid_eo_font_style_setters)
{
   int bold = _legacy_cell_width("DejaVuSans:style=Bold");
   int condensed = _legacy_cell_width("DejaVuSans:style=Condensed");
   Evas *e = EVAS_TEST_INIT_EVAS();
   Eo *tg = efl_add(EFL_CANVAS_TEXTGRID_CLASS, e);
   Evas_Object *legacy;
   int normal, w = 0;

   efl_text_font_family_set(tg, "DejaVuSans");
   efl_text_font_size_set(tg, 100);
   efl_canvas_textgrid_grid_size_set(tg, EINA_SIZE2D(4, 2));
   normal = efl_canvas_textgrid_cell_size_get(tg).w;
   ck_assert_int_lt(condensed, normal);
   ck_assert_int_lt(normal, bold);

   efl_text_font_width_set(tg, EFL_TEXT_FONT_WIDTH_CONDENSED);
   ck_assert_int_eq(efl_text_font_width_get(tg), EFL_TEXT_FONT_WIDTH_CONDENSED);
   ck_assert_int_eq(efl_canvas_textgrid_cell_size_get(tg).w, condensed);

   efl_text_font_width_set(tg, EFL_TEXT_FONT_WIDTH_NORMAL);
   ck_assert_int_eq(efl_canvas_textgrid_cell_size_get(tg).w, normal);

   efl_text_font_weight_set(tg, EFL_TEXT_FONT_WEIGHT_BOLD);
   ck_assert_int_eq(efl_text_font_weight_get(tg), EFL_TEXT_FONT_WEIGHT_BOLD);
   ck_assert_int_eq(efl_canvas_textgrid_cell_size_get(tg).w, bold);

   legacy = evas_object_textgrid_add(e);
   evas_object_textgrid_font_set(legacy, "DejaVuSans:style=Bold", 100);
   evas_object_textgrid_size_set(legacy, 4, 2);
   evas_object_textgrid_cell_size_get(legacy, &w, NULL);
   ck_assert_int_eq(w, bold);

   efl_text_font_weight_set(tg, EFL_TEXT_FONT_WEIGHT_NORMAL);
   ck_assert_int_eq(efl_canvas_textgrid_cell_size_get(tg).w, normal);

   evas_free(e);
}
EFL_END_TEST

/* Values given before the family are kept and applied to it, and a later
 * change of family does not lose them. */
EFL_START_TEST(evas_textgrid_eo_font_props_order)
{
   int bold = _legacy_cell_width("DejaVuSans:style=Bold");
   Evas *e = EVAS_TEST_INIT_EVAS();
   Eo *tg = efl_add(EFL_CANVAS_TEXTGRID_CLASS, e);

   efl_text_font_weight_set(tg, EFL_TEXT_FONT_WEIGHT_BOLD);
   efl_text_font_slant_set(tg, EFL_TEXT_FONT_SLANT_ITALIC);
   efl_text_font_width_set(tg, EFL_TEXT_FONT_WIDTH_NORMAL);
   efl_text_font_lang_set(tg, "ja");
   efl_text_font_fallbacks_set(tg, "Sans");
   ck_assert_int_eq(efl_text_font_weight_get(tg), EFL_TEXT_FONT_WEIGHT_BOLD);
   ck_assert_int_eq(efl_text_font_slant_get(tg), EFL_TEXT_FONT_SLANT_ITALIC);
   ck_assert_str_eq(efl_text_font_lang_get(tg), "ja");
   ck_assert_str_eq(efl_text_font_fallbacks_get(tg), "Sans");

   efl_text_font_family_set(tg, "DejaVuSans");
   efl_text_font_size_set(tg, 100);
   efl_canvas_textgrid_grid_size_set(tg, EINA_SIZE2D(4, 2));
   ck_assert_int_eq(efl_text_font_weight_get(tg), EFL_TEXT_FONT_WEIGHT_BOLD);
   ck_assert_int_eq(efl_text_font_slant_get(tg), EFL_TEXT_FONT_SLANT_ITALIC);
   ck_assert_str_eq(efl_text_font_lang_get(tg), "ja");
   ck_assert_str_eq(efl_text_font_fallbacks_get(tg), "Sans");
   ck_assert_int_eq(efl_canvas_textgrid_cell_size_get(tg).w, bold);

   /* the same family spelled another way is another request, and still bold */
   efl_text_font_family_set(tg, "DejaVu Sans");
   ck_assert_int_eq(efl_text_font_weight_get(tg), EFL_TEXT_FONT_WEIGHT_BOLD);
   ck_assert_int_eq(efl_canvas_textgrid_cell_size_get(tg).w, bold);

   evas_free(e);
}
EFL_END_TEST

void
evas_test_textgrid_api(TCase *tc)
{
   tcase_add_test(tc, evas_textgrid_size);
   tcase_add_test(tc, evas_textgrid_cellrow);
   tcase_add_test(tc, evas_textgrid_palette);
   tcase_add_test(tc, evas_textgrid_render);
   tcase_add_test(tc, evas_textgrid_cell_layout);
   tcase_add_test(tc, evas_textgrid_eo_cell_layout);
   tcase_add_test(tc, evas_textgrid_eo_size);
   tcase_add_test(tc, evas_textgrid_eo_rows);
   tcase_add_test(tc, evas_textgrid_eo_cell);
   tcase_add_test(tc, evas_textgrid_eo_palette);
   tcase_add_test(tc, evas_textgrid_eo_font_style_setters);
   tcase_add_test(tc, evas_textgrid_eo_font_props_order);
}

#endif // BUILD_ENGINE_BUFFER
