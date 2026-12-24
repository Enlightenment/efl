#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <fcntl.h>
#include <string.h>
#include <unistd.h>

#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include "efl_thread.eo.h"
#include "efl_app_suite.h"
#include "../efl_check.h"

#define FD_CHURN_THREADS 200

typedef struct
{
   int failed_removals;
   int churned;
   Eina_Bool stop;
   Eina_Bool exited;
   Eina_Bool copied;
} Fd_Churn;

/* The loop warns or errs when it cannot take an fd out of its epoll set. */
static void
_fd_churn_log(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
              const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
              int line EINA_UNUSED, const char *fmt, void *data,
              va_list args EINA_UNUSED)
{
   Fd_Churn *churn = data;

   if ((level <= EINA_LOG_LEVEL_WARN) &&
       (strstr(fmt, "Failed to delete epoll fd") || strstr(fmt, "can't remove from epoll")))
     __atomic_add_fetch(&churn->failed_removals, 1, __ATOMIC_RELAXED);
}

static void *
_fd_churn_main(void *data, Eina_Thread t EINA_UNUSED)
{
   Fd_Churn *churn = data;

   while (!__atomic_load_n(&churn->stop, __ATOMIC_RELAXED))
     {
        int fd = open("/dev/null", O_RDONLY);

        if (fd >= 0) close(fd);
        __atomic_add_fetch(&churn->churned, 1, __ATOMIC_RELAXED);
     }
   return NULL;
}

/* "reader" ends at once and leaves its output to be read to its end;
 * "closer" stays for the parent to close it first. */
static void
_fd_churn_thread_main(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Slice slice = EINA_SLICE_STR("a\n");
   const char *command = efl_core_command_line_command_get(ev->object);

   if (strcmp(command, "reader")) return;
   fail_if(efl_io_writer_write(ev->object, &slice, NULL) != 0);
   efl_loop_quit(ev->object, eina_value_int_init(0));
}

static void
_fd_churn_quit_when_done(Fd_Churn *churn)
{
   if (churn->exited && churn->copied)
     efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

static void
_fd_churn_exited(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Fd_Churn *churn = data;

   churn->exited = EINA_TRUE;
   _fd_churn_quit_when_done(churn);
}

static void
_fd_churn_copied(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Fd_Churn *churn = data;

   churn->copied = EINA_TRUE;
   _fd_churn_quit_when_done(churn);
}

/* The parent side of a thread's pipes is cleared when its output ends and
 * when the thread is closed: the fd handler must leave the epoll set before
 * the number is free, or a thread opening files in the meantime gets it and
 * the removal hits that file. */
EFL_START_TEST(efl_app_test_thread_stdio_end_fd_reuse)
{
   Fd_Churn churn = { 0, 0, EINA_FALSE, EINA_FALSE, EINA_FALSE };
   static const char *commands[] = { "reader", "closer" };
   Eina_Thread churner;
   const char *command;
   int i;

   eina_log_print_cb_set(_fd_churn_log, &churn);
   fail_if(!eina_thread_create(&churner, EINA_THREAD_NORMAL, -1, _fd_churn_main, &churn));
   for (i = 0; i < FD_CHURN_THREADS; i++)
     {
        Eo *thread, *buffer, *copier;

        churn.exited = EINA_FALSE;
        churn.copied = EINA_FALSE;
        command = commands[i % 2];
        thread = efl_add(EFL_THREAD_CLASS, efl_main_loop_get(),
                         efl_core_command_line_command_string_set(efl_added, command),
                         efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDOUT |
                                                       EFL_TASK_FLAGS_USE_STDIN),
                         efl_event_callback_add(efl_added, EFL_LOOP_EVENT_ARGUMENTS,
                                                _fd_churn_thread_main, NULL),
                         efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                                _fd_churn_exited, &churn));
        fail_if(!thread);
        buffer = efl_add(EFL_IO_BUFFER_CLASS, efl_main_loop_get());
        fail_if(!buffer);
        copier = efl_add(EFL_IO_COPIER_CLASS, efl_main_loop_get(),
                         efl_io_copier_source_set(efl_added, thread),
                         efl_io_copier_destination_set(efl_added, buffer),
                         efl_event_callback_add(efl_added, EFL_IO_COPIER_EVENT_DONE,
                                                _fd_churn_copied, &churn));
        fail_if(!copier);
        fail_if(!efl_task_run(thread));
        if (!strcmp(command, "closer")) efl_io_closer_close(thread);
        if (strcmp(command, "reader")) efl_task_end(thread);
        efl_loop_begin(efl_main_loop_get());
        ck_assert(churn.exited);
        efl_del(copier);
        efl_del(buffer);
     }
   __atomic_store_n(&churn.stop, EINA_TRUE, __ATOMIC_RELAXED);
   eina_thread_join(churner);
   eina_log_print_cb_set(NULL, NULL);

   ck_assert_int_gt(churn.churned, 0);
   ck_assert_int_eq(churn.failed_removals, 0);
}
EFL_END_TEST

static void
_quit_at_once_main(void *data EINA_UNUSED, const Efl_Event *ev)
{
   efl_loop_quit(ev->object, eina_value_int_init(0));
}

static int
_open_descriptors_count(void)
{
   Eina_Iterator *it = eina_file_ls("/proc/self/fd");
   const char *path;
   int count = 0;

   if (!it) return -1;
   EINA_ITERATOR_FOREACH(it, path)
     {
        count++;
        eina_stringshare_del(path);
     }
   eina_iterator_free(it);
   return count;
}

static void
_no_stdio_run(void)
{
   Fd_Churn churn = { 0, 0, EINA_FALSE, EINA_FALSE, EINA_TRUE };
   Eo *thread;

   thread = efl_add(EFL_THREAD_CLASS, efl_main_loop_get(),
                    efl_event_callback_add(efl_added, EFL_LOOP_EVENT_ARGUMENTS,
                                           _quit_at_once_main, NULL),
                    efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                           _fd_churn_exited, &churn));
   fail_if(!thread);
   fail_if(!efl_task_run(thread));
   efl_loop_begin(efl_main_loop_get());
   ck_assert(churn.exited);
}

/* The thread side of a thread without stdio has no stdio fd open when it
 * goes away: it still closes its control pipe. */
EFL_START_TEST(efl_app_test_thread_stdio_none_no_leak)
{
   int before;
   int i;

   /* one round first: the loop makes what it keeps open the first time */
   _no_stdio_run();
   before = _open_descriptors_count();
   fail_if(before < 0);
   for (i = 0; i < 5; i++)
     _no_stdio_run();
   ck_assert_int_eq(_open_descriptors_count(), before);
}
EFL_END_TEST

void
efl_app_test_efl_thread_stdio(TCase *tc)
{
   tcase_add_test(tc, efl_app_test_thread_stdio_end_fd_reuse);
   tcase_add_test(tc, efl_app_test_thread_stdio_none_no_leak);
}
