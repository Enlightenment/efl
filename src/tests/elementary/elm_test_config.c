#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Elementary.h>
#if defined(HAVE_FORK) && defined(HAVE_SYS_WAIT_H) && defined(__linux__)
# define ELM_TEST_CONFIG_FALLBACK 1
# include <dirent.h>
# include <sys/wait.h>
# include <unistd.h>
#endif
#include "elm_suite.h"
#include "suite_helpers.h"

EFL_START_TEST(elm_config_profiles)
{
   const char *dir, *profile;

   profile = elm_config_profile_get();
   fail_if(!profile);
   dir = elm_config_profile_dir_get(profile, EINA_TRUE);
   ck_assert(dir);
   elm_config_profile_dir_free(dir);

   dir = elm_config_profile_dir_get(profile, EINA_FALSE);
   ck_assert(dir);
   elm_config_profile_dir_free(dir);
}
EFL_END_TEST

#ifdef ELM_TEST_CONFIG_FALLBACK
static int
_elm_config_tmp_leftovers_count(void)
{
   struct dirent *de;
   DIR *dir;
   int count = 0;

   dir = opendir(eina_environment_tmp_get());
   ck_assert(dir);
   while ((de = readdir(dir)))
     {
        if (!strncmp(de->d_name, "elementary_config", 17))
          count++;
     }
   closedir(dir);
   return count;
}

/* Runs inside the child process started by elm_config_fallback_without_files,
 * which has its own HOME, TMPDIR and ELM_DATA_DIR, all empty. */
static void
_elm_config_fallback_check(void)
{
   char *argv[] = { "exe" };

   /* Loading the fallback config logs an error, which would abort the test. */
   fail_on_errors_teardown();
   while (elm_shutdown() > 0)
     {
     }
   unsetenv("EFL_RUN_IN_TREE");
   ck_assert_int_eq(elm_init(1, argv), 1);

   ck_assert(elm_config_scale_get() > 0);
   ck_assert_int_eq(_elm_config_tmp_leftovers_count(), 0);
}

/* Starts the suite again as a child process with HOME, TMPDIR and
 * ELM_DATA_DIR in root, and returns its wait status, or -1 on failure.
 * The test runs in a child process: the fallback is only taken when no user
 * or system config is found, and the cached HOME, TMPDIR and in-tree data
 * directory of the suite process cannot be changed once it is running.
 * /proc/self/exe is how the suite finds its own binary. */
static int
_elm_config_child_run(const char *root)
{
   char exe[PATH_MAX];
   char home[PATH_MAX], data[PATH_MAX], tmp[PATH_MAX];
   char *argv[] = { exe, "elm_config", NULL };
   ssize_t len;
   pid_t pid;
   int status = -1;

   snprintf(home, sizeof(home), "%s/home", root);
   snprintf(data, sizeof(data), "%s/data", root);
   snprintf(tmp, sizeof(tmp), "%s/tmp", root);
   if (mkdir(home, 0700) || mkdir(data, 0700) || mkdir(tmp, 0700))
     return -1;
   len = readlink("/proc/self/exe", exe, sizeof(exe) - 1);
   if (len <= 0) return -1;
   exe[len] = 0;

   pid = fork();
   if (pid < 0) return -1;
   if (!pid)
     {
        setenv("HOME", home, 1);
        setenv("TMPDIR", tmp, 1);
        setenv("ELM_DATA_DIR", data, 1);
        setenv("ELM_CONFIG_TEST_CHILD", "1", 1);
        setenv("CK_FORK", "yes", 1);
        execv(exe, argv);
        _exit(127);
     }
   if (waitpid(pid, &status, 0) < 0) return -1;
   return status;
}

EFL_START_TEST(elm_config_fallback_without_files)
{
   char root_tmpl[PATH_MAX];
   const char *root;
   int status;

   if (getenv("ELM_CONFIG_TEST_CHILD"))
     {
        _elm_config_fallback_check();
        return;
     }

   snprintf(root_tmpl, sizeof(root_tmpl), "%s/elm_cfg_XXXXXX",
            eina_environment_tmp_get());
   root = mkdtemp(root_tmpl);
   ck_assert(root);
   status = _elm_config_child_run(root);
   ecore_file_recursive_rm(root);
   ck_assert(status != -1);
   ck_assert(WIFEXITED(status));
   ck_assert_int_eq(WEXITSTATUS(status), 0);
}
EFL_END_TEST
#endif

void elm_test_config(TCase *tc)
{
   tcase_add_test(tc, elm_config_profiles);
#ifdef ELM_TEST_CONFIG_FALLBACK
   tcase_add_test(tc, elm_config_fallback_without_files);
#endif
}
