#include "ecore_wl2_suite.h"
#include <Ecore_Evas.h>
#include <Evas.h>
#include "ecore_wl2_internal.h"
#include "ecore_wl2_test_mock_compositor.h"

/* What the window of an Ecore_Evas on the wayland_shm engine tells the
 * compositor about its size, when its canvas holds a frame around the
 * content: the frame that client side decorations set with
 * evas_output_framespace_set(), which includes a shadow drawn outside the
 * window, set with ecore_evas_shadow_geometry_set().
 *
 * xdg-shell takes the min and max sizes in window geometry coordinates,
 * where a size of 0 sets no limit. */

typedef struct _Run
{
   Eina_Bool (*done)(void *data);
   void *data;
   Eina_Bool timed_out;
} Run;

static Eina_Bool
_run_check_cb(void *data)
{
   Run *run = data;

   if (run->done(run->data)) ecore_main_loop_quit();
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool
_run_timeout_cb(void *data)
{
   Run *run = data;

   run->timed_out = EINA_TRUE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* Run the main loop, idlers included, until done. The timer is only there
 * to end a test that would hang. */
static void
_run_until(Eina_Bool (*done)(void *data), void *data)
{
   Run run = { done, data, EINA_FALSE };
   Ecore_Idle_Enterer *check;
   Ecore_Timer *timeout;

   if (done(data)) return;
   check = ecore_idle_enterer_add(_run_check_cb, &run);
   timeout = ecore_timer_add(20.0, _run_timeout_cb, &run);
   ecore_main_loop_begin();
   ecore_idle_enterer_del(check);
   if (!run.timed_out) ecore_timer_del(timeout);
   ck_assert_msg(!run.timed_out, "the compositor never got what was waited for");
}

/* A test fails on any error the libraries log, safety checks included */
static unsigned int _errors;

static void
_log_cb(const Eina_Log_Domain *d, Eina_Log_Level level, const char *file, const char *fnc, int line, const char *fmt, void *data, va_list args)
{
   if (level <= EINA_LOG_LEVEL_ERR) _errors++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, data, args);
}

static Eina_Bool
_display_ready(void *data)
{
   return ecore_wl2_display_sync_is_done(data);
}

static Eina_Bool
_buffer_committed(void *data EINA_UNUSED)
{
   unsigned int i;

   for (i = 0; i < mock.ncommits; i++)
     if (mock.commits[i].has_buffer) return EINA_TRUE;
   return EINA_FALSE;
}

static Ecore_Wl2_Display *
_connect(void)
{
   Ecore_Wl2_Display *disp;

   _errors = 0;
   eina_log_print_cb_set(_log_cb, NULL);
   mock_start(EINA_FALSE);
   disp = ecore_wl2_display_connect(mock.name);
   ck_assert(disp != NULL);
   mock_remove_dir();
   _run_until(_display_ready, disp);
   ecore_evas_init();
   return disp;
}

static void
_disconnect(Ecore_Wl2_Display *disp)
{
   ecore_evas_shutdown();
   ecore_wl2_display_disconnect(disp);
   mock_stop();
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_uint_eq(_errors, 0);
}

/* A 100x100 canvas in a frame of fw x fh, not shown yet */
static Ecore_Evas *
_window_new(int fw, int fh)
{
   Ecore_Evas *ee;

   ee = ecore_evas_new("wayland_shm", 0, 0, 100, 100, NULL);
   ck_assert(ee != NULL);
   evas_output_framespace_set(ecore_evas_get(ee), 0, 0, fw, fh);
   return ee;
}

/* A 100x100 canvas in a frame with a 30 pixel title bar, and a shadow of 4
 * pixels on the left and right, 2 above and 20 below */
static Ecore_Evas *
_shadowed_window_new(void)
{
   Ecore_Evas *ee = _window_new(4 + 4, 2 + 30 + 20);

   ecore_evas_shadow_geometry_set(ee, 4, 4, 2, 20);
   return ee;
}

/* Everything the window said before its first buffer has then arrived */
static Mock_Surface *
_window_show(Ecore_Evas *ee)
{
   ecore_evas_show(ee);
   _run_until(_buffer_committed, NULL);
   ck_assert_int_eq(eina_list_count(mock.surfaces), 1);
   return eina_list_data_get(mock.surfaces);
}

typedef struct _Count
{
   const unsigned int *count;
   unsigned int want;
} Count;

static Eina_Bool
_count_reached(void *data)
{
   Count *c = data;

   return *c->count >= c->want;
}

/* Run until the compositor got want requests of those counted in count */
static void
_run_until_count(const unsigned int *count, unsigned int want)
{
   Count c = { count, want };

   _run_until(_count_reached, &c);
}

static void
_assert_min(const Mock_Surface *s, int w, int h)
{
   ck_assert_uint_gt(s->min_sizes, 0);
   ck_assert_int_eq(s->min_w, w);
   ck_assert_int_eq(s->min_h, h);
}

static void
_assert_max(const Mock_Surface *s, int w, int h)
{
   ck_assert_uint_gt(s->max_sizes, 0);
   ck_assert_int_eq(s->max_w, w);
   ck_assert_int_eq(s->max_h, h);
}

/* Set the max size of a shown window, and wait for the compositor to get it */
static void
_max_set(Ecore_Evas *ee, const Mock_Surface *s, int w, int h)
{
   unsigned int max_sizes = s->max_sizes;

   ecore_evas_size_max_set(ee, w, h);
   _run_until_count(&s->max_sizes, max_sizes + 1);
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

/* Hide the window, show it again, and wait for its next buffer */
static void
_window_reshow(Ecore_Evas *ee)
{
   unsigned int ncommits;

   ecore_evas_hide(ee);
   ncommits = mock.ncommits;
   ecore_evas_show(ee);
   _run_until(_buffer_committed_since, &ncommits);
}

static void
_assert_geometry(const Mock_Surface *s, int x, int y, int w, int h)
{
   ck_assert_int_eq(s->geom_x, x);
   ck_assert_int_eq(s->geom_y, y);
   ck_assert_int_eq(s->geom_w, w);
   ck_assert_int_eq(s->geom_h, h);
}

/* What elm_win asks for a window without a maximum size hint */
EFL_START_TEST(wl2_frame_no_max_is_unlimited)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _window_new(42, 70);
   Mock_Surface *s = _window_show(ee);

   _max_set(ee, s, 0, 0);
   _assert_max(s, 0, 0);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

EFL_START_TEST(wl2_frame_max_includes_frame)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _window_new(42, 70);
   Mock_Surface *s = _window_show(ee);

   _max_set(ee, s, 300, 200);
   _assert_max(s, 342, 270);

   /* Each axis has its own limit, or none */
   _max_set(ee, s, 300, 0);
   _assert_max(s, 342, 0);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

/* The window has no toplevel until it is shown: the sizes it was given
 * before are sent then, not at its first resize, which may never come */
EFL_START_TEST(wl2_frame_size_hints_before_show)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _window_new(42, 70);
   Mock_Surface *s;

   ecore_evas_size_min_set(ee, 50, 40);
   ecore_evas_size_max_set(ee, 300, 200);
   s = _window_show(ee);
   _assert_min(s, 92, 110);
   _assert_max(s, 342, 270);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

/* The window is the content and its title bar, without the shadow */
EFL_START_TEST(wl2_frame_geometry_without_shadow)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _shadowed_window_new();

   _assert_geometry(_window_show(ee), 4, 2, 100, 130);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

/* The size limits are those of the window geometry */
EFL_START_TEST(wl2_frame_size_hints_without_shadow)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _shadowed_window_new();
   Mock_Surface *s;

   ecore_evas_size_min_set(ee, 50, 40);
   ecore_evas_size_max_set(ee, 300, 200);
   s = _window_show(ee);
   _assert_min(s, 50, 70);
   _assert_max(s, 300, 230);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

/* What client side decorations do as the window gets maximized or loses
 * its shadow: they change the frame, then resize the window */
static void
_frame_change(Ecore_Evas *ee, const Mock_Surface *s, int fw, int fh)
{
   unsigned int max_sizes = s->max_sizes;

   evas_output_framespace_set(ecore_evas_get(ee), 0, 0, fw, fh);
   ecore_evas_resize(ee, 100, 100);
   _run_until_count(&s->max_sizes, max_sizes + 1);
}

EFL_START_TEST(wl2_frame_change_resends_size_hints)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _window_new(42, 70);
   Mock_Surface *s;

   ecore_evas_size_min_set(ee, 50, 40);
   ecore_evas_size_max_set(ee, 300, 200);
   s = _window_show(ee);

   _frame_change(ee, s, 20, 30);
   _assert_min(s, 70, 70);
   _assert_max(s, 320, 230);

   /* The shadow alone, out of a frame of the same size */
   ecore_evas_shadow_geometry_set(ee, 5, 5, 0, 10);
   _frame_change(ee, s, 20, 30);
   _assert_min(s, 60, 60);
   _assert_max(s, 310, 220);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

/* A size the application never set is not sent as the frame changes */
EFL_START_TEST(wl2_frame_change_keeps_unset_size_hints)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _window_new(42, 70);
   Mock_Surface *s = _window_show(ee);

   evas_output_framespace_set(ecore_evas_get(ee), 0, 0, 20, 30);
   ecore_evas_resize(ee, 100, 100);
   ecore_evas_size_min_set(ee, 10, 10);
   _run_until_count(&s->min_sizes, 1);
   _assert_min(s, 30, 40);
   ck_assert_uint_eq(s->max_sizes, 0);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

/* xdg-shell discards the state of a hidden window: shown again, it is
 * configured as a new one, and tells the compositor its geometry again */
EFL_START_TEST(wl2_frame_reshow_maps_a_new_window)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _shadowed_window_new();
   unsigned int acks, geometries;
   Mock_Surface *s;

   s = _window_show(ee);
   acks = s->acks;
   geometries = s->geometries;

   _window_reshow(ee);
   ck_assert_uint_gt(s->acks, acks);
   ck_assert_uint_gt(s->geometries, geometries);
   _assert_geometry(s, 4, 2, 100, 130);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

EFL_START_TEST(wl2_frame_reshow_resends_size_hints)
{
   Ecore_Wl2_Display *disp = _connect();
   Ecore_Evas *ee = _window_new(42, 70);
   unsigned int min_sizes, max_sizes;
   Mock_Surface *s;

   ecore_evas_size_min_set(ee, 50, 40);
   ecore_evas_size_max_set(ee, 300, 200);
   s = _window_show(ee);
   min_sizes = s->min_sizes;
   max_sizes = s->max_sizes;

   _window_reshow(ee);
   ck_assert_uint_gt(s->min_sizes, min_sizes);
   ck_assert_uint_gt(s->max_sizes, max_sizes);
   _assert_min(s, 92, 110);
   _assert_max(s, 342, 270);

   ecore_evas_free(ee);
   _disconnect(disp);
}
EFL_END_TEST

static void
_teardown(void)
{
   mock_remove_dir();
}

void
ecore_wl2_test_window_frame(TCase *tc)
{
   tcase_add_checked_fixture(tc, NULL, _teardown);
   tcase_add_test(tc, wl2_frame_no_max_is_unlimited);
   tcase_add_test(tc, wl2_frame_max_includes_frame);
   tcase_add_test(tc, wl2_frame_geometry_without_shadow);
   tcase_add_test(tc, wl2_frame_size_hints_without_shadow);
   tcase_add_test(tc, wl2_frame_change_resends_size_hints);
   tcase_add_test(tc, wl2_frame_change_keeps_unset_size_hints);
   tcase_add_test(tc, wl2_frame_reshow_maps_a_new_window);
   tcase_add_test(tc, wl2_frame_reshow_resends_size_hints);
   tcase_add_test(tc, wl2_frame_size_hints_before_show);
}
