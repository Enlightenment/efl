// Vector object rendering tests.
//
// These run on every engine that can be brought up, because the interesting
// failures have been engine-specific: the GL engine rasterises vector shapes
// through a span-buffer path that the software engine does not use, so a bug
// in it is invisible to a buffer-engine test.  Engines that cannot be created
// here (no display, not built) are skipped rather than failed.

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#define EFL_BETA_API_SUPPORT 1
#define EFL_EO_API_SUPPORT 1

#include <math.h>
#include <stdio.h>
#include <string.h>
#ifndef _WIN32
# include <sys/mman.h>
# include <unistd.h>
#endif

#include <Evas.h>
#include <Ecore.h>
#include <Ecore_Evas.h>

#include "evas_suite.h"
// To queue commands on the render thread, and watch the renderer of a node.
#include "../../lib/evas/include/evas_common_private.h"
#include "../../lib/evas/include/evas_private.h"
#include "../../lib/evas/canvas/evas_vg_private.h"

#define WIN_W 256
#define WIN_H 256

// Engines to attempt.  "buffer" is always available and headless; the rest
// are tried and skipped when they cannot be created.
static const char *_engines[] = { "buffer", "opengl_x11", NULL };

static Eo *
_vg_object_add(Evas *e, int x, int y, int w, int h, int alpha)
{
   Eo *vg, *shape, *root;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(w, h));
   efl_gfx_entity_position_set(vg, EINA_POSITION2D(x, y));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);

   if (alpha < 255)
     {
        // A container whose colour has alpha below 255 asks for group
        // opacity, which is a different rendering path from a shape that is
        // merely translucent.
        root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
        efl_gfx_color_set(root, alpha, alpha, alpha, alpha);
        shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
     }
   else
     {
        shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
        root = shape;
     }

   // Opaque white, so that whatever alpha survives to the framebuffer is
   // readable straight off one channel.
   efl_gfx_path_append_rect(shape, 0, 0, w, h, 0, 0);
   efl_gfx_color_set(shape, 255, 255, 255, 255);

   efl_canvas_vg_object_root_node_set(vg, root);
   return vg;
}

// Render the scene @p build makes and return the pixel at (@p px, @p py),
// or EINA_FALSE when this engine is unavailable.
static Eina_Bool
_scene_sample(const char *engine, void (*build)(Evas *e),
              int frames, int px, int py, unsigned int *out)
{
   Ecore_Evas *ee;
   Evas *e;
   Evas_Object *snap, *bg;
   unsigned int *pixels;
   int i, sw = 0;

   ee = ecore_evas_new(engine, 0, 0, WIN_W, WIN_H, NULL);
   if (!ee)
     {
        printf("Skipping: cannot create ecore_evas for '%s'\n", engine);
        return EINA_FALSE;
     }
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   e = ecore_evas_get(ee);

   // Opaque black behind, so a sampled pixel reports coverage directly.
   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, WIN_W, WIN_H);
   evas_object_show(bg);

   build(e);

   // Several frames: the first one populates caches, and failures in the
   // vector paths have tended to need a second pass to show up.
   for (i = 0; i < frames; i++)
     {
        ecore_evas_manual_render(ee);
     }

   // A snapshot reads back uniformly whether the engine renders to memory
   // or to a window.
   snap = evas_object_image_filled_add(e);
   evas_object_image_snapshot_set(snap, EINA_TRUE);
   evas_object_geometry_set(snap, 0, 0, WIN_W, WIN_H);
   evas_object_show(snap);
   ecore_evas_manual_render(ee);

   evas_object_image_size_get(snap, &sw, NULL);
   pixels = evas_object_image_data_get(snap, EINA_FALSE);
   if (pixels && (sw > 0)) *out = pixels[(py * sw) + px];
   else                  *out = 0;
   if (pixels) evas_object_image_data_set(snap, pixels);

   ecore_evas_free(ee);
   return (pixels != NULL) && (sw > 0);
}

// A narrow object followed by a much wider one, the wider one asking for
// group opacity.
//
// Both halves matter.  Every vector object on a canvas shares one ector
// surface, so the narrow object is what fixes that surface's stride, and the
// wide one then renders through it.  The group-opacity path additionally
// swaps the surface's pixel buffer out and back while it renders, which is
// what turned a mis-sized buffer into a use-after-free on the GL engine.
static void
_build_narrow_then_wide(Evas *e)
{
   _vg_object_add(e, 0, 0, 16, 16, 255);
   _vg_object_add(e, 32, 32, 192, 192, 128);
}

EFL_START_TEST(evas_vg_mixed_sizes_group_opacity)
{
   const char **eng;

   for (eng = _engines; *eng; eng++)
     {
        unsigned int px = 0;

        if (!_scene_sample(*eng, _build_narrow_then_wide, 4, 128, 128, &px))
          continue;

        // Surviving this far is most of the point: before the buffer was
        // sized and owned correctly, the GL engine wrote about a megabyte
        // past a 57 KB allocation here and then crashed on a later frame.
        printf("engine %s: centre pixel %08x\n", *eng, px);
     }
}
EFL_END_TEST

// Group opacity has to reach the framebuffer.
//
// An opaque white shape inside a container with alpha 128, over black, must
// land near 128 on every channel.  The GL engine used to composite the group
// into a buffer it never read back, so the group arrived fully opaque while
// the software engine had it right - a visible difference between engines
// for the same scene.
EFL_START_TEST(evas_vg_container_alpha_is_applied)
{
   const char **eng;

   for (eng = _engines; *eng; eng++)
     {
        unsigned int px = 0;
        int r;

        if (!_scene_sample(*eng, _build_narrow_then_wide, 4, 128, 128, &px))
          continue;

        r = (px >> 16) & 0xff;
        // Wide tolerance: this is checking that the alpha was applied at
        // all, not the exact rounding of the blend.
        ck_assert_msg((r > 100) && (r < 160),
                      "engine %s: group alpha 128 over black should give a "
                      "channel near 128, got %d (pixel %08x)",
                      *eng, r, px);
     }
}
EFL_END_TEST

// A surface cache too small for even one vector surface must still hand back
// something usable.  The budget is advisory - the entry just stored is at the
// head of the LRU and, when nothing else is cached, is also its tail, so a
// trim that walks from the tail can otherwise free the surface the caller is
// about to draw with.  That is invisible at any sane budget, which is why it
// is provoked here rather than left to chance.
EFL_START_TEST(evas_vg_tiny_surface_cache)
{
   const char **eng;
   char prev[64] = "";
   const char *old_env = getenv("EVAS_SURFACE_CACHE_SIZE");

   if (old_env) snprintf(prev, sizeof(prev), "%s", old_env);
   setenv("EVAS_SURFACE_CACHE_SIZE", "16", 1);   // 16 KB: smaller than one surface

   for (eng = _engines; *eng; eng++)
     {
        unsigned int px = 0;
        _scene_sample(*eng, _build_narrow_then_wide, 4, 128, 128, &px);
     }

   if (prev[0]) setenv("EVAS_SURFACE_CACHE_SIZE", prev, 1);
   else         unsetenv("EVAS_SURFACE_CACHE_SIZE");
}
EFL_END_TEST

// A radial gradient whose focal point lies outside its circle, with the
// default pad spread, filling the whole canvas.
//
// Outside the cone from the focal point to the circle no gradient position
// exists, so the software rasterizer takes the square root of a negative
// number there.  Every path maps that NaN to the first stop, except the SSE3
// pad clamp, which used to let it through as a colour table index of INT_MIN.
// Float drift does the same for an ordinary radial near its centre, which is
// how an application with a focal point inside the circle crashed with it.
static void
_build_radial_focal_outside(Evas *e)
{
   static const Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, 255, 0, 0, 255 },
      { 1.0, 0, 0, 255, 255 },
   };
   Eo *vg, *shape, *grad;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);

   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
   efl_gfx_path_append_rect(shape, 0, 0, WIN_W, WIN_H, 0, 0);

   grad = efl_add(EFL_CANVAS_VG_GRADIENT_RADIAL_CLASS, vg);
   efl_gfx_gradient_radial_center_set(grad, 128, 128);
   efl_gfx_gradient_radial_radius_set(grad, 32);
   efl_gfx_gradient_radial_focal_set(grad, 8, 8);
   efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(stops));
   efl_canvas_vg_shape_fill_set(shape, grad);

   efl_canvas_vg_object_root_node_set(vg, shape);
}

EFL_START_TEST(evas_vg_radial_without_solution_pads_to_first_stop)
{
   unsigned int px = 0;

   // (250, 8) is seen from the focal point 45 degrees off the line to the
   // centre, well outside the 11 degree cone the circle subtends.
   if (!_scene_sample("buffer", _build_radial_focal_outside, 2, 250, 8, &px))
     return;

   ck_assert_msg((((px >> 16) & 0xff) > 200) && ((px & 0xff) < 50),
                 "no gradient solution should pad to the first stop (red), "
                 "got %08x", px);
}
EFL_END_TEST

static void
_solid_stops_set(Eo *grad, int r, int g, int b)
{
   const Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, r, g, b, 255 },
      { 1.0, r, g, b, 255 },
   };

   efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(stops));
}

// A shape blended over an opaque one leaves it opaque, at its edges and
// where it is fully transparent too.
EFL_START_TEST(evas_vg_shape_over_opaque_stays_opaque)
{
   Ecore_Evas *ee;
   const unsigned int *pixels;
   Eo *vg, *root, *back, *circle, *disc, *fade, *solid_grad, *fade_grad;
   Eo *over, *over_grad;
   const Efl_Gfx_Gradient_Stop fade_stops[] = {
      { 0.0, 0, 0, 0, 0 },
      { 1.0, 255, 255, 255, 255 },
   };
   // What the SVG loader makes of a white stop of opacity 0.2 in a fill of
   // opacity 0.608: rounding leaves the color above its alpha.
   const Efl_Gfx_Gradient_Stop over_stops[] = {
      { 0.0, 31, 31, 31, 30 },
      { 1.0, 31, 31, 31, 30 },
   };
   int i;

   ee = ecore_evas_buffer_new(64, 64);
   ck_assert_ptr_nonnull(ee);
   ecore_evas_alpha_set(ee, EINA_TRUE);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(64, 64));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   back = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   efl_gfx_path_append_rect(back, 0, 0, 64, 64, 0, 0);
   efl_gfx_color_set(back, 255, 255, 255, 255);
   circle = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   efl_gfx_path_append_circle(circle, 32, 32, 24);
   efl_gfx_color_set(circle, 255, 255, 255, 255);
   // Opaque and transparent gradients are blended by other functions.
   solid_grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   _solid_stops_set(solid_grad, 255, 255, 255);
   efl_gfx_gradient_linear_end_set(solid_grad, 64, 0);
   disc = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   efl_gfx_path_append_circle(disc, 32, 32, 12);
   efl_canvas_vg_shape_fill_set(disc, solid_grad);
   fade_grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   efl_gfx_gradient_stop_set(fade_grad, EINA_SLICE_C_ARRAY(fade_stops));
   efl_gfx_gradient_linear_start_set(fade_grad, 8, 0);
   efl_gfx_gradient_linear_end_set(fade_grad, 56, 0);
   fade = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   // Between pixels, so that its edges multiply the gradient by a coverage.
   efl_gfx_path_append_rect(fade, 4.5, 4.5, 48, 12, 0, 0);
   efl_canvas_vg_shape_fill_set(fade, fade_grad);
   over_grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   efl_gfx_gradient_stop_set(over_grad, EINA_SLICE_C_ARRAY(over_stops));
   efl_gfx_gradient_linear_end_set(over_grad, 64, 0);
   over = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   efl_gfx_path_append_rect(over, 0, 48, 64, 16, 0, 0);
   efl_canvas_vg_shape_fill_set(over, over_grad);
   efl_canvas_vg_object_root_node_set(vg, root);

   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   for (i = 0; i < 64 * 64; i++) ck_assert_uint_eq(pixels[i], 0xffffffff);

   ecore_evas_free(ee);
}
EFL_END_TEST

static void
_square_path_reset(Eo *shape)
{
   efl_gfx_path_reset(shape);
   efl_gfx_path_append_rect(shape, 0, 0, 128, 128, 0, 0);
   efl_gfx_path_commit(shape);
}

// Colors given to a gradient while its shape is hidden must not be the ones
// drawn once it is shown with other colors.  This caught a color table built on
// a worker thread, only in some runs, hence the many tries.
EFL_START_TEST(evas_vg_gradient_changed_while_hidden_is_not_stale)
{
   static const unsigned int colors[] = {
      0xffff0000, 0xff00ff00, 0xff0000ff, 0xffffff00
   };
   Ecore_Evas *ee;
   const unsigned int *pixels;
   Eo *bg, *vg, *shape, *grad;
   double end;
   int i, frame;

   ee = ecore_evas_buffer_new(128, 128);
   ck_assert_ptr_nonnull(ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   bg = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(128, 128));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
   grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, vg);
   efl_gfx_gradient_linear_end_set(grad, 128, 0);
   _solid_stops_set(grad, 255, 0, 0);
   efl_canvas_vg_shape_fill_set(shape, grad);
   efl_canvas_vg_object_root_node_set(vg, shape);

   end = ecore_time_get() + 1.0;
   for (i = 0; (i < 1000) && (ecore_time_get() < end); i++)
     {
        unsigned int color = colors[i % EINA_C_ARRAY_LENGTH(colors)];

        efl_gfx_entity_visible_set(shape, EINA_FALSE);
        for (frame = 0; frame < 5; frame++)
          {
             _solid_stops_set(grad, 40 * frame, 40, 40);
             _square_path_reset(shape);
             ecore_evas_manual_render(ee);
          }

        efl_gfx_entity_visible_set(shape, EINA_TRUE);
        _solid_stops_set(grad, (color >> 16) & 0xff, (color >> 8) & 0xff,
                         color & 0xff);
        _square_path_reset(shape);
        ecore_evas_manual_render(ee);

        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_msg(pixels[(64 * 128) + 64] == color,
                      "try %d: drew %08x, the stops are %08x",
                      i, pixels[(64 * 128) + 64], color);
     }

   ecore_evas_free(ee);
}
EFL_END_TEST

// An SVG can have a gradient without any stop, which paints nothing.
EFL_START_TEST(evas_vg_gradient_without_stops_draws_nothing)
{
   Ecore_Evas *ee;
   const unsigned int *pixels;
   Eo *bg, *vg, *root, *shape[2], *grad[2];
   int i, frame;

   ee = ecore_evas_buffer_new(128, 128);
   ck_assert_ptr_nonnull(ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   bg = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_color_set(bg, 0, 0, 255, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(128, 128));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   grad[0] = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   grad[1] = efl_add(EFL_CANVAS_VG_GRADIENT_RADIAL_CLASS, root);
   efl_gfx_gradient_radial_radius_set(grad[1], 64);
   for (i = 0; i < 2; i++)
     {
        shape[i] = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
        efl_gfx_path_append_rect(shape[i], 64 * i, 0, 64, 128, 0, 0);
        efl_canvas_vg_shape_fill_set(shape[i], grad[i]);
     }
   efl_canvas_vg_object_root_node_set(vg, root);

   // The second frame prepares the gradients again.
   for (frame = 0; frame < 2; frame++)
     {
        efl_gfx_gradient_linear_end_set(grad[0], 64 + frame, 0);
        efl_gfx_gradient_radial_center_set(grad[1], 96, 64 + frame);
        for (i = 0; i < 2; i++)
          {
             efl_gfx_path_reset(shape[i]);
             efl_gfx_path_append_rect(shape[i], 64 * i, 0, 64, 128, 0, 0);
          }
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_uint_eq(pixels[(64 * 128) + 32], 0xff0000ff);
        ck_assert_uint_eq(pixels[(64 * 128) + 96], 0xff0000ff);
     }

   ecore_evas_free(ee);
}
EFL_END_TEST

/* The stroke dash is one slice, its len in bytes; most of these tests think
 * in a pointer and a count. */
static void
_dash_set(Eo *shape, const Efl_Gfx_Dash *dash, unsigned int count)
{
   efl_gfx_shape_stroke_dash_set(shape,
                                 EINA_SLICE_N(dash, count));
}

static void
_dash_get(Eo *shape, const Efl_Gfx_Dash **dash, unsigned int *count)
{
   Eina_Slice s = efl_gfx_shape_stroke_dash_get(shape);

   *dash = s.mem;
   *count = EINA_SLICE_COUNT(s, Efl_Gfx_Dash);
}

// The dash array of a shape is owned by the shape that holds it: a copy, an
// interpolation and the renderer a draw creates each hold their own, and all
// of them must be released with their owner.  A leak here only shows under
// valgrind, so the assertions pin the values the API hands back.
static void
_build_dashed_shapes(Evas *e)
{
   static const Efl_Gfx_Dash dash[] = { { 4, 2 }, { 8, 6 } };
   static const Efl_Gfx_Dash other[] = { { 8, 6 }, { 16, 10 } };
   const Efl_Gfx_Dash *got = NULL;
   unsigned int len = 0;
   Eo *vg, *from, *to, *dup, *mid;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);

   from = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
   efl_gfx_path_append_rect(from, 8, 8, 100, 100, 0, 0);
   efl_gfx_shape_stroke_width_set(from, 4);
   efl_gfx_shape_stroke_color_set(from, 255, 255, 255, 255);
   _dash_set(from, dash, EINA_C_ARRAY_LENGTH(dash));
   _dash_set(from, dash, EINA_C_ARRAY_LENGTH(dash));

   to = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
   efl_gfx_path_append_rect(to, 8, 8, 100, 100, 0, 0);
   _dash_set(to, other, EINA_C_ARRAY_LENGTH(other));

   dup = efl_duplicate(from);
   _dash_get(dup, &got, &len);
   ck_assert_uint_eq(len, 2);
   ck_assert(got != dash);
   ck_assert(got[1].gap == 6);

   mid = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
   ck_assert(efl_gfx_path_interpolate(mid, from, to, 0.5));
   _dash_get(mid, &got, &len);
   ck_assert_uint_eq(len, 2);
   ck_assert(got[0].length == 6);
   ck_assert(got[1].gap == 8);

   efl_gfx_path_copy_from(mid, to);
   _dash_get(mid, &got, &len);
   ck_assert(got[1].length == 16);

   _dash_set(dup, NULL, 0);
   _dash_get(dup, &got, &len);
   ck_assert_uint_eq(len, 0);
   ck_assert(!got);

   efl_del(dup);
   efl_del(mid);
   efl_canvas_vg_object_root_node_set(vg, from);
}

EFL_START_TEST(evas_vg_shape_dash_is_released)
{
   unsigned int px = 0;

   // Drawing makes the software renderer take its own copy of the dash.
   _scene_sample("buffer", _build_dashed_shapes, 2, 128, 128, &px);
}
EFL_END_TEST

// A dash length the dasher can not split a curve at exactly.
static void
_build_dashed_curve(Evas *e)
{
   Efl_Gfx_Dash dash = { 4.1234567, 2 };
   Eo *vg, *shape;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);

   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
   efl_gfx_path_append_move_to(shape, 20, 20);
   efl_gfx_path_append_cubic_to(shape, 200, 20, 200, 200, 20, 200);
   efl_gfx_shape_stroke_color_set(shape, 255, 255, 255, 255);
   efl_gfx_shape_stroke_width_set(shape, 8);
   _dash_set(shape, &dash, 1);

   efl_canvas_vg_object_root_node_set(vg, shape);
}

EFL_START_TEST(evas_vg_dashed_curve_is_drawn)
{
   unsigned int px = 0;

   ck_assert(_scene_sample("buffer", _build_dashed_curve, 1, 22, 20, &px));
   ck_assert_msg((px & 0xff) > 200, "the first dash is not drawn: %08x", px);
}
EFL_END_TEST

// A node's transformation moves what it draws, and the surface the shapes
// are rasterized into has to cover the result, not the untransformed path.
static void
_build_transformed_shape(Evas *e, const Eina_Matrix3 *m)
{
   Eo *vg, *shape;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);

   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
   efl_gfx_path_append_rect(shape, 0, 0, 50, 50, 0, 0);
   efl_gfx_color_set(shape, 255, 255, 255, 255);
   if (m) efl_canvas_vg_node_transformation_set(shape, m);

   efl_canvas_vg_object_root_node_set(vg, shape);
}

static void
_build_translated_shape(Evas *e)
{
   Eina_Matrix3 m;

   eina_matrix3_identity(&m);
   eina_matrix3_translate(&m, 100, 100);
   _build_transformed_shape(e, &m);
}

static void
_build_scaled_shape(Evas *e)
{
   Eina_Matrix3 m;

   eina_matrix3_identity(&m);
   eina_matrix3_scale(&m, 2, 2);
   _build_transformed_shape(e, &m);
}

static void
_build_rotated_shape(Evas *e)
{
   Eina_Matrix3 m;

   // A diamond: the square turned by 45 degrees, its corner at (128, 128).
   eina_matrix3_identity(&m);
   eina_matrix3_translate(&m, 128, 128);
   eina_matrix3_rotate(&m, M_PI_4);
   _build_transformed_shape(e, &m);
}

static void
_assert_scene_pixels(void (*build)(Evas *e), int in_x, int in_y,
                     int out_x, int out_y)
{
   unsigned int in = 0, out = 0;

   if (!_scene_sample("buffer", build, 2, in_x, in_y, &in)) return;
   ck_assert(_scene_sample("buffer", build, 2, out_x, out_y, &out));

   ck_assert_msg((in & 0xff) > 200,
                 "(%d, %d) should be drawn, got %08x", in_x, in_y, in);
   ck_assert_msg((out & 0xff) < 50,
                 "(%d, %d) should not be drawn, got %08x", out_x, out_y, out);
}

EFL_START_TEST(evas_vg_translated_shape_is_not_clipped)
{
   // Moved to (100, 100) - (150, 150), away from its untransformed bounds.
   _assert_scene_pixels(_build_translated_shape, 125, 125, 25, 25);
}
EFL_END_TEST

EFL_START_TEST(evas_vg_scaled_shape_is_not_clipped)
{
   // Scaled to (0, 0) - (100, 100): (90, 90) lies beyond the 50 unit square.
   _assert_scene_pixels(_build_scaled_shape, 90, 90, 110, 110);
}
EFL_END_TEST

EFL_START_TEST(evas_vg_rotated_shape_is_not_clipped)
{
   // (128, 175) is inside the diamond and far from the 50 unit square, while
   // (100, 135) is inside the diamond's bounding box but outside the diamond.
   _assert_scene_pixels(_build_rotated_shape, 128, 175, 100, 135);
}
EFL_END_TEST

// What Edje does for an interpolated SVG state: load the file, keep the
// viewbox the loader reports, interpolate a copy of the tree and set it as
// the root node.  The loader already mapped the viewbox to the object size,
// so the result has to look like the plain file.
static void
_build_loaded_svg(Evas *e)
{
   Eo *vg;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   efl_file_simple_load(vg, TESTS_SRC_DIR "/images/vg_quarter_square.svg", NULL);
}

static void
_build_interpolated_svg(Evas *e)
{
   Eo *vg, *src, *dest, *root;
   Eina_Rect viewbox;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);

   efl_file_simple_load(vg, TESTS_SRC_DIR "/images/vg_quarter_square.svg", NULL);
   src = efl_ref(efl_canvas_vg_object_root_node_get(vg));
   viewbox = efl_canvas_vg_object_viewbox_get(vg);
   efl_file_simple_load(vg, TESTS_SRC_DIR "/images/vg_quarter_square.svg", NULL);
   dest = efl_ref(efl_canvas_vg_object_root_node_get(vg));

   root = efl_duplicate(src);
   efl_canvas_vg_object_viewbox_set(vg, viewbox);
   ck_assert(efl_gfx_path_interpolate(root, src, dest, 0));
   efl_canvas_vg_object_root_node_set(vg, root);

   efl_unref(root);
   efl_unref(src);
   efl_unref(dest);
}

EFL_START_TEST(evas_vg_interpolated_svg_matches_loaded_svg)
{
   // The 25 unit square of a 50 unit viewbox covers 128 pixels of 256.
   _assert_scene_pixels(_build_loaded_svg, 120, 120, 136, 136);
   _assert_scene_pixels(_build_interpolated_svg, 120, 120, 136, 136);
}
EFL_END_TEST

EFL_START_TEST(evas_vg_empty_container_bounds_are_empty)
{
   Ecore_Evas *ee;
   Eo *vg, *root;
   Eina_Rect r = EINA_RECT(1234, 1234, 1234, 1234);

   ee = ecore_evas_buffer_new(WIN_W, WIN_H);
   ck_assert(ee);
   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);

   efl_gfx_path_bounds_get(root, &r);
   ck_assert_int_eq(r.x, 0);
   ck_assert_int_eq(r.y, 0);
   ck_assert_int_eq(r.w, 0);
   ck_assert_int_eq(r.h, 0);

   ecore_evas_free(ee);
}
EFL_END_TEST

// Scenes checked pixel by pixel.  The object sits away from the canvas corner,
// so that drawing outside of it would be seen on every side.
#define VG_SCENE_AT 64

typedef struct
{
   Ecore_Evas *ee;
   Eo *vg, *root;
} Vg_Scene;

static void
_vg_scene_new(Vg_Scene *sc, int w, int h)
{
   Evas_Object *bg;

   sc->ee = ecore_evas_buffer_new(WIN_W, WIN_H);
   ck_assert_ptr_nonnull(sc->ee);
   ecore_evas_show(sc->ee);
   ecore_evas_manual_render_set(sc->ee, EINA_TRUE);

   bg = evas_object_rectangle_add(ecore_evas_get(sc->ee));
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, WIN_W, WIN_H);
   evas_object_show(bg);

   sc->vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(sc->ee));
   efl_gfx_entity_position_set(sc->vg, EINA_POSITION2D(VG_SCENE_AT, VG_SCENE_AT));
   efl_gfx_entity_size_set(sc->vg, EINA_SIZE2D(w, h));
   efl_gfx_entity_visible_set(sc->vg, EINA_TRUE);
   sc->root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc->vg);
   efl_canvas_vg_object_root_node_set(sc->vg, sc->root);
}

static Eo *
_vg_rect_add(Eo *parent, Eina_Rect r)
{
   Eo *shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, parent);

   efl_gfx_path_append_rect(shape, r.x, r.y, r.w, r.h, 0, 0);
   efl_gfx_color_set(shape, 255, 255, 255, 255);
   return shape;
}

static Eina_Bool
_vg_rect_covers(Eina_Rect r, int x, int y)
{
   return (x >= r.x) && (y >= r.y) && (x < r.x + r.w) && (y < r.y + r.h);
}

// Every pixel of the canvas has to be @p level where one of the @p content
// rects, given in the coordinates of the vg tree, shows through @p mask inside
// the object, and black elsewhere.
static void
_vg_frame_check(Vg_Scene *sc, const Eina_Rect *content, int content_count,
                Eina_Rect mask, Eina_Bool inverse, int level, const char *what)
{
   const unsigned int *pixels;
   Eina_Rect object;
   int x, y, i;

   object.pos = EINA_POSITION2D(0, 0);
   object.size = efl_gfx_entity_size_get(sc->vg);
   ecore_evas_manual_render(sc->ee);
   pixels = ecore_evas_buffer_pixels_get(sc->ee);
   ck_assert_ptr_nonnull(pixels);

   for (y = 0; y < WIN_H; y++)
     {
        for (x = 0; x < WIN_W; x++)
          {
             int vx = x - VG_SCENE_AT, vy = y - VG_SCENE_AT;
             int expected = 0, got = pixels[(y * WIN_W) + x] & 0xff;

             for (i = 0; i < content_count; i++)
               {
                  if (_vg_rect_covers(object, vx, vy) &&
                      _vg_rect_covers(content[i], vx, vy) &&
                      (_vg_rect_covers(mask, vx, vy) != inverse))
                    expected = level;
               }
             ck_assert_msg(abs(got - expected) <= 2,
                           "%s: %d instead of %d at %d,%d of the vg tree",
                           what, got, expected, vx, vy);
          }
     }
}

// Group opacity draws the group into a buffer of its own first, which has to
// line up with a drawn area that does not start at the origin.
EFL_START_TEST(evas_vg_group_opacity_away_from_origin)
{
   const Eina_Rect content = EINA_RECT(40, 48, 64, 64);
   const Eina_Rect all = EINA_RECT(0, 0, 160, 160);
   Vg_Scene sc;
   Eo *group;

   _vg_scene_new(&sc, 160, 160);
   group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
   efl_gfx_color_set(group, 128, 128, 128, 128);
   _vg_rect_add(group, content);
   _vg_frame_check(&sc, &content, 1, all, EINA_FALSE, 128, "group opacity");
   ecore_evas_free(sc.ee);
}
EFL_END_TEST

static void
_vg_fill_with_gradient(Eo *shape)
{
   static const Efl_Gfx_Gradient_Stop white[] = {
     { 0.0, 255, 255, 255, 255 }, { 1.0, 255, 255, 255, 255 }
   };
   // vg nodes take no children, the gradient goes next to the shape
   Eo *grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, efl_parent_get(shape));

   ck_assert_ptr_nonnull(grad);
   efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(white));
   efl_gfx_gradient_linear_start_set(grad, 0, 0);
   efl_gfx_gradient_linear_end_set(grad, 100, 100);
   efl_canvas_vg_shape_fill_set(shape, grad);
}

static Eo *
_vg_masked_add(Eo *root, Eo *mask, Efl_Gfx_Vg_Composite_Method method)
{
   Eo *masked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);

   efl_canvas_vg_node_comp_method_set(masked, mask, method);
   return masked;
}

static Eina_Bool
_vg_method_is_inverse(Efl_Gfx_Vg_Composite_Method method)
{
   return ((method == EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE) ||
           (method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT));
}

static const Efl_Gfx_Vg_Composite_Method _vg_mask_methods[] = {
   EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA,
   EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE,
   EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
   EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT,
   EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD,
   EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE
};

// A mask shape past the edges of the object must not show up inside of it.
EFL_START_TEST(evas_vg_mask_past_object_stays_outside)
{
   const Eina_Rect content = EINA_RECT(0, 0, 128, 128);
   const Eina_Rect masks[] = {
     EINA_RECT(72, 8, 48, 16), EINA_RECT(-56, 40, 48, 16), EINA_RECT(48, 56, 32, 64)
   };
   unsigned int m, k;
   int gradient;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_vg_mask_methods); m++)
     for (k = 0; k < EINA_C_ARRAY_LENGTH(masks); k++)
       for (gradient = 0; gradient < 2; gradient++)
         {
            Vg_Scene sc;
            Eo *target, *masked, *shape;
            char what[64];

            snprintf(what, sizeof(what), "method %d, mask %u, gradient %d",
                     _vg_mask_methods[m], k, gradient);
            _vg_scene_new(&sc, 64, 64);
            target = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
            shape = _vg_rect_add(target, masks[k]);
            if (gradient) _vg_fill_with_gradient(shape);
            masked = _vg_masked_add(sc.root, target, _vg_mask_methods[m]);
            shape = _vg_rect_add(masked, content);
            if (gradient) _vg_fill_with_gradient(shape);

            _vg_frame_check(&sc, &content, 1, masks[k],
                            _vg_method_is_inverse(_vg_mask_methods[m]), 255, what);
            ecore_evas_free(sc.ee);
         }
}
EFL_END_TEST

// Masked content far larger than the object, on every side.
EFL_START_TEST(evas_vg_mask_content_far_past_object)
{
   const Eina_Rect content = EINA_RECT(-600, -600, 1400, 1400);
   const Eina_Rect mask = EINA_RECT(4, 4, 16, 16);
   unsigned int m;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_vg_mask_methods); m++)
     {
        Vg_Scene sc;
        Eo *target, *masked;
        char what[32];

        snprintf(what, sizeof(what), "method %d", _vg_mask_methods[m]);
        _vg_scene_new(&sc, 32, 32);
        target = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
        _vg_rect_add(target, mask);
        masked = _vg_masked_add(sc.root, target, _vg_mask_methods[m]);
        _vg_rect_add(masked, content);

        _vg_frame_check(&sc, &content, 1, mask,
                        _vg_method_is_inverse(_vg_mask_methods[m]), 255, what);
        ecore_evas_free(sc.ee);
     }
}
EFL_END_TEST

// Strokes reach past the paths of both the mask and what it masks.
EFL_START_TEST(evas_vg_mask_stroke_past_object)
{
   const Eina_Rect content = EINA_RECT(-8, -8, 80, 80);
   const Eina_Rect mask = EINA_RECT(60, 0, 56, 48);
   unsigned int m;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_vg_mask_methods); m++)
     {
        Vg_Scene sc;
        Eo *target, *masked, *shape;
        char what[32];

        snprintf(what, sizeof(what), "method %d", _vg_mask_methods[m]);
        _vg_scene_new(&sc, 64, 64);
        target = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
        shape = _vg_rect_add(target, EINA_RECT(68, 8, 40, 32));
        efl_gfx_shape_stroke_width_set(shape, 16);
        efl_gfx_shape_stroke_color_set(shape, 255, 255, 255, 255);
        masked = _vg_masked_add(sc.root, target, _vg_mask_methods[m]);
        shape = _vg_rect_add(masked, EINA_RECT(0, 0, 64, 64));
        efl_gfx_shape_stroke_width_set(shape, 16);
        efl_gfx_shape_stroke_color_set(shape, 255, 255, 255, 255);

        _vg_frame_check(&sc, &content, 1, mask,
                        _vg_method_is_inverse(_vg_mask_methods[m]), 255, what);
        ecore_evas_free(sc.ee);
     }
}
EFL_END_TEST

// A node's own position moves it against the mask.
EFL_START_TEST(evas_vg_mask_follows_node_position)
{
   const Eina_Rect content = EINA_RECT(40, 20, 64, 64);
   const Eina_Rect mask = EINA_RECT(48, 32, 32, 32);
   unsigned int m;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_vg_mask_methods); m++)
     {
        Vg_Scene sc;
        Eo *target, *masked, *shape;
        char what[32];

        snprintf(what, sizeof(what), "method %d", _vg_mask_methods[m]);
        _vg_scene_new(&sc, 128, 128);
        target = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
        shape = _vg_rect_add(target, EINA_RECT(0, 0, 32, 32));
        efl_gfx_entity_position_set(shape, EINA_POSITION2D(48, 32));
        masked = _vg_masked_add(sc.root, target, _vg_mask_methods[m]);
        shape = _vg_rect_add(masked, EINA_RECT(0, 0, 64, 64));
        efl_gfx_entity_position_set(shape, EINA_POSITION2D(40, 20));

        _vg_frame_check(&sc, &content, 1, mask,
                        _vg_method_is_inverse(_vg_mask_methods[m]), 255, what);
        ecore_evas_free(sc.ee);
     }
}
EFL_END_TEST

// The mask buffer outlives a frame: resizing the object, and content growing
// past what was drawn before, must not leave it at its old place or size.  Two
// containers share the mask.
EFL_START_TEST(evas_vg_mask_survives_resize_and_growth)
{
   const Eina_Rect mask = EINA_RECT(8, 8, 32, 32);
   unsigned int m;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_vg_mask_methods); m++)
     {
        const Eina_Bool inverse = _vg_method_is_inverse(_vg_mask_methods[m]);
        Eina_Rect content[2] = { EINA_RECT(0, 0, 24, 48), EINA_RECT(24, 0, 24, 48) };
        Vg_Scene sc;
        Eo *target, *masked, *shape[2];
        char what[32];
        int i;

        snprintf(what, sizeof(what), "method %d", _vg_mask_methods[m]);
        _vg_scene_new(&sc, 16, 16);
        target = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
        _vg_rect_add(target, mask);
        for (i = 0; i < 2; i++)
          {
             masked = _vg_masked_add(sc.root, target, _vg_mask_methods[m]);
             shape[i] = _vg_rect_add(masked, content[i]);
          }
        _vg_frame_check(&sc, content, 2, mask, inverse, 255, what);

        efl_gfx_entity_size_set(sc.vg, EINA_SIZE2D(128, 128));
        _vg_frame_check(&sc, content, 2, mask, inverse, 255, what);

        content[0] = EINA_RECT(-48, -40, 72, 160);
        efl_gfx_path_reset(shape[0]);
        efl_gfx_path_append_rect(shape[0], content[0].x, content[0].y,
                                 content[0].w, content[0].h, 0, 0);
        efl_gfx_path_commit(shape[0]);
        _vg_frame_check(&sc, content, 2, mask, inverse, 255, what);

        efl_gfx_entity_size_set(sc.vg, EINA_SIZE2D(8, 8));
        _vg_frame_check(&sc, content, 2, mask, inverse, 255, what);
        ecore_evas_free(sc.ee);
     }
}
EFL_END_TEST

// Group opacity draws the masked container into a buffer of its own first.
EFL_START_TEST(evas_vg_mask_with_group_opacity)
{
   const Eina_Rect content = EINA_RECT(40, 48, 64, 64);
   const Eina_Rect mask = EINA_RECT(56, 64, 64, 24);
   unsigned int m;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_vg_mask_methods); m++)
     {
        Vg_Scene sc;
        Eo *target, *masked;
        char what[32];

        snprintf(what, sizeof(what), "method %d", _vg_mask_methods[m]);
        _vg_scene_new(&sc, 160, 160);
        target = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
        _vg_rect_add(target, mask);
        masked = _vg_masked_add(sc.root, target, _vg_mask_methods[m]);
        efl_gfx_color_set(masked, 128, 128, 128, 128);
        _vg_rect_add(masked, content);

        // With a mask, the opacity applies to the shapes and to the group.
        _vg_frame_check(&sc, &content, 1, mask,
                        _vg_method_is_inverse(_vg_mask_methods[m]), 64, what);
        ecore_evas_free(sc.ee);
     }
}
EFL_END_TEST

// A mask that is itself masked combines its shapes into the mask buffer
// instead of blending them.  With EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD on the
// mask, that buffer starts out empty and stays so.
EFL_START_TEST(evas_vg_mask_of_masked_mask_past_object)
{
   const Eina_Rect content = EINA_RECT(-32, -24, 128, 120);
   const Eina_Rect nothing = EINA_RECT(0, 0, 0, 0);
   const Efl_Gfx_Vg_Composite_Method methods[] = {
     EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
     EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT
   };
   unsigned int m;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(methods); m++)
     {
        Vg_Scene sc;
        Eo *inner, *target, *masked;
        char what[32];

        snprintf(what, sizeof(what), "method %d", methods[m]);
        _vg_scene_new(&sc, 32, 32);
        inner = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
        _vg_rect_add(inner, EINA_RECT(0, 0, 16, 16));
        target = _vg_masked_add(sc.root, inner,
                                EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD);
        _vg_rect_add(target, EINA_RECT(-16, -16, 96, 96));
        masked = _vg_masked_add(sc.root, target, methods[m]);
        _vg_rect_add(masked, content);

        _vg_frame_check(&sc, &content, 1, nothing,
                        _vg_method_is_inverse(methods[m]), 255, what);
        ecore_evas_free(sc.ee);
     }
}
EFL_END_TEST

static const char _svg_a[] =
   "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"50\" height=\"50\" "
   "viewBox=\"0 0 50 50\"><rect x=\"0\" y=\"0\" width=\"25\" height=\"25\" "
   "fill=\"#ffffff\"/></svg>";
static const char _svg_b[] =
   "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"200\" height=\"200\" "
   "viewBox=\"0 0 200 200\"><rect x=\"0\" y=\"0\" width=\"25\" height=\"25\" "
   "fill=\"#ffffff\"/></svg>";

// An image reaching past the left or the top of what is drawn is clipped, and
// stays where its node puts it whatever the area being drawn is.
EFL_START_TEST(evas_vg_image_before_origin_is_clipped)
{
   static unsigned int image[64 * 64];
   Vg_Scene sc;
   Eina_Matrix3 m;
   Eo *img;
   int masked, moved, frame;

   memset(image, 0xff, sizeof(image));
   for (masked = 0; masked < 2; masked++)
     for (moved = 0; moved < 2; moved++)
       {
          Eo *parent, *mask;

          _vg_scene_new(&sc, 128, 128);
          // Makes the area being drawn start before the origin of the tree.
          _vg_rect_add(sc.root, EINA_RECT(-8, 127, 136, 1));
          parent = sc.root;
          if (masked)
            {
               mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
               _vg_rect_add(mask, EINA_RECT(0, 0, 128, 128));
               parent = _vg_masked_add(sc.root, mask, EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
            }
          img = efl_add(EFL_CANVAS_VG_IMAGE_CLASS, parent);
          efl_canvas_vg_image_data_set(img, image, EINA_SIZE2D(64, 64));
          eina_matrix3_identity(&m);
          if (moved) efl_gfx_entity_position_set(img, EINA_POSITION2D(-20, -20));
          // The translation of an image is in the last row, as Lottie has it.
          else eina_matrix3_values_set(&m, 1, 0, 0, 0, 1, 0, -20, -20, 1);
          efl_canvas_vg_node_transformation_set(img, &m);

          for (frame = 0; frame < 2; frame++)
            {
               const unsigned int *pixels;
               int x, y;

               ecore_evas_manual_render(sc.ee);
               pixels = ecore_evas_buffer_pixels_get(sc.ee);
               for (y = 0; y < 120; y++)
                 {
                    for (x = 0; x < 120; x++)
                      {
                         int got = pixels[((y + VG_SCENE_AT) * WIN_W) + x + VG_SCENE_AT] & 0xff;
                         int expected = ((x < 44) && (y < 44)) ? 255 : 0;

                         // The edge itself is rounded either way.
                         if ((abs(x - 44) < 2) || (abs(y - 44) < 2)) continue;
                         ck_assert_msg(abs(got - expected) <= 4,
                                       "masked %d, moved %d, frame %d: %d instead of %d at %d,%d",
                                       masked, moved, frame, got, expected, x, y);
                      }
                 }
               efl_gfx_color_set(img, 254 + frame, 254 + frame, 254 + frame, 254 + frame);
            }
          ecore_evas_free(sc.ee);
       }
}
EFL_END_TEST

// Objects drawn by the render thread share the ector surface with the masks and
// the group opacity of the ones after them, which are drawn by the main thread.
EFL_START_TEST(evas_vg_async_render_keeps_objects_apart)
{
   const int shapes = 40, frames = 30;
   int opacity, frame, i;

   for (opacity = 0; opacity < 2; opacity++)
     {
        Vg_Scene sc;
        Eo *vg, *root, *mask, *group, *small, *large = NULL, *matte = NULL;
        Evas *e;

        // Enough red shapes to keep the render thread busy with this object
        // while the main thread prepares the next one.
        _vg_scene_new(&sc, WIN_W, WIN_H);
        efl_gfx_entity_position_set(sc.vg, EINA_POSITION2D(0, 0));
        for (i = 0; i < shapes; i++)
          {
             large = _vg_rect_add(sc.root, EINA_RECT(0, 0, WIN_W, WIN_H));
             efl_gfx_color_set(large, 255, 0, 0, 255);
          }

        e = ecore_evas_get(sc.ee);
        vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
        efl_gfx_entity_size_set(vg, EINA_SIZE2D(48, 48));
        efl_gfx_entity_visible_set(vg, EINA_TRUE);
        root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
        efl_canvas_vg_object_root_node_set(vg, root);
        if (opacity)
          {
             group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
             efl_gfx_color_set(group, 128, 128, 128, 128);
          }
        else
          {
             mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
             matte = _vg_rect_add(mask, EINA_RECT(0, 0, 24, 48));
             group = _vg_masked_add(root, mask, EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
          }
        small = _vg_rect_add(group, EINA_RECT(0, 0, 48, 48));

        for (frame = 0; frame < frames; frame++)
          {
             const unsigned int *pixels;
             int x, y;

             efl_gfx_path_reset(large);
             efl_gfx_path_append_rect(large, 0, 0, WIN_W, WIN_H - (frame & 1), 0, 0);
             efl_gfx_path_commit(large);
             efl_gfx_path_reset(small);
             efl_gfx_path_append_rect(small, 0, 0, 48, 48 - (frame & 1), 0, 0);
             efl_gfx_path_commit(small);
             // A change of the mask has it drawn again.
             if (matte)
               {
                  efl_gfx_path_reset(matte);
                  efl_gfx_path_append_rect(matte, 0, 0, 24, 48 - (frame & 1), 0, 0);
                  efl_gfx_path_commit(matte);
               }

             evas_render_async(e);
             evas_sync(e);
             pixels = ecore_evas_buffer_pixels_get(sc.ee);
             for (y = 0; y < WIN_H; y++)
               {
                  // The last row of the small object comes and goes.
                  if (y == 47) continue;
                  for (x = 0; x < WIN_W; x++)
                    {
                       unsigned int got = pixels[(y * WIN_W) + x];
                       int red = (got >> 16) & 0xff, blue = got & 0xff;
                       int expected = 0;

                       if ((x < 48) && (y < 48))
                         expected = opacity ? 128 : ((x < 24) ? 255 : 0);
                       ck_assert_msg((red >= 253) && (abs(blue - expected) <= 2),
                                     "opacity %d, frame %d: %08x instead of blue %d at %d,%d",
                                     opacity, frame, got, expected, x, y);
                    }
               }
          }
        ecore_evas_free(sc.ee);
     }
}
EFL_END_TEST

// Two different files that carry the same name: only the mapped Eina_File
// tells them apart.
EFL_START_TEST(evas_vg_mmap_switch_same_name)
{
   Ecore_Evas *ee;
   Eina_File *svg_a, *svg_b;
   Eo *vg;
   Eina_Rect viewbox;

   ee = ecore_evas_new("buffer", 0, 0, WIN_W, WIN_H, NULL);
   ck_assert_ptr_nonnull(ee);

   svg_a = eina_file_virtualize("vg-same-name.svg", _svg_a,
                                sizeof(_svg_a) - 1, EINA_TRUE);
   svg_b = eina_file_virtualize("vg-same-name.svg", _svg_b,
                                sizeof(_svg_b) - 1, EINA_TRUE);
   ck_assert_ptr_nonnull(svg_a);
   ck_assert_ptr_nonnull(svg_b);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));

   ck_assert_int_eq(efl_file_simple_mmap_load(vg, svg_a, NULL), EINA_TRUE);
   viewbox = efl_canvas_vg_object_viewbox_get(vg);
   ck_assert_int_eq(viewbox.w, 50);
   ck_assert_int_eq(viewbox.h, 50);

   ck_assert_int_eq(efl_file_simple_mmap_load(vg, svg_b, NULL), EINA_TRUE);
   viewbox = efl_canvas_vg_object_viewbox_get(vg);
   ck_assert_int_eq(viewbox.w, 200);
   ck_assert_int_eq(viewbox.h, 200);

   efl_del(vg);
   eina_file_close(svg_a);
   eina_file_close(svg_b);
   ecore_evas_free(ee);
}
EFL_END_TEST

// Changing the key clears the loaded state while the object still holds its
// entry: loading again must release it. The leaked entry keeps a pointer to
// the closed file and reads it at evas shutdown: visible under valgrind only.
EFL_START_TEST(evas_vg_key_change_reload)
{
   Ecore_Evas *ee;
   Eina_File *f;
   Eo *vg;

   ee = ecore_evas_new("buffer", 0, 0, WIN_W, WIN_H, NULL);
   ck_assert_ptr_nonnull(ee);
   f = eina_file_virtualize("vg-key-change.svg", _svg_a,
                            sizeof(_svg_a) - 1, EINA_TRUE);
   ck_assert_ptr_nonnull(f);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   ck_assert_int_eq(efl_file_simple_mmap_load(vg, f, NULL), EINA_TRUE);
   efl_file_key_set(vg, "other");
   ck_assert_int_eq(efl_file_load(vg), 0);
   ck_assert_int_eq(efl_canvas_vg_object_viewbox_get(vg).w, 50);

   efl_del(vg);
   eina_file_close(f);
   ecore_evas_free(ee);
}
EFL_END_TEST

// A name that cannot be opened, or no name, drops what the object draws.
static const char *_dropped_name;

static void
_build_loaded_then_dropped(Evas *e)
{
   Eo *vg;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   efl_file_simple_load(vg, TESTS_SRC_DIR "/images/vg_quarter_square.svg", NULL);
   evas_render(e);
   efl_file_set(vg, _dropped_name);
}

EFL_START_TEST(evas_vg_file_set_drops_content)
{
   const char *names[] = { NULL, "/nonexistent/vg-missing.svg" };
   unsigned int i, pixel;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(names); i++)
     {
        _dropped_name = names[i];
        ck_assert(_scene_sample("buffer", _build_loaded_then_dropped, 1, 64, 64, &pixel));
        ck_assert_uint_eq(pixel & 0x00ffffff, 0);
     }
}
EFL_END_TEST

// An explicit unload releases the mapping the mixin opened from the name.
EFL_START_TEST(evas_vg_unload_releases_mapping)
{
   Ecore_Evas *ee;
   Eo *vg;

   ee = ecore_evas_new("buffer", 0, 0, WIN_W, WIN_H, NULL);
   ck_assert_ptr_nonnull(ee);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   ck_assert_int_eq(efl_file_simple_load(vg, TESTS_SRC_DIR "/images/vg_quarter_square.svg", NULL),
                    EINA_TRUE);
   ck_assert_int_eq(efl_file_loaded_get(vg), EINA_TRUE);
   ck_assert_ptr_nonnull(efl_file_mmap_get(vg));

   efl_file_unload(vg);
   ck_assert_int_eq(efl_file_loaded_get(vg), EINA_FALSE);
   ck_assert_ptr_null(efl_file_mmap_get(vg));

   ck_assert_int_eq(efl_file_load(vg), 0);
   ck_assert_int_eq(efl_file_loaded_get(vg), EINA_TRUE);
   ck_assert_ptr_nonnull(efl_file_mmap_get(vg));

   efl_del(vg);
   ecore_evas_free(ee);
}
EFL_END_TEST

static void
_build_unloaded_then_loaded(Evas *e)
{
   Eo *vg;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(WIN_W, WIN_H));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   efl_file_simple_load(vg, TESTS_SRC_DIR "/images/vg_quarter_square.svg", NULL);
   efl_file_unload(vg);
   efl_file_load(vg);
}

EFL_START_TEST(evas_vg_load_after_unload_draws_again)
{
   unsigned int pixel;

   ck_assert(_scene_sample("buffer", _build_unloaded_then_loaded, 1, 64, 64, &pixel));
   ck_assert_uint_eq(pixel & 0x00ffffff, 0x00ffffff);
}
EFL_END_TEST

#ifdef BUILD_VG_LOADER_JSON
// One rectangle, filled with a red to blue linear gradient and stroked with
// a dash of two pairs: Lottie lists them as dash, gap, dash, gap, offset.
static const char _lottie_rect[] =
   "{\"v\":\"5.5.2\",\"fr\":30,\"ip\":0,\"op\":1,\"w\":100,\"h\":100,\"layers\":["
   "{\"ty\":4,\"ind\":1,\"ip\":0,\"op\":1,\"st\":0,"
   "\"ks\":{\"o\":{\"a\":0,\"k\":100},\"r\":{\"a\":0,\"k\":0},"
   "\"p\":{\"a\":0,\"k\":[0,0,0]},\"a\":{\"a\":0,\"k\":[0,0,0]},"
   "\"s\":{\"a\":0,\"k\":[100,100,100]}},"
   "\"shapes\":["
   "{\"ty\":\"rc\",\"p\":{\"a\":0,\"k\":[50,50]},\"s\":{\"a\":0,\"k\":[40,40]},"
   "\"r\":{\"a\":0,\"k\":0}},"
   "{\"ty\":\"gf\",\"o\":{\"a\":0,\"k\":100},\"r\":1,\"t\":1,"
   "\"s\":{\"a\":0,\"k\":[0,0]},\"e\":{\"a\":0,\"k\":[100,0]},"
   "\"g\":{\"p\":2,\"k\":{\"a\":0,\"k\":[0,1,0,0,1,0,0,1]}}},"
   "{\"ty\":\"st\",\"c\":{\"a\":0,\"k\":[0,0,1,1]},\"o\":{\"a\":0,\"k\":100},"
   "\"w\":{\"a\":0,\"k\":2},\"lc\":1,\"lj\":1,\"ml\":4,\"d\":["
   "{\"n\":\"d\",\"v\":{\"a\":0,\"k\":4}},{\"n\":\"g\",\"v\":{\"a\":0,\"k\":2}},"
   "{\"n\":\"d\",\"v\":{\"a\":0,\"k\":8}},{\"n\":\"g\",\"v\":{\"a\":0,\"k\":6}},"
   "{\"n\":\"o\",\"v\":{\"a\":0,\"k\":0}}]}"
   "]}]}";

static Eo *
_vg_tree_find(Eo *node, Eina_Bool (*match)(Eo *node))
{
   Eina_Iterator *it;
   Eo *child, *found = NULL;

   if (match(node)) return node;
   if (!efl_isa(node, EFL_CANVAS_VG_CONTAINER_CLASS)) return NULL;

   it = efl_canvas_vg_container_children_get(node);
   EINA_ITERATOR_FOREACH(it, child)
     {
        found = _vg_tree_find(child, match);
        if (found) break;
     }
   eina_iterator_free(it);
   return found;
}

static Eina_Bool
_vg_shape_has_gradient_fill(Eo *node)
{
   return efl_isa(node, EFL_CANVAS_VG_SHAPE_CLASS) &&
      efl_canvas_vg_shape_fill_get(node);
}

static Eina_Bool
_vg_shape_is_stroked(Eo *node)
{
   return efl_isa(node, EFL_CANVAS_VG_SHAPE_CLASS) &&
      (efl_gfx_shape_stroke_width_get(node) > 0.0);
}

static Eo *
_lottie_load(Ecore_Evas **ee, Eina_File **f)
{
   Eo *vg;

   *ee = ecore_evas_new("buffer", 0, 0, WIN_W, WIN_H, NULL);
   ck_assert_ptr_nonnull(*ee);
   // rlottie reads the mapping as a C string: keep the terminator, as edje
   // does when it hands a Lottie file over.
   *f = eina_file_virtualize("vg-rect.json", _lottie_rect,
                             sizeof(_lottie_rect), EINA_TRUE);
   ck_assert_ptr_nonnull(*f);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(*ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(100, 100));
   ck_assert_int_eq(efl_file_simple_mmap_load(vg, *f, NULL), EINA_TRUE);
   ck_assert_ptr_nonnull(efl_canvas_vg_object_root_node_get(vg));
   return vg;
}

static void
_lottie_unload(Ecore_Evas *ee, Eina_File *f, Eo *vg)
{
   efl_del(vg);
   eina_file_close(f);
   ecore_evas_free(ee);
}

EFL_START_TEST(evas_vg_json_gradient_stops_are_loaded)
{
   const Efl_Gfx_Gradient_Stop *stops;
   Ecore_Evas *ee;
   Eina_File *f;
   Eina_Slice s;
   Eo *vg, *shape, *grad;

   vg = _lottie_load(&ee, &f);
   shape = _vg_tree_find(efl_canvas_vg_object_root_node_get(vg),
                         _vg_shape_has_gradient_fill);
   ck_assert_ptr_nonnull(shape);
   grad = efl_canvas_vg_shape_fill_get(shape);
   ck_assert(efl_isa(grad, EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS));

   s = efl_gfx_gradient_stop_get(grad);
   ck_assert_uint_eq(EINA_SLICE_COUNT(s, Efl_Gfx_Gradient_Stop), 2);
   stops = s.mem;
   ck_assert(EINA_DBL_EQ(stops[0].offset, 0.0));
   ck_assert_int_eq(stops[0].r, 255);
   ck_assert_int_eq(stops[0].b, 0);
   ck_assert_int_eq(stops[0].a, 255);
   ck_assert(EINA_DBL_EQ(stops[1].offset, 1.0));
   ck_assert_int_eq(stops[1].r, 0);
   ck_assert_int_eq(stops[1].b, 255);
   ck_assert_int_eq(stops[1].a, 255);

   _lottie_unload(ee, f, vg);
}
EFL_END_TEST

// rlottie applies the dash itself and hands over a path already cut in
// dashes: the shape gets no dash of its own, and each dash starts its own
// subpath.
EFL_START_TEST(evas_vg_json_dash_is_in_the_path)
{
   const Efl_Gfx_Path_Command_Type *cmds;
   unsigned int i, moves = 0;
   Ecore_Evas *ee;
   Eina_File *f;
   Eina_Slice op, points;
   Eo *vg, *shape;

   vg = _lottie_load(&ee, &f);
   shape = _vg_tree_find(efl_canvas_vg_object_root_node_get(vg),
                         _vg_shape_is_stroked);
   ck_assert_ptr_nonnull(shape);
   ck_assert_uint_eq(efl_gfx_shape_stroke_dash_get(shape).len, 0);

   efl_gfx_path_get(shape, &op, &points);
   cmds = op.mem;
   for (i = 0; i < EINA_SLICE_COUNT(op, Efl_Gfx_Path_Command_Type); i++)
     {
        if (cmds[i] == EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO) moves++;
     }
   ck_assert_uint_gt(moves, 1);

   _lottie_unload(ee, f, vg);
}
EFL_END_TEST

#ifndef _WIN32
// A virtual file is any memory the application hands over, with no
// terminator after it. The Lottie data sits hard against an unmapped page,
// so reading past its end faults instead of finding whatever comes next.
EFL_START_TEST(evas_vg_json_virtual_file_is_read_within_bounds)
{
   const size_t page = (size_t)sysconf(_SC_PAGESIZE);
   const size_t len = sizeof(_lottie_rect) - 1;
   const size_t body = ((len + page - 1) / page) * page;
   Ecore_Evas *ee;
   Eina_File *f;
   char *mem, *json;
   Eo *vg;

   mem = mmap(NULL, body + page, PROT_READ | PROT_WRITE,
              MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
   ck_assert_ptr_ne(mem, MAP_FAILED);
   ck_assert_int_eq(mprotect(mem + body, page, PROT_NONE), 0);
   json = mem + body - len;
   memcpy(json, _lottie_rect, len);

   ee = ecore_evas_new("buffer", 0, 0, WIN_W, WIN_H, NULL);
   ck_assert_ptr_nonnull(ee);
   f = eina_file_virtualize("vg-unterminated.json", json, len, EINA_FALSE);
   ck_assert_ptr_nonnull(f);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(100, 100));
   ck_assert_int_eq(efl_file_simple_mmap_load(vg, f, NULL), EINA_TRUE);
   ck_assert_ptr_nonnull(efl_canvas_vg_object_root_node_get(vg));

   _lottie_unload(ee, f, vg);
   munmap(mem, body + page);
}
EFL_END_TEST
#endif
#endif

// The tree may outlive the vector object it was set on, and may have been
// given to a second one in the meantime.
EFL_START_TEST(evas_vg_tree_outlives_its_object)
{
   Ecore_Evas *ee;
   const unsigned int *pixels;
   Eo *bg, *first, *second, *root, *shape;

   ee = ecore_evas_buffer_new(128, 128);
   ck_assert_ptr_nonnull(ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   bg = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);

   root = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   efl_gfx_path_append_rect(shape, 0, 0, 128, 128, 0, 0);
   efl_gfx_color_set(shape, 255, 0, 0, 255);

   first = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(first, EINA_SIZE2D(128, 128));
   efl_gfx_entity_visible_set(first, EINA_TRUE);
   efl_canvas_vg_object_root_node_set(first, root);
   ecore_evas_manual_render(ee);

   second = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(second, EINA_SIZE2D(128, 128));
   efl_gfx_entity_visible_set(second, EINA_TRUE);
   efl_canvas_vg_object_root_node_set(second, root);
   ecore_evas_manual_render(ee);

   // The first object lets go of a tree which is not its own any more.
   efl_canvas_vg_object_root_node_set(first, NULL);
   ecore_evas_manual_render(ee);
   efl_gfx_color_set(shape, 0, 0, 255, 255);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(64 * 128) + 64], 0xff0000ff);

   efl_canvas_vg_object_root_node_set(first, root);
   efl_canvas_vg_object_root_node_set(second, NULL);
   efl_canvas_vg_object_root_node_set(second, root);
   efl_del(first);
   efl_gfx_color_set(shape, 0, 255, 0, 255);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_uint_eq(pixels[(64 * 128) + 64], 0xff00ff00);

   // Nothing left to tell of the changes.
   // Deleted with its canvas, which frees it for good.
   ecore_evas_free(ee);
   efl_gfx_color_set(shape, 0, 0, 255, 255);
   efl_gfx_color_set(shape, 255, 0, 0, 255);

   efl_unref(root);
}
EFL_END_TEST

// A root node need not be a container, and can be replaced or go away with
// its vector object all the same.
EFL_START_TEST(evas_vg_shape_as_root_is_released)
{
   Ecore_Evas *ee;
   Eo *vg, *shape, *grad, *other;

   ee = ecore_evas_buffer_new(128, 128);
   ck_assert_ptr_nonnull(ee);
   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
   grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, vg);
   efl_canvas_vg_shape_fill_set(shape, grad);
   efl_canvas_vg_object_root_node_set(vg, shape);

   other = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   efl_canvas_vg_object_root_node_set(vg, other);
   ck_assert_ptr_eq(efl_canvas_vg_object_root_node_get(vg), other);
   efl_canvas_vg_object_root_node_set(vg, shape);

   ecore_evas_free(ee);
}
EFL_END_TEST

// A shape keeps drawing its fill and its stroke fill after they were first
// rendered, so a change to the gradient behind them has to reach it wherever
// that gradient sits in the tree, or outside of it.
typedef enum
{
   GRAD_CHILD_OF_OBJECT,
   GRAD_CHILD_OF_ROOT,
   GRAD_CHILD_OF_OTHER_CONTAINER,
   GRAD_UNPARENTED,
   GRAD_PLACES
} Grad_Place;

typedef struct
{
   Grad_Place place;
   Eina_Bool stroke;
   Eina_Bool radial;
   Eina_Bool shape_is_root;
   Eina_Bool narrow; // the gradient ends within the shape, so a spread shows
} Grad_Scene;

typedef struct
{
   Eo *vg, *root, *shape, *grad, *other;
} Grad_Nodes;

typedef void (*Grad_Change)(Grad_Nodes *n);

static const Efl_Gfx_Gradient_Stop _red_blue[] = {
   { 0.0, 255, 0, 0, 255 },
   { 1.0, 0, 0, 255, 255 },
};
static const Efl_Gfx_Gradient_Stop _green_white[] = {
   { 0.0, 0, 255, 0, 255 },
   { 1.0, 255, 255, 255, 255 },
};

static Eo *
_grad_add(Eo *parent, Eina_Bool radial, const Efl_Gfx_Gradient_Stop *stops)
{
   const Efl_Class *klass = radial ? EFL_CANVAS_VG_GRADIENT_RADIAL_CLASS :
                                     EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS;
   Eo *grad;

   grad = parent ? efl_add(klass, parent) : efl_add_ref(klass, NULL);
   if (radial)
     {
        efl_gfx_gradient_radial_center_set(grad, 64, 64);
        efl_gfx_gradient_radial_radius_set(grad, 64);
     }
   else
     {
        efl_gfx_gradient_linear_start_set(grad, 0, 0);
        efl_gfx_gradient_linear_end_set(grad, 128, 0);
     }
   efl_gfx_gradient_stop_set(grad,
                             EINA_SLICE_N(stops, 2));
   return grad;
}

static void
_grad_geometry_change(Grad_Nodes *n)
{
   if (efl_isa(n->grad, EFL_CANVAS_VG_GRADIENT_RADIAL_CLASS))
     {
        efl_gfx_gradient_radial_center_set(n->grad, 32, 32);
        efl_gfx_gradient_radial_radius_set(n->grad, 40);
     }
   else
     {
        efl_gfx_gradient_linear_start_set(n->grad, 40, 0);
        efl_gfx_gradient_linear_end_set(n->grad, 72, 0);
     }
}

static void
_grad_scene_build(Evas *e, const Grad_Scene *sc, Grad_Nodes *n)
{
   Eo *parent, *bg;

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);

   n->vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(n->vg, EINA_SIZE2D(128, 128));
   efl_gfx_entity_visible_set(n->vg, EINA_TRUE);

   if (sc->shape_is_root)
     n->root = n->shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, n->vg);
   else
     {
        n->root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->vg);
        n->shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, n->root);
     }
   n->other = NULL;
   efl_gfx_path_append_rect(n->shape, 16, 16, 96, 96, 0, 0);

   switch (sc->place)
     {
      case GRAD_CHILD_OF_OBJECT: parent = n->vg; break;
      case GRAD_CHILD_OF_ROOT: parent = n->root; break;
      case GRAD_CHILD_OF_OTHER_CONTAINER:
        parent = n->other = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->root);
        break;
      default: parent = NULL; break;
     }
   n->grad = _grad_add(parent, sc->radial, _red_blue);
   if (sc->narrow) _grad_geometry_change(n);

   if (sc->stroke)
     {
        efl_gfx_shape_stroke_width_set(n->shape, 16);
        efl_gfx_shape_stroke_color_set(n->shape, 255, 255, 255, 255);
        efl_canvas_vg_shape_stroke_fill_set(n->shape, n->grad);
     }
   else efl_canvas_vg_shape_fill_set(n->shape, n->grad);

   efl_canvas_vg_object_root_node_set(n->vg, n->root);
}

static void
_grad_scene_release(const Grad_Scene *sc, Grad_Nodes *n)
{
   if (sc->place == GRAD_UNPARENTED) efl_unref(n->grad);
}

static void
_grad_stops_change(Grad_Nodes *n)
{
   efl_gfx_gradient_stop_set(n->grad, EINA_SLICE_C_ARRAY(_green_white));
}

static void
_grad_stops_empty(Grad_Nodes *n)
{
   efl_gfx_gradient_stop_set(n->grad, EINA_SLICE_N(_green_white, 0));
}

static void
_grad_spread_change(Grad_Nodes *n)
{
   efl_gfx_gradient_spread_set(n->grad, EFL_GFX_GRADIENT_SPREAD_REPEAT);
}

static unsigned int *
_grad_frame(Ecore_Evas *ee)
{
   unsigned int *frame = malloc(128 * 128 * 4);

   ck_assert_ptr_nonnull(frame);
   ecore_evas_manual_render(ee);
   memcpy(frame, ecore_evas_buffer_pixels_get(ee), 128 * 128 * 4);
   return frame;
}

static Ecore_Evas *
_grad_ecore_evas_new(void)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(128, 128);

   ck_assert_ptr_nonnull(ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   return ee;
}

// Draw, apply @p change, draw again: the result has to be what a scene that
// had the change before its first frame looks like.
static void
_assert_change_is_drawn(const Grad_Scene *sc, Grad_Change change,
                        const char *what)
{
   unsigned int *before, *after, *fresh;
   Grad_Nodes n;
   Ecore_Evas *ee;

   ee = _grad_ecore_evas_new();
   _grad_scene_build(ecore_evas_get(ee), sc, &n);
   before = _grad_frame(ee);
   change(&n);
   after = _grad_frame(ee);
   _grad_scene_release(sc, &n);
   ecore_evas_free(ee);

   ee = _grad_ecore_evas_new();
   _grad_scene_build(ecore_evas_get(ee), sc, &n);
   change(&n);
   fresh = _grad_frame(ee);
   _grad_scene_release(sc, &n);
   ecore_evas_free(ee);

   ck_assert_msg(memcmp(before, fresh, 128 * 128 * 4),
                 "%s: place %d stroke %d radial %d root shape %d: the change "
                 "is not visible", what, sc->place, sc->stroke, sc->radial,
                 sc->shape_is_root);
   ck_assert_msg(!memcmp(after, fresh, 128 * 128 * 4),
                 "%s: place %d stroke %d radial %d root shape %d: not redrawn",
                 what, sc->place, sc->stroke, sc->radial, sc->shape_is_root);
   free(before);
   free(after);
   free(fresh);
}

static void
_assert_change_is_drawn_everywhere(Grad_Change change, const char *what,
                                   Eina_Bool narrow)
{
   Grad_Scene sc;
   int place, bits;

   sc.narrow = narrow;
   for (place = 0; place < GRAD_PLACES; place++)
     {
        for (bits = 0; bits < 8; bits++)
          {
             sc.place = place;
             sc.stroke = !!(bits & 1);
             sc.radial = !!(bits & 2);
             sc.shape_is_root = !!(bits & 4);
             // A shape as root has no container to hold the gradient.
             if (sc.shape_is_root &&
                 ((place == GRAD_CHILD_OF_ROOT) ||
                  (place == GRAD_CHILD_OF_OTHER_CONTAINER)))
               continue;
             _assert_change_is_drawn(&sc, change, what);
          }
     }
}

EFL_START_TEST(evas_vg_gradient_stops_change_is_drawn)
{
   _assert_change_is_drawn_everywhere(_grad_stops_change, "stops", EINA_FALSE);
   _assert_change_is_drawn_everywhere(_grad_stops_empty, "no stops", EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(evas_vg_gradient_geometry_change_is_drawn)
{
   _assert_change_is_drawn_everywhere(_grad_geometry_change, "geometry",
                                      EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(evas_vg_gradient_spread_change_is_drawn)
{
   _assert_change_is_drawn_everywhere(_grad_spread_change, "spread",
                                      EINA_TRUE);
}
EFL_END_TEST

static void
_grad_fill_replace(Grad_Nodes *n)
{
   Eo *grad = _grad_add(n->root == n->shape ? n->vg : n->root, EINA_FALSE,
                        _green_white);

   efl_canvas_vg_shape_fill_set(n->shape, grad);
   // The replaced gradient no longer is this shape's business.
   efl_gfx_gradient_stop_set(n->grad, EINA_SLICE_C_ARRAY(_green_white));
}

static void
_grad_stroke_fill_replace(Grad_Nodes *n)
{
   Eo *grad = _grad_add(n->root == n->shape ? n->vg : n->root, EINA_FALSE,
                        _green_white);

   efl_canvas_vg_shape_stroke_fill_set(n->shape, grad);
}

EFL_START_TEST(evas_vg_gradient_replaced_fill_is_drawn)
{
   Grad_Scene sc = { GRAD_CHILD_OF_OBJECT, EINA_FALSE, EINA_FALSE, EINA_FALSE,
                     EINA_FALSE };

   _assert_change_is_drawn(&sc, _grad_fill_replace, "fill replaced");
   sc.shape_is_root = EINA_TRUE;
   _assert_change_is_drawn(&sc, _grad_fill_replace, "fill replaced");
   sc.stroke = EINA_TRUE;
   _assert_change_is_drawn(&sc, _grad_stroke_fill_replace,
                           "stroke fill replaced");
}
EFL_END_TEST

// One gradient behind the fill and the stroke of two shapes, and a duplicate
// of one of them; then the shapes and the gradient go away in either order.
// Mostly a valgrind test for the bookkeeping between them.
EFL_START_TEST(evas_vg_gradient_shared_and_released)
{
   Grad_Scene sc = { GRAD_UNPARENTED, EINA_FALSE, EINA_FALSE, EINA_FALSE,
                     EINA_FALSE };
   unsigned int *before, *after;
   Grad_Nodes n;
   Ecore_Evas *ee;
   Eo *second, *dup, *dup_fill;

   ee = _grad_ecore_evas_new();
   _grad_scene_build(ecore_evas_get(ee), &sc, &n);

   second = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, n.root);
   efl_gfx_path_append_rect(second, 0, 0, 16, 128, 0, 0);
   efl_canvas_vg_shape_fill_set(second, n.grad);
   efl_gfx_shape_stroke_width_set(second, 4);
   efl_gfx_shape_stroke_color_set(second, 255, 255, 255, 255);
   efl_canvas_vg_shape_stroke_fill_set(second, n.grad);

   // The duplicate gets copies of the gradient and has to follow those.
   dup = efl_duplicate(second);
   efl_parent_set(dup, n.root);
   efl_unref(dup);
   efl_gfx_entity_position_set(dup, EINA_POSITION2D(112, 0));
   dup_fill = efl_canvas_vg_shape_fill_get(dup);
   ck_assert_ptr_ne(dup_fill, n.grad);
   before = _grad_frame(ee);

   _grad_stops_change(&n);
   after = _grad_frame(ee);
   // (8, 64) is in the second shape only, (64, 64) in the first only.
   ck_assert_uint_ne(before[(64 * 128) + 8], after[(64 * 128) + 8]);
   ck_assert_uint_ne(before[(64 * 128) + 64], after[(64 * 128) + 64]);
   ck_assert_uint_eq(before[(64 * 128) + 120], after[(64 * 128) + 120]);
   free(before);

   efl_gfx_gradient_stop_set(dup_fill, EINA_SLICE_C_ARRAY(_green_white));
   before = after;
   after = _grad_frame(ee);
   ck_assert_uint_ne(before[(64 * 128) + 120], after[(64 * 128) + 120]);
   ck_assert_uint_eq(before[(64 * 128) + 8], after[(64 * 128) + 8]);
   free(before);
   free(after);

   // Shapes gone first, the gradient still held and changed afterwards.
   efl_del(dup);
   efl_del(second);
   efl_gfx_gradient_stop_set(n.grad, EINA_SLICE_C_ARRAY(_red_blue));
   free(_grad_frame(ee));

   // Gradient released by its owner while the shape still uses it.
   efl_unref(n.grad);
   efl_gfx_path_append_rect(n.shape, 0, 0, 8, 8, 0, 0);
   free(_grad_frame(ee));

   // And deleted from a tree while the shape still uses it.
   n.grad = _grad_add(n.root, EINA_FALSE, _green_white);
   efl_canvas_vg_shape_fill_set(n.shape, n.grad);
   free(_grad_frame(ee));
   efl_del(n.grad);
   efl_gfx_path_append_rect(n.shape, 8, 8, 8, 8, 0, 0);
   free(_grad_frame(ee));

   ecore_evas_free(ee);
}
EFL_END_TEST

// The tree may outlive the vector object it was set on; its gradient can
// still be changed then.
EFL_START_TEST(evas_vg_gradient_change_after_object_is_deleted)
{
   Ecore_Evas *ee;
   Eo *vg, *root, *shape, *grad;

   ee = _grad_ecore_evas_new();
   root = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   efl_gfx_path_append_rect(shape, 0, 0, 64, 64, 0, 0);
   grad = _grad_add(NULL, EINA_FALSE, _red_blue);
   efl_canvas_vg_shape_fill_set(shape, grad);

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   efl_gfx_entity_size_set(vg, EINA_SIZE2D(128, 128));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   efl_canvas_vg_object_root_node_set(vg, root);
   ecore_evas_manual_render(ee);
   // Deleted with its canvas, which frees it for good.
   ecore_evas_free(ee);

   efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(_green_white));
   efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(_red_blue));

   efl_unref(root);
   efl_unref(grad);
}
EFL_END_TEST

// Shapes in a hidden container are prepared but not drawn, so the job which
// rasterizes them is left pending. Nothing else is in the tree: no other shape
// being drawn can collect that job first.
typedef enum
{
   HIDDEN_FILL = 1,
   HIDDEN_STROKE = 2,
} Hidden_Paint;

typedef struct
{
   Eo *vg, *root, *container, *shape;
} Hidden_Nodes;

typedef void (*Hidden_Change)(Hidden_Nodes *n);

static void
_hidden_scene_build(Evas *e, int paint, int points, Hidden_Nodes *n)
{
   Eo *bg;
   int i;

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);

   n->vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(n->vg, EINA_SIZE2D(128, 128));
   efl_gfx_entity_visible_set(n->vg, EINA_TRUE);
   n->root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->vg);
   n->container = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->root);
   efl_gfx_entity_visible_set(n->container, EINA_FALSE);
   n->shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, n->container);
   efl_gfx_path_append_move_to(n->shape, 16, 16);
   for (i = 1; i < points; i++)
     efl_gfx_path_append_line_to(n->shape, 16 + ((i * 197) % 96),
                                 16 + ((i * 331) % 96));
   efl_gfx_path_append_close(n->shape);
   if (paint & HIDDEN_FILL) efl_gfx_color_set(n->shape, 255, 0, 0, 255);
   if (paint & HIDDEN_STROKE)
     {
        efl_gfx_shape_stroke_width_set(n->shape, 6);
        efl_gfx_shape_stroke_color_set(n->shape, 0, 255, 0, 255);
     }
   efl_canvas_vg_object_root_node_set(n->vg, n->root);
}

static void
_hidden_nothing(Hidden_Nodes *n EINA_UNUSED)
{
}

static void
_hidden_path_change(Hidden_Nodes *n)
{
   efl_gfx_path_reset(n->shape);
   efl_gfx_path_append_rect(n->shape, 8, 8, 64, 80, 0, 0);
   efl_gfx_path_commit(n->shape);
}

static void
_hidden_dash_change(Hidden_Nodes *n)
{
   static const Efl_Gfx_Dash dash[] = { { 12, 6 } };

   efl_gfx_shape_stroke_dash_set(n->shape, EINA_SLICE_C_ARRAY(dash));
   efl_gfx_path_commit(n->shape);
}

static void
_hidden_transformation_change(Hidden_Nodes *n)
{
   Eina_Matrix3 m;

   eina_matrix3_identity(&m);
   eina_matrix3_translate(&m, 24, 8);
   efl_canvas_vg_node_transformation_set(n->shape, &m);
}

// Draw the scene hidden, apply @p change, show: the result has to be what a
// scene shown from the start looks like.
static void
_assert_hidden_shape_is_drawn(int paint, int points, Hidden_Change change,
                              Eina_Bool frame_between, const char *what)
{
   unsigned int *shown, *fresh;
   Hidden_Nodes n;
   Ecore_Evas *ee;

   ee = _grad_ecore_evas_new();
   _hidden_scene_build(ecore_evas_get(ee), paint, points, &n);
   free(_grad_frame(ee));
   change(&n);
   if (frame_between) free(_grad_frame(ee));
   efl_gfx_entity_visible_set(n.container, EINA_TRUE);
   shown = _grad_frame(ee);
   ecore_evas_free(ee);

   ee = _grad_ecore_evas_new();
   _hidden_scene_build(ecore_evas_get(ee), paint, points, &n);
   change(&n);
   efl_gfx_entity_visible_set(n.container, EINA_TRUE);
   fresh = _grad_frame(ee);
   ecore_evas_free(ee);

   ck_assert_msg(!memcmp(shown, fresh, 128 * 128 * 4),
                 "%s: paint %d points %d frame between %d: not as drawn at once",
                 what, paint, points, frame_between);
   free(shown);
   free(fresh);
}

EFL_START_TEST(evas_vg_shape_prepared_while_hidden_is_drawn)
{
   int paint, between;

   for (paint = HIDDEN_FILL; paint <= (HIDDEN_FILL | HIDDEN_STROKE); paint++)
     for (between = 0; between < 2; between++)
       {
          // 4 points are rasterized at once, 200 are still being rasterized
          // when the shape changes.
          _assert_hidden_shape_is_drawn(paint, 4, _hidden_nothing, between,
                                        "unchanged");
          _assert_hidden_shape_is_drawn(paint, 4, _hidden_path_change, between,
                                        "path");
          _assert_hidden_shape_is_drawn(paint, 200, _hidden_path_change,
                                        between, "path of a slow shape");
          _assert_hidden_shape_is_drawn(paint, 4, _hidden_transformation_change,
                                        between, "transformation");
          if (paint & HIDDEN_STROKE)
            _assert_hidden_shape_is_drawn(paint, 200, _hidden_dash_change,
                                          between, "dash");
       }
}
EFL_END_TEST

// What a hidden container holds is not prepared, and has to be when it leaves
// that container or changes there.
EFL_START_TEST(evas_vg_shape_leaves_hidden_container_is_drawn)
{
   unsigned int *frame;
   Hidden_Nodes n;
   Ecore_Evas *ee;

   ee = _grad_ecore_evas_new();
   _hidden_scene_build(ecore_evas_get(ee), HIDDEN_FILL, 4, &n);
   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(40 * 128) + 40], 0xff000000);
   free(frame);

   _hidden_path_change(&n);
   free(_grad_frame(ee));
   efl_parent_set(n.shape, n.root);
   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(40 * 128) + 40], 0xffff0000);
   free(frame);

   efl_parent_set(n.shape, n.container);
   free(_grad_frame(ee));
   efl_gfx_color_set(n.shape, 0, 0, 255, 255);
   free(_grad_frame(ee));
   efl_gfx_entity_visible_set(n.container, EINA_TRUE);
   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(40 * 128) + 40], 0xff0000ff);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// A stroke marker is prepared with the shape using it, but never drawn. Mostly
// a valgrind test: its path must not be freed while it is being rasterized.
EFL_START_TEST(evas_vg_stroke_marker_change_is_safe)
{
   Hidden_Nodes n;
   Ecore_Evas *ee;
   Eo *marker;
   int i, j;

   ee = _grad_ecore_evas_new();
   _hidden_scene_build(ecore_evas_get(ee), HIDDEN_FILL | HIDDEN_STROKE, 4, &n);
   efl_gfx_entity_visible_set(n.container, EINA_TRUE);
   marker = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, n.vg);
   efl_gfx_color_set(marker, 0, 0, 255, 255);
   efl_canvas_vg_shape_stroke_marker_set(n.shape, marker);

   for (i = 0; i < 4; i++)
     {
        efl_gfx_path_reset(marker);
        efl_gfx_path_append_move_to(marker, 0, 0);
        for (j = 1; j < 200; j++)
          efl_gfx_path_append_line_to(marker, (j * 197) % (90 + i), (j * 331) % 90);
        efl_gfx_path_append_close(marker);
        efl_gfx_path_commit(marker);
        efl_gfx_path_append_rect(n.shape, i, i, 8, 8, 0, 0);
        efl_gfx_path_commit(n.shape);
        free(_grad_frame(ee));
     }
   ecore_evas_free(ee);
}
EFL_END_TEST

// Two vector objects side by side, 64x128 each, both drawn once. Each root
// container holds a small marker so that it has something to draw.
typedef struct
{
   Ecore_Evas *ee;
   Eo *vg[2], *root[2];
} Move_Scene;

static Eo *
_move_square_add(Eo *parent)
{
   Eo *shape = parent ? efl_add(EFL_CANVAS_VG_SHAPE_CLASS, parent) :
                        efl_add_ref(EFL_CANVAS_VG_SHAPE_CLASS, NULL);

   efl_gfx_path_append_rect(shape, 16, 48, 32, 32, 0, 0);
   efl_gfx_color_set(shape, 255, 0, 0, 255);
   return shape;
}

static void
_move_scene_build(Move_Scene *s)
{
   Evas_Object *bg;
   Eo *marker;
   Evas *e;
   int i;

   s->ee = _grad_ecore_evas_new();
   e = ecore_evas_get(s->ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);

   for (i = 0; i < 2; i++)
     {
        s->vg[i] = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
        efl_gfx_entity_position_set(s->vg[i], EINA_POSITION2D(i * 64, 0));
        efl_gfx_entity_size_set(s->vg[i], EINA_SIZE2D(64, 128));
        efl_gfx_entity_visible_set(s->vg[i], EINA_TRUE);
        s->root[i] = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, s->vg[i]);
        marker = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, s->root[i]);
        efl_gfx_path_append_rect(marker, 0, 0, 4, 4, 0, 0);
        efl_gfx_color_set(marker, 255, 255, 255, 255);
        efl_canvas_vg_object_root_node_set(s->vg[i], s->root[i]);
     }
   ecore_evas_manual_render(s->ee);
}

// The pixel at the middle of the square, as seen through vector object @p i.
static unsigned int
_move_pixel(Move_Scene *s, int i)
{
   unsigned int *frame = _grad_frame(s->ee);
   unsigned int pixel = frame[(64 * 128) + (i * 64) + 32];

   free(frame);
   return pixel;
}

#define MOVE_RED   0xffff0000
#define MOVE_BLUE  0xff0000ff
#define MOVE_BLACK 0xff000000

// A node can be flagged as changed before it gets its new parent, which then
// has to be drawn nonetheless.
EFL_START_TEST(evas_vg_node_moved_into_a_drawn_tree_is_drawn)
{
   Move_Scene s;
   Eo *shape, *container;

   // Never drawn, and not in any tree before.
   _move_scene_build(&s);
   shape = _move_square_add(NULL);
   efl_parent_set(shape, s.root[0]);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_RED);
   efl_gfx_color_set(shape, 0, 0, 255, 255);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_BLUE);
   efl_unref(shape);
   ecore_evas_free(s.ee);

   // A whole container that was never drawn.
   _move_scene_build(&s);
   container = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   _move_square_add(container);
   efl_parent_set(container, s.root[0]);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_RED);
   efl_unref(container);
   ecore_evas_free(s.ee);

   // Drawn by one object, then changed and moved to another before the next
   // frame.
   _move_scene_build(&s);
   shape = _move_square_add(s.root[0]);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_RED);
   efl_gfx_color_set(shape, 0, 0, 255, 255);
   efl_parent_set(shape, s.root[1]);
   ck_assert_uint_eq(_move_pixel(&s, 1), MOVE_BLUE);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_BLACK);
   ecore_evas_free(s.ee);

   // The same, unchanged: moved twice between two frames.
   _move_scene_build(&s);
   shape = _move_square_add(s.root[0]);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_RED);
   efl_parent_set(shape, s.root[1]);
   ck_assert_uint_eq(_move_pixel(&s, 1), MOVE_RED);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_BLACK);
   ecore_evas_free(s.ee);
}
EFL_END_TEST

EFL_START_TEST(evas_vg_node_removed_from_a_drawn_tree_is_not_drawn)
{
   Move_Scene s;
   Eo *shape, *container, *inner;
   Eina_Matrix3 away;

   _move_scene_build(&s);
   container = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, s.root[0]);
   inner = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, s.root[0]);
   shape = _move_square_add(container);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_RED);

   // Into a container which pushes it out of sight, then back out of it.
   eina_matrix3_identity(&away);
   eina_matrix3_translate(&away, 0, 64);
   efl_canvas_vg_node_transformation_set(inner, &away);
   efl_parent_set(shape, inner);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_BLACK);

   efl_parent_set(shape, container);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_RED);

   efl_del(shape);
   ck_assert_uint_eq(_move_pixel(&s, 0), MOVE_BLACK);

   ecore_evas_free(s.ee);
}
EFL_END_TEST

// A container used as a mask is drawn by the containers it masks, wherever it
// sits in the tree, so a change within it has to reach them.
typedef enum
{
   MASK_BESIDE_SOURCE,
   MASK_CHILD_OF_SOURCE,
   MASK_UNPARENTED,
   MASK_PLACES
} Mask_Place;

typedef struct
{
   Eo *vg, *root, *source, *mask, *shape, *grad;
} Mask_Nodes;

typedef struct
{
   Mask_Place place;
   Efl_Gfx_Vg_Composite_Method method;
} Mask_Scene;

typedef void (*Mask_Change)(Mask_Nodes *n);

static Eo *
_mask_rect_add(Eo *parent, int x, int y, int w, int h)
{
   Eo *shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, parent);

   efl_gfx_path_append_rect(shape, x, y, w, h, 0, 0);
   efl_gfx_color_set(shape, 255, 255, 255, 255);
   return shape;
}

// White seen through an opaque mask loses a rounding step or two.
static Eina_Bool
_mask_white(unsigned int pixel)
{
   return ((pixel & 0xff) >= 0xfa) && (((pixel >> 16) & 0xff) >= 0xfa);
}

// Nodes of a scene, without the mask relation between them yet.
static void
_mask_nodes_build(Evas *e, Mask_Place place, Mask_Nodes *n)
{
   Eo *bg;

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);

   n->vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_size_set(n->vg, EINA_SIZE2D(128, 128));
   efl_gfx_entity_visible_set(n->vg, EINA_TRUE);
   n->root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->vg);
   n->source = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->root);
   _mask_rect_add(n->source, 0, 0, 128, 128);

   switch (place)
     {
      case MASK_BESIDE_SOURCE:
        n->mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->root);
        break;
      case MASK_CHILD_OF_SOURCE:
        n->mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->source);
        break;
      default:
        n->mask = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
        break;
     }
   n->shape = _mask_rect_add(n->mask, 16, 16, 64, 64);
   n->grad = NULL;
}

static void
_mask_scene_build(Evas *e, const Mask_Scene *sc, Mask_Nodes *n)
{
   _mask_nodes_build(e, sc->place, n);
   efl_canvas_vg_node_comp_method_set(n->source, n->mask, sc->method);
   efl_canvas_vg_object_root_node_set(n->vg, n->root);
}

static void
_mask_scene_release(const Mask_Scene *sc, Mask_Nodes *n)
{
   if (sc->place == MASK_UNPARENTED) efl_unref(n->mask);
}

static void
_mask_color_change(Mask_Nodes *n)
{
   efl_gfx_color_set(n->shape, 128, 128, 128, 128);
}

static void
_mask_path_change(Mask_Nodes *n)
{
   efl_gfx_path_reset(n->shape);
   efl_gfx_path_append_rect(n->shape, 48, 48, 64, 64, 0, 0);
   efl_gfx_path_commit(n->shape);
}

static void
_mask_shape_transformation_change(Mask_Nodes *n)
{
   Eina_Matrix3 m;

   eina_matrix3_identity(&m);
   eina_matrix3_translate(&m, 32, 32);
   efl_canvas_vg_node_transformation_set(n->shape, &m);
}

static void
_mask_transformation_change(Mask_Nodes *n)
{
   Eina_Matrix3 m;

   eina_matrix3_identity(&m);
   eina_matrix3_translate(&m, 32, 32);
   efl_canvas_vg_node_transformation_set(n->mask, &m);
}

static void
_mask_child_add(Mask_Nodes *n)
{
   _mask_rect_add(n->mask, 96, 96, 24, 24);
}

static void
_mask_child_del(Mask_Nodes *n)
{
   efl_del(n->shape);
}

static void
_mask_child_hide(Mask_Nodes *n)
{
   efl_gfx_entity_visible_set(n->shape, EINA_FALSE);
}

static void
_mask_gradient_change(Mask_Nodes *n)
{
   static const Efl_Gfx_Gradient_Stop faded[] = {
      { 0.0, 64, 64, 64, 64 },
      { 1.0, 64, 64, 64, 64 },
   };

   efl_gfx_gradient_stop_set(n->grad, EINA_SLICE_C_ARRAY(faded));
}

static void
_mask_gradient_add(Mask_Nodes *n)
{
   static const Efl_Gfx_Gradient_Stop opaque[] = {
      { 0.0, 255, 255, 255, 255 },
      { 1.0, 255, 255, 255, 255 },
   };

   n->grad = _grad_add(n->mask, EINA_FALSE, opaque);
   efl_canvas_vg_shape_fill_set(n->shape, n->grad);
}

// Draw, apply @p change, draw again: the result has to be what a scene that
// had the change before its first frame looks like.
static void
_assert_mask_change_is_drawn(const Mask_Scene *sc, Mask_Change setup,
                             Mask_Change change, const char *what)
{
   unsigned int *before, *after, *fresh;
   Mask_Nodes n;
   Ecore_Evas *ee;

   ee = _grad_ecore_evas_new();
   _mask_scene_build(ecore_evas_get(ee), sc, &n);
   if (setup) setup(&n);
   before = _grad_frame(ee);
   change(&n);
   after = _grad_frame(ee);
   _mask_scene_release(sc, &n);
   ecore_evas_free(ee);

   ee = _grad_ecore_evas_new();
   _mask_scene_build(ecore_evas_get(ee), sc, &n);
   if (setup) setup(&n);
   change(&n);
   fresh = _grad_frame(ee);
   _mask_scene_release(sc, &n);
   ecore_evas_free(ee);

   ck_assert_msg(memcmp(before, fresh, 128 * 128 * 4),
                 "%s: place %d method %d: the change is not visible",
                 what, sc->place, sc->method);
   ck_assert_msg(!memcmp(after, fresh, 128 * 128 * 4),
                 "%s: place %d method %d: not redrawn",
                 what, sc->place, sc->method);
   free(before);
   free(after);
   free(fresh);
}

EFL_START_TEST(evas_vg_mask_change_is_drawn)
{
   static const Efl_Gfx_Vg_Composite_Method methods[] = {
      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA,
      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
      EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT,
   };
   Mask_Scene sc;
   unsigned int i;
   int place;

   for (place = 0; place < MASK_PLACES; place++)
     for (i = 0; i < EINA_C_ARRAY_LENGTH(methods); i++)
       {
          sc.place = place;
          sc.method = methods[i];
          _assert_mask_change_is_drawn(&sc, NULL, _mask_color_change, "color");
          _assert_mask_change_is_drawn(&sc, NULL, _mask_path_change, "path");
          _assert_mask_change_is_drawn(&sc, NULL, _mask_shape_transformation_change,
                                       "shape transformation");
          _assert_mask_change_is_drawn(&sc, NULL, _mask_transformation_change,
                                       "mask transformation");
          _assert_mask_change_is_drawn(&sc, NULL, _mask_child_add, "child added");
          _assert_mask_change_is_drawn(&sc, NULL, _mask_child_del, "child deleted");
          _assert_mask_change_is_drawn(&sc, NULL, _mask_child_hide, "child hidden");
          _assert_mask_change_is_drawn(&sc, _mask_gradient_add,
                                       _mask_gradient_change, "gradient");
       }
}
EFL_END_TEST

// The masks of masks may sit anywhere too: inside the one they stack on, as
// the loaders do, or beside it.
static void
_mask_stack_build(Mask_Nodes *n, Eo *parent, Efl_Gfx_Vg_Composite_Method method,
                  Eo **shape)
{
   Eo *stacked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, parent);

   *shape = _mask_rect_add(stacked, 16, 16, 32, 32);
   efl_canvas_vg_node_comp_method_set(n->mask, stacked, method);
}

static void
_assert_stacked_mask_change_is_drawn(Eina_Bool beside,
                                     Efl_Gfx_Vg_Composite_Method method)
{
   Mask_Scene sc = { MASK_BESIDE_SOURCE, EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA };
   unsigned int *before, *after, *fresh;
   Mask_Nodes n;
   Ecore_Evas *ee;
   Eo *shape;

   ee = _grad_ecore_evas_new();
   _mask_scene_build(ecore_evas_get(ee), &sc, &n);
   _mask_stack_build(&n, beside ? n.root : n.mask, method, &shape);
   before = _grad_frame(ee);
   efl_gfx_color_set(shape, 0, 0, 0, 0);
   after = _grad_frame(ee);
   ecore_evas_free(ee);

   ee = _grad_ecore_evas_new();
   _mask_scene_build(ecore_evas_get(ee), &sc, &n);
   _mask_stack_build(&n, beside ? n.root : n.mask, method, &shape);
   efl_gfx_color_set(shape, 0, 0, 0, 0);
   fresh = _grad_frame(ee);
   ecore_evas_free(ee);

   ck_assert_msg(memcmp(before, fresh, 128 * 128 * 4),
                 "beside %d method %d: the change is not visible", beside, method);
   ck_assert_msg(!memcmp(after, fresh, 128 * 128 * 4),
                 "beside %d method %d: not redrawn", beside, method);
   free(before);
   free(after);
   free(fresh);
}

EFL_START_TEST(evas_vg_stacked_mask_change_is_drawn)
{
   _assert_stacked_mask_change_is_drawn(EINA_FALSE,
                                        EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD);
   _assert_stacked_mask_change_is_drawn(EINA_TRUE,
                                        EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
}
EFL_END_TEST

// Two containers share a mask, then one of them goes away and the mask still
// changes. Mostly a valgrind test for what the mask remembers of its users.
EFL_START_TEST(evas_vg_shared_mask_change_is_drawn)
{
   Mask_Scene sc = { MASK_BESIDE_SOURCE, EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA };
   unsigned int *frame;
   Mask_Nodes n;
   Ecore_Evas *ee;
   Eo *second;

   ee = _grad_ecore_evas_new();
   _mask_scene_build(ecore_evas_get(ee), &sc, &n);
   second = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n.root);
   _mask_rect_add(second, 0, 0, 128, 128);
   efl_canvas_vg_node_comp_method_set(second, n.mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE);
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(32 * 128) + 32]));
   ck_assert(_mask_white(frame[(104 * 128) + 104]));
   free(frame);

   _mask_path_change(&n);
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(104 * 128) + 104]));
   ck_assert(_mask_white(frame[(32 * 128) + 32]));
   free(frame);

   efl_del(second);
   _mask_color_change(&n);
   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(32 * 128) + 32], 0xff000000);
   ck_assert_uint_eq(frame[(104 * 128) + 104] & 0xf0f0f0f0, 0xf0707070);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// A mask is an ordinary container again once nothing uses it, and is drawn
// with what changed in the meantime.
EFL_START_TEST(evas_vg_mask_without_user_is_drawn)
{
   Mask_Scene sc = { MASK_BESIDE_SOURCE, EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA };
   unsigned int *frame;
   Mask_Nodes n;
   Ecore_Evas *ee;

   ee = _grad_ecore_evas_new();
   _mask_scene_build(ecore_evas_get(ee), &sc, &n);
   free(_grad_frame(ee));

   // The source is out of the tree, and nobody draws the mask when it changes.
   efl_ref(n.source);
   efl_parent_set(n.source, NULL);
   efl_gfx_color_set(n.shape, 0, 255, 0, 255);
   free(_grad_frame(ee));

   efl_unref(n.source);
   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(32 * 128) + 32], 0xff00ff00);
   ck_assert_uint_eq(frame[(104 * 128) + 104], 0xff000000);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// A container already drawn as itself becomes a mask, and is replaced by
// another one.
EFL_START_TEST(evas_vg_mask_set_after_draw_is_drawn)
{
   unsigned int *frame;
   Mask_Nodes n;
   Ecore_Evas *ee;
   Eo *other;

   ee = _grad_ecore_evas_new();
   _mask_nodes_build(ecore_evas_get(ee), MASK_BESIDE_SOURCE, &n);
   other = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n.root);
   efl_gfx_color_set(_mask_rect_add(other, 96, 96, 24, 24), 255, 0, 0, 255);
   efl_gfx_color_set(n.source, 0, 0, 0, 0);
   efl_canvas_vg_object_root_node_set(n.vg, n.root);
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(32 * 128) + 32]));
   ck_assert_uint_eq(frame[(104 * 128) + 104], 0xffff0000);
   free(frame);

   efl_gfx_color_set(n.source, 255, 255, 255, 255);
   efl_canvas_vg_node_comp_method_set(n.source, n.mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(32 * 128) + 32]));
   ck_assert_uint_eq(frame[(8 * 128) + 8], 0xff000000);
   free(frame);

   efl_canvas_vg_node_comp_method_set(n.source, other,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(104 * 128) + 104]));
   // The former mask is drawn as itself again, over the source.
   ck_assert(_mask_white(frame[(32 * 128) + 32]));
   ck_assert_uint_eq(frame[(8 * 128) + 8], 0xff000000);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// The nodes the changes of what a tree draws apply to.
typedef struct
{
   Eo *group, *second;
} Paints_Nodes;

typedef void (*Paints_Change)(Paints_Nodes *n);

static void
_paints_show(Paints_Nodes *n)
{
   efl_gfx_entity_visible_set(n->second, EINA_TRUE);
}

static void
_paints_color(Paints_Nodes *n)
{
   efl_gfx_entity_visible_set(n->second, EINA_TRUE);
   efl_gfx_color_set(n->second, 0, 0, 0, 0);
   efl_gfx_color_set(n->second, 255, 255, 255, 255);
}

static void
_paints_add(Paints_Nodes *n)
{
   _vg_rect_add(n->group, EINA_RECT(24, 24, 32, 32));
}

// An image which is not transformed is stretched over all that is drawn.
static void
_paints_image(Paints_Nodes *n)
{
   static unsigned int pixels[] = {
      0xffffffff, 0xff000000,
      0xff000000, 0xffffffff
   };

   efl_canvas_vg_image_data_set(efl_add(EFL_CANVAS_VG_IMAGE_CLASS, n->group),
                                pixels, EINA_SIZE2D(2, 2));
}

typedef struct
{
   const char *name;
   Paints_Change setup, change;
   int alpha; // of the object
   int at; // its position on the canvas, both ways
} Paints_Case;

static unsigned int *
_paints_frame(const Paints_Case *c, Eina_Bool drawn_before)
{
   unsigned int *copy;
   Paints_Nodes n;
   Vg_Scene sc;

   _vg_scene_new(&sc, 64, 64);
   efl_gfx_color_set(sc.vg, c->alpha, c->alpha, c->alpha, c->alpha);
   efl_gfx_entity_position_set(sc.vg, EINA_POSITION2D(c->at, c->at));
   n.group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS,
                     efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root));
   _vg_rect_add(n.group, EINA_RECT(8, 8, 32, 32));
   n.second = _vg_rect_add(n.group, EINA_RECT(24, 24, 32, 32));
   efl_gfx_entity_visible_set(n.second, EINA_FALSE);
   if (c->setup) c->setup(&n);

   if (drawn_before) ecore_evas_manual_render(sc.ee);
   c->change(&n);
   ecore_evas_manual_render(sc.ee);

   copy = malloc(WIN_W * WIN_H * sizeof(int));
   ck_assert_ptr_nonnull(copy);
   memcpy(copy, ecore_evas_buffer_pixels_get(sc.ee), WIN_W * WIN_H * sizeof(int));
   ecore_evas_free(sc.ee);
   return copy;
}

// What is remembered of a tree between two draws follows its changes: a redraw
// gives what a scene which had the change from the start shows.
EFL_START_TEST(evas_vg_change_of_paints_is_drawn)
{
   // A single shape of a faded object needs no surface of its own, more of
   // them do. So does a stretched image reaching outside of the canvas.
   static const Paints_Case changes[] = {
      { "node shown", NULL, _paints_show, 128, VG_SCENE_AT },
      { "node color", NULL, _paints_color, 128, VG_SCENE_AT },
      { "node added", NULL, _paints_add, 128, VG_SCENE_AT },
      { "image added", NULL, _paints_image, 255, -16 },
   };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(changes); i++)
     {
        unsigned int *after, *fresh;

        after = _paints_frame(&changes[i], EINA_TRUE);
        fresh = _paints_frame(&changes[i], EINA_FALSE);
        ck_assert_msg(!memcmp(after, fresh, WIN_W * WIN_H * sizeof(int)),
                      "%s: not drawn as from the start", changes[i].name);
        free(after);
        free(fresh);
     }
}
EFL_END_TEST

// The edges of a masked gradient shape are antialiased as those of a solid one.
EFL_START_TEST(evas_vg_masked_gradient_edges_are_antialiased)
{
   unsigned int m;

   for (m = 0; m < EINA_C_ARRAY_LENGTH(_vg_mask_methods); m++)
     {
        static unsigned int solid[WIN_W * WIN_H];
        const unsigned int *pixels;
        int gradient, i;

        for (gradient = 0; gradient < 2; gradient++)
          {
             Vg_Scene sc;
             Eo *target, *masked, *shape;

             _vg_scene_new(&sc, 64, 64);
             target = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
             // a mask that lets the whole content through
             _vg_rect_add(target, _vg_method_is_inverse(_vg_mask_methods[m]) ?
                          EINA_RECT(80, 80, 8, 8) : EINA_RECT(0, 0, 64, 64));
             masked = _vg_masked_add(sc.root, target, _vg_mask_methods[m]);
             shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, masked);
             efl_gfx_path_append_rect(shape, 4.5, 4.25, 47.25, 48, 0, 0);
             efl_gfx_color_set(shape, 255, 255, 255, 255);
             if (gradient)
               {
                  static const Efl_Gfx_Gradient_Stop white[] = {
                     { 0.0, 255, 255, 255, 255 }, { 1.0, 255, 255, 255, 255 }
                  };
                  Eo *grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, masked);

                  efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(white));
                  efl_gfx_gradient_linear_end_set(grad, 64, 64);
                  efl_canvas_vg_shape_fill_set(shape, grad);
               }

             ecore_evas_manual_render(sc.ee);
             pixels = ecore_evas_buffer_pixels_get(sc.ee);
             ck_assert_ptr_nonnull(pixels);
             if (!gradient)
               memcpy(solid, pixels, sizeof(solid));
             else
               for (i = 0; i < WIN_W * WIN_H; i++)
                 ck_assert_msg(abs((int)(pixels[i] & 0xff) - (int)(solid[i] & 0xff)) <= 1,
                               "method %d: %08x instead of %08x at %d,%d",
                               _vg_mask_methods[m], pixels[i], solid[i], i % WIN_W, i / WIN_W);
             ecore_evas_free(sc.ee);
          }
     }
}
EFL_END_TEST

// Interpolating between gradients without stops leaves none, and nothing freed
// twice when the gradient that had stops goes away.
EFL_START_TEST(evas_vg_gradient_interpolate_without_stops)
{
   const Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, 255, 0, 0, 255 },
      { 1.0, 0, 0, 255, 255 }
   };
   Ecore_Evas *ee;
   Eo *vg, *root, *from, *to, *grad;
   Eina_Slice got;

   ee = ecore_evas_buffer_new(32, 32);
   ck_assert_ptr_nonnull(ee);
   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   from = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   to = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(stops));

   ck_assert(efl_gfx_path_interpolate(grad, from, to, 0.5));
   got = efl_gfx_gradient_stop_get(grad);
   ck_assert_ptr_null(got.mem);
   ck_assert_uint_eq(got.len, 0);

   efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(stops));
   efl_gfx_gradient_stop_set(grad, (Eina_Slice){ 0 });
   got = efl_gfx_gradient_stop_get(grad);
   ck_assert_ptr_null(got.mem);
   ck_assert_uint_eq(got.len, 0);

   ecore_evas_free(ee);
}
EFL_END_TEST

// Interpolating gives a gradient the stops of the two ends, however many it
// had itself.
EFL_START_TEST(evas_vg_gradient_interpolate_changes_stop_count)
{
   static const Efl_Gfx_Gradient_Stop many[8] = { { 0.0, 255, 255, 255, 255 } };
   const Efl_Gfx_Gradient_Stop black[] = {
      { 0.0, 0, 0, 0, 255 }, { 1.0, 0, 0, 0, 255 }
   };
   const Efl_Gfx_Gradient_Stop white[] = {
      { 0.0, 254, 254, 254, 255 }, { 1.0, 254, 254, 254, 255 }
   };
   const unsigned int before[] = { 8, 2, 0 };
   Ecore_Evas *ee;
   Eo *vg, *root, *from, *to;
   unsigned int k, i;

   ee = ecore_evas_buffer_new(32, 32);
   ck_assert_ptr_nonnull(ee);
   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   from = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   efl_gfx_gradient_stop_set(from, EINA_SLICE_C_ARRAY(black));
   to = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
   efl_gfx_gradient_stop_set(to, EINA_SLICE_C_ARRAY(white));

   for (k = 0; k < EINA_C_ARRAY_LENGTH(before); k++)
     {
        Eo *grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
        const Efl_Gfx_Gradient_Stop *stops;
        Eina_Slice got;
        int sum = 0;

        efl_gfx_gradient_stop_set(grad, EINA_SLICE_N(many, before[k]));
        ck_assert(efl_gfx_path_interpolate(grad, from, to, 0.5));
        got = efl_gfx_gradient_stop_get(grad);
        stops = got.mem;
        // every stop handed back has to be readable
        for (i = 0; i < EINA_SLICE_COUNT(got, Efl_Gfx_Gradient_Stop); i++)
          sum += stops[i].r;
        ck_assert_uint_eq(EINA_SLICE_COUNT(got, Efl_Gfx_Gradient_Stop), 2);
        ck_assert_int_eq(sum, 2 * 127);
     }

   ecore_evas_free(ee);
}
EFL_END_TEST

// The mask buffer is built for the area of whoever draws it: an object whose
// surface is rendered again must not keep the one built for another object.
EFL_START_TEST(evas_vg_mask_shared_by_two_objects)
{
   const char *old_env = getenv("EVAS_SURFACE_CACHE_SIZE");
   char prev[64] = "";
   Eo *mask, *vg[2], *shape[2], *bg;
   unsigned int *frame;
   Ecore_Evas *ee;
   int i;

   if (old_env) snprintf(prev, sizeof(prev), "%s", old_env);
   setenv("EVAS_SURFACE_CACHE_SIZE", "1", 1);
   ee = _grad_ecore_evas_new();
   bg = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);

   mask = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   _mask_rect_add(mask, 0, 0, 30, 60);
   for (i = 0; i < 2; i++)
     {
        Eo *root, *masked;

        vg[i] = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, ecore_evas_get(ee));
        efl_gfx_entity_position_set(vg[i], EINA_POSITION2D(64 * i, 0));
        efl_gfx_entity_size_set(vg[i], EINA_SIZE2D(60, 60));
        efl_gfx_entity_visible_set(vg[i], EINA_TRUE);
        root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg[i]);
        masked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        efl_canvas_vg_node_comp_method_set(masked, mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        shape[i] = _mask_rect_add(masked, 0, 0, 60, 60);
        efl_canvas_vg_object_root_node_set(vg[i], root);
     }
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(32 * 128) + 15]));
   ck_assert_uint_eq(frame[(32 * 128) + 45], 0xff000000);
   ck_assert(_mask_white(frame[(32 * 128) + 79]));
   ck_assert_uint_eq(frame[(32 * 128) + 109], 0xff000000);
   free(frame);

   efl_gfx_path_reset(shape[0]);
   efl_gfx_path_append_rect(shape[0], 0, 0, 40, 50, 0, 0);
   efl_gfx_path_commit(shape[0]);
   free(_grad_frame(ee));

   efl_gfx_entity_position_set(vg[1], EINA_POSITION2D(64, 64));
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(96 * 128) + 79]));
   ck_assert_uint_eq(frame[(96 * 128) + 109], 0xff000000);
   free(frame);

   efl_unref(mask);
   ecore_evas_free(ee);
   if (prev[0]) setenv("EVAS_SURFACE_CACHE_SIZE", prev, 1);
   else         unsetenv("EVAS_SURFACE_CACHE_SIZE");
}
EFL_END_TEST

// A mask with a mask of its own is built from both. Its buffer is made again
// when the drawn area changes, and the shapes of the second mask go into the
// new one.
EFL_START_TEST(evas_vg_stacked_mask_survives_growth)
{
   Mask_Scene sc = { MASK_BESIDE_SOURCE, EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA };
   unsigned int *after, *fresh;
   Mask_Nodes n;
   Ecore_Evas *ee;
   Eo *shape, *grow;
   int i;

   for (i = 0; i < 2; i++)
     {
        ee = _grad_ecore_evas_new();
        _mask_scene_build(ecore_evas_get(ee), &sc, &n);
        _mask_stack_build(&n, n.mask, EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT,
                          &shape);
        grow = _mask_rect_add(n.source, 0, 0, i ? 200 : 128, i ? 200 : 128);
        if (!i)
          {
             free(_grad_frame(ee));
             efl_gfx_path_reset(grow);
             efl_gfx_path_append_rect(grow, 0, 0, 200, 200, 0, 0);
             efl_gfx_path_commit(grow);
             after = _grad_frame(ee);
          }
        else
          fresh = _grad_frame(ee);
        ecore_evas_free(ee);
     }
   ck_assert(!memcmp(after, fresh, 128 * 128 * 4));
   free(after);
   free(fresh);
}
EFL_END_TEST

// A masked group inside another one: what the outer one passes down to it is
// part of its mask too.
static void
_mask_under_parent_build(Evas *e, Mask_Nodes *n)
{
   Eo *parent, *outer;

   _mask_nodes_build(e, MASK_BESIDE_SOURCE, n);
   // Holds the drawn area still while the parent moves.
   efl_gfx_color_set(_mask_rect_add(n->root, -64, -64, 320, 320), 0, 0, 96, 255);
   outer = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->root);
   _mask_rect_add(outer, -64, -64, 320, 320);
   parent = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, n->root);
   efl_parent_set(n->source, parent);
   efl_canvas_vg_node_comp_method_set(n->source, n->mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   efl_canvas_vg_node_comp_method_set(parent, outer,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   efl_canvas_vg_object_root_node_set(n->vg, n->root);
}

static void
_mask_parent_transformation_change(Mask_Nodes *n)
{
   Eina_Matrix3 m;

   eina_matrix3_identity(&m);
   eina_matrix3_translate(&m, 40, 24);
   efl_canvas_vg_node_transformation_set(efl_parent_get(n->source), &m);
}

static void
_mask_parent_color_change(Mask_Nodes *n)
{
   efl_gfx_color_set(efl_parent_get(n->source), 128, 128, 128, 128);
}

EFL_START_TEST(evas_vg_mask_follows_parent)
{
   const Mask_Change changes[] = {
      _mask_parent_transformation_change,
      _mask_parent_color_change
   };
   unsigned int *before, *after, *fresh;
   unsigned int i;
   Mask_Nodes n;
   Ecore_Evas *ee;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(changes); i++)
     {
        ee = _grad_ecore_evas_new();
        _mask_under_parent_build(ecore_evas_get(ee), &n);
        before = _grad_frame(ee);
        changes[i](&n);
        after = _grad_frame(ee);
        ecore_evas_free(ee);

        ee = _grad_ecore_evas_new();
        _mask_under_parent_build(ecore_evas_get(ee), &n);
        changes[i](&n);
        fresh = _grad_frame(ee);
        ecore_evas_free(ee);

        ck_assert_msg(memcmp(before, fresh, 128 * 128 * 4),
                      "change %u is not visible", i);
        ck_assert_msg(!memcmp(after, fresh, 128 * 128 * 4),
                      "change %u is not redrawn", i);
        free(before);
        free(after);
        free(fresh);
     }
}
EFL_END_TEST

// The method of a mask can be changed, and the mask removed.
EFL_START_TEST(evas_vg_mask_method_change_and_removal)
{
   Mask_Scene sc = { MASK_BESIDE_SOURCE, EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA };
   unsigned int *frame;
   Mask_Nodes n;
   Ecore_Evas *ee;

   ee = _grad_ecore_evas_new();
   _mask_scene_build(ecore_evas_get(ee), &sc, &n);
   free(_grad_frame(ee));

   efl_canvas_vg_node_comp_method_set(n.source, n.mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE);
   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(32 * 128) + 32], 0xff000000);
   ck_assert(_mask_white(frame[(104 * 128) + 104]));
   free(frame);

   efl_gfx_color_set(n.source, 255, 255, 255, 255);
   efl_canvas_vg_node_comp_method_set(n.source, NULL,
                                      EFL_GFX_VG_COMPOSITE_METHOD_NONE);
   efl_gfx_color_set(n.shape, 0, 255, 0, 255);
   frame = _grad_frame(ee);
   // Nothing masks the source, and the former mask is drawn over it again.
   ck_assert_uint_eq(frame[(32 * 128) + 32], 0xff00ff00);
   ck_assert(_mask_white(frame[(104 * 128) + 104]));
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// Without it, what the vector object leaves alone is whatever was in memory.
static void
_black_background_add(Evas *e)
{
   Eo *bg = evas_object_rectangle_add(e);

   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, 128, 128);
   evas_object_show(bg);
}

// The renderers apply the transformations of the parents to the path of a
// shape only, and nothing for the position of a container.
typedef enum
{
   PLACE_CONTAINER_MOVED,
   PLACE_SHAPE_MOVED_UNDER_SCALE,
   PLACE_ROOT_SHAPE_MOVED,
   PLACE_ROOT_SHAPE_STROKED
} Drawn_Place;

static void
_drawn_place_check(Drawn_Place place)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *shape, *group = NULL;
   Eina_Matrix3 m;
   unsigned int *frame;
   int x = 20, y = 20;

   _black_background_add(e);
   vg = evas_object_vg_add(e);
   evas_object_geometry_set(vg, 0, 0, 128, 128);
   evas_object_show(vg);

   if ((place == PLACE_ROOT_SHAPE_MOVED) || (place == PLACE_ROOT_SHAPE_STROKED))
     {
        root = shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
        efl_gfx_path_append_rect(shape, 16, 16, 8, 8, 0, 0);
     }
   else
     {
        root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
        group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, group);
        efl_gfx_path_append_rect(shape, 16, 16, 8, 8, 0, 0);
     }
   efl_gfx_color_set(shape, 255, 255, 255, 255);

   switch (place)
     {
      case PLACE_CONTAINER_MOVED:
        efl_canvas_vg_node_origin_set(group, 64, 64);
        break;
      case PLACE_SHAPE_MOVED_UNDER_SCALE:
        efl_canvas_vg_node_origin_set(shape, 20, 20);
        eina_matrix3_identity(&m);
        eina_matrix3_scale(&m, 4, 4);
        efl_canvas_vg_node_transformation_set(root, &m);
        x = 90;
        y = 90;
        break;
      case PLACE_ROOT_SHAPE_MOVED:
        efl_canvas_vg_node_origin_set(shape, 64, 64);
        x = 84;
        y = 84;
        break;
      case PLACE_ROOT_SHAPE_STROKED:
        efl_gfx_shape_stroke_width_set(shape, 16);
        efl_gfx_shape_stroke_color_set(shape, 255, 255, 255, 255);
        x = 10;
        y = 20;
        break;
     }
   efl_canvas_vg_object_root_node_set(vg, root);

   frame = _grad_frame(ee);
   ck_assert_msg(_mask_white(frame[(y * 128) + x]),
                 "place %d: nothing drawn at %d,%d", place, x, y);
   free(frame);
   ecore_evas_free(ee);
}

EFL_START_TEST(evas_vg_transformed_tree_is_drawn_whole)
{
   _drawn_place_check(PLACE_CONTAINER_MOVED);
   _drawn_place_check(PLACE_SHAPE_MOVED_UNDER_SCALE);
   _drawn_place_check(PLACE_ROOT_SHAPE_MOVED);
   _drawn_place_check(PLACE_ROOT_SHAPE_STROKED);
}
EFL_END_TEST

// Content far outside of the object must not make the drawn area too large to
// allocate, and what is left out has to show up once the object reaches it.
EFL_START_TEST(evas_vg_content_outside_of_object)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *shape;
   unsigned int *frame;

   _black_background_add(e);
   vg = evas_object_vg_add(e);
   evas_object_geometry_set(vg, 0, 0, 64, 64);
   evas_object_show(vg);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   shape = _mask_rect_add(root, 40, 40, 10, 10);
   _mask_rect_add(root, 70000, 70000, 10, 10);
   efl_canvas_vg_object_root_node_set(vg, root);

   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(45 * 128) + 45]));
   free(frame);

   evas_object_resize(vg, 32, 32);
   free(_grad_frame(ee));
   efl_gfx_color_set(shape, 255, 0, 0, 255);
   free(_grad_frame(ee));
   evas_object_resize(vg, 64, 64);
   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(45 * 128) + 45], 0xffff0000);
   free(frame);

   evas_object_resize(vg, 44, 44);
   free(_grad_frame(ee));
   evas_object_resize(vg, 64, 64);
   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(48 * 128) + 48], 0xffff0000);
   free(frame);

   ecore_evas_free(ee);
}
EFL_END_TEST

// The shapes of stacked masks are combined in the order of the children, which
// a duplicate has to keep: here the first mask adds its shape before the second
// one, a child of it, subtracts its own.
EFL_START_TEST(evas_vg_duplicate_keeps_the_mask_order)
{
   const Eina_Rect content = EINA_RECT(0, 0, 64, 64);
   Vg_Scene sc;
   Eo *group, *base, *first, *second, *dup;

   _vg_scene_new(&sc, 64, 64);
   group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, sc.root);
   _vg_rect_add(group, content);
   base = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, group);
   efl_canvas_vg_node_comp_method_set(group, base,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   first = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, base);
   _vg_rect_add(first, EINA_RECT(0, 0, 40, 64));
   efl_canvas_vg_node_comp_method_set(base, first,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD);
   second = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, first);
   _vg_rect_add(second, EINA_RECT(20, 0, 44, 64));
   efl_canvas_vg_node_comp_method_set(first, second,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT);

   dup = efl_duplicate(sc.root);
   efl_canvas_vg_object_root_node_set(sc.vg, dup);
   _vg_frame_check(&sc, &content, 1, EINA_RECT(0, 0, 20, 64), EINA_FALSE, 255,
                   "duplicated add and subtract");

   efl_unref(dup);
   ecore_evas_free(sc.ee);
}
EFL_END_TEST

// An intersect mask which lies outside of the object still hides all of it.
EFL_START_TEST(evas_vg_intersect_mask_outside_of_object)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *source, *base, *mask;
   unsigned int *frame;

   _black_background_add(e);
   vg = evas_object_vg_add(e);
   evas_object_geometry_set(vg, 0, 0, 64, 64);
   evas_object_show(vg);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   source = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   _mask_rect_add(source, 0, 0, 64, 64);
   // The masks stacked the way the lottie loader does it.
   base = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, source);
   efl_canvas_vg_node_comp_method_set(source, base,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, base);
   _mask_rect_add(mask, 200, 200, 10, 10);
   efl_canvas_vg_node_comp_method_set(base, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT);
   efl_canvas_vg_object_root_node_set(vg, root);

   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(32 * 128) + 32], 0xff000000);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// Changes of a tree of which nothing was inside of its object are not to be
// lost when the object is moved, resized or hidden before them.
typedef enum
{
   SLIDE_AFTER_MOVE,
   SLIDE_AFTER_RESIZE,
   SLIDE_WHILE_HIDDEN
} Slide_In;

static void
_slide_in_check(Slide_In how)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *shape;
   unsigned int *frame;

   _black_background_add(e);
   vg = evas_object_vg_add(e);
   evas_object_geometry_set(vg, 0, 0, 64, 64);
   evas_object_show(vg);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   shape = _mask_rect_add(root, 100, 100, 10, 10);
   efl_canvas_vg_object_root_node_set(vg, root);
   free(_grad_frame(ee));

   if (how == SLIDE_AFTER_MOVE) evas_object_move(vg, 1, 0);
   else if (how == SLIDE_AFTER_RESIZE) evas_object_resize(vg, 60, 60);
   else evas_object_hide(vg);
   efl_gfx_path_reset(shape);
   efl_gfx_path_append_rect(shape, 10, 10, 20, 20, 0, 0);
   efl_gfx_path_commit(shape);
   if (how == SLIDE_WHILE_HIDDEN)
     {
        free(_grad_frame(ee));
        evas_object_show(vg);
     }

   frame = _grad_frame(ee);
   ck_assert_msg(_mask_white(frame[(20 * 128) + 20]), "change %d is lost", how);
   free(frame);
   ecore_evas_free(ee);
}

EFL_START_TEST(evas_vg_content_slides_into_object)
{
   Ecore_Evas *ee;
   Eo *vg, *root;
   Eina_Matrix3 m;
   unsigned int *frame;
   int i;

   _slide_in_check(SLIDE_AFTER_MOVE);
   _slide_in_check(SLIDE_AFTER_RESIZE);
   _slide_in_check(SLIDE_WHILE_HIDDEN);

   // The object and its content both move at every frame.
   ee = _grad_ecore_evas_new();
   _black_background_add(ecore_evas_get(ee));
   vg = evas_object_vg_add(ecore_evas_get(ee));
   evas_object_geometry_set(vg, 0, 0, 40, 40);
   evas_object_show(vg);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   _mask_rect_add(root, 0, 0, 20, 20);
   efl_canvas_vg_object_root_node_set(vg, root);
   for (i = 0; i <= 12; i++)
     {
        evas_object_move(vg, i, 0);
        eina_matrix3_identity(&m);
        eina_matrix3_translate(&m, 60 - (i * 5), 5);
        efl_canvas_vg_node_transformation_set(root, &m);
        free(_grad_frame(ee));
     }
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(10 * 128) + 20]));
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// The intersect mask of a mask which belongs to another vector object, and
// lies outside of the one it masks.
EFL_START_TEST(evas_vg_intersect_mask_of_another_object)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *other, *root, *other_root, *source, *base, *mask;
   unsigned int *frame;

   _black_background_add(e);
   // Drawn first: the object which owns the masks has to be.
   other = evas_object_vg_add(e);
   evas_object_geometry_set(other, 0, 0, 1, 1);
   evas_object_show(other);
   other_root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, other);
   efl_canvas_vg_object_root_node_set(other, other_root);
   vg = evas_object_vg_add(e);
   evas_object_geometry_set(vg, 0, 0, 64, 64);
   evas_object_show(vg);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   efl_canvas_vg_object_root_node_set(vg, root);

   source = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   _mask_rect_add(source, 0, 0, 64, 64);
   _mask_rect_add(root, 200, 200, 20, 20);
   base = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, other_root);
   _mask_rect_add(base, 0, 0, 64, 64);
   mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, base);
   _mask_rect_add(mask, 200, 200, 10, 10);
   efl_canvas_vg_node_comp_method_set(base, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT);
   efl_canvas_vg_node_comp_method_set(source, base,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);

   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(32 * 128) + 32], 0xff000000);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// Masks stacked in a loop mean nothing, but drawing them has to end.
EFL_START_TEST(evas_vg_mask_stack_loop)
{
   const Efl_Gfx_Vg_Composite_Method add = EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD;
   Eo *vg, *root, *group, *first, *second;
   unsigned int *frame;
   Ecore_Evas *ee;
   int itself;

   for (itself = 0; itself < 2; itself++)
     {
        ee = _grad_ecore_evas_new();
        _black_background_add(ecore_evas_get(ee));
        vg = evas_object_vg_add(ecore_evas_get(ee));
        evas_object_geometry_set(vg, 0, 0, 128, 128);
        evas_object_show(vg);
        root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
        efl_canvas_vg_object_root_node_set(vg, root);
        group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        _mask_rect_add(group, 0, 0, 64, 64);
        first = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        _mask_rect_add(first, 0, 0, 40, 64);
        second = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        _mask_rect_add(second, 20, 0, 40, 64);
        _mask_rect_add(root, 100, 100, 20, 20);
        efl_canvas_vg_node_comp_method_set(group, first,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        efl_canvas_vg_node_comp_method_set(first, itself ? first : second, add);
        if (!itself) efl_canvas_vg_node_comp_method_set(second, first, add);

        frame = _grad_frame(ee);
        ck_assert(_mask_white(frame[(110 * 128) + 110]));
        free(frame);
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

// A mask which contains what it masks means nothing either, and setting it, or
// moving a group into its mask, has to end as well.
EFL_START_TEST(evas_vg_mask_contains_what_it_masks)
{
   const Efl_Gfx_Vg_Composite_Method matte =
      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA;
   Eo *vg, *root, *group, *mask, *other, *other_mask;
   unsigned int *frame;
   Ecore_Evas *ee;
   int i;

   for (i = 0; i < 4; i++)
     {
        ee = _grad_ecore_evas_new();
        _black_background_add(ecore_evas_get(ee));
        vg = evas_object_vg_add(ecore_evas_get(ee));
        evas_object_geometry_set(vg, 0, 0, 128, 128);
        evas_object_show(vg);
        root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
        efl_canvas_vg_object_root_node_set(vg, root);
        _mask_rect_add(root, 100, 100, 20, 20);
        mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        _mask_rect_add(mask, 0, 0, 40, 64);
        switch (i)
          {
           case 0: // directly
              group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, mask);
              efl_canvas_vg_node_comp_method_set(group, mask, matte);
              break;

           case 1: // two levels down
              group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, mask);
              group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, group);
              efl_canvas_vg_node_comp_method_set(group, mask, matte);
              break;

           case 2: // once it was drawn
              group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
              efl_canvas_vg_node_comp_method_set(group, mask, matte);
              free(_grad_frame(ee));
              efl_parent_set(group, mask);
              break;

           default: // through another mask
              other_mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
              _mask_rect_add(other_mask, 20, 0, 40, 64);
              group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, mask);
              other = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, other_mask);
              _mask_rect_add(other, 0, 0, 64, 64);
              efl_canvas_vg_node_comp_method_set(group, other_mask, matte);
              efl_canvas_vg_node_comp_method_set(other, mask, matte);
              break;
          }
        _mask_rect_add(group, 0, 0, 64, 64);

        frame = _grad_frame(ee);
        ck_assert(_mask_white(frame[(110 * 128) + 110]));
        free(frame);
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

// An image without transformation is stretched over what is drawn, whatever was
// drawn before.
EFL_START_TEST(evas_vg_image_is_stretched_over_what_is_drawn)
{
   static unsigned int red[64 * 64];
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *image;
   unsigned int *frame;
   int i;

   for (i = 0; i < 64 * 64; i++)
     {
        red[i] = 0xffff0000;
     }

   _black_background_add(e);
   vg = evas_object_vg_add(e);
   evas_object_geometry_set(vg, 16, 16, 64, 64);
   evas_object_show(vg);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   _mask_rect_add(root, 0, 0, 48, 48);
   image = efl_add(EFL_CANVAS_VG_IMAGE_CLASS, root);
   efl_canvas_vg_image_data_set(image, red, EINA_SIZE2D(64, 64));
   efl_gfx_color_set(image, 255, 255, 255, 255);
   efl_canvas_vg_object_root_node_set(vg, root);

   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(20 * 128) + 20], 0xffff0000);
   ck_assert_uint_eq(frame[(60 * 128) + 60], 0xffff0000);
   ck_assert_uint_eq(frame[(72 * 128) + 72], 0xff000000);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

// An image without transformation is stretched over what is drawn, also in a
// mask outside of the tree: that area must then not shrink to the object.
EFL_START_TEST(evas_vg_stretched_image_in_a_mask)
{
   static const unsigned int half[2] = { 0xffffffff, 0x00000000 };
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *first, *rect, *source, *mask, *image;
   unsigned int *frame;
   Eina_Matrix3 m;

   _black_background_add(e);
   vg = evas_object_vg_add(e);
   evas_object_geometry_set(vg, 0, 0, 64, 64);
   evas_object_show(vg);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   // Ector sizes such an image from the buffer it drew into last: build a mask
   // ahead of the one which has it.
   first = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   rect = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   _mask_rect_add(rect, 0, 0, 4, 4);
   efl_canvas_vg_node_comp_method_set(first, rect,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   source = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   _mask_rect_add(source, 0, 0, 64, 64);
   _mask_rect_add(root, 190, 190, 10, 10);
   mask = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   image = efl_add(EFL_CANVAS_VG_IMAGE_CLASS, mask);
   efl_canvas_vg_image_data_set(image, (void *)half, EINA_SIZE2D(2, 1));
   efl_gfx_color_set(image, 255, 255, 255, 255);
   efl_canvas_vg_node_comp_method_set(source, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   efl_canvas_vg_object_root_node_set(vg, root);

   // Over the 200 pixels of the tree, the opaque half covers the object.
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(32 * 128) + 48]));
   free(frame);

   // A transformation of what is masked does not apply to its mask.
   eina_matrix3_identity(&m);
   eina_matrix3_scale(&m, 2.0, 2.0);
   efl_canvas_vg_node_transformation_set(source, &m);
   frame = _grad_frame(ee);
   ck_assert(_mask_white(frame[(32 * 128) + 48]));
   free(frame);
   efl_unref(mask);
   ecore_evas_free(ee);
}
EFL_END_TEST

static Eo *
_vg_tree_add(Evas *e, Eina_Rect geometry, Eo **root)
{
   Eo *vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);

   efl_gfx_entity_geometry_set(vg, geometry);
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   *root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   efl_canvas_vg_object_root_node_set(vg, *root);
   return vg;
}

static Eo *
_vg_disc_add(Eo *parent, int x, int y, int radius, int r, int g, int b)
{
   Eo *shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, parent);

   efl_gfx_path_append_circle(shape, x, y, radius);
   efl_gfx_color_set(shape, r, g, b, 255);
   return shape;
}

// A map draws the object into a surface of its own first.
static void
_flat_map_set(Eo *vg)
{
   Evas_Map *map = evas_map_new(4);

   evas_map_util_points_populate_from_object(map, vg);
   evas_map_smooth_set(map, EINA_FALSE);
   evas_object_map_set(vg, map);
   evas_object_map_enable_set(vg, EINA_TRUE);
   evas_map_free(map);
}

// A mapped object is drawn into a surface of its own, once for each rectangle to
// update.  Rendering asynchronously, the render thread may still be reading that
// surface for the previous rectangle: it must not be drawn again under it.
EFL_START_TEST(evas_vg_async_map_with_several_updates)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *shape = NULL, *busy, *corner;
   const unsigned int *pixels;
   int i, step;

   ecore_evas_resize(ee, 512, 512);
   busy = evas_object_rectangle_add(e);
   evas_object_color_set(busy, 0, 0, 0, 255);
   evas_object_geometry_set(busy, 0, 0, 512, 512);
   evas_object_show(busy);
   // Keeps the render thread from reaching the surface too early.
   for (i = 0; i < 32; i++)
     {
        busy = evas_object_rectangle_add(e);
        evas_object_color_set(busy, 0, 0, 0, 1);
        evas_object_geometry_set(busy, 0, 0, 512, 512);
        evas_object_show(busy);
     }
   vg = _vg_tree_add(e, EINA_RECT(0, 0, 256, 256), &root);
   for (i = 0; i < 64; i++)
     {
        shape = _vg_disc_add(root, 128, 128, 126, 0, 0, 255);
     }
   _flat_map_set(vg);
   // Changes a corner of the object, which is updated after all of it.
   corner = evas_object_rectangle_add(e);
   evas_object_geometry_set(corner, 224, 224, 288, 288);
   evas_object_show(corner);
   free(_grad_frame(ee));

   for (step = 0; step < 64; step++)
     {
        const int blue = (step % 2) ? 255 : 200;

        efl_gfx_color_set(shape, 0, 0, blue, 255);
        evas_object_color_set(corner, step, step, step, 255);
        evas_render_async(e);
        evas_sync(e);
        pixels = ecore_evas_buffer_pixels_get(ee);
        for (i = 40; i < 216; i += 4)
          {
             ck_assert_uint_eq(pixels[(i * 512) + 128], 0xff000000 | blue);
             ck_assert_uint_eq(pixels[(128 * 512) + i], 0xff000000 | blue);
             ck_assert_uint_eq(pixels[(i * 512) + i], 0xff000000 | blue);
          }
     }
   ecore_evas_free(ee);
}
EFL_END_TEST

// Queued on the render thread, keeps it from reaching the next commands.
static void
_render_thread_delay(void *data)
{
   usleep((uintptr_t)data);
}

// A mapped object and a proxy of it.  The proxy draws the map surface of its
// source synchronously, also within an asynchronous frame.
static unsigned int *
_proxy_of_map_frame(Eina_Bool async, unsigned int delay)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   unsigned int *frame;
   Eo *bg, *vg, *root, *proxy;
   int i;

   ecore_evas_resize(ee, 256, 256);
   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 10, 200, 30, 255);
   evas_object_geometry_set(bg, 0, 0, 256, 256);
   evas_object_show(bg);
   vg = _vg_tree_add(e, EINA_RECT(20, 20, 100, 100), &root);
   for (i = 0; i < 40; i++)
     {
        _vg_disc_add(root, 50, 50, 45, 250, i, 0);
     }
   _flat_map_set(vg);
   proxy = evas_object_image_filled_add(e);
   evas_object_image_source_set(proxy, vg);
   evas_object_geometry_set(proxy, 130, 130, 100, 100);
   evas_object_show(proxy);

   frame = malloc(256 * 256 * 4);
   ck_assert_ptr_nonnull(frame);
   if (async)
     {
        evas_thread_queue_flush(_render_thread_delay, (void *)(uintptr_t)delay);
        evas_render_async(e);
        evas_sync(e);
     }
   else ecore_evas_manual_render(ee);
   memcpy(frame, ecore_evas_buffer_pixels_get(ee), 256 * 256 * 4);
   ecore_evas_free(ee);
   return frame;
}

EFL_START_TEST(evas_vg_async_proxy_of_a_mapped_object)
{
   unsigned int *sync = _proxy_of_map_frame(EINA_FALSE, 0);
   unsigned int *async;
   int i;

   // The render thread has to come while the surface is drawn for the proxy.
   for (i = 0; i < 40; i++)
     {
        async = _proxy_of_map_frame(EINA_TRUE, i * 250);
        ck_assert_int_eq(memcmp(sync, async, 256 * 256 * 4), 0);
        free(async);
     }
   free(sync);
}
EFL_END_TEST

static Eina_Lock _released_lock;
static Eina_Bool _released = EINA_FALSE;

static void
_released_set(Eina_Bool released)
{
   eina_lock_take(&_released_lock);
   _released = released;
   eina_lock_release(&_released_lock);
}

// Holds the render thread until the application released something.  Not for
// ever: releasing may itself wait for the render thread.
static void
_render_thread_released_wait(void *data EINA_UNUSED)
{
   Eina_Bool released = EINA_FALSE;
   int i;

   for (i = 0; (i < 150) && (!released); i++)
     {
        usleep(1000);
        eina_lock_take(&_released_lock);
        released = _released;
        eina_lock_release(&_released_lock);
     }
}

static int _errors_logged = 0;

static void
_errors_count_cb(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                 const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                 int line EINA_UNUSED, const char *fmt EINA_UNUSED,
                 void *data EINA_UNUSED, va_list args EINA_UNUSED)
{
   if (level <= EINA_LOG_LEVEL_ERR) _errors_logged++;
}

// An object deleted during an asynchronous frame leaves no renderer behind.
EFL_START_TEST(evas_vg_async_delete_frees_renderers)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Efl_Canvas_Vg_Node_Data *nd;
   Eo *vg, *root, *shape, *renderer = NULL;

   vg = _vg_tree_add(e, EINA_RECT(0, 0, 128, 128), &root);
   shape = _vg_disc_add(root, 64, 64, 50, 255, 0, 0);
   evas_render_async(e);
   evas_sync(e);
   nd = efl_data_scope_get(shape, EFL_CANVAS_VG_NODE_CLASS);
   efl_wref_add(nd->renderer, &renderer);
   ck_assert_ptr_nonnull(renderer);

   efl_gfx_color_set(shape, 0, 255, 0, 255);
   evas_render_async(e);
   efl_del(vg);
   evas_sync(e);
   evas_render_async(e);
   evas_sync(e);
   ck_assert_ptr_null(renderer);
   ecore_evas_free(ee);
}
EFL_END_TEST

typedef enum
{
   RELEASE_IMAGE_NODE,
   RELEASE_IMAGE_OBJECT,
   RELEASE_IMAGE_DATA,
   RELEASE_MASK,
   RELEASE_MASK_OF_IMAGE,
   RELEASE_CASES
} Release_Case;

// What the render thread draws with must stay until the end of the frame, also
// when the application drops it while the frame is drawn.
static void
_release_during_frame(Release_Case what)
{
   static unsigned int pixels[64 * 64], other[64 * 64];
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *image, *mask, *masked, *image_parent;
   Eina_Matrix3 m;

   memset(pixels, 0xff, sizeof(pixels));
   memset(other, 0x80, sizeof(other));
   vg = _vg_tree_add(e, EINA_RECT(0, 0, 128, 128), &root);
   image_parent = root;
   mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   _vg_disc_add(mask, 60, 60, 50, 255, 255, 255);
   masked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   efl_canvas_vg_node_comp_method_set(masked, mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   eina_matrix3_identity(&m);
   if (what == RELEASE_MASK_OF_IMAGE) image_parent = masked;
   else _vg_disc_add(masked, 70, 70, 50, 255, 0, 0);
   image = efl_add(EFL_CANVAS_VG_IMAGE_CLASS, image_parent);
   efl_canvas_vg_image_data_set(image, pixels, EINA_SIZE2D(64, 64));
   efl_canvas_vg_node_transformation_set(image, &m);

   // The first frame of the object: what it uses is not yet in any cache.
   _released_set(EINA_FALSE);
   evas_thread_queue_flush(_render_thread_released_wait, NULL);
   evas_render_async(e);
   if (what == RELEASE_IMAGE_NODE) efl_del(image);
   else if (what == RELEASE_IMAGE_OBJECT) efl_del(vg);
   else if (what == RELEASE_IMAGE_DATA)
     efl_canvas_vg_image_data_set(image, other, EINA_SIZE2D(32, 32));
   else
     {
        efl_canvas_vg_node_comp_method_set(masked, NULL, 0);
        efl_del(mask);
     }
   _released_set(EINA_TRUE);
   evas_sync(e);
   evas_render_async(e);
   evas_sync(e);
   ecore_evas_free(ee);
}

EFL_START_TEST(evas_vg_async_release_during_a_frame)
{
   int what;

   eina_lock_new(&_released_lock);
   eina_log_print_cb_set(_errors_count_cb, NULL);
   for (what = 0; what < RELEASE_CASES; what++)
     {
        _release_during_frame(what);
        ck_assert_msg(_errors_logged == 0, "case %d: %d errors", what,
                      _errors_logged);
     }
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   eina_lock_free(&_released_lock);
}
EFL_END_TEST

typedef enum
{
   FLAT_OBJECT_ALPHA,
   FLAT_CLIPPER_ALPHA,
   FLAT_GROUP_ALPHA,
   FLAT_GROUP_AND_OBJECT_ALPHA,
   FLAT_ADD,
   FLAT_COPY,
   FLAT_MASK,
   FLAT_CASES
} Flat_Case;

// Two shapes that overlap: faded one by one, the second shows the first.
static Eo *
_overlap_add(Evas *e, Flat_Case what)
{
   Evas_Object *clip;
   Eo *vg, *root, *shape;

   vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
   efl_gfx_entity_geometry_set(vg, EINA_RECT(16, 16, 96, 96));
   efl_gfx_entity_visible_set(vg, EINA_TRUE);
   root = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, vg);
   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   efl_gfx_path_append_rect(shape, 0, 0, 64, 64, 8, 8);
   efl_gfx_color_set(shape, 255, 0, 0, 255);
   shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
   efl_gfx_path_append_circle(shape, 56, 56, 32);
   efl_gfx_color_set(shape, 0, 0, 255, 255);
   efl_canvas_vg_object_root_node_set(vg, root);

   if ((what == FLAT_GROUP_ALPHA) || (what == FLAT_GROUP_AND_OBJECT_ALPHA))
     efl_gfx_color_set(root, 128, 128, 128, 128);
   if ((what == FLAT_OBJECT_ALPHA) || (what == FLAT_GROUP_AND_OBJECT_ALPHA))
     evas_object_color_set(vg, 128, 128, 128, 128);
   if (what == FLAT_ADD) evas_object_render_op_set(vg, EVAS_RENDER_ADD);
   if (what == FLAT_COPY) evas_object_render_op_set(vg, EVAS_RENDER_COPY);
   if (what == FLAT_CLIPPER_ALPHA)
     {
        clip = evas_object_rectangle_add(e);
        evas_object_color_set(clip, 128, 128, 128, 128);
        evas_object_geometry_set(clip, 0, 0, 128, 128);
        evas_object_show(clip);
        evas_object_clip_set(vg, clip);
     }
   if (what == FLAT_MASK)
     {
        unsigned int *data;
        int i;

        clip = evas_object_image_filled_add(e);
        evas_object_image_size_set(clip, 128, 128);
        evas_object_image_alpha_set(clip, EINA_TRUE);
        data = evas_object_image_data_get(clip, EINA_TRUE);
        for (i = 0; i < 128 * 128; i++)
          {
             data[i] = ((i % 128) * 2) * 0x01010101u;
          }
        evas_object_image_data_set(clip, data);
        evas_object_geometry_set(clip, 0, 0, 128, 128);
        evas_object_show(clip);
        evas_object_clip_set(vg, clip);
     }
   return vg;
}

// Copying through a map also erases what is around the shapes, as the map
// covers the whole object. Copied shapes are compared with the same shapes
// drawn on nothing instead, and only within the square which holds them.
static unsigned int *
_overlap_alone_frame(void)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   unsigned int *frame;

   ecore_evas_alpha_set(ee, EINA_TRUE);
   _overlap_add(ecore_evas_get(ee), FLAT_CASES);
   frame = _grad_frame(ee);
   ecore_evas_free(ee);
   return frame;
}

static void
_outside_of_rect_clear(unsigned int *frame, Eina_Rectangle kept)
{
   int x, y;

   for (y = 0; y < 128; y++)
     {
        for (x = 0; x < 128; x++)
          {
             if (!eina_rectangle_coords_inside(&kept, x, y))
               frame[(y * 128) + x] = 0;
          }
     }
}

static int
_channels_worst_diff(const unsigned int *a, const unsigned int *b, int count)
{
   int i, shift, diff, worst = 0;

   for (i = 0; i < count; i++)
     {
        for (shift = 0; shift < 32; shift += 8)
          {
             diff = abs((int)((a[i] >> shift) & 0xff) -
                        (int)((b[i] >> shift) & 0xff));
             if (diff > worst) worst = diff;
          }
     }
   return worst;
}

EFL_START_TEST(evas_vg_overlap_is_flattened)
{
   unsigned int *plain, *flat;
   Evas_Object *bg;
   Ecore_Evas *ee;
   Eo *vg;
   int what, worst;

   for (what = 0; what < FLAT_CASES; what++)
     {
        ee = _grad_ecore_evas_new();
        bg = evas_object_rectangle_add(ecore_evas_get(ee));
        evas_object_color_set(bg, 40, 90, 60, 255);
        evas_object_geometry_set(bg, 0, 0, 128, 128);
        evas_object_show(bg);
        vg = _overlap_add(ecore_evas_get(ee), what);
        plain = _grad_frame(ee);
        if (what == FLAT_COPY)
          {
             flat = _overlap_alone_frame();
             _outside_of_rect_clear(flat, (Eina_Rectangle){ 16, 16, 88, 88 });
             _outside_of_rect_clear(plain, (Eina_Rectangle){ 16, 16, 88, 88 });
          }
        else
          {
             _flat_map_set(vg);
             flat = _grad_frame(ee);
          }
        worst = _channels_worst_diff(plain, flat, 128 * 128);
        ck_assert_msg(worst <= 1, "case %d is not flattened: %d", what, worst);
        free(plain);
        free(flat);
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

// A scene with what drawing on the canvas has to take care of: a mask shared by
// objects of two sizes, group and object opacity, cutouts, a map and objects
// which leave the canvas.
typedef struct
{
   Ecore_Evas *ee;
   Eo *mask, *mask_rect, *group, *solid, *stroke, *over;
} Direct_Scene;

#define DIRECT_STEPS 9

static void
_direct_scene_new(Direct_Scene *sc)
{
   Eo *vg, *root, *masked, *shape, *rect;
   Evas *e;
   int i;

   sc->ee = _grad_ecore_evas_new();
   e = ecore_evas_get(sc->ee);
   _black_background_add(e);

   sc->mask = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   sc->mask_rect = _mask_rect_add(sc->mask, 8, 8, 40, 40);

   for (i = 0; i < 12; i++)
     {
        _vg_tree_add(e, EINA_RECT((i % 4) * 30, (i / 4) * 40, 40, 40), &root);
        _vg_disc_add(root, 20, 20, 18, 40 + (i * 15), 80, 120);
     }

   sc->solid = _vg_tree_add(e, EINA_RECT(4, 4, 60, 60), &root);
   masked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   efl_canvas_vg_node_comp_method_set(masked, sc->mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT);
   _mask_rect_add(masked, 0, 0, 50, 50);
   _vg_disc_add(masked, 30, 30, 25, 200, 40, 40);

   sc->stroke = _vg_tree_add(e, EINA_RECT(40, 20, 80, 80), &root);
   masked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   efl_canvas_vg_node_comp_method_set(masked, sc->mask,
                                      EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
   shape = _vg_disc_add(masked, 30, 30, 26, 40, 200, 40);
   efl_gfx_shape_stroke_width_set(shape, 6);
   efl_gfx_shape_stroke_color_set(shape, 0, 0, 128, 128);

   _vg_tree_add(e, EINA_RECT(8, 60, 100, 60), &root);
   sc->group = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
   efl_gfx_color_set(sc->group, 128, 128, 128, 128);
   _vg_disc_add(sc->group, 30, 30, 28, 250, 250, 0);
   _vg_disc_add(sc->group, 60, 30, 28, 0, 250, 250);

   vg = _vg_tree_add(e, EINA_RECT(64, 64, 60, 60), &root);
   _vg_disc_add(root, 24, 24, 24, 250, 0, 250);
   _vg_disc_add(root, 36, 36, 24, 250, 250, 250);
   evas_object_color_set(vg, 128, 128, 128, 128);

   vg = _vg_tree_add(e, EINA_RECT(70, 4, 48, 48), &root);
   _vg_disc_add(root, 24, 24, 22, 120, 120, 250);
   _flat_map_set(vg);

   rect = evas_object_rectangle_add(e);
   evas_object_color_set(rect, 60, 60, 60, 255);
   evas_object_geometry_set(rect, 30, 30, 36, 20);
   evas_object_show(rect);

   sc->over = evas_object_rectangle_add(e);
   evas_object_color_set(sc->over, 64, 64, 64, 64);
   evas_object_geometry_set(sc->over, 0, 0, 24, 24);
   evas_object_show(sc->over);
}

static void
_direct_scene_step(Direct_Scene *sc, int step)
{
   evas_object_move(sc->over, step * 12, step * 11);
   if (step == 3)
     {
        efl_gfx_path_reset(sc->mask_rect);
        efl_gfx_path_append_rect(sc->mask_rect, 16, 4, 36, 36, 0, 0);
        efl_gfx_path_commit(sc->mask_rect);
     }
   if (step == 5) efl_gfx_color_set(sc->group, 255, 255, 255, 255);
   if (step == 6) efl_gfx_entity_size_set(sc->stroke, EINA_SIZE2D(56, 72));
   if (step == 7) efl_gfx_entity_position_set(sc->solid, EINA_POSITION2D(-20, 4));
   if (step == 8) efl_gfx_entity_position_set(sc->stroke, EINA_POSITION2D(100, 100));
}

static void
_direct_scene_free(Direct_Scene *sc)
{
   efl_unref(sc->mask);
   ecore_evas_free(sc->ee);
}

// What the scene looks like when drawn at once after @p step.
static unsigned int *
_direct_scene_fresh(int step)
{
   Direct_Scene sc;
   unsigned int *frame;
   int i;

   _direct_scene_new(&sc);
   for (i = 0; i <= step; i++)
     {
        _direct_scene_step(&sc, i);
     }
   frame = _grad_frame(sc.ee);
   _direct_scene_free(&sc);
   return frame;
}

static void
_direct_frames_check(Eina_Bool async)
{
   Direct_Scene sc;
   int step, worst;
   Evas *e;

   _direct_scene_new(&sc);
   e = ecore_evas_get(sc.ee);
   for (step = 0; step < DIRECT_STEPS; step++)
     {
        unsigned int *frame, *fresh;

        _direct_scene_step(&sc, step);
        if (async)
          {
             evas_render_async(e);
             evas_sync(e);
             frame = malloc(128 * 128 * 4);
             ck_assert_ptr_nonnull(frame);
             memcpy(frame, ecore_evas_buffer_pixels_get(sc.ee), 128 * 128 * 4);
          }
        else frame = _grad_frame(sc.ee);
        fresh = _direct_scene_fresh(step);
        worst = _channels_worst_diff(frame, fresh, 128 * 128);
        ck_assert_msg(worst <= 1, "step %d differs from a full redraw: %d",
                      step, worst);
        free(frame);
        free(fresh);
     }
   _direct_scene_free(&sc);
}

// Three wide gradients, one per spread, and a translucent rectangle to move over
// them so that only a part of each is drawn again.
static Ecore_Evas *
_wide_gradient_scene_new(int w, Eina_Bool hard_stop, Eo **over)
{
   const Efl_Gfx_Gradient_Spread spreads[] = {
      EFL_GFX_GRADIENT_SPREAD_PAD,
      EFL_GFX_GRADIENT_SPREAD_REPEAT,
      EFL_GFX_GRADIENT_SPREAD_REFLECT
   };
   const Efl_Gfx_Gradient_Stop smooth[] = {
      { 0.0, 255, 0, 0, 255 },
      { 1.0, 0, 0, 255, 255 }
   };
   const Efl_Gfx_Gradient_Stop hard[] = {
      { 0.0, 0, 0, 0, 255 },
      { 0.5, 0, 0, 0, 255 },
      { 0.5001, 255, 255, 255, 255 },
      { 1.0, 255, 255, 255, 255 }
   };
   Ecore_Evas *ee = ecore_evas_buffer_new(w, 64);
   Evas *e;
   Eo *root, *shape, *grad, *bg;
   int i;

   ck_assert_ptr_nonnull(ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   e = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(e);
   evas_object_color_set(bg, 0, 0, 0, 255);
   evas_object_geometry_set(bg, 0, 0, w, 64);
   evas_object_show(bg);

   for (i = 0; i < 3; i++)
     {
        _vg_tree_add(e, EINA_RECT(0, (i * 20) + 2, w, 18), &root);
        shape = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, root);
        efl_gfx_path_append_rect(shape, 0, 0, w, 18, 0, 0);
        grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, root);
        if (hard_stop) efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(hard));
        else efl_gfx_gradient_stop_set(grad, EINA_SLICE_C_ARRAY(smooth));
        efl_gfx_gradient_spread_set(grad, spreads[i]);
        efl_gfx_gradient_linear_start_set(grad, 13, 0);
        efl_gfx_gradient_linear_end_set(grad, w * 0.6, 0);
        efl_canvas_vg_shape_fill_set(shape, grad);
     }

   *over = evas_object_rectangle_add(e);
   evas_object_color_set(*over, 0, 64, 0, 64);
   evas_object_geometry_set(*over, 0, 0, w / 7, 64);
   evas_object_show(*over);
   return ee;
}

static void
_wide_gradient_partial_check(int w, Eina_Bool hard_stop)
{
   Ecore_Evas *ee, *fresh;
   Eo *over, *fresh_over;
   int step, x, i;

   ee = _wide_gradient_scene_new(w, hard_stop, &over);
   ecore_evas_manual_render(ee);
   for (step = 0; step < 6; step++)
     {
        const unsigned int *pixels, *expected;

        x = ((step * w) / 7) + step;
        evas_object_move(over, x, 0);
        ecore_evas_manual_render(ee);

        fresh = _wide_gradient_scene_new(w, hard_stop, &fresh_over);
        evas_object_move(fresh_over, x, 0);
        ecore_evas_manual_render(fresh);

        pixels = ecore_evas_buffer_pixels_get(ee);
        expected = ecore_evas_buffer_pixels_get(fresh);
        for (i = 0; i < w * 64; i++)
          {
             ck_assert_msg(pixels[i] == expected[i],
                           "width %d, step %d: %08x instead of %08x at %d,%d",
                           w, step, pixels[i], expected[i], i % w, i / w);
          }
        ecore_evas_free(fresh);
     }
   ecore_evas_free(ee);
}

EFL_START_TEST(evas_vg_partial_update_matches_full)
{
   _direct_frames_check(EINA_FALSE);
   _wide_gradient_partial_check(300, EINA_FALSE);
   _wide_gradient_partial_check(300, EINA_TRUE);
   _wide_gradient_partial_check(1900, EINA_FALSE);
   _wide_gradient_partial_check(1900, EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(evas_vg_async_partial_update_matches_full)
{
   _direct_frames_check(EINA_TRUE);
}
EFL_END_TEST

// An opaque object over the middle of a vector object leaves several parts of
// it to draw. A translucent one hides nothing: around it both look the same.
EFL_START_TEST(evas_vg_around_an_opaque_object)
{
   const Eina_Rectangle hole = { 40, 40, 32, 32 };
   unsigned int *frame[2];
   int i;

   for (i = 0; i < 2; i++)
     {
        Ecore_Evas *ee = _grad_ecore_evas_new();
        Evas *e = ecore_evas_get(ee);
        Eo *root, *rect;

        _black_background_add(e);
        _vg_tree_add(e, EINA_RECT(8, 8, 112, 112), &root);
        _vg_disc_add(root, 56, 56, 50, 250, 100, 20);
        rect = evas_object_rectangle_add(e);
        evas_object_color_set(rect, 0, 0, 0, i ? 254 : 255);
        evas_object_geometry_set(rect, hole.x, hole.y, hole.w, hole.h);
        evas_object_show(rect);
        frame[i] = _grad_frame(ee);
        _outside_of_rect_clear(frame[i], (Eina_Rectangle){ 0, 0, 128, 128 });
        ecore_evas_free(ee);
     }
   for (i = 0; i < 128 * 128; i++)
     {
        if (eina_rectangle_coords_inside(&hole, i % 128, i / 128)) continue;
        ck_assert_msg(frame[0][i] == frame[1][i], "%08x instead of %08x at %d,%d",
                      frame[0][i], frame[1][i], i % 128, i / 128);
     }
   free(frame[0]);
   free(frame[1]);
}
EFL_END_TEST

// Masked objects leaving the canvas on each side of it, against the same
// objects held whole by a larger canvas.
static void
_outside_scene_build(Evas *e, int at)
{
   Eo *root, *mask, *masked;
   int i;

   for (i = 0; i < 2; i++)
     {
        const int where = at + (i ? 90 : -30);

        _vg_tree_add(e, EINA_RECT(where, where, 64, 64), &root);
        mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        _mask_rect_add(mask, 10, 10, 44, 44);
        masked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        efl_canvas_vg_node_comp_method_set(masked, mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        _vg_disc_add(masked, 32, 32, 30, 80, 250, 80);
     }
}

EFL_START_TEST(evas_vg_partly_off_the_canvas)
{
   Ecore_Evas *ee, *large;
   const unsigned int *whole;
   unsigned int *frame;
   int y;

   ee = _grad_ecore_evas_new();
   _black_background_add(ecore_evas_get(ee));
   _outside_scene_build(ecore_evas_get(ee), 0);
   frame = _grad_frame(ee);

   large = ecore_evas_buffer_new(256, 256);
   ck_assert_ptr_nonnull(large);
   ecore_evas_show(large);
   ecore_evas_manual_render_set(large, EINA_TRUE);
   {
      Eo *bg = evas_object_rectangle_add(ecore_evas_get(large));

      evas_object_color_set(bg, 0, 0, 0, 255);
      evas_object_geometry_set(bg, 0, 0, 256, 256);
      evas_object_show(bg);
   }
   _outside_scene_build(ecore_evas_get(large), 64);
   ecore_evas_manual_render(large);
   whole = ecore_evas_buffer_pixels_get(large);
   for (y = 0; y < 128; y++)
     {
        ck_assert_msg(_channels_worst_diff(frame + (y * 128),
                                           whole + ((y + 64) * 256) + 64,
                                           128) <= 1,
                      "row %d differs", y);
     }
   free(frame);
   ecore_evas_free(large);
   ecore_evas_free(ee);
}
EFL_END_TEST

// An image node stays inside the clips of its object and takes its color, also
// when what is drawn does not start at the origin of the tree.
EFL_START_TEST(evas_vg_image_node_on_the_canvas)
{
   static unsigned int red[32 * 32];
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *vg, *root, *image, *clip;
   unsigned int *frame;
   Eina_Matrix3 m;
   int i;

   for (i = 0; i < 32 * 32; i++)
     {
        red[i] = 0xffff0000;
     }
   _black_background_add(e);
   vg = _vg_tree_add(e, EINA_RECT(32, 32, 64, 64), &root);
   _vg_disc_add(root, 28, 28, 20, 0, 0, 0);
   image = efl_add(EFL_CANVAS_VG_IMAGE_CLASS, root);
   efl_canvas_vg_image_data_set(image, red, EINA_SIZE2D(32, 32));
   eina_matrix3_values_set(&m, 1, 0, 0, 0, 1, 0, 8, 8, 1);
   efl_canvas_vg_node_transformation_set(image, &m);
   clip = evas_object_rectangle_add(e);
   evas_object_geometry_set(clip, 40, 40, 16, 16);
   evas_object_show(clip);
   evas_object_clip_set(vg, clip);

   frame = _grad_frame(ee);
   ck_assert_uint_eq(frame[(48 * 128) + 48], 0xffff0000);
   ck_assert_uint_eq(frame[(38 * 128) + 38], 0xff000000);
   ck_assert_uint_eq(frame[(48 * 128) + 60], 0xff000000);
   ck_assert_uint_eq(frame[(60 * 128) + 48], 0xff000000);
   free(frame);

   evas_object_color_set(vg, 128, 128, 128, 128);
   frame = _grad_frame(ee);
   ck_assert_int_le(abs((int)((frame[(48 * 128) + 48] >> 16) & 0xff) - 128), 2);
   ck_assert_uint_eq(frame[(48 * 128) + 60], 0xff000000);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

static void
_channels_near(unsigned int pixel, unsigned int expected)
{
   ck_assert_msg(_channels_worst_diff(&pixel, &expected, 1) <= 2,
                 "%08x instead of %08x", pixel, expected);
}

// The color of an object applies to the picture of its shapes: where two shapes
// overlap, the lower one does not show through the upper one.  A single shape
// is tinted the same way.
EFL_START_TEST(evas_vg_object_color)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   Eo *faded, *tinted, *root;
   unsigned int *frame;

   _black_background_add(e);
   faded = _vg_tree_add(e, EINA_RECT(0, 0, 64, 64), &root);
   _vg_disc_add(root, 24, 32, 20, 255, 0, 0);
   _vg_disc_add(root, 40, 32, 20, 0, 0, 255);
   tinted = _vg_tree_add(e, EINA_RECT(64, 64, 64, 64), &root);
   _vg_disc_add(root, 32, 32, 30, 255, 255, 255);

   evas_object_color_set(faded, 128, 128, 128, 128);
   evas_object_color_set(tinted, 128, 64, 32, 255);
   frame = _grad_frame(ee);
   _channels_near(frame[(32 * 128) + 32], 0xff000080);
   _channels_near(frame[(96 * 128) + 96], 0xff804020);
   free(frame);

   evas_object_color_set(tinted, 64, 32, 16, 128);
   frame = _grad_frame(ee);
   _channels_near(frame[(96 * 128) + 96], 0xff402010);
   free(frame);
   ecore_evas_free(ee);
}
EFL_END_TEST

#ifdef BUILD_VG_LOADER_JSON
// Two objects of different sizes with the same file of one frame share its
// tree, which must be built again for the one drawn.
EFL_START_TEST(evas_vg_json_shared_tree_is_drawn_at_each_size)
{
   Ecore_Evas *ee = _grad_ecore_evas_new();
   Evas *e = ecore_evas_get(ee);
   unsigned int *first, *again;
   Eina_File *f;
   Eo *over, *vg;
   int i;

   _black_background_add(e);
   f = eina_file_virtualize("vg-rect.json", _lottie_rect,
                            sizeof(_lottie_rect), EINA_TRUE);
   for (i = 0; i < 2; i++)
     {
        vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
        efl_gfx_entity_geometry_set(vg, EINA_RECT(64 * i, 0, 60 - (30 * i), 60 - (30 * i)));
        efl_gfx_entity_visible_set(vg, EINA_TRUE);
        ck_assert(efl_file_simple_mmap_load(vg, f, NULL));
     }
   over = evas_object_rectangle_add(e);
   evas_object_color_set(over, 0, 0, 0, 0);
   evas_object_geometry_set(over, 0, 0, 60, 60);
   evas_object_show(over);

   first = _grad_frame(ee);
   evas_object_color_set(over, 0, 0, 0, 1);
   evas_object_color_set(over, 0, 0, 0, 0);
   evas_damage_rectangle_add(e, 0, 0, 60, 60);
   again = _grad_frame(ee);
   ck_assert_int_le(_channels_worst_diff(first, again, 128 * 128), 1);
   free(first);
   free(again);
   ecore_evas_free(ee);
   eina_file_close(f);
}
EFL_END_TEST
#endif

// The render thread draws the objects below while the mask of the one above is
// built, with the same ector surface.
EFL_START_TEST(evas_vg_async_mask_built_during_a_frame)
{
   Ecore_Evas *ee;
   Evas *e;
   Eo *bg, *root, *mask, *masked, *mask_rect[8];
   unsigned int *queued;
   int i, frame;

   ee = ecore_evas_buffer_new(512, 512);
   ck_assert_ptr_nonnull(ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   e = ecore_evas_get(ee);
   bg = evas_object_rectangle_add(e);
   evas_object_geometry_set(bg, 0, 0, 512, 512);
   evas_object_show(bg);

   // side by side, so that none hides what an other one misses
   for (i = 0; i < 16; i++)
     {
        int k;

        _vg_tree_add(e, EINA_RECT((i % 4) * 128, (i / 4) * 128, 128, 128), &root);
        for (k = 0; k < 8; k++)
          {
             _vg_disc_add(root, 64, 64, 62 - (k * 4), i * 16, k * 30, 200);
          }
     }
   // several masks built while the queue is busy
   for (i = 0; i < 8; i++)
     {
        int k;

        _vg_tree_add(e, EINA_RECT(0, 0, 512, 512), &root);
        mask = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        mask_rect[i] = _mask_rect_add(mask, 0, 0, 256, 256);
        for (k = 0; k < 4; k++)
          {
             _vg_disc_add(mask, 256, 256, 250 - k, 255, 255, 255);
          }
        masked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root);
        efl_canvas_vg_node_comp_method_set(masked, mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        _vg_disc_add(masked, 32 + (i * 64), 256, 24, 255, 255, 0);
     }

   queued = malloc(512 * 512 * 4);
   ck_assert_ptr_nonnull(queued);
   for (frame = 0; frame < 20; frame++)
     {
        const unsigned int *pixels;

        for (i = 0; i < 8; i++)
          {
             efl_gfx_path_reset(mask_rect[i]);
             efl_gfx_path_append_rect(mask_rect[i], (frame % 16) * 16, (frame % 16) * 16,
                                      256, 256, 0, 0);
             efl_gfx_path_commit(mask_rect[i]);
          }
        evas_object_color_set(bg, frame, 0, 0, 255);
        evas_render_async(e);
        evas_sync(e);
        pixels = ecore_evas_buffer_pixels_get(ee);
        memcpy(queued, pixels, 512 * 512 * 4);

        evas_damage_rectangle_add(e, 0, 0, 512, 512);
        ecore_evas_manual_render(ee);
        pixels = ecore_evas_buffer_pixels_get(ee);
        ck_assert_msg(!memcmp(queued, pixels, 512 * 512 * 4),
                      "frame %d differs from a synchronous one", frame);
     }
   free(queued);
   ecore_evas_free(ee);
}
EFL_END_TEST

// Objects of one size with the same file share its tree and its renderers,
// which are prepared again for one that moved while the render thread may
// still draw another with them. A missing wait only shows when the two overlap,
// which delaying a thread does not bring about: many short rounds do.
EFL_START_TEST(evas_vg_async_objects_sharing_a_file)
{
   Ecore_Evas *ee;
   Evas *e;
   Eina_Strbuf *svg;
   Eina_File *f;
   Eo *bg, *vg[16];
   unsigned int *queued;
   char name[32];
   int i, frame, round;

   for (round = 0; round < 50; round++)
     {
        svg = eina_strbuf_new();
        eina_strbuf_append(svg, "<svg viewBox=\"0 0 128 128\">");
        for (i = 0; i < 4; i++)
          {
             eina_strbuf_append_printf(svg,
                                       "<circle cx=\"64\" cy=\"64\" r=\"%d\" fill=\"#%02x80%02x\"/>",
                                       62 - (i * 12), i * 60, 250 - (i * 60));
          }
        eina_strbuf_append(svg, "</svg>");
        snprintf(name, sizeof(name), "vg-shared-%d.svg", round);
        f = eina_file_virtualize(name, eina_strbuf_string_get(svg),
                                 eina_strbuf_length_get(svg), EINA_TRUE);
        eina_strbuf_free(svg);

        ee = ecore_evas_buffer_new(512, 512);
        ck_assert_ptr_nonnull(ee);
        ecore_evas_show(ee);
        ecore_evas_manual_render_set(ee, EINA_TRUE);
        e = ecore_evas_get(ee);
        bg = evas_object_rectangle_add(e);
        evas_object_color_set(bg, 0, 0, 0, 255);
        evas_object_geometry_set(bg, 0, 0, 512, 512);
        evas_object_show(bg);
        for (i = 0; i < 16; i++)
          {
             vg[i] = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, e);
             efl_gfx_entity_size_set(vg[i], EINA_SIZE2D(120, 120));
             efl_gfx_entity_visible_set(vg[i], EINA_TRUE);
             ck_assert(efl_file_simple_mmap_load(vg[i], f, NULL));
          }

        queued = malloc(512 * 512 * 4);
        ck_assert_ptr_nonnull(queued);
        for (frame = 0; frame < 3; frame++)
          {
             const unsigned int *pixels;

             for (i = 0; i < 16; i++)
               {
                  efl_gfx_entity_position_set(vg[i], EINA_POSITION2D(((i % 4) * 128) + frame,
                                                                     (i / 4) * 128));
               }
             evas_render_async(e);
             evas_sync(e);
             pixels = ecore_evas_buffer_pixels_get(ee);
             memcpy(queued, pixels, 512 * 512 * 4);

             evas_damage_rectangle_add(e, 0, 0, 512, 512);
             ecore_evas_manual_render(ee);
             pixels = ecore_evas_buffer_pixels_get(ee);
             ck_assert_uint_ne(pixels[(64 * 512) + 64], 0xff000000);
             ck_assert_msg(!memcmp(queued, pixels, 512 * 512 * 4),
                           "frame %d differs from a synchronous one", frame);
          }
        free(queued);
        ecore_evas_free(ee);
        eina_file_close(f);
     }
}
EFL_END_TEST

// A matte by a mask which another object shows at another scale, into the same
// buffer: an object which is drawn again has to build its own version back.
EFL_START_TEST(evas_vg_shared_mask_built_by_another_object)
{
   Eo *mask, *root[2], *over;
   unsigned int *first, *frame;
   Eina_Matrix3 m;
   Ecore_Evas *ee;
   Evas *e;
   int i, x, y;

   ee = _grad_ecore_evas_new();
   e = ecore_evas_get(ee);
   _black_background_add(e);

   mask = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
   _mask_rect_add(mask, 0, 0, 30, 60);
   for (i = 0; i < 2; i++)
     {
        Eo *masked;

        _vg_tree_add(e, EINA_RECT(64 * i, 0, 60, 60), &root[i]);
        masked = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, root[i]);
        efl_canvas_vg_node_comp_method_set(masked, mask,
                                           EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA);
        _mask_rect_add(masked, 0, 0, 120, 120);
     }
   eina_matrix3_identity(&m);
   eina_matrix3_scale(&m, 0.5, 0.5);
   efl_canvas_vg_node_transformation_set(root[1], &m);
   first = _grad_frame(ee);
   ck_assert(_mask_white(first[(32 * 128) + 22]));
   ck_assert_uint_eq(first[(32 * 128) + 86], 0xff000000);

   // only the first object is drawn again
   over = evas_object_rectangle_add(e);
   evas_object_color_set(over, 0, 64, 0, 64);
   evas_object_geometry_set(over, 4, 4, 48, 48);
   evas_object_show(over);
   free(_grad_frame(ee));
   evas_object_hide(over);
   frame = _grad_frame(ee);

   for (y = 0; y < 60; y++)
     {
        for (x = 0; x < 60; x++)
          {
             ck_assert_msg(frame[(y * 128) + x] == first[(y * 128) + x],
                           "%08x instead of %08x at %d,%d",
                           frame[(y * 128) + x], first[(y * 128) + x], x, y);
          }
     }

   free(first);
   free(frame);
   efl_unref(mask);
   ecore_evas_free(ee);
}
EFL_END_TEST

// An image without a transformation is stretched over what is drawn. An object
// which leaves the canvas still has it stretched over all of itself.
EFL_START_TEST(evas_vg_stretched_image_of_an_object_leaving_the_canvas)
{
   static unsigned int data[16 * 16];
   unsigned int *frame[2];
   int i, x, y;

   for (i = 0; i < 16 * 16; i++)
     {
        data[i] = 0xff000000 | ((i % 16) << 20) | ((i / 16) << 12);
     }
   for (i = 0; i < 2; i++)
     {
        Ecore_Evas *ee = _grad_ecore_evas_new();
        Evas *e = ecore_evas_get(ee);
        Eo *root, *image;

        _black_background_add(e);
        _vg_tree_add(e, EINA_RECT(i ? 98 : 20, 20, 60, 60), &root);
        _mask_rect_add(root, 0, 0, 48, 48);
        image = efl_add(EFL_CANVAS_VG_IMAGE_CLASS, root);
        efl_canvas_vg_image_data_set(image, data, EINA_SIZE2D(16, 16));
        efl_gfx_color_set(image, 255, 255, 255, 255);
        frame[i] = _grad_frame(ee);
        ecore_evas_free(ee);
     }

   ck_assert_uint_ne(frame[0][(50 * 128) + 30], 0xff000000);
   for (y = 20; y < 80; y++)
     {
        for (x = 98; x < 128; x++)
          {
             ck_assert_msg(frame[1][(y * 128) + x] == frame[0][(y * 128) + x - 78],
                           "%08x instead of %08x at %d,%d", frame[1][(y * 128) + x],
                           frame[0][(y * 128) + x - 78], x, y);
          }
     }
   free(frame[0]);
   free(frame[1]);
}
EFL_END_TEST

void evas_test_vg(TCase *tc)
{
   tcase_add_test(tc, evas_vg_mixed_sizes_group_opacity);
   tcase_add_test(tc, evas_vg_container_alpha_is_applied);
   tcase_add_test(tc, evas_vg_tiny_surface_cache);
   tcase_add_test(tc, evas_vg_radial_without_solution_pads_to_first_stop);
   tcase_add_test(tc, evas_vg_gradient_changed_while_hidden_is_not_stale);
   tcase_add_test(tc, evas_vg_gradient_without_stops_draws_nothing);
   tcase_add_test(tc, evas_vg_shape_over_opaque_stays_opaque);
   tcase_add_test(tc, evas_vg_shape_dash_is_released);
   tcase_add_test(tc, evas_vg_dashed_curve_is_drawn);
   tcase_add_test(tc, evas_vg_translated_shape_is_not_clipped);
   tcase_add_test(tc, evas_vg_scaled_shape_is_not_clipped);
   tcase_add_test(tc, evas_vg_rotated_shape_is_not_clipped);
   tcase_add_test(tc, evas_vg_interpolated_svg_matches_loaded_svg);
   tcase_add_test(tc, evas_vg_empty_container_bounds_are_empty);
   tcase_add_test(tc, evas_vg_group_opacity_away_from_origin);
   tcase_add_test(tc, evas_vg_mask_past_object_stays_outside);
   tcase_add_test(tc, evas_vg_mask_content_far_past_object);
   tcase_add_test(tc, evas_vg_mask_stroke_past_object);
   tcase_add_test(tc, evas_vg_mask_follows_node_position);
   tcase_add_test(tc, evas_vg_mask_survives_resize_and_growth);
   tcase_add_test(tc, evas_vg_mask_with_group_opacity);
   tcase_add_test(tc, evas_vg_mask_of_masked_mask_past_object);
   tcase_add_test(tc, evas_vg_image_before_origin_is_clipped);
   tcase_add_test(tc, evas_vg_async_render_keeps_objects_apart);
   tcase_add_test(tc, evas_vg_async_map_with_several_updates);
   tcase_add_test(tc, evas_vg_partial_update_matches_full);
   tcase_add_test(tc, evas_vg_async_partial_update_matches_full);
   tcase_add_test(tc, evas_vg_shared_mask_built_by_another_object);
   tcase_add_test(tc, evas_vg_stretched_image_of_an_object_leaving_the_canvas);
   tcase_add_test(tc, evas_vg_around_an_opaque_object);
   tcase_add_test(tc, evas_vg_partly_off_the_canvas);
   tcase_add_test(tc, evas_vg_image_node_on_the_canvas);
   tcase_add_test(tc, evas_vg_object_color);
   tcase_add_test(tc, evas_vg_async_mask_built_during_a_frame);
   tcase_add_test(tc, evas_vg_async_objects_sharing_a_file);
#ifdef BUILD_VG_LOADER_JSON
   tcase_add_test(tc, evas_vg_json_shared_tree_is_drawn_at_each_size);
#endif
   tcase_add_test(tc, evas_vg_async_proxy_of_a_mapped_object);
   tcase_add_test(tc, evas_vg_async_release_during_a_frame);
   tcase_add_test(tc, evas_vg_async_delete_frees_renderers);
   tcase_add_test(tc, evas_vg_overlap_is_flattened);
   tcase_add_test(tc, evas_vg_mmap_switch_same_name);
   tcase_add_test(tc, evas_vg_key_change_reload);
   tcase_add_test(tc, evas_vg_file_set_drops_content);
   tcase_add_test(tc, evas_vg_unload_releases_mapping);
   tcase_add_test(tc, evas_vg_load_after_unload_draws_again);
   tcase_add_test(tc, evas_vg_tree_outlives_its_object);
   tcase_add_test(tc, evas_vg_shape_as_root_is_released);
   tcase_add_test(tc, evas_vg_gradient_stops_change_is_drawn);
   tcase_add_test(tc, evas_vg_gradient_geometry_change_is_drawn);
   tcase_add_test(tc, evas_vg_gradient_spread_change_is_drawn);
   tcase_add_test(tc, evas_vg_gradient_replaced_fill_is_drawn);
   tcase_add_test(tc, evas_vg_gradient_shared_and_released);
   tcase_add_test(tc, evas_vg_gradient_change_after_object_is_deleted);
   tcase_add_test(tc, evas_vg_shape_prepared_while_hidden_is_drawn);
   tcase_add_test(tc, evas_vg_shape_leaves_hidden_container_is_drawn);
   tcase_add_test(tc, evas_vg_stroke_marker_change_is_safe);
   tcase_add_test(tc, evas_vg_node_moved_into_a_drawn_tree_is_drawn);
   tcase_add_test(tc, evas_vg_node_removed_from_a_drawn_tree_is_not_drawn);
   tcase_add_test(tc, evas_vg_mask_change_is_drawn);
   tcase_add_test(tc, evas_vg_stacked_mask_change_is_drawn);
   tcase_add_test(tc, evas_vg_shared_mask_change_is_drawn);
   tcase_add_test(tc, evas_vg_mask_without_user_is_drawn);
   tcase_add_test(tc, evas_vg_mask_set_after_draw_is_drawn);
   tcase_add_test(tc, evas_vg_mask_shared_by_two_objects);
   tcase_add_test(tc, evas_vg_stacked_mask_survives_growth);
   tcase_add_test(tc, evas_vg_mask_follows_parent);
   tcase_add_test(tc, evas_vg_mask_method_change_and_removal);
   tcase_add_test(tc, evas_vg_transformed_tree_is_drawn_whole);
   tcase_add_test(tc, evas_vg_content_outside_of_object);
   tcase_add_test(tc, evas_vg_duplicate_keeps_the_mask_order);
   tcase_add_test(tc, evas_vg_intersect_mask_outside_of_object);
   tcase_add_test(tc, evas_vg_content_slides_into_object);
   tcase_add_test(tc, evas_vg_intersect_mask_of_another_object);
   tcase_add_test(tc, evas_vg_mask_stack_loop);
   tcase_add_test(tc, evas_vg_mask_contains_what_it_masks);
   tcase_add_test(tc, evas_vg_stretched_image_in_a_mask);
   tcase_add_test(tc, evas_vg_image_is_stretched_over_what_is_drawn);
#ifdef BUILD_VG_LOADER_JSON
   tcase_add_test(tc, evas_vg_json_gradient_stops_are_loaded);
   tcase_add_test(tc, evas_vg_json_dash_is_in_the_path);
#ifndef _WIN32
   tcase_add_test(tc, evas_vg_json_virtual_file_is_read_within_bounds);
#endif
#endif
   tcase_add_test(tc, evas_vg_change_of_paints_is_drawn);
   tcase_add_test(tc, evas_vg_masked_gradient_edges_are_antialiased);
   tcase_add_test(tc, evas_vg_gradient_interpolate_without_stops);
   tcase_add_test(tc, evas_vg_gradient_interpolate_changes_stop_count);
}
