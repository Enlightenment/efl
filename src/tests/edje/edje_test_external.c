#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Elementary.h>

#include "edje_suite.h"

static int
_edje_refs(void)
{
   int refs = edje_init();

   edje_shutdown();
   return refs - 1;
}

static void
_iterate(void)
{
   int i;

   for (i = 0; i < 3; i++)
     ecore_main_loop_iterate();
}

static Evas_Object *
_external_add(Evas *evas, const char *group)
{
   Evas_Object *obj;

   obj = edje_object_add(evas);
   fail_unless(edje_object_file_set(obj, test_layout_get("test_external.edj"), group));
   fail_if(!edje_object_part_external_object_get(obj, "widget"));
   evas_object_show(obj);
   return obj;
}

static Eina_Bool
_idle_count_cb(void *data)
{
   int *count = data;

   (*count)++;
   return ECORE_CALLBACK_RENEW;
}

/* Deleting the last widget of the externals must not run the main loop from
 * its destructor, and still releases elementary afterwards. */
EFL_START_TEST(edje_test_external_delete_without_elm_init)
{
   Evas *evas = _setup_evas();
   Ecore_Idle_Enterer *idler;
   Evas_Object *obj;
   int refs, idles = 0;

   refs = _edje_refs();
   obj = _external_add(evas, "button");
   ck_assert_int_gt(_edje_refs(), refs);

   idler = ecore_idle_enterer_add(_idle_count_cb, &idles);
   evas_object_del(obj);
   ck_assert_int_eq(idles, 0);
   ecore_idle_enterer_del(idler);

   _iterate();
   ck_assert_int_eq(_edje_refs(), refs);
}
EFL_END_TEST

EFL_START_TEST(edje_test_external_add_before_release)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj;
   int refs, held;

   refs = _edje_refs();
   obj = _external_add(evas, "button");
   held = _edje_refs();
   evas_object_del(obj);

   obj = _external_add(evas, "button");
   _iterate();
   ck_assert_int_eq(_edje_refs(), held);

   evas_object_del(obj);
   _iterate();
   ck_assert_int_eq(_edje_refs(), refs);
}
EFL_END_TEST

EFL_START_TEST(edje_test_external_delete_with_elm_init)
{
   Evas *evas = _setup_evas();
   int refs;

   refs = _edje_refs();
   ck_assert_int_eq(elm_init(0, NULL), 1);
   evas_object_del(_external_add(evas, "button"));

   /* with elementary held by the application, nothing waits for the loop */
   ck_assert_int_eq(elm_shutdown(), 0);
   ck_assert_int_eq(_edje_refs(), refs);
}
EFL_END_TEST

/* The release of elementary can drop the last reference on edje, which unloads
 * the module it was started from. */
EFL_START_TEST(edje_test_external_release_after_edje_shutdown)
{
   Evas *evas = _setup_evas();

   evas_object_del(_external_add(evas, "button"));
   edje_shutdown();
   _iterate();
   ck_assert_int_eq(edje_init(), 1);
}
EFL_END_TEST

/* An elm_shutdown() too many drops the reference of the externals, and the
 * module can then be unloaded before its release ran. */
EFL_START_TEST(edje_test_external_unloaded_before_release)
{
   Evas *evas = _setup_evas();

   evas_object_del(_external_add(evas, "button"));
   elm_shutdown();
   edje_shutdown();
   _iterate();
   ck_assert_int_eq(edje_init(), 1);
}
EFL_END_TEST

void
edje_test_external(TCase *tc)
{
#ifndef EFL_STATIC
   tcase_add_test(tc, edje_test_external_delete_without_elm_init);
   tcase_add_test(tc, edje_test_external_add_before_release);
   tcase_add_test(tc, edje_test_external_delete_with_elm_init);
   tcase_add_test(tc, edje_test_external_release_after_edje_shutdown);
   tcase_add_test(tc, edje_test_external_unloaded_before_release);
#else
   (void)tc;
#endif
}
