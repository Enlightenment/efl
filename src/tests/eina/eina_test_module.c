/* EINA - EFL data type library
 * Copyright (C) 2008 Cedric Bail
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library;
 * if not, see <http://www.gnu.org/licenses/>.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>

#include <Eina.h>

#include "eina_suite.h"

static Eina_Bool list_cb(Eina_Module *m, void *data EINA_UNUSED)
{
   int *sym;
   const char *file;

   /* the reference count */
   fail_if(!eina_module_load(m));
   /* get */
   sym = eina_module_symbol_get(m, "dummy_symbol");
   fail_if(!sym);
   fail_if(*sym != 0xbad);
   file = eina_module_file_get(m);
   fail_if(!file);
   fail_if(eina_module_unload(m));

   return EINA_TRUE;
}


EFL_START_TEST(eina_module_load_unload)
{
   Eina_Array *_modules;
   unsigned int i;
   Eina_Array_Iterator it;
   Eina_Module *module;	
   
   _modules = eina_module_list_get(NULL,
                                   PACKAGE_BUILD_DIR "/src/tests/eina",
                                   EINA_TRUE,
                                   &list_cb,
                                   NULL);
   fail_if(!_modules);
   eina_module_list_load(_modules);
   eina_module_list_unload(_modules);
   eina_module_list_free(_modules);
   EINA_ARRAY_ITER_NEXT(_modules, i, module, it)
     free(module);
   eina_array_free(_modules);
}
EFL_END_TEST

EFL_START_TEST(eina_module_find_test)
{
   Eina_Array *_modules;

   _modules = eina_module_list_get(NULL,
                                   PACKAGE_BUILD_DIR "/src/tests/eina",
                                   EINA_TRUE,
                                   &list_cb,
                                   NULL);
   fail_if(!_modules);
   fail_if(eina_module_find(_modules, NULL) != NULL);
}
EFL_END_TEST

static int _builtin_answer = 42;
static int _builtin_init_count = 0;
static int _builtin_shutdown_count = 0;

static Eina_Bool
_builtin_one_init(void)
{
   _builtin_init_count++;
   return EINA_TRUE;
}

static void
_builtin_one_shutdown(void)
{
   _builtin_shutdown_count++;
}

static Eina_Bool
_builtin_two_init(void)
{
   return EINA_FALSE;
}

static const Eina_Module_Builtin_Symbol _builtin_one_symbols[] = {
   { "answer", &_builtin_answer },
   { NULL, NULL }
};

static const Eina_Module_Builtin _builtin_table[] = {
   { "eina/test", "one", _builtin_one_init, _builtin_one_shutdown,
     _builtin_one_symbols },
   { "eina/test", "two", _builtin_two_init, NULL, NULL },
   { NULL, NULL, NULL, NULL, NULL }
};

EFL_START_TEST(eina_test_module_builtin_new)
{
   Eina_Module *m;

   eina_module_builtin_register(_builtin_table);

   m = eina_module_builtin_new("eina/test", "one");
   fail_if(!m);
   ck_assert_str_eq(eina_module_file_get(m), "builtin:eina/test/one");
   fail_if(!eina_module_free(m));

   fail_if(eina_module_builtin_new("eina/test", "none") != NULL);
   fail_if(eina_module_builtin_new("eina/other", "one") != NULL);
}
EFL_END_TEST

EFL_START_TEST(eina_test_module_builtin_load)
{
   Eina_Module *m;

   _builtin_init_count = 0;
   _builtin_shutdown_count = 0;
   eina_module_builtin_register(_builtin_table);

   m = eina_module_builtin_new("eina/test", "one");
   fail_if(!m);
   fail_if(!eina_module_load(m));
   ck_assert_int_eq(_builtin_init_count, 1);
   fail_if(!eina_module_load(m));
   ck_assert_int_eq(_builtin_init_count, 1);
   fail_if(!eina_module_symbol_get(m, "answer"));
   ck_assert_int_eq(*(int *)eina_module_symbol_get(m, "answer"), 42);
   fail_if(eina_module_symbol_get(m, "missing") != NULL);

   fail_if(eina_module_unload(m));
   ck_assert_int_eq(_builtin_shutdown_count, 0);
   fail_if(!eina_module_unload(m));
   ck_assert_int_eq(_builtin_shutdown_count, 1);
   fail_if(!eina_module_free(m));

   m = eina_module_builtin_new("eina/test", "two");
   fail_if(!m);
   eina_error_set(0);
   fail_if(eina_module_load(m));
   fail_if(eina_error_get() != EINA_ERROR_MODULE_INIT_FAILED);
   fail_if(!eina_module_free(m));
}
EFL_END_TEST

EFL_START_TEST(eina_test_module_builtin_list)
{
   Eina_Array *modules;
   Eina_Module *m;

   _builtin_init_count = 0;
   _builtin_shutdown_count = 0;
   eina_module_builtin_register(_builtin_table);

   modules = eina_module_builtin_list_get(NULL, "eina/test");
   fail_if(!modules);
   ck_assert_int_eq(eina_array_count(modules), 2);

   eina_module_list_load(modules);
   ck_assert_int_eq(_builtin_init_count, 1);

   m = eina_module_find(modules, "one");
   fail_if(!m);
   ck_assert_str_eq(eina_module_file_get(m), "builtin:eina/test/one");
   fail_if(eina_module_find(modules, "three") != NULL);

   eina_module_list_unload(modules);
   ck_assert_int_eq(_builtin_shutdown_count, 1);
   eina_module_list_free(modules);
   eina_array_free(modules);
}
EFL_END_TEST

EFL_START_TEST(eina_test_module_builtin_register_twice)
{
   Eina_Array *modules;

   eina_module_builtin_register(_builtin_table);
   eina_module_builtin_register(_builtin_table);

   modules = eina_module_builtin_list_get(NULL, "eina/test");
   fail_if(!modules);
   ck_assert_int_eq(eina_array_count(modules), 2);
   eina_module_list_free(modules);
   eina_array_free(modules);
}
EFL_END_TEST

extern int eina_test_builtin_init_count;
extern int eina_test_builtin_shutdown_count;
extern int eina_test_builtin_answer;
extern Eina_Bool _eina_module_builtin_init_eina_test_builtin(void);
extern void _eina_module_builtin_shutdown_eina_test_builtin(void);
extern const Eina_Module_Builtin_Symbol _eina_module_builtin_symbols_eina_test_builtin[];

static const Eina_Module_Builtin _macro_table[] = {
   { "eina/macro", "gen",
     _eina_module_builtin_init_eina_test_builtin,
     _eina_module_builtin_shutdown_eina_test_builtin,
     _eina_module_builtin_symbols_eina_test_builtin },
   { NULL, NULL, NULL, NULL, NULL }
};

EFL_START_TEST(eina_test_module_builtin_macros)
{
   Eina_Module *m;

   eina_test_builtin_init_count = 0;
   eina_test_builtin_shutdown_count = 0;
   eina_module_builtin_register(_macro_table);

   m = eina_module_builtin_new("eina/macro", "gen");
   fail_if(!m);
   fail_if(!eina_module_load(m));
   ck_assert_int_eq(eina_test_builtin_init_count, 1);
   fail_if(eina_module_symbol_get(m, "answer") != &eina_test_builtin_answer);
   fail_if(!eina_module_unload(m));
   ck_assert_int_eq(eina_test_builtin_shutdown_count, 1);
   fail_if(!eina_module_free(m));
}
EFL_END_TEST

void
eina_test_module(TCase *tc)
{
   tcase_add_test(tc, eina_module_load_unload);
   tcase_add_test(tc, eina_module_find_test);
   tcase_add_test(tc, eina_test_module_builtin_new);
   tcase_add_test(tc, eina_test_module_builtin_load);
   tcase_add_test(tc, eina_test_module_builtin_list);
   tcase_add_test(tc, eina_test_module_builtin_register_twice);
   tcase_add_test(tc, eina_test_module_builtin_macros);
}
