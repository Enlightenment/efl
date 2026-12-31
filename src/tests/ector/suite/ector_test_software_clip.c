/* ECTOR - EFL retained mode drawing library
 * Copyright (C) 2026 Cedric Bail
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library;
 * if not, see <http://www.gnu.org/licenses/>.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Ector.h>
#include <software/Ector_Software.h>

#include "ector_suite.h"

#define SURFACE_W 200
#define SURFACE_H 200

typedef struct _Clip_Layout
{
   Eina_Rectangle rects[3];
   unsigned int count;
} Clip_Layout;

static const Clip_Layout _layouts[] = {
   // side by side on the same rows
   { { { 20, 30, 60, 140 }, { 110, 30, 60, 140 } }, 2 },
   // one above the other
   { { { 30, 20, 140, 60 }, { 30, 110, 140, 60 } }, 2 },
   // the first one does not touch the shape
   { { { 0, 0, 8, 8 }, { 20, 20, 160, 70 }, { 20, 100, 160, 80 } }, 3 },
   // neither top to bottom nor left to right
   { { { 110, 110, 80, 80 }, { 10, 10, 80, 80 }, { 110, 10, 80, 80 } }, 3 }
};

// Concentric rings give several spans per row, so that rectangles below keep
// more spans than the rasterizer clips in one batch (256).
static const int _radius[] = { 90, 60, 40, 25, 12 };

static void
_draw(Ector_Renderer *shape, const Eina_Rectangle *rects, unsigned int count)
{
   Eina_Array *clips = NULL;
   unsigned int i;

   if (count) clips = eina_array_new(count);
   for (i = 0; i < count; i++)
     {
        eina_array_push(clips, &rects[i]);
     }

   ck_assert(ector_renderer_draw(shape, EFL_GFX_RENDER_OP_BLEND, clips, 0xffffffff));

   eina_array_free(clips);
}

static Eina_Bool
_layout_contains(const Clip_Layout *layout, int x, int y)
{
   unsigned int i;

   for (i = 0; i < layout->count; i++)
     {
        if (eina_rectangle_coords_inside(&layout->rects[i], x, y)) return EINA_TRUE;
     }
   return EINA_FALSE;
}

static Eina_Bool
_pixel_near(uint32_t p, uint32_t q, int tolerance)
{
   int shift;

   for (shift = 0; shift < 32; shift += 8)
     {
        if (abs((int)((p >> shift) & 0xff) - (int)((q >> shift) & 0xff)) > tolerance)
          return EINA_FALSE;
     }
   return EINA_TRUE;
}

// Draw the rings clipped by all the rectangles of each layout at once, and
// compare with the pixels of an unclipped draw. The rectangles are in buffer
// coordinates, whatever the reference point of the surface is.
static void
_clip_check(Eina_Bool gradient, int alpha, int rx, int ry)
{
   static uint32_t pixels[SURFACE_W * SURFACE_H];
   static uint32_t whole[SURFACE_W * SURFACE_H];
   // cutting a span moves where the gradient starts to round
   const int tolerance = gradient ? 1 : 0;
   const Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, alpha, 0, 0, alpha },
      { 1.0, 0, 0, alpha, alpha }
   };
   Ector_Surface *surface;
   Ector_Renderer *shape, *fill = NULL;
   unsigned int i, l;
   uint32_t expected;
   int x, y;

   surface = efl_add_ref(ECTOR_SOFTWARE_SURFACE_CLASS, NULL);
   ck_assert(ector_buffer_pixels_set(surface, pixels, SURFACE_W, SURFACE_H, 0,
                                     EFL_GFX_COLORSPACE_ARGB8888, EINA_TRUE));
   ector_surface_reference_point_set(surface, rx, ry);

   shape = ector_surface_renderer_factory_new(surface, ECTOR_RENDERER_SHAPE_MIXIN);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(_radius); i++)
     {
        efl_gfx_path_append_circle(shape, rx + 100, ry + 100, _radius[i]);
     }
   efl_gfx_shape_fill_rule_set(shape, EFL_GFX_FILL_RULE_ODD_EVEN);
   ector_renderer_color_set(shape, alpha, 0, 0, alpha);
   ector_renderer_visibility_set(shape, EINA_TRUE);

   if (gradient)
     {
        fill = ector_surface_renderer_factory_new(surface, ECTOR_RENDERER_GRADIENT_LINEAR_MIXIN);
        efl_gfx_gradient_stop_set(fill, EINA_SLICE_C_ARRAY(stops));
        efl_gfx_gradient_linear_start_set(fill, rx, ry);
        efl_gfx_gradient_linear_end_set(fill, rx + SURFACE_W, ry + SURFACE_H);
        ector_renderer_prepare(fill);
        ector_renderer_shape_fill_set(shape, fill);
     }
   ector_renderer_prepare(shape);

   memset(pixels, 0, sizeof(pixels));
   _draw(shape, NULL, 0);
   memcpy(whole, pixels, sizeof(pixels));

   // drawn, and respectively in a rectangle of every layout and in none
   ck_assert_uint_ne(whole[(50 * SURFACE_W) + 50], 0);
   ck_assert_uint_ne(whole[(95 * SURFACE_W) + 100], 0);

   for (l = 0; l < EINA_C_ARRAY_LENGTH(_layouts); l++)
     {
        memset(pixels, 0, sizeof(pixels));
        _draw(shape, _layouts[l].rects, _layouts[l].count);

        for (i = 0; i < SURFACE_W * SURFACE_H; i++)
          {
             x = i % SURFACE_W;
             y = i / SURFACE_W;
             expected = _layout_contains(&_layouts[l], x, y) ? whole[i] : 0;
             ck_assert_msg(_pixel_near(pixels[i], expected, tolerance),
                           "layout %u, pixel %d,%d: %08x instead of %08x",
                           l, x, y, pixels[i], expected);
          }
     }

   efl_unref(shape);
   if (fill) efl_unref(fill);
   efl_unref(surface);
}

EFL_START_TEST(ector_software_clip_several_rects)
{
   _clip_check(EINA_FALSE, 100, 0, 0);
}
EFL_END_TEST

EFL_START_TEST(ector_software_clip_several_rects_gradient)
{
   _clip_check(EINA_TRUE, 180, 0, 0);
}
EFL_END_TEST

EFL_START_TEST(ector_software_clip_several_rects_reference_point)
{
   _clip_check(EINA_FALSE, 100, 37, -23);
}
EFL_END_TEST

void
ector_test_software_clip(TCase *tc)
{
   tcase_add_test(tc, ector_software_clip_several_rects);
   tcase_add_test(tc, ector_software_clip_several_rects_gradient);
   tcase_add_test(tc, ector_software_clip_several_rects_reference_point);
}
