#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <string.h>
#include <unistd.h>
#ifndef _WIN32
# include <sys/resource.h>
# include <sys/wait.h>
# include <fcntl.h>
# include <signal.h>
#endif
#ifdef __linux__
# include <sys/syscall.h>
#endif

#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include "efl_thread.eo.h"
#include "efl_appthread.eo.h"
#include "ecore_internal.h"
#include "efl_app_suite.h"
#include "../efl_check.h"

/* What the thread records is read by the test after the exit event: the
 * thread wrote it before it quit, and the exit event comes through a pipe
 * written after that, so no further synchronization is needed. */
typedef struct
{
   const char *lines[4];
   int line_count;
   int exit_code;
   int ticks;
   char data[16];
   Eina_Bool args_match;
   Eina_Bool off_main_loop;
   Eina_Bool exited;
   Eina_Bool copied;
} Thread_Run;

static void
_thread_exited(void *data, const Efl_Event *ev)
{
   Thread_Run *run = data;

   run->exit_code = efl_task_exit_code_get(ev->object);
   run->exited = EINA_TRUE;
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

static Eo *
_thread_start(Thread_Run *run, const char *command, Efl_Event_Cb thread_main)
{
   Eo *thread;

   thread = efl_add(EFL_THREAD_CLASS, efl_main_loop_get(),
                    efl_core_command_line_command_string_set(efl_added, command),
                    efl_event_callback_add(efl_added, EFL_LOOP_EVENT_ARGUMENTS,
                                           thread_main, run),
                    efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                           _thread_exited, run));
   fail_if(!thread);
   return thread;
}

static void
_args_exit_main(void *data, const Efl_Event *ev)
{
   Thread_Run *run = data;
   Efl_Loop_Arguments *arge = ev->info;

   run->args_match = (arge->argv) && (eina_array_count(arge->argv) == 2) &&
     eina_streq(eina_array_data_get(arge->argv, 0), "builder") &&
     eina_streq(eina_array_data_get(arge->argv, 1), "-x");
   run->off_main_loop = !eina_main_loop_is();
   efl_loop_quit(ev->object, eina_value_int_init(7));
}

EFL_START_TEST(efl_app_test_thread_args_exit)
{
   Thread_Run run = { 0 };
   Eina_Bool logged_error = EINA_FALSE;
   Eo *thread;

   /* the helper of efl_check.h flags the first error logged */
   eina_log_print_cb_set(_efl_test_expect_error, &logged_error);
   thread = _thread_start(&run, "builder -x", _args_exit_main);
   fail_if(!efl_task_run(thread));
   efl_loop_begin(efl_main_loop_get());
   eina_log_print_cb_set(NULL, NULL);

   ck_assert(!logged_error);
   ck_assert(run.exited);
   ck_assert(run.args_match);
   ck_assert(run.off_main_loop);
   ck_assert_int_eq(run.exit_code, 7);
}
EFL_END_TEST

static void
_output_lines_main(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Slice slice = EINA_SLICE_STR("a\nb\n");

   fail_if(efl_io_writer_write(ev->object, &slice, NULL) != 0);
   ck_assert_int_eq(slice.len, 4);
   efl_loop_quit(ev->object, eina_value_int_init(0));
}

/* The exit event comes when the thread's output was read to its end, which is
 * not when the copier has dispatched what it read: the test waits for both. */
static void
_output_quit_when_done(Thread_Run *run)
{
   if (run->exited && run->copied)
     efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

static void
_output_exited(void *data, const Efl_Event *ev)
{
   Thread_Run *run = data;

   run->exit_code = efl_task_exit_code_get(ev->object);
   run->exited = EINA_TRUE;
   _output_quit_when_done(run);
}

static void
_output_done(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Thread_Run *run = data;

   run->copied = EINA_TRUE;
   _output_quit_when_done(run);
}

static void
_output_line(void *data, const Efl_Event *ev)
{
   Thread_Run *run = data;
   Eina_Slice *line = ev->info;

   ck_assert_int_lt(run->line_count, 4);
   run->lines[run->line_count++] = eina_stringshare_add_length(line->mem, line->len);
}

EFL_START_TEST(efl_app_test_thread_output_lines)
{
   Thread_Run run = { 0 };
   Eina_Slice delimiter = EINA_SLICE_STR("\n");
   Eina_Bool logged_error = EINA_FALSE;
   Eo *thread, *buffer, *copier;
   int i;

   eina_log_print_cb_set(_efl_test_expect_error, &logged_error);
   thread = _thread_start(&run, "writer", _output_lines_main);
   efl_event_callback_del(thread, EFL_TASK_EVENT_EXIT, _thread_exited, &run);
   efl_event_callback_add(thread, EFL_TASK_EVENT_EXIT, _output_exited, &run);
   efl_task_flags_set(thread, EFL_TASK_FLAGS_USE_STDOUT);
   /* without a destination the copier reports what it read as one line */
   buffer = efl_add(EFL_IO_BUFFER_CLASS, efl_main_loop_get());
   fail_if(!buffer);
   copier = efl_add(EFL_IO_COPIER_CLASS, efl_main_loop_get(),
                    efl_io_copier_source_set(efl_added, thread),
                    efl_io_copier_destination_set(efl_added, buffer),
                    efl_io_copier_line_delimiter_set(efl_added, delimiter),
                    efl_event_callback_add(efl_added, EFL_IO_COPIER_EVENT_LINE,
                                           _output_line, &run),
                    efl_event_callback_add(efl_added, EFL_IO_COPIER_EVENT_DONE,
                                           _output_done, &run));
   fail_if(!copier);
   fail_if(!efl_task_run(thread));
   efl_loop_begin(efl_main_loop_get());
   eina_log_print_cb_set(NULL, NULL);

   ck_assert(!logged_error);
   ck_assert(run.exited);
   ck_assert_int_eq(run.line_count, 2);
   ck_assert_str_eq(run.lines[0], "a\n");
   ck_assert_str_eq(run.lines[1], "b\n");
   for (i = 0; i < run.line_count; i++) eina_stringshare_del(run.lines[i]);
   efl_del(copier);
   efl_del(buffer);
}
EFL_END_TEST

static void
_input_read(void *data, const Efl_Event *ev)
{
   Thread_Run *run = data;
   char buf[16] = { 0 };
   Eina_Rw_Slice slice = { sizeof(buf) - 1, { buf } };

   if (!efl_io_reader_can_read_get(ev->object)) return;
   if (efl_io_reader_read(ev->object, &slice) != 0) return;
   eina_strlcpy(run->data, buf, sizeof(run->data));
   efl_loop_quit(ev->object, eina_value_int_init(0));
}

static void
_input_main(void *data, const Efl_Event *ev)
{
   efl_event_callback_add(ev->object, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                          _input_read, data);
}

/* USE_STDIN is the thread's input, as for Efl.Exe: the parent writes it. */
EFL_START_TEST(efl_app_test_thread_input_from_parent)
{
   Thread_Run run = { 0 };
   Eina_Slice slice = EINA_SLICE_STR("ping");
   Eo *thread;

   thread = _thread_start(&run, "reader", _input_main);
   efl_task_flags_set(thread, EFL_TASK_FLAGS_USE_STDIN);
   fail_if(!efl_task_run(thread));
   fail_if(efl_io_writer_write(thread, &slice, NULL) != 0);
   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_str_eq(run.data, "ping");
}
EFL_END_TEST

typedef struct
{
   Thread_Run run; /* first: _thread_start() gives it to the thread */
   Eina_Semaphore input_seen;
   Eina_Bool got_input;
   Eina_Bool writable_again;
} Full_Output;

static void
_full_output_fill(Eo *thread)
{
   static const char zeros[4096];
   Eina_Slice slice;

   do
     {
        slice.mem = zeros;
        slice.len = sizeof(zeros);
     }
   while (efl_io_writer_write(thread, &slice, NULL) == 0);
}

static void
_full_output_can_read(void *data, const Efl_Event *ev)
{
   Full_Output *full = data;

   if (!efl_io_reader_can_read_get(ev->object)) return;
   full->got_input = EINA_TRUE;
   eina_semaphore_release(&full->input_seen, 1);
}

static void
_full_output_can_write(void *data, const Efl_Event *ev)
{
   Full_Output *full = data;

   if (!efl_io_writer_can_write_get(ev->object)) return;
   if (!full->got_input)
     {
        /* the system made room by itself */
        _full_output_fill(ev->object);
        return;
     }
   full->writable_again = EINA_TRUE;
   efl_loop_quit(ev->object, eina_value_int_init(0));
}

static void
_full_output_timeout(void *data EINA_UNUSED, const Efl_Event *ev)
{
   efl_loop_quit(efl_parent_get(ev->object), eina_value_int_init(0));
}

static void
_full_output_main(void *data, const Efl_Event *ev)
{
   Full_Output *full = data;

   efl_event_callback_add(ev->object, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                          _full_output_can_read, full);
   efl_event_callback_add(ev->object, EFL_IO_WRITER_EVENT_CAN_WRITE_CHANGED,
                          _full_output_can_write, full);
   _full_output_fill(ev->object);
   efl_add(EFL_LOOP_TIMER_CLASS, ev->object,
           efl_loop_timer_interval_set(efl_added, 2.0),
           efl_event_callback_add(efl_added, EFL_LOOP_TIMER_EVENT_TIMER_TICK,
                                  _full_output_timeout, NULL));
}

static void
_full_output_drain(void *data EINA_UNUSED, const Efl_Event *ev)
{
   char buf[4096];
   Eina_Rw_Slice slice;

   if (!efl_io_reader_can_read_get(ev->object)) return;
   do
     {
        slice.mem = buf;
        slice.len = sizeof(buf);
     }
   while (efl_io_reader_read(ev->object, &slice) == 0);
}

/* A thread whose output is full gets input, and only then is its output
 * read: it is still told that it can write again. */
EFL_START_TEST(efl_app_test_thread_input_while_output_is_full)
{
   Full_Output full = { 0 };
   Eina_Slice slice = EINA_SLICE_STR("ping");
   Eo *thread;

   fail_if(!eina_semaphore_new(&full.input_seen, 0));
   thread = _thread_start(&full.run, "full", _full_output_main);
   efl_task_flags_set(thread, EFL_TASK_FLAGS_USE_STDIN | EFL_TASK_FLAGS_USE_STDOUT);
   fail_if(!efl_task_run(thread));
   fail_if(efl_io_writer_write(thread, &slice, NULL) != 0);
   fail_if(!eina_semaphore_lock(&full.input_seen));
   efl_event_callback_add(thread, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                          _full_output_drain, NULL);
   efl_loop_begin(efl_main_loop_get());

   ck_assert(full.run.exited);
   ck_assert(full.writable_again);
   eina_semaphore_free(&full.input_seen);
}
EFL_END_TEST

static void
_timer_tick(void *data, const Efl_Event *ev)
{
   Thread_Run *run = data;

   if (++run->ticks < 3) return;
   efl_loop_quit(efl_parent_get(ev->object), eina_value_int_init(0));
}

static void
_timer_main(void *data, const Efl_Event *ev)
{
   efl_add(EFL_LOOP_TIMER_CLASS, ev->object,
           efl_loop_timer_interval_set(efl_added, 0.01),
           efl_event_callback_add(efl_added, EFL_LOOP_TIMER_EVENT_TIMER_TICK,
                                  _timer_tick, data));
}

EFL_START_TEST(efl_app_test_thread_timer)
{
   Thread_Run run = { 0 };
   Eo *thread;

   thread = _thread_start(&run, "timer", _timer_main);
   fail_if(!efl_task_run(thread));
   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_int_eq(run.ticks, 3);
   ck_assert_int_eq(run.exit_code, 0);
}
EFL_END_TEST

static void
_idle_main(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
}

EFL_START_TEST(efl_app_test_thread_restart)
{
   Thread_Run first = { 0 }, second = { 0 };
   Eo *thread;

   thread = _thread_start(&first, "first", _idle_main);
   fail_if(!efl_task_run(thread));
   efl_task_end(thread);
   efl_loop_begin(efl_main_loop_get());
   ck_assert(first.exited);

   thread = _thread_start(&second, "second", _args_exit_main);
   fail_if(!efl_task_run(thread));
   efl_loop_begin(efl_main_loop_get());
   ck_assert(second.exited);
   ck_assert_int_eq(second.exit_code, 7);
}
EFL_END_TEST

#ifndef _WIN32
static void
_quit_main_loop(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

static volatile Eina_Bool _thread_running = EINA_FALSE;
#ifdef __linux__
static volatile int _thread_tid = 0;
#endif

static void
_running_main(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
#ifdef __linux__
   _thread_tid = (int)syscall(SYS_gettid);
#endif
   _thread_running = EINA_TRUE;
}

/* A fork while the thread starts may copy a lock that it holds for its own
 * initialization: fork once it sits in its loop. */
static void
_wait_thread_in_loop(void)
{
   int i;

   for (i = 0; (i < 10000) && (!_thread_running); i++)
     usleep(1000);
   ck_assert_msg(_thread_running, "the thread did not start in 10 s");
#ifdef __linux__
   ck_assert_msg(efl_test_thread_sleep_wait(_thread_tid),
                 "the thread did not sleep in its loop in 10 s");
#else
   usleep(100000);
#endif
}

static void
_forked_child_exit(int result_fd)
{
   char result = 0;

   if (write(result_fd, &result, 1) != 1) _exit(1);
   _exit(0);
}

/* The child tells it got through on a pipe, as its exit code under valgrind
 * --leak-check=full also counts the memory of the parent's threads, which
 * the child does not have. A child still running after the given tenths of
 * a second is killed. */
static Eina_Bool
_forked_child_ok(pid_t child, int result_fd, int tenths)
{
   int status = -1;
   char result = 1;
   int i;

   for (i = 0; i < tenths; i++)
     {
        if (waitpid(child, &status, WNOHANG) == child) break;
        usleep(100000);
     }
   if (i == tenths)
     {
        kill(child, SIGKILL);
        waitpid(child, &status, 0);
     }
   if (read(result_fd, &result, 1) != 1) result = 1;
   return (WIFEXITED(status)) && (result == 0);
}

EFL_START_TEST(efl_app_test_thread_forked_child_does_not_wait_for_it)
{
   Thread_Run run = { 0 };
   Eo *thread;
   pid_t child;
   int result_pipe[2];
   Eina_Bool child_ok;

   _thread_running = EINA_FALSE;
   thread = _thread_start(&run, "forked", _running_main);
   fail_if(!efl_task_run(thread));
   _wait_thread_in_loop();
   fail_if(pipe(result_pipe) != 0);
   child = fork();
   if (child == 0)
     {
        close(result_pipe[0]);
        /* the thread is not in this process: ending it must not wait for it */
        efl_add(EFL_LOOP_TIMER_CLASS, efl_main_loop_get(),
                efl_loop_timer_interval_set(efl_added, 0.01),
                efl_event_callback_add(efl_added, EFL_LOOP_TIMER_EVENT_TIMER_TICK,
                                       _quit_main_loop, NULL));
        efl_loop_begin(efl_main_loop_get());
        _forked_child_exit(result_pipe[1]);
     }
   close(result_pipe[1]);
   ck_assert_int_gt(child, 0);
   child_ok = _forked_child_ok(child, result_pipe[0], 100);
   close(result_pipe[0]);

   /* ended before any assertion: the shutdown of the suite joins it */
   efl_task_end(thread);
   efl_loop_begin(efl_main_loop_get());
   ck_assert(child_ok);
   ck_assert(run.exited);
}
EFL_END_TEST

EFL_START_TEST(efl_app_test_thread_forked_child_deletes_its_copy)
{
   Thread_Run run = { 0 };
   Eo *thread;
   pid_t child;
   int result_pipe[2];
   Eina_Bool child_ok;

   _thread_running = EINA_FALSE;
   thread = _thread_start(&run, "forked", _running_main);
   fail_if(!efl_task_run(thread));
   _wait_thread_in_loop();
   fail_if(pipe(result_pipe) != 0);
   child = fork();
   if (child == 0)
     {
        close(result_pipe[0]);
        /* deleting the copy of the thread must neither wait for the real
         * one nor wake it */
        efl_del(thread);
        _forked_child_exit(result_pipe[1]);
     }
   close(result_pipe[1]);
   ck_assert_int_gt(child, 0);
   child_ok = _forked_child_ok(child, result_pipe[0], 50);
   close(result_pipe[0]);

   /* ended before any assertion: the shutdown of the suite joins it */
   efl_task_end(thread);
   efl_loop_begin(efl_main_loop_get());
   ck_assert(child_ok);
   ck_assert(run.exited);
}
EFL_END_TEST

/* Runs the main loop until something quits it, or the given time passes. */
static void
_loop_run_for(double seconds)
{
   Eo *timer;

   timer = efl_add(EFL_LOOP_TIMER_CLASS, efl_main_loop_get(),
                   efl_loop_timer_interval_set(efl_added, seconds),
                   efl_event_callback_add(efl_added, EFL_LOOP_TIMER_EVENT_TIMER_TICK,
                                          _quit_main_loop, NULL));
   efl_loop_begin(efl_main_loop_get());
   efl_del(timer);
}

static void
_fork_exit_count(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *exits = data;

   (*exits)++;
}

/* The output of a thread is read to its end by whoever listens to it. */
static void
_fork_drain(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Bool *can_read = ev->info;
   Eina_Rw_Slice slice;
   char buffer[64];

   if (!*can_read) return;
   do
     {
        slice.mem = buffer;
        slice.len = sizeof(buffer);
     }
   while ((!efl_io_reader_read(ev->object, &slice)) && (slice.len));
}

static Eina_Bool
_fork_child_checks(Eo *thread, Thread_Run *run, int *exits)
{
   Thread_Run second = { 0 };
   Eo *other;

   /* the thread is not in this process: it behaves as one that exited */
   if (!efl_io_closer_closed_get(thread)) return EINA_FALSE;
   _loop_run_for(3.0);
   if ((!run->exited) || (*exits != 1)) return EINA_FALSE;
   /* it never finished here: not a success */
   if (run->exit_code != EFL_THREAD_EXIT_CODE_FORKED) return EINA_FALSE;
   _loop_run_for(0.1);
   if (*exits != 1) return EINA_FALSE;

   other = _thread_start(&second, "builder -x", _args_exit_main);
   if (!efl_task_run(other)) return EINA_FALSE;
   _loop_run_for(3.0);
   return (second.exited) && (second.exit_code == 7) && (second.args_match);
}

/* A child of fork() has, after ecore_fork_reset(), the thread of its parent
 * as one that exited, and its exit event comes once. It shares no descriptor with the
 * thread that goes on in the parent: the parent gets the end of the output
 * and the exit of the thread while the child is still there. */
EFL_START_TEST(efl_app_test_thread_fork_reset)
{
   Thread_Run run = { 0 };
   Eo *thread;
   pid_t child;
   int result_pipe[2];
   int go_pipe[2];
   int exits = 0;
   Eina_Bool child_ok;

   _thread_running = EINA_FALSE;
   thread = efl_add(EFL_THREAD_CLASS, efl_main_loop_get(),
                    efl_core_command_line_command_string_set(efl_added, "forked"),
                    efl_task_flags_set(efl_added,
                                       EFL_TASK_FLAGS_USE_STDOUT | EFL_TASK_FLAGS_USE_STDIN),
                    efl_event_callback_add(efl_added, EFL_LOOP_EVENT_ARGUMENTS,
                                           _running_main, &run),
                    efl_event_callback_add(efl_added, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                                           _fork_drain, NULL),
                    efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                           _thread_exited, &run));
   fail_if(!thread);
   fail_if(!efl_task_run(thread));
   _wait_thread_in_loop();
   ck_assert(!efl_io_closer_closed_get(thread));

   fail_if(pipe(result_pipe) != 0);
   fail_if(pipe(go_pipe) != 0);
   fcntl(result_pipe[0], F_SETFL, O_NONBLOCK);
   child = fork();
   if (child == 0)
     {
        Eina_Bool ok;

        ecore_fork_reset();
        close(result_pipe[0]);
        close(go_pipe[1]);
        efl_event_callback_add(thread, EFL_TASK_EVENT_EXIT, _fork_exit_count, &exits);
        /* the thread of the parent ends before the loop of the child runs */
        usleep(100000);
        ok = _fork_child_checks(thread, &run, &exits);
        if (write(result_pipe[1], ok ? "K" : "F", 1) != 1) _exit(1);
        if (ok)
          {
             efl_add(EFL_LOOP_FD_CLASS, efl_main_loop_get(),
                     efl_loop_fd_set(efl_added, go_pipe[0]),
                     efl_event_callback_add(efl_added, EFL_LOOP_FD_EVENT_READ,
                                            _quit_main_loop, NULL));
             _loop_run_for(5.0);
          }
        _exit(0);
     }
   close(result_pipe[1]);
   close(go_pipe[0]);
   ck_assert_int_gt(child, 0);

   /* the parent does not read for a while, which leaves to the child what it
    * wrongly shares, and the child stays until the parent has the exit */
   efl_task_end(thread);
   usleep(300000);
   child_ok = efl_test_fork_verdict_read(result_pipe[0]);
   close(result_pipe[0]);
   _loop_run_for(3.0);
   if (write(go_pipe[1], "g", 1) != 1) child_ok = EINA_FALSE;
   close(go_pipe[1]);
   if (!child_ok) kill(child, SIGKILL);
   waitpid(child, NULL, 0);
   ck_assert(child_ok);
   ck_assert(run.exited);
   ck_assert_int_eq(run.exit_code, 0);
}
EFL_END_TEST
#endif

static void
_priority_main(void *data, const Efl_Event *ev)
{
   Thread_Run *run = data;

   run->off_main_loop = !eina_main_loop_is();
   efl_loop_quit(ev->object, eina_value_int_init(3));
}

EFL_START_TEST(efl_app_test_thread_priority)
{
   Thread_Run run = { 0 };
   Eo *thread;

   thread = _thread_start(&run, "background", _priority_main);
   efl_task_priority_set(thread, EFL_TASK_PRIORITY_BACKGROUND);
   fail_if(!efl_task_run(thread));
   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert(run.off_main_loop);
   ck_assert_int_eq(run.exit_code, 3);
}
EFL_END_TEST

#ifndef _WIN32
static unsigned int
_children_count(Eo *obj)
{
   Eina_Iterator *it = efl_children_iterator_new(obj);
   unsigned int count = 0;
   Eo *child;

   EINA_ITERATOR_FOREACH(it, child)
     count++;
   eina_iterator_free(it);
   return count;
}

/* No thread can be created under a process limit of 0: what the run set up
 * for the thread goes away with the failure, and the object is left as it
 * was before the run. */
EFL_START_TEST(efl_app_test_thread_run_fails_cleanly)
{
   struct rlimit saved, none;
   Thread_Run run = { 0 };
   unsigned int children;
   Eina_Bool started;
   Eo *thread;

   thread = _thread_start(&run, "never", _idle_main);
   children = _children_count(thread);
   fail_if(getrlimit(RLIMIT_NPROC, &saved) != 0);
   none = saved;
   none.rlim_cur = 0;
   fail_if(setrlimit(RLIMIT_NPROC, &none) != 0);
   started = efl_task_run(thread);
   fail_if(setrlimit(RLIMIT_NPROC, &saved) != 0);
   if (started)
     {
        /* a privileged user is not held by the limit */
        efl_task_end(thread);
        efl_loop_begin(efl_main_loop_get());
        return;
     }
   ck_assert_int_eq(_children_count(thread), children);
   efl_del(thread);
}
EFL_END_TEST
#endif

void
efl_app_test_efl_thread(TCase *tc)
{
   tcase_add_test(tc, efl_app_test_thread_args_exit);
   tcase_add_test(tc, efl_app_test_thread_output_lines);
   tcase_add_test(tc, efl_app_test_thread_input_from_parent);
   tcase_add_test(tc, efl_app_test_thread_input_while_output_is_full);
   tcase_add_test(tc, efl_app_test_thread_timer);
   tcase_add_test(tc, efl_app_test_thread_restart);
   tcase_add_test(tc, efl_app_test_thread_priority);
#ifndef _WIN32
   tcase_add_test(tc, efl_app_test_thread_forked_child_does_not_wait_for_it);
   tcase_add_test(tc, efl_app_test_thread_forked_child_deletes_its_copy);
   tcase_add_test(tc, efl_app_test_thread_fork_reset);
#endif
#ifndef _WIN32
   tcase_add_test(tc, efl_app_test_thread_run_fails_cleanly);
#endif
}
