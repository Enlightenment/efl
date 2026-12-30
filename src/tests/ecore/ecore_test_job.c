#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <string.h>
#ifndef _WIN32
# include <fcntl.h>
# include <signal.h>
# include <unistd.h>
#endif

#ifdef __GLIBC__
# include <dlfcn.h>
#endif

#include <Ecore.h>
#include "ecore_suite.h"

static void
_ecore_quit(void *data)
{
   Eina_Bool *bob = data;

   *bob = EINA_TRUE;
   ecore_main_loop_quit();
}

EFL_START_TEST(ecore_test_job)
{
   Eina_Bool bob = EINA_FALSE;
   Ecore_Job *job;

   job = ecore_job_add(&_ecore_quit, &bob);
   fail_if(!job);

   ecore_main_loop_begin();

   fail_if(bob != EINA_TRUE);
}
EFL_END_TEST

#ifndef _WIN32
#define NUM_SIGNALS 2000
/* A signal that finds no room in the signal pipes is lost. Five pipes of
 * one page, the smallest the kernel gives a user who holds many, take 150.
 * A batch stays a little under that, so that a stray signal in the pipes,
 * such as a SIGCHLD, loses none of them. */
#define SIGNAL_BATCH 145

static int _signals_raised = 0;

# if defined(__GLIBC__) && defined(F_SETPIPE_SZ)
static Eina_Bool _pipes_small = EINA_FALSE;

/* Defined for the libraries to find it first: they take it from the test. */
__attribute__((visibility("default"))) int
pipe(int fd[2])
{
   static int (*real)(int fd[2]) = NULL;
   int ret;

   if (!real) real = dlsym(RTLD_NEXT, "pipe");
   ret = real(fd);
   if ((!ret) && _pipes_small) fcntl(fd[1], F_SETPIPE_SZ, 1);
   return ret;
}
# endif

/* Makes the signal pipes anew, one page each. */
static void
_signal_pipes_shrink(void)
{
# if defined(__GLIBC__) && defined(F_SETPIPE_SZ)
   ecore_suite_timeout_disarm();
   ck_assert_int_eq(ecore_shutdown(), 0);
   _pipes_small = EINA_TRUE;
   ck_assert_int_eq(ecore_init(), 1);
   _pipes_small = EINA_FALSE;
# endif
}

static void
_ecore_signal_job(void *data EINA_UNUSED)
{
   unsigned int i;

   for (i = 0; (i < SIGNAL_BATCH) && (_signals_raised < NUM_SIGNALS); i++)
     {
        _signals_raised++;
        raise(SIGUSR2);
     }
}

static Eina_Bool
_signal_cb(void *data, int t EINA_UNUSED, void *ev EINA_UNUSED)
{
   int *called = data;
   (*called)++;
   if (*called == NUM_SIGNALS) ecore_main_loop_quit();
   else if (*called == _signals_raised) ecore_job_add(_ecore_signal_job, NULL);
   return ECORE_CALLBACK_RENEW;
}

# if defined(__GLIBC__) && defined(F_SETPIPE_SZ)
#  define SIGNALS_OVER 3000

static volatile sig_atomic_t _in_raise = 0;
static int _logs_in_handler = 0;
static unsigned int _signals_lost = 0;

static void
_signal_log_cb(const Eina_Log_Domain *d, Eina_Log_Level level,
               const char *file, const char *fnc, int line,
               const char *fmt, void *data EINA_UNUSED, va_list args)
{
   unsigned int lost;
   va_list copy;
   char msg[256];

   if (_in_raise)
     {
        _logs_in_handler++;
        return;
     }
   if (strstr(file, "ecore_signal.c"))
     {
        va_copy(copy, args);
        vsnprintf(msg, sizeof(msg), fmt, copy);
        va_end(copy);
        if (sscanf(msg, "%u signals lost", &lost) == 1) _signals_lost += lost;
        return;
     }
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, NULL, args);
}

static Eina_Bool
_signal_count_cb(void *data, int t EINA_UNUSED, void *ev EINA_UNUSED)
{
   int *called = data;

   (*called)++;
   return ECORE_CALLBACK_RENEW;
}

static void
_signal_overflow_job(void *data EINA_UNUSED)
{
   int i;

   for (i = 0; i < SIGNALS_OVER; i++)
     {
        _in_raise = 1;
        raise(SIGUSR2);
        _in_raise = 0;
     }
}

static Eina_Bool
_signal_quit_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* A signal handler cannot log: the signals that found no room in the
 * signal pipes are told by the main loop. */
EFL_START_TEST(ecore_test_job_signal_lost)
{
   int called = 0;

   _signal_pipes_shrink();
   eina_log_print_cb_set(_signal_log_cb, NULL);
   ecore_job_add(_signal_overflow_job, NULL);
   ecore_event_handler_add(ECORE_EVENT_SIGNAL_USER, _signal_count_cb, &called);
   ecore_timer_add(0.5, _signal_quit_cb, NULL);

   ecore_main_loop_begin();
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   ck_assert_int_eq(_logs_in_handler, 0);
   ck_assert_int_gt(called, 0);
   ck_assert_int_gt(_signals_lost, 0);
   ck_assert_int_eq(called + _signals_lost, SIGNALS_OVER);
}
EFL_END_TEST
# endif

EFL_START_TEST(ecore_test_job_signal)
{
   int called = 0;

   _signal_pipes_shrink();
   _signals_raised = 0;
   ecore_job_add(_ecore_signal_job, NULL);
   ecore_event_handler_add(ECORE_EVENT_SIGNAL_USER, _signal_cb, &called);

   ecore_main_loop_begin();
   ck_assert_int_eq(called, NUM_SIGNALS);
}
EFL_END_TEST
#endif

void ecore_test_ecore_job(TCase *tc)
{
   tcase_add_test(tc, ecore_test_job);
#ifndef _WIN32
   tcase_add_test(tc, ecore_test_job_signal);
# if defined(__GLIBC__) && defined(F_SETPIPE_SZ)
   tcase_add_test(tc, ecore_test_job_signal_lost);
# endif
#endif
}
