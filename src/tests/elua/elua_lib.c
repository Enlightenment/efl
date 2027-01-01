#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdlib.h>
#include <stdio.h>
#include <unistd.h>

#ifdef _WIN32
# include <evil_private.h> /* setenv unsetenv */
#endif

#include <Eina.h>
#include <Elua.h>

#include "elua_suite.h"

EFL_START_TEST(elua_api)
{
    Elua_State *st;
    lua_State *lst;
    FILE *f;
    int fd;
    const char *cargv[2];
    const char arg1[] = "test";
    const char arg2[] = "test";
    int quit = 0;
    cargv[0] = arg1;
    cargv[1] = arg2;
    char *spath = NULL;
    Eina_Tmpstr *tmpf = NULL;

    st = elua_state_new("test");
    fail_if(!st);

    /* test env vars */
    setenv("ELUA_CORE_DIR", "foo", 1);
    setenv("ELUA_MODULES_DIR", "bar", 1);
    setenv("ELUA_APPS_DIR", "baz", 1);
    elua_state_dirs_fill(st, EINA_FALSE);

    spath = eina_file_path_sanitize("foo");
    fail_if(strcmp(elua_state_core_dir_get(st), spath));
    free(spath);
    spath = eina_file_path_sanitize("bar");
    fail_if(strcmp(elua_state_mod_dir_get(st), spath));
    free(spath);
    spath = eina_file_path_sanitize("baz");
    fail_if(strcmp(elua_state_apps_dir_get(st), spath));
    free(spath);
    unsetenv("ELUA_CORE_DIR");
    unsetenv("ELUA_MODULES_DIR");
    unsetenv("ELUA_APPS_DIR");

    /* now fill it properly */
    elua_state_dirs_set(st, ELUA_CORE_DIR, ELUA_MODULES_DIR, ELUA_APPS_DIR);
    spath = eina_file_path_sanitize(ELUA_CORE_DIR);
    fail_if(strcmp(elua_state_core_dir_get(st), spath));
    free(spath);
    spath = eina_file_path_sanitize(ELUA_MODULES_DIR);
    fail_if(strcmp(elua_state_mod_dir_get(st), spath));
    free(spath);
    spath = eina_file_path_sanitize(ELUA_APPS_DIR);
    fail_if(strcmp(elua_state_apps_dir_get(st), spath));
    free(spath);

    /* needed for later setup, but untestable alone */
    elua_state_include_path_add(st, ELUA_BINDINGS_DIR);

    lst = elua_state_lua_state_get(st);
    fail_if(!lst);

    fail_if(elua_state_from_lua_state_get(lst) != st);

    fail_if(strcmp(elua_state_prog_name_get(st), "test"));

    fail_if(!elua_state_setup(st));

    fail_if(!elua_state_require_ref_push(st));
    fail_if(lua_type(lst, -1) != LUA_TFUNCTION);
    lua_pop(lst, 1);

    fail_if(!elua_state_appload_ref_push(st));
    fail_if(lua_type(lst, -1) != LUA_TFUNCTION);
    lua_pop(lst, 1);

    fd = eina_file_mkstemp("tmpXXXXXX", &tmpf);
    fail_if(fd < 0);
    f = fdopen(fd, "wb");
    fail_if(!f);
    fprintf(f, "return 5\n");
    fclose(f);
    fail_if(!elua_util_file_run(st, tmpf));
    fail_if(lua_tointeger(lst, -1) != 5);
    lua_pop(lst, 1);
    fail_if(remove(tmpf));

    /* halfassed testing here, but not possible otherwise */
    fail_if(elua_util_error_report(st, 0));
    lua_pushliteral(lst, "msg");
    fail_if(!elua_util_error_report(st, 5));
    fail_if(lua_gettop(lst) > 0);

    f = fopen(tmpf, "wb");
    fail_if(!f);
    fprintf(f, "return true");
    fclose(f);
    cargv[1] = tmpf;
    fail_if(!elua_util_script_run(st, 2, (char **)cargv, 1, &quit));
    fail_if(quit != 1);

    f = fopen(tmpf, "wb");
    fail_if(!f);
    fprintf(f, "return false");
    fclose(f);
    fail_if(!elua_util_script_run(st, 2, (char **)cargv, 1, &quit));
    fail_if(quit != 0);
    fail_if(remove(tmpf));

    /* elua API here tries accessing files by relative path,
     * prevent any unintentional file accesses in cwd
     */
    fail_if(chdir(TESTS_SRC_DIR));

    fail_if(!elua_util_require(st, "util"));
    fail_if(!elua_util_string_run(st, "return 1337", "foo"));
    fail_if(elua_util_string_run(st, "foo bar", "foo")); /* invalid code */
    fail_if(elua_util_app_load(st, "test"));
    fail_if(lua_type(lst, -1) != LUA_TFUNCTION);
    lua_pop(lst, 1);
    fail_if(!elua_util_app_load(st, "non_existent_app"));
    fail_if(lua_type(lst, -1) != LUA_TSTRING);
    lua_pop(lst, 1);
    fail_if(elua_io_loadfile(st, ELUA_CORE_DIR "/util.lua"));
    fail_if(lua_type(lst, -1) != LUA_TFUNCTION);
    lua_pop(lst, 1);
    fail_if(!elua_io_loadfile(st, ELUA_CORE_DIR "/non_existent_file.lua"));
    fail_if(lua_type(lst, -1) != LUA_TSTRING);
    lua_pop(lst, 1);

    elua_state_free(st);
    eina_tmpstr_del(tmpf);
}
EFL_END_TEST

static void
_script_run(Elua_State *st, const char *path, int value)
{
   lua_State *lst = elua_state_lua_state_get(st);
   FILE *f;

   f = fopen(path, "wb");
   ck_assert_ptr_ne(f, NULL);
   fprintf(f, "return %d\n", value);
   fclose(f);

   ck_assert_int_eq(elua_io_loadfile(st, path), 0);
   ck_assert_int_eq(lua_pcall(lst, 0, 1, 0), 0);
   ck_assert_int_eq(lua_tointeger(lst, -1), value);
   lua_pop(lst, 1);
}

/* The bytecode kept next to a script is replaced when the script changes. */
EFL_START_TEST(elua_bytecode_replaced)
{
   Elua_State *st;
   Eina_Tmpstr *dir;
   char script[PATH_MAX], bytecode[PATH_MAX + 1];

   ck_assert(eina_file_mkdtemp("elua_cache_XXXXXX", &dir));
   snprintf(script, sizeof(script), "%s/script.lua", dir);
   snprintf(bytecode, sizeof(bytecode), "%sc", script);
   st = elua_state_new("test");
   ck_assert_ptr_ne(st, NULL);

   _script_run(st, script, 1);
   ck_assert_int_eq(access(bytecode, F_OK), 0);
   _script_run(st, script, 2);
   ck_assert_int_eq(access(bytecode, F_OK), 0);

   elua_state_free(st);
   ck_assert_int_eq(unlink(bytecode), 0);
   ck_assert_int_eq(unlink(script), 0);
   ck_assert_int_eq(rmdir(dir), 0);
   eina_tmpstr_del(dir);
}
EFL_END_TEST

void elua_lib_test(TCase *tc)
{
   tcase_add_test(tc, elua_api);
   tcase_add_test(tc, elua_bytecode_replaced);
}

