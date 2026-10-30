#ifndef _EOLIAN_CONSTRUCT_ONLY_EO_H_
#define _EOLIAN_CONSTRUCT_ONLY_EO_H_

#ifndef _CONSTRUCT_ONLY_EO_CLASS_TYPE
#define _CONSTRUCT_ONLY_EO_CLASS_TYPE

#ifndef _CONSTRUCT_ONLY_EO_CLASS_TYPE_FWD
#define _CONSTRUCT_ONLY_EO_CLASS_TYPE_FWD
typedef Eo Construct_Only;
#endif

#endif

#ifndef _CONSTRUCT_ONLY_EO_TYPES
#define _CONSTRUCT_ONLY_EO_TYPES


#endif
#ifdef EFL_BETA_API_SUPPORT
/** A class whose setup is only allowed during construction.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
#define CONSTRUCT_ONLY_CLASS construct_only_class_get()

EAPI EAPI_WEAK const Efl_Class *construct_only_class_get(void) EINA_CONST;

/**
 * @brief The name, fixed at construction.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 * @param[in] name The name.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
EAPI EAPI_WEAK void construct_only_name_set(Eo *obj, const char *name);

/**
 * @brief The name, fixed at construction.
 *
 * @param[in] obj The object.
 *
 * @return The name.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
EAPI EAPI_WEAK const char *construct_only_name_get(const Eo *obj);

/**
 * @brief The size, fixed at construction.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 * @param[in] size The size.
 *
 * @return @c true on success.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
EAPI EAPI_WEAK Eina_Bool construct_only_size_set(Eo *obj, int size);

/**
 * @brief The size, fixed at construction.
 *
 * @param[in] obj The object.
 *
 * @return The size.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
EAPI EAPI_WEAK int construct_only_size_get(const Eo *obj);

/**
 * @brief A property that stays settable at any time.
 *
 * @param[in] obj The object.
 * @param[in] level The level.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
EAPI EAPI_WEAK void construct_only_level_set(Eo *obj, int level);

/**
 * @brief A property that stays settable at any time.
 *
 * @param[in] obj The object.
 *
 * @return The level.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
EAPI EAPI_WEAK int construct_only_level_get(const Eo *obj);

/**
 * @brief A method that is only allowed during construction.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 * @param[in] mode The mode.
 * @param[in] label The labels.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
EAPI EAPI_WEAK void construct_only_configure(Eo *obj, int mode, Eina_List *label EFL_TRANSFER_OWNERSHIP);

/**
 * @brief A parameterless method that is only allowed during construction.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only
 */
EAPI EAPI_WEAK void construct_only_reset(Eo *obj);
#endif /* EFL_BETA_API_SUPPORT */

#endif
