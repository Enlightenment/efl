#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifdef BUILD_ENGINE_BUFFER

#include <Evas.h>
#include <Ecore_Evas.h>
#include <string.h>

#include "evas_suite.h"
#include "evas_common_private.h"
#include "evas_private.h"

#define TEST_FONT_NAME "DejaVuSansMono"
#define TEST_FONT_SOURCE TESTS_SRC_DIR "/fonts/TestFontMono.eet"

/* Canvas size. The grid sits at (0,0); the rest stays black. */
#define CANVAS_W 200
#define CANVAS_H 200

/* Grid size, in cells */
#define GRID_W 8
#define GRID_H 4

/* Cell size, set by _textgrid_new() for the current test */
static int cw, ch;

/* The buffer canvas does not clear what no object covers, so a transparent
 * black backdrop drawn with COPY makes "the canvas shows through" mean zero
 * rather than whatever the allocator left there. */
#define START_TG_TEST() \
   Ecore_Evas *ee; Evas *e; \
   ee = ecore_evas_buffer_new(CANVAS_W, CANVAS_H); \
   fail_if(!ee); \
   ecore_evas_show(ee); \
   ecore_evas_manual_render_set(ee, EINA_TRUE); \
   e = ecore_evas_get(ee); \
   _backdrop_add(e); \
   do {} while (0)

#define END_TG_TEST() do { ecore_evas_free(ee); } while (0)

#define ARGB(a, r, g, b) \
   (((unsigned int)(a) << 24) | ((r) << 16) | ((g) << 8) | (b))

/* Palette colors used by several tests */
#define COL_RED    ARGB(255, 255,   0,   0)
#define COL_BLUE   ARGB(255,   0,   0, 255)
#define COL_GREEN  ARGB(255,  10, 200,  30)
#define COL_FG     ARGB(255, 200,  30,  10)
/* What shows through where nothing is drawn on the buffer canvas:
 * transparent black */
#define COL_CANVAS 0x00000000u

static void
_backdrop_add(Evas *e)
{
   Evas_Object *bg = evas_object_rectangle_add(e);

   evas_object_color_set(bg, 0, 0, 0, 0);
   evas_object_render_op_set(bg, EVAS_RENDER_COPY);
   evas_object_geometry_set(bg, 0, 0, CANVAS_W, CANVAS_H);
   evas_object_show(bg);
}

static Evas_Object *
_textgrid_sized_new(Evas *e, int font_size, int gw, int gh)
{
   Evas_Object *tg = evas_object_textgrid_add(e);

   fail_if(!tg);
   evas_object_textgrid_font_source_set(tg, TEST_FONT_SOURCE);
   evas_object_textgrid_font_set(tg, TEST_FONT_NAME, font_size);
   evas_object_textgrid_size_set(tg, gw, gh);
   evas_object_textgrid_cell_size_get(tg, &cw, &ch);
   fail_if((cw <= 0) || (ch <= 0));
   fail_if((cw * gw > CANVAS_W) || (ch * gh > CANVAS_H));
   evas_object_geometry_set(tg, 0, 0, cw * gw, ch * gh);
   evas_object_show(tg);
   return tg;
}

static Evas_Object *
_textgrid_new(Evas *e)
{
   return _textgrid_sized_new(e, 16, GRID_W, GRID_H);
}

static void
_palette_std_set(Evas_Object *tg, int idx, unsigned int argb)
{
   evas_object_textgrid_palette_set(tg, EVAS_TEXTGRID_PALETTE_STANDARD, idx,
                                    (argb >> 16) & 0xff, (argb >> 8) & 0xff,
                                    argb & 0xff, (argb >> 24) & 0xff);
}

static void
_cells_bg_set(Evas_Object *tg, unsigned char idx)
{
   int x, y;

   for (y = 0; y < GRID_H; y++)
     for (x = 0; x < GRID_W; x++)
       evas_object_textgrid_cellrow_get(tg, y)[x].bg = idx;
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);
}

static unsigned int *
_snapshot(Ecore_Evas *ee)
{
   unsigned int *data = malloc(CANVAS_W * CANVAS_H * 4);

   fail_if(!data);
   ecore_evas_manual_render(ee);
   memcpy(data, ecore_evas_buffer_pixels_get(ee), CANVAS_W * CANVAS_H * 4);
   return data;
}

static Eina_Bool
_pixels_equal(const unsigned int *a, const unsigned int *b)
{
   int i;

   for (i = 0; i < CANVAS_W * CANVAS_H; i++)
     if (a[i] != b[i]) return EINA_FALSE;
   return EINA_TRUE;
}

/* Center pixel of cell (cx, cy) */
static unsigned int
_pixel(const unsigned int *pix, int cx, int cy)
{
   return pix[(cy * ch + ch / 2) * CANVAS_W + (cx * cw + cw / 2)];
}

static void
_check_pixel(const unsigned int *pix, int cx, int cy, unsigned int expected)
{
   unsigned int got = _pixel(pix, cx, cy);

   if (got != expected)
     ck_abort_msg("pixel (%d,%d) got %#08x expected %#08x", cx, cy, got,
                  expected);
}

EFL_START_TEST(evas_textgrid_test_truecolor_setget)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Evas_Textgrid_Truecolor *row;
   int i;

   fail_if(evas_object_textgrid_truecolor_get(tg) != EINA_FALSE);
   fail_if(evas_object_textgrid_truecolor_cellrow_get(tg, 0) != NULL);

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   fail_if(evas_object_textgrid_truecolor_get(tg) != EINA_TRUE);
   row = evas_object_textgrid_truecolor_cellrow_get(tg, 0);
   fail_if(!row);
   fail_if(evas_object_textgrid_truecolor_cellrow_get(tg, -1) != NULL);
   fail_if(evas_object_textgrid_truecolor_cellrow_get(tg, GRID_H) != NULL);
   /* The buffer starts zeroed: alpha 0 means no color */
   for (i = 0; i < GRID_W; i++)
     fail_if((row[i].fg.a != 0) || (row[i].bg.a != 0));

   evas_object_textgrid_truecolor_set(tg, EINA_FALSE);
   fail_if(evas_object_textgrid_truecolor_get(tg) != EINA_FALSE);
   fail_if(evas_object_textgrid_truecolor_cellrow_get(tg, 0) != NULL);

   END_TG_TEST();
}
EFL_END_TEST

/* Opt-in with no true color flags set must not change any pixel */
EFL_START_TEST(evas_textgrid_test_truecolor_off_pixels_identical)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   unsigned int *off, *on;

   _palette_std_set(tg, 0, COL_RED);
   _palette_std_set(tg, 1, COL_BLUE);
   _cells_bg_set(tg, 0);
   {
      int x, y;

      for (y = 0; y < GRID_H; y++)
        for (x = 0; x < GRID_W; x++)
          if (x & 1) evas_object_textgrid_cellrow_get(tg, y)[x].bg = 1;
   }
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);

   off = _snapshot(ee);

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   on = _snapshot(ee);

   fail_if(!_pixels_equal(off, on));
   _check_pixel(off, 0, 0, COL_RED);
   _check_pixel(off, 1, 0, COL_BLUE);

   free(off);
   free(on);
   END_TG_TEST();
}
EFL_END_TEST

EFL_START_TEST(evas_textgrid_test_truecolor_bg)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Evas_Textgrid_Truecolor *row;
   unsigned int *pix;

   _palette_std_set(tg, 0, COL_RED);
   _cells_bg_set(tg, 0);

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   row = evas_object_textgrid_truecolor_cellrow_get(tg, 1);
   fail_if(!row);
   row[2].bg.r = 10; row[2].bg.g = 200; row[2].bg.b = 30; row[2].bg.a = 255;
   evas_object_textgrid_cellrow_get(tg, 1)[2].bg_truecolor = 1;
   /* alpha 0 means no color: the canvas shows through */
   evas_object_textgrid_cellrow_get(tg, 1)[3].bg_truecolor = 1;
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);

   pix = _snapshot(ee);
   _check_pixel(pix, 0, 0, COL_RED);
   _check_pixel(pix, 2, 1, COL_GREEN);
   _check_pixel(pix, 3, 1, COL_CANVAS);

   free(pix);
   END_TG_TEST();
}
EFL_END_TEST

/* Foreground via a full block glyph (U+2588, present in the test font) */
EFL_START_TEST(evas_textgrid_test_truecolor_fg)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Evas_Textgrid_Cell *cells;
   Evas_Textgrid_Truecolor *row;
   unsigned int *pix;
   int x, y, n = 0, total = 0;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   /* All backgrounds transparent (entries are zeroed) */
   for (y = 0; y < GRID_H; y++)
     for (x = 0; x < GRID_W; x++)
       evas_object_textgrid_cellrow_get(tg, y)[x].bg_truecolor = 1;

   cells = evas_object_textgrid_cellrow_get(tg, 1);
   cells[1].codepoint = 0x2588;
   cells[1].fg_truecolor = 1;
   row = evas_object_textgrid_truecolor_cellrow_get(tg, 1);
   fail_if(!row);
   row[1].fg.r = 200; row[1].fg.g = 30; row[1].fg.b = 10; row[1].fg.a = 255;
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);

   pix = _snapshot(ee);
   /* The glyph is antialiased at its edges: most of the cell, not every
    * pixel, must be exactly the requested color. */
   for (y = 0; y < ch; y++)
     for (x = 0; x < cw; x++)
       {
          unsigned int p = pix[(ch + y) * CANVAS_W + (cw + x)];

          total++;
          if (p == COL_FG) n++;
       }
   if (n <= total / 2)
     printf("textgrid: fg color on %d of %d cell pixels\n", n, total);
   fail_if(n <= total / 2);
   _check_pixel(pix, 2, 1, COL_CANVAS);

   free(pix);
   END_TG_TEST();
}
EFL_END_TEST

/* Bits 8 and 9 of the flags, set while the buffer is disabled, are
 * garbage for old binaries: they must be ignored, with no crash */
EFL_START_TEST(evas_textgrid_test_truecolor_flags_ignored_when_disabled)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   unsigned int *pix;
   int x, y;

   _palette_std_set(tg, 0, COL_RED);
   _cells_bg_set(tg, 0);
   for (y = 0; y < GRID_H; y++)
     for (x = 0; x < GRID_W; x++)
       {
          Evas_Textgrid_Cell *cells = evas_object_textgrid_cellrow_get(tg, y);

          cells[x].fg_truecolor = 1;
          cells[x].bg_truecolor = 1;
       }
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);

   pix = _snapshot(ee);
   _check_pixel(pix, 0, 0, COL_RED);
   _check_pixel(pix, GRID_W - 1, GRID_H - 1, COL_RED);

   free(pix);
   END_TG_TEST();
}
EFL_END_TEST

/* The buffer follows the cell array: freed and zeroed on resize */
EFL_START_TEST(evas_textgrid_test_truecolor_resize_zeroed)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Evas_Textgrid_Truecolor *row;
   int x, i;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   for (x = 0; x < GRID_W; x++)
     {
        row = evas_object_textgrid_truecolor_cellrow_get(tg, 0);
        row[x].fg.a = 255;
        row[x].bg.a = 255;
     }

   evas_object_textgrid_size_set(tg, 4, 2);
   row = evas_object_textgrid_truecolor_cellrow_get(tg, 0);
   fail_if(!row);
   for (i = 0; i < 4; i++)
     fail_if((row[i].fg.a != 0) || (row[i].bg.a != 0));
   fail_if(evas_object_textgrid_truecolor_cellrow_get(tg, 2) != NULL);

   END_TG_TEST();
}
EFL_END_TEST

/* After disabling, cells fall back to their palette colors */
EFL_START_TEST(evas_textgrid_test_truecolor_disable_fallback)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Evas_Textgrid_Truecolor *row;
   unsigned int *pix;

   _palette_std_set(tg, 0, COL_RED);
   _cells_bg_set(tg, 0);

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   row = evas_object_textgrid_truecolor_cellrow_get(tg, 1);
   fail_if(!row);
   row[1].bg.r = 10; row[1].bg.g = 200; row[1].bg.b = 30; row[1].bg.a = 255;
   evas_object_textgrid_cellrow_get(tg, 1)[1].bg_truecolor = 1;
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);
   pix = _snapshot(ee);
   _check_pixel(pix, 1, 1, COL_GREEN);
   free(pix);

   evas_object_textgrid_truecolor_set(tg, EINA_FALSE);
   pix = _snapshot(ee);
   _check_pixel(pix, 1, 1, COL_RED);
   free(pix);

   END_TG_TEST();
}
EFL_END_TEST

/* cellrow_set copies a row in and dirties it: no update_add needed */
EFL_START_TEST(evas_textgrid_test_truecolor_cellrow_set)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Evas_Textgrid_Truecolor row[GRID_W];
   Evas_Textgrid_Truecolor *tcs;
   unsigned int *pix;
   int x;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   for (x = 0; x < GRID_W; x++)
     {
        memset(&row[x], 0, sizeof(row[x]));
        row[x].bg.r = 10; row[x].bg.g = 200; row[x].bg.b = 30;
        row[x].bg.a = 255;
     }
   evas_object_textgrid_truecolor_cellrow_set(tg, 1, row);
   for (x = 0; x < GRID_W; x++)
     evas_object_textgrid_cellrow_get(tg, 1)[x].bg_truecolor = 1;
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);

   pix = _snapshot(ee);
   _check_pixel(pix, 0, 1, COL_GREEN);
   _check_pixel(pix, GRID_W - 1, 1, COL_GREEN);
   free(pix);

   /* the get pointer reflects what set copied in */
   tcs = evas_object_textgrid_truecolor_cellrow_get(tg, 1);
   fail_if(!tcs);
   fail_if(tcs[0].bg.r != 10 || tcs[0].bg.a != 255);

   END_TG_TEST();
}
EFL_END_TEST

/* Background pixel tests.  A model holds the premultiplied ARGB every
 * cell is expected to show, and the whole canvas is compared against it,
 * pixel by pixel, so that a cell edge landing one pixel off is caught. */
#define MODEL_W 16
#define MODEL_H 8

typedef unsigned int Model[MODEL_H][MODEL_W];

static unsigned int
_model_color(int x, int y)
{
   return ARGB(255, 10 + x * 13, 20 + y * 29, (x * 37 + y * 91) & 0xff);
}

static void
_model_fill(Model model, int gw, int gh)
{
   int x, y;

   for (y = 0; y < gh; y++)
     for (x = 0; x < gw; x++)
       model[y][x] = _model_color(x, y);
}

/* Write the model colors of cells [x1, x2] x [y1, y2] as truecolor
 * backgrounds, and flag them as changed. */
static void
_model_apply(Evas_Object *tg, Model model, int x1, int y1, int x2, int y2)
{
   int x, y;

   for (y = y1; y <= y2; y++)
     {
        Evas_Textgrid_Truecolor *tcs;
        Evas_Textgrid_Cell *cells;

        tcs = evas_object_textgrid_truecolor_cellrow_get(tg, y);
        cells = evas_object_textgrid_cellrow_get(tg, y);
        fail_if((!tcs) || (!cells));
        for (x = x1; x <= x2; x++)
          {
             unsigned int c = model[y][x];

             tcs[x].bg.a = c >> 24;
             tcs[x].bg.r = (c >> 16) & 0xff;
             tcs[x].bg.g = (c >> 8) & 0xff;
             tcs[x].bg.b = c & 0xff;
             cells[x].bg_truecolor = 1;
          }
     }
   evas_object_textgrid_update_add(tg, x1, y1, x2 - x1 + 1, y2 - y1 + 1);
}

/* What a cell of model color 0 lets through, when something sits under
 * the grid */
static unsigned int _model_under = COL_CANVAS;

/* Every canvas pixel must show the model color of the cell it falls in,
 * or the bare canvas outside the grid and outside the clip, if any. */
static void
_model_check(const unsigned int *pix, Model model, int gw, int gh,
             const Eina_Rectangle *clip)
{
   int px, py;

   for (py = 0; py < CANVAS_H; py++)
     for (px = 0; px < CANVAS_W; px++)
       {
          unsigned int expected = COL_CANVAS;
          unsigned int got = pix[py * CANVAS_W + px];

          if ((px < cw * gw) && (py < ch * gh) &&
              ((!clip) || ((px >= clip->x) && (px < clip->x + clip->w) &&
                           (py >= clip->y) && (py < clip->y + clip->h))))
            {
               expected = model[py / ch][px / cw];
               if (!expected) expected = _model_under;
            }
          if (got != expected)
            ck_abort_msg("pixel (%d,%d) in cell (%d,%d) of %dx%d px got "
                         "%#08x expected %#08x", px, py, px / cw, py / ch,
                         cw, ch, got, expected);
       }
}

static void
_model_snapshot_check(Ecore_Evas *ee, Model model, int gw, int gh)
{
   unsigned int *pix = _snapshot(ee);

   _model_check(pix, model, gw, gh, NULL);
   free(pix);
}

/* Each cell shows its own color over its whole rectangle, whatever the
 * cell size */
EFL_START_TEST(evas_textgrid_test_bg_cells_exact)
{
   static const int sizes[] = { 9, 16, 23 };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(sizes); i++)
     {
        START_TG_TEST();
        Evas_Object *tg = _textgrid_sized_new(e, sizes[i], MODEL_W - 4,
                                              MODEL_H - 2);
        Model model;

        evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
        _model_fill(model, MODEL_W - 4, MODEL_H - 2);
        _model_apply(tg, model, 0, 0, MODEL_W - 5, MODEL_H - 3);
        _model_snapshot_check(ee, model, MODEL_W - 4, MODEL_H - 2);
        END_TG_TEST();
     }
}
EFL_END_TEST

/* A frame after changing one row updates that row, and only that row;
 * then the same for a few cells in the middle of a row */
EFL_START_TEST(evas_textgrid_test_bg_partial_update)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Model model;
   int x;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   _model_fill(model, GRID_W, GRID_H);
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   for (x = 0; x < GRID_W; x++)
     model[2][x] = ARGB(255, 250 - x, x * 3, 17);
   _model_apply(tg, model, 0, 2, GRID_W - 1, 2);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   model[0][3] = COL_BLUE;
   model[0][4] = COL_GREEN;
   _model_apply(tg, model, 3, 0, 4, 0);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   /* first and last cells of the grid */
   model[0][0] = COL_GREEN;
   model[GRID_H - 1][GRID_W - 1] = COL_RED;
   _model_apply(tg, model, 0, 0, 0, 0);
   _model_apply(tg, model, GRID_W - 1, GRID_H - 1, GRID_W - 1, GRID_H - 1);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   /* nothing changed: the frame is the same */
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   END_TG_TEST();
}
EFL_END_TEST

/* Alpha 0 stays transparent, also for a cell that had a color before;
 * a partially transparent color is drawn premultiplied */
EFL_START_TEST(evas_textgrid_test_bg_transparent)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Model model;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   _model_fill(model, GRID_W, GRID_H);
   model[1][1] = 0;
   model[1][2] = ARGB(128, 64, 0, 32);
   model[3][7] = 0;
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   model[0][0] = 0;
   model[1][2] = 0;
   model[3][0] = ARGB(128, 0, 128, 0);
   _model_apply(tg, model, 0, 0, 2, 3);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   END_TG_TEST();
}
EFL_END_TEST

/* A resized grid starts clear, and is correct when smaller and larger */
EFL_START_TEST(evas_textgrid_test_bg_resize)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Model model;
   int x, y, gw, gh;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   _model_fill(model, GRID_W, GRID_H);
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   gw = 4;
   gh = 2;
   evas_object_textgrid_size_set(tg, gw, gh);
   evas_object_geometry_set(tg, 0, 0, cw * gw, ch * gh);
   memset(model, 0, sizeof(model));
   _model_snapshot_check(ee, model, gw, gh);
   _model_fill(model, gw, gh);
   _model_apply(tg, model, 0, 0, gw - 1, gh - 1);
   _model_snapshot_check(ee, model, gw, gh);

   gw = 12;
   gh = 6;
   evas_object_textgrid_size_set(tg, gw, gh);
   evas_object_geometry_set(tg, 0, 0, cw * gw, ch * gh);
   for (y = 0; y < gh; y++)
     for (x = 0; x < gw; x++)
       model[y][x] = _model_color(gw - x, gh - y);
   _model_apply(tg, model, 0, 0, gw - 1, gh - 1);
   _model_snapshot_check(ee, model, gw, gh);

   /* and a change of one row afterwards */
   for (x = 0; x < gw; x++)
     model[5][x] = COL_BLUE;
   _model_apply(tg, model, 0, 5, gw - 1, 5);
   _model_snapshot_check(ee, model, gw, gh);

   END_TG_TEST();
}
EFL_END_TEST

/* A palette entry change redraws every cell using it, with no cell
 * touched */
EFL_START_TEST(evas_textgrid_test_bg_palette_change)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Model model;
   int x, y;

   _palette_std_set(tg, 0, COL_RED);
   _palette_std_set(tg, 1, COL_BLUE);
   for (y = 0; y < GRID_H; y++)
     for (x = 0; x < GRID_W; x++)
       {
          evas_object_textgrid_cellrow_get(tg, y)[x].bg = (x + y) & 1;
          model[y][x] = ((x + y) & 1) ? COL_BLUE : COL_RED;
       }
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   _palette_std_set(tg, 1, COL_GREEN);
   for (y = 0; y < GRID_H; y++)
     for (x = 0; x < GRID_W; x++)
       if ((x + y) & 1) model[y][x] = COL_GREEN;
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   END_TG_TEST();
}
EFL_END_TEST

/* The grid is clipped through the image like any other object */
EFL_START_TEST(evas_textgrid_test_bg_clipped)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Evas_Object *clipper = evas_object_rectangle_add(e);
   Eina_Rectangle clip = { cw + 3, ch + 5, 3 * cw + 1, 2 * ch - 2 };
   Model model;
   unsigned int *pix;

   evas_object_geometry_set(clipper, clip.x, clip.y, clip.w, clip.h);
   evas_object_show(clipper);
   evas_object_clip_set(tg, clipper);

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   _model_fill(model, GRID_W, GRID_H);
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
   pix = _snapshot(ee);
   _model_check(pix, model, GRID_W, GRID_H, &clip);
   free(pix);

   END_TG_TEST();
}
EFL_END_TEST

/* The engine can drop its images while the grid lives on, as the
 * wayland backends do when they switch surfaces */

EFL_START_TEST(evas_textgrid_test_bg_engine_image_dropped)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Model model;
   unsigned int *pix;
   int i, y;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   _model_fill(model, GRID_W, GRID_H);
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   /* Wipe what the grid shows: only a redraw can bring it back. A buffer
    * canvas keeps its pixels and redraws what is damaged, so the grid has
    * to damage itself when its images are dropped. */
   pix = (unsigned int *)ecore_evas_buffer_pixels_get(ee);
   for (y = 0; y < ch * GRID_H; y++)
     for (i = 0; i < cw * GRID_W; i++) pix[(y * CANVAS_W) + i] = 0x55aa55aa;
   _evas_canvas_image_data_regenerate(_evas_canvas_image_data_unset(e));
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   model[1][1] = COL_RED;
   _model_apply(tg, model, 1, 1, 1, 1);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   END_TG_TEST();
}
EFL_END_TEST

/* With MUL a cell of alpha 0 must leave the canvas alone: a transparent
 * pixel would zero it.  White cells multiply to no change.  Then the
 * switch back to BLEND redraws everything. */
EFL_START_TEST(evas_textgrid_test_bg_render_op_mul)
{
   START_TG_TEST();
   Evas_Object *under = evas_object_rectangle_add(e);
   Evas_Object *tg;
   Model model;
   int x, y;

   tg = _textgrid_new(e);
   evas_object_color_set(under, 0x11, 0x22, 0x33, 255);
   evas_object_geometry_set(under, 0, 0, cw * GRID_W, ch * GRID_H);
   evas_object_stack_below(under, tg);
   evas_object_show(under);
   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   for (y = 0; y < GRID_H; y++)
     for (x = 0; x < GRID_W; x++)
       model[y][x] = ((x + y) % 3) ? ARGB(255, 255, 255, 255) : 0;
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);

   _model_under = ARGB(255, 0x11, 0x22, 0x33);
   evas_object_render_op_set(tg, EVAS_RENDER_MUL);
   {
      unsigned int *pix = _snapshot(ee);

      for (y = 0; y < GRID_H; y++)
        for (x = 0; x < GRID_W; x++)
          model[y][x] = _model_under;
      _model_check(pix, model, GRID_W, GRID_H, NULL);
      free(pix);
   }

   evas_object_render_op_set(tg, EVAS_RENDER_BLEND);
   _model_fill(model, GRID_W, GRID_H);
   model[1][2] = 0;
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
   model[1][2] = _model_under;
   {
      unsigned int *pix = _snapshot(ee);

      _model_check(pix, model, GRID_W, GRID_H, NULL);
      free(pix);
   }
   _model_under = COL_CANVAS;

   END_TG_TEST();
}
EFL_END_TEST

static void
_text_cells_fill(Evas_Object *tg, int only)
{
   int x, y;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);
   for (y = 0; y < GRID_H; y++)
     {
        Evas_Textgrid_Cell *cells = evas_object_textgrid_cellrow_get(tg, y);
        Evas_Textgrid_Truecolor *row =
          evas_object_textgrid_truecolor_cellrow_get(tg, y);

        for (x = 0; x < GRID_W; x++)
          {
             int idx = y * GRID_W + x;

             cells[x].codepoint = (!(x & 1) && ((only < 0) || (only == idx))) ?
               'A' + idx % 26 : 0;
             cells[x].bold = x & 1;
             cells[x].italic = y & 1;
             cells[x].fg_truecolor = 1;
             cells[x].bg_truecolor = 1;
             row[x].fg.r = 40 + idx * 7;
             row[x].fg.g = 255 - idx * 5;
             row[x].fg.b = 90 + idx * 3;
             row[x].fg.a = 255;
             memset(&row[x].bg, 0, sizeof(row[x].bg));
          }
     }
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);
}

/* The glyphs of a row are drawn together: they must come out as if each
 * were drawn alone, whether the object is clipped (to nothing too) or
 * partly covered, by one object or by several.
 * Only every other column holds a glyph, so none overlaps another and the
 * painted pixels of the single renders add up to the whole one. */
EFL_START_TEST(evas_textgrid_test_text_cells_independent)
{
   int variant;

   for (variant = 0; variant < 5; variant++)
     {
        START_TG_TEST();
        Evas_Object *tg = _textgrid_new(e);
        unsigned int *full, *single, *sum;
        int idx, i;

        if (variant == 1)
          {
             Evas_Object *clipper = evas_object_rectangle_add(e);

             evas_object_geometry_set(clipper, cw / 2 + 1, ch / 2 + 1,
                                      cw * 5 + 3, ch * 2 + 2);
             evas_object_show(clipper);
             evas_object_clip_set(tg, clipper);
          }
        else if (variant == 2)
          {
             Evas_Object *cover = evas_object_rectangle_add(e);

             evas_object_color_set(cover, 0, 0, 255, 255);
             evas_object_geometry_set(cover, cw * 2 + 3, ch + 2,
                                      cw * 2 + 5, ch + 7);
             evas_object_show(cover);
          }
        else if (variant == 3)
          {
             int i;

             /* two opaque objects cut the same row of glyphs */
             for (i = 0; i < 2; i++)
               {
                  Evas_Object *cover = evas_object_rectangle_add(e);

                  evas_object_color_set(cover, 0, 0, 255, 255);
                  evas_object_geometry_set(cover, cw * (1 + 4 * i) + 3,
                                           ch + 2, cw * 2 + 2, ch);
                  evas_object_show(cover);
               }
          }
        else if (variant == 4)
          {
             Evas_Object *clipper = evas_object_rectangle_add(e);

             evas_object_geometry_set(clipper, cw, ch, 0, 0);
             evas_object_show(clipper);
             evas_object_clip_set(tg, clipper);
          }

        sum = calloc(CANVAS_W * CANVAS_H, sizeof(unsigned int));
        fail_if(!sum);
        _text_cells_fill(tg, -1);
        full = _snapshot(ee);
        for (idx = 0; idx < GRID_W * GRID_H; idx++)
          {
             if ((idx % GRID_W) & 1) continue;
             _text_cells_fill(tg, idx);
             single = _snapshot(ee);
             for (i = 0; i < CANVAS_W * CANVAS_H; i++)
               {
                  if (!single[i]) continue;
                  if (sum[i] && (sum[i] != single[i]))
                    ck_abort_msg("variant %d: glyph %d paints pixel %d "
                                 "over another glyph", variant, idx, i);
                  sum[i] = single[i];
               }
             free(single);
          }
        for (i = 0; i < CANVAS_W * CANVAS_H; i++)
          if (full[i] != sum[i])
            ck_abort_msg("variant %d pixel (%d,%d): %#08x alone, %#08x in "
                         "the grid", variant, i % CANVAS_W, i / CANVAS_W,
                         sum[i], full[i]);
        free(sum);
        free(full);
        END_TG_TEST();
     }
}
EFL_END_TEST

/* What a grid of the given size shows, one color for all its cells when
 * few runs are wanted, one per cell when many are */
static void
_bg_model_fill(Model model, int gw, int gh, Eina_Bool many)
{
   int x, y;

   for (y = 0; y < gh; y++)
     for (x = 0; x < gw; x++)
       model[y][x] = many ? _model_color(x, y) : COL_RED;
}

static void
_textgrid_grid_resize(Evas_Object *tg, int gw, int gh)
{
   evas_object_textgrid_size_set(tg, gw, gh);
   evas_object_resize(tg, cw * gw, ch * gh);
}

/* The backgrounds are drawn as rects, or as an image, according to how
 * many runs of color the rows hold.  Whichever it is, and whenever it
 * changes, the pixels must be those of the model: when going through
 * partial updates, around the limits, and across a resize. */
EFL_START_TEST(evas_textgrid_test_bg_form_switch)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Model model;
   int x, y, i;

   evas_object_textgrid_truecolor_set(tg, EINA_TRUE);

   /* one run per row: rects */
   _bg_model_fill(model, GRID_W, GRID_H, EINA_FALSE);
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   /* a run per cell: the image */
   _bg_model_fill(model, GRID_W, GRID_H, EINA_TRUE);
   _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
   _model_snapshot_check(ee, model, GRID_W, GRID_H);

   /* between the limits, one row at a time, in both directions */
   for (i = 0; i < 2; i++)
     {
        for (y = 0; y < GRID_H; y++)
          {
             for (x = 0; x < GRID_W; x++)
               model[y][x] = (x < 4 + i * 2) ? _model_color(x, y) : COL_BLUE;
             _model_apply(tg, model, 0, y, GRID_W - 1, y);
             _model_snapshot_check(ee, model, GRID_W, GRID_H);
          }
        _bg_model_fill(model, GRID_W, GRID_H, EINA_FALSE);
        _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
        _model_snapshot_check(ee, model, GRID_W, GRID_H);
        _bg_model_fill(model, GRID_W, GRID_H, EINA_TRUE);
        _model_apply(tg, model, 0, 0, GRID_W - 1, GRID_H - 1);
        _model_snapshot_check(ee, model, GRID_W, GRID_H);
     }

   /* a resize keeps working in either form, and with the same cells
    * as before it has to show them again once they are set again */
   for (i = 0; i < 4; i++)
     {
        int gw = (i & 1) ? GRID_W - 2 : GRID_W;
        int gh = (i & 1) ? GRID_H - 1 : GRID_H;

        _textgrid_grid_resize(tg, gw, gh);
        _bg_model_fill(model, gw, gh, i < 2);
        _model_apply(tg, model, 0, 0, gw - 1, gh - 1);
        _model_snapshot_check(ee, model, gw, gh);
        _bg_model_fill(model, gw, gh, i >= 2);
        _model_apply(tg, model, 0, 0, gw - 1, gh - 1);
        _model_snapshot_check(ee, model, gw, gh);
     }

   END_TG_TEST();
}
EFL_END_TEST

/* Glyph arrays are shared between the cells showing the same character.
 * Dropping what the font keeps in cache, as when memory runs low, must
 * leave the output as it was, for cells redrawn and for cells new. */
EFL_START_TEST(evas_textgrid_test_text_after_font_cache_flush)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   unsigned int *before, *after;
   int i;

   _text_cells_fill(tg, -1);
   before = _snapshot(ee);

   for (i = 0; i < 3; i++)
     {
        evas_font_cache_flush(e);
        evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);
        after = _snapshot(ee);
        fail_if(!_pixels_equal(before, after));
        free(after);
     }

   /* other characters, with the shared ones still around */
   evas_font_cache_flush(e);
   evas_object_textgrid_cellrow_get(tg, 0)[2].codepoint = 'Z';
   evas_object_textgrid_cellrow_get(tg, 0)[4].codepoint = 'A';
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, 1);
   after = _snapshot(ee);
   fail_if(_pixels_equal(before, after));
   evas_object_textgrid_cellrow_get(tg, 0)[2].codepoint = 'A' + 2;
   evas_object_textgrid_cellrow_get(tg, 0)[4].codepoint = 'A' + 4;
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, 1);
   free(after);
   after = _snapshot(ee);
   fail_if(!_pixels_equal(before, after));

   free(before);
   free(after);
   END_TG_TEST();
}
EFL_END_TEST

/* The script and font of a codepoint are remembered by the grid.  Every
 * style, and a codepoint the font does not have, must show what a grid
 * that has remembered nothing shows. */
static const Eina_Unicode _memo_cps[] =
  { 'A', 'A', 'A', 'A', 'b', 'b', 0x2588, 0x2588, 0x4e2d, 0x4e2d, 0x1f, 'a', ' ',
    'A', 'b', 0x4e2d };

static void
_memo_cells_fill(Evas_Object *tg, int rot)
{
   int x, y;

   for (y = 0; y < GRID_H; y++)
     {
        Evas_Textgrid_Cell *cells = evas_object_textgrid_cellrow_get(tg, y);

        for (x = 0; x < GRID_W; x++)
          {
             int k = (y * GRID_W + x + rot) %
               (int)(sizeof(_memo_cps) / sizeof(_memo_cps[0]));

             cells[x].codepoint = _memo_cps[k];
             cells[x].bold = (k >> 1) & 1;
             cells[x].italic = (k >> 2) & 1;
             cells[x].fg = 0;
             cells[x].bg = 1;
          }
     }
   evas_object_textgrid_update_add(tg, 0, 0, GRID_W, GRID_H);
}

static void
_memo_palette_set(Evas_Object *tg)
{
   _palette_std_set(tg, 0, ARGB(255, 250, 250, 250));
   _palette_std_set(tg, 1, ARGB(255, 20, 40, 160));
}

/* A grid shown several times must match a grid shown once.  The grid
 * shown once also remembers codepoints it has already drawn, so this
 * checks that the outcome does not depend on the order of drawing and on
 * what the slots held before; it does not compare with a path that
 * remembers nothing.  Stale entries are covered by the font change test. */
EFL_START_TEST(evas_textgrid_test_text_remembered_matches_fresh)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   unsigned int *warm, *fresh;
   int pass;

   _memo_palette_set(tg);
   for (pass = 0; pass < 4; pass++)
     {
        /* a different layout each time, the same characters */
        _memo_cells_fill(tg, pass * 3);
        free(_snapshot(ee));
     }
   _memo_cells_fill(tg, 5);
   warm = _snapshot(ee);

   evas_object_del(tg);
   tg = _textgrid_new(e);
   _memo_palette_set(tg);
   _memo_cells_fill(tg, 5);
   fresh = _snapshot(ee);

   fail_if(!_pixels_equal(warm, fresh));
   free(warm);
   free(fresh);
   END_TG_TEST();
}
EFL_END_TEST

/* After a change of size or of font, what was remembered about the old
 * font must not be used.  Entries are valid for one generation of the font
 * sets, so this fails whenever a change leaves them valid, whatever the
 * allocator does. */
EFL_START_TEST(evas_textgrid_test_text_remembered_font_change)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   unsigned int *changed, *fresh;
   int variant;

   for (variant = 0; variant < 3; variant++)
     {
        _memo_palette_set(tg);
        _memo_cells_fill(tg, 0);
        free(_snapshot(ee));
        _memo_cells_fill(tg, 0);
        free(_snapshot(ee));

        if (variant == 0)
          evas_object_textgrid_font_set(tg, TEST_FONT_NAME, 12);
        else if (variant == 1)
          {
             evas_object_textgrid_font_source_set(tg, NULL);
             evas_object_textgrid_font_set(tg, "Sans", 13);
          }
        else
          {
             evas_object_textgrid_font_source_set(tg, TEST_FONT_SOURCE);
             evas_object_textgrid_font_set(tg, TEST_FONT_NAME, 16);
          }
        evas_object_textgrid_cell_size_get(tg, &cw, &ch);
        evas_object_resize(tg, cw * GRID_W, ch * GRID_H);
        _memo_cells_fill(tg, 2);
        changed = _snapshot(ee);

        {
           Evas_Object *ref = evas_object_textgrid_add(e);
           const char *src, *name;
           Evas_Font_Size size;

           evas_object_textgrid_font_get(tg, &name, &size);
           src = efl_text_font_source_get(tg);
           evas_object_textgrid_font_source_set(ref, src);
           evas_object_textgrid_font_set(ref, name, size);
           evas_object_textgrid_size_set(ref, GRID_W, GRID_H);
           evas_object_geometry_set(ref, 0, 0, cw * GRID_W, ch * GRID_H);
           _memo_palette_set(ref);
           _memo_cells_fill(ref, 2);
           evas_object_hide(tg);
           evas_object_show(ref);
           fresh = _snapshot(ee);
           evas_object_del(ref);
           evas_object_show(tg);
        }
        fail_if(!_pixels_equal(changed, fresh));
        free(changed);
        free(fresh);
     }
   END_TG_TEST();
}
EFL_END_TEST

/* Dropping what the engine keeps in its font cache must not change what
 * the grid shows for characters it remembers. */
EFL_START_TEST(evas_textgrid_test_text_remembered_after_cache_flush)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   unsigned int *before, *after;
   int pass;

   _memo_palette_set(tg);
   _memo_cells_fill(tg, 0);
   before = _snapshot(ee);
   for (pass = 0; pass < 3; pass++)
     {
        evas_font_cache_flush(e);
        _memo_cells_fill(tg, 0);
        after = _snapshot(ee);
        fail_if(!_pixels_equal(before, after));
        free(after);
     }
   free(before);
   END_TG_TEST();
}
EFL_END_TEST

/* The same true colour background through Efl.Canvas.Textgrid: switched on,
 * written through the row slice, selected by the cell attribute. */
EFL_START_TEST(evas_textgrid_test_truecolor_eo)
{
   START_TG_TEST();
   Evas_Object *tg = _textgrid_new(e);
   Efl_Canvas_Textgrid_Truecolor *row;
   Efl_Canvas_Textgrid_Cell cell;
   Eina_Rw_Slice slice;
   unsigned int *pix;

   _palette_std_set(tg, 0, COL_RED);
   _cells_bg_set(tg, 0);

   slice = efl_canvas_textgrid_truecolor_row_get(tg, 1);
   ck_assert_ptr_eq(slice.mem, NULL);

   efl_canvas_textgrid_truecolor_set(tg, EINA_TRUE);
   ck_assert_int_eq(efl_canvas_textgrid_truecolor_get(tg), EINA_TRUE);
   slice = efl_canvas_textgrid_truecolor_row_get(tg, 1);
   ck_assert_ptr_ne(slice.mem, NULL);
   ck_assert_int_eq(slice.len, GRID_W * sizeof(Efl_Canvas_Textgrid_Truecolor));
   row = slice.mem;
   row[2].bg.r = 10;
   row[2].bg.g = 200;
   row[2].bg.b = 30;
   row[2].bg.a = 255;

   cell = efl_canvas_textgrid_cell_get(tg, 2, 1);
   cell.attributes |= EFL_CANVAS_TEXTGRID_ATTRIBUTE_BG_TRUECOLOR;
   efl_canvas_textgrid_cell_set(tg, 2, 1, cell);

   pix = _snapshot(ee);
   _check_pixel(pix, 0, 0, COL_RED);
   _check_pixel(pix, 2, 1, COL_GREEN);
   free(pix);

   ck_assert_ptr_eq(efl_canvas_textgrid_truecolor_row_get(tg, GRID_H).mem, NULL);
   efl_canvas_textgrid_truecolor_set(tg, EINA_FALSE);
   ck_assert_ptr_eq(efl_canvas_textgrid_truecolor_row_get(tg, 1).mem, NULL);

   END_TG_TEST();
}
EFL_END_TEST

void evas_test_textgrid(TCase *tc)
{
   tcase_add_test(tc, evas_textgrid_test_truecolor_setget);
   tcase_add_test(tc, evas_textgrid_test_truecolor_off_pixels_identical);
   tcase_add_test(tc, evas_textgrid_test_truecolor_bg);
   tcase_add_test(tc, evas_textgrid_test_truecolor_fg);
   tcase_add_test(tc, evas_textgrid_test_truecolor_flags_ignored_when_disabled);
   tcase_add_test(tc, evas_textgrid_test_truecolor_resize_zeroed);
   tcase_add_test(tc, evas_textgrid_test_truecolor_disable_fallback);
   tcase_add_test(tc, evas_textgrid_test_truecolor_cellrow_set);
   tcase_add_test(tc, evas_textgrid_test_truecolor_eo);
   tcase_add_test(tc, evas_textgrid_test_bg_cells_exact);
   tcase_add_test(tc, evas_textgrid_test_bg_partial_update);
   tcase_add_test(tc, evas_textgrid_test_bg_transparent);
   tcase_add_test(tc, evas_textgrid_test_bg_resize);
   tcase_add_test(tc, evas_textgrid_test_bg_palette_change);
   tcase_add_test(tc, evas_textgrid_test_bg_clipped);
   tcase_add_test(tc, evas_textgrid_test_bg_engine_image_dropped);
   tcase_add_test(tc, evas_textgrid_test_bg_render_op_mul);
   tcase_add_test(tc, evas_textgrid_test_text_cells_independent);
   tcase_add_test(tc, evas_textgrid_test_bg_form_switch);
   tcase_add_test(tc, evas_textgrid_test_text_after_font_cache_flush);
   tcase_add_test(tc, evas_textgrid_test_text_remembered_matches_fresh);
   tcase_add_test(tc, evas_textgrid_test_text_remembered_font_change);
   tcase_add_test(tc, evas_textgrid_test_text_remembered_after_cache_flush);
}

#endif // BUILD_ENGINE_BUFFER
