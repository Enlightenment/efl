/*
 * Vector gradient benchmark.
 *
 * Redraws many small vector objects filled with a linear gradient, the size of
 * buttons: either following a changing width, with the same colors, or with
 * colors that change every frame. Another case follows a changing width too,
 * in containers that are hidden. The last ones leave the objects as they are:
 * a translucent rectangle moves over all of them, a rectangle under them
 * changes color, or they move.
 */
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h>
#include <stdio.h>

#include "Evas.h"
#include "Evas_Engine_Buffer.h"
#include "evas_bench.h"

#define COLUMNS 8
#define ROWS 16
#define BUTTON_W 96
#define BUTTON_H 32

#define CANVAS_W (COLUMNS * BUTTON_W)
#define CANVAS_H (ROWS * BUTTON_H)

static Evas *
_setup_evas(void *pixels)
{
   Evas *evas;
   Evas_Engine_Info_Buffer *einfo;

   evas = evas_new();

   evas_output_method_set(evas, evas_render_method_lookup("buffer"));
   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(evas);

   einfo->info.depth_type = EVAS_ENGINE_BUFFER_DEPTH_RGB32;
   einfo->info.dest_buffer = pixels;
   einfo->info.dest_buffer_row_bytes = CANVAS_W * sizeof(int);

   evas_engine_info_set(evas, (Evas_Engine_Info *)einfo);

   evas_output_size_set(evas, CANVAS_W, CANVAS_H);
   evas_output_viewport_set(evas, 0, 0, CANVAS_W, CANVAS_H);

   return evas;
}

static void
_stops_set(Evas_Vg_Gradient *grad, int shade)
{
   const Evas_Vg_Gradient_Stop stops[] = {
      { 0.0, shade, 40, 80, 255 },
      { 0.5, 80, shade, 160, 255 },
      { 1.0, 20, 60, shade, 255 }
   };

   evas_vg_gradient_stop_set(grad, stops, EINA_C_ARRAY_LENGTH(stops));
}

static void
_frames(int frames, Eina_Bool resize, Eina_Bool recolor, Eina_Bool visible)
{
   Evas_Vg_Shape *shapes[COLUMNS * ROWS];
   Evas_Vg_Gradient *grads[COLUMNS * ROWS];
   Evas *e;
   unsigned int *pixels;
   unsigned int i;
   int frame;

   pixels = malloc(CANVAS_W * CANVAS_H * sizeof(*pixels));
   if (!pixels) return;
   e = _setup_evas(pixels);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(shapes); i++)
     {
        Evas_Object *vg = evas_object_vg_add(e);
        Evas_Vg_Container *root = evas_vg_container_add(vg);

        evas_object_geometry_set(vg, (i % COLUMNS) * BUTTON_W, (i / COLUMNS) * BUTTON_H,
                                 BUTTON_W, BUTTON_H);
        shapes[i] = evas_vg_shape_add(root);
        grads[i] = evas_vg_gradient_linear_add(root);
        _stops_set(grads[i], 128);
        evas_vg_gradient_linear_end_set(grads[i], BUTTON_W, 0);
        evas_vg_shape_fill_set(shapes[i], grads[i]);
        evas_vg_node_visible_set(root, visible);
        evas_object_vg_root_node_set(vg, root);
        evas_object_show(vg);
     }

   for (frame = 0; frame < frames; frame++)
     {
        int w = resize ? (BUTTON_W / 2) + (frame % (BUTTON_W / 2)) : BUTTON_W;

        for (i = 0; i < EINA_C_ARRAY_LENGTH(shapes); i++)
          {
             evas_vg_shape_reset(shapes[i]);
             evas_vg_shape_append_rect(shapes[i], 0, 0, w, BUTTON_H, 8, 8);
             if (resize) evas_vg_gradient_linear_end_set(grads[i], w, 0);
             if (recolor) _stops_set(grads[i], frame % 256);
          }
        evas_render_updates_free(evas_render_updates(e));
     }

   evas_free(e);
   free(pixels);
}

typedef enum
{
   STILL_OVER,
   STILL_UNDER,
   STILL_MOVE
} Still;

static Evas_Object *
_rectangle_add(Evas *e, int w, int h, int alpha)
{
   Evas_Object *rect = evas_object_rectangle_add(e);

   evas_object_color_set(rect, alpha, alpha, alpha, alpha);
   evas_object_geometry_set(rect, 0, 0, w, h);
   evas_object_show(rect);
   return rect;
}

static void
_still_frames(int frames, Still still)
{
   Evas_Object *vgs[COLUMNS * ROWS];
   Evas_Object *under, *over = NULL;
   Evas *e;
   unsigned int *pixels;
   unsigned int i;
   int frame;

   pixels = malloc(CANVAS_W * CANVAS_H * sizeof(*pixels));
   if (!pixels) return;
   e = _setup_evas(pixels);

   under = _rectangle_add(e, CANVAS_W, CANVAS_H, 255);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(vgs); i++)
     {
        Evas_Vg_Container *root;
        Evas_Vg_Shape *shape;
        Evas_Vg_Gradient *grad;

        vgs[i] = evas_object_vg_add(e);
        root = evas_vg_container_add(vgs[i]);
        evas_object_geometry_set(vgs[i], (i % COLUMNS) * BUTTON_W,
                                 (i / COLUMNS) * BUTTON_H, BUTTON_W, BUTTON_H);
        shape = evas_vg_shape_add(root);
        grad = evas_vg_gradient_linear_add(root);
        _stops_set(grad, 128);
        evas_vg_gradient_linear_end_set(grad, BUTTON_W, 0);
        evas_vg_shape_append_rect(shape, 0, 0, BUTTON_W, BUTTON_H, 8, 8);
        evas_vg_shape_fill_set(shape, grad);
        evas_object_vg_root_node_set(vgs[i], root);
        evas_object_show(vgs[i]);
     }
   if (still == STILL_OVER) over = _rectangle_add(e, BUTTON_W, BUTTON_H, 128);
   evas_render_updates_free(evas_render_updates(e));

   for (frame = 0; frame < frames; frame++)
     {
        if (still == STILL_OVER)
          evas_object_move(over, (frame * 7) % (CANVAS_W - BUTTON_W),
                           (frame * 5) % (CANVAS_H - BUTTON_H));
        else if (still == STILL_UNDER)
          evas_object_color_set(under, frame % 256, frame % 256, frame % 256, 255);
        else
          {
             for (i = 0; i < EINA_C_ARRAY_LENGTH(vgs); i++)
               {
                  evas_object_move(vgs[i], ((i % COLUMNS) * BUTTON_W) + (frame % 8),
                                   (i / COLUMNS) * BUTTON_H);
               }
          }
        evas_render_updates_free(evas_render_updates(e));
     }

   evas_free(e);
   free(pixels);
}

static void
_static(int request)
{
   _still_frames(request, STILL_OVER);
}

static void
_under(int request)
{
   _still_frames(request, STILL_UNDER);
}

static void
_move(int request)
{
   _still_frames(request, STILL_MOVE);
}

static void
_resize(int request)
{
   _frames(request, EINA_TRUE, EINA_FALSE, EINA_TRUE);
}

static void
_recolor(int request)
{
   _frames(request, EINA_FALSE, EINA_TRUE, EINA_TRUE);
}

static void
_resize_hidden(int request)
{
   _frames(request, EINA_TRUE, EINA_FALSE, EINA_FALSE);
}

void
evas_bench_vg_gradient(Eina_Benchmark *bench)
{
   eina_benchmark_register(bench, "resize", EINA_BENCHMARK(_resize), 100, 500, 100);
   eina_benchmark_register(bench, "recolor", EINA_BENCHMARK(_recolor), 100, 500, 100);
   eina_benchmark_register(bench, "resize-hidden", EINA_BENCHMARK(_resize_hidden), 100, 500, 100);
   eina_benchmark_register(bench, "static", EINA_BENCHMARK(_static), 100, 500, 100);
   eina_benchmark_register(bench, "under", EINA_BENCHMARK(_under), 100, 500, 100);
   eina_benchmark_register(bench, "move", EINA_BENCHMARK(_move), 100, 500, 100);
}
