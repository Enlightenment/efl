/* Stable-API consumer gate: the accessibility API, through Efl_Ui.h.
 *
 * Built with -UEFL_BETA_API_SUPPORT. None of the Efl.Access .eo files marks
 * its class @beta, only some of their members, so every class has to be
 * reachable here whichever header it arrives through: Efl.Access.Action and
 * Efl.Access.Component come in directly from Efl_Ui.h, Efl.Access.Object,
 * .Text, .Widget.Action and .Window through hand-written wrapper headers.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

/* The notification methods of Efl.Access.Object are @protected: calling them
 * from outside the object takes the guard, as implementing them would. */
#define EFL_ACCESS_OBJECT_PROTECTED 1

#include <Efl_Ui.h>

/* What the wrapper headers keep for the beta API: the window macros, which
 * expand to the raw event emitter that is beta, and names that do not carry
 * the library prefix. */
#if defined(STATE_TYPE_SET) || defined(STATE_TYPE_UNSET) || defined(STATE_TYPE_GET)
# error "the unprefixed STATE_TYPE_* macros leaked out of the beta API"
#endif
#if defined(efl_access_window_activated_signal_emit)
# error "the accessibility window macros leaked out of the beta API"
#endif

/* The shorthands of the stable notifications, on the other hand, must be there. */
#if !defined(efl_access_state_changed_signal_emit) || !defined(efl_access_added) || \
    !defined(efl_access_removed) || !defined(efl_access_bounds_changed_signal_emit)
# error "the accessibility notification shorthands are missing"
#endif

#include "access_beta_names.h"

/* Defining the struct again fails to compile if the beta header declared it. */
struct _Efl_Access_Action_Data
{
   int unrelated;
};

static const void * volatile classes[] = {
   (const void *) efl_access_object_mixin_get,
   (const void *) efl_access_text_interface_get,
   (const void *) efl_access_widget_action_mixin_get,
   (const void *) efl_access_window_interface_get,
   /* These two come in directly from Efl_Ui.h; they are here so that a
      regression in either direction is one file to read. */
   (const void *) efl_access_action_mixin_get,
   (const void *) efl_access_component_mixin_get,
};

/* Not called: the point is that the names resolve without the beta API. */
static void
never_called(Eo *obj)
{
   Eina_Iterator *it;

   (void) efl_access_object_role_get(obj);
   (void) efl_access_object_i18n_name_get(obj);
   (void) efl_access_object_description_get(obj);

   /* Telling a screen reader what changed, with plain arguments. */
   efl_access_object_state_notify(obj, EFL_ACCESS_STATE_TYPE_CHECKED, EINA_TRUE);
   efl_access_object_property_notify(obj, EFL_ACCESS_PROPERTY_NAME);
   efl_access_object_bounds_notify(obj, EINA_RECT(0, 0, 10, 10));
   efl_access_object_children_notify(obj, EINA_TRUE, obj);
   efl_access_object_active_descendant_notify(obj, obj);
   efl_access_object_selection_notify(obj);
   efl_access_object_visible_data_notify(obj);
   efl_access_object_added_notify(obj);
   efl_access_object_removed_notify(obj);
   efl_access_object_text_caret_moved_notify(obj);
   efl_access_object_text_changed_notify(obj, EINA_TRUE, "text", 0, 4);
   efl_access_object_text_selection_notify(obj);
   efl_access_state_changed_signal_emit(obj, EFL_ACCESS_STATE_TYPE_FOCUSED, EINA_FALSE);

   /* The children a container exposes: an iterator the caller frees. */
   it = efl_access_object_access_children_get(obj);
   if (it) eina_iterator_free(it);
}

int
main(void)
{
   (void) classes;
   (void) never_called;

   return 0;
}
