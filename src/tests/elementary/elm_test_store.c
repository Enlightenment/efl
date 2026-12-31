#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Elementary.h>
#include "elm_suite.h"

#ifndef _WIN32
# include <unistd.h>
# ifdef HAVE_MALLOPT
#  include <malloc.h>
# endif

# define ROW_H 100
# define WAIT_TRIES 2000
# define SETTLE_TRIES 100

static int _list_entered;
static int _list_release;
static int _slow_fetch_entered;
static int _slow_fetch_path_ok;

static void
_sleep_msec(int ms)
{
   usleep(ms * 1000);
}

static Eina_Bool
_list_all(void *data EINA_UNUSED, Elm_Store_Item_Info *info)
{
   info->mapping = NULL;
   return EINA_TRUE;
}

/* Runs in a worker thread until the test lets it go. */
static Eina_Bool
_list_held(void *data EINA_UNUSED, Elm_Store_Item_Info *info)
{
   int i;

   __atomic_store_n(&_list_entered, 1, __ATOMIC_RELEASE);
   for (i = 0; (i < WAIT_TRIES) && !__atomic_load_n(&_list_release, __ATOMIC_ACQUIRE); i++)
     {
        _sleep_msec(5);
     }
   info->mapping = NULL;
   return EINA_TRUE;
}

/* Runs in a worker thread, with the lock of the item taken, long enough for
 * the main loop to free the item meanwhile. */
static void
_fetch_slow(void *data EINA_UNUSED, Elm_Store_Item *sti)
{
   const char *path;

   __atomic_store_n(&_slow_fetch_entered, 1, __ATOMIC_RELEASE);
   _sleep_msec(200);
   path = elm_store_item_filesystem_path_get(sti);
   _slow_fetch_path_ok = path && strstr(path, "/item0");
}

/* What is freed is overwritten, so that a use of freed memory shows. */
static void
_freed_memory_overwrite(Eina_Bool on)
{
# ifdef HAVE_MALLOPT
   mallopt(M_PERTURB, on ? 0x5a : 0);
# else
   (void)on;
# endif
}

static void
_settle(void)
{
   int i;

   for (i = 0; i < SETTLE_TRIES; i++)
     {
        ecore_main_loop_iterate();
        _sleep_msec(5);
     }
}

static Elm_Store *
_store_of_one_file(Evas_Object **win, Evas_Object **genlist, Eina_Tmpstr **dir,
                   Elm_Store_Item_List_Cb list)
{
   Elm_Store *store;
   char path[PATH_MAX];
   FILE *f;

   ck_assert(eina_file_mkdtemp("elm_store_XXXXXX", dir));
   snprintf(path, sizeof(path), "%s/item0", *dir);
   f = fopen(path, "w");
   ck_assert_ptr_ne(f, NULL);
   fclose(f);

   _freed_memory_overwrite(EINA_TRUE);
   *win = win_add(NULL, "store", ELM_WIN_BASIC);
   evas_object_resize(*win, 200, 2 * ROW_H);
   *genlist = elm_genlist_add(*win);
   evas_object_resize(*genlist, 200, 2 * ROW_H);
   evas_object_show(*genlist);
   evas_object_show(*win);

   store = elm_store_filesystem_new();
   elm_store_list_func_set(store, list, NULL);
   elm_store_fetch_func_set(store, _fetch_slow, NULL);
   elm_store_target_genlist_set(store, *genlist);
   elm_store_filesystem_directory_set(store, *dir);
   return store;
}

/* A lock that was destroyed only shows as a message of eina on stderr. */
static void
_settle_with_no_lock_error(void)
{
   Eina_Tmpstr *path;
   char buf[4096];
   ssize_t len;
   int fd, saved;

   fd = eina_file_mkstemp("elm_store_stderr_XXXXXX", &path);
   ck_assert_int_ne(fd, -1);
   unlink(path);
   eina_tmpstr_del(path);
   saved = dup(STDERR_FILENO);
   dup2(fd, STDERR_FILENO);
   _settle();
   dup2(saved, STDERR_FILENO);
   close(saved);

   len = pread(fd, buf, sizeof(buf) - 1, 0);
   close(fd);
   ck_assert_int_ge(len, 0);
   buf[len] = '\0';
   ck_assert_msg(!strstr(buf, "EINA ERROR"), "%s", buf);
}

static void
_wait_for(Evas_Object *win, int *flag)
{
   int i;

   for (i = 0; (i < WAIT_TRIES) && !__atomic_load_n(flag, __ATOMIC_ACQUIRE); i++)
     {
        force_render(win);
        ecore_main_loop_iterate();
        _sleep_msec(5);
     }
   ck_assert_int_lt(i, WAIT_TRIES);
}

static void
_store_free_while_fetching(Eina_Bool genlist_first)
{
   Evas_Object *win, *genlist;
   Eina_Tmpstr *dir;
   Elm_Store *store;

   _slow_fetch_entered = 0;
   _slow_fetch_path_ok = 0;
   store = _store_of_one_file(&win, &genlist, &dir, _list_all);
   _wait_for(win, &_slow_fetch_entered);

   if (genlist_first) evas_object_del(genlist);
   elm_store_free(store);
   /* the fetch ran to its end, on an item that was still whole */
   ck_assert(_slow_fetch_path_ok);
   /* and the end of its job is still to be called */
   _settle_with_no_lock_error();

   evas_object_del(win);
   _freed_memory_overwrite(EINA_FALSE);
   ecore_file_recursive_rm(dir);
   eina_tmpstr_del(dir);
}

EFL_START_TEST(elm_store_free_while_fetching)
{
   _store_free_while_fetching(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(elm_store_genlist_del_while_fetching)
{
   _store_free_while_fetching(EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(elm_store_free_while_listing)
{
   Evas_Object *win, *genlist;
   Eina_Tmpstr *dir;
   Elm_Store *store;

   _list_entered = 0;
   _list_release = 0;
   store = _store_of_one_file(&win, &genlist, &dir, _list_held);
   _wait_for(win, &_list_entered);

   elm_store_free(store);
   __atomic_store_n(&_list_release, 1, __ATOMIC_RELEASE);
   _settle();
   /* nothing was added to the genlist by a store that is gone */
   ck_assert_int_eq(elm_genlist_items_count(genlist), 0);

   evas_object_del(win);
   _freed_memory_overwrite(EINA_FALSE);
   ecore_file_recursive_rm(dir);
   eina_tmpstr_del(dir);
}
EFL_END_TEST
#endif

void elm_test_store(TCase *tc)
{
#ifndef _WIN32
   tcase_add_test(tc, elm_store_free_while_fetching);
   tcase_add_test(tc, elm_store_genlist_del_while_fetching);
   tcase_add_test(tc, elm_store_free_while_listing);
#else
   (void)tc;
#endif
}
