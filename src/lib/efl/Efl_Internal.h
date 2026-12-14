#ifndef _EFL_INTERNAL_H
#define _EFL_INTERNAL_H

/* The interfaces the efl library builds for the rest of EFL and does not
 * install: see priv_eo_files in interfaces/meson.build. Only code inside the
 * tree can include this. */

#include <Efl.h>

#if defined ( __cplusplus )
extern "C" {
#endif

/* Efl.h leaves EAPI empty on its way out, and the first declaration of a
 * function is what decides whether it is exported. */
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
#   define EAPI_WEAK __attribute__ ((weak))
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

#include "interfaces/efl_control.eo.h"
#include "interfaces/efl_ui_container_selectable.eo.h"

#if defined ( __cplusplus )
}
#endif

#undef EAPI
#define EAPI

#endif
