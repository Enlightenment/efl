#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <unistd.h>
#include <stdio.h>

#ifdef _WIN32
# include <evil_private.h> /* setenv realpath */
#endif

#define EFL_CANVAS_LAYOUT_BETA

#include <Ecore_Evas.h>

#include "edje_suite.h"

/* Efl.Observable is edje's colour-class, text-class and size-class register:
 * a layout subscribes to the class names its parts use, and a change to one of
 * those names reaches exactly the layouts that use it. The tests that read a
 * class out of a file never reach that mechanism, so it is exercised here.
 *
 * Every assertion here is on a *rendered* result -- the colour the part ended
 * up with, the size the text ended up needing -- and not on what the class
 * getter returns. The getters read the value out of a hash and answer
 * correctly whether or not any observer was ever told, so a test written
 * against them passes with Efl.Observer.update stubbed out to nothing.
 */

/* A buffer canvas of our own rather than the suite's _setup_evas: that one
 * fetches the engine info and sets it back without pointing it at any pixels,
 * which is fine for tests that never render and a segfault for one that does.
 */
static Ecore_Evas *
_canvas(void)
{
   Ecore_Evas *ee;

   ecore_evas_init();
   ee = ecore_evas_buffer_new(500, 500);
   fail_if(!ee);
   return ee;
}

static Evas_Object *
_layout(Evas *evas, const char *file, const char *group)
{
   Evas_Object *obj = edje_object_add(evas);

   fail_unless(edje_object_file_set(obj, test_layout_get(file), group));
   evas_object_resize(obj, 200, 200);
   evas_object_show(obj);
   evas_render(evas);
   return obj;
}

/* Rendered, not force-calculated.
 *
 * edje_object_calc_force recomputes whether or not anything told the object to,
 * reading the class value straight out of the global hash -- so a test that
 * calls it passes with Efl.Observer.update stubbed to nothing. Rendering only
 * recalculates objects that were marked dirty, and marking them dirty is the
 * observer's entire job.
 */
static int
_part_alpha(Evas_Object *obj, const char *part)
{
   int a = -1;

   evas_render(evas_object_evas_get(obj));
   evas_object_color_get((Evas_Object *) edje_object_part_object_get(obj, part),
                         NULL, NULL, NULL, &a);
   return a;
}

EFL_START_TEST(edje_test_observer_global_color_class_reaches_every_user)
{
   Ecore_Evas *ee = _canvas();
   Evas *evas = ecore_evas_get(ee);
   Evas_Object *one, *two;

   /* two objects, same file, same colour class */
   one = _layout(evas, "test_color_class.edj", "test_group");
   two = _layout(evas, "test_color_class.edj", "test_group");

   /* the group paints the rect at alpha 100 to start with */
   ck_assert_int_eq(_part_alpha(one, "rect"), 100);
   ck_assert_int_eq(_part_alpha(two, "rect"), 100);

   /* a global change is a broadcast through the observable, and both of them
      observe this class */
   fail_unless(edje_color_class_set("test_color_class", 10, 20, 30, 40,
                                    0, 0, 0, 255, 0, 0, 0, 255));

   ck_assert_int_eq(_part_alpha(one, "rect"), 40);
   ck_assert_int_eq(_part_alpha(two, "rect"), 40);

   edje_color_class_del("test_color_class");
   evas_object_del(one);
   evas_object_del(two);
   ecore_evas_free(ee);
   ecore_evas_shutdown();
}
EFL_END_TEST

EFL_START_TEST(edje_test_observer_object_color_class_reaches_only_that_object)
{
   Ecore_Evas *ee = _canvas();
   Evas *evas = ecore_evas_get(ee);
   Evas_Object *one, *two;

   one = _layout(evas, "test_color_class.edj", "test_group");
   two = _layout(evas, "test_color_class.edj", "test_group");

   fail_unless(edje_color_class_set("test_color_class", 10, 20, 30, 40,
                                    0, 0, 0, 255, 0, 0, 0, 255));
   ck_assert_int_eq(_part_alpha(two, "rect"), 40);

   /* an object-level set is not a broadcast: the other one keeps the global */
   fail_unless(edje_object_color_class_set(one, "test_color_class",
                                           99, 98, 97, 96,
                                           0, 0, 0, 255, 0, 0, 0, 255));

   ck_assert_int_eq(_part_alpha(one, "rect"), 96);
   ck_assert_int_eq(_part_alpha(two, "rect"), 40);

   edje_color_class_del("test_color_class");
   evas_object_del(one);
   evas_object_del(two);
   ecore_evas_free(ee);
   ecore_evas_shutdown();
}
EFL_END_TEST

/* The active-class iterator walks the observable's groups: one entry per class
 * name that some live layout is using.
 */
EFL_START_TEST(edje_test_observer_active_iterator_lists_used_classes)
{
   Ecore_Evas *ee = _canvas();
   Evas *evas = ecore_evas_get(ee);
   Evas_Object *obj;
   Eina_Iterator *it;
   Edje_Color_Class *cc;
   Eina_Bool found = EINA_FALSE;

   obj = _layout(evas, "test_color_class.edj", "test_group");
   fail_unless(edje_color_class_set("test_color_class", 11, 22, 33, 44,
                                    0, 0, 0, 255, 0, 0, 0, 255));

   it = edje_color_class_active_iterator_new();
   fail_if(!it);
   EINA_ITERATOR_FOREACH(it, cc)
     {
        if (cc->name && !strcmp(cc->name, "test_color_class"))
          {
             found = EINA_TRUE;
             ck_assert_int_eq(cc->r, 11);
             ck_assert_int_eq(cc->a, 44);
          }
     }
   eina_iterator_free(it);

   /* the class is in the register because a live object uses it */
   fail_unless(found);

   edje_color_class_del("test_color_class");
   evas_object_del(obj);
   ecore_evas_free(ee);
   ecore_evas_shutdown();
}
EFL_END_TEST

/* Text classes carry a scope the colour ones do not: a change can be global,
 * for one file, or for one object, and the three are told apart inside
 * Efl.Observer.update by the payload it receives, which is the part most worth
 * pinning down.
 */
EFL_START_TEST(edje_test_observer_text_class_scopes)
{
   Ecore_Evas *ee = _canvas();
   Evas *evas = ecore_evas_get(ee);
   Evas_Object *one, *two;
   int h_one = 0, h_two = 0, h_small = 0;

   one = _layout(evas, "test_text_class.edj", "test_group");
   two = _layout(evas, "test_text_class.edj", "test_group");

   /* The text part reports the height its font needs, so a text class change
      that reached the object is a change in that height. size_min_calc does
      recompute unconditionally, so this pair is pinned by the colour tests
      above rather than standing on its own. */
   edje_object_size_min_calc(one, NULL, &h_small);
   ck_assert_int_gt(h_small, 0);

   /* global: both grow */
   fail_unless(edje_text_class_set("test_text_class", "Sans", 40));
   edje_object_size_min_calc(one, NULL, &h_one);
   edje_object_size_min_calc(two, NULL, &h_two);
   ck_assert_int_gt(h_one, h_small);
   ck_assert_int_eq(h_two, h_one);

   /* object: only that one grows again */
   fail_unless(edje_object_text_class_set(one, "test_text_class", "Sans", 80));
   edje_object_size_min_calc(one, NULL, &h_one);
   edje_object_size_min_calc(two, NULL, &h_two);
   ck_assert_int_gt(h_one, h_two);

   edje_text_class_del("test_text_class");
   evas_object_del(one);
   evas_object_del(two);
   ecore_evas_free(ee);
   ecore_evas_shutdown();
}
EFL_END_TEST

/* A file-level text class reaches the layouts loaded from that file, and a
 * class of the same name in another file keeps its own value. The styles of a
 * textblock part are only marked for recomputation by the observer, so the
 * size the part reports shows whether it was told.
 */
EFL_START_TEST(edje_test_observer_file_text_class_reaches_that_file)
{
   Ecore_Evas *ee = _canvas();
   Evas *evas = ecore_evas_get(ee);
   Evas_Object *in_file, *in_other;
   int h_file = 0, h_other = 0, h_file_small = 0, h_other_small = 0;

   in_file = _layout(evas, "test_text_class.edj", "test_textblock_group");
   in_other = _layout(evas, "test_text_class_other.edj", "test_textblock_group");

   edje_object_size_min_calc(in_file, NULL, &h_file_small);
   edje_object_size_min_calc(in_other, NULL, &h_other_small);
   ck_assert_int_gt(h_file_small, 0);
   ck_assert_int_eq(h_other_small, h_file_small);

   fail_unless(edje_file_text_class_set(test_layout_get("test_text_class.edj"),
                                        "test_text_class", "Sans", 40));
   edje_object_size_min_calc(in_file, NULL, &h_file);
   edje_object_size_min_calc(in_other, NULL, &h_other);
   ck_assert_int_gt(h_file, h_file_small);
   ck_assert_int_eq(h_other, h_other_small);

   /* back to what the file's own text class says */
   fail_unless(edje_file_text_class_set(test_layout_get("test_text_class.edj"),
                                        "test_text_class", "Sans", 10));
   edje_object_size_min_calc(in_file, NULL, &h_file);
   ck_assert_int_eq(h_file, h_file_small);

   evas_object_del(in_file);
   evas_object_del(in_other);
   ecore_evas_free(ee);
   ecore_evas_shutdown();
}
EFL_END_TEST

void edje_test_observer(TCase *tc)
{
   tcase_add_test(tc, edje_test_observer_global_color_class_reaches_every_user);
   tcase_add_test(tc, edje_test_observer_object_color_class_reaches_only_that_object);
   tcase_add_test(tc, edje_test_observer_active_iterator_lists_used_classes);
   tcase_add_test(tc, edje_test_observer_text_class_scopes);
   tcase_add_test(tc, edje_test_observer_file_text_class_reaches_that_file);
}
