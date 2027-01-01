#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Eo.h>
#include <Eio.h>
#include <Ecore.h>
#include <Efl.h>
#include <Efl_Core.h>
#include <stdio.h>
#include <limits.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#ifdef _WIN32
# include <evil_private.h> /* mkdir */
#endif

#include "eio_suite.h"
#include "eio_test_common.h"

#ifndef NAME_MAX
# define NAME_MAX 255
#endif

/* Efl.Io.Model as an Efl.Sortable_Model: it puts its own listing in order,
 * and answers every key it can out of what the listing already read.
 *
 * Every case lists the same directory and only changes what the order is
 * asked to be. The listing is asynchronous, and a size or a time is read
 * afterwards by a worker, so each step runs the loop until the model has
 * stopped announcing changes.
 */

#define MAX_NAMES 512

static Eina_Tmpstr *test_dirname = NULL;
static Ecore_Timer *quiet_timer = NULL;
static unsigned int count_events = 0;

typedef struct _Fixture_Entry Fixture_Entry;
struct _Fixture_Entry
{
   const char *name;
   unsigned int size;
   Eina_Bool dir;
};

/* Sizes are all different, so that sorting by size has one answer, and the
 * names are the ones a plain strcmp and a reader disagree about. */
static const Fixture_Entry fixture[] = {
   { "page10.txt", 3, EINA_FALSE },
   { "page2.txt", 1, EINA_FALSE },
   { "Page1.txt", 2, EINA_FALSE },
   { "b.md", 5, EINA_FALSE },
   { "a.md", 4, EINA_FALSE },
   { "noext", 0, EINA_FALSE },
   { "zdir", 0, EINA_TRUE },
   { "Adir", 0, EINA_TRUE },
};

static void
_fixture_build(void)
{
   unsigned int i, j;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(fixture); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, fixture[i].name);

        if (fixture[i].dir)
          {
             fail_if(mkdir(path, 0700) != 0);
          }
        else
          {
             FILE *f = fopen(path, "wb");

             fail_if(!f);
             for (j = 0; j < fixture[i].size; j++) fputc('x', f);
             fclose(f);
          }
        eina_tmpstr_del(path);
     }
}

static void
_fixture_clean(void)
{
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(fixture); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, fixture[i].name);

        if (fixture[i].dir) rmdir(path);
        else unlink(path);
        eina_tmpstr_del(path);
     }
   rmdir(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}

static Eina_Bool
_quiet(void *data EINA_UNUSED)
{
   quiet_timer = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_count_changed(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   count_events++;
   /* Not done yet: a listing arrives in batches, and a size is read after
      the listing. Wait for the changes to stop instead of for the first. */
   if (quiet_timer) ecore_timer_del(quiet_timer);
   quiet_timer = ecore_timer_add(0.3, _quiet, NULL);
}

EFL_CALLBACKS_ARRAY_DEFINE(change_events,
                           { EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _count_changed },
                           { EFL_MODEL_EVENT_CHILDREN_CHANGED, _count_changed });

/* Runs the loop until the model has said nothing for a moment. Asking for the
 * count is what starts a listing. */
static void
_wait_quiet(Efl_Io_Model *model)
{
   Ecore_Timer *bail;

   efl_event_callback_array_add(model, change_events(), NULL);
   efl_model_children_count_get(model);

   if (quiet_timer) ecore_timer_del(quiet_timer);
   quiet_timer = ecore_timer_add(0.3, _quiet, NULL);
   bail = ecore_timer_add(10.0, _quiet, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(bail);
   if (quiet_timer)
     {
        ecore_timer_del(quiet_timer);
        quiet_timer = NULL;
     }

   efl_event_callback_array_del(model, change_events(), NULL);
}

typedef struct _Names Names;
struct _Names
{
   char name[MAX_NAMES][NAME_MAX];
   unsigned int count;
};

static Eina_Value
_slice_done(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Names *names = data;
   unsigned int i, len;
   Eo *child;

   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *filename = efl_model_property_get(child, "filename");
        char *str = eina_value_to_string(filename);

        fail_if(!str);
        fail_if(names->count >= MAX_NAMES);
        snprintf(names->name[names->count++], NAME_MAX, "%s", str);
        free(str);
        eina_value_free(filename);
     }

   ecore_main_loop_quit();
   return v;
}

/* The names of the children, in the order the model hands them out. */
static void
_names_get(Efl_Io_Model *model, Names *names)
{
   Eina_Future *f;

   names->count = 0;
   f = efl_model_children_slice_get(model, 0, efl_model_children_count_get(model));
   eina_future_then(f, _slice_done, names, NULL);
   ecore_main_loop_begin();
}

static void
_names_check(Efl_Io_Model *model, const char * const *expected, unsigned int count)
{
   Names *names = calloc(1, sizeof (Names));
   unsigned int i;

   fail_if(!names);
   _names_get(model, names);

   ck_assert_uint_eq(names->count, count);
   for (i = 0; i < count; i++)
     ck_assert_str_eq(names->name[i], expected[i]);

   free(names);
}

static Efl_Io_Model *
_model_new(Efl_Io_Listing_Content content)
{
   Efl_Io_Model *model;

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_filter_content_set(efl_added, content));
   fail_if(!model);

   _wait_quiet(model);
   ck_assert_uint_eq(efl_model_children_count_get(model), EINA_C_ARRAY_LENGTH(fixture) -
                     ((content == EFL_IO_LISTING_CONTENT_FILES_ONLY) ? 2 : 0));

   return model;
}

static void
_update(Efl_Io_Model *model)
{
   efl_sortable_model_sort_update(model);
   _wait_quiet(model);
}

/* sort_update for a key the listing cannot answer: it is read afterwards, and
 * the order is made again when it is known. */
static void
_update_with_stat(Efl_Io_Model *model)
{
   efl_sortable_model_sort_update(model);
   _wait_quiet(model);
}

EFL_START_TEST(efl_io_model_test_sort_is_sortable)
{
   Efl_Io_Model *model, *wrapped;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);

   ck_assert(efl_isa(model, EFL_SORTABLE_MODEL_INTERFACE));

   /* It orders itself, so nothing is made to order it from outside. */
   wrapped = efl_sorted_model_wrap(efl_main_loop_get(), model);
   ck_assert_ptr_eq(wrapped, model);
   efl_unref(wrapped);

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* Names compared the way a reader would: case is ignored and a run of digits
 * is the number it spells. */
EFL_START_TEST(efl_io_model_test_sort_by_name)
{
   static const char * const ascending[] = {
      "a.md", "Adir", "b.md", "noext", "Page1.txt", "page2.txt", "page10.txt", "zdir"
   };
   static const char * const descending[] = {
      "zdir", "page10.txt", "page2.txt", "Page1.txt", "noext", "b.md", "Adir", "a.md"
   };
   static const char * const bytes[] = {
      "Adir", "Page1.txt", "a.md", "b.md", "noext", "page10.txt", "page2.txt", "zdir"
   };
   Efl_Io_Model *model;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);

   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);
   _names_check(model, ascending, EINA_C_ARRAY_LENGTH(ascending));

   efl_sortable_model_sort_keys_clear(model);
   efl_sortable_model_sort_key_append(model, "filename", EINA_TRUE, EINA_TRUE);
   _update(model);
   _names_check(model, descending, EINA_C_ARRAY_LENGTH(descending));

   /* Not natural: what strcmp says, upper case before lower and 10 before 2. */
   efl_sortable_model_sort_keys_clear(model);
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_FALSE);
   _update(model);
   _names_check(model, bytes, EINA_C_ARRAY_LENGTH(bytes));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* The folders at the top and then alphabetical: the second key settles what
 * the first one ties. */
EFL_START_TEST(efl_io_model_test_sort_directories_first)
{
   static const char * const expected[] = {
      "Adir", "zdir", "a.md", "b.md", "noext", "Page1.txt", "page2.txt", "page10.txt"
   };
   Efl_Io_Model *model;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);

   efl_sortable_model_sort_key_append(model, "is_dir", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);
   _names_check(model, expected, EINA_C_ARRAY_LENGTH(expected));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

EFL_START_TEST(efl_io_model_test_sort_by_extension)
{
   /* A name without a dot has an empty extension, which comes first. */
   static const char * const expected[] = {
      "noext", "a.md", "b.md", "Page1.txt", "page2.txt", "page10.txt"
   };
   Efl_Io_Model *model;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_FILES_ONLY);

   efl_sortable_model_sort_key_append(model, "extension", EINA_FALSE, EINA_FALSE);
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);
   _names_check(model, expected, EINA_C_ARRAY_LENGTH(expected));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* A size is not in what readdir says: it is read by one walk over the
 * listing after the order was asked for, and the order is made again when
 * the walk is done. */
EFL_START_TEST(efl_io_model_test_sort_by_size)
{
   static const char * const ascending[] = {
      "noext", "page2.txt", "Page1.txt", "page10.txt", "a.md", "b.md"
   };
   static const char * const descending[] = {
      "b.md", "a.md", "page10.txt", "Page1.txt", "page2.txt", "noext"
   };
   Efl_Io_Model *model;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_FILES_ONLY);

   efl_sortable_model_sort_key_append(model, "size", EINA_FALSE, EINA_FALSE);
   _update_with_stat(model);
   _names_check(model, ascending, EINA_C_ARRAY_LENGTH(ascending));

   efl_sortable_model_sort_keys_clear(model);
   efl_sortable_model_sort_key_append(model, "size", EINA_TRUE, EINA_FALSE);
   /* What the walk read is kept: there is nothing left to wait for. */
   _update(model);
   _names_check(model, descending, EINA_C_ARRAY_LENGTH(descending));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

#ifndef _WIN32 /* symlink */
/* The size of a link is the one of the link, as ls shows it, and not of the
 * file it points to: a walk that followed it would put it with the file. */
EFL_START_TEST(efl_io_model_test_sort_link_is_not_followed)
{
   static const char * const ascending[] = { "link", "mid", "big" };
   static const Fixture_Entry files[] = {
      { "big", 10, EINA_FALSE },
      { "mid", 5, EINA_FALSE },
   };
   Eina_Tmpstr *link_path;
   Efl_Io_Model *model;
   unsigned int i, j;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(files); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, files[i].name);
        FILE *f = fopen(path, "wb");

        fail_if(!f);
        for (j = 0; j < files[i].size; j++) fputc('x', f);
        fclose(f);
        eina_tmpstr_del(path);
     }
   link_path = get_full_path(test_dirname, "link");
   fail_if(symlink("big", link_path) != 0);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname));
   fail_if(!model);
   _wait_quiet(model);
   ck_assert_uint_eq(efl_model_children_count_get(model), 3);

   efl_sortable_model_sort_key_append(model, "size", EINA_FALSE, EINA_FALSE);
   _update_with_stat(model);
   _names_check(model, ascending, EINA_C_ARRAY_LENGTH(ascending));

   efl_del(model);
   unlink(link_path);
   eina_tmpstr_del(link_path);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(files); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, files[i].name);

        unlink(path);
        eina_tmpstr_del(path);
     }
   rmdir(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}
EFL_END_TEST

static Eina_Value
_link_child_done(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **found = data;
   unsigned int i, len;
   Eo *child;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *filename = efl_model_property_get(child, "filename");
        char *str = eina_value_to_string(filename);

        if (str && !strcmp(str, "zlink")) *found = efl_ref(child);
        free(str);
        eina_value_free(filename);
     }

   ecore_main_loop_quit();
   return v;
}

/* A link is ordered as itself, so one to a directory is no directory to the
 * order. The property of the child is what stat answers, which follows the
 * link: the two differ, and the doc of the class says so. */
EFL_START_TEST(efl_io_model_test_sort_link_to_directory)
{
   static const char * const expected[] = { "adir", "bfile", "zlink" };
   Eina_Tmpstr *dir_path, *file_path, *link_path;
   Eo *found = NULL;
   Efl_Io_Model *model;
   Eina_Value *is_dir;
   Eina_Bool follows;
   double deadline;
   FILE *f;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   dir_path = get_full_path(test_dirname, "adir");
   file_path = get_full_path(test_dirname, "bfile");
   link_path = get_full_path(test_dirname, "zlink");
   fail_if(mkdir(dir_path, 0700) != 0);
   f = fopen(file_path, "wb");
   fail_if(!f);
   fclose(f);
   fail_if(symlink("adir", link_path) != 0);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname));
   fail_if(!model);
   _wait_quiet(model);
   ck_assert_uint_eq(efl_model_children_count_get(model), 3);

   efl_sortable_model_sort_key_append(model, "is_dir", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);
   _names_check(model, expected, EINA_C_ARRAY_LENGTH(expected));

   eina_future_then(efl_model_children_slice_get(model, 0, 3),
                    _link_child_done, &found, NULL);
   ecore_main_loop_begin();
   fail_if(!found);

   deadline = ecore_time_get() + 10.0;
   do
     {
        is_dir = efl_model_property_get(found, "is_dir");
        if (eina_value_type_get(is_dir) == EINA_VALUE_TYPE_BOOL) break;
        eina_value_free(is_dir);
        is_dir = NULL;
        ecore_main_loop_iterate();
     }
   while (ecore_time_get() < deadline);
   fail_if(!is_dir);
   fail_if(!eina_value_bool_get(is_dir, &follows));
   eina_value_free(is_dir);
   ck_assert_msg(follows, "the is_dir property of a link to a directory is false");

   efl_unref(found);
   efl_del(model);
   unlink(link_path);
   unlink(file_path);
   rmdir(dir_path);
   eina_tmpstr_del(link_path);
   eina_tmpstr_del(file_path);
   eina_tmpstr_del(dir_path);
   rmdir(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}
EFL_END_TEST
#endif

EFL_START_TEST(efl_io_model_test_sort_by_mtime)
{
   /* Oldest first, and not the order of the names, nor of the sizes. */
   static const char * const expected[] = {
      "page2.txt", "page10.txt", "noext", "Page1.txt", "b.md", "a.md"
   };
   Efl_Io_Model *model;
   unsigned int i;

   _fixture_build();

   /* Modification times that do not follow the names or the order the files
      were made in. */
   for (i = 0; i < EINA_C_ARRAY_LENGTH(expected); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, expected[i]);
        struct utimbuf times = { 1000000 + i * 100, 1000000 + i * 100 };

        fail_if(utime(path, &times) != 0);
        eina_tmpstr_del(path);
     }

   model = _model_new(EFL_IO_LISTING_CONTENT_FILES_ONLY);

   efl_sortable_model_sort_key_append(model, "mtime", EINA_FALSE, EINA_FALSE);
   _update_with_stat(model);
   _names_check(model, expected, EINA_C_ARRAY_LENGTH(expected));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* A key says what the order will be, and nothing is ordered before
 * sort_update: not by a half described order, and not by one that was
 * described and not applied. */
EFL_START_TEST(efl_io_model_test_sort_keys_describe_until_update)
{
   static const char * const descending[] = {
      "zdir", "page10.txt", "page2.txt", "Page1.txt", "noext", "b.md", "Adir", "a.md"
   };
   static const char * const ascending[] = {
      "a.md", "Adir", "b.md", "noext", "Page1.txt", "page2.txt", "page10.txt", "zdir"
   };
   Efl_Io_Model *model;
   unsigned int events;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);

   efl_sortable_model_sort_key_append(model, "filename", EINA_TRUE, EINA_TRUE);
   _update(model);
   _names_check(model, descending, EINA_C_ARRAY_LENGTH(descending));

   /* The reverse order, said but not applied: the children stay where they
      are. */
   efl_sortable_model_sort_keys_clear(model);
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _names_check(model, descending, EINA_C_ARRAY_LENGTH(descending));

   /* And applied, which says every index means another child although the
      count is the same. */
   efl_event_callback_array_add(model, change_events(), NULL);
   events = count_events;
   efl_sortable_model_sort_update(model);
   ck_assert_uint_eq(count_events, events + 1);
   efl_event_callback_array_del(model, change_events(), NULL);
   if (quiet_timer)
     {
        ecore_timer_del(quiet_timer);
        quiet_timer = NULL;
     }
   _names_check(model, ascending, EINA_C_ARRAY_LENGTH(ascending));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* No key left to order by: the children are presented in the order the model
 * has them, which is the last one it worked out. */
EFL_START_TEST(efl_io_model_test_sort_clear_keeps_the_order)
{
   static const char * const ascending[] = {
      "a.md", "Adir", "b.md", "noext", "Page1.txt", "page2.txt", "page10.txt", "zdir"
   };
   Efl_Io_Model *model;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);

   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);

   efl_sortable_model_sort_keys_clear(model);
   _update(model);
   _names_check(model, ascending, EINA_C_ARRAY_LENGTH(ascending));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* A property an entry knows nothing about counts as equal for every entry,
 * so the key after it settles the order. */
EFL_START_TEST(efl_io_model_test_sort_unknown_key_leaves_the_order_to_the_next)
{
   static const char * const ascending[] = {
      "a.md", "Adir", "b.md", "noext", "Page1.txt", "page2.txt", "page10.txt", "zdir"
   };
   Efl_Io_Model *model;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);

   efl_sortable_model_sort_key_append(model, "no-such-property", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);
   _names_check(model, ascending, EINA_C_ARRAY_LENGTH(ascending));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* An update with nothing to look at is not an error, and answers the same
 * way it does for a full one. */
EFL_START_TEST(efl_io_model_test_sort_empty_and_single)
{
   static const char * const only[] = { "one" };
   Efl_Io_Model *model;
   Eina_Tmpstr *path;
   FILE *f;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname));
   fail_if(!model);
   _wait_quiet(model);

   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);
   ck_assert_uint_eq(efl_model_children_count_get(model), 0);
   efl_del(model);

   path = get_full_path(test_dirname, "one");
   f = fopen(path, "wb");
   fail_if(!f);
   fclose(f);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname));
   fail_if(!model);
   _wait_quiet(model);

   efl_sortable_model_sort_key_append(model, "size", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);
   _names_check(model, only, 1);
   efl_del(model);

   unlink(path);
   eina_tmpstr_del(path);
   rmdir(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}
EFL_END_TEST

/* The order is asked for while the listing is still arriving in batches. It
 * is put off until somebody looks, and made again when the listing ends, so
 * what is left at the end is the whole directory in order. Names are
 * numbered without padding: ordered as text, 10 would come before 2. */
EFL_START_TEST(efl_io_model_test_sort_while_listing)
{
   enum { COUNT = 400 };
   Efl_Io_Model *model;
   Names *names;
   unsigned int i;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   for (i = 0; i < COUNT; i++)
     {
        char name[32];
        Eina_Tmpstr *path;
        FILE *f;

        snprintf(name, sizeof(name), "n%u", i);
        path = get_full_path(test_dirname, name);
        f = fopen(path, "wb");
        fail_if(!f);
        fclose(f);
        eina_tmpstr_del(path);
     }

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname));
   fail_if(!model);

   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   efl_sortable_model_sort_update(model);
   _wait_quiet(model);
   ck_assert_uint_eq(efl_model_children_count_get(model), COUNT);

   names = calloc(1, sizeof (Names));
   fail_if(!names);
   _names_get(model, names);
   ck_assert_uint_eq(names->count, COUNT);
   for (i = 0; i < COUNT; i++)
     {
        char expected[32];

        snprintf(expected, sizeof(expected), "n%u", i);
        ck_assert_str_eq(names->name[i], expected);
     }
   free(names);

   efl_del(model);

   for (i = 0; i < COUNT; i++)
     {
        char name[32];
        Eina_Tmpstr *path;

        snprintf(name, sizeof(name), "n%u", i);
        path = get_full_path(test_dirname, name);
        unlink(path);
        eina_tmpstr_del(path);
     }
   rmdir(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}
EFL_END_TEST

/* What a model told of its reorders: the children it moved, and whether the
 * names at the indices it says agree with what was there. */
typedef struct _Reorder Reorder;
struct _Reorder
{
   unsigned int events, reorders, counts;
   unsigned int moved[64];
   unsigned int index, len;
};

static void
_reorder_batch(void *data, const Efl_Event *ev)
{
   Reorder *heard = data;
   const Eina_Slice *steps = ev->info;
   const Efl_Model_Children_Step *step = steps->mem;

   heard->events++;
   if (!step->moved.len) return;

   heard->reorders++;
   ck_assert_uint_eq(EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step), 1);
   heard->index = step->index;
   heard->len = EINA_SLICE_COUNT(step->moved, unsigned int);
   ck_assert_uint_le(heard->len, EINA_C_ARRAY_LENGTH(heard->moved));
   memcpy(heard->moved, step->moved.mem, step->moved.len);
}

static void
_reorder_count(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Reorder *heard = data;

   heard->counts++;
}

static void
_reorder_watch(Efl_Io_Model *model, Reorder *heard)
{
   memset(heard, 0, sizeof (*heard));
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _reorder_batch, heard);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _reorder_count, heard);
}

static void
_moved_check(const Names *before, const Names *after, const Reorder *heard)
{
   unsigned int i;

   ck_assert_uint_eq(after->count, before->count);
   ck_assert_uint_le(heard->index + heard->len, before->count);
   for (i = 0; i < before->count; i++)
     {
        unsigned int now = i;

        if ((i >= heard->index) && (i < (heard->index + heard->len)))
          now = heard->moved[i - heard->index];
        ck_assert_str_eq(after->name[now], before->name[i]);
     }
}

/* A new order is one reorder that says where each child went, and no count:
 * the number of them is the same. */
EFL_START_TEST(efl_io_model_test_sort_tells_one_reorder)
{
   Efl_Io_Model *model;
   Names *before, *after;
   Reorder heard;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);
   before = calloc(1, sizeof (Names));
   after = calloc(1, sizeof (Names));
   fail_if(!before || !after);

   _names_get(model, before);
   _reorder_watch(model, &heard);
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   efl_sortable_model_sort_update(model);
   ck_assert_uint_eq(heard.reorders, 1);
   ck_assert_uint_eq(heard.counts, 0);
   _names_get(model, after);
   _moved_check(before, after, &heard);

   // The same order again moves nothing, and tells nothing
   efl_sortable_model_sort_update(model);
   ck_assert_uint_eq(heard.events, 1);

   *before = *after;
   efl_sortable_model_sort_keys_clear(model);
   efl_sortable_model_sort_key_append(model, "filename", EINA_TRUE, EINA_TRUE);
   efl_sortable_model_sort_update(model);
   _names_get(model, after);
   _moved_check(before, after, &heard);

   free(before);
   free(after);
   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

static void
_reorder_again(void *data EINA_UNUSED, const Efl_Event *ev)
{
   const Eina_Slice *steps = ev->info;
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int *done = data;

   if (!step->moved.len || (*done)++) return;
   efl_sortable_model_sort_keys_clear(ev->object);
   efl_sortable_model_sort_key_append(ev->object, "filename", EINA_TRUE, EINA_TRUE);
   efl_sortable_model_sort_update(ev->object);
}

/* An order asked for from the handler of a reorder comes after it, as another
 * one, and not inside it. */
EFL_START_TEST(efl_io_model_test_sort_from_a_batch)
{
   static const char * const descending[] = {
      "zdir", "page10.txt", "page2.txt", "Page1.txt", "noext", "b.md", "Adir", "a.md"
   };
   Efl_Io_Model *model;
   Reorder heard;
   unsigned int done = 0;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _reorder_again, &done);
   _reorder_watch(model, &heard);

   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   efl_sortable_model_sort_update(model);
   _wait_quiet(model);
   ck_assert_uint_eq(heard.reorders, 2);
   _names_check(model, descending, EINA_C_ARRAY_LENGTH(descending));

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

typedef struct _Listing_Ask Listing_Ask;
struct _Listing_Ask
{
   Names *names;      /* what a slice asked while listing was answered */
   unsigned int asked, answered;
   unsigned int at[2]; /* where the rows asked for went since */
   Eina_Bool reordered_first;
   Reorder heard;
};

static Eina_Value
_listing_slice_done(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Listing_Ask *ask = data;
   unsigned int i, len;
   Eo *child;

   ask->answered++;
   ask->reordered_first = !!ask->heard.reorders;
   ask->names->count = 0;
   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *filename = efl_model_property_get(child, "filename");
        char *str = eina_value_to_string(filename);

        snprintf(ask->names->name[ask->names->count++], NAME_MAX, "%s", str);
        free(str);
        eina_value_free(filename);
     }

   return v;
}

static void
_listing_batch(void *data, const Efl_Event *ev)
{
   Listing_Ask *ask = data;
   const Eina_Slice *steps = ev->info;
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int i;

   if (ask->asked)
     {
        for (i = 0; i < 2; i++)
          {
             ask->at[i] = efl_model_children_steps_index_follow(steps, ask->at[i]);
          }
        return;
     }
   if (step->moved.len || (efl_model_children_count_get(ev->object) < 2)) return;
   ask->asked++;
   ask->at[0] = 0;
   ask->at[1] = 1;
   eina_future_then(efl_model_children_slice_get(ev->object, 0, 2),
                    _listing_slice_done, ask, NULL);
}

/* Whether the directory lists its first two files, named n<number>, in
 * descending order. The order of a listing is the filesystem's: tmpfs may
 * list the newest file first, ext4 goes by a hash of the name. */
static Eina_Bool
_listed_descending(const char *dirname)
{
   Eina_File_Direct_Info *info;
   Eina_Iterator *it;
   int first = -1, second = -1;

   it = eina_file_direct_ls(dirname);
   fail_if(!it);
   EINA_ITERATOR_FOREACH(it, info)
     {
        int n = atoi(info->path + info->name_start + 1);

        if (first >= 0)
          {
             second = n;
             break;
          }
        first = n;
     }
   eina_iterator_free(it);
   fail_if(second < 0);

   return first > second;
}

/* A slice asked for while the listing is out of order is answered with the
 * rows asked for, after the reorder that moved them. */
EFL_START_TEST(efl_io_model_test_sort_slice_while_listing)
{
   Listing_Ask ask = { 0 };
   Efl_Io_Model *model;
   Eina_Tmpstr *path;
   unsigned int i;
   Eina_Bool descending;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);
   for (i = 0; i < 40; i++)
     {
        char name[32];
        FILE *f;

        snprintf(name, sizeof(name), "n%u", i);
        path = get_full_path(test_dirname, name);
        f = fopen(path, "wb");
        fail_if(!f);
        fclose(f);
        eina_tmpstr_del(path);
     }

   // The order asked for is not the one the listing arrives in
   descending = !_listed_descending(test_dirname);

   ask.names = calloc(1, sizeof (Names));
   fail_if(!ask.names);
   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname));
   fail_if(!model);
   efl_sortable_model_sort_key_append(model, "filename", descending, EINA_TRUE);
   efl_sortable_model_sort_update(model);
   _reorder_watch(model, &ask.heard);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _listing_batch, &ask);
   _wait_quiet(model);

   ck_assert_uint_eq(ask.answered, 1);
   ck_assert(ask.reordered_first);
   ck_assert_uint_eq(ask.names->count, 2);
   // The ones that were at 0 and 1, wherever the order took them
   {
      Names *after = calloc(1, sizeof (Names));

      fail_if(!after);
      _names_get(model, after);
      ck_assert_uint_ge(ask.heard.reorders, 1);
      ck_assert_uint_eq(after->count, 40);
      for (i = 0; i < 40; i++)
        {
           char name[32];

           snprintf(name, sizeof(name), "n%u", descending ? 39 - i : i);
           ck_assert_str_eq(after->name[i], name);
        }
      ck_assert_str_eq(ask.names->name[0], after->name[ask.at[0]]);
      ck_assert_str_eq(ask.names->name[1], after->name[ask.at[1]]);
      free(after);
   }

   free(ask.names);
   efl_del(model);
   for (i = 0; i < 40; i++)
     {
        char name[32];

        snprintf(name, sizeof(name), "n%u", i);
        path = get_full_path(test_dirname, name);
        unlink(path);
        eina_tmpstr_del(path);
     }
   rmdir(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}
EFL_END_TEST

/* A model that goes with keys that were described and never applied, or
 * applied and then replaced, leaves nothing behind. This is for valgrind. */
EFL_START_TEST(efl_io_model_test_sort_keys_are_released)
{
   Efl_Io_Model *model;

   _fixture_build();
   model = _model_new(EFL_IO_LISTING_CONTENT_ALL);

   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   _update(model);
   efl_sortable_model_sort_key_append(model, "size", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_keys_clear(model);
   efl_sortable_model_sort_key_append(model, "extension", EINA_FALSE, EINA_FALSE);

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

void
efl_io_model_test_sort(TCase *tc)
{
   tcase_add_test(tc, efl_io_model_test_sort_is_sortable);
   tcase_add_test(tc, efl_io_model_test_sort_by_name);
   tcase_add_test(tc, efl_io_model_test_sort_directories_first);
   tcase_add_test(tc, efl_io_model_test_sort_by_extension);
   tcase_add_test(tc, efl_io_model_test_sort_by_size);
#ifndef _WIN32
   tcase_add_test(tc, efl_io_model_test_sort_link_is_not_followed);
   tcase_add_test(tc, efl_io_model_test_sort_link_to_directory);
#endif
   tcase_add_test(tc, efl_io_model_test_sort_by_mtime);
   tcase_add_test(tc, efl_io_model_test_sort_keys_describe_until_update);
   tcase_add_test(tc, efl_io_model_test_sort_clear_keeps_the_order);
   tcase_add_test(tc, efl_io_model_test_sort_unknown_key_leaves_the_order_to_the_next);
   tcase_add_test(tc, efl_io_model_test_sort_empty_and_single);
   tcase_add_test(tc, efl_io_model_test_sort_while_listing);
   tcase_add_test(tc, efl_io_model_test_sort_keys_are_released);
   tcase_add_test(tc, efl_io_model_test_sort_tells_one_reorder);
   tcase_add_test(tc, efl_io_model_test_sort_from_a_batch);
   tcase_add_test(tc, efl_io_model_test_sort_slice_while_listing);
}
