#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <math.h>
#include "elput_private.h"
#include "elput_suite.h"

/* No device is on this seat: libinput starts without opening any */
#define TEST_SEAT "seat-elput-test"

typedef struct
{
   void *user_data;
   int finger_count;
   int accel_available;
   int natural_available;
   uint32_t scroll_methods;
   int accel_calls;
   double accel_speed;
   int natural_calls;
   int natural_enabled;
   int method_calls;
   enum libinput_config_scroll_method method;
} Fake_Device;

typedef struct
{
   enum libinput_event_type type;
   struct libinput_device *device;
   enum libinput_pointer_axis_source source;
   int has_axis[2];
   double value[2];
   double value_discrete[2];
   uint32_t time;
   uint64_t time_usec;
} Fake_Event;

static Fake_Device *_fake_device(struct libinput_device *device)
{
   return (Fake_Device *)device;
}

static Fake_Event *_fake_event(void *event)
{
   return event;
}

int __wrap_libinput_device_has_capability(struct libinput_device *device,
                                          enum libinput_device_capability capability)
{
   (void)device;
   return capability == LIBINPUT_DEVICE_CAP_POINTER;
}

int __wrap_libinput_device_config_tap_get_finger_count(struct libinput_device *device)
{
   return _fake_device(device)->finger_count;
}

int __wrap_libinput_device_config_accel_is_available(struct libinput_device *device)
{
   return _fake_device(device)->accel_available;
}

enum libinput_config_status
__wrap_libinput_device_config_accel_set_speed(struct libinput_device *device, double speed)
{
   Fake_Device *fake = _fake_device(device);

   fake->accel_calls++;
   fake->accel_speed = speed;
   return LIBINPUT_CONFIG_STATUS_SUCCESS;
}

int __wrap_libinput_device_config_scroll_has_natural_scroll(struct libinput_device *device)
{
   return _fake_device(device)->natural_available;
}

enum libinput_config_status
__wrap_libinput_device_config_scroll_set_natural_scroll_enabled
  (struct libinput_device *device, int enable)
{
   Fake_Device *fake = _fake_device(device);

   fake->natural_calls++;
   fake->natural_enabled = enable;
   return LIBINPUT_CONFIG_STATUS_SUCCESS;
}

uint32_t __wrap_libinput_device_config_scroll_get_methods(struct libinput_device *device)
{
   return _fake_device(device)->scroll_methods;
}

enum libinput_config_status
__wrap_libinput_device_config_scroll_set_method(struct libinput_device *device,
                                                enum libinput_config_scroll_method method)
{
   Fake_Device *fake = _fake_device(device);

   fake->method_calls++;
   fake->method = method;
   return LIBINPUT_CONFIG_STATUS_SUCCESS;
}

const char *__wrap_libinput_device_get_name(struct libinput_device *device)
{
   (void)device;
   return "fake device";
}

void *__wrap_libinput_device_get_user_data(struct libinput_device *device)
{
   return _fake_device(device)->user_data;
}

enum libinput_event_type __wrap_libinput_event_get_type(struct libinput_event *event)
{
   return _fake_event(event)->type;
}

struct libinput_device *__wrap_libinput_event_get_device(struct libinput_event *event)
{
   return _fake_event(event)->device;
}

struct libinput_event_pointer *__wrap_libinput_event_get_pointer_event(struct libinput_event *event)
{
   return (struct libinput_event_pointer *)event;
}

int __wrap_libinput_event_pointer_has_axis(struct libinput_event_pointer *event,
                                           enum libinput_pointer_axis axis)
{
   return _fake_event(event)->has_axis[axis];
}

enum libinput_pointer_axis_source
__wrap_libinput_event_pointer_get_axis_source(struct libinput_event_pointer *event)
{
   return _fake_event(event)->source;
}

double __wrap_libinput_event_pointer_get_axis_value(struct libinput_event_pointer *event,
                                                    enum libinput_pointer_axis axis)
{
   return _fake_event(event)->value[axis];
}

double __wrap_libinput_event_pointer_get_axis_value_discrete(struct libinput_event_pointer *event,
                                                             enum libinput_pointer_axis axis)
{
   return _fake_event(event)->value_discrete[axis];
}

uint32_t __wrap_libinput_event_pointer_get_time(struct libinput_event_pointer *event)
{
   return _fake_event(event)->time;
}

uint64_t __wrap_libinput_event_pointer_get_time_usec(struct libinput_event_pointer *event)
{
   return _fake_event(event)->time_usec;
}

static Elput_Manager *
_test_manager_input_init(void)
{
   Elput_Manager *em;

   em = calloc(1, sizeof(Elput_Manager));
   ck_assert_ptr_nonnull(em);
   em->seat = TEST_SEAT;
   ck_assert(elput_input_init(em));
   return em;
}

static void
_test_manager_input_init_wait(Elput_Manager *em)
{
   while (em->input.thread)
     ecore_main_loop_iterate_may_block(EINA_TRUE);
}

static void
_test_manager_free(Elput_Manager *em)
{
   elput_input_shutdown(em);
   free(em);
}

EFL_START_TEST(elput_test_input_enable_during_init)
{
   Elput_Manager *em;

   em = _test_manager_input_init();
   _elput_input_enable(em);
   _test_manager_input_init_wait(em);
   ck_assert_ptr_nonnull(em->input.lib);
   ck_assert_ptr_nonnull(em->input.hdlr);
   ck_assert(!em->input.suspended);
   _test_manager_free(em);
}
EFL_END_TEST

EFL_START_TEST(elput_test_input_disable_during_init)
{
   Elput_Manager *em;

   em = _test_manager_input_init();
   _elput_input_disable(em);
   _test_manager_input_init_wait(em);
   ck_assert_ptr_nonnull(em->input.lib);
   ck_assert_ptr_nonnull(em->input.hdlr);
   ck_assert(em->input.suspended);
   _elput_input_enable(em);
   ck_assert(!em->input.suspended);
   _test_manager_free(em);
}
EFL_END_TEST

EFL_START_TEST(elput_test_input_touch_settings)
{
   Elput_Manager em = { 0 };
   Elput_Seat seat = { 0 };
   Fake_Device mouse = { 0 }, touch = { 0 };
   Elput_Device mouse_dev = { 0 }, touch_dev = { 0 };

   mouse.finger_count = 0;
   mouse.accel_available = 1;
   mouse.scroll_methods = LIBINPUT_CONFIG_SCROLL_2FG | LIBINPUT_CONFIG_SCROLL_EDGE;
   touch.finger_count = 5;
   touch.accel_available = 1;
   touch.natural_available = 1;
   touch.scroll_methods = LIBINPUT_CONFIG_SCROLL_2FG | LIBINPUT_CONFIG_SCROLL_EDGE;

   seat.name = "seat0";
   seat.manager = &em;
   seat.refs = 1;

   mouse_dev.seat = &seat;
   mouse_dev.device = (struct libinput_device *)&mouse;
   touch_dev.seat = &seat;
   touch_dev.device = (struct libinput_device *)&touch;
   mouse.user_data = &mouse_dev;
   touch.user_data = &touch_dev;
   seat.devices = eina_list_append(seat.devices, &mouse_dev);
   seat.devices = eina_list_append(seat.devices, &touch_dev);
   em.input.seats = eina_list_append(em.input.seats, &seat);

   elput_input_pointer_accel_speed_set(&em, "seat0", 0.75);
   ck_assert_int_eq(mouse.accel_calls, 1);
   ck_assert(fabs(mouse.accel_speed - 0.75) < 1e-9);
   ck_assert_int_eq(touch.accel_calls, 0);

   elput_input_touch_accel_speed_set(&em, "seat0", -0.25);
   ck_assert_int_eq(mouse.accel_calls, 1);
   ck_assert_int_eq(touch.accel_calls, 1);
   ck_assert(fabs(touch.accel_speed + 0.25) < 1e-9);

   elput_input_touch_natural_scroll_set(&em, "seat0", EINA_TRUE);
   ck_assert_int_eq(mouse.natural_calls, 0);
   ck_assert_int_eq(touch.natural_calls, 1);
   ck_assert_int_eq(touch.natural_enabled, 1);

   elput_input_touch_scroll_method_set(&em, "seat0",
                                       ELPUT_TOUCH_SCROLL_METHOD_EDGE);
   ck_assert_int_eq(mouse.method_calls, 0);
   ck_assert_int_eq(touch.method_calls, 1);
   ck_assert_int_eq(touch.method, LIBINPUT_CONFIG_SCROLL_EDGE);

   elput_input_touch_scroll_method_set(&em, "other",
                                       ELPUT_TOUCH_SCROLL_METHOD_TWO_FINGER);
   ck_assert_int_eq(touch.method_calls, 1);

   eina_list_free(em.input.seats);
   eina_list_free(seat.devices);
}
EFL_END_TEST

typedef struct
{
   int raw_count;
   Elput_Event_Pointer_Axis raw;
   int wheel_count;
   int wheel[2];
} Axis_Seen;

static Eina_Bool
_axis_seen_cb(void *data, int type EINA_UNUSED, void *event)
{
   Axis_Seen *seen = data;
   Elput_Event_Pointer_Axis *ev = event;

   seen->raw_count++;
   seen->raw = *ev;
   return ECORE_CALLBACK_PASS_ON;
}

static Eina_Bool
_wheel_seen_cb(void *data, int type EINA_UNUSED, void *event)
{
   Axis_Seen *seen = data;
   Ecore_Event_Mouse_Wheel *ev = event;
   int axis = ev->direction ? 1 : 0;

   seen->wheel_count++;
   seen->wheel[axis] = ev->z;
   return ECORE_CALLBACK_PASS_ON;
}

static void
_fake_axis_event(Fake_Event *event, Fake_Device *fake,
                 enum libinput_pointer_axis_source source)
{
   memset(event, 0, sizeof(*event));
   event->type = LIBINPUT_EVENT_POINTER_AXIS;
   event->device = (struct libinput_device *)fake;
   event->source = source;
   event->time = 1234;
   event->time_usec = 1234567;
}

static void
_axis_process(Axis_Seen *seen, Fake_Event *event)
{
   memset(seen, 0, sizeof(*seen));
   ck_assert_int_eq(_evdev_event_process((struct libinput_event *)event), 1);
   ecore_main_loop_iterate();
   ecore_main_loop_iterate();
}

EFL_START_TEST(elput_test_input_axis)
{
   Elput_Manager em = { 0 };
   Elput_Seat seat = { 0 };
   Elput_Pointer ptr = { 0 };
   Elput_Device edev = { 0 };
   Fake_Device fake = { 0 };
   Fake_Event event;
   Axis_Seen seen;
   Ecore_Event_Handler *axis_h, *wheel_h;

   seat.name = "seat0";
   seat.manager = &em;
   seat.refs = 1;
   seat.count.ptr = 1;
   seat.ptr = &ptr;
   ptr.seat = &seat;
   em.input.seats = eina_list_append(em.input.seats, &seat);
   edev.seat = &seat;
   edev.device = (struct libinput_device *)&fake;
   fake.user_data = &edev;
   seat.devices = eina_list_append(seat.devices, &edev);

   axis_h = ecore_event_handler_add(ELPUT_EVENT_POINTER_AXIS,
                                    _axis_seen_cb, &seen);
   wheel_h = ecore_event_handler_add(ECORE_EVENT_MOUSE_WHEEL,
                                     _wheel_seen_cb, &seen);

   _fake_axis_event(&event, &fake, LIBINPUT_POINTER_AXIS_SOURCE_FINGER);
   event.has_axis[LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL] = 1;
   event.value[LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL] = 0.4;
   _axis_process(&seen, &event);
   ck_assert_int_eq(seen.raw_count, 1);
   ck_assert_int_eq(seen.raw.source, ELPUT_POINTER_AXIS_SOURCE_FINGER);
   ck_assert(seen.raw.vertical_valid);
   ck_assert(fabs(seen.raw.vertical - 0.4) < 1e-9);
   ck_assert(!seen.raw.vertical_stop);
   ck_assert_int_eq(seen.wheel_count, 0);

   _axis_process(&seen, &event);
   ck_assert_int_eq(seen.wheel_count, 0);

   _axis_process(&seen, &event);
   ck_assert_int_eq(seen.wheel_count, 1);
   ck_assert_int_eq(seen.wheel[ELPUT_POINTER_AXIS_VERTICAL], 1);
   ck_assert(fabs(edev.scroll[ELPUT_POINTER_AXIS_VERTICAL] - 0.2) < 1e-9);

   event.value[LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL] = 0.0;
   _axis_process(&seen, &event);
   ck_assert_int_eq(seen.raw_count, 1);
   ck_assert(seen.raw.vertical_stop);
   ck_assert_int_eq(seen.wheel_count, 0);
   ck_assert(fabs(edev.scroll[ELPUT_POINTER_AXIS_VERTICAL]) < 1e-9);

   _fake_axis_event(&event, &fake, LIBINPUT_POINTER_AXIS_SOURCE_CONTINUOUS);
   event.has_axis[LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL] = 1;
   event.value[LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL] = -2.5;
   _axis_process(&seen, &event);
   ck_assert_int_eq(seen.raw.source, ELPUT_POINTER_AXIS_SOURCE_CONTINUOUS);
   ck_assert(seen.raw.horizontal_valid);
   ck_assert(fabs(seen.raw.horizontal + 2.5) < 1e-9);
   ck_assert_int_eq(seen.wheel_count, 1);
   ck_assert_int_eq(seen.wheel[ELPUT_POINTER_AXIS_HORIZONTAL], -2);

   _fake_axis_event(&event, &fake, LIBINPUT_POINTER_AXIS_SOURCE_WHEEL);
   event.has_axis[LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL] = 1;
   event.has_axis[LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL] = 1;
   event.value_discrete[LIBINPUT_POINTER_AXIS_SCROLL_VERTICAL] = 2;
   event.value_discrete[LIBINPUT_POINTER_AXIS_SCROLL_HORIZONTAL] = -1;
   _axis_process(&seen, &event);
   ck_assert_int_eq(seen.raw_count, 1);
   ck_assert_int_eq(seen.raw.source, ELPUT_POINTER_AXIS_SOURCE_WHEEL);
   ck_assert(seen.raw.vertical_valid);
   ck_assert(seen.raw.horizontal_valid);
   ck_assert_int_eq(seen.raw.vertical_discrete, 2);
   ck_assert_int_eq(seen.raw.horizontal_discrete, -1);
   ck_assert_int_eq(seen.wheel_count, 2);
   ck_assert_int_eq(seen.wheel[ELPUT_POINTER_AXIS_VERTICAL], 2);
   ck_assert_int_eq(seen.wheel[ELPUT_POINTER_AXIS_HORIZONTAL], -1);

   ecore_event_handler_del(axis_h);
   ecore_event_handler_del(wheel_h);
   eina_list_free(em.input.seats);
   eina_list_free(seat.devices);
}
EFL_END_TEST

void
elput_test_input(TCase *tc)
{
   tcase_add_test(tc, elput_test_input_enable_during_init);
   tcase_add_test(tc, elput_test_input_disable_during_init);
   tcase_add_test(tc, elput_test_input_touch_settings);
   tcase_add_test(tc, elput_test_input_axis);
}
