/* Listing a big directory through eio, and what it costs in time and memory.
 *
 * Usage: eio_bench [entries [burst_limit [legacy|model|sorted]]]
 *
 * A directory of ENTRIES empty files is made (20000 by default) and listed
 * with eio_file_direct_ls(), then through an Efl.Io.Model that counts its
 * children and puts them in order by name. A third listing orders the model
 * by name from the start and asks for its first children each time some
 * arrive, as a view of a big directory does; it ends once all are listed and
 * the order is right. "legacy", "model" or "sorted" measures only one of
 * them, which is what to do to compare peak memory. BURST_LIMIT, in bytes, is handed to
 * eio_memory_burst_limit_set() first, 0 meaning no limit; without it the
 * default of the library is measured. The time of the best of BENCH_RUNS
 * listings is printed, since the slower ones measure whatever else the
 * machine was doing, with the peak resident memory of the process.
 */
#include <Ecore.h>
#include <Eio.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <limits.h>
#include <sys/stat.h>

#ifdef _WIN32
# include <windows.h>
# include <psapi.h>
#else
# include <sys/resource.h>
#endif

#define BENCH_ENTRIES 20000
#define BENCH_RUNS 4
#define BENCH_TIMEOUT 120.0

static unsigned int _listed;
static unsigned int _expected;
static double _sort_time = -1.0;
static Eina_Bool _timed_out;
static Eina_List *_paths;
static Eina_Bool _failed;

/* What a file manager does with a listing: it keeps the paths and asks for
   the size of each, which is work for the main loop that a thread racing
   ahead only turns into a backlog. */
static void
_entry_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED,
          const Eina_File_Direct_Info *info)
{
   struct stat st;

   stat(info->path, &st);
   _paths = eina_list_append(_paths, eina_stringshare_add(info->path));
   _listed++;
}

static void
_done_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED)
{
   ecore_main_loop_quit();
}

static void
_error_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED, int error EINA_UNUSED)
{
   _failed = EINA_TRUE;
   ecore_main_loop_quit();
}

static char *
_directory_make(unsigned int count)
{
   char tmpl[PATH_MAX];
   char *dir;
   unsigned int i;

   snprintf(tmpl, sizeof(tmpl), "%s/eio_bench_XXXXXX", eina_environment_tmp_get());
   if (!mkdtemp(tmpl)) return NULL;
   dir = strdup(tmpl);

   for (i = 0; i < count; i++)
     {
        char path[PATH_MAX];
        int fd;

        snprintf(path, sizeof(path), "%s/file%u.txt", dir, i);
        fd = open(path, O_CREAT | O_WRONLY, 0600);
        if (fd < 0) return dir;
        close(fd);
     }

   return dir;
}

static void
_directory_remove(char *dir, unsigned int count)
{
   unsigned int i;

   for (i = 0; i < count; i++)
     {
        char path[PATH_MAX];

        snprintf(path, sizeof(path), "%s/file%u.txt", dir, i);
        unlink(path);
     }
   rmdir(dir);
   free(dir);
}

static double
_list_legacy(const char *dir)
{
   double start = ecore_time_get();
   const char *path;
   double listed;

   _listed = 0;
   eio_file_direct_ls(dir, NULL, _entry_cb, _done_cb, _error_cb, NULL);
   ecore_main_loop_begin();
   listed = ecore_time_get() - start;

   EINA_LIST_FREE(_paths, path)
     eina_stringshare_del(path);

   if (_failed || (_listed != _expected)) return -1.0;
   return listed;
}

static void
_count_changed_cb(void *data EINA_UNUSED, const Efl_Event *event)
{
   if (efl_model_children_count_get(event->object) >= _expected)
     ecore_main_loop_quit();
}

static Eina_Bool
_give_up_cb(void *data EINA_UNUSED)
{
   _timed_out = EINA_TRUE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static double
_list_model(const char *dir)
{
   Efl_Io_Model *model;
   Ecore_Timer *bail;
   double start = ecore_time_get();
   double listed;

   _timed_out = EINA_FALSE;

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, dir),
                   efl_event_callback_add(efl_added, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                                          _count_changed_cb, NULL));
   efl_model_children_count_get(model);

   bail = ecore_timer_add(BENCH_TIMEOUT, _give_up_cb, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(bail);

   listed = ecore_time_get() - start;
   if (_timed_out) listed = -1.0;

   start = ecore_time_get();
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   efl_sortable_model_sort_update(model);
   _sort_time = ecore_time_get() - start;

   efl_del(model);
   return listed;
}

static unsigned int _batches;
static unsigned int _slices;

static Eina_Value
_slice_seen_cb(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Efl_Io_Model *model = data;
   Eina_Value *name;
   char *str;
   Eo *child = NULL;

   if (!model) return v;
   eina_value_array_get(&v, 0, &child);
   name = efl_model_property_get(child, "filename");
   str = eina_value_to_string(name);
   if (str && !strcmp(str, "file0.txt"))
     ecore_main_loop_quit();
   else
     // The rows asked for before the order was made, ask for the first ones now
     eina_future_then(efl_model_children_slice_get(model, 0, 1), _slice_seen_cb, model, NULL);
   free(str);
   eina_value_free(name);
   return v;
}

// A view asks for what it shows each time the children change
static void
_children_changed_cb(void *data, const Efl_Event *event)
{
   Eina_Bool *last = data;
   unsigned int count = efl_model_children_count_get(event->object);
   unsigned int shown = (count < 20) ? count : 20;

   if (!count) return;
   _batches++;
   _slices++;
   if (*last) return;
   *last = (count >= _expected);
   eina_future_then(efl_model_children_slice_get(event->object, 0, shown),
                    _slice_seen_cb, *last ? event->object : NULL, NULL);
}

static double
_list_sorted(const char *dir)
{
   Efl_Io_Model *model;
   Ecore_Timer *bail;
   double start = ecore_time_get();
   double listed;
   Eina_Bool last = EINA_FALSE;

   _timed_out = EINA_FALSE;
   _batches = 0;
   _slices = 0;

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, dir),
                   efl_event_callback_add(efl_added, EFL_MODEL_EVENT_CHILDREN_CHANGED,
                                          _children_changed_cb, &last));
   efl_sortable_model_sort_key_append(model, "filename", EINA_FALSE, EINA_TRUE);
   efl_sortable_model_sort_update(model);
   efl_model_children_count_get(model);

   bail = ecore_timer_add(BENCH_TIMEOUT, _give_up_cb, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(bail);

   listed = ecore_time_get() - start;
   if (_timed_out) listed = -1.0;

   efl_del(model);
   return listed;
}

static unsigned long
_peak_memory_mb_get(void)
{
#ifdef _WIN32
   PROCESS_MEMORY_COUNTERS counters;

   if (!GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
     return 0;
   return counters.PeakWorkingSetSize / (1024 * 1024);
#else
   struct rusage usage;

   getrusage(RUSAGE_SELF, &usage);
   return usage.ru_maxrss / 1024;
#endif
}

static int
_measure(const char *name, double (*list)(const char *dir), const char *dir,
         unsigned int entries)
{
   double best = -1.0, best_sort = -1.0;
   int run;

   for (run = 0; run < BENCH_RUNS; run++)
     {
        double listed;

        _failed = EINA_FALSE;
        _sort_time = -1.0;
        listed = list(dir);
        if ((listed < 0) || _failed)
          {
             fprintf(stderr, "%s: listing did not finish\n", name);
             return 1;
          }
        if ((best < 0) || (listed < best)) best = listed;
        if ((_sort_time >= 0) && ((best_sort < 0) || (_sort_time < best_sort)))
          best_sort = _sort_time;
     }

   printf("eio_bench: %s, %u entries, burst limit %zu, list %.3fs, ",
          name, entries, eio_memory_burst_limit_get(), best);
   if (best_sort >= 0) printf("sort by name %.3fs, ", best_sort);
   if (_batches) printf("%u batches, ", _batches);
   printf("peak %lu MB (best of %d)\n", _peak_memory_mb_get(), BENCH_RUNS);
   _batches = 0;

   return 0;
}

int
main(int argc, char **argv)
{
   unsigned int entries = BENCH_ENTRIES;
   const char *what = (argc > 3) ? argv[3] : "";
   int ret = 0;
   char *dir;

   if (argc > 1) entries = strtoul(argv[1], NULL, 10);
   _expected = entries;

   eina_init();
   ecore_init();
   eio_init();

   if (argc > 2) eio_memory_burst_limit_set(strtoul(argv[2], NULL, 10));

   dir = _directory_make(entries);
   if (!dir)
     {
        fprintf(stderr, "cannot make the directory to list\n");
        return 1;
     }

   if (!what[0] || !strcmp(what, "legacy"))
     ret |= _measure("eio_file_direct_ls", _list_legacy, dir, entries);
   if (!what[0] || !strcmp(what, "model"))
     ret |= _measure("Efl.Io.Model", _list_model, dir, entries);
   if (!what[0] || !strcmp(what, "sorted"))
     ret |= _measure("Efl.Io.Model sorted while listing", _list_sorted, dir, entries);

   _directory_remove(dir, entries);
   eio_shutdown();
   ecore_shutdown();
   eina_shutdown();

   return ret;
}
