#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>

#ifdef _WIN32
# include <evil_private.h> /* mkdir */
#endif

#include "eio_suite.h"
#include "eio_test_common.h"

#ifndef O_BINARY
# define O_BINARY 0
#endif

static const char *good_dirs[] =
     {
        "eio_file_ls_simple_dir",
        "b."
     };

unsigned int default_rights = DEFAULT_RIGHTS;

const char *files[] =
     {
        ".hidden_file",
        "~$b@:-*$a!{}",
        "$b$a",
        "normal_file"
     };

Eina_Tmpstr*
get_full_path(const char* tmpdirname, const char* filename)
{
    char full_path[PATH_MAX] = "";
    eina_str_join(full_path, sizeof(full_path), '/', tmpdirname, filename);
    return eina_tmpstr_add(full_path);
}

Eina_Tmpstr*
get_eio_test_file_tmp_dir()
{
   Eina_Tmpstr *tmp_dir;

   Eina_Bool created = eina_file_mkdtemp("EioFileTestXXXXXX", &tmp_dir);

   if (!created)
     {
        return NULL;
     }

   return tmp_dir;
}

Eina_Tmpstr*
create_test_dirs(Eina_Tmpstr *test_dirname)
{
   int i, fd;
   int count = sizeof(good_dirs) / sizeof(const char *);
   fail_if(test_dirname == NULL);

   for (i = 0; i != count; ++i)
     {
        Eina_Tmpstr *dirname = get_full_path(test_dirname, good_dirs[i]);
        fail_if(mkdir(dirname, default_rights) != 0);
        eina_tmpstr_del(dirname);
     }
   count = sizeof(files) / sizeof(const char *);
   for (i = 0; i != count; ++i)
     {
        Eina_Tmpstr *filename = get_full_path(test_dirname, files[i]);
        fd = open(filename, O_RDWR | O_BINARY | O_CREAT, default_rights);
        fail_if(fd < 0);
        fail_if(close(fd) != 0);
        eina_tmpstr_del(filename);
     }
   Eina_Tmpstr *nested_dirname = get_full_path(test_dirname, good_dirs[0]);
   for (i = 0; i != count; ++i)
     {
        Eina_Tmpstr *filename = get_full_path(nested_dirname, files[i]);
        fd = open(filename, O_RDWR | O_BINARY | O_CREAT, default_rights);
        fail_if(fd < 0);
        fail_if(close(fd) != 0);
        eina_tmpstr_del(filename);
     }
   return nested_dirname;
}

unsigned int
eio_test_rights_expected(unsigned int rights, Eina_Bool is_dir EINA_UNUSED)
{
#ifdef _WIN32
   if (is_dir) return 0777;
   return (rights & S_IWUSR) ? 0666 : 0444;
#else
   return rights;
#endif
}

void
eio_test_dir_mtime_bump(const char *dir)
{
#ifndef _WIN32
   struct stat st;
   struct timespec times[2];

   ck_assert_int_eq(stat(dir, &st), 0);
   times[0] = st.st_atim;
   times[1] = st.st_mtim;
   times[1].tv_sec += 10;
   ck_assert_int_eq(utimensat(AT_FDCWD, dir, times, 0), 0);
#else
   ULARGE_INTEGER mtime;
   FILETIME ft;
   HANDLE h;

   h = CreateFileA(dir, FILE_READ_ATTRIBUTES | FILE_WRITE_ATTRIBUTES,
                   FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                   NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
   ck_assert(h != INVALID_HANDLE_VALUE);
   ck_assert(GetFileTime(h, NULL, NULL, &ft));
   mtime.LowPart = ft.dwLowDateTime;
   mtime.HighPart = ft.dwHighDateTime;
   mtime.QuadPart += 10 * 10000000ULL; /* in units of 100 ns */
   ft.dwLowDateTime = mtime.LowPart;
   ft.dwHighDateTime = mtime.HighPart;
   ck_assert(SetFileTime(h, NULL, NULL, &ft));
   CloseHandle(h);
#endif
}
