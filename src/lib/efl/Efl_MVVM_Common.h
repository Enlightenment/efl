#ifndef EFL_MODEL_COMMON_H__
# define EFL_MODEL_COMMON_H__

#if defined ( __cplusplus )
extern "C" {
#endif

#include <Eina.h>
#include <Eo.h>

#ifdef EAPI
# undef EAPI
#endif
#ifdef EWAPI
# undef EWAPI
#endif
#ifdef EOAPI
# undef EOAPI
#endif

#ifdef _WIN32
# ifdef EFL_BUILD
#  ifdef DLL_EXPORT
#   define EAPI __declspec(dllexport)
#  else
#   define EAPI
#  endif
# else
#  define EAPI __declspec(dllimport)
# endif
# define EAPI_WEAK
#else
# ifdef __GNUC__
#  if __GNUC__ >= 4
#   define EAPI __attribute__ ((visibility("default")))
#   ifdef EFL_STATIC
#    define EAPI_WEAK
#   else
#    define EAPI_WEAK __attribute__ ((weak))
#   endif
#  else
#   define EAPI
#   define EAPI_WEAK
#  endif
# else
#  define EAPI
#  define EAPI_WEAK
# endif
#endif

#define EWAPI EAPI EAPI_WEAK
#define EOAPI EAPI EAPI_WEAK

EAPI extern Eina_Error EFL_MODEL_ERROR_UNKNOWN;
EAPI extern Eina_Error EFL_MODEL_ERROR_NOT_SUPPORTED;
EAPI extern Eina_Error EFL_MODEL_ERROR_NOT_FOUND;
EAPI extern Eina_Error EFL_MODEL_ERROR_READ_ONLY;
EAPI extern Eina_Error EFL_MODEL_ERROR_INIT_FAILED;
EAPI extern Eina_Error EFL_MODEL_ERROR_INCORRECT_VALUE;
EAPI extern Eina_Error EFL_MODEL_ERROR_PERMISSION_DENIED;
EAPI extern Eina_Error EFL_MODEL_ERROR_INVALID_OBJECT; /**< @since 1.19 */

EAPI extern Eina_Error EFL_PROPERTY_ERROR_INVALID_KEY; /**< Returned when the given key during a efl_ui_property_bind does not exist on the object. */

EAPI extern Eina_Error EFL_FACTORY_ERROR_NOT_SUPPORTED; /**< Returned error when factory got a request that it can't fullfil due to a set of unsupported parameters @since 1.22 */

#include "interfaces/efl_model_types.eot.h"
#include "interfaces/efl_model.eo.h"

EAPI int efl_model_init(void);

/**
 * @brief The index of a child that is nowhere: it left its model, or has none.
 *
 * @since 1.30
 */
#define EFL_MODEL_INDEX_GONE 0xFFFFFFFFu

/**
 * @brief Finds where the child that was at @p index went.
 *
 * @param steps The steps of an @c EFL_MODEL_EVENT_CHILDREN_CHANGED event: a
 *              slice of #Efl_Model_Children_Step.
 * @param index The index of the child before the event.
 * @return The index of that child after the event, or
 *         #EFL_MODEL_INDEX_GONE if it was removed. Passing
 *         #EFL_MODEL_INDEX_GONE returns it. An index past the last child is
 *         moved as if there was a child at it.
 *
 * The steps have to be as a model raised them. A reorder that is shorter
 * than it says gives #EFL_MODEL_INDEX_GONE for the children it is missing.
 *
 * This is meant for a few indices, such as a focused or a selected child. To
 * move data kept for every child, use efl_model_children_steps_apply().
 *
 * @since 1.30
 */
EAPI unsigned int efl_model_children_steps_index_follow(const Eina_Slice *steps,
                                                        unsigned int index);

/**
 * @brief Moves the elements of an array with one element per child as the
 *        children moved.
 *
 * @param steps The steps of an @c EFL_MODEL_EVENT_CHILDREN_CHANGED event: a
 *              slice of #Efl_Model_Children_Step.
 * @param array The array, allocated with malloc() or @c NULL when @p count is
 *              0. It is reallocated when it has to grow, and belongs to the
 *              caller. It is never shrunk.
 * @param elem_size The size of one element, not 0.
 * @param count The number of elements of @p array, one per child before the
 *              event. Updated to the number of children after it.
 * @param fill The element each added child is given, or @c NULL to set it
 *             to zero bytes.
 * @return #EINA_TRUE on success. #EINA_FALSE if a step does not fit in
 *         @p count children, a reorder is not a permutation, or memory ran
 *         out: @p array, its elements and @p count are then left as they
 *         were.
 *
 * The elements of removed children are overwritten without notice: release
 * anything they own before the call.
 *
 * @since 1.30
 */
EAPI Eina_Bool efl_model_children_steps_apply(const Eina_Slice *steps, void **array,
                                              unsigned int elem_size, unsigned int *count,
                                              const void *fill);


/**
 * @brief Notifies a property changed event with an @c EFL_MODEL_EVENT_PROPERTIES_CHANGED
 *
 * @param model The model to be notified
 * @param property The changed property
 *
 * @since 1.17
 */
EAPI void _efl_model_properties_changed_internal(const Efl_Model *model, ...);

#define efl_model_properties_changed(Model, ...) _efl_model_properties_changed_internal(Model, ##__VA_ARGS__, NULL)

/**
 * @brief Notifies a property invalidated event with an @c EFL_MODEL_EVENT_PROPERTIES_CHANGED
 *
 * @param model The model to be notified
 * @param property The invalidated property
 *
 * @since 1.17
 */
EAPI void efl_model_property_invalidated_notify(Efl_Model *model, const char *property);

/**
 * @brief Callback to setup a member of @c Eina_Value_Struct
 *
 * @param data The user data
 * @param index The member index
 * @param member The member to fill its name and type. Must use @c Eina_Stringshare for name.
 */
typedef void (*Efl_Model_Value_Struct_Member_Setup_Cb)(void *data, int index, Eina_Value_Struct_Member *member);

/**
 * @brief Creates a new struct description
 *
 * @param member_count The number of struct members
 * @param setup_cb The callback to setup struct members
 * @param data The user data
 * @return Returns the struct description
 *
 * @since 1.17
 */
EAPI Eina_Value_Struct_Desc *efl_model_value_struct_description_new(unsigned int member_count, Efl_Model_Value_Struct_Member_Setup_Cb setup_cb, void *data) EINA_ARG_NONNULL(2);

/**
 * @brief Frees the memory allocated to the struct description.
 *
 * @param desc The struct description. If @c NULL, the function returns immediately.
 *
 * @since 1.17
 */
EAPI void efl_model_value_struct_description_free(Eina_Value_Struct_Desc *desc);

#if defined ( __cplusplus )
}
#endif

#endif
