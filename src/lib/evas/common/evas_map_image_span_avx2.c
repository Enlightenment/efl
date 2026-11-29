#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <immintrin.h>

#include "evas_common_private.h"

#ifndef EFL_ALWAYS_INLINE
# define EFL_ALWAYS_INLINE inline __attribute__((always_inline))
#endif

#include "evas_map_image_span_x86.h"

static EFL_ALWAYS_INLINE __m256i
_map_fetch8(const DATA32 *texels, __m256i at)
{
   return _mm256_i32gather_epi32((const int *)texels, at, 4);
}

static EFL_ALWAYS_INLINE __m256i
_map_clamp8(__m256i x, __m256i max)
{
   return _mm256_min_epi32(_mm256_max_epi32(x, _mm256_setzero_si256()), max);
}

static EFL_ALWAYS_INLINE __m256i
_map_interp8(__m256i weight, __m256i to, __m256i from)
{
   __m256i step = _mm256_mullo_epi16(_mm256_sub_epi16(to, from), weight);

   step = _mm256_add_epi16(_mm256_srli_epi16(step, 8), from);
   return _mm256_and_si256(step, _mm256_set1_epi16(0xff));
}

static EFL_ALWAYS_INLINE __m256i
_map_mul8(__m256i x, __m256i y)
{
   __m256i product = _mm256_mullo_epi16(x, y);

   return _mm256_srli_epi16(_mm256_add_epi16(product, _mm256_set1_epi16(0xff)), 8);
}

/* Unpacking works within each 128 bit half, so lo holds the channels of
 * pixels 0, 1, 4, 5 and hi those of 2, 3, 6, 7; packing puts them back. */
static EFL_ALWAYS_INLINE void
_map_weights8(__m256i weight, __m256i *lo, __m256i *hi)
{
   weight = _mm256_or_si256(weight, _mm256_slli_epi32(weight, 16));
   *lo = _mm256_unpacklo_epi32(weight, weight);
   *hi = _mm256_unpackhi_epi32(weight, weight);
}

/* The same arithmetic as _map_persp4, so both tiers draw the same pixels */
static EFL_ALWAYS_INLINE void
_map_persp8(const Evas_Map_Span_Run *run, __m256 at, __m256i *u, __m256i *v,
            __m256i *cv)
{
   __m256 q = _mm256_add_ps(_mm256_set1_ps(run->q), _mm256_mul_ps(at, _mm256_set1_ps(run->dq)));
   __m256 iq = _mm256_rcp_ps(q);

   iq = _mm256_mul_ps(iq, _mm256_sub_ps(_mm256_set1_ps(2.0f), _mm256_mul_ps(q, iq)));
   *u = _mm256_cvttps_epi32(_mm256_mul_ps(_mm256_add_ps(_mm256_set1_ps(run->uq),
                                                        _mm256_mul_ps(at, _mm256_set1_ps(run->duq))), iq));
   *v = _mm256_cvttps_epi32(_mm256_mul_ps(_mm256_add_ps(_mm256_set1_ps(run->vq),
                                                        _mm256_mul_ps(at, _mm256_set1_ps(run->dvq))), iq));
   *cv = _mm256_cvttps_epi32(_mm256_mul_ps(_mm256_add_ps(_mm256_set1_ps(run->cq),
                                                         _mm256_mul_ps(at, _mm256_set1_ps(run->dcq))), iq));
}

static EFL_ALWAYS_INLINE int
_map_span8(DATA32 *d, int w, const Evas_Map_Span_Run *run,
           const Eina_Bool smooth, const Evas_Map_Span_Shade shade, const Eina_Bool persp,
           const Eina_Bool outside)
{
   const __m256i zero = _mm256_setzero_si256();
   const __m256i lane = _mm256_setr_epi32(0, 1, 2, 3, 4, 5, 6, 7);
   const __m256i stride = _mm256_set1_epi32(run->stride);
   const __m256i du = _mm256_set1_epi32(8 * (unsigned int)run->ud);
   const __m256i dv = _mm256_set1_epi32(8 * (unsigned int)run->vd);
   const __m256i dc = _mm256_set1_epi32(8 * (unsigned int)run->cd);
   const __m256i u_max = _mm256_set1_epi32(run->u_end - 1);
   const __m256i v_max = _mm256_set1_epi32(run->v_end - 1);
   const __m256i texel = _mm256_set1_epi32(1 << 16);
   const __m256i byte = _mm256_set1_epi32(0xff);
   const __m256i cv_max = _mm256_set1_epi32(255 << 16);
   __m256i u, v, cv = zero, c1 = zero, c2 = zero;
   int done;

   __m256 at = _mm256_setr_ps(0, 1, 2, 3, 4, 5, 6, 7);

   u = v = zero;
   if (!persp)
     {
        u = _mm256_add_epi32(_mm256_set1_epi32(run->u),
                             _mm256_mullo_epi32(_mm256_set1_epi32(run->ud), lane));
        v = _mm256_add_epi32(_mm256_set1_epi32(run->v),
                             _mm256_mullo_epi32(_mm256_set1_epi32(run->vd), lane));
     }
   if (shade != EVAS_MAP_SPAN_PLAIN)
     c1 = _mm256_unpacklo_epi8(_mm256_set1_epi32(run->c1), zero);
   if (shade == EVAS_MAP_SPAN_GRADIENT)
     {
        c2 = _mm256_unpacklo_epi8(_mm256_set1_epi32(run->c2), zero);
        cv = _mm256_add_epi32(_mm256_set1_epi32(run->cv),
                              _mm256_mullo_epi32(_mm256_set1_epi32(run->cd), lane));
     }

   for (done = 0; (done + 8) <= w; done += 8)
     {
        __m256i lo, hi, pixels;

        if (persp)
          {
             __m256i place;

             _map_persp8(run, at, &u, &v, &place);
             if (shade == EVAS_MAP_SPAN_GRADIENT) cv = _map_clamp8(place, cv_max);
             u = _map_clamp8(u, u_max);
             v = _map_clamp8(v, v_max);
             at = _mm256_add_ps(at, _mm256_set1_ps(8));
          }

        if (smooth)
          {
             __m256i u1, v1, u2, v2, x1, x2, row1, row2, tl, tr, bl, br;
             __m256i ru_lo, ru_hi, rv_lo, rv_hi;

             u1 = _map_clamp8(u, u_max);
             v1 = _map_clamp8(v, v_max);
             u2 = _map_clamp8(_mm256_add_epi32(u1, texel), u_max);
             v2 = _map_clamp8(_mm256_add_epi32(v1, texel), v_max);
             x1 = _mm256_srai_epi32(u1, 16);
             x2 = _mm256_srai_epi32(u2, 16);
             row1 = _mm256_mullo_epi32(_mm256_srai_epi32(v1, 16), stride);
             row2 = _mm256_mullo_epi32(_mm256_srai_epi32(v2, 16), stride);
             tl = _map_fetch8(run->texels, _mm256_add_epi32(row1, x1));
             tr = _map_fetch8(run->texels, _mm256_add_epi32(row1, x2));
             bl = _map_fetch8(run->texels, _mm256_add_epi32(row2, x1));
             br = _map_fetch8(run->texels, _mm256_add_epi32(row2, x2));

             _map_weights8(_mm256_and_si256(_mm256_srli_epi32(outside ? u1 : u, 8), byte), &ru_lo, &ru_hi);
             _map_weights8(_mm256_and_si256(_mm256_srli_epi32(outside ? v1 : v, 8), byte), &rv_lo, &rv_hi);
             lo = _map_interp8(rv_lo,
                               _map_interp8(ru_lo, _mm256_unpacklo_epi8(br, zero),
                                            _mm256_unpacklo_epi8(bl, zero)),
                               _map_interp8(ru_lo, _mm256_unpacklo_epi8(tr, zero),
                                            _mm256_unpacklo_epi8(tl, zero)));
             hi = _map_interp8(rv_hi,
                               _map_interp8(ru_hi, _mm256_unpackhi_epi8(br, zero),
                                            _mm256_unpackhi_epi8(bl, zero)),
                               _map_interp8(ru_hi, _mm256_unpackhi_epi8(tr, zero),
                                            _mm256_unpackhi_epi8(tl, zero)));
          }
        else
          {
             __m256i offset = _mm256_add_epi32(_mm256_mullo_epi32(_mm256_srai_epi32(v, 16), stride),
                                               _mm256_srai_epi32(u, 16));

             pixels = _map_fetch8(run->texels, offset);
             lo = _mm256_unpacklo_epi8(pixels, zero);
             hi = _mm256_unpackhi_epi8(pixels, zero);
          }

        if (shade == EVAS_MAP_SPAN_COLOR)
          {
             lo = _map_mul8(c1, lo);
             hi = _map_mul8(c1, hi);
          }
        else if (shade == EVAS_MAP_SPAN_GRADIENT)
          {
             __m256i rc_lo, rc_hi;

             _map_weights8(_mm256_srai_epi32(cv, 16), &rc_lo, &rc_hi);
             lo = _map_mul8(_map_interp8(rc_lo, c2, c1), lo);
             hi = _map_mul8(_map_interp8(rc_hi, c2, c1), hi);
             if (!persp) cv = _mm256_add_epi32(cv, dc);
          }

        _mm256_storeu_si256((__m256i *)(d + done), _mm256_packus_epi16(lo, hi));
        if (!persp)
          {
             u = _mm256_add_epi32(u, du);
             v = _mm256_add_epi32(v, dv);
          }
     }
   return done;
}

static EFL_ALWAYS_INLINE int
_map_span8_and_4(DATA32 *d, int w, const Evas_Map_Span_Run *run,
                 const Eina_Bool smooth, const Evas_Map_Span_Shade shade, const Eina_Bool persp,
                 const Eina_Bool outside)
{
   int done = _map_span8(d, w, run, smooth, shade, persp, outside);

   return done + _map_span4(d + done, done, w - done, run, smooth, shade, persp, outside);
}

#define SPAN_FUNC(name, smooth, shade, persp, outside) \
static int \
name(DATA32 *d, int w, const Evas_Map_Span_Run *run) \
{ \
   return _map_span8_and_4(d, w, run, smooth, shade, persp, outside); \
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

const Evas_Map_Span_Funcs evas_common_map_span_avx2 =
{
   SPAN_TABLE(_flat),
   SPAN_TABLE(_persp),
   { _outside, _outside_color, _outside_gradient }
};
