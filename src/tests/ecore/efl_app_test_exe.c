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
#include "efl_thread.eo.h"
#include "efl_app_suite.h"
#include "../efl_check.h"

#define EXE_CHILD TESTS_BUILD_DIR"/efl_app_test_exe_child"

#ifdef _WIN32
# define PRINT_HELLO_COMMAND EXE_CHILD" args hello"
# define PRINT_HELLO_OUTPUT "[hello]\n"
# define PRINT_VAR_COMMAND EXE_CHILD" getenv EFL_EXE_TEST_VAR"
# define TRUE_COMMAND EXE_CHILD" exit 0"
# ifndef SIGKILL
#  define SIGKILL 9
# endif
#else
# define PRINT_HELLO_COMMAND "/bin/sh -c 'printf hello'"
# define PRINT_HELLO_OUTPUT "hello"
# define PRINT_VAR_COMMAND "/bin/sh -c 'printf %s $EFL_EXE_TEST_VAR'"
# define TRUE_COMMAND "true"
#endif

typedef struct
{
   Eina_Strbuf *collected;
   int exit_code;
   int exit_signal;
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
   run->exit_signal = efl_exe_exit_signal_get(ev->object);
   run->exited = EINA_TRUE;
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

/* Run something, read what it wrote. The command line comes from
 * Efl.Core.Command_Line, which Efl.Exe implements.
 */
EFL_START_TEST(efl_exe_test_reads_child_output)
{
   Eo *exe;
   Exe_Run run = { eina_strbuf_new(), -1, -1, EINA_FALSE };

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added,
                    PRINT_HELLO_COMMAND),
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
   ck_assert_str_eq(eina_strbuf_string_get(run.collected), PRINT_HELLO_OUTPUT);
   ck_assert_int_eq(run.exit_code, 0);

   /* no efl_del here: the class deletes itself once it has exited */
   eina_strbuf_free(run.collected);
}
EFL_END_TEST

/* A child sees the Efl.Core.Env it was given, and nothing of the parent's. */
EFL_START_TEST(efl_exe_test_env_reaches_the_child)
{
   Eo *exe, *env;
   Exe_Run run = { eina_strbuf_new(), -1, -1, EINA_FALSE };

   /* start from this process's environment, so the child still has a PATH,
      and add one variable to it */
   env = efl_duplicate(efl_env_self());
   efl_core_env_set(env, "EFL_EXE_TEST_VAR", "visible");

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added,
                    PRINT_VAR_COMMAND),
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
   Exe_Run run = { NULL, -1, -1, EINA_FALSE };

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, TRUE_COMMAND),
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
   Exe_Run run = { NULL, -1, -1, EINA_FALSE };
   Eo *exe;
   int flags;

   if (fcntl(0, F_GETFD) == -1)
     ck_assert_int_eq(open("/dev/null", O_RDONLY), 0);
   flags = fcntl(0, F_GETFD);
   ck_assert_int_ne(flags, -1);
   ck_assert_int_ne(fcntl(0, F_SETFD, flags & ~FD_CLOEXEC), -1);

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, TRUE_COMMAND),
                 efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                        _exe_exited, &run));
   ck_assert_ptr_ne(exe, NULL);
   ck_assert(efl_task_run(exe));

   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_int_eq(fcntl(0, F_GETFD) & FD_CLOEXEC, 0);
}
EFL_END_TEST

static Eo *
_exe_run(Exe_Run *run, const char *command, Efl_Task_Flags flags)
{
   Eo *exe;

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, command),
                 efl_task_flags_set(efl_added, flags),
                 efl_event_callback_add(efl_added, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                                        _exe_data, run),
                 efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                        _exe_exited, run));
   ck_assert_ptr_nonnull(exe);
   ck_assert(efl_task_run(exe));
   return exe;
}

static void
_exe_arguments_check(const char **arguments, unsigned int count)
{
   Exe_Run run = { eina_strbuf_new(), -1, -1, EINA_FALSE };
   Eina_Strbuf *expected = eina_strbuf_new();
   Eina_Array *command = eina_array_new(8);
   unsigned int i;
   Eo *exe;

   eina_array_push(command, eina_stringshare_add(EXE_CHILD));
   eina_array_push(command, eina_stringshare_add("args"));
   for (i = 0; i < count; i++)
     {
        eina_array_push(command, eina_stringshare_add(arguments[i]));
        eina_strbuf_append_printf(expected, "[%s]\n", arguments[i]);
     }

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_array_set(efl_added, command),
                 efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDOUT),
                 efl_event_callback_add(efl_added, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                                        _exe_data, &run),
                 efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                        _exe_exited, &run));
   ck_assert(efl_task_run(exe));
   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_str_eq(eina_strbuf_string_get(run.collected), eina_strbuf_string_get(expected));
   eina_strbuf_free(run.collected);
   eina_strbuf_free(expected);
}

/* The program gets the arguments of the array as they are. */
EFL_START_TEST(efl_exe_test_arguments)
{
   const char *arguments[] =
     {
        "plain", "two words", "a \"quoted\" word", "back\\slash",
        "ends with one \\", "\\\\host\\a share\\", "quote after \\\"",
        "a&b|c<d>e;f", "(x)"
     };

   _exe_arguments_check(arguments, EINA_C_ARRAY_LENGTH(arguments));
}
EFL_END_TEST

EFL_START_TEST(efl_exe_test_exit_code)
{
   Exe_Run run = { NULL, -1, -1, EINA_FALSE };

   _exe_run(&run, EXE_CHILD" exit 42", EFL_TASK_FLAGS_NONE);
   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_int_eq(run.exit_code, 42);
   ck_assert_int_eq(run.exit_signal, -1);
}
EFL_END_TEST

EFL_START_TEST(efl_exe_test_killed)
{
   Exe_Run run = { NULL, -1, -1, EINA_FALSE };
   Eo *exe;

   exe = _exe_run(&run, EXE_CHILD" sleep 60000", EFL_TASK_FLAGS_NONE);
   ck_assert_int_gt(efl_exe_pid_get(exe), 0);
   efl_exe_signal(exe, EFL_EXE_SIGNAL_KILL);
   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_int_eq(run.exit_code, -1);
   ck_assert_int_eq(run.exit_signal, SIGKILL);
}
EFL_END_TEST

#define COPIED_SIZE 300000
#define COPIED_SIZE_STR "300000"

typedef struct
{
   Exe_Run run; /* first: _exe_run() gives it to the callbacks */
   char *data;
   size_t written;
} Exe_Copy;

static void
_exe_copy_write(void *data, const Efl_Event *ev)
{
   Exe_Copy *copy = data;

   while ((copy->written < COPIED_SIZE) && efl_io_writer_can_write_get(ev->object))
     {
        Eina_Slice slice = { COPIED_SIZE - copy->written, { copy->data + copy->written } };

        if (efl_io_writer_write(ev->object, &slice, NULL) != 0) return;
        copy->written += slice.len;
     }
}

/* More than the pipes hold, both ways, with every byte there is. */
EFL_START_TEST(efl_exe_test_copies_input_to_output)
{
   Exe_Copy copy = { { eina_strbuf_new(), -1, -1, EINA_FALSE }, NULL, 0 };
   Eina_Slice slice;
   Eo *exe;
   int i;

   copy.data = malloc(COPIED_SIZE);
   ck_assert_ptr_nonnull(copy.data);
   for (i = 0; i < COPIED_SIZE; i++) copy.data[i] = (i * 7) + (i >> 8);

   exe = _exe_run(&copy.run, EXE_CHILD" cat "COPIED_SIZE_STR,
                  EFL_TASK_FLAGS_USE_STDIN | EFL_TASK_FLAGS_USE_STDOUT);
   efl_event_callback_add(exe, EFL_IO_WRITER_EVENT_CAN_WRITE_CHANGED, _exe_copy_write, &copy);
   slice.mem = copy.data;
   slice.len = COPIED_SIZE;
   ck_assert_int_eq(efl_io_writer_write(exe, &slice, NULL), 0);
   copy.written = slice.len;
   efl_loop_begin(efl_main_loop_get());

   ck_assert(copy.run.exited);
   ck_assert_int_eq(copy.run.exit_code, 0);
   ck_assert_int_eq(eina_strbuf_length_get(copy.run.collected), COPIED_SIZE);
   ck_assert(!memcmp(eina_strbuf_string_get(copy.run.collected), copy.data, COPIED_SIZE));
   eina_strbuf_free(copy.run.collected);
   free(copy.data);
}
EFL_END_TEST

/* What was accepted for a program reaches it, even if its Efl.Exe is gone
 * before the program reads. */
EFL_START_TEST(efl_exe_test_input_outlives_the_exe)
{
   static const char zeros[4096];
   Eina_Tmpstr *path;
   char command[4096], buf[32] = "";
   size_t written = 0;
   Eina_Slice slice;
   double end;
   FILE *f = NULL;
   int fd;
   Eo *exe;

   fd = eina_file_mkstemp("efl_exe_XXXXXX", &path);
   ck_assert_int_ge(fd, 0);
   close(fd);
   unlink(path);
   snprintf(command, sizeof(command), EXE_CHILD" count '%s'", path);

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, command),
                 efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDIN));
   ck_assert(efl_task_run(exe));
   for (;;)
     {
        slice.mem = zeros;
        slice.len = sizeof(zeros);
        if (efl_io_writer_write(exe, &slice, NULL) != 0) break;
        written += slice.len;
     }
   ck_assert_uint_gt(written, 0);
   efl_del(exe);

   end = ecore_time_get() + 4.0;
   while ((!(f = fopen(path, "r"))) && (ecore_time_get() < end)) usleep(10000);
   ck_assert_ptr_nonnull(f);
   ck_assert_ptr_nonnull(fgets(buf, sizeof(buf), f));
   fclose(f);
   ck_assert_uint_eq(strtoul(buf, NULL, 10), written);
   unlink(path);
   eina_tmpstr_del(path);
}
EFL_END_TEST

static void
_exe_in_thread_exited(void *data, const Efl_Event *ev)
{
   Exe_Run *run = data;

   run->exit_code = efl_task_exit_code_get(ev->object);
   run->exited = EINA_TRUE;
   efl_loop_quit(efl_provider_find(ev->object, EFL_LOOP_CLASS), eina_value_int_init(0));
}

static void
_exe_in_thread_main(void *data, const Efl_Event *ev)
{
   Eo *exe;

   exe = efl_add(EFL_EXE_CLASS, ev->object,
                 efl_core_command_line_command_string_set(efl_added, PRINT_HELLO_COMMAND),
                 efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDOUT),
                 efl_event_callback_add(efl_added, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                                        _exe_data, data),
                 efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                        _exe_in_thread_exited, data));
   if (!efl_task_run(exe)) efl_loop_quit(ev->object, eina_value_int_init(1));
}

static void
_exe_thread_exited(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   efl_loop_quit(efl_main_loop_get(), eina_value_int_init(0));
}

/* The loop of a thread can run a program as the main loop does. */
EFL_START_TEST(efl_exe_test_in_a_thread)
{
   Exe_Run run = { eina_strbuf_new(), -1, -1, EINA_FALSE };
   Eo *thread;

   thread = efl_add(EFL_THREAD_CLASS, efl_main_loop_get(),
                    efl_event_callback_add(efl_added, EFL_LOOP_EVENT_ARGUMENTS,
                                           _exe_in_thread_main, &run),
                    efl_event_callback_add(efl_added, EFL_TASK_EVENT_EXIT,
                                           _exe_thread_exited, NULL));
   ck_assert(efl_task_run(thread));
   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_int_eq(run.exit_code, 0);
   ck_assert_str_eq(eina_strbuf_string_get(run.collected), PRINT_HELLO_OUTPUT);
   eina_strbuf_free(run.collected);
}
EFL_END_TEST

#ifdef _WIN32
/* A shell would keep a backslash in front of the apostrophe. */
EFL_START_TEST(efl_exe_test_argument_with_apostrophe)
{
   const char *arguments[] = { "it's", "100%" };

   _exe_arguments_check(arguments, EINA_C_ARRAY_LENGTH(arguments));
}
EFL_END_TEST

/* Paths are written with backslashes here, and do not have to double them. */
EFL_START_TEST(efl_exe_test_string_with_backslashes)
{
   Exe_Run run = { eina_strbuf_new(), -1, -1, EINA_FALSE };

   _exe_run(&run, EXE_CHILD" args C:\\dir\\file 'C:\\a dir\\' \"C:\\b dir\\f\" d\\ e",
            EFL_TASK_FLAGS_USE_STDOUT);
   efl_loop_begin(efl_main_loop_get());

   ck_assert(run.exited);
   ck_assert_str_eq(eina_strbuf_string_get(run.collected),
                    "[C:\\dir\\file]\n[C:\\a dir\\]\n[C:\\b dir\\f]\n[d e]\n");
   eina_strbuf_free(run.collected);
}
EFL_END_TEST

/* cmd.exe would run what comes after the quote. */
EFL_START_TEST(efl_exe_test_batch_file_refuses_quotes)
{
   Eo *exe;

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added,
                    "something.bat '\"&echo injected'"));
   ck_assert(!efl_task_run(exe));
   efl_del(exe);
}
EFL_END_TEST

EFL_START_TEST(efl_exe_test_missing_program)
{
   Eo *exe;

   exe = efl_add(EFL_EXE_CLASS, efl_main_loop_get(),
                 efl_core_command_line_command_string_set(efl_added, "no_such_program_here"),
                 efl_task_flags_set(efl_added, EFL_TASK_FLAGS_USE_STDIN |
                                               EFL_TASK_FLAGS_USE_STDOUT));
   ck_assert(!efl_task_run(exe));
   ck_assert_int_eq(efl_exe_pid_get(exe), 0);
   efl_del(exe);
}
EFL_END_TEST
#endif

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
   tcase_add_test(tc, efl_exe_test_arguments);
   tcase_add_test(tc, efl_exe_test_exit_code);
   tcase_add_test(tc, efl_exe_test_killed);
   tcase_add_test(tc, efl_exe_test_copies_input_to_output);
   tcase_add_test(tc, efl_exe_test_input_outlives_the_exe);
   tcase_add_test(tc, efl_exe_test_in_a_thread);
#ifdef _WIN32
   tcase_add_test(tc, efl_exe_test_argument_with_apostrophe);
   tcase_add_test(tc, efl_exe_test_string_with_backslashes);
   tcase_add_test(tc, efl_exe_test_batch_file_refuses_quotes);
   tcase_add_test(tc, efl_exe_test_missing_program);
#else
   tcase_add_test(tc, efl_exe_test_deleted_while_running);
   tcase_add_test(tc, efl_exe_test_closed_and_deleted_while_running);
#endif
}
