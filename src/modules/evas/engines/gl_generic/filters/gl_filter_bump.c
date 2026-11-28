#include "gl_engine_filter.h"

static Eina_Bool
_gl_filter_bump(Render_Engine_GL_Generic *re, Evas_Filter_Command *cmd)
{
   Evas_GL_Image *image, *map, *surface;
   Evas_Engine_GL_Context *gc;
   RGBA_Draw_Context *dc_save;
   Evas_Filter_Bump_Light light;
   Evas_GL_Bump bump;
   int w, h, mw, mh;

   DEBUG_TIME_BEGIN();

   w = cmd->input->w;
   h = cmd->input->h;
   mw = cmd->mask->w;
   mh = cmd->mask->h;

   gc = gl_generic_context_find(re, 1);

   image = evas_ector_buffer_drawable_image_get(cmd->input->buffer);
   EINA_SAFETY_ON_NULL_RETURN_VAL(image, EINA_FALSE);
   map = evas_ector_buffer_drawable_image_get(cmd->mask->buffer);
   EINA_SAFETY_ON_NULL_RETURN_VAL(map, EINA_FALSE);
   surface = evas_ector_buffer_render_image_get(cmd->output->buffer);
   EINA_SAFETY_ON_NULL_RETURN_VAL(surface, EINA_FALSE);

   evas_gl_common_context_target_surface_set(gc, surface);

   dc_save = gc->dc;
   gc->dc = evas_common_draw_context_new();
   gc->dc->render_op = EVAS_RENDER_BLEND;

   evas_filter_bump_light_get(cmd, &light);
   memcpy(bump.light, light.light, sizeof(bump.light));
   memcpy(bump.half, light.half, sizeof(bump.half));
   memcpy(bump.color, light.color, sizeof(bump.color));
   memcpy(bump.black, light.black, sizeof(bump.black));
   memcpy(bump.white, light.white, sizeof(bump.white));
   bump.depth = light.depth;
   bump.diffuse_scale = light.diffuse_scale;
   bump.specular = light.specular;
   bump.specular_flat = light.specular_flat;
   bump.rgba_source = !cmd->input->alpha_only;
   /* a map of another size is stretched or tiled, per axis */
   bump.tiled[0] = (mw != w) &&
     !(cmd->draw.fillmode & EVAS_FILTER_FILL_MODE_STRETCH_X);
   bump.tiled[1] = (mh != h) &&
     !(cmd->draw.fillmode & EVAS_FILTER_FILL_MODE_STRETCH_Y);
   bump.scale[0] = bump.tiled[0] ? 1.0 : (double) mw / w;
   bump.scale[1] = bump.tiled[1] ? 1.0 : (double) mh / h;

   /* an alpha destination keeps the luminance of the result */
   gc->filter_luma = cmd->output->alpha_only;
   evas_gl_common_filter_bump_push(gc, image->tex, map->tex, w, h, mw, mh, &bump);
   gc->filter_luma = EINA_FALSE;

   evas_common_draw_context_free(gc->dc);
   gc->dc = dc_save;

   evas_ector_buffer_engine_image_release(cmd->input->buffer, image);
   evas_ector_buffer_engine_image_release(cmd->mask->buffer, map);
   evas_ector_buffer_engine_image_release(cmd->output->buffer, surface);

   DEBUG_TIME_END();

   return EINA_TRUE;
}

GL_Filter_Apply_Func
gl_filter_bump_func_get(Render_Engine_GL_Generic *re EINA_UNUSED, Evas_Filter_Command *cmd)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->input, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->mask, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->output, NULL);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(cmd->input != cmd->output, NULL);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(cmd->output->w == cmd->input->w, NULL);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(cmd->output->h == cmd->input->h, NULL);

   return _gl_filter_bump;
}
