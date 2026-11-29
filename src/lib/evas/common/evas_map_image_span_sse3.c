#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "evas_common_private.h"

#ifndef EFL_ALWAYS_INLINE
# define EFL_ALWAYS_INLINE inline __attribute__((always_inline))
#endif

#include "evas_map_image_span_x86.h"

#define SPAN_FUNC(name, smooth, shade, persp, outside) \
static int \
name(DATA32 *d, int w, const Evas_Map_Span_Run *run) \
{ \
   return _map_span4(d, 0, w, run, smooth, shade, persp, outside); \
}

#define SPAN_FUNCS(prefix, persp) \
   SPAN_FUNC(prefix##_nearest, EINA_FALSE, EVAS_MAP_SPAN_PLAIN, persp, EINA_FALSE) \
   SPAN_FUNC(prefix##_nearest_color, EINA_FALSE, EVAS_MAP_SPAN_COLOR, persp, EINA_FALSE) \
   SPAN_FUNC(prefix##_nearest_gradient, EINA_FALSE, EVAS_MAP_SPAN_GRADIENT, persp, EINA_FALSE) \
   SPAN_FUNC(prefix##_smooth, EINA_TRUE, EVAS_MAP_SPAN_PLAIN, persp, EINA_FALSE) \
   SPAN_FUNC(prefix##_smooth_color, EINA_TRUE, EVAS_MAP_SPAN_COLOR, persp, EINA_FALSE) \
   SPAN_FUNC(prefix##_smooth_gradient, EINA_TRUE, EVAS_MAP_SPAN_GRADIENT, persp, EINA_FALSE)

SPAN_FUNCS(_flat, EINA_FALSE)
SPAN_FUNCS(_persp, EINA_TRUE)
SPAN_FUNC(_outside, EINA_TRUE, EVAS_MAP_SPAN_PLAIN, EINA_FALSE, EINA_TRUE)
SPAN_FUNC(_outside_color, EINA_TRUE, EVAS_MAP_SPAN_COLOR, EINA_FALSE, EINA_TRUE)
SPAN_FUNC(_outside_gradient, EINA_TRUE, EVAS_MAP_SPAN_GRADIENT, EINA_FALSE, EINA_TRUE)

#define SPAN_TABLE(prefix) \
   { \
      { prefix##_nearest, prefix##_nearest_color, prefix##_nearest_gradient }, \
      { prefix##_smooth, prefix##_smooth_color, prefix##_smooth_gradient } \
   }

const Evas_Map_Span_Funcs evas_common_map_span_sse3 =
{
   SPAN_TABLE(_flat),
   SPAN_TABLE(_persp),
   { _outside, _outside_color, _outside_gradient }
};
