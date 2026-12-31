#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include <unistd.h>
#include <string.h>
#ifndef _WIN32
# include <fcntl.h>
# include <sched.h>
# include <sys/resource.h>
# include <sys/stat.h>
# include <sys/wait.h>
#endif
/* ELF: an executable can override a symbol of a shared library */
#if defined(EIO_TEST_STATAT_HOLD) && defined(__ELF__)
# define EIO_TEST_SCAN_HOLD 1
# include <dlfcn.h>
#endif

#include <Ecore.h>
#include <Ecore_File.h>
#include <Eio.h>

#include "eio_suite.h"
#include "eio_test_common.h"

/////////////////timeout function

#define TEST_TIMEOUT_SEC 1
#define TEST_OPERATION_DELAY 0.05

static Ecore_Timer *test_timeout_timer;
static Eina_Bool test_timeout_wanted;

static Eina_Bool
_test_timeout_cb(void *data EINA_UNUSED)
{
   ck_abort_msg("test timeout");
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void _cancel_timeout()
{
   test_timeout_wanted = EINA_FALSE;
   if (test_timeout_timer != NULL)
     {
        ecore_timer_del (test_timeout_timer);
        test_timeout_timer = NULL;
     }
}

/* The timeout counts from the last change the test made, not from its
 * start: under I/O pressure the kernel can hold a file creation or a
 * mkdtemp() for more than a second, and the event can only follow it. */
static void
_test_timeout_restart(void)
{
   if (!test_timeout_wanted) return;
   if (test_timeout_timer)
     ecore_timer_reset(test_timeout_timer);
   else
     test_timeout_timer = ecore_timer_add(TEST_TIMEOUT_SEC, _test_timeout_cb, NULL);
}

static Eina_Bool
_test_timeout_expected(void *data EINA_UNUSED)
{
   if (test_timeout_timer != NULL)
     {
        _cancel_timeout();
     }
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

///////////////// file and directory operations

typedef struct {
   const char *src;
   const char *dst;
} RenameOperation;

static Eina_Bool
_delete_directory(void *data)
{
   const char *dirname = (const char*)data;
   if (ecore_file_is_dir(dirname))
     {
        ecore_file_recursive_rm(dirname);
     }
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_create_directory(void *data)
{
   const char *dirname = (const char*)data;
   ecore_file_mkpath(dirname);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}


static Eina_Bool
_create_file(void *data)
{
   FILE *fd = fopen((const char*)data, "wb+");
   ck_assert_ptr_ne(fd, NULL);
   fprintf(fd, "test test");
   fclose(fd);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_delete_file(void *data)
{
   Eina_Bool file_removed = ecore_file_remove((const char*)data);
   ck_assert(file_removed);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_modify_file(void *data)
{
   FILE *fd = fopen((const char*)data, "ab");
   ck_assert_ptr_ne(fd, NULL);
   fprintf(fd, "appened");
   fclose(fd);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_modify_attrib_file(void *data)
{
   int ret;

#ifdef _WIN32
   /* only the read-only attribute follows the mode, and nothing is reported
    * when it stays as it was: set it before it is cleared */
   ck_assert_int_eq(chmod((const char*)data, 0444), 0);
#endif
   ret = chmod((const char*)data, 0666);
   ck_assert_int_eq(ret, 0);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

/////// helper functions

static Eina_Bool
_check_event_path(void *data, void *event)
{
   const char *f = ((Eio_Monitor_Event*)event)->filename;
    /* ignore directory creation events */
   if (ecore_file_is_dir(f)) return ECORE_CALLBACK_RENEW;
   ck_assert_str_eq((const char*)data, f);
   return EINA_TRUE;
}

static Eina_Tmpstr *
_common_init(void)
{
   Eina_Tmpstr *dirname;
   ecore_file_init();

   //test timeout, started by the first change
   test_timeout_wanted = EINA_TRUE;

   eina_file_mkdtemp("checkFileCreationXXXXXX", &dirname);
   return dirname;
}

static void
_common_shutdown(Eina_Tmpstr *dirname)
{
   _delete_directory((void*)dirname);
   ecore_file_shutdown();
   eina_tmpstr_del(dirname);
   _cancel_timeout();
}

/////// tests monitoring a directory

EFL_START_TEST(eio_test_monitor_add_and_remove)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eio_Monitor *monitor;

   filename = eina_stringshare_printf("%s/eio_test_monitor_add_and_remove", dirname);
   _create_directory((void*)filename);

   //monitor directory
   monitor = eio_monitor_add(filename);
   ck_assert_str_eq(eio_monitor_path_get(monitor), filename);

   eio_monitor_del(monitor);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_monitor_add_remove_add)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eio_Monitor *monitor1;
   Eio_Monitor *monitor2;

   filename = eina_stringshare_printf("%s/eio_test_monitor_add_remove_add", dirname);
   _create_directory((void*)filename);

   //monitor directory
   monitor1 = eio_monitor_add(filename);
   eio_monitor_del(monitor1);

   monitor2 = eio_monitor_add(filename);
   eio_monitor_del(monitor2);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_monitor_add_add_remove_remove)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename1;
   Eina_Stringshare *filename2;
   Eio_Monitor *monitor1;
   Eio_Monitor *monitor2;

   filename1 = eina_stringshare_printf("%s/eio_test_monitor_add_add_remove_remove", dirname);
   filename2 = eina_stringshare_printf("%s/eio_test_monitor_add_add_remove_remove", dirname);
   _create_directory((void*)filename1);
   _create_directory((void*)filename2);

   //monitor directory
   monitor1 = eio_monitor_add(filename1);
   monitor2 = eio_monitor_add(filename2);

   eio_monitor_del(monitor2);
   eio_monitor_del(monitor1);

   _common_shutdown(dirname);
}
EFL_END_TEST

static Eina_Bool
_file_created_cb(void *data, int type, void *event)
{
   ck_assert_int_eq(type, (int)EIO_MONITOR_FILE_CREATED);
   if (_check_event_path(data, event))
     {
        _cancel_timeout();
        ecore_main_loop_quit();
     }
   return EINA_TRUE;
}


EFL_START_TEST(eio_test_monitor_directory_file_created_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_directory_file_created_notify", dirname);

   //monitor directory
   eio_monitor_add(dirname);
   ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _file_created_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST

struct {
   Eina_Stringshare *s;
   Eina_Bool checked;
} multi_files[] = {
  { NULL, EINA_FALSE },
  { NULL, EINA_FALSE },
  { NULL, EINA_FALSE },
  { NULL, EINA_FALSE }
};

static Eina_Bool
_multi_file_created_cb(void *data EINA_UNUSED, int type, void *event)
{
   Eio_Monitor_Event *ev = event;
   Eina_Bool checked = EINA_TRUE;
   int i;

   ck_assert_int_eq(type, (int)EIO_MONITOR_FILE_CREATED);

   for (i = 0; multi_files[i].s && strcmp(multi_files[i].s, ev->filename); i++)
     ;

   if (!multi_files[i].s) return EINA_TRUE;
   multi_files[i].checked = EINA_TRUE;

   for (i = 0; multi_files[i].s; i++)
     checked &= multi_files[i].checked;

   if (!checked) return EINA_TRUE;

   _cancel_timeout();
   ecore_main_loop_quit();
   return EINA_TRUE;
}

EFL_START_TEST(eio_test_monitor_directory_multi_file_created_notify)
{
   Eina_Tmpstr *dirname = _common_init();

   multi_files[0].s = eina_stringshare_printf("%s/eio_test_monitor_directory_m1file_created_notify", dirname);
   multi_files[1].s = eina_stringshare_printf("%s/eio_test_monitor_directory_m2file_created_notify", dirname);
   multi_files[2].s = eina_stringshare_printf("%s/eio_test_monitor_directory_m3file_created_notify", dirname);

   //monitor directory
   eio_monitor_add(dirname);
   ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _multi_file_created_cb, NULL);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, multi_files[0].s);
   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, multi_files[1].s);
   ecore_timer_add(TEST_OPERATION_DELAY + TEST_OPERATION_DELAY, _create_file, multi_files[2].s);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST

static Eina_Bool
_file_deleted_cb(void *data, int type, void *event)
{
   ck_assert_int_eq(type, (int)EIO_MONITOR_FILE_DELETED);
   if (_check_event_path(data, event))
     {
        _cancel_timeout();
        ecore_main_loop_quit();
     }
   return EINA_TRUE;
}

EFL_START_TEST(eio_test_monitor_directory_file_deleted_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_directory_file_deleted_notify", dirname);
   _create_file((void*)filename);

   //monitor directory
   eio_monitor_add(dirname);
   ecore_event_handler_add(EIO_MONITOR_FILE_DELETED, _file_deleted_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _delete_file, filename);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST

static Eina_Bool
_file_modified_cb(void *data, int type, void *event)
{
   ck_assert_int_eq(type, (int)EIO_MONITOR_FILE_MODIFIED);
   if (_check_event_path(data, event))
     {
        _cancel_timeout();
        ecore_main_loop_quit();
     }
   return EINA_TRUE;
}

EFL_START_TEST(eio_test_monitor_directory_file_modified_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_directory_file_modified_notify", dirname);
   _create_file((void*)filename);

   //monitor directory
   eio_monitor_add(dirname);
   ecore_event_handler_add(EIO_MONITOR_FILE_MODIFIED, _file_modified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

   ecore_main_loop_begin();

   //cleanup
   _common_shutdown(dirname);
}
EFL_END_TEST

static Eina_Bool
_file_closed_cb(void *data, int type, void *event)
{
   ck_assert_int_eq(type, (int)EIO_MONITOR_FILE_CLOSED);
   if (_check_event_path(data, event))
     {
        _cancel_timeout();
        ecore_main_loop_quit();
     }
   return EINA_TRUE;
}

EFL_START_TEST(eio_test_monitor_directory_file_closed_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eio_Monitor *monitor;

   filename = eina_stringshare_printf("%s/eio_test_monitor_directory_file_closed_notify", dirname);
   _create_file((void*)filename);

   //monitor directory
   monitor = eio_monitor_add(dirname);
   if (eio_monitor_fallback_check(monitor))
     printf("skipping %s: using fallback monitoring\n", "eio_test_monitor_directory_file_closed_notify");
   else
     {
        ecore_event_handler_add(EIO_MONITOR_FILE_CLOSED, _file_closed_cb, filename);
        ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

        ecore_main_loop_begin();
     }

   _common_shutdown(dirname);
}
EFL_END_TEST

static Eina_Bool
_directory_created_cb(void *data, int type, void *event)
{
   ck_assert_int_eq(type, (int)EIO_MONITOR_DIRECTORY_CREATED);
   if (_check_event_path(data, event))
     {
        _cancel_timeout();
        ecore_main_loop_quit();
     }
   return EINA_TRUE;
}

EFL_START_TEST(eio_test_monitor_directory_directory_created_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_directory_directory_created_notify", dirname);

   //monitor directory
   eio_monitor_add(dirname);
   ecore_event_handler_add(EIO_MONITOR_DIRECTORY_CREATED, _directory_created_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_directory, filename);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST

static Eina_Bool
_directory_deleted_cb(void *data, int type, void *event)
{
   ck_assert_int_eq(type, (int)EIO_MONITOR_DIRECTORY_DELETED);
   if (_check_event_path(data, event))
     {
        _cancel_timeout();
        ecore_main_loop_quit();
     }
   return EINA_TRUE;
}

EFL_START_TEST(eio_test_monitor_directory_directory_deleted_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_directory_directory_deleted_notify", dirname);
   _create_directory((void*)filename);

   //monitor directory
   eio_monitor_add(dirname);
   ecore_event_handler_add(EIO_MONITOR_DIRECTORY_DELETED, _directory_deleted_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _delete_directory, filename);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST

static Eina_Bool
_directory_modified_cb(void *data, int type, void *event)
{
   ck_assert_int_eq(type, (int)EIO_MONITOR_DIRECTORY_MODIFIED);
   if (_check_event_path(data, event))
     {
        _cancel_timeout();
        ecore_main_loop_quit();
     }
   return EINA_TRUE;
}


EFL_START_TEST(eio_test_monitor_directory_directory_modified_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_directory_directory_modified_notify", dirname);
   _create_directory((void*)filename);

   //monitor directory
   eio_monitor_add(dirname);
   ecore_event_handler_add(EIO_MONITOR_DIRECTORY_MODIFIED, _directory_modified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_attrib_file, filename);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST


static Eina_Bool
_directory_self_deleted_cb(void *data, int type, void *event)
{
   ck_assert_int_eq(type, (int)EIO_MONITOR_SELF_DELETED);
   if (_check_event_path(data, event))
     {
        _cancel_timeout();
        ecore_main_loop_quit();
     }
   return EINA_TRUE;
}


EFL_START_TEST(eio_test_monitor_directory_directory_self_deleted_notify)
{
   Eina_Tmpstr *dirname = _common_init();

   //monitor directory
   eio_monitor_add(dirname);
   ecore_event_handler_add(EIO_MONITOR_SELF_DELETED, _directory_self_deleted_cb, dirname);

   ecore_timer_add(TEST_OPERATION_DELAY, _delete_directory, dirname);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST

//////// test monitoring a single file

EFL_START_TEST(eio_test_monitor_file_file_modified_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/filecreated", dirname);
   _create_file((void*)filename);

   //monitor file
   eio_monitor_add(filename);
   ecore_event_handler_add(EIO_MONITOR_FILE_MODIFIED, _file_modified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

   ecore_main_loop_begin();

   //cleanup
   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_monitor_file_file_attrib_modified_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_file_file_attrib_modified_notify", dirname);
   _create_file((void*)filename);

   //monitor file
   eio_monitor_add(filename);
   ecore_event_handler_add(EIO_MONITOR_FILE_MODIFIED, _file_modified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_attrib_file, filename);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST


EFL_START_TEST(eio_test_monitor_file_file_closed_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eio_Monitor *monitor;

   filename = eina_stringshare_printf("%s/eio_test_monitor_file_file_closed_notify", dirname);
   _create_file((void*)filename);

   //monitor file
   monitor = eio_monitor_add(dirname);
   if (eio_monitor_fallback_check(monitor))
     printf("skipping %s: using fallback monitoring\n", "eio_test_monitor_file_file_closed_notify");
   else
     {
        ecore_event_handler_add(EIO_MONITOR_FILE_CLOSED, _file_closed_cb, filename);
        ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

        ecore_main_loop_begin();
     }

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_monitor_file_file_self_deleted_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_file_file_self_deleted_notify", dirname);
   _create_file((void*)filename);

   //monitor file
   eio_monitor_add(filename);
   ecore_event_handler_add(EIO_MONITOR_SELF_DELETED, _directory_self_deleted_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _delete_file, filename);

   ecore_main_loop_begin();

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_monitor_two_monitors_one_event)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Tmpstr *dirname2;

   Eina_Stringshare *filename;

   eina_file_mkdtemp("checkFileCreationXXXXXX", &dirname2);
   filename = eina_stringshare_printf("%s/eio_test_monitor_two_monitors_one_event", dirname);

   //monitor directory
   eio_monitor_add(dirname);
   eio_monitor_add(dirname2);
   ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _file_created_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);

   ecore_main_loop_begin();

   _delete_directory((void*)dirname2);
   _common_shutdown(dirname);
}
EFL_END_TEST


EFL_START_TEST(eio_test_monitor_two_monitors_one_removed_one_event)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Tmpstr *dirname2;

   Eina_Stringshare *filename;

   Eio_Monitor *monitor;

   eina_file_mkdtemp("checkFileCreationXXXXXX", &dirname2);
   filename = eina_stringshare_printf("%s/eio_test_monitor_two_monitors_one_removed", dirname);

   //monitor directory
   monitor = eio_monitor_add(dirname2);
   eio_monitor_add(dirname);
   eio_monitor_del(monitor);
   ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _file_created_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);

   ecore_main_loop_begin();

   _delete_directory((void*)dirname2);
   _common_shutdown(dirname);
}
EFL_END_TEST

static Eina_Bool
_unexpected_event_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   ck_abort_msg("unexpected event");
   return EINA_TRUE;
}

#ifdef _WIN32
static Eina_Bool file_modified_seen = EINA_FALSE;

static Eina_Bool
_file_modified_seen_cb(void *data, int type EINA_UNUSED, void *event)
{
   if (_check_event_path(data, event)) file_modified_seen = EINA_TRUE;
   return ECORE_CALLBACK_PASS_ON;
}

/* EIO_MONITOR_FILE_CLOSED is documented as never sent on Windows, which
 * tells of the changes of a file but not of its end: only the changes are
 * heard. */
EFL_START_TEST(eio_test_monitor_file_closed_never_sent)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;

   filename = eina_stringshare_printf("%s/eio_test_monitor_file_closed_never_sent", dirname);
   _create_file((void*)filename);

   ck_assert_ptr_ne(eio_monitor_add(dirname), NULL);
   ecore_event_handler_add(EIO_MONITOR_FILE_MODIFIED, _file_modified_seen_cb, filename);
   ecore_event_handler_add(EIO_MONITOR_FILE_CLOSED, _unexpected_event_cb, NULL);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);
   ecore_timer_add(0.3, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   ck_assert(file_modified_seen);
   _common_shutdown(dirname);
}
EFL_END_TEST
#endif

EFL_START_TEST(eio_test_monitor_two_monitors_one_removed_no_event)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Tmpstr *dirname2;

   Eina_Stringshare *filename;

   Eio_Monitor *monitor;

   eina_file_mkdtemp("checkFileCreationXXXXXX", &dirname2);
   filename = eina_stringshare_printf("%s/eio_test_monitor_two_monitors_one_removed", dirname);

   //monitor directory
   monitor = eio_monitor_add(dirname);
   eio_monitor_add(dirname2);
   eio_monitor_del(monitor);
   ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _unexpected_event_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);
   ecore_timer_add(0.2, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   _delete_directory((void*)dirname2);
   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_monitor_two_files_in_same_directory)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eina_Stringshare *filename2;

   filename = eina_stringshare_printf("%s/eio_test_monitor_two_files_in_same_directory_1", dirname);
   filename2 = eina_stringshare_printf("%s/eio_test_monitor_two_files_in_same_directory_2", dirname);
   _create_file((void*)filename);
   _create_file((void*)filename2);

   //monitor file
   eio_monitor_add(filename);
   eio_monitor_add(filename2);
   ecore_event_handler_add(EIO_MONITOR_FILE_MODIFIED, _file_modified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

   ecore_main_loop_begin();

   //cleanup
   _common_shutdown(dirname);
}
EFL_END_TEST


EFL_START_TEST(eio_test_monitor_two_files_in_same_directory_one_removed)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eina_Stringshare *filename2;
   Eio_Monitor *monitor;

   filename = eina_stringshare_printf("%s/eio_test_monitor_two_files_in_same_directory_one_removed_1", dirname);
   filename2 = eina_stringshare_printf("%s/eio_test_monitor_two_files_in_same_directory_one_removed_2", dirname);
   _create_file((void*)filename);
   _create_file((void*)filename2);

   //monitor file
   monitor = eio_monitor_add(filename);
   eio_monitor_add(filename2);
   eio_monitor_del(monitor);

   ecore_event_handler_add(EIO_MONITOR_FILE_MODIFIED, _unexpected_event_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);
   ecore_timer_add(0.2, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   //cleanup
   _common_shutdown(dirname);
}
EFL_END_TEST

/////// monitors of one inode

typedef struct
{
   Eio_Monitor *expected;
   int seen_expected;
} Monitor_Pair;

static Eina_Bool
_monitor_pair_created(void *data, int type EINA_UNUSED, void *event)
{
   Eio_Monitor_Event *ev = event;
   Monitor_Pair *pair = data;

   if (ev->monitor == pair->expected) pair->seen_expected++;
   return ECORE_CALLBACK_PASS_ON;
}

/* Two monitors of one directory, one deleted: the other keeps hearing it. */
EFL_START_TEST(eio_test_monitor_second_survives_first_del)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Ecore_Event_Handler *handler;
   Monitor_Pair pair = { 0 };
   Eio_Monitor *first;
   Eio_Monitor *second;

   filename = eina_stringshare_printf("%s/eio_test_monitor_second_survives_first_del", dirname);
   first = eio_monitor_add(dirname);
   ck_assert_ptr_ne(first, NULL);
   eio_test_dir_mtime_bump(dirname);
   second = eio_monitor_add(dirname);
   ck_assert_ptr_ne(second, NULL);
   ck_assert_ptr_ne(first, second);

   eio_monitor_del(first);
   pair.expected = second;
   handler = ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _monitor_pair_created, &pair);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);
   ecore_timer_add(0.3, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   ck_assert_int_ge(pair.seen_expected, 1);

   ecore_event_handler_del(handler);
   eio_monitor_del(second);
   eina_stringshare_del(filename);
   _common_shutdown(dirname);
}
EFL_END_TEST

/* The newer of two monitors of a directory goes first: the watch stays for
 * the older, and for a monitor made after. */
EFL_START_TEST(eio_test_monitor_first_survives_second_del)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Ecore_Event_Handler *handler;
   Monitor_Pair pair = { 0 };
   Eio_Monitor *first;
   Eio_Monitor *second;
   Eio_Monitor *third;

   filename = eina_stringshare_printf("%s/eio_test_monitor_first_survives_second_del", dirname);
   first = eio_monitor_add(dirname);
   ck_assert_ptr_ne(first, NULL);
   eio_test_dir_mtime_bump(dirname);
   second = eio_monitor_add(dirname);
   ck_assert_ptr_ne(second, NULL);
   ck_assert_ptr_ne(first, second);

   eio_monitor_del(second);
   eio_test_dir_mtime_bump(dirname);
   third = eio_monitor_add(dirname);
   ck_assert_ptr_ne(third, NULL);

   pair.expected = third;
   handler = ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _monitor_pair_created, &pair);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);
   ecore_timer_add(0.3, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   ck_assert_int_ge(pair.seen_expected, 1);

   ecore_event_handler_del(handler);
   eio_monitor_del(first);
   eio_monitor_del(third);
   eina_stringshare_del(filename);
   _common_shutdown(dirname);
}
EFL_END_TEST

/* Two monitors of one directory, both alive: the newer one hears too. */
EFL_START_TEST(eio_test_monitor_both_hear)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Ecore_Event_Handler *handler;
   Monitor_Pair pair = { 0 };
   Eio_Monitor *first;
   Eio_Monitor *second;

   filename = eina_stringshare_printf("%s/eio_test_monitor_both_hear", dirname);
   first = eio_monitor_add(dirname);
   ck_assert_ptr_ne(first, NULL);
   eio_test_dir_mtime_bump(dirname);
   second = eio_monitor_add(dirname);
   ck_assert_ptr_ne(second, NULL);
   ck_assert_ptr_ne(first, second);

   pair.expected = second;
   handler = ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _monitor_pair_created, &pair);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);
   ecore_timer_add(0.3, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   ck_assert_int_ge(pair.seen_expected, 1);

   ecore_event_handler_del(handler);
   eio_monitor_del(first);
   eio_monitor_del(second);
   eina_stringshare_del(filename);
   _common_shutdown(dirname);
}
EFL_END_TEST

/* A monitor still referenced when eio shuts down loses its backend with the
 * hash: deleting it later must not take it for a poll monitor. */
EFL_START_TEST(eio_test_monitor_del_after_shutdown)
{
   Eina_Tmpstr *dirname = _common_init();
   Eio_Monitor *monitor;

   monitor = eio_monitor_add(dirname);
   ck_assert_ptr_ne(monitor, NULL);

   ck_assert_int_eq(eio_shutdown(), 0);
   eio_monitor_del(monitor);
   ck_assert_int_eq(eio_init(), 1);

   _common_shutdown(dirname);
}
EFL_END_TEST

/* The same for the monitors chained behind the first one of a shared watch,
 * which the hash does not point to. */
EFL_START_TEST(eio_test_monitor_shared_del_after_shutdown)
{
   Eina_Tmpstr *dirname = _common_init();
   Eio_Monitor *first;
   Eio_Monitor *second;
   Eio_Monitor *third;

   first = eio_monitor_add(dirname);
   ck_assert_ptr_ne(first, NULL);
   eio_test_dir_mtime_bump(dirname);
   second = eio_monitor_add(dirname);
   ck_assert_ptr_ne(second, NULL);
   eio_test_dir_mtime_bump(dirname);
   third = eio_monitor_add(dirname);
   ck_assert_ptr_ne(third, NULL);

   ck_assert_int_eq(eio_shutdown(), 0);
   eio_monitor_del(third);
   eio_monitor_del(first);
   eio_monitor_del(second);
   ck_assert_int_eq(eio_init(), 1);

   _common_shutdown(dirname);
}
EFL_END_TEST

#ifndef _WIN32
/////// poll backend

/* An arbitrary whole second: the tests only use the nanoseconds past it */
#define POLL_TEST_SECOND 1000000000

static int poll_modified_count;

static Eina_Bool
_poll_file_modified_cb(void *data, int type EINA_UNUSED, void *event)
{
   Eio_Monitor_Event *ev = event;

   if (!strcmp(ev->filename, (const char *)data)) poll_modified_count++;
   return ECORE_CALLBACK_RENEW;
}

/* Runs the loop for the given time, then ends it as the other tests do */
static void
_poll_loop_run(double seconds)
{
   ecore_timer_add(seconds, _test_timeout_expected, NULL);
   ecore_main_loop_begin();
}

/* Replaces the file with a new one holding the content and the atime and
 * mtime sec.nsec. The scan sees the old file or the new one, never a
 * truncated one with the wrong times. */
static void
_poll_file_replace(const char *path, const char *content, time_t sec, long nsec)
{
   struct timespec times[2];
   Eina_Stringshare *tmp = eina_stringshare_printf("%s.new", path);
   FILE *fd = fopen(tmp, "wb");

   ck_assert_ptr_ne(fd, NULL);
   fprintf(fd, "%s", content);
   fclose(fd);

   times[0].tv_sec = sec;
   times[0].tv_nsec = nsec;
   times[1] = times[0];
   ck_assert_int_eq(utimensat(AT_FDCWD, tmp, times, 0), 0);
   ck_assert_int_eq(rename(tmp, path), 0);
   eina_stringshare_del(tmp);
}

/* The backend is chosen by the first monitor after eio_init(): the poll
 * tests set EIO_MONITOR_POLL in a process that already made monitors when
 * they do not fork. */
EFL_START_TEST(eio_test_monitor_poll_env_after_shutdown)
{
   Eina_Tmpstr *dirname = _common_init();
   Eio_Monitor *monitor;

   monitor = eio_monitor_add(dirname);
   fail_if(!monitor);
   eio_monitor_del(monitor);
   ck_assert_int_eq(eio_shutdown(), 0);

   setenv("EIO_MONITOR_POLL", "1", 1);
   ck_assert_int_eq(eio_init(), 1);
   monitor = eio_monitor_add(dirname);
   ck_assert(eio_monitor_fallback_check(monitor));
   eio_monitor_del(monitor);
   unsetenv("EIO_MONITOR_POLL");
   _common_shutdown(dirname);
}
EFL_END_TEST

/* Two changes in one second, told apart only by their nanoseconds: the
 * poll backend must report each one exactly once. */
EFL_START_TEST(eio_test_monitor_poll_subsecond_change)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eio_Monitor *monitor;
   Ecore_Event_Handler *handler;

   filename = eina_stringshare_printf("%s/eio_test_monitor_poll_subsecond_change", dirname);
   _poll_file_replace(filename, "aaaa", POLL_TEST_SECOND, 0);

   setenv("EIO_MONITOR_POLL", "1", 1);
   eio_monitoring_interval_set(0.1);
   monitor = eio_monitor_add(filename);
   ck_assert(eio_monitor_fallback_check(monitor));
   handler = ecore_event_handler_add(EIO_MONITOR_FILE_MODIFIED, _poll_file_modified_cb, (void *)filename);

   _poll_loop_run(0.3);
   ck_assert_int_eq(poll_modified_count, 0);

   _poll_file_replace(filename, "bbbb", POLL_TEST_SECOND, 500000000);
   _poll_loop_run(0.3);
   ck_assert_int_eq(poll_modified_count, 1);

   _poll_file_replace(filename, "cccc", POLL_TEST_SECOND, 700000000);
   _poll_loop_run(0.3);
   ck_assert_int_eq(poll_modified_count, 2);

   ecore_event_handler_del(handler);
   eio_monitor_del(monitor);
   /* the interval eio_suite.c sets for the run */
   eio_monitoring_interval_set(0.05);
   unsetenv("EIO_MONITOR_POLL");
   _common_shutdown(dirname);
}
EFL_END_TEST

/* What a poll monitor has context of, as its events tell it: the scan that
 * finds a change goes on with the next entries on its worker meanwhile. */
#define POLL_CONTEXT_KEPT 20000
#define POLL_CONTEXT_GONE 100
/* a scan of so many files takes seconds under valgrind */
#define POLL_CONTEXT_TIMEOUT_SEC 10

typedef struct
{
   Eio_Monitor *monitor;
   Eina_Tmpstr *dirname;
   int deleted;
   int created;
   int wrong;
} Poll_Context;

static Poll_Context poll_context;

static void
_poll_context_done_check(void)
{
   if ((poll_context.deleted < POLL_CONTEXT_GONE) || (poll_context.created < 1)) return;
   _cancel_timeout();
   ecore_main_loop_quit();
}

static Eina_Bool
_poll_context_deleted_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   Eio_Monitor_Event *ev = event;

   poll_context.deleted++;
   if (eio_monitor_has_context(poll_context.monitor, ev->filename))
     poll_context.wrong++;
   _poll_context_done_check();
   return ECORE_CALLBACK_RENEW;
}

/* No context, and so the event is still to come: it must have come. */
static Eina_Bool
_poll_context_created_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   Eio_Monitor_Event *ev = event;

   poll_context.created++;
   if (!eio_monitor_has_context(poll_context.monitor, ev->filename))
     poll_context.wrong++;
   _poll_context_done_check();
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool
_poll_context_change(void *data EINA_UNUSED)
{
   char path[PATH_MAX];
   int i;

   for (i = 0; i < POLL_CONTEXT_GONE; i++)
     {
        snprintf(path, sizeof(path), "%s/gone%d", poll_context.dirname, i);
        ck_assert_int_eq(unlink(path), 0);
     }
   snprintf(path, sizeof(path), "%s/new", poll_context.dirname);
   test_timeout_timer = ecore_timer_add(POLL_CONTEXT_TIMEOUT_SEC, _test_timeout_cb, NULL);
   _create_file(path);
   return ECORE_CALLBACK_CANCEL;
}

static void
_poll_context_fill(const char *prefix, int count)
{
   char path[PATH_MAX];
   int fd;
   int i;

   for (i = 0; i < count; i++)
     {
        snprintf(path, sizeof(path), "%s/%s%d", poll_context.dirname, prefix, i);
        fd = open(path, O_CREAT | O_WRONLY, 0600);
        ck_assert_int_ge(fd, 0);
        close(fd);
     }
}

EFL_START_TEST(eio_test_monitor_poll_has_context)
{
   Ecore_Event_Handler *deleted;
   Ecore_Event_Handler *created;
   Eina_Stringshare *path;

   memset(&poll_context, 0, sizeof(poll_context));
   poll_context.dirname = _common_init();
   _poll_context_fill("kept", POLL_CONTEXT_KEPT);
   _poll_context_fill("gone", POLL_CONTEXT_GONE);

   setenv("EIO_MONITOR_POLL", "1", 1);
   eio_monitoring_interval_set(0.01);
   poll_context.monitor = eio_monitor_add(poll_context.dirname);
   ck_assert(eio_monitor_fallback_check(poll_context.monitor));

   path = eina_stringshare_printf("%s/kept0", poll_context.dirname);
   ck_assert(eio_monitor_has_context(poll_context.monitor, path));
   eina_stringshare_del(path);
   path = eina_stringshare_printf("%s/new", poll_context.dirname);
   ck_assert(!eio_monitor_has_context(poll_context.monitor, path));
   eina_stringshare_del(path);

   deleted = ecore_event_handler_add(EIO_MONITOR_FILE_DELETED, _poll_context_deleted_cb, NULL);
   created = ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _poll_context_created_cb, NULL);
   ecore_timer_add(TEST_OPERATION_DELAY, _poll_context_change, NULL);
   ecore_main_loop_begin();

   ck_assert_int_eq(poll_context.deleted, POLL_CONTEXT_GONE);
   ck_assert_int_eq(poll_context.created, 1);
   ck_assert_int_eq(poll_context.wrong, 0);

   ecore_event_handler_del(deleted);
   ecore_event_handler_del(created);
   eio_monitor_del(poll_context.monitor);
   /* the interval eio_suite.c sets for the run */
   eio_monitoring_interval_set(0.05);
   unsetenv("EIO_MONITOR_POLL");
   _common_shutdown(poll_context.dirname);
}
EFL_END_TEST

static int _poll_flip_stop = 0;

/* Moves the directory away and back, as fast as it can. It yields, as
 * valgrind runs one thread at a time and seldom hands over to another one:
 * the loop would hardly run. */
static void *
_poll_dir_flip(void *data, Eina_Thread t EINA_UNUSED)
{
   const char **paths = data;

   while (!__atomic_load_n(&_poll_flip_stop, __ATOMIC_ACQUIRE))
     {
        if (!rename(paths[0], paths[1]))
          rename(paths[1], paths[0]);
        sched_yield();
     }
   return NULL;
}

static void
_poll_log_silent(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level EINA_UNUSED,
                 const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                 int line EINA_UNUSED, const char *fmt EINA_UNUSED,
                 void *data EINA_UNUSED, va_list args EINA_UNUSED)
{
}

/* Makes a poll monitor of dir while it is moved to away and back, until
 * the stat of eio_monitor_add() finds it: the first scan, right after, may
 * not. Nothing else can make a directory go in between. */
static Eio_Monitor *
_poll_monitor_add_flipping(const char *dir, const char *away)
{
   const char *paths[2] = { dir, away };
   Eio_Monitor *monitor;
   Eina_Thread flipper;

   __atomic_store_n(&_poll_flip_stop, 0, __ATOMIC_RELEASE);
   /* eio_monitor_add() logs the directory it finds missing */
   eina_log_print_cb_set(_poll_log_silent, NULL);
   ck_assert(eina_thread_create(&flipper, EINA_THREAD_NORMAL, -1, _poll_dir_flip, paths));
   do
     monitor = eio_monitor_add(dir);
   while (!monitor);
   __atomic_store_n(&_poll_flip_stop, 1, __ATOMIC_RELEASE);
   eina_thread_join(flipper);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(access(dir, F_OK), 0);
   return monitor;
}

/* The directory changes under the scans, which have a file to look at, and
 * the monitor goes while one runs: it is gone for the scan as well,
 * whatever that scan was writing about the directory meanwhile.
 *
 * The race is one write of a byte against another, so the test is
 * statistical: without the fix, its default 300 rounds caught it in 2 to 5
 * runs of 100, and 3000 rounds, asked for with EIO_TEST_POLL_DEL_ROUNDS, in
 * 6 of 10. ThreadSanitizer reports it on every run. */
EFL_START_TEST(eio_test_monitor_poll_del_while_scanning)
{
   Eina_Tmpstr *dirname = _common_init();
   const char *rounds_env = getenv("EIO_TEST_POLL_DEL_ROUNDS");
   char dir[PATH_MAX];
   char away[PATH_MAX];
   char kept[PATH_MAX + 8];
   int i, fd, rounds;

   snprintf(dir, sizeof(dir), "%s/flipped", dirname);
   snprintf(away, sizeof(away), "%s/away", dirname);
   snprintf(kept, sizeof(kept), "%s/kept", dir);
   ck_assert_int_eq(mkdir(dir, 0700), 0);
   fd = open(kept, O_CREAT | O_WRONLY, 0600);
   ck_assert_int_ge(fd, 0);
   close(fd);

   rounds = rounds_env ? atoi(rounds_env) : 300;
   setenv("EIO_MONITOR_POLL", "1", 1);
   eio_monitoring_interval_set(0.001);
   for (i = 0; i < rounds; i++)
     {
        Eio_Monitor *monitor = _poll_monitor_add_flipping(dir, away);

        _poll_loop_run(0.005);
        eio_monitor_del(monitor);
     }

   /* the interval eio_suite.c sets for the run */
   eio_monitoring_interval_set(0.05);
   unsetenv("EIO_MONITOR_POLL");
   _common_shutdown(dirname);
}
EFL_END_TEST

typedef struct
{
   Eio_Monitor *monitor;
   const char *path;
   double limit;
} Poll_Context_Wait;

static Eina_Bool
_poll_context_check(void *data)
{
   Poll_Context_Wait *wait = data;

   if ((!eio_monitor_has_context(wait->monitor, wait->path)) &&
       (ecore_time_get() < wait->limit))
     return ECORE_CALLBACK_RENEW;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Runs the loop until the monitor has the context of path, for 200 ms at
 * most, and tells whether it has it */
static Eina_Bool
_poll_context_wait(Eio_Monitor *monitor, const char *path)
{
   Poll_Context_Wait wait = { monitor, path, ecore_time_get() + 0.2 };

   ecore_timer_add(0.001, _poll_context_check, &wait);
   ecore_main_loop_begin();
   return eio_monitor_has_context(monitor, path);
}

/* A directory gone when the first scan of its poll monitor runs, back for
 * the next one: that one is where the context of its files comes from. */
EFL_START_TEST(eio_test_monitor_poll_context_late_directory)
{
   Eina_Tmpstr *dirname = _common_init();
   char dir[PATH_MAX];
   char away[PATH_MAX];
   char kept[PATH_MAX + 8];
   int tries, missed = 0;
   int fd;

   snprintf(dir, sizeof(dir), "%s/late", dirname);
   snprintf(away, sizeof(away), "%s/away", dirname);
   snprintf(kept, sizeof(kept), "%s/kept", dir);
   ck_assert_int_eq(mkdir(dir, 0700), 0);
   fd = open(kept, O_CREAT | O_WRONLY, 0600);
   ck_assert_int_ge(fd, 0);
   close(fd);

   setenv("EIO_MONITOR_POLL", "1", 1);
   eio_monitoring_interval_set(0.001);
   for (tries = 0; (tries < 500) && (!missed); tries++)
     {
        Eio_Monitor *monitor = _poll_monitor_add_flipping(dir, away);

        if (!_poll_context_wait(monitor, kept)) missed++;
        eio_monitor_del(monitor);
     }
   ck_assert_msg(!missed, "no context of %s after %d monitors", kept, tries);

   /* the interval eio_suite.c sets for the run */
   eio_monitoring_interval_set(0.05);
   unsetenv("EIO_MONITOR_POLL");
   _common_shutdown(dirname);
}
EFL_END_TEST

/////// fork

typedef struct
{
   const char *path;
   Eina_Bool created;
} Fork_Watch;

static Eina_Bool
_fork_file_created_cb(void *data, int type EINA_UNUSED, void *event)
{
   Fork_Watch *watch = data;
   Eio_Monitor_Event *ev = event;

   if (strcmp(ev->filename, watch->path)) return ECORE_CALLBACK_PASS_ON;
   watch->created = EINA_TRUE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_PASS_ON;
}

static Eina_Bool
_fork_wait_over(void *data)
{
   Ecore_Timer **over = data;

   *over = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Creates the file and runs the loop until its monitor tells, or a second */
static Eina_Bool
_fork_file_create_wait(Fork_Watch *watch, const char *path)
{
   Ecore_Event_Handler *handler;
   Ecore_Timer *over;

   watch->path = path;
   watch->created = EINA_FALSE;
   handler = ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _fork_file_created_cb, watch);
   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, (void *)path);
   over = ecore_timer_add(1.0, _fork_wait_over, &over);
   ecore_main_loop_begin();
   if (over) ecore_timer_del(over);
   ecore_event_handler_del(handler);
   return watch->created;
}

static int _fork_errors = 0;

static void
_fork_errors_count(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                   const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                   int line EINA_UNUSED, const char *fmt EINA_UNUSED,
                   void *data EINA_UNUSED, va_list args EINA_UNUSED)
{
   if (level <= EINA_LOG_LEVEL_ERR) _fork_errors++;
}

static void
_fork_child_exit(int result_fd, Eina_Bool ok)
{
   char result = ok ? 0 : 1;

   if (write(result_fd, &result, 1) != 1) _exit(1);
   _exit(0);
}

/* Waits for child: whether it exited and told it got through on result_fd.
 * The child does not tell it through its exit code, as under valgrind
 * --leak-check=full that code also counts the memory of the parent's
 * threads, which the child does not have. */
static Eina_Bool
_fork_child_ok(pid_t child, int result_fd)
{
   int status = -1;
   char result = 1;

   if (waitpid(child, &status, 0) != child) return EINA_FALSE;
   if (read(result_fd, &result, 1) != 1) return EINA_FALSE;
   return WIFEXITED(status) && (result == 0);
}

/* The child takes its watches to an inotify instance of its own: they work
 * there, and the parent keeps the ones of the instance they shared. */
EFL_START_TEST(eio_test_monitor_fork_reset_keeps_watches)
{
   Eina_Tmpstr *dirname = _common_init();
   char path[PATH_MAX];
   Fork_Watch watch;
   int result_pipe[2];
   pid_t child;

   /* A poll monitor starts a scan on an Ecore_Thread in eio_monitor_add(),
    * and the fork right after it may land while a worker takes that job off
    * Ecore_Thread's queue: the child gets the queue torn and crashes in its
    * next ecore_thread_run(). That is the fork safety of Ecore_Thread, not
    * of the monitor. */
   if (getenv("EIO_MONITOR_POLL"))
     {
        printf("skipping %s: a poll monitor scans on an Ecore_Thread, which a fork may tear\n",
               "eio_test_monitor_fork_reset_keeps_watches");
        _common_shutdown(dirname);
        return;
     }

   _cancel_timeout();
   eio_monitor_add(dirname);
   ck_assert_int_eq(pipe(result_pipe), 0);
   child = fork();
   if (child == 0)
     {
        ecore_fork_reset();
        snprintf(path, sizeof(path), "%s/child", dirname);
        _fork_child_exit(result_pipe[1], _fork_file_create_wait(&watch, path));
     }
   ck_assert_int_gt(child, 0);
   close(result_pipe[1]);
   ck_assert(_fork_child_ok(child, result_pipe[0]));
   close(result_pipe[0]);

   snprintf(path, sizeof(path), "%s/parent", dirname);
   ck_assert(_fork_file_create_wait(&watch, path));

   _common_shutdown(dirname);
}
EFL_END_TEST

/* The watch the two monitors of a directory share moves to the instance of
 * the child as a whole: both are reattached, not only the first. */
EFL_START_TEST(eio_test_monitor_fork_reset_keeps_shared_watch)
{
   Eina_Tmpstr *dirname = _common_init();
   Ecore_Event_Handler *handler;
   Monitor_Pair pair = { 0 };
   Eina_Stringshare *filename;
   Eio_Monitor *first;
   Eio_Monitor *second;
   int result_pipe[2];
   pid_t child;

   /* as in eio_test_monitor_fork_reset_keeps_watches */
   if (getenv("EIO_MONITOR_POLL"))
     {
        printf("skipping %s: a poll monitor scans on an Ecore_Thread, which a fork may tear\n",
               "eio_test_monitor_fork_reset_keeps_shared_watch");
        _common_shutdown(dirname);
        return;
     }

   _cancel_timeout();
   filename = eina_stringshare_printf("%s/child", dirname);
   first = eio_monitor_add(dirname);
   eio_test_dir_mtime_bump(dirname);
   second = eio_monitor_add(dirname);
   ck_assert_ptr_ne(first, second);

   ck_assert_int_eq(pipe(result_pipe), 0);
   child = fork();
   if (child == 0)
     {
        ecore_fork_reset();
        pair.expected = second;
        handler = ecore_event_handler_add(EIO_MONITOR_FILE_CREATED, _monitor_pair_created, &pair);
        ecore_timer_add(TEST_OPERATION_DELAY, _create_file, (void *)filename);
        ecore_timer_add(0.3, _test_timeout_expected, NULL);
        ecore_main_loop_begin();
        ecore_event_handler_del(handler);
        _fork_child_exit(result_pipe[1], pair.seen_expected);
     }
   ck_assert_int_gt(child, 0);
   close(result_pipe[1]);
   ck_assert(_fork_child_ok(child, result_pipe[0]));
   close(result_pipe[0]);

   eio_monitor_del(first);
   eio_monitor_del(second);
   eina_stringshare_del(filename);
   _common_shutdown(dirname);
}
EFL_END_TEST

#ifdef EIO_TEST_SCAN_HOLD
/* The worker of a scan is held inside it, between two stats, for the test
 * of a fork during a scan. No API tells where a worker is, and eio has no
 * test hook, so this file overrides eina_file_statat(), which libeio calls
 * in its scans: an ELF executable's definition comes before the one of a
 * shared libeina. The real one is found with dlsym(). */
static int (*_scan_hold_statat)(void *container, Eina_File_Direct_Info *info, Eina_Stat *st) = NULL;
static const char *_scan_hold_name = NULL;
static int _scan_hold_armed = 0;
static int _scan_hold_calls = 0;
static int _scan_held = 0;
static int _scan_released = 0;

int
eina_file_statat(void *container, Eina_File_Direct_Info *info, Eina_Stat *st)
{
   int (*statat)(void *container, Eina_File_Direct_Info *info, Eina_Stat *st);

   statat = __atomic_load_n(&_scan_hold_statat, __ATOMIC_ACQUIRE);
   if (!statat)
     {
        statat = (int (*)(void *, Eina_File_Direct_Info *, Eina_Stat *))
          dlsym(RTLD_NEXT, "eina_file_statat");
        if (!statat)
          {
             fprintf(stderr, "eina_file_statat: no libeina definition: %s\n", dlerror());
             abort();
          }
        __atomic_store_n(&_scan_hold_statat, statat, __ATOMIC_RELEASE);
     }
   if (__atomic_load_n(&_scan_hold_armed, __ATOMIC_ACQUIRE))
     {
        __atomic_add_fetch(&_scan_hold_calls, 1, __ATOMIC_ACQ_REL);
        if ((!eina_main_loop_is()) &&
            (!strcmp(info->path + info->name_start, _scan_hold_name)))
          {
             __atomic_store_n(&_scan_held, 1, __ATOMIC_RELEASE);
             while (!__atomic_load_n(&_scan_released, __ATOMIC_ACQUIRE))
               usleep(1000);
          }
     }
   return statat(container, info, st);
}

static void
_scan_hold_arm(const char *name)
{
   _scan_hold_name = name;
   __atomic_store_n(&_scan_hold_calls, 0, __ATOMIC_RELEASE);
   __atomic_store_n(&_scan_held, 0, __ATOMIC_RELEASE);
   __atomic_store_n(&_scan_released, 0, __ATOMIC_RELEASE);
   __atomic_store_n(&_scan_hold_armed, 1, __ATOMIC_RELEASE);
}

/* Lets a held worker go on: the number of stats seen while armed */
static int
_scan_hold_release(void)
{
   __atomic_store_n(&_scan_hold_armed, 0, __ATOMIC_RELEASE);
   __atomic_store_n(&_scan_released, 1, __ATOMIC_RELEASE);
   return __atomic_load_n(&_scan_hold_calls, __ATOMIC_ACQUIRE);
}

static Eina_Bool
_scan_held_check(void *data)
{
   Ecore_Timer **check = data;

   if (!__atomic_load_n(&_scan_held, __ATOMIC_ACQUIRE)) return ECORE_CALLBACK_RENEW;
   *check = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Runs the loop until a worker is held in a scan, or five seconds */
static Eina_Bool
_scan_held_wait(void)
{
   Ecore_Timer *check, *over;

   check = ecore_timer_add(0.001, _scan_held_check, &check);
   over = ecore_timer_add(5.0, _fork_wait_over, &over);
   ecore_main_loop_begin();
   if (over) ecore_timer_del(over);
   if (!check) return EINA_TRUE;
   ecore_timer_del(check);
   return EINA_FALSE;
}

/* A poll monitor forked while its scan runs: the worker of that scan is not
 * in the child, which polls all the same. The worker is held inside the
 * scan, between two stats, when the fork comes: a fork while an
 * Ecore_Thread worker takes a job leaves the child a torn job list, and
 * one while it ends a job leaves locks taken, which no monitor can help
 * (fork safety of Ecore_Thread). Nothing that can fail runs while a worker
 * is held, so that a failure does not leave it held. */
EFL_START_TEST(eio_test_monitor_poll_fork_during_scan)
{
   Eina_Tmpstr *dirname = _common_init();
   char path[PATH_MAX];
   Eio_Monitor *monitor;
   Fork_Watch watch;
   int result_pipe[2];
   pid_t child = -1;
   Eina_Bool held;
   int i, fd, calls;

   _cancel_timeout();
   for (i = 0; i < 10; i++)
     {
        snprintf(path, sizeof(path), "%s/file%02d", dirname, i);
        fd = open(path, O_CREAT | O_WRONLY, 0600);
        ck_assert_int_ge(fd, 0);
        close(fd);
     }
   ck_assert_int_eq(pipe(result_pipe), 0);
   setenv("EIO_MONITOR_POLL", "1", 1);
   _scan_hold_arm("file05");
   monitor = eio_monitor_add(dirname);
   held = _scan_held_wait();
   if (held) child = fork();
   if (child == 0)
     {
        __atomic_store_n(&_scan_hold_armed, 0, __ATOMIC_RELEASE);
        ecore_fork_reset();
        snprintf(path, sizeof(path), "%s/child", dirname);
        _fork_child_exit(result_pipe[1], _fork_file_create_wait(&watch, path));
     }
   calls = _scan_hold_release();
   close(result_pipe[1]);
   if ((!held) && (!calls))
     {
        printf("skipping %s: cannot override eina_file_statat on this build\n",
               "eio_test_monitor_poll_fork_during_scan");
        close(result_pipe[0]);
        eio_monitor_del(monitor);
        unsetenv("EIO_MONITOR_POLL");
        _common_shutdown(dirname);
        return;
     }
   ck_assert_msg(held, "%d stats in 5 s, none of file05 on a worker", calls);
   ck_assert_int_gt(child, 0);
   ck_assert(_fork_child_ok(child, result_pipe[0]));
   close(result_pipe[0]);

   snprintf(path, sizeof(path), "%s/parent", dirname);
   ck_assert(_fork_file_create_wait(&watch, path));

   eio_monitor_del(monitor);
   unsetenv("EIO_MONITOR_POLL");
   _common_shutdown(dirname);
}
EFL_END_TEST
#endif

/* eio starts again with no inotify instance to have, the descriptors being
 * all taken: a child that resets, then shuts down, has nothing of the
 * previous start to undo. */
EFL_START_TEST(eio_test_monitor_fork_reset_after_failed_init)
{
   struct rlimit saved, low;
   int result_pipe[2];
   int base;
   pid_t child;

   ecore_init();
   ck_assert_int_eq(eio_shutdown(), 0);

   /* the lowest free descriptor, and the limit right above it: no other
    * can be had */
   base = open("/dev/null", O_RDONLY);
   ck_assert_int_ge(base, 0);
   ck_assert_int_eq(getrlimit(RLIMIT_NOFILE, &saved), 0);
   low = saved;
   low.rlim_cur = base + 1;
   ck_assert_int_eq(setrlimit(RLIMIT_NOFILE, &low), 0);
   ck_assert_int_eq(eio_init(), 1);
   ck_assert_int_eq(setrlimit(RLIMIT_NOFILE, &saved), 0);
   close(base);

   ck_assert_int_eq(pipe(result_pipe), 0);
   child = fork();
   if (child == 0)
     {
        eina_log_print_cb_set(_fork_errors_count, NULL);
        ecore_fork_reset();
        eio_shutdown();
        _fork_child_exit(result_pipe[1], !_fork_errors);
     }
   ck_assert_int_gt(child, 0);
   close(result_pipe[1]);
   ck_assert(_fork_child_ok(child, result_pipe[0]));
   close(result_pipe[0]);

   ecore_shutdown();
}
EFL_END_TEST
#endif

void eio_test_monitor(TCase *tc)
{
   tcase_add_test(tc, eio_test_monitor_add_and_remove);
   tcase_add_test(tc, eio_test_monitor_add_remove_add);
   tcase_add_test(tc, eio_test_monitor_add_add_remove_remove);

   tcase_add_test(tc, eio_test_monitor_directory_file_created_notify);
   tcase_add_test(tc, eio_test_monitor_directory_multi_file_created_notify);
   tcase_add_test(tc, eio_test_monitor_directory_file_deleted_notify);
   tcase_add_test(tc, eio_test_monitor_directory_file_modified_notify);
#if !defined(__MACH__) && !defined(_WIN32)
   tcase_add_test(tc, eio_test_monitor_directory_file_closed_notify);
#endif
   tcase_add_test(tc, eio_test_monitor_directory_directory_created_notify);
   tcase_add_test(tc, eio_test_monitor_directory_directory_deleted_notify);
   tcase_add_test(tc, eio_test_monitor_directory_directory_modified_notify);
#ifndef __MACH__
   tcase_add_test(tc, eio_test_monitor_directory_directory_self_deleted_notify);
#endif

   tcase_add_test(tc, eio_test_monitor_file_file_modified_notify);
   tcase_add_test(tc, eio_test_monitor_file_file_attrib_modified_notify);
#if !defined(__MACH__) && !defined(_WIN32)
   tcase_add_test(tc, eio_test_monitor_file_file_closed_notify);
#endif
#ifndef __MACH__
   tcase_add_test(tc, eio_test_monitor_file_file_self_deleted_notify);
#endif

#ifdef _WIN32
   tcase_add_test(tc, eio_test_monitor_file_closed_never_sent);
#endif

   tcase_add_test(tc, eio_test_monitor_two_monitors_one_event);
   tcase_add_test(tc, eio_test_monitor_two_monitors_one_removed_one_event);
   tcase_add_test(tc, eio_test_monitor_two_monitors_one_removed_no_event);
   tcase_add_test(tc, eio_test_monitor_two_files_in_same_directory);
   tcase_add_test(tc, eio_test_monitor_two_files_in_same_directory_one_removed);
   tcase_add_test(tc, eio_test_monitor_second_survives_first_del);
   tcase_add_test(tc, eio_test_monitor_both_hear);
   tcase_add_test(tc, eio_test_monitor_first_survives_second_del);
   tcase_add_test(tc, eio_test_monitor_del_after_shutdown);
   tcase_add_test(tc, eio_test_monitor_shared_del_after_shutdown);
#ifndef _WIN32
   tcase_add_test(tc, eio_test_monitor_poll_env_after_shutdown);
   tcase_add_test(tc, eio_test_monitor_poll_subsecond_change);
   tcase_add_test(tc, eio_test_monitor_poll_has_context);
   tcase_add_test(tc, eio_test_monitor_poll_del_while_scanning);
   tcase_add_test(tc, eio_test_monitor_poll_context_late_directory);
   tcase_add_test(tc, eio_test_monitor_fork_reset_keeps_watches);
   tcase_add_test(tc, eio_test_monitor_fork_reset_after_failed_init);
   tcase_add_test(tc, eio_test_monitor_fork_reset_keeps_shared_watch);
# ifdef EIO_TEST_SCAN_HOLD
   tcase_add_test(tc, eio_test_monitor_poll_fork_during_scan);
# endif
#endif
}
