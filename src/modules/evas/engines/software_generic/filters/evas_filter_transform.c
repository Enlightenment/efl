#include "evas_engine_filter.h"

/* Apply geometrical transformations to a buffer.
 *
 * This filter is a very simplistic at the moment, future improvements require
 * more options to the API.
 */

static Eina_Bool
_vflip_cpu(Evas_Filter_Command *cmd)
{
   unsigned int src_len, src_stride, dst_len, dst_stride;
   uint8_t *in, *out = NULL;
   int w, h, sy, oy, center, t, b, objh, reach, sum, first, last;
   Efl_Gfx_Colorspace cspace = cmd->output->alpha_only ? E_ALPHA : E_ARGB;
   Eina_Bool ret = 0;

   if (!cmd->draw.A && (cmd->draw.rop == EFL_GFX_RENDER_OP_BLEND))
     return EINA_TRUE;

   w = cmd->input->w;
   h = cmd->input->h;
   in = _buffer_map_all(cmd->input->buffer, &src_len, E_READ, cspace, &src_stride);
   out = _buffer_map_all(cmd->output->buffer, &dst_len,
                         E_WRITE | ECTOR_BUFFER_ACCESS_FLAG_COW,
                         cspace, &dst_stride);

   EINA_SAFETY_ON_FALSE_GOTO(cmd->output->w == w, end);
   EINA_SAFETY_ON_FALSE_GOTO(cmd->output->h == h, end);
   EINA_SAFETY_ON_FALSE_GOTO(src_stride <= dst_stride, end);
   EINA_SAFETY_ON_NULL_GOTO(in, end);
   EINA_SAFETY_ON_NULL_GOTO(out, end);
   EINA_SAFETY_ON_FALSE_GOTO(in != out, end);

   oy = cmd->draw.oy;
   t = cmd->ctx->pad.final.t;
   b = cmd->ctx->pad.final.b;
   objh = h - t - b;
   center = t + objh / 2 + oy;

   /* Rows mirror each other around the line before row "center". Those of
    * the object, moved by the offset, are flipped: a row whose mirror is
    * outside of the buffer is left out, the others keep their place. */
   reach = objh / 2 + abs(oy);
   sum = (2 * center) - 1;
   first = MAX(0, MAX(center - reach, sum - (h - 1)));
   last = MIN(h - 1, MIN(center + reach - 1, sum));

   if (cmd->input->buffer == cmd->output->buffer)
     {
        /* flip a single buffer --> override its own contents */
        for (sy = first; sy <= last; sy++)
          memcpy(out + dst_stride * (sum - sy), in + src_stride * sy, src_stride);
     }
   else if (cspace == E_ALPHA)
     {
        /* blend onto a target (alpha -> alpha) */
        Draw_Func_Alpha func = efl_draw_alpha_func_get(cmd->draw.rop, EINA_FALSE);
        EINA_SAFETY_ON_NULL_GOTO(func, end);

        for (sy = first; sy <= last; sy++)
          func(out + dst_stride * (sum - sy), in + src_stride * sy, w);
     }
   else
     {
        /* blend onto a target (rgba -> rgba) */
        uint32_t color = ARGB_JOIN(cmd->draw.A, cmd->draw.R, cmd->draw.G, cmd->draw.B);
        RGBA_Comp_Func func;

        func = efl_draw_func_span_get(cmd->draw.rop, color, EINA_TRUE);
        EINA_SAFETY_ON_NULL_GOTO(func, end);

        for (sy = first; sy <= last; sy++)
          {
             uint32_t* src = (uint32_t *) (in + src_stride * sy);
             uint32_t* dst = (uint32_t *) (out + dst_stride * (sum - sy));

             func(dst, src, w, color, 255);
          }
     }

   ret = EINA_TRUE;

end:
   ector_buffer_unmap(cmd->input->buffer, in, src_len);
   ector_buffer_unmap(cmd->output->buffer, out, dst_len);
   return ret;
}

Software_Filter_Func
eng_filter_transform_func_get(Evas_Filter_Command *cmd)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd, NULL);

   switch (cmd->transform.flags)
     {
      case EVAS_FILTER_TRANSFORM_VFLIP:
        return _vflip_cpu;
      default:
        CRI("Unknown transform flag %d", (int) cmd->transform.flags);
        return NULL;
     }
}
