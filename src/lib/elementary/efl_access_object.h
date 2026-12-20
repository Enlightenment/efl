#ifndef EFL_ACCESS_H
#define EFL_ACCESS_H

#include "efl_access_object.eo.h"

#ifdef EFL_BETA_API_SUPPORT
/*
 * Sets a particilar state type for given state set.
 */
#define STATE_TYPE_SET(state_set, type)   (state_set|= (1ULL << type))

/**
 * Unsets a particilar state type for given state set.
 */
#define STATE_TYPE_UNSET(state_set, type) (state_set &= ~(1ULL << type))

/**
 * Gets value of a particilar state type for given state set.
 */
#define STATE_TYPE_GET(state_set, type)   (state_set & (1ULL << type))
#endif

/* Efl_Access_Attribute is beta, as are the members that hand out a list of
   them. */
#ifdef EFL_BETA_API_SUPPORT
/**
 * Free Efl_Access_Attributes_List
 */
EAPI void efl_access_attributes_list_free(Eina_List *list);

/**
 * Free the Efl_Access_Attribute type
 */
EAPI void
efl_access_attribute_free(Efl_Access_Attribute *attr);
#endif

/* Notifying assistive technologies.
 *
 * These are shorthands for the @protected notification methods of
 * Efl.Access.Object (efl_access_object_state_notify() and the rest), so a
 * file using them defines EFL_ACCESS_OBJECT_PROTECTED before including any
 * EFL header, as any implementation of a protected member does. */

/** Emits Accessible 'StateChanged' signal. */
#define efl_access_state_changed_signal_emit(obj, tp, nvl) \
   efl_access_object_state_notify((obj), (tp), (nvl))

/** Emits Accessible 'BoundsChanged' signal. */
#define efl_access_bounds_changed_signal_emit(obj, x, y, width, height) \
   efl_access_object_bounds_notify((obj), EINA_RECT((x), (y), (width), (height)))

/** Emits Accessible 'PropertyChanged' signal for 'Name' property. */
#define efl_access_i18n_name_changed_signal_emit(obj) \
   efl_access_object_property_notify((obj), EFL_ACCESS_PROPERTY_NAME)

/** Emits Accessible 'PropertyChanged' signal for 'Description' property. */
#define efl_access_description_changed_signal_emit(obj) \
   efl_access_object_property_notify((obj), EFL_ACCESS_PROPERTY_DESCRIPTION)

/** Emits Accessible 'PropertyChanged' signal for 'Parent' property. */
#define efl_access_parent_changed_signal_emit(obj) \
   efl_access_object_property_notify((obj), EFL_ACCESS_PROPERTY_PARENT)

/** Emits Accessible 'PropertyChanged' signal for 'Role' property. */
#define efl_access_role_changed_signal_emit(obj) \
   efl_access_object_property_notify((obj), EFL_ACCESS_PROPERTY_ROLE)

/** Emits Accessible 'PropertyChanged' signal for 'Value' property. */
#define efl_access_value_changed_signal_emit(obj) \
   efl_access_object_property_notify((obj), EFL_ACCESS_PROPERTY_VALUE)

/** Emits Accessible 'ChildrenChanged' signal with added child as argument. */
#define efl_access_children_changed_added_signal_emit(obj, child) \
   efl_access_object_children_notify((obj), EINA_TRUE, (child))

/** Emits Accessible 'ChildrenChanged' signal with deleted child as argument. */
#define efl_access_children_changed_del_signal_emit(obj, child) \
   efl_access_object_children_notify((obj), EINA_FALSE, (child))

/** Emits Accessible 'ActiveDescendantChanged' signal. */
#define efl_access_active_descendant_changed_signal_emit(obj, child) \
   efl_access_object_active_descendant_notify((obj), (child))

/** Emits Accessible 'VisibleDataChanged' signal. */
#define efl_access_visible_data_changed_signal_emit(obj) \
   efl_access_object_visible_data_notify((obj))

/** Emits Accessible 'AddAccessible' signal. */
#define efl_access_added(obj) \
   efl_access_object_added_notify((obj))

/** Emits Accessible 'RemoveAccessible' signal. */
#define efl_access_removed(obj) \
   efl_access_object_removed_notify((obj))

#ifdef EFL_BETA_API_SUPPORT
/* The untyped machinery under the notifications, kept out of Eo and of the
 * stable API: emitting any accessibility event by descriptor, and listening
 * to all of them, which is what an AT-SPI bridge does. */

/** Emits an accessibility event on @p accessible to every listener. */
EAPI void efl_access_object_event_emit(Eo *accessible, const Efl_Event_Description *event, void *event_info);

/** Registers a listener for every accessibility event of every object. */
EAPI Efl_Access_Event_Handler *efl_access_object_event_handler_add(Efl_Event_Cb cb, void *data);

/** Removes a listener added with efl_access_object_event_handler_add(). */
EAPI void efl_access_object_event_handler_del(Efl_Access_Event_Handler *handler);
#endif

#endif
