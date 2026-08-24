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
_child_added_cb(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   monitor_added++;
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

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _child_added_cb, NULL);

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
   ck_assert_str_eq(efl_io_model_path_get(model), test_dirname);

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

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _child_added_cb, NULL);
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

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _child_added_cb, NULL);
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

   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILD_ADDED, _child_added_cb, NULL);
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
   tcase_add_test(tc, efl_io_model_test_filter_monitor_directory);
}
