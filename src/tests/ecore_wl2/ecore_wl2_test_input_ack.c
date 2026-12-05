#include "ecore_wl2_suite.h"
#include <Ecore_Input.h>
#include <Ecore_Evas.h>
#include <Evas.h>
#include "ecore_wl2_internal.h"
#include "ecore_wl2_test_mock_compositor.h"

#include <linux/input-event-codes.h>

/* What ecore_wl2 tells the compositor, with each commit of a window, about
 * the input the content of the commit reflects (efl_input_ack_v1).
 *
 * These tests play the part of a toolkit: they start an update with
 * ecore_wl2_window_update_begin() and finish it with a buffer attach and a
 * commit, exactly as the evas engines do, and in between they let the main
 * loop run, as it does while a canvas renders asynchronously.
 */

#define PUMP_LIMIT 200000

typedef struct _Seen
{
   unsigned int count;
   unsigned int keymaps;
   uint32_t last;
   /* Called, with the time, while the application handles an input event */
   void (*hook)(uint32_t time, void *data);
   void *hook_data;
} Seen;

static Seen _seen;
static Ecore_Event_Handler *_handlers[8];
static Ecore_Wl2_Window *_windows[4];

static void
_seen_one(uint32_t time)
{
   _seen.count++;
   _seen.last = time;
   if (_seen.hook) _seen.hook(time, _seen.hook_data);
}

static Eina_Bool
_move_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   Ecore_Event_Mouse_Move *ev = event;

   _seen_one(ev->timestamp);
   return ECORE_CALLBACK_PASS_ON;
}

static Eina_Bool
_button_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   Ecore_Event_Mouse_Button *ev = event;

   _seen_one(ev->timestamp);
   return ECORE_CALLBACK_PASS_ON;
}

static Eina_Bool
_wheel_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   Ecore_Event_Mouse_Wheel *ev = event;

   _seen_one(ev->timestamp);
   return ECORE_CALLBACK_PASS_ON;
}

static Eina_Bool
_key_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   Ecore_Event_Key *ev = event;

   _seen_one(ev->timestamp);
   return ECORE_CALLBACK_PASS_ON;
}

static Eina_Bool
_keymap_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event EINA_UNUSED)
{
   _seen.keymaps++;
   return ECORE_CALLBACK_PASS_ON;
}

static void
_pump_until(Eina_Bool (*done)(void *data), void *data)
{
   int i;

   /* All the parties are in this process: the loop only has to run, it
    * never has to wait for anything to happen elsewhere. */
   for (i = 0; (i < PUMP_LIMIT) && (!done(data)); i++)
     ecore_main_loop_iterate();
   ck_assert(done(data));
}

static Eina_Bool
_seat_ready(void *data)
{
   Ecore_Wl2_Display *disp = data;

   return ecore_wl2_display_sync_is_done(disp) && mock.pointer &&
     mock.keyboard && mock.touch && (_seen.keymaps > 0);
}

static Ecore_Wl2_Display *
_connect(Eina_Bool with_ack)
{
   Ecore_Wl2_Display *disp;

   memset(&_seen, 0, sizeof(_seen));
   mock_start(with_ack);

   _handlers[0] = ecore_event_handler_add(ECORE_EVENT_MOUSE_MOVE, _move_cb, NULL);
   _handlers[1] = ecore_event_handler_add(ECORE_EVENT_MOUSE_BUTTON_DOWN, _button_cb, NULL);
   _handlers[2] = ecore_event_handler_add(ECORE_EVENT_MOUSE_BUTTON_UP, _button_cb, NULL);
   _handlers[3] = ecore_event_handler_add(ECORE_EVENT_MOUSE_WHEEL, _wheel_cb, NULL);
   _handlers[4] = ecore_event_handler_add(ECORE_EVENT_KEY_DOWN, _key_cb, NULL);
   _handlers[5] = ecore_event_handler_add(ECORE_EVENT_KEY_UP, _key_cb, NULL);
   _handlers[6] = ecore_event_handler_add(ECORE_WL2_EVENT_SEAT_KEYMAP_CHANGED, _keymap_cb, NULL);

   disp = ecore_wl2_display_connect(mock.name);
   ck_assert(disp != NULL);
   /* The connection stays up, the files of the socket are not needed any
    * more, and a test that fails leaves nothing behind. */
   mock_remove_dir();
   _pump_until(_seat_ready, disp);
   return disp;
}

static void
_disconnect(Ecore_Wl2_Display *disp)
{
   int i;

   for (i = 0; _handlers[i]; i++)
     {
        ecore_event_handler_del(_handlers[i]);
        _handlers[i] = NULL;
     }
   for (i = 0; _windows[i]; i++)
     {
        ecore_wl2_window_free(_windows[i]);
        _windows[i] = NULL;
     }
   ecore_wl2_display_disconnect(disp);
   ck_assert_int_eq(mock.ack_errors, 0);
   mock_stop();
}

static Eina_Bool
_surface_known(void *data)
{
   return mock_surface_of(data) != NULL;
}

static Ecore_Wl2_Window *
_window_new(Ecore_Wl2_Display *disp)
{
   Ecore_Wl2_Window *win;
   unsigned int i;

   win = ecore_wl2_window_new(disp, NULL, 0, 0, 100, 100);
   ck_assert(win != NULL);
   for (i = 0; _windows[i]; i++);
   _windows[i] = win;
   ecore_wl2_display_flush(disp);
   _pump_until(_surface_known, win);
   ck_assert_msg((!mock.with_ack) || mock_surface_of(win)->ack,
                 "the compositor offers efl_input_ack_v1 but the window has no object");
   return win;
}

static Eina_Bool
_seen_count_reached(void *data)
{
   return _seen.count >= *(unsigned int *)data;
}

/* Let the application handle input events until count of them were */
static void
_input_handled(unsigned int count)
{
   _pump_until(_seen_count_reached, &count);
}

static Eina_Bool
_commits_reached(void *data)
{
   return mock.ncommits >= *(unsigned int *)data;
}

/* The end of an update: what an evas engine does once it has drawn */
static const Mock_Commit *
_update_commit(Ecore_Wl2_Window *win)
{
   unsigned int want = mock.ncommits + 1;

   ecore_wl2_window_buffer_attach(win, NULL, 0, 0, EINA_TRUE);
   ecore_wl2_window_commit(win, EINA_TRUE);
   _pump_until(_commits_reached, &want);
   return &mock.commits[want - 1];
}

/* A whole update with no input handled while it is in flight */
static const Mock_Commit *
_update(Ecore_Wl2_Window *win)
{
   ecore_wl2_window_update_begin(win);
   return _update_commit(win);
}

static void
_assert_time(const Mock_Commit *c, uint32_t time)
{
   ck_assert(c->has_time);
   ck_assert_uint_eq(c->time, time);
}

static void
_assert_no_time(const Mock_Commit *c)
{
   ck_assert(!c->has_time);
}

EFL_START_TEST(wl2_input_ack_time_of_handled_input)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);

   _assert_time(_update(win), 1000);

   _disconnect(disp);
}
EFL_END_TEST

EFL_START_TEST(wl2_input_ack_only_when_changed)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);

   _assert_time(_update(win), 1000);
   _assert_no_time(_update(win));
   _assert_no_time(_update(win));

   mock_pointer_motion(1016, 6, 6);
   _input_handled(2);
   _assert_time(_update(win), 1016);
   _assert_no_time(_update(win));

   _disconnect(disp);
}
EFL_END_TEST

typedef struct _Begin_At
{
   Ecore_Wl2_Window *win;
   uint32_t time;
} Begin_At;

/* Begin the update while the application handles the event of that time */
static void
_begin_update_hook(uint32_t time, void *data)
{
   Begin_At *at = data;

   if (time == at->time) ecore_wl2_window_update_begin(at->win);
}

/* Input handled while the content of a commit is drawn is not in it, even
 * if it is handled before the commit is made: an asynchronous render. */
EFL_START_TEST(wl2_input_ack_input_during_update_is_next)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);

   ecore_wl2_window_update_begin(win);

   mock_pointer_motion(1016, 6, 6);
   _input_handled(2);

   _assert_time(_update_commit(win), 1000);
   _assert_time(_update(win), 1016);

   _disconnect(disp);
}
EFL_END_TEST

/* The wl events of one dispatch are acknowledged together, once the
 * application is done with all of them: while it handles the last, the
 * ones before it, that it did handle, are still not claimed. */
EFL_START_TEST(wl2_input_ack_received_not_handled_is_not_acked)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);
   Begin_At at = { win, 1020 };
   const uint32_t batch[] = { 1010, 1020 };

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);
   _assert_time(_update(win), 1000);

   _seen.hook = _begin_update_hook;
   _seen.hook_data = &at;
   mock_pointer_motions(batch, 2);
   _input_handled(3);
   _seen.hook = NULL;

   _assert_no_time(_update_commit(win));
   _assert_time(_update(win), 1020);

   _disconnect(disp);
}
EFL_END_TEST

/* Several timed events in one dispatch: the latest time is said, once */
EFL_START_TEST(wl2_input_ack_latest_of_a_batch)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);
   const uint32_t batch[] = { 1010, 1020, 1030 };

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motions(batch, 3);
   _input_handled(3);

   _assert_time(_update(win), 1030);
   _assert_no_time(_update(win));

   _disconnect(disp);
}
EFL_END_TEST

/* Nothing was handled yet when the update begins: there is nothing to say,
 * though two events are on their way. */
EFL_START_TEST(wl2_input_ack_nothing_handled_yet)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);
   Begin_At at = { win, 1010 };
   const uint32_t batch[] = { 1010, 1020 };

   mock_pointer_enter(mock_surface_of(win));
   _seen.hook = _begin_update_hook;
   _seen.hook_data = &at;
   mock_pointer_motions(batch, 2);
   _input_handled(2);
   _seen.hook = NULL;

   _assert_no_time(_update_commit(win));
   _assert_time(_update(win), 1020);

   _disconnect(disp);
}
EFL_END_TEST

EFL_START_TEST(wl2_input_ack_no_redraw_no_commit)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);

   /* Nothing is drawn: the compositor hears nothing... */
   ck_assert_uint_eq(mock.ncommits, 0);

   /* ... a commit that shows no new content says nothing either ... */
   {
      unsigned int want = 1;

      ecore_wl2_window_commit(win, EINA_TRUE);
      _pump_until(_commits_reached, &want);
   }
   _assert_no_time(&mock.commits[0]);

   /* ... and the next update that draws carries it. */
   _assert_time(_update(win), 1000);

   _disconnect(disp);
}
EFL_END_TEST

/* A commit made while an update is in flight, for the state of the shell
 * or a hide say, shows none of the content that is being drawn. */
EFL_START_TEST(wl2_input_ack_commit_in_flight_update)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);
   unsigned int want = 1;

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);

   ecore_wl2_window_update_begin(win);
   ecore_wl2_window_commit(win, EINA_TRUE);
   _pump_until(_commits_reached, &want);
   _assert_no_time(&mock.commits[0]);

   _assert_time(_update_commit(win), 1000);

   _disconnect(disp);
}
EFL_END_TEST

EFL_START_TEST(wl2_input_ack_no_global)
{
   Ecore_Wl2_Display *disp = _connect(EINA_FALSE);
   Ecore_Wl2_Window *win = _window_new(disp);

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);

   _assert_no_time(_update(win));
   ck_assert_int_eq(mock.acks_created, 0);

   _disconnect(disp);
}
EFL_END_TEST

EFL_START_TEST(wl2_input_ack_two_windows)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *a = _window_new(disp);
   Ecore_Wl2_Window *b = _window_new(disp);

   ck_assert_int_eq(mock.acks_created, 2);

   mock_pointer_enter(mock_surface_of(a));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);

   /* Only the window that was drawn after the input says it reflects it */
   _assert_time(_update(a), 1000);
   _assert_no_time(_update(a));

   mock_pointer_motion(1030, 6, 6);
   _input_handled(2);

   /* B was never drawn before: it is told the latest of the client */
   _assert_time(_update(b), 1030);
   _assert_no_time(_update(b));
   _assert_time(_update(a), 1030);

   /* The update of B is not the one of A: A starts it, B draws in between */
   mock_pointer_motion(1040, 7, 7);
   _input_handled(3);
   ecore_wl2_window_update_begin(a);
   mock_pointer_motion(1050, 8, 8);
   _input_handled(4);
   _assert_time(_update(b), 1050);
   _assert_time(_update_commit(a), 1040);

   _disconnect(disp);
}
EFL_END_TEST

static Ecore_Wl2_Display *_flush_display;

static Eina_Bool
_acks_created_reached(void *data)
{
   ecore_wl2_display_flush(_flush_display);
   return mock.acks_created >= *(int *)data;
}

static Eina_Bool
_acks_destroyed_reached(void *data)
{
   return mock.acks_destroyed >= *(int *)data;
}

EFL_START_TEST(wl2_input_ack_window_destroyed)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *a = _window_new(disp);
   Ecore_Wl2_Window *b = _window_new(disp);
   int destroyed;

   mock_pointer_enter(mock_surface_of(a));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);
   ecore_wl2_window_update_begin(b);

   destroyed = mock.acks_destroyed + 1;
   ecore_wl2_window_free(b);
   _windows[1] = NULL;
   ecore_wl2_display_flush(disp);
   _pump_until(_acks_destroyed_reached, &destroyed);
   ck_assert_int_eq(eina_list_count(mock.surfaces), 1);

   _assert_time(_update(a), 1000);

   _disconnect(disp);
}
EFL_END_TEST

static void
_pointer_move(uint32_t time)
{
   mock_pointer_motion(time, 5, 5);
}

static void
_pointer_button(uint32_t time)
{
   mock_pointer_button(time, BTN_LEFT, WL_POINTER_BUTTON_STATE_PRESSED);
}

static void
_pointer_axis(uint32_t time)
{
   mock_pointer_axis(time, 10);
}

static void
_key(uint32_t time)
{
   mock_keyboard_key(time, KEY_A, WL_KEYBOARD_KEY_STATE_PRESSED);
}

static Mock_Surface *_touch_surface;

static void
_touch_down(uint32_t time)
{
   mock_touch_down(_touch_surface, time, 0);
}

static void
_touch_motion(uint32_t time)
{
   mock_touch_motion(time, 0);
}

static void
_touch_up(uint32_t time)
{
   mock_touch_up(time, 0);
}

/* Each kind of event that has a time moves the one that is acknowledged */
EFL_START_TEST(wl2_input_ack_every_kind_of_event)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);
   void (*send[])(uint32_t) =
     {
        _pointer_move, _pointer_button, _pointer_axis, _key,
        _touch_down, _touch_motion, _touch_up
     };
   unsigned int i;

   _touch_surface = mock_surface_of(win);
   mock_pointer_enter(_touch_surface);
   mock_keyboard_enter(_touch_surface);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(send); i++)
     {
        send[i](2000 + (i * 10));
        _input_handled(i + 1);
        _assert_time(_update(win), 2000 + (i * 10));
     }

   _disconnect(disp);
}
EFL_END_TEST

/* The compositor offers the global after the windows were made */
EFL_START_TEST(wl2_input_ack_global_after_windows)
{
   Ecore_Wl2_Display *disp = _connect(EINA_FALSE);
   Ecore_Wl2_Window *a = _window_new(disp);
   Ecore_Wl2_Window *b = _window_new(disp);
   int created = 2;

   mock_ack_global_add();
   mock_flush();
   _flush_display = disp;
   _pump_until(_acks_created_reached, &created);

   mock_pointer_enter(mock_surface_of(a));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);
   _assert_time(_update(a), 1000);
   _assert_time(_update(b), 1000);

   _disconnect(disp);
}
EFL_END_TEST

static Ecore_Wl2_Display *_gone_display;

static void
_disconnect_hook(uint32_t time EINA_UNUSED, void *data EINA_UNUSED)
{
   _seen.hook = NULL;
   _disconnect(_gone_display);
}

/* The marker of an event is queued when the display goes away in the handler
 * of that event: it is freed afterwards and finds nothing to update. */
EFL_START_TEST(wl2_input_ack_marker_outlives_display)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);
   int i;

   mock_pointer_enter(mock_surface_of(win));
   _gone_display = disp;
   _seen.hook = _disconnect_hook;
   mock_pointer_motion(1000, 5, 5);
   for (i = 0; (i < PUMP_LIMIT) && _seen.hook; i++)
     ecore_main_loop_iterate();
   ck_assert(!_seen.hook);
   for (i = 0; i < 20; i++) ecore_main_loop_iterate();
}
EFL_END_TEST

/* The times are those of a clock that wraps around */
EFL_START_TEST(wl2_input_ack_time_wraps_around)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(0xfffffff0, 5, 5);
   _input_handled(1);
   _assert_time(_update(win), 0xfffffff0);

   mock_pointer_motion(0x10, 6, 6);
   _input_handled(2);
   _assert_time(_update(win), 0x10);

   _disconnect(disp);
}
EFL_END_TEST

/* A toolkit that knows which input an update reflects says it, for that
 * update only. */
EFL_START_TEST(wl2_input_ack_update_input_set)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   Ecore_Wl2_Window *win = _window_new(disp);

   mock_pointer_enter(mock_surface_of(win));
   mock_pointer_motion(1000, 5, 5);
   _input_handled(1);

   ecore_wl2_window_update_begin(win);
   ecore_wl2_window_update_input_set(win, EINA_FALSE, 0);
   _assert_no_time(_update_commit(win));

   ecore_wl2_window_update_begin(win);
   ecore_wl2_window_update_input_set(win, EINA_TRUE, 990);
   _assert_time(_update_commit(win), 990);

   /* The next update that says nothing takes what was handled */
   _assert_time(_update(win), 1000);

   _disconnect(disp);
}
EFL_END_TEST

/* The same through the evas engine that a real application uses: the
 * canvas of an Ecore_Evas on the wayland_shm engine, which begins its update
 * when it starts to flush a render and commits when the render is done. */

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

/* Run the main loop, idlers included, until done. It sleeps while there is
 * nothing to do; the timer is only there to end a test that would hang. */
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
   ck_assert_msg(!run.timed_out, "waited too long: %u commits to the compositor, %u input events handled",
                 mock.ncommits, _seen.count);
}

static unsigned int
_buffer_commits(void)
{
   unsigned int i, n = 0;

   for (i = 0; i < mock.ncommits; i++)
     if (mock.commits[i].has_buffer) n++;
   return n;
}

static const Mock_Commit *
_buffer_commit(unsigned int nth)
{
   unsigned int i;

   for (i = 0; i < mock.ncommits; i++)
     if (mock.commits[i].has_buffer && (!nth--)) return &mock.commits[i];
   return NULL;
}

static Eina_Bool
_buffer_commits_reached(void *data)
{
   return _buffer_commits() >= *(unsigned int *)data;
}

typedef struct _App
{
   Ecore_Evas *ee;
   Evas_Object *rect;
   int x;
} App;

static void
_app_redraw(App *app)
{
   evas_object_move(app->rect, ++app->x, 0);
}

static App *
_app_new(void)
{
   App *app = calloc(1, sizeof(*app));
   unsigned int want = 1;

   ecore_evas_init();
   app->ee = ecore_evas_new("wayland_shm", 0, 0, 100, 100, NULL);
   ck_assert(app->ee != NULL);
   app->rect = evas_object_rectangle_add(ecore_evas_get(app->ee));
   evas_object_color_set(app->rect, 255, 0, 0, 255);
   evas_object_resize(app->rect, 50, 50);
   evas_object_show(app->rect);
   ecore_evas_show(app->ee);

   _run_until(_buffer_commits_reached, &want);
   return app;
}

/* Draw, and wait for the compositor to get the commit of it */
static const Mock_Commit *
_app_redraw_and_commit(App *app)
{
   unsigned int want = _buffer_commits() + 1;

   _app_redraw(app);
   _run_until(_buffer_commits_reached, &want);
   return _buffer_commit(want - 1);
}

static void
_app_input_handled(unsigned int count)
{
   _run_until(_seen_count_reached, &count);
}

static void
_app_free(App *app)
{
   ecore_evas_free(app->ee);
   free(app);
   ecore_evas_shutdown();
}

static Mock_Surface *
_app_surface(void)
{
   ck_assert_int_eq(eina_list_count(mock.surfaces), 1);
   return eina_list_data_get(mock.surfaces);
}

/* Wait for the compositor to get the next commit of a buffer */
static const Mock_Commit *
_app_commit(void)
{
   unsigned int want = _buffer_commits() + 1;

   _run_until(_buffer_commits_reached, &want);
   return _buffer_commit(want - 1);
}

/* The application reacts to the pointer moving over its rectangle, as a
 * widget does: at once from the callback, or from a job, that says which
 * input it reacts to or not. */
typedef enum _React_How
{
   REACT_NOT,
   REACT_AT_ONCE,
   REACT_IN_JOB,
   REACT_IN_JOB_WITH_CAUSE
} React_How;

typedef struct _React
{
   App *app;
   React_How how;
   unsigned int cause;
} React;

static void
_react_job_cb(void *data)
{
   React *react = data;
   Evas *evas = ecore_evas_get(react->app->ee);

   if (react->how == REACT_IN_JOB_WITH_CAUSE)
     evas_input_cause_push(evas, react->cause);
   _app_redraw(react->app);
   if (react->how == REACT_IN_JOB_WITH_CAUSE)
     evas_input_cause_pop(evas);
}

static void
_react_move_cb(void *data, Evas *e, Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   React *react = data;

   switch (react->how)
     {
      case REACT_NOT:
        break;
      case REACT_AT_ONCE:
        _app_redraw(react->app);
        break;
      case REACT_IN_JOB:
      case REACT_IN_JOB_WITH_CAUSE:
        ck_assert(evas_input_cause_get(e, &react->cause));
        ecore_job_add(_react_job_cb, react);
        break;
     }
}

static void
_react_add(React *react, App *app)
{
   react->app = app;
   evas_object_event_callback_add(app->rect, EVAS_CALLBACK_MOUSE_MOVE,
                                  _react_move_cb, react);
}

static void
_app_scenario(void)
{
   Ecore_Wl2_Display *disp = _connect(EINA_TRUE);
   App *app = _app_new();
   React react = { NULL, REACT_AT_ONCE, 0 };

   _react_add(&react, app);
   mock_pointer_enter(_app_surface());

   mock_pointer_motion(3000, 5, 5);
   _app_input_handled(1);
   _assert_time(_app_commit(), 3000);

   _assert_no_time(_app_redraw_and_commit(app));

   /* Input that changes nothing, then a redraw for another reason, as a
    * cursor blinks: the redraw does not reflect the input */
   react.how = REACT_NOT;
   mock_pointer_motion(3016, 6, 6);
   _app_input_handled(2);
   _assert_no_time(_app_redraw_and_commit(app));

   /* A change made later is the effect of input only if it says so */
   react.how = REACT_IN_JOB;
   mock_pointer_motion(3032, 7, 7);
   _app_input_handled(3);
   _assert_no_time(_app_commit());

   react.how = REACT_IN_JOB_WITH_CAUSE;
   mock_pointer_motion(3048, 8, 8);
   _app_input_handled(4);
   _assert_time(_app_commit(), 3048);

   _app_free(app);
   _disconnect(disp);
}

EFL_START_TEST(wl2_input_ack_ecore_evas_sync_render)
{
   setenv("ECORE_EVAS_FORCE_SYNC_RENDER", "1", 1);
   _app_scenario();
}
EFL_END_TEST

EFL_START_TEST(wl2_input_ack_ecore_evas_async_render)
{
   unsetenv("ECORE_EVAS_FORCE_SYNC_RENDER");
   _app_scenario();
}
EFL_END_TEST

static Eina_Bool _inject_armed;

/* Called by the canvas once an asynchronous render is under way: the input
 * that comes now is handled before that render is committed. */
static void
_inject_during_render(void *data EINA_UNUSED, Evas *e EINA_UNUSED, void *ev EINA_UNUSED)
{
   unsigned int count = _seen.count + 1;
   int i;

   if (!_inject_armed) return;
   _inject_armed = EINA_FALSE;
   mock_pointer_motion(3100, 7, 7);
   for (i = 0; (i < PUMP_LIMIT) && (_seen.count < count); i++)
     ecore_main_loop_iterate();
   ck_assert_uint_ge(_seen.count, count);
}

EFL_START_TEST(wl2_input_ack_ecore_evas_input_during_async_render)
{
   Ecore_Wl2_Display *disp;
   App *app;
   const Mock_Commit *c;
   React react = { NULL, REACT_AT_ONCE, 0 };

   unsetenv("ECORE_EVAS_FORCE_SYNC_RENDER");
   disp = _connect(EINA_TRUE);
   app = _app_new();

   _react_add(&react, app);
   mock_pointer_enter(_app_surface());
   mock_pointer_motion(3000, 5, 5);
   _app_input_handled(1);
   _assert_time(_app_commit(), 3000);
   /* From a job, as evas loses a change made from the render flush
    * callback, where the input is handled here */
   react.how = REACT_IN_JOB_WITH_CAUSE;

   evas_event_callback_priority_add(ecore_evas_get(app->ee),
                                    EVAS_CALLBACK_RENDER_FLUSH_PRE,
                                    EVAS_CALLBACK_PRIORITY_AFTER,
                                    _inject_during_render, NULL);
   _inject_armed = EINA_TRUE;

   /* The render that began before 3100 was handled does not know of it */
   c = _app_redraw_and_commit(app);
   ck_assert_uint_eq(_seen.count, 2);
   _assert_no_time(c);

   _assert_time(_app_commit(), 3100);

   _app_free(app);
   _disconnect(disp);
}
EFL_END_TEST

static void
_teardown(void)
{
   mock_remove_dir();
}

void
ecore_wl2_test_input_ack(TCase *tc)
{
   tcase_add_checked_fixture(tc, NULL, _teardown);
   tcase_add_test(tc, wl2_input_ack_time_of_handled_input);
   tcase_add_test(tc, wl2_input_ack_only_when_changed);
   tcase_add_test(tc, wl2_input_ack_input_during_update_is_next);
   tcase_add_test(tc, wl2_input_ack_received_not_handled_is_not_acked);
   tcase_add_test(tc, wl2_input_ack_latest_of_a_batch);
   tcase_add_test(tc, wl2_input_ack_nothing_handled_yet);
   tcase_add_test(tc, wl2_input_ack_no_redraw_no_commit);
   tcase_add_test(tc, wl2_input_ack_commit_in_flight_update);
   tcase_add_test(tc, wl2_input_ack_no_global);
   tcase_add_test(tc, wl2_input_ack_two_windows);
   tcase_add_test(tc, wl2_input_ack_window_destroyed);
   tcase_add_test(tc, wl2_input_ack_every_kind_of_event);
   tcase_add_test(tc, wl2_input_ack_global_after_windows);
   tcase_add_test(tc, wl2_input_ack_marker_outlives_display);
   tcase_add_test(tc, wl2_input_ack_time_wraps_around);
   tcase_add_test(tc, wl2_input_ack_update_input_set);
   tcase_add_test(tc, wl2_input_ack_ecore_evas_sync_render);
   tcase_add_test(tc, wl2_input_ack_ecore_evas_async_render);
   tcase_add_test(tc, wl2_input_ack_ecore_evas_input_during_async_render);
}
