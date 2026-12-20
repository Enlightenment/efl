/* Listing a big directory through eio, and what it costs in time and memory.
 *
 * Usage: eio_bench [entries [burst_limit]]
 *
 * A directory of ENTRIES empty files is made (20000 by default) and listed
 * with eio_file_direct_ls(). BURST_LIMIT, in bytes, is handed to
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
#include <sys/resource.h>
#include <sys/stat.h>

#define BENCH_ENTRIES 20000
#define BENCH_RUNS 4

static unsigned int _listed;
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
   const char *base = getenv("TMPDIR");
   char *dir;
   unsigned int i;

   snprintf(tmpl, sizeof(tmpl), "%s/eio_bench_XXXXXX", base ? base : "/tmp");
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
_list(const char *dir)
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

   return listed;
}

int
main(int argc, char **argv)
{
   struct rusage usage;
   unsigned int entries = BENCH_ENTRIES;
   double best = -1.0;
   char *dir;
   int run;

   if (argc > 1) entries = strtoul(argv[1], NULL, 10);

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

   for (run = 0; run < BENCH_RUNS; run++)
     {
        double listed = _list(dir);

        if (_failed || (_listed != entries))
          {
             fprintf(stderr, "listed %u entries of %u\n", _listed, entries);
             _directory_remove(dir, entries);
             return 1;
          }
        if ((best < 0) || (listed < best)) best = listed;
     }

   getrusage(RUSAGE_SELF, &usage);
   printf("eio_bench: %u entries, burst limit %zu, list %.3fs, peak %ld MB (best of %d)\n",
          entries, eio_memory_burst_limit_get(), best, usage.ru_maxrss / 1024, BENCH_RUNS);

   _directory_remove(dir, entries);
   eio_shutdown();
   ecore_shutdown();
   eina_shutdown();

   return 0;
}
