/* Public-header consumer gate: the canvas classes an application uses
 * directly, below the widget layer, without the beta API.
 *
 * As with the other consumers, the drawing happens in a function main() never
 * calls: what is being checked is that the API is declared and links.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Canvas.h>

static void
draw_on(Efl_Canvas_Scene *scene)
{
   Eo *rect, *poly;
   int col;

   /* a solid block of colour */
   rect = efl_add(EFL_CANVAS_RECTANGLE_CLASS, scene);
   efl_gfx_color_set(rect, 255, 0, 0, 255);
   efl_gfx_entity_geometry_set(rect, EINA_RECT(0, 0, 100, 50));
   efl_gfx_entity_visible_set(rect, EINA_TRUE);

   /* the table cell it asks for, if a table packs it */
   efl_gfx_hint_cell_set(rect, 1, 2, 2, 1);
   efl_gfx_hint_cell_get(rect, &col, NULL, NULL, NULL);
   (void) col;

   /* a filled triangle */
   poly = efl_add(EFL_CANVAS_POLYGON_CLASS, scene);
   efl_canvas_polygon_point_add(poly, EINA_POSITION2D(0, 0));
   efl_canvas_polygon_point_add(poly, EINA_POSITION2D(50, 0));
   efl_canvas_polygon_point_add(poly, EINA_POSITION2D(25, 40));
   efl_gfx_color_set(poly, 0, 0, 255, 255);
   efl_canvas_polygon_points_clear(poly);
}

/* Gestures are consumed, not authored: a handler reads what arrives. */
static void
on_tap(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Efl_Canvas_Gesture *gesture = ev->info;

   if (efl_gesture_state_get(gesture) != EFL_CANVAS_GESTURE_STATE_FINISHED)
     return;

   (void) efl_gesture_hotspot_get(gesture);
   (void) efl_gesture_timestamp_get(gesture);
   (void) efl_gesture_touch_count_get(gesture);
}

static void
watch_gestures(Eo *obj)
{
   efl_event_callback_add(obj, EFL_EVENT_GESTURE_TAP, on_tap, NULL);
   efl_event_callback_add(obj, EFL_EVENT_GESTURE_DOUBLE_TAP, on_tap, NULL);
   efl_event_callback_add(obj, EFL_EVENT_GESTURE_LONG_PRESS, on_tap, NULL);
   efl_event_callback_add(obj, EFL_EVENT_GESTURE_FLICK, on_tap, NULL);
   efl_event_callback_add(obj, EFL_EVENT_GESTURE_ZOOM, on_tap, NULL);
   efl_event_callback_add(obj, EFL_EVENT_GESTURE_ROTATE, on_tap, NULL);
}

/* A terminal-style grid: a palette, cells written a row at a time, and one
 * cell with a colour of its own.
 */
static void
fill_a_grid(Eo *scene)
{
   Efl_Canvas_Textgrid_Truecolor *colours;
   Eina_Rw_Slice tc_row;
   Efl_Canvas_Textgrid_Cell *cells;
   Eina_Rw_Slice row;
   Eina_Size2D cell;
   Eo *grid;
   int i;

   grid = efl_add(EFL_CANVAS_TEXTGRID_CLASS, scene);
   efl_text_font_family_set(grid, "Mono");
   efl_text_font_size_set(grid, 12);
   efl_text_font_weight_set(grid, EFL_TEXT_FONT_WEIGHT_BOLD);
   efl_canvas_textgrid_grid_size_set(grid, EINA_SIZE2D(80, 24));
   cell = efl_canvas_textgrid_cell_size_get(grid);
   (void) cell;

   efl_canvas_textgrid_palette_set(grid, EFL_CANVAS_TEXTGRID_PALETTE_STANDARD,
                                   7, 170, 170, 170, 255);

   row = efl_canvas_textgrid_cell_row_get(grid, 0);
   cells = row.mem;
   for (i = 0; cells && (i < (int) (row.len / sizeof(*cells))); i++)
     {
        cells[i].codepoint = 'x';
        cells[i].fg = 7;
        cells[i].attributes = EFL_CANVAS_TEXTGRID_ATTRIBUTE_BOLD;
     }
   efl_canvas_textgrid_cells_update(grid, 0, 0, 80, 1);

   /* and a 24-bit colour of its own on the first cell */
   efl_canvas_textgrid_truecolor_set(grid, EINA_TRUE);
   tc_row = efl_canvas_textgrid_truecolor_row_get(grid, 0);
   colours = tc_row.mem;
   if (colours && cells)
     {
        colours[0].fg = (Efl_Canvas_Textgrid_Color) { 255, 128, 0, 255 };
        cells[0].attributes |= EFL_CANVAS_TEXTGRID_ATTRIBUTE_FG_TRUECOLOR;
        efl_canvas_textgrid_cells_update(grid, 0, 0, 1, 1);
     }
}

/* The cheap text primitive: one line, one font, no wrapping and no markup, for
 * a great many small pieces of plain text.
 */
static void
label_a_chart(Eo *scene)
{
   Efl_Canvas_Text_Line_Metrics metrics;
   Eina_Rect where;
   Eo *tick;
   int i;

   for (i = 0; i < 10; i++)
     {
        char buf[16];

        snprintf(buf, sizeof(buf), "%d", i * 10);

        tick = efl_add(EFL_CANVAS_TEXT_LINE_CLASS, scene);
        efl_text_font_family_set(tick, "Sans");
        efl_text_font_size_set(tick, 10);
        efl_text_font_slant_set(tick, EFL_TEXT_FONT_SLANT_ITALIC);
        efl_text_set(tick, buf);
        efl_gfx_entity_position_set(tick, EINA_POSITION2D(0, i * 14));
        efl_gfx_entity_visible_set(tick, EINA_TRUE);
     }

   /* everything the last one measures, in one call */
   metrics = efl_canvas_text_line_metrics_get(tick);
   (void) metrics.ascent;
   (void) metrics.horizontal_advance;

   /* decoration, without a textblock */
   efl_canvas_text_line_effect_set(tick, EFL_CANVAS_TEXT_LINE_EFFECT_SOFT_SHADOW);
   efl_canvas_text_line_shadow_direction_set(tick,
      EFL_CANVAS_TEXT_LINE_SHADOW_DIRECTION_BOTTOM_RIGHT);
   efl_canvas_text_line_shadow_color_set(tick, 0, 0, 0, 128);
   efl_canvas_text_line_ellipsis_set(tick, 1.0);

   /* and where each character sits, for hit-testing */
   if (efl_canvas_text_line_char_geometry_get(tick, 0, &where))
     (void) where.w;
}

/* Text that flows around a picture, and a canvas that says what it redrew. */
static void
on_render_post(void *data EINA_UNUSED, const Efl_Event *ev)
{
   const Efl_Gfx_Event_Render_Post *post = ev->info;
   Eina_Rect *r;
   unsigned int i;

   EINA_ACCESSOR_FOREACH(post->updated_area, i, r)
     {
        (void) r->w;
     }
}

static void
flow_around(Eo *scene)
{
   Eo *text, *picture;

   text = efl_add(EFL_CANVAS_TEXTBLOCK_CLASS, scene);
   picture = efl_add(EFL_CANVAS_RECTANGLE_CLASS, scene);

   if (efl_canvas_textblock_obstacle_add(text, picture))
     {
        efl_gfx_entity_position_set(picture, EINA_POSITION2D(20, 20));
        efl_canvas_textblock_obstacles_update(text);
        efl_canvas_textblock_obstacle_del(text, picture);
     }

   efl_event_callback_add(scene, EFL_CANVAS_SCENE_EVENT_RENDER_POST,
                          on_render_post, NULL);
}

int
main(void)
{
   const void * volatile syms[] = {
      (const void *) draw_on,
      (const void *) watch_gestures,
      (const void *) fill_a_grid,
      (const void *) label_a_chart,
      (const void *) flow_around,
   };

   (void) syms;

   return 0;
}
