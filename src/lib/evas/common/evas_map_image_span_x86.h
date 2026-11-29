/* The four pixel span loop, compiled once with -msse3 and once more inside
 * the AVX2 unit, which uses it for what does not fill eight pixels. */

#include <emmintrin.h>

#include "evas_map_image_span.h"

static EFL_ALWAYS_INLINE __m128i
_map_mullo4(__m128i a, __m128i b)
{
   __m128i even = _mm_mul_epu32(a, b);
   __m128i odd = _mm_mul_epu32(_mm_srli_si128(a, 4), _mm_srli_si128(b, 4));

   return _mm_unpacklo_epi32(_mm_shuffle_epi32(even, _MM_SHUFFLE(0, 0, 2, 0)),
                             _mm_shuffle_epi32(odd, _MM_SHUFFLE(0, 0, 2, 0)));
}

/* x limited to [0, max] */
static EFL_ALWAYS_INLINE __m128i
_map_clamp4(__m128i x, __m128i max)
{
   __m128i over;

   x = _mm_andnot_si128(_mm_srai_epi32(x, 31), x);
   over = _mm_cmpgt_epi32(x, max);
   return _mm_or_si128(_mm_and_si128(over, max), _mm_andnot_si128(over, x));
}

static EFL_ALWAYS_INLINE __m128i
_map_fetch4(const DATA32 *texels, __m128i at)
{
   return _mm_setr_epi32(texels[_mm_cvtsi128_si32(at)],
                         texels[_mm_cvtsi128_si32(_mm_shuffle_epi32(at, 0x55))],
                         texels[_mm_cvtsi128_si32(_mm_shuffle_epi32(at, 0xaa))],
                         texels[_mm_cvtsi128_si32(_mm_shuffle_epi32(at, 0xff))]);
}

/* INTERP_256 on eight 16 bit channels */
static EFL_ALWAYS_INLINE __m128i
_map_interp4(__m128i weight, __m128i to, __m128i from)
{
   __m128i step = _mm_mullo_epi16(_mm_sub_epi16(to, from), weight);

   step = _mm_add_epi16(_mm_srli_epi16(step, 8), from);
   return _mm_and_si128(step, _mm_set1_epi16(0xff));
}

/* MUL4_SYM on eight 16 bit channels */
static EFL_ALWAYS_INLINE __m128i
_map_mul4(__m128i x, __m128i y)
{
   __m128i product = _mm_mullo_epi16(x, y);

   return _mm_srli_epi16(_mm_add_epi16(product, _mm_set1_epi16(0xff)), 8);
}

/* Spread four per pixel weights, one per 32 bit lane, over the channels of
 * the low and high pixel pairs. */
static EFL_ALWAYS_INLINE void
_map_weights4(__m128i weight, __m128i *lo, __m128i *hi)
{
   weight = _mm_or_si128(weight, _mm_slli_epi32(weight, 16));
   *lo = _mm_unpacklo_epi32(weight, weight);
   *hi = _mm_unpackhi_epi32(weight, weight);
}

/* Source and color positions of four perspective pixels: num / q for each,
 * where the approximate reciprocal is refined once. Callers clamp them. */
static EFL_ALWAYS_INLINE void
_map_persp4(const Evas_Map_Span_Run *run, __m128 at, __m128i *u, __m128i *v,
            __m128i *cv)
{
   __m128 q = _mm_add_ps(_mm_set1_ps(run->q), _mm_mul_ps(at, _mm_set1_ps(run->dq)));
   __m128 iq = _mm_rcp_ps(q);

   iq = _mm_mul_ps(iq, _mm_sub_ps(_mm_set1_ps(2.0f), _mm_mul_ps(q, iq)));
   *u = _mm_cvttps_epi32(_mm_mul_ps(_mm_add_ps(_mm_set1_ps(run->uq),
                                               _mm_mul_ps(at, _mm_set1_ps(run->duq))), iq));
   *v = _mm_cvttps_epi32(_mm_mul_ps(_mm_add_ps(_mm_set1_ps(run->vq),
                                               _mm_mul_ps(at, _mm_set1_ps(run->dvq))), iq));
   *cv = _mm_cvttps_epi32(_mm_mul_ps(_mm_add_ps(_mm_set1_ps(run->cq),
                                                _mm_mul_ps(at, _mm_set1_ps(run->dcq))), iq));
}

/* Draws the pixels of the run from first on; d points at the first of them.
 * Perspective positions are worked out from the pixel's number in the run,
 * not accumulated, so they do not depend on who drew the pixels before. */
static EFL_ALWAYS_INLINE int
_map_span4(DATA32 *d, int first, int w, const Evas_Map_Span_Run *run,
           const Eina_Bool smooth, const Evas_Map_Span_Shade shade, const Eina_Bool persp,
           const Eina_Bool outside)
{
   const __m128i zero = _mm_setzero_si128();
   const __m128i stride = _mm_set1_epi32(run->stride);
   const __m128i du = _mm_set1_epi32(4 * (unsigned int)run->ud);
   const __m128i dv = _mm_set1_epi32(4 * (unsigned int)run->vd);
   const __m128i dc = _mm_set1_epi32(4 * (unsigned int)run->cd);
   const __m128i u_max = _mm_set1_epi32(run->u_end - 1);
   const __m128i v_max = _mm_set1_epi32(run->v_end - 1);
   const __m128i texel = _mm_set1_epi32(1 << 16);
   const __m128i byte = _mm_set1_epi32(0xff);
   const __m128i cv_max = _mm_set1_epi32(255 << 16);
   __m128i u, v, cv = zero, c1 = zero, c2 = zero;
   int done;

   __m128 at = _mm_add_ps(_mm_set1_ps(first), _mm_setr_ps(0, 1, 2, 3));
   const __m128i lane = _mm_add_epi32(_mm_set1_epi32(first), _mm_setr_epi32(0, 1, 2, 3));

   u = v = zero;
   if (!persp)
     {
        u = _mm_add_epi32(_mm_set1_epi32(run->u), _map_mullo4(_mm_set1_epi32(run->ud), lane));
        v = _mm_add_epi32(_mm_set1_epi32(run->v), _map_mullo4(_mm_set1_epi32(run->vd), lane));
     }
   if (shade != EVAS_MAP_SPAN_PLAIN)
     c1 = _mm_unpacklo_epi8(_mm_set1_epi32(run->c1), zero);
   if (shade == EVAS_MAP_SPAN_GRADIENT)
     {
        c2 = _mm_unpacklo_epi8(_mm_set1_epi32(run->c2), zero);
        cv = _mm_add_epi32(_mm_set1_epi32(run->cv),
                           _map_mullo4(_mm_set1_epi32(run->cd), lane));
     }

   for (done = 0; (done + 4) <= w; done += 4)
     {
        __m128i lo, hi, pixels;

        if (persp)
          {
             __m128i place;

             _map_persp4(run, at, &u, &v, &place);
             if (shade == EVAS_MAP_SPAN_GRADIENT) cv = _map_clamp4(place, cv_max);
             u = _map_clamp4(u, u_max);
             v = _map_clamp4(v, v_max);
             at = _mm_add_ps(at, _mm_set1_ps(4));
          }

        if (smooth)
          {
             __m128i u1, v1, u2, v2, x1, x2, row1, row2, tl, tr, bl, br;
             __m128i ru_lo, ru_hi, rv_lo, rv_hi;

             u1 = _map_clamp4(u, u_max);
             v1 = _map_clamp4(v, v_max);
             u2 = _map_clamp4(_mm_add_epi32(u1, texel), u_max);
             v2 = _map_clamp4(_mm_add_epi32(v1, texel), v_max);
             x1 = _mm_srai_epi32(u1, 16);
             x2 = _mm_srai_epi32(u2, 16);
             row1 = _map_mullo4(_mm_srai_epi32(v1, 16), stride);
             row2 = _map_mullo4(_mm_srai_epi32(v2, 16), stride);
             tl = _map_fetch4(run->texels, _mm_add_epi32(row1, x1));
             tr = _map_fetch4(run->texels, _mm_add_epi32(row1, x2));
             bl = _map_fetch4(run->texels, _mm_add_epi32(row2, x1));
             br = _map_fetch4(run->texels, _mm_add_epi32(row2, x2));

             _map_weights4(_mm_and_si128(_mm_srli_epi32(outside ? u1 : u, 8), byte), &ru_lo, &ru_hi);
             _map_weights4(_mm_and_si128(_mm_srli_epi32(outside ? v1 : v, 8), byte), &rv_lo, &rv_hi);
             lo = _map_interp4(rv_lo,
                               _map_interp4(ru_lo, _mm_unpacklo_epi8(br, zero),
                                            _mm_unpacklo_epi8(bl, zero)),
                               _map_interp4(ru_lo, _mm_unpacklo_epi8(tr, zero),
                                            _mm_unpacklo_epi8(tl, zero)));
             hi = _map_interp4(rv_hi,
                               _map_interp4(ru_hi, _mm_unpackhi_epi8(br, zero),
                                            _mm_unpackhi_epi8(bl, zero)),
                               _map_interp4(ru_hi, _mm_unpackhi_epi8(tr, zero),
                                            _mm_unpackhi_epi8(tl, zero)));
          }
        else
          {
             __m128i offset = _mm_add_epi32(_map_mullo4(_mm_srai_epi32(v, 16), stride),
                                            _mm_srai_epi32(u, 16));

             pixels = _map_fetch4(run->texels, offset);
             lo = _mm_unpacklo_epi8(pixels, zero);
             hi = _mm_unpackhi_epi8(pixels, zero);
          }

        if (shade == EVAS_MAP_SPAN_COLOR)
          {
             lo = _map_mul4(c1, lo);
             hi = _map_mul4(c1, hi);
          }
        else if (shade == EVAS_MAP_SPAN_GRADIENT)
          {
             __m128i rc_lo, rc_hi;

             _map_weights4(_mm_srai_epi32(cv, 16), &rc_lo, &rc_hi);
             lo = _map_mul4(_map_interp4(rc_lo, c2, c1), lo);
             hi = _map_mul4(_map_interp4(rc_hi, c2, c1), hi);
             if (!persp) cv = _mm_add_epi32(cv, dc);
          }

        _mm_storeu_si128((__m128i *)(d + done), _mm_packus_epi16(lo, hi));
        if (!persp)
          {
             u = _mm_add_epi32(u, du);
             v = _mm_add_epi32(v, dv);
          }
     }
   return done;
}
