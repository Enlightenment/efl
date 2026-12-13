#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include "efl_ui_suite.h"

/* A parts {} block is a promise: this name resolves, and what comes back is
 * that class. The classes checked here are listed by hand: a stable class that
 * gains a parts block has to be added.
 */

static Eo *win;

static void
parts_setup(void)
{
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
}

static void
_check_part(Eo *obj, const char *name, const Efl_Class *klass, const char *where)
{
   Eo *part = efl_part(obj, name);

   ck_assert_msg(part != NULL, "%s: part \"%s\" does not resolve", where, name);
   ck_assert_msg(efl_isa(part, klass),
                 "%s: part \"%s\" is %s, declared as %s",
                 where, name, efl_class_name_get(part), efl_class_name_get(klass));
}

EFL_START_TEST(parts_widget)
{
   /* declared on Efl.Ui.Widget, so every widget has to honour them */
   Eo *button = efl_add(EFL_UI_BUTTON_CLASS, win);

   _check_part(button, "shadow", EFL_UI_WIDGET_PART_SHADOW_CLASS, "Efl.Ui.Widget");
   _check_part(button, "background", EFL_UI_WIDGET_PART_BG_CLASS, "Efl.Ui.Widget");
}
EFL_END_TEST

EFL_START_TEST(parts_popup)
{
   Eo *popup = efl_add(EFL_UI_POPUP_CLASS, win);

   _check_part(popup, "backwall", EFL_UI_POPUP_PART_BACKWALL_CLASS, "Efl.Ui.Popup");
}
EFL_END_TEST

EFL_START_TEST(parts_alert_popup)
{
   Eo *popup = efl_add(EFL_UI_ALERT_POPUP_CLASS, win);

   _check_part(popup, "title", EFL_UI_ALERT_POPUP_PART_TITLE_CLASS, "Efl.Ui.Alert_Popup");
}
EFL_END_TEST

EFL_START_TEST(parts_default_item)
{
   Eo *item = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, win);

   _check_part(item, "text", EFL_UI_LAYOUT_PART_TEXT_CLASS, "Efl.Ui.Default_Item");
   _check_part(item, "icon", EFL_UI_LAYOUT_PART_CONTENT_CLASS, "Efl.Ui.Default_Item");
   _check_part(item, "extra", EFL_UI_LAYOUT_PART_CONTENT_CLASS, "Efl.Ui.Default_Item");
}
EFL_END_TEST

void efl_ui_test_parts(TCase *tc)
{
   tcase_add_checked_fixture(tc, parts_setup, NULL);
   tcase_add_test(tc, parts_widget);
   tcase_add_test(tc, parts_popup);
   tcase_add_test(tc, parts_alert_popup);
   tcase_add_test(tc, parts_default_item);
}
