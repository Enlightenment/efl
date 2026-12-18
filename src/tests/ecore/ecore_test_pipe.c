#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#ifndef _WIN32
# include <unistd.h>
# include <sys/wait.h>
#endif

#include <Ecore.h>
#include "ecore_suite.h"

static void
_pipe_handler(void *data, void *buf EINA_UNUSED, unsigned int len EINA_UNUSED)
{
   Eina_Bool *bob = data;

   *bob = EINA_TRUE;
   ecore_main_loop_quit();
}

EFL_START_TEST(ecore_test_pipe)
{
   Ecore_Pipe *pipe;
   Eina_Bool bob = EINA_FALSE;

   pipe = ecore_pipe_add(_pipe_handler, &bob);
   fail_if(!pipe);

   ecore_pipe_write(pipe, &bob, sizeof(Eina_Bool));
   ecore_main_loop_begin();
   ck_assert_int_eq(bob, EINA_TRUE);

   bob = EINA_FALSE;
   ecore_pipe_write(pipe, NULL, 0);
   ecore_main_loop_begin();
   ck_assert_int_eq(bob, EINA_TRUE);

   ecore_pipe_del(pipe);
}
EFL_END_TEST

#ifndef _WIN32
static void
_pipe_count_handler(void *data, void *buf EINA_UNUSED, unsigned int len EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

EFL_START_TEST(ecore_test_pipe_fork)
{
   Ecore_Pipe *pipe;
   int count = 0;
   int status = 0;
   pid_t child;

   pipe = ecore_pipe_add(_pipe_count_handler, &count);
   fail_if(!pipe);

   child = fork();
   ck_assert_int_ne(child, -1);
   if (!child)
     {
        ecore_pipe_del(pipe);
        _exit(0);
     }
   ck_assert_int_eq(waitpid(child, &status, 0), child);
   ck_assert_int_eq(status, 0);

   /* the child deleting its copy leaves the pipe of the parent working */
   ecore_pipe_write(pipe, &count, sizeof(int));
   ck_assert_int_eq(ecore_pipe_wait(pipe, 1, 1.0), 1);
   ck_assert_int_eq(count, 1);

   ecore_pipe_del(pipe);
}
EFL_END_TEST
#endif

void ecore_test_ecore_pipe(TCase *tc)
{
   tcase_add_test(tc, ecore_test_pipe);
#ifndef _WIN32
   tcase_add_test(tc, ecore_test_pipe_fork);
#endif
}
