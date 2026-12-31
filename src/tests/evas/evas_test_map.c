#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include <Evas.h>
#include <Ecore_Evas.h>
#include <Ecore.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

EFL_START_TEST(evas_object_map_api)
{
   Evas_Coord x, y, z;
   int r, g, b, a;
   Evas_Map *map;

   map = evas_map_new(4);
   ck_assert_int_eq(evas_map_count_get(map), 4);

   evas_map_alpha_set(map, EINA_TRUE);
   ck_assert(evas_map_alpha_get(map));

   evas_map_alpha_set(map, EINA_FALSE);
   ck_assert(!evas_map_alpha_get(map));

   evas_map_smooth_set(map, EINA_TRUE);
   ck_assert(evas_map_smooth_get(map));

   evas_map_smooth_set(map, EINA_FALSE);
   ck_assert(!evas_map_smooth_get(map));

   evas_map_util_object_move_sync_set(map, EINA_TRUE);
   ck_assert(evas_map_util_object_move_sync_get(map));

   evas_map_util_object_move_sync_set(map, EINA_FALSE);
   ck_assert(!evas_map_util_object_move_sync_get(map));

   evas_map_point_coord_set(map, 0, 10, 20, 30);
   evas_map_point_coord_get(map, 0, &x, &y, &z);
   ck_assert((x == 10) && (y == 20) && (z == 30));

   evas_map_point_coord_set(map, 1, 40, 50, 60);
   evas_map_point_coord_get(map, 1, &x, &y, &z);
   ck_assert((x == 40) && (y == 50) && (z == 60));

   evas_map_point_coord_set(map, 2, 70, 80, 90);
   evas_map_point_coord_get(map, 2, &x, &y, &z);
   ck_assert((x == 70) && (y == 80) && (z == 90));

   evas_map_point_coord_set(map, 3, 100, 110, 120);
   evas_map_point_coord_get(map, 3, &x, &y, &z);
   ck_assert((x == 100) && (y == 110) && (z == 120));

   evas_map_point_color_set(map, 0, 0, 0, 0, 255);
   evas_map_point_color_get(map, 0, &r, &g, &b, &a);
   ck_assert((r == 0) && (g == 0) && (b == 0) && (a == 255));

   evas_map_point_color_set(map, 1, 255, 0, 0, 255);
   evas_map_point_color_get(map, 1, &r, &g, &b, &a);
   ck_assert((r == 255) && (g == 0) && (b == 0) && (a == 255));

   evas_map_point_color_set(map, 2, 255, 255, 0, 255);
   evas_map_point_color_get(map, 2, &r, &g, &b, &a);
   ck_assert((r == 255) && (g == 255) && (b == 0) && (a == 255));

   evas_map_point_color_set(map, 3, 255, 255, 255, 255);
   evas_map_point_color_get(map, 3, &r, &g, &b, &a);
   ck_assert((r == 255) && (g == 255) && (b == 255) && (a == 255));

   evas_map_free(map);
}
EFL_END_TEST

EFL_START_TEST(evas_object_map_rect)
{
   Evas *e;
   Evas_Object *rect;
   Evas_Map *map;
   Evas_Coord x, y, z;
   double u, v;

   e = _setup_evas();
   rect = evas_object_rectangle_add(e);
   evas_object_resize(rect, 100, 100);

   map = evas_map_new(4);
   evas_map_util_points_populate_from_object(map, rect);

   evas_map_point_coord_get(map, 0, &x, &y, &z);
   ck_assert((x == 0) && (y == 0) && (z == 0));

   evas_map_point_coord_get(map, 1, &x, &y, &z);
   ck_assert((x == 100) && (y == 0) && (z == 0));
   
   evas_map_point_coord_get(map, 2, &x, &y, &z);
   ck_assert((x == 100) && (y == 100) && (z == 0));

   evas_map_point_coord_get(map, 3, &x, &y, &z);
   ck_assert((x == 0) && (y == 100) && (z == 0));

   evas_map_point_image_uv_get(map, 0, &u, &v);
   ck_assert((u == 0) && (v == 0));

   evas_map_point_image_uv_get(map, 1, &u, &v);
   ck_assert((u == 100) && (v == 0));

   evas_map_point_image_uv_get(map, 2, &u, &v);
   ck_assert((u == 100) && (v == 100));

   evas_map_point_image_uv_get(map, 3, &u, &v);
   ck_assert((u == 0) && (v == 100));

   evas_map_free(map);
   evas_free(e);
}
EFL_END_TEST

#define PERSP_TEX 256
#define PERSP_FOC 100

/* A face seen at an angle: its left edge in the screen plane, its right edge
 * further away. Both edges are vertical, so the source column depends only on
 * the screen x and the source row only on the place between the slanted top
 * and bottom edges. */
typedef struct
{
   int left, right;        /* screen x of the two edges */
   int top, bottom;        /* screen y of the left edge */
   int far_top, far_bottom;
   int far;                /* how many times further the right edge is */
} Persp_Face;

static void
_persp_face_set(Evas_Map *map, int first, const Persp_Face *face)
{
   const int cy = 150;
   const int z = (face->far - 1) * PERSP_FOC;
   const int x[4] = { face->left, face->right * face->far,
                      face->right * face->far, face->left };
   const int y[4] = { face->top, cy + ((face->far_top - cy) * face->far),
                      cy + ((face->far_bottom - cy) * face->far), face->bottom };
   const int u[4] = { 0, PERSP_TEX, PERSP_TEX, 0 };
   const int v[4] = { 0, 0, PERSP_TEX, PERSP_TEX };
   int i;

   for (i = 0; i < 4; i++)
     {
        evas_map_point_coord_set(map, first + i, x[i], y[i],
                                 ((i == 1) || (i == 2)) ? z : 0);
        evas_map_point_image_uv_set(map, first + i, u[i], v[i]);
        evas_map_point_color_set(map, first + i, 255, 255, 255, 255);
     }
}

/* The source column a true projection shows at screen position x */
static double
_persp_column(const Persp_Face *face, double x)
{
   const double q_far = 1.0 / face->far;
   const double t = (x - face->left) / (face->right - face->left);

   return ((t * q_far) / (1.0 + (t * (q_far - 1.0)))) * PERSP_TEX;
}

/* Every pixel well inside the face must show a source column found within
 * that pixel under a true projection, give or take a quarter of a pixel
 * and the rounding of the texel coordinates. Rows ending on a slanted edge
 * are left out: span ends there are only placed to the whole pixel. */
static void
_persp_face_check(const unsigned int *pixels, int stride, const Persp_Face *face)
{
   int x, y, checked = 0, wrong = 0;
   int worst = 0, worst_x = 0, worst_y = 0;

   for (x = face->left + 3; x < face->right - 3; x++)
     {
        const double t = (x + 0.5 - face->left) / (face->right - face->left);
        const double first = _persp_column(face, x);
        const double last = _persp_column(face, x + 1);
        const double slack = 2 + ((last - first) / 4);
        const double top = face->top + (t * (face->far_top - face->top));
        const double bottom = face->bottom + (t * (face->far_bottom - face->bottom));
        const double dv = PERSP_TEX / (bottom - top);

        for (y = ((face->top > face->far_top) ? face->top : face->far_top) + 3;
             y < ((face->bottom < face->far_bottom) ? face->bottom : face->far_bottom) - 3;
             y++)
          {
             const unsigned int pixel = pixels[(y * stride) + x];
             const double v = ((y + 0.5 - top) / (bottom - top)) * PERSP_TEX;
             const int column = (pixel >> 16) & 0xff;
             const int off_u = abs(column - (int)((first + last) / 2));
             const int off_v = abs((int)((pixel >> 8) & 0xff) - (int)v);

             checked++;
             if ((column < (first - slack)) || (column > (last + slack)) || (off_v > (3 + dv)))
               wrong++;
             if (off_u > worst)
               {
                  worst = off_u;
                  worst_x = x;
                  worst_y = y;
               }
          }
     }
   ck_assert_int_gt(checked, 2500);
   ck_assert_msg(!wrong, "%d of %d pixels show the wrong texel, worst %d columns off at %d,%d",
                 wrong, checked, worst, worst_x, worst_y);
}

#define PERSP_W 500
#define PERSP_H 300

/* The engine the perspective checks draw with. GL needs a display: without
 * one its tests have nothing to run on, as the other GL tests here. */
static const char *_map_engine = "buffer";

typedef struct
{
   Ecore_Evas *ee;
   Evas_Object *snap;
   Eina_Tmpstr *file;
   unsigned int *pixels;
   Eina_Bool saved;
} Map_Canvas;

static void
_map_canvas_save(void *data, Evas *e EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Map_Canvas *c = data;

   c->saved = evas_object_image_save(c->snap, c->file, NULL, NULL);
}

static Eina_Bool
_map_canvas_new(Map_Canvas *c)
{
   memset(c, 0, sizeof(*c));
   if (!strcmp(_map_engine, "buffer"))
     c->ee = ecore_evas_buffer_new(PERSP_W, PERSP_H);
   else
     c->ee = ecore_evas_new(_map_engine, 0, 0, PERSP_W, PERSP_H, NULL);
   if (!c->ee)
     {
        printf("Could not create a %s canvas, skipping.\n", _map_engine);
        return EINA_FALSE;
     }
   ecore_evas_show(c->ee);
   ecore_evas_manual_render_set(c->ee, EINA_TRUE);
   c->pixels = malloc(PERSP_W * PERSP_H * sizeof(*c->pixels));
   fail_if(!c->pixels);
   return EINA_TRUE;
}

/* Renders the canvas and returns a copy of the whole frame */
static const unsigned int *
_map_canvas_pixels(Map_Canvas *c)
{
   Ecore_Evas *loader;
   Evas_Object *im;
   const unsigned int *frame;
   Evas *e = ecore_evas_get(c->ee);
   int fd, w = 0, h = 0;

   evas_damage_rectangle_add(e, 0, 0, PERSP_W, PERSP_H);
   if (!strcmp(_map_engine, "buffer"))
     {
        ecore_evas_manual_render(c->ee);
        memcpy(c->pixels, ecore_evas_buffer_pixels_get(c->ee),
               PERSP_W * PERSP_H * sizeof(*c->pixels));
        return c->pixels;
     }

   /* GL frames are read back through a snapshot over everything else */
   c->snap = evas_object_image_filled_add(e);
   evas_object_image_snapshot_set(c->snap, EINA_TRUE);
   evas_object_resize(c->snap, PERSP_W, PERSP_H);
   evas_object_show(c->snap);
   fd = eina_file_mkstemp("evas_test_map_XXXXXX.png", &c->file);
   fail_if(fd < 0);
   close(fd);
   c->saved = EINA_FALSE;
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, _map_canvas_save, c);
   ecore_evas_manual_render(c->ee);
   evas_event_callback_del(e, EVAS_CALLBACK_RENDER_POST, _map_canvas_save);
   fail_if(!c->saved);

   loader = ecore_evas_buffer_new(1, 1);
   im = evas_object_image_add(ecore_evas_get(loader));
   evas_object_image_file_set(im, c->file, NULL);
   evas_object_image_size_get(im, &w, &h);
   fail_if((w != PERSP_W) || (h != PERSP_H));
   frame = evas_object_image_data_get(im, EINA_FALSE);
   fail_if(!frame);
   memcpy(c->pixels, frame, PERSP_W * PERSP_H * sizeof(*c->pixels));
   evas_object_del(im);
   ecore_evas_free(loader);
   unlink(c->file);
   eina_tmpstr_del(c->file);
   evas_object_del(c->snap);
   return c->pixels;
}

static void
_map_canvas_free(Map_Canvas *c)
{
   ecore_evas_free(c->ee);
   free(c->pixels);
}

static void
_persp_check(const Persp_Face *faces, int count, Eina_Bool smooth,
             Eina_Bool anti_alias)
{
   Map_Canvas c;
   Evas_Object *img;
   Evas_Map *map;
   unsigned int *source;
   const unsigned int *pixels;
   int i, x, y;

   if (!_map_canvas_new(&c)) return;
   img = evas_object_image_filled_add(ecore_evas_get(c.ee));
   evas_object_image_size_set(img, PERSP_TEX, PERSP_TEX);
   source = evas_object_image_data_get(img, EINA_TRUE);
   for (y = 0; y < PERSP_TEX; y++)
     for (x = 0; x < PERSP_TEX; x++)
       source[(y * PERSP_TEX) + x] = 0xff000000 | (x << 16) | (y << 8);
   evas_object_image_data_set(img, source);
   evas_object_image_data_update_add(img, 0, 0, PERSP_TEX, PERSP_TEX);
   evas_object_resize(img, PERSP_TEX, PERSP_TEX);
   evas_object_show(img);

   map = evas_map_new(4 * count);
   for (i = 0; i < count; i++)
     _persp_face_set(map, 4 * i, &faces[i]);
   evas_map_util_3d_perspective(map, 0, 150, 0, PERSP_FOC);
   evas_map_smooth_set(map, smooth);
   evas_object_anti_alias_set(img, anti_alias);
   evas_object_map_set(img, map);
   evas_object_map_enable_set(img, EINA_TRUE);

   pixels = _map_canvas_pixels(&c);
   for (i = 0; i < count; i++)
     _persp_face_check(pixels, PERSP_W, &faces[i]);

   evas_map_free(map);
   _map_canvas_free(&c);
}

/* right edge twice as far */
static const Persp_Face _persp_slight = { 10, 210, 10, 290, 80, 220, 2 };
/* right edge fourteen times as far, so a fourteenth as high: the texture is
 * squeezed hard there */
static const Persp_Face _persp_steep = { 10, 210, 10, 290, 140, 160, 14 };

EFL_START_TEST(evas_object_map_perspective_texture)
{
   _persp_check(&_persp_slight, 1, EINA_FALSE, EINA_FALSE);
   _persp_check(&_persp_slight, 1, EINA_TRUE, EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(evas_object_map_perspective_steep)
{
   _persp_check(&_persp_steep, 1, EINA_FALSE, EINA_FALSE);
   _persp_check(&_persp_steep, 1, EINA_TRUE, EINA_FALSE);
}
EFL_END_TEST

/* Maps of more than four points draw one face for every four of them, and
 * all of them share the map's perspective. */
EFL_START_TEST(evas_object_map_perspective_many_faces)
{
   const Persp_Face faces[2] =
   {
      { 10, 210, 10, 290, 80, 220, 2 },
      { 250, 450, 10, 290, 80, 220, 2 },
   };

   _persp_check(faces, 2, EINA_FALSE, EINA_FALSE);
}
EFL_END_TEST

/* Smooth maps of anti-aliased objects are drawn by another rasterizer */
EFL_START_TEST(evas_object_map_perspective_anti_alias)
{
   const Persp_Face faces[2] =
   {
      { 10, 210, 10, 290, 80, 220, 2 },
      { 250, 450, 10, 290, 80, 220, 2 },
   };

   _persp_check(&_persp_slight, 1, EINA_TRUE, EINA_TRUE);
   _persp_check(&_persp_steep, 1, EINA_TRUE, EINA_TRUE);
   _persp_check(faces, 2, EINA_TRUE, EINA_TRUE);
}
EFL_END_TEST

/* Vertex colors follow the face like the texture does: shade a white image
 * from black on the near edge to white on the far one, and every pixel shows
 * where along the face its color was taken. */
static void
_persp_shade_check(const Persp_Face *face, Eina_Bool smooth, Eina_Bool anti_alias)
{
   Map_Canvas canvas;
   Evas_Object *img;
   Evas_Map *map;
   unsigned int *source;
   const unsigned int *pixels;
   int i, x, y, checked = 0, wrong = 0, worst = 0;

   if (!_map_canvas_new(&canvas)) return;
   img = evas_object_image_filled_add(ecore_evas_get(canvas.ee));
   evas_object_image_size_set(img, PERSP_TEX, PERSP_TEX);
   source = evas_object_image_data_get(img, EINA_TRUE);
   memset(source, 0xff, PERSP_TEX * PERSP_TEX * sizeof(*source));
   evas_object_image_data_set(img, source);
   evas_object_image_data_update_add(img, 0, 0, PERSP_TEX, PERSP_TEX);
   evas_object_resize(img, PERSP_TEX, PERSP_TEX);
   evas_object_show(img);

   map = evas_map_new(4);
   _persp_face_set(map, 0, face);
   for (i = 0; i < 4; i++)
     {
        int c = ((i == 1) || (i == 2)) ? 255 : 0;

        evas_map_point_color_set(map, i, c, c, c, 255);
     }
   evas_map_util_3d_perspective(map, 0, 150, 0, PERSP_FOC);
   evas_map_smooth_set(map, smooth);
   evas_object_anti_alias_set(img, anti_alias);
   evas_object_map_set(img, map);
   evas_object_map_enable_set(img, EINA_TRUE);
   pixels = _map_canvas_pixels(&canvas);

   for (x = face->left + 3; x < face->right - 3; x++)
     {
        const double first = _persp_column(face, x);
        const double last = _persp_column(face, x + 1);
        const double slack = 4 + ((last - first) / 4);

        for (y = face->far_top + 3; y < face->far_bottom - 3; y++)
          {
             const int shade = (pixels[(y * PERSP_W) + x] >> 16) & 0xff;
             const int off = abs(shade - (int)((first + last) / 2));

             checked++;
             if ((shade < (first - slack)) || (shade > (last + slack))) wrong++;
             if (off > worst) worst = off;
          }
     }
   ck_assert_int_gt(checked, 2500);
   ck_assert_msg(!wrong, "%s%s: %d of %d pixels show the wrong shade, worst %d off",
                 smooth ? "smooth" : "nearest", anti_alias ? " anti-aliased" : "",
                 wrong, checked, worst);

   evas_map_free(map);
   _map_canvas_free(&canvas);
}

EFL_START_TEST(evas_object_map_perspective_colors)
{
   _persp_shade_check(&_persp_slight, EINA_FALSE, EINA_FALSE);
   _persp_shade_check(&_persp_slight, EINA_TRUE, EINA_FALSE);
   _persp_shade_check(&_persp_steep, EINA_FALSE, EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(evas_object_map_perspective_colors_anti_alias)
{
   _persp_shade_check(&_persp_slight, EINA_TRUE, EINA_TRUE);
   _persp_shade_check(&_persp_steep, EINA_TRUE, EINA_TRUE);
}
EFL_END_TEST

/* Blending between texels must stay between them. The edges of a turned map
 * put pixels a hair before the source, where the anti-aliased rasterizer
 * extrapolated away from the first row or column. */
EFL_START_TEST(evas_object_map_anti_alias_edges)
{
   const int sw = 37, sh = 23;
   Ecore_Evas *ee;
   Evas_Object *bg, *img;
   Evas_Map *map;
   unsigned int *source;
   const unsigned int *pixels;
   int x, y, i, j, along, wrong = 0, low = 255, high = 0;

   ee = ecore_evas_buffer_new(160, 120);
   ecore_evas_show(ee);
   bg = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_resize(bg, 160, 120);
   evas_object_show(bg);
   img = evas_object_image_filled_add(ecore_evas_get(ee));
   evas_object_image_size_set(img, sw, sh);
   evas_object_resize(img, sw, sh);
   evas_object_anti_alias_set(img, EINA_TRUE);
   evas_object_show(img);
   map = evas_map_new(4);

   /* stripes of two grays, across then down: a checker would average the
    * overshoot of one row with that of the next */
   for (along = 0; along < 2; along++)
     {
        source = evas_object_image_data_get(img, EINA_TRUE);
        for (y = 0; y < sh; y++)
          for (x = 0; x < sw; x++)
            source[(y * sw) + x] = ((along ? y : x) & 1) ? 0xffa0a0a0 : 0xff606060;
        evas_object_image_data_set(img, source);
        evas_object_image_data_update_add(img, 0, 0, sw, sh);

        for (i = 0; i < 100; i++)
          {
             const int w = 20 + ((i * 37) % 90), h = 15 + ((i * 23) % 80);

             evas_map_util_points_populate_from_geometry
               (map, 10 + ((i * 13) % 50), 5 + ((i * 7) % 30), w, h, 0);
             for (j = 0; j < 4; j++)
               evas_map_point_image_uv_set(map, j, ((j == 1) || (j == 2)) ? sw : 0,
                                           (j >= 2) ? sh : 0);
             evas_map_util_rotate(map, 3.7 * (i + 1), 80, 60);
             evas_map_smooth_set(map, EINA_TRUE);
             evas_object_map_set(img, map);
             evas_object_map_enable_set(img, EINA_TRUE);
             evas_damage_rectangle_add(ecore_evas_get(ee), 0, 0, 160, 120);
             ecore_evas_manual_render(ee);
             pixels = ecore_evas_buffer_pixels_get(ee);
             for (j = 0; j < (160 * 120); j++)
               {
                  int gray = pixels[j] & 0xff;

                  /* the white around the map */
                  if (pixels[j] == 0xffffffff) continue;
                  if (gray < low) low = gray;
                  if (gray > high) high = gray;
                  if ((gray < 0x5f) || (gray > 0xa1)) wrong++;
               }
          }
     }
   ck_assert_msg(!wrong, "%d pixels outside the source grays, from %d to %d",
                 wrong, low, high);

   evas_map_free(map);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* Vertex colors are limited to their range too: extrapolated past it at an
 * edge, a channel of the anti-aliased rasterizer ran into its neighbours.
 * A white image shaded from black to white stays gray. */
EFL_START_TEST(evas_object_map_anti_alias_edge_colors)
{
   Ecore_Evas *ee;
   Evas_Object *bg, *img;
   Evas_Map *map;
   unsigned int *source;
   const unsigned int *pixels;
   int i, j, wrong = 0;
   unsigned int first = 0;

   ee = ecore_evas_buffer_new(160, 120);
   ecore_evas_show(ee);
   bg = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_resize(bg, 160, 120);
   evas_object_show(bg);
   img = evas_object_image_filled_add(ecore_evas_get(ee));
   evas_object_image_size_set(img, 37, 23);
   source = evas_object_image_data_get(img, EINA_TRUE);
   memset(source, 0xff, 37 * 23 * sizeof(*source));
   evas_object_image_data_set(img, source);
   evas_object_image_data_update_add(img, 0, 0, 37, 23);
   evas_object_resize(img, 37, 23);
   evas_object_anti_alias_set(img, EINA_TRUE);
   evas_object_show(img);
   map = evas_map_new(4);

   for (i = 0; i < 400; i++)
     {
        const int w = 3 + ((i * 37) % 90), h = 3 + ((i * 23) % 80);

        evas_map_util_points_populate_from_geometry
          (map, 10 + ((i * 13) % 50), 5 + ((i * 7) % 30), w, h, 0);
        for (j = 0; j < 4; j++)
          {
             int c = ((j == 1) || (j == 2)) ? 255 : 0;

             evas_map_point_image_uv_set(map, j, c ? 37 : 0, (j >= 2) ? 23 : 0);
             evas_map_point_color_set(map, j, c, c, c, 255);
          }
        /* one corner pulled elsewhere: such faces fold over */
        evas_map_point_coord_set(map, i % 4, (i * 53) % 160, (i * 41) % 120, 0);
        evas_map_util_rotate(map, 3.7 * (i + 1), 80, 60);
        evas_map_smooth_set(map, EINA_TRUE);
        evas_object_map_set(img, map);
        evas_object_map_enable_set(img, EINA_TRUE);
        evas_damage_rectangle_add(ecore_evas_get(ee), 0, 0, 160, 120);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        for (j = 0; j < (160 * 120); j++)
          {
             int r = (pixels[j] >> 16) & 0xff;
             int g = (pixels[j] >> 8) & 0xff;
             int b = pixels[j] & 0xff;

             if (((pixels[j] >> 24) == 0xff) && (abs(r - g) <= 2) && (abs(g - b) <= 2))
               continue;
             if (!wrong++) first = pixels[j];
          }
     }
   ck_assert_msg(!wrong, "%d pixels are not gray, the first is %08x", wrong, first);

   evas_map_free(map);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* One scene drawn by both engines: four faces, each a quarter of a smooth
 * gradient so that a texel or two of difference stays a few levels. */
typedef struct
{
   const char *name;
   int x[8], y[8], z[8];
   int points;
   double turn_y;        /* degrees about the scene's middle */
   int foc;              /* 0 for none */
   int cx, cy;           /* the eye, away from the middle of the canvas */
   /* inside a mapped parent, which is drawn in a surface of its own: the
    * face and the eye are then drawn away from their canvas positions */
   Eina_Bool nested;
} Map_Scene;

static const Map_Scene _map_scenes[] =
{
   { "turned face", { 150, 350, 350, 150 }, { 50, 50, 250, 250 }, { 0 }, 4, 40, 300, 180, 110 },
   { "turned the other way", { 100, 300, 300, 100 }, { 60, 60, 240, 240 }, { 0 }, 4, -55, 200, 180, 110 },
   { "off center", { 30, 230, 230, 30 }, { 20, 20, 140, 140 }, { 0, 150, 150, 0 }, 4, 0, 200, 180, 110 },
   { "eye low and right", { 150, 350, 350, 150 }, { 50, 50, 250, 250 }, { 0 }, 4, 40, 300,
     340, 230 },
   /* only the first four points of a map say whether it is a rectangle */
   { "rectangle then face", { 20, 120, 120, 20, 200, 400, 400, 200 },
     { 20, 20, 120, 120, 60, 60, 260, 260 }, { 0, 0, 0, 0, 0, 200, 200, 0 }, 8, 0, 300, 180, 110 },
   { "inside a mapped parent", { 150, 350, 350, 150 }, { 50, 50, 250, 250 }, { 0 }, 4, 40, 300,
     180, 110, EINA_TRUE },
   /* not an upright rectangle, which would be drawn as a plain image */
   { "corner behind the eye", { 150, 390, 350, 150 }, { 80, 60, 220, 220 },
     { 0, -400, 0, 0 }, 4, 0, 300, 180, 110 },
};

static unsigned int *
_map_scene_render(const char *engine, const Map_Scene *scene, Eina_Bool smooth)
{
   Map_Canvas c;
   Evas *e;
   Evas_Object *bg, *img;
   Evas_Map *map;
   unsigned int *source, *copy;
   int i, x, y;

   _map_engine = engine;
   if (!_map_canvas_new(&c))
     {
        _map_engine = "buffer";
        return NULL;
     }
   e = ecore_evas_get(c.ee);
   bg = evas_object_rectangle_add(e);
   evas_object_resize(bg, PERSP_W, PERSP_H);
   evas_object_show(bg);

   img = evas_object_image_filled_add(e);
   evas_object_image_size_set(img, PERSP_TEX, PERSP_TEX);
   source = evas_object_image_data_get(img, EINA_TRUE);
   for (y = 0; y < PERSP_TEX; y++)
     for (x = 0; x < PERSP_TEX; x++)
       source[(y * PERSP_TEX) + x] = 0xff000000 | ((x / 2) << 16) | ((y / 2) << 8) | 0x40;
   evas_object_image_data_set(img, source);
   evas_object_image_data_update_add(img, 0, 0, PERSP_TEX, PERSP_TEX);
   evas_object_resize(img, PERSP_TEX, PERSP_TEX);
   evas_object_show(img);

   map = evas_map_new(scene->points);
   for (i = 0; i < scene->points; i++)
     {
        int corner = i % 4;

        evas_map_point_coord_set(map, i, scene->x[i], scene->y[i], scene->z[i]);
        evas_map_point_image_uv_set(map, i, ((corner == 1) || (corner == 2)) ? PERSP_TEX : 0,
                                    (corner >= 2) ? PERSP_TEX : 0);
     }
   evas_map_util_3d_rotate(map, 0, scene->turn_y, 0, PERSP_W / 2, PERSP_H / 2, 0);
   evas_map_util_3d_perspective(map, scene->cx, scene->cy, 0, scene->foc);
   evas_map_smooth_set(map, smooth);
   evas_object_map_set(img, map);
   evas_object_map_enable_set(img, EINA_TRUE);
   if (scene->nested)
     {
        Evas_Object *parent;
        Evas_Map *still;

        parent = evas_object_box_add(e);
        evas_object_geometry_set(parent, 100, 30, 300, 240);
        evas_object_smart_member_add(img, parent);
        evas_object_show(parent);
        /* a map that moves nothing, which still makes a surface */
        still = evas_map_new(4);
        evas_map_util_points_populate_from_object(still, parent);
        evas_object_map_set(parent, still);
        evas_object_map_enable_set(parent, EINA_TRUE);
        evas_map_free(still);
     }

   copy = malloc(PERSP_W * PERSP_H * sizeof(*copy));
   fail_if(!copy);
   memcpy(copy, _map_canvas_pixels(&c), PERSP_W * PERSP_H * sizeof(*copy));
   evas_map_free(map);
   _map_canvas_free(&c);
   _map_engine = "buffer";
   return copy;
}

/* Edges are not placed identically, so this is for wrong shapes and texture:
 * pixels far apart, more of them than a few edges hold */
EFL_START_TEST(evas_object_map_gl_matches_software)
{
   size_t i;
   int failed = 0;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(_map_scenes); i++)
     {
        unsigned int *gl, *sw;
        int k, differ = 0;

        gl = _map_scene_render("opengl_x11", &_map_scenes[i], EINA_TRUE);
        if (!gl) return;
        sw = _map_scene_render("buffer", &_map_scenes[i], EINA_TRUE);
        for (k = 0; k < (PERSP_W * PERSP_H); k++)
          {
             int shift;

             for (shift = 0; shift < 24; shift += 8)
               if (abs((int)((gl[k] >> shift) & 0xff) - (int)((sw[k] >> shift) & 0xff)) > 12)
                 {
                    differ++;
                    break;
                 }
          }
        if (differ > 800)
          {
             fprintf(stderr, "%s: %d pixels differ from software\n",
                     _map_scenes[i].name, differ);
             failed++;
          }
        free(gl);
        free(sw);
     }
   ck_assert_int_eq(failed, 0);
}
EFL_END_TEST

/* The checks the software rasterizer passes, on a GL canvas */
EFL_START_TEST(evas_object_map_gl_perspective)
{
   const Persp_Face faces[2] =
   {
      { 10, 210, 10, 290, 80, 220, 2 },
      { 250, 450, 10, 290, 80, 220, 2 },
   };

   _map_engine = "opengl_x11";
   _persp_check(&_persp_slight, 1, EINA_TRUE, EINA_FALSE);
   _persp_check(&_persp_steep, 1, EINA_TRUE, EINA_FALSE);
   _persp_check(faces, 2, EINA_FALSE, EINA_FALSE);
   _persp_shade_check(&_persp_slight, EINA_TRUE, EINA_FALSE);
   _map_engine = "buffer";
}
EFL_END_TEST

/* The pixels a white face covers on a black GL canvas */
static unsigned int *
_gl_coverage(const Persp_Face *face, Eina_Bool angled)
{
   Map_Canvas c;
   Evas_Object *bg, *rect;
   Evas_Map *map;
   unsigned int *copy;
   int i;

   if (!_map_canvas_new(&c)) return NULL;
   bg = evas_object_rectangle_add(ecore_evas_get(c.ee));
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_resize(bg, PERSP_W, PERSP_H);
   evas_object_show(bg);
   rect = evas_object_image_filled_add(ecore_evas_get(c.ee));
   evas_object_image_size_set(rect, PERSP_TEX, PERSP_TEX);
   copy = evas_object_image_data_get(rect, EINA_TRUE);
   memset(copy, 0xff, PERSP_TEX * PERSP_TEX * sizeof(*copy));
   evas_object_image_data_set(rect, copy);
   evas_object_image_data_update_add(rect, 0, 0, PERSP_TEX, PERSP_TEX);
   evas_object_resize(rect, PERSP_TEX, PERSP_TEX);
   evas_object_show(rect);

   map = evas_map_new(4);
   _persp_face_set(map, 0, face);
   if (angled)
     evas_map_util_3d_perspective(map, 0, 150, 0, PERSP_FOC);
   else
     {
        /* the same corners on screen, without depth */
        const int x[4] = { face->left, face->right, face->right, face->left };
        const int y[4] = { face->top, face->far_top, face->far_bottom, face->bottom };

        for (i = 0; i < 4; i++)
          evas_map_point_coord_set(map, i, x[i], y[i], 0);
     }
   evas_object_map_set(rect, map);
   evas_object_map_enable_set(rect, EINA_TRUE);

   copy = malloc(PERSP_W * PERSP_H * sizeof(*copy));
   fail_if(!copy);
   memcpy(copy, _map_canvas_pixels(&c), PERSP_W * PERSP_H * sizeof(*copy));
   evas_map_free(map);
   _map_canvas_free(&c);
   return copy;
}

/* Dividing by depth must not move a face: it covers what a flat face with
 * the same corners does. */
EFL_START_TEST(evas_object_map_gl_perspective_outline)
{
   const Persp_Face face = { 10, 410, 10, 290, 80, 220, 2 };
   unsigned int *flat, *angled;
   int i, differ = 0;

   _map_engine = "opengl_x11";
   flat = _gl_coverage(&face, EINA_FALSE);
   angled = flat ? _gl_coverage(&face, EINA_TRUE) : NULL;
   _map_engine = "buffer";
   if (!flat) return;
   for (i = 0; i < (PERSP_W * PERSP_H); i++)
     if (((flat[i] & 0xff) > 128) != ((angled[i] & 0xff) > 128)) differ++;
   ck_assert_msg(differ <= 20, "%d pixels are covered by only one of the two", differ);
   free(flat);
   free(angled);
}
EFL_END_TEST

/* A pixel of a translucent rectangle in a map put at x. */
static unsigned int
_alpha_map_pixel(Ecore_Evas *ee, Evas_Object *obj, Eina_Bool alpha, int x)
{
   const unsigned int *pixels;
   Evas_Map *map;

   map = evas_map_new(4);
   evas_map_util_points_populate_from_geometry(map, x, 10, 40, 40, 0);
   evas_map_alpha_set(map, alpha);
   evas_object_map_set(obj, map);
   evas_object_map_enable_set(obj, EINA_TRUE);
   evas_map_free(map);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   fail_if(!pixels);
   return pixels[(30 * 100) + x + 20];
}

static Evas_Object *
_alpha_map_scene(Ecore_Evas **ee)
{
   Evas_Object *obj;

   *ee = ecore_evas_buffer_new(100, 60);
   fail_if(!*ee);
   ecore_evas_manual_render_set(*ee, EINA_TRUE);
   ecore_evas_show(*ee);
   obj = evas_object_rectangle_add(ecore_evas_get(*ee));
   evas_object_resize(obj, 100, 60);
   evas_object_show(obj);
   obj = evas_object_rectangle_add(ecore_evas_get(*ee));
   evas_object_color_set(obj, 128, 0, 0, 128);
   evas_object_resize(obj, 40, 40);
   evas_object_show(obj);
   return obj;
}

EFL_START_TEST(evas_object_map_alpha_switch)
{
   unsigned int translucent, opaque;
   Ecore_Evas *ee;
   Evas_Object *obj;

   obj = _alpha_map_scene(&ee);
   opaque = _alpha_map_pixel(ee, obj, EINA_FALSE, 20);
   ecore_evas_free(ee);

   obj = _alpha_map_scene(&ee);
   translucent = _alpha_map_pixel(ee, obj, EINA_TRUE, 10);
   ck_assert_uint_ne(translucent, opaque);
   ck_assert_uint_eq(_alpha_map_pixel(ee, obj, EINA_FALSE, 20), opaque);
   ck_assert_uint_eq(_alpha_map_pixel(ee, obj, EINA_TRUE, 30), translucent);
   ecore_evas_free(ee);
}
EFL_END_TEST

#define MOVE_W 200
#define MOVE_H 160
#define MOVE_PIXELS (MOVE_W * MOVE_H)
#define MOVE_GROUP_SIZE 80

/* Objects other than images are drawn into a surface of their own, which is
 * then drawn through the map. */
typedef enum
{
   MOVE_RECT,
   MOVE_VG,
   MOVE_MEMBER_PROXY  /* mapped member of a mapped smart object, with a proxy of
                       * the member drawn before both */
} Move_Kind;

typedef struct
{
   int x, y, w, h;    /* where the map puts the object */
   int size;          /* of the object, so of its content */
   int content;
   int opacity;       /* of the object color */
   int point_color;
   Eina_Bool visible : 1;
   Eina_Bool alpha : 1;
   Eina_Bool smooth : 1;
} Move_State;

typedef struct
{
   Ecore_Evas *ee;
   Evas_Object *content, *group;
   Evas_Vg_Shape *shape;
   Move_State state;
   Move_Kind kind;
} Move_Scene;

static const Move_State _move_first =
{
   10, 20, 60, 50, 40, 0, 255, 255, EINA_TRUE, EINA_TRUE, EINA_FALSE
};

static void
_move_content_set(Move_Scene *s, const Move_State *st)
{
   const int content = st->content, size = st->size;

   if (s->kind == MOVE_VG)
     {
        evas_vg_shape_reset(s->shape);
        if (content)
          evas_vg_shape_append_rect(s->shape, size / 2, 0, size / 2, size, 0, 0);
        else
          evas_vg_shape_append_rect(s->shape, 0, 0, size, size / 2, 0, 0);
     }
   else
     {
        /* a rectangle is its color: the object opacity is part of it */
        const int a = (s->kind == MOVE_RECT) ? st->opacity : 255;
        const int half = (128 * a) / 255;

        evas_object_color_set(s->content, content ? 0 : half, content ? half : 0, 0, half);
     }
}

static void
_move_map_set(Evas_Object *obj, int size, int x, int y, int w, int h, const Move_State *st)
{
   Evas_Map *map;
   int i;

   map = evas_map_new(4);
   evas_map_util_points_populate_from_geometry(map, x, y, w, h, 0);
   /* a slanted top edge, so this is not the drawing of a scaled rectangle */
   evas_map_point_coord_set(map, 1, x + w, y + 7, 0);
   for (i = 0; i < 4; i++)
     {
        evas_map_point_image_uv_set(map, i, ((i == 1) || (i == 2)) ? size : 0,
                                    (i >= 2) ? size : 0);
        evas_map_point_color_set(map, i, st->point_color, st->point_color,
                                 st->point_color, 255);
     }
   evas_map_alpha_set(map, st->alpha);
   evas_map_smooth_set(map, st->smooth);
   evas_object_map_set(obj, map);
   evas_object_map_enable_set(obj, EINA_TRUE);
   evas_map_free(map);
}

/* Brings the scene to a new state. The calls which change the content are made
 * before or after the one which moves the map, both orders happen. */
static void
_move_scene_set(Move_Scene *s, const Move_State *st, Eina_Bool map_first)
{
   const Move_State old = s->state;
   int pass;

   s->state = *st;
   for (pass = 0; pass < 2; pass++)
     {
        if (pass == (map_first ? 0 : 1))
          {
             if (!s->group)
               _move_map_set(s->content, st->size, st->x, st->y, st->w, st->h, st);
             else
               {
                  /* this map stays: the member moves over its surface */
                  _move_map_set(s->group, MOVE_GROUP_SIZE, 30, 30, 120, 90, &_move_first);
                  /* inside the surface of the group */
                  _move_map_set(s->content, st->size, st->x / 4, st->y / 4,
                                st->w / 2, st->h / 2, st);
               }
             continue;
          }
        if (st->size != old.size)
          evas_object_resize(s->content, st->size, st->size);
        if ((st->content != old.content) || (st->size != old.size) ||
            ((s->kind == MOVE_RECT) && (st->opacity != old.opacity)))
          _move_content_set(s, st);
        if ((s->kind != MOVE_RECT) && (st->opacity != old.opacity))
          {
             Evas_Object *obj = s->group ? s->group : s->content;

             evas_object_color_set(obj, st->opacity, st->opacity, st->opacity, st->opacity);
          }
        if (st->visible != old.visible)
          {
             Evas_Object *obj = s->group ? s->group : s->content;

             if (st->visible) evas_object_show(obj);
             else evas_object_hide(obj);
          }
     }
}

static void
_move_scene_new(Move_Scene *s, Move_Kind kind, const Move_State *st)
{
   Evas_Object *bg, *cover, *proxy = NULL;
   Evas *e;

   memset(s, 0, sizeof(*s));
   s->kind = kind;
   s->ee = ecore_evas_buffer_new(MOVE_W, MOVE_H);
   fail_if(!s->ee);
   ecore_evas_manual_render_set(s->ee, EINA_TRUE);
   ecore_evas_show(s->ee);
   e = ecore_evas_get(s->ee);
   bg = evas_object_rectangle_add(e);
   evas_object_resize(bg, MOVE_W, MOVE_H);
   evas_object_show(bg);

   if (kind == MOVE_MEMBER_PROXY)
     {
        Evas_Smart *smart;

        proxy = evas_object_image_filled_add(e);
        evas_object_move(proxy, 100, 80);
        evas_object_resize(proxy, 100, 80);
        evas_object_show(proxy);

        smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
        s->group = evas_object_smart_add(e, smart);
        evas_smart_free(smart);
        evas_object_resize(s->group, MOVE_GROUP_SIZE, MOVE_GROUP_SIZE);
        evas_object_show(s->group);
     }

   if (kind == MOVE_VG)
     {
        Evas_Vg_Container *root;

        s->content = evas_object_vg_add(e);
        root = evas_vg_container_add(s->content);
        s->shape = evas_vg_shape_add(root);
        evas_vg_node_color_set(s->shape, 128, 0, 0, 128);
        evas_object_vg_root_node_set(s->content, root);
     }
   else
     s->content = evas_object_rectangle_add(e);
   evas_object_resize(s->content, st->size, st->size);
   s->state = *st;
   s->state.opacity = 255;
   _move_content_set(s, &s->state);
   evas_object_show(s->content);
   if (s->group) evas_object_smart_member_add(s->content, s->group);

   if (proxy) evas_object_image_source_set(proxy, s->content);

   cover = evas_object_rectangle_add(e);
   evas_object_color_set(cover, 0, 0, 255, 255);
   evas_object_move(cover, 0, 100);
   evas_object_resize(cover, 90, 60);
   evas_object_show(cover);

   s->state = *st;
   s->state.opacity = 255;
   s->state.visible = EINA_TRUE;
   _move_scene_set(s, st, EINA_FALSE);
}

static void
_move_scene_render(Move_Scene *s, unsigned int *pixels)
{
   const unsigned int *frame;

   /* as if something else changed: a frame is drawn even when the map is out
    * of the canvas */
   evas_damage_rectangle_add(ecore_evas_get(s->ee), 0, 0, 4, 4);
   ecore_evas_manual_render(s->ee);
   frame = ecore_evas_buffer_pixels_get(s->ee);
   fail_if(!frame);
   memcpy(pixels, frame, MOVE_PIXELS * sizeof(*pixels));
}

/* A canvas brought to a state by changes must show what a canvas built in that
 * state shows. */
static void
_move_scene_check(Move_Scene *s, int step, Eina_Bool map_first)
{
   static unsigned int got[MOVE_PIXELS], want[MOVE_PIXELS];
   Move_Scene fresh;
   int i, differ = 0;

   _move_scene_render(s, got);
   _move_scene_new(&fresh, s->kind, &s->state);
   _move_scene_render(&fresh, want);
   ecore_evas_free(fresh.ee);
   for (i = 0; i < MOVE_PIXELS; i++)
     {
        if (got[i] != want[i]) differ++;
     }
   ck_assert_msg(!differ, "kind %d, step %d, %s first: %d pixels differ from a "
                 "new canvas", s->kind, step, map_first ? "map" : "content", differ);
}

/* One change, together with a move of the map unless stated. */
static void
_move_change(Move_State *st, int step)
{
   st->x += 5;
   switch (step)
     {
      case 0: st->content = 1; break;
      case 1: st->content = 0; break;
      case 2: st->opacity = 100; break;
      case 3: st->opacity = 255; break;
      case 4: st->size = 30; break;
      case 5: st->size = 50; break;
      case 6: st->visible = EINA_FALSE; break;
      case 7: st->content = 1; break;          /* while hidden */
      case 8: st->visible = EINA_TRUE; break;
      case 9: st->alpha = EINA_FALSE; break;
      case 10: st->alpha = EINA_TRUE; break;
      case 11: st->smooth = EINA_TRUE; break;
      case 12: st->point_color = 128; break;
      case 13:                                 /* a bigger map */
        st->w = 90;
        st->h = 70;
        break;
      /* changed where it is not drawn, then only the map moves back: out of
       * the canvas, and behind the opaque cover */
      case 14:
        st->x = MOVE_W + 50;
        st->content = 0;
        break;
      case 15: st->x = 20; break;
      case 16:
        st->x = 10;
        st->y = 105;
        st->w = 60;
        st->h = 40;
        break;
      case 17:
        st->x = 10;
        st->content = 1;
        break;
      case 18: st->y = 20; break;
     }
}

#define MOVE_STEPS 19

static void
_move_changes(Eina_Bool map_first)
{
   Move_Kind kind;
   int step;

   for (kind = MOVE_RECT; kind <= MOVE_MEMBER_PROXY; kind++)
     {
        static unsigned int pixels[MOVE_PIXELS];
        Move_State st = _move_first;
        Move_Scene s;

        _move_scene_new(&s, kind, &st);
        _move_scene_render(&s, pixels);
        for (step = 0; step < MOVE_STEPS; step++)
          {
             _move_change(&st, step);
             _move_scene_set(&s, &st, map_first);
             _move_scene_check(&s, step, map_first);
          }
        ecore_evas_free(s.ee);
     }
}

EFL_START_TEST(evas_object_map_move_then_change)
{
   _move_changes(EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(evas_object_map_change_then_move)
{
   _move_changes(EINA_FALSE);
}
EFL_END_TEST

static void
_member_map_set(Evas_Object *obj, int x, int y, int w, int h, int drop)
{
   Evas_Map *map;

   map = evas_map_new(4);
   evas_map_util_points_populate_from_geometry(map, x, y, w, h, 0);
   /* a slanted bottom edge */
   evas_map_point_coord_set(map, 3, x, y + h - drop, 0);
   evas_object_map_set(obj, map);
   evas_object_map_enable_set(obj, EINA_TRUE);
   evas_map_free(map);
}

/* An opaque member of a mapped smart object is not drawn where its geometry
 * says, so it must not keep that area from being redrawn. */
EFL_START_TEST(evas_object_map_opaque_member)
{
   static unsigned int texel = 0xff0000ff;
   const unsigned int *pixels;
   Evas_Object *obj, *group, *moving;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;

   ee = ecore_evas_buffer_new(160, 120);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   obj = evas_object_rectangle_add(e);
   evas_object_resize(obj, 160, 120);
   evas_object_color_set(obj, 90, 90, 90, 255);
   evas_object_show(obj);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_move(group, 10, 10);
   evas_object_resize(group, 90, 70);
   evas_object_show(group);

   moving = evas_object_rectangle_add(e);
   evas_object_move(moving, 15, 15);
   evas_object_resize(moving, 40, 30);
   evas_object_color_set(moving, 128, 0, 0, 128);
   evas_object_smart_member_add(moving, group);
   evas_object_show(moving);

   obj = evas_object_image_filled_add(e);
   evas_object_image_size_set(obj, 1, 1);
   evas_object_image_data_copy_set(obj, &texel);
   evas_object_move(obj, 40, 30);
   evas_object_resize(obj, 40, 40);
   evas_object_smart_member_add(obj, group);
   evas_object_show(obj);

   ecore_evas_manual_render(ee);
   _member_map_set(group, 34, 21, 86, 32, 8);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_ne(pixels[(34 * 160) + 45], 0xff5a5a5a);

   /* the member leaves that place, which the image covers by geometry */
   _member_map_set(moving, 103, 50, 45, 58, 0);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(34 * 160) + 45], 0xff5a5a5a);

   ecore_evas_free(ee);
}
EFL_END_TEST

#define FLAGS_W 200
#define FLAGS_H 100
#define FLAGS_PIXELS (FLAGS_W * FLAGS_H)

/* Two objects to map: the pixels of a checkerboard scaled up tell the smooth
 * setting of a map apart, those of a translucent rectangle its alpha one. */
static void
_flags_map_scene(Ecore_Evas **ee, Evas_Object **objs, Eina_Bool efl_api)
{
   static const unsigned int texels[4] =
   {
      0x80800000, 0x80008000, 0x80008000, 0x80800000
   };
   Evas_Object *obj;
   Evas *e;
   int i;

   *ee = ecore_evas_buffer_new(FLAGS_W, FLAGS_H);
   fail_if(!*ee);
   ecore_evas_manual_render_set(*ee, EINA_TRUE);
   ecore_evas_show(*ee);
   e = ecore_evas_get(*ee);
   obj = evas_object_rectangle_add(e);
   evas_object_resize(obj, FLAGS_W, FLAGS_H);
   evas_object_show(obj);

   obj = evas_object_image_filled_add(e);
   evas_object_image_size_set(obj, 2, 2);
   evas_object_image_alpha_set(obj, EINA_TRUE);
   evas_object_image_data_copy_set(obj, (void *)texels);
   /* it would hide the smooth setting of the map */
   evas_object_image_smooth_scale_set(obj, EINA_FALSE);
   objs[0] = obj;
   objs[1] = evas_object_rectangle_add(e);
   evas_object_color_set(objs[1], 0, 0, 128, 128);

   for (i = 0; i < 2; i++)
     {
        evas_object_move(objs[i], 10 + (i * 100), 10);
        evas_object_resize(objs[i], 80, 80);
        evas_object_show(objs[i]);
        /* a map made by Efl.Gfx.Mapping needs an operation to exist */
        if (efl_api) efl_gfx_mapping_translate(objs[i], 0, 0, 0);
     }
}

static void
_flags_map_set(Evas_Object *obj, Eina_Bool alpha, Eina_Bool smooth, Eina_Bool efl_api)
{
   Evas_Map *map;

   if (efl_api)
     {
        efl_gfx_mapping_alpha_set(obj, alpha);
        efl_gfx_mapping_smooth_set(obj, smooth);
        return;
     }

   map = evas_map_new(4);
   evas_map_util_points_populate_from_object(map, obj);
   evas_map_alpha_set(map, alpha);
   evas_map_smooth_set(map, smooth);
   evas_object_map_set(obj, map);
   evas_object_map_enable_set(obj, EINA_TRUE);
   evas_map_free(map);
}

static void
_flags_map_render(Ecore_Evas *ee, unsigned int *pixels)
{
   ecore_evas_manual_render(ee);
   memcpy(pixels, ecore_evas_buffer_pixels_get(ee), FLAGS_PIXELS * sizeof(*pixels));
}

/* Changing nothing but the alpha or the smooth setting of a map must show what
 * a new canvas with these settings shows. */
static void
_flags_map_check(Eina_Bool efl_api)
{
   /* one setting changes at each step */
   static const struct { Eina_Bool alpha, smooth; } steps[] =
   {
      { EINA_TRUE, EINA_TRUE }, { EINA_FALSE, EINA_TRUE },
      { EINA_TRUE, EINA_TRUE }, { EINA_TRUE, EINA_FALSE },
      { EINA_TRUE, EINA_TRUE }
   };
   static unsigned int got[FLAGS_PIXELS], want[FLAGS_PIXELS], last[FLAGS_PIXELS];
   Ecore_Evas *ee, *fresh;
   Evas_Object *objs[2], *fresh_objs[2];
   unsigned int i;
   int j;

   _flags_map_scene(&ee, objs, efl_api);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(steps); i++)
     {
        _flags_map_scene(&fresh, fresh_objs, efl_api);
        for (j = 0; j < 2; j++)
          {
             _flags_map_set(objs[j], steps[i].alpha, steps[i].smooth, efl_api);
             _flags_map_set(fresh_objs[j], steps[i].alpha, steps[i].smooth, efl_api);
          }
        _flags_map_render(ee, got);
        _flags_map_render(fresh, want);
        ecore_evas_free(fresh);

        ck_assert_msg(!memcmp(got, want, sizeof(got)),
                      "step %u differs from a new canvas", i);
        if (i) ck_assert_msg(memcmp(got, last, sizeof(got)),
                             "step %u does not show in the pixels", i);
        memcpy(last, got, sizeof(got));
     }
   ecore_evas_free(ee);
}

EFL_START_TEST(evas_object_map_alpha_smooth_change)
{
   _flags_map_check(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(evas_object_map_mapping_alpha_smooth_change)
{
   _flags_map_check(EINA_TRUE);
}
EFL_END_TEST

static void
_surface_map_set(Evas_Object *obj, int x, int y, int size)
{
   Evas_Map *map;

   map = evas_map_new(4);
   evas_map_util_points_populate_from_geometry(map, x, y, size, size, 0);
   evas_object_map_set(obj, map);
   evas_object_map_enable_set(obj, EINA_TRUE);
   evas_map_free(map);
}

/* The map of a member does not follow its smart object: moving the latter moves
 * the member within the surface of the object, which has to be drawn again. */
EFL_START_TEST(evas_object_map_smart_move_mapped_member)
{
   const unsigned int *pixels;
   Evas_Object *obj, *group;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   obj = evas_object_rectangle_add(e);
   evas_object_resize(obj, 100, 100);
   evas_object_show(obj);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_move(group, 10, 10);
   evas_object_resize(group, 90, 90);
   evas_object_show(group);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 255, 0, 0, 255);
   evas_object_move(obj, 40, 40);
   evas_object_resize(obj, 30, 30);
   evas_object_smart_member_add(obj, group);
   evas_object_show(obj);
   _surface_map_set(obj, 40, 40, 30);
   _surface_map_set(group, 0, 0, 90);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   /* 30 pixels into the surface, which starts at the group */
   ck_assert_uint_eq(pixels[(45 * 100) + 45], 0xffff0000);

   evas_object_move(group, 30, 30);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(45 * 100) + 45], 0xffffffff);
   ck_assert_uint_eq(pixels[(25 * 100) + 25], 0xffff0000);

   ecore_evas_free(ee);
}
EFL_END_TEST

static unsigned int _content_texels[4];

/* An image whose pixels are the ones of _content_texels: writing there changes
 * the content without telling evas, so it only shows once a surface holding the
 * image is drawn again. */
static Evas_Object *
_content_add(Evas *e)
{
   Evas_Object *obj;
   int i;

   for (i = 0; i < 4; i++)
     _content_texels[i] = 0xff00ff00;
   obj = evas_object_image_filled_add(e);
   evas_object_image_size_set(obj, 2, 2);
   evas_object_image_data_set(obj, _content_texels);
   return obj;
}

static void
_content_change(void)
{
   int i;

   for (i = 0; i < 4; i++)
     _content_texels[i] = 0xff0000ff;
}

/* A hidden member shows nowhere: its changes must not have the surface of its
 * smart object drawn again, however deep it is. */
static void
_hidden_member_check(Eina_Bool nested)
{
   const unsigned int *pixels;
   Evas_Object *obj, *group, *parent, *hidden;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;
   int i;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   obj = evas_object_rectangle_add(e);
   evas_object_resize(obj, 100, 100);
   evas_object_show(obj);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_object_resize(group, 90, 90);
   evas_object_show(group);
   parent = group;
   if (nested)
     {
        parent = evas_object_smart_add(e, smart);
        evas_object_resize(parent, 90, 90);
        evas_object_smart_member_add(parent, group);
        evas_object_show(parent);
     }
   evas_smart_free(smart);

   obj = _content_add(e);
   evas_object_resize(obj, 40, 40);
   evas_object_smart_member_add(obj, group);
   evas_object_show(obj);

   hidden = evas_object_rectangle_add(e);
   evas_object_resize(hidden, 10, 10);
   evas_object_smart_member_add(hidden, parent);
   _surface_map_set(group, 0, 0, 90);
   ecore_evas_manual_render(ee);

   _content_change();
   for (i = 1; i <= 3; i++)
     {
        evas_object_move(hidden, i, i);
        evas_damage_rectangle_add(e, 0, 0, 100, 100);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_uint_eq(pixels[(20 * 100) + 20], 0xff00ff00);
     }

   /* a member which is shown does have the surface drawn again */
   evas_object_show(hidden);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(20 * 100) + 20], 0xff0000ff);

   ecore_evas_free(ee);
}

EFL_START_TEST(evas_object_map_hidden_member)
{
   _hidden_member_check(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(evas_object_map_hidden_member_nested)
{
   _hidden_member_check(EINA_TRUE);
}
EFL_END_TEST

typedef enum
{
   SWITCH_END,
   SWITCH_RENDER,
   SWITCH_GROUP_MAP,    /* x, y, w, h */
   SWITCH_GROUP_UNMAP,
   SWITCH_MEMBER_MAP    /* x, y, w, h */
} Switch_Op;

typedef struct
{
   Switch_Op op;
   int x, y, w, h;
} Switch_Step;

static void
_switch_map_set(Evas_Object *obj, const Switch_Step *step)
{
   Evas_Map *map;

   map = evas_map_new(4);
   evas_map_util_points_populate_from_geometry(map, step->x, step->y,
                                               step->w, step->h, 0);
   evas_object_map_set(obj, map);
   evas_object_map_enable_set(obj, EINA_TRUE);
   evas_map_free(map);
}

/* Runs the steps on a new canvas and copies what it shows at the end. Without
 * the renders, the canvas is built in the final state of the steps. */
static void
_switch_run(const Switch_Step *steps, Eina_Bool renders, unsigned int *pixels)
{
   Evas_Object *obj, *group, *member;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;

   ee = ecore_evas_buffer_new(160, 120);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   obj = evas_object_rectangle_add(e);
   evas_object_resize(obj, 160, 120);
   evas_object_color_set(obj, 90, 90, 90, 255);
   evas_object_show(obj);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_move(group, 40, 30);
   evas_object_resize(group, 80, 70);
   evas_object_show(group);

   member = evas_object_rectangle_add(e);
   evas_object_move(member, 70, 50);
   evas_object_resize(member, 40, 40);
   evas_object_color_set(member, 255, 0, 0, 255);
   evas_object_smart_member_add(member, group);
   evas_object_show(member);

   for (; steps->op != SWITCH_END; steps++)
     {
        switch (steps->op)
          {
           case SWITCH_RENDER:
             if (renders) ecore_evas_manual_render(ee);
             break;
           case SWITCH_GROUP_MAP:
             _switch_map_set(group, steps);
             break;
           case SWITCH_GROUP_UNMAP:
             evas_object_map_enable_set(group, EINA_FALSE);
             break;
           case SWITCH_MEMBER_MAP:
             _switch_map_set(member, steps);
             break;
           case SWITCH_END:
             break;
          }
     }
   ecore_evas_manual_render(ee);
   memcpy(pixels, ecore_evas_buffer_pixels_get(ee), 160 * 120 * sizeof(*pixels));
   ecore_evas_free(ee);
}

/* What a smart object shows with a map and without one are two unrelated areas:
 * a switch has to redraw both, and to draw its members again. */
EFL_START_TEST(evas_object_map_smart_switch)
{
   static const Switch_Step switches[][7] =
   {
      /* map switched off */
      {
         { SWITCH_RENDER, 0, 0, 0, 0 }, { SWITCH_GROUP_MAP, 0, 60, 60, 60 },
         { SWITCH_RENDER, 0, 0, 0, 0 }, { SWITCH_GROUP_UNMAP, 0, 0, 0, 0 }
      },
      /* map switched on, taking the object out of the canvas */
      {
         { SWITCH_RENDER, 0, 0, 0, 0 }, { SWITCH_GROUP_MAP, 300, 30, 40, 40 }
      },
      /* map switched off out of the canvas */
      {
         { SWITCH_RENDER, 0, 0, 0, 0 }, { SWITCH_GROUP_MAP, 0, 60, 60, 60 },
         { SWITCH_RENDER, 0, 0, 0, 0 }, { SWITCH_GROUP_MAP, -300, 60, 60, 60 },
         { SWITCH_RENDER, 0, 0, 0, 0 }, { SWITCH_GROUP_UNMAP, 0, 0, 0, 0 }
      },
      /* map switched on over a member which has one */
      {
         { SWITCH_RENDER, 0, 0, 0, 0 }, { SWITCH_MEMBER_MAP, 50, 60, 90, 40 },
         { SWITCH_RENDER, 0, 0, 0, 0 }, { SWITCH_GROUP_MAP, 20, 60, 40, 20 }
      }
   };
   static unsigned int got[160 * 120], want[160 * 120];
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(switches); i++)
     {
        _switch_run(switches[i], EINA_TRUE, got);
        _switch_run(switches[i], EINA_FALSE, want);
        ck_assert_msg(!memcmp(got, want, sizeof(got)),
                      "switch %u differs from a new canvas", i);
     }
}
EFL_END_TEST

/* Once the switch is drawn, a change in an object whose map was switched off
 * only redraws what changed. */
EFL_START_TEST(evas_object_map_smart_switch_off_updates)
{
   Evas_Object *obj, *group, *small;
   Eina_List *updates, *l;
   Eina_Rectangle *r;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;

   ee = ecore_evas_buffer_new(200, 200);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_resize(group, 160, 160);
   evas_object_show(group);

   obj = evas_object_rectangle_add(e);
   evas_object_resize(obj, 160, 160);
   /* an opaque one would keep the whole area from being redrawn */
   evas_object_color_set(obj, 0, 0, 64, 64);
   evas_object_smart_member_add(obj, group);
   evas_object_show(obj);

   small = evas_object_rectangle_add(e);
   evas_object_resize(small, 8, 8);
   evas_object_smart_member_add(small, group);
   evas_object_show(small);

   _surface_map_set(group, 20, 20, 160);
   ecore_evas_manual_render(ee);
   evas_object_map_enable_set(group, EINA_FALSE);
   ecore_evas_manual_render(ee);

   evas_object_color_set(small, 255, 0, 0, 255);
   updates = evas_render_updates(e);
   ck_assert_ptr_ne(updates, NULL);
   EINA_LIST_FOREACH(updates, l, r)
     {
        ck_assert_int_lt(r->w, 80);
        ck_assert_int_lt(r->h, 80);
     }
   evas_render_updates_free(updates);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(evas_object_map_change_while_clipped_out)
{
   const unsigned int *pixels;
   Evas_Object *obj, *clipper;
   Ecore_Evas *ee;
   Evas_Map *map;
   Evas *e;
   int i;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   obj = evas_object_rectangle_add(e);
   evas_object_resize(obj, 100, 100);
   evas_object_show(obj);

   clipper = evas_object_rectangle_add(e);
   evas_object_resize(clipper, 100, 100);
   evas_object_show(clipper);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 255, 0, 0, 255);
   evas_object_move(obj, 20, 20);
   evas_object_resize(obj, 50, 50);
   evas_object_clip_set(obj, clipper);
   map = evas_map_new(4);
   evas_map_util_points_populate_from_object(map, obj);
   evas_object_map_set(obj, map);
   evas_object_map_enable_set(obj, EINA_TRUE);
   evas_map_free(map);
   evas_object_show(obj);
   ecore_evas_manual_render(ee);

   /* the clipper takes the object out of sight twice: once was enough to
    * break, the second time checks that nothing is left over */
   for (i = 0; i < 2; i++)
     {
        const int green = (i == 0) ? 255 : 0;

        evas_object_move(clipper, 200, 200);
        ecore_evas_manual_render(ee);
        evas_object_color_set(obj, 0, green, 255 - green, 255);
        ecore_evas_manual_render(ee);
        evas_object_move(clipper, 0, 0);
        ecore_evas_manual_render(ee);

        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_uint_eq(pixels[(40 * 100) + 40], (i == 0) ? 0xff00ff00 : 0xff0000ff);
     }

   ecore_evas_free(ee);
}
EFL_END_TEST

/* A move of the map alone must keep the surface: what was written to the
 * content behind the back of evas only shows once it is drawn again. */
EFL_START_TEST(evas_object_map_move_keeps_surface)
{
   const unsigned int *pixels;
   Evas_Object *obj, *group, *content;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;
   int i;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   obj = evas_object_rectangle_add(e);
   evas_object_resize(obj, 100, 100);
   evas_object_show(obj);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_resize(group, 40, 40);
   evas_object_show(group);

   content = _content_add(e);
   evas_object_resize(content, 40, 40);
   evas_object_smart_member_add(content, group);
   evas_object_show(content);
   _surface_map_set(group, 0, 0, 40);
   ecore_evas_manual_render(ee);

   _content_change();
   for (i = 1; i <= 20; i++)
     {
        _surface_map_set(group, i * 2, i, 40);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_uint_eq(pixels[((i + 20) * 100) + (i * 2) + 20], 0xff00ff00);
     }

   /* what a redraw would have looked like */
   evas_object_image_data_update_add(content, 0, 0, 2, 2);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(40 * 100) + 60], 0xff0000ff);

   ecore_evas_free(ee);
}
EFL_END_TEST

/* The same for an object which is not a group. */
EFL_START_TEST(evas_object_map_move_keeps_object_surface)
{
   const unsigned int *pixels;
   Evas_Object *bg, *obj;
   Ecore_Evas *ee;
   Evas *e;
   int i;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 0, 255, 0, 255);
   evas_object_resize(obj, 40, 40);
   evas_object_show(obj);
   _surface_map_set(obj, 0, 0, 40);
   ecore_evas_manual_render(ee);

   /* Evas is not told: this only shows if the surface is drawn again. */
   evas_nochange_push(e);
   evas_object_color_set(obj, 0, 0, 255, 255);
   evas_nochange_pop(e);
   for (i = 1; i <= 20; i++)
     {
        _surface_map_set(obj, i * 2, i, 40);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_uint_eq(pixels[((i + 20) * 100) + (i * 2) + 20], 0xff00ff00);
     }

   /* what a redraw would have looked like */
   evas_object_resize(obj, 41, 41);
   _surface_map_set(obj, 40, 20, 41);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(40 * 100) + 60], 0xff0000ff);

   ecore_evas_free(ee);
}
EFL_END_TEST

/* The parts of an opaque map surface which nothing draws are black, not what
 * was there before. */
EFL_START_TEST(evas_object_map_opaque_surface_cleared)
{
   const unsigned int *pixels;
   Evas_Object *obj, *group;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas_Map *map;
   Evas *e;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_resize(group, 90, 90);
   evas_object_show(group);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 255, 0, 0, 255);
   evas_object_resize(obj, 30, 30);
   evas_object_smart_member_add(obj, group);
   evas_object_show(obj);

   map = evas_map_new(4);
   evas_map_util_points_populate_from_geometry(map, 0, 0, 90, 90, 0);
   evas_map_alpha_set(map, EINA_FALSE);
   evas_object_map_set(group, map);
   evas_object_map_enable_set(group, EINA_TRUE);
   evas_map_free(map);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(15 * 100) + 15], 0xffff0000);
   ck_assert_uint_eq(pixels[(75 * 100) + 75], 0xff000000);

   evas_object_move(obj, 45, 45);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(15 * 100) + 15], 0xff000000);
   ck_assert_uint_eq(pixels[(60 * 100) + 60], 0xffff0000);

   ecore_evas_free(ee);
}
EFL_END_TEST

/* The software engine marks a surface as having alpha when it draws it with a
 * translucent color, which must not keep an opaque surface once the map has
 * alpha. */
EFL_START_TEST(evas_object_map_alpha_on_after_translucent_draw)
{
   const unsigned int *pixels;
   Evas_Object *bg, *obj, *group;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas_Map *map;
   Evas *e;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_resize(group, 90, 90);
   evas_object_show(group);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 255, 0, 0, 255);
   evas_object_resize(obj, 30, 30);
   evas_object_smart_member_add(obj, group);
   evas_object_show(obj);

   map = evas_map_new(4);
   evas_map_util_points_populate_from_geometry(map, 0, 0, 90, 90, 0);
   evas_map_point_color_set(map, 2, 128, 128, 128, 128);
   evas_map_alpha_set(map, EINA_FALSE);
   evas_object_map_set(group, map);
   evas_object_map_enable_set(group, EINA_TRUE);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_ne(pixels[(75 * 100) + 75], 0xff0000ff);

   evas_map_alpha_set(map, EINA_TRUE);
   evas_object_map_set(group, map);
   evas_map_free(map);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(75 * 100) + 75], 0xff0000ff);

   ecore_evas_free(ee);
}
EFL_END_TEST

typedef enum
{
   RESTACK_GROUP,         /* a smart object with a mapped member */
   RESTACK_MAPPED,        /* a mapped object */
   RESTACK_MAPPED_GROUP   /* a mapped smart object */
} Restack_Kind;

/* Lowering an object below another one must repaint where they overlap, also
 * when the other one covers it all: that one did not change, and is opaque. */
static void
_restack_check(Restack_Kind kind, Eina_Rect cover)
{
   const unsigned int *pixels;
   Evas_Object *bg, *obj, *red, *top, *group;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 0, 0, 255, 255);
   evas_object_geometry_set(obj, cover.x, cover.y, cover.w, cover.h);
   evas_object_show(obj);

   red = evas_object_rectangle_add(e);
   evas_object_color_set(red, 255, 0, 0, 255);
   evas_object_move(red, 20, 20);
   evas_object_resize(red, 40, 40);
   evas_object_show(red);

   top = red;
   if (kind != RESTACK_MAPPED)
     {
        smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
        group = evas_object_smart_add(e, smart);
        evas_smart_free(smart);
        evas_object_move(group, 20, 20);
        evas_object_resize(group, 40, 40);
        evas_object_smart_member_add(red, group);
        evas_object_show(group);
        top = group;
     }
   _surface_map_set((kind == RESTACK_MAPPED_GROUP) ? top : red, 20, 20, 40);
   ecore_evas_manual_render(ee);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(50 * 100) + 50], 0xffff0000);

   evas_object_stack_below(top, obj);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_msg(pixels[(50 * 100) + 50] == 0xff0000ff,
                 "kind %d, cover from %d: not repainted, %08x",
                 kind, cover.x, pixels[(50 * 100) + 50]);
   ecore_evas_free(ee);
}

EFL_START_TEST(evas_object_map_restack)
{
   Restack_Kind kind;

   for (kind = RESTACK_GROUP; kind <= RESTACK_MAPPED_GROUP; kind++)
     {
        _restack_check(kind, EINA_RECT(40, 40, 40, 40));
        _restack_check(kind, EINA_RECT(10, 10, 80, 80));
     }
}
EFL_END_TEST

/* A change of clipper must redraw where a map shows the object, which may be
 * away from its geometry. */
EFL_START_TEST(evas_object_map_clip_set)
{
   const unsigned int *pixels;
   Evas_Object *bg, *obj, *clippers[2], *keep;
   Ecore_Evas *ee;
   Evas *e;
   int i;

   ee = ecore_evas_buffer_new(200, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_resize(bg, 200, 100);
   evas_object_show(bg);

   /* one keeps the left part of the object, the other the right one */
   for (i = 0; i < 2; i++)
     {
        clippers[i] = evas_object_rectangle_add(e);
        evas_object_move(clippers[i], 120 + (i * 20), 0);
        evas_object_resize(clippers[i], 20, 100);
        evas_object_show(clippers[i]);
        /* a clipper which clips nothing is drawn */
        keep = evas_object_rectangle_add(e);
        evas_object_color_set(keep, 0, 0, 0, 0);
        evas_object_clip_set(keep, clippers[i]);
        evas_object_show(keep);
     }

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 255, 0, 0, 255);
   evas_object_move(obj, 20, 20);
   evas_object_resize(obj, 40, 40);
   evas_object_show(obj);
   _surface_map_set(obj, 120, 20, 40);
   ecore_evas_manual_render(ee);

#define CHECK_PARTS(left, right) \
   do { \
      ecore_evas_manual_render(ee); \
      pixels = ecore_evas_buffer_pixels_get(ee); \
      ck_assert_uint_eq(pixels[(40 * 200) + 130], left); \
      ck_assert_uint_eq(pixels[(40 * 200) + 150], right); \
   } while (0)

   evas_object_clip_set(obj, clippers[0]);
   CHECK_PARTS(0xffff0000, 0xffffffff);
   evas_object_clip_set(obj, clippers[1]);
   CHECK_PARTS(0xffffffff, 0xffff0000);
   evas_object_clip_unset(obj);
   CHECK_PARTS(0xffff0000, 0xffff0000);
#undef CHECK_PARTS

   ecore_evas_free(ee);
}
EFL_END_TEST

/* A member which changed while hidden must still be seen once shown, by the
 * opaque map surface of its smart object and by the proxies of it. */
EFL_START_TEST(evas_object_map_show_member_changed_while_hidden)
{
   const unsigned int *pixels;
   Evas_Object *bg, *obj, *group, *proxy;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas_Map *map;
   Evas *e;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_resize(group, 40, 40);
   evas_object_show(group);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 255, 0, 0, 255);
   evas_object_resize(obj, 30, 30);
   evas_object_smart_member_add(obj, group);
   evas_object_show(obj);

   map = evas_map_new(4);
   evas_map_util_points_populate_from_geometry(map, 0, 0, 40, 40, 0);
   evas_map_alpha_set(map, EINA_FALSE);
   evas_object_map_set(group, map);
   evas_object_map_enable_set(group, EINA_TRUE);
   evas_map_free(map);

   proxy = evas_object_image_filled_add(e);
   evas_object_image_source_set(proxy, group);
   evas_object_move(proxy, 50, 50);
   evas_object_resize(proxy, 40, 40);
   evas_object_show(proxy);
   ecore_evas_manual_render(ee);

   evas_object_hide(obj);
   ecore_evas_manual_render(ee);
   evas_object_resize(obj, 20, 20);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(10 * 100) + 10], 0xff000000);
   ck_assert_uint_eq(pixels[(60 * 100) + 60], 0xff000000);

   evas_object_show(obj);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(10 * 100) + 10], 0xffff0000);
   ck_assert_uint_eq(pixels[(60 * 100) + 60], 0xffff0000);

   ecore_evas_free(ee);
}
EFL_END_TEST

/* Removing the map of an object draws it where it is, at once. */
EFL_START_TEST(evas_object_map_unset)
{
   const unsigned int *pixels;
   Evas_Object *bg, *obj, *red, *group;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas_Map *map;
   Evas *e;
   int kind;

   for (kind = 0; kind < 3; kind++)
     {
        ee = ecore_evas_buffer_new(100, 100);
        fail_if(!ee);
        ecore_evas_manual_render_set(ee, EINA_TRUE);
        ecore_evas_show(ee);
        e = ecore_evas_get(ee);

        bg = evas_object_rectangle_add(e);
        evas_object_color_set(bg, 0, 0, 255, 255);
        evas_object_resize(bg, 100, 100);
        evas_object_show(bg);

        red = evas_object_rectangle_add(e);
        evas_object_color_set(red, 255, 0, 0, 255);
        evas_object_move(red, 10, 10);
        evas_object_resize(red, 30, 30);
        evas_object_show(red);
        obj = red;

        if (kind)
          {
             smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
             group = evas_object_smart_add(e, smart);
             evas_smart_free(smart);
             evas_object_move(group, 10, 10);
             evas_object_resize(group, 30, 30);
             evas_object_smart_member_add(red, group);
             evas_object_show(group);
             obj = group;
          }
        /* a member of a mapped smart object */
        if (kind == 2)
          {
             evas_object_resize(group, 90, 90);
             _surface_map_set(group, 10, 10, 90);
             obj = red;
          }

        map = evas_map_new(4);
        evas_map_util_points_populate_from_geometry(map, 60, 60, 30, 30, 0);
        evas_object_map_set(obj, map);
        evas_object_map_enable_set(obj, EINA_TRUE);
        evas_map_free(map);
        ecore_evas_manual_render(ee);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_msg(pixels[(75 * 100) + 75] == 0xffff0000,
                      "kind %d: not mapped", kind);

        evas_object_map_set(obj, NULL);
        ck_assert_msg(evas_changed_get(e), "kind %d: canvas not changed", kind);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_msg(pixels[(75 * 100) + 75] == 0xff0000ff,
                      "kind %d: map still shown, %08x", kind, pixels[(75 * 100) + 75]);
        ck_assert_msg(pixels[(20 * 100) + 20] == 0xffff0000,
                      "kind %d: not shown, %08x", kind, pixels[(20 * 100) + 20]);
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

/* Clipping a clipped smart object must redraw its members. */
EFL_START_TEST(evas_object_map_smart_clip_set)
{
   const unsigned int *pixels;
   Evas_Object *bg, *red, *group, *clip;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;
   int mapped, step;

   for (mapped = 0; mapped < 2; mapped++)
     {
        ee = ecore_evas_buffer_new(100, 100);
        fail_if(!ee);
        ecore_evas_manual_render_set(ee, EINA_TRUE);
        ecore_evas_show(ee);
        e = ecore_evas_get(ee);

        bg = evas_object_rectangle_add(e);
        evas_object_color_set(bg, 0, 0, 255, 255);
        evas_object_resize(bg, 100, 100);
        evas_object_show(bg);

        clip = evas_object_rectangle_add(e);
        evas_object_resize(clip, 30, 30);
        evas_object_show(clip);

        smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
        group = evas_object_smart_add(e, smart);
        evas_smart_free(smart);
        evas_object_resize(group, 80, 80);
        evas_object_show(group);

        red = evas_object_rectangle_add(e);
        evas_object_color_set(red, 255, 0, 0, 255);
        evas_object_resize(red, 80, 80);
        evas_object_smart_member_add(red, group);
        evas_object_show(red);
        if (mapped) _surface_map_set(red, 0, 0, 80);

        ecore_evas_manual_render(ee);
        ecore_evas_manual_render(ee);

        for (step = 0; step < 3; step++)
          {
             unsigned int want = (step == 1) ? 0xffff0000 : 0xff0000ff;

             if (step == 1) evas_object_clip_unset(group);
             else evas_object_clip_set(group, clip);
             ecore_evas_manual_render(ee);
             pixels = ecore_evas_buffer_pixels_get(ee);
             ck_assert_msg(pixels[(15 * 100) + 15] == 0xffff0000,
                           "mapped %d, step %d: clipped out, %08x",
                           mapped, step, pixels[(15 * 100) + 15]);
             ck_assert_msg(pixels[(60 * 100) + 60] == want,
                           "mapped %d, step %d: %08x", mapped, step,
                           pixels[(60 * 100) + 60]);
          }
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

static void
_redrawn_area_count(void *data, Evas *e EINA_UNUSED, void *event_info)
{
   Evas_Event_Render_Post *post = event_info;
   Eina_Rectangle *r;
   Eina_List *l;
   int *area = data;

   if (!post) return;
   EINA_LIST_FOREACH(post->updated_area, l, r)
     {
        *area += r->w * r->h;
     }
}

/* Clip changes which leave every member as it was draw nothing again, and one
 * which takes an image mask away draws what the mask hid. */
EFL_START_TEST(evas_object_map_smart_clip_unchanged)
{
   const unsigned int *pixels;
   Evas_Object *bg, *red, *group, *clip, *mask;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;
   unsigned int data[4] = { 0, 0, 0, 0 };
   int area = 0;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   clip = evas_object_rectangle_add(e);
   evas_object_resize(clip, 100, 100);
   evas_object_show(clip);

   mask = evas_object_image_filled_add(e);
   evas_object_image_size_set(mask, 2, 2);
   evas_object_image_data_copy_set(mask, data);
   evas_object_resize(mask, 100, 100);
   evas_object_show(mask);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_resize(group, 80, 80);
   evas_object_show(group);

   red = evas_object_rectangle_add(e);
   evas_object_color_set(red, 255, 0, 0, 255);
   evas_object_resize(red, 80, 80);
   evas_object_smart_member_add(red, group);
   evas_object_show(red);

   /* a clipper to keep, so that setting another is all which changes */
   evas_object_clip_set(evas_object_rectangle_add(e), clip);
   /* and a mask which stays one, so that it does not show up again */
   evas_object_clip_set(evas_object_rectangle_add(e), mask);
   ecore_evas_manual_render(ee);
   ecore_evas_manual_render(ee);
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, _redrawn_area_count,
                           &area);

   evas_object_clip_set(group, clip);
   evas_object_clip_unset(group);
   ecore_evas_manual_render(ee);
   ck_assert_int_eq(area, 0);

   evas_object_clip_set(group, clip);
   ecore_evas_manual_render(ee);
   ck_assert_int_eq(area, 0);

   evas_object_clip_set(group, mask);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(40 * 100) + 40], 0xff0000ff);

   evas_object_clip_unset(group);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(40 * 100) + 40], 0xffff0000);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* An opaque mapped image only covers what its clipper lets through. */
EFL_START_TEST(evas_object_map_clipped_opaque_image)
{
   const unsigned int *pixels;
   unsigned int data[16 * 16];
   Evas_Object *bg, *img, *clip;
   Ecore_Evas *ee;
   Evas_Map *map;
   Evas *e;
   int i;

   for (i = 0; i < 16 * 16; i++)
     {
        data[i] = 0xffff0000;
     }

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_alpha_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   clip = evas_object_rectangle_add(e);
   evas_object_resize(clip, 30, 30);
   evas_object_show(clip);

   img = evas_object_image_filled_add(e);
   evas_object_image_size_set(img, 16, 16);
   evas_object_image_alpha_set(img, EINA_FALSE);
   evas_object_image_data_copy_set(img, data);
   evas_object_move(img, 10, 10);
   evas_object_resize(img, 40, 40);
   evas_object_clip_set(img, clip);
   evas_object_show(img);

   map = evas_map_new(4);
   evas_map_util_points_populate_from_object(map, img);
   evas_object_map_set(img, map);
   evas_object_map_enable_set(img, EINA_TRUE);
   evas_map_free(map);

   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(20 * 100) + 20], 0xffff0000);
   ck_assert_uint_eq(pixels[(20 * 100) + 40], 0xff0000ff);
   ck_assert_uint_eq(pixels[(40 * 100) + 20], 0xff0000ff);

   ecore_evas_free(ee);
}
EFL_END_TEST

/* The same for a map made by Efl.Gfx.Mapping. */
EFL_START_TEST(evas_object_map_mapping_move_keeps_object_surface)
{
   const unsigned int *pixels;
   Evas_Object *bg, *obj;
   Ecore_Evas *ee;
   Evas *e;
   int i;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 0, 255, 0, 255);
   evas_object_resize(obj, 40, 40);
   evas_object_show(obj);
   efl_gfx_mapping_translate(obj, 0, 0, 0);
   ecore_evas_manual_render(ee);

   /* Evas is not told: this only shows if the surface is drawn again. */
   evas_nochange_push(e);
   evas_object_color_set(obj, 0, 0, 255, 255);
   evas_nochange_pop(e);
   for (i = 1; i <= 20; i++)
     {
        /* every other frame starts the map over, as animations do */
        if (i & 1)
          {
             efl_gfx_mapping_reset(obj);
             efl_gfx_mapping_translate(obj, i * 2, i, 0);
          }
        else efl_gfx_mapping_translate(obj, 2, 1, 0);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_uint_eq(pixels[((i + 20) * 100) + (i * 2) + 20], 0xff00ff00);
     }

   ecore_evas_free(ee);
}
EFL_END_TEST

/* An object taken out of a hidden smart object has to be looked at again. */
EFL_START_TEST(evas_object_map_leave_hidden_smart)
{
   const unsigned int *pixels;
   Evas_Object *bg, *other, *mapped, *obj, *inner, *outer;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   other = evas_object_rectangle_add(e);
   evas_object_move(other, 80, 80);
   evas_object_resize(other, 10, 10);
   evas_object_show(other);

   obj = evas_object_rectangle_add(e);
   evas_object_color_set(obj, 0, 255, 0, 255);
   evas_object_move(obj, 10, 10);
   evas_object_resize(obj, 30, 30);
   evas_object_show(obj);

   /* the lists are only reused on a canvas with a map */
   mapped = evas_object_rectangle_add(e);
   evas_object_move(mapped, 60, 10);
   evas_object_resize(mapped, 20, 20);
   evas_object_show(mapped);
   _surface_map_set(mapped, 60, 10, 20);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   inner = evas_object_smart_add(e, smart);
   outer = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_show(inner);
   evas_object_show(outer);

   evas_object_smart_member_add(obj, inner);
   ecore_evas_manual_render(ee);
   evas_object_smart_member_add(inner, outer);
   evas_object_hide(inner);
   ecore_evas_manual_render(ee);
   evas_object_raise(other);
   ecore_evas_manual_render(ee);
   evas_object_smart_member_del(obj);
   ecore_evas_manual_render(ee);

   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_msg(pixels[(20 * 100) + 20] == 0xff00ff00, "not shown, %08x",
                 pixels[(20 * 100) + 20]);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* An object which joins a smart object must not stay on screen where it was,
 * and must show where it is. */
EFL_START_TEST(evas_object_map_join_hidden_smart)
{
   const unsigned int *pixels;
   Evas_Object *bg, *obj, *group, *clip, *inner;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;
   unsigned int data[4] = { 0xffff0000, 0xffff0000, 0xffff0000, 0xffff0000 };
   int kind;

   for (kind = 0; kind < 4; kind++)
     {
        ee = ecore_evas_buffer_new(100, 100);
        fail_if(!ee);
        ecore_evas_manual_render_set(ee, EINA_TRUE);
        ecore_evas_show(ee);
        e = ecore_evas_get(ee);

        bg = evas_object_rectangle_add(e);
        evas_object_color_set(bg, 0, 0, 255, 255);
        evas_object_resize(bg, 100, 100);
        evas_object_show(bg);

        smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
        group = evas_object_smart_add(e, smart);
        evas_smart_free(smart);
        evas_object_resize(group, 40, 40);
        evas_object_smart_member_add(evas_object_rectangle_add(e), group);
        evas_object_show(group);

        clip = evas_object_rectangle_add(e);
        evas_object_resize(clip, 100, 100);
        evas_object_clip_set(evas_object_rectangle_add(e), clip);

        obj = evas_object_image_filled_add(e);
        evas_object_image_size_set(obj, 2, 2);
        evas_object_image_data_copy_set(obj, data);
        evas_object_move(obj, 60, 60);
        evas_object_resize(obj, 30, 30);
        evas_object_show(obj);
        /* a smart object joins, with what it holds */
        if (kind == 2)
          {
             smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
             inner = evas_object_smart_add(e, smart);
             evas_smart_free(smart);
             evas_object_smart_member_add(obj, inner);
             evas_object_show(inner);
             obj = inner;
          }
        evas_object_raise(group);
        evas_object_raise(obj);
        evas_object_raise(clip);
        if (kind == 2) _surface_map_set(group, 0, 0, 40);
        ecore_evas_manual_render(ee);
        if ((kind == 0) || (kind == 2)) evas_object_hide(group);
        ecore_evas_manual_render(ee);
        if (!kind) evas_object_stack_above(obj, clip);
        ecore_evas_manual_render(ee);

        /* hidden by the smart object, or by a clipper of its own */
        if (kind == 1) evas_object_clip_set(obj, clip);
        /* shown, and larger by the time it joins */
        if (kind == 3) evas_object_resize(obj, 38, 38);
        evas_object_smart_member_add(obj, group);
        if (kind == 1) evas_object_clip_set(obj, clip);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        if (kind < 3)
          ck_assert_msg(pixels[(70 * 100) + 70] == 0xff0000ff,
                        "kind %d: still shown, %08x", kind,
                        pixels[(70 * 100) + 70]);
        else
          ck_assert_msg(pixels[(96 * 100) + 96] == 0xffff0000,
                        "kind %d: not shown, %08x", kind,
                        pixels[(96 * 100) + 96]);
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

/* A smart object which moves to another smart object, or is clipped as before,
 * draws nothing but itself: its internal clipper covers far more. */
EFL_START_TEST(evas_object_map_join_smart_member_area)
{
   Evas_Object *groups[3], *clip, *o;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;
   int area = 0;
   int i;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   clip = evas_object_rectangle_add(e);
   evas_object_resize(clip, 100, 100);
   evas_object_show(clip);
   /* a clipper to keep, so that setting another is all which changes */
   evas_object_clip_set(evas_object_rectangle_add(e), clip);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   for (i = 0; i < 3; i++)
     {
        groups[i] = evas_object_smart_add(e, smart);
        evas_object_resize(groups[i], 100, 100);
        evas_object_show(groups[i]);

        o = evas_object_rectangle_add(e);
        evas_object_move(o, 20 * i, 0);
        evas_object_resize(o, 10, 10);
        evas_object_smart_member_add(o, groups[i]);
        evas_object_show(o);
     }
   evas_smart_free(smart);
   evas_object_smart_member_add(groups[2], groups[0]);
   ecore_evas_manual_render(ee);
   ecore_evas_manual_render(ee);
   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, _redrawn_area_count,
                           &area);

   evas_object_smart_member_add(groups[2], groups[1]);
   ecore_evas_manual_render(ee);
   /* updates are rounded up to tiles */
   ck_assert_int_le(area, 32 * 32);

   area = 0;
   evas_object_clip_set(groups[1], clip);
   evas_object_clip_unset(groups[1]);
   ecore_evas_manual_render(ee);
   ck_assert_int_eq(area, 0);

   evas_object_clip_set(groups[1], clip);
   ecore_evas_manual_render(ee);
   ck_assert_int_eq(area, 0);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* A smart object which was empty has to be told of an object joining it,
 * even one which already changed in the same frame. */
EFL_START_TEST(evas_object_map_join_idle_empty_smart)
{
   static Evas_Smart_Class sc = EVAS_SMART_CLASS_INIT_NAME_VERSION("empty");
   const unsigned int *pixels;
   Evas_Object *bg, *src, *proxy, *other, *group;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;
   int i;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   src = evas_object_rectangle_add(e);
   evas_object_color_set(src, 0, 255, 0, 255);
   evas_object_move(src, 10, 10);
   evas_object_resize(src, 30, 30);
   evas_object_show(src);

   smart = evas_smart_class_new(&sc);
   group = evas_object_smart_add(e, smart);
   evas_object_show(group);

   proxy = evas_object_image_filled_add(e);
   evas_object_image_source_set(proxy, src);
   evas_object_image_source_visible_set(proxy, EINA_FALSE);
   evas_object_move(proxy, 60, 60);
   evas_object_resize(proxy, 30, 30);
   evas_object_show(proxy);

   other = evas_object_rectangle_add(e);
   evas_object_move(other, 80, 0);
   evas_object_resize(other, 5, 5);
   evas_object_show(other);

   ecore_evas_manual_render(ee);
   for (i = 0; i < 6; i++)
     {
        /* restacking has the render lists rebuilt, without the smart object
         * changing */
        evas_object_raise((i & 1) ? src : other);
        ecore_evas_manual_render(ee);
     }
   evas_object_lower(src);
   evas_object_resize(proxy, 38, 38);
   evas_object_smart_member_add(proxy, group);
   ecore_evas_manual_render(ee);

   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_msg(pixels[(96 * 100) + 96] == 0xff00ff00, "not shown, %08x",
                 pixels[(96 * 100) + 96]);

   /* and it stays when something has that area drawn again */
   evas_damage_rectangle_add(e, 0, 0, 100, 100);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_msg(pixels[(96 * 100) + 96] == 0xff00ff00, "lost, %08x",
                 pixels[(96 * 100) + 96]);
   ecore_evas_free(ee);
   evas_smart_free(smart);
}
EFL_END_TEST

/* The internal clipper of a smart object is never drawn, neither on the canvas
 * nor in a proxy, even once it clips nothing. */
EFL_START_TEST(evas_object_map_proxy_of_empty_static_clipper)
{
   const unsigned int *pixels;
   Evas_Object *bg, *clip, *group, *inner, *proxy, *member;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   clip = evas_object_rectangle_add(e);
   evas_object_resize(clip, 10, 10);
   evas_object_show(clip);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   inner = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_resize(group, 20, 20);
   evas_object_show(group);
   evas_object_show(inner);

   proxy = evas_object_image_filled_add(e);
   evas_object_image_source_set(proxy, group);
   evas_object_move(proxy, 50, 50);
   evas_object_resize(proxy, 40, 40);
   evas_object_show(proxy);
   ecore_evas_manual_render(ee);

   /* the internal clipper of group has nothing left to clip */
   evas_object_smart_member_add(inner, group);
   evas_object_clip_set(inner, clip);
   ecore_evas_manual_render(ee);

   member = evas_object_rectangle_add(e);
   evas_object_resize(member, 1, 1);
   evas_object_color_set(member, 0, 0, 0, 255);
   evas_object_smart_member_add(member, inner);
   evas_object_show(member);
   ecore_evas_manual_render(ee);

   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(70 * 100) + 70], 0xff0000ff);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* A proxy follows changes of a smart object which no member of it shows:
 * its size, and a member leaving. */
EFL_START_TEST(evas_object_map_proxy_of_changing_smart)
{
   const unsigned int *pixels;
   Evas_Object *bg, *red, *green, *group, *proxy;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_resize(bg, 100, 100);
   evas_object_show(bg);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_resize(group, 40, 40);
   evas_object_show(group);

   red = evas_object_rectangle_add(e);
   evas_object_color_set(red, 255, 0, 0, 255);
   evas_object_resize(red, 20, 20);
   evas_object_smart_member_add(red, group);
   evas_object_show(red);

   green = evas_object_rectangle_add(e);
   evas_object_color_set(green, 0, 255, 0, 255);
   evas_object_move(green, 20, 20);
   evas_object_resize(green, 20, 20);
   evas_object_smart_member_add(green, group);
   evas_object_show(green);

   proxy = evas_object_image_filled_add(e);
   evas_object_image_source_set(proxy, group);
   evas_object_move(proxy, 50, 50);
   evas_object_resize(proxy, 40, 40);
   evas_object_show(proxy);
   ecore_evas_manual_render(ee);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(55 * 100) + 55], 0xffff0000);
   ck_assert_uint_eq(pixels[(75 * 100) + 75], 0xff00ff00);

   /* half the width: the red member now fills the proxy across */
   evas_object_resize(group, 20, 40);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(55 * 100) + 85], 0xffff0000);

   evas_object_smart_member_del(red);
   evas_object_hide(red);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(55 * 100) + 55], 0xff0000ff);

   ecore_evas_free(ee);
}
EFL_END_TEST

/* A hidden member shows nowhere, so changing it leaves a proxy alone, even
 * when the surface of its mapped smart object is not drawn on screen. */
EFL_START_TEST(evas_object_map_proxy_of_hidden_member_change)
{
   Evas_Object *group, *shown, *hidden, *proxy;
   Ecore_Evas *ee;
   Evas_Smart *smart;
   Evas *e;
   int area = 0, i;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   e = ecore_evas_get(ee);

   smart = evas_smart_class_new(evas_object_smart_clipped_class_get());
   group = evas_object_smart_add(e, smart);
   evas_smart_free(smart);
   evas_object_move(group, 200, 0);
   evas_object_resize(group, 40, 40);
   evas_object_show(group);

   shown = evas_object_rectangle_add(e);
   evas_object_move(shown, 200, 0);
   evas_object_resize(shown, 40, 40);
   evas_object_smart_member_add(shown, group);
   evas_object_show(shown);

   hidden = evas_object_rectangle_add(e);
   evas_object_move(hidden, 200, 0);
   evas_object_resize(hidden, 10, 10);
   evas_object_smart_member_add(hidden, group);
   _surface_map_set(group, 200, 0, 40);

   proxy = evas_object_image_filled_add(e);
   evas_object_image_source_set(proxy, group);
   evas_object_resize(proxy, 40, 40);
   evas_object_show(proxy);
   for (i = 0; i < 3; i++)
     ecore_evas_manual_render(ee);

   evas_event_callback_add(e, EVAS_CALLBACK_RENDER_POST, _redrawn_area_count,
                           &area);
   for (i = 0; i < 4; i++)
     {
        evas_object_color_set(hidden, i, 0, 0, 255);
        ecore_evas_manual_render(ee);
     }
   ck_assert_int_eq(area, 0);
   ecore_evas_free(ee);
}
EFL_END_TEST

void evas_test_map(TCase *tc)
{
   tcase_add_test(tc, evas_object_map_api);
   tcase_add_test(tc, evas_object_map_rect);
   tcase_add_test(tc, evas_object_map_perspective_texture);
   tcase_add_test(tc, evas_object_map_perspective_steep);
   tcase_add_test(tc, evas_object_map_perspective_many_faces);
   tcase_add_test(tc, evas_object_map_perspective_anti_alias);
   tcase_add_test(tc, evas_object_map_perspective_colors);
   tcase_add_test(tc, evas_object_map_perspective_colors_anti_alias);
   tcase_add_test(tc, evas_object_map_anti_alias_edges);
   tcase_add_test(tc, evas_object_map_anti_alias_edge_colors);
   tcase_add_test(tc, evas_object_map_gl_matches_software);
   tcase_add_test(tc, evas_object_map_gl_perspective);
   tcase_add_test(tc, evas_object_map_gl_perspective_outline);
   tcase_add_test(tc, evas_object_map_alpha_switch);
   tcase_add_test(tc, evas_object_map_move_keeps_surface);
   tcase_add_test(tc, evas_object_map_move_keeps_object_surface);
   tcase_add_test(tc, evas_object_map_move_then_change);
   tcase_add_test(tc, evas_object_map_change_then_move);
   tcase_add_test(tc, evas_object_map_opaque_member);
   tcase_add_test(tc, evas_object_map_alpha_smooth_change);
   tcase_add_test(tc, evas_object_map_mapping_alpha_smooth_change);
   tcase_add_test(tc, evas_object_map_smart_move_mapped_member);
   tcase_add_test(tc, evas_object_map_hidden_member);
   tcase_add_test(tc, evas_object_map_hidden_member_nested);
   tcase_add_test(tc, evas_object_map_smart_switch);
   tcase_add_test(tc, evas_object_map_smart_switch_off_updates);
   tcase_add_test(tc, evas_object_map_change_while_clipped_out);
   tcase_add_test(tc, evas_object_map_opaque_surface_cleared);
   tcase_add_test(tc, evas_object_map_alpha_on_after_translucent_draw);
   tcase_add_test(tc, evas_object_map_restack);
   tcase_add_test(tc, evas_object_map_clip_set);
   tcase_add_test(tc, evas_object_map_show_member_changed_while_hidden);
   tcase_add_test(tc, evas_object_map_unset);
   tcase_add_test(tc, evas_object_map_smart_clip_set);
   tcase_add_test(tc, evas_object_map_smart_clip_unchanged);
   tcase_add_test(tc, evas_object_map_clipped_opaque_image);
   tcase_add_test(tc, evas_object_map_mapping_move_keeps_object_surface);
   tcase_add_test(tc, evas_object_map_leave_hidden_smart);
   tcase_add_test(tc, evas_object_map_join_hidden_smart);
   tcase_add_test(tc, evas_object_map_join_smart_member_area);
   tcase_add_test(tc, evas_object_map_join_idle_empty_smart);
   tcase_add_test(tc, evas_object_map_proxy_of_empty_static_clipper);
   tcase_add_test(tc, evas_object_map_proxy_of_changing_smart);
   tcase_add_test(tc, evas_object_map_proxy_of_hidden_member_change);
}
