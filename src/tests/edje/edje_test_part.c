#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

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

static void
_part_text_style_set(Evas_Object *obj, const char *part)
{
   efl_text_underline_type_set(PART(part), EFL_TEXT_STYLE_UNDERLINE_TYPE_DOUBLE);
   efl_text_underline_height_set(PART(part), 2.5);
   efl_text_underline_dashed_width_set(PART(part), 4);
   efl_text_underline_dashed_gap_set(PART(part), 5);
   efl_text_strikethrough_type_set(PART(part), EFL_TEXT_STYLE_STRIKETHROUGH_TYPE_SINGLE);
   efl_text_effect_type_set(PART(part), EFL_TEXT_STYLE_EFFECT_TYPE_GLOW);
   efl_text_shadow_direction_set(PART(part), EFL_TEXT_STYLE_SHADOW_DIRECTION_TOP);
   efl_text_gfx_filter_set(PART(part), "filter");
   efl_text_font_source_set(PART(part), "source.edj");
   efl_text_font_fallbacks_set(PART(part), "Serif");
   efl_text_font_weight_set(PART(part), EFL_TEXT_FONT_WEIGHT_BOLD);
   efl_text_font_slant_set(PART(part), EFL_TEXT_FONT_SLANT_ITALIC);
   efl_text_font_width_set(PART(part), EFL_TEXT_FONT_WIDTH_CONDENSED);
   efl_text_font_lang_set(PART(part), "fr");
   efl_text_font_bitmap_scalable_set(PART(part), EFL_TEXT_FONT_BITMAP_SCALABLE_NONE);
   efl_text_multiline_set(PART(part), EINA_FALSE);
   efl_text_horizontal_align_set(PART(part), 0.25);
   efl_text_horizontal_align_auto_type_set(PART(part),
                                           EFL_TEXT_FORMAT_HORIZONTAL_ALIGNMENT_AUTO_TYPE_LOCALE);
   efl_text_vertical_align_set(PART(part), 0.75);
   efl_text_line_gap_set(PART(part), 3.0);
   efl_text_tab_stops_set(PART(part), 64);
   efl_text_password_set(PART(part), EINA_TRUE);
   efl_text_replacement_char_set(PART(part), "x");
}

static void
_part_text_style_check(Evas_Object *obj)
{
   ck_assert_int_eq(efl_text_underline_type_get(PART("block")),
                    EFL_TEXT_STYLE_UNDERLINE_TYPE_DOUBLE);
   ck_assert_double_eq(efl_text_underline_height_get(PART("block")), 2.5);
   ck_assert_int_eq(efl_text_underline_dashed_width_get(PART("block")), 4);
   ck_assert_int_eq(efl_text_underline_dashed_gap_get(PART("block")), 5);
   ck_assert_int_eq(efl_text_strikethrough_type_get(PART("block")),
                    EFL_TEXT_STYLE_STRIKETHROUGH_TYPE_SINGLE);
   ck_assert_int_eq(efl_text_effect_type_get(PART("block")), EFL_TEXT_STYLE_EFFECT_TYPE_GLOW);
   ck_assert_int_eq(efl_text_shadow_direction_get(PART("block")),
                    EFL_TEXT_STYLE_SHADOW_DIRECTION_TOP);
   ck_assert_str_eq(efl_text_gfx_filter_get(PART("block")), "filter");
   ck_assert_str_eq(efl_text_font_source_get(PART("block")), "source.edj");
   ck_assert_str_eq(efl_text_font_fallbacks_get(PART("block")), "Serif");
   ck_assert_int_eq(efl_text_font_weight_get(PART("block")), EFL_TEXT_FONT_WEIGHT_BOLD);
   ck_assert_int_eq(efl_text_font_slant_get(PART("block")), EFL_TEXT_FONT_SLANT_ITALIC);
   ck_assert_int_eq(efl_text_font_width_get(PART("block")), EFL_TEXT_FONT_WIDTH_CONDENSED);
   ck_assert_str_eq(efl_text_font_lang_get(PART("block")), "fr");
   ck_assert_int_eq(efl_text_font_bitmap_scalable_get(PART("block")),
                    EFL_TEXT_FONT_BITMAP_SCALABLE_NONE);
   ck_assert(!efl_text_multiline_get(PART("block")));
   ck_assert_double_eq(efl_text_horizontal_align_get(PART("block")), 0.25);
   ck_assert_int_eq(efl_text_horizontal_align_auto_type_get(PART("block")),
                    EFL_TEXT_FORMAT_HORIZONTAL_ALIGNMENT_AUTO_TYPE_LOCALE);
   ck_assert_double_eq(efl_text_vertical_align_get(PART("block")), 0.75);
   ck_assert_double_eq(efl_text_line_gap_get(PART("block")), 3.0);
   ck_assert_int_eq(efl_text_tab_stops_get(PART("block")), 64);
   ck_assert(efl_text_password_get(PART("block")));
   ck_assert_str_eq(efl_text_replacement_char_get(PART("block")), "x");
}

EFL_START_TEST(edje_test_part_text_style_getters)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   ck_assert(efl_text_multiline_get(PART("block")));
   ck_assert(!efl_text_password_get(PART("block")));

   _part_text_style_set(obj, "block");
   _part_text_style_check(obj);

   efl_text_multiline_set(PART("block"), EINA_TRUE);
   ck_assert(efl_text_multiline_get(PART("block")));
   efl_text_password_set(PART("block"), EINA_FALSE);
   ck_assert(!efl_text_password_get(PART("block")));

   efl_text_line_rel_gap_set(PART("block"), 1.5);
   ck_assert_double_eq(efl_text_line_rel_gap_get(PART("block")), 1.5);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_style_survives_restyle)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   _part_text_style_set(obj, "block");

   _part_api_layout_restyle(obj);
   _part_text_style_check(obj);

   /* the relative gap replaces the gap in pixels, also once applied again */
   efl_text_line_rel_gap_set(PART("block"), 1.5);
   fail_unless(efl_file_simple_load(obj, test_layout_get("test_part_api.edj"), "first"));
   ck_assert_double_eq(efl_text_line_rel_gap_get(PART("block")), 1.5);
   ck_assert_double_eq(efl_text_line_gap_get(PART("block")), 0.0);
}
EFL_END_TEST

static void
_part_text_other_style_set(Evas_Object *obj)
{
   efl_text_background_color_set(PART("block"), 1, 2, 3, 255);
   efl_text_glow_color_set(PART("block"), 2, 3, 4, 255);
   efl_text_secondary_glow_color_set(PART("block"), 3, 4, 5, 255);
   efl_text_color_set(PART("block"), 4, 5, 6, 255);
   efl_text_outline_color_set(PART("block"), 5, 6, 7, 255);
   efl_text_shadow_color_set(PART("block"), 6, 7, 8, 255);
   efl_text_strikethrough_color_set(PART("block"), 7, 8, 9, 255);
   efl_text_underline_color_set(PART("block"), 8, 9, 10, 255);
   efl_text_secondary_underline_color_set(PART("block"), 9, 10, 11, 255);
   efl_text_underline_dashed_color_set(PART("block"), 10, 11, 12, 255);
   efl_text_background_type_set(PART("block"), EFL_TEXT_STYLE_BACKGROUND_TYPE_SOLID_COLOR);
   efl_text_ellipsis_set(PART("block"), 0.5);
   efl_text_font_family_set(PART("block"), "Serif");
   efl_text_font_size_set(PART("block"), 20);
   efl_text_wrap_set(PART("block"), EFL_TEXT_FORMAT_WRAP_CHAR);
}

static void
_part_text_other_style_check(Evas_Object *obj)
{
   unsigned char r, g, b, a;

   efl_text_background_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 1);
   ck_assert_int_eq(g, 2);
   ck_assert_int_eq(b, 3);
   efl_text_glow_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 2);
   ck_assert_int_eq(g, 3);
   ck_assert_int_eq(b, 4);
   efl_text_secondary_glow_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 3);
   ck_assert_int_eq(g, 4);
   ck_assert_int_eq(b, 5);
   efl_text_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 4);
   ck_assert_int_eq(g, 5);
   ck_assert_int_eq(b, 6);
   efl_text_outline_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 5);
   ck_assert_int_eq(g, 6);
   ck_assert_int_eq(b, 7);
   efl_text_shadow_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 6);
   ck_assert_int_eq(g, 7);
   ck_assert_int_eq(b, 8);
   efl_text_strikethrough_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 7);
   ck_assert_int_eq(g, 8);
   ck_assert_int_eq(b, 9);
   efl_text_underline_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 8);
   ck_assert_int_eq(g, 9);
   ck_assert_int_eq(b, 10);
   efl_text_secondary_underline_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 9);
   ck_assert_int_eq(g, 10);
   ck_assert_int_eq(b, 11);
   efl_text_underline_dashed_color_get(PART("block"), &r, &g, &b, &a);
   ck_assert_int_eq(r, 10);
   ck_assert_int_eq(g, 11);
   ck_assert_int_eq(b, 12);
   ck_assert_int_eq(efl_text_background_type_get(PART("block")),
                    EFL_TEXT_STYLE_BACKGROUND_TYPE_SOLID_COLOR);
   ck_assert_double_eq(efl_text_ellipsis_get(PART("block")), 0.5);
   ck_assert_str_eq(efl_text_font_family_get(PART("block")), "Serif");
   ck_assert_int_eq(efl_text_font_size_get(PART("block")), 20);
   ck_assert_int_eq(efl_text_wrap_get(PART("block")), EFL_TEXT_FORMAT_WRAP_CHAR);
}

EFL_START_TEST(edje_test_part_text_style_survives_resize)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   edje_object_calc_force(obj);
   _part_text_style_set(obj, "block");
   _part_text_other_style_set(obj);

   evas_object_resize(obj, 200, 150);
   edje_object_calc_force(obj);
   _part_text_style_check(obj);
   _part_text_other_style_check(obj);

   efl_text_line_rel_gap_set(PART("block"), 1.5);
   evas_object_resize(obj, 120, 130);
   edje_object_calc_force(obj);
   ck_assert_double_eq(efl_text_line_rel_gap_get(PART("block")), 1.5);
}
EFL_END_TEST

static Evas_Coord
_part_text_native_w(Evas_Object *obj, const char *part)
{
   Evas_Coord w;

   edje_object_calc_force(obj);
   evas_object_textblock_size_native_get(edje_object_part_object_get(obj, part), &w, NULL);

   return w;
}

EFL_START_TEST(edje_test_part_text_replacement_char_masks_nothing)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   const char *const parts[] = { "block", "editable" };
   Evas_Coord plain;
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(parts); i++)
     {
        efl_text_set(PART(parts[i]), "iiiiiiiiii");
        plain = _part_text_native_w(obj, parts[i]);
        ck_assert(!efl_text_password_get(PART(parts[i])));

        efl_text_replacement_char_set(PART(parts[i]), "W");
        ck_assert_int_eq(_part_text_native_w(obj, parts[i]), plain);
        ck_assert(!efl_text_password_get(PART(parts[i])));
     }

   plain = _part_text_native_w(obj, "block");
   _part_api_layout_restyle(obj);
   efl_text_set(PART("block"), "iiiiiiiiii");
   ck_assert_int_eq(_part_text_native_w(obj, "block"), plain);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_password_entry_masks)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   Evas_Coord plain;

   efl_text_set(PART("block"), "iiiiiiiiii");
   plain = _part_text_native_w(obj, "block");

   efl_text_set(PART("secret"), "iiiiiiiiii");
   ck_assert(efl_text_password_get(PART("secret")));

   /* with no replacement character for a moment, it stays a password */
   efl_text_replacement_char_set(PART("secret"), NULL);
   efl_text_replacement_char_set(PART("secret"), "W");
   ck_assert(efl_text_password_get(PART("secret")));
   ck_assert_int_gt(_part_text_native_w(obj, "secret"), plain);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_legacy_replace_char_masks)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   Evas_Object *block;
   Evas_Coord plain;

   efl_text_set(PART("block"), "iiiiiiiiii");
   plain = _part_text_native_w(obj, "block");

   block = (Evas_Object *) edje_object_part_object_get(obj, "block");
   evas_object_textblock_replace_char_set(block, "W");
   ck_assert_int_gt(_part_text_native_w(obj, "block"), plain);
   ck_assert(efl_text_password_get(PART("block")));
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_align_survives_restyle)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   /* the last one is the current value of a fresh textblock */
   efl_text_horizontal_align_set(PART("block"), 1.0);
   efl_text_horizontal_align_set(PART("block"), 0.0);

   _part_api_layout_restyle(obj);
   ck_assert_double_eq(efl_text_horizontal_align_get(PART("block")), 0.0);
   ck_assert_int_eq(efl_text_horizontal_align_auto_type_get(PART("block")),
                    EFL_TEXT_FORMAT_HORIZONTAL_ALIGNMENT_AUTO_TYPE_NONE);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_auto_align_survives_restyle)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   efl_text_horizontal_align_auto_type_set(PART("block"),
                                           EFL_TEXT_FORMAT_HORIZONTAL_ALIGNMENT_AUTO_TYPE_LOCALE);
   efl_text_horizontal_align_set(PART("block"),
                                 efl_text_horizontal_align_get(PART("block")));

   _part_api_layout_restyle(obj);
   ck_assert_int_eq(efl_text_horizontal_align_auto_type_get(PART("block")),
                    EFL_TEXT_FORMAT_HORIZONTAL_ALIGNMENT_AUTO_TYPE_LOCALE);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_line_gap_replaces_relative_one)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);

   efl_text_line_rel_gap_set(PART("block"), 1.5);
   efl_text_line_gap_set(PART("block"), 3.0);

   _part_api_layout_restyle(obj);
   ck_assert_double_eq(efl_text_line_gap_get(PART("block")), 3.0);
   ck_assert_double_eq(efl_text_line_rel_gap_get(PART("block")), 0.0);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_text_override_on_part_turned_text)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   int errors = 0;

   _part_text_style_set(obj, "block");
   efl_canvas_layout_part_text_expand_set(PART("block"), EFL_CANVAS_LAYOUT_PART_TEXT_EXPAND_MAX_X);

   eina_log_print_cb_set(_count_errors_cb, &errors);
   fail_unless(efl_file_simple_load(obj, test_layout_get("test_part_api.edj"), "third"));
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
}
EFL_END_TEST

#define REFUSED(call) \
   do \
     { \
        int before = errors; \
        call; \
        ck_assert_int_eq(errors, before + 1); \
     } \
   while (0)

EFL_START_TEST(edje_test_part_text_style_on_text_part)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   int errors = 0;

   eina_log_print_cb_set(_count_errors_cb, &errors);
   _part_text_style_set(obj, "label");
   ck_assert_int_eq(errors, 23);
   REFUSED(efl_text_background_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_glow_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_secondary_glow_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_outline_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_shadow_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_strikethrough_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_underline_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_secondary_underline_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_underline_dashed_color_set(PART("label"), 1, 2, 3, 4));
   REFUSED(efl_text_background_type_set(PART("label"), EFL_TEXT_STYLE_BACKGROUND_TYPE_SOLID_COLOR));
   REFUSED(efl_text_ellipsis_set(PART("label"), 0.5));
   REFUSED(efl_text_font_family_set(PART("label"), "Serif"));
   REFUSED(efl_text_font_size_set(PART("label"), 20));
   REFUSED(efl_text_wrap_set(PART("label"), EFL_TEXT_FORMAT_WRAP_WORD));
   REFUSED(efl_text_line_rel_gap_set(PART("label"), 1.5));
   REFUSED(efl_canvas_layout_part_text_expand_set(PART("label"),
                                                  EFL_CANVAS_LAYOUT_PART_TEXT_EXPAND_MAX_X));

   errors = 0;
   ck_assert_int_eq(efl_text_underline_type_get(PART("label")), 0);
   ck_assert_double_eq(efl_text_underline_height_get(PART("label")), 0.0);
   ck_assert_int_eq(efl_text_underline_dashed_width_get(PART("label")), 0);
   ck_assert_int_eq(efl_text_underline_dashed_gap_get(PART("label")), 0);
   ck_assert_int_eq(efl_text_strikethrough_type_get(PART("label")), 0);
   ck_assert_int_eq(efl_text_effect_type_get(PART("label")), 0);
   ck_assert_int_eq(efl_text_shadow_direction_get(PART("label")), 0);
   ck_assert_ptr_eq(efl_text_gfx_filter_get(PART("label")), NULL);
   ck_assert_ptr_eq(efl_text_font_source_get(PART("label")), NULL);
   ck_assert_ptr_eq(efl_text_font_fallbacks_get(PART("label")), NULL);
   ck_assert_int_eq(efl_text_font_weight_get(PART("label")), 0);
   ck_assert_int_eq(efl_text_font_slant_get(PART("label")), 0);
   ck_assert_int_eq(efl_text_font_width_get(PART("label")), 0);
   ck_assert_ptr_eq(efl_text_font_lang_get(PART("label")), NULL);
   ck_assert_int_eq(efl_text_font_bitmap_scalable_get(PART("label")), 0);
   ck_assert(!efl_text_multiline_get(PART("label")));
   ck_assert_double_eq(efl_text_horizontal_align_get(PART("label")), 0.0);
   ck_assert_int_eq(efl_text_horizontal_align_auto_type_get(PART("label")), 0);
   ck_assert_double_eq(efl_text_vertical_align_get(PART("label")), 0.0);
   ck_assert_double_eq(efl_text_line_gap_get(PART("label")), 0.0);
   ck_assert_double_eq(efl_text_line_rel_gap_get(PART("label")), 0.0);
   ck_assert_int_eq(efl_text_tab_stops_get(PART("label")), 0);
   ck_assert(!efl_text_password_get(PART("label")));
   ck_assert_ptr_eq(efl_text_replacement_char_get(PART("label")), NULL);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_is_not_a_gfx_entity)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   const char *parts[] = { "rect", "block", "label", "table", "nothing" };
   unsigned int i;

   eina_log_domain_level_set("edje", EINA_LOG_LEVEL_ERR);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(parts); i++)
     {
        ck_assert(efl_isa(efl_part(obj, parts[i]), EFL_CANVAS_LAYOUT_PART_CLASS));
        ck_assert(!efl_isa(efl_part(obj, parts[i]), EFL_GFX_ENTITY_INTERFACE));
     }
}
EFL_END_TEST

static void
_count_warnings_cb(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                   const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                   int line EINA_UNUSED, const char *fmt EINA_UNUSED,
                   void *data, va_list args EINA_UNUSED)
{
   if (level == EINA_LOG_LEVEL_WARN) (*(int *)data)++;
   ck_assert_int_gt(level, EINA_LOG_LEVEL_ERR);
}

#define WARNED(call) \
   do \
     { \
        int before = warnings; \
        call; \
        ck_assert_int_eq(warnings, before + 1); \
     } \
   while (0)

EFL_START_TEST(edje_test_part_missing)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   int warnings = 0;

   eina_log_domain_level_set("edje", EINA_LOG_LEVEL_WARN);
   eina_log_print_cb_set(_count_warnings_cb, &warnings);
   WARNED(efl_text_background_type_get(PART("nothing")));
   WARNED(efl_text_background_type_set(PART("nothing"), 0));
   WARNED(efl_text_underline_type_get(PART("nothing")));
   WARNED(efl_text_underline_type_set(PART("nothing"), 0));
   WARNED(efl_text_underline_height_get(PART("nothing")));
   WARNED(efl_text_underline_height_set(PART("nothing"), 0));
   WARNED(efl_text_underline_dashed_width_get(PART("nothing")));
   WARNED(efl_text_underline_dashed_width_set(PART("nothing"), 0));
   WARNED(efl_text_underline_dashed_gap_get(PART("nothing")));
   WARNED(efl_text_underline_dashed_gap_set(PART("nothing"), 0));
   WARNED(efl_text_strikethrough_type_get(PART("nothing")));
   WARNED(efl_text_strikethrough_type_set(PART("nothing"), 0));
   WARNED(efl_text_effect_type_get(PART("nothing")));
   WARNED(efl_text_effect_type_set(PART("nothing"), 0));
   WARNED(efl_text_shadow_direction_get(PART("nothing")));
   WARNED(efl_text_shadow_direction_set(PART("nothing"), 0));
   WARNED(efl_text_gfx_filter_get(PART("nothing")));
   WARNED(efl_text_gfx_filter_set(PART("nothing"), 0));
   WARNED(efl_text_font_family_get(PART("nothing")));
   WARNED(efl_text_font_family_set(PART("nothing"), 0));
   WARNED(efl_text_font_size_get(PART("nothing")));
   WARNED(efl_text_font_size_set(PART("nothing"), 0));
   WARNED(efl_text_font_source_get(PART("nothing")));
   WARNED(efl_text_font_source_set(PART("nothing"), 0));
   WARNED(efl_text_font_fallbacks_get(PART("nothing")));
   WARNED(efl_text_font_fallbacks_set(PART("nothing"), 0));
   WARNED(efl_text_font_weight_get(PART("nothing")));
   WARNED(efl_text_font_weight_set(PART("nothing"), 0));
   WARNED(efl_text_font_slant_get(PART("nothing")));
   WARNED(efl_text_font_slant_set(PART("nothing"), 0));
   WARNED(efl_text_font_width_get(PART("nothing")));
   WARNED(efl_text_font_width_set(PART("nothing"), 0));
   WARNED(efl_text_font_lang_get(PART("nothing")));
   WARNED(efl_text_font_lang_set(PART("nothing"), 0));
   WARNED(efl_text_font_bitmap_scalable_get(PART("nothing")));
   WARNED(efl_text_font_bitmap_scalable_set(PART("nothing"), 0));
   WARNED(efl_text_ellipsis_get(PART("nothing")));
   WARNED(efl_text_ellipsis_set(PART("nothing"), 0));
   WARNED(efl_text_wrap_get(PART("nothing")));
   WARNED(efl_text_wrap_set(PART("nothing"), 0));
   WARNED(efl_text_multiline_get(PART("nothing")));
   WARNED(efl_text_multiline_set(PART("nothing"), 0));
   WARNED(efl_text_horizontal_align_auto_type_get(PART("nothing")));
   WARNED(efl_text_horizontal_align_auto_type_set(PART("nothing"), 0));
   WARNED(efl_text_horizontal_align_get(PART("nothing")));
   WARNED(efl_text_horizontal_align_set(PART("nothing"), 0));
   WARNED(efl_text_vertical_align_get(PART("nothing")));
   WARNED(efl_text_vertical_align_set(PART("nothing"), 0));
   WARNED(efl_text_line_gap_get(PART("nothing")));
   WARNED(efl_text_line_gap_set(PART("nothing"), 0));
   WARNED(efl_text_line_rel_gap_get(PART("nothing")));
   WARNED(efl_text_line_rel_gap_set(PART("nothing"), 0));
   WARNED(efl_text_tab_stops_get(PART("nothing")));
   WARNED(efl_text_tab_stops_set(PART("nothing"), 0));
   WARNED(efl_text_password_get(PART("nothing")));
   WARNED(efl_text_password_set(PART("nothing"), 0));
   WARNED(efl_text_replacement_char_get(PART("nothing")));
   WARNED(efl_text_replacement_char_set(PART("nothing"), 0));

   {
      unsigned char r, g, b, a;

      WARNED(efl_text_background_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_background_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_glow_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_glow_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_secondary_glow_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_secondary_glow_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_outline_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_outline_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_shadow_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_shadow_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_strikethrough_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_strikethrough_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_underline_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_underline_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_secondary_underline_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_secondary_underline_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
      WARNED(efl_text_underline_dashed_color_set(PART("nothing"), 1, 2, 3, 4));
      r = g = b = a = 9;
      WARNED(efl_text_underline_dashed_color_get(PART("nothing"), &r, &g, &b, &a));
      ck_assert_int_eq(r + g + b + a, 0);
   }
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
}
EFL_END_TEST

EFL_START_TEST(edje_test_part_table_shape_is_read_only)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   Evas_Object *child = evas_object_rectangle_add(evas);
   Evas_Object *other = evas_object_rectangle_add(evas);
   int errors = 0, cols = 0, rows = 0;

   fail_unless(efl_pack_table(PART("table"), child, 0, 0, 1, 1));

   eina_log_print_cb_set(_count_errors_cb, &errors);
   efl_pack_table_size_set(PART("table"), 3, 4);
   ck_assert_int_eq(errors, 1);
   efl_pack_table_columns_set(PART("table"), 3);
   ck_assert_int_eq(errors, 2);
   efl_pack_table_rows_set(PART("table"), 4);
   ck_assert_int_eq(errors, 3);
   ck_assert(!efl_pack(PART("table"), other));
   ck_assert_int_eq(errors, 4);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   efl_pack_table_size_get(PART("table"), &cols, &rows);
   ck_assert_int_eq(cols, 1);
   ck_assert_int_eq(rows, 1);
   ck_assert_int_eq(efl_content_count(PART("table")), 1);
}
EFL_END_TEST

EFL_START_TEST(edje_test_layout_playable_and_mirroring)
{
   Evas *evas = _setup_evas();
   Evas_Object *obj = _part_api_layout_add(evas);
   int errors = 0;

   ck_assert(efl_playable_get(obj));
   ck_assert_double_eq(efl_playable_length_get(obj), 0.0);
   ck_assert(!efl_playable_seekable_get(obj));

   ck_assert(!efl_ui_mirrored_automatic_get(obj));
   eina_log_print_cb_set(_count_errors_cb, &errors);
   efl_ui_mirrored_automatic_set(obj, EINA_FALSE);
   ck_assert_int_eq(errors, 0);
   efl_ui_mirrored_automatic_set(obj, EINA_TRUE);
   ck_assert_int_eq(errors, 1);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert(!efl_ui_mirrored_automatic_get(obj));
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
   tcase_add_test(tc, edje_test_part_text_style_getters);
   tcase_add_test(tc, edje_test_part_text_style_survives_restyle);
   tcase_add_test(tc, edje_test_part_text_style_survives_resize);
   tcase_add_test(tc, edje_test_part_text_replacement_char_masks_nothing);
   tcase_add_test(tc, edje_test_part_text_password_entry_masks);
   tcase_add_test(tc, edje_test_part_text_legacy_replace_char_masks);
   tcase_add_test(tc, edje_test_part_text_align_survives_restyle);
   tcase_add_test(tc, edje_test_part_text_auto_align_survives_restyle);
   tcase_add_test(tc, edje_test_part_text_line_gap_replaces_relative_one);
   tcase_add_test(tc, edje_test_part_text_override_on_part_turned_text);
   tcase_add_test(tc, edje_test_part_text_style_on_text_part);
   tcase_add_test(tc, edje_test_part_is_not_a_gfx_entity);
   tcase_add_test(tc, edje_test_part_missing);
   tcase_add_test(tc, edje_test_part_table_shape_is_read_only);
   tcase_add_test(tc, edje_test_layout_playable_and_mirroring);
}
