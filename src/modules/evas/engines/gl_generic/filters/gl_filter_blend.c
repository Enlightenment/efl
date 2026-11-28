#include "gl_engine_filter.h"

/* The pieces of the source along one axis, as the software engine tiles it:
 * a stretched axis has one, a repeated one as many as needed, else there is
 * one at the offset. Those two are cut to the destination. */
typedef struct _Blend_Axis Blend_Axis;
struct _Blend_Axis
{
   int pos;
   Eina_Bool repeat, stretch;
};

static void
_axis_init(Blend_Axis *axis, int offset, int slen, Eina_Bool repeat, Eina_Bool stretch)
{
   axis->repeat = repeat;
   axis->stretch = stretch;
   axis->pos = offset;
   if (repeat)
     {
        offset %= slen;
        axis->pos = (offset > 0) ? offset - slen : offset;
     }
}

static Eina_Bool
_axis_next(Blend_Axis *axis, int s, int slen, int d, int dlen,
           int *src, int *src_len, int *dst, int *dst_len)
{
   while (axis->pos < dlen)
     {
        const int pos = axis->pos;
        const int cut = MAX(0, -pos);
        const int len = MIN(slen - cut, dlen - MAX(0, pos));

        if (axis->stretch)
          {
             *src = s; *src_len = slen; *dst = d; *dst_len = dlen;
             axis->pos = dlen;
             return EINA_TRUE;
          }
        axis->pos = axis->repeat ? pos + slen : dlen;
        if (len > 0)
          {
             *src = cut; *src_len = len; *dst = MAX(0, pos); *dst_len = len;
             return EINA_TRUE;
          }
     }

   return EINA_FALSE;
}

static Eina_Bool
_mapped_blend(Evas_Engine_GL_Context *gc,
              Evas_GL_Image *image,
              Evas_Filter_Fill_Mode fillmode,
              int sx, int sy, int sw, int sh,
              int dx, int dy, int dw, int dh,
              Eina_Bool alphaonly)
{
   Blend_Axis rows, cols;
   int src_x, src_y, src_w, src_h, dst_x, dst_y, dst_w, dst_h;

   if (fillmode == EVAS_FILTER_FILL_MODE_NONE)
     {
        DBG("blend: %d,%d,%d,%d --> %d,%d,%d,%d", sx, sy, sw, sh, dx, dy, sw, sh);
        evas_gl_common_filter_blend_push(gc, image->tex, sx, sy, sw, sh, dx, dy, sw, sh, alphaonly);
        return EINA_TRUE;
     }

   if ((sw <= 0) || (sh <= 0)) return EINA_TRUE;

   _axis_init(&rows, dy, sh, !!(fillmode & EVAS_FILTER_FILL_MODE_REPEAT_Y),
              !!(fillmode & EVAS_FILTER_FILL_MODE_STRETCH_Y));
   while (_axis_next(&rows, sy, sh, dy, dh, &src_y, &src_h, &dst_y, &dst_h))
     {
        _axis_init(&cols, dx, sw, !!(fillmode & EVAS_FILTER_FILL_MODE_REPEAT_X),
                   !!(fillmode & EVAS_FILTER_FILL_MODE_STRETCH_X));
        while (_axis_next(&cols, sx, sw, dx, dw, &src_x, &src_w, &dst_x, &dst_w))
          {
             DBG("blend: %d,%d,%dx%d --> %d,%d,%dx%d",
                 src_x, src_y, src_w, src_h, dst_x, dst_y, dst_w, dst_h);
             evas_gl_common_filter_blend_push(gc, image->tex, src_x, src_y, src_w, src_h,
                                              dst_x, dst_y, dst_w, dst_h, alphaonly);
          }
     }

   return EINA_TRUE;
}

static Eina_Bool
_gl_filter_blend(Render_Engine_GL_Generic *re, Evas_Filter_Command *cmd)
{
   Evas_Engine_GL_Context *gc;
   Evas_GL_Image *image, *surface;
   RGBA_Draw_Context *dc_save;
   int src_w, src_h, dst_w, dst_h, src_x, src_y, dst_x, dst_y;
   Eina_Bool alphaonly = cmd->draw.alphaonly;
   Eina_Bool luma = EINA_FALSE;

   DEBUG_TIME_BEGIN();

   gc = gl_generic_context_find(re, 1);

   image = evas_ector_buffer_drawable_image_get(cmd->input->buffer);
   EINA_SAFETY_ON_NULL_RETURN_VAL(image, EINA_FALSE);
   EINA_SAFETY_ON_NULL_RETURN_VAL(image->tex, EINA_FALSE);

   surface = evas_ector_buffer_render_image_get(cmd->output->buffer);
   EINA_SAFETY_ON_NULL_RETURN_VAL(surface, EINA_FALSE);

   evas_gl_common_context_target_surface_set(gc, surface);

   dc_save = gc->dc;
   gc->dc = evas_common_draw_context_new();
   _gl_filter_multiplier_set(gc->dc, cmd);
   gc->dc->render_op = _gfx_to_evas_render_op(cmd->draw.rop);

   if (cmd->output->alpha_only)
     {
        if (cmd->input->alpha_only) alphaonly = EINA_TRUE;
        luma = !alphaonly;
        /* software overwrites the destination with the converted pixels */
        if (!cmd->input->alpha_only)
          gc->dc->render_op = EVAS_RENDER_COPY;
     }

   // FIXME: Maybe need to clear buffer in case of COPY mode with an offset?

   if ((cmd->draw.fillmode == EVAS_FILTER_FILL_MODE_STRETCH_XY) &&
       ((image->w != surface->w) || (image->h != surface->h)))
     {
        double scale_w, scale_h;
        int pad_x, pad_y;

        pad_x = cmd->draw.scale.pad_x;
        pad_y = cmd->draw.scale.pad_y;
        scale_w = MAX(cmd->draw.scale.factor_x, 1);
        scale_h = MAX(cmd->draw.scale.factor_y, 1);

        if (cmd->draw.scale.down)
          {
             src_x = -pad_x;
             src_y = -pad_y;
             src_w = (ceil(image->w / scale_w) + 1) * scale_w;
             src_h = (ceil(image->h / scale_h) + 1) * scale_h;
             dst_x = 0;
             dst_y = 0;
             dst_w = src_w / scale_w;
             dst_h = src_h / scale_h;
          }
        else
          {
             src_x = 0;
             src_y = 0;
             src_w = image->w;
             src_h = image->h;
             dst_x = cmd->draw.ox - pad_x;
             dst_y = cmd->draw.oy - pad_y;
             dst_w = (ceil(surface->w / scale_w) + 1) * scale_w;
             dst_h = (ceil(surface->h / scale_h) + 1) * scale_h;
          }
     }
   else
     {
        src_x = 0;
        src_y = 0;
        src_w = image->w;
        src_h = image->h;
        dst_x = cmd->draw.ox;
        dst_y = cmd->draw.oy;
        dst_w = surface->w;
        dst_h = surface->h;
     }

   DBG("blend %d @%p -> %d @%p", cmd->input->id, cmd->input->buffer,
       cmd->output->id, cmd->output->buffer);
   gc->filter_luma = luma;
   _mapped_blend(gc, image, cmd->draw.fillmode,
                 src_x, src_y, src_w, src_h,
                 dst_x, dst_y, dst_w, dst_h,
                 alphaonly);
   gc->filter_luma = EINA_FALSE;

   evas_common_draw_context_free(gc->dc);
   gc->dc = dc_save;

   evas_ector_buffer_engine_image_release(cmd->input->buffer, image);
   evas_ector_buffer_engine_image_release(cmd->output->buffer, surface);

   DEBUG_TIME_END();

   return EINA_TRUE;
}

GL_Filter_Apply_Func
gl_filter_blend_func_get(Render_Engine_GL_Generic *re EINA_UNUSED, Evas_Filter_Command *cmd)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->output, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->input, NULL);

   return _gl_filter_blend;
}
