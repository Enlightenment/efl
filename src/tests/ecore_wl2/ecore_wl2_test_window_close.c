#include "ecore_wl2_suite.h"
#include <Ecore_Evas.h>
#include <Evas.h>
#include "ecore_wl2_internal.h"
#include "ecore_wl2_test_mock_compositor.h"

/* The compositor asks to close a window with xdg_toplevel.close. It is only
 * a request: the application frees its window, or keeps it. */

#define PUMP_LIMIT 200000

static Ecore_Wl2_Display *_disp;
static unsigned int _requests;

static void
_pump_until(Eina_Bool (*done)(void *data), void *data)
{
   int i;

   for (i = 0; (i < PUMP_LIMIT) && (!done(data)); i++)
     ecore_main_loop_iterate();
   ck_assert(done(data));
}

static Eina_Bool
_display_ready(void *data EINA_UNUSED)
{
   return ecore_wl2_display_sync_is_done(_disp);
}

static Eina_Bool
_synced(void *data)
{
   return *(Eina_Bool *)data;
}

static void
_sync_done(void *data, struct wl_callback *cb, uint32_t serial EINA_UNUSED)
{
   Eina_Bool *done = data;

   *done = EINA_TRUE;
   wl_callback_destroy(cb);
}

static const struct wl_callback_listener _sync_listener = { _sync_done };

/* Each side has handled all that the other one sent before */
static void
_roundtrip(void)
{
   Eina_Bool done = EINA_FALSE;
   struct wl_callback *cb;

   cb = wl_display_sync(ecore_wl2_display_get(_disp));
   wl_callback_add_listener(cb, &_sync_listener, &done);
   ecore_wl2_display_flush(_disp);
   _pump_until(_synced, &done);
}

static void
_connect(void)
{
   _requests = 0;
   mock_start(EINA_FALSE);
   _disp = ecore_wl2_display_connect(mock.name);
   ck_assert(_disp != NULL);
   mock_remove_dir();
   _pump_until(_display_ready, NULL);
   ecore_evas_init();
}

static void
_disconnect(void)
{
   ecore_evas_shutdown();
   ecore_wl2_display_disconnect(_disp);
   mock_stop();
}

static Eina_Bool
_buffer_committed_since(void *data)
{
   unsigned int *since = data;
   unsigned int i;

   for (i = *since; i < mock.ncommits; i++)
     if (mock.commits[i].has_buffer) return EINA_TRUE;
   return EINA_FALSE;
}

/* A window that the compositor shows, with a rectangle in its canvas */
static Ecore_Evas *
_window_show(Evas_Object **rect)
{
   unsigned int ncommits = mock.ncommits;
   Ecore_Evas *ee;

   ee = ecore_evas_new("wayland_shm", 0, 0, 100, 100, NULL);
   ck_assert(ee != NULL);
   *rect = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_resize(*rect, 100, 100);
   evas_object_show(*rect);
   ecore_evas_show(ee);
   _pump_until(_buffer_committed_since, &ncommits);
   ck_assert_int_eq(eina_list_count(mock.surfaces), 1);
   return ee;
}

static void
_close_request(void)
{
   mock_toplevel_close(eina_list_data_get(mock.surfaces));
   _roundtrip();
   _roundtrip();
}

/* The window is still there, and what the application draws gets to it */
static void
_assert_window_alive(Evas_Object *rect)
{
   unsigned int ncommits = mock.ncommits;

   ck_assert_int_eq(eina_list_count(mock.surfaces), 1);
   evas_object_color_set(rect, 255, 0, 0, 255);
   _pump_until(_buffer_committed_since, &ncommits);
}

static void
_refuse_cb(Ecore_Evas *ee EINA_UNUSED)
{
   _requests++;
}

static void
_accept_cb(Ecore_Evas *ee)
{
   _requests++;
   ecore_evas_free(ee);
}

EFL_START_TEST(wl2_window_close_refused)
{
   Evas_Object *rect;
   Ecore_Evas *ee;

   _connect();
   ee = _window_show(&rect);
   ecore_evas_callback_delete_request_set(ee, _refuse_cb);

   _close_request();
   ck_assert_uint_eq(_requests, 1);
   _assert_window_alive(rect);

   _close_request();
   ck_assert_uint_eq(_requests, 2);

   ecore_evas_free(ee);
   _disconnect();
}
EFL_END_TEST

EFL_START_TEST(wl2_window_close_accepted)
{
   Evas_Object *rect;
   Ecore_Evas *ee;

   _connect();
   ee = _window_show(&rect);
   ecore_evas_callback_delete_request_set(ee, _accept_cb);

   _close_request();
   ck_assert_uint_eq(_requests, 1);
   ck_assert_int_eq(eina_list_count(mock.surfaces), 0);

   _disconnect();
}
EFL_END_TEST

/* As on X11: nobody took the request, nothing happens */
EFL_START_TEST(wl2_window_close_without_delete_request_callback)
{
   Evas_Object *rect;
   Ecore_Evas *ee;

   _connect();
   ee = _window_show(&rect);

   _close_request();
   _assert_window_alive(rect);

   ecore_evas_free(ee);
   _disconnect();
}
EFL_END_TEST

static void
_teardown(void)
{
   mock_remove_dir();
}

void
ecore_wl2_test_window_close(TCase *tc)
{
   tcase_add_checked_fixture(tc, NULL, _teardown);
   tcase_add_test(tc, wl2_window_close_refused);
   tcase_add_test(tc, wl2_window_close_accepted);
   tcase_add_test(tc, wl2_window_close_without_delete_request_callback);
}
