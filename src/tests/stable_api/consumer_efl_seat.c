/* Stable-API consumer gate: multi-seat input.
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined. More than one pointer,
 * keyboard or touchscreen can drive one canvas, and a stable only application
 * has to be able to ask which seat clicked, enumerate the seats and focus an
 * object for one seat rather than for all of them.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Ui.h>

static void
on_device(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Efl_Input_Device *dev = ev->info;

   (void) efl_input_device_type_get(dev);
}

/* Not called; the point is that all of this compiles and links. */
static void
never_called(Eo *win, Eo *obj, Eo *event)
{
   Eina_Iterator *seats, *fingers;
   Efl_Input_Device *seat, *dev;
   Eina_Position2D pos;

   /* which seats are there, and which is the default */
   seats = efl_canvas_scene_seats(win);
   eina_iterator_free(seats);
   seat = efl_canvas_scene_seat_default_get(win);
   dev = efl_canvas_scene_seat_get(win, efl_input_device_seat_id_get(seat));
   (void) efl_canvas_scene_device_get(win, "default");

   /* and when one comes or goes */
   efl_event_callback_add(win, EFL_CANVAS_SCENE_EVENT_DEVICE_ADDED, on_device, NULL);
   efl_event_callback_add(win, EFL_CANVAS_SCENE_EVENT_DEVICE_CHANGED, on_device, NULL);
   efl_event_callback_add(win, EFL_CANVAS_SCENE_EVENT_DEVICE_REMOVED, on_device, NULL);

   /* the fingers on a window, one seat at a time */
   fingers = efl_ui_win_pointer_iterate(win, seat);
   eina_iterator_free(fingers);

   /* where a given seat's pointer is */
   efl_canvas_scene_pointer_position_get(win, seat, &pos);
   (void) efl_canvas_pointer_inside_get(win, seat);

   /* focus, per seat rather than for all of them */
   efl_canvas_object_seat_focus_add(obj, seat);
   (void) efl_canvas_object_seat_focus_check(obj, seat);
   efl_canvas_object_seat_focus_del(obj, seat);

   /* how a pointer grabs, per device */
   efl_canvas_object_pointer_mode_set(obj, EFL_INPUT_OBJECT_POINTER_MODE_NO_GRAB);
   (void) efl_canvas_object_pointer_mode_get(obj);
   efl_canvas_object_pointer_mode_by_device_set(obj, dev, EFL_INPUT_OBJECT_POINTER_MODE_AUTO_GRAB);
   (void) efl_canvas_object_pointer_mode_by_device_get(obj, dev);

   /* and reading a raw axis off a pointer event */
   (void) efl_input_pointer_value_has_get(event, EFL_INPUT_VALUE_X);
   (void) efl_input_pointer_value_get(event, EFL_INPUT_VALUE_X);

   /* modifier and lock state, which are per seat too */
   (void) efl_input_modifier_enabled_get(event, EFL_INPUT_MODIFIER_SHIFT, seat);
   (void) efl_input_lock_enabled_get(event, EFL_INPUT_LOCK_CAPS, seat);
}

int
main(void)
{
   const void * volatile sym = (const void *) efl_input_device_class_get;

   (void) sym;
   (void) never_called;

   return 0;
}
