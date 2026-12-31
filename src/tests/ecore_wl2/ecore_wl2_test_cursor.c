#include "ecore_wl2_suite.h"
#include "ecore_wl2_test_mock_compositor.h"

/* The cursors that ecore_wl2 asks the compositor for by name, with
 * wp_cursor_shape_v1. The mock ignores, as a compositor does, those that do
 * not come with the serial of the last enter. */

#define PUMP_LIMIT 200000

static Ecore_Wl2_Display *_disp;
static Ecore_Wl2_Window *_win;
static Ecore_Wl2_Input *_input;

static void
_pump_until(Eina_Bool (*done)(void *data), void *data)
{
   int i;

   for (i = 0; (i < PUMP_LIMIT) && (!done(data)); i++)
     ecore_main_loop_iterate();
   ck_assert(done(data));
}

static Eina_Bool
_seat_ready(void *data EINA_UNUSED)
{
   return ecore_wl2_display_sync_is_done(_disp) && mock.pointer;
}

static Eina_Bool
_surface_known(void *data EINA_UNUSED)
{
   return mock_surface_of(_win) != NULL;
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
_connect(Eina_Bool with_shapes)
{
   Eina_Iterator *it;

   mock_start(EINA_FALSE);
   if (with_shapes) mock_cursor_shape_global_add();
   _disp = ecore_wl2_display_connect(mock.name);
   ck_assert(_disp != NULL);
   mock_remove_dir();
   _pump_until(_seat_ready, NULL);

   it = ecore_wl2_display_inputs_get(_disp);
   ck_assert(eina_iterator_next(it, (void **)&_input));
   eina_iterator_free(it);

   _win = ecore_wl2_window_new(_disp, NULL, 0, 0, 100, 100);
   ecore_wl2_display_flush(_disp);
   _pump_until(_surface_known, NULL);
}

static void
_disconnect(void)
{
   ecore_wl2_window_free(_win);
   ecore_wl2_display_disconnect(_disp);
   mock_stop();
}

static void
_pointer_enter(void)
{
   mock_pointer_enter(mock_surface_of(_win));
   _roundtrip();
}

EFL_START_TEST(wl2_cursor_shape_of_names)
{
   static const struct
   {
      const char *name;
      uint32_t shape;
   } names[] =
   {
      { NULL, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT },
      { "left_ptr", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT },
      { "hand1", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER },
      { "xterm", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT },
      { "watch", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_WAIT },
      { "move", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_MOVE },
      { "top_side", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_N_RESIZE },
      { "bottom_side", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_S_RESIZE },
      { "left_side", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_W_RESIZE },
      { "right_side", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_E_RESIZE },
      { "top_left_corner", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NW_RESIZE },
      { "top_right_corner", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NE_RESIZE },
      { "bottom_left_corner", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_SW_RESIZE },
      { "bottom_right_corner", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_SE_RESIZE },
      { "sb_h_double_arrow", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE },
      { "sb_v_double_arrow", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_NS_RESIZE },
      { "vertical-text", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_VERTICAL_TEXT },
      { "zoom-out", WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ZOOM_OUT },
   };
   unsigned int i;

   _connect(EINA_TRUE);
   _pointer_enter();

   for (i = 0; i < EINA_C_ARRAY_LENGTH(names); i++)
     {
        ck_assert(ecore_wl2_input_cursor_from_name_set(_input, names[i].name));
        _roundtrip();
        ck_assert_uint_eq(mock.cursor_shape, names[i].shape);
        ck_assert_uint_eq(mock.cursor_shapes_set, i + 1);
     }
   ck_assert_uint_eq(mock.cursors_ignored, 0);
   ck_assert_int_eq(mock.cursor_shape_devices, 1);

   _disconnect();
}
EFL_END_TEST

EFL_START_TEST(wl2_cursor_name_without_shape)
{
   _connect(EINA_TRUE);
   _pointer_enter();

   ck_assert(ecore_wl2_input_cursor_from_name_set(_input, "hand1"));
   ck_assert(!ecore_wl2_input_cursor_from_name_set(_input, "gumby"));
   ck_assert(!ecore_wl2_input_cursor_from_name_set(_input, "blank"));
   ck_assert(!ecore_wl2_input_cursor_from_name_set(_input, ""));
   _roundtrip();
   ck_assert_uint_eq(mock.cursor_shape, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER);
   ck_assert_uint_eq(mock.cursor_shapes_set, 1);

   _disconnect();
}
EFL_END_TEST

EFL_START_TEST(wl2_cursor_shape_without_global)
{
   _connect(EINA_FALSE);
   _pointer_enter();

   ck_assert(!ecore_wl2_input_cursor_from_name_set(_input, "hand1"));
   ck_assert(!ecore_wl2_input_cursor_from_name_set(_input, NULL));
   _roundtrip();
   ck_assert_uint_eq(mock.cursor_shapes_set, 0);
   ck_assert_uint_eq(mock.cursor_surfaces_set, 0);

   _disconnect();
}
EFL_END_TEST

EFL_START_TEST(wl2_cursor_shape_then_surface)
{
   struct wl_surface *surface;

   _connect(EINA_TRUE);
   _pointer_enter();
   surface = ecore_wl2_window_surface_get(_win);

   ck_assert(ecore_wl2_input_cursor_from_name_set(_input, "hand1"));
   ecore_wl2_input_pointer_set(_input, surface, 3, 4);
   _roundtrip();
   ck_assert_uint_eq(mock.cursor_shape, 0);
   ck_assert_uint_eq(mock.cursor_surface_id,
                     wl_proxy_get_id((struct wl_proxy *)surface));

   ck_assert(ecore_wl2_input_cursor_from_name_set(_input, "xterm"));
   _roundtrip();
   ck_assert_uint_eq(mock.cursor_shape, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT);

   _disconnect();
}
EFL_END_TEST

EFL_START_TEST(wl2_cursor_shape_after_a_new_enter)
{
   _connect(EINA_TRUE);
   _pointer_enter();
   ck_assert(ecore_wl2_input_cursor_from_name_set(_input, "hand1"));

   mock_pointer_leave(mock_surface_of(_win));
   _pointer_enter();
   ck_assert(ecore_wl2_input_cursor_from_name_set(_input, "xterm"));
   _roundtrip();
   ck_assert_uint_eq(mock.cursor_shape, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT);

   _disconnect();
}
EFL_END_TEST

static Eina_Bool
_pointer_is(void *data)
{
   Eina_Bool *there = data;
   Ecore_Wl2_Seat_Capabilities caps = ecore_wl2_input_seat_capabilities_get(_input);

   return (!!(caps & ECORE_WL2_SEAT_CAPABILITIES_POINTER)) == *there;
}

static void
_pointer_plug(Eina_Bool there)
{
   uint32_t caps = WL_SEAT_CAPABILITY_KEYBOARD | WL_SEAT_CAPABILITY_TOUCH;

   if (there) caps |= WL_SEAT_CAPABILITY_POINTER;
   wl_seat_send_capabilities(mock.seat, caps);
   mock_flush();
   _pump_until(_pointer_is, &there);
   _roundtrip();
}

EFL_START_TEST(wl2_cursor_shape_pointer_replugged)
{
   _connect(EINA_TRUE);
   _pointer_enter();
   ck_assert(ecore_wl2_input_cursor_from_name_set(_input, "hand1"));

   _pointer_plug(EINA_FALSE);
   ck_assert_int_eq(mock.cursor_shape_devices, 0);
   ck_assert(!ecore_wl2_input_cursor_from_name_set(_input, "hand1"));

   _pointer_plug(EINA_TRUE);
   _pointer_enter();
   ck_assert(ecore_wl2_input_cursor_from_name_set(_input, "xterm"));
   _roundtrip();
   ck_assert_uint_eq(mock.cursor_shape, WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_TEXT);
   ck_assert_int_eq(mock.cursor_shape_devices, 1);

   _disconnect();
}
EFL_END_TEST

static void
_teardown(void)
{
   mock_remove_dir();
}

void
ecore_wl2_test_cursor(TCase *tc)
{
   tcase_add_checked_fixture(tc, NULL, _teardown);
   tcase_add_test(tc, wl2_cursor_shape_of_names);
   tcase_add_test(tc, wl2_cursor_name_without_shape);
   tcase_add_test(tc, wl2_cursor_shape_without_global);
   tcase_add_test(tc, wl2_cursor_shape_then_surface);
   tcase_add_test(tc, wl2_cursor_shape_after_a_new_enter);
   tcase_add_test(tc, wl2_cursor_shape_pointer_replugged);
}
