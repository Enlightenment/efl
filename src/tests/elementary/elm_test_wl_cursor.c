#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Elementary.h>
#include <Elementary_Cursor.h>
#include <Ecore_Wl2.h>
#include "elm_suite.h"
#include "suite_helpers.h"
#include "../ecore_wl2/ecore_wl2_test_mock_compositor.h"

/* The cursors a window asks a Wayland compositor for, while the pointer moves
 * over its widgets and its borders. */

static Ecore_Wl2_Display *_disp;
static Evas_Object *_win;
static Evas_Object *_button;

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

/* The timer only ends a test that would hang */
static Eina_Bool
_run_until(Eina_Bool (*done)(void *data), void *data)
{
   Run run = { done, data, EINA_FALSE };
   Ecore_Idle_Enterer *check;
   Ecore_Timer *timeout;

   if (done(data)) return EINA_TRUE;
   check = ecore_idle_enterer_add(_run_check_cb, &run);
   timeout = real_timer_add(10.0, _run_timeout_cb, &run);
   ecore_main_loop_begin();
   ecore_idle_enterer_del(check);
   if (!run.timed_out) ecore_timer_del(timeout);
   return !run.timed_out;
}

static Eina_Bool
_display_ready(void *data EINA_UNUSED)
{
   return ecore_wl2_display_sync_is_done(_disp) && mock.pointer;
}

static Eina_Bool
_window_drawn(void *data EINA_UNUSED)
{
   Mock_Surface *s = mock_surface_of(elm_win_wl_window_get(_win));
   unsigned int i;

   if (!s) return EINA_FALSE;
   for (i = 0; i < mock.ncommits; i++)
     if ((mock.commits[i].has_buffer) &&
         (mock.commits[i].surface_id == wl_resource_get_id(s->res)))
       return EINA_TRUE;
   return EINA_FALSE;
}

static Eina_Bool
_shape_is(void *data)
{
   return mock.cursor_shape == *(uint32_t *)data;
}

static Eina_Bool
_cursor_is_surface(void *data)
{
   return mock.cursor_surfaces_set > *(unsigned int *)data;
}

static void
_assert_shape(uint32_t shape)
{
   ck_assert_msg(_run_until(_shape_is, &shape),
                 "shape %u wanted, %u is set", shape, mock.cursor_shape);
}

static Evas_Object *
_frame_get(void)
{
   Evas_Object *o;

   for (o = evas_object_bottom_get(evas_object_evas_get(_win)); o;
        o = evas_object_above_get(o))
     {
        if (eina_streq(evas_object_type_get(o), "edje") &&
            edje_object_part_exists(o, "elm.event.resize.t"))
          return o;
     }
   return NULL;
}

/* The center, in the canvas, of what the clippers of the part leave of it. The theme has no
 * part for some of the borders. */
static Eina_Bool
_border_center_get(const char *part, int *cx, int *cy)
{
   Evas_Object *frame = _frame_get(), *o;
   Eina_Rectangle visible, clip;

   ck_assert(frame != NULL);
   o = (Evas_Object *)edje_object_part_object_get(frame, part);
   if (!o) return EINA_FALSE;

   evas_object_geometry_get(o, &visible.x, &visible.y, &visible.w, &visible.h);
   while ((o = evas_object_clip_get(o)))
     {
        evas_object_geometry_get(o, &clip.x, &clip.y, &clip.w, &clip.h);
        ck_assert(eina_rectangle_intersection(&visible, &clip));
     }
   *cx = visible.x + (visible.w / 2);
   *cy = visible.y + (visible.h / 2);
   return EINA_TRUE;
}

/* cx, cy: in the canvas, where the content of the window starts at 0, 0 */
static void
_pointer_to(int cx, int cy)
{
   int fx, fy;

   evas_output_framespace_get(evas_object_evas_get(_win), &fx, &fy, NULL, NULL);
   mock_pointer_motion(1, fx + cx, fy + cy);
}

static Eina_Bool
_pointer_to_border(const char *part)
{
   int x, y;

   if (!_border_center_get(part, &x, &y)) return EINA_FALSE;
   _pointer_to(x, y);
   return EINA_TRUE;
}

/* A 200x200 window with a button in its top left 100x100 */
static void
_window_show(Eina_Bool with_shapes)
{
   ecore_wl2_init();
   mock_start(EINA_FALSE);
   if (with_shapes) mock_cursor_shape_global_add();
   setenv("WAYLAND_DISPLAY", mock.name, 1);
   _disp = ecore_wl2_display_connect(mock.name);
   ck_assert(_disp != NULL);
   ck_assert(_run_until(_display_ready, NULL));

   ecore_animator_source_set(ECORE_ANIMATOR_SOURCE_TIMER);
   elm_config_preferred_engine_set("wayland_shm");
   _win = elm_win_add(NULL, "cursor", ELM_WIN_BASIC);
   ck_assert(_win != NULL);
   ck_assert(elm_win_wl_window_get(_win) != NULL);
   _button = elm_button_add(_win);
   evas_object_resize(_button, 100, 100);
   evas_object_show(_button);
   evas_object_resize(_win, 200, 200);
   evas_object_show(_win);
   ck_assert(_run_until(_window_drawn, NULL));

   mock_pointer_enter(mock_surface_of(elm_win_wl_window_get(_win)));
}

static void
_window_close(void)
{
   evas_object_del(_win);
   elm_config_preferred_engine_set(NULL);
   ecore_wl2_display_disconnect(_disp);
   mock_stop();
   ecore_wl2_shutdown();
}

EFL_START_TEST(elm_wl_cursor_widget_shape)
{
   _window_show(EINA_TRUE);
   elm_object_cursor_set(_button, ELM_CURSOR_SB_H_DOUBLE_ARROW);

   _pointer_to(150, 150);
   _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
   _pointer_to(50, 50);
   _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_EW_RESIZE);
   _pointer_to(150, 150);
   _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);

   elm_object_cursor_set(_button, ELM_CURSOR_HAND1);
   _pointer_to(50, 50);
   _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_POINTER);
   elm_object_cursor_unset(_button);
   _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);

   ck_assert_uint_eq(mock.cursor_surfaces_set, 0);
   _window_close();
}
EFL_END_TEST

EFL_START_TEST(elm_wl_cursor_widget_without_shape)
{
   unsigned int before;

   _window_show(EINA_TRUE);
   elm_object_cursor_set(_button, "blank");
   _pointer_to(150, 150);
   _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);

   before = mock.cursor_surfaces_set;
   _pointer_to(50, 50);
   ck_assert(_run_until(_cursor_is_surface, &before));
   ck_assert_uint_ne(mock.cursor_surface_id, 0);

   _pointer_to(150, 150);
   _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
   _window_close();
}
EFL_END_TEST

EFL_START_TEST(elm_wl_cursor_without_protocol)
{
   unsigned int before = 0;

   _window_show(EINA_FALSE);
   elm_object_cursor_set(_button, ELM_CURSOR_XTERM);
   _pointer_to(150, 150);
   ck_assert(_run_until(_cursor_is_surface, &before));

   before = mock.cursor_surfaces_set;
   _pointer_to(50, 50);
   ck_assert(_run_until(_cursor_is_surface, &before));
   ck_assert_uint_ne(mock.cursor_surface_id, 0);

   before = mock.cursor_surfaces_set;
   ck_assert(_pointer_to_border("elm.event.resize.b"));
   ck_assert(_run_until(_cursor_is_surface, &before));
   ck_assert_uint_ne(mock.cursor_surface_id, 0);

   ck_assert_uint_eq(mock.cursor_shapes_set, 0);
   _window_close();
}
EFL_END_TEST

typedef struct _Border
{
   const char *part;
   uint32_t shape, shape_rotated_90;
} Border;

static const Border _borders[] =
{
#define SHAPE(s) WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_##s##_RESIZE
   { "elm.event.resize.t", SHAPE(N), SHAPE(W) },
   { "elm.event.resize.b", SHAPE(S), SHAPE(E) },
   { "elm.event.resize.l", SHAPE(W), SHAPE(S) },
   { "elm.event.resize.r", SHAPE(E), SHAPE(N) },
   { "elm.event.resize.tl", SHAPE(NW), SHAPE(SW) },
   { "elm.event.resize.tr", SHAPE(NE), SHAPE(NW) },
   { "elm.event.resize.bl", SHAPE(SW), SHAPE(SE) },
   { "elm.event.resize.br", SHAPE(SE), SHAPE(NE) },
#undef SHAPE
};

EFL_START_TEST(elm_wl_cursor_borders)
{
   unsigned int i, borders = 0;

   _window_show(EINA_TRUE);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(_borders); i++)
     {
        if (!_pointer_to_border(_borders[i].part)) continue;
        borders++;
        _assert_shape(_borders[i].shape);
        _pointer_to(150, 150);
        _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
     }
   ck_assert_uint_gt(borders, 0);
   ck_assert_uint_eq(mock.cursor_surfaces_set, 0);
   _window_close();
}
EFL_END_TEST

/* The frame turns with the content, the shapes are those of the screen */
EFL_START_TEST(elm_wl_cursor_borders_rotated)
{
   unsigned int i, borders = 0;
   int x, y;

   _window_show(EINA_TRUE);
   _assert_shape(WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT);
   elm_win_rotation_set(_win, 90);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(_borders); i++)
     {
        if (!_border_center_get(_borders[i].part, &x, &y)) continue;
        borders++;
        evas_event_feed_mouse_move(evas_object_evas_get(_win), x, y, 1, NULL);
        _assert_shape(_borders[i].shape_rotated_90);
     }
   ck_assert_uint_gt(borders, 0);
   _window_close();
}
EFL_END_TEST

void
elm_test_wl_cursor(TCase *tc)
{
   tcase_add_test(tc, elm_wl_cursor_widget_shape);
   tcase_add_test(tc, elm_wl_cursor_widget_without_shape);
   tcase_add_test(tc, elm_wl_cursor_without_protocol);
   tcase_add_test(tc, elm_wl_cursor_borders);
   tcase_add_test(tc, elm_wl_cursor_borders_rotated);
}
