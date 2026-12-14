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

   /* a solid block of colour */
   rect = efl_add(EFL_CANVAS_RECTANGLE_CLASS, scene);
   efl_gfx_color_set(rect, 255, 0, 0, 255);
   efl_gfx_entity_geometry_set(rect, EINA_RECT(0, 0, 100, 50));
   efl_gfx_entity_visible_set(rect, EINA_TRUE);

   /* a filled triangle */
   poly = efl_add(EFL_CANVAS_POLYGON_CLASS, scene);
   efl_canvas_polygon_point_add(poly, EINA_POSITION2D(0, 0));
   efl_canvas_polygon_point_add(poly, EINA_POSITION2D(50, 0));
   efl_canvas_polygon_point_add(poly, EINA_POSITION2D(25, 40));
   efl_gfx_color_set(poly, 0, 0, 255, 255);
   efl_canvas_polygon_points_clear(poly);
}

int
main(void)
{
   const void * volatile sym = (const void *) draw_on;

   (void) sym;

   return 0;
}
