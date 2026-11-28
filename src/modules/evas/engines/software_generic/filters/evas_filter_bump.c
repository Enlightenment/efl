/* Lighting of a bump map by the software engine, see the documentation of the
 * bump command for the formula. */

#include "evas_engine_filter.h"
#include <math.h>

#define SPECULAR_STEPS 1024

static Eina_Bool _bump_map_cpu(Evas_Filter_Command *cmd);

Software_Filter_Func
eng_filter_bump_func_get(Evas_Filter_Command *cmd)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->input, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->mask, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->output, NULL);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(cmd->input != cmd->output, NULL);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(cmd->output->w == cmd->input->w, NULL);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(cmd->output->h == cmd->input->h, NULL);
   EINA_SAFETY_ON_FALSE_RETURN_VAL((cmd->mask->w > 0) && (cmd->mask->h > 0), NULL);

   return _bump_map_cpu;
}

/* positions read around "pos": the edge is repeated, a map smaller than the
 * surface is tiled */
static inline void
_neighbors(int pos, int size, Eina_Bool tiled, int *before, int *at, int *after)
{
   if (tiled)
     {
        *at = pos % size;
        *before = (*at + size - 1) % size;
        *after = (*at + 1) % size;
     }
   else
     {
        *at = pos;
        *before = (pos > 0) ? pos - 1 : 0;
        *after = (pos < (size - 1)) ? pos + 1 : pos;
     }
}

static inline uint8_t
_byte(float v)
{
   return (uint8_t) ((v * 255.f) + 0.5f);
}

static Eina_Bool
_bump_map_cpu(Evas_Filter_Command *cmd)
{
   unsigned int src_len = 0, src_stride, map_len = 0, map_stride, dst_len = 0, dst_stride;
   uint8_t *src_map = NULL, *map_map = NULL, *dst_map = NULL;
   float specular[SPECULAR_STEPS + 1];
   Evas_Filter_Buffer *map_fb;
   Evas_Filter_Bump_Light l;
   Eina_Bool ret = EINA_FALSE, tiled_x, tiled_y;
   int x, y, w, h, mw, mh;

   w = cmd->input->w;
   h = cmd->input->h;
   mw = cmd->mask->w;
   mh = cmd->mask->h;

   if (((mw != w) || (mh != h)) &&
       (cmd->draw.fillmode & EVAS_FILTER_FILL_MODE_STRETCH_XY))
     {
        EINA_SAFETY_ON_NULL_RETURN_VAL(cmd->ctx->buffer_scaled_get, EINA_FALSE);

        if (cmd->draw.fillmode & EVAS_FILTER_FILL_MODE_STRETCH_X) mw = w;
        if (cmd->draw.fillmode & EVAS_FILTER_FILL_MODE_STRETCH_Y) mh = h;

        BUFFERS_LOCK();
        map_fb = cmd->ctx->buffer_scaled_get(cmd->ctx, cmd->mask, mw, mh);
        BUFFERS_UNLOCK();

        EINA_SAFETY_ON_NULL_RETURN_VAL(map_fb, EINA_FALSE);
        map_fb->locked = EINA_FALSE;
     }
   else map_fb = cmd->mask;
   tiled_x = (mw != w);
   tiled_y = (mh != h);

   evas_filter_bump_light_get(cmd, &l);
   if (l.specular > 0.f)
     for (x = 0; x <= SPECULAR_STEPS; x++)
       {
          float s = powf((float) x / SPECULAR_STEPS, l.specular);

          if (l.specular_flat > 0.f)
            s = MAX(0.f, s - l.specular_flat) / (1.f - l.specular_flat);
          specular[x] = s;
       }

   src_map = _buffer_map_all(cmd->input->buffer, &src_len, E_READ,
                             cmd->input->alpha_only ? E_ALPHA : E_ARGB,
                             &src_stride);
   map_map = _buffer_map_all(map_fb->buffer, &map_len, E_READ, E_ALPHA,
                             &map_stride);
   dst_map = _buffer_map_all(cmd->output->buffer, &dst_len, E_WRITE,
                             cmd->output->alpha_only ? E_ALPHA : E_ARGB,
                             &dst_stride);
   EINA_SAFETY_ON_FALSE_GOTO(src_map && map_map && dst_map, end);

   for (y = 0; y < h; y++)
     {
        const uint8_t *src = src_map + (y * src_stride);
        uint8_t *dst = dst_map + (y * dst_stride);
        const uint8_t *above, *row, *below;
        int up, at, down;

        _neighbors(y, mh, tiled_y, &up, &at, &down);
        above = map_map + (up * map_stride);
        row = map_map + (at * map_stride);
        below = map_map + (down * map_stride);

        for (x = 0; x < w; x++)
          {
             float base[3], base_a, coverage, nx, ny, inv, ndl, k, out[4];
             int left, mid, right;
             const uint32_t *s32 = NULL;

             if (cmd->input->alpha_only)
               {
                  coverage = src[x] / 255.f;
                  if (!src[x]) continue;
               }
             else
               {
                  s32 = ((const uint32_t *) src) + x;
                  if (!A_VAL(s32)) continue;
                  coverage = A_VAL(s32) / 255.f;
               }

             /* the color of the surface, with its own alpha */
             base_a = l.color[3];
             base[0] = l.color[0];
             base[1] = l.color[1];
             base[2] = l.color[2];
             if (s32)
               {
                  const float a = 1.f / A_VAL(s32);

                  base[0] *= R_VAL(s32) * a;
                  base[1] *= G_VAL(s32) * a;
                  base[2] *= B_VAL(s32) * a;
               }

             /* slopes over the 3x3 pixels around, y going up */
             _neighbors(x, mw, tiled_x, &left, &mid, &right);
             nx = (float) ((above[left] + row[left] + below[left]) -
                           (above[right] + row[right] + below[right]));
             ny = (float) ((below[left] + below[mid] + below[right]) -
                           (above[left] + above[mid] + above[right]));
             nx *= l.depth / (6.f * 255.f);
             ny *= l.depth / (6.f * 255.f);
             inv = 1.f / sqrtf((nx * nx) + (ny * ny) + 1.f);
             ndl = ((nx * l.light[0]) + (ny * l.light[1]) + l.light[2]) * inv;
             k = MAX(0.f, ndl) * l.diffuse_scale;

             out[3] = CLAMP(l.black[3] + ((base_a - l.black[3]) * k), 0.f, 1.f);
             for (int c = 0; c < 3; c++)
               out[c] = CLAMP(l.black[c] + ((base[c] - l.black[c]) * k),
                              0.f, out[3]);

             if ((l.specular > 0.f) && (ndl > 0.f))
               {
                  const float ndh = ((nx * l.half[0]) + (ny * l.half[1]) +
                                     l.half[2]) * inv;
                  const float spec =
                    specular[(int) ((CLAMP(ndh, 0.f, 1.f) * SPECULAR_STEPS) + 0.5f)];

                  for (int c = 0; c < 3; c++)
                    out[c] += (l.white[c] - out[c]) * spec;
                  out[3] += (l.white[3] - out[3]) * spec;
               }

             for (int c = 0; c < 4; c++)
               out[c] *= coverage;

             /* over the destination */
             if (cmd->output->alpha_only)
               {
                  const float luma = (0.299f * out[0]) + (0.587f * out[1]) +
                                     (0.114f * out[2]);

                  dst[x] = _byte(MIN(1.f, luma + ((dst[x] / 255.f) * (1.f - luma))));
               }
             else
               {
                  uint32_t *d = ((uint32_t *) dst) + x;
                  const float keep = (1.f - out[3]) / 255.f;

                  *d = ARGB_JOIN(_byte(MIN(1.f, out[3] + (A_VAL(d) * keep))),
                                 _byte(MIN(1.f, out[0] + (R_VAL(d) * keep))),
                                 _byte(MIN(1.f, out[1] + (G_VAL(d) * keep))),
                                 _byte(MIN(1.f, out[2] + (B_VAL(d) * keep))));
               }
          }
     }

   ret = EINA_TRUE;

end:
   if (src_map) ector_buffer_unmap(cmd->input->buffer, src_map, src_len);
   if (map_map) ector_buffer_unmap(map_fb->buffer, map_map, map_len);
   if (dst_map) ector_buffer_unmap(cmd->output->buffer, dst_map, dst_len);
   return ret;
}
