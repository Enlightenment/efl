//Compile with:
// gcc -o emodel_test_file emodel_test_file.c `pkg-config --cflags --libs emodel`
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Eo.h>
#include <Eio.h>
#include <Ecore.h>
#include <Efl.h>
#include <Ecore_File.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include "eio_suite.h"
#include "eio_test_common.h"

/* A directory of this test's own.
 *
 * It used to watch eina_environment_tmp_get() -- /tmp itself -- and wait for
 * its own file to be reported among everything else happening in there. That
 * is fine on an idle machine and a lottery during a parallel test run, where
 * a dozen other suites are making and removing temporary files and
 * directories in the same place: the event this test is waiting for has to
 * find its way through all of theirs, and when it does not, ecore_main_loop_begin
 * never returns and the whole suite dies on a timeout with nothing to say
 * about why. It was the one suite-level hang anybody had seen.
 *
 * Watching somewhere nobody else touches makes it about the monitor again.
 */
static Eina_Tmpstr *test_dirname = NULL;
Eina_Tmpstr* temp_filename = NULL;
Eina_Bool children_deleted = EINA_FALSE;
static Ecore_Timer *give_up = NULL;

// This will ensure that the child have the time to be automatically destroyed
static Eina_Value
_delayed_quit(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   ecore_main_loop_quit();

   return v;
}

static Eina_Value
_children_got(Eo *o, void *data EINA_UNUSED, const Eina_Value v)
{
   Eo *child = NULL;
   unsigned int i, len;
   Eina_Value r = (Eina_Value) v;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *path;
        char *str;

        path = efl_model_property_get(child, "path");
        fail_if(path == NULL);
        str = eina_value_to_string(path);
        fail_if(str == NULL);

        if (temp_filename && strcmp(str, temp_filename) == 0)
          r = eina_future_as_value(efl_future_then(efl_loop_get(o),
                                                   efl_loop_job(efl_loop_get(o)),
                                                   .success = _delayed_quit));


        free(str);
        eina_value_free(path);
     }

   return r;
}

static Eina_Value
_children_failed(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Error err)
{
   if (err != ECANCELED)
     ck_abort_msg( "Failed to get the child with '%s'.\n", eina_error_msg_get(err));
   return eina_value_error_init(err);
}

static void
_children_removed_cb(void *data EINA_UNUSED, const Efl_Event* event)
{
   Efl_Model_Children_Event* evt = event->info;
   Eina_Value *path;
   char *str;

   if (!evt->child)
     {
        Eina_Future *f;

        // Last time we can fetch the object
        f = efl_future_then(event->object,
                            efl_model_children_slice_get(event->object, evt->index, 1),
                            .success = _children_got,
                            .error = _children_failed,
                            .success_type = EINA_VALUE_TYPE_ARRAY);
        fail_if(f == NULL);
        return;
     }

   fail_if(evt->child == NULL);
   path = efl_model_property_get(evt->child, "path");
   fail_if(path == NULL);
   str = eina_value_to_string(path);
   fail_if(str == NULL);

   if (temp_filename && strcmp(str, temp_filename) == 0)
     efl_future_then(efl_loop_get(evt->child),
                     efl_loop_job(efl_loop_get(evt->child)),
                     .success = _delayed_quit);

   free(str);
   eina_value_free(path);
}

static Eina_Bool started_up = EINA_FALSE;

/* How many children the batches of children,changed add up to, and how many
   of them left: the model has to agree while it tells of them. */
static unsigned int changes_count = 0;
static unsigned int changes_removed = 0;

static void
_children_changed_cb(void *data EINA_UNUSED, const Efl_Event *event)
{
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;
   unsigned int i;

   for (i = 0; i < EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step); i++)
     {
        ck_assert_uint_eq(step[i].moved.len, 0);
        ck_assert_uint_le(step[i].index + step[i].removed, changes_count);
        changes_count += step[i].added - step[i].removed;
        changes_removed += step[i].removed;
     }

   ck_assert_uint_eq(efl_model_children_count_get(event->object), changes_count);
}

/* Waiting for an event that never comes is a failure, not a hang: say so
   here rather than leaving the suite to be killed from outside. */
static Eina_Bool
_give_up_cb(void *data EINA_UNUSED)
{
   give_up = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* The file the monitor is supposed to notice, made once the model is up and
   listening rather than from the first thing the listing happens to report --
   an empty directory reports nothing, and there would be nothing to start
   from. */
static Eina_Value
_make_watched_file(Eo *o EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   char templatename[PATH_MAX];
   int fd;

   snprintf(templatename, sizeof(templatename), "%s/prefixXXXXXX.ext",
            (const char *) test_dirname);
   fd = eina_file_mkstemp(templatename, &temp_filename);
   ck_assert_int_gt(fd, 0);
   close(fd);

   started_up = EINA_TRUE;

   return v;
}

static Eina_Value
_children_get(void *data,
              const Eina_Value v,
              const Eina_Future *dead_future EINA_UNUSED)
{
   Efl_Model *filemodel = data;
   Eo *child = NULL;
   unsigned int i, len;

   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR)
     {
        Eina_Error err = 0;

        fail_if(!eina_value_error_get(&v, &err));
        fail_if(err != ECANCELED);
        return v;
     }

   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *path;
        char *str;

        path = efl_model_property_get(child, "path");
        fail_if(path == NULL);
        str = eina_value_to_string(path);
        fail_if(str == NULL);

        if (started_up && strcmp(temp_filename, str) == 0)
          {
             children_deleted = EINA_TRUE;
             efl_model_child_del(filemodel, child);
          }
        free(str);
        eina_value_free(path);
     }

   return v;
}

static void
_children_added_cb(void *d EINA_UNUSED, const Efl_Event* event)
{
   Efl_Model_Children_Event* evt = event->info;
   Eina_Future *future;

   future = efl_model_children_slice_get(event->object, evt->index, 1);
   eina_future_then(future, _children_get, event->object, NULL);
}

EFL_START_TEST(efl_io_model_test_test_monitor_add)
{
   Eo *filemodel = NULL;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   started_up = EINA_FALSE;
   children_deleted = EINA_FALSE;
   temp_filename = NULL;

   filemodel = efl_add(EFL_IO_MODEL_CLASS,
                       efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname));
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
   fail_if(!filemodel, "ERROR: Cannot init model!\n");
#pragma GCC diagnostic pop

   efl_event_callback_add(filemodel, EFL_MODEL_EVENT_CHILD_ADDED, &_children_added_cb, filemodel);
   efl_event_callback_add(filemodel, EFL_MODEL_EVENT_CHILD_REMOVED, &_children_removed_cb, NULL);
   changes_count = 0;
   changes_removed = 0;
   efl_event_callback_add(filemodel, EFL_MODEL_EVENT_CHILDREN_CHANGED, &_children_changed_cb, NULL);

   /* Asking for the count is what starts the listing and puts the monitor in
      place; the file goes in once that has happened. */
   efl_model_children_count_get(filemodel);
   efl_future_then(filemodel, efl_loop_job(efl_loop_get(filemodel)),
                   .success = _make_watched_file);

   give_up = ecore_timer_add(60.0, _give_up_cb, NULL);

   ecore_main_loop_begin();

   ecore_timer_del(give_up);
   give_up = NULL;

   // The file added was asked to go
   ck_assert_uint_eq(changes_removed, 1);
   ck_assert_uint_eq(changes_count, efl_model_children_count_get(filemodel));
   efl_del(filemodel);

   ck_assert_msg(started_up, "the file the monitor should have seen was never made");
   ck_assert_msg(children_deleted, "the monitor never reported the file being added");

   if (temp_filename) unlink(temp_filename);
   ecore_file_recursive_rm(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}
EFL_END_TEST

/* The monitor is on before the listing is over, so a file created while the
 * directory is being read can be reported by both. The listing has to
 * recognise what the monitor already added, or the same file is two
 * children.
 *
 * Whether a listing that has started sees a file made after it, and in which
 * order, is up to the file system: tmpfs, ext4 and the others do not hand a
 * directory out the same way, and a test that waits for the right order
 * passes on one of them for the wrong reason. So the order is made here.
 *
 * The model stats its path, watches it and lists it in that order, all from
 * the main loop once the stat is in. All the threads of the pool but the one
 * the stat needs are held from the start. When the stat result is announced
 * and the thread that made it is gone, the last one is held as well, so that
 * the listing waits for a thread; the late files are made then, the main loop
 * takes the monitor's report of every one of them, and only then is the
 * listing let go to read a directory that holds them all. */
#define LISTING_BASE_FILES 500
#define LISTING_LATE_FILES 500

static Ecore_Timer *listing_quiet = NULL;
static Ecore_Timer *listing_gate_poll = NULL;
static volatile Eina_Bool listing_gate_open = EINA_FALSE;
static Eina_Bool listing_pool_full = EINA_FALSE;
static unsigned int listing_count_at_release = 0;
static unsigned int listing_counts_unannounced = 0;
static unsigned int listing_batches_seen = 0;

/* Runs on a worker thread, and keeps it until the gate is opened, or until
   whoever is shutting ecore down cancels it: a test that fails before it
   opens the gate must not leave the thread spinning behind it. */
static void
_gate_hold_cb(void *data EINA_UNUSED, Ecore_Thread *thread)
{
   while (!listing_gate_open && !ecore_thread_check(thread)) usleep(100);
}

static Eina_Bool
_listing_quiet_cb(void *data EINA_UNUSED)
{
   listing_quiet = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_gate_poll_cb(void *data)
{
   Eo *filemodel = data;
   unsigned int count = efl_model_children_count_get(filemodel);

   if (count < LISTING_LATE_FILES) return ECORE_CALLBACK_RENEW;

   /* Nothing the listing found can be in the count yet. */
   listing_count_at_release = count;
   listing_gate_open = EINA_TRUE;
   // A listing that adds nothing may tell of nothing: this is what ends it then
   listing_quiet = ecore_timer_add(2.0, _listing_quiet_cb, NULL);
   listing_gate_poll = NULL;
   return ECORE_CALLBACK_CANCEL;
}

static void
_listing_files_make(const char *prefix, unsigned int count)
{
   unsigned int i;

   for (i = 0; i < count; i++)
     {
        char path[PATH_MAX];
        FILE *f;

        snprintf(path, sizeof(path), "%s/%s_%04u.txt", (const char *) test_dirname, prefix, i);
        f = fopen(path, "w");
        fail_if(!f);
        fclose(f);
     }
}

/* A job, so that it runs once the model has gone on to watch and list. */
static void
_late_files_job_cb(void *data)
{
   _listing_files_make("late", LISTING_LATE_FILES);
   listing_gate_poll = ecore_timer_add(0.005, _gate_poll_cb, data);
}

/* Whoever did the stat is still on its way out when the result is announced,
 * and until it is gone it may take the listing the moment it is queued. */
static void
_listing_stat_thread_wait(void)
{
   int tries;

   for (tries = 0; tries < 50000; tries++)
     {
        if (!ecore_thread_pending_get() &&
            (ecore_thread_active_get() < ecore_thread_max_get()))
          return;
        usleep(100);
     }
   ck_abort_msg("the thread of the stat did not leave");
}

static void
_listing_properties_changed_cb(void *data, const Efl_Event *event)
{
   Efl_Model_Property_Event *ev = event->info;
   Eina_Array_Iterator iterator;
   const char *property;
   unsigned int i;
   int threads;

   if (listing_pool_full) return;

   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, iterator)
     {
        if (strcmp(property, "stat")) continue;

        listing_pool_full = EINA_TRUE;
        _listing_stat_thread_wait();
        /* More than there are threads to run them: a thread that finds one
           waiting takes it rather than the listing. */
        for (threads = 2 * ecore_thread_max_get(); threads > 0; threads--)
          fail_if(!ecore_thread_run(_gate_hold_cb, NULL, NULL, NULL));
        ecore_job_add(_late_files_job_cb, data);
        return;
     }
}

static void
_listing_count_changed_cb(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   // A count with no batch before it says that the children were replaced
   if (listing_batches_seen == changes_count) listing_counts_unannounced++;
   listing_batches_seen = changes_count;

   /* What the monitor reports before the gate opens says nothing about the
      listing. After it, the listing is over when the changes stop coming. */
   if (!listing_gate_open) return;

   if (listing_quiet) ecore_timer_del(listing_quiet);
   listing_quiet = ecore_timer_add(0.5, _listing_quiet_cb, NULL);
}

static void
_listing_while_files_appear(unsigned int base_files)
{
   Eo *filemodel;
   int threads;

   /* The poll monitor scans on the threads the test holds to keep the
      listing waiting: it can report nothing before the listing goes. */
   if (getenv("EIO_MONITOR_POLL")) return;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);

   _listing_files_make("base", base_files);

   listing_gate_open = EINA_FALSE;
   listing_pool_full = EINA_FALSE;
   listing_count_at_release = 0;
   changes_count = 0;
   listing_counts_unannounced = 0;
   listing_batches_seen = 0;

   /* One thread is left free, for the stat. */
   for (threads = ecore_thread_max_get() - 1; threads > 0; threads--)
     fail_if(!ecore_thread_run(_gate_hold_cb, NULL, NULL, NULL));

   filemodel = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname),
                       efl_event_callback_add(efl_added, EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                                              _listing_properties_changed_cb, efl_added),
                       efl_event_callback_add(efl_added, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                                              _listing_count_changed_cb, NULL),
                       efl_event_callback_add(efl_added, EFL_MODEL_EVENT_CHILDREN_CHANGED,
                                              _children_changed_cb, NULL));
   fail_if(!filemodel);

   efl_model_children_count_get(filemodel);

   give_up = ecore_timer_add(60.0, _give_up_cb, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(give_up);
   give_up = NULL;
   if (listing_gate_poll) ecore_timer_del(listing_gate_poll);
   listing_gate_poll = NULL;
   if (listing_quiet) ecore_timer_del(listing_quiet);
   listing_quiet = NULL;

   /* Let the threads go whatever happened, so that they cannot outlive it. */
   listing_gate_open = EINA_TRUE;

   ck_assert_msg(listing_pool_full, "the model never said it had its stat");
   ck_assert_msg(listing_count_at_release == LISTING_LATE_FILES,
                 "the monitor reported %u of the %u late files",
                 listing_count_at_release, LISTING_LATE_FILES);
   ck_assert_uint_eq(efl_model_children_count_get(filemodel),
                     base_files + LISTING_LATE_FILES);
   ck_assert_uint_eq(changes_count, base_files + LISTING_LATE_FILES);

   efl_del(filemodel);
   ecore_file_recursive_rm(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}

EFL_START_TEST(efl_io_model_test_listing_while_files_appear)
{
   _listing_while_files_appear(LISTING_BASE_FILES);
}
EFL_END_TEST

// Everything the listing reads is already there: it says nothing new
EFL_START_TEST(efl_io_model_test_listing_adds_nothing)
{
   _listing_while_files_appear(0);
   ck_assert_uint_eq(listing_counts_unannounced, 0);
}
EFL_END_TEST

/* What one iteration of the main loop saw happen to the directory is told of
 * in one batch. */
typedef struct _Heard Heard;
struct _Heard
{
   Efl_Model_Children_Step steps[4];
   unsigned int step_count;
   unsigned int batches;
   unsigned int counts;
   unsigned int added;
   unsigned int reorders;
};

static void
_heard_quiet_again(void)
{
   if (listing_quiet) ecore_timer_del(listing_quiet);
   listing_quiet = ecore_timer_add(0.5, _listing_quiet_cb, NULL);
}

static void
_heard_batch(void *data, const Efl_Event *event)
{
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;
   Heard *heard = data;
   unsigned int i;

   for (i = 0; i < EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step); i++)
     {
        fail_if(heard->step_count >= EINA_C_ARRAY_LENGTH(heard->steps));
        heard->steps[heard->step_count++] = step[i];
        if (step[i].moved.len) heard->reorders++;
     }
   heard->batches++;
   _heard_quiet_again();
}

static void
_heard_count(void *data, const Efl_Event *event EINA_UNUSED)
{
   ((Heard *) data)->counts++;
   _heard_quiet_again();
}

static void
_heard_added(void *data, const Efl_Event *event EINA_UNUSED)
{
   ((Heard *) data)->added++;
}

static void
_heard_wait(void)
{
   _heard_quiet_again();
   give_up = ecore_timer_add(60.0, _give_up_cb, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(give_up);
   give_up = NULL;
}

static void
_file_make(const char *name)
{
   Eina_Tmpstr *path = get_full_path(test_dirname, name);
   FILE *f = fopen(path, "w");

   fail_if(!f);
   fclose(f);
   eina_tmpstr_del(path);
}

static void
_file_remove(const char *name)
{
   Eina_Tmpstr *path = get_full_path(test_dirname, name);

   fail_if(unlink(path));
   eina_tmpstr_del(path);
}

// A listed directory holding m.txt, ordered by name
static Eo *
_heard_model_new(Heard *heard)
{
   Eo *filemodel;

   test_dirname = get_eio_test_file_tmp_dir();
   fail_if(test_dirname == NULL);
   _file_make("m.txt");

   filemodel = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, test_dirname));
   fail_if(!filemodel);
   efl_sortable_model_sort_key_append(filemodel, "filename", EINA_FALSE, EINA_FALSE);
   efl_sortable_model_sort_update(filemodel);

   efl_event_callback_add(filemodel, EFL_MODEL_EVENT_CHILDREN_CHANGED, _heard_batch, heard);
   efl_event_callback_add(filemodel, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, _heard_count, heard);
   efl_event_callback_add(filemodel, EFL_MODEL_EVENT_CHILD_ADDED, _heard_added, heard);

   efl_model_children_count_get(filemodel);
   _heard_wait();
   ck_assert_uint_eq(efl_model_children_count_get(filemodel), 1);
   memset(heard, 0, sizeof (Heard));

   return filemodel;
}

static Eina_Value
_names_join(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eina_Strbuf *names = data;
   unsigned int i, len;
   Eo *child;

   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY);
   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *filename = efl_model_property_get(child, "filename");
        char *str = eina_value_to_string(filename);

        eina_strbuf_append_printf(names, "%s ", str);
        free(str);
        eina_value_free(filename);
     }
   return v;
}

static void
_heard_model_check(Eo *filemodel, const char *expected)
{
   Eina_Strbuf *names = eina_strbuf_new();

   eina_future_then(efl_model_children_slice_get(filemodel, 0, 0), _names_join, names, NULL);
   _heard_wait();
   ck_assert_str_eq(eina_strbuf_string_get(names), expected);
   eina_strbuf_free(names);
}

static void
_heard_model_del(Eo *filemodel)
{
   efl_del(filemodel);
   ecore_file_recursive_rm(test_dirname);
   eina_tmpstr_del(test_dirname);
   test_dirname = NULL;
}

// New files take their place in the order, whether or not somebody asks
EFL_START_TEST(efl_io_model_test_monitor_burst_is_one_batch)
{
   Heard heard = { 0 };
   Eo *filemodel = _heard_model_new(&heard);

   _file_make("z.txt");
   _file_make("c.txt");
   _file_make("a.txt");
   _heard_wait();

   ck_assert_uint_eq(heard.batches, 1);
   ck_assert_uint_eq(heard.step_count, 2);
   ck_assert_uint_eq(heard.steps[0].index, 0);
   ck_assert_uint_eq(heard.steps[0].added, 2);
   ck_assert_uint_eq(heard.steps[1].index, 3);
   ck_assert_uint_eq(heard.steps[1].added, 1);
   ck_assert_uint_eq(heard.counts, 1);
   ck_assert_uint_eq(heard.added, 3);

   _heard_model_check(filemodel, "a.txt c.txt m.txt z.txt ");
   _heard_model_del(filemodel);
}
EFL_END_TEST

/* A size is not known from the monitor: the file is appended, and the reorder
 * that puts it in its place follows without anybody asking. */
EFL_START_TEST(efl_io_model_test_monitor_size_sort_follows)
{
   Heard heard = { 0 };
   Eo *filemodel = _heard_model_new(&heard);
   Eina_Tmpstr *path;
   FILE *f;

   path = get_full_path(test_dirname, "m.txt");
   f = fopen(path, "w");
   fail_if(!f);
   fputs("eleven bytes", f);
   fclose(f);
   eina_tmpstr_del(path);
   efl_sortable_model_sort_keys_clear(filemodel);
   efl_sortable_model_sort_key_append(filemodel, "size", EINA_FALSE, EINA_FALSE);
   efl_sortable_model_sort_update(filemodel);
   _heard_wait();
   memset(&heard, 0, sizeof (Heard));

   _file_make("z.txt");
   _heard_wait();

   ck_assert_uint_eq(heard.added, 1);
   ck_assert_uint_eq(heard.reorders, 1);
   _heard_model_check(filemodel, "z.txt m.txt ");
   _heard_model_del(filemodel);
}
EFL_END_TEST

EFL_START_TEST(efl_io_model_test_monitor_burst_replaces)
{
   Heard heard = { 0 };
   Eo *filemodel = _heard_model_new(&heard);

   // One that comes and goes, and one written over
   _file_make("x.txt");
   _file_remove("x.txt");
   _file_remove("m.txt");
   _file_make("m.txt");
   _heard_wait();

   ck_assert_uint_eq(heard.added, 1);
   ck_assert_uint_eq(heard.counts, 0);
   ck_assert_uint_eq(heard.batches, 1);
   _heard_model_check(filemodel, "m.txt ");
   _heard_model_del(filemodel);
}
EFL_END_TEST

void
efl_io_model_test_monitor_add(TCase *tc)
{
   tcase_add_test(tc, efl_io_model_test_test_monitor_add);
   tcase_add_test(tc, efl_io_model_test_listing_while_files_appear);
   tcase_add_test(tc, efl_io_model_test_listing_adds_nothing);
   tcase_add_test(tc, efl_io_model_test_monitor_burst_is_one_batch);
   tcase_add_test(tc, efl_io_model_test_monitor_burst_replaces);
   tcase_add_test(tc, efl_io_model_test_monitor_size_sort_follows);
}
