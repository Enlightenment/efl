#include "ector_software_gradient.h"

#ifdef BUILD_SSE3
#include <immintrin.h>

#define GRADIENT_STOPTABLE_SIZE_SHIFT 10
typedef union { __m128i v; int i[4];}  vec4_i;

#define FETCH_CLAMP_INIT_F \
  __m128 v_min = _mm_set1_ps(0.0f); \
  __m128 v_max = _mm_set1_ps((float)(GRADIENT_STOPTABLE_SIZE-1)); \
  __m128 v_halff = _mm_set1_ps(0.5f); \
  __m128i v_repeat_mask = _mm_set1_epi32(~((uint32_t)(0xffffff) << GRADIENT_STOPTABLE_SIZE_SHIFT)); \
  __m128i v_reflect_mask = _mm_set1_epi32(~((uint32_t)(0xffffff) << (GRADIENT_STOPTABLE_SIZE_SHIFT+1))); \
  __m128i v_reflect_limit = _mm_set1_epi32(2 * GRADIENT_STOPTABLE_SIZE - 1);

#define FETCH_EPILOGUE_CPY \
  *buffer++ = g_data->color_table[index_vec.i[0]]; \
  *buffer++ = g_data->color_table[index_vec.i[1]]; \
  *buffer++ = g_data->color_table[index_vec.i[2]]; \
  *buffer++ = g_data->color_table[index_vec.i[3]]; \
}

static void
loop_break(unsigned int *buffer, int length, int *lprealign, int *lby4 , int *lremaining)
{
   int l1=0, l2=0, l3=0;

   while ((uintptr_t)buffer & 0xF)
     buffer++ , l1++;

   if(length <= l1)
     {
        l1 = length;
     }
   else
     {
        l3 = (length - l1) % 4;
        l2 = length - l1 - l3 ;
     }

   *lprealign = l1;
   *lby4 = l2;
   *lremaining = l3;
}

// The operations and their order are those of _radial_helper_generic(), to
// give the same pixels. The last block is computed whole and stored in part.
void
_radial_helper_sse3(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data,
                    const Ector_Software_Radial_Row *row, int x)
{
   const __m128 v_sqrfr = _mm_set1_ps(g_data->radial.sqrfr);
   const __m128 v_rx0 = _mm_set1_ps(row->rx);
   const __m128 v_ry0 = _mm_set1_ps(row->ry);
   const __m128 v_delta_rx = _mm_set1_ps(row->delta_rx);
   const __m128 v_delta_ry = _mm_set1_ps(row->delta_ry);
   const __m128 v_h0 = _mm_set1_ps(row->h);
   const __m128 v_delta_h = _mm_set1_ps(row->delta_h);
   const __m128 v_inv_a = _mm_set1_ps(row->inv_a);
   __m128i v_column = _mm_add_epi32(_mm_set1_epi32(x), _mm_set_epi32(3, 2, 1, 0));
   int i, k, left;

   FETCH_CLAMP_INIT_F;

   for (i = 0 ; i < length ; i += 4)
     {
        __m128 v_x, v_rx, v_ry, v_h, v_square, v_det, v_index;
        __m128i v_index_i;
        vec4_i index_vec;

        v_x = _mm_cvtepi32_ps(v_column);
        v_column = _mm_add_epi32(v_column, _mm_set1_epi32(4));
        v_rx = _mm_add_ps(v_rx0, _mm_mul_ps(v_delta_rx, v_x));
        v_ry = _mm_add_ps(v_ry0, _mm_mul_ps(v_delta_ry, v_x));
        v_h = _mm_add_ps(v_h0, _mm_mul_ps(v_delta_h, v_x));
        v_square = _mm_add_ps(_mm_mul_ps(v_rx, v_rx), _mm_mul_ps(v_ry, v_ry));
        v_det = _mm_add_ps(_mm_mul_ps(v_h, v_h),
                           _mm_mul_ps(_mm_sub_ps(v_square, v_sqrfr), v_inv_a));
        v_index = _mm_sub_ps(_mm_sqrt_ps(v_det), v_h);
        v_index = _mm_add_ps(_mm_mul_ps(v_index, v_max), v_halff);

        switch (g_data->gd->s)
          {
           case EFL_GFX_GRADIENT_SPREAD_REPEAT:
              index_vec.v = _mm_and_si128(v_repeat_mask, _mm_cvttps_epi32(v_index));
              break;
           case EFL_GFX_GRADIENT_SPREAD_REFLECT:
              v_index_i = _mm_and_si128(v_reflect_mask, _mm_cvttps_epi32(v_index));
              index_vec.v = _mm_min_epi16(v_index_i, _mm_sub_epi32(v_reflect_limit, v_index_i));
              break;
           default:
              /* maxps returns its second operand when either one is NaN, so
               * v_index must come first: a lane with no gradient solution (sqrt
               * of a negative det) then pads to index 0, as the scalar path
               * does, instead of becoming INT_MIN. */
              index_vec.v = _mm_cvttps_epi32(_mm_min_ps(v_max, _mm_max_ps(v_index, v_min)));
              break;
          }

        left = length - i;
        for (k = 0 ; (k < 4) && (k < left) ; k++)
          {
             *buffer++ = g_data->color_table[index_vec.i[k]];
          }
     }
}

void
_linear_helper_sse3(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data, uint32_t t, uint32_t inc)
{
   int lprealign, lby4, lremaining, i;
   vec4_i t_vec;
   __m128i v_inc;
   __m128i v_fxtpt_size;
   __m128i v_min;
   __m128i v_max;
   __m128i v_repeat_mask;
   __m128i v_reflect_mask;
   __m128i v_reflect_limit;

   loop_break(buffer, length, &lprealign, &lby4, &lremaining);

   // prealign loop
   for (i = 0 ; i < lprealign ; i++)
     {
        *buffer++ = _gradient_pixel_fixed(g_data, t);
        t += inc;
     }

   // lby4 16byte align loop
   for (i = 0; i < 4; ++i)
     {
        t_vec.i[i] = t;
        t += inc;
     }

   v_inc = _mm_set1_epi32(4 * inc);
   v_fxtpt_size = _mm_set1_epi32(FIXPT_SIZE / 2);

   v_min = _mm_set1_epi32(0);
   v_max = _mm_set1_epi32((GRADIENT_STOPTABLE_SIZE - 1));

   v_repeat_mask = _mm_set1_epi32(~((uint32_t)(0xffffff) << GRADIENT_STOPTABLE_SIZE_SHIFT));
   v_reflect_mask = _mm_set1_epi32(~((uint32_t)(0xffffff) << (GRADIENT_STOPTABLE_SIZE_SHIFT + 1)));

   v_reflect_limit = _mm_set1_epi32(2 * GRADIENT_STOPTABLE_SIZE - 1);

#define FETCH_LINEAR_LOOP_PROLOGUE                                      \
   for (i = 0 ; i < lby4 ; i+=4) {                                      \
      vec4_i index_vec;                                                 \
      __m128i v_index;                                                  \
      v_index =  _mm_srai_epi32(_mm_add_epi32(t_vec.v, v_fxtpt_size), FIXPT_BITS); \
      t_vec.v = _mm_add_epi32(t_vec.v, v_inc);

#define FETCH_LINEAR_LOOP_CLAMP_REPEAT                  \
   index_vec.v = _mm_and_si128(v_repeat_mask, v_index);

#define FETCH_LINEAR_LOOP_CLAMP_REFLECT                                 \
   __m128i v_index_i = _mm_and_si128(v_reflect_mask, v_index);          \
   __m128i v_index_i_inv = _mm_sub_epi32(v_reflect_limit, v_index_i);   \
   index_vec.v = _mm_min_epi16(v_index_i, v_index_i_inv);

#define FETCH_LINEAR_LOOP_CLAMP_PAD                                     \
   index_vec.v = _mm_min_epi16(v_max, _mm_max_epi16(v_min, v_index));

#define FETCH_LINEAR_LOOP(FETCH_LINEAR_LOOP_CLAMP)      \
   FETCH_LINEAR_LOOP_PROLOGUE;                          \
   FETCH_LINEAR_LOOP_CLAMP;                             \
   FETCH_EPILOGUE_CPY;

   switch (g_data->gd->s)
     {
      case EFL_GFX_GRADIENT_SPREAD_REPEAT:
         FETCH_LINEAR_LOOP(FETCH_LINEAR_LOOP_CLAMP_REPEAT);
         break;
      case EFL_GFX_GRADIENT_SPREAD_REFLECT:
         FETCH_LINEAR_LOOP(FETCH_LINEAR_LOOP_CLAMP_REFLECT);
         break;
      default:
         FETCH_LINEAR_LOOP(FETCH_LINEAR_LOOP_CLAMP_PAD);
         break;
     }

   // remaining loop
   for (i = 0 ; i < lremaining ; i++)
     *buffer++ = _gradient_pixel_fixed(g_data, t_vec.i[i]);
}

#endif
