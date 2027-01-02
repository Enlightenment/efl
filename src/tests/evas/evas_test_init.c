#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#ifndef _WIN32
# include <sys/resource.h>
#endif

#include <Ecore.h>
#include <Eet.h>
#include <Evas.h>
#include <Ecore_Evas.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

EFL_START_TEST(evas_simple)
{
}
EFL_END_TEST

/* The image load errors get their ids from eina, which forgets them when its
 * last user is gone. */
EFL_START_TEST(evas_load_errors_after_eina_restart)
{
   Eina_Error before, after;
   Evas_Object *img;
   Evas *e;
   int i, eina_users = 0;

   before = EFL_GFX_IMAGE_LOAD_ERROR_DOES_NOT_EXIST;
   ck_assert_int_eq(ecore_evas_shutdown(), 0);
   while (evas_shutdown() > 0);
   while (eina_shutdown() > 0) eina_users++;

   for (i = 0; i <= eina_users; i++) eina_init();
   /* takes the ids which were given out before */
   for (i = 0; i < 64; i++)
     {
        ck_assert_int_ne(eina_error_msg_static_register("Not an image error"), 0);
     }
   evas_init();
   ecore_evas_init();

   after = EFL_GFX_IMAGE_LOAD_ERROR_DOES_NOT_EXIST;
   ck_assert_int_ne(before, after);
   ck_assert_str_eq(eina_error_msg_get(after),
                    "File (or file path) does not exist");

   e = _setup_evas();
   img = evas_object_image_add(e);
   evas_object_image_file_set(img, "/does/not/exist.png", NULL);
   ck_assert_int_eq(evas_object_image_load_error_get(img),
                    EVAS_LOAD_ERROR_DOES_NOT_EXIST);
   evas_free(e);
}
EFL_END_TEST

/* ... but keeps them for as long as something else uses it. */
EFL_START_TEST(evas_load_errors_after_evas_restart)
{
   Eina_Error before = EFL_GFX_IMAGE_LOAD_ERROR_DOES_NOT_EXIST;

   eina_init();
   ck_assert_int_eq(ecore_evas_shutdown(), 0);
   while (evas_shutdown() > 0);
   evas_init();
   ecore_evas_init();
   ck_assert_int_eq(EFL_GFX_IMAGE_LOAD_ERROR_DOES_NOT_EXIST, before);
   eina_shutdown();
}
EFL_END_TEST

#ifndef _WIN32
/* With no file descriptor left, evas_init() fails after ecore_init(), on the
 * pipe of the async events. The test holds eet and ecore, so that no init
 * before that one runs for the first time and fails too. */
EFL_START_TEST(evas_init_failure_unwinds_ecore)
{
   struct rlimit limit, none;
   int users, inited;

   ck_assert_int_eq(ecore_evas_shutdown(), 0);
   while (evas_shutdown() > 0);
   ck_assert_int_gt(eet_init(), 0);
   users = ecore_init();
   ck_assert_int_eq(getrlimit(RLIMIT_NOFILE, &limit), 0);
   none = limit;
   none.rlim_cur = 0;
   ck_assert_int_eq(setrlimit(RLIMIT_NOFILE, &none), 0);
   inited = evas_init();
   ck_assert_int_eq(setrlimit(RLIMIT_NOFILE, &limit), 0);
   ck_assert_int_eq(inited, 0);
   ck_assert_int_eq(ecore_shutdown(), users - 1);

   ck_assert_int_eq(evas_init(), 1);
   ck_assert_int_eq(ecore_evas_init(), 1);
   eet_shutdown();
}
EFL_END_TEST
#endif

void evas_test_init(TCase *tc)
{
   tcase_add_test(tc, evas_simple);
   tcase_add_test(tc, evas_load_errors_after_eina_restart);
   tcase_add_test(tc, evas_load_errors_after_evas_restart);
#ifndef _WIN32
   tcase_add_test(tc, evas_init_failure_unwinds_ecore);
#endif
}
