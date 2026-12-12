/* A small helper header defining ELM_API for elementary modules, it should be
 * included last in the modules C files.
 */

#ifndef ELM_MODULE_HELPER_H
#define ELM_MODULE_HELPER_H

#ifdef _WIN32
# ifndef EFL_MODULE_STATIC
#  define EMODAPI __declspec(dllexport)
# else
#  define EMODAPI
# endif
# define EMODAPI_WEAK
#elif defined(__GNUC__)
# if __GNUC__ >= 4
#  define EMODAPI __attribute__ ((visibility("default")))
#  ifdef EFL_STATIC
#   define EMODAPI_WEAK
#  else
#   define EMODAPI_WEAK __attribute__ ((weak))
#  endif
# else
#  define EMODAPI
#  define EMODAPI_WEAK
# endif
#else
# define EMODAPI
# define EMODAPI_WEAK
#endif

#ifdef EINA_MODULE_BUILTIN
/* every module defines these two and a static EFL links them all together:
 * the table of EINA_MODULE_BUILTIN_SYMBOLS() keeps the names elementary
 * looks for */
# define ELM_MODAPI_NAME_(name, id) name##_##id
# define ELM_MODAPI_NAME(name, id) ELM_MODAPI_NAME_(name, id)
# define elm_modapi_init ELM_MODAPI_NAME(_elm_modapi_init, EINA_MODULE_BUILTIN)
# define elm_modapi_shutdown ELM_MODAPI_NAME(_elm_modapi_shutdown, EINA_MODULE_BUILTIN)
#endif

#endif
