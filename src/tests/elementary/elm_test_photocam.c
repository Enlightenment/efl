#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_ACCESS_OBJECT_BETA
#include <Elementary.h>
#include "elm_suite.h"

EFL_START_TEST(elm_photocam_legacy_type_check)
{
   Evas_Object *win, *photocam;
   const char *type;

   win = win_add(NULL, "photocam", ELM_WIN_BASIC);

   photocam = elm_photocam_add(win);

   type = elm_object_widget_type_get(photocam);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "Elm_Photocam"));

   type = evas_object_type_get(photocam);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "elm_photocam"));

}
EFL_END_TEST

EFL_START_TEST(elm_atspi_role_get)
{
   Evas_Object *win, *photocam;
   Efl_Access_Role role;

   win = win_add(NULL, "photocam", ELM_WIN_BASIC);

   photocam = elm_photocam_add(win);
   role = efl_access_object_role_get(photocam);

   ck_assert(role == EFL_ACCESS_ROLE_IMAGE);

}
EFL_END_TEST

EFL_START_TEST(elm_photocam_file)
{
   Evas_Object *win, *photocam;
   const char *buf = ELM_IMAGE_DATA_DIR "/images/logo_small.png";

   win = win_add(NULL, "photocam", ELM_WIN_BASIC);
   photocam = elm_photocam_add(win);

   ck_assert_int_eq(elm_photocam_file_set(photocam, buf), EVAS_LOAD_ERROR_NONE);
   ck_assert_str_eq(elm_photocam_file_get(photocam), buf);

   DISABLE_ABORT_ON_CRITICAL_START;
   ck_assert_int_eq(elm_photocam_file_set(photocam, "non_existing.png"), EVAS_LOAD_ERROR_DOES_NOT_EXIST);
   DISABLE_ABORT_ON_CRITICAL_END;
   ck_assert_str_eq(elm_photocam_file_get(photocam), "non_existing.png");
}
EFL_END_TEST

static void
_download_event_count(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   unsigned int *count = data;

   (*count)++;
}

/* The download events moved to Efl.Ui.Image: the smart callbacks are still called once. */
EFL_START_TEST(elm_photocam_download_smart_callbacks)
{
   Suite_Http_Server *server = suite_http_server_start(ELM_IMAGE_DATA_DIR"/images/logo.png", "logo.png");
   unsigned int started = 0, done = 0, failed = 0;
   Evas_Object *win, *photocam;

   win = win_add(NULL, "photocam", ELM_WIN_BASIC);
   photocam = elm_photocam_add(win);
   evas_object_smart_callback_add(photocam, "download,start", _download_event_count, &started);
   evas_object_smart_callback_add(photocam, "download,done", _download_event_count, &done);
   evas_object_smart_callback_add(photocam, "download,done",
                                  event_callback_that_quits_the_main_loop_when_called, NULL);
   evas_object_smart_callback_add(photocam, "download,error", _download_event_count, &failed);

   elm_photocam_file_set(photocam, suite_http_server_url_get(server));

   suite_main_loop_begin_for(10.0);
   suite_http_server_stop(server);
   ck_assert_uint_eq(started, 1);
   ck_assert_uint_eq(done, 1);
   ck_assert_uint_eq(failed, 0);
}
EFL_END_TEST

void elm_test_photocam(TCase *tc)
{
   tcase_add_test(tc, elm_photocam_legacy_type_check);
   tcase_add_test(tc, elm_atspi_role_get);
   tcase_add_test(tc, elm_photocam_file);
   tcase_add_test(tc, elm_photocam_download_smart_callbacks);
}
