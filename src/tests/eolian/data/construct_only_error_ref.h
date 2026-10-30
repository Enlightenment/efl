#ifndef _EOLIAN_CONSTRUCT_ONLY_ERROR_EO_H_
#define _EOLIAN_CONSTRUCT_ONLY_ERROR_EO_H_

#ifndef _CONSTRUCT_ONLY_ERROR_EO_CLASS_TYPE
#define _CONSTRUCT_ONLY_ERROR_EO_CLASS_TYPE

#ifndef _CONSTRUCT_ONLY_ERROR_EO_CLASS_TYPE_FWD
#define _CONSTRUCT_ONLY_ERROR_EO_CLASS_TYPE_FWD
typedef Eo Construct_Only_Error;
#endif

#endif

#ifndef _CONSTRUCT_ONLY_ERROR_EO_TYPES
#define _CONSTRUCT_ONLY_ERROR_EO_TYPES

/** An alias of Eina.Error.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only_Status
 */
typedef Eina_Error Construct_Only_Status;


#endif
#ifdef EFL_BETA_API_SUPPORT
/** A class whose construct only functions return errors.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only_Error
 */
#define CONSTRUCT_ONLY_ERROR_CLASS construct_only_error_class_get()

EAPI EAPI_WEAK const Efl_Class *construct_only_error_class_get(void) EINA_CONST;

/**
 * @brief Returns an error and declares no default: a refusal is EPERM.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 *
 * @return The error.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only_Error
 */
EAPI EAPI_WEAK Eina_Error construct_only_error_apply(Eo *obj);

/**
 * @brief Returns an alias of Eina.Error and declares no default: EPERM.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 *
 * @return The error.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only_Error
 */
EAPI EAPI_WEAK Construct_Only_Status construct_only_error_apply_alias(Eo *obj);

/**
 * @brief Returns an error with an explicit default, which wins.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 *
 * @return The error.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only_Error
 */
EAPI EAPI_WEAK Eina_Error construct_only_error_apply_default(Eo *obj);

/**
 * @brief A setter returning an error and declaring no default: EPERM.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 * @param[in] level The level.
 *
 * @return The error.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only_Error
 */
EAPI EAPI_WEAK Eina_Error construct_only_error_level_set(Eo *obj, int level);

/**
 * @brief A setter returning an error and declaring no default: EPERM.
 *
 * @param[in] obj The object.
 *
 * @return The level.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only_Error
 */
EAPI EAPI_WEAK int construct_only_error_level_get(const Eo *obj);

/**
 * @brief Not an error type, so the usual default.
 *
 * @note This function is only allowed during construction, inside efl_add and before the object is finalized.
 *
 * @param[in] obj The object.
 *
 * @return @c true on success.
 *
 * @since 1.66
 *
 * @ingroup Construct_Only_Error
 */
EAPI EAPI_WEAK Eina_Bool construct_only_error_apply_bool(Eo *obj);
#endif /* EFL_BETA_API_SUPPORT */

#endif
