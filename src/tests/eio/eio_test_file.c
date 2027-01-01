#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#ifndef _WIN32
# include <sys/resource.h>
#endif
#ifdef __GLIBC__
# include <malloc.h>
#endif

#include <Ecore.h>
#include <Ecore_File.h>
#include <Eio.h>
#include <Eet.h>

#include "eio_suite.h"
#include "eio_test_common.h"

#ifndef O_BINARY
# define O_BINARY 0
#endif

static int test_count = 0;

static Eina_Bool
_filter_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED, const char *file)
{
   char *last_slash = strrchr(file, EINA_PATH_SEP_C);

   //Check if it is a hidden file
   if (last_slash != NULL && strlen(last_slash) > 1 && last_slash[1] == '.')
     return EINA_FALSE;

   return EINA_TRUE;
}

static Eina_Bool
_delete_filter_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED,
                  const Eina_File_Direct_Info *info EINA_UNUSED)
{
   return EINA_TRUE;
}

static void
_main_cb(void *data, Eio_File *handler EINA_UNUSED, const char *file EINA_UNUSED)
{
   int *number_of_listed_files = (int *)data;

   (*number_of_listed_files)++;
}

static Eina_Bool
_direct_filter_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED,
                  const Eina_File_Direct_Info *info)
{
   char *last_slash = strrchr(info->path, EINA_PATH_SEP_C);

   //Check if it is a hidden file
   if (last_slash != NULL && strlen(last_slash) > 1 && last_slash[1] == '.')
     return EINA_FALSE;

   return EINA_TRUE;
}

static void
_direct_main_cb(void *data, Eio_File *handler EINA_UNUSED, const Eina_File_Direct_Info *info EINA_UNUSED)
{
   int *number_of_listed_files = (int *)data;

   (*number_of_listed_files)++;
}

static void
_progress_cb(void *data, Eio_File *handler EINA_UNUSED, const Eio_Progress *info EINA_UNUSED)
{
   int *number_of_listed_files = (int *)data;

   (*number_of_listed_files)++;
}

static void
_stat_done_cb(void *data, Eio_File *handler EINA_UNUSED, const Eina_Stat *stat)
{
   unsigned int rights;
   Eina_Bool *is_dir = (Eina_Bool *)data;
   fail_if(eio_file_is_dir(stat) != *is_dir);
   fail_if(eio_file_is_lnk(stat));
   rights = stat->mode & (S_IRWXU | S_IRWXG | S_IRWXO);
   ck_assert_uint_eq(rights, eio_test_rights_expected(default_rights, *is_dir));
   ecore_main_loop_quit();
}

static void
_done_cb(void *data, Eio_File *handler EINA_UNUSED)
{
   int *number_of_listed_files = (int *)data;
   fail_if((*number_of_listed_files) != test_count);
   ecore_main_loop_quit();
}

static void
_error_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED, int error)
{
   fprintf(stderr, "Something has gone wrong:%s\n", strerror(error));
   ecore_main_loop_quit();
}

static void
_open_done_cb(void *data, Eio_File *handler EINA_UNUSED, Eina_File *file)
{
   Eina_Bool *opened = (Eina_Bool *)data;
   *opened = EINA_TRUE;
   eina_file_close(file);
   ecore_main_loop_quit();
}

EFL_START_TEST(eio_file_test_ls)
{
   int number_of_listed_files = 0;
   const char *new_dir = "new_dir";

   Eina_Tmpstr *test_dirname = get_eio_test_file_tmp_dir();
   Eina_Tmpstr *nested_dirname = create_test_dirs(test_dirname);
   Eina_Tmpstr *nested_filename = get_full_path(test_dirname, files[3]);
   Eina_Tmpstr *new_dirname = get_full_path(test_dirname, new_dir);

   eio_file_ls(test_dirname, _filter_cb, _main_cb, _done_cb, _error_cb,
               &number_of_listed_files);
   test_count = 5;
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();

   number_of_listed_files = 0;
#ifdef _WIN32
   eio_file_direct_ls(test_dirname, _direct_filter_cb, _direct_main_cb, _done_cb,
                   _error_cb, &number_of_listed_files);
#else
   eio_file_stat_ls(test_dirname, _direct_filter_cb, _direct_main_cb, _done_cb,
                   _error_cb, &number_of_listed_files);
#endif
   test_count = 5;
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();

   number_of_listed_files = 0;
#ifdef _WIN32
   eio_dir_direct_ls(test_dirname, (Eio_Filter_Dir_Cb)_direct_filter_cb,
                     _direct_main_cb, _done_cb, _error_cb, &number_of_listed_files);
#else
   eio_dir_stat_ls(test_dirname, _direct_filter_cb, _direct_main_cb, _done_cb,
                   _error_cb, &number_of_listed_files);
#endif
   test_count = 8;
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();

   test_count = 1;
   eio_file_unlink(nested_filename, _done_cb, _error_cb, &test_count);
   ecore_main_loop_begin();

   test_count = 1;
   eio_file_mkdir(new_dirname, default_rights, _done_cb, _error_cb, &test_count);
   ecore_main_loop_begin();

   number_of_listed_files = 0;
   eio_dir_unlink(nested_dirname, _delete_filter_cb, _progress_cb, _done_cb,
                   _error_cb, &number_of_listed_files);
   test_count = 5; // 4 internal files + 1 nested_dir
   fail_if(number_of_listed_files != 0); // check asynchronous
   ecore_main_loop_begin();

   number_of_listed_files = 0;
   eio_dir_unlink(test_dirname, _delete_filter_cb, _progress_cb, _done_cb,
                   _error_cb, &number_of_listed_files);
   test_count = 6; // 3 internal files + 2 dir + 1 test_dir
   fail_if(number_of_listed_files != 0); // check asynchronous
   ecore_main_loop_begin();

   eina_tmpstr_del(nested_dirname);
   eina_tmpstr_del(test_dirname);
   eina_tmpstr_del(nested_filename);
   eina_tmpstr_del(new_dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_file_test_file)
{
   int number_of_listed_files = 0, ret;
   Eina_Bool is_dir;
   const char * new_file = "new_file";

   ret = ecore_file_init();
   fail_if(ret < 1);


   Eina_Tmpstr *test_dirname = get_eio_test_file_tmp_dir();
   Eina_Tmpstr *nested_dirname = create_test_dirs(test_dirname);
   Eina_Tmpstr *nested_filename = get_full_path(test_dirname, files[3]);
   Eina_Tmpstr *new_filename = get_full_path(nested_dirname, new_file);
   Eina_Tmpstr *new_dirname = get_full_path(test_dirname, new_file);

   is_dir = EINA_TRUE;
   eio_file_direct_stat(nested_dirname, _stat_done_cb, _error_cb, &is_dir);
   ecore_main_loop_begin();

   test_count = 1;
   default_rights = 0766;
   eio_file_chmod(nested_filename, default_rights, _done_cb, _error_cb, &test_count);
   ecore_main_loop_begin();

   is_dir = EINA_FALSE;
   eio_file_direct_stat(nested_filename, _stat_done_cb, _error_cb, &is_dir);
   ecore_main_loop_begin();
   default_rights = DEFAULT_RIGHTS;

   test_count = 1;
   eio_file_move(nested_filename, new_filename, _progress_cb, _done_cb,
                 _error_cb, &test_count);
   ecore_main_loop_begin();

   fail_if(ecore_file_exists(nested_filename));
   eio_file_ls(nested_dirname, _filter_cb, _main_cb, _done_cb, _error_cb,
               &number_of_listed_files);
   test_count = 4;
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();

   number_of_listed_files = 0;
   eio_file_ls(test_dirname, _filter_cb, _main_cb, _done_cb, _error_cb,
               &number_of_listed_files);
   test_count = 4; //2 dirs + 2 normal files
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();

   test_count = 1;
   eio_file_copy(new_filename, nested_filename, _progress_cb, _done_cb,
                 _error_cb, &test_count);
   ecore_main_loop_begin();

   number_of_listed_files = 0;
   eio_file_ls(nested_dirname, _filter_cb, _main_cb, _done_cb, _error_cb,
               &number_of_listed_files);
   test_count = 4; // 3 normal files + 1 new file
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();

   number_of_listed_files = 0;
   eio_file_ls(test_dirname, _filter_cb, _main_cb, _done_cb, _error_cb,
               &number_of_listed_files);
   test_count = 5;
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();

   number_of_listed_files = 0;
   eio_dir_move(nested_dirname, new_dirname, _direct_filter_cb, _progress_cb,
                _done_cb, _error_cb,  &number_of_listed_files);
   test_count = 1;
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();
   fail_if(ecore_file_is_dir(nested_dirname));
   fail_if(!ecore_file_is_dir(new_dirname));

   number_of_listed_files = 0;
   eio_dir_copy(new_dirname, nested_dirname, _direct_filter_cb, _progress_cb,
                _done_cb, _error_cb,  &number_of_listed_files);
   test_count = 6;
   fail_if(number_of_listed_files != 0); //check asynchronous
   ecore_main_loop_begin();
   fail_if(!ecore_file_is_dir(nested_dirname));
   fail_if(!ecore_file_is_dir(new_dirname));

   number_of_listed_files = 0;
   eio_dir_unlink(nested_dirname, _delete_filter_cb, _progress_cb, _done_cb,
                   _error_cb, &number_of_listed_files);
   test_count = 5; // 4 internal files + 1 nested_dir
   fail_if(number_of_listed_files != 0); // check asynchronous
   ecore_main_loop_begin();
   fail_if(ecore_file_is_dir(nested_dirname));

   fail_if(!ecore_file_recursive_rm(test_dirname));
   fail_if(ecore_file_is_dir(new_dirname));

   eina_tmpstr_del(nested_dirname);
   eina_tmpstr_del(test_dirname);
   eina_tmpstr_del(nested_filename);
   eina_tmpstr_del(new_filename);
   eina_tmpstr_del(new_dirname);
   ecore_file_shutdown();
}
EFL_END_TEST

EFL_START_TEST(eio_file_test_open)
{
   Eina_Bool opened_file;
   int ret;

   ret = ecore_file_init();
   fail_if(ret < 1);


   Eina_Tmpstr *test_dirname = get_eio_test_file_tmp_dir();
   Eina_Tmpstr *nested_dirname = create_test_dirs(test_dirname);
   Eina_Tmpstr *nested_filename = get_full_path(test_dirname, files[3]);

   opened_file = EINA_FALSE;
   eio_file_open(nested_filename, EINA_FALSE, _open_done_cb, _error_cb, &opened_file);
   ecore_main_loop_begin();
   fail_if(!opened_file);

   // Cleanup
   fail_if(!ecore_file_recursive_rm(test_dirname));

   eina_tmpstr_del(nested_dirname);
   eina_tmpstr_del(test_dirname);
   eina_tmpstr_del(nested_filename);
   ecore_file_shutdown();
}
EFL_END_TEST

/* A move replaces the file that has the name already. */
EFL_START_TEST(eio_file_test_move_existing)
{
   Eina_Tmpstr *test_dirname = get_eio_test_file_tmp_dir();
   Eina_Tmpstr *nested_dirname = create_test_dirs(test_dirname);
   Eina_Tmpstr *src = get_full_path(test_dirname, files[2]);
   Eina_Tmpstr *dst = get_full_path(test_dirname, files[3]);
   int progress = 0;
   FILE *f;

   f = fopen(src, "wb");
   ck_assert_ptr_ne(f, NULL);
   ck_assert_int_eq(fwrite("moved", 5, 1, f), 1);
   fclose(f);
   ck_assert(ecore_file_exists(dst));
   ck_assert_int_ne(ecore_file_size(dst), 5);

   test_count = 1;
   eio_file_move(src, dst, _progress_cb, _done_cb, _error_cb, &progress);
   ecore_main_loop_begin();

   ck_assert_int_eq(progress, 1);
   ck_assert(!ecore_file_exists(src));
   ck_assert_int_eq(ecore_file_size(dst), 5);

   ck_assert(ecore_file_recursive_rm(test_dirname));
   eina_tmpstr_del(src);
   eina_tmpstr_del(dst);
   eina_tmpstr_del(nested_dirname);
   eina_tmpstr_del(test_dirname);
}
EFL_END_TEST

#define BURST_LISTING_FILES 300
#define BURST_LISTING_LIMIT (64 * 1024)
#define BURST_DEFAULT_LIMIT (4 * 1024 * 1024)
#define BURST_CONCURRENT_LISTINGS 8
#define BURST_CONCURRENT_FILES 20000

typedef struct _Burst_Listing Burst_Listing;
struct _Burst_Listing
{
   unsigned int listed;
   unsigned int listed_at_last_check;
   unsigned int started;
   unsigned int ended;
   Eina_Bool stalled : 1;
};

static void
_burst_make_files(const char *dir, unsigned int count)
{
   char path[PATH_MAX];
   unsigned int i;
   int fd;

   for (i = 0; i < count; i++)
     {
        snprintf(path, sizeof(path), "%s/file_%u", dir, i);
        fd = open(path, O_RDWR | O_BINARY | O_CREAT, 0600);
        fail_if(fd < 0);
        fail_if(close(fd) != 0);
     }
}

static void
_burst_count_cb(void *data, Eio_File *handler EINA_UNUSED,
                const Eina_File_Direct_Info *info EINA_UNUSED)
{
   Burst_Listing *listing = data;

   listing->listed++;
}

/* Main loop: on the first entry, once the worker has had the time to fill the
   pool past the limit and go to sleep on it, take the limit away. */
static void
_burst_entry_cb(void *data, Eio_File *handler EINA_UNUSED,
                const Eina_File_Direct_Info *info EINA_UNUSED)
{
   Burst_Listing *listing = data;

   listing->listed++;
   if (listing->listed > 1) return;

   usleep(100000);
   eio_memory_burst_limit_set(0);
}

static void
_burst_end_cb(void *data, Eio_File *handler EINA_UNUSED)
{
   Burst_Listing *listing = data;

   listing->ended++;
   if (listing->ended == listing->started) ecore_main_loop_quit();
}

static void
_burst_error_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED,
                int error EINA_UNUSED)
{
   ecore_main_loop_quit();
}

/* A listing that made no progress for a whole period is stalled: the test
   ends instead of hanging. The limit is given one nobody reaches in case that
   is what wakes the worker, so that nothing is left asleep behind it. */
static Eina_Bool
_burst_watchdog_cb(void *data)
{
   Burst_Listing *listing = data;

   if (listing->listed != listing->listed_at_last_check)
     {
        listing->listed_at_last_check = listing->listed;
        return ECORE_CALLBACK_RENEW;
     }

   listing->stalled = EINA_TRUE;
   eio_memory_burst_limit_set((size_t)-1);
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Lists dir "listings" times at once, and returns when all of them ended, one
   failed, or the watchdog found them stalled. */
static void
_burst_list(Burst_Listing *listing, const char *dir, unsigned int listings,
            Eio_Main_Direct_Cb entry_cb)
{
   Ecore_Timer *watchdog;
   unsigned int i;

   listing->started = listings;
   watchdog = ecore_timer_add(1.0, _burst_watchdog_cb, listing);
   for (i = 0; i < listings; i++)
     fail_if(!eio_file_direct_ls(dir, NULL, entry_cb, _burst_end_cb,
                                 _burst_error_cb, listing));
   ecore_main_loop_begin();

   if (!listing->stalled) ecore_timer_del(watchdog);
}

/* A worker that sleeps on the limit is only woken by the main loop freeing
 * memory below it. With the limit taken away that is never "below", so the
 * listing stopped where it was. */
EFL_START_TEST(eio_test_memory_burst_limit_removed_while_waiting)
{
   Eina_Tmpstr *test_dirname = get_eio_test_file_tmp_dir();
   Burst_Listing listing = { 0 };
   size_t previous_limit = eio_memory_burst_limit_get();

   fail_if(ecore_file_init() < 1);
   fail_if(!test_dirname);

   _burst_make_files(test_dirname, BURST_LISTING_FILES);

   eio_memory_burst_limit_set(BURST_LISTING_LIMIT);
   _burst_list(&listing, test_dirname, 1, _burst_entry_cb);

   eio_memory_burst_limit_set(previous_limit);
   fail_if(!ecore_file_recursive_rm(test_dirname));
   eina_tmpstr_del(test_dirname);
   ecore_file_shutdown();

   fail_if(listing.stalled);
   ck_assert_uint_eq(listing.ended, 1);
   ck_assert_uint_eq(listing.listed, BURST_LISTING_FILES);
}
EFL_END_TEST

/* Every thread that waits on the limit has to be woken when the main loop
 * frees memory. They were counted by a flag, which the first one woken
 * cleared before the next went to sleep: from then on nothing broadcast, and
 * the others slept for good. It takes several listings, the limit of the
 * default, and enough entries for all of them to wait. */
EFL_START_TEST(eio_test_memory_burst_limit_concurrent_listings)
{
   Eina_Tmpstr *test_dirname = get_eio_test_file_tmp_dir();
   Burst_Listing listing = { 0 };
   size_t previous_limit = eio_memory_burst_limit_get();

   fail_if(ecore_file_init() < 1);
   fail_if(!test_dirname);

   _burst_make_files(test_dirname, BURST_CONCURRENT_FILES);

   eio_memory_burst_limit_set(BURST_DEFAULT_LIMIT);
   _burst_list(&listing, test_dirname, BURST_CONCURRENT_LISTINGS,
               _burst_count_cb);

   eio_memory_burst_limit_set(previous_limit);
   fail_if(!ecore_file_recursive_rm(test_dirname));
   eina_tmpstr_del(test_dirname);
   ecore_file_shutdown();

   fail_if(listing.stalled);
   ck_assert_uint_eq(listing.ended, BURST_CONCURRENT_LISTINGS);
   ck_assert_uint_eq(listing.listed,
                     BURST_CONCURRENT_LISTINGS * BURST_CONCURRENT_FILES);
}
EFL_END_TEST

/* The pools keep a few freed entries for the next allocation. They were
 * still counted as memory in flight, and a limit under what they keep was
 * never reached again: the thread that waited on it stopped for good. A
 * limit of one byte is the extreme case, and 8192 and 65536 stand for the
 * ones in between that are smaller than a few entries. */
EFL_START_TEST(eio_test_memory_burst_limit_below_what_pools_keep)
{
   static const size_t limits[] = { 1, 8192, 65536 };
   Eina_Tmpstr *test_dirname = get_eio_test_file_tmp_dir();
   size_t previous_limit = eio_memory_burst_limit_get();
   unsigned int i;

   fail_if(ecore_file_init() < 1);
   fail_if(!test_dirname);

   _burst_make_files(test_dirname, BURST_LISTING_FILES);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(limits); i++)
     {
        Burst_Listing listing = { 0 };

        eio_memory_burst_limit_set(limits[i]);
        _burst_list(&listing, test_dirname, 1, _burst_count_cb);

        ck_assert_msg(!listing.stalled,
                      "a limit of %zu stopped the listing after %u of %u",
                      limits[i], listing.listed, BURST_LISTING_FILES);
        ck_assert_uint_eq(listing.ended, 1);
        ck_assert_uint_eq(listing.listed, BURST_LISTING_FILES);
     }

   eio_memory_burst_limit_set(previous_limit);
   fail_if(!ecore_file_recursive_rm(test_dirname));
   eina_tmpstr_del(test_dirname);
   ecore_file_shutdown();
}
EFL_END_TEST

#define CANCELED_LISTING_RUNS 40

typedef struct _Canceled_Listing Canceled_Listing;
struct _Canceled_Listing
{
   Eio_File *handler;
   volatile Eina_Bool blocked;
   volatile Eina_Bool released;
};

/* Worker thread: holds the listing on its first entry until the main loop
   has canceled it, so that the cancel always finds the thread in the middle
   of its walk. */
static Eina_Bool
_block_filter_cb(void *data, Eio_File *handler EINA_UNUSED,
                 const Eina_File_Direct_Info *info EINA_UNUSED)
{
   Canceled_Listing *listing = data;

   listing->blocked = EINA_TRUE;
   while (!listing->released) usleep(100);

   return EINA_TRUE;
}

static void
_canceled_entry_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED,
                   const Eina_File_Direct_Info *info EINA_UNUSED)
{
}

static void
_canceled_end_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED)
{
}

static void
_canceled_error_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED, int error EINA_UNUSED)
{
}

/* eio_file_cancel() takes the callbacks away, so the end of a canceled
   listing is only seen by the thread pool going quiet. */
static Eina_Bool
_wait_workers_cb(void *data EINA_UNUSED)
{
   if (ecore_thread_active_get() || ecore_thread_pending_get())
     return ECORE_CALLBACK_RENEW;

   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_cancel_when_blocked_cb(void *data)
{
   Canceled_Listing *listing = data;

   if (!listing->blocked) return ECORE_CALLBACK_RENEW;

   eio_file_cancel(listing->handler);
   listing->released = EINA_TRUE;
   ecore_timer_add(0.002, _wait_workers_cb, NULL);
   return ECORE_CALLBACK_CANCEL;
}

static void
_listing_canceled_once(const char *dir, Canceled_Listing *listing)
{
   listing->blocked = EINA_FALSE;
   listing->released = EINA_FALSE;
   listing->handler = eio_file_direct_ls(dir, _block_filter_cb, _canceled_entry_cb,
                                         _canceled_end_cb, _canceled_error_cb, listing);
   fail_if(!listing->handler);
   ecore_timer_add(0.001, _cancel_when_blocked_cb, listing);
   ecore_main_loop_begin();
   fail_if(!listing->blocked);
}

static void
_removed_cb(void *data EINA_UNUSED, Eio_File *handler EINA_UNUSED)
{
   ecore_main_loop_quit();
}

static size_t
_heap_in_use_get(void)
{
#if defined(__GLIBC__) && defined(__GLIBC_PREREQ)
# if __GLIBC_PREREQ(2, 33)
   struct mallinfo2 info = mallinfo2();

   return info.uordblks + info.hblkhd;
# endif
#endif
   return 0;
}

/* A listing canceled while its thread is still walking the directory ends
 * in the error callback, which has to free the iterator the thread walked
 * with: some 40 KB each time. The heap is measured because nothing else
 * sees it; without the glibc counters the test only checks that every
 * listing ends as canceled. */
EFL_START_TEST(eio_file_test_ls_canceled_frees_iterator)
{
   Eina_Tmpstr *test_dirname = get_eio_test_file_tmp_dir();
   Eina_Tmpstr *nested_dirname = create_test_dirs(test_dirname);
   Canceled_Listing listing = { NULL, EINA_FALSE, EINA_FALSE };
   size_t before, after;
   int removed = 0;
   unsigned int i;

   /* Once for what the first listing sets up for good. */
   _listing_canceled_once(test_dirname, &listing);

   before = _heap_in_use_get();
   for (i = 0; i < CANCELED_LISTING_RUNS; i++)
     _listing_canceled_once(test_dirname, &listing);
   after = _heap_in_use_get();

   /* A leak is 40 KB for each of the runs; what is left is what the pools
      of eio keep for reuse. */
   ck_assert_uint_lt((after > before) ? (after - before) : 0,
                     (CANCELED_LISTING_RUNS * 40 * 1024) / 8);

   eio_dir_unlink(test_dirname, _delete_filter_cb, _progress_cb, _removed_cb,
                  _error_cb, &removed);
   ecore_main_loop_begin();

   eina_tmpstr_del(nested_dirname);
   eina_tmpstr_del(test_dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_memory_burst_limit_default)
{
   ck_assert_uint_eq(eio_memory_burst_limit_get(), 4 * 1024 * 1024);
}
EFL_END_TEST

#ifndef _WIN32
typedef struct _Calls_Count
{
   int done;
   int errors;
} Calls_Count;

static void
_count_done_cb(void *data, Eio_File *handler EINA_UNUSED)
{
   Calls_Count *calls = data;

   calls->done++;
}

static void
_count_error_cb(void *data, Eio_File *handler EINA_UNUSED, int error EINA_UNUSED)
{
   Calls_Count *calls = data;

   calls->errors++;
}

static Eina_Bool
_loop_quit_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_loop_run(double seconds)
{
   ecore_timer_add(seconds, _loop_quit_cb, NULL);
   ecore_main_loop_begin();
}

/* Makes other a directory on another file system than dirname. */
static Eina_Bool
_other_fs_dir(Eina_Tmpstr *dirname, char *other)
{
   struct stat st_src, st_other;

   if (!mkdtemp(other)) return EINA_FALSE;
   if ((!stat(dirname, &st_src)) && (!stat(other, &st_other)) &&
       (st_src.st_dev != st_other.st_dev))
     return EINA_TRUE;
   rmdir(other);
   return EINA_FALSE;
}

/* Once the workers of ecore are gone, no new one can start until old is set
 * back: ecore then cancels a job it cannot give to a worker. The limit does
 * not hold for root. */
static Eina_Bool
_thread_start_forbid(struct rlimit *old)
{
   struct rlimit none;
   double end = ecore_time_get() + 5.0;

   if (getuid() == 0) return EINA_FALSE;
   while (ecore_thread_available_get() < ecore_thread_max_get())
     {
        if (ecore_time_get() > end) return EINA_FALSE;
        usleep(1000);
     }
   if (getrlimit(RLIMIT_NPROC, old)) return EINA_FALSE;
   none = *old;
   none.rlim_cur = 0;
   return !setrlimit(RLIMIT_NPROC, &none);
}

/* A move across file systems hands over to a copy. When the copy cannot
 * start, the move fails once and is freed once. */
EFL_START_TEST(eio_test_file_move_copy_cannot_start)
{
   Calls_Count calls = { 0, 0 };
   char src[PATH_MAX], dst[PATH_MAX];
   char other[] = "/dev/shm/eio_move_XXXXXX";
   Eina_Tmpstr *dirname;
   struct rlimit old;
   Eina_Bool forbidden;
   int fd;

   dirname = get_eio_test_file_tmp_dir();
   ck_assert_ptr_ne(dirname, NULL);
   if (!_other_fs_dir(dirname, other))
     {
        fprintf(stderr, "%s: skipped, /dev/shm is not another file system\n", __func__);
        rmdir(dirname);
        eina_tmpstr_del(dirname);
        return;
     }
   snprintf(src, sizeof(src), "%s/src", dirname);
   snprintf(dst, sizeof(dst), "%s/dst", other);
   fd = open(src, O_WRONLY | O_CREAT | O_BINARY, 0600);
   ck_assert_int_ge(fd, 0);
   close(fd);

   ck_assert_ptr_ne(eio_file_move(src, dst, NULL, _count_done_cb,
                                  _count_error_cb, &calls),
                    NULL);
   /* the rename fails with EXDEV and its worker goes, while the loop has
      not run the end of the move yet: the copy it starts then cannot */
   forbidden = _thread_start_forbid(&old);
   _loop_run(0.5);
   if (forbidden)
     {
        ck_assert(!setrlimit(RLIMIT_NPROC, &old));
        ck_assert_int_eq(calls.done, 0);
        ck_assert_int_eq(calls.errors, 1);
        ck_assert_int_eq(access(src, F_OK), 0);
     }
   else
     fprintf(stderr, "%s: skipped, threads can still start\n", __func__);

   unlink(src);
   unlink(dst);
   rmdir(other);
   rmdir(dirname);
   eina_tmpstr_del(dirname);
}
EFL_END_TEST

/* A move cancelled while its rename fails across file systems does not
 * go on with a copy: the source stays, and nothing is called. */
EFL_START_TEST(eio_test_file_move_cancel_exdev)
{
   Calls_Count calls = { 0, 0 };
   char src[PATH_MAX], dst[PATH_MAX];
   char other[] = "/dev/shm/eio_move_XXXXXX";
   Eina_Tmpstr *dirname;
   Eio_File *mv;
   int fd;

   dirname = get_eio_test_file_tmp_dir();
   ck_assert_ptr_ne(dirname, NULL);
   if (!_other_fs_dir(dirname, other))
     {
        fprintf(stderr, "%s: skipped, /dev/shm is not another file system\n", __func__);
        rmdir(dirname);
        eina_tmpstr_del(dirname);
        return;
     }
   snprintf(src, sizeof(src), "%s/src", dirname);
   snprintf(dst, sizeof(dst), "%s/dst", other);
   fd = open(src, O_WRONLY | O_CREAT | O_BINARY, 0600);
   ck_assert_int_ge(fd, 0);
   close(fd);

   mv = eio_file_move(src, dst, NULL, _count_done_cb, _count_error_cb, &calls);
   ck_assert_ptr_ne(mv, NULL);
   /* the rename has failed with EXDEV, its end waits for the loop; were it
      still running, the cancel would only come first */
   usleep(200000);
   eio_file_cancel(mv);
   _loop_run(0.5);

   ck_assert_int_eq(calls.done, 0);
   ck_assert_int_eq(calls.errors, 0);
   ck_assert_int_eq(access(src, F_OK), 0);
   ck_assert_int_ne(access(dst, F_OK), 0);

   unlink(src);
   unlink(dst);
   rmdir(other);
   rmdir(dirname);
   eina_tmpstr_del(dirname);
}
EFL_END_TEST

static int _blocker_running = 0;
static int _blocker_release = 0;

static void
_blocker_run(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   __atomic_store_n(&_blocker_running, 1, __ATOMIC_RELEASE);
   while (!__atomic_load_n(&_blocker_release, __ATOMIC_ACQUIRE))
     usleep(1000);
}

static void
_blocker_end(void *data EINA_UNUSED, Ecore_Thread *thread EINA_UNUSED)
{
   ecore_main_loop_quit();
}

/* Keeps the only worker of ecore busy until _workers_unblock(): the jobs
 * added meanwhile wait for it. */
static Eina_Bool
_workers_block(void)
{
   double end = ecore_time_get() + 5.0;

   while (ecore_thread_available_get() < ecore_thread_max_get())
     {
        if (ecore_time_get() > end) return EINA_FALSE;
        usleep(1000);
     }
   ecore_thread_max_set(1);
   __atomic_store_n(&_blocker_running, 0, __ATOMIC_RELEASE);
   __atomic_store_n(&_blocker_release, 0, __ATOMIC_RELEASE);
   if (!ecore_thread_run(_blocker_run, _blocker_end, _blocker_end, NULL))
     return EINA_FALSE;
   while (!__atomic_load_n(&_blocker_running, __ATOMIC_ACQUIRE))
     {
        if (ecore_time_get() > end) return EINA_FALSE;
        usleep(1000);
     }
   return EINA_TRUE;
}

static void
_workers_unblock(void)
{
   __atomic_store_n(&_blocker_release, 1, __ATOMIC_RELEASE);
   ecore_main_loop_begin();
   ecore_thread_max_reset();
}

static void
_xattr_data_cb(void *data, Eio_File *handler EINA_UNUSED,
               const char *xattr_data EINA_UNUSED, unsigned int xattr_size EINA_UNUSED)
{
   Calls_Count *calls = data;

   calls->done++;
}

/* An xattr get cancelled before it ran frees nothing it did not get. */
EFL_START_TEST(eio_test_file_xattr_get_cancel_queued)
{
   Calls_Count calls = { 0, 0 };
   Eina_Tmpstr *dirname;
   Eio_File *queued;

   dirname = get_eio_test_file_tmp_dir();
   ck_assert_ptr_ne(dirname, NULL);

   ck_assert(_workers_block());
   queued = eio_file_xattr_get(dirname, "user.eio", _xattr_data_cb, _count_error_cb,
                               &calls);
   ck_assert_ptr_ne(queued, NULL);
   eio_file_cancel(queued);
   _workers_unblock();
   _loop_run(0.2);

   ck_assert_int_eq(calls.done, 0);
   ck_assert_int_eq(calls.errors, 0);

   rmdir(dirname);
   eina_tmpstr_del(dirname);
}
EFL_END_TEST

static void
_eet_error_cb(void *data, Eio_File *handler EINA_UNUSED, Eet_Error err EINA_UNUSED)
{
   Calls_Count *calls = data;

   calls->errors++;
}

/* Nothing of an eio_eet_close() cancelled before it ran is called. */
EFL_START_TEST(eio_test_file_eet_close_cancel_queued)
{
   Calls_Count calls = { 0, 0 };
   char path[PATH_MAX];
   Eina_Tmpstr *dirname;
   Eio_File *queued;
   Eet_File *ef;

   dirname = get_eio_test_file_tmp_dir();
   ck_assert_ptr_ne(dirname, NULL);
   snprintf(path, sizeof(path), "%s/file.eet", dirname);
   ef = eet_open(path, EET_FILE_MODE_WRITE);
   ck_assert_ptr_ne(ef, NULL);

   ck_assert(_workers_block());
   queued = eio_eet_close(ef, _count_done_cb, _eet_error_cb, &calls);
   ck_assert_ptr_ne(queued, NULL);
   eio_file_cancel(queued);
   _workers_unblock();
   _loop_run(0.2);

   ck_assert_int_eq(calls.done, 0);
   ck_assert_int_eq(calls.errors, 0);

   eet_close(ef);
   unlink(path);
   rmdir(dirname);
   eina_tmpstr_del(dirname);
}
EFL_END_TEST
#endif

void
eio_test_file(TCase *tc)
{
    tcase_add_test(tc, eio_file_test_ls);
    tcase_add_test(tc, eio_file_test_file);
    tcase_add_test(tc, eio_file_test_open);
    tcase_add_test(tc, eio_file_test_move_existing);
    tcase_add_test(tc, eio_file_test_ls_canceled_frees_iterator);
    tcase_add_test(tc, eio_test_memory_burst_limit_removed_while_waiting);
    tcase_add_test(tc, eio_test_memory_burst_limit_concurrent_listings);
    tcase_add_test(tc, eio_test_memory_burst_limit_below_what_pools_keep);
    tcase_add_test(tc, eio_test_memory_burst_limit_default);
#ifndef _WIN32
    tcase_add_test(tc, eio_test_file_move_copy_cannot_start);
    tcase_add_test(tc, eio_test_file_move_cancel_exdev);
    tcase_add_test(tc, eio_test_file_xattr_get_cancel_queued);
    tcase_add_test(tc, eio_test_file_eet_close_cancel_queued);
#endif
}
