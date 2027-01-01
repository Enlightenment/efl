#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <fcntl.h>
#include <string.h>
#include <unistd.h>
#ifdef _WIN32
# include <winsock2.h>
#endif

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

#ifdef _WIN32
# define HANDLE_SCAN_MAX 0x10000

/* The pipes of a thread are sockets here. Nothing lists the sockets of a
 * process, but handles are small multiples of 4. */
static int
_open_descriptors_count(void)
{
   SOCKET s;
   int count = 0;

   for (s = 4; s < HANDLE_SCAN_MAX; s += 4)
     {
        int type, len = sizeof(type);

        if (!getsockopt(s, SOL_SOCKET, SO_TYPE, (char *)&type, &len)) count++;
     }
   return (count > 0) ? count : -1;
}
#else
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
#endif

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

static void
_err_count_log(const Eina_Log_Domain *d, Eina_Log_Level level,
               const char *file, const char *fnc, int line,
               const char *fmt, void *data, va_list args)
{
   int *errors = data;

   if (level <= EINA_LOG_LEVEL_ERR) (*errors)++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, NULL, args);
}

/* A thread closes its pipes when its object is invalidated, as it ends: a
 * copier that still holds it and closes it afterwards finds it closed, and
 * touches none of the fd handlers that went with the object. */
EFL_START_TEST(efl_app_test_thread_stdio_closed_on_invalidate)
{
   Fd_Churn churn = { 0, 0, EINA_FALSE, EINA_FALSE, EINA_FALSE };
   Eo *thread, *buffer, *copier;
   int errors = 0;

   thread = efl_add(EFL_THREAD_CLASS, efl_main_loop_get(),
                    efl_core_command_line_command_string_set(efl_added, "reader"),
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
   efl_loop_begin(efl_main_loop_get());
   ck_assert(churn.exited);
   ck_assert(efl_invalidated_get(thread));
   ck_assert(efl_io_closer_closed_get(thread));

   eina_log_print_cb_set(_err_count_log, &errors);
   efl_del(copier);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   efl_del(buffer);
   ck_assert_int_eq(errors, 0);
}
EFL_END_TEST

#define END_BEFORE_EXIT_CODE 7

typedef struct
{
   Eo *thread;
   Eina_Semaphore output_read;
   Eina_Error read_error;
   Eina_Bool exit_seen;
} End_Before_Exit;

/* The thread stops here, once its exit is sent and before its object is
 * gone, until the parent has read its output: what only goes with the
 * object is still open when the parent reads. */
static void
_end_before_exit_thread_del(void *data, const Efl_Event *ev EINA_UNUSED)
{
   End_Before_Exit *ebe = data;

   eina_semaphore_lock(&ebe->output_read);
}

static void
_end_before_exit_thread_main(void *data, const Efl_Event *ev)
{
   efl_event_callback_add(ev->object, EFL_EVENT_DEL, _end_before_exit_thread_del, data);
   efl_loop_quit(ev->object, eina_value_int_init(END_BEFORE_EXIT_CODE));
}

static void
_end_before_exit_poll(void *data, const Efl_Event *ev)
{
   End_Before_Exit *ebe = data;
   Eina_Rw_Slice slice;
   char buf[8];

   if (efl_task_exit_code_get(ebe->thread) != END_BEFORE_EXIT_CODE) return;
   ebe->exit_seen = EINA_TRUE;
   do
     {
        slice.mem = buf;
        slice.len = sizeof(buf);
        ebe->read_error = efl_io_reader_read(ebe->thread, &slice);
     }
   while (ebe->read_error == 0);
   eina_semaphore_release(&ebe->output_read, 1);
   efl_del(ev->object);
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

/* As for a process, the output of a thread has ended by the time its exit
 * is known: reading it to its end then reaches the end, not EAGAIN. That end
 * deletes the thread, which joins it: the reference held here delays the
 * join until the read has let the thread go. */
EFL_START_TEST(efl_app_test_thread_stdio_end_before_exit)
{
   End_Before_Exit ebe = { 0 };

   fail_if(!eina_semaphore_new(&ebe.output_read, 0));
   ebe.thread = efl_add(EFL_THREAD_CLASS, efl_main_loop_get(),
                        efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDOUT |
                                                      EFL_TASK_FLAGS_USE_STDIN),
                        efl_event_callback_add(efl_added, EFL_LOOP_EVENT_ARGUMENTS,
                                               _end_before_exit_thread_main, &ebe));
   fail_if(!ebe.thread);
   efl_ref(ebe.thread);
   fail_if(!efl_task_run(ebe.thread));
   efl_add(EFL_LOOP_TIMER_CLASS, efl_main_loop_get(),
           efl_loop_timer_interval_set(efl_added, 0.001),
           efl_event_callback_add(efl_added, EFL_LOOP_TIMER_EVENT_TIMER_TICK,
                                  _end_before_exit_poll, &ebe));
   efl_loop_begin(efl_main_loop_get());
   if (!efl_invalidated_get(ebe.thread)) efl_del(ebe.thread);
   efl_unref(ebe.thread);
   eina_semaphore_free(&ebe.output_read);

   ck_assert(ebe.exit_seen);
   ck_assert_int_eq(ebe.read_error, EPIPE);
}
EFL_END_TEST

void
efl_app_test_efl_thread_stdio(TCase *tc)
{
   tcase_add_test(tc, efl_app_test_thread_stdio_end_fd_reuse);
   tcase_add_test(tc, efl_app_test_thread_stdio_none_no_leak);
   tcase_add_test(tc, efl_app_test_thread_stdio_end_before_exit);
   tcase_add_test(tc, efl_app_test_thread_stdio_closed_on_invalidate);
}
