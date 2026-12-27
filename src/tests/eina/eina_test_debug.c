#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>

#include "eina_suite.h"
#ifndef _WIN32
# include <signal.h>
# include <unistd.h>
# include <sys/wait.h>
#endif
#ifdef SIGPROF
EFL_START_TEST(eina_test_debug_sighandler)
{
   /* ensure this doesn't crash */
   raise(SIGPROF);
}
EFL_END_TEST
#endif

#ifndef _WIN32
static int _churn_stop = 0;

static void *
_thread_noop(void *data EINA_UNUSED, Eina_Thread t EINA_UNUSED)
{
   return NULL;
}

static void *
_thread_churn(void *data EINA_UNUSED, Eina_Thread t EINA_UNUSED)
{
   Eina_Thread th;

   while (!__atomic_load_n(&_churn_stop, __ATOMIC_ACQUIRE))
     {
        if (eina_thread_create(&th, EINA_THREAD_NORMAL, -1, _thread_noop, NULL))
          eina_thread_join(th);
     }
   return NULL;
}

/* Every thread start and exit takes the debug thread lock. A fork while
 * one of them holds it used to leave the child spinning on it forever in
 * eina_debug_fork_reset(). */
EFL_START_TEST(eina_test_debug_fork_reset_while_threads_start)
{
   Eina_Thread churn[8];
   unsigned int i, hung = 0;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(churn); i++)
     fail_if(!eina_thread_create(&churn[i], EINA_THREAD_NORMAL, -1, _thread_churn, NULL));
   for (i = 0; (i < 300) && !hung; i++)
     {
        pid_t child = fork();
        int status, t;

        if (!child)
          {
             eina_debug_fork_reset();
             _exit(0);
          }
        fail_if(child < 0);
        for (t = 0; t < 200; t++)
          {
             if (waitpid(child, &status, WNOHANG) == child) break;
             usleep(5000);
          }
        if (t == 200)
          {
             hung++;
             kill(child, SIGKILL);
             waitpid(child, &status, 0);
          }
     }
   __atomic_store_n(&_churn_stop, 1, __ATOMIC_RELEASE);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(churn); i++)
     eina_thread_join(churn[i]);
   ck_assert_msg(!hung, "a child hung in eina_debug_fork_reset() after %u forks", i);
}
EFL_END_TEST
#endif

void
eina_test_debug(TCase *tc)
{
#ifdef SIGPROF
   if (!eina_streq(getenv("CK_FORK"), "no"))
     tcase_add_test_raise_signal(tc, eina_test_debug_sighandler, SIGPROF);
#endif
#ifndef _WIN32
   tcase_add_test(tc, eina_test_debug_fork_reset_while_threads_start);
#endif
}
