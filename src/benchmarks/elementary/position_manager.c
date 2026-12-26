#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Elementary.h>
#include <Efl_Ui.h>

/* How long the list position manager takes to follow `m` rows that come, or
 * go, all over a list of `n` rows: the time the batch takes to be applied to
 * its size cache, and the time the sizes it has not been told take to be asked
 * for when the list is next needed. */

static unsigned int _count = 0;

static Efl_Ui_Position_Manager_Size_Batch_Result
_size_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Size_Call_Config conf,
         Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Size_Batch_Entity *sizes = memory.mem;
   Efl_Ui_Position_Manager_Size_Batch_Result result = { 0 };
   unsigned int i, limit = conf.range.end_id - conf.range.start_id;

   for (i = 0; (i < limit) && (conf.range.start_id + i < _count); i++)
     {
        sizes[i].size = EINA_SIZE2D(20, 20);
        sizes[i].element_depth = 0;
        sizes[i].depth_leader = EINA_FALSE;
     }
   result.filled_items = i;
   return result;
}

static Efl_Ui_Position_Manager_Object_Batch_Result
_object_cb(void *data EINA_UNUSED, Efl_Ui_Position_Manager_Request_Range range,
           Eina_Rw_Slice memory)
{
   Efl_Ui_Position_Manager_Object_Batch_Entity *entities = memory.mem;
   Efl_Ui_Position_Manager_Object_Batch_Result result = { 0 };
   unsigned int i, limit = range.end_id - range.start_id;

   for (i = 0; (i < limit) && (range.start_id + i < _count); i++)
     {
        entities[i].entity = NULL;
        entities[i].depth_leader = EINA_FALSE;
     }
   result.filled_items = i;
   return result;
}

#define ROUNDS 21

static int
_time_cmp(const void *a, const void *b)
{
   const double *x = a, *y = b;

   return (*x > *y) - (*x < *y);
}

static void
_bench_list_once(unsigned int n, const Eina_Slice *steps, unsigned int after,
                 double *apply, double *ask)
{
   Efl_Ui_Position_Manager_Entity *manager;
   double t0, t1, t2;

   _count = n;
   manager = efl_add(EFL_UI_POSITION_MANAGER_LIST_CLASS, efl_main_loop_get(),
                     efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_ui_position_manager_entity_data_access_set(manager, NULL, NULL, _object_cb, NULL,
                                                  NULL, _size_cb, NULL, _count);
   efl_ui_position_manager_entity_position_single_item(manager, 0);

   _count = after;
   t0 = ecore_time_get();
   efl_ui_position_manager_entity_items_changed(manager, *steps);
   t1 = ecore_time_get();
   efl_ui_position_manager_entity_position_single_item(manager, 0);
   t2 = ecore_time_get();

   *apply = (t1 - t0) * 1000.0;
   *ask = (t2 - t1) * 1000.0;
   efl_del(manager);
}

static void
_bench_list(unsigned int n, unsigned int m, Eina_Bool removal)
{
   Efl_Model_Children_Step *steps = calloc(m, sizeof (Efl_Model_Children_Step));
   Eina_Slice slice = { .len = m * sizeof (Efl_Model_Children_Step), .mem = steps };
   double apply[ROUNDS], ask[ROUNDS];
   unsigned int i, stride = n / m;

   for (i = 0; i < m; i++)
     {
        steps[i].index = removal ? (i * (stride - 1)) : ((i * stride) + i);
        steps[i].removed = removal ? 1 : 0;
        steps[i].added = removal ? 0 : 1;
     }

   for (i = 0; i < ROUNDS; i++)
     _bench_list_once(n, &slice, removal ? (n - m) : (n + m), apply + i, ask + i);
   qsort(apply, ROUNDS, sizeof (double), _time_cmp);
   qsort(ask, ROUNDS, sizeof (double), _time_cmp);

   printf("list position manager, %u rows %s %u: apply %.3f ms, ask %.3f ms (median of %d)\n",
          m, removal ? "removed from" : "inserted into", n,
          apply[ROUNDS / 2], ask[ROUNDS / 2], ROUNDS);

   free(steps);
}

EAPI_MAIN void
efl_main(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   static const unsigned int sizes[][2] = {
     { 1000, 100 }, { 10000, 1 }, { 100000, 1 }, { 10000, 10 }, { 10000, 100 }, { 10000, 1000 },
     { 100000, 5 }, { 100000, 8 }, { 100000, 9 }, { 100000, 56 }, { 100000, 57 }, { 100000, 1000 }
   };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(sizes); i++)
     {
        _bench_list(sizes[i][0], sizes[i][1], EINA_FALSE);
        _bench_list(sizes[i][0], sizes[i][1], EINA_TRUE);
     }
   efl_exit(0);
}
EFL_MAIN()
