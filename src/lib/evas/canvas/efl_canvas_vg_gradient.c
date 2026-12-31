#include "evas_common_private.h"
#include "evas_private.h"

#include "evas_vg_private.h"

#include <strings.h>

#define MY_CLASS EFL_CANVAS_VG_GRADIENT_CLASS

static void
_efl_canvas_vg_gradient_stops_clear(Efl_Canvas_Vg_Gradient_Data *pd)
{
   free(pd->colors);
   pd->colors = NULL;
   pd->colors_count = 0;
}

static void
_efl_canvas_vg_gradient_efl_gfx_gradient_stop_set(Eo *obj EINA_UNUSED,
                                                Efl_Canvas_Vg_Gradient_Data *pd,
                                                Eina_Slice colors_slice)
{
   const Efl_Gfx_Gradient_Stop *colors = colors_slice.mem;
   unsigned int length = EINA_SLICE_COUNT(colors_slice, Efl_Gfx_Gradient_Stop);

   if (!length)
     _efl_canvas_vg_gradient_stops_clear(pd);
   else
     {
        pd->colors = realloc(pd->colors, length * sizeof(Efl_Gfx_Gradient_Stop));
        if (pd->colors)
          {
             memcpy(pd->colors, colors, length * sizeof(Efl_Gfx_Gradient_Stop));
             pd->colors_count = length;
          }
        else pd->colors_count = 0;
     }

   efl_canvas_vg_node_change(obj);
}

static Eina_Slice
_efl_canvas_vg_gradient_efl_gfx_gradient_stop_get(const Eo *obj EINA_UNUSED,
                                                Efl_Canvas_Vg_Gradient_Data *pd)
{
   return EINA_SLICE_N(pd->colors, pd->colors_count);
}

static void
_efl_canvas_vg_gradient_efl_gfx_gradient_spread_set(Eo *obj EINA_UNUSED,
                                                  Efl_Canvas_Vg_Gradient_Data *pd,
                                                  Efl_Gfx_Gradient_Spread spread)
{
   pd->spread = spread;

   efl_canvas_vg_node_change(obj);
}

static Efl_Gfx_Gradient_Spread
_efl_canvas_vg_gradient_efl_gfx_gradient_spread_get(const Eo *obj EINA_UNUSED,
                                                  Efl_Canvas_Vg_Gradient_Data *pd)
{
   return pd->spread;
}

static Eina_Bool
_efl_canvas_vg_gradient_efl_gfx_path_interpolate(Eo *obj,
                                         Efl_Canvas_Vg_Gradient_Data *pd,
                                         const Efl_VG *from, const Efl_VG *to,
                                         double pos_map)
{
   Efl_Canvas_Vg_Gradient_Data *fromd, *tod;
   Efl_Gfx_Gradient_Stop *colors;
   unsigned int i;
   double from_map;
   Eina_Bool r;

   r = efl_gfx_path_interpolate(efl_super(obj, EFL_CANVAS_VG_GRADIENT_CLASS), from, to, pos_map);

   fromd = efl_data_scope_get(from, EFL_CANVAS_VG_GRADIENT_CLASS);
   tod = efl_data_scope_get(to, EFL_CANVAS_VG_GRADIENT_CLASS);
   from_map = 1.0 - pos_map;

   if (!r) return EINA_FALSE;
   if (fromd->colors_count != tod->colors_count) return EINA_FALSE;
   if (!tod->colors_count)
     {
        _efl_canvas_vg_gradient_stops_clear(pd);
        return EINA_TRUE;
     }

   colors = realloc(pd->colors, sizeof (Efl_Gfx_Gradient_Stop) * tod->colors_count);
   if (!colors) return EINA_FALSE;

   pd->colors = colors;
   pd->colors_count = tod->colors_count;

#define INTP(Pd, From, To, I, Member, From_Map, Pos_Map)                \
   Pd->colors[I].Member = From->colors[I].Member * From_Map + To->colors[I].Member * Pos_Map

   for (i = 0; i < fromd->colors_count; i++)
     {
        INTP(pd, fromd, tod, i, offset, from_map, pos_map);
        INTP(pd, fromd, tod, i, r, from_map, pos_map);
        INTP(pd, fromd, tod, i, g, from_map, pos_map);
        INTP(pd, fromd, tod, i, b, from_map, pos_map);
        INTP(pd, fromd, tod, i, a, from_map, pos_map);
     }

#undef INTP

   return EINA_TRUE;
}

static void
_efl_canvas_vg_gradient_efl_object_destructor(Eo *obj, Efl_Canvas_Vg_Gradient_Data *pd)
{
   if (pd->colors) free(pd->colors);

   efl_destructor(efl_super(obj, MY_CLASS));
}


EOLIAN static Efl_VG *
_efl_canvas_vg_gradient_efl_duplicate_duplicate(const Eo *obj, Efl_Canvas_Vg_Gradient_Data *pd)

{
   Efl_VG *cn = NULL;

   cn = efl_duplicate(efl_super(obj, MY_CLASS));
   efl_gfx_gradient_stop_set(cn,
                             EINA_SLICE_N(pd->colors, pd->colors_count));
   efl_gfx_gradient_spread_set(cn, pd->spread);
   return cn;
}

EVAS_API void
evas_vg_gradient_stop_set(Evas_Vg_Gradient *obj, const Evas_Vg_Gradient_Stop *colors, unsigned int length)
{
   efl_gfx_gradient_stop_set(obj,
                             (Eina_Slice){ .len = length * sizeof (Efl_Gfx_Gradient_Stop),
                                           .mem = colors });
}

EVAS_API void
evas_vg_gradient_stop_get(Evas_Vg_Gradient *obj, const Evas_Vg_Gradient_Stop **colors, unsigned int *length)
{
   /* The legacy pair is a pointer and a count; the property is one slice. */
   Eina_Slice s = efl_gfx_gradient_stop_get(obj);

   if (colors) *colors = (const Evas_Vg_Gradient_Stop *)s.mem;
   if (length) *length = EINA_SLICE_COUNT(s, Efl_Gfx_Gradient_Stop);
}

EVAS_API void
evas_vg_gradient_spread_set(Evas_Vg_Gradient *obj, Evas_Vg_Gradient_Spread s)
{
   efl_gfx_gradient_spread_set(obj, (Efl_Gfx_Gradient_Spread)s);
}

EVAS_API Evas_Vg_Gradient_Spread
evas_vg_gradient_spread_get(Evas_Vg_Gradient *obj)
{
   return (Evas_Vg_Gradient_Spread)efl_gfx_gradient_spread_get(obj);
}

#include "efl_canvas_vg_gradient.eo.c"
