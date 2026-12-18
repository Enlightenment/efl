#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include "efl_ui_spec_suite.h"
#include "suite_helpers.h"

/* The part of Efl.Ui.Scrollable that is a setting, not a scroll: it has to hold
 * for everything that implements the interface whether or not there is
 * anything in it to scroll yet, which is why it can run against widgets that
 * the content tests of efl_test_scrollable.c cannot fill.
 */

/* spec-meta-start
      {"test-interface":"Efl.Ui.Scrollable_Settings",
       "test-widgets": ["Efl.Ui.Scroller", "Efl.Ui.List", "Efl.Ui.Grid",
                        "Efl.Ui.Collection_View", "Efl.Ui.Image_Zoomable",
                        "Efl.Ui.Textbox"]}
   spec-meta-end */

/* A text box scrolls only once it is asked to, and before that it has nothing
 * to forward the settings to.
 */
static void
_make_scrollable(void)
{
   if (efl_isa(widget, EFL_UI_TEXTBOX_CLASS))
     efl_ui_textbox_scrollable_set(widget, EINA_TRUE);
}

EFL_START_TEST(scrollable_freeze_hold)
{
   _make_scrollable();

   /* both are plain flags the implementation must remember */
   efl_ui_scrollable_scroll_freeze_set(widget, EINA_TRUE);
   ck_assert(efl_ui_scrollable_scroll_freeze_get(widget));
   efl_ui_scrollable_scroll_freeze_set(widget, EINA_FALSE);
   ck_assert(!efl_ui_scrollable_scroll_freeze_get(widget));

   efl_ui_scrollable_scroll_hold_set(widget, EINA_TRUE);
   ck_assert(efl_ui_scrollable_scroll_hold_get(widget));
   efl_ui_scrollable_scroll_hold_set(widget, EINA_FALSE);
   ck_assert(!efl_ui_scrollable_scroll_hold_get(widget));
}
EFL_END_TEST

EFL_START_TEST(scrollable_step_size)
{
   Eina_Position2D step;

   _make_scrollable();

   efl_ui_scrollable_step_size_set(widget, EINA_POSITION2D(17, 23));
   step = efl_ui_scrollable_step_size_get(widget);
   ck_assert_int_eq(step.x, 17);
   ck_assert_int_eq(step.y, 23);
}
EFL_END_TEST

EFL_START_TEST(scrollable_wheel_enabled)
{
   _make_scrollable();

   /* on unless someone says otherwise */
   ck_assert(efl_ui_scrollable_wheel_enabled_get(widget));

   efl_ui_scrollable_wheel_enabled_set(widget, EINA_FALSE);
   ck_assert(!efl_ui_scrollable_wheel_enabled_get(widget));

   efl_ui_scrollable_wheel_enabled_set(widget, EINA_TRUE);
   ck_assert(efl_ui_scrollable_wheel_enabled_get(widget));
}
EFL_END_TEST

EFL_START_TEST(scrollable_bounce_enabled)
{
   Eina_Bool horiz = EINA_FALSE, vert = EINA_FALSE;

   _make_scrollable();

   efl_ui_scrollable_bounce_enabled_set(widget, EINA_TRUE, EINA_FALSE);
   efl_ui_scrollable_bounce_enabled_get(widget, &horiz, &vert);
   ck_assert(horiz);
   ck_assert(!vert);

   efl_ui_scrollable_bounce_enabled_set(widget, EINA_FALSE, EINA_TRUE);
   efl_ui_scrollable_bounce_enabled_get(widget, &horiz, &vert);
   ck_assert(!horiz);
   ck_assert(vert);
}
EFL_END_TEST

void
efl_ui_scrollable_settings_behavior_test(TCase *tc)
{
   tcase_add_test(tc, scrollable_freeze_hold);
   tcase_add_test(tc, scrollable_step_size);
   tcase_add_test(tc, scrollable_wheel_enabled);
   tcase_add_test(tc, scrollable_bounce_enabled);
}
