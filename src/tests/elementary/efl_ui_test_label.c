#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_UI_WIDGET_PROTECTED
#define EFL_UI_L10N_PROTECTED

#include <Efl_Ui.h>
#include "efl_ui_suite.h"

static Eo *win, *label;

static void
label_setup(void)
{
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(300, 200));
   label = efl_add(EFL_UI_LABEL_CLASS, win);
   efl_content_set(win, label);
   get_me_to_those_events(label);
}

/* what a label does for a call must not be reported as an error */
static void
_count_errors_cb(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                 const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                 int line EINA_UNUSED, const char *fmt EINA_UNUSED, void *data,
                 va_list args EINA_UNUSED)
{
   if (level <= EINA_LOG_LEVEL_ERR) (*(int *)data)++;
}

#define NO_ERROR_START \
   int errors = 0; \
   eina_log_print_cb_set(_count_errors_cb, &errors)

#define NO_ERROR_END \
   eina_log_print_cb_set(NULL, NULL); \
   ck_assert_int_eq(errors, 0)

static Eo *
_text_object_get(void)
{
   Eina_Iterator *it = efl_content_iterate(label);
   Eo *content, *text = NULL;

   EINA_ITERATOR_FOREACH(it, content)
     {
        if (efl_isa(content, EFL_CANVAS_TEXTBLOCK_CLASS))
          text = content;
     }
   eina_iterator_free(it);

   return text;
}

#define LONG_TEXT "A sentence long enough that it cannot fit on one line " \
                  "of a three hundred pixel wide window, and has to wrap."

EFL_START_TEST(efl_ui_label_text)
{
   efl_text_set(label, "Hello");
   ck_assert_str_eq(efl_text_get(label), "Hello");

   efl_text_set(label, "");
   ck_assert_str_eq(efl_text_get(label), "");
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_markup)
{
   /* markup round-trips, and the plain-text view of it has the tags stripped */
   efl_text_markup_set(label, "a <b>bold</b> word");
   ck_assert_str_eq(efl_text_markup_get(label), "a <b>bold</b> word");
   ck_assert_str_eq(efl_text_get(label), "a bold word");

   /* and setting plain text puts markup back in agreement */
   efl_text_set(label, "plain");
   ck_assert_str_eq(efl_text_get(label), "plain");
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_min_size)
{
   Eina_Size2D empty, filled, longer;

   /* a label asks for the room its text needs */
   efl_canvas_group_calculate(label);
   empty = efl_gfx_hint_size_combined_min_get(label);

   efl_text_set(label, "Hello");
   efl_canvas_group_calculate(label);
   filled = efl_gfx_hint_size_combined_min_get(label);
   ck_assert_int_gt(filled.w, empty.w);

   efl_text_set(label, "Hello, and rather a lot more text than before");
   efl_canvas_group_calculate(label);
   longer = efl_gfx_hint_size_combined_min_get(label);
   ck_assert_int_gt(longer.w, filled.w);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_min_size_wrapped)
{
   Eina_Size2D unwrapped, wrapped;

   efl_text_set(label, "A sentence long enough that it cannot fit on one line "
                       "of a three hundred pixel wide window, and has to wrap.");

   /* without wrapping the label wants the whole line, and one line high */
   efl_text_wrap_set(label, EFL_TEXT_FORMAT_WRAP_NONE);
   efl_canvas_group_calculate(label);
   unwrapped = efl_gfx_hint_size_combined_min_get(label);

   /* wrapped, it asks for what the text takes at its width: narrower, taller */
   efl_text_wrap_set(label, EFL_TEXT_FORMAT_WRAP_WORD);
   efl_canvas_group_calculate(label);
   wrapped = efl_gfx_hint_size_combined_min_get(label);

   ck_assert_int_lt(wrapped.w, unwrapped.w);
   ck_assert_int_gt(wrapped.h, unwrapped.h);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_accessible_role)
{
   ck_assert_int_eq(efl_access_object_role_get(label), EFL_ACCESS_ROLE_LABEL);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_not_focusable)
{
   /* there is nothing to do to a label, so it stays out of the focus order */
   ck_assert(!efl_ui_widget_focus_allow_get(label));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_text_format)
{
   /* the text interfaces are composited onto the label, so formatting is set on
    * the widget rather than reached for through a part */
   efl_text_set(label, "some text that could wrap");

   efl_text_wrap_set(label, EFL_TEXT_FORMAT_WRAP_WORD);
   ck_assert_int_eq(efl_text_wrap_get(label), EFL_TEXT_FORMAT_WRAP_WORD);

   efl_text_ellipsis_set(label, 1.0);
   ck_assert(EINA_DBL_EQ(efl_text_ellipsis_get(label), 1.0));

   /* and so is styling */
   efl_text_font_family_set(label, "Sans");
   ck_assert_str_eq(efl_text_font_family_get(label), "Sans");
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_text_is_shown_by_the_theme)
{
   Eo *text;
   Eina_Rect own, shown;

   efl_text_set(label, "Hello");
   efl_canvas_group_calculate(label);
   get_me_to_those_events(label);

   /* the text object is put in the theme once the theme exists: before that
    * the label answered every query and drew nothing */
   text = _text_object_get();
   ck_assert_ptr_ne(text, NULL);
   ck_assert(efl_gfx_entity_visible_get(text));

   own = efl_gfx_entity_geometry_get(label);
   shown = efl_gfx_entity_geometry_get(text);
   ck_assert_int_gt(shown.w, 0);
   ck_assert_int_gt(shown.h, 0);
   ck_assert(eina_rectangle_is_valid(&own.rect));
   ck_assert(eina_rectangles_intersect(&own.rect, &shown.rect));
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_colour_comes_from_the_theme)
{
   unsigned char r, g, b, a;

   efl_text_set(label, "Hello");
   get_me_to_those_events(label);

   efl_text_color_get(label, &r, &g, &b, &a);
   ck_assert_int_gt(a, 0);

   /* A colour the application set is not undone by the theme being applied
      again, which is what happens on a theme change. */
   efl_text_color_set(label, 255, 0, 0, 255);
   efl_ui_widget_theme_apply(label);
   get_me_to_those_events(label);

   efl_text_color_get(label, &r, &g, &b, &a);
   ck_assert_int_eq(r, 255);
   ck_assert_int_eq(g, 0);
   ck_assert_int_eq(b, 0);
   ck_assert_int_eq(a, 255);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_min_size_follows_text)
{
   Eina_Size2D empty, filled, longer, wrapped;

   /* nothing here calls group_calculate: the label has to notice by itself
    * that its text changed, the way a label in a box does */
   empty = efl_gfx_hint_size_combined_min_get(label);

   efl_text_set(label, "Hello");
   get_me_to_those_events(label);
   filled = efl_gfx_hint_size_combined_min_get(label);
   ck_assert_int_gt(filled.w, empty.w);

   efl_text_set(label, "Hello, and rather a lot more text than before");
   get_me_to_those_events(label);
   longer = efl_gfx_hint_size_combined_min_get(label);
   ck_assert_int_gt(longer.w, filled.w);

   /* and so does a change of format */
   efl_text_wrap_set(label, EFL_TEXT_FORMAT_WRAP_WORD);
   efl_text_set(label, LONG_TEXT);
   get_me_to_those_events(label);
   wrapped = efl_gfx_hint_size_combined_min_get(label);
   ck_assert_int_le(wrapped.w, 300);
   ck_assert_int_gt(wrapped.h, longer.h);

   efl_text_font_size_set(label, 40);
   efl_text_wrap_set(label, EFL_TEXT_FORMAT_WRAP_NONE);
   get_me_to_those_events(label);
   ck_assert_int_gt(efl_gfx_hint_size_combined_min_get(label).h, longer.h);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_ellipsis_fits_its_room)
{
   Eina_Size2D ellipsized, plain;

   /* a label that may cut its text does not demand the room for all of it,
    * or the cutting would never be needed */
   efl_text_ellipsis_set(label, 1.0);
   efl_text_set(label, LONG_TEXT);
   get_me_to_those_events(label);
   ellipsized = efl_gfx_hint_size_combined_min_get(label);
   ck_assert_int_lt(ellipsized.w, 300);
   ck_assert_int_gt(ellipsized.h, 0);
   ck_assert_int_le(efl_gfx_entity_size_get(label).w, 300);

   /* turning it off asks for the whole line again, at the same height */
   efl_text_ellipsis_set(label, -1.0);
   get_me_to_those_events(label);
   plain = efl_gfx_hint_size_combined_min_get(label);
   ck_assert_int_gt(plain.w, 300);
   ck_assert_int_eq(plain.h, ellipsized.h);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_l10n_text)
{
   const char *domain = "unset";
   NO_ERROR_START;

   /* without a catalogue the translation of a string is the string itself */
   efl_ui_l10n_text_set(label, "Hello", NULL);
   ck_assert_str_eq(efl_text_get(label), "Hello");
   ck_assert_str_eq(efl_ui_l10n_text_get(label, &domain), "Hello");
   ck_assert_ptr_eq(domain, NULL);

   efl_ui_l10n_text_set(label, "Hello", "a-domain");
   ck_assert_str_eq(efl_ui_l10n_text_get(label, &domain), "Hello");
   ck_assert_str_eq(domain, "a-domain");

   /* a change of language asks the label to translate again */
   efl_ui_l10n_translation_update(label);
   ck_assert_str_eq(efl_text_get(label), "Hello");

   /* text the application sets itself is not translated afterwards */
   efl_text_set(label, "Plain");
   ck_assert_str_eq(efl_ui_l10n_text_get(label, NULL), "");
   efl_ui_l10n_translation_update(label);
   ck_assert_str_eq(efl_text_get(label), "Plain");
   NO_ERROR_END;
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_accessible_name)
{
   const char *name;
   NO_ERROR_START;

   efl_text_set(label, "Hello");
   name = efl_access_object_i18n_name_get(label);
   ck_assert_ptr_ne(name, NULL);
   ck_assert_str_eq(name, "Hello");

   /* what a screen reader says is the text, not its markup */
   efl_text_markup_set(label, "a <b>bold</b> word");
   ck_assert_str_eq(efl_access_object_i18n_name_get(label), "a bold word");

   efl_access_object_i18n_name_set(label, "Given");
   ck_assert_str_eq(efl_access_object_i18n_name_get(label), "Given");

   efl_access_object_i18n_name_set(label, NULL);
   ck_assert_str_eq(efl_access_object_i18n_name_get(label), "a bold word");
   NO_ERROR_END;
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_disabled_changes_colour)
{
   unsigned char r, g, b, a, dr, dg, db, da, tr, tg, tb, ta;

   efl_text_set(label, "Hello");
   get_me_to_those_events(label);
   efl_text_color_get(label, &r, &g, &b, &a);

   /* the colour changes with the state, not at the next theme apply */
   efl_ui_widget_disabled_set(label, EINA_TRUE);
   efl_text_color_get(label, &dr, &dg, &db, &da);
   ck_assert(!((r == dr) && (g == dg) && (b == db) && (a == da)));

   efl_ui_widget_disabled_set(label, EINA_FALSE);
   efl_text_color_get(label, &dr, &dg, &db, &da);
   ck_assert_int_eq(dr, r);
   ck_assert_int_eq(dg, g);
   ck_assert_int_eq(db, b);
   ck_assert_int_eq(da, a);

   /* disabling is counted through the widget tree: a label disabled under a
    * disabled parent stays disabled when the parent is enabled again, and
    * keeps the disabled colour */
   efl_ui_widget_disabled_set(label, EINA_TRUE);
   efl_text_color_get(label, &dr, &dg, &db, &da);
   efl_ui_widget_disabled_set(label, EINA_FALSE);
   efl_ui_widget_disabled_set(win, EINA_TRUE);
   efl_ui_widget_disabled_set(label, EINA_TRUE);
   efl_ui_widget_disabled_set(win, EINA_FALSE);
   ck_assert(efl_ui_widget_disabled_get(label));
   efl_text_color_get(label, &tr, &tg, &tb, &ta);
   ck_assert_int_eq(tr, dr);
   ck_assert_int_eq(tg, dg);
   ck_assert_int_eq(tb, db);
   ck_assert_int_eq(ta, da);
   efl_ui_widget_disabled_set(label, EINA_FALSE);
   ck_assert(!efl_ui_widget_disabled_get(label));
   efl_text_color_get(label, &tr, &tg, &tb, &ta);
   ck_assert_int_eq(tr, r);
   ck_assert_int_eq(tg, g);
   ck_assert_int_eq(tb, b);
   ck_assert_int_eq(ta, a);

   /* a colour the application chose is not the theme's to change */
   efl_text_color_set(label, 255, 0, 0, 255);
   efl_ui_widget_disabled_set(label, EINA_TRUE);
   efl_text_color_get(label, &dr, &dg, &db, &da);
   ck_assert_int_eq(dr, 255);
   ck_assert_int_eq(dg, 0);
   ck_assert_int_eq(db, 0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_text_object_is_private)
{
   Eo *text, *other;

   efl_text_set(label, "Hello");
   get_me_to_those_events(label);
   text = _text_object_get();
   ck_assert_ptr_ne(text, NULL);

   /* the text object is the label's own: it cannot be swapped for another
    * one, or taken away, through the part it sits in */
   other = efl_add(EFL_CANVAS_TEXTBLOCK_CLASS, win);
   EXPECT_ERROR_START;
   ck_assert(!efl_content_set(efl_part(label, "efl.text"), other));
   ck_assert_ptr_eq(efl_content_unset(efl_part(label, "efl.text")), NULL);
   EXPECT_ERROR_END;

   ck_assert_ptr_eq(_text_object_get(), text);
   ck_assert_str_eq(efl_text_get(label), "Hello");
   ck_assert(efl_gfx_entity_visible_get(text));
}
EFL_END_TEST

static void
_overlay_path_get(char *path, size_t len)
{
   snprintf(path, len, "%s/objects/test_label_theme.edj", ELM_TEST_DATA_DIR);
}

EFL_START_TEST(efl_ui_label_follows_theme_change)
{
   unsigned char r, g, b, a, or, og, ob, oa;
   char path[PATH_MAX];

   efl_text_set(label, "Hello");
   get_me_to_those_events(label);
   ck_assert_int_ne(efl_text_font_size_get(label), 24);
   efl_text_color_get(label, &or, &og, &ob, &oa);

   /* the overlay answers before the default theme: widgets apply their theme
    * again, and what the application did not choose follows it */
   _overlay_path_get(path, sizeof(path));
   efl_ui_theme_overlay_add(efl_ui_theme_default_get(), path);

   ck_assert_int_eq(efl_text_font_size_get(label), 24);
   efl_text_color_get(label, &r, &g, &b, &a);
   ck_assert_int_eq(r, 10);
   ck_assert_int_eq(g, 20);
   ck_assert_int_eq(b, 30);

   efl_ui_theme_overlay_del(efl_ui_theme_default_get(), path);
   ck_assert_int_ne(efl_text_font_size_get(label), 24);
   efl_text_color_get(label, &r, &g, &b, &a);
   ck_assert_int_eq(r, or);
   ck_assert_int_eq(g, og);
   ck_assert_int_eq(b, ob);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_label_explicit_style_survives_theme_change)
{
   unsigned char r, g, b, a, nr, ng, nb, na;
   char path[PATH_MAX];

   efl_text_set(label, "Hello");
   get_me_to_those_events(label);

   /* the application chose exactly what the theme would have given */
   efl_text_color_get(label, &r, &g, &b, &a);
   efl_text_color_set(label, r, g, b, a);
   efl_text_font_size_set(label, 17);

   _overlay_path_get(path, sizeof(path));
   efl_ui_theme_overlay_add(efl_ui_theme_default_get(), path);

   efl_text_color_get(label, &nr, &ng, &nb, &na);
   ck_assert_int_eq(nr, r);
   ck_assert_int_eq(ng, g);
   ck_assert_int_eq(nb, b);
   ck_assert_int_eq(na, a);
   ck_assert_int_eq(efl_text_font_size_get(label), 17);

   efl_ui_theme_overlay_del(efl_ui_theme_default_get(), path);
}
EFL_END_TEST

/* The theme set has a "label" group for the tooltip of the legacy label. It
 * has no theme version and its text is a TEXTBLOCK, so it is not for this
 * widget: the theme layer says why, and the label does not go on to reach for
 * a part that is not there. */
EFL_START_TEST(efl_ui_label_group_of_another_widget)
{
   Eo *other;
   int errors = 0;

   eina_log_print_cb_set(_count_errors_cb, &errors);
   other = efl_add(EFL_UI_LABEL_CLASS, win,
                   efl_ui_layout_theme_set(efl_added, "label", "tooltip", NULL));
   efl_text_set(other, "Hello");
   efl_gfx_entity_size_set(other, EINA_SIZE2D(100, 50));
   efl_canvas_group_calculate(other);
   eina_log_print_cb_set(NULL, NULL);

   ck_assert_int_gt(errors, 0);
   ck_assert_str_eq(efl_text_get(other), "Hello");
}
EFL_END_TEST

void efl_ui_test_label(TCase *tc)
{
   tcase_add_checked_fixture(tc, label_setup, NULL);
   tcase_add_test(tc, efl_ui_label_text);
   tcase_add_test(tc, efl_ui_label_markup);
   tcase_add_test(tc, efl_ui_label_min_size);
   tcase_add_test(tc, efl_ui_label_min_size_wrapped);
   tcase_add_test(tc, efl_ui_label_accessible_role);
   tcase_add_test(tc, efl_ui_label_not_focusable);
   tcase_add_test(tc, efl_ui_label_text_format);
   tcase_add_test(tc, efl_ui_label_text_is_shown_by_the_theme);
   tcase_add_test(tc, efl_ui_label_colour_comes_from_the_theme);
   tcase_add_test(tc, efl_ui_label_min_size_follows_text);
   tcase_add_test(tc, efl_ui_label_ellipsis_fits_its_room);
   tcase_add_test(tc, efl_ui_label_l10n_text);
   tcase_add_test(tc, efl_ui_label_accessible_name);
   tcase_add_test(tc, efl_ui_label_disabled_changes_colour);
   tcase_add_test(tc, efl_ui_label_text_object_is_private);
   tcase_add_test(tc, efl_ui_label_group_of_another_widget);
   tcase_add_test(tc, efl_ui_label_follows_theme_change);
   tcase_add_test(tc, efl_ui_label_explicit_style_survives_theme_change);
}
