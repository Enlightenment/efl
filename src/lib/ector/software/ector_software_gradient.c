#include "ector_software_gradient.h"

#ifdef BUILD_SSE3
void _radial_helper_sse3(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data, const Ector_Software_Radial_Row *row, int x);
void _linear_helper_sse3(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data, uint32_t t, uint32_t inc);
#endif

#define GRADIENT_STOPTABLE_SIZE 1024

// Further than these, in entries of the color table, a position would not fit
// the 64 bits it is stepped in.
#define GRADIENT_ORIGIN_MAX 1e12
#define GRADIENT_STEP_MAX 1e7

typedef void (*Ector_Radial_Helper_Func)(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data,
                                          const Ector_Software_Radial_Row *row, int x);
typedef void (*Ector_Linear_Helper_Func)(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data,
                                          uint32_t t_fixed, uint32_t inc_fixed);

static Ector_Radial_Helper_Func _ector_radial_helper;
static Ector_Linear_Helper_Func _ector_linear_helper;

void
ector_software_gradient_color_update(Ector_Renderer_Software_Gradient_Data *gdata)
{
   if (gdata->ctable_status == CTABLE_READY_DONE) return;

   //Alloc only one time.
   if (!gdata->color_table)
     gdata->color_table = malloc(GRADIENT_STOPTABLE_SIZE * 4);

   if (gdata->gd->colors_count)
     {
        gdata->alpha = efl_draw_generate_gradient_color_table(gdata->gd->colors, gdata->gd->colors_count,
                                                              gdata->color_table, GRADIENT_STOPTABLE_SIZE);
     }
   else
     {
        /* SVG: without any stop, paint as if there was no fill. */
        memset(gdata->color_table, 0, GRADIENT_STOPTABLE_SIZE * 4);
        gdata->alpha = EINA_TRUE;
     }
   gdata->ctable_status = CTABLE_READY_DONE;
   /* The table is ready whenever the GL engine looks at it, so it can not
    * tell by itself that the content changed. */
   gdata->cached_ctable_crc_valid = EINA_FALSE;
}

Eina_Bool
ector_software_gradient_stops_equal(const Ector_Renderer_Software_Gradient_Data *gdata,
                                    Eina_Slice colors)
{
   if (EINA_SLICE_COUNT(colors, Efl_Gfx_Gradient_Stop) != gdata->gd->colors_count)
     return EINA_FALSE;
   if (!gdata->gd->colors_count) return EINA_TRUE;

   return !memcmp(gdata->gd->colors, colors.mem, colors.len);
}

void
destroy_color_table(Ector_Renderer_Software_Gradient_Data *gdata)
{
   if (gdata->color_table)
     {
        free(gdata->color_table);
        gdata->color_table = NULL;
     }
}

static void
_linear_helper_generic(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data,
                       uint32_t t_fixed, uint32_t inc_fixed)
{
   int i;

   for (i = 0 ; i < length ; i++)
     {
        *buffer++ = _gradient_pixel_fixed(g_data, t_fixed);
        t_fixed += inc_fixed;
     }
}

// A position too far or a gradient too steep to be stepped in fixed point.
static uint32_t
_gradient_pixel_far(const Ector_Renderer_Software_Gradient_Data *g_data, double pos)
{
   if (g_data->gd->s == EFL_GFX_GRADIENT_SPREAD_PAD)
     {
        if (!(pos > 0.0)) pos = 0.0;
        else if (pos > GRADIENT_STOPTABLE_SIZE - 1) pos = GRADIENT_STOPTABLE_SIZE - 1;
     }
   else
     {
        pos = fmod(pos, 2 * GRADIENT_STOPTABLE_SIZE);
        if (isnan(pos)) pos = 0.0;
     }

   return g_data->color_table[_gradient_clamp(g_data, (int)floor(pos + 0.5))];
}

// A padded run whose positions do not all fit in 32 bits.
static void
_linear_helper_pad_far(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data,
                       int64_t t_fixed, int64_t inc_fixed)
{
   int i;

   for (i = 0 ; i < length ; i++)
     {
        int64_t ipos = (t_fixed + (FIXPT_SIZE / 2)) >> FIXPT_BITS;

        if (ipos < 0) ipos = 0;
        else if (ipos >= GRADIENT_STOPTABLE_SIZE) ipos = GRADIENT_STOPTABLE_SIZE - 1;
        *buffer++ = g_data->color_table[ipos];
        t_fixed += inc_fixed;
     }
}

static inline Eina_Bool
_position_fits_32_bits(int64_t t_fixed)
{
   return (t_fixed >= INT32_MIN) && (t_fixed <= INT32_MAX - (FIXPT_SIZE / 2));
}

// The position of a pixel only depends on its row and column, never on where
// its run starts or ends: a part of a shape which is drawn again matches what
// is around it.
void
fetch_linear_gradient(uint32_t *buffer, Span_Data *data, int y, int x, int length)
{
   Ector_Renderer_Software_Gradient_Data *g_data = data->gradient;
   double rx, ry, origin = 0.0, step = 0.0;
   int64_t t_fixed, inc_fixed, last;
   int i;

   if (!EINA_DBL_EQ(g_data->linear.l, 0.0))
     {
        // at the center of the column 0
        rx = (data->inv.xy * (y + 0.5)) + data->inv.xz + (data->inv.xx * 0.5);
        ry = (data->inv.yy * (y + 0.5)) + data->inv.yz + (data->inv.yx * 0.5);
        origin = (g_data->linear.dx * rx) + (g_data->linear.dy * ry) + g_data->linear.off;
        step = (g_data->linear.dx * data->inv.xx) + (g_data->linear.dy * data->inv.yx);

        origin *= (GRADIENT_STOPTABLE_SIZE - 1);
        step *= (GRADIENT_STOPTABLE_SIZE - 1);
     }

   if (!((fabs(origin) < GRADIENT_ORIGIN_MAX) && (fabs(step) < GRADIENT_STEP_MAX)))
     {
        for (i = 0 ; i < length ; i++)
          {
             buffer[i] = _gradient_pixel_far(g_data, origin + ((x + i) * step));
          }
        return;
     }

   inc_fixed = llrint(step * FIXPT_SIZE);
   t_fixed = llrint(origin * FIXPT_SIZE) + (x * inc_fixed);
   last = t_fixed + ((length - 1) * inc_fixed);

   // A repeated or reflected gradient may wrap around 32 bits.
   if ((g_data->gd->s == EFL_GFX_GRADIENT_SPREAD_PAD) &&
       (!(_position_fits_32_bits(t_fixed) && _position_fits_32_bits(last))))
     _linear_helper_pad_far(buffer, length, g_data, t_fixed, inc_fixed);
   else if (!inc_fixed)
     draw_memset32(buffer, _gradient_pixel_fixed(g_data, (uint32_t)t_fixed), length);
   else
     _ector_linear_helper(buffer, length, g_data, (uint32_t)t_fixed, (uint32_t)inc_fixed);
}

static void
_radial_helper_generic(uint32_t *buffer, int length, Ector_Renderer_Software_Gradient_Data *g_data,
                       const Ector_Software_Radial_Row *row, int x)
{
   const float sqrfr = g_data->radial.sqrfr;
   float column, rx, ry, h, det;
   int i;

   for (i = 0 ; i < length ; i++)
     {
        column = (float)(x + i);
        rx = row->rx + (row->delta_rx * column);
        ry = row->ry + (row->delta_ry * column);
        h = row->h + (row->delta_h * column);
        det = (h * h) + ((((rx * rx) + (ry * ry)) - sqrfr) * row->inv_a);
        *buffer++ = _gradient_pixel(g_data, sqrtf(det) - h);
     }
}

void
fetch_radial_gradient(uint32_t *buffer, Span_Data *data, int y, int x, int length)
{
   Ector_Renderer_Software_Gradient_Data *g_data = data->gradient;
   Ector_Software_Radial_Row row;
   float inv_2a;

   // avoid division by zero
   //
   // Drawing nothing here is the reference behaviour for a degenerate radial.
   // _compute_gradient_coeffs() in the gl_generic engine repeats this test
   // and skips the shape to match; keep the two in step, or a shape changes
   // appearance depending on which path renders it.
   if (fabsf(g_data->radial.a) <= 0.00001f)
     {
        draw_memset32(buffer, 0, length);
        return;
     }

   // As for a linear gradient, a pixel does not depend on its run.
   inv_2a = g_data->radial.inv2a;
   row.rx = (data->inv.xy * (y + 0.5)) + data->inv.xz + (data->inv.xx * 0.5) - g_data->radial.fx;
   row.ry = (data->inv.yy * (y + 0.5)) + data->inv.yz + (data->inv.yx * 0.5) - g_data->radial.fy;
   row.delta_rx = data->inv.xx;
   row.delta_ry = data->inv.yx;
   row.h = 2 * inv_2a * ((g_data->radial.dr * g_data->radial.fradius) +
                         (row.rx * g_data->radial.dx) + (row.ry * g_data->radial.dy));
   row.delta_h = 2 * inv_2a * ((row.delta_rx * g_data->radial.dx) +
                               (row.delta_ry * g_data->radial.dy));
   row.inv_a = 2 * inv_2a;

   _ector_radial_helper(buffer, length, g_data, &row, x);
}

int
ector_software_gradient_init(void)
{
   static int i = 0;
   if (!(i++))
     {
        _ector_radial_helper = _radial_helper_generic;
        _ector_linear_helper = _linear_helper_generic;
#ifdef BUILD_SSE3
        if (eina_cpu_features_get() & EINA_CPU_SSE3)
          {
             _ector_radial_helper = _radial_helper_sse3;
             _ector_linear_helper = _linear_helper_sse3;
          }
#endif
     }
   return i;
}
