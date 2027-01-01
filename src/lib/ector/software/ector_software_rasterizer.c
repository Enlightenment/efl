#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>
#include <Ector.h>
#include <software/Ector_Software.h>

#include "ector_private.h"
#include "ector_software_private.h"

#include "draw.h"

static void
_blend_argb(int count, const SW_FT_Span *spans, void *user_data)
{
   Span_Data *sd = user_data;
   uint32_t color, *buffer, *target;
   const int pix_stride = sd->raster_buffer->stride / 4;

   // multiply the color with mul_col if any
   color = DRAW_MUL4_SYM(sd->color, sd->mul_col);
   RGBA_Comp_Func_Solid comp_func = efl_draw_func_solid_span_get(sd->op, color);

   // move to the offset location
   buffer = sd->raster_buffer->pixels.u32 + ((pix_stride * sd->offy) + sd->offx);

    while (count--)
      {
          target = buffer + ((pix_stride * spans->y) + spans->x);
          comp_func(target, spans->len, color, spans->coverage);
          ++spans;
      }
}

typedef void (*src_fetch) (unsigned int *buffer, Span_Data *data, int y, int x, int length);

// Fills @p dst with what the fill of the shape paints over one span, as drawn
// on nothing, for the mask and matte blenders to combine with the mask.
static void
_span_source_fill(Span_Data *sd, uint32_t *dst, int x, int y, int len, int coverage)
{
   src_fetch fetchfunc;

   // Drawn on nothing, every render op leaves the fill scaled by the coverage.
   if ((sd->type != SPAN_TYPE_LINEAR_GRADIENT) && (sd->type != SPAN_TYPE_RADIAL_GRADIENT))
     {
        uint32_t color = DRAW_MUL4_SYM(sd->color, sd->mul_col);

        if (coverage != 255) color = draw_mul_256(coverage, color);
        draw_memset32(dst, color, len);
        return;
     }

   fetchfunc = (sd->type == SPAN_TYPE_LINEAR_GRADIENT) ?
     &fetch_linear_gradient : &fetch_radial_gradient;
   fetchfunc(dst, sd, y, x, len);
   if (sd->mul_col != 0xffffffff)
     {
        for (int i = 0; i < len; i++)
          {
             dst[i] = DRAW_MUL4_SYM(dst[i], sd->mul_col);
          }
     }
   if (coverage != 255)
     {
        for (int i = 0; i < len; i++)
          {
             dst[i] = draw_mul_256(coverage, dst[i]);
          }
     }
}

static void
_comp_matte_alpha(int count, const SW_FT_Span *spans, void *user_data)
{
   Span_Data *sd = user_data;
   const int pix_stride = sd->raster_buffer->stride / 4;
   Ector_Software_Buffer_Base_Data *comp = sd->comp;
   if (!comp || !comp->pixels.u32) return;
   const int comp_stride = comp->stride / 4;

   // move to the offset location
   uint32_t *buffer =
         sd->raster_buffer->pixels.u32 + ((pix_stride * sd->offy) + sd->offx);
   uint32_t *mbuffer = comp->pixels.u32 + ((comp_stride * sd->offy) + sd->offx);

   //Temp buffer for intermediate processing
   int tsize = sd->raster_buffer->generic->w;
   uint32_t *tbuffer = alloca(sizeof(uint32_t) * tsize);

   while (count--)
     {
        uint32_t *target = buffer + ((pix_stride * spans->y) + spans->x);
        uint32_t *mtarget =
              mbuffer + ((comp_stride * spans->y) + spans->x);
        uint32_t *temp = tbuffer;
        _span_source_fill(sd, temp, spans->x, spans->y, spans->len, spans->coverage);

        //composite
        for (int i = 0; i < spans->len; i++)
          {
             *temp = draw_mul_256(((*mtarget)>>24), *temp);
             int alpha = 256 - ((*temp) >> 24);
             *target = *temp + draw_mul_256(alpha, *target);
             ++temp;
             ++mtarget;
             ++target;
          }
        ++spans;
     }
}

static void
_comp_matte_alpha_inv(int count, const SW_FT_Span *spans, void *user_data)
{
   Span_Data *sd = user_data;
   const int pix_stride = sd->raster_buffer->stride / 4;
   Ector_Software_Buffer_Base_Data *comp = sd->comp;
   if (!comp || !comp->pixels.u32) return;
   const int comp_stride = comp->stride / 4;

   // move to the offset location
   uint32_t *buffer =
         sd->raster_buffer->pixels.u32 + ((pix_stride * sd->offy) + sd->offx);
   uint32_t *mbuffer = comp->pixels.u32 + ((comp_stride * sd->offy) + sd->offx);

   //Temp buffer for intermediate processing
   int tsize = sd->raster_buffer->generic->w;
   uint32_t *tbuffer = alloca(sizeof(uint32_t) * tsize);

   while (count--)
     {
        uint32_t *target = buffer + ((pix_stride * spans->y) + spans->x);
        uint32_t *mtarget =
              mbuffer + ((comp_stride * spans->y) + spans->x);
        uint32_t *temp = tbuffer;
        _span_source_fill(sd, temp, spans->x, spans->y, spans->len, spans->coverage);

        //composite
        for (int i = 0; i < spans->len; i++)
          {
             if (*mtarget)
                *temp = draw_mul_256((255 - ((*mtarget)>>24)), *temp);
             int alpha = 256 - ((*temp) >> 24);
             *target = *temp + draw_mul_256(alpha, *target);
             ++temp;
             ++mtarget;
             ++target;
          }
        ++spans;
     }
}

static void
_comp_mask_add(int count, const SW_FT_Span *spans, void *user_data)
{
   Span_Data *sd = user_data;
   Ector_Software_Buffer_Base_Data *comp = sd->comp;
   if (!comp || !comp->pixels.u32) return;
   const int comp_stride = comp->stride / 4;

   uint32_t *mbuffer = comp->pixels.u32 + ((comp_stride * sd->offy) + sd->offx);

   int tsize = sd->raster_buffer->generic->w;
   uint32_t *ttarget = alloca(sizeof(uint32_t) * tsize);

   while (count--)
     {
        uint32_t *mtarget = mbuffer + ((comp_stride * spans->y) + spans->x);
        _span_source_fill(sd, ttarget, spans->x, spans->y, spans->len, spans->coverage);
        for (int i = 0; i < spans->len; i++)
          mtarget[i] = draw_mul_256(256 - (ttarget[i]>>24), mtarget[i]) + ttarget[i];
        ++spans;
     }
}

static void
_comp_mask_sub(int count, const SW_FT_Span *spans, void *user_data)
{
   Span_Data *sd = user_data;
   Ector_Software_Buffer_Base_Data *comp = sd->comp;
   if (!comp || !comp->pixels.u32) return;
   const int comp_stride = comp->stride / 4;

   uint32_t *mbuffer = comp->pixels.u32 + ((comp_stride * sd->offy) + sd->offx);

   int tsize = sd->raster_buffer->generic->w;
   uint32_t *ttarget = alloca(sizeof(uint32_t) * tsize);

   while (count--)
     {
        uint32_t *mtarget = mbuffer + ((comp_stride * spans->y) + spans->x);
        _span_source_fill(sd, ttarget, spans->x, spans->y, spans->len, spans->coverage);
        for (int i = 0; i < spans->len; i++)
          mtarget[i] = draw_mul_256(256 - (ttarget[i]>>24), mtarget[i]);
        ++spans;
     }
}

// Only records what is painted: ector_software_rasterizer_intersect_end() takes
// it to the mask, once the whole shape is known.
static void
_comp_mask_ins(int count, const SW_FT_Span *spans, void *user_data)
{
   Span_Data *sd = user_data;
   Ector_Software_Buffer_Base_Data *comp = sd->comp;
   if (!comp || !sd->coverage) return;
   const int w = comp->generic->w;
   const int h = comp->generic->h;

   uint32_t *ttarget = alloca(sizeof(uint32_t) * w);

   for (; count--; ++spans)
     {
        const int x = spans->x + sd->offx;
        const int y = spans->y + sd->offy;
        const int start = MAX(x, 0);
        const int len = MIN(x + spans->len, w) - start;
        uint8_t *coverage;

        if ((y < 0) || (y >= h) || (len <= 0)) continue;
        coverage = sd->coverage + ((size_t)w * y) + start;
        _span_source_fill(sd, ttarget, start - sd->offx, spans->y, len, spans->coverage);
        for (int i = 0; i < len; i++)
          {
             const int alpha = ttarget[i] >> 24;

             coverage[i] = alpha + ((coverage[i] * (256 - alpha)) >> 8);
          }
     }
}

static void
_comp_mask_diff(int count, const SW_FT_Span *spans, void *user_data)
{
   Span_Data *sd = user_data;
   Ector_Software_Buffer_Base_Data *comp = sd->comp;
   if (!comp || !comp->pixels.u32) return;
   const int comp_stride = comp->stride / 4;

   uint32_t *mbuffer = comp->pixels.u32 + ((comp_stride * sd->offy) + sd->offx);

   int tsize = sd->raster_buffer->generic->w;
   uint32_t *ttarget = alloca(sizeof(uint32_t) * tsize);

   while (count--)
     {
        uint32_t *mtarget = mbuffer + ((comp_stride * spans->y) + spans->x);
        _span_source_fill(sd, ttarget, spans->x, spans->y, spans->len, spans->coverage);
        for (int i = 0; i < spans->len; i++)
          {
             mtarget[i] = draw_mul_256(256 - (mtarget[i]>>24), ttarget[i]) +
                          draw_mul_256(256 - (ttarget[i]>>24), mtarget[i]);
          }
        ++spans;
     }
}

#define BLEND_GRADIENT_BUFFER_SIZE 2048

// Whether the gradient is the same on every row. Exact comparisons: the rows
// have to be equal to the bit.
static Eina_Bool
_linear_gradient_rows_equal(const Span_Data *sd)
{
   const Ector_Renderer_Software_Gradient_Data *gradient = sd->gradient;

   if (sd->type != SPAN_TYPE_LINEAR_GRADIENT) return EINA_FALSE;
   return ((gradient->linear.dx == 0.0) || (sd->inv.xy == 0.0)) &&
          ((gradient->linear.dy == 0.0) || (sd->inv.yy == 0.0));
}

// The columns the spans cover, when fetching them once for all the spans is less
// work than fetching each span.
static Eina_Bool
_gradient_shared_row_get(const Span_Data *sd, const SW_FT_Span *spans, int count,
                         int *row_x, int *row_len)
{
   int left = INT_MAX, right = INT_MIN, total = 0, i;

   if (!_linear_gradient_rows_equal(sd)) return EINA_FALSE;
   for (i = 0; i < count; i++)
     {
        left = MIN(left, spans[i].x);
        right = MAX(right, spans[i].x + spans[i].len);
        total += spans[i].len;
     }
   if ((right - left > BLEND_GRADIENT_BUFFER_SIZE) || (right - left > total))
     return EINA_FALSE;

   *row_x = left;
   *row_len = right - left;
   return EINA_TRUE;
}

static void
_blend_gradient(int count, const SW_FT_Span *spans, void *user_data)
{
   RGBA_Comp_Func comp_func;
   Span_Data *sd = (Span_Data *)(user_data);
   src_fetch fetchfunc = NULL;
   uint32_t buffer[BLEND_GRADIENT_BUFFER_SIZE], *target, *destbuffer;
   int length, l, x, row_x = 0, row_len = 0;
   Eina_Bool shared_row;
   const int pix_stride = sd->raster_buffer->stride / 4;

   // FIXME: Get the proper composition function using ,color, ECTOR_OP etc.
   if (sd->type == SPAN_TYPE_LINEAR_GRADIENT) fetchfunc = &fetch_linear_gradient;
   if (sd->type == SPAN_TYPE_RADIAL_GRADIENT) fetchfunc = &fetch_radial_gradient;

   if (!fetchfunc || !sd->raster_buffer->pixels.u32) return;

   comp_func = efl_draw_func_span_get(sd->op, sd->mul_col, sd->gradient->alpha);

   shared_row = (count > 0) &&
     _gradient_shared_row_get(sd, spans, count, &row_x, &row_len);
   if (shared_row) fetchfunc(buffer, sd, spans->y, row_x, row_len);

   // move to the offset location
   destbuffer = sd->raster_buffer->pixels.u32 + ((pix_stride * sd->offy) + sd->offx);

   while (count--)
     {
        target = destbuffer + ((pix_stride * spans->y) + spans->x);
        if (shared_row)
          {
             comp_func(target, buffer + (spans->x - row_x), spans->len,
                       sd->mul_col, spans->coverage);
             ++spans;
             continue;
          }
        length = spans->len;
        x = spans->x;
        while (length)
          {
             l = MIN(length, BLEND_GRADIENT_BUFFER_SIZE);
             fetchfunc(buffer, sd, spans->y, x, l);
             comp_func(target, buffer, l, sd->mul_col, spans->coverage);
             target += l;
             x += l;
             length -= l;
          }
        ++spans;
     }
}
/*!
    \internal
    spans must be sorted on y
*/
static const
SW_FT_Span *_intersect_spans_rect(const Eina_Rectangle *clip,
                                  const SW_FT_Span *spans,
                                  const SW_FT_Span *end,
                                  SW_FT_Span **out_spans,
                                  int available)
{
   SW_FT_Span *out = *out_spans;
   short minx, miny, maxx, maxy;
   minx = clip->x;
   miny = clip->y;
   maxx = minx + clip->w - 1;
   maxy = miny + clip->h - 1;

   while (available && spans < end )
     {
        if (spans->y > maxy)
          {
             spans = end;// update spans so that we can breakout
             break;
          }
        if (spans->y < miny
            || spans->x > maxx
            || spans->x + spans->len <= minx)
          {
             ++spans;
             continue;
          }
        if (spans->x < minx)
          {
             out->len = MIN(spans->len - (minx - spans->x), maxx - minx + 1);
             out->x = minx;
          }
        else
          {
             out->x = spans->x;
             out->len = MIN(spans->len, (maxx - spans->x + 1));
          }
        if (out->len != 0)
          {
             out->y = spans->y;
             out->coverage = spans->coverage;
             ++out;
          }
        ++spans;
        --available;
     }

   *out_spans = out;
   return spans;
}

static inline int
_div_255(int x) { return (x + (x>>8) + 0x80) >> 8; }

static const
SW_FT_Span *_intersect_spans_region(const Shape_Rle_Data *clip,
                                    int *currentClip,
                                    const SW_FT_Span *spans,
                                    const SW_FT_Span *end,
                                    SW_FT_Span **out_spans,
                                    int available)
{
   SW_FT_Span *out = *out_spans;
   int sx1, sx2, cx1, cx2, x, len;

   const SW_FT_Span *clipSpans = clip->spans + *currentClip;
   const SW_FT_Span *clipEnd = clip->spans + clip->size;

   while (available && spans < end )
     {
        if (clipSpans >= clipEnd)
          {
             spans = end;
             break;
          }
        if (clipSpans->y > spans->y)
          {
             ++spans;
             continue;
          }
        if (spans->y != clipSpans->y)
          {
             ++clipSpans;
             continue;
          }
        //assert(spans->y == clipSpans->y);
        sx1 = spans->x;
        sx2 = sx1 + spans->len;
        cx1 = clipSpans->x;
        cx2 = cx1 + clipSpans->len;

        if (cx1 < sx1 && cx2 < sx1)
          {
             ++clipSpans;
             continue;
          }
        else if (sx1 < cx1 && sx2 < cx1)
          {
             ++spans;
             continue;
          }
        x = MAX(sx1, cx1);
        len = MIN(sx2, cx2) - x;
        if (len)
          {
             out->x = MAX(sx1, cx1);
             out->len = MIN(sx2, cx2) - out->x;
             out->y = spans->y;
             out->coverage = _div_255(spans->coverage * clipSpans->coverage);
             ++out;
             --available;
          }
        if (sx2 < cx2)
          {
             ++spans;
          }
        else
          {
             ++clipSpans;
          }
     }

   *out_spans = out;
   *currentClip = clipSpans - clip->spans;
   return spans;
}

// Gives each pixel of a span to the blender once, however many of the clip
// rectangles cover it.
static void
_span_fill_clipRectUnion(int span_count, const SW_FT_Span *spans, Span_Data *fill_data)
{
   const Eina_Array *clips = fill_data->clip.clips;
   const unsigned int clip_count = eina_array_count(clips);
   SW_FT_Span *pieces = alloca(sizeof(SW_FT_Span) * clip_count);

   for (; span_count--; ++spans)
     {
        const int end = spans->x + spans->len;
        const int y = spans->y + fill_data->offy;
        int pos = spans->x;
        int count = 0;

        while (pos < end)
          {
             int start = end, stop = end;
             Eina_Bool grown;
             unsigned int i;

             // the leftmost covered run which is left, extended as long as
             // another rectangle carries it further
             do
               {
                  grown = EINA_FALSE;
                  for (i = 0; i < clip_count; i++)
                    {
                       const Eina_Rectangle *rect = eina_array_data_get(clips, i);
                       const int left = MAX(rect->x - fill_data->offx, pos);
                       const int right = MIN(rect->x + rect->w - fill_data->offx, end);

                       if ((y < rect->y) || (y >= (rect->y + rect->h)) || (left >= right))
                         continue;
                       if ((left < start) && (right < start))
                         {
                            start = left;
                            stop = right;
                            grown = EINA_TRUE;
                         }
                       else if ((left <= stop) && ((left < start) || (right > stop)))
                         {
                            start = MIN(start, left);
                            stop = MAX(stop, right);
                            grown = EINA_TRUE;
                         }
                    }
               }
             while (grown);
             if (start == end) break;

             pieces[count].x = start;
             pieces[count].y = spans->y;
             pieces[count].len = stop - start;
             pieces[count].coverage = spans->coverage;
             count++;
             pos = stop;
          }
        if (count) fill_data->unclipped_blend(count, pieces, fill_data);
     }
}

static void
_span_fill_clipRect(int span_count, const SW_FT_Span *spans, void *user_data)
{
   const int NSPANS = 256;
   int clip_count, i;
   Span_Data *fill_data = (Span_Data *) user_data;
   Clip_Data clip = fill_data->clip;
   SW_FT_Span *clipped;
   Eina_Rectangle *rect;
   Eina_Rectangle tmp_rect;
   SW_FT_Span *cspans;
   const SW_FT_Span *end = spans + span_count;

   clip_count = eina_array_count(clip.clips);

   // An intersect mask adds up what each call paints, rectangles that overlap
   // must not paint twice.
   if ((clip_count > 1) && fill_data->comp &&
       (fill_data->comp_method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT))
     {
        _span_fill_clipRectUnion(span_count, spans, fill_data);
        return;
     }

   cspans = alloca(sizeof(SW_FT_Span) * (NSPANS));
   for (i = 0; i < clip_count; i++)
     {
        const SW_FT_Span *cur = spans;

        rect = (Eina_Rectangle *)eina_array_data_get(clip.clips, i);

        // invert transform the offset
        tmp_rect.x = rect->x - fill_data->offx;
        tmp_rect.y = rect->y - fill_data->offy;
        tmp_rect.w = rect->w;
        tmp_rect.h = rect->h;

        while (cur < end)
          {
             clipped = cspans;
             cur = _intersect_spans_rect(&tmp_rect, cur, end, &clipped, NSPANS);
             if (clipped - cspans)
               fill_data->unclipped_blend(clipped - cspans, cspans, fill_data);
          }
     }
}

static void
_span_fill_clipPath(int span_count, const SW_FT_Span *spans, void *user_data)
{
   const int NSPANS = 256;
   int current_clip = 0;
   Span_Data *fill_data = (Span_Data *) user_data;
   Clip_Data clip = fill_data->clip;
   SW_FT_Span *clipped;
   SW_FT_Span *cspans = alloca(sizeof(SW_FT_Span) * (NSPANS));

   // FIXME: Take clip path offset into account.
   const SW_FT_Span *end = spans + span_count;
   while (spans < end)
     {
        clipped = cspans;
        spans = _intersect_spans_region(clip.path, &current_clip, spans, end, &clipped, NSPANS);
        if (clipped - cspans)
          fill_data->unclipped_blend(clipped - cspans, cspans, fill_data);
     }
}

static void
_adjust_span_fill_methods(Span_Data *spdata)
{
   //Blending Function
   if (spdata->comp)
     {
        switch (spdata->comp_method)
          {
           default:
           case EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA:
              if (spdata->type != SPAN_TYPE_NONE)
                spdata->unclipped_blend = &_comp_matte_alpha;
              else
                spdata->unclipped_blend = NULL;
              break;
           case EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE:
              if (spdata->type != SPAN_TYPE_NONE)
                spdata->unclipped_blend = &_comp_matte_alpha_inv;
              else
                spdata->unclipped_blend = NULL;
              break;
           case EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD:
              spdata->unclipped_blend = &_comp_mask_add;
              break;
           case EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT:
              spdata->unclipped_blend = &_comp_mask_sub;
              break;
           case EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT:
              spdata->unclipped_blend = &_comp_mask_ins;
              break;
           case EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE:
              spdata->unclipped_blend = &_comp_mask_diff;
              break;
          }
     }
   else
     {
        if (spdata->type == SPAN_TYPE_SOLID)
          spdata->unclipped_blend = &_blend_argb;
        else if (spdata->type == SPAN_TYPE_LINEAR_GRADIENT || spdata->type == SPAN_TYPE_RADIAL_GRADIENT)
          spdata->unclipped_blend = &_blend_gradient;
        else //SPAN_TYPE_NONE
          spdata->unclipped_blend = NULL;
     }

   // Clipping Function
   if (spdata->clip.enabled)
     {
        if (spdata->clip.type == 0)
          spdata->blend = &_span_fill_clipRect;
        else
          spdata->blend = &_span_fill_clipPath;
     }
   else
     spdata->blend = spdata->unclipped_blend;
}

void ector_software_thread_init(Ector_Software_Thread *thread)
{
   // initialize the rasterizer and stroker
   sw_ft_grays_raster.raster_new(&thread->raster);

   SW_FT_Stroker_New(&thread->stroker);
   SW_FT_Stroker_Set(thread->stroker, 1 << 6,
                     SW_FT_STROKER_LINECAP_BUTT, SW_FT_STROKER_LINEJOIN_MITER_FIXED, 0x4<<16);
}

void ector_software_rasterizer_init(Software_Rasterizer *rasterizer)
{
   //initialize the span data.
   rasterizer->fill_data.clip.enabled = EINA_FALSE;
   rasterizer->fill_data.unclipped_blend = 0;
   rasterizer->fill_data.blend = 0;
   efl_draw_init();
   ector_software_gradient_init();
}

void ector_software_thread_shutdown(Ector_Software_Thread *thread)
{
   sw_ft_grays_raster.raster_done(thread->raster);
   SW_FT_Stroker_Done(thread->stroker);
}

void ector_software_rasterizer_stroke_set(Ector_Software_Thread *thread,
                                          Software_Rasterizer *rasterizer EINA_UNUSED, double width,
                                          Efl_Gfx_Cap cap_style, Efl_Gfx_Join join_style,
                                          Eina_Matrix3 *m, double miterlimit)
{
   SW_FT_Stroker_LineCap cap;
   SW_FT_Stroker_LineJoin join;
   int stroke_width;
   double scale_factor = 1.0;

   // convert to freetype co-ordinate
   SW_FT_Fixed miter_limit = miterlimit * (1<<16);

   if (m)
     {
        // get the minimum scale factor from matrix
        scale_factor =  m->xx < m->yy ? m->xx : m->yy;
     }
   width = width * scale_factor;
   width = width/2.0; // as free type uses it as the radius of the
                      // pen not the diameter.
   // convert to freetype co-ordinate
   stroke_width = (int)(width * 64);

   switch (cap_style)
     {
        case EFL_GFX_CAP_SQUARE:
          cap = SW_FT_STROKER_LINECAP_SQUARE;
          break;
        case EFL_GFX_CAP_ROUND:
          cap = SW_FT_STROKER_LINECAP_ROUND;
          break;
        default:
          cap = SW_FT_STROKER_LINECAP_BUTT;
          break;
     }

   switch (join_style)
     {
        case EFL_GFX_JOIN_BEVEL:
          join = SW_FT_STROKER_LINEJOIN_BEVEL;
          break;
        case EFL_GFX_JOIN_ROUND:
          join = SW_FT_STROKER_LINEJOIN_ROUND;
          break;
        default:
          join = SW_FT_STROKER_LINEJOIN_MITER_FIXED;
          break;
     }
   SW_FT_Stroker_Set(thread->stroker, stroke_width, cap, join, miter_limit);
}

static void
_rle_generation_cb( int count, const SW_FT_Span*  spans,void *user)
{
   Shape_Rle_Data *rle = (Shape_Rle_Data *) user;
   int newsize = rle->size + count;

   // allocate enough memory for new spans
   // alloc is required to prevent free and reallocation
   // when the rle needs to be regenerated because of attribute change.
   if (rle->alloc < newsize)
     {
        rle->spans = (SW_FT_Span *) realloc(rle->spans, newsize * sizeof(SW_FT_Span));
        rle->alloc = newsize;
     }

   // copy the new spans to the allocated memory
   SW_FT_Span *lastspan = (rle->spans + rle->size);
   memcpy(lastspan,spans, count * sizeof(SW_FT_Span));

   // update the size
   rle->size = newsize;
}

Shape_Rle_Data *
ector_software_rasterizer_generate_rle_data(Ector_Software_Thread *thread,
                                            Software_Rasterizer *rasterizer EINA_UNUSED,
                                            SW_FT_Outline *outline)
{
   int i, rle_size;
   int l = 0, t = 0, r = 0, b = 0;
   Shape_Rle_Data *rle_data = (Shape_Rle_Data *) calloc(1, sizeof(Shape_Rle_Data));
   SW_FT_Raster_Params params;
   SW_FT_Span* span;

   params.flags = SW_FT_RASTER_FLAG_DIRECT | SW_FT_RASTER_FLAG_AA ;
   params.gray_spans = &_rle_generation_cb;
   params.user = rle_data;
   params.source = outline;

   sw_ft_grays_raster.raster_render(thread->raster, &params);

   // update RLE bounding box.
   span = rle_data->spans;
   rle_size = rle_data->size;
   if (rle_size)
     {
        t = span[0].y;
        b = span[rle_size-1].y;
        for (i = 0; i < rle_size; i++)
          {
             if (span[i].x < l) l = span[i].x;
             if (span[i].x + span[i].len > r) r = span[i].x + span[i].len;
          }
        rle_data->bbox.x = l;
        rle_data->bbox.y = t;
        rle_data->bbox.w = r - l;
        rle_data->bbox.h = b - t + 1;
     }
   return rle_data;
}

Shape_Rle_Data *
ector_software_rasterizer_generate_stroke_rle_data(Ector_Software_Thread *thread,
                                                   Software_Rasterizer *rasterizer,
                                                   SW_FT_Outline *outline,
                                                   Eina_Bool closePath)
{
   uint32_t points,contors;
   Shape_Rle_Data *rle_data;
   SW_FT_Outline strokeOutline = { 0, 0, NULL, NULL, NULL, 0 };

   SW_FT_Stroker_ParseOutline(thread->stroker, outline, !closePath);
   SW_FT_Stroker_GetCounts(thread->stroker,&points, &contors);

   strokeOutline.points = (SW_FT_Vector *) calloc(points, sizeof(SW_FT_Vector));
   strokeOutline.tags = (char *) calloc(points, sizeof(char));
   strokeOutline.contours = (short *) calloc(contors, sizeof(short));

   SW_FT_Stroker_Export(thread->stroker, &strokeOutline);

   rle_data = ector_software_rasterizer_generate_rle_data(thread, rasterizer, &strokeOutline);

   // cleanup the outline data.
   free(strokeOutline.points);
   free(strokeOutline.tags);
   free(strokeOutline.contours);

   return rle_data;
}

void
ector_software_rasterizer_destroy_rle_data(Shape_Rle_Data *rle)
{
   if (rle)
     {
        if (rle->spans)
          free(rle->spans);
        free(rle);
     }
}

static
void _setup_span_fill_matrix(Software_Rasterizer *rasterizer)
{
   if (rasterizer->transform)
     eina_matrix3_inverse(rasterizer->transform, &rasterizer->fill_data.inv);
   else
     eina_matrix3_identity(&rasterizer->fill_data.inv);
}

void
ector_software_rasterizer_transform_set(Software_Rasterizer *rasterizer, Eina_Matrix3 *t)
{
   rasterizer->transform = t;
}

void
ector_software_rasterizer_clip_rect_set(Software_Rasterizer *rasterizer, Eina_Array *clips)
{
   if (clips)
     {
        rasterizer->fill_data.clip.clips = clips;
        rasterizer->fill_data.clip.type = 0;
        rasterizer->fill_data.clip.enabled = EINA_TRUE;
     }
   else
     {
        rasterizer->fill_data.clip.clips = NULL;
        rasterizer->fill_data.clip.type = 0;
        rasterizer->fill_data.clip.enabled = EINA_FALSE;
     }
}

void
ector_software_rasterizer_clip_shape_set(Software_Rasterizer *rasterizer, Shape_Rle_Data *clip)
{
   if (clip)
     {
        rasterizer->fill_data.clip.path = clip;
        rasterizer->fill_data.clip.type = 1;
        rasterizer->fill_data.clip.enabled = EINA_TRUE;
     }
   else
     {
        rasterizer->fill_data.clip.path = NULL;
        rasterizer->fill_data.clip.type = 0;
        rasterizer->fill_data.clip.enabled = EINA_FALSE;
     }
}

void
ector_software_rasterizer_color_set(Software_Rasterizer *rasterizer, int r, int g, int b, int a)
{
   rasterizer->fill_data.color = DRAW_ARGB_JOIN(a, r, g, b);
   rasterizer->fill_data.type = SPAN_TYPE_SOLID;
}

void ector_software_rasterizer_linear_gradient_set(Software_Rasterizer *rasterizer,
                                                   Ector_Renderer_Software_Gradient_Data *linear)
{
   rasterizer->fill_data.gradient = linear;
   rasterizer->fill_data.type = SPAN_TYPE_LINEAR_GRADIENT;
}

void
ector_software_rasterizer_radial_gradient_set(Software_Rasterizer *rasterizer,
                                              Ector_Renderer_Software_Gradient_Data *radial)
{
   rasterizer->fill_data.gradient = radial;
   rasterizer->fill_data.type = SPAN_TYPE_RADIAL_GRADIENT;
}

void
ector_software_rasterizer_intersect_begin(Software_Rasterizer *rasterizer, Ector_Buffer *comp)
{
   Ector_Software_Buffer_Base_Data *bd =
         efl_data_scope_get(comp, ECTOR_SOFTWARE_BUFFER_BASE_MIXIN);

   if (!bd || !bd->pixels.u32) return;
   rasterizer->fill_data.coverage = calloc(bd->generic->w, bd->generic->h);
   if (!rasterizer->fill_data.coverage) ERR("OOM: Failed calloc()");
}

void
ector_software_rasterizer_intersect_end(Software_Rasterizer *rasterizer, Ector_Buffer *comp)
{
   const uint8_t *coverage = rasterizer->fill_data.coverage;
   Ector_Software_Buffer_Base_Data *bd;

   if (!coverage) return;
   bd = efl_data_scope_get(comp, ECTOR_SOFTWARE_BUFFER_BASE_MIXIN);
   for (unsigned int y = 0; y < bd->generic->h; y++)
     {
        uint32_t *mtarget = bd->pixels.u32 + ((size_t)(bd->stride / 4) * y);

        for (unsigned int x = 0; x < bd->generic->w; x++)
          {
             mtarget[x] = draw_mul_256(*coverage++ + 1, mtarget[x]);
          }
     }
   free(rasterizer->fill_data.coverage);
   rasterizer->fill_data.coverage = NULL;
}

void
ector_software_rasterizer_draw_rle_data(Software_Rasterizer *rasterizer,
                                        int x, int y, uint32_t mul_col,
                                        Efl_Gfx_Render_Op op, Shape_Rle_Data* rle,
                                        Ector_Buffer *comp,
                                        Efl_Gfx_Vg_Composite_Method comp_method)
{
   if (!rle) return;
   if ((!rasterizer->fill_data.span_collector_alloc) &&
       (!rasterizer->fill_data.raster_buffer->pixels.u32))
     return;

   rasterizer->fill_data.offx = x;
   rasterizer->fill_data.offy = y;
   rasterizer->fill_data.mul_col = mul_col;
   rasterizer->fill_data.op = op;
   rasterizer->fill_data.comp =
         comp ? efl_data_scope_get(comp, ECTOR_SOFTWARE_BUFFER_BASE_MIXIN) : NULL;
   rasterizer->fill_data.comp_method = comp_method;

   _setup_span_fill_matrix(rasterizer);
   _adjust_span_fill_methods(&rasterizer->fill_data);

   // Per-shape collector allocation.  When span_collector_alloc is set,
   // allocate (or reuse) a fresh Span_Collector for this shape and select
   // the appropriate collector callback.  No CPU pixel blending occurs -
   // spans are packed into the collector's GPU-uploadable buffer; the
   // fragment shader renders them into the FBO in eng_ector_end().
   //
   // Each shape gets its own collector so:
   //   - sc->color is not overwritten by subsequent shapes;
   //   - gap encoding is per-shape, preventing cross-shape corruption;
   //   - gradient data (sc->gradient_data, offx, offy) is isolated.
   if (rasterizer->fill_data.span_collector_alloc)
     {
        Span_Data *sd = &rasterizer->fill_data;
        SW_FT_SpanFunc cb;
        int ch;

        // raster_buffer is set by the surface constructor and
        // eng_ector_begin() sizes it before installing the alloc callback,
        // so generic is always valid here.  Bail out rather than guess a
        // height: a wrong one silently clips every span below it.
        if (!sd->raster_buffer->generic) return;
        ch = (int)sd->raster_buffer->generic->h;

        // Allocate or reuse a collector for this shape via the engine
        // callback (keeps span_collector_* calls out of this module).
        sd->span_collector = sd->span_collector_alloc(sd->span_collector_alloc_data,
                                                      ch, sd->type,
                                                      sd->span_is_stroke);

        if (!sd->span_collector) return;

        // Select the collector callback based on fill type.
        if ((sd->type == SPAN_TYPE_LINEAR_GRADIENT) || (sd->type == SPAN_TYPE_RADIAL_GRADIENT))
          cb = sd->collector_gradient;
        else if (sd->comp)
          cb = sd->collector_composite;
        else
          cb = sd->collector_solid;

        if (cb)
          {
             sd->unclipped_blend = cb;
             if (sd->clip.enabled)
               {
                  if (sd->clip.type == 0)
                    sd->blend = &_span_fill_clipRect;
                  else
                    sd->blend = &_span_fill_clipPath;
               }
             else
               sd->blend = cb;
          }
     }

   if (rasterizer->fill_data.blend)
     rasterizer->fill_data.blend(rle->size, rle->spans, &rasterizer->fill_data);
}
