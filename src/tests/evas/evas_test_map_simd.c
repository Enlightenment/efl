/* The software map rasterizer picks its span loops from the CPU features.
 * On flat faces every choice has to produce the same pixels. On faces seen
 * at an angle the vector loops divide for every pixel and the plain ones do
 * not, so only the vector tiers have to agree with each other; how close
 * each tier gets is checked by the Map tests of evas_suite. Evas reads the
 * features once per process, so each tier renders in its own child with
 * EINA_CPU_DISABLE set before evas_init().
 *
 * Objects are drawn with the copy render op: the blend span functions are
 * not required to agree to the last bit between tiers, the copy ones are.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <Ecore_Evas.h>

#define CANVAS_W 160
#define CANVAS_H 120
#define SRC_W 37
#define SRC_H 23

typedef struct
{
   const char *name;
   int x[4], y[4];
} Shape;

typedef struct
{
   const char *name;
   unsigned char col[4][4];
} Shade;

static const Shape shapes[] =
{
   { "upright",  { 10, 140, 140, 10 }, { 10, 10, 100, 100 } },
   { "rotated",  { 70, 150, 90, 10 },  { 2, 70, 118, 50 } },
   { "shrunk",   { 20, 41, 38, 17 },   { 20, 23, 37, 34 } },
   { "mirrored", { 150, 12, 20, 141 }, { 15, 9, 103, 111 } },
   { "clipped",  { -60, 220, 190, -30 }, { -20, -40, 150, 160 } },
   { "sliver1",  { 30, 31, 33, 32 },   { 5, 5, 115, 115 } },
   { "sliver3",  { 50, 53, 56, 53 },   { 5, 5, 115, 115 } },
   { "sliver5",  { 60, 65, 66, 61 },   { 5, 5, 115, 115 } },
   { "sliver9",  { 70, 79, 80, 71 },   { 5, 5, 115, 115 } },
   { "wedge",    { 5, 155, 82, 78 },   { 5, 6, 115, 114 } },
};

static const Shade shades[] =
{
   { "white",    { { 255, 255, 255, 255 }, { 255, 255, 255, 255 },
                   { 255, 255, 255, 255 }, { 255, 255, 255, 255 } } },
   { "tinted",   { { 200, 120, 40, 255 }, { 200, 120, 40, 255 },
                   { 200, 120, 40, 255 }, { 200, 120, 40, 255 } } },
   { "faded",    { { 90, 90, 90, 128 }, { 90, 90, 90, 128 },
                   { 90, 90, 90, 128 }, { 90, 90, 90, 128 } } },
   { "gradient", { { 255, 255, 255, 255 }, { 20, 200, 60, 255 },
                   { 10, 10, 10, 64 }, { 90, 30, 250, 255 } } },
   { "black",    { { 0, 0, 0, 255 }, { 0, 0, 0, 255 },
                   { 0, 0, 0, 255 }, { 0, 0, 0, 255 } } },
};

#define COUNT(a) (sizeof(a) / sizeof((a)[0]))
/* by shape, shade, nearest or smooth, opaque or alpha, flat or at an angle */
#define MAP_SCENES (COUNT(shapes) * COUNT(shades) * 2 * 2 * 2)
/* the flat scenes come first */
#define FLAT_SCENES (MAP_SCENES / 2)
/* then smooth anti-aliased objects, which have their own rasterizer: by
 * shape, shade, opaque or alpha, flat or at an angle */
#define AA_SCENES (COUNT(shapes) * COUNT(shades) * 2 * 2)
/* and anti-aliased turned faces: their mesh edges put pixels a hair outside
 * the source */
#define TURNED_SCENES 100
#define SCENES (MAP_SCENES + AA_SCENES + TURNED_SCENES)
/* the plain loop of the anti-aliased rasterizer rounds texture and color
 * positions in its own way */
#define AA_TOLERANCE 6
#define SCENE_PIXELS (CANVAS_W * CANVAS_H)
#define BYTES (SCENES * SCENE_PIXELS * sizeof(unsigned int))

static void
_source_fill(unsigned int *pixels, Eina_Bool alpha)
{
   unsigned int seed = 12345;
   int i;

   for (i = 0; i < SRC_W * SRC_H; i++)
     {
        unsigned int a, r, g, b;

        seed = (seed * 1103515245) + 12345;
        a = alpha ? ((seed >> 3) & 0xff) : 0xff;
        r = (((seed >> 24) & 0xff) * a) / 255;
        g = (((seed >> 16) & 0xff) * a) / 255;
        b = (((seed >> 8) & 0xff) * a) / 255;
        /* Runs of fully transparent texels: the scalar loops special case
         * them. */
        if (alpha && (((i / 5) % 7) == 0)) a = r = g = b = 0;
        pixels[i] = (a << 24) | (r << 16) | (g << 8) | b;
     }
}

static void
_scene_draw(Ecore_Evas *ee, Evas_Object *img, Evas_Map *map, const Shape *shape,
            const Shade *shade, int angled, int smooth, unsigned int *out)
{
   const int u[4] = { 0, SRC_W, SRC_W, 0 };
   const int v[4] = { 0, 0, SRC_H, SRC_H };
   int i;

   for (i = 0; i < 4; i++)
     {
        const unsigned char *c = shade->col[i];
        int z = (angled && ((i == 1) || (i == 2))) ? 250 : 0;

        evas_map_point_coord_set(map, i, shape->x[i], shape->y[i], z);
        evas_map_point_image_uv_set(map, i, u[i], v[i]);
        evas_map_point_color_set(map, i, c[0], c[1], c[2], c[3]);
     }
   if (angled)
     evas_map_util_3d_perspective(map, CANVAS_W / 2, CANVAS_H / 2, 0, 100);
   evas_map_smooth_set(map, smooth);
   evas_object_map_set(img, map);
   evas_object_map_enable_set(img, EINA_TRUE);
   evas_object_show(img);
   evas_damage_rectangle_add(ecore_evas_get(ee), 0, 0, CANVAS_W, CANVAS_H);
   ecore_evas_manual_render(ee);
   memcpy(out, ecore_evas_buffer_pixels_get(ee),
          SCENE_PIXELS * sizeof(unsigned int));
   evas_object_hide(img);
}

static void
_turned_draw(Ecore_Evas *ee, Evas_Object *img, Evas_Map *map, const Shape *shape,
             double degrees, unsigned int *out)
{
   const int u[4] = { 0, SRC_W, SRC_W, 0 };
   const int v[4] = { 0, 0, SRC_H, SRC_H };
   int i;

   for (i = 0; i < 4; i++)
     {
        evas_map_point_coord_set(map, i, shape->x[i], shape->y[i], 0);
        evas_map_point_image_uv_set(map, i, u[i], v[i]);
        evas_map_point_color_set(map, i, 255, 255, 255, 255);
     }
   evas_map_util_rotate(map, degrees, CANVAS_W / 2, CANVAS_H / 2);
   evas_map_smooth_set(map, EINA_TRUE);
   evas_object_map_set(img, map);
   evas_object_map_enable_set(img, EINA_TRUE);
   evas_object_show(img);
   evas_damage_rectangle_add(ecore_evas_get(ee), 0, 0, CANVAS_W, CANVAS_H);
   ecore_evas_manual_render(ee);
   memcpy(out, ecore_evas_buffer_pixels_get(ee),
          SCENE_PIXELS * sizeof(unsigned int));
   evas_object_hide(img);
}

static void
_render(unsigned int *out)
{
   Ecore_Evas *ee;
   Evas *e;
   Evas_Object *bg, *img[2];
   Evas_Map *map;
   unsigned int src[SRC_W * SRC_H];
   size_t shape, shade;
   int angled, alpha, smooth;

   if (!ecore_evas_init()) _exit(2);
   ee = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   if (!ee) _exit(2);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 30, 60, 90, 255);
   evas_object_resize(bg, CANVAS_W, CANVAS_H);
   evas_object_show(bg);

   for (alpha = 0; alpha < 2; alpha++)
     {
        img[alpha] = evas_object_image_filled_add(e);
        evas_object_image_size_set(img[alpha], SRC_W, SRC_H);
        evas_object_image_alpha_set(img[alpha], alpha);
        _source_fill(src, alpha);
        evas_object_image_data_copy_set(img[alpha], src);
        evas_object_image_data_update_add(img[alpha], 0, 0, SRC_W, SRC_H);
        evas_object_resize(img[alpha], SRC_W, SRC_H);
        evas_object_render_op_set(img[alpha], EVAS_RENDER_COPY);
     }

   map = evas_map_new(4);
   /* flat first: perspective, once given to a map, stays on it */
   for (angled = 0; angled < 2; angled++)
     for (alpha = 0; alpha < 2; alpha++)
       for (smooth = 0; smooth < 2; smooth++)
         for (shade = 0; shade < COUNT(shades); shade++)
           for (shape = 0; shape < COUNT(shapes); shape++)
             {
                _scene_draw(ee, img[alpha], map, &shapes[shape], &shades[shade],
                            angled, smooth, out);
                out += SCENE_PIXELS;
             }
   evas_map_free(map);
   map = evas_map_new(4);
   for (angled = 0; angled < 2; angled++)
     for (alpha = 0; alpha < 2; alpha++)
       for (shade = 0; shade < COUNT(shades); shade++)
         for (shape = 0; shape < COUNT(shapes); shape++)
           {
              evas_object_anti_alias_set(img[alpha], EINA_TRUE);
              _scene_draw(ee, img[alpha], map, &shapes[shape], &shades[shade],
                          angled, 1, out);
              out += SCENE_PIXELS;
           }
   evas_map_free(map);

   map = evas_map_new(4);
   evas_object_anti_alias_set(img[0], EINA_TRUE);
   {
      int i;

      for (i = 0; i < TURNED_SCENES; i++)
        {
           const int w = 20 + ((i * 37) % 90), h = 15 + ((i * 23) % 80);
           const int x = 10 + ((i * 13) % 50), y = 5 + ((i * 7) % 30);
           Shape quad = { "turned", { x, x + w, x + w, x }, { y, y, y + h, y + h } };

           _turned_draw(ee, img[0], map, &quad, 3.7 * (i + 1), out);
           out += SCENE_PIXELS;
        }
   }
   evas_map_free(map);
   ecore_evas_free(ee);
   ecore_evas_shutdown();
}

static unsigned int *
_tier_render(const char *disable)
{
   unsigned int *out;
   pid_t pid;
   int status;

   out = mmap(NULL, BYTES, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
   if (out == MAP_FAILED) exit(2);
   pid = fork();
   if (pid < 0) exit(2);
   if (!pid)
     {
        if (disable) setenv("EINA_CPU_DISABLE", disable, 1);
        else unsetenv("EINA_CPU_DISABLE");
        _render(out);
        _exit(0);
     }
   if ((waitpid(pid, &status, 0) != pid) || (!WIFEXITED(status)) || WEXITSTATUS(status))
     {
        fprintf(stderr, "rendering with '%s' disabled did not finish\n",
                disable ? disable : "nothing");
        exit(1);
     }
   return out;
}

/* the largest difference between two pixels' channels, also kept in worst */
static int
_levels_apart(unsigned int a, unsigned int b, int *worst)
{
   int channel, off = 0;

   for (channel = 0; channel < 32; channel += 8)
     {
        int d = abs((int)((a >> channel) & 0xff) - (int)((b >> channel) & 0xff));

        if (d > off) off = d;
     }
   if (off > *worst) *worst = off;
   return off;
}

static int
_tier_compare(const char *tier, const unsigned int *got, const unsigned int *ref,
              size_t from, size_t to, int tolerance)
{
   size_t i, bad = 0;
   int worst = 0;

   for (i = from; i < to; i++)
     {
        const unsigned int *g = got + (i * SCENE_PIXELS);
        const unsigned int *r = ref + (i * SCENE_PIXELS);
        size_t in_aa = (i < MAP_SCENES) ? 0 : (i - MAP_SCENES);
        size_t per_kind = COUNT(shapes) * COUNT(shades);
        size_t shape = i % COUNT(shapes);
        size_t shade = (i / COUNT(shapes)) % COUNT(shades);
        int smooth = (i >= MAP_SCENES) || ((i / per_kind) % 2);
        size_t alpha = (i < MAP_SCENES) ? ((i / (per_kind * 2)) % 2) : ((in_aa / per_kind) % 2);
        size_t angled = (i < MAP_SCENES) ? (i / (per_kind * 4)) : (in_aa / (per_kind * 2));
        int p, count = 0, first = -1;

        for (p = 0; p < SCENE_PIXELS; p++)
          if ((g[p] != r[p]) && (_levels_apart(g[p], r[p], &worst) > tolerance))
            {
               if (first < 0) first = p;
               count++;
            }
        if (!count) continue;
        if (i >= (MAP_SCENES + AA_SCENES))
          {
             if (bad++ < 8)
               fprintf(stderr, "%s: turned face %zu: %d pixels differ, first at %d,%d "
                       "got %08x want %08x\n", tier, i - MAP_SCENES - AA_SCENES, count,
                       first % CANVAS_W, first / CANVAS_W, g[first], r[first]);
             continue;
          }
        if (bad++ < 8)
          fprintf(stderr, "%s:%s %s %s %s %s %s: %d pixels differ, first at %d,%d "
                  "got %08x want %08x\n", tier, (i >= MAP_SCENES) ? " anti-aliased" : "",
                  shapes[shape].name, shades[shade].name, smooth ? "smooth" : "nearest",
                  alpha ? "alpha" : "opaque", angled ? "angled" : "flat", count, first % CANVAS_W,
                  first / CANVAS_W, g[first], r[first]);
     }
   if (bad) fprintf(stderr, "%s: %zu of %zu scenes differ, by up to %d levels\n",
                    tier, bad, to - from, worst);
   return !!bad;
}

int
main(void)
{
   const unsigned int *ref, *mid, *full;
   unsigned long long hash = 1469598103934665603ULL;
   size_t i, drawn = 0;
   int failed;

   ref = _tier_render("avx2,sse3");
   mid = _tier_render("avx2");
   full = _tier_render(NULL);

   for (i = 0; i < (BYTES / sizeof(unsigned int)); i++)
     {
        hash = (hash ^ ref[i]) * 1099511628211ULL;
        if (ref[i] != 0xff1e3c5a) drawn++;
     }
   /* A scene list that draws nothing would compare equal and test nothing. */
   if (drawn < (size_t)SCENES * 100)
     {
        fprintf(stderr, "only %zu pixels drawn over %zu scenes\n", drawn, (size_t)SCENES);
        return 1;
     }

   failed = _tier_compare("without avx2", mid, ref, 0, FLAT_SCENES, 0);
   failed |= _tier_compare("native", full, ref, 0, FLAT_SCENES, 0);
   failed |= _tier_compare("native against without avx2", full, mid,
                           FLAT_SCENES, SCENES, 0);
   failed |= _tier_compare("without avx2", mid, ref, MAP_SCENES, SCENES, AA_TOLERANCE);
   printf("%zu scenes, %zu drawn pixels, reference hash %016llx\n",
          (size_t)SCENES, drawn, hash);
   return failed;
}
