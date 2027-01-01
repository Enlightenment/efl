#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <unistd.h>
#include <stdio.h>

#define EFL_GFX_FILTER_BETA
#define EFL_CANVAS_LAYOUT_BETA

#include <Ecore.h>

#include "edje_suite.h"

#define EVAS_DATA_DIR TESTS_SRC_DIR "/../../lib/evas"


EFL_START_TEST(edje_test_swallows)
{
   Evas *evas = _setup_evas();
   Evas_Object *ly, *o1, *o2;

   ly = efl_add(EFL_CANVAS_LAYOUT_CLASS, evas);
   fail_unless(edje_object_file_set(ly, test_layout_get("test_swallows.edj"), "test_group"));

   fail_unless(edje_object_part_exists(ly, "swallow"));


   o1 = efl_add(EFL_CANVAS_LAYOUT_CLASS, ly);
   fail_if(!edje_object_part_swallow(ly, "swallow", o1));
   ck_assert_ptr_eq(efl_parent_get(o1), ly);

   edje_object_part_unswallow(ly, o1);
   ck_assert_ptr_eq(efl_parent_get(o1), evas_object_evas_get(o1));

   fail_if(!edje_object_part_swallow(ly, "swallow", o1));
   ck_assert_ptr_eq(efl_parent_get(o1), ly);

   o2 = efl_add(EFL_CANVAS_LAYOUT_CLASS, ly);
   fail_if(!edje_object_part_swallow(ly, "swallow", o2));
   ck_assert_ptr_eq(efl_parent_get(o2), ly);
   /* o1 is deleted at this point. */
   ck_assert_ptr_eq(efl_parent_get(o1), evas_object_evas_get(o1));

}
EFL_END_TEST

/* A swallow given by a part alias survives the file being set again. */
EFL_START_TEST(edje_test_swallows_alias_survives_file_reload)
{
   Evas *evas = _setup_evas();
   Evas_Object *ly, *child;
   Eina_Rect g;

   ly = efl_add(EFL_CANVAS_LAYOUT_CLASS, evas);
   fail_unless(edje_object_file_set(ly, test_layout_get("test_swallows.edj"),
                                     "test_alias_group"));
   efl_gfx_entity_geometry_set(ly, EINA_RECT(10, 20, 100, 80));
   child = efl_add(EFL_CANVAS_LAYOUT_CLASS, ly);
   fail_if(!edje_object_part_swallow(ly, "aliased", child));

   fail_unless(edje_object_file_set(ly, test_layout_get("test_swallows.edj"),
                                     "test_alias_group_again"));
   evas_smart_objects_calculate(evas);

   ck_assert_ptr_eq(edje_object_part_swallow_get(ly, "real"), child);
   ck_assert_ptr_eq(edje_object_part_swallow_get(ly, "aliased"), child);
   fail_unless(evas_object_visible_get(child));
   g = efl_gfx_entity_geometry_get(child);
   ck_assert_int_eq(g.w, 100);
   ck_assert_int_eq(g.h, 80);
}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_lifetime)
{
   Evas *evas = _setup_evas();
   Evas_Object *ly, *o1;

   ly = edje_object_add(evas);
   fail_unless(edje_object_file_set(ly, test_layout_get("test_swallows.edj"), "test_group"));

   fail_unless(edje_object_part_exists(ly, "swallow"));

   o1 = edje_object_add(evas);
   fail_if(!edje_object_part_swallow(ly, "swallow", o1));

   evas_object_del(ly);
   fail_if(!efl_parent_get(o1));

}
EFL_END_TEST

static void
edje_test_swallows_invalidate_del(void *data, Evas *e EINA_UNUSED, Evas_Object *obj, void *event_info EINA_UNUSED)
{
   ck_assert(data == edje_object_part_swallow_get(obj, "swallow"));
}

EFL_START_TEST(edje_test_swallows_invalidate)
{
   Evas *evas = _setup_evas();
   Evas_Object *ly, *o1;

   ly = edje_object_add(evas);
   fail_unless(edje_object_file_set(ly, test_layout_get("test_swallows.edj"), "test_group"));

   fail_unless(edje_object_part_exists(ly, "swallow"));

   o1 = edje_object_add(evas);
   fail_if(!edje_object_part_swallow(ly, "swallow", o1));

   evas_object_event_callback_add(ly, EVAS_CALLBACK_DEL, edje_test_swallows_invalidate_del, o1);

   evas_object_del(ly);
   fail_if(!efl_parent_get(o1));

}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_eoapi)
{
   Evas *evas = _setup_evas();
   Evas_Object *ly, *o1, *o2;

   ly = efl_add(EFL_CANVAS_LAYOUT_CLASS, evas);
   fail_unless(edje_object_file_set(ly, test_layout_get("test_swallows.edj"), "test_group"));

   fail_unless(edje_object_part_exists(ly, "swallow"));


   o1 = efl_add(EFL_CANVAS_LAYOUT_CLASS, ly);
   fail_if(!efl_content_set(efl_part(ly, "swallow"), o1));
   ck_assert_ptr_eq(efl_parent_get(o1), ly);

   efl_canvas_layout_content_remove(ly, o1);
   ck_assert_ptr_eq(efl_parent_get(o1), evas_object_evas_get(o1));

   fail_if(!efl_content_set(efl_part(ly, "swallow"), o1));
   ck_assert_ptr_eq(efl_parent_get(o1), ly);

   o2 = efl_add(EFL_CANVAS_LAYOUT_CLASS, ly);
   fail_if(!efl_content_set(efl_part(ly, "swallow"), o2));
   ck_assert_ptr_eq(efl_parent_get(o2), ly);
   /* o1 is deleted at this point. */
   ck_assert_ptr_eq(efl_parent_get(o1), evas_object_evas_get(o1));

}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_container_api)
{
   Evas *evas = _setup_evas();
   Evas_Object *ly, *o1;

   ly = efl_add(EFL_CANVAS_LAYOUT_CLASS, evas);
   fail_unless(edje_object_file_set(ly, test_layout_get("test_swallows.edj"), "test_group"));

   fail_unless(edje_object_part_exists(ly, "swallow"));

   o1 = efl_add(EFL_CANVAS_LAYOUT_CLASS, ly);
   fail_if(!efl_content_set(efl_part(ly, "swallow"), o1));

   ck_assert_int_eq(efl_content_count(ly), 1);

   {
      Eina_Array *arr = eina_array_new(1);
      Eina_Iterator *iter = efl_content_iterate(ly);
      Eo *content;

      EINA_ITERATOR_FOREACH(iter, content)
        {
           eina_array_push(arr, content);
        }

      ck_assert_int_eq(eina_array_count(arr), 1);
      ck_assert_ptr_eq(eina_array_data_get(arr, 0), o1);
      eina_array_free(arr);
   }

}
EFL_END_TEST

typedef void (*Reentry_Cb)(Evas_Object *ly);

typedef struct _Reentry
{
   Evas_Object *ly;
   Reentry_Cb func;
   int calls;
} Reentry;

static void
_reentry_child_free_cb(void *data, Evas *e EINA_UNUSED, Evas_Object *obj EINA_UNUSED,
                       void *event_info EINA_UNUSED)
{
   Reentry *reentry = data;

   reentry->calls++;
   reentry->func(reentry->ly);
}

/* The child of the GROUP part "b" is deleted by its parent, after the part "r"
 * that comes before it and before the part "c" that follows. */
static void
_reentry_setup(Reentry *reentry, Evas *evas, Reentry_Cb func)
{
   Evas_Object *child;

   reentry->ly = edje_object_add(evas);
   reentry->func = func;
   reentry->calls = 0;
   fail_unless(edje_object_file_set(reentry->ly, test_layout_get("test_reentry.edj"),
                                    "parent"));
   fail_if(!edje_object_part_object_get(reentry->ly, "r"));
   child = edje_object_part_swallow_get(reentry->ly, "b");
   fail_if(!child);
   evas_object_event_callback_add(child, EVAS_CALLBACK_FREE,
                                  _reentry_child_free_cb, reentry);
   evas_object_show(reentry->ly);
}

static void
_reentry_calc(Evas_Object *ly)
{
   int x, y, w, h;

   edje_object_calc_force(ly);
   evas_object_move(ly, 10, 10);
   fail_if(edje_object_part_geometry_get(ly, "r", &x, &y, &w, &h));
}

/* Lets what is pending run: a queued signal, a program that is due. */
static void
_reentry_iterate(void)
{
   int i;

   for (i = 0; i < 3; i++)
     {
        usleep(20000);
        ecore_main_loop_iterate();
     }
}

static void
_reentry_signal(Evas_Object *ly)
{
   edje_object_signal_emit(ly, "now", "test");
   _reentry_iterate();
}

static void
_reentry_main_loop(Evas_Object *ly EINA_UNUSED)
{
   _reentry_iterate();
}

static void
_reentry_file_set(Evas_Object *ly)
{
   fail_if(edje_object_file_set(ly, test_layout_get("test_reentry.edj"), "other"));
}

static Eina_File *_reentry_file;

static void
_reentry_other_file_set(Evas_Object *ly)
{
   eina_file_close(_reentry_file);
   fail_if(edje_object_file_set(ly, test_layout_get("test_layout.edj"), "test_group"));
}

static void
_reentry_del(Evas_Object *ly)
{
   evas_object_del(ly);
}

static void
_reentry_other_group_set(Reentry *reentry)
{
   fail_unless(edje_object_file_set(reentry->ly, test_layout_get("test_reentry.edj"),
                                    "child"));
   ck_assert_int_eq(reentry->calls, 1);
   edje_object_calc_force(reentry->ly);
   fail_unless(edje_object_part_exists(reentry->ly, "r"));
}

EFL_START_TEST(edje_test_swallows_calc_while_object_deleted)
{
   Evas *evas = _setup_evas();
   Reentry reentry;

   _reentry_setup(&reentry, evas, _reentry_calc);
   evas_object_del(reentry.ly);
   ck_assert_int_eq(reentry.calls, 1);
}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_calc_while_file_set)
{
   Evas *evas = _setup_evas();
   Reentry reentry;

   _reentry_setup(&reentry, evas, _reentry_calc);
   _reentry_other_group_set(&reentry);
}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_signal_while_file_set)
{
   Evas *evas = _setup_evas();
   Reentry reentry;

   _reentry_setup(&reentry, evas, _reentry_signal);
   _reentry_other_group_set(&reentry);
}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_delayed_program_while_file_set)
{
   Evas *evas = _setup_evas();
   Reentry reentry;

   _reentry_setup(&reentry, evas, _reentry_main_loop);
   edje_object_signal_emit(reentry.ly, "later", "test");
   edje_object_message_signal_process(reentry.ly);
   _reentry_other_group_set(&reentry);
}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_file_set_while_file_set)
{
   Evas *evas = _setup_evas();
   Reentry reentry;
   const char *group;

   _reentry_setup(&reentry, evas, _reentry_file_set);
   _reentry_other_group_set(&reentry);
   edje_object_file_get(reentry.ly, NULL, &group);
   ck_assert_str_eq(group, "child");
   fail_unless(efl_file_loaded_get(reentry.ly));
   fail_if(edje_object_part_exists(reentry.ly, "o"));
   fail_if(edje_object_part_exists(reentry.ly, "c"));
}
EFL_END_TEST

/* The refused call replaces the file of the object, which was the last to hold
 * the one being loaded. */
EFL_START_TEST(edje_test_swallows_other_file_set_while_mmap_set)
{
   Evas *evas = _setup_evas();
   Reentry reentry;
   Eina_File *f;
   const char *file, *group;
   void *map;

   f = eina_file_open(test_layout_get("test_swallows.edj"), EINA_FALSE);
   fail_if(!f);
   map = eina_file_map_all(f, EINA_FILE_SEQUENTIAL);
   fail_if(!map);
   _reentry_file = eina_file_virtualize("swallows", map, eina_file_size_get(f), EINA_TRUE);
   fail_if(!_reentry_file);
   eina_file_map_free(f, map);
   eina_file_close(f);

   _reentry_setup(&reentry, evas, _reentry_other_file_set);
   fail_unless(edje_object_mmap_set(reentry.ly, _reentry_file, "test_group"));
   ck_assert_int_eq(reentry.calls, 1);
   fail_unless(edje_object_part_exists(reentry.ly, "swallow"));
   edje_object_file_get(reentry.ly, &file, &group);
   ck_assert_str_eq(file, "swallows");
   ck_assert_str_eq(group, "test_group");
   fail_unless(efl_file_loaded_get(reentry.ly));
}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_object_deleted_while_file_set)
{
   Evas *evas = _setup_evas();
   Reentry reentry;
   int file_cache, collection_cache;

   /* so that what is released is freed at once */
   file_cache = edje_file_cache_get();
   collection_cache = edje_collection_cache_get();
   edje_file_cache_set(0);
   edje_collection_cache_set(0);
   _reentry_setup(&reentry, evas, _reentry_del);
   fail_unless(edje_object_part_text_set(reentry.ly, "t", "text set by the application"));
   fail_if(edje_object_file_set(reentry.ly, test_layout_get("test_reentry.edj"),
                                "child"));
   ck_assert_int_eq(reentry.calls, 1);
   _reentry_iterate();
   edje_file_cache_set(file_cache);
   edje_collection_cache_set(collection_cache);
}
EFL_END_TEST

/* A group that does not load takes the swallow of the previous one away: the
 * object that was in it has no more say in what the part holds later. */
static void
_swallow_dropped_by_load_check(const char *group, Eina_Bool loads)
{
   Evas *evas = _setup_evas();
   Evas_Object *ly, *before, *after;
   const char *file = test_layout_get("test_failed_load.edj");

   ly = edje_object_add(evas);
   fail_unless(edje_object_file_set(ly, file, "parts"));
   before = evas_object_rectangle_add(evas);
   fail_unless(edje_object_part_swallow(ly, "swallow", before));
   fail_unless(edje_object_part_text_set(ly, "text", "set by the application"));

   ck_assert_int_eq(edje_object_file_set(ly, file, group), loads);

   fail_unless(edje_object_file_set(ly, file, "parts"));
   after = evas_object_rectangle_add(evas);
   fail_unless(edje_object_part_swallow(ly, "swallow", after));
   evas_object_del(before);
   ck_assert_ptr_eq(edje_object_part_swallow_get(ly, "swallow"), after);

   evas_object_del(ly);
   evas_object_del(after);
}

EFL_START_TEST(edje_test_swallows_dropped_by_missing_group)
{
   _swallow_dropped_by_load_check("no such group", EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_dropped_by_recursive_group)
{
   _swallow_dropped_by_load_check("recursive", EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(edje_test_swallows_dropped_by_lua_group)
{
   _swallow_dropped_by_load_check("lua", EINA_TRUE);
}
EFL_END_TEST

void edje_test_swallow(TCase *tc)
{
   tcase_add_test(tc, edje_test_swallows_file_set_while_file_set);
   tcase_add_test(tc, edje_test_swallows_other_file_set_while_mmap_set);
   tcase_add_test(tc, edje_test_swallows_object_deleted_while_file_set);
   tcase_add_test(tc, edje_test_swallows_calc_while_object_deleted);
   tcase_add_test(tc, edje_test_swallows_calc_while_file_set);
   tcase_add_test(tc, edje_test_swallows_signal_while_file_set);
   tcase_add_test(tc, edje_test_swallows_delayed_program_while_file_set);
   tcase_add_test(tc, edje_test_swallows);
   tcase_add_test(tc, edje_test_swallows_alias_survives_file_reload);
   tcase_add_test(tc, edje_test_swallows_lifetime);
   tcase_add_test(tc, edje_test_swallows_invalidate);
   tcase_add_test(tc, edje_test_swallows_eoapi);
   tcase_add_test(tc, edje_test_swallows_container_api);
   tcase_add_test(tc, edje_test_swallows_dropped_by_missing_group);
   tcase_add_test(tc, edje_test_swallows_dropped_by_recursive_group);
   tcase_add_test(tc, edje_test_swallows_dropped_by_lua_group);
}
