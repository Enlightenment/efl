#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <check.h>

#include "efl_check.h"

/* A suite can have children of its own, such as a display server: the end of
 * one is not the end of a test case. */

EFL_START_TEST(efl_check_passes)
{
}
EFL_END_TEST

/* Ends after the helper did. */
EFL_START_TEST(efl_check_fails_late)
{
   usleep(300000);
   ck_abort_msg("expected: this failure has to be counted");
}
EFL_END_TEST

static void
_passes_test(TCase *tc)
{
   tcase_add_test(tc, efl_check_passes);
}

static void
_fails_late_test(TCase *tc)
{
   tcase_add_test(tc, efl_check_fails_late);
}

static const Efl_Test_Case passing[] = {
   { "First Passes", _passes_test },
   { "Second Passes", _passes_test },
   { NULL, NULL }
};

static const Efl_Test_Case failing[] = {
   { "Passes", _passes_test },
   { "Fails Late", _fails_late_test },
   { NULL, NULL }
};

static int
_failures_with_helper_get(const Efl_Test_Case *etc, int helper_status)
{
   pid_t pid;

   pid = fork();
   if (pid < 0) return -1;
   if (pid == 0) _exit(helper_status);
   return _efl_suite_build_and_run(0, NULL, "Efl_Check", etc, NULL, NULL);
}

int
main(void)
{
   int failed;

   setenv("CK_FORK", "yes", 1);
   eina_init();

   failed = _failures_with_helper_get(passing, 3);
   if (failed != 0)
     {
        fprintf(stderr, "%i failures counted, none expected\n", failed);
        return 1;
     }
   failed = _failures_with_helper_get(failing, 0);
   if (failed != 1)
     {
        fprintf(stderr, "%i failures counted, 1 expected\n", failed);
        return 1;
     }

   eina_shutdown();
   return 0;
}
