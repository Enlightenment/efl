#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <Eina.h>
#include <Eet.h>
#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Ecore_File.h>
#include "edje_suite.h"
#define EDJE_EDIT_IS_UNSTABLE_AND_I_KNOW_ABOUT_IT
#include <Edje_Edit.h>

static Evas_Object *
_edit_obj_new(Ecore_Evas *ee, const char *group)
{
   Evas_Object *obj = edje_edit_object_add(ecore_evas_get(ee));

   if (!obj) return NULL;
   if (!edje_object_file_set(obj,
                             TESTS_BUILD_DIR "/data/test_vector_states.edj",
                             group))
     {
        evas_object_del(obj);
        return NULL;
     }
   return obj;
}

/* A temporary copy of the fixture, for the tests that save. */
static Eina_Tmpstr *
_fixture_copy(void)
{
   Eina_Tmpstr *dst = NULL;
   Eina_File *f;
   size_t size;
   int fd;

   f = eina_file_open(TESTS_BUILD_DIR "/data/test_vector_states.edj", EINA_FALSE);
   fail_if(!f);
   size = eina_file_size_get(f);
   fd = eina_file_mkstemp("edje_test_edit_vector_XXXXXX.edj", &dst);
   fail_if(fd < 0);
   fail_if(write(fd, eina_file_map_all(f, EINA_FILE_POPULATE), size) != (ssize_t)size);
   close(fd);
   eina_file_close(f);
   return dst;
}

static void
_count_errors_cb(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                 const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                 int line EINA_UNUSED, const char *fmt EINA_UNUSED,
                 void *data, va_list args EINA_UNUSED)
{
   int *errors = data;

   if (level <= EINA_LOG_LEVEL_ERR) (*errors)++;
}

EFL_START_TEST(edje_test_edit_vg_trees_list_get)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_List *lst;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = _edit_obj_new(ee, "ui/box_a");
   fail_if(!obj);

   lst = edje_edit_vector_trees_list_get(obj);
   ck_assert_int_ge((int)eina_list_count(lst), 3);
   edje_edit_string_list_free(lst);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vg_tree_exists)
{
   Ecore_Evas *ee;
   Evas_Object *obj;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = _edit_obj_new(ee, "ui/box_a");
   fail_if(!obj);

   ck_assert(edje_edit_vector_tree_exists(obj, "tile_a") == EINA_TRUE);
   ck_assert(edje_edit_vector_tree_exists(obj, "tile_b") == EINA_TRUE);
   ck_assert(edje_edit_vector_tree_exists(obj, "no_such_tree") == EINA_FALSE);
   ck_assert(edje_edit_vector_tree_exists(obj, NULL) == EINA_FALSE);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vg_tree_add)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_List *lst;
   unsigned int before;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = _edit_obj_new(ee, "ui/box_a");
   fail_if(!obj);

   lst = edje_edit_vector_trees_list_get(obj);
   before = eina_list_count(lst);
   edje_edit_string_list_free(lst);

   ck_assert(edje_edit_vector_tree_add(obj, "brand_new_tree") == EINA_TRUE);
   ck_assert(edje_edit_vector_tree_exists(obj, "brand_new_tree") == EINA_TRUE);

   lst = edje_edit_vector_trees_list_get(obj);
   ck_assert_int_eq((int)eina_list_count(lst), (int)(before + 1));
   edje_edit_string_list_free(lst);

   ck_assert(edje_edit_vector_tree_add(obj, "brand_new_tree") == EINA_FALSE);
   ck_assert(edje_edit_vector_tree_add(obj, "tile_a") == EINA_FALSE);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* A tree a description uses cannot be deleted. */
EFL_START_TEST(edje_test_edit_vg_tree_del)
{
   Ecore_Evas *ee;
   Evas_Object *obj;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = _edit_obj_new(ee, "ui/box_a");
   fail_if(!obj);

   ck_assert(edje_edit_vector_tree_del(obj, "tile_a") == EINA_FALSE);
   ck_assert(edje_edit_vector_tree_exists(obj, "tile_a") == EINA_TRUE);

   ck_assert(edje_edit_vector_tree_del(obj, "does_not_exist") == EINA_FALSE);

   ck_assert(edje_edit_vector_tree_add(obj, "tmp_tree") == EINA_TRUE);
   ck_assert(edje_edit_vector_tree_del(obj, "tmp_tree") == EINA_TRUE);
   ck_assert(edje_edit_vector_tree_exists(obj, "tmp_tree") == EINA_FALSE);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* Deleting a tree that is not the last one renumbers the trees after it:
 * a description bound to one of them keeps its tree. */
EFL_START_TEST(edje_test_edit_vg_tree_del_renumber)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_Tmpstr *edj;
   const char *bound;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   /* Deleting a tree writes the renumbered groups to the file. */
   edj = _fixture_copy();
   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, edj, "ui/box_a"));

   ck_assert(edje_edit_vector_tree_add(obj, "fixup_a") == EINA_TRUE);
   ck_assert(edje_edit_vector_tree_add(obj, "fixup_b") == EINA_TRUE);

   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0,
                                                "fixup_b") == EINA_TRUE);

   bound = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   fail_if(!bound);
   ck_assert_str_eq(bound, "fixup_b");
   edje_edit_string_free(bound);

   ck_assert(edje_edit_vector_tree_del(obj, "fixup_a") == EINA_TRUE);
   ck_assert(edje_edit_vector_tree_exists(obj, "fixup_a") == EINA_FALSE);
   ck_assert(edje_edit_vector_tree_exists(obj, "fixup_b") == EINA_TRUE);

   bound = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   fail_if(!bound);
   ck_assert_str_eq(bound, "fixup_b");
   edje_edit_string_free(bound);

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_part_vector_tree_use_get_set)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   const char *name;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = _edit_obj_new(ee, "ui/box_a");
   fail_if(!obj);

   name = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   fail_if(!name);
   ck_assert_str_eq(name, "tile_a");
   edje_edit_string_free(name);

   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0, "tile_b")
             == EINA_TRUE);
   name = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   fail_if(!name);
   ck_assert_str_eq(name, "tile_b");
   edje_edit_string_free(name);

   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0, NULL)
             == EINA_TRUE);
   name = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   ck_assert(name == NULL);

   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0, "ghost_tree")
             == EINA_FALSE);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* Binding a tree drops the vector image of the description, which an edje
 * that predates trees would show instead. */
EFL_START_TEST(edje_test_edit_part_vector_tree_use_drops_image)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   const char *name;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, TESTS_BUILD_DIR "/data/test_vector_legacy.edj",
                                    "ui/legacy"));
   name = edje_edit_state_vector_get(obj, "vg", "default", 0.0);
   ck_assert_ptr_nonnull(name);
   edje_edit_string_free(name);

   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0, "tile"));
   ck_assert_ptr_null(edje_edit_state_vector_get(obj, "vg", "default", 0.0));

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_part_vector_overrides_list_get)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_List *lst;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = _edit_obj_new(ee, "ui/box_a_hover");
   fail_if(!obj);

   lst = edje_edit_state_vector_overrides_list_get(obj, "vg", "hover", 0.0);
   ck_assert_int_eq((int)eina_list_count(lst), 1);
   ck_assert_str_eq(eina_list_data_get(lst), "body");
   edje_edit_string_list_free(lst);

   lst = edje_edit_state_vector_overrides_list_get(obj, "vg", "default", 0.0);
   ck_assert_int_eq((int)eina_list_count(lst), 0);
   edje_edit_string_list_free(lst);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_part_vector_override_add_del)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_List *lst;
   int before;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = _edit_obj_new(ee, "ui/box_a");
   fail_if(!obj);

   lst = edje_edit_state_vector_overrides_list_get(obj, "vg", "default", 0.0);
   before = (int)eina_list_count(lst);
   edje_edit_string_list_free(lst);

   ck_assert(edje_edit_state_vector_override_add(obj, "vg", "default", 0.0, "new_target")
             == EINA_TRUE);
   lst = edje_edit_state_vector_overrides_list_get(obj, "vg", "default", 0.0);
   ck_assert_int_eq((int)eina_list_count(lst), before + 1);
   edje_edit_string_list_free(lst);

   ck_assert(edje_edit_state_vector_override_add(obj, "vg", "default", 0.0, "new_target")
             == EINA_FALSE);

   ck_assert(edje_edit_state_vector_override_del(obj, "vg", "default", 0.0, "new_target")
             == EINA_TRUE);
   lst = edje_edit_state_vector_overrides_list_get(obj, "vg", "default", 0.0);
   ck_assert_int_eq((int)eina_list_count(lst), before);
   edje_edit_string_list_free(lst);

   ck_assert(edje_edit_state_vector_override_del(obj, "vg", "default", 0.0, "ghost")
             == EINA_FALSE);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vector_node_color_class_get_set)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   const char *cls;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   obj = _edit_obj_new(ee, "ui/box_a");
   fail_if(!obj);

   cls = edje_edit_vector_tree_node_color_class_get(obj, "tile_a", "body");
   ck_assert(cls == NULL);

   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "tile_a", "body", "my_class")
             == EINA_TRUE);
   cls = edje_edit_vector_tree_node_color_class_get(obj, "tile_a", "body");
   fail_if(!cls);
   ck_assert_str_eq(cls, "my_class");
   edje_edit_string_free(cls);

   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "tile_a", "body", NULL)
             == EINA_TRUE);
   cls = edje_edit_vector_tree_node_color_class_get(obj, "tile_a", "body");
   ck_assert(cls == NULL);

   /* The fill of tile_classed/body has a color class, its node has none. */
   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "tile_classed", "body", "extra_class")
             == EINA_TRUE);
   cls = edje_edit_vector_tree_node_color_class_get(obj, "tile_classed", "body");
   fail_if(!cls);
   ck_assert_str_eq(cls, "extra_class");
   edje_edit_string_free(cls);

   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "no_tree", "body", "x")
             == EINA_FALSE);
   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "tile_a", "no_node", "x")
             == EINA_FALSE);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* An added tree and a new binding survive a save and a reload. */
EFL_START_TEST(edje_test_edit_vg_round_trip)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_Tmpstr *edj;
   const char *bound;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   edj = _fixture_copy();

   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_if(!obj);
   fail_unless(edje_object_file_set(obj, edj, "ui/box_a"));

   ck_assert(edje_edit_vector_tree_add(obj, "rt_tree") == EINA_TRUE);
   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0, "tile_b")
             == EINA_TRUE);
   ck_assert(edje_edit_save(obj) == EINA_TRUE);
   evas_object_del(obj);

   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_if(!obj);
   fail_unless(edje_object_file_set(obj, edj, "ui/box_a"));

   ck_assert(edje_edit_vector_tree_exists(obj, "rt_tree") == EINA_TRUE);

   bound = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   fail_if(!bound);
   ck_assert_str_eq(bound, "tile_b");
   edje_edit_string_free(bound);

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* The strings of the trees and overrides read from the file belong to its
 * Eet dictionary: editing them must not release them. */
EFL_START_TEST(edje_test_edit_vg_loaded_strings)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_Tmpstr *edj;
   Eina_List *lst;
   int errors = 0;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   edj = _fixture_copy();
   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, edj, "ui/box_a_hover"));

   eina_log_print_cb_set(_count_errors_cb, &errors);
   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "tile_gradient", "body",
                                                   "replaced_class"));
   ck_assert(edje_edit_state_vector_override_del(obj, "vg", "hover", 0.0, "body"));
   ck_assert(edje_edit_vector_tree_del(obj, "tile_gradient"));
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);

   ck_assert(!edje_edit_vector_tree_exists(obj, "tile_gradient"));
   lst = edje_edit_state_vector_overrides_list_get(obj, "vg", "hover", 0.0);
   ck_assert_int_eq(eina_list_count(lst), 0);
   edje_edit_string_list_free(lst);

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* Deleting a tree renumbers the trees after it in every group, including
 * groups that are not open: saving only the current one must still leave a
 * consistent file. */
EFL_START_TEST(edje_test_edit_vg_tree_del_renumber_saved)
{
   Ecore_Evas *ee;
   Evas_Object *obj, *vg_part;
   Efl_Canvas_Vg_Node *root;
   Eina_Tmpstr *edj;

   ee = ecore_evas_buffer_new(100, 100);
   fail_if(!ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   edj = _fixture_copy();

   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, edj, "ui/box_a"));
   ck_assert(edje_edit_vector_tree_del(obj, "tile_gradient"));
   ck_assert(edje_edit_save(obj));
   evas_object_del(obj);
   edje_file_cache_flush();
   edje_collection_cache_flush();

   obj = edje_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, edj, "ui/box_c"));
   evas_object_resize(obj, 100, 100);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(ee);

   vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   fail_if(!vg_part);
   root = efl_canvas_vg_object_root_node_get(vg_part);
   ck_assert_msg(root != NULL, "ui/box_c lost its tree");
   ck_assert(efl_canvas_vg_container_child_get(root, "tiny") != NULL);

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* Saving writes every tree to its own key, those of the groups that are
 * not open included, and drops the keys of the deleted ones. */
EFL_START_TEST(edje_test_edit_vg_tree_keys_saved)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_Tmpstr *edj;
   Eet_File *ef;
   const char *cls;
   void *data;
   int size;

   ee = ecore_evas_buffer_new(1, 1);
   fail_if(!ee);
   edj = _fixture_copy();

   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, edj, "ui/box_a"));
   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "tile_nested", "c",
                                                   "saved_class"));
   ck_assert(edje_edit_vector_tree_del(obj, "tile_gradient"));
   ck_assert(edje_edit_save(obj));
   evas_object_del(obj);
   edje_file_cache_flush();
   edje_collection_cache_flush();

   ef = eet_open(edj, EET_FILE_MODE_READ);
   fail_if(!ef);
   data = eet_read(ef, "edje/vector_trees/10", &size);
   ck_assert_ptr_nonnull(data);
   free(data);
   ck_assert_ptr_null(eet_read(ef, "edje/vector_trees/11", &size));
   ck_assert_ptr_null(eet_read(ef, "edje/vector_paths/11", &size));
   eet_close(ef);

   obj = edje_edit_object_add(ecore_evas_get(ee));
   fail_unless(edje_object_file_set(obj, edj, "ui/box_b"));
   cls = edje_edit_vector_tree_node_color_class_get(obj, "tile_nested", "c");
   ck_assert_str_eq(cls, "saved_class");
   edje_edit_string_free(cls);
   ck_assert(!edje_edit_vector_tree_exists(obj, "tile_gradient"));

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* An edit object showing group of edj, in a new canvas. */
static Evas_Object *
_edit_obj_show(Ecore_Evas **ee, const char *edj, const char *group)
{
   Evas_Object *obj;

   *ee = ecore_evas_buffer_new(100, 100);
   ck_assert_ptr_nonnull(*ee);
   ecore_evas_manual_render_set(*ee, EINA_TRUE);
   obj = edje_edit_object_add(ecore_evas_get(*ee));
   ck_assert(edje_object_file_set(obj, edj, group));
   evas_object_resize(obj, 100, 100);
   evas_object_show(obj);
   edje_object_calc_force(obj);
   ecore_evas_manual_render(*ee);
   return obj;
}

static Efl_Canvas_Vg_Node *
_edit_obj_node(Evas_Object *obj, const char *name)
{
   Evas_Object *vg_part = (Evas_Object *)edje_object_part_object_get(obj, "vg");
   Efl_Canvas_Vg_Node *node;

   ck_assert_ptr_nonnull(vg_part);
   node = efl_canvas_vg_container_child_get(efl_canvas_vg_object_root_node_get(vg_part),
                                            name);
   ck_assert_ptr_nonnull(node);
   return node;
}

/* An edit shows on the edit object at its next recalc. */
EFL_START_TEST(edje_test_edit_vg_override_del_shows)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_Tmpstr *edj;
   Eina_Rect r;

   edj = _fixture_copy();
   obj = _edit_obj_show(&ee, edj, "ui/box_path_override");
   efl_gfx_path_bounds_get(_edit_obj_node(obj, "body"), &r);
   ck_assert_int_eq(r.w, 50);

   ck_assert(edje_edit_state_vector_override_del(obj, "vg", "default", 0.0, "body"));
   edje_object_calc_force(obj);
   efl_gfx_path_bounds_get(_edit_obj_node(obj, "body"), &r);
   ck_assert_int_eq(r.w, 100);

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vg_node_color_class_shows)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_Tmpstr *edj;
   int r, g, b, a;

   edj = _fixture_copy();
   obj = _edit_obj_show(&ee, edj, "ui/box_a");
   efl_gfx_color_get(_edit_obj_node(obj, "body"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 200);

   /* vg_accent (80 140 255 255) multiplies the red fill. */
   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "tile_a", "body", "vg_accent"));
   edje_object_calc_force(obj);
   efl_gfx_color_get(_edit_obj_node(obj, "body"), &r, &g, &b, &a);
   ck_assert_int_eq(r, (200 * 80) / 255);
   ck_assert_int_eq(g, 0);
   ck_assert_int_eq(b, 0);
   ck_assert_int_eq(a, 255);

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vg_tree_use_shows)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_Tmpstr *edj;
   int r, g, b, a;

   edj = _fixture_copy();
   obj = _edit_obj_show(&ee, edj, "ui/box_a");

   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0, "tile_b"));
   edje_object_calc_force(obj);
   efl_gfx_color_get(_edit_obj_node(obj, "body"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 0);
   ck_assert_int_eq(g, 200);

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* The other objects showing the file see an edit at their next recalc:
 * they share its trees and descriptions with the edit object. */
EFL_START_TEST(edje_test_edit_vg_edit_shows_on_other_objects)
{
   Ecore_Evas *ee;
   Evas_Object *obj, *other;
   Eina_Tmpstr *edj;
   int r, g, b, a;

   edj = _fixture_copy();
   obj = _edit_obj_show(&ee, edj, "ui/box_a");
   other = edje_object_add(ecore_evas_get(ee));
   ck_assert(edje_object_file_set(other, edj, "ui/box_a"));
   evas_object_resize(other, 100, 100);
   evas_object_show(other);
   edje_object_calc_force(other);
   efl_gfx_color_get(_edit_obj_node(other, "body"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 200);

   ck_assert(edje_edit_vector_tree_node_color_class_set(obj, "tile_a", "body", "vg_accent"));
   ecore_evas_manual_render(ee);
   efl_gfx_color_get(_edit_obj_node(other, "body"), &r, &g, &b, &a);
   ck_assert_int_eq(r, (200 * 80) / 255);

   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0, "tile_b"));
   ecore_evas_manual_render(ee);
   efl_gfx_color_get(_edit_obj_node(other, "body"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 0);
   ck_assert_int_eq(g, 200);

   evas_object_del(other);
   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* An edit object observes the color classes of what it shows after an
 * edit: a global change of one reaches a tree it was bound to by edje_edit. */
EFL_START_TEST(edje_test_edit_vg_classes_follow_edits)
{
   Ecore_Evas *ee;
   Evas_Object *obj;
   Eina_Tmpstr *edj;
   int r, g, b, a;

   edj = _fixture_copy();
   obj = _edit_obj_show(&ee, edj, "ui/box_a");
   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0, "tile_classed"));

   edje_color_class_set("vg_accent", 10, 20, 30, 255, 0, 0, 0, 0, 0, 0, 0, 0);
   edje_object_calc_force(obj);
   efl_gfx_color_get(_edit_obj_node(obj, "body"), &r, &g, &b, &a);
   edje_color_class_del("vg_accent");
   ck_assert_int_eq(r, 10);
   ck_assert_int_eq(g, 20);
   ck_assert_int_eq(b, 30);

   evas_object_del(obj);
   ecore_evas_free(ee);
   unlink(edj);
   eina_tmpstr_del(edj);
}
EFL_END_TEST

/* The fixture of the behaviour tests, shown on a canvas of its own. */
#define EDIT_EDJ TESTS_BUILD_DIR "/data/test_vector_behaviour.edj"
#define EDIT_W 200
#define EDIT_H 200
#define EDIT_BACKGROUND 0xff000000
#define EDIT_RED 0xffc80000
#define EDIT_GREEN 0xff00c800

static Evas_Object *
_edit_object_open(Ecore_Evas *ee, const char *file, const char *group)
{
   Evas_Object *obj = edje_edit_object_add(ecore_evas_get(ee));

   fail_if(!obj);
   fail_unless(edje_object_file_set(obj, file, group));
   return obj;
}

static unsigned int
_string_list_count_free(Eina_List *list)
{
   unsigned int count = eina_list_count(list);

   edje_edit_string_list_free(list);
   return count;
}

static unsigned int
_overrides_count(Evas_Object *obj, const char *state)
{
   Eina_List *list;

   list = edje_edit_state_vector_overrides_list_get(obj, "vg", state, 0.0);
   return _string_list_count_free(list);
}

typedef struct
{
   Ecore_Evas *ee;
   Evas_Object *bg;
   Evas_Object *obj;
} Edit_Fixture;

/* The canvas renders only when asked, and every pixel starts as opaque
 * black, so the edit calls are the only thing that can change the output. */
static void
_fixture_render(Edit_Fixture *fx)
{
   ecore_evas_manual_render(fx->ee);
}

static void
_fixture_open(Edit_Fixture *fx, const char *file, const char *group)
{
   fx->ee = ecore_evas_buffer_new(EDIT_W, EDIT_H);
   fail_if(!fx->ee);
   ecore_evas_manual_render_set(fx->ee, EINA_TRUE);
   ecore_evas_show(fx->ee);
   fx->bg = evas_object_rectangle_add(ecore_evas_get(fx->ee));
   fail_if(!fx->bg);
   evas_object_color_set(fx->bg, 0, 0, 0, 255);
   evas_object_resize(fx->bg, EDIT_W, EDIT_H);
   evas_object_show(fx->bg);
   fx->obj = _edit_object_open(fx->ee, file, group);
   evas_object_resize(fx->obj, EDIT_W, EDIT_H);
   evas_object_show(fx->obj);
   edje_object_calc_force(fx->obj);
   _fixture_render(fx);
}

static void
_fixture_close(Edit_Fixture *fx)
{
   evas_object_del(fx->obj);
   evas_object_del(fx->bg);
   ecore_evas_free(fx->ee);
}

static void
_assert_pixel(Edit_Fixture *fx, int x, int y, unsigned int argb)
{
   const unsigned int *pixels = ecore_evas_buffer_pixels_get(fx->ee);
   unsigned int got = pixels[(y * EDIT_W) + x];
   int shift;

   for (shift = 0; shift < 32; shift += 8)
     {
        int diff = (int)((got >> shift) & 0xff) - (int)((argb >> shift) & 0xff);

        ck_assert_msg((diff >= -2) && (diff <= 2),
                      "pixel (%d,%d) is %08x, expected %08x", x, y, got, argb);
     }
}

static void
_edj_copy_make(Eina_Tmpstr **dir, char *edj, size_t size)
{
   fail_unless(eina_file_mkdtemp("edje_edit_vector_XXXXXX", dir));
   snprintf(edj, size, "%s/copy.edj", *dir);
   fail_unless(ecore_file_cp(EDIT_EDJ, edj));
}

EFL_START_TEST(edje_test_edit_vector_tree_del_keeps_bindings)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(1, 1);
   Eina_Tmpstr *dir;
   Evas_Object *obj;
   const char *bound;
   char edj[PATH_MAX];

   fail_if(!ee);
   _edj_copy_make(&dir, edj, sizeof(edj));
   obj = _edit_object_open(ee, edj, "ui/box_a");

   ck_assert(edje_edit_vector_tree_add(obj, "fixup_a"));
   ck_assert(edje_edit_vector_tree_add(obj, "fixup_b"));
   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0,
                                             "fixup_b"));

   /* Removing a tree that comes before the bound one shifts the indexes. */
   ck_assert(edje_edit_vector_tree_del(obj, "fixup_a"));
   ck_assert(!edje_edit_vector_tree_exists(obj, "fixup_a"));
   ck_assert(edje_edit_vector_tree_exists(obj, "fixup_b"));

   bound = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   fail_if(!bound);
   ck_assert_str_eq(bound, "fixup_b");
   edje_edit_string_free(bound);

   evas_object_del(obj);
   ecore_evas_free(ee);
   ecore_file_recursive_rm(dir);
   eina_tmpstr_del(dir);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vector_save_and_reload)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(1, 1);
   Eina_Tmpstr *dir;
   Evas_Object *obj;
   const char *bound;
   char edj[PATH_MAX];

   fail_if(!ee);
   _edj_copy_make(&dir, edj, sizeof(edj));

   obj = _edit_object_open(ee, edj, "ui/box_a");
   ck_assert(edje_edit_vector_tree_add(obj, "rt_tree"));
   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "default", 0.0,
                                             "tile_b"));
   ck_assert(edje_edit_save(obj));
   evas_object_del(obj);

   obj = _edit_object_open(ee, edj, "ui/box_a");
   ck_assert(edje_edit_vector_tree_exists(obj, "rt_tree"));
   bound = edje_edit_state_vector_tree_get(obj, "vg", "default", 0.0);
   fail_if(!bound);
   ck_assert_str_eq(bound, "tile_b");
   edje_edit_string_free(bound);
   evas_object_del(obj);

   ecore_evas_free(ee);
   ecore_file_recursive_rm(dir);
   eina_tmpstr_del(dir);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vector_tree_del_used_by_unloaded_group)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(1, 1);
   Evas_Object *obj;

   fail_if(!ee);
   obj = _edit_object_open(ee, EDIT_EDJ, "ui/box_c");

   /* ui/box_a, which uses tile_a, is not loaded. */
   ck_assert(!edje_edit_vector_tree_del(obj, "tile_a"));
   ck_assert(edje_edit_vector_tree_exists(obj, "tile_a"));

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vector_tree_del_renumbers_unloaded_groups)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(EDIT_W, EDIT_H);
   Edit_Fixture fx;
   Eina_Tmpstr *dir;
   char edj[PATH_MAX];

   fail_if(!ee);
   _edj_copy_make(&dir, edj, sizeof(edj));

   /* ui/box_b is not loaded while the tree before its own goes away. */
   _fixture_open(&fx, edj, "ui/box_a");
   ck_assert(edje_edit_vector_tree_del(fx.obj, "spare"));
   _assert_pixel(&fx, 80, 80, EDIT_RED);
   _fixture_close(&fx);

   _fixture_open(&fx, edj, "ui/box_b");
   _assert_pixel(&fx, 45, 10, EDIT_GREEN);
   _assert_pixel(&fx, 80, 80, EDIT_BACKGROUND);
   _fixture_close(&fx);

   ecore_evas_free(ee);
   ecore_file_recursive_rm(dir);
   eina_tmpstr_del(dir);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vector_render_tree_del)
{
   Edit_Fixture fx;
   Eina_Tmpstr *dir;
   char edj[PATH_MAX];

   _edj_copy_make(&dir, edj, sizeof(edj));
   _fixture_open(&fx, edj, "ui/box_a");
   _assert_pixel(&fx, 80, 80, EDIT_RED);

   /* The tree of the part moves down by one slot. */
   ck_assert(edje_edit_vector_tree_del(fx.obj, "spare"));
   _fixture_render(&fx);
   _assert_pixel(&fx, 80, 80, EDIT_RED);

   ck_assert(edje_edit_vector_tree_add(fx.obj, "late_tree"));
   ck_assert(edje_edit_state_vector_tree_set(fx.obj, "vg", "default", 0.0,
                                             "late_tree"));
   _fixture_render(&fx);
   _assert_pixel(&fx, 80, 80, EDIT_BACKGROUND);

   /* A tree without node is valid: it shows nothing. */
   ck_assert(edje_edit_state_vector_tree_set(fx.obj, "vg", "default", 0.0,
                                             "tile_a"));
   ck_assert(edje_edit_vector_tree_del(fx.obj, "late_tree"));
   _fixture_render(&fx);
   _assert_pixel(&fx, 80, 80, EDIT_RED);
   _fixture_close(&fx);
   ecore_file_recursive_rm(dir);
   eina_tmpstr_del(dir);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vector_state_add)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(1, 1);
   Evas_Object *obj;

   fail_if(!ee);
   obj = _edit_object_open(ee, EDIT_EDJ, "ui/box_a");

   ck_assert(edje_edit_state_add(obj, "vg", "extra", 0.0));
   ck_assert(!edje_edit_state_vector_tree_get(obj, "vg", "extra", 0.0));
   ck_assert_uint_eq(_overrides_count(obj, "extra"), 0);

   ck_assert(edje_edit_state_vector_tree_set(obj, "vg", "extra", 0.0, "tile_b"));
   ck_assert(edje_edit_state_vector_override_add(obj, "vg", "extra", 0.0,
                                                 "body"));
   ck_assert(edje_edit_state_del(obj, "vg", "extra", 0.0));

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vector_state_copy)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(1, 1);
   Evas_Object *obj;
   const char *tree;
   Eina_List *list;

   fail_if(!ee);
   obj = _edit_object_open(ee, EDIT_EDJ, "ui/box_a_hover");

   ck_assert(edje_edit_state_copy(obj, "vg", "hover", 0.0, "copy", 0.0));
   tree = edje_edit_state_vector_tree_get(obj, "vg", "copy", 0.0);
   fail_if(!tree);
   ck_assert_str_eq(tree, "tile_a");
   edje_edit_string_free(tree);
   list = edje_edit_state_vector_overrides_list_get(obj, "vg", "copy", 0.0);
   ck_assert_uint_eq(eina_list_count(list), 1);
   ck_assert_str_eq(eina_list_data_get(list), "body");
   edje_edit_string_list_free(list);

   /* The copy owns its overrides. */
   ck_assert(edje_edit_state_vector_override_del(obj, "vg", "copy", 0.0,
                                                 "body"));
   ck_assert_uint_eq(_overrides_count(obj, "hover"), 1);
   ck_assert(edje_edit_state_del(obj, "vg", "copy", 0.0));
   ck_assert_uint_eq(_overrides_count(obj, "hover"), 1);

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

EFL_START_TEST(edje_test_edit_vector_invalid_arguments)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(1, 1);
   Evas_Object *obj;

   fail_if(!ee);
   obj = _edit_object_open(ee, EDIT_EDJ, "ui/box_a");

   ck_assert(!edje_edit_vector_tree_add(obj, NULL));
   ck_assert(!edje_edit_vector_tree_del(obj, NULL));
   ck_assert(!edje_edit_state_vector_tree_get(obj, NULL, "default", 0.0));
   ck_assert(!edje_edit_state_vector_tree_get(obj, "vg", NULL, 0.0));
   ck_assert(!edje_edit_state_vector_tree_set(obj, "vg", NULL, 0.0, "tile_a"));
   ck_assert(!edje_edit_state_vector_overrides_list_get(obj, NULL, "default",
                                                        0.0));
   ck_assert(!edje_edit_state_vector_override_add(obj, "vg", "default", 0.0,
                                                  NULL));
   ck_assert(!edje_edit_state_vector_override_del(obj, "vg", "default", 0.0,
                                                  NULL));
   ck_assert(!edje_edit_vector_tree_node_color_class_get(obj, NULL, "body"));
   ck_assert(!edje_edit_vector_tree_node_color_class_set(obj, "tile_a", NULL,
                                                         "x"));
   ck_assert(!edje_edit_vector_tree_exists(NULL, "tile_a"));

   /* A part that is not a VECTOR has no vector state. */
   ck_assert(edje_edit_part_add(obj, "plain", EDJE_PART_TYPE_RECTANGLE));
   ck_assert(!edje_edit_state_vector_tree_set(obj, "plain", "default", 0.0,
                                              "tile_a"));
   ck_assert(!edje_edit_state_vector_tree_get(obj, "plain", "default", 0.0));
   ck_assert(!edje_edit_state_vector_override_add(obj, "plain", "default", 0.0,
                                                  "body"));

   evas_object_del(obj);
   ecore_evas_free(ee);
}
EFL_END_TEST

void
edje_test_edit_vector(TCase *tc)
{
   tcase_add_test(tc, edje_test_edit_vg_trees_list_get);
   tcase_add_test(tc, edje_test_edit_vg_tree_exists);
   tcase_add_test(tc, edje_test_edit_vg_tree_add);
   tcase_add_test(tc, edje_test_edit_vg_tree_del);
   tcase_add_test(tc, edje_test_edit_vg_tree_del_renumber);
   tcase_add_test(tc, edje_test_edit_part_vector_tree_use_get_set);
   tcase_add_test(tc, edje_test_edit_part_vector_tree_use_drops_image);
   tcase_add_test(tc, edje_test_edit_part_vector_overrides_list_get);
   tcase_add_test(tc, edje_test_edit_part_vector_override_add_del);
   tcase_add_test(tc, edje_test_edit_vector_node_color_class_get_set);
   tcase_add_test(tc, edje_test_edit_vg_round_trip);
   tcase_add_test(tc, edje_test_edit_vg_loaded_strings);
   tcase_add_test(tc, edje_test_edit_vg_tree_del_renumber_saved);
   tcase_add_test(tc, edje_test_edit_vg_tree_keys_saved);
   tcase_add_test(tc, edje_test_edit_vg_override_del_shows);
   tcase_add_test(tc, edje_test_edit_vg_node_color_class_shows);
   tcase_add_test(tc, edje_test_edit_vg_tree_use_shows);
   tcase_add_test(tc, edje_test_edit_vg_edit_shows_on_other_objects);
   tcase_add_test(tc, edje_test_edit_vg_classes_follow_edits);
   tcase_add_test(tc, edje_test_edit_vector_tree_del_keeps_bindings);
   tcase_add_test(tc, edje_test_edit_vector_save_and_reload);
   tcase_add_test(tc, edje_test_edit_vector_tree_del_used_by_unloaded_group);
   tcase_add_test(tc, edje_test_edit_vector_tree_del_renumbers_unloaded_groups);
   tcase_add_test(tc, edje_test_edit_vector_render_tree_del);
   tcase_add_test(tc, edje_test_edit_vector_state_add);
   tcase_add_test(tc, edje_test_edit_vector_state_copy);
   tcase_add_test(tc, edje_test_edit_vector_invalid_arguments);
}
