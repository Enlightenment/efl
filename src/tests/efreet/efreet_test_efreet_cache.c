#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/stat.h>

#include <Efreet.h>

#include "efreet_suite.h"


EFL_START_TEST(efreet_test_efreet_cache_init)
{
   /* FIXME: this should maybe do something? */
}
EFL_END_TEST

#ifndef _WIN32
/* A builder program works for efreetd and must never start one: a daemon
 * that cannot serve its socket leaves, and the builders it started would
 * start a daemon again, which starts builders, without end. */
EFL_START_TEST(efreet_test_efreet_cache_builders_start_no_daemon)
{
   static const char *programs[] = {
      "efreet_desktop_cache_create",
      "efreet_icon_cache_create",
      "efreet_mime_cache_create"
   };
   char socket_path[PATH_MAX];
   char cmd[PATH_MAX * 2];
   char *old_runtime_dir;
   Eina_Tmpstr *runtime_dir;
   struct stat st;
   unsigned int i;
   int j;

   ck_assert(eina_file_mkdtemp("efreet_builders_XXXXXX", &runtime_dir));
   old_runtime_dir = eina_strdup(getenv("XDG_RUNTIME_DIR"));
   setenv("XDG_RUNTIME_DIR", runtime_dir, 1);
   snprintf(socket_path, sizeof(socket_path), "%s/.ecore/efreetd/0", runtime_dir);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(programs); i++)
     {
        snprintf(cmd, sizeof(cmd), "%s/../../bin/efreet/%s -h > /dev/null",
                 TESTS_BUILD_DIR, programs[i]);
        ck_assert_int_eq(system(cmd), 0);
     }
   /* a daemon serves its socket a few milliseconds after it was started */
   for (j = 0; (j < 20) && (stat(socket_path, &st) != 0); j++)
     usleep(50000);

   if (old_runtime_dir) setenv("XDG_RUNTIME_DIR", old_runtime_dir, 1);
   else unsetenv("XDG_RUNTIME_DIR");
   free(old_runtime_dir);

   ck_assert_int_ne(stat(socket_path, &st), 0);
   rmdir(runtime_dir);
   eina_tmpstr_del(runtime_dir);
}
EFL_END_TEST
#endif

void efreet_test_efreet_cache(TCase *tc)
{
   tcase_add_test(tc, efreet_test_efreet_cache_init);
#ifndef _WIN32
   tcase_add_test(tc, efreet_test_efreet_cache_builders_start_no_daemon);
#endif
}
