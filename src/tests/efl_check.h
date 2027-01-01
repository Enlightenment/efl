#ifndef EFL_CHECK_H
#define EFL_CHECK_H

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h> /* getenv */
#include <stdio.h> /* fprintf, fputs */
#include <string.h> /* strcmp */
#include <unistd.h> /* execvp */
#include <errno.h> /* errno */
#include <sys/time.h>
#include <time.h> /* nanosleep */

#ifdef HAVE_FORK
# ifdef HAVE_SYS_TYPES_H
#  include <sys/types.h>
# endif
# ifdef HAVE_SYS_WAIT_H
#  include <sys/wait.h>
# endif
# include <signal.h>
#endif

#include <Eina.h>
#ifdef HAVE_FORK
# ifdef __cplusplus
extern "C" {
# endif
# include <eina_internal.h>
# ifdef __cplusplus
}
# endif
#endif

#ifndef EINA_UNUSED

# ifdef __GNUC__

#  if __GNUC__ > 3 || (__GNUC__ == 3 && __GNUC_MINOR__ >= 1)
#   define EINA_UNUSED __attribute__ ((__unused__))
#  else
#   define EINA_UNUSED
#  endif
# else
#  define EINA_UNUSED
# endif

#endif

#ifdef HAVE_GETTIMEOFDAY
# if CHECK_MINOR_VERSION >= 11
#  define ENABLE_TIMING_INFO
# endif
#endif

#ifdef __linux__
/* Waits until the thread tid of this process sleeps, as one waiting on a
 * condition or in a poll does. EINA_FALSE when it did not within 10 s. */
static EINA_UNUSED Eina_Bool
efl_test_thread_sleep_wait(int tid)
{
   char path[64], buf[256];
   const char *state;
   FILE *f;
   size_t len;
   int i;

   snprintf(path, sizeof(path), "/proc/self/task/%d/stat", tid);
   for (i = 0; i < 10000; i++)
     {
        f = fopen(path, "r");
        if (!f) return EINA_FALSE;
        len = fread(buf, 1, sizeof(buf) - 1, f);
        fclose(f);
        buf[len] = 0;
        state = strrchr(buf, ')');
        if (state && (state[1] == ' ') && (state[2] == 'S')) return EINA_TRUE;
        usleep(1000);
     }
   return EINA_FALSE;
}
#endif

/* Uncomment this line to print a warning line to stdout for every expected error received.
   Otherwise, expected errors are just silently ignored, greatly reducing the log size.
*/
//#define PRINT_EXPECTED_ERROR

#define DISABLE_ABORT_ON_CRITICAL_START \
   do { \
      int ___val = eina_log_abort_on_critical_get(); \
      eina_log_abort_on_critical_set(0)

#define DISABLE_ABORT_ON_CRITICAL_END \
      eina_log_abort_on_critical_set(___val); \
   } while (0)

#define EXPECT_ERROR_START \
  do { \
      DISABLE_ABORT_ON_CRITICAL_START; \
      Eina_Bool expect_error_start = EINA_FALSE; \
      do { \
        eina_log_print_cb_set(_efl_test_expect_error, &expect_error_start); \
      } while(0)


#define EXPECT_ERROR_END \
    eina_log_print_cb_set(NULL, NULL); \
    ck_assert_int_eq(expect_error_start, EINA_TRUE); \
    DISABLE_ABORT_ON_CRITICAL_END; \
  } while(0)

typedef struct _Efl_Test_Case Efl_Test_Case;
struct _Efl_Test_Case
{
   const char *test_case;
   void (*build)(TCase *tc);
};

#ifdef HAVE_FORK
static int timeout_pid = 0;
#endif

EINA_UNUSED static void
_efl_test_expect_error(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level, const char *file EINA_UNUSED, const char *fnc, int line EINA_UNUSED, const char *fmt EINA_UNUSED, void *data, va_list args EINA_UNUSED)
{
   Eina_Bool *error = (Eina_Bool*) data;
   if (level == EINA_LOG_LEVEL_ERR) *error = EINA_TRUE;
#ifdef PRINT_EXPECTED_ERROR
   printf("EXPECTED ERROR %s\n", fnc);
#else
   (void)fnc;
#endif
}

static void
_efl_tests_list(const Efl_Test_Case *etc)
{
   const Efl_Test_Case *itr = etc;
      fputs("Available Test Cases:\n", stderr);
   for (; itr->test_case; itr++)
      fprintf(stderr, "\t%s\n", itr->test_case);
}

EINA_UNUSED static int
_efl_test_option_disp(int argc, char **argv, const Efl_Test_Case *etc)
{
   int i;

   for (i = 1; i < argc; i++)
     {
        if ((strcmp(argv[i], "-h") == 0) ||
            (strcmp(argv[i], "--help") == 0))
          {
             fprintf(stderr, "Usage: %s [options] [test_case1 .. [test_caseN]]\n",
                     argv[0]);
             fprintf(stderr, " -l\t--list\t\tList all tests case.\n");
             fprintf(stderr, " \t--valgrind\tRun the tests under valgrind.\n");
             fprintf(stderr, "\nNote that CK_RUN_CASE=test_case does also filter which tests are run\n");
             return 0;
          }
        else if ((strcmp(argv[i], "-l") == 0) ||
                 (strcmp(argv[i], "--list") == 0))
          {
             _efl_tests_list(etc);
             return 0;
          }
        else if (strcmp(argv[i], "--valgrind") == 0)
          {
             const char ** nav = (const char **) alloca(sizeof(char*) * (argc + 3));
             int j, k;

             nav[0] = "valgrind";
             nav[1] = "--trace-children=yes";
             for (j = 0, k = 2; j < argc; j++)
               {
                  if (i == j) continue ; // Remove --valgrind
                  nav[k++] = argv[j];
               }

             nav[k] = NULL;
             execvp("valgrind", (char**) nav);
             fprintf(stderr, "Failed to execute valgrind due to '%s'\n", strerror(errno));
             return 0;
          }
     }

   return 1;
}

static int
_efl_test_use(int argc, const char **argv, const char *test_case)
{
   if (argc < 1)
     return 1;

   for (; argc > 0; argc--, argv++)
     if (strcasecmp(test_case, *argv) == 0)
       return 1;
   return 0;
}

#ifdef HAVE_FORK
/* fork() as an eina user must do it: the locks of eina are held across it and
 * handed over to the child. */
static EINA_UNUSED pid_t
efl_test_fork_eina(void)
{
   pid_t pid;

   eina_fork_prepare();
   pid = fork();
   if (pid) eina_fork_parent();
   else eina_fork_child();
   return pid;
}

#define EFL_TEST_FORK_CHILD_TIMEOUT_MS 5000

/* Steps a child reports with efl_test_fork_step_write(), '1' to '9' on
 * the wire; any other byte is its verdict ('K' is good). */
#define EFL_TEST_FORK_STEP_MAX 9

/* How a forked child ended, filled by efl_test_fork_verdict_read_end()
 * and efl_test_fork_child_reap(). */
typedef struct _Efl_Test_Fork_End
{
   char where[128];       /* /proc state, wchan and syscall when killed */
   int status;            /* waitpid() status, once reaped */
   unsigned char step;    /* last step reported, 0 if none */
   char verdict;          /* verdict byte, 0 if none came */
   Eina_Bool closed : 1;  /* the pipe closed with no verdict */
   Eina_Bool killed : 1;  /* SIGKILL sent: no verdict or no exit in time */
} Efl_Test_Fork_End;

static EINA_UNUSED long long
_efl_test_fork_now_ms(void)
{
   struct timespec now;

   clock_gettime(CLOCK_MONOTONIC, &now);
   return ((long long)now.tv_sec * 1000) + (now.tv_nsec / 1000000);
}

/* Reads step bytes, then the verdict, from the non blocking pipe of a
 * forked child, for up to EFL_TEST_FORK_CHILD_TIMEOUT_MS. @p end may be
 * NULL. Returns verdict == 'K'. */
static EINA_UNUSED Eina_Bool
efl_test_fork_verdict_read_end(int fd, Efl_Test_Fork_End *end)
{
   struct timespec pause = { 0, 1000 * 1000 };
   Efl_Test_Fork_End local;
   long long deadline;

   if (!end) end = &local;
   memset(end, 0, sizeof(*end));
   deadline = _efl_test_fork_now_ms() + EFL_TEST_FORK_CHILD_TIMEOUT_MS;
   while (_efl_test_fork_now_ms() < deadline)
     {
        char byte;
        ssize_t n = read(fd, &byte, 1);

        if ((n == 1) && (byte >= '1') && (byte <= ('0' + EFL_TEST_FORK_STEP_MAX)))
          {
             end->step = byte - '0';
             continue;
          }
        if (n == 1)
          {
             end->verdict = byte;
             return byte == 'K';
          }
        if ((n == 0) || ((n < 0) && (errno != EAGAIN)))
          {
             end->closed = EINA_TRUE;
             return EINA_FALSE;
          }
        nanosleep(&pause, NULL);
     }
   return EINA_FALSE;
}

/* Reads the one byte verdict ('K' is good) a forked child writes to a
 * non blocking pipe, giving it EFL_TEST_FORK_CHILD_TIMEOUT_MS. */
static EINA_UNUSED Eina_Bool
efl_test_fork_verdict_read(int fd)
{
   return efl_test_fork_verdict_read_end(fd, NULL);
}

static int
_efl_test_fork_has(SRunner *sr)
{
   if (srunner_fork_status(sr) == CK_FORK)
     return 1;
   else if (srunner_fork_status(sr) == CK_NOFORK)
     return 0;
   else if (srunner_fork_status(sr) == CK_FORK_GETENV)
     {
        char *res;

        res = getenv("CK_FORK");
        if (res && (strcmp(res, "no") == 0))
          return 0;
        else
          return 1;
     }

   /* should never get there */
   return 0;
}
#endif

#ifdef ENABLE_TIMING_INFO
EINA_UNUSED static double _timing_start_time;

static int
_timing_enabled(void)
{
   const char *lc = getenv("TIMING_ENABLED");
   return !!lc;
}

static double
_timing_time_get(void)
{
   struct timeval timev;

   gettimeofday(&timev, NULL);
   return (double)timev.tv_sec + (((double)timev.tv_usec) / 1000000);
}

EINA_UNUSED static void
_timing_start(void)
{
   if (_timing_enabled())
     _timing_start_time = _timing_time_get();
}

EINA_UNUSED static void
_timing_end(void)
{
   double diff;
   static int thres_set = 0;
   static double thres = 0;

   if (!_timing_enabled()) return;
   if (!thres_set)
     {
        const char *env = getenv("TIME_DIFF_THRESHOLD");

        if (env)
          {
             thres = strtod(env, NULL);
             if (thres > 0)
               thres_set = 1;
          }
        if (!thres_set)
          thres = 0.0001;
        thres_set = 1;
     }
   diff = _timing_time_get() - _timing_start_time;

   if (diff > thres)
     printf("TIME %s: %.5g\n", tcase_name(), diff);
}

# define EFL_START_TEST(TEST_NAME) \
  START_TEST(TEST_NAME) \
  { \
  _timing_start();

# define EFL_END_TEST \
  _timing_end(); \
  } \
  END_TEST

#else
# define EFL_START_TEST(TEST_NAME) START_TEST(TEST_NAME)
# define EFL_END_TEST END_TEST

#endif

static char srunner_xml_buf[4096];

static int
_efl_suite_run_end(SRunner *sr, const char *name)
{
   int failed_count;

   if (name)
     {
        char *n = strdup(name);
        char *p;

        for (p = n; p[0]; p++)
          {
             switch (p[0])
               {
                case ' ':
                case '/':
                case '\\':
                case ';':
                  p[0] = '_';
                  break;
               }
          }
        snprintf(srunner_xml_buf, sizeof(srunner_xml_buf), TESTS_BUILD_DIR "/check-results-%s.xml", n);
        srunner_set_xml(sr, srunner_xml_buf);
        free(n);
     }
   else
     srunner_set_xml(sr, TESTS_BUILD_DIR "/check-results.xml");
   srunner_run_all(sr, CK_ENV);
   failed_count = srunner_ntests_failed(sr);
   srunner_free(sr);
   return failed_count;
}

#ifdef HAVE_FORK
static EINA_UNUSED Eina_Hash *fork_map;

EINA_UNUSED static int
_efl_suite_wait_on_fork(int *num_forks, Eina_Bool *timeout)
{
   int status = 0, ret, pid;

   /* Any child, not any child in this process group: the test-case children
      are put in groups of their own so that the failsafe can kill the whole
      of one, and waitpid(0, ...) would no longer see them. A suite can have
      other children, such as a display server: their end is not that of a
      test case. */
   do
     {
        pid = waitpid(-1, &status, 0);
     }
   while ((pid > 0) && (pid != timeout_pid) && !eina_hash_find(fork_map, &pid));
   if (WIFEXITED(status))
     ret = WEXITSTATUS(status);
   else
     ret = 1;
   if ((timeout_pid > 0) && (pid == timeout_pid))
     *timeout = EINA_TRUE;
   else if (timeout_pid > 0)
     {
        eina_hash_del_by_key(fork_map, &pid);
        (*num_forks)--;
     }
   return ret;
}
#endif

EINA_UNUSED static int
_efl_suite_build_and_run(int argc, const char **argv, const char *suite_name, const Efl_Test_Case *etc, SFun init, SFun shutdown)
{
   Suite *s;
   SRunner *sr;
   TCase *tc;
   int i, failed_count = 0;
#ifdef HAVE_FORK
   int do_fork;
   int num_forks = 0;
   int can_fork = 0;
   Eina_Bool timeout_reached = EINA_FALSE;
# ifdef ENABLE_TIMING_INFO
   double tcstart = 0.0;
# endif
#endif
#ifdef ENABLE_TIMING_INFO
   double tstart = 0.0;
   int timing;
#endif

#ifdef ENABLE_TIMING_INFO
   timing = _timing_enabled();
   if (timing)
     tstart = _timing_time_get();
#endif

#ifdef HAVE_FORK
# ifdef ENABLE_TIMING_INFO
   if (timing)
     tcstart = tstart;
# endif
#endif

   fflush(stdout);
   s = suite_create(suite_name);
   sr = srunner_create(s);
#ifdef HAVE_FORK
   do_fork = _efl_test_fork_has(sr);
   if (do_fork)
     can_fork = !!etc[1].test_case /* can't parallelize 1 test */;
#endif

   for (i = 0; etc[i].test_case; ++i)
     {
#ifdef HAVE_FORK
        int pid = 0;
#endif

        if (!_efl_test_use(argc, argv, etc[i].test_case))
           continue;
#ifdef HAVE_FORK
        if (do_fork && can_fork)
          {
             if (!timeout_pid)
               {
                  timeout_pid = fork();
                  if (timeout_pid == 0)
                    {
                       int ret = execl(PACKAGE_BUILD_DIR "/src/tests/timeout",
                                       PACKAGE_BUILD_DIR "/src/tests/timeout",
                                       (char *)NULL);
                       if (ret != 0)
                         {
                            fprintf(stderr, "EXECL %s TO RUN TIMEOUT!!!\n", PACKAGE_BUILD_DIR "/src/tests/timeout");
                            perror("EXECL");
                            fflush(stderr);
                            abort();
                         }
                    }
                  else if (timeout_pid < 0)
                    {
                       fprintf(stderr, "FORK TO RUN TIMEOUT TOOL FAILED!!!\n");
                       perror("FORK");
                       fflush(stderr);
                       abort();
                    }
               }
             if (num_forks == eina_cpu_count())
               failed_count += _efl_suite_wait_on_fork(&num_forks, &timeout_reached);
             if (timeout_reached) break;
             pid = fork();
             if (pid > 0)
               {
                  if (!fork_map) fork_map = eina_hash_int32_new(NULL);
                  eina_hash_add(fork_map, &pid, etc[i].test_case);
                  num_forks++;
# ifdef ENABLE_TIMING_INFO
                  if (timing)
                    tcstart = _timing_time_get();
# endif
                  continue;
               }
            else if (pid < 0)
              {
                fprintf(stderr, "FORK TO RUN TIMEOUT TOOL FAILED!!!\n");
                perror("FORK");
                fflush(stderr);
                abort();
              }
            else
              {
                /* A process group of its own. check forks again for every
                   test inside this test case, so the pid the harness holds
                   is not the one that hangs -- killing it on the failsafe
                   path left the grandchild running after the suite had
                   already reported and gone. The group takes all of it. */
                setpgid(0, 0);
              }
          }
#endif

        tc = tcase_create(etc[i].test_case);
        if (init || shutdown)
          tcase_add_checked_fixture(tc, init, shutdown);

#ifdef HAVE_FORK
        /* Long enough that no working test can reach it -- the slowest here
           is seconds, and CK_TIMEOUT_MULTIPLIER stretches this for the
           valgrind and sanitiser runs -- and short enough to be caught
           inside the failsafe below.

           It used to be 0, which is check's "no timeout at all", on the
           grounds that the failsafe would catch anything stuck. It does, but
           only by test case and only after everything else has finished, and
           the process check forked for the hung test is in a process group
           of check's own making, so the failsafe cannot take it with it and
           it is left running after the suite has gone. check can: it knows
           the group because it made it, and it says which test rather than
           which test case. */
        if (do_fork)
          tcase_set_timeout(tc, 120);
#endif

        etc[i].build(tc);
        suite_add_tcase(s, tc);
#ifdef HAVE_FORK
        if (do_fork && (!pid) && can_fork)
          {
             failed_count = _efl_suite_run_end(sr, etc[i].test_case);
             if (failed_count > 255)
               failed_count = 255;
# ifdef ENABLE_TIMING_INFO
             if (timing)
               printf("TC TIME %s: %.5g\n", etc[i].test_case, _timing_time_get() - tcstart);
# endif
             exit(failed_count);
          }
#endif
     }

#ifdef HAVE_FORK
   if (num_forks && (!timeout_reached))
     {
        do
          {
             failed_count += _efl_suite_wait_on_fork(&num_forks, &timeout_reached);
          } while (num_forks && (!timeout_reached));
        if (timeout_reached)
          {
             Eina_Iterator *it;
             Eina_Hash_Tuple *tuple;

             it = eina_hash_iterator_tuple_new(fork_map);
             timeout_pid = 0;
             printf("FAILSAFE TIMEOUT REACHED!\n");
             fflush(stdout);
             /* Named and then killed. Left alone they outlive the suite that
                forked them, and a test run that goes on burning a core after
                it has been reported is the next run's problem. */
             EINA_ITERATOR_FOREACH(it, tuple)
               {
                  int stuck = *((int *) tuple->key);

                  printf("STILL RUNNING: %s\n", (const char *) tuple->data);
                  /* The group, not the pid: see setpgid above. */
                  if (kill(-stuck, SIGKILL) != 0) kill(stuck, SIGKILL);
               }
             fflush(stdout);
             eina_iterator_free(it);
             failed_count++;
          }
     }
   else
#endif
     failed_count = _efl_suite_run_end(sr, NULL);

#ifdef HAVE_FORK
   if (timeout_pid)
     {
        kill(timeout_pid, SIGKILL);
        timeout_pid = 0;
     }
   eina_hash_free(fork_map);
   fork_map = NULL;
#endif

#ifdef ENABLE_TIMING_INFO
   if (timing)
     {
        printf("SUITE TIME(%u) %s: %.5g\n", getpid(), suite_name, _timing_time_get() - tstart);
        fflush(stdout);
     }
#endif
   return failed_count;
}

#define SUITE_INIT(NAME) static void _##NAME##_suite_init(void)
#define SUITE_INIT_FN(NAME) _##NAME##_suite_init
#define SUITE_SHUTDOWN(NAME) static void _##NAME##_suite_shutdown(void)
#define SUITE_SHUTDOWN_FN(NAME) _##NAME##_suite_shutdown

#endif
