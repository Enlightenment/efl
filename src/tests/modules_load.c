/* Loads every module of the build tree with every symbol bound, from a
 * process that links nothing but the C library.
 *
 * A module that calls a library it does not link still loads in a test
 * suite or an application that happens to link that library itself, and
 * fails to load everywhere else.  libdrm is the case in point: EFL dlopens
 * it in ecore_drm2, so a module calling it directly cannot be loaded by
 * Enlightenment, while a suite linking gbm, which needs libdrm, does not
 * see it.  Nothing that could provide a missing symbol may be linked here.
 */

#define _XOPEN_SOURCE 700

#include <dlfcn.h>
#include <ftw.h>
#include <stdio.h>
#include <string.h>

static unsigned int _loaded = 0;
static unsigned int _failed = 0;

static int
_module_load(const char *path, const struct stat *st, int type, struct FTW *ftw)
{
   size_t len = strlen(path);
   size_t ext_len = strlen("." MODULE_EXTENSION);
   void *handle;

   (void)st;
   (void)ftw;
   if (type != FTW_F) return 0;
   if ((len <= ext_len) || (strcmp(path + len - ext_len, "." MODULE_EXTENSION)))
     return 0;

   handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
   if (!handle)
     {
        fprintf(stderr, "%s\n", dlerror());
        _failed++;
        return 0;
     }
   dlclose(handle);
   _loaded++;
   return 0;
}

int
main(int argc, char **argv)
{
   int i;

   if (argc < 2)
     {
        fprintf(stderr, "usage: %s <directory of modules>...\n", argv[0]);
        return 1;
     }

   for (i = 1; i < argc; i++)
     {
        if (nftw(argv[i], _module_load, 16, FTW_PHYS))
          {
             perror(argv[i]);
             return 1;
          }
     }

   printf("%u modules loaded, %u failed\n", _loaded, _failed);
   if (!_loaded) return 1;
   return _failed ? 1 : 0;
}
