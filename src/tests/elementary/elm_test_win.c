#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_ACCESS_OBJECT_BETA
#define EFL_ACCESS_COMPONENT_BETA
#define EFL_ACCESS_COMPONENT_PROTECTED
#define EFL_CANVAS_SCENE_BETA

#include <Elementary.h>
#ifdef HAVE_ELEMENTARY_X
# include <Ecore_X.h>
#endif
#include "elm_suite.h"

static const double _timeout1 = 0.1;
static const double _timeout2 = 0.2;
static const double _timeout3 = 0.3;
static const double _timeout_fail = 2.0;

static void
_do_delete_request(Eo *win)
{
#ifdef HAVE_ELEMENTARY_X
   Ecore_X_Window xwin;
   xwin = elm_win_xwindow_get(win);
   ecore_x_window_delete_request_send(xwin);
#endif

   (void) win;
}


static Eina_Bool
_timer_delete_request_cb(void *data)
{
   Eo *win = (Eo*) data;
   _do_delete_request(win);
   return EINA_FALSE;
}

static Eina_Bool
_timer_del_window_cb(void *data)
{
   Eo *win = (Eo*) data;
   evas_object_del(win);
   return EINA_FALSE;
}

static Eina_Bool
_timer_hide_window_cb(void *data)
{
   Eo *win = (Eo*) data;
   efl_gfx_entity_visible_set(win, EINA_FALSE);
   return EINA_FALSE;
}

static Eina_Bool
_timer_exit_cb(void *data EINA_UNUSED)
{
   elm_exit();
   return EINA_FALSE;
}

static Eina_Bool
_timer_fail_flag_cb(void *data)
{
   Eina_Bool *fail_flag = (Eina_Bool*) data;
   *fail_flag = EINA_TRUE;
   elm_exit();
   return EINA_FALSE;
}

EFL_START_TEST(elm_win_legacy_type_check)
{
   Evas_Object *win, *win_socket, *win_inlined;
   const char *type;

   win = win_add(NULL, "win", ELM_WIN_BASIC);

   type = elm_object_widget_type_get(win);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "Elm_Win"));

   type = evas_object_type_get(win);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "elm_win"));

   win_socket = win_add(NULL, "win", ELM_WIN_SOCKET_IMAGE);

   type = elm_object_widget_type_get(win_socket);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "Elm_Win"));

   type = evas_object_type_get(win_socket);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "elm_win"));

   win_inlined = win_add(win, "win", ELM_WIN_INLINED_IMAGE);

   type = elm_object_widget_type_get(win_inlined);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "Elm_Win"));

   type = evas_object_type_get(win_inlined);
   ck_assert(type != NULL);
   ck_assert(!strcmp(type, "elm_win"));
}
EFL_END_TEST

EFL_START_TEST(elm_atspi_role_get)
{
   Evas_Object *win;
   Efl_Access_Role role;

   win = win_add(NULL, "win", ELM_WIN_BASIC);

   role = efl_access_object_role_get(win);

   ck_assert(role == EFL_ACCESS_ROLE_WINDOW);

}
EFL_END_TEST

EFL_START_TEST(elm_atspi_component_screen_position)
{
   Eina_Bool ret;
   int x, y;

   Eo *win = win_add(NULL, "win", ELM_WIN_BASIC);

   ret = efl_access_component_screen_position_set(win, 45, 45);
   ck_assert(ret == EINA_TRUE);

   Ecore_Evas *ee = ecore_evas_ecore_evas_get(evas_object_evas_get(win));
   ck_assert(ee != NULL);
   ecore_evas_geometry_get(ee, &x, &y, NULL, NULL);

   ck_assert((x == 45) && (y == 45));

}
EFL_END_TEST

EFL_START_TEST(elm_win_autohide)
{
   Eo *win = win_add(NULL, "win", ELM_WIN_BASIC);
   if (elm_win_xwindow_get(win))
     {
        elm_win_autohide_set(win, EINA_TRUE);
        efl_gfx_entity_visible_set(win, EINA_TRUE);

        Eina_Bool fail_flag = EINA_FALSE;
        ecore_timer_add(_timeout1, _timer_delete_request_cb, win);
        ecore_timer_add(_timeout2, _timer_exit_cb, &fail_flag);

        elm_run();

        Eina_Bool visible;
        visible = efl_gfx_entity_visible_get(win);
        ck_assert(visible == EINA_FALSE);
     }
}
EFL_END_TEST

EFL_START_TEST (elm_win_test_app_exit_on_windows_close)
{
   Eo *win = win_add(NULL, "win", ELM_WIN_BASIC);
   Eina_Value val, *exit_val;
   int code;

   val = eina_value_int_init(66);
   efl_ui_win_exit_on_all_windows_closed_set(&val);
   efl_gfx_entity_visible_set(win, EINA_TRUE);

   Eina_Bool fail_flag = EINA_FALSE;
   ecore_timer_add(_timeout1, _timer_del_window_cb, win);
   ecore_timer_add(_timeout_fail, _timer_fail_flag_cb, &fail_flag);

   exit_val = efl_loop_begin(efl_loop_get(win));
   ck_assert(eina_value_int_get(exit_val, &code));
   ck_assert_int_eq(code, 66);
   efl_ui_win_exit_on_all_windows_closed_set(&EINA_VALUE_EMPTY);
}
EFL_END_TEST


EFL_START_TEST(elm_win_policy_quit_last_window_hidden)
{
   elm_policy_set(ELM_POLICY_QUIT, ELM_POLICY_QUIT_LAST_WINDOW_HIDDEN);

   Eo *win = win_add(NULL, "win", ELM_WIN_BASIC);
   efl_gfx_entity_visible_set(win, EINA_TRUE);

   Eina_Bool fail_flag = EINA_FALSE;
   ecore_timer_add(_timeout1, _timer_hide_window_cb, win);
   ecore_timer_add(_timeout_fail, _timer_fail_flag_cb, &fail_flag);

   elm_run();

   Eina_Bool visible;
   visible = efl_gfx_entity_visible_get(win);

   ck_assert(fail_flag == EINA_FALSE);
   ck_assert(efl_ref_count(win) >= 1);
   ck_assert(visible == EINA_FALSE);

}
EFL_END_TEST

EFL_START_TEST(elm_win_test_exit_on_close_unset)
{
   Eo *win = win_add(NULL, "win", ELM_WIN_BASIC);
   Eina_Value val = eina_value_int_init(66);
   int code = 0;

   ck_assert(!eina_value_type_get(efl_ui_win_exit_on_close_get(win)));
   efl_ui_win_exit_on_close_set(win, &val);
   ck_assert(eina_value_int_get(efl_ui_win_exit_on_close_get(win), &code));
   ck_assert_int_eq(code, 66);

   /* what the window returns can be set back, and is not lost doing it */
   efl_ui_win_exit_on_close_set(win, efl_ui_win_exit_on_close_get(win));
   ck_assert(eina_value_int_get(efl_ui_win_exit_on_close_get(win), &code));
   ck_assert_int_eq(code, 66);

   /* an empty value unsets it: the old one must not stay */
   efl_ui_win_exit_on_close_set(win, &EINA_VALUE_EMPTY);
   ck_assert(!eina_value_type_get(efl_ui_win_exit_on_close_get(win)));
}
EFL_END_TEST

EFL_START_TEST(elm_win_test_exit_on_close)
{
   Eo *win = win_add(NULL, "win", ELM_WIN_BASIC);
   Eina_Value val, *exit_val;
   int code;

   val = eina_value_int_init(66);
   efl_ui_win_exit_on_close_set(win, &val);
   efl_gfx_entity_visible_set(win, EINA_TRUE);

   Eina_Bool fail_flag = EINA_FALSE;
   ecore_timer_add(_timeout1, _timer_del_window_cb, win);
   ecore_timer_add(_timeout_fail, _timer_fail_flag_cb, &fail_flag);

   exit_val = efl_loop_begin(efl_loop_get(win));
   ck_assert(eina_value_int_get(exit_val, &code));
   ck_assert_int_eq(code, 66);
}
EFL_END_TEST

EFL_START_TEST(elm_win_autohide_and_policy_quit_last_window_hidden)
{
   elm_policy_set(ELM_POLICY_QUIT, ELM_POLICY_QUIT_LAST_WINDOW_HIDDEN);

   Eo *win = win_add(NULL, "win", ELM_WIN_BASIC);
   if (elm_win_xwindow_get(win))
     {
        elm_win_autohide_set(win, EINA_TRUE);
        efl_gfx_entity_visible_set(win, EINA_TRUE);

        Eina_Bool fail_flag = EINA_FALSE;
        ecore_timer_add(_timeout1, _timer_delete_request_cb, win);
        ecore_timer_add(_timeout_fail, _timer_fail_flag_cb, &fail_flag);

        elm_run();

        Eina_Bool visible;
        visible = efl_gfx_entity_visible_get(win);

        ck_assert(fail_flag == EINA_FALSE);
        ck_assert(efl_ref_count(win) >= 1);
        ck_assert(visible == EINA_FALSE);
     }
}
EFL_END_TEST

/* a very lax definition of == for doubles */
#define VALEQ(a, b) ((fabs((a) - (b))) <= 0.001)

static const Eina_Position2D points[2][4] =
{
   {
      { 20, 20 },
      { 40, 10 },
      { 60, 120 },
      { 80, 80 }
   },
   {
      { 30, 30 },
      { 50, 50 },
      { 70, 60 },
      { 80, 80 }
   },
};

static Eina_Bool
_inputs_timer1_cb(void *data)
{
   Efl_Input_Pointer *ptr;
   Eo *win = data;

   /* Send down events first (note: stupid, all at once) */
   for (size_t i = 0; i < 4; i++)
     {
        ptr = efl_add(EFL_INPUT_POINTER_CLASS, win);
        efl_input_pointer_position_set(ptr, points[0][i]);
        efl_input_pointer_touch_id_set(ptr, i);
        efl_input_pointer_button_set(ptr, 1);

        if (i == 0)
          {
             /* in first */
             efl_input_pointer_action_set(ptr, EFL_POINTER_ACTION_IN);
             efl_event_callback_call(win, EFL_EVENT_POINTER_IN, ptr);

             /* move second */
             efl_input_pointer_position_set(ptr, points[0][i]);
             efl_input_pointer_action_set(ptr, EFL_POINTER_ACTION_MOVE);
             efl_event_callback_call(win, EFL_EVENT_POINTER_MOVE, ptr);
          }

        /* down finally */
        efl_input_pointer_action_set(ptr, EFL_POINTER_ACTION_DOWN);
        efl_event_callback_call(win, EFL_EVENT_POINTER_DOWN, ptr);
     }

   return ECORE_CALLBACK_DONE;
}

static Eina_Bool
_inputs_timer2_cb(void *data)
{
   Efl_Input_Pointer *ptr;
   Eina_Iterator *it;
   Eo *win = data;
   size_t cnt = 0;
   int i = 0;

   it = efl_ui_win_pointer_iterate(win, NULL);
   EINA_ITERATOR_FOREACH(it, ptr)
     {
        double x, y;
        int tool, ok = 0;

        fail_if(!efl_input_pointer_value_has_get(ptr, EFL_INPUT_VALUE_X));
        fail_if(!efl_input_pointer_value_has_get(ptr, EFL_INPUT_VALUE_Y));
        fail_if(!efl_input_pointer_value_has_get(ptr, EFL_INPUT_VALUE_TOUCH_ID));
        fail_if(efl_input_pointer_action_get(ptr) != EFL_POINTER_ACTION_DOWN);

        x = efl_input_pointer_value_get(ptr, EFL_INPUT_VALUE_X);
        y = efl_input_pointer_value_get(ptr, EFL_INPUT_VALUE_Y);
        tool = efl_input_pointer_touch_id_get(ptr);

        for (i = 0; i < 4; i++)
          if (tool == i)
            {
               fail_if(!VALEQ(x, points[0][i].x));
               fail_if(!VALEQ(y, points[0][i].y));
               ok = 1;
               break;
            }
        fail_if(!ok);

        cnt++;
     }
   eina_iterator_free(it);
   fail_if(cnt != 4);

   /* Send some moves */
   for (i = 0; i < 4; i++)
     {
        ptr = efl_add(EFL_INPUT_POINTER_CLASS, win);
        efl_input_pointer_position_set(ptr, points[1][i]);
        efl_input_pointer_touch_id_set(ptr, i);
        efl_input_pointer_button_set(ptr, 1);

        /* move first */
        efl_input_pointer_action_set(ptr, EFL_POINTER_ACTION_MOVE);
        efl_event_callback_call(win, EFL_EVENT_POINTER_MOVE, ptr);

        /* then up (one 2 fingers up: #1 and #3) */
        if ((i % 2) == 1)
          {
             efl_input_pointer_action_set(ptr, EFL_POINTER_ACTION_UP);
             efl_event_callback_call(win, EFL_EVENT_POINTER_UP, ptr);
          }
     }

   return ECORE_CALLBACK_DONE;
}

static Eina_Bool
_inputs_timer3_cb(void *data)
{
   Efl_Input_Pointer *ptr;
   Eina_Position2D pos;
   Eina_Iterator *it;
   Eo *win = data;
   size_t cnt = 0;
   int i = 0;

   it = efl_ui_win_pointer_iterate(win, NULL);
   EINA_ITERATOR_FOREACH(it, ptr)
     {
        int tool, ok = 0;
        double x, y;

        fail_if(!efl_input_pointer_value_has_get(ptr, EFL_INPUT_VALUE_X));
        fail_if(!efl_input_pointer_value_has_get(ptr, EFL_INPUT_VALUE_Y));
        fail_if(!efl_input_pointer_value_has_get(ptr, EFL_INPUT_VALUE_TOUCH_ID));
        fail_if(efl_input_pointer_action_get(ptr) != EFL_POINTER_ACTION_MOVE);

        x = efl_input_pointer_value_get(ptr, EFL_INPUT_VALUE_X);
        y = efl_input_pointer_value_get(ptr, EFL_INPUT_VALUE_Y);
        tool = efl_input_pointer_touch_id_get(ptr);

        for (i = 0; i < 4; i++)
          if (tool == i)
            {
               fail_if(!VALEQ(x, points[1][i].x));
               fail_if(!VALEQ(y, points[1][i].y));
               ok = 1;
               break;
            }
        fail_if(!ok);

        cnt++;
     }
   eina_iterator_free(it);
   fail_if(cnt != 2); // 2 moves (in the list), 2 ups (gone)

   fail_if(!efl_canvas_pointer_inside_get(win, NULL));
   efl_canvas_scene_pointer_position_get(win, NULL, &pos);
   ck_assert_int_eq(pos.x, points[1][0].x);
   ck_assert_int_eq(pos.y, points[1][0].y);

   elm_exit();

   return ECORE_CALLBACK_DONE;
}

EFL_START_TEST(efl_ui_win_multi_touch_inputs)
{
   Eina_Bool fail_flag = EINA_FALSE;
   Eo *win;

   /* this tests only multi touch inputs - a lot of code but quite basic
    * faking events is quite hard, as an exact sequence must be followed:
    *
    * pointer 0: in, move, down, move, move, ...
    * pointer x: down, move, move, ...
    */

   elm_policy_set(ELM_POLICY_QUIT, ELM_POLICY_QUIT_LAST_WINDOW_CLOSED);

   win = win_add(NULL, "win", ELM_WIN_BASIC);
   elm_win_autohide_set(win, EINA_TRUE);
   efl_gfx_entity_visible_set(win, EINA_TRUE);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(100,  100));

   ecore_timer_add(_timeout1, _inputs_timer1_cb, win);
   ecore_timer_add(_timeout2, _inputs_timer2_cb, win);
   ecore_timer_add(_timeout3, _inputs_timer3_cb, win);
   ecore_timer_add(_timeout_fail, _timer_fail_flag_cb, &fail_flag);

   elm_run();

   fail_if(fail_flag != EINA_FALSE);

}
EFL_END_TEST

EFL_START_TEST(elm_win_test_rotation)
{
   Evas_Object *win;

   win = win_add(NULL, "win", ELM_WIN_BASIC);

   elm_win_rotation_set(win, 90);
   ck_assert_int_eq(elm_win_rotation_get(win), 90);
   elm_win_rotation_with_resize_set(win, 180);
   ck_assert_int_eq(elm_win_rotation_get(win), 180);
   DISABLE_ABORT_ON_CRITICAL_START;
   ck_assert_int_eq(elm_win_rotation_get(NULL), -1);
   DISABLE_ABORT_ON_CRITICAL_END;
}
EFL_END_TEST

EFL_START_TEST(elm_win_test_default_type)
{
   Evas_Object *win;

   win = elm_win_add(NULL, "test win default type", ELM_WIN_UNKNOWN);
   ck_assert_int_eq(elm_win_type_get(win), ELM_WIN_UNKNOWN);

   win = elm_win_util_standard_add("test win default type", "test");
   ck_assert_int_eq(elm_win_type_get(win), ELM_WIN_BASIC);
}
EFL_END_TEST

typedef struct _Framespace
{
   int x, y, w, h;
} Framespace;

static Framespace
_framespace_get(Evas_Object *win)
{
   Framespace fs;

   force_render(win);
   evas_output_framespace_get(evas_object_evas_get(win), &fs.x, &fs.y, &fs.w, &fs.h);
   return fs;
}

static void
_framespace_eq(Framespace a, Framespace b)
{
   ck_assert_int_eq(a.x, b.x);
   ck_assert_int_eq(a.y, b.y);
   ck_assert_int_eq(a.w, b.w);
   ck_assert_int_eq(a.h, b.h);
}

/* The room a window's own frame takes around its content depends on the
 * layout of the frame, not on the size of the window: it has to follow
 * whatever changes that layout, and nothing else. */
EFL_START_TEST(elm_win_test_frame_space)
{
   Evas_Object *win;
   Framespace framed, bare, scaled;
   double scale;

   setenv("EFL_WIN_FRAME_MODE", "on", 1);
   win = elm_win_add(NULL, "win", ELM_WIN_BASIC);
   unsetenv("EFL_WIN_FRAME_MODE");
   evas_object_resize(win, 300, 200);
   evas_object_show(win);

   framed = _framespace_get(win);
   ck_assert_int_gt(framed.w, 0);
   ck_assert_int_gt(framed.h, 0);

   evas_object_resize(win, 640, 480);
   _framespace_eq(_framespace_get(win), framed);
   evas_object_resize(win, 120, 90);
   _framespace_eq(_framespace_get(win), framed);

   elm_win_borderless_set(win, EINA_TRUE);
   bare = _framespace_get(win);
   ck_assert_int_lt(bare.w, framed.w);
   ck_assert_int_lt(bare.h, framed.h);
   evas_object_resize(win, 300, 200);
   _framespace_eq(_framespace_get(win), bare);
   elm_win_borderless_set(win, EINA_FALSE);
   _framespace_eq(_framespace_get(win), framed);

   scale = elm_config_scale_get();
   elm_config_scale_set(scale * 2.0);
   evas_object_resize(win, 320, 240);
   scaled = _framespace_get(win);
   ck_assert_int_gt(scaled.h, framed.h);
   elm_config_scale_set(scale);
   evas_object_resize(win, 300, 200);
   _framespace_eq(_framespace_get(win), framed);
}
EFL_END_TEST

static void
_count_smart_cb(void *data, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

/* The indicator event left Efl.Ui.Win for the legacy window, and must still
 * reach a smart callback by name. */
EFL_START_TEST(elm_win_legacy_indicator_event)
{
   Evas_Object *win;
   int changed = 0;

   win = win_add(NULL, "win", ELM_WIN_BASIC);
   evas_object_smart_callback_add(win, "indicator,prop,changed",
                                  _count_smart_cb, &changed);
   elm_win_indicator_mode_set(win, ELM_WIN_INDICATOR_SHOW);
   ck_assert_int_eq(changed, 1);
   elm_win_indicator_opacity_set(win, ELM_WIN_INDICATOR_TRANSPARENT);
   ck_assert_int_eq(changed, 2);
}
EFL_END_TEST

/* The legacy accessors of the window-manager protocols read the window data
 * themselves: on an object that is not a window they log an error, as the
 * Eo calls they replaced did, and answer a neutral value. NULL is quiet. */
EFL_START_TEST(elm_win_legacy_not_a_window)
{
   Evas_Object *win, *button;
   int *rotations = NULL;
   unsigned int count = 0;

   win = win_add(NULL, "win", ELM_WIN_BASIC);
   button = elm_button_add(win);

   EXPECT_ERROR_START;
   ck_assert_ptr_eq(elm_win_role_get(button), NULL);
   EXPECT_ERROR_END;
   EXPECT_ERROR_START;
   elm_win_role_set(button, "role");
   EXPECT_ERROR_END;
   EXPECT_ERROR_START;
   ck_assert_int_eq(elm_win_keyboard_mode_get(button), ELM_WIN_KEYBOARD_UNKNOWN);
   EXPECT_ERROR_END;
   EXPECT_ERROR_START;
   elm_win_keyboard_mode_set(button, ELM_WIN_KEYBOARD_ON);
   EXPECT_ERROR_END;
   EXPECT_ERROR_START;
   elm_win_wm_rotation_available_rotations_set(button, NULL, 0);
   EXPECT_ERROR_END;
   EXPECT_ERROR_START;
   ck_assert(!elm_win_wm_rotation_available_rotations_get(button, &rotations, &count));
   EXPECT_ERROR_END;
   ck_assert_ptr_eq(rotations, NULL);
   ck_assert_uint_eq(count, 0);

   ck_assert_ptr_eq(elm_win_role_get(NULL), NULL);
   ck_assert_int_eq(elm_win_keyboard_mode_get(NULL), ELM_WIN_KEYBOARD_UNKNOWN);
}
EFL_END_TEST

void elm_test_win(TCase *tc)
{
   tcase_add_test(tc, elm_win_legacy_type_check);
   tcase_add_test(tc, elm_atspi_role_get);
   tcase_add_test(tc, elm_atspi_component_screen_position);
   tcase_add_test(tc, elm_win_policy_quit_last_window_hidden);
   tcase_add_test(tc, elm_win_test_exit_on_close);
   tcase_add_test(tc, elm_win_test_exit_on_close_unset);
   tcase_add_test(tc, elm_win_test_app_exit_on_windows_close);
   tcase_add_test(tc, efl_ui_win_multi_touch_inputs);
   tcase_add_test(tc, elm_win_test_rotation);
   tcase_add_test(tc, elm_win_test_default_type);
   tcase_add_test(tc, elm_win_test_frame_space);
   tcase_add_test(tc, elm_win_legacy_indicator_event);
   tcase_add_test(tc, elm_win_legacy_not_a_window);
#ifdef HAVE_ELEMENTARY_X
   tcase_add_test(tc, elm_win_autohide);
   tcase_add_test(tc, elm_win_autohide_and_policy_quit_last_window_hidden);
#endif
}
