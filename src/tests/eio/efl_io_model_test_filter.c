#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Eo.h>
#include <Eio.h>
#include <Ecore.h>
#include <Efl.h>
#include <stdio.h>
#include <sys/stat.h>
#include <unistd.h>
#include <stdarg.h>

#ifdef _WIN32
# include <evil_private.h> /* mkdir */
#endif

#include "eio_suite.h"
#include "eio_test_common.h"

/* Which entries an Efl.Io.Model decides to have as children.
 *
 * Every case here builds the same directory and only changes what the model
 * was asked to keep, so what is being tested is the decision and nothing
 * else. The listing is asynchronous, so each test runs the loop until the
 * model says it has finished counting.
 */

static Eina_Tmpstr *test_dirname = NULL;
static unsigned int counted = 0;

static const char *entries_files[] = { "alpha.txt", "beta.txt", "gamma.md", ".hidden.txt" };
static const char *entries_dirs[] = { "one", ".hiddendir" };

static void
_fixture_build(void)
{
   unsigned int i;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   for (i = 0; i < sizeof(entries_dirs) / sizeof(entries_dirs[0]); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, entries_dirs[i]);

        fail_if(mkdir(path, 0700) != 0);
        eina_tmpstr_del(path);
     }

   for (i = 0; i < sizeof(entries_files) / sizeof(entries_files[0]); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, entries_files[i]);
        FILE *f = fopen(path, "wb");

        fail_if(!f);
        fclose(f);
        eina_tmpstr_del(path);
     }
}

static void
_fixture_clean(void)
{
   unsigned int i;

   for (i = 0; i < sizeof(entries_files) / sizeof(entries_files[0]); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, entries_files[i]);

        unlink(path);
        eina_tmpstr_del(path);
     }
   for (i = 0; i < sizeof(entries_dirs) / sizeof(entries_dirs[0]); i++)
     {
        Eina_Tmpstr *path = get_full_path(test_dirname, entries_dirs[i]);

        rmdir(path);
        eina_tmpstr_del(path);
     }
   rmdir(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}

static Eina_Array *
_patterns(const char *first, ...)
{
   Eina_Array *a = eina_array_new(2);
   const char *p = first;
   va_list ap;

   va_start(ap, first);
   while (p)
     {
        eina_array_push(a, p);
        p = va_arg(ap, const char *);
     }
   va_end(ap);

   return a;
}

static Ecore_Timer *settle_timer = NULL;

static Eina_Bool
_settled(void *data EINA_UNUSED)
{
   settle_timer = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_count_changed(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   /* Not done yet: a listing arrives in batches, and quitting on the first
      one would count part of a directory. Wait for the changes to stop
      instead of for the first of them. */
   if (settle_timer) ecore_timer_del(settle_timer);
   settle_timer = ecore_timer_add(0.2, _settled, NULL);
}

static Eina_Bool
_give_up(void *data EINA_UNUSED)
{
   /* A model that filtered everything out never reports a count change,
      which is a legitimate answer rather than a hang. */
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Lets the model list, then answers how many children it kept.
 *
 * Asking for the count is what starts the listing; it reads zero until the
 * worker thread has been round, and then climbs as batches arrive. The answer
 * is the one after it has stopped climbing. */
static unsigned int
_kept(Efl_Io_Model *model)
{
   Ecore_Timer *bail;

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _count_changed, NULL);
   efl_model_children_count_get(model);

   bail = ecore_timer_add(5.0, _give_up, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(bail);
   if (settle_timer)
     {
        ecore_timer_del(settle_timer);
        settle_timer = NULL;
     }

   efl_event_callback_del(model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                          _count_changed, NULL);

   counted = efl_model_children_count_get(model);
   return counted;
}

EFL_START_TEST(efl_io_model_test_filter_defaults)
{
   Efl_Io_Model *model;

   _fixture_build();

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname));
   fail_if(!model);

   /* Nothing asked for, so nothing filtered: four files and two directories. */
   ck_assert_int_eq(efl_io_model_hidden_files_visible_get(model), EINA_TRUE);
   ck_assert_int_eq(efl_io_model_filter_content_get(model), EFL_IO_LISTING_CONTENT_ALL);
   ck_assert_ptr_eq(efl_io_model_filter_patterns_get(model), NULL);
   ck_assert_int_eq(_kept(model), 6);

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

EFL_START_TEST(efl_io_model_test_filter_hidden)
{
   Efl_Io_Model *model;

   _fixture_build();

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_io_model_hidden_files_visible_set(efl_added, EINA_FALSE));
   fail_if(!model);

   ck_assert_int_eq(efl_io_model_hidden_files_visible_get(model), EINA_FALSE);
   /* The dot file and the dot directory both go. */
   ck_assert_int_eq(_kept(model), 4);

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

EFL_START_TEST(efl_io_model_test_filter_content)
{
   Efl_Io_Model *model;

   _fixture_build();

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_io_model_filter_content_set(efl_added,
                                                       EFL_IO_LISTING_CONTENT_DIRECTORIES_ONLY));
   fail_if(!model);
   ck_assert_int_eq(_kept(model), 2);
   efl_del(model);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_io_model_filter_content_set(efl_added,
                                                       EFL_IO_LISTING_CONTENT_FILES_ONLY));
   fail_if(!model);
   ck_assert_int_eq(_kept(model), 4);
   efl_del(model);

   _fixture_clean();
}
EFL_END_TEST

EFL_START_TEST(efl_io_model_test_filter_pattern)
{
   Efl_Io_Model *model;
   Eina_Array *patterns;

   _fixture_build();

   patterns = _patterns("*.txt", NULL);
   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_io_model_filter_patterns_set(efl_added, patterns));
   fail_if(!model);
   eina_array_free(patterns);

   ck_assert_int_eq(eina_array_count(efl_io_model_filter_patterns_get(model)), 1);

   /* Three .txt files -- and both directories, which a pattern does not
      apply to, so that a model can still be navigated. */
   ck_assert_int_eq(_kept(model), 5);
   efl_del(model);

   /* An entry matching any one of them is kept, which is what a chooser's
      "Images (*.png *.jpg)" row needs and a single glob cannot say. */
   patterns = _patterns("*.txt", "*.md", NULL);
   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_io_model_filter_patterns_set(efl_added, patterns));
   fail_if(!model);
   eina_array_free(patterns);

   ck_assert_int_eq(eina_array_count(efl_io_model_filter_patterns_get(model)), 2);
   /* The three .txt, gamma.md, and both directories. */
   ck_assert_int_eq(_kept(model), 6);
   efl_del(model);

   _fixture_clean();
}
EFL_END_TEST

/* The criteria combine with AND, so each one only ever removes more. */
EFL_START_TEST(efl_io_model_test_filter_combined)
{
   Efl_Io_Model *model;
   Eina_Array *patterns;

   _fixture_build();
   patterns = _patterns("*.txt", NULL);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_io_model_filter_patterns_set(efl_added, patterns),
                       efl_io_model_hidden_files_visible_set(efl_added, EINA_FALSE),
                       efl_io_model_filter_content_set(efl_added,
                                                       EFL_IO_LISTING_CONTENT_FILES_ONLY));
   fail_if(!model);

   eina_array_free(patterns);

   /* alpha.txt and beta.txt: .hidden.txt is hidden, gamma.md does not match,
      and the directories are excluded by content. */
   ck_assert_int_eq(_kept(model), 2);

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

static int callback_calls = 0;

/* Note this runs in the listing thread. It touches nothing but its
 * arguments and a plain int, which is the whole contract. */
static Eina_Bool
_keep_gamma(void *data EINA_UNUSED, const char *path EINA_UNUSED,
            const char *name, Efl_Io_Entry_Type type EINA_UNUSED)
{
   callback_calls++;
   return name && !strncmp(name, "gamma", 5);
}

EFL_START_TEST(efl_io_model_test_filter_callback)
{
   Efl_Io_Model *model;

   _fixture_build();
   callback_calls = 0;

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_io_model_children_filter_set(efl_added, NULL, _keep_gamma, NULL));
   fail_if(!model);

   ck_assert_int_eq(_kept(model), 1);
   /* Asked about every entry, since nothing else refused any of them first. */
   ck_assert_int_eq(callback_calls, 6);

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* The declarative criteria run first, so the callback is never asked about
 * entries they already refused. That ordering is the reason they exist:
 * the cheap test comes before the expensive one. */
EFL_START_TEST(efl_io_model_test_filter_callback_runs_last)
{
   Efl_Io_Model *model;

   _fixture_build();
   callback_calls = 0;

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_io_model_filter_content_set(efl_added,
                                                       EFL_IO_LISTING_CONTENT_DIRECTORIES_ONLY),
                       efl_io_model_children_filter_set(efl_added, NULL, _keep_gamma, NULL));
   fail_if(!model);

   ck_assert_int_eq(_kept(model), 0);
   ck_assert_int_eq(callback_calls, 2);

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

static int monitor_added = 0;

static void
_children_added_cb(void *data EINA_UNUSED, const Efl_Event *ev)
{
   const Eina_Slice *slice = ev->info;
   const Efl_Model_Children_Step *step = slice->mem;
   unsigned int i, added = 0;

   for (i = 0; i < EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step); i++)
     {
        added += step[i].added;
     }
   if (!added) return;
   monitor_added += added;
   ecore_main_loop_quit();
}

/* A file that turns up after the listing is decided the same way. The
 * monitor reports it on the main loop rather than in the worker thread, so
 * this is the other half of the same chain -- and it is easy for one to be
 * wired and the other forgotten. */
EFL_START_TEST(efl_io_model_test_filter_monitor)
{
   Efl_Io_Model *model;
   Eina_Tmpstr *kept, *refused;
   Ecore_Timer *bail;
   FILE *f;

   _fixture_build();
   monitor_added = 0;

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_hidden_files_visible_set(efl_added, EINA_FALSE));
   fail_if(!model);

   ck_assert_int_eq(_kept(model), 4);

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _children_added_cb, NULL);

   /* A dot file, which the model was told not to list. */
   refused = get_full_path(test_dirname, ".appeared.txt");
   f = fopen(refused, "wb");
   fail_if(!f);
   fclose(f);

   bail = ecore_timer_add(2.0, _give_up, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(bail);

   ck_assert_int_eq(monitor_added, 0);
   ck_assert_int_eq(efl_model_children_count_get(model), 4);

   /* And one it was. */
   kept = get_full_path(test_dirname, "appeared.txt");
   f = fopen(kept, "wb");
   fail_if(!f);
   fclose(f);

   bail = ecore_timer_add(3.0, _give_up, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(bail);

   ck_assert_int_eq(monitor_added, 1);
   ck_assert_int_eq(efl_model_children_count_get(model), 5);

   efl_del(model);
   unlink(kept);
   unlink(refused);
   eina_tmpstr_del(kept);
   eina_tmpstr_del(refused);
   _fixture_clean();
}
EFL_END_TEST

/* The filters are construction-only, and that is enforced rather than merely
 * documented. It has to be: the listing thread reads these while it runs, so
 * a setter that took effect afterwards would be freeing a string out from
 * under an fnmatch, or a callback's data out from under a call.
 *
 * A refused set leaves the value alone. */
EFL_START_TEST(efl_io_model_test_filter_is_construction_only)
{
   Efl_Io_Model *model;
   Eina_Array *patterns, *other;
   char *path;

   _fixture_build();
   patterns = _patterns("*.txt", NULL);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_filter_patterns_set(efl_added, patterns),
                   efl_io_model_filter_content_set(efl_added,
                                                   EFL_IO_LISTING_CONTENT_FILES_ONLY),
                   efl_io_model_hidden_files_visible_set(efl_added, EINA_FALSE));
   fail_if(!model);

   eina_array_free(patterns);

   other = _patterns("*.md", NULL);
   EXPECT_ERROR_START;
   efl_io_model_filter_patterns_set(model, other);
   EXPECT_ERROR_END;
   eina_array_free(other);
   ck_assert_int_eq(eina_array_count(efl_io_model_filter_patterns_get(model)), 1);

   EXPECT_ERROR_START;
   efl_io_model_filter_content_set(model, EFL_IO_LISTING_CONTENT_DIRECTORIES_ONLY);
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_io_model_filter_content_get(model),
                    EFL_IO_LISTING_CONTENT_FILES_ONLY);

   EXPECT_ERROR_START;
   efl_io_model_hidden_files_visible_set(model, EINA_TRUE);
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_io_model_hidden_files_visible_get(model), EINA_FALSE);

   EXPECT_ERROR_START;
   efl_io_model_path_set(model, "/tmp");
   EXPECT_ERROR_END;
   // The model keeps its path sanitized, and TMPDIR may not be
   path = eina_file_path_sanitize(test_dirname);
   ck_assert_str_eq(efl_io_model_path_get(model), path);
   free(path);

   /* And what it was told at construction is what it lists. */
   ck_assert_int_eq(_kept(model), 2);

   efl_del(model);
   _fixture_clean();
}
EFL_END_TEST

/* A directory created after the listing has to be treated as a directory.
 *
 * The monitor event distinguishes a created directory from a created file, so
 * there is nothing to guess -- and the three ways it matters are exactly the
 * three the initial listing already gets right, which is why they are checked
 * together here.
 *
 * Created folders disappearing from a directories-only model is the
 * fileselector "New Folder" case. */
static Eina_Bool
_mkdir_and_wait(const char *name)
{
   Eina_Tmpstr *path = get_full_path(test_dirname, name);
   Ecore_Timer *bail;
   Eina_Bool made;

   made = (mkdir(path, 0700) == 0);
   eina_tmpstr_del(path);
   if (!made) return EINA_FALSE;

   bail = ecore_timer_add(3.0, _give_up, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(bail);

   return EINA_TRUE;
}

/* The model goes while its listing is still running.
 *
 * The filter runs in the eio worker, which is the whole point of it -- an
 * entry it refuses is never gathered, never stat()ed and never turned into
 * an object. That worker reads the filter and the data of the caller that
 * comes with it, and the model that owns them can be told to go at any
 * moment: closing a file chooser on a big directory is exactly that.
 *
 * The first call of the filter takes its time and the model is deleted while
 * it is inside. When it wakes up the caller's data must not have been given
 * back yet: it is the filter's own, and about to be read. valgrind and the
 * address sanitiser see the same thing as a read of freed memory.
 */
#define FILTER_OWNED_STRING "the caller's own"

/* Written by the worker, read by the loop: only ever compared against zero,
   but not to be kept in a register. */
static volatile int filter_calls = 0;
static volatile int filter_used_after_release = 0;
static volatile int filter_data_freed = 0;

static Eina_Bool
_slow_filter_cb(void *data EINA_UNUSED, const char *path EINA_UNUSED,
                const char *name EINA_UNUSED, Efl_Io_Entry_Type type EINA_UNUSED)
{
   usleep((filter_calls++ == 0) ? 20000 : 50);
   if (filter_data_freed) filter_used_after_release++;
   return EINA_TRUE;
}

static void
_filter_data_free_cb(void *data)
{
   filter_data_freed++;
   free(data);
}

EFL_START_TEST(efl_io_model_test_filter_outlives_the_model)
{
   Efl_Io_Model *model;
   char path[PATH_MAX];
   unsigned int i;
   char *owned;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   for (i = 0; i < 2000; i++)
     {
        FILE *f;

        snprintf(path, sizeof(path), "%s/entry_%04u.txt", test_dirname, i);
        f = fopen(path, "w");
        fail_if(!f);
        fclose(f);
     }

   filter_calls = 0;
   filter_used_after_release = 0;
   filter_data_freed = 0;
   owned = strdup(FILTER_OWNED_STRING);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_children_filter_set(efl_added, owned,
                                                    _slow_filter_cb,
                                                    _filter_data_free_cb));
   fail_if(!model);

   /* Asking how many children there are is what starts the listing -- the
      first ask only stats the directory, so this keeps asking until the
      worker is running and the filter says so. */
   {
      double deadline = ecore_time_get() + 10.0;

      while (!filter_calls && (ecore_time_get() < deadline))
        {
           efl_model_children_count_get(model);
           ecore_main_loop_iterate();
        }
   }
   ck_assert_int_gt(filter_calls, 0);

   /* And away it goes, with the worker in the middle of two thousand
      entries. */
   efl_del(model);

   /* Long enough for the worker to finish and for ecore to hand its
      thread-local data back to the loop, which is where the filter's last
      reference goes. */
   {
      double deadline = ecore_time_get() + 10.0;

      while (!filter_data_freed && (ecore_time_get() < deadline))
        ecore_main_loop_iterate();

      /* A model that gave the data back at once has not been caught yet: the
         worker is still asleep in its first call. */
      while (ecore_thread_active_get() && (ecore_time_get() < deadline))
        ecore_main_loop_iterate();
   }

   /* The caller's data came back exactly once, and not before the worker was
      done with it. */
   ck_assert_int_eq(filter_data_freed, 1);
   ck_assert_int_eq(filter_used_after_release, 0);

   for (i = 0; i < 2000; i++)
     {
        snprintf(path, sizeof(path), "%s/entry_%04u.txt", test_dirname, i);
        unlink(path);
     }
   _fixture_clean();
}
EFL_END_TEST

/* A child model reads its parent's filter, so it holds a reference to it and
   may outlive the parent. */
static Efl_Io_Model *held_child = NULL;

static Eina_Value
_first_child_cb(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   unsigned int i, len;
   Eo *target = NULL;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        held_child = efl_ref(target);
        break;
     }

   ecore_main_loop_quit();
   return v;
}

static Eina_Value
_first_child_failed(Eo *o EINA_UNUSED, void *data EINA_UNUSED, Eina_Error err)
{
   ecore_main_loop_quit();
   return eina_value_error_init(err);
}

EFL_START_TEST(efl_io_model_test_filter_child_outlives_parent)
{
   Efl_Io_Model *model;
   char *owned;

   _fixture_build();

   filter_used_after_release = 0;
   filter_data_freed = 0;
   held_child = NULL;
   owned = strdup(FILTER_OWNED_STRING);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_children_filter_set(efl_added, owned,
                                                    _slow_filter_cb,
                                                    _filter_data_free_cb));
   fail_if(!model);
   ck_assert_int_eq(_kept(model), 6);

   efl_future_then(model, efl_model_children_slice_get(model, 0, 1),
                   .success_type = EINA_VALUE_TYPE_ARRAY,
                   .success = _first_child_cb,
                   .error = _first_child_failed);
   ecore_main_loop_begin();
   ck_assert_ptr_ne(held_child, NULL);

   /* The parent goes; the child is still here and still answers, off the
      filter they share. */
   efl_del(model);
   ck_assert_int_eq(filter_data_freed, 0);
   ck_assert_int_eq(efl_io_model_hidden_files_visible_get(held_child), EINA_TRUE);

   efl_unref(held_child);
   held_child = NULL;

   {
      double deadline = ecore_time_get() + 10.0;

      while (!filter_data_freed && (ecore_time_get() < deadline))
        ecore_main_loop_iterate();
   }
   /* And the caller's data comes back once, when the last of them is done. */
   ck_assert_int_eq(filter_data_freed, 1);

   _fixture_clean();
}
EFL_END_TEST

/* The filter may be said more than once while the model is made, and the last
 * one wins. What an earlier one was given has no reader, so it goes back to
 * its owner at once: it is not held until the model goes, and not lost. */
#define FILTER_FREED_MAX 4
static void *filter_freed_data[FILTER_FREED_MAX];
static unsigned int filter_freed_count = 0;

static Eina_Bool
_keep_nothing(void *data EINA_UNUSED, const char *path EINA_UNUSED,
              const char *name EINA_UNUSED, Efl_Io_Entry_Type type EINA_UNUSED)
{
   return EINA_FALSE;
}

static void
_filter_data_record_cb(void *data)
{
   if (filter_freed_count < FILTER_FREED_MAX)
     filter_freed_data[filter_freed_count] = data;
   filter_freed_count++;
}

EFL_START_TEST(efl_io_model_test_filter_set_twice)
{
   Efl_Io_Model *model;
   int first = 1, second = 2;
   double deadline;

   _fixture_build();
   filter_freed_count = 0;

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_children_filter_set(efl_added, &first, _keep_nothing,
                                                    _filter_data_record_cb),
                   efl_io_model_children_filter_set(efl_added, &second, _keep_gamma,
                                                    _filter_data_record_cb));
   fail_if(!model);

   /* The first came back before the model was even made. */
   ck_assert_uint_eq(filter_freed_count, 1);
   ck_assert_ptr_eq(filter_freed_data[0], &first);

   /* The second is the one that filters, and is kept for as long as it does. */
   ck_assert_int_eq(_kept(model), 1);
   ck_assert_uint_eq(filter_freed_count, 1);

   efl_del(model);
   deadline = ecore_time_get() + 10.0;
   while ((filter_freed_count < 2) && (ecore_time_get() < deadline))
     ecore_main_loop_iterate();
   ck_assert_uint_eq(filter_freed_count, 2);
   ck_assert_ptr_eq(filter_freed_data[1], &second);

   _fixture_clean();
}
EFL_END_TEST

EFL_START_TEST(efl_io_model_test_filter_monitor_directory)
{
   Efl_Io_Model *model;
   Eina_Tmpstr *made;
   Eina_Array *patterns = NULL;

   /* Kept by directories_only. */
   _fixture_build();
   monitor_added = 0;
   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_filter_content_set(efl_added,
                                                   EFL_IO_LISTING_CONTENT_DIRECTORIES_ONLY));
   fail_if(!model);
   ck_assert_int_eq(_kept(model), 2);

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _children_added_cb, NULL);
   fail_if(!_mkdir_and_wait("created"));
   ck_assert_int_eq(monitor_added, 1);
   ck_assert_int_eq(efl_model_children_count_get(model), 3);
   efl_del(model);

   made = get_full_path(test_dirname, "created");
   rmdir(made);
   eina_tmpstr_del(made);

   /* Exempt from the glob, the same as a directory found by the listing. */
   monitor_added = 0;
   patterns = _patterns("*.txt", NULL);
   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_filter_patterns_set(efl_added, patterns));
   fail_if(!model);
   ck_assert_int_eq(_kept(model), 5);

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _children_added_cb, NULL);
   fail_if(!_mkdir_and_wait("created"));
   ck_assert_int_eq(monitor_added, 1);
   efl_del(model);

   eina_array_free(patterns);

   made = get_full_path(test_dirname, "created");
   rmdir(made);
   eina_tmpstr_del(made);

   /* And refused by files_only. */
   monitor_added = 0;
   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, test_dirname),
                   efl_io_model_filter_content_set(efl_added,
                                                   EFL_IO_LISTING_CONTENT_FILES_ONLY));
   fail_if(!model);
   ck_assert_int_eq(_kept(model), 4);

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _children_added_cb, NULL);
   fail_if(!_mkdir_and_wait("created"));
   ck_assert_int_eq(monitor_added, 0);
   ck_assert_int_eq(efl_model_children_count_get(model), 4);
   efl_del(model);

   made = get_full_path(test_dirname, "created");
   rmdir(made);
   eina_tmpstr_del(made);

   _fixture_clean();
}
EFL_END_TEST

void
efl_io_model_test_filter(TCase *tc)
{
   tcase_add_test(tc, efl_io_model_test_filter_defaults);
   tcase_add_test(tc, efl_io_model_test_filter_hidden);
   tcase_add_test(tc, efl_io_model_test_filter_content);
   tcase_add_test(tc, efl_io_model_test_filter_pattern);
   tcase_add_test(tc, efl_io_model_test_filter_combined);
   tcase_add_test(tc, efl_io_model_test_filter_callback);
   tcase_add_test(tc, efl_io_model_test_filter_callback_runs_last);
   tcase_add_test(tc, efl_io_model_test_filter_monitor);
   tcase_add_test(tc, efl_io_model_test_filter_is_construction_only);
   tcase_add_test(tc, efl_io_model_test_filter_outlives_the_model);
   tcase_add_test(tc, efl_io_model_test_filter_child_outlives_parent);
   tcase_add_test(tc, efl_io_model_test_filter_set_twice);
   tcase_add_test(tc, efl_io_model_test_filter_monitor_directory);
}
