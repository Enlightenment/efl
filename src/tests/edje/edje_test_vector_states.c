#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <Eina.h>
#include <Eet.h>
#include <Evas.h>
#define EFL_LOOP_PROTECTED
#include <Ecore.h>
#include <Ecore_Eo.h>
#include <Ecore_Evas.h>
#include "edje_suite.h"
#define EDJE_EDIT_IS_UNSTABLE_AND_I_KNOW_ABOUT_IT
#include <Edje_Edit.h>
/* The stored trees are compared with the tree model, compiled into the
 * suite: libedje does not export it. */
#include "edje_private.h"
#include "edje_vg_tree.h"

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

#define VG_RENDER_W 200
#define VG_RENDER_H 200

#define EDJE_CC_BIN TESTS_BUILD_DIR "/../../bin/edje/edje_cc"
#define EDJE_DECC_BIN TESTS_BUILD_DIR "/../../bin/edje/edje_decc"
#define EDJE_PICK_BIN TESTS_BUILD_DIR "/../../bin/edje/edje_pick"

/* Declared in ecore_evas_private.h, which tests cannot include. */
EAPI void ecore_evas_animator_tick(Ecore_Evas *ee, Eina_Rectangle *viewport,
                                   double loop_time);

/* Each tree is in its own key, read only when asked for: opening the file
 * leaves them all out. */
EFL_START_TEST(edje_vg_round_trip_tree_ids)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Edje_Vg_Directory *vd;
   Edje_Vg_Tree *t;
   Edje_File *edf;
   Eet_File *ef;
   unsigned int i;

   fail_if(_edje_edd_edje_file == NULL);

   ef = eet_open(edj, EET_FILE_MODE_READ);
   fail_if(!ef);

   edf = eet_data_read(ef, _edje_edd_edje_file, "edje/file");
   fail_if(!edf);
   fail_if(edf->vector_dir == NULL);
   vd = edf->vector_dir;

   /* tile_a, tile_b, tile_classed, tile_order_a, tile_order_b,
      tile_gradient, tile_nested, tile_forms, tile_xform_a, tile_xform_b and
      the inline trees of ui/box_c and ui/box_gradient. */
   ck_assert_uint_eq(vd->trees_count, 12);
   ck_assert_ptr_null(vd->trees);

   for (i = 0; i < vd->trees_count; i++)
     {
        t = _edje_vg_tree_read(ef, i, EINA_FALSE);
        fail_if(t == NULL);
        fail_if(t->root == NULL);
        ck_assert_int_eq(t->root->type, EDJE_VG_NODE_CONTAINER);
        _edje_vg_tree_free_fields(t, EINA_FALSE);
        free(t);
     }
   fail_if(_edje_vg_tree_read(ef, vd->trees_count, EINA_FALSE) != NULL);

   /* edf is leaked: _edje_file_free() is not exported to the tests. */
   eet_close(ef);
}
EFL_END_TEST

/* A default stroke is not stored: what is read back is still what was
 * written. */
EFL_START_TEST(edje_vg_round_trip_defaults)
{
   Edje_Vg_Node *plain, *stroked, *classed, *in;
   Eina_Tmpstr *path = NULL;
   Edje_Vg_Tree *t, *rt;
   Eet_File *ef;
   int fd;

   t = _edje_vg_tree_new();
   plain = _edje_vg_node_new(EDJE_VG_NODE_SHAPE);
   plain->name = eina_stringshare_add("plain");
   plain->shape.fill.r = 10;
   _edje_vg_container_append(t->root, plain);
   stroked = _edje_vg_node_new(EDJE_VG_NODE_SHAPE);
   stroked->name = eina_stringshare_add("stroked");
   stroked->shape.stroke_width = 2.0;
   stroked->shape.stroke_color.r = 30;
   stroked->shape.stroke_cap = EFL_GFX_CAP_ROUND;
   stroked->shape.stroke_join = EFL_GFX_JOIN_BEVEL;
   _edje_vg_container_append(t->root, stroked);
   classed = _edje_vg_node_new(EDJE_VG_NODE_SHAPE);
   classed->name = eina_stringshare_add("classed");
   classed->color.color_class = eina_stringshare_add("vg_accent");
   classed->shape.stroke_join = EFL_GFX_JOIN_ROUND;
   _edje_vg_container_append(t->root, classed);
   ck_assert(_edje_vg_tree_flatten(t));

   fd = eina_file_mkstemp("edje_vg_round_trip_defaults_XXXXXX.eet", &path);
   ck_assert_int_ge(fd, 0);
   close(fd);
   ef = eet_open(path, EET_FILE_MODE_WRITE);
   ck_assert(_edje_vg_tree_write(ef, 0, t, EET_COMPRESSION_NONE));
   eet_close(ef);

   ef = eet_open(path, EET_FILE_MODE_READ);
   rt = _edje_vg_tree_read(ef, 0, EINA_FALSE);
   ck_assert_ptr_nonnull(rt);

   in = _edje_vg_tree_node_by_name(rt, "plain");
   ck_assert_ptr_nonnull(in);
   ck_assert_int_eq(in->color.r, 255);
   ck_assert_int_eq(in->color.a, 255);
   ck_assert_ptr_null(in->color.color_class);
   ck_assert_int_eq(in->shape.fill.r, 10);
   ck_assert_int_eq(in->shape.fill.g, 255);
   ck_assert_int_eq(in->shape.stroke_color.r, 255);
   ck_assert_int_eq(in->shape.stroke_color.a, 255);
   ck_assert(EINA_DBL_EQ(in->shape.stroke_width, 0.0));
   ck_assert_int_eq(in->shape.stroke_cap, EFL_GFX_CAP_BUTT);
   ck_assert_int_eq(in->shape.stroke_join, EFL_GFX_JOIN_MITER);

   in = _edje_vg_tree_node_by_name(rt, "stroked");
   ck_assert_ptr_nonnull(in);
   ck_assert(EINA_DBL_EQ(in->shape.stroke_width, 2.0));
   ck_assert_int_eq(in->shape.stroke_color.r, 30);
   ck_assert_int_eq(in->shape.stroke_color.g, 255);
   ck_assert_int_eq(in->shape.stroke_cap, EFL_GFX_CAP_ROUND);
   ck_assert_int_eq(in->shape.stroke_join, EFL_GFX_JOIN_BEVEL);

   in = _edje_vg_tree_node_by_name(rt, "classed");
   ck_assert_ptr_nonnull(in);
   ck_assert_str_eq(in->color.color_class, "vg_accent");
   ck_assert_int_eq(in->color.r, 255);
   ck_assert_int_eq(in->shape.stroke_join, EFL_GFX_JOIN_ROUND);

   _edje_vg_tree_free_fields(rt, EINA_FALSE);
   free(rt);
   eet_close(ef);
   _edje_vg_tree_free(t);
   unlink(path);
   eina_tmpstr_del(path);
}
EFL_END_TEST

/* ui/box_a shows tile_a, a 100x100 viewbox holding the shape "body". */
EFL_START_TEST(edje_vg_render_box_a)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *vg_root;
   Efl_Canvas_Vg_Node *body_node;
   Evas_Object *vg_part;
   Eina_Rect viewbox;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_a"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   viewbox = efl_canvas_vg_object_viewbox_get(vg_part);
   ck_assert_msg((viewbox.w >= 99) && (viewbox.w <= 101),
                 "Viewbox width %d != expected 100 (tile_a)", viewbox.w);
   ck_assert_msg((viewbox.h >= 99) && (viewbox.h <= 101),
                 "Viewbox height %d != expected 100 (tile_a)", viewbox.h);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* ui/box_b shows tile_b: also a shape "body", in a 50x50 viewbox. */
EFL_START_TEST(edje_vg_render_box_b)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *vg_root;
   Efl_Canvas_Vg_Node *body_node;
   Evas_Object *vg_part;
   Eina_Rect viewbox;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_b"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   viewbox = efl_canvas_vg_object_viewbox_get(vg_part);
   ck_assert_msg((viewbox.w >= 49) && (viewbox.w <= 51),
                 "Viewbox width %d != expected 50 (tile_b)", viewbox.w);
   ck_assert_msg((viewbox.h >= 49) && (viewbox.h <= 51),
                 "Viewbox height %d != expected 50 (tile_b)", viewbox.h);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* ui/box_c shows its inline tree, a 25x25 viewbox holding only "tiny". */
EFL_START_TEST(edje_vg_render_box_c)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *vg_root;
   Efl_Canvas_Vg_Node *tiny_node;
   Evas_Object *vg_part;
   Eina_Rect viewbox;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_c"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   tiny_node = efl_canvas_vg_container_child_get(vg_root, "tiny");
   fail_if(tiny_node == NULL);
   fail_if(!efl_isa(tiny_node, EFL_CANVAS_VG_SHAPE_CLASS));

   fail_if(efl_canvas_vg_container_child_get(vg_root, "body") != NULL);

   viewbox = efl_canvas_vg_object_viewbox_get(vg_part);
   ck_assert_msg((viewbox.w >= 24) && (viewbox.w <= 26),
                 "Viewbox width %d != expected 25 (box_c inline)", viewbox.w);
   ck_assert_msg((viewbox.h >= 24) && (viewbox.h <= 26),
                 "Viewbox height %d != expected 25 (box_c inline)", viewbox.h);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* The "hover" state of ui/box_a_hover overrides the fill and the stroke
 * width of "body". */
EFL_START_TEST(edje_vg_render_box_a_hover)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Evas_Object *vg_part;
   Efl_Canvas_Vg_Node *vg_root;
   Efl_Canvas_Vg_Node *body_node;
   double sw;
   int r, g, b, a;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_a_hover"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   /* As in SVG, a shape has no stroke unless it says so. */
   sw = efl_gfx_shape_stroke_width_get(body_node);
   ck_assert_msg(sw == 0.0,
                 "Default state stroke width %.2f != expected 0.0", sw);

   /* The fill of the shape, multiplied by the white of the node. */
   efl_gfx_color_get(body_node, &r, &g, &b, &a);
   ck_assert_msg((r == 200) && (g == 0) && (b == 0) && (a == 255),
                 "Default state fill (%d,%d,%d,%d) != expected (200,0,0,255)",
                 r, g, b, a);

   edje_object_signal_emit(obj, "test,hover", "test");
   edje_object_message_signal_process(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   /* The overridden tree is a new one. */
   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   sw = efl_gfx_shape_stroke_width_get(body_node);
   ck_assert_msg((sw >= 3.5) && (sw <= 4.5),
                 "Hover state stroke width %.2f != expected ~4.0 (override not applied)",
                 sw);

   efl_gfx_color_get(body_node, &r, &g, &b, &a);
   ck_assert_msg((r == 200) && (g == 200) && (b == 0) && (a == 255),
                 "Hover state fill (%d,%d,%d,%d) != expected (200,200,0,255)",
                 r, g, b, a);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* A transition run past its end shows the end state.
 *
 * The loop clock is set 2 seconds back before the program starts, then the
 * canvas animator ticks once just before the wall clock: ecore_loop_time_set()
 * refuses a time in the future, efl_loop_time_set() does not. */
EFL_START_TEST(edje_vg_render_box_a_transition)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Evas_Object *vg_part;
   Efl_Canvas_Vg_Node *vg_root;
   Efl_Canvas_Vg_Node *body_node;
   double sw;
   double t_past;
   double t_tick;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_a_transition"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   sw = efl_gfx_shape_stroke_width_get(body_node);
   ck_assert_msg((sw >= 1.5) && (sw <= 2.5),
                 "Default state stroke_width %.2f != expected ~2.0", sw);

   t_past = ecore_time_get() - 2.0;
   efl_loop_time_set(efl_main_loop_get(), t_past);

   edje_object_signal_emit(obj, "test,activate", "test");
   edje_object_message_signal_process(obj);

   t_tick = ecore_time_get() - 0.01;
   ecore_evas_animator_tick(ee, NULL, t_tick);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   sw = efl_gfx_shape_stroke_width_get(body_node);
   ck_assert_msg((sw >= 9.5) && (sw <= 10.5),
                 "Post-transition stroke_width %.2f != expected ~10.0 "
                 "(transition lerp or materialize not applied)", sw);

   efl_loop_time_set(efl_main_loop_get(), ecore_time_get());

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* Setting the color classes a tree names, then recalculating, keeps the
 * tree shown. */
EFL_START_TEST(edje_vg_class_member_registered)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Evas_Object *vg_part;
   Efl_Canvas_Vg_Node *vg_root;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_classed"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);
   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);

   edje_object_color_class_set(obj, "vg_accent",
                               200, 50, 50, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);
   edje_object_color_class_set(obj, "vg_outline",
                               255, 255, 0, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* The stroke of tile_classed is white, multiplied by the color of
 * "vg_outline": 30 30 30 255 as declared, then as set on the object. */
EFL_START_TEST(edje_vg_runtime_class_retint)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Evas_Object *vg_part;
   Efl_Canvas_Vg_Node *vg_root;
   Efl_Canvas_Vg_Node *body_node;
   int r, g, b, a;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_classed"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);

   efl_gfx_shape_stroke_color_get(body_node, &r, &g, &b, &a);
   ck_assert_int_eq(r, 30);
   ck_assert_int_eq(g, 30);
   ck_assert_int_eq(b, 30);
   ck_assert_int_eq(a, 255);

   edje_object_color_class_set(obj, "vg_outline",
                               255, 0, 0, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);

   efl_gfx_shape_stroke_color_get(body_node, &r, &g, &b, &a);
   ck_assert_int_eq(r, 255);
   ck_assert_int_eq(g, 0);
   ck_assert_int_eq(b, 0);
   ck_assert_int_eq(a, 255);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* An override setting a color class to "" unbinds it: the stroke then
 * shows the color of the override as is. */
EFL_START_TEST(edje_vg_override_class_clear)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Evas_Object *vg_part;
   Efl_Canvas_Vg_Node *vg_root;
   Efl_Canvas_Vg_Node *body_node;
   int r, g, b, a;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_class_clear"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   efl_gfx_shape_stroke_color_get(body_node, &r, &g, &b, &a);
   ck_assert_msg((r == 30) && (g == 30) && (b == 30) && (a == 255),
                 "Default state stroke (%d,%d,%d,%d) != expected (30,30,30,255)",
                 r, g, b, a);

   edje_object_signal_emit(obj, "test,raw", "test");
   edje_object_message_signal_process(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   efl_gfx_shape_stroke_color_get(body_node, &r, &g, &b, &a);
   ck_assert_msg((r == 100) && (g == 200) && (b == 50) && (a == 255),
                 "Raw state stroke (%d,%d,%d,%d) != expected (100,200,50,255) - "
                 "class clear did not short-circuit resolve",
                 r, g, b, a);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* The fill of a node is its class color multiplied by the color of the
 * node: here white, so the color of "vg_accent" as is. */
EFL_START_TEST(edje_vg_render_box_classed_fill)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *obj;
   Evas_Object *vg_part;
   Efl_Canvas_Vg_Node *vg_root;
   Efl_Canvas_Vg_Node *body_node;
   int r, g, b, a;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   evas = ecore_evas_get(ee);
   fail_if(!evas);

   obj = edje_object_add(evas);
   fail_if(!obj);

   fail_unless(edje_object_file_set(obj, edj, "ui/box_classed"));

   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_move(obj, 0, 0);
   evas_object_show(obj);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);

   vg_root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(vg_root == NULL);
   fail_if(!efl_isa(vg_root, EFL_CANVAS_VG_CONTAINER_CLASS));

   body_node = efl_canvas_vg_container_child_get(vg_root, "body");
   fail_if(body_node == NULL);
   fail_if(!efl_isa(body_node, EFL_CANVAS_VG_SHAPE_CLASS));

   efl_gfx_color_get(body_node, &r, &g, &b, &a);
   ck_assert_msg((r == 80) && (g == 140) && (b == 255) && (a == 255),
                 "Classed fill (%d,%d,%d,%d) != expected vg_accent (80,140,255,255) - "
                 "class resolve or fill+node combine broken",
                 r, g, b, a);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* Compiles edc_src with edje_cc, extra_flags before the input file, and
 * returns whether needle shows in what it prints, NULL matching nothing.
 * Its exit status goes to exit_status. */
static Eina_Bool
_vg_edje_cc_prints(const char *edc_src, const char *extra_flags,
                   const char *needle, int *exit_status)
{
   char edc_path[PATH_MAX];
   char cmd[PATH_MAX * 2];
   char buf[4096];
   Eina_Bool found = EINA_FALSE;
   FILE *f, *p;

   snprintf(edc_path, sizeof(edc_path), "/tmp/edje_diag_test_%d.edc",
            (int)getpid());
   f = fopen(edc_path, "w");
   fail_if(!f);
   fputs(edc_src, f);
   fclose(f);

   snprintf(cmd, sizeof(cmd),
            "EFL_RUN_IN_TREE=1 %s -beta -fd /tmp %s '%s' /dev/null 2>&1",
            EDJE_CC_BIN, extra_flags ? extra_flags : "", edc_path);
   p = popen(cmd, "r");
   fail_if(!p);
   while (fgets(buf, sizeof(buf), p))
     {
        if (needle && strstr(buf, needle))
          found = EINA_TRUE;
     }
   *exit_status = pclose(p);
   unlink(edc_path);
   return found;
}

/* Whether edje_cc prints expected_code, and fails if expect_failure or
 * succeeds otherwise. */
static Eina_Bool
_compile_with_diag_flags(const char *edc_src,
                         const char *expected_code,
                         Eina_Bool expect_failure,
                         const char *extra_flags)
{
   int exit_status;

   if (!_vg_edje_cc_prints(edc_src, extra_flags, expected_code, &exit_status))
     return EINA_FALSE;
   if (expect_failure)
     return exit_status != 0;
   return exit_status == 0;
}

static Eina_Bool
_compile_with_diag(const char *edc_src,
                   const char *expected_code,
                   Eina_Bool expect_failure)
{
   return _compile_with_diag_flags(edc_src, expected_code, expect_failure, NULL);
}

/* Whether edje_cc compiles edc_src. */
static Eina_Bool
_compile_clean(const char *edc_src)
{
   int exit_status;

   _vg_edje_cc_prints(edc_src, NULL, NULL, &exit_status);
   return exit_status == 0;
}

EFL_START_TEST(edje_vg_diag_vec001_node_name_dup)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "                 fill.color: 200 0 0 255; }\n"
      "         shape { name: \"body\"; path: \"M5,5 L15,15\";\n"
      "                 fill.color: 0 200 0 255; }\n"
      "      }\n"
      "   }\n"
      "}\n";
   ck_assert_msg(_compile_with_diag(edc, "VEC001", EINA_TRUE),
                 "VEC001 (duplicate node name) should be emitted as an error");
}
EFL_END_TEST

EFL_START_TEST(edje_vg_diag_vec003_invalid_path)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t\";\n"
      "         shape { name: \"body\"; path: \"$$invalid$$\";\n"
      "                 fill.color: 200 0 0 255; }\n"
      "      }\n"
      "   }\n"
      "}\n";
   ck_assert_msg(_compile_with_diag(edc, "VEC003", EINA_TRUE),
                 "VEC003 (invalid SVG path) should be emitted as an error");
}
EFL_END_TEST

EFL_START_TEST(edje_vg_path_exponent_and_arc)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t\";\n"
      "         shape { name: \"exp\"; path: \"M0,0 L1e1,0 L0,1.5E1 Z\";\n"
      "                 fill.color: 200 0 0 255; }\n"
      "         shape { name: \"arc\"; path: \"M10,50 A40,40 0 1,1 90,50 Z\";\n"
      "                 fill.color: 0 200 0 255; }\n"
      "      }\n"
      "   }\n"
      "}\n";
   ck_assert_msg(_compile_clean(edc),
                 "paths with exponents and arcs should compile");
}
EFL_END_TEST

EFL_START_TEST(edje_vg_diag_vec011_undeclared_class)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "                 fill.color_class: \"undeclared_class\"; }\n"
      "      }\n"
      "   }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            vector.use: \"t\";\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";
   ck_assert_msg(_compile_with_diag(edc, "VEC011", EINA_FALSE),
                 "VEC011 (undeclared color_class) should warn but not fail");
}
EFL_END_TEST

EFL_START_TEST(edje_vg_diag_vec012_missing_fill)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\"; }\n"
      "      }\n"
      "   }\n"
      "   group { name: \"g\";\n"
      "      parts { part { name: \"vg\"; type: VECTOR;\n"
      "         description { state: \"default\" 0.0;\n"
      "            vector.use: \"t\";\n"
      "         }\n"
      "      } }\n"
      "   }\n"
      "}\n";
   ck_assert_msg(_compile_with_diag(edc, "VEC012", EINA_FALSE),
                 "VEC012 (missing fill color) should warn but not fail");
}
EFL_END_TEST

/* transform.matrix and a decomposed transform on the same node of one
 * description. */
EFL_START_TEST(edje_vg_diag_vec014_transform_conflict)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\"; viewbox: 0 0 1 1;\n"
      "      shape { name: \"s\";\n"
      "         path: \"M0,0 L1,1\";\n"
      "         fill.color: 255 0 0 255;\n"
      "         transform.matrix: 1 0 0  0 1 0  0 0 1;\n"
      "         transform.rotate: 30;\n"
      "      }\n"
      "   } }\n"
      "   group { name: \"x\"; parts { part { name: \"v\"; type: VECTOR;\n"
      "      description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "   } } }\n"
      "}\n";
   ck_assert_msg(_compile_with_diag(edc, "VEC014", EINA_TRUE),
                 "VEC014 (transform.matrix + decomposed in same desc) should error");
}
EFL_END_TEST

/* A description may override the matrix it inherits with a decomposed
 * transform. */
EFL_START_TEST(edje_vg_diag_vec014_inherit_allowed)
{
   static const char edc[] =
      "collections {\n"
      "   vectors { vector { name: \"t\"; viewbox: 0 0 1 1;\n"
      "      shape { name: \"s\";\n"
      "         path: \"M0,0 L1,1\";\n"
      "         fill.color: 255 0 0 255;\n"
      "         transform.matrix: 1 0 0  0 1 0  0 0 1;\n"
      "      }\n"
      "   } }\n"
      "   group { name: \"x\"; parts { part { name: \"v\"; type: VECTOR;\n"
      "      description { state: \"default\" 0.0; vector.use: \"t\"; }\n"
      "      description { state: \"alt\" 0.0;\n"
      "         inherit: \"default\" 0.0;\n"
      "         vector.shape { target: \"s\"; transform.rotate: 45; }\n"
      "      }\n"
      "   } } }\n"
      "}\n";

   ck_assert_msg(_compile_clean(edc),
                 "VEC014: cross-description matrix+decomposed should compile clean");
}
EFL_END_TEST

/* The nodes of a tree are not the nodes of the tree before it, even when
 * they reuse their memory: a matrix after a decomposed transform in an
 * other tree is fine. */
EFL_START_TEST(edje_vg_diag_vec014_next_tree)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t1\"; viewbox: 0 0 1 1;\n"
      "         container { name: \"c\"; transform.translate: 1 0;\n"
      "            shape { name: \"a\"; path: \"M0,0 L1,1\"; fill.color: 1 0 0 255;\n"
      "                    transform.translate: 1 0; }\n"
      "            container { name: \"d\"; transform.scale: 2 2;\n"
      "               shape { name: \"b\"; path: \"M0,0 L1,1\"; fill.color: 1 0 0 255;\n"
      "                       transform.rotate: 10; }\n"
      "            }\n"
      "         }\n"
      "      }\n"
      "      vector { name: \"t2\"; viewbox: 0 0 1 1;\n"
      "         shape { name: \"e\"; path: \"M0,0 L1,1\"; fill.color: 1 0 0 255;\n"
      "                 transform.matrix: 1 0 0  0 1 0  0 0 1; }\n"
      "         shape { name: \"f\"; path: \"M0,0 L1,1\"; fill.color: 1 0 0 255;\n"
      "                 transform.matrix: 1 0 0  0 1 0  0 0 1; }\n"
      "         shape { name: \"g\"; path: \"M0,0 L1,1\"; fill.color: 1 0 0 255;\n"
      "                 transform.matrix: 1 0 0  0 1 0  0 0 1; }\n"
      "      }\n"
      "   }\n"
      "   group { name: \"x\"; parts { part { name: \"v\"; type: VECTOR;\n"
      "      description { state: \"default\" 0.0; vector.use: \"t2\"; }\n"
      "   } } }\n"
      "}\n";

   ck_assert_msg(_compile_clean(edc),
                 "VEC014: a matrix in a later tree should compile clean");
}
EFL_END_TEST

/* A Lottie file on a part with several descriptions only gets an
 * information: edje_cc embeds it as is, so any content will do. */
EFL_START_TEST(edje_vg_diag_vec007_lottie_info)
{
   static const char edc[] =
      "images { vector: \"edje_diag_vec007_fake.json\"; }\n"
      "collections {\n"
      "   group { name: \"g\";\n"
      "      parts {\n"
      "         part { name: \"v\"; type: VECTOR;\n"
      "            description { state: \"default\" 0.0;\n"
      "               image { normal: \"edje_diag_vec007_fake.json\"; }\n"
      "            }\n"
      "            description { state: \"alt\" 0.0;\n"
      "               image { normal: \"edje_diag_vec007_fake.json\"; }\n"
      "            }\n"
      "         }\n"
      "      }\n"
      "   }\n"
      "}\n";
   const char *json_path = "/tmp/edje_diag_vec007_fake.json";
   Eina_Bool found;
   int exit_status;
   FILE *jf;

   jf = fopen(json_path, "w");
   fail_if(!jf);
   fputs("{\"v\":\"5.6\",\"fr\":30,\"ip\":0,\"op\":30,\"w\":100,\"h\":100,"
         "\"nm\":\"test\",\"ddd\":0,\"assets\":[],\"layers\":[]}", jf);
   fclose(jf);

   /* An info is only shown when the log domain of edje_cc asks for it. */
   setenv("EINA_LOG_LEVELS", "edje_cc:3", 1);
   found = _vg_edje_cc_prints(edc, "-id /tmp", "VEC007", &exit_status);
   unsetenv("EINA_LOG_LEVELS");
   unlink(json_path);

   ck_assert_msg(found,
                 "VEC007 info should be emitted for Lottie-source descriptions");
   ck_assert_msg(exit_status == 0,
                 "Compilation should succeed (VEC007 is INFO severity)");
}
EFL_END_TEST

/* "body" is a shape in one description, a container in the other. */
EFL_START_TEST(edje_vg_diag_vec009_type_mismatch)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"t1\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "                 fill.color: 200 0 0 255; }\n"
      "      }\n"
      "      vector { name: \"t2\";\n"
      "         container { name: \"body\"; }\n"
      "      }\n"
      "   }\n"
      "   group { name: \"g\";\n"
      "      parts {\n"
      "         part { name: \"v\"; type: VECTOR;\n"
      "            description { state: \"default\" 0.0;\n"
      "               vector.use: \"t1\";\n"
      "            }\n"
      "            description { state: \"alt\" 0.0;\n"
      "               vector.use: \"t2\";\n"
      "            }\n"
      "         }\n"
      "      }\n"
      "   }\n"
      "}\n";

   ck_assert_msg(_compile_with_diag(edc, "VEC009", EINA_FALSE),
                 "VEC009 (node type mismatch across descriptions) should warn "
                 "(zero exit)");
}
EFL_END_TEST

/* "body" is a shape in both descriptions. */
EFL_START_TEST(edje_vg_diag_vec009_no_false_positive)
{
   static const char edc[] =
      "collections {\n"
      "   vectors {\n"
      "      vector { name: \"ta\";\n"
      "         shape { name: \"body\"; path: \"M0,0 L10,10\";\n"
      "                 fill.color: 200 0 0 255; }\n"
      "      }\n"
      "      vector { name: \"tb\";\n"
      "         shape { name: \"body\"; path: \"M5,5 L15,15\";\n"
      "                 fill.color: 0 0 200 255; }\n"
      "      }\n"
      "   }\n"
      "   group { name: \"g\";\n"
      "      parts {\n"
      "         part { name: \"v\"; type: VECTOR;\n"
      "            description { state: \"default\" 0.0;\n"
      "               vector.use: \"ta\";\n"
      "            }\n"
      "            description { state: \"alt\" 0.0;\n"
      "               vector.use: \"tb\";\n"
      "            }\n"
      "         }\n"
      "      }\n"
      "   }\n"
      "}\n";
   Eina_Bool spurious;
   int exit_status;

   spurious = _vg_edje_cc_prints(edc, NULL, "VEC009", &exit_status);

   ck_assert_msg(exit_status == 0,
                 "VEC009 positive control: compilation should succeed");
   ck_assert_msg(!spurious,
                 "VEC009 positive control: no VEC009 should fire when node "
                 "types match across descriptions");
}
EFL_END_TEST

/* The paths of "body" have 3 and 4 commands. */
EFL_START_TEST(edje_vg_diag_vec004_topology_mismatch)
{
   static const char edc[] =
      "collections {\n"
      "   group { name: \"g\";\n"
      "      parts {\n"
      "         part { name: \"vg\"; type: VECTOR;\n"
      "            description { state: \"default\" 0.0;\n"
      "               vector {\n"
      "                  shape { name: \"body\"; path: \"M0,0 L100,100 Z\";\n"
      "                          fill.color: 200 0 0 255; }\n"
      "               }\n"
      "            }\n"
      "            description { state: \"hover\" 0.0;\n"
      "               vector {\n"
      "                  shape { name: \"body\"; path: \"M50,0 L100,50 L50,100 Z\";\n"
      "                          fill.color: 0 200 0 255; }\n"
      "               }\n"
      "            }\n"
      "         }\n"
      "      }\n"
      "   }\n"
      "}\n";

   ck_assert_msg(_compile_with_diag(edc, "VEC004", EINA_FALSE),
                 "VEC004 (path topology mismatch across descriptions) should warn "
                 "(exit 0) when same-named shapes have incompatible command sequences");
}
EFL_END_TEST

/* The paths of "body" have the same commands, at other coordinates. */
EFL_START_TEST(edje_vg_diag_vec004_no_false_positive)
{
   static const char edc[] =
      "collections {\n"
      "   group { name: \"g\";\n"
      "      parts {\n"
      "         part { name: \"vg\"; type: VECTOR;\n"
      "            description { state: \"default\" 0.0;\n"
      "               vector {\n"
      "                  shape { name: \"body\"; path: \"M0,0 L100,100 Z\";\n"
      "                          fill.color: 200 0 0 255; }\n"
      "               }\n"
      "            }\n"
      "            description { state: \"hover\" 0.0;\n"
      "               vector {\n"
      "                  shape { name: \"body\"; path: \"M50,50 L75,75 Z\";\n"
      "                          fill.color: 0 200 0 255; }\n"
      "               }\n"
      "            }\n"
      "         }\n"
      "      }\n"
      "   }\n"
      "}\n";
   Eina_Bool spurious;
   int exit_status;

   spurious = _vg_edje_cc_prints(edc, NULL, "VEC004", &exit_status);

   ck_assert_msg(exit_status == 0,
                 "VEC004 positive control: compilation should succeed");
   ck_assert_msg(!spurious,
                 "VEC004 positive control: no VEC004 should fire when paths have "
                 "the same command sequence (same topology, different coordinates)");
}
EFL_END_TEST

EFL_START_TEST(edje_vg_diag_vec004_werror_escalation)
{
   static const char edc[] =
      "collections {\n"
      "   group { name: \"g\";\n"
      "      parts {\n"
      "         part { name: \"vg\"; type: VECTOR;\n"
      "            description { state: \"default\" 0.0;\n"
      "               vector {\n"
      "                  shape { name: \"body\"; path: \"M0,0 L100,100 Z\";\n"
      "                          fill.color: 200 0 0 255; }\n"
      "               }\n"
      "            }\n"
      "            description { state: \"hover\" 0.0;\n"
      "               vector {\n"
      "                  shape { name: \"body\"; path: \"M50,0 L100,50 L50,100 Z\";\n"
      "                          fill.color: 0 200 0 255; }\n"
      "               }\n"
      "            }\n"
      "         }\n"
      "      }\n"
      "   }\n"
      "}\n";

   ck_assert_msg(_compile_with_diag_flags(edc, "VEC004", EINA_TRUE,
                                          "-W vector-topology=error"),
                 "VEC004 with -W vector-topology=error should promote the warning to an "
                 "error and make edje_cc exit non-zero");
}
EFL_END_TEST

/* The source generated for a group holds its trees, the trees its states
 * use, their overrides and their color classes, with both the group and the
 * full source generators. */
EFL_START_TEST(edje_vg_source_gen_round_trip)
{
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Object *edit_obj;
   const char *src;
   char *full_src;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   evas = ecore_evas_get(ee);
   fail_if(!evas);

   edit_obj = edje_edit_object_add(evas);
   fail_if(!edit_obj);
   fail_unless(edje_object_file_set(edit_obj, edj, "ui/box_a_hover"));

   src = edje_edit_source_generate(edit_obj);
   fail_if(!src);

   ck_assert_msg(strstr(src, "vectors {") != NULL,
                 "Source must contain top-level 'vectors {' block");
   ck_assert_msg(strstr(src, "vector.use:") != NULL,
                 "Source must contain 'vector.use:' in default description");
   ck_assert_msg(strstr(src, "vector.shape") != NULL,
                 "Source must contain 'vector.shape' override block in hover description");

   edje_edit_string_free(src);
   evas_object_del(edit_obj);
   ecore_evas_free(ee);

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   evas = ecore_evas_get(ee);
   fail_if(!evas);

   edit_obj = edje_edit_object_add(evas);
   fail_if(!edit_obj);
   fail_unless(edje_object_file_set(edit_obj, edj, "ui/box_classed"));

   src = edje_edit_source_generate(edit_obj);
   fail_if(!src);

   ck_assert_msg(strstr(src, "color_class:") != NULL,
                 "Source for box_classed must contain 'color_class:' binding");

   edje_edit_string_free(src);
   evas_object_del(edit_obj);
   ecore_evas_free(ee);

   /* The generator used by edje_decc and edje_edit_source_save(). */
   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   evas = ecore_evas_get(ee);
   fail_if(!evas);

   edit_obj = edje_edit_object_add(evas);
   fail_if(!edit_obj);
   fail_unless(edje_object_file_set(edit_obj, edj, "ui/box_a_hover"));

   full_src = edje_edit_full_source_generate(edit_obj);
   fail_if(!full_src);

   ck_assert_msg(strstr(full_src, "vectors {") != NULL,
                 "full_source_generate must contain top-level 'vectors {' block");
   ck_assert_msg(strstr(full_src, "vector.use:") != NULL,
                 "full_source_generate must contain 'vector.use:' in default description");
   ck_assert_msg(strstr(full_src, "vector.shape") != NULL,
                 "full_source_generate must contain 'vector.shape' override block");

   free(full_src);

   evas_object_del(edit_obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

static Edje_Vg_Tree *_vg_edj_tree_read(Eet_File *ef, const char *name);

/* The full source of an edit object, compiled again by edje_cc. */
static char *
_vg_full_source_recompile(const char *edj, const char *dir, char *out, size_t out_size)
{
   char edc[PATH_MAX], cmd[PATH_MAX * 3];
   Ecore_Evas *ee;
   Evas_Object *obj;
   char *src;
   FILE *f;

   ee = ecore_evas_buffer_new(1, 1);
   ck_assert_ptr_nonnull(ee);
   obj = edje_edit_object_add(ecore_evas_get(ee));
   ck_assert(edje_object_file_set(obj, edj, "ui/box_a_hover"));
   src = edje_edit_full_source_generate(obj);
   ck_assert_ptr_nonnull(src);
   evas_object_del(obj);
   ecore_evas_free(ee);

   snprintf(edc, sizeof(edc), "%s/generated.edc", dir);
   f = fopen(edc, "w");
   ck_assert_ptr_nonnull(f);
   fputs(src, f);
   fclose(f);
   snprintf(out, out_size, "%s/generated.edj", dir);
   snprintf(cmd, sizeof(cmd), "EFL_RUN_IN_TREE=1 %s -beta '%s' '%s' > /dev/null",
            EDJE_CC_BIN, edc, out);
   ck_assert_msg(system(cmd) == 0, "edje_cc rejected the source generated in %s", edc);
   return src;
}

static Eina_Bool
_vg_str_eq(const char *a, const char *b)
{
   if (a == b) return EINA_TRUE;
   if ((!a) || (!b)) return EINA_FALSE;
   return !strcmp(a, b);
}

static Eina_Bool
_vg_binding_eq(const Edje_Vg_Color_Binding *a, const Edje_Vg_Color_Binding *b)
{
   return (a->r == b->r) && (a->g == b->g) && (a->b == b->b) &&
          (a->a == b->a) && _vg_str_eq(a->color_class, b->color_class);
}

static Eina_Bool
_vg_xform_eq(const Edje_Vg_Transform *a, const Edje_Vg_Transform *b)
{
   if ((a->tx != b->tx) || (a->ty != b->ty) || (a->angle != b->angle) ||
       (a->sx != b->sx) || (a->sy != b->sy) ||
       (a->has_matrix != b->has_matrix))
     return EINA_FALSE;
   return (!a->has_matrix) || (!memcmp(a->m, b->m, sizeof(a->m)));
}

static Eina_Bool
_vg_node_eq(const Edje_Vg_Node *a, const Edje_Vg_Node *b)
{
   unsigned int i;

   if ((!a) || (!b)) return a == b;
   if ((!_vg_str_eq(a->name, b->name)) || (a->type != b->type) ||
       (a->visible != b->visible) ||
       (!_vg_binding_eq(&a->color, &b->color)) ||
       (!_vg_xform_eq(&a->xform, &b->xform)))
     return EINA_FALSE;

   switch (a->type)
     {
      case EDJE_VG_NODE_SHAPE:
        if ((a->shape.commands_count != b->shape.commands_count) ||
            (a->shape.points_count != b->shape.points_count) ||
            (a->shape.stroke_dash_count != b->shape.stroke_dash_count))
          return EINA_FALSE;
        if ((a->shape.commands_count) &&
            (memcmp(a->shape.commands, b->shape.commands,
                    a->shape.commands_count * sizeof(Efl_Gfx_Path_Command))))
          return EINA_FALSE;
        if ((a->shape.points_count) &&
            (memcmp(a->shape.points, b->shape.points,
                    a->shape.points_count * sizeof(double))))
          return EINA_FALSE;
        if ((a->shape.stroke_dash_count) &&
            (memcmp(a->shape.stroke_dash, b->shape.stroke_dash,
                    a->shape.stroke_dash_count * sizeof(double))))
          return EINA_FALSE;
        return _vg_binding_eq(&a->shape.fill, &b->shape.fill) &&
               _vg_binding_eq(&a->shape.stroke_color, &b->shape.stroke_color) &&
               (a->shape.stroke_width == b->shape.stroke_width) &&
               (a->shape.stroke_cap == b->shape.stroke_cap) &&
               (a->shape.stroke_join == b->shape.stroke_join) &&
               (a->shape.fill_rule == b->shape.fill_rule) &&
               _vg_str_eq(a->shape.gradient_ref, b->shape.gradient_ref);

      case EDJE_VG_NODE_CONTAINER:
        if (a->container.children_count != b->container.children_count)
          return EINA_FALSE;
        for (i = 0; i < a->container.children_count; i++)
          {
             if (!_vg_node_eq(&a->container.children[i], &b->container.children[i]))
               return EINA_FALSE;
          }
        return EINA_TRUE;

      case EDJE_VG_NODE_GRADIENT_LINEAR:
      case EDJE_VG_NODE_GRADIENT_RADIAL:
        if ((a->gradient.spread != b->gradient.spread) ||
            (a->gradient.x0 != b->gradient.x0) || (a->gradient.y0 != b->gradient.y0) ||
            (a->gradient.x1 != b->gradient.x1) || (a->gradient.y1 != b->gradient.y1) ||
            (a->gradient.radius != b->gradient.radius) ||
            (a->gradient.is_radial != b->gradient.is_radial) ||
            (a->gradient.stops_count != b->gradient.stops_count))
          return EINA_FALSE;
        for (i = 0; i < a->gradient.stops_count; i++)
          {
             if ((a->gradient.stops[i].offset != b->gradient.stops[i].offset) ||
                 (!_vg_binding_eq(&a->gradient.stops[i].color,
                                  &b->gradient.stops[i].color)))
               return EINA_FALSE;
          }
        return EINA_TRUE;
     }
   return EINA_TRUE;
}

/* Whether a and b hold the same viewbox and nodes. */
static Eina_Bool
_vg_tree_eq(const Edje_Vg_Tree *a, const Edje_Vg_Tree *b)
{
   return (a->vbx == b->vbx) && (a->vby == b->vby) &&
          (a->vbw == b->vbw) && (a->vbh == b->vbh) &&
          _vg_node_eq(a->root, b->root);
}

static void
_vg_assert_same_tree(Eet_File *a, Eet_File *b, const char *name)
{
   Edje_Vg_Tree *ta, *tb;

   ta = _vg_edj_tree_read(a, name);
   tb = _vg_edj_tree_read(b, name);
   ck_assert_ptr_nonnull(ta);
   ck_assert_ptr_nonnull(tb);
   ck_assert_msg(_vg_tree_eq(ta, tb), "tree %s changed", name);
   _edje_vg_tree_free_fields(ta, EINA_FALSE);
   free(ta);
   _edje_vg_tree_free_fields(tb, EINA_FALSE);
   free(tb);
}

/* The source generated from an edit object compiles to the same trees, and
 * generates the same source again. */
EFL_START_TEST(edje_vg_full_source_recompiles)
{
   static const char *trees[] = {
      "tile_a", "tile_b", "tile_classed", "tile_order_a", "tile_order_b",
      "tile_gradient", "tile_nested", "tile_forms", "tile_xform_a", "tile_xform_b"
   };
   const char *edj = TESTS_BUILD_DIR "/data/test_vector_states.edj";
   char dir[] = "/tmp/edje_vg_source_XXXXXX";
   char out[PATH_MAX], again[PATH_MAX], cmd[PATH_MAX + 16];
   char *src, *src_again;
   Eet_File *a, *b;
   unsigned int i;

   ck_assert_ptr_nonnull(mkdtemp(dir));
   src = _vg_full_source_recompile(edj, dir, out, sizeof(out));

   a = eet_open(edj, EET_FILE_MODE_READ);
   b = eet_open(out, EET_FILE_MODE_READ);
   ck_assert_ptr_nonnull(a);
   ck_assert_ptr_nonnull(b);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(trees); i++)
     {
        _vg_assert_same_tree(a, b, trees[i]);
     }
   eet_close(a);
   eet_close(b);

   src_again = _vg_full_source_recompile(out, dir, again, sizeof(again));
   ck_assert_str_eq(src, src_again);

   /* Nodes sit at the depth of their viewbox, one level per container. */
   ck_assert_ptr_nonnull(strstr(src,
                                "   vector { name: \"tile_nested\";\n"
                                "      viewbox: 0 0 100 100;\n"
                                "      container {\n"
                                "         name: \"outer\";\n"));
   ck_assert_ptr_nonnull(strstr(src,
                                "            container {\n"
                                "               name: \"deep\";\n"));
   ck_assert_ptr_nonnull(strstr(src,
                                "               vector {\n"
                                "                  viewbox: 0 0 25 25;\n"
                                "                  shape {\n"));

   free(src);
   free(src_again);
   snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
   ck_assert_int_eq(system(cmd), 0);
}
EFL_END_TEST

/*
 * An .edj written by an edje_cc that predates vector trees has no tree
 * reference field in its vector descriptions.  Renaming that field in the
 * file's Eet dictionary makes the loader skip it, exactly as it would skip a
 * field it never saw, without needing an old edje_cc.
 */
#define VG_TREE_REF_FIELD "vg.tree_ref"

static Eina_Tmpstr *
_vg_edj_without_tree_ref_field(const char *src)
{
   static const char field[] = VG_TREE_REF_FIELD;
   Eina_Tmpstr *dst = NULL;
   Eina_File *f;
   char *data, *hit;
   size_t size;
   int fd;

   f = eina_file_open(src, EINA_FALSE);
   fail_if(!f);
   size = eina_file_size_get(f);
   data = malloc(size);
   fail_if(!data);
   memcpy(data, eina_file_map_all(f, EINA_FILE_POPULATE), size);
   eina_file_close(f);

   hit = memmem(data, size, field, sizeof(field));
   fail_if(!hit);
   fail_if(memmem(hit + 1, size - (hit + 1 - data), field, sizeof(field)) != NULL);
   memset(hit + sizeof(field) - 3, 'X', 2);

   fd = eina_file_mkstemp("edje_vg_legacy_XXXXXX.edj", &dst);
   fail_if(fd < 0);
   fail_if(write(fd, data, size) != (ssize_t)size);
   close(fd);
   free(data);
   return dst;
}

EFL_START_TEST(edje_vg_legacy_file_without_tree_ref)
{
   Ecore_Evas *ee;
   Evas_Object *obj, *vg_part;
   Efl_Canvas_Vg_Node *root;
   Eina_Tmpstr *edj;

   edj = _vg_edj_without_tree_ref_field(TESTS_BUILD_DIR "/data/test_vector_legacy.edj");

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   obj = edje_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, edj, "ui/legacy"));
   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);
   root = efl_canvas_vg_object_root_node_get(vg_part);
   ck_assert_msg(root != NULL, "legacy SVG part rendered nothing");
   ck_assert_msg(efl_canvas_vg_container_child_get(root, "body") == NULL,
                 "legacy SVG part was bound to a vector tree");

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* A loader that predates vector trees sees a description bound to a tree as
 * one showing the vector image of its id: that id must not name any. */
EFL_START_TEST(edje_vg_tree_hidden_from_old_loader)
{
   Efl_Canvas_Vg_Node *root, *child;
   Ecore_Evas *ee;
   Evas_Object *obj, *vg_part;
   Eina_Iterator *it;
   Eina_Tmpstr *edj;

   edj = _vg_edj_without_tree_ref_field(TESTS_BUILD_DIR "/data/test_vector_legacy.edj");

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   obj = edje_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, edj, "ui/tree"));
   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);
   root = efl_canvas_vg_object_root_node_get(vg_part);
   if (root)
     {
        it = efl_canvas_vg_container_children_get(root);
        ck_assert_msg(!eina_iterator_next(it, (void **)&child),
                      "tree-bound part showed a vector image");
        eina_iterator_free(it);
     }

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* Reads the tree called name from edj, or returns NULL.  Its strings point
 * into the file's Eet dictionary, so ef must outlive it. */
static Edje_Vg_Tree *
_vg_edj_tree_read(Eet_File *ef, const char *name)
{
   Edje_Vg_Tree *t;
   unsigned int i;

   for (i = 0; ; i++)
     {
        t = _edje_vg_tree_read(ef, i, EINA_FALSE);
        if (!t) return NULL;
        if (t->name && !strcmp(t->name, name)) return t;
        _edje_vg_tree_free_fields(t, EINA_FALSE);
        free(t);
     }
}

/* Run under valgrind: the overriding path arrays are freed with the
 * collection. */
EFL_START_TEST(edje_vg_path_override_freed_with_collection)
{
   Ecore_Evas *ee;
   Evas_Object *obj, *vg_part;
   Efl_Canvas_Vg_Node *root, *body;
   Eina_Rect bounds;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   obj = edje_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, TESTS_BUILD_DIR "/data/test_vector_states.edj",
                                    "ui/box_path_override"));
   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);
   root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(!root);
   body = efl_canvas_vg_container_child_get(root, "body");
   fail_if(!body);
   efl_gfx_path_bounds_get(body, &bounds);
   ck_assert_int_eq(bounds.w, 50);
   ck_assert_int_eq(bounds.h, 50);

   evas_object_del(obj);
   ecore_evas_free(ee);
   edje_file_cache_flush();
   edje_collection_cache_flush();
}
EFL_END_TEST

EFL_START_TEST(edje_vg_inherit_then_use_binds_own_tree)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   const char *tree;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, TESTS_BUILD_DIR "/data/test_vector_states.edj",
                                    "ui/box_inherit_use"));

   tree = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   ck_assert_str_eq(tree, "tile_a");
   edje_edit_string_free(tree);
   tree = edje_edit_state_vector_tree_get(obj, "vg", "alt", 0.0);
   ck_assert_str_eq(tree, "tile_classed");
   edje_edit_string_free(tree);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

static void
_vg_frame(Ecore_Evas *ee, Evas_Object *obj, double t)
{
   ecore_evas_animator_tick(ee, NULL, t);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);
}

/* A color class changed while a restarted transition sits at pos 0 must
 * reach the B side once the transition moves on. */
EFL_START_TEST(edje_vg_class_change_at_transition_start)
{
   Ecore_Evas *ee;
   Evas_Object *obj, *vg_part;
   Efl_Canvas_Vg_Node *root, *body;
   double t0;
   int r, g, b, a;

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   fail_if(!ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);

   obj = edje_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, TESTS_BUILD_DIR "/data/test_vector_states.edj",
                                    "ui/box_classed_transition"));
   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   t0 = ecore_time_get() - 3.0;
   efl_loop_time_set(efl_main_loop_get(), t0);
   edje_object_signal_emit(obj, "test,activate", "test");
   edje_object_message_signal_process(obj);
   _vg_frame(ee, obj, t0 + 0.5);

   edje_object_color_class_set(obj, "vg_outline",
                               255, 0, 0, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);
   edje_object_signal_emit(obj, "test,reset", "test");
   edje_object_signal_emit(obj, "test,activate", "test");
   edje_object_message_signal_process(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);
   _vg_frame(ee, obj, t0 + 1.0);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);
   root = efl_canvas_vg_object_root_node_get(vg_part);
   fail_if(!root);
   body = efl_canvas_vg_container_child_get(root, "body");
   fail_if(!body);
   efl_gfx_shape_stroke_color_get(body, &r, &g, &b, &a);
   ck_assert_int_eq(r, 255);
   ck_assert_int_eq(g, 0);
   ck_assert_int_eq(b, 0);
   ck_assert_int_eq(a, 255);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

static Evas_Object *
_vg_group_show(Ecore_Evas **ee, const char *group)
{
   Evas_Object *obj;

   *ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   ck_assert_ptr_nonnull(*ee);
   ecore_evas_show(*ee);
   ecore_evas_manual_render_set(*ee, EINA_TRUE);

   obj = edje_object_add(ecore_evas_get(*ee));
   ck_assert(edje_object_file_set(obj, TESTS_BUILD_DIR "/data/test_vector_states.edj",
                                  group));
   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(*ee);
   return obj;
}

static Efl_Canvas_Vg_Node *
_vg_root(Evas_Object *obj)
{
   Evas_Object *vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");

   ck_assert_ptr_nonnull(vg_part);
   return efl_canvas_vg_object_root_node_get(vg_part);
}

static Efl_Canvas_Vg_Node *
_vg_node(Evas_Object *obj, const char *name)
{
   Efl_Canvas_Vg_Node *node = efl_canvas_vg_container_child_get(_vg_root(obj), name);

   ck_assert_ptr_nonnull(node);
   return node;
}

static void
_vg_assert_color(Efl_Canvas_Vg_Node *node, int r, int g, int b, int a)
{
   int nr, ng, nb, na;

   efl_gfx_color_get(node, &nr, &ng, &nb, &na);
   ck_assert_msg((nr == r) && (ng == g) && (nb == b) && (na == a),
                 "color (%d,%d,%d,%d) != (%d,%d,%d,%d)",
                 nr, ng, nb, na, r, g, b, a);
}

static void
_vg_assert_stroke_color(Efl_Canvas_Vg_Node *node, int r, int g, int b, int a)
{
   int nr, ng, nb, na;

   efl_gfx_shape_stroke_color_get(node, &nr, &ng, &nb, &na);
   ck_assert_msg((nr == r) && (ng == g) && (nb == b) && (na == a),
                 "stroke color (%d,%d,%d,%d) != (%d,%d,%d,%d)",
                 nr, ng, nb, na, r, g, b, a);
}

/* The y coordinates of a path made only of move and line commands. */
static void
_vg_assert_path_y(Efl_Canvas_Vg_Node *node, const double *y, unsigned int count)
{
   const Efl_Gfx_Path_Command *cmds;
   const double *points;
   unsigned int ncmds = 0, npoints = 0, i;

   _test_path_get(node, &cmds, &points);
   efl_gfx_path_length_get(node, &ncmds, &npoints);
   ck_assert_uint_eq(npoints, count * 2);
   for (i = 0; i < count; i++)
     {
        ck_assert_msg(fabs(points[(2 * i) + 1] - y[i]) < 0.01,
                      "point %u y %.3f != %.3f", i, points[(2 * i) + 1], y[i]);
     }
}

EFL_START_TEST(edje_vg_static_recalc_keeps_tree)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *root, *body;

   obj = _vg_group_show(&ee, "ui/box_a");
   root = _vg_root(obj);
   body = _vg_node(obj, "body");

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   ck_assert_ptr_eq(_vg_root(obj), root);
   ck_assert_ptr_eq(_vg_node(obj, "body"), body);
   _vg_assert_color(body, 200, 0, 0, 255);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* The two trees list "left" and "right" in opposite orders with paths of
 * different topologies: each shape must be interpolated from the shape of
 * the same name. */
EFL_START_TEST(edje_vg_transition_name_aligned)
{
   static const double left_mid[] = { 30, 30, 70 };
   static const double right_mid[] = { 30, 30, 70, 70 };
   static const double left_late[] = { 45, 45, 85 };
   static const double left_end[] = { 60, 60, 100 };
   Ecore_Evas *ee;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *root, *left;
   double t0;

   obj = _vg_group_show(&ee, "ui/box_order");
   _vg_assert_color(_vg_node(obj, "left"), 200, 0, 0, 255);

   t0 = ecore_time_get() - 3.0;
   efl_loop_time_set(efl_main_loop_get(), t0);
   edje_object_signal_emit(obj, "test,activate", "test");
   edje_object_message_signal_process(obj);

   _vg_frame(ee, obj, t0 + 0.5);
   root = _vg_root(obj);
   left = _vg_node(obj, "left");
   _vg_assert_color(left, 100, 0, 0, 255);
   _vg_assert_path_y(left, left_mid, 3);
   _vg_assert_color(_vg_node(obj, "right"), 0, 100, 100, 255);
   _vg_assert_path_y(_vg_node(obj, "right"), right_mid, 4);

   _vg_frame(ee, obj, t0 + 0.75);
   ck_assert_ptr_eq(_vg_root(obj), root);
   ck_assert_ptr_eq(_vg_node(obj, "left"), left);
   _vg_assert_path_y(left, left_late, 3);

   _vg_frame(ee, obj, t0 + 2.0);
   ck_assert_ptr_eq(_vg_root(obj), root);
   _vg_assert_color(left, 0, 0, 0, 255);
   _vg_assert_path_y(left, left_end, 3);
   _vg_assert_color(_vg_node(obj, "right"), 0, 200, 0, 255);

   edje_object_calc_force(obj);
   ck_assert_ptr_eq(_vg_root(obj), root);

   efl_loop_time_set(efl_main_loop_get(), ecore_time_get());
   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* The live tree is built at the first frame of the transition, then
 * updated in place up to the end state, which keeps it. */
EFL_START_TEST(edje_vg_transition_keeps_tree)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *root_a, *root, *body;
   double t0;

   obj = _vg_group_show(&ee, "ui/box_a_transition");
   root_a = _vg_root(obj);

   t0 = ecore_time_get() - 3.0;
   efl_loop_time_set(efl_main_loop_get(), t0);
   edje_object_signal_emit(obj, "test,activate", "test");
   edje_object_message_signal_process(obj);

   _vg_frame(ee, obj, t0);
   ck_assert_ptr_eq(_vg_root(obj), root_a);
   ck_assert(fabs(efl_gfx_shape_stroke_width_get(_vg_node(obj, "body")) - 2.0) < 0.01);

   _vg_frame(ee, obj, t0 + 0.5);
   root = _vg_root(obj);
   body = _vg_node(obj, "body");
   ck_assert(fabs(efl_gfx_shape_stroke_width_get(body) - 6.0) < 0.01);

   _vg_frame(ee, obj, t0 + 0.9);
   ck_assert_ptr_eq(_vg_root(obj), root);
   ck_assert_ptr_eq(_vg_node(obj, "body"), body);
   ck_assert(fabs(efl_gfx_shape_stroke_width_get(body) - 9.2) < 0.01);

   _vg_frame(ee, obj, t0 + 2.0);
   ck_assert_ptr_eq(_vg_root(obj), root);
   ck_assert(fabs(efl_gfx_shape_stroke_width_get(body) - 10.0) < 0.01);

   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);
   ck_assert_ptr_eq(_vg_root(obj), root);
   ck_assert(fabs(efl_gfx_shape_stroke_width_get(body) - 10.0) < 0.01);

   efl_loop_time_set(efl_main_loop_get(), ecore_time_get());
   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* A color class change recolors the shown tree without rebuilding it. */
EFL_START_TEST(edje_vg_class_change_in_place)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *root, *body;

   obj = _vg_group_show(&ee, "ui/box_classed");
   root = _vg_root(obj);
   body = _vg_node(obj, "body");
   _vg_assert_color(body, 80, 140, 255, 255);

   edje_object_color_class_set(obj, "vg_accent",
                               0, 255, 0, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   ck_assert_ptr_eq(_vg_root(obj), root);
   ck_assert_ptr_eq(_vg_node(obj, "body"), body);
   _vg_assert_color(body, 0, 255, 0, 255);
   _vg_assert_stroke_color(body, 30, 30, 30, 255);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_vg_class_change_ignored_without_class)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *root, *body;

   obj = _vg_group_show(&ee, "ui/box_a");
   root = _vg_root(obj);
   body = _vg_node(obj, "body");

   edje_object_color_class_set(obj, "vg_accent",
                               0, 255, 0, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   ck_assert_ptr_eq(_vg_root(obj), root);
   ck_assert_ptr_eq(_vg_node(obj, "body"), body);
   _vg_assert_color(body, 200, 0, 0, 255);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_vg_class_del_restores_color)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Efl_Canvas_Vg_Node *body;

   obj = _vg_group_show(&ee, "ui/box_classed");
   body = _vg_node(obj, "body");

   edje_object_color_class_set(obj, "vg_outline",
                               255, 0, 0, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);
   edje_object_calc_force(obj);
   _vg_assert_stroke_color(body, 255, 0, 0, 255);

   edje_object_color_class_del(obj, "vg_outline");
   edje_object_calc_force(obj);
   ck_assert_ptr_eq(_vg_node(obj, "body"), body);
   _vg_assert_stroke_color(body, 30, 30, 30, 255);

   edje_object_color_class_set(obj, "vg_outline",
                               0, 0, 255, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);
   edje_object_calc_force(obj);
   _vg_assert_stroke_color(body, 0, 0, 255, 255);

   edje_object_color_class_clear(obj);
   edje_object_calc_force(obj);
   _vg_assert_stroke_color(body, 30, 30, 30, 255);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

static Efl_Canvas_Vg_Node *
_vg_child(Efl_Canvas_Vg_Node *container, const char *name)
{
   Efl_Canvas_Vg_Node *node = efl_canvas_vg_container_child_get(container, name);

   ck_assert_msg(node != NULL, "no child '%s' in '%s'", name,
                 efl_name_get(container));
   return node;
}

static unsigned int
_vg_children_count(Efl_Canvas_Vg_Node *container)
{
   Eina_Iterator *it = efl_canvas_vg_container_children_get(container);
   unsigned int count = 0;
   void *child;

   EINA_ITERATOR_FOREACH(it, child)
     {
        count++;
     }
   eina_iterator_free(it);
   return count;
}

static void
_vg_assert_translate(Efl_Canvas_Vg_Node *node, double tx, double ty)
{
   const Eina_Matrix3 *m = efl_canvas_vg_node_transformation_get(node);

   ck_assert_ptr_nonnull(m);
   ck_assert_msg((fabs(m->xz - tx) < 0.01) && (fabs(m->yz - ty) < 0.01),
                 "translation (%.2f, %.2f) != (%.2f, %.2f)",
                 m->xz, m->yz, tx, ty);
}

/* tile_nested, as ui/box_nested of obj shows it. */
static void
_vg_assert_nested_tree(Evas_Object *obj)
{
   Efl_Canvas_Vg_Node *root, *outer, *inner, *deep;
   const Eina_Matrix3 *m;

   root = _vg_root(obj);
   ck_assert_uint_eq(_vg_children_count(root), 1);
   outer = _vg_child(root, "outer");
   ck_assert(efl_isa(outer, EFL_CANVAS_VG_CONTAINER_CLASS));
   ck_assert_uint_eq(_vg_children_count(outer), 2);
   _vg_assert_translate(outer, 50, 0);
   _vg_assert_color(_vg_child(outer, "a"), 200, 0, 0, 255);

   inner = _vg_child(outer, "inner");
   ck_assert_uint_eq(_vg_children_count(inner), 2);
   _vg_assert_translate(inner, 0, 50);
   _vg_assert_color(_vg_child(inner, "b"), 0, 200, 0, 255);

   deep = _vg_child(inner, "deep");
   ck_assert_uint_eq(_vg_children_count(deep), 1);
   m = efl_canvas_vg_node_transformation_get(deep);
   ck_assert_ptr_nonnull(m);
   ck_assert(fabs(m->xx - 2.0) < 0.01);
   ck_assert(fabs(m->yy - 2.0) < 0.01);
   _vg_assert_color(_vg_child(deep, "c"), 0, 0, 200, 255);
}

/* Shapes authored inside a container stay inside it, down to the last
 * nesting level. */
EFL_START_TEST(edje_vg_nested_containers)
{
   Ecore_Evas *ee;
   Evas_Object *obj;

   obj = _vg_group_show(&ee, "ui/box_nested");
   _vg_assert_nested_tree(obj);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* Each form a node is stored in reads back as written. */
EFL_START_TEST(edje_vg_stored_forms)
{
   const Efl_Gfx_Path_Command *cmds;
   const Efl_Gfx_Gradient_Stop *stops;
   const Efl_Gfx_Dash *dash;
   const Eina_Matrix3 *m;
   const double *points;
   Efl_Canvas_Vg_Node *root, *shape;
   Efl_Gfx_Entity *grad;
   Eina_Matrix3 expected;
   unsigned int count;
   Ecore_Evas *ee;
   Evas_Object *obj;
   double x, y, r;

   obj = _vg_group_show(&ee, "ui/box_forms");
   root = _vg_root(obj);

   shape = _vg_child(root, "matrix");
   m = efl_canvas_vg_node_transformation_get(shape);
   ck_assert_ptr_nonnull(m);
   eina_matrix3_values_set(&expected, 2, 0, 5.1234567, 0, 3, 7, 0, 0, 1);
   ck_assert(eina_matrix3_equal(m, &expected));
   grad = efl_canvas_vg_shape_fill_get(shape);
   ck_assert(efl_isa(grad, EFL_GFX_GRADIENT_RADIAL_INTERFACE));
   efl_gfx_gradient_radial_center_get(grad, &x, &y);
   ck_assert(EINA_DBL_EQ(x, 50) && EINA_DBL_EQ(y, 50));
   efl_gfx_gradient_radial_focal_get(grad, &x, &y);
   ck_assert(EINA_DBL_EQ(x, 40.123456789) && EINA_DBL_EQ(y, 45));
   r = efl_gfx_gradient_radial_radius_get(grad);
   ck_assert(EINA_DBL_EQ(r, 30.000001));
   ck_assert_int_eq(efl_gfx_gradient_spread_get(grad), EFL_GFX_GRADIENT_SPREAD_REFLECT);
   _test_stops_get(grad, &stops, &count);
   ck_assert_uint_eq(count, 3);
   ck_assert(EINA_DBL_EQ(stops[1].offset, 0.3333333333));
   ck_assert(EINA_DBL_EQ(stops[2].offset, 1.0));
   _test_path_get(shape, &cmds, &points);
   ck_assert_int_eq(cmds[0], EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO);
   ck_assert_int_eq(cmds[3], EFL_GFX_PATH_COMMAND_TYPE_CLOSE);
   ck_assert(EINA_DBL_EQ(points[4], 10) && EINA_DBL_EQ(points[5], 10));

   shape = _vg_child(root, "trs");
   m = efl_canvas_vg_node_transformation_get(shape);
   ck_assert_ptr_nonnull(m);
   eina_matrix3_identity(&expected);
   eina_matrix3_translate(&expected, 5, 6);
   eina_matrix3_rotate(&expected, 30.1234567 * M_PI / 180.0);
   eina_matrix3_scale(&expected, 2, 3);
   ck_assert(eina_matrix3_equal(m, &expected));
   _test_path_get(shape, &cmds, &points);
   ck_assert_int_eq(cmds[1], EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO);
   _test_dash_get(shape, &dash, &count);
   ck_assert_uint_eq(count, 1);
   ck_assert(EINA_DBL_EQ(dash[0].length, 4.1234567) && EINA_DBL_EQ(dash[0].gap, 2));
   ck_assert(EINA_DBL_EQ(efl_gfx_shape_stroke_width_get(shape), 2.1234567));
   ck_assert_int_eq(efl_gfx_shape_stroke_cap_get(shape), EFL_GFX_CAP_ROUND);
   ck_assert_int_eq(efl_gfx_shape_stroke_join_get(shape), EFL_GFX_JOIN_BEVEL);
   ck_assert_int_eq(efl_gfx_shape_fill_rule_get(shape), EFL_GFX_FILL_RULE_ODD_EVEN);
   _vg_assert_color(shape, 0, 200, 0, 255);

   shape = _vg_child(root, "hidden");
   ck_assert(!efl_gfx_entity_visible_get(shape));
   ck_assert_ptr_null(efl_canvas_vg_node_transformation_get(shape));

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* What edje_decc gives back compiles to the same nesting. */
EFL_START_TEST(edje_vg_nested_containers_decc_round_trip)
{
   char dir[] = "/tmp/edje_vg_nested_XXXXXX";
   char edj_path[PATH_MAX], cmd[PATH_MAX * 3];
   Ecore_Evas *ee;
   Evas_Object *obj;

   ck_assert_ptr_nonnull(mkdtemp(dir));
   snprintf(edj_path, sizeof(edj_path), "%s/out.edj", dir);
   snprintf(cmd, sizeof(cmd),
            "EFL_RUN_IN_TREE=1 %s '%s' -no-build-sh -quiet -output '%s' > /dev/null 2>&1 && "
            "EFL_RUN_IN_TREE=1 %s -beta '%s/test_vector_states.edc' '%s' > /dev/null 2>&1",
            EDJE_DECC_BIN, TESTS_BUILD_DIR "/data/test_vector_states.edj", dir,
            EDJE_CC_BIN, dir, edj_path);
   ck_assert_int_eq(system(cmd), 0);

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   ck_assert_ptr_nonnull(ee);
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   obj = edje_object_add(ecore_evas_get(ee));
   ck_assert(edje_object_file_set(obj, edj_path, "ui/box_nested"));
   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   _vg_assert_nested_tree(obj);

   evas_object_del(obj);
   ecore_evas_free(ee);
   snprintf(cmd, sizeof(cmd), "rm -rf '%s'", dir);
   ck_assert_int_eq(system(cmd), 0);
}
EFL_END_TEST

/* The pixel at (x, y) of ee, rendered first. */
static unsigned int
_vg_pixel(Ecore_Evas *ee, int x, int y)
{
   const unsigned int *pixels;

   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
   ck_assert_ptr_nonnull(pixels);
   return pixels[(y * VG_RENDER_W) + x];
}

static void
_vg_assert_pixel(Ecore_Evas *ee, int x, int y, unsigned int argb)
{
   unsigned int pixel = _vg_pixel(ee, x, y);

   ck_assert_msg(pixel == argb, "pixel (%d, %d) %08x != %08x", x, y, pixel, argb);
}

/* group shown in a canvas cleared where it changes: without alpha, what a
 * vg object stops covering keeps the pixels drawn there before. */
static Evas_Object *
_vg_pixels_show(Ecore_Evas **ee, const char *group)
{
   Evas_Object *obj;

   *ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   ck_assert_ptr_nonnull(*ee);
   ecore_evas_alpha_set(*ee, EINA_TRUE);
   ecore_evas_show(*ee);
   ecore_evas_manual_render_set(*ee, EINA_TRUE);

   obj = edje_object_add(ecore_evas_get(*ee));
   ck_assert(edje_object_file_set(obj, TESTS_BUILD_DIR "/data/test_vector_states.edj",
                                  group));
   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   return obj;
}

/* The viewbox of a tree is mapped onto the whole part. */
EFL_START_TEST(edje_vg_pixels_viewbox_fills_part)
{
   Ecore_Evas *ee;
   Evas_Object *obj;

   /* 100 x 100 viewbox, all of it red. */
   obj = _vg_pixels_show(&ee, "ui/box_a");
   _vg_assert_pixel(ee, 10, 10, 0xffc80000);
   _vg_assert_pixel(ee, 190, 190, 0xffc80000);
   /* Fitted in a wider part keeping its aspect, and centered. */
   evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H / 2);
   edje_object_calc_force(obj);
   _vg_assert_pixel(ee, 40, 50, 0x00000000);
   _vg_assert_pixel(ee, 60, 50, 0xffc80000);
   _vg_assert_pixel(ee, 140, 90, 0xffc80000);
   _vg_assert_pixel(ee, 160, 50, 0x00000000);
   _vg_assert_pixel(ee, 100, 150, 0x00000000);
   evas_object_del(obj);
   ecore_evas_free(ee);

   /* 50 x 50 viewbox, its upper right half green. */
   obj = _vg_pixels_show(&ee, "ui/box_b");
   _vg_assert_pixel(ee, 190, 10, 0xff00c800);
   _vg_assert_pixel(ee, 120, 80, 0xff00c800);
   _vg_assert_pixel(ee, 10, 190, 0x00000000);
   evas_object_del(obj);
   ecore_evas_free(ee);

   /* Fill and a stroke 2 units wide, both from color classes. */
   obj = _vg_pixels_show(&ee, "ui/box_classed");
   _vg_assert_pixel(ee, 100, 100, 0xff508cff);
   _vg_assert_pixel(ee, 190, 190, 0xff508cff);
   _vg_assert_pixel(ee, 1, 100, 0xff1e1e1e);
   _vg_assert_pixel(ee, 198, 100, 0xff1e1e1e);
   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* The transforms of nested containers add up, under the viewbox. */
EFL_START_TEST(edje_vg_pixels_nested_containers)
{
   Ecore_Evas *ee;
   Evas_Object *obj;

   obj = _vg_pixels_show(&ee, "ui/box_nested");
   _vg_assert_pixel(ee, 110, 10, 0xffc80000);
   _vg_assert_pixel(ee, 110, 110, 0xff00c800);
   _vg_assert_pixel(ee, 160, 160, 0xff0000c8);
   _vg_assert_pixel(ee, 10, 10, 0x00000000);
   _vg_assert_pixel(ee, 130, 130, 0x00000000);
   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_vg_pixels_follow_transition)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   double t0;

   /* "right" goes from (60, 0)-(100, 40) in blue to (60, 60)-(100, 100)
    * in green. */
   obj = _vg_pixels_show(&ee, "ui/box_order");
   _vg_assert_pixel(ee, 160, 40, 0xff0000c8);
   _vg_assert_pixel(ee, 160, 160, 0x00000000);

   t0 = ecore_time_get() - 3.0;
   efl_loop_time_set(efl_main_loop_get(), t0);
   edje_object_signal_emit(obj, "test,activate", "test");
   edje_object_message_signal_process(obj);

   _vg_frame(ee, obj, t0 + 0.5);
   _vg_assert_pixel(ee, 160, 100, 0xff006464);
   _vg_assert_pixel(ee, 160, 40, 0x00000000);

   _vg_frame(ee, obj, t0 + 2.0);
   _vg_assert_pixel(ee, 160, 160, 0xff00c800);
   _vg_assert_pixel(ee, 160, 100, 0x00000000);

   efl_loop_time_set(efl_main_loop_get(), ecore_time_get());
   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_vg_pixels_follow_color_class)
{
   Ecore_Evas *ee;
   Evas_Object *obj;

   obj = _vg_pixels_show(&ee, "ui/box_classed");
   _vg_assert_pixel(ee, 100, 100, 0xff508cff);

   edje_object_color_class_set(obj, "vg_accent",
                               255, 0, 0, 255,
                               0, 0, 0, 0,
                               0, 0, 0, 0);
   edje_object_calc_force(obj);
   _vg_assert_pixel(ee, 100, 100, 0xffff0000);
   _vg_assert_pixel(ee, 1, 100, 0xff1e1e1e);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

static void
_vg_del_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Eina_Bool *deleted = data;

   *deleted = EINA_TRUE;
}

EFL_START_TEST(edje_vg_named_gradient_released_with_tree)
{
   Eina_Bool deleted = EINA_FALSE;
   Efl_Canvas_Vg_Node *grad;
   Ecore_Evas *ee;
   Evas_Object *obj;

   obj = _vg_group_show(&ee, "ui/box_gradient");
   grad = _vg_child(_vg_root(obj), "grad");
   ck_assert(efl_isa(efl_canvas_vg_shape_fill_get(_vg_node(obj, "body")),
                     EFL_GFX_GRADIENT_LINEAR_INTERFACE));
   efl_event_callback_add(grad, EFL_EVENT_DEL, _vg_del_cb, &deleted);

   evas_object_del(obj);
   ck_assert_msg(deleted, "named gradient outlived its tree");
   ecore_evas_free(ee);
}
EFL_END_TEST

/* The overrides of a state apply to a copy of the tree: the tree stays as
 * it is for the other states and the other objects using it. */
EFL_START_TEST(edje_vg_override_leaves_base_tree)
{
   Evas_Object *obj, *plain;
   Ecore_Evas *ee;

   obj = _vg_group_show(&ee, "ui/box_a_hover");
   plain = edje_object_add(ecore_evas_get(ee));
   ck_assert(edje_object_file_set(plain, TESTS_BUILD_DIR "/data/test_vector_states.edj",
                                  "ui/box_a"));
   evas_object_resize(plain, VG_RENDER_W, VG_RENDER_H);
   evas_object_show(plain);

   edje_object_signal_emit(obj, "test,hover", "test");
   edje_object_message_signal_process(obj);
   edje_object_calc_force(obj);
   edje_object_calc_force(plain);
   ecore_evas_manual_render(ee);
   ck_assert(EINA_DBL_EQ(efl_gfx_shape_stroke_width_get(_vg_node(obj, "body")), 4));
   ck_assert(EINA_DBL_EQ(efl_gfx_shape_stroke_width_get(_vg_node(plain, "body")), 0));
   _vg_assert_color(_vg_node(plain, "body"), 200, 0, 0, 255);

   edje_object_signal_emit(obj, "test,hide", "test");
   edje_object_message_signal_process(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);
   ck_assert(!efl_gfx_entity_visible_get(_vg_node(obj, "body")));
   ck_assert(efl_gfx_entity_visible_get(_vg_node(plain, "body")));

   edje_object_signal_emit(obj, "test,default", "test");
   edje_object_message_signal_process(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);
   ck_assert(efl_gfx_entity_visible_get(_vg_node(obj, "body")));
   ck_assert(EINA_DBL_EQ(efl_gfx_shape_stroke_width_get(_vg_node(obj, "body")), 0));
   _vg_assert_color(_vg_node(obj, "body"), 200, 0, 0, 255);

   evas_object_del(plain);
   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

static void
_vg_assert_matrix(Efl_Canvas_Vg_Node *node, const Eina_Matrix3 *expected)
{
   const Eina_Matrix3 *m = efl_canvas_vg_node_transformation_get(node);
   double v[9], e[9];
   unsigned int i;

   ck_assert_ptr_nonnull(m);
   eina_matrix3_values_get(m, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5],
                           &v[6], &v[7], &v[8]);
   eina_matrix3_values_get(expected, &e[0], &e[1], &e[2], &e[3], &e[4], &e[5],
                           &e[6], &e[7], &e[8]);
   for (i = 0; i < 9; i++)
     {
        ck_assert_msg(fabs(v[i] - e[i]) < 0.001, "%s: m[%u] %.3f != %.3f",
                      efl_name_get(node), i, v[i], e[i]);
     }
}

/* Halfway through a transition, decomposed transforms move along the
 * shortest arc, a matrix is interpolated element by element with the
 * matrix of the decomposed side, and the viewbox moves component by
 * component. */
EFL_START_TEST(edje_vg_transition_transform_viewbox)
{
   Evas_Object *obj, *vg_part;
   Eina_Matrix3 expected;
   Ecore_Evas *ee;
   Eina_Rect viewbox;
   double t0;

   obj = _vg_group_show(&ee, "ui/box_xform");

   t0 = ecore_time_get() - 3.0;
   efl_loop_time_set(efl_main_loop_get(), t0);
   edje_object_signal_emit(obj, "test,activate", "test");
   edje_object_message_signal_process(obj);
   _vg_frame(ee, obj, t0 + 0.5);

   eina_matrix3_identity(&expected);
   eina_matrix3_translate(&expected, 50, 100);
   eina_matrix3_scale(&expected, 1.5, 1.5);
   _vg_assert_matrix(_vg_node(obj, "trs"), &expected);

   eina_matrix3_values_set(&expected, 1.5, 0, 20, 0, 1.5, 30, 0, 0, 1);
   _vg_assert_matrix(_vg_node(obj, "matrix"), &expected);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   viewbox = efl_canvas_vg_object_viewbox_get(vg_part);
   ck_assert_int_eq(viewbox.x, 25);
   ck_assert_int_eq(viewbox.y, 25);
   ck_assert_int_eq(viewbox.w, 150);
   ck_assert_int_eq(viewbox.h, 150);

   efl_loop_time_set(efl_main_loop_get(), ecore_time_get());
   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* edje_pick copies the trees the picked groups are bound to, renumbered,
 * and the color classes they name. */
EFL_START_TEST(edje_vg_pick_copies_trees)
{
   static const char *groups[] = { "ui/box_b", "ui/box_classed", "ui/box_a_hover" };
   char dir[] = "/tmp/edje_vg_pick_XXXXXX";
   char out[PATH_MAX], cmd[PATH_MAX * 3];
   Evas_Object *obj;
   Ecore_Evas *ee;
   Eet_File *ef;
   unsigned int i;
   void *data;
   int size;

   ck_assert_ptr_nonnull(mkdtemp(dir));
   snprintf(out, sizeof(out), "%s/picked.edj", dir);
   snprintf(cmd, sizeof(cmd),
            "EFL_RUN_IN_TREE=1 %s -i '%s' -g %s -g %s -g %s -o '%s' > /dev/null",
            EDJE_PICK_BIN, TESTS_BUILD_DIR "/data/test_vector_states.edj",
            groups[0], groups[1], groups[2], out);
   ck_assert_int_eq(system(cmd), 0);

   ef = eet_open(out, EET_FILE_MODE_READ);
   ck_assert_ptr_nonnull(ef);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(groups); i++)
     {
        Edje_Vg_Tree *t = _edje_vg_tree_read(ef, i, EINA_FALSE);

        ck_assert_ptr_nonnull(t);
        _edje_vg_tree_free_fields(t, EINA_FALSE);
        free(t);
     }
   data = eet_read(ef, "edje/vector_trees/3", &size);
   ck_assert_ptr_null(data);
   eet_close(ef);

   ee = ecore_evas_buffer_new(VG_RENDER_W, VG_RENDER_H);
   ck_assert_ptr_nonnull(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(groups); i++)
     {
        obj = edje_object_add(ecore_evas_get(ee));
        ck_assert_msg(edje_object_file_set(obj, out, groups[i]), "%s", groups[i]);
        evas_object_resize(obj, VG_RENDER_W, VG_RENDER_H);
        evas_object_show(obj);
        edje_object_calc_force(obj);
        ecore_evas_manual_render(ee);
        if (i == 0)
          _vg_assert_color(_vg_node(obj, "body"), 0, 200, 0, 255);
        else if (i == 1)
          {
             _vg_assert_color(_vg_node(obj, "body"), 80, 140, 255, 255);
             _vg_assert_stroke_color(_vg_node(obj, "body"), 30, 30, 30, 255);
          }
        else
          {
             edje_object_signal_emit(obj, "test,hover", "test");
             edje_object_message_signal_process(obj);
             edje_object_calc_force(obj);
             ck_assert(EINA_DBL_EQ(efl_gfx_shape_stroke_width_get(_vg_node(obj, "body")), 4));
             _vg_assert_color(_vg_node(obj, "body"), 200, 200, 0, 255);
          }
        evas_object_del(obj);
     }
   ecore_evas_free(ee);

   unlink(out);
   rmdir(dir);
}
EFL_END_TEST

void
edje_test_vector_states(TCase *tc)
{
   tcase_add_test(tc, edje_vg_round_trip_tree_ids);
   tcase_add_test(tc, edje_vg_round_trip_defaults);
   tcase_add_test(tc, edje_vg_render_box_a);
   tcase_add_test(tc, edje_vg_render_box_b);
   tcase_add_test(tc, edje_vg_render_box_c);
   tcase_add_test(tc, edje_vg_render_box_a_hover);
   tcase_add_test(tc, edje_vg_render_box_a_transition);
   tcase_add_test(tc, edje_vg_class_member_registered);
   tcase_add_test(tc, edje_vg_runtime_class_retint);
   tcase_add_test(tc, edje_vg_override_class_clear);
   tcase_add_test(tc, edje_vg_render_box_classed_fill);
   tcase_add_test(tc, edje_vg_diag_vec001_node_name_dup);
   tcase_add_test(tc, edje_vg_diag_vec003_invalid_path);
   tcase_add_test(tc, edje_vg_path_exponent_and_arc);
   tcase_add_test(tc, edje_vg_diag_vec011_undeclared_class);
   tcase_add_test(tc, edje_vg_diag_vec012_missing_fill);
   tcase_add_test(tc, edje_vg_diag_vec014_transform_conflict);
   tcase_add_test(tc, edje_vg_diag_vec014_inherit_allowed);
   tcase_add_test(tc, edje_vg_diag_vec014_next_tree);
   tcase_add_test(tc, edje_vg_diag_vec007_lottie_info);
   tcase_add_test(tc, edje_vg_diag_vec009_type_mismatch);
   tcase_add_test(tc, edje_vg_diag_vec009_no_false_positive);
   tcase_add_test(tc, edje_vg_diag_vec004_topology_mismatch);
   tcase_add_test(tc, edje_vg_diag_vec004_no_false_positive);
   tcase_add_test(tc, edje_vg_diag_vec004_werror_escalation);
   tcase_add_test(tc, edje_vg_source_gen_round_trip);
   tcase_add_test(tc, edje_vg_full_source_recompiles);
   tcase_add_test(tc, edje_vg_legacy_file_without_tree_ref);
   tcase_add_test(tc, edje_vg_tree_hidden_from_old_loader);
   tcase_add_test(tc, edje_vg_named_gradient_released_with_tree);
   tcase_add_test(tc, edje_vg_path_override_freed_with_collection);
   tcase_add_test(tc, edje_vg_override_leaves_base_tree);
   tcase_add_test(tc, edje_vg_transition_transform_viewbox);
   tcase_add_test(tc, edje_vg_pick_copies_trees);
   tcase_add_test(tc, edje_vg_inherit_then_use_binds_own_tree);
   tcase_add_test(tc, edje_vg_class_change_at_transition_start);
   tcase_add_test(tc, edje_vg_static_recalc_keeps_tree);
   tcase_add_test(tc, edje_vg_transition_name_aligned);
   tcase_add_test(tc, edje_vg_transition_keeps_tree);
   tcase_add_test(tc, edje_vg_class_change_in_place);
   tcase_add_test(tc, edje_vg_class_change_ignored_without_class);
   tcase_add_test(tc, edje_vg_class_del_restores_color);
   tcase_add_test(tc, edje_vg_nested_containers);
   tcase_add_test(tc, edje_vg_stored_forms);
   tcase_add_test(tc, edje_vg_nested_containers_decc_round_trip);
   tcase_add_test(tc, edje_vg_pixels_viewbox_fills_part);
   tcase_add_test(tc, edje_vg_pixels_nested_containers);
   tcase_add_test(tc, edje_vg_pixels_follow_transition);
   tcase_add_test(tc, edje_vg_pixels_follow_color_class);
}
