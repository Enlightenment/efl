#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <Eina.h>
#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Eet.h>
#include <Ecore_File.h>
#include "edje_suite.h"
#define EDJE_EDIT_IS_UNSTABLE_AND_I_KNOW_ABOUT_IT
#include <Edje_Edit.h>

/* The Efl.Gfx getters hand back one slice, its len in bytes; these tests read
 * a pointer and a count. */
static inline void
_test_path_get(const Eo *obj, const Efl_Gfx_Path_Command **cmds, const double **pts)
{
   Eina_Slice c = { 0 }, p = { 0 };

   efl_gfx_path_get(obj, &c, &p);
   if (cmds) *cmds = c.mem;
   if (pts) *pts = p.mem;
}

static inline void
_test_dash_get(const Eo *obj, const Efl_Gfx_Dash **dash, unsigned int *count)
{
   Eina_Slice s = efl_gfx_shape_stroke_dash_get(obj);

   if (dash) *dash = s.mem;
   if (count) *count = EINA_SLICE_COUNT(s, Efl_Gfx_Dash);
}

static inline void
_test_stops_get(const Eo *obj, const Efl_Gfx_Gradient_Stop **stops, unsigned int *count)
{
   Eina_Slice s = efl_gfx_gradient_stop_get(obj);

   if (stops) *stops = s.mem;
   if (count) *count = EINA_SLICE_COUNT(s, Efl_Gfx_Gradient_Stop);
}

#define VG_W 200
#define VG_H 200
#define VG_EDJ TESTS_BUILD_DIR "/data/test_vector_behaviour.edj"
#define VG_BACKGROUND 0xff000000
#define VG_TRANSITION_TIMEOUT 5.0

typedef struct _Vg_Fixture Vg_Fixture;
typedef void (*Vg_Sample_Cb)(Vg_Fixture *fx, void *data);

struct _Vg_Fixture
{
   Ecore_Evas *ee;
   Evas_Object *bg;
   Evas_Object *obj;
   Evas_Object *vg;
};

/* The buffer is not cleared between frames: an opaque black background
 * gives every pixel a known value (VG_BACKGROUND).
 * The canvas renders only when asked: an automatic render from the main
 * loop can replace the root node of the vector object between two reads. */
static void
_fixture_render(Vg_Fixture *fx)
{
   edje_object_calc_force(fx->obj);
   ecore_evas_manual_render(fx->ee);
}

static void
_fixture_open_with(Vg_Fixture *fx, Evas_Object *(*object_add)(Evas *evas),
                   const char *file, const char *group)
{
   fx->ee = ecore_evas_buffer_new(VG_W, VG_H);
   fail_if(!fx->ee);
   ecore_evas_manual_render_set(fx->ee, EINA_TRUE);
   ecore_evas_show(fx->ee);
   fx->bg = evas_object_rectangle_add(ecore_evas_get(fx->ee));
   fail_if(!fx->bg);
   evas_object_color_set(fx->bg, 0, 0, 0, 255);
   evas_object_resize(fx->bg, VG_W, VG_H);
   evas_object_show(fx->bg);
   fx->obj = object_add(ecore_evas_get(fx->ee));
   fail_if(!fx->obj);
   fail_unless(edje_object_file_set(fx->obj, file, group));
   evas_object_resize(fx->obj, VG_W, VG_H);
   evas_object_show(fx->obj);
   fx->vg = (Evas_Object *)edje_object_part_object_get(fx->obj, "vg");
   fail_if(!fx->vg);
   _fixture_render(fx);
}

static void
_fixture_open(Vg_Fixture *fx, const char *file, const char *group)
{
   _fixture_open_with(fx, edje_object_add, file, group);
}

static void
_fixture_close(Vg_Fixture *fx)
{
   evas_object_del(fx->obj);
   evas_object_del(fx->bg);
   ecore_evas_free(fx->ee);
}

static void
_fixture_signal(Vg_Fixture *fx, const char *signal)
{
   edje_object_signal_emit(fx->obj, signal, "test");
   edje_object_message_signal_process(fx->obj);
   _fixture_render(fx);
}

static void
_state_select(Vg_Fixture *fx, const char *name, double value)
{
   fail_unless(edje_edit_part_selected_state_set(fx->obj, "vg", name, value));
   _fixture_render(fx);
}

static Efl_Canvas_Vg_Node *
_fixture_node(Vg_Fixture *fx, const char *name)
{
   Efl_Canvas_Vg_Node *root = efl_canvas_vg_object_root_node_get(fx->vg);

   fail_if(!root);
   fail_if(!efl_isa(root, EFL_CANVAS_VG_CONTAINER_CLASS));
   return efl_canvas_vg_container_child_get(root, name);
}

static Efl_Canvas_Vg_Node *
_fixture_shape(Vg_Fixture *fx, const char *name)
{
   Efl_Canvas_Vg_Node *node = _fixture_node(fx, name);

   fail_if(!node);
   fail_if(!efl_isa(node, EFL_CANVAS_VG_SHAPE_CLASS));
   return node;
}

static unsigned int
_fixture_children_count(Vg_Fixture *fx)
{
   Efl_Canvas_Vg_Node *root = efl_canvas_vg_object_root_node_get(fx->vg);
   Eina_Iterator *it;
   unsigned int count = 0;
   void *child;

   fail_if(!root);
   it = efl_canvas_vg_container_children_get(root);
   fail_if(!it);
   EINA_ITERATOR_FOREACH(it, child)
     count++;
   eina_iterator_free(it);
   return count;
}

static void
_assert_pixel(Vg_Fixture *fx, int x, int y, unsigned int argb)
{
   const unsigned int *pixels = ecore_evas_buffer_pixels_get(fx->ee);
   unsigned int got = pixels[(y * VG_W) + x];
   int shift;

   for (shift = 0; shift < 32; shift += 8)
     {
        int diff = (int)((got >> shift) & 0xff) - (int)((argb >> shift) & 0xff);

        ck_assert_msg((diff >= -2) && (diff <= 2),
                      "pixel (%d,%d) is %08x, expected %08x", x, y, got, argb);
     }
}

static void
_assert_rgba(int r, int g, int b, int a, int er, int eg, int eb, int ea)
{
   ck_assert_msg((r == er) && (g == eg) && (b == eb) && (a == ea),
                 "color (%d,%d,%d,%d), expected (%d,%d,%d,%d)",
                 r, g, b, a, er, eg, eb, ea);
}

static void
_assert_fill(Efl_Canvas_Vg_Node *shape, int r, int g, int b, int a)
{
   int fr, fg, fb, fa;

   efl_gfx_color_get(shape, &fr, &fg, &fb, &fa);
   _assert_rgba(fr, fg, fb, fa, r, g, b, a);
}

static void
_assert_stroke(Efl_Canvas_Vg_Node *shape, int r, int g, int b, int a)
{
   int sr, sg, sb, sa;

   efl_gfx_shape_stroke_color_get(shape, &sr, &sg, &sb, &sa);
   _assert_rgba(sr, sg, sb, sa, r, g, b, a);
}

static void
_assert_double(double got, double expected, double tolerance, const char *what)
{
   ck_assert_msg(fabs(got - expected) <= tolerance,
                 "%s is %f, expected %f", what, got, expected);
}

static void
_matrix_get(Efl_Canvas_Vg_Node *node, double m[9])
{
   const Eina_Matrix3 *matrix = efl_canvas_vg_node_transformation_get(node);

   if (!matrix)
     {
        memset(m, 0, 9 * sizeof(double));
        m[0] = m[4] = m[8] = 1.0;
        return;
     }
   eina_matrix3_values_get(matrix, &m[0], &m[1], &m[2], &m[3], &m[4], &m[5],
                           &m[6], &m[7], &m[8]);
}

static Eina_Bool
_tick_quit_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_fixture_step(Vg_Fixture *fx)
{
   ecore_timer_add(0.01, _tick_quit_cb, NULL);
   ecore_main_loop_begin();
   ecore_evas_manual_render(fx->ee);
}

/* Runs the main loop, calling sample after every frame, until the part
 * settles in the given state. Returns EINA_FALSE on timeout. */
static Eina_Bool
_fixture_run_until_state(Vg_Fixture *fx, const char *state,
                         Vg_Sample_Cb sample, void *data)
{
   double deadline = ecore_time_get() + VG_TRANSITION_TIMEOUT;

   while (ecore_time_get() < deadline)
     {
        Eina_Bool reached;

        _fixture_step(fx);
        reached = !strcmp(edje_object_part_state_get(fx->obj, "vg", NULL), state);
        if (sample) sample(fx, data);
        if (reached) return EINA_TRUE;
     }
   return EINA_FALSE;
}

EFL_START_TEST(edje_test_vector_use_named_tree)
{
   Vg_Fixture fx;

   _fixture_open(&fx, VG_EDJ, "ui/box_a");
   _fixture_shape(&fx, "body");
   ck_assert_uint_eq(_fixture_children_count(&fx), 1);
   ck_assert_int_eq(efl_canvas_vg_object_viewbox_get(fx.vg).w, VG_W);
   _assert_fill(_fixture_shape(&fx, "body"), 200, 0, 0, 255);
   _assert_pixel(&fx, 50, 50, 0xffc80000);
   _assert_pixel(&fx, 150, 150, VG_BACKGROUND);
   _fixture_close(&fx);

   _fixture_open(&fx, VG_EDJ, "ui/box_b");
   _fixture_shape(&fx, "body");
   ck_assert_uint_eq(_fixture_children_count(&fx), 1);
   _assert_fill(_fixture_shape(&fx, "body"), 0, 200, 0, 255);
   _assert_pixel(&fx, 40, 10, 0xff00c800);
   _assert_pixel(&fx, 10, 40, VG_BACKGROUND);
   _assert_pixel(&fx, 80, 20, VG_BACKGROUND);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_inline_tree)
{
   Vg_Fixture fx;
   Eina_Rect viewbox;

   _fixture_open(&fx, VG_EDJ, "ui/box_c");
   _fixture_shape(&fx, "tiny");
   fail_if(_fixture_node(&fx, "body"));
   ck_assert_uint_eq(_fixture_children_count(&fx), 1);
   viewbox = efl_canvas_vg_object_viewbox_get(fx.vg);
   ck_assert_int_eq(viewbox.w, 25);
   ck_assert_int_eq(viewbox.h, 25);
   _assert_fill(_fixture_shape(&fx, "tiny"), 0, 0, 200, 255);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_viewbox_fills_the_part)
{
   Vg_Fixture fx;

   _fixture_open(&fx, VG_EDJ, "ui/viewbox");
   _assert_pixel(&fx, 10, 10, 0xffc80000);
   _assert_pixel(&fx, 90, 90, 0xffc80000);
   _assert_pixel(&fx, 110, 50, VG_BACKGROUND);
   _assert_pixel(&fx, 50, 110, VG_BACKGROUND);

   evas_object_resize(fx.obj, VG_W / 2, VG_H);
   _fixture_render(&fx);
   _assert_pixel(&fx, 40, 90, 0xffc80000);
   _assert_pixel(&fx, 60, 50, VG_BACKGROUND);
   _assert_pixel(&fx, 40, 110, VG_BACKGROUND);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_node_transforms)
{
   Vg_Fixture fx;
   double m[9];

   _fixture_open(&fx, VG_EDJ, "ui/xform");

   _matrix_get(_fixture_shape(&fx, "moved"), m);
   _assert_double(m[0], 1.0, 0.001, "moved xx");
   _assert_double(m[2], 10.0, 0.001, "moved tx");
   _assert_double(m[5], 20.0, 0.001, "moved ty");

   _matrix_get(_fixture_shape(&fx, "scaled"), m);
   _assert_double(m[0], 2.0, 0.001, "scaled xx");
   _assert_double(m[4], 3.0, 0.001, "scaled yy");
   _assert_double(m[2], 0.0, 0.001, "scaled tx");

   _matrix_get(_fixture_shape(&fx, "turned"), m);
   _assert_double(m[0], 0.0, 0.001, "turned xx");
   _assert_double(m[1], -1.0, 0.001, "turned xy");
   _assert_double(m[3], 1.0, 0.001, "turned yx");
   _assert_double(m[2], 70.0, 0.001, "turned tx");
   _assert_double(m[5], 50.0, 0.001, "turned ty");

   _matrix_get(_fixture_shape(&fx, "matrix"), m);
   _assert_double(m[0], 1.0, 0.001, "matrix xx");
   _assert_double(m[2], 120.0, 0.001, "matrix tx");
   _assert_double(m[5], 100.0, 0.001, "matrix ty");

   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_override_applied_and_reverted)
{
   Vg_Fixture fx;
   Efl_Canvas_Vg_Node *body;
   int i;

   _fixture_open(&fx, VG_EDJ, "ui/box_a_hover");
   body = _fixture_shape(&fx, "body");
   _assert_double(efl_gfx_shape_stroke_width_get(body), 0.0, 0.001,
                  "default stroke width");
   _assert_fill(body, 200, 0, 0, 255);
   _assert_pixel(&fx, 50, 50, 0xffc80000);

   /* The overrides are applied on a copy of the tree: switching back and
    * forth must always give the same result. */
   for (i = 0; i < 3; i++)
     {
        _fixture_signal(&fx, "test,hover");
        body = _fixture_shape(&fx, "body");
        _assert_double(efl_gfx_shape_stroke_width_get(body), 4.0, 0.001,
                       "hover stroke width");
        _assert_fill(body, 200, 200, 0, 255);
        _assert_stroke(body, 30, 30, 30, 255);
        _assert_pixel(&fx, 50, 50, 0xffc8c800);
        _assert_pixel(&fx, 99, 50, 0xff1e1e1e);

        _fixture_signal(&fx, "test,default");
        body = _fixture_shape(&fx, "body");
        _assert_double(efl_gfx_shape_stroke_width_get(body), 0.0, 0.001,
                       "default stroke width");
        _assert_fill(body, 200, 0, 0, 255);
        _assert_pixel(&fx, 50, 50, 0xffc80000);
        _assert_pixel(&fx, 99, 50, 0xffc80000);
     }
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_override_visibility)
{
   Vg_Fixture fx;

   _fixture_open(&fx, VG_EDJ, "ui/box_hidden");
   ck_assert(efl_gfx_entity_visible_get(_fixture_shape(&fx, "body")));
   _assert_pixel(&fx, 50, 50, 0xffc80000);

   _fixture_signal(&fx, "test,hide");
   ck_assert(!efl_gfx_entity_visible_get(_fixture_shape(&fx, "body")));
   _assert_pixel(&fx, 50, 50, VG_BACKGROUND);

   _fixture_signal(&fx, "test,default");
   ck_assert(efl_gfx_entity_visible_get(_fixture_shape(&fx, "body")));
   _assert_pixel(&fx, 50, 50, 0xffc80000);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_override_inheritance)
{
   Vg_Fixture fx;
   Efl_Canvas_Vg_Node *body;

   _fixture_open(&fx, VG_EDJ, "ui/box_inherit_merge");
   body = _fixture_shape(&fx, "body");
   _assert_double(efl_gfx_shape_stroke_width_get(body), 2.0, 0.001,
                  "default stroke width");
   _assert_fill(body, 200, 0, 0, 255);

   /* "active" overrides the fill and keeps the stroke width it inherits. */
   _fixture_signal(&fx, "test,active");
   body = _fixture_shape(&fx, "body");
   _assert_double(efl_gfx_shape_stroke_width_get(body), 2.0, 0.001,
                  "inherited stroke width");
   _assert_fill(body, 200, 200, 0, 255);
   _assert_pixel(&fx, 50, 50, 0xffc8c800);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_objects_are_independent)
{
   Vg_Fixture hovered, idle;

   _fixture_open(&hovered, VG_EDJ, "ui/box_a_hover");
   _fixture_open(&idle, VG_EDJ, "ui/box_a_hover");

   _fixture_signal(&hovered, "test,hover");
   _fixture_render(&idle);

   _assert_fill(_fixture_shape(&hovered, "body"), 200, 200, 0, 255);
   _assert_fill(_fixture_shape(&idle, "body"), 200, 0, 0, 255);
   _assert_pixel(&idle, 50, 50, 0xffc80000);

   _fixture_close(&hovered);
   _fixture_close(&idle);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_color_class_resolved)
{
   Vg_Fixture fx;
   Efl_Canvas_Vg_Node *body;

   _fixture_open(&fx, VG_EDJ, "ui/box_classed");
   body = _fixture_shape(&fx, "body");
   _assert_fill(body, 80, 140, 255, 255);
   _assert_stroke(body, 30, 30, 30, 255);
   _assert_pixel(&fx, 50, 50, 0xff508cff);
   _assert_pixel(&fx, 99, 50, 0xff1e1e1e);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_color_class_retint)
{
   Vg_Fixture fx;
   Efl_Canvas_Vg_Node *body;

   _fixture_open(&fx, VG_EDJ, "ui/box_classed");

   fail_unless(edje_object_color_class_set(fx.obj, "vg_outline",
                                           255, 0, 0, 255,
                                           0, 0, 0, 0, 0, 0, 0, 0));
   _fixture_render(&fx);
   body = _fixture_shape(&fx, "body");
   _assert_stroke(body, 255, 0, 0, 255);
   _assert_fill(body, 80, 140, 255, 255);
   _assert_pixel(&fx, 99, 50, 0xffff0000);

   fail_unless(edje_object_color_class_set(fx.obj, "vg_accent",
                                           200, 50, 50, 255,
                                           0, 0, 0, 0, 0, 0, 0, 0));
   _fixture_render(&fx);
   body = _fixture_shape(&fx, "body");
   _assert_fill(body, 200, 50, 50, 255);
   _assert_stroke(body, 255, 0, 0, 255);
   _assert_pixel(&fx, 50, 50, 0xffc83232);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_color_class_del_and_clear)
{
   Vg_Fixture fx;

   _fixture_open(&fx, VG_EDJ, "ui/box_classed");
   fail_unless(edje_object_color_class_set(fx.obj, "vg_accent",
                                           200, 50, 50, 255,
                                           0, 0, 0, 0, 0, 0, 0, 0));
   _fixture_render(&fx);
   _assert_fill(_fixture_shape(&fx, "body"), 200, 50, 50, 255);

   /* The class of the file applies again. */
   edje_object_color_class_del(fx.obj, "vg_accent");
   _fixture_render(&fx);
   _assert_fill(_fixture_shape(&fx, "body"), 80, 140, 255, 255);

   fail_unless(edje_object_color_class_set(fx.obj, "vg_outline",
                                           255, 0, 0, 255,
                                           0, 0, 0, 0, 0, 0, 0, 0));
   _fixture_render(&fx);
   _assert_stroke(_fixture_shape(&fx, "body"), 255, 0, 0, 255);
   edje_object_color_class_clear(fx.obj);
   _fixture_render(&fx);
   _assert_stroke(_fixture_shape(&fx, "body"), 30, 30, 30, 255);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_override_gradient_and_path)
{
   Vg_Fixture fx;
   Efl_Canvas_Vg_Node *body;
   const Efl_Gfx_Path_Command_Type *commands;
   const double *points;

   _fixture_open(&fx, VG_EDJ, "ui/override_gradient");
   body = _fixture_shape(&fx, "body");
   ck_assert_ptr_eq(efl_canvas_vg_shape_fill_get(body), NULL);
   _assert_pixel(&fx, 50, 50, 0xffc80000);
   _assert_pixel(&fx, 150, 150, VG_BACKGROUND);

   _fixture_signal(&fx, "test,alt");
   body = _fixture_shape(&fx, "body");
   ck_assert_ptr_eq(efl_canvas_vg_shape_fill_get(body),
                    _fixture_node(&fx, "grad"));
   _test_path_get(body, &commands, &points);
   _assert_double(points[2], 100.0, 0.001, "overridden path");
   _assert_pixel(&fx, 150, 150, 0xffbfbf40);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_color_class_override_clear)
{
   Vg_Fixture fx;
   Efl_Canvas_Vg_Node *body;

   _fixture_open(&fx, VG_EDJ, "ui/box_class_clear");
   body = _fixture_shape(&fx, "body");
   _assert_stroke(body, 30, 30, 30, 255);

   /* The override drops the class binding and uses its own color. */
   _fixture_signal(&fx, "test,raw");
   body = _fixture_shape(&fx, "body");
   _assert_stroke(body, 100, 200, 50, 255);
   _assert_pixel(&fx, 99, 50, 0xff64c832);
   _fixture_close(&fx);
}
EFL_END_TEST

typedef struct
{
   double stroke_width;
   double fill_r;
   double fill_b;
   double stroke_r;
   double tx;
   double viewbox_w;
   double dash;
   double path_x0;
   double path_x1;
   double stop_r;
   unsigned int stops;
} Morph_Sample;

typedef struct
{
   double previous;
   double direction;
   unsigned int intermediate;
   unsigned int samples;
} Morph_Run;

static void
_morph_read(Vg_Fixture *fx, Morph_Sample *s)
{
   Efl_Canvas_Vg_Node *body = _fixture_shape(fx, "body");
   Efl_Canvas_Vg_Node *grad = _fixture_node(fx, "grad");
   const Efl_Gfx_Path_Command_Type *commands;
   const Efl_Gfx_Gradient_Stop *stops;
   const Efl_Gfx_Dash *dash;
   const double *points;
   unsigned int dash_count;
   int r, g, b, a;
   double m[9];

   fail_if(!grad);
   s->stroke_width = efl_gfx_shape_stroke_width_get(body);
   efl_gfx_color_get(body, &r, &g, &b, &a);
   s->fill_r = r;
   s->fill_b = b;
   efl_gfx_shape_stroke_color_get(body, &r, &g, &b, &a);
   s->stroke_r = r;
   _matrix_get(body, m);
   s->tx = m[2];
   s->viewbox_w = efl_canvas_vg_object_viewbox_get(fx->vg).w;
   _test_dash_get(body, &dash, &dash_count);
   fail_if(dash_count < 1);
   s->dash = dash[0].length;
   _test_path_get(body, &commands, &points);
   s->path_x0 = points[0];
   s->path_x1 = points[2];
   _test_stops_get(grad, &stops, &s->stops);
   fail_if(s->stops < 1);
   s->stop_r = stops[0].r;
}

/* Every animated property must sit at the same position between the two
 * descriptions, whatever the frame time was. */
static void
_morph_check_fraction(const Morph_Sample *s, double f)
{
   _assert_double(s->stroke_width, 2.0 + (8.0 * f), 0.001, "stroke width");
   _assert_double(s->fill_r, 200.0 * (1.0 - f), 2.0, "fill red");
   _assert_double(s->fill_b, 200.0 * f, 2.0, "fill blue");
   _assert_double(s->stroke_r, 250.0 * f, 2.0, "stroke red");
   _assert_double(s->tx, 100.0 * f, 0.5, "translation");
   _assert_double(s->viewbox_w, 100.0 + (100.0 * f), 1.0, "viewbox width");
   _assert_double(s->dash, 4.0 + (4.0 * f), 0.01, "dash length");
   _assert_double(s->path_x0, 20.0 * f, 0.01, "path first x");
   _assert_double(s->path_x1, 100.0 - (20.0 * f), 0.01, "path second x");
   _assert_double(s->stop_r, 255.0 * f, 2.0, "gradient stop red");
   ck_assert_uint_eq(s->stops, 2);
}

static void
_morph_sample_cb(Vg_Fixture *fx, void *data)
{
   Morph_Run *run = data;
   Morph_Sample s;
   double f;

   _morph_read(fx, &s);
   f = (s.stroke_width - 2.0) / 8.0;
   _morph_check_fraction(&s, f);
   ck_assert_msg((run->direction * (f - run->previous)) >= -0.001,
                 "transition went backwards: %f after %f", f, run->previous);
   run->previous = f;
   run->samples++;
   if ((f > 0.02) && (f < 0.98)) run->intermediate++;
}

EFL_START_TEST(edje_test_vector_transition_properties)
{
   Vg_Fixture fx;
   Morph_Run run;
   Morph_Sample s;

   _fixture_open(&fx, VG_EDJ, "ui/morph");
   _morph_read(&fx, &s);
   _morph_check_fraction(&s, 0.0);

   memset(&run, 0, sizeof(run));
   run.direction = 1.0;
   edje_object_signal_emit(fx.obj, "test,go", "test");
   fail_unless(_fixture_run_until_state(&fx, "end", _morph_sample_cb, &run));
   ck_assert_uint_ge(run.intermediate, 1);
   _morph_read(&fx, &s);
   _morph_check_fraction(&s, 1.0);

   memset(&run, 0, sizeof(run));
   run.previous = 1.0;
   run.direction = -1.0;
   edje_object_signal_emit(fx.obj, "test,back", "test");
   fail_unless(_fixture_run_until_state(&fx, "default", _morph_sample_cb, &run));
   ck_assert_uint_ge(run.intermediate, 1);
   _morph_read(&fx, &s);
   _morph_check_fraction(&s, 0.0);
   _fixture_close(&fx);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_state_jump_without_transition)
{
   Vg_Fixture fx;
   Morph_Sample s;

   _fixture_open(&fx, VG_EDJ, "ui/morph");
   _fixture_signal(&fx, "test,jump");
   _morph_read(&fx, &s);
   _morph_check_fraction(&s, 1.0);
   _fixture_close(&fx);
}
EFL_END_TEST

static void
_stroke_width_sample_cb(Vg_Fixture *fx, void *data)
{
   Morph_Run *run = data;
   double w = efl_gfx_shape_stroke_width_get(_fixture_shape(fx, "body"));

   ck_assert_msg((w >= 1.999) && (w <= 10.001),
                 "stroke width %f outside of the two states", w);
   ck_assert_msg(w >= (run->previous - 0.001),
                 "stroke width went backwards: %f after %f", w, run->previous);
   run->previous = w;
   if ((w > 2.5) && (w < 9.5)) run->intermediate++;
}

EFL_START_TEST(edje_test_vector_transition_override_value)
{
   Vg_Fixture fx;
   Morph_Run run;

   _fixture_open(&fx, VG_EDJ, "ui/box_a_transition");
   _assert_double(efl_gfx_shape_stroke_width_get(_fixture_shape(&fx, "body")),
                  2.0, 0.001, "initial stroke width");

   memset(&run, 0, sizeof(run));
   edje_object_signal_emit(fx.obj, "test,activate", "test");
   fail_unless(_fixture_run_until_state(&fx, "active",
                                        _stroke_width_sample_cb, &run));
   ck_assert_uint_ge(run.intermediate, 1);
   _assert_double(efl_gfx_shape_stroke_width_get(_fixture_shape(&fx, "body")),
                  10.0, 0.001, "final stroke width");
   _fixture_close(&fx);
}
EFL_END_TEST

static void
_angle_sample_cb(Vg_Fixture *fx, void *data)
{
   Morph_Run *run = data;
   double m[9];

   _matrix_get(_fixture_shape(fx, "body"), m);
   /* 350 to 10 degrees through 0: never anywhere near 180 degrees. */
   ck_assert_msg(m[0] > 0.9, "rotation took the long way: xx is %f", m[0]);
   if (fabs(m[3]) < 0.05) run->intermediate++;
   run->samples++;
}

EFL_START_TEST(edje_test_vector_transition_rotation_shortest_arc)
{
   Vg_Fixture fx;
   Morph_Run run;
   double m[9];

   _fixture_open(&fx, VG_EDJ, "ui/morph_angle");
   _matrix_get(_fixture_shape(&fx, "body"), m);
   _assert_double(m[3], sin(350.0 * M_PI / 180.0), 0.001, "initial yx");

   memset(&run, 0, sizeof(run));
   edje_object_signal_emit(fx.obj, "test,go", "test");
   fail_unless(_fixture_run_until_state(&fx, "end", _angle_sample_cb, &run));
   ck_assert_uint_ge(run.intermediate, 1);
   _matrix_get(_fixture_shape(&fx, "body"), m);
   _assert_double(m[3], sin(10.0 * M_PI / 180.0), 0.001, "final yx");
   _fixture_close(&fx);
}
EFL_END_TEST

/* Matrix of translate (40 f, 20 f), then rotate (90 f degrees), then scale
 * (1 + f, 1 + 2 f). */
static void
_transform_sample_cb(Vg_Fixture *fx, void *data)
{
   Morph_Run *run = data;
   double m[9], f, angle;

   _matrix_get(_fixture_shape(fx, "body"), m);
   f = m[2] / 40.0;
   angle = 90.0 * f * M_PI / 180.0;
   _assert_double(m[5], 20.0 * f, 0.01, "translation y");
   _assert_double(m[0], (1.0 + f) * cos(angle), 0.01, "xx");
   _assert_double(m[3], (1.0 + f) * sin(angle), 0.01, "yx");
   _assert_double(m[1], -(1.0 + (2.0 * f)) * sin(angle), 0.01, "xy");
   _assert_double(m[4], (1.0 + (2.0 * f)) * cos(angle), 0.01, "yy");
   if ((f > 0.02) && (f < 0.98)) run->intermediate++;
}

EFL_START_TEST(edje_test_vector_transition_translate_rotate_scale)
{
   Vg_Fixture fx;
   Morph_Run run;

   _fixture_open(&fx, VG_EDJ, "ui/morph_transform");
   memset(&run, 0, sizeof(run));
   edje_object_signal_emit(fx.obj, "test,go", "test");
   fail_unless(_fixture_run_until_state(&fx, "end", _transform_sample_cb, &run));
   ck_assert_uint_ge(run.intermediate, 1);
   _transform_sample_cb(&fx, &run);
   _fixture_close(&fx);
}
EFL_END_TEST

static void
_visibility_sample_cb(Vg_Fixture *fx, void *data)
{
   Morph_Run *run = data;
   Eina_Bool appear = efl_gfx_entity_visible_get(_fixture_shape(fx, "appear"));
   Eina_Bool vanish = efl_gfx_entity_visible_get(_fixture_shape(fx, "vanish"));

   if (!strcmp(edje_object_part_state_get(fx->obj, "vg", NULL), "end")) return;
   ck_assert_msg(appear && vanish, "appear %d, vanish %d during the transition",
                 appear, vanish);
   run->samples++;
}

EFL_START_TEST(edje_test_vector_transition_visibility)
{
   Vg_Fixture fx;
   Morph_Run run;

   _fixture_open(&fx, VG_EDJ, "ui/morph_visibility");
   ck_assert(!efl_gfx_entity_visible_get(_fixture_shape(&fx, "appear")));
   ck_assert(efl_gfx_entity_visible_get(_fixture_shape(&fx, "vanish")));

   memset(&run, 0, sizeof(run));
   edje_object_signal_emit(fx.obj, "test,go", "test");
   fail_unless(_fixture_run_until_state(&fx, "end", _visibility_sample_cb, &run));
   ck_assert_uint_ge(run.samples, 1);
   ck_assert(efl_gfx_entity_visible_get(_fixture_shape(&fx, "appear")));
   ck_assert(!efl_gfx_entity_visible_get(_fixture_shape(&fx, "vanish")));
   _fixture_close(&fx);
}
EFL_END_TEST

static void
_path_structure_sample_cb(Vg_Fixture *fx, void *data)
{
   Morph_Run *run = data;
   const Efl_Gfx_Path_Command_Type *commands;
   const double *points;
   unsigned int count, points_count;

   _test_path_get(_fixture_shape(fx, "body"), &commands, &points);
   efl_gfx_path_length_get(_fixture_shape(fx, "body"), &count, &points_count);
   /* The paths have 2 and 3 commands: once the path of the end state shows it
    * must stay. */
   ck_assert_msg((count == 2) || (count == 3), "%u path commands", count);
   ck_assert_msg(count >= run->previous, "path went back to the start one");
   run->previous = count;
   if (count == 2) run->intermediate++;
}

EFL_START_TEST(edje_test_vector_transition_path_structure_mismatch)
{
   Vg_Fixture fx;
   Morph_Run run;

   _fixture_open(&fx, VG_EDJ, "ui/morph_path_structure");
   memset(&run, 0, sizeof(run));
   edje_object_signal_emit(fx.obj, "test,go", "test");
   fail_unless(_fixture_run_until_state(&fx, "end", _path_structure_sample_cb, &run));
   ck_assert_uint_ge(run.intermediate, 1);
   _path_structure_sample_cb(&fx, &run);
   ck_assert_double_eq(run.previous, 3);
   _fixture_close(&fx);
}
EFL_END_TEST

static void
_stops_sample_cb(Vg_Fixture *fx, void *data)
{
   Morph_Run *run = data;
   const Efl_Gfx_Gradient_Stop *stops;
   unsigned int count;

   _test_stops_get(_fixture_node(fx, "grad"), &stops, &count);
   ck_assert_msg((count == 2) || (count == 3), "gradient has %u stops", count);
   run->samples++;
}

EFL_START_TEST(edje_test_vector_transition_stop_count_mismatch)
{
   Vg_Fixture fx;
   Morph_Run run;
   const Efl_Gfx_Gradient_Stop *stops;
   unsigned int count;

   _fixture_open(&fx, VG_EDJ, "ui/morph_stops");
   _test_stops_get(_fixture_node(&fx, "grad"), &stops, &count);
   ck_assert_uint_eq(count, 2);

   memset(&run, 0, sizeof(run));
   edje_object_signal_emit(fx.obj, "test,go", "test");
   fail_unless(_fixture_run_until_state(&fx, "end", _stops_sample_cb, &run));
   _test_stops_get(_fixture_node(&fx, "grad"), &stops, &count);
   ck_assert_uint_eq(count, 3);
   ck_assert_int_eq(stops[1].g, 255);
   _fixture_close(&fx);
}
EFL_END_TEST

typedef struct
{
   Eina_Tmpstr *dir;
   Eina_Strbuf *log;
   int status;
} Cc_Run;

static void
_cc_begin(Cc_Run *run)
{
   fail_unless(eina_file_mkdtemp("edje_vector_cc_XXXXXX", &run->dir));
   run->log = eina_strbuf_new();
   fail_if(!run->log);
   run->status = -1;
}

static void
_cc_end(Cc_Run *run)
{
   ecore_file_recursive_rm(run->dir);
   eina_tmpstr_del(run->dir);
   eina_strbuf_free(run->log);
}

static void
_cc_file_write(Cc_Run *run, const char *name, const char *content)
{
   char path[PATH_MAX];
   FILE *f;

   snprintf(path, sizeof(path), "%s/%s", run->dir, name);
   f = fopen(path, "w");
   fail_if(!f);
   fputs(content, f);
   fclose(f);
}

/* Compiles test.edc from the run directory with the edje_cc built together
 * with the tests. The merged stdout and stderr end up in run->log. */
static void
_cc_compile(Cc_Run *run, const char *flags, const char *env)
{
   char cmd[PATH_MAX * 4];
   char buf[1024];
   FILE *p;
   int status;

   snprintf(cmd, sizeof(cmd),
            "EFL_RUN_IN_TREE=1 %s \"%s\" -beta -fd \"%s\" -id \"%s\" %s "
            "\"%s/test.edc\" \"%s/test.edj\" 2>&1",
            env ? env : "", EDJE_CC_PATH, run->dir, run->dir,
            flags ? flags : "", run->dir, run->dir);
   p = popen(cmd, "r");
   fail_if(!p);
   while (fgets(buf, sizeof(buf), p))
     eina_strbuf_append(run->log, buf);
   status = pclose(p);
   run->status = WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static const char *
_cc_log(Cc_Run *run)
{
   return eina_strbuf_string_get(run->log);
}

static void
_cc_expect_error(const char *edc, const char *code, const char *flags)
{
   Cc_Run run;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, flags, NULL);
   ck_assert_msg(run.status != 0, "%s did not stop the compilation:\n%s",
                 code, _cc_log(&run));
   ck_assert_msg(strstr(_cc_log(&run), code), "%s not reported:\n%s",
                 code, _cc_log(&run));
   _cc_end(&run);
}

static void
_cc_expect_warning(const char *edc, const char *code)
{
   Cc_Run run;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "%s stopped the compilation:\n%s",
                 code, _cc_log(&run));
   ck_assert_msg(strstr(_cc_log(&run), code), "%s not reported:\n%s",
                 code, _cc_log(&run));
   _cc_end(&run);
}

static void
_cc_expect_clean(const char *edc, const char *code)
{
   Cc_Run run;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   ck_assert_msg(!strstr(_cc_log(&run), code), "unexpected %s:\n%s",
                 code, _cc_log(&run));
   _cc_end(&run);
}

static const char _edc_topology_mismatch[] =
   "collections {\n"
   "   group { name: \"g\";\n"
   "      parts { part { name: \"vg\"; type: VECTOR;\n"
   "         description { state: \"default\" 0.0;\n"
   "            vector { shape { name: \"body\";\n"
   "               path: \"M0,0 L100,100 Z\"; fill.color: 200 0 0 255; } }\n"
   "         }\n"
   "         description { state: \"hover\" 0.0;\n"
   "            vector { shape { name: \"body\";\n"
   "               path: \"M50,0 L100,50 L50,100 Z\"; fill.color: 0 200 0 255; } }\n"
   "         }\n"
   "      } }\n"
   "   }\n"
   "}\n";

static const char _edc_same_topology[] =
   "collections {\n"
   "   group { name: \"g\";\n"
   "      parts { part { name: \"vg\"; type: VECTOR;\n"
   "         description { state: \"default\" 0.0;\n"
   "            vector { shape { name: \"body\";\n"
   "               path: \"M0,0 L100,100 Z\"; fill.color: 200 0 0 255; } }\n"
   "         }\n"
   "         description { state: \"hover\" 0.0;\n"
   "            vector { shape { name: \"body\";\n"
   "               path: \"M50,50 L75,75 Z\"; fill.color: 0 200 0 255; } }\n"
   "         }\n"
   "      } }\n"
   "   }\n"
   "}\n";

EFL_START_TEST(edje_test_vector_diag_duplicate_node_name)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "      shape { name: \"body\"; path: \"M5,5 L15,15\";\n"
      "              fill.color: 0 200 0 255; }\n"
      "   } }\n"
      "}\n";

   _cc_expect_error(edc, "VEC001", NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_unknown_override_target)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            vector.use: \"t\";\n"
      "            vector.shape { target: \"missing\"; visible: 0; }\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _cc_expect_error(edc, "VEC002", NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_invalid_path)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"$$invalid$$\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "}\n";

   _cc_expect_error(edc, "VEC003", NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_topology_mismatch)
{
   _cc_expect_warning(_edc_topology_mismatch, "VEC004");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_topology_match_is_silent)
{
   _cc_expect_clean(_edc_same_topology, "VEC004");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_topology_escalation)
{
   _cc_expect_error(_edc_topology_mismatch, "VEC004",
                    "-W vector-topology=error");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_unknown_tree)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            vector.use: \"nothing\";\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _cc_expect_error(edc, "VEC005", NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_two_trees_in_one_description)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"a\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "                 fill.color: 200 0 0 255; } }\n"
      "      vector { name: \"b\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "                 fill.color: 0 200 0 255; } }\n"
      "   }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            vector.use: \"a\";\n"
      "            vector.use: \"b\";\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _cc_expect_error(edc, "VEC006", NULL);
}
EFL_END_TEST

static const char _edc_lottie_two_states[] =
   "images { vector: \"fake.json\"; }\n"
   "collections {\n"
   "   group { name: \"g\";\n"
   "      parts { part { name: \"v\"; type: VECTOR;\n"
   "         description { state: \"default\" 0.0;\n"
   "            image { normal: \"fake.json\"; } }\n"
   "         description { state: \"alt\" 0.0;\n"
   "            image { normal: \"fake.json\"; } }\n"
   "      } }\n"
   "   }\n"
   "}\n";

static const char _lottie_json[] =
   "{\"v\":\"5.6\",\"fr\":30,\"ip\":0,\"op\":30,\"w\":100,"
   "\"h\":100,\"nm\":\"test\",\"ddd\":0,\"assets\":[],\"layers\":[]}";

EFL_START_TEST(edje_test_vector_diag_lottie_is_info)
{
   Cc_Run run;

   _cc_begin(&run);
   _cc_file_write(&run, "fake.json", _lottie_json);
   _cc_file_write(&run, "test.edc", _edc_lottie_two_states);
   _cc_compile(&run, NULL, "EINA_LOG_LEVELS=edje_cc:3");
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   ck_assert_msg(strstr(_cc_log(&run), "VEC007"), "VEC007 not reported:\n%s",
                 _cc_log(&run));
   _cc_end(&run);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_info_is_silent_by_default)
{
   Cc_Run run;

   _cc_begin(&run);
   _cc_file_write(&run, "fake.json", _lottie_json);
   _cc_file_write(&run, "test.edc", _edc_lottie_two_states);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   ck_assert_msg(!strstr(_cc_log(&run), "VEC007"), "VEC007 printed:\n%s",
                 _cc_log(&run));
   _cc_end(&run);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_node_type_mismatch)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t1\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "                 fill.color: 200 0 0 255; } }\n"
      "      vector { name: \"t2\"; container { name: \"body\"; } }\n"
      "   }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"v\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"t1\"; }\n"
      "         description { state: \"alt\" 0.0; vector.use: \"t2\"; }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _cc_expect_warning(edc, "VEC009");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_node_type_match_is_silent)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"ta\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "                 fill.color: 200 0 0 255; } }\n"
      "      vector { name: \"tb\";\n"
      "         shape { name: \"body\"; path: \"M5,5 L15,15\";\n"
      "                 fill.color: 0 0 200 255; } }\n"
      "   }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"v\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"ta\"; }\n"
      "         description { state: \"alt\" 0.0; vector.use: \"tb\"; }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _cc_expect_clean(edc, "VEC009");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_undeclared_color_class)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color_class: \"undeclared_class\"; }\n"
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _cc_expect_warning(edc, "VEC011");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_missing_fill)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\"; }\n"
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _cc_expect_warning(edc, "VEC012");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_transform_forms_conflict)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\"; viewbox: 0 0 1 1;\n"
      "      shape { name: \"s\"; path: \"M0,0 L1,1\";\n"
      "              fill.color: 255 0 0 255;\n"
      "              transform.matrix: 1 0 0  0 1 0  0 0 1;\n"
      "              transform.rotate: 30; }\n"
      "   } }\n"
      "   group { name: \"x\"; parts { part { name: \"v\"; type: VECTOR;\n"
      "      description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "   } } }\n"
      "}\n";

   _cc_expect_error(edc, "VEC014", NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_transform_forms_across_states)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\"; viewbox: 0 0 1 1;\n"
      "      shape { name: \"s\"; path: \"M0,0 L1,1\";\n"
      "              fill.color: 255 0 0 255;\n"
      "              transform.matrix: 1 0 0  0 1 0  0 0 1; }\n"
      "   } }\n"
      "   group { name: \"x\"; parts { part { name: \"v\"; type: VECTOR;\n"
      "      description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "      description { state: \"alt\" 0.0; inherit: \"default\" 0.0;\n"
      "         vector.shape { target: \"s\"; transform.rotate: 45; } }\n"
      "   } } }\n"
      "}\n";

   _cc_expect_clean(edc, "VEC014");
}
EFL_END_TEST

#define VG_NESTED_TREE \
   "container { name: \"a\"; transform.translate: 10 20;\n" \
   "   shape { name: \"a1\"; path: \"M100,100 L160,100 L160,160 L100,160 Z\";\n" \
   "           fill.color: 0 200 0 255; }\n" \
   "   container { name: \"b\"; transform.translate: 3 4;\n" \
   "      container { name: \"c\"; transform.translate: 5 6;\n" \
   "         shape { name: \"c1\"; path: \"M0,0 L60,0 L60,60 L0,60 Z\";\n" \
   "                 fill.color: 200 0 0 255; }\n" \
   "      }\n" \
   "      shape { name: \"b1\"; path: \"M0,0 L10,0 L10,10 Z\";\n" \
   "              fill.color: 0 0 200 255; }\n" \
   "   }\n" \
   "   shape { name: \"a2\"; path: \"M0,0 L10,0 L10,10 Z\";\n" \
   "           fill.color: 0 0 200 255; }\n" \
   "}\n" \
   "container { name: \"d\"; transform.scale: 1.2 1.2;\n" \
   "   shape { name: \"d1\"; path: \"M0,120 L40,120 L40,160 L0,160 Z\";\n" \
   "           fill.color: 200 200 0 255; }\n" \
   "}\n" \
   "shape { name: \"top\"; path: \"M150,0 L190,0 L190,40 L150,40 Z\";\n" \
   "        fill.color: 200 0 200 255; }\n"

static Efl_Canvas_Vg_Node *
_nested_child(Efl_Canvas_Vg_Node *parent, const char *name, double tx, double ty)
{
   Efl_Canvas_Vg_Node *child;
   double m[9];

   child = efl_canvas_vg_container_child_get(parent, name);
   ck_assert_msg(child, "node %s is not a child of its container", name);
   ck_assert_ptr_eq(efl_parent_get(child), parent);
   ck_assert_str_eq(efl_name_get(child), name);
   _matrix_get(child, m);
   _assert_double(m[2], tx, 0.001, name);
   _assert_double(m[5], ty, 0.001, name);
   return child;
}

static void
_nested_tree_assert(Vg_Fixture *fx)
{
   Efl_Canvas_Vg_Node *root = efl_canvas_vg_object_root_node_get(fx->vg);
   Efl_Canvas_Vg_Node *a, *b, *c, *d;
   double m[9];

   ck_assert_uint_eq(_fixture_children_count(fx), 3);
   a = _nested_child(root, "a", 10, 20);
   ck_assert(efl_isa(a, EFL_CANVAS_VG_CONTAINER_CLASS));
   _nested_child(root, "d", 0, 0);
   _nested_child(root, "top", 0, 0);
   _nested_child(a, "a1", 0, 0);
   _nested_child(a, "a2", 0, 0);
   b = _nested_child(a, "b", 3, 4);
   ck_assert(efl_isa(b, EFL_CANVAS_VG_CONTAINER_CLASS));
   _nested_child(b, "b1", 0, 0);
   c = _nested_child(b, "c", 5, 6);
   ck_assert(efl_isa(c, EFL_CANVAS_VG_CONTAINER_CLASS));
   ck_assert(efl_isa(_nested_child(c, "c1", 0, 0), EFL_CANVAS_VG_SHAPE_CLASS));
   d = efl_canvas_vg_container_child_get(root, "d");
   _matrix_get(d, m);
   _assert_double(m[0], 1.2, 0.001, "d xx");
   _assert_double(m[4], 1.2, 0.001, "d yy");
   fail_if(efl_canvas_vg_container_child_get(root, "c1"));
   fail_if(efl_canvas_vg_container_child_get(root, "b"));

   /* The nested translations add up: c1 is drawn at (18,30). Samples stay
    * inside the untransformed bounds of each path, as the software engine
    * clips a transformed shape to them. */
   _assert_pixel(fx, 40, 40, 0xffc80000);
   _assert_pixel(fx, 10, 10, VG_BACKGROUND);
   _assert_pixel(fx, 130, 140, 0xff00c800);
   _assert_pixel(fx, 20, 150, 0xffc8c800);
   _assert_pixel(fx, 170, 20, 0xffc800c8);
}

static void
_nested_compile_assert(const char *edc)
{
   Cc_Run run;
   char edj[PATH_MAX];
   Vg_Fixture fx;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   snprintf(edj, sizeof(edj), "%s/test.edj", run.dir);
   _fixture_open(&fx, edj, "g");
   _nested_tree_assert(&fx);
   _fixture_close(&fx);
   _cc_end(&run);
}

EFL_START_TEST(edje_test_vector_nested_containers_toplevel)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\"; viewbox: 0 0 200 200;\n"
      VG_NESTED_TREE
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _nested_compile_assert(edc);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_nested_containers_inline)
{
   static const char edc[] =
      "collections {\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            vector { viewbox: 0 0 200 200;\n"
      VG_NESTED_TREE
      "            }\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _nested_compile_assert(edc);
}
EFL_END_TEST

/* Compiles edc, and checks that the log has the code once. */
static void
_cc_expect_error_once(const char *edc, const char *code, const char *flags,
                      const char *location)
{
   Cc_Run run;
   const char *first;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, flags, NULL);
   ck_assert_msg(run.status != 0, "%s did not stop the compilation:\n%s",
                 code, _cc_log(&run));
   first = strstr(_cc_log(&run), code);
   ck_assert_msg(first, "%s not reported:\n%s", code, _cc_log(&run));
   ck_assert_msg(!strstr(first + 1, code), "%s reported twice:\n%s", code,
                 _cc_log(&run));
   if (location)
     ck_assert_msg(strstr(_cc_log(&run), location), "no %s in:\n%s", location,
                   _cc_log(&run));
   _cc_end(&run);
}

EFL_START_TEST(edje_test_vector_diag_error_is_reported_once)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "      shape { name: \"body\"; path: \"M5,5 L15,15\";\n"
      "              fill.color: 0 200 0 255; }\n"
      "   } }\n"
      "}\n";

   _cc_expect_error_once(edc, "VEC001", NULL, NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_location)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\";\n"
      "              path: \"$$invalid$$\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "}\n";

   _cc_expect_error_once(edc, "VEC003", NULL, "test.edc:4:");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_option_unknown_code)
{
   Cc_Run run;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", _edc_same_topology);
   _cc_compile(&run, "-W VEC999=error", NULL);
   ck_assert_msg(run.status != 0, "unknown code accepted:\n%s", _cc_log(&run));
   ck_assert_msg(strstr(_cc_log(&run), "VEC999"), "VEC999 not named:\n%s",
                 _cc_log(&run));
   _cc_end(&run);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_option_demotes_error)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"$$invalid$$\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "}\n";
   Cc_Run run;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, "-WVEC003=warn", NULL);
   ck_assert_msg(run.status == 0, "VEC003 stopped the compilation:\n%s",
                 _cc_log(&run));
   ck_assert_msg(strstr(_cc_log(&run), "VEC003"), "VEC003 not reported:\n%s",
                 _cc_log(&run));
   _cc_end(&run);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_option_promotes_warning)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color_class: \"undeclared_class\"; }\n"
      "   } }\n"
      "}\n";

   _cc_expect_error(edc, "VEC011", "-W VEC011=error");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_path_exponent_is_not_an_arc)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L1e1,0 L10,1.5E1 Z\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "}\n";

   _cc_expect_clean(edc, "VEC003");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_empty_path)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "}\n";

   _cc_expect_error(edc, "VEC003", NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_unknown_gradient)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      gradient_linear { name: \"sky\";\n"
      "         stop { offset: 0.0; color: 0 0 255 255; }\n"
      "         stop { offset: 1.0; color: 255 255 255 255; } }\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.gradient: \"sea\"; }\n"
      "   } }\n"
      "}\n";

   _cc_expect_error(edc, "VEC002", NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_gradient_declared_after_use)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.gradient: \"sky\"; }\n"
      "      gradient_linear { name: \"sky\";\n"
      "         stop { offset: 0.0; color: 0 0 255 255; }\n"
      "         stop { offset: 1.0; color: 255 255 255 255; } }\n"
      "   } }\n"
      "}\n";

   _cc_expect_clean(edc, "VEC002");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_unknown_override_gradient)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            vector.use: \"t\";\n"
      "            vector.shape { target: \"body\"; fill.gradient: \"sea\"; }\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";

   _cc_expect_error(edc, "VEC002", NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_color_class_declared_later)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color_class: \"later\"; }\n"
      "   } }\n"
      "   color_classes { color_class { name: \"later\"; color: 1 2 3 255; } }\n"
      "}\n";

   _cc_expect_clean(edc, "VEC011");
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_diag_image_after_use)
{
   static const char edc[] =
      "images { vector: \"fake.json\"; }\n"
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "              fill.color: 200 0 0 255; }\n"
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            vector.use: \"t\";\n"
      "            image.normal: \"fake.json\";\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";
   Cc_Run run;

   _cc_begin(&run);
   _cc_file_write(&run, "fake.json", _lottie_json);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status != 0, "VEC006 did not stop the compilation:\n%s",
                 _cc_log(&run));
   ck_assert_msg(strstr(_cc_log(&run), "VEC006"), "VEC006 not reported:\n%s",
                 _cc_log(&run));
   _cc_end(&run);
}
EFL_END_TEST

/* A block of a description with only the frame is the one of Lottie files:
 * it must not be taken for the tree of the description. */
EFL_START_TEST(edje_test_vector_legacy_frame_block)
{
   static const char edc[] =
      "images { vector: \"fake.json\"; }\n"
      "collections {\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            image.normal: \"fake.json\";\n"
      "            vector { frame: 0.5; }\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";
   Cc_Run run;
   char edj[PATH_MAX];
   Evas_Object *edje;
   Ecore_Evas *ee;

   _cc_begin(&run);
   _cc_file_write(&run, "fake.json", _lottie_json);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   snprintf(edj, sizeof(edj), "%s/test.edj", run.dir);
   ee = ecore_evas_buffer_new(VG_W, VG_H);
   edje = edje_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(edje, edj, "g"));
   evas_object_del(edje);
   ecore_evas_free(ee);
   _cc_end(&run);
}
EFL_END_TEST

/* The vector {} block after vector.use is a second tree; the one of an
 * inherited description is not. */
EFL_START_TEST(edje_test_vector_inherited_tree_can_be_replaced)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t1\"; viewbox: 0 0 200 200;\n"
      "         shape { name: \"one\"; path: \"M0,0 L60,0 L60,60 Z\";\n"
      "                 fill.color: 200 0 0 255; } }\n"
      "      vector { name: \"t2\"; viewbox: 0 0 200 200;\n"
      "         shape { name: \"two\"; path: \"M0,0 L60,0 L60,60 Z\";\n"
      "                 fill.color: 0 200 0 255; } }\n"
      "   }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"t1\"; }\n"
      "         description { state: \"alt\" 0.0; inherit: \"default\" 0.0;\n"
      "            vector.use: \"t2\"; }\n"
      "         description { state: \"inline\" 0.0; inherit: \"default\" 0.0;\n"
      "            vector { viewbox: 0 0 200 200;\n"
      "               shape { name: \"three\"; path: \"M0,0 L60,0 L60,60 Z\";\n"
      "                       fill.color: 0 0 200 255; } } }\n"
      "      } }\n"
      "   }\n"
      "}\n";
   Cc_Run run;
   char edj[PATH_MAX];
   Vg_Fixture fx;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   snprintf(edj, sizeof(edj), "%s/test.edj", run.dir);
   _fixture_open_with(&fx, edje_edit_object_add, edj, "g");
   _fixture_shape(&fx, "one");
   _state_select(&fx, "alt", 0.0);
   _fixture_shape(&fx, "two");
   fail_if(_fixture_node(&fx, "one"));
   _state_select(&fx, "inline", 0.0);
   _fixture_shape(&fx, "three");
   fail_if(_fixture_node(&fx, "two"));
   _fixture_close(&fx);
   _cc_end(&run);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_override_container)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\"; viewbox: 0 0 200 200;\n"
      "      container { name: \"g\";\n"
      "         shape { name: \"s\"; path: \"M0,0 L60,0 L60,60 L0,60 Z\";\n"
      "                 fill.color: 200 0 0 255; } }\n"
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "         description { state: \"hidden\" 0.0; inherit: \"default\" 0.0;\n"
      "            vector.container { target: \"g\"; visible: 0; }\n"
      "         }\n"
      "         description { state: \"moved\" 0.0; inherit: \"default\" 0.0;\n"
      "            vector.container { target: \"g\";\n"
      "               transform.translate: 100 100; }\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";
   Cc_Run run;
   char edj[PATH_MAX];
   Vg_Fixture fx;
   double m[9];

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   snprintf(edj, sizeof(edj), "%s/test.edj", run.dir);
   _fixture_open_with(&fx, edje_edit_object_add, edj, "g");
   ck_assert(efl_gfx_entity_visible_get(_fixture_node(&fx, "g")));
   _assert_pixel(&fx, 30, 30, 0xffc80000);
   _state_select(&fx, "hidden", 0.0);
   ck_assert(!efl_gfx_entity_visible_get(_fixture_node(&fx, "g")));
   _assert_pixel(&fx, 30, 30, VG_BACKGROUND);
   _state_select(&fx, "moved", 0.0);
   _matrix_get(_fixture_node(&fx, "g"), m);
   _assert_double(m[2], 100.0, 0.001, "g tx");
   _assert_double(m[5], 100.0, 0.001, "g ty");
   _fixture_close(&fx);
   _cc_end(&run);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_nested_containers_deep)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\"; viewbox: 0 0 200 200;\n"
      "      container { name: \"c1\"; transform.translate: 1 0;\n"
      "      container { name: \"c2\"; transform.translate: 2 0;\n"
      "      container { name: \"c3\"; transform.translate: 3 0;\n"
      "      container { name: \"c4\"; transform.translate: 4 0;\n"
      "      container { name: \"c5\"; transform.translate: 5 0;\n"
      "      container { name: \"c6\"; transform.translate: 6 0;\n"
      "         shape { name: \"leaf\"; path: \"M0,0 L60,0 L60,60 L0,60 Z\";\n"
      "                 fill.color: 200 0 0 255; }\n"
      "      } } } } } }\n"
      "   } }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "      } }\n"
      "   }\n"
      "}\n";
   Cc_Run run;
   char edj[PATH_MAX];
   Vg_Fixture fx;
   Efl_Canvas_Vg_Node *node;
   char name[4];
   int i;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   snprintf(edj, sizeof(edj), "%s/test.edj", run.dir);
   _fixture_open(&fx, edj, "g");
   ck_assert_uint_eq(_fixture_children_count(&fx), 1);
   node = efl_canvas_vg_object_root_node_get(fx.vg);
   for (i = 1; i <= 6; i++)
     {
        snprintf(name, sizeof(name), "c%d", i);
        node = _nested_child(node, name, i, 0);
     }
   _nested_child(node, "leaf", 0, 0);
   _assert_pixel(&fx, 40, 40, 0xffc80000);
   _fixture_close(&fx);
   _cc_end(&run);
}
EFL_END_TEST

EFL_START_TEST(edje_test_vector_transform_forms_on_other_nodes)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t1\";\n"
      "         shape { name: \"a\"; path: \"M0,0 L1,1\"; fill.color: 1 2 3 255;\n"
      "                 transform.matrix: 1 0 0  0 1 0  0 0 1; }\n"
      "         shape { name: \"b\"; path: \"M0,0 L1,1\"; fill.color: 1 2 3 255;\n"
      "                 transform.matrix: 1 0 0  0 1 0  0 0 1; } }\n"
      "      vector { name: \"t2\";\n"
      "         shape { name: \"c\"; path: \"M0,0 L1,1\"; fill.color: 1 2 3 255;\n"
      "                 transform.rotate: 20; }\n"
      "         shape { name: \"d\"; path: \"M0,0 L1,1\"; fill.color: 1 2 3 255;\n"
      "                 transform.scale: 2 2; } }\n"
      "   }\n"
      "}\n";

   _cc_expect_clean(edc, "VEC014");
}
EFL_END_TEST

/* A description dropped by a type change, or replaced by a second one of
 * the same state that keeps what it had, must not leave anything for the
 * parser to write to when it numbers the trees. */
EFL_START_TEST(edje_test_vector_dropped_descriptions)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\";\n"
      "      shape { name: \"s\"; path: \"M0,0 L1,1\"; fill.color: 1 2 3 255; }\n"
      "   } }\n"
      "   group { name: \"base\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0; vector.use: \"t\";\n"
      "            vector.shape { target: \"s\"; visible: 0; } }\n"
      "         description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "      } }\n"
      "   }\n"
      "   group { name: \"derived\"; inherit: \"base\";\n"
      "      parts { part { name: \"vg\"; type: RECT;\n"
      "         description { state: \"default\" 0.0; }\n"
      "      } }\n"
      "   }\n"
      "}\n";
   Cc_Run run;
   char edj[PATH_MAX];
   Vg_Fixture fx;

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", edc);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "compilation failed:\n%s", _cc_log(&run));
   snprintf(edj, sizeof(edj), "%s/test.edj", run.dir);
   _fixture_open(&fx, edj, "base");
   ck_assert(!efl_gfx_entity_visible_get(_fixture_shape(&fx, "s")));
   _fixture_close(&fx);
   _cc_end(&run);
}
EFL_END_TEST

static char *
_generated_source(const char *group)
{
   Evas_Object *edit;
   Ecore_Evas *ee;
   char *source;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   edit = edje_edit_object_add(ecore_evas_get(ee));
   fail_if(!edit);
   fail_unless(edje_object_file_set(edit, VG_EDJ, group));
   source = edje_edit_full_source_generate(edit);
   fail_if(!source);
   evas_object_del(edit);
   ecore_evas_free(ee);
   return source;
}

static void
_vg_nodes_assert_same(Efl_Canvas_Vg_Node *a, Efl_Canvas_Vg_Node *b)
{
   double ma[9], mb[9];
   int i, r1, g1, b1, a1, r2, g2, b2, a2;

   ck_assert_str_eq(efl_class_name_get(a), efl_class_name_get(b));
   ck_assert(eina_streq(efl_name_get(a), efl_name_get(b)));
   ck_assert_int_eq(efl_gfx_entity_visible_get(a), efl_gfx_entity_visible_get(b));

   efl_gfx_color_get(a, &r1, &g1, &b1, &a1);
   efl_gfx_color_get(b, &r2, &g2, &b2, &a2);
   _assert_rgba(r1, g1, b1, a1, r2, g2, b2, a2);

   _matrix_get(a, ma);
   _matrix_get(b, mb);
   for (i = 0; i < 9; i++)
     {
        _assert_double(ma[i], mb[i], 0.0001, "transformation");
     }

   if (efl_isa(a, EFL_CANVAS_VG_CONTAINER_CLASS))
     {
        Eina_Iterator *ita = efl_canvas_vg_container_children_get(a);
        Eina_Iterator *itb = efl_canvas_vg_container_children_get(b);
        void *child_a, *child_b;

        while (eina_iterator_next(ita, &child_a))
          {
             ck_assert(eina_iterator_next(itb, &child_b));
             _vg_nodes_assert_same(child_a, child_b);
          }
        ck_assert(!eina_iterator_next(itb, &child_b));
        eina_iterator_free(ita);
        eina_iterator_free(itb);
     }
   else if (efl_isa(a, EFL_CANVAS_VG_SHAPE_CLASS))
     {
        unsigned int ca, pa, cb, pb;

        efl_gfx_shape_stroke_color_get(a, &r1, &g1, &b1, &a1);
        efl_gfx_shape_stroke_color_get(b, &r2, &g2, &b2, &a2);
        _assert_rgba(r1, g1, b1, a1, r2, g2, b2, a2);
        _assert_double(efl_gfx_shape_stroke_width_get(a),
                       efl_gfx_shape_stroke_width_get(b), 0.0001, "stroke width");
        ck_assert_int_eq(efl_gfx_shape_stroke_cap_get(a), efl_gfx_shape_stroke_cap_get(b));
        ck_assert_int_eq(efl_gfx_shape_stroke_join_get(a), efl_gfx_shape_stroke_join_get(b));
        ck_assert_int_eq(efl_gfx_shape_fill_rule_get(a), efl_gfx_shape_fill_rule_get(b));
        efl_gfx_path_length_get(a, &ca, &pa);
        efl_gfx_path_length_get(b, &cb, &pb);
        ck_assert_uint_eq(ca, cb);
        ck_assert_uint_eq(pa, pb);
     }
}

static void
_vg_pixels_assert_same(Vg_Fixture *a, Vg_Fixture *b, const char *group, const char *state)
{
   const unsigned int *pa = ecore_evas_buffer_pixels_get(a->ee);
   const unsigned int *pb = ecore_evas_buffer_pixels_get(b->ee);
   int i;

   for (i = 0; i < (VG_W * VG_H); i++)
     {
        int shift;

        for (shift = 0; shift < 32; shift += 8)
          {
             int diff = (int)((pa[i] >> shift) & 0xff) - (int)((pb[i] >> shift) & 0xff);

             ck_assert_msg((diff >= -2) && (diff <= 2),
                           "%s %s: pixel (%d,%d) is %08x, expected %08x",
                           group, state, i % VG_W, i / VG_W, pb[i], pa[i]);
          }
     }
}

/* Compiles the source the generator makes from VG_EDJ, and checks that every
 * state of every group renders and is built as in VG_EDJ. */
EFL_START_TEST(edje_test_vector_source_round_trip)
{
   Cc_Run run;
   Eina_List *groups;
   Eina_List *l;
   const char *group;
   char *source = _generated_source("ui/box_a");
   char edj[PATH_MAX];

   _cc_begin(&run);
   _cc_file_write(&run, "test.edc", source);
   _cc_compile(&run, NULL, NULL);
   ck_assert_msg(run.status == 0, "the generated source does not compile:\n%s",
                 _cc_log(&run));
   free(source);
   snprintf(edj, sizeof(edj), "%s/test.edj", run.dir);

   groups = edje_file_collection_list(VG_EDJ);
   fail_if(!groups);
   EINA_LIST_FOREACH(groups, l, group)
     {
        Vg_Fixture orig, copy;
        Eina_List *states;
        Eina_List *ls;
        const char *entry;

        _fixture_open_with(&orig, edje_edit_object_add, VG_EDJ, group);
        _fixture_open_with(&copy, edje_edit_object_add, edj, group);
        states = edje_edit_part_states_list_get(orig.obj, "vg");
        EINA_LIST_FOREACH(states, ls, entry)
          {
             char name[64];
             const char *space = strrchr(entry, ' ');

             ck_assert_msg(space, "state %s", entry);
             snprintf(name, sizeof(name), "%.*s", (int)(space - entry), entry);
             _state_select(&orig, name, atof(space + 1));
             _state_select(&copy, name, atof(space + 1));
             _vg_pixels_assert_same(&orig, &copy, group, entry);
             _vg_nodes_assert_same(efl_canvas_vg_object_root_node_get(orig.vg),
                                   efl_canvas_vg_object_root_node_get(copy.vg));
          }
        edje_edit_string_list_free(states);
        _fixture_close(&copy);
        _fixture_close(&orig);
     }
   edje_file_collection_list_free(groups);
   _cc_end(&run);
}
EFL_END_TEST

/* Only values that differ from the defaults of the parser are written, and
 * with the statements it knows. */
EFL_START_TEST(edje_test_vector_source_generation_only_non_defaults)
{
   char *source = _generated_source("ui/box_a_hover");
   const char *tile_a = strstr(source, "name: \"tile_a\"");
   const char *tile_b = strstr(source, "name: \"tile_b\"");
   const char *stroke;

   fail_if(!tile_a || !tile_b);
   stroke = strstr(tile_a, "stroke");
   ck_assert(!stroke || (stroke > tile_b));
   ck_assert_ptr_eq(strstr(source, "stroke {"), NULL);
   ck_assert_ptr_eq(strstr(source, "fill {"), NULL);
   ck_assert_ptr_ne(strstr(source, "vector.shape {"), NULL);
   ck_assert_ptr_ne(strstr(source, "target: \"body\";"), NULL);
   ck_assert_ptr_ne(strstr(source, "vector.use: \"tile_a\";"), NULL);
   free(source);
}
EFL_END_TEST

void
edje_test_vector_behaviour(TCase *tc)
{
   tcase_add_test(tc, edje_test_vector_use_named_tree);
   tcase_add_test(tc, edje_test_vector_inline_tree);
   tcase_add_test(tc, edje_test_vector_viewbox_fills_the_part);
   tcase_add_test(tc, edje_test_vector_node_transforms);
   tcase_add_test(tc, edje_test_vector_override_applied_and_reverted);
   tcase_add_test(tc, edje_test_vector_override_visibility);
   tcase_add_test(tc, edje_test_vector_override_inheritance);
   tcase_add_test(tc, edje_test_vector_objects_are_independent);
   tcase_add_test(tc, edje_test_vector_color_class_resolved);
   tcase_add_test(tc, edje_test_vector_color_class_retint);
   tcase_add_test(tc, edje_test_vector_color_class_del_and_clear);
   tcase_add_test(tc, edje_test_vector_override_gradient_and_path);
   tcase_add_test(tc, edje_test_vector_color_class_override_clear);
   tcase_add_test(tc, edje_test_vector_transition_properties);
   tcase_add_test(tc, edje_test_vector_state_jump_without_transition);
   tcase_add_test(tc, edje_test_vector_transition_override_value);
   tcase_add_test(tc, edje_test_vector_transition_rotation_shortest_arc);
   tcase_add_test(tc, edje_test_vector_transition_translate_rotate_scale);
   tcase_add_test(tc, edje_test_vector_transition_visibility);
   tcase_add_test(tc, edje_test_vector_transition_path_structure_mismatch);
   tcase_add_test(tc, edje_test_vector_transition_stop_count_mismatch);
   tcase_add_test(tc, edje_test_vector_diag_duplicate_node_name);
   tcase_add_test(tc, edje_test_vector_diag_unknown_override_target);
   tcase_add_test(tc, edje_test_vector_diag_invalid_path);
   tcase_add_test(tc, edje_test_vector_diag_topology_mismatch);
   tcase_add_test(tc, edje_test_vector_diag_topology_match_is_silent);
   tcase_add_test(tc, edje_test_vector_diag_topology_escalation);
   tcase_add_test(tc, edje_test_vector_diag_unknown_tree);
   tcase_add_test(tc, edje_test_vector_diag_two_trees_in_one_description);
   tcase_add_test(tc, edje_test_vector_diag_lottie_is_info);
   tcase_add_test(tc, edje_test_vector_diag_node_type_mismatch);
   tcase_add_test(tc, edje_test_vector_diag_node_type_match_is_silent);
   tcase_add_test(tc, edje_test_vector_diag_undeclared_color_class);
   tcase_add_test(tc, edje_test_vector_diag_missing_fill);
   tcase_add_test(tc, edje_test_vector_diag_transform_forms_conflict);
   tcase_add_test(tc, edje_test_vector_diag_transform_forms_across_states);
   tcase_add_test(tc, edje_test_vector_nested_containers_toplevel);
   tcase_add_test(tc, edje_test_vector_nested_containers_inline);
   tcase_add_test(tc, edje_test_vector_diag_info_is_silent_by_default);
   tcase_add_test(tc, edje_test_vector_diag_error_is_reported_once);
   tcase_add_test(tc, edje_test_vector_diag_location);
   tcase_add_test(tc, edje_test_vector_diag_option_unknown_code);
   tcase_add_test(tc, edje_test_vector_diag_option_demotes_error);
   tcase_add_test(tc, edje_test_vector_diag_option_promotes_warning);
   tcase_add_test(tc, edje_test_vector_diag_path_exponent_is_not_an_arc);
   tcase_add_test(tc, edje_test_vector_diag_empty_path);
   tcase_add_test(tc, edje_test_vector_diag_unknown_gradient);
   tcase_add_test(tc, edje_test_vector_diag_gradient_declared_after_use);
   tcase_add_test(tc, edje_test_vector_diag_unknown_override_gradient);
   tcase_add_test(tc, edje_test_vector_diag_color_class_declared_later);
   tcase_add_test(tc, edje_test_vector_diag_image_after_use);
   tcase_add_test(tc, edje_test_vector_legacy_frame_block);
   tcase_add_test(tc, edje_test_vector_inherited_tree_can_be_replaced);
   tcase_add_test(tc, edje_test_vector_override_container);
   tcase_add_test(tc, edje_test_vector_nested_containers_deep);
   tcase_add_test(tc, edje_test_vector_transform_forms_on_other_nodes);
   tcase_add_test(tc, edje_test_vector_dropped_descriptions);
   tcase_add_test(tc, edje_test_vector_source_round_trip);
   tcase_add_test(tc, edje_test_vector_source_generation_only_non_defaults);
}
