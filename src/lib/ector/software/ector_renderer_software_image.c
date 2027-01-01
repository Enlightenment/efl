#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <math.h>
#include <float.h>
#include <limits.h>

#include <Eina.h>
#include <Ector.h>
#include <software/Ector_Software.h>

#include "ector_private.h"
#include "ector_software_private.h"

#define MY_CLASS ECTOR_RENDERER_SOFTWARE_IMAGE_CLASS

typedef struct _Ector_Renderer_Software_Image_Data Ector_Renderer_Software_Image_Data;

struct _Ector_Renderer_Software_Image_Data
{
   Ector_Software_Surface_Data *surface;
   Ector_Renderer_Image_Data   *image;
   Ector_Renderer_Data         *base;
   Ector_Buffer                *comp;
   Efl_Gfx_Vg_Composite_Method comp_method;
   int                          opacity;
   Eina_Matrix3                 inv_m;
   struct {
      int x1, y1, x2, y2;
   } boundary;
};

static Eina_Bool
_ector_renderer_software_image_ector_renderer_prepare(Eo *obj,
                                                      Ector_Renderer_Software_Image_Data *pd)
{
   if (!pd->surface)
     pd->surface = efl_data_xref(pd->base->surface, ECTOR_SOFTWARE_SURFACE_CLASS, obj);

   if (!pd->image->buffer || !pd->surface->rasterizer->fill_data.raster_buffer)
     return EINA_FALSE;

   //Only use alpha color
   pd->opacity = pd->base->color.a;
   /*ector_software_rasterizer_color_set(pd->surface->rasterizer,
     pd->base->color.r,
     pd->base->color.g,
     pd->base->color.b,
     pd->base->color.a);*/

   // Without a transformation, the image is stretched over what is drawn, whose
   // size is only known by who draws.
   if (!pd->base->m) return EINA_TRUE;

   Eina_Matrix3 m;
   double m11, m12, m21, m22, m31, m32;
   int image_w, image_h;
   ector_buffer_size_get(pd->image->buffer, &image_w, &image_h);

   double px[4] = {0, image_w, 0, image_w};
   double py[4] = {0, 0, image_h, image_h};

   eina_matrix3_copy(&m, pd->base->m);
   eina_matrix3_values_get(&m, &m11, &m12, NULL,
                           &m21, &m22, NULL,
                           &m31, &m32, NULL);
   //Calc draw boundbox
   pd->boundary.x1 = INT_MAX;
   pd->boundary.y1 = INT_MAX;
   pd->boundary.x2 = INT_MIN;
   pd->boundary.y2 = INT_MIN;
   for (int i = 0; i < 4; i++)
     {
        pd->boundary.x1 = MIN(pd->boundary.x1, (int)(((px[i] * m11) + (py[i] * m21) + m31) + 0.5));
        pd->boundary.y1 = MIN(pd->boundary.y1, (int)(((px[i] * m12) + (py[i] * m22) + m32) + 0.5));

        pd->boundary.x2 = MAX(pd->boundary.x2, (int)(((px[i] * m11) + (py[i] * m21) + m31) + 0.5));
        pd->boundary.y2 = MAX(pd->boundary.y2, (int)(((px[i] * m12) + (py[i] * m22) + m32) + 0.5));
     }

   eina_matrix3_inverse(&m, &pd->inv_m);

   return EINA_TRUE;
}

// Draws the pixels of @p area, the image being at @p x, @p y.
static void
_image_area_draw(Ector_Renderer_Software_Image_Data *pd,
                 const Eina_Matrix3 *inv_m,
                 const Eina_Rectangle *area, int x, int y,
                 unsigned int mul_col)
{
   const int pix_stride = pd->surface->rasterizer->fill_data.raster_buffer->stride / 4;
   Ector_Software_Buffer_Base_Data *comp = pd->comp ? efl_data_scope_get(pd->comp, ECTOR_SOFTWARE_BUFFER_BASE_MIXIN) : NULL;
   Ector_Software_Buffer_Base_Data *bpd = efl_data_scope_get(pd->image->buffer, ECTOR_SOFTWARE_BUFFER_BASE_MIXIN);
   double im11, im12, im21, im22, im31, im32;
   uint32_t *dst_buf, *src_buf;
   int image_w, image_h;

   ector_buffer_size_get(pd->image->buffer, &image_w, &image_h);

   dst_buf = pd->surface->rasterizer->fill_data.raster_buffer->pixels.u32;
   src_buf = bpd->pixels.u32;

   eina_matrix3_values_get(inv_m, &im11, &im12, NULL,
                                       &im21, &im22, NULL,
                                       &im31, &im32, NULL);

   for (int local_y = area->y; local_y < area->y + area->h; local_y++)
     {
        for (int local_x = area->x; local_x < area->x + area->w; local_x++)
          {
             uint32_t *dst = dst_buf + (local_x + (local_y * pix_stride));
             int rx, ry;
             rx = (int)(((double)(local_x - x) * im11) + ((double)(local_y - y) * im21) + im31 + 0.5);
             ry = (int)(((double)(local_x - x) * im12) + ((double)(local_y - y) * im22) + im32 + 0.5);
             if (rx < 0 || rx >= image_w || ry < 0 || ry >= image_h)
               continue;
             uint32_t *src = src_buf + (rx + (ry * image_w));  //FIXME: use to stride
             uint32_t temp = 0x0;
             if (comp)
               {
                  uint32_t *m = comp->pixels.u32 + (local_x + (local_y * comp->generic->w));
                  //FIXME : This comping can work only matte case.
                  //        We need consider to inverse matte case.
                  temp = draw_mul_256((((*m)>>24) * pd->opacity)>>8, *src);
               }
             else
               {
                  temp = draw_mul_256(pd->opacity + 1, *src);
               }
             if (mul_col != 0xffffffff) temp = DRAW_MUL4_SYM(temp, mul_col);
             int inv_alpha = 256 - ((temp) >> 24);
             *dst = temp + draw_mul_256(inv_alpha, *dst);
          }
     }
}

//FIXME: We need to implement that apply op.
static Eina_Bool
_ector_renderer_software_image_ector_renderer_draw(Eo *obj EINA_UNUSED,
                                                   Ector_Renderer_Software_Image_Data *pd,
                                                   Efl_Gfx_Render_Op op EINA_UNUSED, Eina_Array *clips,
                                                   unsigned int mul_col)
{
   Eina_Rectangle whole, area, *clip, bounds;
   Eina_Array_Iterator it;
   Eina_Matrix3 inv_m;
   unsigned int i;
   int x = 0, y = 0;

   if (!pd->image->buffer || !pd->surface->rasterizer->fill_data.raster_buffer->pixels.u32)
     return EINA_FALSE;

   if (pd->opacity == 0)
     return EINA_TRUE;

   EINA_RECTANGLE_SET(&bounds, 0, 0,
                      pd->surface->rasterizer->fill_data.raster_buffer->generic->w,
                      pd->surface->rasterizer->fill_data.raster_buffer->generic->h);
   if (pd->base->m)
     {
        x = (int)pd->base->origin.x - pd->surface->x;
        y = (int)pd->base->origin.y - pd->surface->y;
        eina_matrix3_copy(&inv_m, &pd->inv_m);
        EINA_RECTANGLE_SET(&whole, pd->boundary.x1 + x, pd->boundary.y1 + y,
                           pd->boundary.x2 - pd->boundary.x1,
                           pd->boundary.y2 - pd->boundary.y1);
     }
   else
     {
        int image_w, image_h;

        if (eina_rectangle_is_empty(&bounds)) return EINA_TRUE;
        ector_buffer_size_get(pd->image->buffer, &image_w, &image_h);
        eina_matrix3_identity(&inv_m);
        eina_matrix3_scale(&inv_m, (double)image_w / bounds.w, (double)image_h / bounds.h);
        whole = bounds;
     }
   if (!eina_rectangle_intersection(&whole, &bounds)) return EINA_TRUE;

   if (!clips)
     _image_area_draw(pd, &inv_m, &whole, x, y, mul_col);
   else
     {
        EINA_ARRAY_ITER_NEXT(clips, i, clip, it)
          {
             area = *clip;
             if (eina_rectangle_intersection(&area, &whole))
               _image_area_draw(pd, &inv_m, &area, x, y, mul_col);
          }
     }

   return EINA_TRUE;
}

static Eo *
_ector_renderer_software_image_efl_object_constructor(Eo *obj, Ector_Renderer_Software_Image_Data *pd)
{
   obj = efl_constructor(efl_super(obj, MY_CLASS));
   if (!obj) return NULL;

   pd->image = efl_data_xref(obj, ECTOR_RENDERER_IMAGE_MIXIN, obj);
   pd->base = efl_data_xref(obj, ECTOR_RENDERER_CLASS, obj);

   return obj;
}

static void
_ector_renderer_software_image_efl_object_destructor(Eo *obj, Ector_Renderer_Software_Image_Data *pd)
{
   efl_replace(&pd->comp, NULL);
   efl_data_xunref(pd->base->surface, pd->surface, obj);
   efl_data_xunref(obj, pd->base, obj);
   efl_data_xunref(obj, pd->image, obj);

   efl_destructor(efl_super(obj, MY_CLASS));
}

unsigned int
_ector_renderer_software_image_ector_renderer_crc_get(const Eo *obj,
                                                      Ector_Renderer_Software_Image_Data *pd)
{
   unsigned int crc;

   crc = ector_renderer_crc_get(efl_super(obj, MY_CLASS));

   crc = eina_crc((void*) pd->image, sizeof (Ector_Renderer_Image_Data), crc, EINA_FALSE);
   return crc;
}

static void
_ector_renderer_software_image_ector_renderer_comp_method_set(Eo *obj EINA_UNUSED,
                                                              Ector_Renderer_Software_Image_Data *pd,
                                                              Ector_Buffer *comp,
                                                              Efl_Gfx_Vg_Composite_Method method)
{
   efl_replace(&pd->comp, comp);
   pd->comp_method = method;
}

#include "ector_renderer_software_image.eo.c"
