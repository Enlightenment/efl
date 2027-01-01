#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <signal.h>
#ifdef _WIN32
# include <evil_private.h> /* fcntl */
#endif
#define EFL_BETA_API_SUPPORT
#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include "efl_app_suite.h"
#include "../efl_check.h"

typedef struct
{
   Eina_Strbuf *collected;
   int exit_code;
   Eina_Bool exited;
} Exe_Run;

/* Drain, rather than read once. The exit event does not arrive until the
 * child's stdout has been read to its end -- that is how Efl.Exe knows there
 * is nothing left to hand over -- so a handler that takes one chunk per
 * notification and stops leaves the task looking as though it were still
 * running.
 */
static void
_exe_data(void *data, const Efl_Event *ev)
{
   Exe_Run *run = data;

   while (efl_io_reader_can_read_get(ev->object))
     {
        char buf[256];
        Eina_Rw_Slice slice = { sizeof(buf), { buf } };

        if (efl_io_reader_read(ev->object, &slice) != 0) return;
        eina_strbuf_append_length(run->collected, buf, slice.len);
     }
}

/* The exit code is read here rather than after the loop: an Efl.Exe deletes
 * itself once it has exited, the way ecore_exe always did, so this event is
 * the last moment the object exists.
 */
static void
_exe_exited(void *data, const Efl_Event *ev)
{
   Exe_Run *run = data;
   run->exit_code = efl_task_exit_code_get(ev->object);
   run->exited = EINA_TRUE;
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

/* Run something, read what it wrote. The command line comes from
 * Efl.Core.Command_Line, which Efl.Exe implements.
 */
EFL_START_TEST(efl_exe_test_reads_child_output)
{
   Eo *exe;
   Exe_Run run = { eina_strbuf_new(), -1, EINA_FALSE };

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added,
                    "/bin/sh -c 'printf hello'"),
                 /* without this the child inherits our stdout and there is
                  * nothing to read */
                 efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDOUT),
                 efl_event_callback_add(efl_added, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                                        _exe_data, &run),
                 efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                        _exe_exited, &run));
   fail_if(!exe);
   efl_task_run(exe);

   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_str_eq(eina_strbuf_string_get(run.collected), "hello");
   ck_assert_int_eq(run.exit_code, 0);

   /* no efl_del here: the class deletes itself once it has exited */
   eina_strbuf_free(run.collected);
}
EFL_END_TEST

/* A child sees the Efl.Core.Env it was given, and nothing of the parent's. */
EFL_START_TEST(efl_exe_test_env_reaches_the_child)
{
   Eo *exe, *env;
   Exe_Run run = { eina_strbuf_new(), -1, EINA_FALSE };

   /* start from this process's environment, so the child still has a PATH,
      and add one variable to it */
   env = efl_duplicate(efl_env_self());
   efl_core_env_set(env, "EFL_EXE_TEST_VAR", "visible");

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added,
                    "/bin/sh -c 'printf %s $EFL_EXE_TEST_VAR'"),
                 efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDOUT),
                 efl_exe_env_set(efl_added, env),
                 efl_event_callback_add(efl_added, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                                        _exe_data, &run),
                 efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                        _exe_exited, &run));
   fail_if(!exe);
   efl_task_run(exe);

   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_str_eq(eina_strbuf_string_get(run.collected), "visible");

   eina_strbuf_free(run.collected);
   efl_unref(env);
}
EFL_END_TEST

/* Replacing the environment of an Efl.Exe lets go of the previous one. */
EFL_START_TEST(efl_exe_test_env_set_releases_previous)
{
   Eo *exe, *first, *second;
   Eo *first_wref = NULL;

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, "/bin/true"));
   fail_if(!exe);

   first = efl_duplicate(efl_env_self());
   efl_wref_add(first, &first_wref);
   efl_exe_env_set(exe, first);
   efl_unref(first);
   ck_assert_ptr_nonnull(first_wref);

   second = efl_duplicate(efl_env_self());
   efl_exe_env_set(exe, second);
   efl_unref(second);
   ck_assert_ptr_null(first_wref);

   efl_del(exe);
}
EFL_END_TEST

/* The two Efl.Io.Closer properties the class had never answered for. */
EFL_START_TEST(efl_exe_test_closer_properties)
{
   Eo *exe;
   Exe_Run run = { NULL, -1, EINA_FALSE };

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, "/bin/true"),
                 efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                        _exe_exited, &run));
   fail_if(!exe);

   /* both default to true */
   ck_assert(efl_io_closer_close_on_exec_get(exe));
   ck_assert(efl_io_closer_close_on_invalidate_get(exe));

   /* the pipes to the child are not for anything this process execs, so the
    * setter refuses rather than pretending; the safety log is the test working
    */
   ck_assert(!efl_io_closer_close_on_exec_set(exe, EINA_FALSE));
   ck_assert(efl_io_closer_close_on_exec_get(exe));

   efl_io_closer_close_on_invalidate_set(exe, EINA_FALSE);
   ck_assert(!efl_io_closer_close_on_invalidate_get(exe));
   efl_io_closer_close_on_invalidate_set(exe, EINA_TRUE);

   efl_task_run(exe);
   efl_loop_begin(efl_main_loop_get());
   ck_assert(run.exited);
   ck_assert_int_eq(run.exit_code, 0);
}
EFL_END_TEST

/* An Exe that is never run has no descriptor of its own to close. It used to
 * take the one numbered zero for one of its pipe ends, and closed standard
 * input, or whatever the process had opened in its place, as it went away. */
EFL_START_TEST(efl_exe_test_unrun_closes_nothing)
{
   Eo *exe;

   /* Whatever the suite was started with, descriptor zero is open here:
    * open hands out the lowest one that is free. */
   if (fcntl(0, F_GETFD) == -1)
     ck_assert_int_eq(open("/dev/null", O_RDONLY), 0);

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, "true"));
   ck_assert_ptr_ne(exe, NULL);
   efl_del(exe);

   ck_assert_int_ne(fcntl(0, F_GETFD), -1);
}
EFL_END_TEST

/* Running an Exe marks the two ends of its exit pipe close-on-exec. It used to
 * mark descriptor zero instead, before the write end was assigned, and every
 * program the process started afterwards went without its standard input. */
EFL_START_TEST(efl_exe_test_run_keeps_stdin_inheritable)
{
   Exe_Run run = { NULL, -1, EINA_FALSE };
   Eo *exe;
   int flags;

   if (fcntl(0, F_GETFD) == -1)
     ck_assert_int_eq(open("/dev/null", O_RDONLY), 0);
   flags = fcntl(0, F_GETFD);
   ck_assert_int_ne(flags, -1);
   ck_assert_int_ne(fcntl(0, F_SETFD, flags & ~FD_CLOEXEC), -1);

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, "true"),
                 efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                        _exe_exited, &run));
   ck_assert_ptr_ne(exe, NULL);
   ck_assert(efl_task_run(exe));

   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_int_eq(fcntl(0, F_GETFD) & FD_CLOEXEC, 0);
}
EFL_END_TEST

#ifndef _WIN32
/* The exit of a program is written to a pipe of its Efl.Exe. One that is
 * deleted while the program runs must not be written to afterwards: the
 * descriptor number belongs to whatever was opened since. */
static void
_exe_deleted_gets_no_exit(Eina_Bool close_first)
{
   char buf[256];
   int fds[8][2];
   unsigned int i;
   double end;
   pid_t pid;
   Eo *exe;

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, "cat"),
                 efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDIN));
   ck_assert_ptr_nonnull(exe);
   ck_assert(efl_task_run(exe));
   pid = efl_exe_pid_get(exe);
   if (close_first) efl_io_closer_close(exe);
   efl_del(exe);
   /* these take the lowest free numbers, those of the exe among them */
   for (i = 0; i < EINA_C_ARRAY_LENGTH(fds); i++)
     {
        ck_assert_int_eq(pipe(fds[i]), 0);
        fcntl(fds[i][0], F_SETFL, O_NONBLOCK);
     }
   /* cat leaves at the end of its input; kill() finds it until it is reaped */
   end = ecore_time_get() + 10.0;
   while (!kill(pid, 0) && (ecore_time_get() < end))
     {
        ecore_main_loop_iterate();
        usleep(1000);
     }
   ck_assert_int_eq(kill(pid, 0), -1);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(fds); i++)
     {
        ck_assert_int_eq(read(fds[i][0], buf, sizeof(buf)), -1);
        close(fds[i][0]);
        close(fds[i][1]);
     }
}

EFL_START_TEST(efl_exe_test_deleted_while_running)
{
   _exe_deleted_gets_no_exit(EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(efl_exe_test_closed_and_deleted_while_running)
{
   _exe_deleted_gets_no_exit(EINA_TRUE);
}
EFL_END_TEST
#endif

void
efl_app_test_efl_exe(TCase *tc)
{
   tcase_add_test(tc, efl_exe_test_reads_child_output);
   tcase_add_test(tc, efl_exe_test_env_reaches_the_child);
   tcase_add_test(tc, efl_exe_test_env_set_releases_previous);
   tcase_add_test(tc, efl_exe_test_closer_properties);
   tcase_add_test(tc, efl_exe_test_unrun_closes_nothing);
   tcase_add_test(tc, efl_exe_test_run_keeps_stdin_inheritable);
#ifndef _WIN32
   tcase_add_test(tc, efl_exe_test_deleted_while_running);
   tcase_add_test(tc, efl_exe_test_closed_and_deleted_while_running);
#endif
}
