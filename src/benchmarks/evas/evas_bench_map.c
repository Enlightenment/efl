/*
 * Software map rendering benchmark.
 *
 * Redraws one large mapped image per frame: sampled or smooth, smooth on an
 * anti-aliased object (which has its own rasterizer), flat (turned in the
 * screen plane) or at an angle.
 *
 * Moves the map of a vector object every frame: a vector object is drawn into a
 * surface of its own, which the move has no reason to draw again.
 */
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h>
#include <stdio.h>

#include "Evas.h"
#include "Evas_Engine_Buffer.h"
#include "evas_bench.h"

#define CANVAS_W 800
#define CANVAS_H 600

#define SRC_W 720
#define SRC_H 420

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
_frames(int frames, Eina_Bool smooth, Eina_Bool anti_alias, Eina_Bool angled)
{
   const int x[4] = { 50, 750, 750, 50 }, y[4] = { 30, 30, 570, 570 };
   const int u[4] = { 0, SRC_W, SRC_W, 0 }, v[4] = { 0, 0, SRC_H, SRC_H };
   Evas *e;
   Evas_Object *img;
   Evas_Map *map;
   unsigned int *pixels, *source;
   int i;

   pixels = malloc(CANVAS_W * CANVAS_H * sizeof(*pixels));
   if (!pixels) return;
   e = _setup_evas(pixels);

   img = evas_object_image_filled_add(e);
   evas_object_image_size_set(img, SRC_W, SRC_H);
   source = evas_object_image_data_get(img, EINA_TRUE);
   for (i = 0; i < (SRC_W * SRC_H); i++)
     source[i] = 0xff000000 | ((i * 2654435761u) >> 8);
   evas_object_image_data_set(img, source);
   evas_object_image_data_update_add(img, 0, 0, SRC_W, SRC_H);
   evas_object_resize(img, SRC_W, SRC_H);
   evas_object_anti_alias_set(img, anti_alias);
   evas_object_show(img);

   map = evas_map_new(4);
   for (i = 0; i < 4; i++)
     {
        int z = (angled && ((i == 1) || (i == 2))) ? 300 : 0;

        evas_map_point_coord_set(map, i, x[i], y[i], z);
        evas_map_point_image_uv_set(map, i, u[i], v[i]);
     }
   if (angled)
     evas_map_util_3d_perspective(map, CANVAS_W / 2, CANVAS_H / 2, 0, 500);
   else
     /* an upright rectangle would be drawn by the image scaler instead */
     evas_map_util_rotate(map, 10, CANVAS_W / 2, CANVAS_H / 2);
   evas_map_smooth_set(map, smooth);
   evas_object_map_set(img, map);
   evas_object_map_enable_set(img, EINA_TRUE);

   for (i = 0; i < frames; i++)
     {
        evas_damage_rectangle_add(e, 0, 0, CANVAS_W, CANVAS_H);
        evas_render_updates_free(evas_render_updates(e));
     }

   evas_map_free(map);
   evas_free(e);
   free(pixels);
}

static void
_move_vector(int frames)
{
   Evas *e;
   Evas_Object *vg;
   Evas_Vg_Container *root;
   Evas_Vg_Shape *shape;
   Evas_Map *map;
   unsigned int *pixels;
   int i;

   pixels = malloc(CANVAS_W * CANVAS_H * sizeof(*pixels));
   if (!pixels) return;
   e = _setup_evas(pixels);

   vg = evas_object_vg_add(e);
   root = evas_vg_container_add(vg);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_rect(shape, 0, 0, SRC_W, SRC_H, 40, 40);
   evas_vg_node_color_set(shape, 0, 0, 128, 128);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_circle(shape, SRC_W / 2, SRC_H / 2, SRC_H / 3);
   evas_vg_node_color_set(shape, 128, 0, 0, 128);
   evas_object_vg_root_node_set(vg, root);
   evas_object_resize(vg, SRC_W, SRC_H);
   evas_object_show(vg);

   map = evas_map_new(4);
   for (i = 0; i < frames; i++)
     {
        evas_map_util_points_populate_from_geometry(map, i % (CANVAS_W - SRC_W),
                                                    i % (CANVAS_H - SRC_H),
                                                    SRC_W, SRC_H, 0);
        evas_object_map_set(vg, map);
        evas_object_map_enable_set(vg, EINA_TRUE);
        evas_render_updates_free(evas_render_updates(e));
     }

   evas_map_free(map);
   evas_free(e);
   free(pixels);
}

/* The same through Efl.Gfx.Mapping, started over every frame as animations do. */
static void
_move_vector_mapping(int frames)
{
   Evas *e;
   Evas_Object *vg;
   Evas_Vg_Container *root;
   Evas_Vg_Shape *shape;
   unsigned int *pixels;
   int i;

   pixels = malloc(CANVAS_W * CANVAS_H * sizeof(*pixels));
   if (!pixels) return;
   e = _setup_evas(pixels);

   vg = evas_object_vg_add(e);
   root = evas_vg_container_add(vg);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_rect(shape, 0, 0, SRC_W, SRC_H, 40, 40);
   evas_vg_node_color_set(shape, 0, 0, 128, 128);
   shape = evas_vg_shape_add(root);
   evas_vg_shape_append_circle(shape, SRC_W / 2, SRC_H / 2, SRC_H / 3);
   evas_vg_node_color_set(shape, 128, 0, 0, 128);
   evas_object_vg_root_node_set(vg, root);
   evas_object_resize(vg, SRC_W, SRC_H);
   evas_object_show(vg);

   for (i = 0; i < frames; i++)
     {
        efl_gfx_mapping_reset(vg);
        efl_gfx_mapping_translate(vg, i % (CANVAS_W - SRC_W), i % (CANVAS_H - SRC_H), 0);
        evas_render_updates_free(evas_render_updates(e));
     }

   evas_free(e);
   free(pixels);
}

#define MAP_BENCH(name, smooth, anti_alias, angled) \
static void \
name(int request) \
{ \
   _frames(request, smooth, anti_alias, angled); \
}

MAP_BENCH(_sampled, EINA_FALSE, EINA_FALSE, EINA_FALSE)
MAP_BENCH(_smooth, EINA_TRUE, EINA_FALSE, EINA_FALSE)
MAP_BENCH(_anti_alias, EINA_TRUE, EINA_TRUE, EINA_FALSE)
MAP_BENCH(_sampled_angled, EINA_FALSE, EINA_FALSE, EINA_TRUE)
MAP_BENCH(_smooth_angled, EINA_TRUE, EINA_FALSE, EINA_TRUE)
MAP_BENCH(_anti_alias_angled, EINA_TRUE, EINA_TRUE, EINA_TRUE)

void
evas_bench_map(Eina_Benchmark *bench)
{
   eina_benchmark_register(bench, "sampled", EINA_BENCHMARK(_sampled), 100, 500, 100);
   eina_benchmark_register(bench, "smooth", EINA_BENCHMARK(_smooth), 100, 500, 100);
   eina_benchmark_register(bench, "anti-alias", EINA_BENCHMARK(_anti_alias), 100, 500, 100);
   eina_benchmark_register(bench, "sampled-angled", EINA_BENCHMARK(_sampled_angled), 100, 500, 100);
   eina_benchmark_register(bench, "smooth-angled", EINA_BENCHMARK(_smooth_angled), 100, 500, 100);
   eina_benchmark_register(bench, "anti-alias-angled", EINA_BENCHMARK(_anti_alias_angled),
                           100, 500, 100);
   eina_benchmark_register(bench, "move-vector", EINA_BENCHMARK(_move_vector), 100, 500, 100);
   eina_benchmark_register(bench, "move-vector-mapping", EINA_BENCHMARK(_move_vector_mapping),
                           100, 500, 100);
}
