#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "evas_common_private.h"

#ifndef EFL_ALWAYS_INLINE
# define EFL_ALWAYS_INLINE inline __attribute__((always_inline))
#endif

#include "evas_map_image_span_x86.h"

#define SPAN_FUNC(name, smooth, shade) \
static int \
name(DATA32 *d, int w, const Evas_Map_Span_Run *run) \
{ \
   return _map_span4(d, w, run, smooth, shade); \
}

SPAN_FUNC(_span_nearest, EINA_FALSE, EVAS_MAP_SPAN_PLAIN)
SPAN_FUNC(_span_nearest_color, EINA_FALSE, EVAS_MAP_SPAN_COLOR)
SPAN_FUNC(_span_nearest_gradient, EINA_FALSE, EVAS_MAP_SPAN_GRADIENT)
SPAN_FUNC(_span_smooth, EINA_TRUE, EVAS_MAP_SPAN_PLAIN)
SPAN_FUNC(_span_smooth_color, EINA_TRUE, EVAS_MAP_SPAN_COLOR)
SPAN_FUNC(_span_smooth_gradient, EINA_TRUE, EVAS_MAP_SPAN_GRADIENT)

const Evas_Map_Span_Func evas_common_map_span_sse3[2][EVAS_MAP_SPAN_SHADE_LAST] =
{
   { _span_nearest, _span_nearest_color, _span_nearest_gradient },
   { _span_smooth, _span_smooth_color, _span_smooth_gradient }
};
