#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <errno.h>
#include <stdio.h>
#include <unistd.h>
#include <string.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <libgen.h>
#ifndef _WIN32
# include <sys/resource.h>
# include <sys/wait.h>
#endif

#ifdef _WIN32
# include <evil_private.h> /* setenv */
#endif

#include <Eina.h>
#include <Ecore.h>
#include <Ecore_File.h>

#include "ecore_suite.h"

#ifndef O_BINARY
# define O_BINARY 0
#endif

#define MAXSIZE 256

/* Windows knows a program by its extension, not by the rights of its file. */
#ifdef _WIN32
# define EXE_EXT ".exe"
# define PATH_LIST_SEP ";"
#else
# define EXE_EXT ""
# define PATH_LIST_SEP ":"
#endif

void
_writeToFile(const char *filePath, char *text)
{
   FILE *f = fopen(filePath, "rb+");
   if (f == NULL)
     f = fopen(filePath, "wb");
   fail_if(f == NULL);
   fprintf(f, "%s\n", text);
   fclose(f);
}

static char *
get_tmp_dir(void)
{
   Eina_Tmpstr *tmp_dir;
   char *realpath;

   Eina_Bool created = eina_file_mkdtemp("EcoreFileTestXXXXXX", &tmp_dir);
   if (!created) return NULL;

   realpath = ecore_file_realpath(tmp_dir);
   eina_tmpstr_del(tmp_dir);
   return realpath;
}

static char *
get_tmp_file(void)
{
   Eina_Tmpstr *tmp_file;
   char *realpath;

   int fd = eina_file_mkstemp("EcoreFileTestXXXXXX", &tmp_file);
   if (fd < 0) return NULL;
   close(fd);

   realpath = ecore_file_realpath(tmp_file);
   eina_tmpstr_del(tmp_file);
   return realpath;
}

/* The path of a file that does not exist, for a program. */
static char *
get_tmp_exe_path(void)
{
   char *tmp_file, *path;
   size_t size;

   tmp_file = get_tmp_file();
   if (!tmp_file) return NULL;
   if (!ecore_file_remove(tmp_file))
     {
        free(tmp_file);
        return NULL;
     }
   size = strlen(tmp_file) + sizeof(EXE_EXT);
   path = malloc(size);
   if (path) snprintf(path, size, "%s" EXE_EXT, tmp_file);
   free(tmp_file);
   return path;
}

/* Windows does not delete a read-only file. */
static void
_remove_read_only(const char *file)
{
#ifdef _WIN32
   ck_assert(!ecore_file_remove(file));
   ck_assert_int_eq(chmod(file, 0600), 0);
#endif
   ck_assert(ecore_file_remove(file));
}

static void
file_monitor_cb(void *data EINA_UNUSED, Ecore_File_Monitor *em EINA_UNUSED,
                Ecore_File_Event event, const char *path)
{
   switch (event)
     {
        case ECORE_FILE_EVENT_NONE:
        case ECORE_FILE_EVENT_CREATED_FILE:
          fprintf(stderr, "File created in %s", path);
          break;
        case ECORE_FILE_EVENT_DELETED_FILE:
          fprintf(stderr, "File deleted in %s", path);
          break;
        case ECORE_FILE_EVENT_MODIFIED:
          fprintf(stderr, "File modified in %s", path);
          break;
        case ECORE_FILE_EVENT_CLOSED:
          fprintf(stderr, "File closed in %s", path);
          break;
        case ECORE_FILE_EVENT_DELETED_DIRECTORY:
          fprintf(stderr, "Directory deleted in %s", path);
          break;
        case ECORE_FILE_EVENT_CREATED_DIRECTORY:
          fprintf(stderr, "Directory created in %s", path);
          break;
        case ECORE_FILE_EVENT_DELETED_SELF:
          fprintf(stderr, "Path %s deleted", path);
          break;
     }
}

void
completion_cb(void *data EINA_UNUSED, const char *file EINA_UNUSED, int status)
{
   fprintf(stderr, "Done (status: %d)\n", status);
   ecore_main_loop_quit();
}

void
err_completion_cb(void *data, const char *file EINA_UNUSED, int status)
{
   if (data)
     *((int*) data) = status;
   fail_if(status != 1);
   // NOP if called from outside main loop. Keep it here if abort fails and
   // we get called from there.
   ecore_main_loop_quit();
}

int
progress_cb(void *data EINA_UNUSED, const char *file EINA_UNUSED,
            long int dltotal, long int dlnow,
            long int ultotal EINA_UNUSED, long int ulnow EINA_UNUSED)
{
   fprintf(stderr, "Progress: %ld/%ld\n", dlnow, dltotal);
   return ECORE_FILE_PROGRESS_CONTINUE;
}

EFL_START_TEST(ecore_test_ecore_file_init)
{
   int ret;

   ret = ecore_file_init();
   fail_if(ret != 1);

   ret = ecore_file_shutdown();
   fail_if(ret != 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_file_operations)
{
   const char* dirs[] = {"b", "b/c", "b/c/d", "d", 0};
   char *dirs2[] = {"a2", "b2", "c2", 0};
   const char *src_dir, *src_file, *dest_file;
   const char *not_exist_file;
   const char *tmpdir = NULL;
   char *random_text = "This is random test String";
   char *escaped_text = "This\\ is\\ random\\ test\\ String";
   char *exe_cmd = "test.sh --opt1=a --opt2=b";
   char *exe = "test.sh";
   char dir[MAXSIZE] = {'\0'};
   unsigned int ret;
   int fd;
   int i;
   Eina_Bool res;
   Eina_List *list;

   tmpdir = ecore_file_realpath(eina_environment_tmp_get());

   ret = ecore_file_init();
   fail_if(ret != 1);

   src_dir = get_tmp_dir();
   fail_if(!src_dir);

   src_file = get_tmp_file();
   fail_if(!src_file);

   res = ecore_file_exists(src_file);
   fail_if(res != EINA_TRUE);
   res = ecore_file_is_dir(src_file);
   fail_if(res != EINA_FALSE);
   res = ecore_file_remove(src_file);
   fail_if(res != EINA_TRUE);
   res = ecore_file_exists(src_file);
   fail_if(res != EINA_FALSE);

   res = ecore_file_is_dir(src_dir);
   fail_if(res != EINA_TRUE);
   ret = ecore_file_dir_is_empty(src_dir);
   fail_if(ret != 1);
   res = ecore_file_mkdir(src_dir);
   fail_if(res != EINA_FALSE);
   res = ecore_file_remove(src_dir);
   fail_if(res != EINA_TRUE);
   res = ecore_file_is_dir(src_dir);
   fail_if(res != EINA_FALSE);

   src_dir = get_tmp_dir();
   fail_if(!src_dir);
   ret = ecore_file_mksubdirs(src_dir, dirs);
   fail_if(ret != 4);
   list = ecore_file_ls(src_dir);
   fail_if(!list);
   fail_if(eina_list_count(list) != 2);
   res = ecore_file_recursive_rm(src_dir);
   fail_if(res != EINA_TRUE);

   src_dir = get_tmp_dir();
   fail_if(!src_dir);
   snprintf(dir, sizeof(dir), "%s/%s", src_dir, dirs[2]);
   res = ecore_file_mkpath(dir);
   fail_if(res != EINA_TRUE);
   res = ecore_file_recursive_rm(src_dir);
   fail_if(res != EINA_TRUE);

   src_file = get_tmp_file();
   fail_if(!src_file);
   _writeToFile(src_file, random_text);

   ret = ecore_file_size(src_file);
   fail_if(ret != strlen(random_text)+1);
   ret = ecore_file_is_dir(src_file);
   fail_if(ret != EINA_FALSE);

   dest_file = get_tmp_file();
   fail_if(!dest_file);
   res = ecore_file_cp(src_file, dest_file);
   fail_if(res != EINA_TRUE);
   res = ecore_file_exists(dest_file);
   fail_if(res != EINA_TRUE);
   fail_if(ecore_file_size(src_file) != ecore_file_size(dest_file));
   res = ecore_file_remove(dest_file);
   fail_if(res != EINA_TRUE);

   /* On Windows, symlink/readlink are not supported */
#ifndef _WIN32
   res = ecore_file_symlink(src_file, dest_file);
   fail_if(res != EINA_TRUE);
   ck_assert_str_eq(ecore_file_readlink(dest_file), src_file);
   ck_assert_str_eq(ecore_file_realpath(dest_file), src_file);
   res = ecore_file_unlink(dest_file);
   fail_if(res != EINA_TRUE);
#endif

   dest_file = get_tmp_file();
   fail_if(!dest_file);
   res = ecore_file_mv(src_file, dest_file);
   fail_if(res != EINA_TRUE);
   res = ecore_file_exists(dest_file);
   fail_if(res != EINA_TRUE);
   res = ecore_file_exists(src_file);
   fail_if(res != EINA_FALSE);

   ck_assert_str_eq(ecore_file_dir_get(dest_file), tmpdir);
   ck_assert_str_eq(ecore_file_realpath(dest_file), dest_file);
   fail_if(ecore_file_mod_time(dest_file) == 0);
   fail_if(ecore_file_can_read(dest_file) != EINA_TRUE);
   fail_if(ecore_file_can_write(dest_file) != EINA_TRUE);
   fail_if(ecore_file_can_exec(dest_file) != EINA_FALSE);
   fail_if(ecore_file_remove(dest_file) != EINA_TRUE);

   ck_assert_str_eq(ecore_file_app_exe_get(exe_cmd), exe);
   ck_assert_str_eq(ecore_file_escape_name(random_text), escaped_text);
   ck_assert_str_eq(ecore_file_strip_ext(exe), "test");
   res = ecore_file_app_installed(random_text);
   fail_if(res != EINA_FALSE);
   src_file = get_tmp_exe_path();
   fail_if(!src_file);
   fd = open(src_file, O_RDWR | O_BINARY | O_CREAT, 0700);
   fail_if(fd < 0);
   fail_if(close(fd) != 0);
   fail_if(ecore_file_can_exec(src_file) != EINA_TRUE);

   src_dir = get_tmp_dir();
   fail_if(!src_dir);
   snprintf(dir, sizeof(dir), "%s/%s", src_dir, dirs[0]);
   fail_if(ecore_file_mkdir(dir) != EINA_TRUE);

   fail_if(ecore_file_mkdirs(NULL) != -1);
   for (i = 0; i < 3; i++)
     {
        char tmp[PATH_MAX];
        snprintf(tmp, sizeof(tmp), "%s/%s", src_dir, dirs2[i]);
        dirs2[i] = strdup(tmp);
     }
   fail_if(ecore_file_mkdirs((const char **)dirs2) != 3);
   for (i = 0; i < 3; i++)
     free(dirs2[i]);

   fail_if(ecore_file_mksubdirs(src_dir, NULL) != -1);
   fail_if(ecore_file_mksubdirs(NULL, dirs) != -1);
   fail_if(ecore_file_mksubdirs("", dirs) != -1);
   fail_if(ecore_file_mksubdirs(src_file, dirs) != 0);
   fail_if(ecore_file_remove(src_file) != EINA_TRUE);
   fail_if(ecore_file_recursive_rm(src_dir) != EINA_TRUE);

   src_dir = get_tmp_dir();
   fail_if(!src_dir);
   fail_if(ecore_file_rmdir(src_dir) != EINA_TRUE);
   fail_if(ecore_file_dir_is_empty(src_dir) != -1);
   fail_if(ecore_file_ls(src_dir) != NULL);

   not_exist_file = get_tmp_file();
   fail_if(!not_exist_file);
   fail_if(ecore_file_remove(not_exist_file) != EINA_TRUE);
   fail_if(ecore_file_exists(not_exist_file) != EINA_FALSE);
   fail_if(ecore_file_mod_time(not_exist_file) != 0);
   fail_if(ecore_file_size(not_exist_file) != 0);

   ck_assert_str_eq(ecore_file_realpath(NULL), "");
   ck_assert_str_eq(ecore_file_realpath(not_exist_file), "");

   src_file = get_tmp_file();
   fail_if(!src_file);
   fail_if(ecore_file_remove(src_file) != EINA_TRUE);
   fd = open(src_file, O_RDWR | O_BINARY | O_CREAT, 0400);
   fail_if(fd < 0);
   fail_if(close(fd) != 0);
   fail_if(ecore_file_can_read(src_file) != EINA_TRUE);
#if defined(HAVE_GETUID) && defined(HAVE_GETEUID)
   if (getuid() || geteuid())
#endif
     {
        fail_if(ecore_file_can_write(src_file) != EINA_FALSE);
        fail_if(ecore_file_can_exec(src_file) != EINA_FALSE);
     }
   fail_if(ecore_file_cp(src_file, src_file) != EINA_FALSE);
   _remove_read_only(src_file);

   src_file = get_tmp_file();
   fail_if(!src_file);
   fail_if(ecore_file_remove(src_file) != EINA_TRUE);
   fd = open(src_file, O_RDWR | O_BINARY | O_CREAT, 0200);
   fail_if(fd < 0);
   fail_if(close(fd) != 0);
#if defined(HAVE_GETUID) && defined(HAVE_GETEUID)
   if (getuid() || geteuid())
#endif
     {
#ifndef _WIN32 /* where every file can be read */
        fail_if(ecore_file_can_read(src_file) != EINA_FALSE);
#endif
     }
   fail_if(ecore_file_can_exec(src_file) != EINA_FALSE);
   fail_if(ecore_file_can_write(src_file) != EINA_TRUE);
   fail_if(ecore_file_remove(src_file) != EINA_TRUE);

   src_file = get_tmp_exe_path();
   fail_if(!src_file);
   fd = open(src_file, O_RDWR | O_BINARY | O_CREAT, 0100);
   fail_if(fd < 0);
   fail_if(close(fd) != 0);
#if defined(HAVE_GETUID) && defined(HAVE_GETEUID)
   if (getuid() || geteuid())
#endif
     {
#ifndef _WIN32 /* where every file can be read */
        fail_if(ecore_file_can_read(src_file) != EINA_FALSE);
#endif
        fail_if(ecore_file_can_write(src_file) != EINA_FALSE);
     }
   fail_if(ecore_file_can_exec(src_file) != EINA_TRUE);
   _remove_read_only(src_file);

   fail_if(ecore_file_unlink(not_exist_file) != EINA_FALSE);
   fail_if(ecore_file_remove(not_exist_file) != EINA_FALSE);
   fail_if(ecore_file_cp(not_exist_file, "test_file") != EINA_FALSE);
   fail_if(ecore_file_mv(not_exist_file, "test_file") != EINA_FALSE);

   ck_assert_int_eq(chdir(eina_environment_tmp_get()), 0);
   fail_if(ecore_file_mkpath(src_dir) != EINA_TRUE);
   fail_if(ecore_file_rmdir(src_dir) != EINA_TRUE);
   fail_if(ecore_file_mkpath(NULL) != EINA_FALSE);
   fail_if(ecore_file_mkpaths(dirs) != 4);
   for (i = 0; dirs[i]; i++)
     if (ecore_file_is_dir(dirs[i]))
       fail_if(ecore_file_recursive_rm(dirs[i]) != EINA_TRUE);
   fail_if(ecore_file_mkpaths(NULL) != -1);

   fail_if(ecore_file_dir_get(NULL) != NULL);
   fail_if(ecore_file_strip_ext(NULL) != NULL);
   fail_if(ecore_file_escape_name(NULL) != NULL);

   ret = ecore_file_shutdown();
   fail_if(ret != 0);

}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_file_path)
{
   const char *src_dir, *dest_file;
   char *dup_dir, *path, *src_file;
   char listed_file[PATH_MAX];
   unsigned int ret;
   int fd;
   Eina_Bool res;
   Eina_List *list, *l;

   src_file = get_tmp_exe_path();
   fail_if(!src_file);
   fd = open(src_file, O_RDWR | O_BINARY | O_CREAT, 0700);
   fail_if(fd < 0);
   fail_if(close(fd) != 0);
   fail_if(ecore_file_can_exec(src_file) != EINA_TRUE);
   dup_dir = strdup(src_file);
   fail_if(!dup_dir);
   dest_file = basename(dup_dir);
   dup_dir = strdup(src_file);

   src_dir = getenv("PATH");
   fail_if(!src_dir);
   path = malloc(strlen(src_dir) + strlen(dup_dir) + 2);
   snprintf(path, strlen(src_dir) + strlen(dup_dir) + 2, "%s" PATH_LIST_SEP "%s", src_dir, dirname(dup_dir));
   ret = setenv("PATH", path, 1);
   fail_if(ret != 0);
   snprintf(listed_file, sizeof(listed_file), "%s/%s", dup_dir, dest_file);
   free(dup_dir);
   free(path);

   ret = ecore_file_init();

   res = ecore_file_app_installed(dest_file);
   if (!res)
     {
        /* attempt to mitigate cascading failures */
        ret = setenv("PATH", src_dir, 1);
        fail_if(ret != 0);
     }
   fail_if(res != EINA_TRUE);
   res = ecore_file_app_installed(src_file);
   if (!res)
     {
        /* attempt to mitigate cascading failures */
        ret = setenv("PATH", src_dir, 1);
        fail_if(ret != 0);
     }
   fail_if(res != EINA_TRUE);
   list = NULL;
   list = ecore_file_app_list();
   ret = setenv("PATH", src_dir, 1);
   fail_if(ret != 0);
   fd = 0;
   EINA_LIST_FOREACH(list, l, path)
     {
        if (!strcmp(path, listed_file))
          {
             fd = 1;
             break;
          }
     }
   fail_if(fd == 0);
   EINA_LIST_FREE(list, dup_dir)
     free(dup_dir);

   fail_if(ecore_file_remove(src_file) != EINA_TRUE);

   ret = ecore_file_shutdown();
   fail_if(ret != 0);
   free(src_file);
}
EFL_END_TEST

/* A file that is there is replaced, and only by a file that exists. */
EFL_START_TEST(ecore_test_ecore_file_mv_existing)
{
   char *src, *dst;

   ck_assert_int_eq(ecore_file_init(), 1);
   src = get_tmp_file();
   dst = get_tmp_file();
   ck_assert_ptr_ne(src, NULL);
   ck_assert_ptr_ne(dst, NULL);

   _writeToFile(src, "moved");
   ck_assert(ecore_file_mv(src, dst));
   ck_assert(!ecore_file_exists(src));
   ck_assert_int_eq(ecore_file_size(dst), strlen("moved") + 1);

   errno = 0;
   ck_assert(!ecore_file_mv(src, dst));
   ck_assert_int_eq(errno, ENOENT);
   ck_assert(ecore_file_exists(dst));

   ck_assert(ecore_file_remove(dst));
   free(src);
   free(dst);
   ck_assert_int_eq(ecore_file_shutdown(), 0);
}
EFL_END_TEST

/* A file somebody reads is replaced too, and the reader keeps what it mapped. */
EFL_START_TEST(ecore_test_ecore_file_mv_over_open_file)
{
   char *src, *dst;
   Eina_File *file;
   const char *map;

   ck_assert_int_eq(ecore_file_init(), 1);
   src = get_tmp_file();
   dst = get_tmp_file();
   ck_assert_ptr_ne(src, NULL);
   ck_assert_ptr_ne(dst, NULL);

   _writeToFile(src, "moved");
   _writeToFile(dst, "old");
   file = eina_file_open(dst, EINA_FALSE);
   ck_assert_ptr_ne(file, NULL);
   map = eina_file_map_all(file, EINA_FILE_POPULATE);
   ck_assert_ptr_ne(map, NULL);

   ck_assert(ecore_file_mv(src, dst));
   ck_assert(!ecore_file_exists(src));
   ck_assert_int_eq(ecore_file_size(dst), strlen("moved") + 1);
   ck_assert(!strncmp(map, "old", strlen("old")));

   eina_file_map_free(file, (void *)map);
   eina_file_close(file);
   ck_assert(ecore_file_remove(dst));
   free(src);
   free(dst);
   ck_assert_int_eq(ecore_file_shutdown(), 0);
}
EFL_END_TEST

typedef struct
{
   const char *name;
   Eina_Bool created;
} Monitor_Watch;

static void
_monitor_created_cb(void *data, Ecore_File_Monitor *em EINA_UNUSED,
                    Ecore_File_Event event, const char *path)
{
   Monitor_Watch *watch = data;

   if (event != ECORE_FILE_EVENT_CREATED_FILE) return;
   ck_assert_str_eq(ecore_file_file_get(path), watch->name);
   watch->created = EINA_TRUE;
   ecore_main_loop_quit();
}

static void
_monitor_unexpected_cb(void *data EINA_UNUSED, Ecore_File_Monitor *em EINA_UNUSED,
                       Ecore_File_Event event EINA_UNUSED, const char *path)
{
   ck_abort_msg("event for %s after the monitor was deleted", path);
}

/* A deleted monitor is not told about what happens later, and another one on
 * the same directory gets the exact name of the file. */
EFL_START_TEST(ecore_test_ecore_file_monitor_after_del)
{
   Ecore_File_Monitor *mon;
   Monitor_Watch watch = { "created", EINA_FALSE };
   char *dir;
   char path[PATH_MAX];

   ck_assert_int_eq(ecore_file_init(), 1);
   dir = get_tmp_dir();
   ck_assert_ptr_ne(dir, NULL);

   mon = ecore_file_monitor_add(dir, _monitor_unexpected_cb, NULL);
   ck_assert_ptr_ne(mon, NULL);
   ecore_file_monitor_del(mon);
   mon = ecore_file_monitor_add(dir, _monitor_created_cb, &watch);
   ck_assert_ptr_ne(mon, NULL);

   snprintf(path, sizeof(path), "%s/%s", dir, watch.name);
   _writeToFile(path, "text");
   ecore_main_loop_begin();
   ck_assert(watch.created);

   ecore_file_monitor_del(mon);
   ck_assert(ecore_file_recursive_rm(dir));
   free(dir);
   ck_assert_int_eq(ecore_file_shutdown(), 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_test_ecore_file_monitor)
{
   Ecore_File_Monitor *mon;
   char *src_dir;
   const char *file = "EcoreFileDest";
   const char *sub_dir[] = {"subdir1", 0};
   char dir_name[MAXSIZE] = {'\0'};
   char file_name[MAXSIZE] = {'\0'};
   char *random_text = "This is random test String";
   char *realp;
   Eina_Bool res;
   int ret;

   ret = ecore_file_init();
   fail_if(ret != 1);

   src_dir = get_tmp_dir();
   fail_if(!src_dir);

   realp = ecore_file_realpath(src_dir);
   fail_if(!realp);
   mon = ecore_file_monitor_add(realp, file_monitor_cb, NULL);
   fail_if(mon == NULL);

   snprintf(file_name, sizeof(file_name), "%s/%s", src_dir, file);
   _writeToFile(file_name, random_text);
   _writeToFile(file_name, random_text);

   ck_assert_str_eq(ecore_file_monitor_path_get(mon), realp);
   free(realp);

   ret = ecore_file_mksubdirs(src_dir, sub_dir);
   fail_if(ret != 1);

   res = ecore_file_remove(file_name);
   fail_if(res != EINA_TRUE);

   snprintf(dir_name, sizeof(dir_name), "%s/%s", src_dir, sub_dir[0]);
   res = ecore_file_rmdir(dir_name);
   fail_if(res != EINA_TRUE);

   res = ecore_file_recursive_rm(src_dir);
   fail_if(res != EINA_TRUE);

   ecore_file_monitor_del(mon);

   ret = ecore_file_shutdown();
   fail_if(ret != 0);
   free(src_dir);
}
EFL_END_TEST

#ifndef _WIN32
typedef struct
{
   const char *path;
   Eina_Bool created;
} Fork_Monitor_Watch;

static void
_fork_monitor_cb(void *data, Ecore_File_Monitor *em EINA_UNUSED,
                 Ecore_File_Event event, const char *path)
{
   Fork_Monitor_Watch *watch = data;

   if ((event != ECORE_FILE_EVENT_CREATED_FILE) || strcmp(path, watch->path))
     return;
   watch->created = EINA_TRUE;
   ecore_main_loop_quit();
}

static Eina_Bool
_fork_monitor_wait_over(void *data)
{
   Ecore_Timer **over = data;

   *over = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Creates the file and runs the loop until its monitor tells, or a second */
static Eina_Bool
_fork_monitor_file_create_wait(Fork_Monitor_Watch *watch, const char *path)
{
   Ecore_Timer *over;

   watch->path = path;
   watch->created = EINA_FALSE;
   _writeToFile(path, "fork");
   over = ecore_timer_add(1.0, _fork_monitor_wait_over, &over);
   ecore_main_loop_begin();
   if (over) ecore_timer_del(over);
   return watch->created;
}

static void
_fork_child_exit(int result_fd, char result)
{
   if (write(result_fd, &result, 1) != 1) _exit(1);
   _exit(0);
}

/* Waits for child: what it told on result_fd once it exited, or -1. The
 * child does not tell it through its exit code, as under valgrind
 * --leak-check=full that code also counts the memory of the parent's
 * threads, which the child does not have. */
static int
_fork_child_result(pid_t child, int result_fd)
{
   int status = -1;
   char result;

   if (waitpid(child, &status, 0) != child) return -1;
   if (!WIFEXITED(status)) return -1;
   if (read(result_fd, &result, 1) != 1) return -1;
   return result;
}

/* The child takes its monitors to an inotify instance of its own: they work
 * there, and the parent keeps the watches of the instance they shared. */
EFL_START_TEST(ecore_test_ecore_file_monitor_fork_reset)
{
   Fork_Monitor_Watch watch;
   Ecore_File_Monitor *mon;
   char path[PATH_MAX];
   char *dir;
   int result_pipe[2];
   pid_t child;
   int result;

   ck_assert_int_eq(ecore_file_init(), 1);
   dir = get_tmp_dir();
   fail_if(!dir);
   mon = ecore_file_monitor_add(dir, _fork_monitor_cb, &watch);
   fail_if(!mon);

   ck_assert_int_eq(pipe(result_pipe), 0);
   child = fork();
   if (child == 0)
     {
        ecore_fork_reset();
        snprintf(path, sizeof(path), "%s/child", dir);
        if (!_fork_monitor_file_create_wait(&watch, path))
          _fork_child_exit(result_pipe[1], 1);
        ecore_file_monitor_del(mon);
        _fork_child_exit(result_pipe[1], ecore_file_shutdown());
     }
   ck_assert_int_gt(child, 0);
   close(result_pipe[1]);
   result = _fork_child_result(child, result_pipe[0]);
   close(result_pipe[0]);
   ck_assert_msg(result == 0, "child failed (result %d)", result);

   snprintf(path, sizeof(path), "%s/parent", dir);
   ck_assert(_fork_monitor_file_create_wait(&watch, path));

   ecore_file_monitor_del(mon);
   ck_assert(ecore_file_recursive_rm(dir));
   ck_assert_int_eq(ecore_file_shutdown(), 0);
   free(dir);
}
EFL_END_TEST

static struct rlimit _fork_files;

/* Called before the reset of ecore_file: the child cannot have a descriptor
 * more, an inotify instance or any other. */
static void
_fork_files_none(void *data EINA_UNUSED)
{
   struct rlimit none = { 0, _fork_files.rlim_max };

   setrlimit(RLIMIT_NOFILE, &none);
}

/* A child that gets no inotify instance (a user has 128) has monitors that
 * watch nothing, and is not told off for it: a program that aborts on a
 * warning, as the tests of elementary do, goes on. */
EFL_START_TEST(ecore_test_ecore_file_monitor_fork_reset_no_inotify)
{
   Fork_Monitor_Watch watch;
   Ecore_File_Monitor *mon;
   char *dir;
   int result_pipe[2];
   pid_t child;
   int result;

   ck_assert_int_eq(getrlimit(RLIMIT_NOFILE, &_fork_files), 0);
   ck_assert(ecore_fork_reset_callback_add(_fork_files_none, NULL));
   ck_assert_int_eq(ecore_file_init(), 1);
   dir = get_tmp_dir();
   fail_if(!dir);
   mon = ecore_file_monitor_add(dir, _fork_monitor_cb, &watch);
   fail_if(!mon);

   ck_assert_int_eq(pipe(result_pipe), 0);
   child = fork();
   if (child == 0)
     {
        eina_log_abort_on_critical_level_set(EINA_LOG_LEVEL_WARN);
        eina_log_abort_on_critical_set(EINA_TRUE);
        ecore_fork_reset();
        /* its monitor, left watching nothing, goes as any other */
        ecore_file_monitor_del(mon);
        _fork_child_exit(result_pipe[1], 0);
     }
   ck_assert_int_gt(child, 0);
   close(result_pipe[1]);
   result = _fork_child_result(child, result_pipe[0]);
   close(result_pipe[0]);
   ck_assert_msg(result == 0, "child failed (result %d)", result);

   ecore_fork_reset_callback_del(_fork_files_none, NULL);
   ecore_file_monitor_del(mon);
   ck_assert(ecore_file_recursive_rm(dir));
   ck_assert_int_eq(ecore_file_shutdown(), 0);
   free(dir);
}
EFL_END_TEST
#endif

EFL_START_TEST(ecore_test_ecore_file_download)
{
   const char *download_dir;
   const char *download_file;
   const char *download_url = "http://example.com";
   char dest_name[MAXSIZE] = {'\0'};
   Eina_Bool res;
   Eina_Hash *headers;
   Ecore_File_Download_Job *job = NULL;
   int ret;

   ret = ecore_file_init();
   fail_if(ret != 1);

   download_dir = get_tmp_dir();
   fail_if(!download_dir);
   download_file = ecore_file_file_get(download_url); //example.com
   fail_if(!download_file);
   fail_if(!ecore_file_download_protocol_available("http://"));
   snprintf(dest_name, sizeof(dest_name), "%s/%s", download_dir, download_file);

   res = ecore_file_download("xxyyzz", dest_name, completion_cb,
                             progress_cb, NULL, &job);
   fail_if(res != EINA_FALSE);

   int status = 0;
   res = ecore_file_download(download_url, dest_name, err_completion_cb,
                             progress_cb, &status, &job);
   fail_if(res != EINA_TRUE);
   fail_if(!job);
   ecore_file_download_abort(job);
   fail_if(status != 1);
   if (!status)
     ecore_main_loop_begin();
   if (timeout_reached) goto end;
   res = ecore_file_remove(dest_name);
   fail_if(res != EINA_TRUE);

   headers = eina_hash_string_small_new(NULL);
   eina_hash_add(headers, "Content-type", "text/html");

   res = ecore_file_download_full(download_url, dest_name, completion_cb,
                                  progress_cb, NULL, &job, headers);
   fail_if(res != EINA_TRUE);
   fail_if(!job);
   ecore_main_loop_begin();
   if (timeout_reached) goto end;
   fprintf(stderr, "Downloaded %lld bytes\n", ecore_file_size(dest_name));
   res = ecore_file_exists(dest_name);
   fail_if(res != EINA_TRUE);
end:
   res = ecore_file_recursive_rm(download_dir);
   fail_if(res != EINA_TRUE);

   ret = ecore_file_shutdown();
   fail_if(ret != 0);
}
EFL_END_TEST

void ecore_test_ecore_file(TCase *tc)
{
   tcase_add_test(tc, ecore_test_ecore_file_init);
   tcase_add_test(tc, ecore_test_ecore_file_operations);
   tcase_add_test(tc, ecore_test_ecore_file_mv_existing);
   tcase_add_test(tc, ecore_test_ecore_file_mv_over_open_file);
   tcase_add_test(tc, ecore_test_ecore_file_monitor);
   tcase_add_test(tc, ecore_test_ecore_file_monitor_after_del);
#ifndef _WIN32
   tcase_add_test(tc, ecore_test_ecore_file_monitor_fork_reset);
   tcase_add_test(tc, ecore_test_ecore_file_monitor_fork_reset_no_inotify);
#endif
   tcase_add_test(tc, ecore_test_ecore_file_download);
   tcase_add_test(tc, ecore_test_ecore_file_path);
}
