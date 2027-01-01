#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "efl_ui_suite.h"

static Eo *win, *pb;

static void
check_setup()
{
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   pb = efl_add(EFL_UI_PROGRESSBAR_CLASS, win);
}

EFL_START_TEST(pb_text)
{
   efl_text_set(pb, "Test the Rest");
   ck_assert_str_eq(efl_text_get(pb), "Test the Rest");
}
EFL_END_TEST

EFL_START_TEST(pb_progress_label)
{
   efl_ui_progressbar_show_progress_label_set(pb, EINA_TRUE);
   ck_assert_int_eq(efl_ui_progressbar_show_progress_label_get(pb), EINA_TRUE);
   efl_ui_progressbar_show_progress_label_set(pb, EINA_FALSE);
   ck_assert_int_eq(efl_ui_progressbar_show_progress_label_get(pb), EINA_FALSE);
}
EFL_END_TEST

/* Without a text, nothing loads the theme before the value is set. */
EFL_START_TEST(pb_value_while_constructed)
{
   Eo *bar = efl_add(EFL_UI_PROGRESSBAR_CLASS, win,
                     efl_ui_range_limits_set(efl_added, 0.0, 100.0),
                     efl_ui_range_value_set(efl_added, 65.0));

   ck_assert(EINA_DBL_EQ(efl_ui_range_value_get(bar), 65.0));
}
EFL_END_TEST

static const char *
_fraction_bar_state_get(Eo *bar)
{
   Evas_Object *edje = elm_layout_edje_get(bar);

   edje_object_message_signal_process(edje);
   return edje_object_part_state_get(edje, "fract_clip", NULL);
}

/* A value given after the infinite mode shows again. */
EFL_START_TEST(pb_value_after_infinite_mode)
{
   const char *styles[] = { NULL, "bare" };
   Efl_Ui_Layout_Orientation orientations[] =
     { EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL, EFL_UI_LAYOUT_ORIENTATION_VERTICAL };
   unsigned int i, j;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(styles); i++)
     {
        for (j = 0; j < EINA_C_ARRAY_LENGTH(orientations); j++)
          {
             Eo *bar = efl_add(EFL_UI_PROGRESSBAR_CLASS, win,
                               efl_ui_widget_style_set(efl_added, styles[i]),
                               efl_ui_layout_orientation_set(efl_added, orientations[j]));

             efl_ui_progressbar_infinite_mode_set(bar, EINA_TRUE);
             ck_assert_str_eq(_fraction_bar_state_get(bar), "pulse");

             efl_ui_progressbar_infinite_mode_set(bar, EINA_FALSE);
             efl_ui_range_value_set(bar, 0.5);
             ck_assert_str_eq(_fraction_bar_state_get(bar), "default");
          }
     }
}
EFL_END_TEST

/* A value ends the infinite mode, which can be asked for again. */
EFL_START_TEST(pb_value_during_infinite_mode)
{
   Eo *bar = efl_add(EFL_UI_PROGRESSBAR_CLASS, win);

   efl_ui_progressbar_infinite_mode_set(bar, EINA_TRUE);
   ck_assert_str_eq(_fraction_bar_state_get(bar), "pulse");

   efl_ui_range_value_set(bar, 0.5);
   ck_assert(!efl_ui_progressbar_infinite_mode_get(bar));
   ck_assert_str_eq(_fraction_bar_state_get(bar), "default");

   efl_ui_progressbar_infinite_mode_set(bar, EINA_TRUE);
   ck_assert(efl_ui_progressbar_infinite_mode_get(bar));
   ck_assert_str_eq(_fraction_bar_state_get(bar), "pulse");
}
EFL_END_TEST

void efl_ui_test_progressbar(TCase *tc)
{
   tcase_add_checked_fixture(tc, check_setup, NULL);
   tcase_add_test(tc, pb_text);
   tcase_add_test(tc, pb_progress_label);
   tcase_add_test(tc, pb_value_while_constructed);
   tcase_add_test(tc, pb_value_after_infinite_mode);
   tcase_add_test(tc, pb_value_during_infinite_mode);
}
