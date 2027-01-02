#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <stdio.h>

#define EFL_GFX_FILTER_BETA
#define EFL_CANVAS_LAYOUT_BETA

#include "edje_suite.h"
#include <Ecore_Evas.h>
#include <Ecore_File.h>
#include <Eet.h>
#ifdef _WIN32
# include <windows.h>
#endif
#define EVAS_DATA_DIR TESTS_SRC_DIR "/../../lib/evas"
/* Next to the libedje of the build tree, where edje looks for installed modules */
#define INSTALLED_MODULES_DIR TESTS_BUILD_DIR "/../../lib/edje/edje/modules"
#ifdef _WIN32
# define INSTALLED_MODULE_NAME "module.dll"
#else
# define INSTALLED_MODULE_NAME "module.so"
#endif

EFL_START_TEST(edje_test_edje_init)
{
}
EFL_END_TEST

EFL_START_TEST(edje_test_edje_load)
{
   Evas *evas = _setup_evas();
   Edje_Load_Error error;
   Evas_Object *obj;

   obj = edje_object_add(evas);
   edje_object_file_set(obj, "blaoeuaeoueoaua.edj", "test");
   error = edje_object_load_error_get(obj);
   fail_if(error != EDJE_LOAD_ERROR_DOES_NOT_EXIST);

}
EFL_END_TEST

static void
_callback(void *data, Evas_Object *obj EINA_UNUSED, const char *sig EINA_UNUSED, const char *src EINA_UNUSED)
{
   int *called = data;
   ck_assert_int_eq(*called, 0);
   *called = 1;
}

EFL_START_TEST(edje_test_edje_reload)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj, *rect;
   int called = 0;
   const char *layout = test_layout_get("test_swallows.edj");

   obj = edje_object_add(evas);
   edje_object_signal_callback_add(obj, "load", "", _callback, &called);
   fail_unless(edje_object_file_set(obj, layout, "test_group"));
   rect = evas_object_rectangle_add(evas);
   ck_assert(edje_object_part_swallow(obj, "swallow", rect));
   edje_object_message_signal_process(obj);
   /* load should be called */
   ck_assert_int_eq(called, 1);

   called = 0;
   fail_unless(edje_object_file_set(obj, layout, "test_group"));
   edje_object_message_signal_process(obj);
   /* load should NOT be called */
   ck_assert_int_eq(called, 0);

#ifdef _WIN32
   HANDLE handle;
   FILETIME modtime;
   SYSTEMTIME st;
   wchar_t date[80], time[80];
   handle = CreateFile(layout,
                       GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                       NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL,
                       NULL);
   ck_assert(handle != INVALID_HANDLE_VALUE);
   GetSystemTime(&st);
   ck_assert(GetDateFormatW(LOCALE_USER_DEFAULT, DATE_LONGDATE, &st, NULL, date, sizeof(date) / sizeof(date[0])));
   ck_assert(GetTimeFormatW(LOCALE_USER_DEFAULT, 0, &st, NULL, time, sizeof(time) / sizeof(time[0])));
   ck_assert(SystemTimeToFileTime(&st, &modtime));
   ck_assert(SetFileTime(handle, NULL, NULL, &modtime));
   CloseHandle(handle);
#else
   struct timespec t[2] = {0};
   t[0].tv_nsec = t[1].tv_nsec = UTIME_NOW;
   ck_assert(!utimensat(0, layout, t, 0));
#endif

   called = 0;
   fail_unless(edje_object_file_set(obj, layout, "test_group"));
   edje_object_message_signal_process(obj);
   /* layout mtime has changed; load should be called */
   ck_assert_int_eq(called, 1);

   /* verify that the object has actually loaded */
   ck_assert_ptr_eq(edje_object_part_swallow_get(obj, "swallow"), rect);
}
EFL_END_TEST

#ifdef _STAT_VER_LINUX
/* A file changed within the second it was loaded in is loaded again. */
EFL_START_TEST(edje_test_edje_reload_same_second)
{
   Evas *evas = _setup_evas();
   Eina_Tmpstr *layout = NULL;
   struct timespec t[2];
   struct stat st;
   Evas_Object *obj;
   Eina_File *f;
   int called = 0;
   size_t size;
   int fd;

   f = eina_file_open(test_layout_get("test_swallows.edj"), EINA_FALSE);
   ck_assert_ptr_nonnull(f);
   size = eina_file_size_get(f);
   fd = eina_file_mkstemp("edje_test_edje_reload_XXXXXX.edj", &layout);
   ck_assert_int_ge(fd, 0);
   ck_assert_int_eq(write(fd, eina_file_map_all(f, EINA_FILE_POPULATE), size), size);
   close(fd);
   eina_file_close(f);

   obj = edje_object_add(evas);
   edje_object_signal_callback_add(obj, "load", "", _callback, &called);
   fail_unless(edje_object_file_set(obj, layout, "test_group"));
   edje_object_message_signal_process(obj);
   ck_assert_int_eq(called, 1);

   ck_assert(!stat(layout, &st));
   t[0] = t[1] = st.st_mtim;
   t[1].tv_nsec = (t[1].tv_nsec + 1) % 1000000000;
   ck_assert(!utimensat(0, layout, t, 0));

   called = 0;
   fail_unless(edje_object_file_set(obj, layout, "test_group"));
   edje_object_message_signal_process(obj);
   ck_assert_int_eq(called, 1);

   evas_object_del(obj);
   unlink(layout);
   eina_tmpstr_del(layout);
}
EFL_END_TEST
#endif

EFL_START_TEST(edje_test_load_simple_layout)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj;

   obj = edje_object_add(evas);
   fail_unless(edje_object_file_set(obj, test_layout_get("test_layout.edj"), "test_group"));

   fail_if(edje_object_part_exists(obj, "unexistant_part"));
   fail_unless(edje_object_part_exists(obj, "background"));


}
EFL_END_TEST

EFL_START_TEST(edje_test_simple_layout_geometry)
{
   int x, y, w, h;
   int r, g, b, a;
   Evas *evas = _setup_evas();
   Evas_Object *obj;
   const Evas_Object *bg;

   obj = edje_object_add(evas);
   fail_unless(edje_object_file_set(obj, test_layout_get("test_layout.edj"), "test_group"));

   /* rel1.relative: 0.0 0.0;
    * rel2.relative: 1.0 1.0; */
   evas_object_resize(obj, 1000, 1000);
   edje_object_part_geometry_get(obj, "background", &x, &y, &w, &h);

   fail_if(x != 0 || y != 0);
   fail_if(w != 1000 || h != 1000);

   bg = edje_object_part_object_get(obj, "background");
   fail_if(!bg);

   evas_object_color_get(bg, &r, &g, &b, &a);
   fail_if(r != 255 || g != 255 || b != 255 || a != 255);

}
EFL_END_TEST

EFL_START_TEST(edje_test_nested_part_geometry_pending_state)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj, *sub;
   int x, y, w, h;

   obj = edje_object_add(evas);
   fail_unless(edje_object_file_set(obj, test_layout_get("test_nested_part.edj"), "parent"));
   evas_object_resize(obj, 200, 200);

   edje_object_part_geometry_get(obj, "sub:leaf", &x, &y, &w, &h);
   ck_assert_int_eq(x, 20);
   ck_assert_int_eq(w, 80);

   /* the new state is applied, but nothing has calculated the group yet */
   sub = edje_object_part_swallow_get(obj, "sub");
   ck_assert_ptr_ne(sub, NULL);
   edje_object_signal_emit(sub, "grow", "test");
   edje_object_message_signal_process(sub);

   edje_object_part_geometry_get(obj, "sub:leaf", &x, &y, &w, &h);
   ck_assert_int_eq(x, 0);
   ck_assert_int_eq(y, 0);
   ck_assert_int_eq(w, 200);
   ck_assert_int_eq(h, 200);
}
EFL_END_TEST

EFL_START_TEST(edje_test_complex_layout)
{
   int x, y, w, h;
   Evas *evas = _setup_evas();
   Evas_Object *obj;

   obj = edje_object_add(evas);
   fail_unless(edje_object_file_set(obj, test_layout_get("complex_layout.edj"), "test_group"));
   evas_object_resize(obj, 1000, 1000);

   /* Apparently rel2 offsets are retarded and you have to introduce off-by-one
    * madness (rel2.offset: -1 -1; acts like there is zero offset...)
    * Take that into account when checking w and h */

   /* rel1.relative: 0.0 0.0; rel1.offset: 0 0;
    * rel2.relative: 1.0 1.0; rel2.offset -1 -1; */
   edje_object_part_geometry_get(obj, "background", &x, &y, &w, &h);
   fail_if(x != 0 || y != 0);
   fail_if(w != 1000-1 + 1 || h != 1000-1 + 1);

   /* rel1.relative: 0.0 0.0; rel1.offset: 1 1;
    * rel2.relative: 1.0 1.0; rel2.offset 0 0; */
   edje_object_part_geometry_get(obj, "background2", &x, &y, &w, &h);
   fail_if(x != 1 || y != 1);
   fail_if(w != 1000-1 + 1 || h != 1000-1 + 1);

   /* rel1.relative: 0.0 0.0; rel1.offset: 5 5;
    * rel2.relative: 0.5 0.5; rel2.offset -2 -2; */
   edje_object_part_geometry_get(obj, "ul", &x, &y, &w, &h);
   fail_if(x != 5 || y != 5);
   fail_if(w != 500-5-2 + 1 || h != 500-5-2 + 1);

   /* rel1.relative: 0.5 0.0; rel1.offset: 2 5;
    * rel2.relative: 1.0 0.5; rel2.offset -5 -2; */
   edje_object_part_geometry_get(obj, "ur", &x, &y, &w, &h);
   fail_if(x != 500+2 || y != 5);
   fail_if(w != 500-5-2 + 1 || h != 500-5-2 + 1);

   /* rel1.relative: 0.0 0.5; rel1.offset: 5 2;
    * rel2.relative: 1.0 1.0; rel2.offset -5 -5; */
   edje_object_part_geometry_get(obj, "l", &x, &y, &w, &h);
   fail_if(x != 5 || y != 500+2);
   fail_if(w != 1000-5-5 + 1 || h != 500-5-2 + 1);

}
EFL_END_TEST

EFL_START_TEST(edje_test_calculate_parens)
{
   int x, y, w, h;
   Evas *evas = _setup_evas();
   Evas_Object *obj;
   Eina_Rect rect;

   obj = edje_object_add(evas);

   /* A negative test case for efl_layout_calc_parts_extends */
   rect = efl_layout_calc_parts_extends(obj);
   fail_if(rect.w < 0 || rect.h < 0);

   fail_unless(edje_object_file_set(obj, test_layout_get("test_parens.edj"), "test_group"));

   evas_object_resize(obj, 100, 100);
   edje_object_part_geometry_get(obj, "background", &x, &y, &w, &h);
   fail_if(x != 0 || y != 0 || w != 100 || h != 100);

}
EFL_END_TEST

EFL_START_TEST(edje_test_access)
{
   Evas *evas = _setup_evas();
   const char *name;
   Evas_Object *obj;
   Eina_Iterator *it;
   Eina_List *list;
   char buf[20];
   int i = 0;

   obj = edje_object_add(evas);
   fail_unless(edje_object_file_set(obj, test_layout_get("test_layout.edj"), "test_group"));

   /* eo api */
   it = efl_canvas_layout_access_part_iterate(obj);
   fail_if(!it);

   EINA_ITERATOR_FOREACH(it, name)
     {
        i++;
        sprintf(buf, "access_%d", i);
        fail_if(!name || strcmp(name, buf) != 0);
     }
   fail_if(i != 2);
   eina_iterator_free(it);

   i = 0;

   /* legacy api */
   list = edje_object_access_part_list_get(obj);
   fail_if(!list);
   EINA_LIST_FREE(list, name)
     {
        i++;
        sprintf(buf, "access_%d", i);
        fail_if(!name || strcmp(name, buf) != 0);
     }
   fail_if(i != 2);

}
EFL_END_TEST

EFL_START_TEST(edje_test_combine_keywords)
{
   Evas *evas;
   Evas_Object *obj;

   evas = _setup_evas();

   obj = edje_object_add(evas);
   fail_unless(edje_object_file_set(obj, test_layout_get("test_combine_keywords.edj"), "test_group"));

}
EFL_END_TEST

EFL_START_TEST(edje_test_part_caching)
{
   Evas *evas = _setup_evas();
   Evas_Object *ly, *o1, *global_p = NULL;

   ly = efl_add(EFL_CANVAS_LAYOUT_CLASS, evas,
    efl_file_set(efl_added, test_layout_get("test_swallows.edj")),
    efl_file_key_set(efl_added, "test_group")
   );

   for (int i = 0; i < 10; ++i)
     {
        Evas_Object *p;

        p = efl_part(ly, "swallow");
        o1 = efl_content_get(p);
        ck_assert_ptr_eq(o1, NULL);

        if (global_p)
          ck_assert_ptr_eq(global_p, p);
        global_p = p;

        ck_assert_int_eq(efl_ref_count(p), 1);
        ck_assert_ptr_eq(efl_parent_get(p), NULL);

     }

}
EFL_END_TEST

static const Eina_File *
_virtual_edj_open(const char *name, void **data)
{
   Eina_File *file;
   Eina_File *virtual_file;
   void *map;
   size_t size;

   file = eina_file_open(test_layout_get(name), EINA_FALSE);
   fail_if(!file);
   size = eina_file_size_get(file);
   map = eina_file_map_all(file, EINA_FILE_SEQUENTIAL);
   fail_if(!map);
   *data = malloc(size);
   fail_if(!*data);
   memcpy(*data, map, size);
   eina_file_map_free(file, map);
   eina_file_close(file);

   virtual_file = eina_file_virtualize("edje-test-virtual.edj", *data, size, EINA_FALSE);
   fail_if(!virtual_file);
   return virtual_file;
}

/* The data of a virtual file must stay valid until everything that
 * references the file is gone, and the edje and eet caches keep it. */
static void
_virtual_edj_close(const Eina_File *file, void *data)
{
   edje_file_cache_flush();
   eet_clearcache();
   eina_file_close((Eina_File *)file);
   free(data);
}

static Evas_Object *
_virtual_edj_object_add(Evas *evas, const Eina_File *file, const char *group)
{
   Evas_Object *obj;

   obj = edje_object_add(evas);
   fail_unless(edje_object_mmap_set(obj, file, group));
   ck_assert_int_eq(edje_object_load_error_get(obj), EDJE_LOAD_ERROR_NONE);
   evas_object_resize(obj, 300, 300);
   evas_object_show(obj);
   return obj;
}

/* Counts the edje objects that edje created inside parent. */
static unsigned int
_virtual_edj_sub_objects_check(Evas_Object *parent)
{
   Eina_List *objs, *l;
   Evas_Object *o;
   unsigned int count = 0;

   objs = evas_object_smart_members_get(parent);
   EINA_LIST_FOREACH(objs, l, o)
     {
        const char *group = NULL;

        if (!efl_isa(o, EFL_CANVAS_LAYOUT_CLASS)) continue;
        edje_object_file_get(o, NULL, &group);
        ck_assert_str_eq(group, "sub");
        ck_assert_int_eq(edje_object_load_error_get(o), EDJE_LOAD_ERROR_NONE);
        count++;
     }
   eina_list_free(objs);
   return count;
}

/* Counts the images that edje created inside parent, which must have loaded. */
static unsigned int
_virtual_edj_image_objects_check(Evas_Object *parent)
{
   Eina_List *objs, *l;
   Evas_Object *o;
   unsigned int count = 0;

   objs = evas_object_smart_members_get(parent);
   EINA_LIST_FOREACH(objs, l, o)
     {
        int w = 0, h = 0;

        if (strcmp(evas_object_type_get(o), "image")) continue;
        ck_assert_int_eq(evas_object_image_load_error_get(o), EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(o, &w, &h);
        ck_assert_int_gt(w, 0);
        ck_assert_int_gt(h, 0);
        count++;
     }
   eina_list_free(objs);
   return count;
}

EFL_START_TEST(edje_test_virtual_file_entry)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(500, 500);
   Evas *evas = ecore_evas_get(ee);
   const Eina_File *file;
   Evas_Object *obj;
   void *data;

   file = _virtual_edj_open("test_virtual_file.edj", &data);
   obj = _virtual_edj_object_add(evas, file, "entry");

   /* cursor_bg, cursor_fg and the cursor_fg2 proxy */
   evas_render(evas);
   ck_assert_uint_eq(_virtual_edj_sub_objects_check(obj), 3);

   /* selection and anchor objects come on top of the cursor ones */
   edje_object_part_text_set(obj, "text", "hello <a href=x>anchored</a> world");
   evas_render(evas);
   edje_object_part_text_select_all(obj, "text");
   evas_render(evas);
   ck_assert_uint_gt(_virtual_edj_sub_objects_check(obj), 3);

   evas_object_del(obj);
   ecore_evas_free(ee);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

EFL_START_TEST(edje_test_virtual_file_vector)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(500, 500);
   Evas *evas = ecore_evas_get(ee);
   const Eina_File *file;
   Evas_Object *obj;
   const Evas_Object *vg;
   void *data;

   file = _virtual_edj_open("test_virtual_file.edj", &data);
   obj = _virtual_edj_object_add(evas, file, "vector");
   evas_render(evas);

   vg = edje_object_part_object_get(obj, "vg");
   fail_if(!vg);
   fail_unless(efl_file_loaded_get(vg));

   evas_object_del(obj);
   ecore_evas_free(ee);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

EFL_START_TEST(edje_test_virtual_file_embryo)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(500, 500);
   Evas *evas = ecore_evas_get(ee);
   const Eina_File *file;
   Evas_Object *obj, *content;
   const char *group = NULL;
   void *data;

   file = _virtual_edj_open("test_virtual_file.edj", &data);
   obj = _virtual_edj_object_add(evas, file, "embryo");

   edje_object_signal_emit(obj, "go", "");
   edje_object_message_signal_process(obj);

   content = edje_object_part_swallow_get(obj, "swallow");
   fail_if(!content);
   edje_object_file_get(content, NULL, &group);
   ck_assert_str_eq(group, "sub");
   ck_assert_int_eq(edje_object_load_error_get(content), EDJE_LOAD_ERROR_NONE);

   evas_object_del(obj);
   ecore_evas_free(ee);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

EFL_START_TEST(edje_test_virtual_file_lua)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(500, 500);
   Evas *evas = ecore_evas_get(ee);
   const Eina_File *file;
   Evas_Object *obj;
   void *data;

   file = _virtual_edj_open("test_virtual_file.edj", &data);
   obj = _virtual_edj_object_add(evas, file, "lua");
   evas_render(evas);
   ck_assert_uint_eq(_virtual_edj_sub_objects_check(obj), 1);
   ck_assert_uint_eq(_virtual_edj_image_objects_check(obj), 1);

   evas_object_del(obj);
   ecore_evas_free(ee);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

EFL_START_TEST(edje_test_virtual_file_change)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(500, 500);
   Evas *evas = ecore_evas_get(ee);
   const Eina_File *file_a, *file_b;
   Evas_Object *obj, *background;
   void *data_a, *data_b;

   /* two edje files with the same name and a different content */
   file_a = _virtual_edj_open("test_virtual_file.edj", &data_a);
   file_b = _virtual_edj_open("test_layout.edj", &data_b);
   fail_if(file_a == file_b);

   obj = _virtual_edj_object_add(evas, file_a, "entry");
   fail_if(edje_object_part_exists(obj, "background"));

   fail_unless(edje_object_mmap_set(obj, file_b, "test_group"));
   ck_assert_int_eq(edje_object_load_error_get(obj), EDJE_LOAD_ERROR_NONE);
   fail_unless(edje_object_part_exists(obj, "background"));
   fail_if(edje_object_part_exists(obj, "text"));

   /* the same file again keeps what is loaded */
   background = edje_object_part_object_get(obj, "background");
   fail_unless(edje_object_mmap_set(obj, file_b, "test_group"));
   ck_assert_ptr_eq(edje_object_part_object_get(obj, "background"), background);

   evas_object_del(obj);
   ecore_evas_free(ee);
   _virtual_edj_close(file_a, data_a);
   _virtual_edj_close(file_b, data_b);
}
EFL_END_TEST

static int
_virtual_edj_text_advance_get(Evas *evas, const Eina_File *file, const char *path, const char *group)
{
   Evas_Object *obj;
   const Evas_Object *text;
   int advance;

   if (file)
     obj = _virtual_edj_object_add(evas, file, group);
   else
     {
        obj = edje_object_add(evas);
        fail_unless(edje_object_file_set(obj, path, group));
        evas_object_resize(obj, 300, 300);
        evas_object_show(obj);
     }
   evas_render(evas);
   text = edje_object_part_object_get(obj, "text");
   fail_if(!text);
   advance = evas_object_text_horiz_advance_get(text);
   evas_object_del(obj);
   return advance;
}

EFL_START_TEST(edje_test_virtual_file_font)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(500, 500);
   Evas *evas = ecore_evas_get(ee);
   const Eina_File *file;
   int embedded_virtual, embedded_path, missing;
   void *data;

   file = _virtual_edj_open("test_virtual_file.edj", &data);
   embedded_virtual = _virtual_edj_text_advance_get(evas, file, NULL, "font_embedded");
   embedded_path = _virtual_edj_text_advance_get(evas, NULL, test_layout_get("test_virtual_file.edj"),
                                                 "font_embedded");
   missing = _virtual_edj_text_advance_get(evas, file, NULL, "font_missing");

   ck_assert_int_gt(embedded_path, 0);
   ck_assert_int_eq(embedded_virtual, embedded_path);
   ck_assert_int_ne(embedded_virtual, missing);

   ecore_evas_free(ee);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

static int
_virtual_edj_textblock_width_get(Evas_Object *obj)
{
   Evas_Coord w = 0, h = 0;

   evas_render(evas_object_evas_get(obj));
   evas_object_textblock_size_formatted_get(edje_object_part_object_get(obj, "text"),
                                            &w, &h);
   return w;
}

EFL_START_TEST(edje_test_virtual_file_font_same_name)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(500, 500);
   Evas *evas = ecore_evas_get(ee);
   const Eina_File *file_a, *file_b;
   Evas_Object *text_a, *text_b, *block_a, *block_b, *ref;
   int expected_text_a, expected_text_b, expected_block_a, expected_block_b;
   void *data_a, *data_b;

   /* two edje files with the same name, embedding a different font under
    * the same font name */
   file_a = _virtual_edj_open("test_virtual_font_a.edj", &data_a);
   file_b = _virtual_edj_open("test_virtual_font_b.edj", &data_b);
   fail_if(file_a == file_b);

   expected_text_a = _virtual_edj_text_advance_get(evas, NULL, test_layout_get("test_virtual_font_a.edj"),
                                                   "font_text");
   expected_text_b = _virtual_edj_text_advance_get(evas, NULL, test_layout_get("test_virtual_font_b.edj"),
                                                   "font_text");
   ck_assert_int_ne(expected_text_a, expected_text_b);

   ref = edje_object_add(evas);
   fail_unless(edje_object_file_set(ref, test_layout_get("test_virtual_font_a.edj"), "font_textblock"));
   expected_block_a = _virtual_edj_textblock_width_get(ref);
   evas_object_del(ref);
   ref = edje_object_add(evas);
   fail_unless(edje_object_file_set(ref, test_layout_get("test_virtual_font_b.edj"), "font_textblock"));
   expected_block_b = _virtual_edj_textblock_width_get(ref);
   evas_object_del(ref);
   ck_assert_int_ne(expected_block_a, expected_block_b);

   text_a = _virtual_edj_object_add(evas, file_a, "font_text");
   text_b = _virtual_edj_object_add(evas, file_b, "font_text");
   block_a = _virtual_edj_object_add(evas, file_a, "font_textblock");
   block_b = _virtual_edj_object_add(evas, file_b, "font_textblock");
   evas_render(evas);

   ck_assert_int_eq(evas_object_text_horiz_advance_get(edje_object_part_object_get(text_a, "text")),
                    expected_text_a);
   ck_assert_int_eq(evas_object_text_horiz_advance_get(edje_object_part_object_get(text_b, "text")),
                    expected_text_b);
   ck_assert_int_eq(_virtual_edj_textblock_width_get(block_a), expected_block_a);
   ck_assert_int_eq(_virtual_edj_textblock_width_get(block_b), expected_block_b);

   evas_object_del(text_a);
   evas_object_del(text_b);
   evas_object_del(block_a);
   evas_object_del(block_b);
   ecore_evas_free(ee);
   _virtual_edj_close(file_a, data_a);
   _virtual_edj_close(file_b, data_b);
}
EFL_END_TEST

EFL_START_TEST(edje_test_virtual_file_font_file_change)
{
   Ecore_Evas *ee = ecore_evas_buffer_new(500, 500);
   Evas *evas = ecore_evas_get(ee);
   const Eina_File *file_a, *file_b;
   Evas_Object *obj;
   int expected_a, expected_b;
   void *data_a, *data_b;

   file_a = _virtual_edj_open("test_virtual_font_a.edj", &data_a);
   file_b = _virtual_edj_open("test_virtual_font_b.edj", &data_b);
   expected_a = _virtual_edj_text_advance_get(evas, NULL, test_layout_get("test_virtual_font_a.edj"),
                                              "font_text");
   expected_b = _virtual_edj_text_advance_get(evas, NULL, test_layout_get("test_virtual_font_b.edj"),
                                              "font_text");
   ck_assert_int_ne(expected_a, expected_b);

   /* one object moves from a file to another one of the same name */
   obj = _virtual_edj_object_add(evas, file_a, "font_text");
   evas_render(evas);
   ck_assert_int_eq(evas_object_text_horiz_advance_get(edje_object_part_object_get(obj, "text")),
                    expected_a);
   fail_unless(edje_object_mmap_set(obj, file_b, "font_text"));
   evas_render(evas);
   ck_assert_int_eq(evas_object_text_horiz_advance_get(edje_object_part_object_get(obj, "text")),
                    expected_b);

   evas_object_del(obj);
   ecore_evas_free(ee);
   _virtual_edj_close(file_a, data_a);
   _virtual_edj_close(file_b, data_b);
}
EFL_END_TEST

static Eina_Bool
_file_copy(const char *src, const char *dst)
{
   Eina_File *f;
   FILE *out;
   void *map;
   size_t size;
   Eina_Bool ok;

   f = eina_file_open(src, EINA_FALSE);
   fail_if(!f);
   size = eina_file_size_get(f);
   map = eina_file_map_all(f, EINA_FILE_SEQUENTIAL);
   fail_if(!map);
   out = fopen(dst, "wb");
   fail_if(!out);
   ok = (fwrite(map, 1, size, out) == size);
   fclose(out);
   eina_file_map_free(f, map);
   eina_file_close(f);
   return ok;
}

static const char *
_file_tmp_path_get(const char *name)
{
   static char path[PATH_MAX];

   snprintf(path, sizeof(path), "%s/efl-file-test-%d-%s",
            eina_environment_tmp_get(), (int)getpid(), name);
   return path;
}

static Eo *
_file_object_add(Evas *evas)
{
   Eo *obj = efl_add(EFL_CANVAS_LAYOUT_CLASS, evas);

   fail_if(!obj);
   return obj;
}

EFL_START_TEST(edje_test_file_set_same_path_no_reload)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);
   const Eo *part;

   fail_unless(efl_file_simple_load(obj, test_layout_get("test_layout.edj"), "test_group"));
   part = edje_object_part_object_get(obj, "background");
   fail_if(!part);

   fail_unless(efl_file_simple_load(obj, test_layout_get("test_layout.edj"), "test_group"));
   ck_assert_ptr_eq(edje_object_part_object_get(obj, "background"), part);

   efl_del(obj);
}
EFL_END_TEST

EFL_START_TEST(edje_test_file_set_rewritten_reloads)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);
   const char *path = _file_tmp_path_get("rewritten.edj");

   fail_unless(_file_copy(test_layout_get("test_layout.edj"), path));
   fail_unless(efl_file_simple_load(obj, path, "test_group"));
   fail_unless(edje_object_part_exists(obj, "access_1"));
   fail_if(edje_object_part_exists(obj, "rect"));

   /* same group name, another content */
   unlink(path);
   fail_unless(_file_copy(test_layout_get("test_size_class.edj"), path));
   eina_file_statgen_next();
   fail_unless(efl_file_simple_load(obj, path, "test_group"));
   fail_unless(edje_object_part_exists(obj, "rect"));
   fail_if(edje_object_part_exists(obj, "access_1"));

   efl_del(obj);
   unlink(path);
}
EFL_END_TEST

EFL_START_TEST(edje_test_file_set_missing_fails_at_set)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);

   ck_assert_int_ne(efl_file_set(obj, "/nonexistent/x.edj"), 0);
   ck_assert_str_eq(efl_file_get(obj), "/nonexistent/x.edj");
   ck_assert_int_eq(edje_object_load_error_get(obj), EDJE_LOAD_ERROR_DOES_NOT_EXIST);

   efl_del(obj);
}
EFL_END_TEST

EFL_START_TEST(edje_test_file_set_io_disabled_is_lazy)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);

   efl_file_io_set(obj, EINA_FALSE);
   ck_assert_int_eq(efl_file_set(obj, "/nonexistent/x.edj"), 0);
   ck_assert_str_eq(efl_file_get(obj), "/nonexistent/x.edj");
   ck_assert_int_ne(efl_file_load(obj), 0);

   efl_del(obj);
}
EFL_END_TEST

EFL_START_TEST(edje_test_file_set_vpath_name)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);
   char vpath[PATH_MAX];
   char *resolved;

   snprintf(vpath, sizeof(vpath), "(:tmp:)/efl-file-test-vpath-%d.edj", (int)getpid());
   resolved = eina_vpath_resolve(vpath);

   fail_unless(_file_copy(test_layout_get("test_layout.edj"), resolved));
   ck_assert_int_eq(efl_file_set(obj, vpath), 0);
   ck_assert_str_eq(efl_file_get(obj), resolved);

   efl_del(obj);
   unlink(resolved);
   free(resolved);
}
EFL_END_TEST

EFL_START_TEST(edje_test_file_set_virtual_name_keeps_mmap)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);
   const Eina_File *file;
   const Eo *part;
   void *data;

   file = _virtual_edj_open("test_layout.edj", &data);
   fail_unless(efl_file_simple_mmap_load(obj, file, "test_group"));
   part = edje_object_part_object_get(obj, "background");
   fail_if(!part);

   ck_assert_int_eq(efl_file_set(obj, eina_file_filename_get(file)), 0);
   fail_unless(efl_file_loaded_get(obj));
   ck_assert_ptr_eq(edje_object_part_object_get(obj, "background"), part);

   efl_del(obj);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

EFL_START_TEST(edje_test_file_set_path_between_mmaps)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);
   const Eina_File *file;
   void *data;

   file = _virtual_edj_open("test_layout.edj", &data);
   fail_unless(efl_file_simple_mmap_load(obj, file, "test_group"));

   fail_unless(efl_file_simple_load(obj, test_layout_get("test_size_class.edj"), "test_group"));
   fail_unless(edje_object_part_exists(obj, "rect"));
   fail_if(edje_object_part_exists(obj, "access_1"));

   fail_unless(efl_file_simple_mmap_load(obj, file, "test_group"));
   fail_unless(edje_object_part_exists(obj, "access_1"));
   fail_if(edje_object_part_exists(obj, "rect"));
   ck_assert_str_eq(efl_file_get(obj), eina_file_filename_get(file));
   ck_assert_ptr_eq(efl_file_mmap_get(obj), file);

   efl_del(obj);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

EFL_START_TEST(edje_test_mmap_set_same_file_no_reload)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);
   const Eina_File *file;
   const Eo *part;
   void *data;

   file = _virtual_edj_open("test_layout.edj", &data);
   fail_unless(efl_file_simple_mmap_load(obj, file, "test_group"));
   part = edje_object_part_object_get(obj, "background");
   fail_if(!part);

   fail_unless(efl_file_simple_mmap_load(obj, file, "test_group"));
   ck_assert_ptr_eq(edje_object_part_object_get(obj, "background"), part);

   efl_del(obj);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

EFL_START_TEST(edje_test_file_unload_reload)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);
   const char *path = _file_tmp_path_get("unload.edj");
   char *name;

   fail_unless(_file_copy(test_layout_get("test_layout.edj"), path));
   fail_unless(efl_file_simple_load(obj, path, "test_group"));
   fail_unless(edje_object_part_exists(obj, "access_1"));
   name = strdup(efl_file_get(obj));

   efl_file_unload(obj);
   ck_assert_str_eq(efl_file_get(obj), name);
   fail_if(efl_file_loaded_get(obj));

   unlink(path);
   fail_unless(_file_copy(test_layout_get("test_size_class.edj"), path));
   eina_file_statgen_next();
   ck_assert_int_eq(efl_file_load(obj), 0);
   fail_unless(edje_object_part_exists(obj, "rect"));
   fail_if(edje_object_part_exists(obj, "access_1"));
   ck_assert_str_eq(efl_file_get(obj), name);

   free(name);
   efl_del(obj);
   unlink(path);
}
EFL_END_TEST

EFL_START_TEST(edje_test_mmap_unload_then_load)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);
   const Eina_File *file;
   void *data;

   file = _virtual_edj_open("test_layout.edj", &data);
   fail_unless(efl_file_simple_mmap_load(obj, file, "test_group"));
   fail_unless(efl_file_loaded_get(obj));

   efl_file_unload(obj);
   fail_if(efl_file_loaded_get(obj));
   ck_assert_ptr_eq(efl_file_mmap_get(obj), file);

   ck_assert_int_eq(efl_file_load(obj), 0);
   fail_unless(efl_file_loaded_get(obj));
   fail_unless(edje_object_part_exists(obj, "access_1"));

   efl_del(obj);
   _virtual_edj_close(file, data);
}
EFL_END_TEST

EFL_START_TEST(edje_test_mmap_set_null_clears_name)
{
   Evas *evas = _setup_evas();
   Eo *obj = _file_object_add(evas);

   fail_unless(efl_file_simple_load(obj, test_layout_get("test_layout.edj"), "test_group"));
   fail_if(!efl_file_get(obj));

   fail_unless(efl_file_simple_mmap_load(obj, NULL, NULL));
   ck_assert_ptr_eq(efl_file_get(obj), NULL);

   /* also a name that was only stored, with nothing mapped */
   efl_file_io_set(obj, EINA_FALSE);
   ck_assert_int_eq(efl_file_set(obj, "/nonexistent/x.edj"), 0);
   ck_assert_ptr_eq(efl_file_mmap_get(obj), NULL);
   fail_if(efl_file_simple_mmap_load(obj, NULL, NULL) == EINA_FALSE);
   ck_assert_ptr_eq(efl_file_get(obj), NULL);

   efl_del(obj);
}
EFL_END_TEST

#ifndef EFL_STATIC
/* A test run in the build tree must not load the externals that happen to be
 * installed on the system. */
EFL_START_TEST(edje_test_module_load_in_tree)
{
   const Edje_External_Type *type;
   char *dir;

   fail_unless(edje_module_load("elm"));
   type = edje_external_type_get("elm/button");
   fail_if(!type);
   dir = eina_module_symbol_path_get(type, "");
   fail_if(!dir);
   fail_if(!strstr(dir, "edje_external"));
   free(dir);
}
EFL_END_TEST

static unsigned int
_available_module_count(const char *name)
{
   const Eina_List *l;
   const char *module;
   unsigned int count = 0;

   EINA_LIST_FOREACH(edje_available_modules_get(), l, module)
     {
        if (!strcmp(module, name)) count++;
     }
   return count;
}

static Eina_Bool
_module_install(const char *name)
{
   char path[PATH_MAX];

   snprintf(path, sizeof(path), INSTALLED_MODULES_DIR "/%s/" MODULE_ARCH, name);
   if (!ecore_file_mkpath(path)) return EINA_FALSE;
   eina_strlcat(path, "/" INSTALLED_MODULE_NAME, sizeof(path));
   return ecore_file_cp(EDJE_TEST_MODULE_PATH, path);
}

/* The build tree only has the externals of the EFL: the ones of other projects
 * are installed, and those of the EFL that are installed are not for it. */
EFL_START_TEST(edje_test_module_installed_in_tree)
{
   Eina_Bool installed, loaded, missing_loaded;
   unsigned int third_party, elm, emotion;

   installed = _module_install("edje_test_third_party") && _module_install("elm");
   third_party = _available_module_count("edje_test_third_party");
   elm = _available_module_count("elm");
   emotion = _available_module_count("emotion");
   loaded = edje_module_load("edje_test_third_party");
   missing_loaded = edje_module_load("edje_test_missing");

   ecore_file_recursive_rm(INSTALLED_MODULES_DIR);

   fail_unless(installed);
   fail_unless(loaded);
   fail_if(missing_loaded);
   ck_assert_uint_eq(third_party, 1);
   ck_assert_uint_eq(elm, 1);
   ck_assert_uint_eq(emotion, 1);
}
EFL_END_TEST
#endif

void edje_test_edje(TCase *tc)
{
#ifndef EFL_STATIC
   tcase_add_test(tc, edje_test_module_load_in_tree);
   tcase_add_test(tc, edje_test_module_installed_in_tree);
#endif
   tcase_add_test(tc, edje_test_edje_init);
   tcase_add_test(tc, edje_test_load_simple_layout);
   tcase_add_test(tc, edje_test_edje_load);
   tcase_add_test(tc, edje_test_edje_reload);
#ifdef _STAT_VER_LINUX
   tcase_add_test(tc, edje_test_edje_reload_same_second);
#endif
   tcase_add_test(tc, edje_test_simple_layout_geometry);
   tcase_add_test(tc, edje_test_nested_part_geometry_pending_state);
   tcase_add_test(tc, edje_test_complex_layout);
   tcase_add_test(tc, edje_test_calculate_parens);
   tcase_add_test(tc, edje_test_access);
   tcase_add_test(tc, edje_test_combine_keywords);
   tcase_add_test(tc, edje_test_part_caching);
   tcase_add_test(tc, edje_test_virtual_file_entry);
   tcase_add_test(tc, edje_test_virtual_file_vector);
   tcase_add_test(tc, edje_test_virtual_file_embryo);
   tcase_add_test(tc, edje_test_virtual_file_lua);
   tcase_add_test(tc, edje_test_virtual_file_change);
   tcase_add_test(tc, edje_test_virtual_file_font);
   tcase_add_test(tc, edje_test_virtual_file_font_same_name);
   tcase_add_test(tc, edje_test_virtual_file_font_file_change);
   tcase_add_test(tc, edje_test_file_set_same_path_no_reload);
   tcase_add_test(tc, edje_test_file_set_rewritten_reloads);
   tcase_add_test(tc, edje_test_file_set_missing_fails_at_set);
   tcase_add_test(tc, edje_test_file_set_io_disabled_is_lazy);
   tcase_add_test(tc, edje_test_file_set_vpath_name);
   tcase_add_test(tc, edje_test_file_set_virtual_name_keeps_mmap);
   tcase_add_test(tc, edje_test_file_set_path_between_mmaps);
   tcase_add_test(tc, edje_test_mmap_set_same_file_no_reload);
   tcase_add_test(tc, edje_test_file_unload_reload);
   tcase_add_test(tc, edje_test_mmap_set_null_clears_name);
   tcase_add_test(tc, edje_test_mmap_unload_then_load);
}
