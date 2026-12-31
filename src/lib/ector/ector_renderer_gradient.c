#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>
#include <Ector.h>

#include "ector_private.h"

#define MY_CLASS ECTOR_RENDERER_GRADIENT_MIXIN

static void
_ector_renderer_gradient_efl_gfx_gradient_stop_set(Eo *obj EINA_UNUSED,
                                                                Ector_Renderer_Gradient_Data *pd,
                                                                Eina_Slice colors)
{
   unsigned int length = EINA_SLICE_COUNT(colors, Efl_Gfx_Gradient_Stop);

   if (!length)
     {
        free(pd->colors);
        pd->colors = NULL;
        pd->colors_count = 0;
        return ;
     }

   pd->colors = realloc(pd->colors, length * sizeof(Efl_Gfx_Gradient_Stop));
   if (!pd->colors)
     {
        pd->colors_count = 0;
        return ;
     }

   memcpy(pd->colors, colors.mem, length * sizeof(Efl_Gfx_Gradient_Stop));
   pd->colors_count = length;
}

static Eina_Slice
_ector_renderer_gradient_efl_gfx_gradient_stop_get(const Eo *obj EINA_UNUSED,
                                                                Ector_Renderer_Gradient_Data *pd)
{
   return EINA_SLICE_N(pd->colors, pd->colors_count);
}

static void
_ector_renderer_gradient_efl_gfx_gradient_spread_set(Eo *obj EINA_UNUSED,
                                                                  Ector_Renderer_Gradient_Data *pd,
                                                                  Efl_Gfx_Gradient_Spread s)
{
   pd->s = s;
}

static Efl_Gfx_Gradient_Spread
_ector_renderer_gradient_efl_gfx_gradient_spread_get(const Eo *obj EINA_UNUSED,
                                                                  Ector_Renderer_Gradient_Data *pd)
{
   return pd->s;
}

static void
_ector_renderer_gradient_efl_object_invalidate(Eo *obj EINA_UNUSED,
                                               Ector_Renderer_Gradient_Data *pd)
{
   if (pd->colors) free(pd->colors);
}

#include "ector_renderer_gradient.eo.c"
