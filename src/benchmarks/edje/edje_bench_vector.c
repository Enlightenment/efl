/*
 * VECTOR part benchmark.
 *
 * The group holds two trees of 40 shapes, half of them filled by one of
 * 20 linear gradients, with fill, stroke and gradient stop colors bound
 * to color classes.  Between the trees every path, transform, stroke
 * width and gradient changes.  Measured: a recalc of a part in
 * a static state, a frame of a transition between the two trees, and a
 * color class change, each with and without a render of the canvas.
 * Also measured, with the file and collection caches disabled: opening
 * the file without loading any group, and loading the group in a new
 * object up to its first recalc.
 */
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h>
#include <stdio.h>

#include <Eina.h>
#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Edje.h>

#include "edje_bench.h"

#define CANVAS_W 400
#define CANVAS_H 400

/* Defined in ecore_evas.c and efl_loop.eo.h but not reachable from the
 * public headers; the transition benchmark drives the animator by hand. */
EAPI void ecore_evas_animator_tick(Ecore_Evas *ee, Eina_Rectangle *viewport,
                                   double loop_time);
EAPI void efl_loop_time_set(Eo *obj, double timepoint);

typedef struct _Edje_Bench_Vector Edje_Bench_Vector;
struct _Edje_Bench_Vector
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   double t0;
};

static Eina_Bool
_setup(Edje_Bench_Vector *bv)
{
   bv->ee = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   if (!bv->ee) return EINA_FALSE;
   ecore_evas_manual_render_set(bv->ee, EINA_TRUE);
   ecore_evas_show(bv->ee);

   bv->obj = edje_object_add(ecore_evas_get(bv->ee));
   if (!edje_object_file_set(bv->obj, BENCH_EDJ, "bench/vector"))
     {
        fprintf(stderr, "edje bench: can not load %s\n", BENCH_EDJ);
        ecore_evas_free(bv->ee);
        return EINA_FALSE;
     }
   evas_object_resize(bv->obj, CANVAS_W, CANVAS_H);
   evas_object_show(bv->obj);
   edje_object_calc_force(bv->obj);
   ecore_evas_manual_render(bv->ee);
   return EINA_TRUE;
}

static void
_teardown(Edje_Bench_Vector *bv)
{
   evas_object_del(bv->obj);
   ecore_evas_free(bv->ee);
}

/* Start a 1000 second transition whose start lies in the past, so that
 * frames can be ticked at increasing loop times that ecore accepts. */
static void
_transition_start(Edje_Bench_Vector *bv)
{
   bv->t0 = ecore_time_get() - 900.0;
   efl_loop_time_set(efl_main_loop_get(), bv->t0);
   edje_object_signal_emit(bv->obj, "bench,activate", "bench");
   edje_object_message_signal_process(bv->obj);
}

static void
_transition_end(Edje_Bench_Vector *bv EINA_UNUSED)
{
   efl_loop_time_set(efl_main_loop_get(), ecore_time_get());
}

static void
_bench_static_recalc(int request)
{
   Edje_Bench_Vector bv;
   int i;

   if (!_setup(&bv)) return;
   for (i = 0; i < request; i++)
     edje_object_calc_force(bv.obj);
   _teardown(&bv);
}

static void
_bench_static_render(int request)
{
   Edje_Bench_Vector bv;
   int i;

   if (!_setup(&bv)) return;
   for (i = 0; i < request; i++)
     {
        edje_object_calc_force(bv.obj);
        ecore_evas_manual_render(bv.ee);
     }
   _teardown(&bv);
}

static void
_bench_transition_recalc(int request)
{
   Edje_Bench_Vector bv;
   int i;

   if (!_setup(&bv)) return;
   _transition_start(&bv);
   for (i = 0; i < request; i++)
     {
        ecore_evas_animator_tick(bv.ee, NULL, bv.t0 + 1.0 + (i * 0.001));
        edje_object_calc_force(bv.obj);
     }
   _transition_end(&bv);
   _teardown(&bv);
}

static void
_bench_transition_render(int request)
{
   Edje_Bench_Vector bv;
   int i;

   if (!_setup(&bv)) return;
   _transition_start(&bv);
   for (i = 0; i < request; i++)
     {
        ecore_evas_animator_tick(bv.ee, NULL, bv.t0 + 1.0 + (i * 0.001));
        ecore_evas_manual_render(bv.ee);
     }
   _transition_end(&bv);
   _teardown(&bv);
}

static void
_bench_class_change(int request, Eina_Bool render)
{
   Edje_Bench_Vector bv;
   int i;

   if (!_setup(&bv)) return;
   for (i = 0; i < request; i++)
     {
        edje_object_color_class_set(bv.obj, "bench_outline",
                                    i & 255, 30, 30, 255,
                                    0, 0, 0, 0,
                                    0, 0, 0, 0);
        edje_object_calc_force(bv.obj);
        if (render) ecore_evas_manual_render(bv.ee);
     }
   _teardown(&bv);
}

static void
_bench_class_change_recalc(int request)
{
   _bench_class_change(request, EINA_FALSE);
}

static void
_bench_class_change_render(int request)
{
   _bench_class_change(request, EINA_TRUE);
}

static void
_bench_file_open(int request)
{
   Eina_List *groups;
   int file_cache, i;

   file_cache = edje_file_cache_get();
   edje_file_cache_set(0);
   for (i = 0; i < request; i++)
     {
        groups = edje_file_collection_list(BENCH_EDJ);
        edje_file_collection_list_free(groups);
     }
   edje_file_cache_set(file_cache);
}

static void
_bench_group_load(int request)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   int file_cache, collection_cache, i;

   ee = ecore_evas_buffer_new(CANVAS_W, CANVAS_H);
   if (!ee) return;
   file_cache = edje_file_cache_get();
   collection_cache = edje_collection_cache_get();
   edje_file_cache_set(0);
   edje_collection_cache_set(0);
   for (i = 0; i < request; i++)
     {
        obj = edje_object_add(ecore_evas_get(ee));
        edje_object_file_set(obj, BENCH_EDJ, "bench/vector");
        evas_object_resize(obj, CANVAS_W, CANVAS_H);
        edje_object_calc_force(obj);
        evas_object_del(obj);
     }
   edje_file_cache_set(file_cache);
   edje_collection_cache_set(collection_cache);
   ecore_evas_free(ee);
}

void
edje_bench_vector(Eina_Benchmark *bench)
{
   eina_benchmark_register(bench, "static-recalc",
                           EINA_BENCHMARK(_bench_static_recalc),
                           1000, 5000, 1000);
   eina_benchmark_register(bench, "static-render",
                           EINA_BENCHMARK(_bench_static_render),
                           50, 250, 50);
   eina_benchmark_register(bench, "transition-recalc",
                           EINA_BENCHMARK(_bench_transition_recalc),
                           1000, 5000, 1000);
   eina_benchmark_register(bench, "transition-render",
                           EINA_BENCHMARK(_bench_transition_render),
                           50, 250, 50);
   eina_benchmark_register(bench, "class-change-recalc",
                           EINA_BENCHMARK(_bench_class_change_recalc),
                           1000, 5000, 1000);
   eina_benchmark_register(bench, "class-change-render",
                           EINA_BENCHMARK(_bench_class_change_render),
                           50, 250, 50);
   eina_benchmark_register(bench, "file-open",
                           EINA_BENCHMARK(_bench_file_open),
                           100, 500, 100);
   eina_benchmark_register(bench, "group-load",
                           EINA_BENCHMARK(_bench_group_load),
                           100, 500, 100);
}
