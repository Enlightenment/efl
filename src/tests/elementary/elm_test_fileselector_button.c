#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_ACCESS_OBJECT_BETA
#include <Elementary.h>
#include <Eio.h>
#include "elm_suite.h"

EFL_START_TEST(elm_fileselector_button_legacy_type_check)
{
   Evas_Object *win, *fs_button;
   const char *type;

   win = win_add(NULL, "fileselector_button", ELM_WIN_BASIC);

   fs_button = elm_fileselector_button_add(win);

   type = elm_object_widget_type_get(fs_button);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "Elm_Fileselector_Button"));

   type = evas_object_type_get(fs_button);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "elm_fileselector_button"));

}
EFL_END_TEST

EFL_START_TEST(elm_fileselector_button_current_name)
{
   Evas_Object *win, *fs_button;

   win = win_add(NULL, "fileselector_button", ELM_WIN_BASIC);

   fs_button = elm_fileselector_button_add(win);

   elm_fileselector_current_name_set(fs_button, "test.txt");
   ck_assert_str_eq(elm_fileselector_current_name_get(fs_button), "test.txt");
}
EFL_END_TEST

EFL_START_TEST(elm_atspi_role_get)
{
   Evas_Object *win, *fs_button;
   Efl_Access_Role role;

   win = win_add(NULL, "fileselector_button", ELM_WIN_BASIC);

   fs_button = elm_fileselector_button_add(win);
   role = efl_access_object_role_get(fs_button);

   ck_assert(role == EFL_ACCESS_ROLE_PUSH_BUTTON);

}
EFL_END_TEST

static void
_file_chosen_count_cb(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

EFL_START_TEST(elm_fileselector_button_same_model_is_a_no_op)
{
   Evas_Object *win, *fs_button;
   Efl_Io_Model *model, *other;
   int count = 0;

   win = win_add(NULL, "fileselector_button", ELM_WIN_BASIC);
   fs_button = elm_fileselector_button_add(win);
   evas_object_smart_callback_add(fs_button, "file,chosen", _file_chosen_count_cb, &count);

   model = efl_add(EFL_IO_MODEL_CLASS, win,
                   efl_io_model_path_set(efl_added, "/"));
   other = efl_add(EFL_IO_MODEL_CLASS, win,
                   efl_io_model_path_set(efl_added, "/tmp"));

   efl_ui_view_model_set(fs_button, model);
   ck_assert_int_eq(count, 1);

   efl_ui_view_model_set(fs_button, model);
   ck_assert_int_eq(count, 1);
   ck_assert_ptr_eq(efl_ui_view_model_get(fs_button), model);

   efl_ui_view_model_set(fs_button, other);
   ck_assert_int_eq(count, 2);
   ck_assert_ptr_eq(efl_ui_view_model_get(fs_button), other);
}
EFL_END_TEST

void elm_test_fileselector_button(TCase *tc)
{
   tcase_add_test(tc, elm_fileselector_button_legacy_type_check);
   tcase_add_test(tc, elm_fileselector_button_current_name);
   tcase_add_test(tc, elm_atspi_role_get);
   tcase_add_test(tc, elm_fileselector_button_same_model_is_a_no_op);
}
