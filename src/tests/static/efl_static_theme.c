#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <Elementary.h>

#define EMBEDDED_NAME "elementary:themes/default.edj"

static int
_finish(const char *root, const char *what, Eina_Bool started)
{
   char cmd[600];

   if (started) elm_shutdown();
   snprintf(cmd, sizeof(cmd), "rm -rf '%s'", root);
   if (system(cmd)) printf("check:cleanup:fail\n");
   if (what) printf("check:%s:fail\n", what);
   return what ? 1 : 0;
}

/* usage: efl_static_theme (embedded|home|installed) <default.edj>
 *
 * Starts with an empty home and an empty data directory, then looks the
 * button of the default theme up. With "home" a default.edj is first put in
 * the user themes directory of the home, with "installed" in the themes
 * directory of the Elementary data directory. Either must win over the
 * embedded one.
 */
int
main(int argc, char **argv)
{
   char root[] = "/tmp/efl-static-theme-XXXXXX";
   char dir[512];
   char expected[512];
   const char *found;

   if (argc != 3)
     {
        printf("check:usage:fail\n");
        return 1;
     }
   if (!mkdtemp(root)) return 1;

   snprintf(dir, sizeof(dir), "%s/data", root);
   if (mkdir(dir, 0700)) return _finish(root, "mkdir-data", EINA_FALSE);
   setenv("ELM_DATA_DIR", dir, 1);
   snprintf(dir, sizeof(dir), "%s/home", root);
   if (mkdir(dir, 0700)) return _finish(root, "mkdir-home", EINA_FALSE);
   setenv("HOME", dir, 1);
   setenv("ELM_ENGINE", "buffer", 1);

   snprintf(expected, sizeof(expected), "%s", EMBEDDED_NAME);
   if (!strcmp(argv[1], "home"))
     {
        snprintf(dir, sizeof(dir), "%s/home/.elementary", root);
        if (mkdir(dir, 0700)) return _finish(root, "mkdir-user", EINA_FALSE);
        snprintf(dir, sizeof(dir), "%s/home/.elementary/themes", root);
        if (mkdir(dir, 0700)) return _finish(root, "mkdir-user", EINA_FALSE);
        snprintf(expected, sizeof(expected), "%s/default.edj", dir);
     }
   else if (!strcmp(argv[1], "installed"))
     {
        snprintf(dir, sizeof(dir), "%s/data/themes", root);
        if (mkdir(dir, 0700)) return _finish(root, "mkdir-themes", EINA_FALSE);
        snprintf(expected, sizeof(expected), "%s/default.edj", dir);
     }
   if (strcmp(expected, EMBEDDED_NAME) &&
       !eina_file_copy(argv[2], expected, EINA_FILE_COPY_DATA, NULL, NULL))
     return _finish(root, "copy-theme", EINA_FALSE);

   if (elm_init(argc, argv) <= 0) return _finish(root, "init", EINA_FALSE);
   found = elm_theme_group_path_find(NULL, "elm/button/base/default");
   printf("theme:%s\n", found ? found : "(none)");
   if (!found) return _finish(root, "find", EINA_TRUE);
   if (strcmp(found, expected)) return _finish(root, "which", EINA_TRUE);

   _finish(root, NULL, EINA_TRUE);
   printf("check:theme-%s:ok\n", argv[1]);
   return 0;
}
