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

#define W 64
#define H 64
#define PIXELS (W * H)

typedef struct
{
   Ector_Surface *surface;
   Ector_Buffer *mask_buffer;
   uint32_t pixels[PIXELS];
   uint32_t mask[PIXELS];
   uint32_t mul_col;
} Mask_Scene;

static const Eina_Rectangle _everything = { 0, 0, W, H };

static const Efl_Gfx_Vg_Composite_Method _mask_methods[] = {
   EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
   EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
   EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT,
   EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE
};

static const Efl_Gfx_Vg_Composite_Method _matte_methods[] = {
   EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA,
   EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE
};

static void
_scene_new(Mask_Scene *sc)
{
   sc->mul_col = 0xffffffff;
   sc->surface = efl_add_ref(ECTOR_SOFTWARE_SURFACE_CLASS, NULL);
   ck_assert(ector_buffer_pixels_set(sc->surface, sc->pixels, W, H, 0,
                                     EFL_GFX_COLORSPACE_ARGB8888, EINA_TRUE));
   sc->mask_buffer = efl_add_ref(ECTOR_SOFTWARE_BUFFER_CLASS, NULL);
   ck_assert(ector_buffer_pixels_set(sc->mask_buffer, sc->mask, W, H, 0,
                                     EFL_GFX_COLORSPACE_ARGB8888, EINA_TRUE));
}

static void
_scene_free(Mask_Scene *sc)
{
   efl_unref(sc->mask_buffer);
   efl_unref(sc->surface);
}

static void
_fill(uint32_t *pixels, uint32_t value)
{
   int i;

   for (i = 0; i < PIXELS; i++)
     {
        pixels[i] = value;
     }
}

static Ector_Renderer *
_shape_new(Mask_Scene *sc, int alpha)
{
   Ector_Renderer *shape;

   shape = ector_surface_renderer_factory_new(sc->surface, ECTOR_RENDERER_SHAPE_MIXIN);
   ector_renderer_color_set(shape, alpha, alpha, alpha, alpha);
   ector_renderer_visibility_set(shape, EINA_TRUE);
   return shape;
}

static void
_shape_draw(Mask_Scene *sc, Ector_Renderer *shape, Efl_Gfx_Vg_Composite_Method method,
            const Eina_Rectangle *clips, unsigned int clip_count)
{
   Eina_Array *array;
   unsigned int i;

   if (method != EFL_GFX_VG_COMPOSITE_METHOD_NONE)
     ector_renderer_comp_method_set(shape, sc->mask_buffer, method);
   ector_renderer_prepare(shape);

   array = eina_array_new(4);
   for (i = 0; i < clip_count; i++)
     {
        eina_array_push(array, &clips[i]);
     }
   ck_assert(ector_renderer_draw(shape, EFL_GFX_RENDER_OP_BLEND, array, sc->mul_col));
   eina_array_free(array);
}

// A rectangle of premultiplied white at @p alpha, or filled by a gradient whose
// color changes differently along x and along y. The gradient is opaque when
// @p alpha is 255, and fades with its color otherwise.
static void
_rect_draw(Mask_Scene *sc, double x, double y, double w, double h, int alpha,
           Eina_Bool gradient, Efl_Gfx_Vg_Composite_Method method,
           const Eina_Rectangle *clips, unsigned int clip_count)
{
   const int end = (alpha == 255) ? 255 : alpha / 4;
   const Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, alpha, 0, 0, alpha },
      { 1.0, 0, end, end, end }
   };
   Ector_Renderer *shape, *fill = NULL;

   shape = _shape_new(sc, alpha);
   efl_gfx_path_append_rect(shape, x, y, w, h, 0, 0);
   if (gradient)
     {
        fill = ector_surface_renderer_factory_new(sc->surface,
                                                  ECTOR_RENDERER_GRADIENT_LINEAR_MIXIN);
        efl_gfx_gradient_stop_set(fill, EINA_SLICE_C_ARRAY(stops));
        efl_gfx_gradient_linear_start_set(fill, 0, 0);
        efl_gfx_gradient_linear_end_set(fill, W / 2, H);
        ector_renderer_prepare(fill);
        ector_renderer_shape_fill_set(shape, fill);
     }
   _shape_draw(sc, shape, method, clips, clip_count);

   efl_unref(shape);
   if (fill) efl_unref(fill);
}

// Each channel of @p pixel times @p weight out of 256.
static uint32_t
_scale(uint32_t pixel, int weight)
{
   uint32_t result = 0;
   int shift;

   for (shift = 0; shift < 32; shift += 8)
     {
        result |= ((((pixel >> shift) & 0xff) * weight) >> 8) << shift;
     }
   return result;
}

// What a mask method makes of a mask pixel and what a shape paints over it.
static uint32_t
_mask_combine(Efl_Gfx_Vg_Composite_Method method, uint32_t mask, uint32_t source)
{
   const int mask_alpha = mask >> 24;
   const int alpha = source >> 24;

   switch (method)
     {
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD:
        return source + _scale(mask, 256 - alpha);
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT:
        return _scale(mask, 256 - alpha);
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT:
        return _scale(mask, alpha + 1);
      default:
        return _scale(source, 256 - mask_alpha) + _scale(mask, 256 - alpha);
     }
}

static void
_pixels_check(const uint32_t *got, const uint32_t *expected, const char *what, int method)
{
   int i;

   for (i = 0; i < PIXELS; i++)
     {
        if (got[i] == expected[i]) continue;
        ck_abort_msg("%s, method %d, pixel %d,%d: %08x instead of %08x",
                     what, method, i % W, i / W, got[i], expected[i]);
     }
}

EFL_START_TEST(ector_software_matte_opaque_destination_stays_opaque)
{
   const int mask_alphas[] = { 0, 1, 127, 128, 254, 255 };
   static Mask_Scene sc;
   static uint32_t expected[PIXELS];
   unsigned int m, a;
   int gradient;

   _scene_new(&sc);
   _fill(expected, 0xffffffff);
   for (m = 0; m < EINA_C_ARRAY_LENGTH(_matte_methods); m++)
     {
        for (a = 0; a < EINA_C_ARRAY_LENGTH(mask_alphas); a++)
          {
             for (gradient = 0; gradient < 2; gradient++)
               {
                  _fill(sc.pixels, 0xffffffff);
                  _fill(sc.mask, (uint32_t)mask_alphas[a] * 0x01010101);
                  _rect_draw(&sc, 4.5, 4.5, 48, 48, 255, gradient, _matte_methods[m],
                             &_everything, 1);
                  // the color changes, the alpha stays
                  if (gradient)
                    {
                       int i;

                       for (i = 0; i < PIXELS; i++)
                         {
                            if ((sc.pixels[i] >> 24) == 0xff) continue;
                            ck_abort_msg("gradient, method %d, pixel %d,%d: %08x is not opaque",
                                         _matte_methods[m], i % W, i / W, sc.pixels[i]);
                         }
                    }
                  else
                    _pixels_check(sc.pixels, expected, "solid", _matte_methods[m]);
               }
          }
     }
   _scene_free(&sc);
}
EFL_END_TEST

EFL_START_TEST(ector_software_mask_keeps_opaque_values)
{
   const int alphas[] = { 1, 128, 254, 255 };
   static Mask_Scene sc;
   static uint32_t expected[PIXELS];
   unsigned int m, a, k;

   _scene_new(&sc);
   for (m = 0; m < EINA_C_ARRAY_LENGTH(_mask_methods); m++)
     {
        for (a = 0; a < EINA_C_ARRAY_LENGTH(alphas); a++)
          {
             for (k = 0; k < 2; k++)
               {
                  const uint32_t mask = k ? 0xffffffff : 0;
                  const uint32_t source = (uint32_t)alphas[a] * 0x01010101;

                  _fill(sc.mask, mask);
                  _rect_draw(&sc, 0, 0, W, H, alphas[a], EINA_FALSE, _mask_methods[m],
                             &_everything, 1);
                  _fill(expected, _mask_combine(_mask_methods[m], mask, source));
                  _pixels_check(sc.mask, expected, k ? "opaque mask" : "empty mask",
                                _mask_methods[m]);
               }
          }
     }
   _scene_free(&sc);
}
EFL_END_TEST

// An image of premultiplied white, half transparent in places, over an opaque
// destination, and then at full opacity over nothing.
EFL_START_TEST(ector_software_image_stays_opaque)
{
   static Mask_Scene sc;
   static uint32_t image[PIXELS], original[PIXELS], opaque[PIXELS];
   Ector_Renderer *renderer;
   Ector_Buffer *buffer;
   int i;

   _scene_new(&sc);
   _fill(opaque, 0xffffffff);
   buffer = efl_add_ref(ECTOR_SOFTWARE_BUFFER_CLASS, NULL);
   ck_assert(ector_buffer_pixels_set(buffer, image, W, H, 0,
                                     EFL_GFX_COLORSPACE_ARGB8888, EINA_TRUE));

   renderer = ector_surface_renderer_factory_new(sc.surface, ECTOR_RENDERER_IMAGE_MIXIN);
   ector_renderer_image_buffer_set(renderer, buffer);
   ector_renderer_color_set(renderer, 255, 255, 255, 255);
   ector_renderer_visibility_set(renderer, EINA_TRUE);
   ck_assert(ector_renderer_prepare(renderer));
   for (i = 0; i < PIXELS; i++)
     {
        image[i] = (uint32_t)(i % 256) * 0x01010101;
     }
   memcpy(original, image, sizeof(image));

   _fill(sc.pixels, 0xffffffff);
   ck_assert(ector_renderer_draw(renderer, EFL_GFX_RENDER_OP_BLEND, NULL, 0xffffffff));
   _pixels_check(sc.pixels, opaque, "renderer", 0);
   ck_assert(ector_surface_draw_image(sc.surface, buffer, 0, 0, 128));
   _pixels_check(sc.pixels, opaque, "draw_image", 0);
   _pixels_check(image, original, "the image drawn", 0);

   _fill(sc.pixels, 0);
   ck_assert(ector_renderer_draw(renderer, EFL_GFX_RENDER_OP_BLEND, NULL, 0xffffffff));
   _pixels_check(sc.pixels, original, "renderer over nothing", 0);
   _fill(sc.pixels, 0);
   ck_assert(ector_surface_draw_image(sc.surface, buffer, 0, 0, 255));
   _pixels_check(sc.pixels, original, "draw_image over nothing", 0);

   efl_unref(renderer);
   efl_unref(buffer);
   _scene_free(&sc);
}
EFL_END_TEST

// A vector tree drawn straight on the canvas needs its images to stay inside
// the rectangles given, and to take the color which fades the object.
EFL_START_TEST(ector_software_image_follows_clips_and_color)
{
   static const Eina_Rectangle clips[] = {
      { 4, 4, 8, 8 }, { 32, 16, 16, 8 }
   };
   static Mask_Scene sc;
   static uint32_t image[PIXELS], expected[PIXELS];
   Ector_Renderer *renderer;
   Ector_Buffer *buffer;
   Eina_Array *array;
   unsigned int c;
   int i;

   _scene_new(&sc);
   buffer = efl_add_ref(ECTOR_SOFTWARE_BUFFER_CLASS, NULL);
   ck_assert(ector_buffer_pixels_set(buffer, image, W, H, 0,
                                     EFL_GFX_COLORSPACE_ARGB8888, EINA_TRUE));
   renderer = ector_surface_renderer_factory_new(sc.surface, ECTOR_RENDERER_IMAGE_MIXIN);
   ector_renderer_image_buffer_set(renderer, buffer);
   ector_renderer_color_set(renderer, 255, 255, 255, 255);
   ector_renderer_visibility_set(renderer, EINA_TRUE);
   ck_assert(ector_renderer_prepare(renderer));
   _fill(image, 0xffffffff);

   _fill(sc.pixels, 0);
   _fill(expected, 0);
   array = eina_array_new(4);
   for (c = 0; c < EINA_C_ARRAY_LENGTH(clips); c++)
     {
        eina_array_push(array, &clips[c]);
        for (i = 0; i < PIXELS; i++)
          {
             if (eina_rectangle_coords_inside(&clips[c], i % W, i / W))
               expected[i] = 0x80808080;
          }
     }
   ck_assert(ector_renderer_draw(renderer, EFL_GFX_RENDER_OP_BLEND, array, 0x80808080));
   _pixels_check(sc.pixels, expected, "clipped and faded image", 0);
   eina_array_free(array);

   efl_unref(renderer);
   efl_unref(buffer);
   _scene_free(&sc);
}
EFL_END_TEST

// A mask may itself be masked, its shapes are then combined into its buffer.
// A gradient shape has to combine what it paints.
EFL_START_TEST(ector_software_mask_of_gradient_shape)
{
   static Mask_Scene sc;
   static uint32_t source[PIXELS], expected[PIXELS];
   unsigned int m;
   int i;

   _scene_new(&sc);
   _fill(sc.pixels, 0);
   _rect_draw(&sc, 4, 4, 48, 48, 160, EINA_TRUE, EFL_GFX_VG_COMPOSITE_METHOD_NONE,
              &_everything, 1);
   memcpy(source, sc.pixels, sizeof(source));

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_mask_methods); m++)
     {
        const Eina_Bool intersect =
          _mask_methods[m] == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT;

        for (i = 0; i < PIXELS; i++)
          {
             const Eina_Bool inside = ((i % W) >= 4) && ((i % W) < 52) &&
                                      ((i / W) >= 4) && ((i / W) < 52);

             sc.mask[i] = (uint32_t)(i % 256) * 0x01010101;
             expected[i] = (inside || intersect) ?
               _mask_combine(_mask_methods[m], sc.mask[i], source[i]) : sc.mask[i];
          }
        _rect_draw(&sc, 4, 4, 48, 48, 160, EINA_TRUE, _mask_methods[m], &_everything, 1);
        _pixels_check(sc.mask, expected, "gradient", _mask_methods[m]);
     }
   _scene_free(&sc);
}
EFL_END_TEST

// A masked gradient shape paints what it paints unmasked, edges included,
// scaled by the mask.
static void
_matte_gradient_check(uint32_t mul_col)
{
   static Mask_Scene sc;
   static uint32_t source[PIXELS], expected[PIXELS];
   unsigned int m;
   int i;

   _scene_new(&sc);
   sc.mul_col = mul_col;
   _fill(sc.pixels, 0);
   _rect_draw(&sc, 4.5, 4.25, 47.25, 48, 255, EINA_TRUE, EFL_GFX_VG_COMPOSITE_METHOD_NONE,
              &_everything, 1);
   memcpy(source, sc.pixels, sizeof(source));

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_matte_methods); m++)
     {
        const Eina_Bool inverse =
          _matte_methods[m] == EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE;

        for (i = 0; i < PIXELS; i++)
          {
             const int mask = i % 256;

             sc.mask[i] = (uint32_t)mask * 0x01010101;
             // an empty mask hides nothing of an inverse matte
             if (inverse)
               expected[i] = _scale(source[i], mask ? 255 - mask : 256);
             else
               expected[i] = _scale(source[i], mask);
          }
        _fill(sc.pixels, 0);
        _rect_draw(&sc, 4.5, 4.25, 47.25, 48, 255, EINA_TRUE, _matte_methods[m],
                   &_everything, 1);
        _pixels_check(sc.pixels, expected, "gradient", _matte_methods[m]);
     }
   _scene_free(&sc);
}

EFL_START_TEST(ector_software_matte_gradient_edges)
{
   _matte_gradient_check(0xffffffff);
}
EFL_END_TEST

EFL_START_TEST(ector_software_matte_gradient_color_multiplier)
{
   _matte_gradient_check(0xff804020);
}
EFL_END_TEST

// Nothing of the mask is left where the shape paints nothing.
EFL_START_TEST(ector_software_mask_intersect_nothing_painted)
{
   static Mask_Scene sc;
   static uint32_t expected[PIXELS];
   Ector_Renderer *shape;
   int gradient;

   _scene_new(&sc);
   for (gradient = 0; gradient < 2; gradient++)
     {
        _fill(sc.mask, 0xffffffff);
        _rect_draw(&sc, W + 16, 8, 16, 16, 255, gradient,
                   EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT, &_everything, 1);
        _pixels_check(sc.mask, expected, "outside of the buffer", gradient);
     }

   _fill(sc.mask, 0xffffffff);
   shape = _shape_new(&sc, 255);
   _shape_draw(&sc, shape, EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT, &_everything, 1);
   _pixels_check(sc.mask, expected, "empty path", 0);
   efl_unref(shape);

   _fill(sc.mask, 0xffffffff);
   shape = _shape_new(&sc, 0);
   efl_gfx_path_append_rect(shape, 8, 8, 16, 16, 0, 0);
   _shape_draw(&sc, shape, EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT, &_everything, 1);
   _pixels_check(sc.mask, expected, "transparent shape", 0);
   efl_unref(shape);

   _scene_free(&sc);
}
EFL_END_TEST

// The mask is intersected with the shape once, fill and stroke together, not
// with one after the other.
EFL_START_TEST(ector_software_mask_intersect_fill_and_stroke)
{
   static Mask_Scene sc;
   static uint32_t painted[PIXELS], expected[PIXELS];
   Ector_Renderer *shape;
   int i;

   _scene_new(&sc);
   shape = _shape_new(&sc, 160);
   efl_gfx_path_append_rect(shape, 16, 16, 32, 32, 0, 0);
   efl_gfx_shape_stroke_width_set(shape, 8);
   efl_gfx_shape_stroke_scale_set(shape, 1);
   efl_gfx_shape_stroke_color_set(shape, 100, 100, 100, 100);

   _fill(sc.pixels, 0);
   _shape_draw(&sc, shape, EFL_GFX_VG_COMPOSITE_METHOD_NONE, &_everything, 1);
   memcpy(painted, sc.pixels, sizeof(painted));
   // fill alone, stroke alone and both
   ck_assert_uint_eq(painted[(32 * W) + 32] >> 24, 160);
   ck_assert_uint_eq(painted[(32 * W) + 13] >> 24, 100);
   ck_assert_uint_gt(painted[(32 * W) + 18] >> 24, 160);

   _fill(sc.mask, 0xffffffff);
   for (i = 0; i < PIXELS; i++)
     {
        expected[i] = _mask_combine(EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT,
                                    0xffffffff, painted[i]);
     }
   _shape_draw(&sc, shape, EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT, &_everything, 1);
   _pixels_check(sc.mask, expected, "fill and stroke",
                 EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT);

   efl_unref(shape);
   _scene_free(&sc);
}
EFL_END_TEST

static Eina_Bool
_rects_contain(const Eina_Rectangle *rects, unsigned int count, int x, int y)
{
   unsigned int i;

   for (i = 0; i < count; i++)
     {
        if (eina_rectangle_coords_inside(&rects[i], x, y)) return EINA_TRUE;
     }
   return EINA_FALSE;
}

static void
_pixels_near_check(const uint32_t *got, const uint32_t *expected, const char *what, int method)
{
   int i, shift;

   for (i = 0; i < PIXELS; i++)
     {
        for (shift = 0; shift < 32; shift += 8)
          {
             const int diff = (int)((got[i] >> shift) & 0xff) -
                              (int)((expected[i] >> shift) & 0xff);

             if (abs(diff) <= 1) continue;
             ck_abort_msg("%s, method %d, pixel %d,%d: %08x instead of %08x",
                          what, method, i % W, i / W, got[i], expected[i]);
          }
     }
}

// Clipped by several rectangles at once, a method has to leave the mask as a
// single draw would, restricted to what the rectangles cover.
static void
_mask_clipped_check(Efl_Gfx_Vg_Composite_Method method, const Eina_Rectangle *clips,
                    unsigned int clip_count)
{
   const Eina_Bool intersect = method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT;
   static Mask_Scene sc;
   static uint32_t expected[PIXELS];
   int gradient, i;

   _scene_new(&sc);
   for (gradient = 0; gradient < 2; gradient++)
     {
        _fill(sc.mask, 0x80808080);
        _rect_draw(&sc, 4.5, 4.5, 56, 48, 160, gradient, method, &_everything, 1);
        for (i = 0; i < PIXELS; i++)
          {
             // Intersecting keeps nothing where the shape is clipped away.
             if (_rects_contain(clips, clip_count, i % W, i / W))
               expected[i] = sc.mask[i];
             else
               expected[i] = intersect ? 0 : 0x80808080;
          }

        _fill(sc.mask, 0x80808080);
        _rect_draw(&sc, 4.5, 4.5, 56, 48, 160, gradient, method, clips, clip_count);
        // a gradient steps along its spans, so where clipping makes one start
        // moves its rounding
        if (gradient)
          _pixels_near_check(sc.mask, expected, "gradient", method);
        else
          _pixels_check(sc.mask, expected, "solid", method);
     }
   _scene_free(&sc);
}

EFL_START_TEST(ector_software_mask_clipped_by_several_rects)
{
   // side by side, one above the other, out of order, one missing the shape
   static const Eina_Rectangle apart[] = {
      { 36, 8, 20, 24 }, { 8, 8, 20, 24 }, { 8, 40, 48, 8 }, { 0, 60, 4, 4 }
   };
   // over each other in part, nested, and touching
   static const Eina_Rectangle overlapping[] = {
      { 24, 2, 30, 30 }, { 2, 8, 30, 40 }, { 8, 12, 8, 8 }, { 54, 2, 8, 30 }
   };
   unsigned int m;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_mask_methods); m++)
     {
        _mask_clipped_check(_mask_methods[m], apart, EINA_C_ARRAY_LENGTH(apart));
     }
   // the other methods apply a shape once per rectangle, as blending does
   _mask_clipped_check(EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT,
                       overlapping, EINA_C_ARRAY_LENGTH(overlapping));
}
EFL_END_TEST

EFL_START_TEST(ector_software_gradient_empty_stops)
{
   const Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, 255, 0, 0, 255 },
      { 1.0, 0, 0, 255, 255 }
   };
   Ector_Surface *surface;
   Ector_Renderer *gradient;
   Eina_Slice got;

   surface = efl_add_ref(ECTOR_SOFTWARE_SURFACE_CLASS, NULL);
   gradient = ector_surface_renderer_factory_new(surface, ECTOR_RENDERER_GRADIENT_LINEAR_MIXIN);

   efl_gfx_gradient_stop_set(gradient, (Eina_Slice){ 0 });
   got = efl_gfx_gradient_stop_get(gradient);
   ck_assert_ptr_null(got.mem);
   ck_assert_uint_eq(got.len, 0);

   efl_gfx_gradient_stop_set(gradient, EINA_SLICE_C_ARRAY(stops));
   efl_gfx_gradient_stop_set(gradient, (Eina_Slice){ 0 });
   got = efl_gfx_gradient_stop_get(gradient);
   ck_assert_ptr_null(got.mem);
   ck_assert_uint_eq(got.len, 0);

   efl_unref(gradient);
   efl_unref(surface);
}
EFL_END_TEST

// A span wider than the buffer a gradient is fetched into is fetched in pieces,
// each of which has to take up where the last one stopped.
EFL_START_TEST(ector_software_gradient_wide_span)
{
   enum { WIDE = 5000, HIGH = 2 };
   static const Eina_Rectangle whole = { 0, 0, WIDE, HIGH };
   static const Eina_Rectangle pieces[] = {
      { 0, 0, 2000, HIGH }, { 2000, 0, 2000, HIGH }, { 4000, 0, 1000, HIGH }
   };
   const Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, 255, 0, 0, 255 },
      { 1.0, 0, 255, 255, 255 }
   };
   static uint32_t pixels[WIDE * HIGH], expected[WIDE * HIGH];
   Ector_Renderer *shape, *fill;
   Ector_Surface *surface;
   Eina_Array *clips;
   unsigned int i;
   int x, shift;

   surface = efl_add_ref(ECTOR_SOFTWARE_SURFACE_CLASS, NULL);
   ck_assert(ector_buffer_pixels_set(surface, pixels, WIDE, HIGH, 0,
                                     EFL_GFX_COLORSPACE_ARGB8888, EINA_TRUE));
   fill = ector_surface_renderer_factory_new(surface, ECTOR_RENDERER_GRADIENT_LINEAR_MIXIN);
   efl_gfx_gradient_stop_set(fill, EINA_SLICE_C_ARRAY(stops));
   efl_gfx_gradient_linear_start_set(fill, 0, 0);
   efl_gfx_gradient_linear_end_set(fill, WIDE, 0);
   ector_renderer_prepare(fill);
   shape = ector_surface_renderer_factory_new(surface, ECTOR_RENDERER_SHAPE_MIXIN);
   efl_gfx_path_append_rect(shape, 0, 0, WIDE, HIGH, 0, 0);
   ector_renderer_shape_fill_set(shape, fill);
   ector_renderer_visibility_set(shape, EINA_TRUE);
   ector_renderer_prepare(shape);

   clips = eina_array_new(4);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(pieces); i++)
     {
        eina_array_push(clips, &pieces[i]);
     }
   ck_assert(ector_renderer_draw(shape, EFL_GFX_RENDER_OP_BLEND, clips, 0xffffffff));
   memcpy(expected, pixels, sizeof(pixels));

   memset(pixels, 0, sizeof(pixels));
   eina_array_clean(clips);
   eina_array_push(clips, &whole);
   ck_assert(ector_renderer_draw(shape, EFL_GFX_RENDER_OP_BLEND, clips, 0xffffffff));
   for (x = 0; x < (WIDE * HIGH); x++)
     {
        for (shift = 0; shift < 32; shift += 8)
          {
             const int diff = (int)((pixels[x] >> shift) & 0xff) -
                              (int)((expected[x] >> shift) & 0xff);

             if (abs(diff) <= 1) continue;
             ck_abort_msg("pixel %d,%d: %08x instead of %08x",
                          x % WIDE, x / WIDE, pixels[x], expected[x]);
          }
     }

   eina_array_free(clips);
   efl_unref(shape);
   efl_unref(fill);
   efl_unref(surface);
}
EFL_END_TEST

void
ector_test_software_mask(TCase *tc)
{
   tcase_add_test(tc, ector_software_matte_opaque_destination_stays_opaque);
   tcase_add_test(tc, ector_software_mask_keeps_opaque_values);
   tcase_add_test(tc, ector_software_image_stays_opaque);
   tcase_add_test(tc, ector_software_image_follows_clips_and_color);
   tcase_add_test(tc, ector_software_mask_of_gradient_shape);
   tcase_add_test(tc, ector_software_matte_gradient_edges);
   tcase_add_test(tc, ector_software_matte_gradient_color_multiplier);
   tcase_add_test(tc, ector_software_mask_intersect_nothing_painted);
   tcase_add_test(tc, ector_software_mask_intersect_fill_and_stroke);
   tcase_add_test(tc, ector_software_mask_clipped_by_several_rects);
   tcase_add_test(tc, ector_software_gradient_empty_stops);
   tcase_add_test(tc, ector_software_gradient_wide_span);
}
