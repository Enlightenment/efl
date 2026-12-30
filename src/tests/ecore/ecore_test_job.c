#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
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
#endif
}
