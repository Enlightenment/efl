#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#define EIO_SENTRY_BETA

#include <stdio.h>
#include <unistd.h>
#include <string.h>

#include <Ecore.h>
#include <Ecore_File.h>
#include <Eio.h>

/* Not installed: Eio.Sentry is built for eio, and only code inside the tree
 * can include it. */
#include "eio_sentry.eo.h"

#include "eio_suite.h"
#include "eio_test_common.h"

/////////////////timeout function

#define TEST_TIMEOUT_SEC 1
#define TEST_OPERATION_DELAY 0.05

static Ecore_Timer *test_timeout_timer;
static Eina_Bool test_timeout_wanted;

static Eina_Bool _test_timeout_cb(void *data EINA_UNUSED)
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

static Eina_Bool _test_timeout_expected(void *data EINA_UNUSED)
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

static Eina_Bool _delete_directory(void *data)
{
   const char *dirname = (const char*)data;
   if (ecore_file_is_dir(dirname))
     {
        ecore_file_recursive_rm(dirname);
     }
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool _create_directory(void *data)
{
   const char *dirname = (const char*)data;
   ecore_file_mkpath(dirname);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}


static Eina_Bool _create_file(void *data)
{
   FILE *fd = fopen((const char*)data, "wb+");
   ck_assert_ptr_ne(fd, NULL);
   fprintf(fd, "test test");
   fclose(fd);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool _delete_file(void *data)
{
   Eina_Bool file_removed = ecore_file_remove((const char*)data);
   ck_assert(file_removed);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool _modify_file(void *data)
{
   FILE *fd = fopen((const char*)data, "ab");
   ck_assert_ptr_ne(fd, NULL);
   fprintf(fd, "appened");
   fclose(fd);
   _test_timeout_restart();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool _modify_attrib_file(void *data)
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

static void _check_event_path(void *data, const Efl_Event *event)
{
   Eio_Sentry_Event *event_info = event->info;
   /* ignore directory creation events */
   if (ecore_file_is_dir(event_info->trigger)) return;
   ck_assert_str_eq((const char*)data, event_info->trigger);
}

static Eina_Tmpstr *_common_init()
{
   Eina_Tmpstr *dirname;
   ecore_file_init();

   //test timeout, started by the first change
   test_timeout_wanted = EINA_TRUE;

   eina_file_mkdtemp("checkFileCreationXXXXXX", &dirname);
   return dirname;
}

static void _common_shutdown(Eina_Tmpstr *dirname)
{
   _delete_directory((void*)dirname);
   ecore_file_shutdown();
   eina_tmpstr_del(dirname);
   _cancel_timeout();
}

/////// tests monitoring a directory

EFL_START_TEST(eio_test_sentry_add_and_remove)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_add_and_remove", dirname);
   _create_directory((void*)filename);

   //monitor directory
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);
   fail_if(!eio_sentry_add(sentry, filename));

   eio_sentry_remove(sentry, filename);

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_add_remove_add)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo* sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_add_remove_add", dirname);
   _create_directory((void*)filename);

   //monitor directory
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);
   fail_if(!eio_sentry_add(sentry, filename));
   eio_sentry_remove(sentry, filename);

   fail_if(!eio_sentry_add(sentry, filename));
   eio_sentry_remove(sentry, filename);

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_add_add_remove_remove)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename1;
   Eina_Stringshare *filename2;
   Eo *sentry;

   filename1 = eina_stringshare_printf("%s/eio_test_sentry_add_add_remove_remove", dirname);
   filename2 = eina_stringshare_printf("%s/eio_test_sentry_add_add_remove_remove", dirname);
   _create_directory((void*)filename1);
   _create_directory((void*)filename2);

   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, filename1));
   fail_if(!eio_sentry_add(sentry, filename2));

   eio_sentry_remove(sentry, filename1);
   eio_sentry_remove(sentry, filename2);

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

static void _target_notified_cb(void *data, const Efl_Event *event)
{
   _check_event_path(data, event);
   _cancel_timeout();
   ecore_main_loop_quit();
}


EFL_START_TEST(eio_test_sentry_directory_file_created_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo* sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_directory_file_created_notify", dirname);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_CREATED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

static void
_sentry_event_count(void *data, const Efl_Event *event EINA_UNUSED)
{
   unsigned int *heard = data;

   (*heard)++;
}

/* The monitors of the main loop all report through the same ecore events: a
 * sentry hears those of its own paths only. */
EFL_START_TEST(eio_test_sentry_two_sentries_own_events)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Tmpstr *other_dirname;
   Eina_Stringshare *filename;
   unsigned int heard_other = 0;
   Eo *sentry;
   Eo *other;

   fail_if(!eina_file_mkdtemp("checkFileCreationXXXXXX", &other_dirname));
   filename = eina_stringshare_printf("%s/eio_test_sentry_two_sentries_own_events", dirname);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);
   other = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   fail_if(!eio_sentry_add(sentry, dirname));
   fail_if(!eio_sentry_add(other, other_dirname));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_CREATED, (Efl_Event_Cb)_target_notified_cb, filename);
   efl_event_callback_add(other, EIO_SENTRY_EVENT_FILE_CREATED, _sentry_event_count, &heard_other);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);

   ecore_main_loop_begin();

   ck_assert_int_eq(heard_other, 0);
   efl_unref(other);
   efl_unref(sentry);

   _delete_directory((void *)other_dirname);
   eina_tmpstr_del(other_dirname);
   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_directory_file_deleted_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_directory_file_deleted_notify", dirname);
   _create_file((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_DELETED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _delete_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_directory_file_modified_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_directory_file_modified_notify", dirname);
   _create_file((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_MODIFIED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   //cleanup
   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_directory_file_closed_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_directory_file_closed_notify", dirname);
   _create_file((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   if (eio_sentry_fallback_check(sentry, dirname))
     printf("skipping %s: using fallback monitoring\n", "eio_test_sentry_directory_file_closed_notify");
   else
     {
        efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_CLOSED, (Efl_Event_Cb)_target_notified_cb, filename);
        ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

        ecore_main_loop_begin();
     }

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_directory_directory_created_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_directory_directory_created_notify", dirname);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_DIRECTORY_CREATED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_directory, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_directory_directory_deleted_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_directory_directory_deleted_notify", dirname);
   _create_directory((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_DIRECTORY_DELETED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _delete_directory, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_directory_directory_modified_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_directory_directory_modified_notify", dirname);
   _create_directory((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_DIRECTORY_MODIFIED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_attrib_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_directory_directory_self_deleted_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eo *sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_SELF_DELETED, (Efl_Event_Cb)_target_notified_cb, dirname);

   ecore_timer_add(TEST_OPERATION_DELAY, _delete_directory, dirname);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

// //////// test monitoring a single file

EFL_START_TEST(eio_test_sentry_file_file_modified_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/filecreated", dirname);
   _create_file((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor file
   fail_if(!eio_sentry_add(sentry, filename));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_MODIFIED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   //cleanup
   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_file_file_attrib_modified_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_file_file_attrib_modified_notify", dirname);
   _create_file((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor file
   fail_if(!eio_sentry_add(sentry, filename));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_MODIFIED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_attrib_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST


EFL_START_TEST(eio_test_sentry_file_file_closed_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo* sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_file_file_closed_notify", dirname);
   _create_file((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor file
   fail_if(!eio_sentry_add(sentry, dirname));
   if (eio_sentry_fallback_check(sentry, dirname))
     printf("skipping %s: using fallback monitoring\n", "eio_test_sentry_file_file_closed_notify");
   else
     {
        efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_CLOSED, (Efl_Event_Cb)_target_notified_cb, filename);
        ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

        ecore_main_loop_begin();
     }

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_file_file_self_deleted_notify)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eo* sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_file_file_self_deleted_notify", dirname);
   _create_file((void*)filename);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor file
   fail_if(!eio_sentry_add(sentry, filename));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_SELF_DELETED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _delete_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_two_monitors_one_event)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Tmpstr *dirname2;
   Eo *sentry;

   Eina_Stringshare *filename;

   eina_file_mkdtemp("checkFileCreationXXXXXX", &dirname2);
   filename = eina_stringshare_printf("%s/eio_test_sentry_two_monitors_one_event", dirname);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   fail_if(!eio_sentry_add(sentry, dirname2));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_CREATED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _delete_directory((void*)dirname2);
   _common_shutdown(dirname);
}
EFL_END_TEST


EFL_START_TEST(eio_test_sentry_two_monitors_one_removed_one_event)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Tmpstr *dirname2;
   Eo *sentry;

   Eina_Stringshare *filename;

   eina_file_mkdtemp("checkFileCreationXXXXXX", &dirname2);
   filename = eina_stringshare_printf("%s/eio_test_sentry_two_monitors_one_removed", dirname);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname2));
   fail_if(!eio_sentry_add(sentry, dirname));
   eio_sentry_remove(sentry, dirname2);
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_CREATED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _delete_directory((void*)dirname2);
   _common_shutdown(dirname);
}
EFL_END_TEST

static void _unexpected_event_cb(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   ck_abort_msg("unexpected event");
}

EFL_START_TEST(eio_test_sentry_two_monitors_one_removed_no_event)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Tmpstr *dirname2;
   Eo *sentry;

   Eina_Stringshare *filename;

   eina_file_mkdtemp("checkFileCreationXXXXXX", &dirname2);
   filename = eina_stringshare_printf("%s/eio_test_sentry_two_monitors_one_removed", dirname);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor directory
   fail_if(!eio_sentry_add(sentry, dirname));
   fail_if(!eio_sentry_add(sentry, dirname2));
   eio_sentry_remove(sentry, dirname);
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_CREATED, (Efl_Event_Cb)_unexpected_event_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, filename);
   ecore_timer_add(0.2, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   efl_unref(sentry);

   _delete_directory((void*)dirname2);
   _common_shutdown(dirname);
}
EFL_END_TEST

EFL_START_TEST(eio_test_sentry_two_files_in_same_directory)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eina_Stringshare *filename2;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_two_files_in_same_directory_1", dirname);
   filename2 = eina_stringshare_printf("%s/eio_test_sentry_two_files_in_same_directory_2", dirname);
   _create_file((void*)filename);
   _create_file((void*)filename2);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor file
   fail_if(!eio_sentry_add(sentry,filename));
   fail_if(!eio_sentry_add(sentry,filename2));
   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_MODIFIED, (Efl_Event_Cb)_target_notified_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);

   ecore_main_loop_begin();

   efl_unref(sentry);

   //cleanup
   _common_shutdown(dirname);
}
EFL_END_TEST


EFL_START_TEST(eio_test_sentry_two_files_in_same_directory_one_removed)
{
   Eina_Tmpstr *dirname = _common_init();
   Eina_Stringshare *filename;
   Eina_Stringshare *filename2;
   Eo *sentry;

   filename = eina_stringshare_printf("%s/eio_test_sentry_two_files_in_same_directory_one_removed_1", dirname);
   filename2 = eina_stringshare_printf("%s/eio_test_sentry_two_files_in_same_directory_one_removed_2", dirname);
   _create_file((void*)filename);
   _create_file((void*)filename2);
   sentry = efl_add_ref(EIO_SENTRY_CLASS, NULL);

   //monitor file
   fail_if(!eio_sentry_add(sentry,filename));
   fail_if(!eio_sentry_add(sentry,filename2));
   eio_sentry_remove(sentry, filename);

   efl_event_callback_add(sentry, EIO_SENTRY_EVENT_FILE_MODIFIED, (Efl_Event_Cb)_unexpected_event_cb, filename);

   ecore_timer_add(TEST_OPERATION_DELAY, _modify_file, filename);
   ecore_timer_add(0.2, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   efl_unref(sentry);

   //cleanup
   _common_shutdown(dirname);
}
EFL_END_TEST

/////// a sentry replaced while events of its monitor are queued

typedef struct
{
   Eina_Tmpstr *dirname;
   Eo *sentry;
   int created;
   Eina_Bool replaced;
} Sentry_Reset_Run;

static void
_sentry_reset_created(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Sentry_Reset_Run *run = data;

   if (run->replaced) run->created++;
}

static Eina_Bool
_sentry_reset_first_created(void *data, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   Sentry_Reset_Run *run = data;

   /* The other events of the batch are still queued and hold the old
    * monitor. */
   if (run->replaced) return ECORE_CALLBACK_PASS_ON;

   eio_test_dir_mtime_bump(run->dirname);
   efl_del(run->sentry);
   run->sentry = efl_add(EIO_SENTRY_CLASS, efl_main_loop_get());
   efl_event_callback_add(run->sentry, EIO_SENTRY_EVENT_FILE_CREATED,
                          _sentry_reset_created, run);
   fail_if(!eio_sentry_add(run->sentry, run->dirname));
   run->replaced = EINA_TRUE;
   return ECORE_CALLBACK_PASS_ON;
}

/* efreetd resets its watch from a monitor event: the new sentry hears what
 * follows, whatever the old monitor still has queued. */
EFL_START_TEST(eio_test_sentry_reset_with_queued_events)
{
   Eina_Tmpstr *dirname = _common_init();
   Sentry_Reset_Run run = { 0 };
   Ecore_Event_Handler *handler;
   Eina_Stringshare *first;
   Eina_Stringshare *second;

   first = eina_stringshare_printf("%s/first", dirname);
   second = eina_stringshare_printf("%s/second", dirname);
   run.dirname = dirname;
   run.sentry = efl_add(EIO_SENTRY_CLASS, efl_main_loop_get());
   efl_event_callback_add(run.sentry, EIO_SENTRY_EVENT_FILE_CREATED,
                          _sentry_reset_created, &run);
   fail_if(!eio_sentry_add(run.sentry, dirname));
   handler = ecore_event_handler_add(EIO_MONITOR_FILE_CREATED,
                                     _sentry_reset_first_created, &run);

   ecore_timer_add(TEST_OPERATION_DELAY, _create_file, first);
   ecore_timer_add(0.3, _create_file, second);
   ecore_timer_add(0.8, _test_timeout_expected, NULL);

   ecore_main_loop_begin();

   ck_assert_int_ge(run.created, 1);

   ecore_event_handler_del(handler);
   efl_del(run.sentry);
   eina_stringshare_del(first);
   eina_stringshare_del(second);
   _common_shutdown(dirname);
}
EFL_END_TEST


void eio_test_sentry(TCase *tc)
{
   tcase_add_test(tc, eio_test_sentry_add_and_remove);
   tcase_add_test(tc, eio_test_sentry_add_remove_add);
   tcase_add_test(tc, eio_test_sentry_add_add_remove_remove);

   tcase_add_test(tc, eio_test_sentry_directory_file_created_notify);
   tcase_add_test(tc, eio_test_sentry_two_sentries_own_events);
   tcase_add_test(tc, eio_test_sentry_directory_file_deleted_notify);
   tcase_add_test(tc, eio_test_sentry_directory_file_modified_notify);
#if !defined(__MACH__) && !defined(_WIN32)
   tcase_add_test(tc, eio_test_sentry_directory_file_closed_notify);
#endif
   tcase_add_test(tc, eio_test_sentry_directory_directory_created_notify);
   tcase_add_test(tc, eio_test_sentry_directory_directory_deleted_notify);
   tcase_add_test(tc, eio_test_sentry_directory_directory_modified_notify);
#ifndef __MACH__
   tcase_add_test(tc, eio_test_sentry_directory_directory_self_deleted_notify);
#endif

   tcase_add_test(tc, eio_test_sentry_file_file_modified_notify);
   tcase_add_test(tc, eio_test_sentry_file_file_attrib_modified_notify);
#if !defined(__MACH__) && !defined(_WIN32)
   tcase_add_test(tc, eio_test_sentry_file_file_closed_notify);
#endif
#ifndef __MACH__
   tcase_add_test(tc, eio_test_sentry_file_file_self_deleted_notify);
#endif

   tcase_add_test(tc, eio_test_sentry_two_monitors_one_event);
   tcase_add_test(tc, eio_test_sentry_two_monitors_one_removed_one_event);
   tcase_add_test(tc, eio_test_sentry_two_monitors_one_removed_no_event);
   tcase_add_test(tc, eio_test_sentry_two_files_in_same_directory);
   tcase_add_test(tc, eio_test_sentry_two_files_in_same_directory_one_removed);
   tcase_add_test(tc, eio_test_sentry_reset_with_queued_events);
}
