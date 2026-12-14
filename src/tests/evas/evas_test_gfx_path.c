#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>

#include <Evas.h>
#include <Efl_Canvas.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

/* The path property carries its commands and its points as two Eina_Slice, so
 * the length is part of the value and a points array too short for its
 * commands can be refused. These tests are about that boundary.
 */

static void
_shape_del(Eo *shape)
{
   Eo *vg = shape;

   while (vg && !efl_isa(vg, EFL_CANVAS_VG_OBJECT_CLASS))
     vg = efl_parent_get(vg);
   efl_del(vg);
}

static Eo *
_shape_add(Eo *evas)
{
   Eo *vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, evas);
   return efl_add(EFL_CANVAS_VG_SHAPE_CLASS, vg);
}

EFL_START_TEST(evas_gfx_path_round_trips_through_slices)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *shape = _shape_add(evas);
   /* A triangle: three commands, six coordinates. */
   Efl_Gfx_Path_Command_Type cmds[] = { EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO,
                                        EFL_GFX_PATH_COMMAND_TYPE_LINE_TO,
                                        EFL_GFX_PATH_COMMAND_TYPE_LINE_TO };
   double pts[] = { 0, 0, 10, 0, 5, 8 };
   Eina_Slice got_cmds = { 0 }, got_pts = { 0 };

   efl_gfx_path_set(shape,
                    (Eina_Slice){ .len = sizeof(cmds), .mem = cmds },
                    (Eina_Slice){ .len = sizeof(pts), .mem = pts });

   efl_gfx_path_get(shape, &got_cmds, &got_pts);

   /* What comes back is what went in -- in particular the END terminator the
    * object keeps for itself is not handed back as if the caller had sent it. */
   ck_assert_int_eq(got_cmds.len, sizeof(cmds));
   ck_assert_int_eq(got_pts.len, sizeof(pts));
   ck_assert(!memcmp(got_cmds.mem, cmds, sizeof(cmds)));
   ck_assert(!memcmp(got_pts.mem, pts, sizeof(pts)));

   _shape_del(shape);
   evas_free(evas);
}
EFL_END_TEST

EFL_START_TEST(evas_gfx_path_accepts_its_own_path_get)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *shape = _shape_add(evas);
   Eina_Slice cmds = { 0 }, pts = { 0 }, got_cmds = { 0 }, got_pts = { 0 };
   void *cmds_copy, *pts_copy;
   int i;

   /* Enough segments that setting the path again has to grow its arrays. */
   efl_gfx_path_append_move_to(shape, 0, 0);
   for (i = 1; i < 50; i++)
     efl_gfx_path_append_line_to(shape, i, i * 2);

   efl_gfx_path_get(shape, &cmds, &pts);
   cmds_copy = malloc(cmds.len);
   pts_copy = malloc(pts.len);
   ck_assert(cmds_copy && pts_copy);
   memcpy(cmds_copy, cmds.mem, cmds.len);
   memcpy(pts_copy, pts.mem, pts.len);

   /* What path_get hands back is the object's own memory: setting it back
    * reads from what the setter is about to replace. */
   efl_gfx_path_set(shape, cmds, pts);

   efl_gfx_path_get(shape, &got_cmds, &got_pts);
   ck_assert_int_eq(got_cmds.len, cmds.len);
   ck_assert_int_eq(got_pts.len, pts.len);
   ck_assert(!memcmp(got_cmds.mem, cmds_copy, got_cmds.len));
   ck_assert(!memcmp(got_pts.mem, pts_copy, got_pts.len));

   free(cmds_copy);
   free(pts_copy);
   _shape_del(shape);
   evas_free(evas);
}
EFL_END_TEST

EFL_START_TEST(evas_gfx_path_refuses_too_few_points)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *shape = _shape_add(evas);
   Efl_Gfx_Path_Command_Type valid_cmds[] = { EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO,
                                              EFL_GFX_PATH_COMMAND_TYPE_LINE_TO };
   double valid_pts[] = { 1, 2, 3, 4 };
   Efl_Gfx_Path_Command_Type cmds[] = { EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO,
                                        EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO };
   /* move_to wants 2 and cubic_to wants 6, so this is four short. */
   double pts[] = { 0, 0, 1, 1 };
   Eina_Slice got_cmds = { 0 }, got_pts = { 0 };

   efl_gfx_path_set(shape,
                    (Eina_Slice){ .len = sizeof(valid_cmds), .mem = valid_cmds },
                    (Eina_Slice){ .len = sizeof(valid_pts), .mem = valid_pts });

   efl_gfx_path_set(shape,
                    (Eina_Slice){ .len = sizeof(cmds), .mem = cmds },
                    (Eina_Slice){ .len = sizeof(pts), .mem = pts });

   /* Refused, and the object is left as it was rather than half-written. */
   efl_gfx_path_get(shape, &got_cmds, &got_pts);
   ck_assert_int_eq(got_cmds.len, sizeof(valid_cmds));
   ck_assert_int_eq(got_pts.len, sizeof(valid_pts));
   ck_assert(!memcmp(got_cmds.mem, valid_cmds, sizeof(valid_cmds)));
   ck_assert(!memcmp(got_pts.mem, valid_pts, sizeof(valid_pts)));

   _shape_del(shape);
   evas_free(evas);
}
EFL_END_TEST

EFL_START_TEST(evas_gfx_path_empty_slice_clears)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *shape = _shape_add(evas);
   Efl_Gfx_Path_Command_Type cmds[] = { EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO };
   double pts[] = { 3, 4 };
   Eina_Slice got = { 0 };

   efl_gfx_path_set(shape,
                    (Eina_Slice){ .len = sizeof(cmds), .mem = cmds },
                    (Eina_Slice){ .len = sizeof(pts), .mem = pts });
   efl_gfx_path_get(shape, &got, NULL);
   ck_assert_int_eq(got.len, sizeof(cmds));

   efl_gfx_path_set(shape, (Eina_Slice){ 0 }, (Eina_Slice){ 0 });
   efl_gfx_path_get(shape, &got, NULL);
   ck_assert_int_eq(got.len, 0);

   _shape_del(shape);
   evas_free(evas);
}
EFL_END_TEST

/* Pairing the two slices up needs to know how many coordinates each command
 * consumes. */
EFL_START_TEST(evas_gfx_path_command_length_is_public)
{
   ck_assert_int_eq(efl_gfx_path_command_length(EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO), 2);
   ck_assert_int_eq(efl_gfx_path_command_length(EFL_GFX_PATH_COMMAND_TYPE_LINE_TO), 2);
   ck_assert_int_eq(efl_gfx_path_command_length(EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO), 6);
   ck_assert_int_eq(efl_gfx_path_command_length(EFL_GFX_PATH_COMMAND_TYPE_CLOSE), 0);
   ck_assert_int_eq(efl_gfx_path_command_length(EFL_GFX_PATH_COMMAND_TYPE_END), 0);
}
EFL_END_TEST

/* The length property counts what path_get hands back: the commands without
 * the terminator the object keeps for itself, and the coordinates. */
EFL_START_TEST(evas_gfx_path_length_matches_path_get)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *shape = _shape_add(evas);
   Efl_Gfx_Path_Command_Type cmds[] = { EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO,
                                        EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO,
                                        EFL_GFX_PATH_COMMAND_TYPE_CLOSE };
   double pts[] = { 0, 0, 1, 1, 2, 2, 3, 3 };
   Eina_Slice got_cmds = { 0 }, got_pts = { 0 };
   unsigned int ncmds = 99, npts = 99;

   efl_gfx_path_length_get(shape, &ncmds, &npts);
   ck_assert_uint_eq(ncmds, 0);
   ck_assert_uint_eq(npts, 0);

   efl_gfx_path_set(shape,
                    (Eina_Slice){ .len = sizeof(cmds), .mem = cmds },
                    (Eina_Slice){ .len = sizeof(pts), .mem = pts });
   efl_gfx_path_get(shape, &got_cmds, &got_pts);
   efl_gfx_path_length_get(shape, &ncmds, &npts);
   ck_assert_uint_eq(ncmds, got_cmds.len / sizeof(Efl_Gfx_Path_Command_Type));
   ck_assert_uint_eq(npts, got_pts.len / sizeof(double));
   ck_assert_uint_eq(ncmds, 3);
   ck_assert_uint_eq(npts, 8);

   efl_gfx_path_reset(shape);
   efl_gfx_path_append_move_to(shape, 1, 2);
   efl_gfx_path_append_line_to(shape, 3, 4);
   efl_gfx_path_get(shape, &got_cmds, &got_pts);
   efl_gfx_path_length_get(shape, &ncmds, &npts);
   ck_assert_uint_eq(ncmds, got_cmds.len / sizeof(Efl_Gfx_Path_Command_Type));
   ck_assert_uint_eq(npts, got_pts.len / sizeof(double));

   _shape_del(shape);
   evas_free(evas);
}
EFL_END_TEST

/* The frozen legacy API keeps its convention: a command array terminated by
 * END, and a command count that includes the terminator. */
EFL_START_TEST(evas_gfx_path_legacy_keeps_terminated_array)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *shape = _shape_add(evas);
   const Evas_Vg_Path_Command ops[] = { EVAS_VG_PATH_COMMAND_MOVE_TO,
                                        EVAS_VG_PATH_COMMAND_LINE_TO,
                                        EVAS_VG_PATH_COMMAND_END };
   const double pts[] = { 1, 2, 3, 4 };
   const Evas_Vg_Path_Command *got_ops = NULL;
   const double *got_pts = NULL;
   unsigned int ncmds = 0, npts = 0;

   evas_vg_shape_path_set(shape, ops, pts);

   evas_vg_shape_path_length_get(shape, &ncmds, &npts);
   ck_assert_uint_eq(ncmds, 3);
   ck_assert_uint_eq(npts, 4);

   evas_vg_shape_path_get(shape, &got_ops, &got_pts);
   ck_assert(!memcmp(got_ops, ops, sizeof(ops)));
   ck_assert(!memcmp(got_pts, pts, sizeof(pts)));

   efl_gfx_path_length_get(shape, &ncmds, &npts);
   ck_assert_uint_eq(ncmds, 2);
   ck_assert_uint_eq(npts, 4);

   evas_vg_shape_path_set(shape, NULL, NULL);
   evas_vg_shape_path_length_get(shape, &ncmds, &npts);
   ck_assert_uint_eq(ncmds, 0);
   ck_assert_uint_eq(npts, 0);

   _shape_del(shape);
   evas_free(evas);
}
EFL_END_TEST

/* The append_* helpers and the slice property describe the same path. */
EFL_START_TEST(evas_gfx_path_append_matches_slice_set)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *built = _shape_add(evas);
   Eo *assigned = _shape_add(evas);
   Efl_Gfx_Path_Command_Type cmds[] = { EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO,
                                        EFL_GFX_PATH_COMMAND_TYPE_LINE_TO };
   double pts[] = { 1, 2, 3, 4 };
   Eina_Slice a_cmds = { 0 }, a_pts = { 0 }, b_cmds = { 0 }, b_pts = { 0 };

   efl_gfx_path_append_move_to(built, 1, 2);
   efl_gfx_path_append_line_to(built, 3, 4);

   efl_gfx_path_set(assigned,
                    (Eina_Slice){ .len = sizeof(cmds), .mem = cmds },
                    (Eina_Slice){ .len = sizeof(pts), .mem = pts });

   efl_gfx_path_get(built, &a_cmds, &a_pts);
   efl_gfx_path_get(assigned, &b_cmds, &b_pts);

   ck_assert_int_eq(a_cmds.len, b_cmds.len);
   ck_assert_int_eq(a_pts.len, b_pts.len);
   ck_assert(!memcmp(a_cmds.mem, b_cmds.mem, a_cmds.len));
   ck_assert(!memcmp(a_pts.mem, b_pts.mem, a_pts.len));

   _shape_del(built);
   _shape_del(assigned);
   evas_free(evas);
}
EFL_END_TEST

/* Shape's dash and Gradient's stops are one slice each, like the path, so a
 * count cannot disagree with its array.
 */
EFL_START_TEST(evas_gfx_shape_dash_round_trips)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *shape = _shape_add(evas);
   Efl_Gfx_Dash dash[] = { { 4.0, 2.0 }, { 1.0, 3.0 } };
   Eina_Slice got;

   /* No dash to start with: a solid stroke, reported as an empty slice
      rather than a null pointer the caller has to test for. */
   got = efl_gfx_shape_stroke_dash_get(shape);
   ck_assert_int_eq(got.len, 0);

   efl_gfx_shape_stroke_dash_set(shape,
                                 (Eina_Slice){ .len = sizeof(dash), .mem = dash });
   got = efl_gfx_shape_stroke_dash_get(shape);
   ck_assert_int_eq(got.len, sizeof(dash));
   ck_assert(memcmp(got.mem, dash, sizeof(dash)) == 0);

   /* An empty slice goes back to solid. */
   efl_gfx_shape_stroke_dash_set(shape, (Eina_Slice){ 0 });
   got = efl_gfx_shape_stroke_dash_get(shape);
   ck_assert_int_eq(got.len, 0);

   _shape_del(shape);
   evas_free(evas);
}
EFL_END_TEST

EFL_START_TEST(evas_gfx_gradient_stops_round_trip)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Eo *vg = efl_add(EFL_CANVAS_VG_OBJECT_CLASS, evas);
   Eo *grad = efl_add(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, vg);
   Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, 255, 0, 0, 255 },
      { 1.0, 0, 0, 255, 255 },
   };
   Eina_Slice got;

   efl_gfx_gradient_stop_set(grad,
                             (Eina_Slice){ .len = sizeof(stops), .mem = stops });
   got = efl_gfx_gradient_stop_get(grad);

   ck_assert_int_eq(got.len, sizeof(stops));
   ck_assert(memcmp(got.mem, stops, sizeof(stops)) == 0);

   efl_del(vg);
   evas_free(evas);
}
EFL_END_TEST

void evas_test_gfx_path(TCase *tc)
{
   tcase_add_test(tc, evas_gfx_path_round_trips_through_slices);
   tcase_add_test(tc, evas_gfx_path_accepts_its_own_path_get);
   tcase_add_test(tc, evas_gfx_path_refuses_too_few_points);
   tcase_add_test(tc, evas_gfx_path_empty_slice_clears);
   tcase_add_test(tc, evas_gfx_path_command_length_is_public);
   tcase_add_test(tc, evas_gfx_path_length_matches_path_get);
   tcase_add_test(tc, evas_gfx_path_legacy_keeps_terminated_array);
   tcase_add_test(tc, evas_gfx_path_append_matches_slice_set);
   tcase_add_test(tc, evas_gfx_shape_dash_round_trips);
   tcase_add_test(tc, evas_gfx_gradient_stops_round_trip);
}
