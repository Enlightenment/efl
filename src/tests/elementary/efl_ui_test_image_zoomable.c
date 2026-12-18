#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#define EFL_NOLEGACY_API_SUPPORT

#include <Efl_Ui.h>
#include "efl_ui_suite.h"
#include "efl_ui_image_zoomable_pan.eo.h"


EFL_START_TEST(efl_ui_test_image_zoomable_icon)
{
   Evas_Object *win, *img_zoomable;
   Eina_Bool ok;
   const char *icon_name;

   win = win_add(NULL, "photocam", EFL_UI_WIN_TYPE_BASIC);

   img_zoomable = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win);
   efl_gfx_entity_visible_set(img_zoomable, EINA_TRUE);

   ok = efl_ui_image_icon_set(img_zoomable, "folder");
   ck_assert(ok);
   icon_name = efl_ui_image_icon_get(img_zoomable);
   ck_assert_str_eq(icon_name, "folder");

   ok = efl_ui_image_icon_set(img_zoomable, "None");
   ck_assert(ok == 0);
   icon_name = efl_ui_image_icon_get(img_zoomable);
   ck_assert(icon_name == NULL);

}
EFL_END_TEST

static void
_count_errors(const Eina_Log_Domain *d, Eina_Log_Level level,
              const char *file, const char *fnc, int line,
              const char *fmt, void *data, va_list args)
{
   int *errors = data;

   if (level <= EINA_LOG_LEVEL_ERR)
     (*errors)++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, NULL, args);
}

EFL_START_TEST(efl_ui_test_image_zoomable_replaced_calc_job)
{
   Evas_Object *win, *img_zoomable;
   int errors = 0, i;

   win = win_add(NULL, "photocam", EFL_UI_WIN_TYPE_BASIC);

   img_zoomable = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win);
   ck_assert_int_eq(efl_file_set(img_zoomable, ELM_IMAGE_DATA_DIR"/images/logo.png"), 0);
   ck_assert_int_eq(efl_file_load(img_zoomable), 0);
   ck_assert_int_eq(efl_file_set(img_zoomable, ELM_IMAGE_DATA_DIR"/images/bubble.png"), 0);
   ck_assert_int_eq(efl_file_load(img_zoomable), 0);
   efl_file_unload(img_zoomable);
   ck_assert_int_eq(efl_file_load(img_zoomable), 0);

   eina_log_print_cb_set(_count_errors, &errors);
   efl_del(img_zoomable);
   eina_freeq_clear(eina_freeq_main_get());
   for (i = 0; i < 3; i++)
     {
        ecore_main_loop_iterate();
     }
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   ck_assert_int_eq(errors, 0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_image_zoomable_file_after_icon)
{
   Evas_Object *win, *img_zoomable, *reference;
   Eina_Size2D expected, size;
   int errors = 0;

   win = win_add(NULL, "photocam", EFL_UI_WIN_TYPE_BASIC);

   reference = efl_add(EFL_UI_IMAGE_CLASS, win);
   ck_assert(efl_file_simple_load(reference, ELM_IMAGE_DATA_DIR"/images/logo.png", NULL));
   expected = efl_gfx_view_size_get(reference);
   ck_assert_int_gt(expected.w, 0);

   img_zoomable = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win);
   ck_assert(efl_ui_image_icon_set(img_zoomable, "folder"));
   ck_assert_int_eq(efl_file_set(img_zoomable, ELM_IMAGE_DATA_DIR"/images/logo.png"), 0);
   ck_assert_int_eq(efl_file_load(img_zoomable), 0);

   size = efl_gfx_view_size_get(img_zoomable);
   ck_assert_int_eq(size.w, expected.w);
   ck_assert_int_eq(size.h, expected.h);

   eina_log_print_cb_set(_count_errors, &errors);
   efl_del(img_zoomable);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(errors, 0);
}
EFL_END_TEST

EFL_START_TEST(efl_ui_test_image_zoomable_set_while_constructing)
{
   Evas_Object *win, *img_zoomable;
   Eina_Size2D size;

   win = win_add(NULL, "photocam", EFL_UI_WIN_TYPE_BASIC);

   img_zoomable = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win,
                          efl_file_set(efl_added, ELM_IMAGE_DATA_DIR"/images/logo.png"));
   ck_assert(efl_file_loaded_get(img_zoomable));
   size = efl_gfx_view_size_get(img_zoomable);
   ck_assert_int_gt(size.w, 0);
   ck_assert_int_gt(size.h, 0);

   img_zoomable = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win,
                          efl_ui_image_icon_set(efl_added, "folder"));
   ck_assert(efl_file_loaded_get(img_zoomable));
   ck_assert_str_eq(efl_ui_image_icon_get(img_zoomable), "folder");
}
EFL_END_TEST

// The mapped file is what the object loads and what it reports as its file,
// whichever way the mapping was set.
EFL_START_TEST(efl_ui_test_image_zoomable_mmap_load)
{
   Evas_Object *win, *img_zoomable;
   Eina_File *logo, *bubble;
   Eina_Size2D size;

   win = win_add(NULL, "photocam", EFL_UI_WIN_TYPE_BASIC);

   logo = eina_file_open(ELM_IMAGE_DATA_DIR"/images/logo.png", EINA_FALSE);
   ck_assert_ptr_ne(logo, NULL);
   bubble = eina_file_open(ELM_IMAGE_DATA_DIR"/images/bubble.png", EINA_FALSE);
   ck_assert_ptr_ne(bubble, NULL);

   img_zoomable = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win);
   ck_assert(efl_file_simple_mmap_load(img_zoomable, logo, NULL));
   ck_assert_str_eq(efl_file_get(img_zoomable), eina_file_filename_get(logo));
   ck_assert(efl_file_loaded_get(img_zoomable));
   size = efl_gfx_view_size_get(img_zoomable);
   ck_assert_int_gt(size.w, 0);
   ck_assert_int_gt(size.h, 0);

   ck_assert(efl_file_simple_mmap_load(img_zoomable, bubble, NULL));
   ck_assert_str_eq(efl_file_get(img_zoomable), eina_file_filename_get(bubble));
   ck_assert(efl_file_loaded_get(img_zoomable));

   ck_assert_int_eq(efl_file_mmap_set(img_zoomable, NULL), 0);
   ck_assert_ptr_eq(efl_file_get(img_zoomable), NULL);
   ck_assert(!efl_file_loaded_get(img_zoomable));

   efl_del(img_zoomable);
   eina_file_close(logo);
   eina_file_close(bubble);
}
EFL_END_TEST

// A pan is given its widget by its zoomable straight after being created; one
// made on its own must answer rather than dereference the missing widget.
EFL_START_TEST(efl_ui_test_image_zoomable_pan_alone)
{
   Eo *win, *pan;
   Eina_Position2D pos;
   Eina_Size2D sz;

   win = win_add(NULL, "pan", EFL_UI_WIN_TYPE_BASIC);
   pan = efl_add(EFL_UI_IMAGE_ZOOMABLE_PAN_CLASS, win);
   ck_assert_ptr_ne(pan, NULL);

   efl_gfx_entity_position_set(pan, EINA_POSITION2D(10, 20));
   efl_gfx_entity_size_set(pan, EINA_SIZE2D(30, 40));
   efl_canvas_group_calculate(pan);
   efl_ui_pan_position_set(pan, EINA_POSITION2D(5, 5));

   pos = efl_ui_pan_position_get(pan);
   ck_assert_int_eq(pos.x, 0);
   ck_assert_int_eq(pos.y, 0);
   pos = efl_ui_pan_position_max_get(pan);
   ck_assert_int_eq(pos.x, 0);
   ck_assert_int_eq(pos.y, 0);
   sz = efl_ui_pan_content_size_get(pan);
   ck_assert_int_eq(sz.w, 0);
   ck_assert_int_eq(sz.h, 0);

   efl_del(pan);
}
EFL_END_TEST

static void
_download_count(void *data, const Efl_Event *ev EINA_UNUSED)
{
   unsigned int *count = data;

   (*count)++;
}

static void
_download_count_and_quit(void *data, const Efl_Event *ev)
{
   _download_count(data, ev);
   efl_loop_quit(efl_main_loop_get(), EINA_VALUE_EMPTY);
}

/* The download events moved up to Efl.Ui.Image: the old names have to keep
 * working, and so do binaries built against the descriptors they used. */
EFL_START_TEST(efl_ui_test_image_zoomable_download_events)
{
   Suite_Http_Server *server = suite_http_server_start(ELM_IMAGE_DATA_DIR"/images/logo.png", "logo.png");
   unsigned int image_start = 0, image_done = 0, old_start = 0, old_done = 0, old_failed = 0;
   unsigned int renamed_done = 0;
   Eo *win, *img_zoomable;

   win = win_add(NULL, "photocam", EFL_UI_WIN_TYPE_BASIC);
   img_zoomable = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win);

   efl_event_callback_add(img_zoomable, EFL_UI_IMAGE_EVENT_DOWNLOAD_START, _download_count, &image_start);
   efl_event_callback_add(img_zoomable, EFL_UI_IMAGE_EVENT_DOWNLOAD_DONE, _download_count, &image_done);
   efl_event_callback_add(img_zoomable, EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_DONE, _download_count, &renamed_done);
   efl_event_callback_add(img_zoomable, &_EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_START, _download_count, &old_start);
   efl_event_callback_add(img_zoomable, &_EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_DONE, _download_count_and_quit, &old_done);
   efl_event_callback_add(img_zoomable, &_EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_ERROR, _download_count_and_quit, &old_failed);

   efl_file_simple_load(img_zoomable, suite_http_server_url_get(server), NULL);

   suite_main_loop_begin_for(10.0);
   suite_http_server_stop(server);
   ck_assert_uint_eq(old_failed, 0);
   ck_assert_uint_eq(old_start, 1);
   ck_assert_uint_eq(old_done, 1);
   ck_assert_uint_eq(image_start, 1);
   ck_assert_uint_eq(image_done, 1);
   ck_assert_uint_eq(renamed_done, 1);
}
EFL_END_TEST

void efl_ui_test_image_zoomable(TCase *tc)
{
   tcase_add_test(tc, efl_ui_test_image_zoomable_icon);
   tcase_add_test(tc, efl_ui_test_image_zoomable_replaced_calc_job);
   tcase_add_test(tc, efl_ui_test_image_zoomable_file_after_icon);
   tcase_add_test(tc, efl_ui_test_image_zoomable_set_while_constructing);
   tcase_add_test(tc, efl_ui_test_image_zoomable_mmap_load);
   tcase_add_test(tc, efl_ui_test_image_zoomable_pan_alone);
   tcase_add_test(tc, efl_ui_test_image_zoomable_download_events);
}
