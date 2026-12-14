//Compile with:
//gcc -g evas_textgrid_terminal.c -o evas_textgrid_terminal `pkg-config --cflags --libs evas ecore ecore-evas`

/* A textgrid is the primitive terminals are built from: a grid of monospace
 * cells, each with a character, two palette indices and some attributes. This
 * draws a few lines of coloured text into one and blinks a block cursor, using
 * only the unified API.
 */

#include <Efl_Canvas.h>
#include <Evas.h>
#include <Ecore.h>
#include <Ecore_Evas.h>

#define COLS 40
#define ROWS 10

static Eo *grid;
static int cursor_x = 0, cursor_y = 3;

/* the sixteen ANSI colours, or the first few of them */
static void
_palette_setup(Eo *tg)
{
   static const unsigned char ansi[8][3] = {
      {  0,   0,   0}, {170,   0,   0}, {  0, 170,   0}, {170,  85,   0},
      {  0,   0, 170}, {170,   0, 170}, {  0, 170, 170}, {170, 170, 170},
   };
   int i;

   for (i = 0; i < 8; i++)
     {
        efl_canvas_textgrid_palette_set(tg, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD, i,
                                        ansi[i][0], ansi[i][1], ansi[i][2], 255);
     }
}

/* Writing a whole line: take the row, fill it, say what changed. */
static void
_line_set(Eo *tg, int y, const char *text, unsigned char fg, unsigned short attrs)
{
   Eina_Rw_Slice row = efl_canvas_textgrid_cell_row_get(tg, y);
   Efl_Canvas_Textgrid_Cell *cells = row.mem;
   int i;

   if (!cells) return;

   for (i = 0; (i < COLS) && text[i]; i++)
     {
        cells[i].codepoint = text[i];
        cells[i].fg = fg;
        cells[i].bg = 0;
        cells[i].attributes = attrs;
     }

   efl_canvas_textgrid_cells_update(tg, 0, y, COLS, 1);
}

/* Writing one cell: the cell property marks itself, so no update call. */
static Eina_Bool
_blink(void *data EINA_UNUSED)
{
   Efl_Canvas_Textgrid_Cell cell;

   cell = efl_canvas_textgrid_cell_get(grid, cursor_x, cursor_y);
   cell.attributes ^= EFL_CANVAS_TEXTGRID_ATTRIBUTE_UNDERLINE;
   efl_canvas_textgrid_cell_set(grid, cursor_x, cursor_y, cell);

   return ECORE_CALLBACK_RENEW;
}

int
main(void)
{
   Ecore_Evas *ee;
   Eina_Size2D cell;
   Evas *e;

   if (!ecore_evas_init()) return 1;

   ee = ecore_evas_new(NULL, 0, 0, 640, 240, NULL);
   if (!ee) return 1;
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   grid = efl_add(EFL_CANVAS_TEXTGRID_CLASS, e);
   efl_text_font_family_set(grid, "Mono");
   efl_text_font_size_set(grid, 14);
   efl_canvas_textgrid_grid_size_set(grid, EINA_SIZE2D(COLS, ROWS));

   /* size the window to whatever a cell turned out to be */
   cell = efl_canvas_textgrid_cell_size_get(grid);
   efl_gfx_entity_size_set(grid, EINA_SIZE2D(cell.w * COLS, cell.h * ROWS));
   efl_gfx_entity_visible_set(grid, EINA_TRUE);
   ecore_evas_resize(ee, cell.w * COLS, cell.h * ROWS);

   _palette_setup(grid);

   _line_set(grid, 0, "efl textgrid", 7, EFL_CANVAS_TEXTGRID_ATTRIBUTE_BOLD);
   _line_set(grid, 1, "one cell per character, monospace", 6, 0);
   _line_set(grid, 3, "$ ", 2, 0);
   cursor_x = 2;

   ecore_timer_add(0.5, _blink, NULL);

   ecore_main_loop_begin();

   ecore_evas_free(ee);
   ecore_evas_shutdown();

   return 0;
}
