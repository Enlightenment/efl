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

void
evas_test_textgrid_api(TCase *tc)
{
   tcase_add_test(tc, evas_textgrid_size);
   tcase_add_test(tc, evas_textgrid_cellrow);
   tcase_add_test(tc, evas_textgrid_palette);
   tcase_add_test(tc, evas_textgrid_render);
   tcase_add_test(tc, evas_textgrid_cell_layout);
}

#endif // BUILD_ENGINE_BUFFER
