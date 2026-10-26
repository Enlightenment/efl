#ifndef _EOLIAN_STYLES_EO_H_
#define _EOLIAN_STYLES_EO_H_

#ifndef _STYLES_EO_CLASS_TYPE
#define _STYLES_EO_CLASS_TYPE

#ifndef _STYLES_EO_CLASS_TYPE_FWD
#define _STYLES_EO_CLASS_TYPE_FWD
typedef Eo Styles;
#endif

#endif

#ifndef _STYLES_EO_TYPES
#define _STYLES_EO_TYPES


#endif
/** A class with theme variants.
 *
 * @since 1.66
 *
 * @ingroup Styles
 */
#define STYLES_CLASS styles_class_get()

EAPI EAPI_WEAK const Efl_Class *styles_class_get(void) EINA_CONST;

/** Style 1
 *
 * @since 1.66
 *
 * @ingroup Styles
 */
#define STYLES_STYLE_STYLE1 "style1"

#ifdef EFL_BETA_API_SUPPORT
/** Style 2
 *
 * @since 1.66
 *
 * @ingroup Styles
 */
#define STYLES_STYLE_STYLE2 "style2"
#endif /* EFL_BETA_API_SUPPORT */

/** Use @ref styles_new_way.
 *
 * @since 1.66
 *
 * @ingroup Styles
 */
EAPI EAPI_WEAK void styles_old_way(Eo *obj) EINA_DEPRECATED;

/** What replaces @ref styles_old_way.
 *
 * @since 1.66
 *
 * @ingroup Styles
 */
EAPI EAPI_WEAK void styles_new_way(Eo *obj);

/**
 * @brief Use @ref styles_new_way.
 *
 * @param[in] obj The object.
 *
 * @return A value.
 *
 * @since 1.66
 *
 * @ingroup Styles
 */
EAPI EAPI_WEAK int styles_old_prop_get(const Eo *obj) EINA_DEPRECATED;

#endif
