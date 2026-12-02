/*
 * Buffer canvas damage benchmark.
 *
 * A 1920x1080 canvas with a screenful of static rectangles, of which one
 * small rectangle moves a few pixels each frame, as a pointer or a caret
 * would. A buffer canvas keeps its pixels from one frame to the next, so a
 * frame only needs to redraw what moved.
 */
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h>

#include "Evas.h"
#include "Evas_Engine_Buffer.h"
#include "evas_bench.h"

#define CANVAS_W 1920
#define CANVAS_H 1080

#define COLUMNS 8
#define ROWS 6
#define MOVER_SIZE 32

static Evas *
_setup_evas(int depth_type)
{
   Evas *evas;
   Evas_Engine_Info_Buffer *einfo;

   evas = evas_new();

   evas_output_method_set(evas, evas_render_method_lookup("buffer"));
   evas_output_size_set(evas, CANVAS_W, CANVAS_H);
   evas_output_viewport_set(evas, 0, 0, CANVAS_W, CANVAS_H);
   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(evas);

   einfo->info.depth_type = depth_type;
   einfo->info.dest_buffer = malloc(sizeof(int) * CANVAS_W * CANVAS_H);
   einfo->info.dest_buffer_row_bytes = CANVAS_W * sizeof(int);

   evas_engine_info_set(evas, (Evas_Engine_Info *)einfo);

   return evas;
}

static Evas_Object *
_scene_populate(Evas *e)
{
   Evas_Object *o;
   int x, y;

   for (y = 0; y < ROWS; y++)
     for (x = 0; x < COLUMNS; x++)
       {
          o = evas_object_rectangle_add(e);
          evas_object_color_set(o, 20 + (x * 25), 40 + (y * 30), 200, 255);
          evas_object_geometry_set(o, x * (CANVAS_W / COLUMNS),
                                   y * (CANVAS_H / ROWS),
                                   CANVAS_W / COLUMNS, CANVAS_H / ROWS);
          evas_object_show(o);
       }

   o = evas_object_rectangle_add(e);
   evas_object_color_set(o, 255, 255, 255, 255);
   evas_object_resize(o, MOVER_SIZE, MOVER_SIZE);
   evas_object_show(o);
   return o;
}

static void
_bench_move(int depth_type, int request)
{
   Evas *e = _setup_evas(depth_type);
   Evas_Object *mover = _scene_populate(e);
   Eina_List *updates;
   int f;

   updates = evas_render_updates(e);
   evas_render_updates_free(updates);

   for (f = 0; f < request; f++)
     {
        evas_object_move(mover, (f * 7) % (CANVAS_W - MOVER_SIZE),
                         (f * 5) % (CANVAS_H - MOVER_SIZE));
        updates = evas_render_updates(e);
        evas_render_updates_free(updates);
     }

   free(((Evas_Engine_Info_Buffer *)evas_engine_info_get(e))->info.dest_buffer);
   evas_free(e);
}

static void
_bench_move_rgb32(int request)
{
   _bench_move(EVAS_ENGINE_BUFFER_DEPTH_RGB32, request);
}

static void
_bench_move_argb32(int request)
{
   _bench_move(EVAS_ENGINE_BUFFER_DEPTH_ARGB32, request);
}

void
evas_bench_buffer_damage(Eina_Benchmark *bench)
{
   eina_benchmark_register(bench, "move-rgb32",
                           EINA_BENCHMARK(_bench_move_rgb32),
                           50, 250, 50);
   eina_benchmark_register(bench, "move-argb32",
                           EINA_BENCHMARK(_bench_move_argb32),
                           50, 250, 50);
}
