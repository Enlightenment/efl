#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#define EFL_CANVAS_LAYOUT_BETA

#include "edje_suite.h"
#include <Ecore_Evas.h>

#define PART(name) efl_part(obj, name)

static void
_count_errors_cb(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                 const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                 int line EINA_UNUSED, const char *fmt EINA_UNUSED,
                 void *data, va_list args EINA_UNUSED)
{
   if (level <= EINA_LOG_LEVEL_ERR) (*(int *)data)++;
}

static Evas_Object *
_part_api_layout_add(Evas *evas)
{
   Evas_Object *obj = edje_object_add(evas);

   fail_unless(efl_file_simple_load(obj, test_layout_get("test_part_api.edj"), "first"));
   evas_object_resize(obj, 100, 100);

   return obj;
}

/* Loading another group of the same file is what restyles a layout: the
 * parts are all made anew and what the application set is applied again. */
static void
_part_api_layout_restyle(Evas_Object *obj)
{
   fail_unless(efl_file_simple_load(obj, test_layout_get("test_part_api.edj"), "second"));
}

EFL_START_TEST(edje_test_part_text_override_underline_type_keeps_others)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   const Evas_Object *before;
   unsigned char r, g, b, a;

   before = edje_object_part_object_get(obj, "block");
   efl_text_color_set(PART("block"), 10, 20, 30, 255);
   efl_text_underline_type_set(PART("block"), EFL_TEXT_STYLE_UNDERLINE_TYPE_DOUBLE);

   _part_api_layout_restyle(obj);
   ck_assert_ptr_ne(edje_object_part_object_get(obj, "block"), before);

   efl_text_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 10);
   ck_assert_int_eq(g, 20);
   ck_assert_int_eq(b, 30);
   ck_assert_int_eq(efl_text_underline_type_get(edje_object_part_object_get(obj, "block")),
                    EFL_TEXT_STYLE_UNDERLINE_TYPE_DOUBLE);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_override_background_type)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   efl_text_background_type_set(PART("block"), EFL_TEXT_STYLE_BACKGROUND_TYPE_SOLID_COLOR);

   _part_api_layout_restyle(obj);
   ck_assert_int_eq(efl_text_background_type_get(PART("block")),
                    EFL_TEXT_STYLE_BACKGROUND_TYPE_SOLID_COLOR);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_override_ellipsis)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   efl_text_ellipsis_set(PART("block"), 0.5);

   _part_api_layout_restyle(obj);
   ck_assert_double_eq(efl_text_ellipsis_get(PART("block")), 0.5);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_override_underline_height)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   efl_text_underline_height_set(PART("block"), 2.5);

   _part_api_layout_restyle(obj);
   ck_assert_double_eq(efl_text_underline_height_get(edje_object_part_object_get(obj, "block")),
                       2.5);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_override_font_size_only)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   int errors = 0;

   efl_text_font_size_set(PART("block"), 20);

   eina_log_print_cb_set(_count_errors_cb, &errors);
   _part_api_layout_restyle(obj);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
   ck_assert_int_eq(efl_text_font_size_get(PART("block")), 20);
}
EFL_END_TEST

void
edje_test_part(TCase *tc)
{
   tcase_add_test(tc, edje_test_part_text_override_underline_type_keeps_others);
   tcase_add_test(tc, edje_test_part_text_override_background_type);
   tcase_add_test(tc, edje_test_part_text_override_ellipsis);
   tcase_add_test(tc, edje_test_part_text_override_underline_height);
   tcase_add_test(tc, edje_test_part_text_override_font_size_only);
}
