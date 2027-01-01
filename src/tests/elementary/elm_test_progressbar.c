#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_ACCESS_OBJECT_BETA
#include <Elementary.h>
#include "elm_suite.h"

EFL_START_TEST(elm_progressbar_legacy_type_check)
{
   Evas_Object *win, *progressbar;
   const char *type;

   win = win_add(NULL, "progressbar", ELM_WIN_BASIC);

   progressbar = elm_progressbar_add(win);

   type = elm_object_widget_type_get(progressbar);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "Elm_Progressbar"));

   type = evas_object_type_get(progressbar);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "elm_progressbar"));

}
EFL_END_TEST

EFL_START_TEST(elm_progressbar_custom_unit_check)
{
   Evas_Object *win, *progressbar;
   char format[50];

   snprintf(format, sizeof(format), "%d percent (%d%%)", 50, 50);

   win = win_add(NULL, "progressbar", ELM_WIN_BASIC);

   progressbar = elm_progressbar_add(win);
   DISABLE_ABORT_ON_CRITICAL_START;
   elm_progressbar_unit_format_set(progressbar, format);
   DISABLE_ABORT_ON_CRITICAL_END;
   elm_progressbar_value_set(progressbar, .50);
   ck_assert(!strcmp(elm_object_part_text_get(progressbar, "elm.text.status"), "50 percent (50%)"));
}
EFL_END_TEST

EFL_START_TEST(elm_atspi_role_get)
{
   Evas_Object *win, *progressbar;
   Efl_Access_Role role;

   win = win_add(NULL, "progressbar", ELM_WIN_BASIC);

   progressbar = elm_progressbar_add(win);
   role = efl_access_object_role_get(progressbar);

   ck_assert(role == EFL_ACCESS_ROLE_PROGRESS_BAR);

}
EFL_END_TEST

EFL_START_TEST(elm_progressbar_unit_format_get_n)
{
   const char *fmt;

   fmt = elm_progressbar_unit_format_get(NULL);

   ck_assert(fmt == NULL);
}
EFL_END_TEST

static const char *
_part_state_get(Evas_Object *progressbar, const char *part)
{
   Evas_Object *edje = elm_layout_edje_get(progressbar);

   edje_object_message_signal_process(edje);
   return edje_object_part_state_get(edje, part, NULL);
}

static const char *
_fraction_bar_state_get(Evas_Object *progressbar)
{
   return _part_state_get(progressbar, "fract_clip");
}

/* Stopping the animation stays in pulse mode, where there is no value to
   show. Only leaving the mode brings the bar of the value back. */
EFL_START_TEST(elm_progressbar_leave_pulse_mode)
{
   const char *styles[] = { "default", "bare" };
   Evas_Object *win, *progressbar;
   unsigned int i;
   Eina_Bool horizontal;

   win = win_add(NULL, "progressbar", ELM_WIN_BASIC);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(styles); i++)
     {
        for (horizontal = EINA_FALSE; horizontal <= EINA_TRUE; horizontal++)
          {
             progressbar = elm_progressbar_add(win);
             elm_progressbar_horizontal_set(progressbar, horizontal);
             ck_assert(elm_object_style_set(progressbar, styles[i]));
             ck_assert_str_eq(_fraction_bar_state_get(progressbar), "default");

             elm_progressbar_pulse_set(progressbar, EINA_TRUE);
             elm_progressbar_pulse(progressbar, EINA_TRUE);
             ck_assert_str_eq(_fraction_bar_state_get(progressbar), "pulse");

             elm_progressbar_pulse(progressbar, EINA_FALSE);
             ck_assert_str_eq(_fraction_bar_state_get(progressbar), "pulse");

             elm_progressbar_pulse_set(progressbar, EINA_FALSE);
             ck_assert_str_eq(_fraction_bar_state_get(progressbar), "default");
          }
     }
}
EFL_END_TEST

/* Leaving pulse mode while the animation runs stops it, and entering the mode
   again does not start it. The wheel only listens to the animation. */
EFL_START_TEST(elm_progressbar_leave_pulse_mode_while_pulsing)
{
   const struct
   {
      const char *style, *part, *pulsing;
   } cases[] = {
      { "default", "pulse_clip", "pulse" },
      { "default", "fract_clip", "pulse" },
      { "bare", "pulse_clip", "pulse" },
      { "bare", "fract_clip", "pulse" },
      { "wheel", "bg", "hidden" },
   };
   Evas_Object *win, *bars[EINA_C_ARRAY_LENGTH(cases)];
   unsigned int i;

   win = win_add(NULL, "progressbar", ELM_WIN_BASIC);
   evas_object_show(win);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(cases); i++)
     {
        bars[i] = elm_progressbar_add(win);
        ck_assert(elm_object_style_set(bars[i], cases[i].style));
        evas_object_show(bars[i]);

        elm_progressbar_pulse_set(bars[i], EINA_TRUE);
        elm_progressbar_pulse(bars[i], EINA_TRUE);
        ck_assert(elm_progressbar_is_pulsing_get(bars[i]));
     }
   wait_timer(1.5); // the wheel takes 1s to change

   for (i = 0; i < EINA_C_ARRAY_LENGTH(cases); i++)
     {
        ck_assert_str_eq(_part_state_get(bars[i], cases[i].part), cases[i].pulsing);

        elm_progressbar_pulse_set(bars[i], EINA_FALSE);
        ck_assert(!elm_progressbar_is_pulsing_get(bars[i]));
     }
   wait_timer(1.5);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(cases); i++)
     {
        ck_assert_str_eq(_part_state_get(bars[i], cases[i].part), "default");

        elm_progressbar_pulse_set(bars[i], EINA_TRUE);
        ck_assert(!elm_progressbar_is_pulsing_get(bars[i]));
     }
}
EFL_END_TEST

void elm_test_progressbar(TCase *tc)
{
   tcase_add_test(tc, elm_progressbar_legacy_type_check);
   tcase_add_test(tc, elm_progressbar_custom_unit_check);
   tcase_add_test(tc, elm_atspi_role_get);
   tcase_add_test(tc, elm_progressbar_unit_format_get_n);
   tcase_add_test(tc, elm_progressbar_leave_pulse_mode);
   tcase_add_test(tc, elm_progressbar_leave_pulse_mode_while_pulsing);
}
