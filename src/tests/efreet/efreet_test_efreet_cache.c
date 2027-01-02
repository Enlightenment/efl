#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>
#ifdef _WIN32
# include <evil_private.h> /* rename */
#else
# include <sys/wait.h>
# include <utime.h>
#endif

#include <Ecore_File.h>
#include <Efreet.h>
#include <Efreet_Mime.h>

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

/* Runs a builder program with its XDG directories in root, and kills it once
 * seconds went by: returns whether it exited by itself. */
static Eina_Bool
_builder_run_bounded(const char *root, const char *program,
                     const char *arg1, const char *arg2, int seconds)
{
   char path[PATH_MAX], dir[PATH_MAX];
   int status, i;
   pid_t pid;

   snprintf(path, sizeof(path), "%s/../../bin/efreet/%s", TESTS_BUILD_DIR, program);
   pid = fork();
   if (pid == 0)
     {
        setenv("HOME", root, 1);
        snprintf(dir, sizeof(dir), "%s/data", root);
        setenv("XDG_DATA_HOME", dir, 1);
        snprintf(dir, sizeof(dir), "%s/sys", root);
        setenv("XDG_DATA_DIRS", dir, 1);
        snprintf(dir, sizeof(dir), "%s/cache", root);
        setenv("XDG_CACHE_HOME", dir, 1);
        execl(path, path, arg1, arg2, (char *)NULL);
        _exit(127);
     }
   if (pid < 0) return EINA_FALSE;
   for (i = 0; i < (seconds * 10); i++)
     {
        if (waitpid(pid, &status, WNOHANG) == pid)
          return WIFEXITED(status) && (WEXITSTATUS(status) != 127);
        usleep(100000);
     }
   kill(pid, SIGKILL);
   waitpid(pid, &status, 0);
   return EINA_FALSE;
}

static void
_builder_path_make(char *path, size_t size, const char *root, const char *rel)
{
   char *slash;

   snprintf(path, size, "%s/%s", root, rel);
   slash = strrchr(path, '/');
   *slash = '\0';
   ck_assert(ecore_file_mkpath(path));
   *slash = '/';
}

static void
_icon_file_write(const char *root, const char *rel, const char *contents)
{
   char path[PATH_MAX];
   FILE *f;

   _builder_path_make(path, sizeof(path), root, rel);
   f = fopen(path, "w");
   ck_assert_ptr_ne(f, NULL);
   ck_assert_int_ne(fputs(contents, f), EOF);
   ck_assert_int_eq(fclose(f), 0);
}

static void
_icon_cache_install(const char *apps)
{
   Eina_Tmpstr *root;
   char path[PATH_MAX], icon[PATH_MAX];
   char *old_cache;
   Efreet_Desktop *desktop;
   struct utimbuf times = { 1, 1 };

   ck_assert(eina_file_mkdtemp("efreet_icons_XXXXXX", &root));
   _icon_file_write(root, "sys/icons/hicolor/index.theme",
                    "[Icon Theme]\nName=Hicolor\nDirectories=scalable/apps\n"
                    "[scalable/apps]\nSize=128\nType=Scalable\nMinSize=1\nMaxSize=256\n");
   _icon_file_write(root, "data/icons/Flat-Remix-Yellow-Dark/index.theme",
                    "[Icon Theme]\nName=Flat Remix Yellow Dark\nInherits=hicolor\n");

   snprintf(path, sizeof(path), "%s/%s", root, apps);
   ck_assert(ecore_file_mkpath(path));
   /* The cache records directory modification times in whole seconds. */
   ck_assert_int_eq(utime(path, &times), 0);
   ck_assert(_builder_run_bounded(root, "efreet_icon_cache_create", "-e", ".svg", 20));

   _icon_file_write(root, "sys/applications/ecouter.desktop",
                    "[Desktop Entry]\nType=Application\nName=Ecouter\nExec=ecouter\nIcon=ecouter\n");
   snprintf(path, sizeof(path), "%s/ecouter.svg", apps);
   _icon_file_write(root, path, "<svg xmlns=\"http://www.w3.org/2000/svg\"/>");
   snprintf(icon, sizeof(icon), "%s/%s/ecouter.svg", root, apps);
   ck_assert(_builder_run_bounded(root, "efreet_desktop_cache_create", NULL, NULL, 20));
   ck_assert(_builder_run_bounded(root, "efreet_icon_cache_create", "-e", ".svg", 20));

   /* Read the builders' caches without connecting to the session daemon. */
   old_cache = eina_strdup(getenv("XDG_CACHE_HOME"));
   snprintf(path, sizeof(path), "%s/cache", root);
   eina_init();
   ck_assert_int_eq(efreet_shutdown(), 0);
   efreet_cache_disable();
   setenv("XDG_CACHE_HOME", path, 1);
   ck_assert_int_eq(efreet_init(), 1);
   if (old_cache) setenv("XDG_CACHE_HOME", old_cache, 1);
   else unsetenv("XDG_CACHE_HOME");
   free(old_cache);

   desktop = efreet_util_desktop_file_id_find("ecouter.desktop");
   ck_assert_ptr_ne(desktop, NULL);
   ck_assert_str_eq(desktop->icon, "ecouter");
   ck_assert_str_eq(efreet_icon_path_find("hicolor", desktop->icon, 48), icon);
   ck_assert_str_eq(efreet_icon_path_find("Flat-Remix-Yellow-Dark", desktop->icon, 48), icon);
   efreet_desktop_free(desktop);

   ck_assert_int_eq(efreet_shutdown(), 0);
   efreet_cache_enable();
   ck_assert_int_eq(efreet_init(), 1);
   ecore_file_recursive_rm(root);
   eina_tmpstr_del(root);
   eina_shutdown();
}

EFL_START_TEST(efreet_test_icon_cache_inherited_svg)
{
   _icon_cache_install("sys/icons/hicolor/scalable/apps");
}
EFL_END_TEST

EFL_START_TEST(efreet_test_icon_cache_user_svg)
{
   _icon_cache_install("data/icons/hicolor/scalable/apps");
}
EFL_END_TEST

/* A fifo blocks the reader that opens it until a writer comes, and a device
 * like /dev/zero never ends: a builder reads neither, and builds the rest. */
EFL_START_TEST(efreet_test_efreet_cache_builders_not_regular)
{
   Eina_Tmpstr *root;
   char path[PATH_MAX];

   ck_assert(eina_file_mkdtemp("efreet_builders_XXXXXX", &root));

   _builder_path_make(path, sizeof(path), root, "data/applications/fifo.desktop");
   ck_assert_int_eq(mkfifo(path, 0600), 0);
   _builder_path_make(path, sizeof(path), root, "data/applications/zero.desktop");
   ck_assert_int_eq(symlink("/dev/zero", path), 0);
   ck_assert(_builder_run_bounded(root, "efreet_desktop_cache_create", NULL, NULL, 20));

   _builder_path_make(path, sizeof(path), root, "data/icons/fifo/index.theme");
   ck_assert_int_eq(mkfifo(path, 0600), 0);
   ck_assert(_builder_run_bounded(root, "efreet_icon_cache_create", "-e", ".png", 20));

   _builder_path_make(path, sizeof(path), root, "data/mime/globs");
   ck_assert_int_eq(symlink("/dev/zero", path), 0);
   _builder_path_make(path, sizeof(path), root, "sys/mime/globs");
   ck_assert_int_eq(mkfifo(path, 0600), 0);
   ck_assert(_builder_run_bounded(root, "efreet_mime_cache_create", NULL, NULL, 20));

   ecore_file_recursive_rm(root);
   eina_tmpstr_del(root);
}
EFL_END_TEST
#endif

/* efreet_private.h is not reachable from here; this is what efreet calls when
 * efreetd says the mime cache changed */
EAPI extern void (*_efreet_mime_update_func) (void);

/* A mime cache in efreet's format that maps the "txt" extension to one
 * type, followed by pad zero bytes. */
static void
_mime_cache_write(size_t pad)
{
   static const char strings[] = "application/x-efreet-remap\0txt";
   unsigned int str_start = 16 + (6 * sizeof(unsigned int));
   unsigned int header[6] = {
      1, str_start,
      1, str_start + sizeof("application/x-efreet-remap"), str_start,
      0
   };
   char path[PATH_MAX], tmp[PATH_MAX + 8];
   FILE *f;
   size_t i;

   snprintf(path, sizeof(path), "%s/efreet", efreet_cache_home_get());
   ck_assert(ecore_file_mkpath(path));
   snprintf(path, sizeof(path), "%s/efreet/mime_cache_%s.%s.dat",
            efreet_cache_home_get(), efreet_hostname_get(),
#ifdef WORDS_BIGENDIAN
            "be"
#else
            "le"
#endif
           );
   snprintf(tmp, sizeof(tmp), "%s.new", path);
   f = fopen(tmp, "wb");
   ck_assert_ptr_ne(f, NULL);
   ck_assert_int_eq(fwrite("EfrEeT-MiMeS-001", 16, 1, f), 1);
   ck_assert_int_eq(fwrite(header, sizeof(header), 1, f), 1);
   ck_assert_int_eq(fwrite(strings, sizeof(strings), 1, f), 1);
   for (i = 0; i < pad; i++)
     fputc(0, f);
   fclose(f);
   ck_assert_int_eq(rename(tmp, path), 0);
}

/* Starts efreet again on an empty cache directory, away from the one of the
 * user and from the session daemon. */
static Eina_Tmpstr *
_private_cache_enter(void)
{
   Eina_Tmpstr *dir;
   char *old_cache;

   eina_init();
   ck_assert(eina_file_mkdtemp("efreet_cache_XXXXXX", &dir));
   old_cache = eina_strdup(getenv("XDG_CACHE_HOME"));
   ck_assert_int_eq(efreet_shutdown(), 0);
   efreet_cache_disable();
   setenv("XDG_CACHE_HOME", dir, 1);
   ck_assert_int_eq(efreet_init(), 1);
   if (old_cache) setenv("XDG_CACHE_HOME", old_cache, 1);
   else unsetenv("XDG_CACHE_HOME");
   free(old_cache);
   ck_assert_str_eq(efreet_cache_home_get(), dir);
   return dir;
}

static void
_private_cache_leave(Eina_Tmpstr *dir)
{
   ck_assert_int_eq(efreet_shutdown(), 0);
   efreet_cache_enable();
   ck_assert_int_eq(efreet_init(), 1);
   ecore_file_recursive_rm(dir);
   eina_tmpstr_del(dir);
   eina_shutdown();
}

/* What efreet answered stays valid when efreetd has it read a new cache. */
EFL_START_TEST(efreet_test_efreet_cache_mime_answer_outlives_reload)
{
   Eina_Tmpstr *cache = _private_cache_enter();
   const char *type;
   char *copy;

   ck_assert(efreet_mime_init());
   _mime_cache_write(0);
   _efreet_mime_update_func();
   type = efreet_mime_globs_type_get("file.txt");
   ck_assert_ptr_ne(type, NULL);
   copy = strdup(type);

   /* padded, so that the new map cannot land where the old one was */
   _mime_cache_write(1 << 20);
   _efreet_mime_update_func();
   ck_assert_str_eq(type, copy);

   free(copy);
   efreet_mime_shutdown();
   _private_cache_leave(cache);
}
EFL_END_TEST

/* Only the globs are in the cache: a file has a type without it, which is how
 * it is until efreetd has built it for the first time. */
EFL_START_TEST(efreet_test_efreet_cache_mime_without_cache)
{
   Eina_Tmpstr *cache = _private_cache_enter();
   char path[PATH_MAX];
   FILE *f;

   ck_assert(efreet_mime_init());
   ck_assert_ptr_eq(efreet_mime_globs_type_get("file.txt"), NULL);

   snprintf(path, sizeof(path), "%s/file", cache);
   ck_assert_ptr_eq(efreet_mime_type_get(path), NULL);
   f = fopen(path, "wb");
   ck_assert_ptr_ne(f, NULL);
   fclose(f);
   ck_assert_str_eq(efreet_mime_type_get(path), "application/octet-stream");
   ck_assert_str_eq(efreet_mime_type_get(cache), "inode/directory");

   efreet_mime_shutdown();
   _private_cache_leave(cache);
}
EFL_END_TEST

static void
_file_write(const char *dir, const char *name, const void *data, size_t len)
{
   char path[PATH_MAX];
   FILE *f;

   snprintf(path, sizeof(path), "%s/%s", dir, name);
   f = fopen(path, "wb");
   ck_assert_ptr_ne(f, NULL);
   ck_assert_int_eq(fwrite(data, len, 1, f), 1);
   ck_assert_int_eq(fclose(f), 0);
}

static void
_env_restore(const char *name, char *value)
{
   if (value) setenv(name, value, 1);
   else unsetenv(name);
   free(value);
}

/* Starts efreet again with the magic rules of the user and of the system, if
 * any, and no other. */
static Eina_Tmpstr *
_magic_files_enter(const void *user, size_t user_len,
                   const void *sys, size_t sys_len)
{
   char *old_home = eina_strdup(getenv("XDG_DATA_HOME"));
   char *old_dirs = eina_strdup(getenv("XDG_DATA_DIRS"));
   Eina_Tmpstr *data;
   char path[PATH_MAX], sys_dir[PATH_MAX];

   eina_init();
   ck_assert(eina_file_mkdtemp("efreet_data_XXXXXX", &data));
   snprintf(path, sizeof(path), "%s/mime", data);
   ck_assert(ecore_file_mkpath(path));
   _file_write(path, "magic", user, user_len);
   snprintf(sys_dir, sizeof(sys_dir), "%s/system", data);
   snprintf(path, sizeof(path), "%s/system/mime", data);
   ck_assert(ecore_file_mkpath(path));
   if (sys) _file_write(path, "magic", sys, sys_len);

   setenv("XDG_DATA_HOME", data, 1);
   setenv("XDG_DATA_DIRS", sys_dir, 1);
   ck_assert_int_eq(efreet_shutdown(), 0);
   ck_assert_int_eq(efreet_init(), 1);
   _env_restore("XDG_DATA_HOME", old_home);
   _env_restore("XDG_DATA_DIRS", old_dirs);
   ck_assert(efreet_mime_init());
   return data;
}

static Eina_Tmpstr *
_magic_enter(const void *magic, size_t len)
{
   return _magic_files_enter(magic, len, NULL, 0);
}

static void
_magic_leave(Eina_Tmpstr *data)
{
   efreet_mime_shutdown();
   ck_assert_int_eq(efreet_shutdown(), 0);
   ck_assert_int_eq(efreet_init(), 1);
   ecore_file_recursive_rm(data);
   eina_tmpstr_del(data);
   eina_shutdown();
}

static const char *
_magic_type_get(const char *dir, const char *contents)
{
   char path[PATH_MAX];

   _file_write(dir, "file", contents, strlen(contents));
   snprintf(path, sizeof(path), "%s/file", dir);
   return efreet_mime_magic_type_get(path);
}

/* A magic rule that has others nested below it needs one of them to match as
 * well, all the way down. */
EFL_START_TEST(efreet_test_efreet_mime_magic_nested)
{
   static const char magic[] =
     "MIME-Magic\0\n"
     "[60:application/x-nested]\n"
     ">0=\0\5OUTER\n"
     "1>5=\0\3abc\n"
     "2>8=\0\3xyz\n"
     "1>5=\0\3def\n"
     ">0=\0\5PLAIN\n"
     "[50:application/x-lower]\n"
     ">0=\0\10OUTERdef\n"
     ">0=\0\5LOWER\n";
   Eina_Tmpstr *data = _magic_enter(magic, sizeof(magic) - 1);

   ck_assert_str_eq(_magic_type_get(data, "OUTERabcxyz...."), "application/x-nested");
   ck_assert_str_eq(_magic_type_get(data, "OUTERdef...."), "application/x-nested");
   ck_assert_str_eq(_magic_type_get(data, "PLAIN...."), "application/x-nested");
   ck_assert_str_eq(_magic_type_get(data, "LOWER...."), "application/x-lower");

   ck_assert_ptr_eq(_magic_type_get(data, "OUTERabc...."), NULL);
   ck_assert_ptr_eq(_magic_type_get(data, "OUTER......."), NULL);
   ck_assert_ptr_eq(_magic_type_get(data, ".....abcxyz...."), NULL);
   ck_assert_ptr_eq(_magic_type_get(data, ".....def...."), NULL);

   _magic_leave(data);
}
EFL_END_TEST

/* What a magic rule looks for can be the last thing in the file. */
EFL_START_TEST(efreet_test_efreet_mime_magic_at_end)
{
   static const char magic[] =
     "MIME-Magic\0\n"
     "[50:application/x-end]\n"
     ">2=\0\3end+4\n";
   Eina_Tmpstr *data = _magic_enter(magic, sizeof(magic) - 1);

   ck_assert_str_eq(_magic_type_get(data, "..end"), "application/x-end");
   ck_assert_str_eq(_magic_type_get(data, ".....end"), "application/x-end");
   ck_assert_ptr_eq(_magic_type_get(data, "......end"), NULL);
   ck_assert_ptr_eq(_magic_type_get(data, "..en"), NULL);

   _magic_leave(data);
}
EFL_END_TEST

/* The words of a magic rule are big endian in the magic file, and match the
 * ones a file has in the order of the machine. */
EFL_START_TEST(efreet_test_efreet_mime_magic_words)
{
   static const char magic[] =
     "MIME-Magic\0\n"
     "[50:application/x-short]\n"
     ">0=\0\6ABCDEF~2\n"
     "[50:application/x-int]\n"
     ">0=\0\10abcdefgh~4\n"
     "[50:application/x-mask]\n"
     ">0=\0\4PQR\100&\377\377\377\360~2\n";
   static const uint16_t shorts[] = { 0x4142, 0x4344, 0x4546, 0 };
   static const uint16_t shorts_other[] = { 0x4142, 0x4344, 0x4645, 0 };
   static const uint32_t ints[] = { 0x61626364, 0x65666768, 0 };
   static const uint16_t masked[] = { 0x5051, 0x5245, 0 };
   static const uint16_t masked_other[] = { 0x5051, 0x5255, 0 };
   Eina_Tmpstr *data = _magic_enter(magic, sizeof(magic) - 1);

   ck_assert_str_eq(_magic_type_get(data, (const char *)shorts), "application/x-short");
   ck_assert_ptr_eq(_magic_type_get(data, (const char *)shorts_other), NULL);
   ck_assert_str_eq(_magic_type_get(data, (const char *)ints), "application/x-int");
   ck_assert_str_eq(_magic_type_get(data, (const char *)masked), "application/x-mask");
   ck_assert_ptr_eq(_magic_type_get(data, (const char *)masked_other), NULL);

   _magic_leave(data);
}
EFL_END_TEST

/* A magic rule with a word size that can not be is ignored, with what is
 * nested below it, and the others still work. */
EFL_START_TEST(efreet_test_efreet_mime_magic_words_invalid)
{
   static const char magic[] =
     "MIME-Magic\0\n"
     "[50:application/x-words]\n"
     ">0=\0\5FIRST\n"
     ">0=\0\3BAD~3+2\n"
     "1>3=\0\3abc\n"
     ">0=\0\3ODD~2\n"
     ">0=\0\4ZERO~0\n"
     ">0=\0\4LAST\n";
   Eina_Tmpstr *data = _magic_enter(magic, sizeof(magic) - 1);

   ck_assert_str_eq(_magic_type_get(data, "FIRST...."), "application/x-words");
   ck_assert_str_eq(_magic_type_get(data, "LAST...."), "application/x-words");
   ck_assert_ptr_eq(_magic_type_get(data, "BADabc...."), NULL);
   ck_assert_ptr_eq(_magic_type_get(data, "ODD...."), NULL);
   ck_assert_ptr_eq(_magic_type_get(data, "ZERO...."), NULL);
   ck_assert_ptr_eq(_magic_type_get(data, "other...."), NULL);

   _magic_leave(data);
}
EFL_END_TEST

/* The priority of a magic rule counts over all the magic files, and the file of
 * the user only comes first for the same priority. */
EFL_START_TEST(efreet_test_efreet_mime_magic_priority)
{
   static const char user[] =
     "MIME-Magic\0\n"
     "[60:application/x-user]\n"
     ">0=\0\4SAME\n"
     ">0=\0\4BOTH\n"
     "[20:application/x-user-low]\n"
     ">0=\0\3LOW\n";
   static const char sys[] =
     "MIME-Magic\0\n"
     "[90:application/x-sys-high]\n"
     ">0=\0\4HIGH\n"
     "[70:application/x-sys]\n"
     ">0=\0\4BOTH\n"
     "[60:application/x-sys-same]\n"
     ">0=\0\4SAME\n"
     "[40:application/x-sys-mid]\n"
     ">0=\0\3LOW\n"
     "[10:application/x-sys-low]\n"
     ">0=\0\4LAST\n";
   Eina_Tmpstr *data = _magic_files_enter(user, sizeof(user) - 1, sys, sizeof(sys) - 1);
   char path[PATH_MAX];

   ck_assert_str_eq(_magic_type_get(data, "BOTH...."), "application/x-sys");
   ck_assert_str_eq(_magic_type_get(data, "SAME...."), "application/x-user");
   ck_assert_str_eq(_magic_type_get(data, "LOW...."), "application/x-sys-mid");
   ck_assert_str_eq(_magic_type_get(data, "LAST...."), "application/x-sys-low");

   /* The type of a file looks at the rules of a high priority apart. */
   ck_assert_str_eq(_magic_type_get(data, "HIGH...."), "application/x-sys-high");
   snprintf(path, sizeof(path), "%s/file", data);
   ck_assert_str_eq(efreet_mime_type_get(path), "application/x-sys-high");

   _magic_leave(data);
}
EFL_END_TEST

/* A line that goes on after what is known of the format is an extension of it,
 * and is ignored. */
EFL_START_TEST(efreet_test_efreet_mime_magic_extension)
{
   static const char magic[] =
     "MIME-Magic\0\n"
     "[50:application/x-known]\n"
     ">0=\0\3NEW!later>0=\n"
     "1>3=\0\3abc\n"
     ">0=\0\3OLD\n";
   Eina_Tmpstr *data = _magic_enter(magic, sizeof(magic) - 1);

   ck_assert_str_eq(_magic_type_get(data, "OLD...."), "application/x-known");
   ck_assert_ptr_eq(_magic_type_get(data, "NEWabc...."), NULL);

   _magic_leave(data);
}
EFL_END_TEST

/* A magic file cut anywhere gives the sections that are whole, and nothing of
 * the one that is not. */
EFL_START_TEST(efreet_test_efreet_mime_magic_cut)
{
   static const char magic[] =
     "MIME-Magic\0\n"
     "[60:application/x-first]\n"
     ">0=\0\5FIRST\n"
     "[50:application/x-second]\n"
     ">0=\0\5OUTER\n";
   static const char rule[] = "1>12=\0\4WXYZ&\377\377\377\377~2+34\n";
   const size_t magic_len = sizeof(magic) - 1, rule_len = sizeof(rule) - 1;
   char file[sizeof(magic) + sizeof(rule)];
   size_t len;

   memcpy(file, magic, magic_len);
   memcpy(file + magic_len, rule, rule_len);
   for (len = 1; len < rule_len; len++)
     {
        Eina_Tmpstr *data = _magic_enter(file, magic_len + len);

        ck_assert_str_eq(_magic_type_get(data, "FIRST...."), "application/x-first");
        ck_assert_ptr_eq(_magic_type_get(data, "OUTER...."), NULL);
        ck_assert_ptr_eq(_magic_type_get(data, "other...."), NULL);

        _magic_leave(data);
     }
}
EFL_END_TEST

/* What is wrong in a magic file ends it, and leaves what comes before. */
EFL_START_TEST(efreet_test_efreet_mime_magic_damaged)
{
#define GOOD "[60:application/x-good]\n>0=\0\4GOOD\n"
#define REST ">0=\0\3BAD\n"
   static const struct
   {
      const char *data;
      size_t len;
   } damages[] = {
#define DAMAGE(x) { x, sizeof(x) - 1 }
      DAMAGE("[50"),
      DAMAGE("[50:application/x-bad"),
      DAMAGE("[50:application/x-bad]"),
      DAMAGE("[:application/x-bad]\n" REST),
      DAMAGE("[50:application/x\0-bad]\n" REST),
      DAMAGE("[50:application/x-bad]" REST),
      DAMAGE("[50:application/x-bad]\n" REST "?" REST),
      DAMAGE("[50:application/x-bad]\n" REST ">=\0\3BAD\n"),
      DAMAGE("[50:application/x-bad]\n" REST ">99999999999=\0\3BAD\n"),
      DAMAGE("[50:application/x-bad]\n" REST ">0=\377\377BAD\n"),
      DAMAGE("[50:application/x-bad]\n" REST ">0=\0\3BAD&\377\n"),
#undef DAMAGE
   };
   static const char start[] = "MIME-Magic\0\n" GOOD;
   static const char orphan[] = "MIME-Magic\0\n" REST GOOD;
   const size_t start_len = sizeof(start) - 1;
   char file[256], longer[2048];
   Eina_Tmpstr *data;
   unsigned int i;
   int len;

   memcpy(file, start, start_len);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(damages); i++)
     {
        memcpy(file + start_len, damages[i].data, damages[i].len);
        data = _magic_enter(file, start_len + damages[i].len);
        ck_assert_msg(!_magic_type_get(data, "BAD...."), "damage %u", i);
        ck_assert_str_eq(_magic_type_get(data, "GOOD...."), "application/x-good");
        _magic_leave(data);
     }

   /* A rule of no type */
   data = _magic_enter(orphan, sizeof(orphan) - 1);
   ck_assert_ptr_eq(_magic_type_get(data, "BAD...."), NULL);
   _magic_leave(data);

   /* A long name is no damage */
   memcpy(longer, start, start_len);
   len = snprintf(longer + start_len, sizeof(longer) - start_len,
                  "[50:application/x-%01000d]\n", 0);
   memcpy(longer + start_len + len, REST, sizeof(REST) - 1);
   data = _magic_enter(longer, start_len + len + sizeof(REST) - 1);
   ck_assert_int_eq(strlen(_magic_type_get(data, "BAD....")), 1014);
   _magic_leave(data);
#undef GOOD
#undef REST
}
EFL_END_TEST

/* Text is not only ASCII. */
EFL_START_TEST(efreet_test_efreet_mime_fallback_text)
{
   static const struct
   {
      const char *contents, *mime;
   } files[] = {
      { "plain\ttext\r\n", "text/plain" },
      { "\303\251t\303\251\n", "text/plain" },
      { "\346\227\245\346\234\254\350\252\236", "text/plain" },
      { "\303\251\001", "application/octet-stream" },
      { "text\033", "application/octet-stream" },
   };
   Eina_Tmpstr *dir;
   char path[PATH_MAX];
   unsigned int i;

   eina_init();
   ck_assert(efreet_mime_init());
   ck_assert(eina_file_mkdtemp("efreet_text_XXXXXX", &dir));
   snprintf(path, sizeof(path), "%s/file", dir);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(files); i++)
     {
        _file_write(dir, "file", files[i].contents, strlen(files[i].contents));
        ck_assert_str_eq(efreet_mime_fallback_type_get(path), files[i].mime);
     }
   ecore_file_recursive_rm(dir);
   eina_tmpstr_del(dir);
   efreet_mime_shutdown();
   eina_shutdown();
}
EFL_END_TEST

void efreet_test_efreet_cache(TCase *tc)
{
   tcase_add_test(tc, efreet_test_efreet_cache_init);
   tcase_add_test(tc, efreet_test_efreet_cache_mime_answer_outlives_reload);
   tcase_add_test(tc, efreet_test_efreet_cache_mime_without_cache);
   tcase_add_test(tc, efreet_test_efreet_mime_magic_nested);
   tcase_add_test(tc, efreet_test_efreet_mime_magic_at_end);
   tcase_add_test(tc, efreet_test_efreet_mime_magic_words);
   tcase_add_test(tc, efreet_test_efreet_mime_magic_words_invalid);
   tcase_add_test(tc, efreet_test_efreet_mime_magic_priority);
   tcase_add_test(tc, efreet_test_efreet_mime_magic_extension);
   tcase_add_test(tc, efreet_test_efreet_mime_magic_cut);
   tcase_add_test(tc, efreet_test_efreet_mime_magic_damaged);
   tcase_add_test(tc, efreet_test_efreet_mime_fallback_text);
#ifndef _WIN32
   tcase_add_test(tc, efreet_test_efreet_cache_builders_start_no_daemon);
   tcase_add_test(tc, efreet_test_efreet_cache_builders_not_regular);
   tcase_add_test(tc, efreet_test_icon_cache_inherited_svg);
   tcase_add_test(tc, efreet_test_icon_cache_user_svg);
#endif
}
