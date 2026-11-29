#include "evas_common_private.h"
#include "evas_private.h"
#include "evas_blend_private.h"
#include "evas_map_image_span.h"
#ifdef BUILD_NEON
#include <arm_neon.h>
#endif

#ifdef BUILD_MMX
# undef SCALE_USING_MMX
# define SCALE_USING_MMX
#endif

#define FPI 8
#define FPI1 (1 << (FPI))
#define FPIH (1 << (FPI - 1))

#define FPFPI1 (1 << (FP + FPI))

#ifndef EFL_ALWAYS_INLINE
# define EFL_ALWAYS_INLINE inline __attribute__((always_inline))
#endif

typedef struct _Line Line;
typedef struct _Span Span;

struct _Span
{
   int x[2];
   FPc o1, o2;
   FPc  u[2], v[2];
   /* on a face seen at an angle: u and v over depth, and 1 over depth, at
    * both ends. These change linearly on screen where u and v do not. */
   float uq[2], vq[2], q[2];
   DATA32 col[2];
};

struct _Line
{
   Span span[2];
   int aa_cov[2];
   int aa_len[2];
};

/* NULL where the scalar loops have to draw everything themselves. */
static const Evas_Map_Span_Funcs *
_map_span_funcs_get(void)
{
#ifdef BUILD_AVX2
   if (evas_common_cpu_has_feature(CPU_FEATURE_AVX2))
     return &evas_common_map_span_avx2;
#endif
#ifdef BUILD_SSE3
   if (evas_common_cpu_has_feature(CPU_FEATURE_SSE3))
     return &evas_common_map_span_sse3;
#endif
   return NULL;
}

static inline FPc
_interp(int x1, int x2, int p, FPc u1, FPc u2)
{
   FPc u;

   x2 -= x1;
   if (x2 == 0) x2 = 1;
   p -= x1;
   u = u2 - u1;
   u = ((u * p) / x2);
   // FIXME: do z persp
   return u1 + u;
}

static inline DATA32
_interp_col(int x1, int x2, int p, DATA32 col1, DATA32 col2)
{
   x2 -= x1;
   if (x2 == 0) x2 = 1;
   p -= x1;
   p = ((p << 8) / x2);
   // FIXME: do z persp
   return INTERP_256(p, col2, col1);
}

/* Where a color between those of the ends is taken, f of the way across the
 * screen: further along the face than f where the far end is nearer. */
static inline float
_persp_color_place(float f, float q_from, float q_to)
{
   float q = q_from + (f * (q_to - q_from));

   return (q > 0) ? ((f * q_to) / q) : f;
}

static inline void
_interp_persp(Span *s, int end, int x, Eina_Bool interp_col)
{
   int len = s->x[1] - s->x[0];
   float f = (float)(x - s->x[0]) / (len ? len : 1);

   if (interp_col)
     {
        int place = 256 * _persp_color_place(f, s->q[0], s->q[1]);

        s->col[end] = INTERP_256(place, s->col[1], s->col[0]);
     }
   s->uq[end] = s->uq[0] + (f * (s->uq[1] - s->uq[0]));
   s->vq[end] = s->vq[0] + (f * (s->vq[1] - s->vq[0]));
   s->q[end] = s->q[0] + (f * (s->q[1] - s->q[0]));
}

static inline void
_interpolated_clip_span(Span *s, int c1, int c2, Eina_Bool interp_col,
                        Eina_Bool persp)
{
   if (s->x[0] < c1)
     {
        if (persp) _interp_persp(s, 0, c1, interp_col);
        s->u[0] = _interp(s->x[0], s->x[1], c1, s->u[0], s->u[1]);
        s->v[0] = _interp(s->x[0], s->x[1], c1, s->v[0], s->v[1]);
        if (interp_col && !persp)
          s->col[0] = _interp_col(s->x[0], s->x[1], c1, s->col[0], s->col[1]);
        s->x[0] = c1;
        s->o1 = c1 << FP;
     }
   if (s->x[1] > c2)
     {
        if (persp) _interp_persp(s, 1, c2, interp_col);
        s->u[1] = _interp(s->x[0], s->x[1], c2, s->u[0], s->u[1]);
        s->v[1] = _interp(s->x[0], s->x[1], c2, s->v[0], s->v[1]);
        if (interp_col && !persp)
          s->col[1] = _interp_col(s->x[0], s->x[1], c2, s->col[0], s->col[1]);
        s->x[1] = c2;
        s->o2 = c2 << FP;
     }
}

/* A face needs its texture divided by depth when evas_map_util_3d_perspective()
 * put its corners at different distances. Fills q with 1 over depth, scaled
 * so the nearest corner is 1. */
static Eina_Bool
_map_persp_get(const RGBA_Map_Point *p, float *q)
{
   int foc = p[0].foc >> FP, z0 = p[0].z0 >> FP;
   float depth[4], near_depth, far_depth;
   int i;

   if (foc <= 0) return EINA_FALSE;
   for (i = 0; i < 4; i++)
     {
        depth[i] = (p[i].fz - z0) + foc;
        if (depth[i] <= 0) return EINA_FALSE;
     }
   near_depth = far_depth = depth[0];
   for (i = 1; i < 4; i++)
     {
        if (depth[i] < near_depth) near_depth = depth[i];
        if (depth[i] > far_depth) far_depth = depth[i];
     }
   /* face on: dividing would only change the rounding */
   if ((far_depth - near_depth) <= (near_depth / 1024)) return EINA_FALSE;
   for (i = 0; i < 4; i++)
     q[i] = near_depth / depth[i];
   return EINA_TRUE;
}

/* Walks a perspective span. The vector loops divide for every pixel; what
 * they leave, or the whole span without them, is walked in pieces short
 * enough to be drawn affine. */
typedef struct _Persp_Walk
{
   float uq, vq, q, duq, dvq, dq; /* at xa, and per pixel */
   float xa, len;
   /* 16.16 place between the colors of the ends, over depth, per pixel */
   float cq;
   int x0, x, end, step, shift;
   FPc u, v;                      /* exact source position at x */
   FPc u_end, v_end;
} Persp_Walk;

static inline void
_map_persp_at(const Persp_Walk *pw, int x, FPc *u, FPc *v)
{
   float t = x - pw->xa, iq, fu, fv, q;

   if (t < -1) t = -1;
   else if (t > (pw->len + 1)) t = pw->len + 1;
   q = pw->q + (t * pw->dq);
   iq = (q > 1e-6f) ? (1 / q) : 1e6f;
   fu = (pw->uq + (t * pw->duq)) * iq * FPI1;
   fv = (pw->vq + (t * pw->dvq)) * iq * FPI1;
   *u = (fu <= 0) ? 0 : ((fu >= pw->u_end) ? pw->u_end : (FPc)fu);
   *v = (fv <= 0) ? 0 : ((fv >= pw->v_end) ? pw->v_end : (FPc)fv);
}

static void
_map_persp_start(Persp_Walk *pw, const Span *span, int smooth, FPc u_end, FPc v_end)
{
   float xb, len, q_min, bend;

   /* the same pixel positions the affine set up interpolates between */
   pw->xa = smooth ? ((float)span->o1 / FP1) : span->x[0];
   xb = smooth ? ((float)span->o2 / FP1) : span->x[1];
   len = xb - pw->xa;

   pw->len = len;
   pw->uq = span->uq[0];
   pw->vq = span->vq[0];
   pw->q = span->q[0];
   pw->duq = (span->uq[1] - span->uq[0]) / len;
   pw->dvq = (span->vq[1] - span->vq[0]) / len;
   pw->dq = (span->q[1] - span->q[0]) / len;
   pw->x0 = pw->x = span->x[0];
   pw->end = span->x[1];
   pw->u_end = u_end;
   pw->v_end = v_end;

   /* A straight piece of n pixels is off by about n * n * bend / 4 pixels:
    * keep that under a quarter of a pixel. */
   q_min = (span->q[0] < span->q[1]) ? span->q[0] : span->q[1];
   bend = (q_min > 0) ? (fabsf(pw->dq) / q_min) : 1;
   pw->step = 16;
   pw->shift = 4;
   while ((pw->step > 1) && ((pw->step * pw->step * bend) > 1))
     {
        pw->step >>= 1;
        pw->shift--;
     }

   pw->cq = ((pw->q + ((pw->end - pw->xa) * pw->dq)) * (255 << 16)) / (pw->end - pw->x0);

   _map_persp_at(pw, pw->x, &pw->u, &pw->v);
}

static inline FPc
_map_persp_color_at(const Persp_Walk *pw, int x)
{
   float q = pw->q + ((x - pw->xa) * pw->dq);
   float place = ((x - pw->x0) * pw->cq) / ((q > 1e-6f) ? q : 1e-6f);

   return (place <= 0) ? 0 : ((place >= (255 << 16)) ? (255 << 16) : (FPc)place);
}

/* The color place of the n pixel piece just taken, and its step */
static inline void
_map_persp_color(const Persp_Walk *pw, int n, FPc *cv, FPc *cd)
{
   *cv = _map_persp_color_at(pw, pw->x - n);
   *cd = (_map_persp_color_at(pw, pw->x) - *cv) / n;
}

/* d / n rounded towards zero, without dividing for a whole piece */
static inline FPc
_map_persp_step(const Persp_Walk *pw, FPc d, int n)
{
   if (n == pw->step) return (d + ((d >> 31) & (n - 1))) >> pw->shift;
   return d / n;
}

/* Points a vector run at the walk's position. */
static inline void
_map_persp_run(const Persp_Walk *pw, Evas_Map_Span_Run *run)
{
   float t = pw->x - pw->xa;

   run->uq = (pw->uq + (t * pw->duq)) * FPI1;
   run->vq = (pw->vq + (t * pw->dvq)) * FPI1;
   run->q = pw->q + (t * pw->dq);
   run->duq = pw->duq * FPI1;
   run->dvq = pw->dvq * FPI1;
   run->dq = pw->dq;
   run->cq = (pw->x - pw->x0) * pw->cq;
   run->dcq = pw->cq;
}

/* n pixels have been drawn */
static inline void
_map_persp_skip(Persp_Walk *pw, int n)
{
   pw->x += n;
   _map_persp_at(pw, pw->x, &pw->u, &pw->v);
}

/* Sets u, v and their steps for the next piece the way the affine set up
 * does for a whole span, and returns its length. */
static inline int
_map_persp_next(Persp_Walk *pw, FPc *u, FPc *v, FPc *ud, FPc *vd)
{
   FPc u_next, v_next;
   int n;

   /* pieces end on multiples of the step in canvas coordinates, so a partial
    * redraw cuts them at the same places as a full one */
   n = ((pw->x + pw->step) & ~(pw->step - 1)) - pw->x;
   if (n > (pw->end - pw->x)) n = pw->end - pw->x;
   _map_persp_at(pw, pw->x + n, &u_next, &v_next);

   *u = pw->u;
   *ud = _map_persp_step(pw, u_next - pw->u, n);
   if (*ud < 0) *u += *ud;
   if (*u < 0) *u = 0;
   else if (*u >= pw->u_end) *u = pw->u_end - 1;

   *v = pw->v;
   *vd = _map_persp_step(pw, v_next - pw->v, n);
   if (*vd < 0) *v += *vd;
   if (*v < 0) *v = 0;
   else if (*v >= pw->v_end) *v = pw->v_end - 1;

   pw->u = u_next;
   pw->v = v_next;
   pw->x += n;
   return n;
}

// 12.63 % of time - this can improve
/* Inlined once with persp false and once with it true, so that flat faces
 * do not pay for the perspective terms. q is only read when persp is set. */
static EFL_ALWAYS_INLINE void
_calc_spans_fill(RGBA_Map_Point *p, Line *spans, int ystart, int yend, int cx, int cw,
                 const float *q, const Eina_Bool persp)
{
   int i, y, yp;
   int py[4];
   int edge[4][4], edge_num, order[4];
   FPc uv[4][2], u, v, x, t, edge_h;
   DATA32 col[4];
   Eina_Bool interp_col = EINA_FALSE;
   Eina_Bool swapped;
   float edge_uq[4], edge_vq[4], edge_q[4];

   for (i = 0; i < 4; i++) py[i] = (p[i].y >> FP);

   //Horizontal Line?
   if ((py[0] == py[1]) && (py[0] == py[2]) && (py[0] == py[3]))
     {
        int leftp, rightp;

        leftp = rightp = 0;

        for (i = 1; i < 4; i++)
          {
             if (p[i].x < p[leftp].x) leftp = i;
             if (p[i].x > p[rightp].x) rightp = i;
             if (p[i].col != 0xffffffff) interp_col = EINA_TRUE;
          }
        for (y = ystart; y <= yend; y++)
          {
             yp = y - ystart;
             if (y == py[0])
               {
                  i = 0;
                  spans[yp].span[i].x[0] = p[leftp].x >> FP;
                  spans[yp].span[i].o1 = p[leftp].x;
                  spans[yp].span[i].u[0] = p[leftp].u;
                  spans[yp].span[i].v[0] = p[leftp].v;
                  spans[yp].span[i].col[0] = p[leftp].col;
                  if (persp)
                    {
                       spans[yp].span[i].uq[0] = p[leftp].u * q[leftp];
                       spans[yp].span[i].vq[0] = p[leftp].v * q[leftp];
                       spans[yp].span[i].q[0] = q[leftp];
                    }
                  spans[yp].span[i].x[1] = p[rightp].x >> FP;
                  spans[yp].span[i].o2 = p[rightp].x;
                  spans[yp].span[i].u[1] = p[rightp].u;
                  spans[yp].span[i].v[1] = p[rightp].v;
                  spans[yp].span[i].col[1] = p[rightp].col;
                  if (persp)
                    {
                       spans[yp].span[i].uq[1] = p[rightp].u * q[rightp];
                       spans[yp].span[i].vq[1] = p[rightp].v * q[rightp];
                       spans[yp].span[i].q[1] = q[rightp];
                    }
                  //Outside of the clipper
                  if ((spans[yp].span[i].x[0] > (cx + cw)) ||
                      (spans[yp].span[i].x[1] < cx))
                    spans[yp].span[i].x[0] = -1;
                  else
                    {
                       _interpolated_clip_span(&(spans[yp].span[i]), cx,
                                              (cx + cw), interp_col, persp);
                       i++;
                       spans[yp].span[i].x[0] = -1;
                    }
               }
             //The polygon shape seems not be completed definitely.
             else
               spans[yp].span[0].x[0] = -1;
          }
        return;
     }
   for (y = ystart; y <= yend; y++)
     {
        edge_num = 0;

        //Find edges that intersects with current scanline.
        for (i = 0; i < 4; i++)
          {
             if ((py[i] <= y) && (py[(i + 1) % 4] > y))
               {
                  edge[edge_num][0] = i;
                  edge[edge_num][1] = (i + 1) % 4;
                  edge_num++;
               }
             else if ((py[(i + 1) % 4] <= y) && (py[i] > y))
               {
                  edge[edge_num][0] = (i + 1) % 4;
                  edge[edge_num][1] = i;
                  edge_num++;
               }
             if (p[i].col != 0xffffffff) interp_col = EINA_TRUE;
          }

        // calculate line x points for each edge
        for (i = 0; i < edge_num; i++)
          {
             int e1 = edge[i][0];
             int e2 = edge[i][1];
             FPc t256;

             // compute x point that proportionated to the y point offset
             edge_h = (p[e2].y - p[e1].y) >> FP;  //edge height
             if (edge_h < 1) edge_h = 1;
             t = (((y << FP) + (FP1 / 2) - 1) - p[e1].y) >> FP;
             x = p[e2].x - p[e1].x;  //edge width

             FPc temp = (x * t);

             // TODO: prevent data overflow. We can remove this exception if FPc type is more than integer.
             if (temp < 0) temp = (((x >> FP) * t) / edge_h) << FP;
             else temp /= edge_h;

             x = p[e1].x + temp; // intersected x point

             //compute texture u coordinate
             u = p[e2].u - p[e1].u;
             u = p[e1].u + ((u * t) / edge_h);

             //compute texture v coordinate
             v = p[e2].v - p[e1].v;
             v = p[e1].v + ((v * t) / edge_h);

             // FIXME: 3d accuracy for color too
             t256 = (t << 8) / edge_h; // maybe * 255?
             col[i] = INTERP_256(t256, p[e2].col, p[e1].col);

             if (persp)
               {
                  float f = (float)t / edge_h;
                  float uq1 = p[e1].u * q[e1], vq1 = p[e1].v * q[e1];

                  if (f < 0) f = 0;
                  else if (f > 1) f = 1;
                  edge_uq[i] = uq1 + (f * ((p[e2].u * q[e2]) - uq1));
                  edge_vq[i] = vq1 + (f * ((p[e2].v * q[e2]) - vq1));
                  edge_q[i] = q[e1] + (f * (q[e2] - q[e1]));
                t256 = 256 * _persp_color_place(f, q[e1], q[e2]);
                col[i] = INTERP_256(t256, p[e2].col, p[e1].col);
             }
             uv[i][0] = u;
             uv[i][1] = v;
             edge[i][2] = x >> FP;
             edge[i][3] = x;
             // also fill in order
             order[i] = i;
          }

        // sort edges from left to right - bubble. its a small list!
        do
          {
             swapped = EINA_FALSE;
             for (i = 0; i < (edge_num - 1); i++)
               {
                  if (edge[order[i]][2] > edge[order[i + 1]][2])
                    {
                       t = order[i];
                       order[i] = order[i + 1];
                       order[i + 1] = t;
                       swapped = EINA_TRUE;
                    }
               }
          }
        while (swapped);

        yp = y - ystart;

        if (edge_num == 2)
          {
             i = 0;
             spans[yp].span[i].x[0] = edge[order[0]][2];
             spans[yp].span[i].o1 = edge[order[0]][3];
             spans[yp].span[i].u[0] = uv[order[0]][0];
             spans[yp].span[i].v[0] = uv[order[0]][1];
             spans[yp].span[i].col[0] = col[order[0]];
             if (persp)
               {
                  spans[yp].span[i].uq[0] = edge_uq[order[0]];
                  spans[yp].span[i].vq[0] = edge_vq[order[0]];
                  spans[yp].span[i].q[0] = edge_q[order[0]];
               }

             spans[yp].span[i].x[1] = edge[order[1]][2];
             spans[yp].span[i].o2 = edge[order[1]][3];
             spans[yp].span[i].u[1] = uv[order[1]][0];
             spans[yp].span[i].v[1] = uv[order[1]][1];
             spans[yp].span[i].col[1] = col[order[1]];
             if (persp)
               {
                  spans[yp].span[i].uq[1] = edge_uq[order[1]];
                  spans[yp].span[i].vq[1] = edge_vq[order[1]];
                  spans[yp].span[i].q[1] = edge_q[order[1]];
               }

             //Outside of the clipper
             if ((spans[yp].span[i].x[0] > (cx + cw)) ||
                 (spans[yp].span[i].x[1] < cx))
               spans[yp].span[i].x[0] = -1;
             else
               {
                  _interpolated_clip_span(&(spans[yp].span[i]), cx, (cx + cw),
                                          interp_col, persp);
                  i++;
                  spans[yp].span[i].x[0] = -1;
               }
          }
        else if (edge_num == 4)
          {
             i = 0;
             spans[yp].span[i].x[0] = edge[order[0]][2];
             spans[yp].span[i].u[0] = uv[order[0]][0];
             spans[yp].span[i].v[0] = uv[order[0]][1];
             spans[yp].span[i].col[0] = col[order[0]];
             if (persp)
               {
                  spans[yp].span[i].uq[0] = edge_uq[order[0]];
                  spans[yp].span[i].vq[0] = edge_vq[order[0]];
                  spans[yp].span[i].q[0] = edge_q[order[0]];
               }

             spans[yp].span[i].x[1] = edge[order[1]][2];
             spans[yp].span[i].u[1] = uv[order[1]][0];
             spans[yp].span[i].v[1] = uv[order[1]][1];
             spans[yp].span[i].col[1] = col[order[1]];
             if (persp)
               {
                  spans[yp].span[i].uq[1] = edge_uq[order[1]];
                  spans[yp].span[i].vq[1] = edge_vq[order[1]];
                  spans[yp].span[i].q[1] = edge_q[order[1]];
               }

             //Outside of the clipper
             if ((spans[yp].span[i].x[0] > (cx + cw)) ||
                 (spans[yp].span[i].x[1] < cx))
               spans[yp].span[i].x[0] = -1;
             else
               {
                  _interpolated_clip_span(&(spans[yp].span[i]), cx, (cx + cw),
                                          interp_col, persp);
                  i++;
               }

             spans[yp].span[i].x[0] = edge[order[2]][2];
             spans[yp].span[i].u[0] = uv[order[2]][0];
             spans[yp].span[i].v[0] = uv[order[2]][1];
             spans[yp].span[i].col[0] = col[order[2]];
             if (persp)
               {
                  spans[yp].span[i].uq[0] = edge_uq[order[2]];
                  spans[yp].span[i].vq[0] = edge_vq[order[2]];
                  spans[yp].span[i].q[0] = edge_q[order[2]];
               }

             spans[yp].span[i].x[1] = edge[order[3]][2];
             spans[yp].span[i].u[1] = uv[order[3]][0];
             spans[yp].span[i].v[1] = uv[order[3]][1];
             spans[yp].span[i].col[1] = col[order[3]];
             if (persp)
               {
                  spans[yp].span[i].uq[1] = edge_uq[order[3]];
                  spans[yp].span[i].vq[1] = edge_vq[order[3]];
                  spans[yp].span[i].q[1] = edge_q[order[3]];
               }

             //Outside of the clipper
             if ((spans[yp].span[i].x[0] > (cx + cw)) ||
                 (spans[yp].span[i].x[1] < cx))
               spans[yp].span[i].x[0] = -1;
             else
               {
                  int l = cx;

                  if (i > 0) l = spans[yp].span[i - 1].x[1];
                  _interpolated_clip_span(&(spans[yp].span[i]), l, (cx + cw),
                                          interp_col, persp);
               }
          }
        //The polygon shape seems not be completed definitely.
        else
          spans[yp].span[0].x[0] = -1;
     }
}

static Eina_Bool
_calc_spans(RGBA_Map_Point *p, Line *spans, int ystart, int yend, int cx, int cy EINA_UNUSED, int cw, int ch EINA_UNUSED)
{
   float q[4];

   if (_map_persp_get(p, q))
     {
        _calc_spans_fill(p, spans, ystart, yend, cx, cw, q, EINA_TRUE);
        return EINA_TRUE;
     }
   _calc_spans_fill(p, spans, ystart, yend, cx, cw, NULL, EINA_FALSE);
   return EINA_FALSE;
}

/* FIXME: Account for 10% during pipe rendering, should be improved
 * Could be computing the interpolation once somehow.
 */
static void
_clip_spans(Line *spans, int ystart, int yend,
            int cx, int cw, Eina_Bool interp_col, Eina_Bool persp)
{
   int y, yp;

   for (y = ystart, yp = 0; y <= yend; y++, yp++)
     {
        if (spans[yp].span[0].x[0] > -1)
          {
             if ((spans[yp].span[0].x[0] >= (cx + cw)) ||
                 (spans[yp].span[0].x[1] < cx))
               {
                  spans[yp].span[0].x[0] = -1;
               }
             else
               {
                  _interpolated_clip_span(&(spans[yp].span[0]), cx, (cx + cw),
                                          interp_col, persp);

                  if ((spans[yp].span[1].x[0] >= (cx + cw)) ||
                      (spans[yp].span[1].x[1] < cx))
                    {
                       spans[yp].span[1].x[0] = -1;
                    }
                  else
                    {
                       _interpolated_clip_span(&(spans[yp].span[1]),
                                               spans[yp].span[0].x[1],
                                               cx + cw, interp_col, persp);
                    }
               }
          }
     }
}

typedef struct _RGBA_Map_Spans RGBA_Map_Spans;
typedef struct _RGBA_Map_Cutout RGBA_Map_Cutout;

struct _RGBA_Map_Spans
{
   Line *spans;
   int size;
   int ystart;
   int yend;

   int havecol;
   Eina_Bool havea;
   Eina_Bool direct;
   Eina_Bool persp;
};

struct _RGBA_Map_Cutout
{
   int count;

   Cutout_Rects *rects;
   RGBA_Map_Spans spans[1];
};

EVAS_API void
evas_common_map_rgba_clean(RGBA_Map *m)
{
   RGBA_Map_Cutout *spans = m->engine_data;

   if (spans)
     {
        int i;

        if (spans->rects)
          evas_common_draw_context_apply_clear_cutouts(spans->rects);
        for (i = 0; i < spans->count; i++)
          free(spans->spans[i].spans);
        free(spans);
     }

   m->engine_data = NULL;
}

static void
_rgba_map_cutout_resize(RGBA_Map *m, int count)
{
   RGBA_Map_Cutout *old = m->engine_data;
   RGBA_Map_Cutout *r;
   int size;
   int i;

   if (count == 0)
     goto empty;

   if (old && old->count == count)
     {
        return;
     }

   size = sizeof (RGBA_Map_Cutout) + sizeof (RGBA_Map_Spans) * (count - 1);

   if (old)
     {
        for (i = 0; i < old->count; i++)
          {
             free(old->spans[i].spans);
             old->spans[i].spans = NULL;
          }
     }

   r = realloc(old, size);
   if (!r)
     goto empty;

   memset(r, 0, size);
   m->engine_data = r;
   r->count = count;
   return;

 empty:
   evas_common_map_rgba_clean(m);
   return;
}

static void
_evas_common_map_rgba_span(RGBA_Map_Spans *span,
                           RGBA_Image *src, RGBA_Image *dst,
                           RGBA_Draw_Context *dc,
                           RGBA_Map_Point *p,
                           int cx, int cy, int cw, int ch)
{
   int ytop, ybottom, sw, sh;
   unsigned int i;

   span->havecol = 4;
   span->havea = 0;
   span->direct = 0;

   // find y top line and y bottom line
   ytop = p[0].y;
   if ((p[0].col >> 24) < 0xff) span->havea = 1;
   if (p[0].col == 0xffffffff) span->havecol--;
   for (i = 1; i < 4; i++)
     {
        if (p[i].y < ytop) ytop = p[i].y;
        if ((p[i].col >> 24) < 0xff) span->havea = 1;
        if (p[i].col == 0xffffffff) span->havecol--;
     }

   ybottom = p[0].y;
   for (i = 1; i < 4; i++)
     {
        if (p[i].y > ybottom) ybottom = p[i].y;
     }

   // convert to screen space from fixed point
   ytop = ytop >> FP;
   ybottom = ybottom >> FP;

   // if its outside the clip vertical bounds - don't bother
   if ((ytop >= (cy + ch)) || (ybottom < cy)) return;

   // limit to the clip vertical bounds
   if (ytop < cy) span->ystart = cy;
   else span->ystart = ytop;
   if (ybottom >= (cy + ch)) span->yend = (cy + ch) - 1;
   else span->yend = ybottom;

   // get some source image information
   sw = src->cache_entry.w;
   sh = src->cache_entry.h;

   // limit u,v coords of points to be within the source image
   for (i = 0; i < 4; i++)
     {
        if (p[i].u < 0) p[i].u = 0;
        else if (p[i].u > (int)(sw << FP))
          p[i].u = sw << FP;

        if (p[i].v < 0) p[i].v = 0;
        else if (p[i].v > (int)(sh << FP))
          p[i].v = sh << FP;
     }

   // allocate some spans to hold out span list
   if (span->size < (span->yend - span->ystart + 1))
     {
        free(span->spans);
        span->size = (span->yend - span->ystart + 1);
        span->spans = calloc(1, span->size * sizeof(Line));
     }
   if (!span->spans) return;

   // calculate the spans list
   span->persp = _calc_spans(p, span->spans, span->ystart, span->yend, cx, cy, cw, ch);

   // if operation is solid, bypass buf and draw func and draw direct to dst
   if ((!src->cache_entry.flags.alpha) && (!dst->cache_entry.flags.alpha) &&
       (!dc->mul.use) && (!span->havea))
     {
        span->direct = 1;
     }
}

EVAS_API Eina_Bool
evas_common_map_rgba_prepare(RGBA_Image *src, RGBA_Image *dst,
                             RGBA_Draw_Context *dc,
                             RGBA_Map *m)
{
   RGBA_Map_Cutout *spans;
   Cutout_Rects *rects = NULL;
   Cutout_Rect *r;
   int i;

   if ((!dc->cutout.rects) && (!dc->clip.use))
     {
	evas_common_draw_context_clip_clip(dc, 0, 0,
                                           dst->cache_entry.w, dst->cache_entry.h);
	if ((dc->clip.w <= 0) || (dc->clip.h <= 0))
	  {
             _rgba_map_cutout_resize(m, 0);
             return EINA_FALSE;
	  }

        _rgba_map_cutout_resize(m, 1);
        if (!m->engine_data) return EINA_FALSE;

        spans = m->engine_data;

        _evas_common_map_rgba_span(&spans->spans[0], src, dst, dc, m->pts,
                                   0, 0,
                                   dst->cache_entry.w, dst->cache_entry.h);
        return EINA_TRUE;
     }

   evas_common_draw_context_clip_clip(dc, 0, 0, dst->cache_entry.w, dst->cache_entry.h);
   /* our clip is 0 size.. abort */
   if ((dc->clip.w <= 0) || (dc->clip.h <= 0))
     {
        _rgba_map_cutout_resize(m, 0);
        return EINA_FALSE;
     }

   spans = m->engine_data;
   if (spans)
     {
        rects = spans->rects;
        spans->rects = NULL;
     }
   rects = evas_common_draw_context_apply_cutouts(dc, rects);
   _rgba_map_cutout_resize(m, rects->active);

   spans = m->engine_data;
   if (!spans)
     {
        evas_common_draw_context_apply_clear_cutouts(rects);
        return EINA_FALSE;
     }

   spans->rects = rects;
   for (i = 0; i < spans->rects->active; ++i)
     {
       r = spans->rects->rects + i;

       _evas_common_map_rgba_span(&spans->spans[i], src, dst, dc, m->pts,
				  r->x, r->y, r->w, r->h);
     }

   return EINA_TRUE;
}

#ifdef BUILD_MMX
# undef FUNC_NAME
# undef FUNC_NAME_DO
# define FUNC_NAME _evas_common_map_rgba_internal_mmx
# define FUNC_NAME_DO evas_common_map_rgba_internal_mmx_do
# undef SCALE_USING_MMX
# define SCALE_USING_MMX
# include "evas_map_image_internal.c"
#endif

#undef FUNC_NAME
#undef FUNC_NAME_DO
#define FUNC_NAME _evas_common_map_rgba_internal
#define FUNC_NAME_DO evas_common_map_rgba_internal_do
#undef SCALE_USING_MMX
#include "evas_map_image_internal.c"

# ifdef BUILD_NEON
#  undef FUNC_NAME
#  undef FUNC_NAME_DO
#  define FUNC_NAME _evas_common_map_rgba_internal_neon
#  define FUNC_NAME_DO evas_common_map_rgba_internal_neon_do
#  undef SCALE_USING_NEON
#  define SCALE_USING_NEON
#  undef SCALE_USING_MMX
#  include "evas_map_image_internal.c"
#  undef SCALE_USING_NEON
#endif

#include "evas_map_image_internal_high.c"

#ifdef BUILD_MMX
void evas_common_map_rgba_internal_mmx(RGBA_Image *src, RGBA_Image *dst, RGBA_Draw_Context *dc, RGBA_Map_Point *p, int smooth, int level)
{
   int clip_x, clip_y, clip_w, clip_h;
   DATA32 mul_col;

   if (dc->clip.use)
     {
	clip_x = dc->clip.x;
	clip_y = dc->clip.y;
	clip_w = dc->clip.w;
	clip_h = dc->clip.h;
     }
   else
     {
	clip_x = clip_y = 0;
	clip_w = dst->cache_entry.w;
	clip_h = dst->cache_entry.h;
     }

   mul_col = dc->mul.use ? dc->mul.col : 0xffffffff;

   _evas_common_map_rgba_internal_mmx(src, dst,
                                      clip_x, clip_y, clip_w, clip_h,
                                      mul_col, dc->render_op,
                                      p, smooth, dc->anti_alias, level,
                                      dc->clip.mask, dc->clip.mask_x, dc->clip.mask_y);
}
#endif

void evas_common_map_rgba_internal_high(RGBA_Image *src, RGBA_Image *dst, RGBA_Draw_Context *dc, RGBA_Map_Point *p, int smooth, int level)
{
   int clip_x, clip_y, clip_w, clip_h;
   DATA32 mul_col;

   if (dc->clip.use)
     {
        clip_x = dc->clip.x;
        clip_y = dc->clip.y;
        clip_w = dc->clip.w;
        clip_h = dc->clip.h;
     }
   else
     {
        clip_x = clip_y = 0;
        clip_w = dst->cache_entry.w;
        clip_h = dst->cache_entry.h;
     }

   mul_col = dc->mul.use ? dc->mul.col : 0xffffffff;

   _evas_common_map_rgba_internal_high(src, dst,
                                       clip_x, clip_y, clip_w, clip_h,
                                       mul_col, dc->render_op,
                                       p, smooth, dc->anti_alias, level,
                                       dc->clip.mask, dc->clip.mask_x, dc->clip.mask_y);
}

void evas_common_map_rgba_internal(RGBA_Image *src, RGBA_Image *dst, RGBA_Draw_Context *dc, RGBA_Map_Point *p, int smooth, int level)
{
   int clip_x, clip_y, clip_w, clip_h;
   DATA32 mul_col;

   if (dc->clip.use)
     {
	clip_x = dc->clip.x;
	clip_y = dc->clip.y;
	clip_w = dc->clip.w;
	clip_h = dc->clip.h;
     }
   else
     {
	clip_x = clip_y = 0;
	clip_w = dst->cache_entry.w;
	clip_h = dst->cache_entry.h;
     }

   mul_col = dc->mul.use ? dc->mul.col : 0xffffffff;

   _evas_common_map_rgba_internal(src, dst,
                                  clip_x, clip_y, clip_w, clip_h,
                                  mul_col, dc->render_op,
                                  p, smooth, dc->anti_alias, level,
                                  dc->clip.mask, dc->clip.mask_x, dc->clip.mask_y);
}

#ifdef BUILD_NEON
void evas_common_map_rgba_internal_neon(RGBA_Image *src, RGBA_Image *dst, RGBA_Draw_Context *dc, RGBA_Map_Point *p, int smooth, int level)
{
   int clip_x, clip_y, clip_w, clip_h;
   DATA32 mul_col;

   if (dc->clip.use)
     {
	clip_x = dc->clip.x;
	clip_y = dc->clip.y;
	clip_w = dc->clip.w;
	clip_h = dc->clip.h;
     }
   else
     {
	clip_x = clip_y = 0;
	clip_w = dst->cache_entry.w;
	clip_h = dst->cache_entry.h;
     }

   mul_col = dc->mul.use ? dc->mul.col : 0xffffffff;

   _evas_common_map_rgba_internal_neon(src, dst,
                                  clip_x, clip_y, clip_w, clip_h,
                                  mul_col, dc->render_op,
                                  p, smooth, dc->anti_alias, level,
                                  dc->clip.mask, dc->clip.mask_x, dc->clip.mask_y);
}
#endif

EVAS_API void
evas_common_map_rgba_cb(RGBA_Image *src, RGBA_Image *dst,
                        RGBA_Draw_Context *dc,
                        int npoints EINA_UNUSED, RGBA_Map_Point *p,
                        int smooth, int level,
                        Evas_Common_Map_RGBA_Cb cb)
{
   Cutout_Rect  *r;
   int          c, cx, cy, cw, ch;
   int          i;

   if (src->cache_entry.space == EVAS_COLORSPACE_ARGB8888)
     evas_cache_image_load_data(&src->cache_entry);

   evas_common_image_colorspace_normalize(src);
   if ((!src->image.data) || (!dst->image.data)) return;

   if ((!dc->cutout.rects) && (!dc->clip.use))
     {
        cb(src, dst, dc, p, smooth, level);
        return;
     }
   /* save out clip info */
   c = dc->clip.use; cx = dc->clip.x; cy = dc->clip.y; cw = dc->clip.w; ch = dc->clip.h;
   evas_common_draw_context_clip_clip(dc, 0, 0, dst->cache_entry.w, dst->cache_entry.h);
   /* our clip is 0 size.. abort */
   if ((dc->clip.w <= 0) || (dc->clip.h <= 0))
     {
        dc->clip.use = c; dc->clip.x = cx; dc->clip.y = cy; dc->clip.w = cw; dc->clip.h = ch;
        return;
     }
   dc->cache.rects = evas_common_draw_context_apply_cutouts(dc, dc->cache.rects);
   for (i = 0; i < dc->cache.rects->active; ++i)
     {
        r = dc->cache.rects->rects + i;
        evas_common_draw_context_set_clip(dc, r->x, r->y, r->w, r->h);
        cb(src, dst, dc, p, smooth, level);
     }
   evas_common_draw_context_cache_update(dc);
   /* restore clip info */
   dc->clip.use = c; dc->clip.x = cx; dc->clip.y = cy; dc->clip.w = cw; dc->clip.h = ch;
}

EVAS_API Eina_Bool
evas_common_map_thread_rgba_cb(RGBA_Image *src, RGBA_Image *dst, RGBA_Draw_Context *dc, RGBA_Map *map, int smooth, int level, int offset, Evas_Common_Map_Thread_RGBA_Cb cb)
{
   Cutout_Rect  *r;
   int          c, cx, cy, cw, ch;
   int          i;
   Eina_Bool ret = EINA_FALSE;

   if (src->cache_entry.space == EVAS_COLORSPACE_ARGB8888)
     evas_cache_image_load_data(&src->cache_entry);

   evas_common_image_colorspace_normalize(src);

   if ((!src->image.data) || (!dst->image.data)) return EINA_FALSE;

   if ((!dc->cutout.rects) && (!dc->clip.use))
     {
        return cb(src, dst, dc, map, smooth, level, offset);
     }

   /* save out clip info */
   c = dc->clip.use; cx = dc->clip.x; cy = dc->clip.y; cw = dc->clip.w; ch = dc->clip.h;
   evas_common_draw_context_clip_clip(dc, 0, 0, dst->cache_entry.w, dst->cache_entry.h);
   /* our clip is 0 size.. abort */
   if ((dc->clip.w <= 0) || (dc->clip.h <= 0))
     {
        dc->clip.use = c; dc->clip.x = cx; dc->clip.y = cy; dc->clip.w = cw; dc->clip.h = ch;
        return EINA_FALSE;
     }

   dc->cache.rects = evas_common_draw_context_apply_cutouts(dc, dc->cache.rects);
   for (i = 0; i < dc->cache.rects->active; ++i)
     {
        r = dc->cache.rects->rects + i;
        evas_common_draw_context_set_clip(dc, r->x, r->y, r->w, r->h);
        ret |= cb(src, dst, dc, map, smooth, level, offset);
     }
   evas_common_draw_context_cache_update(dc);
   /* restore clip info */
   dc->clip.use = c; dc->clip.x = cx; dc->clip.y = cy; dc->clip.w = cw; dc->clip.h = ch;

   return ret;
}

EVAS_API void
evas_common_map_rgba(RGBA_Image *src, RGBA_Image *dst,
                     RGBA_Draw_Context *dc,
                     int npoints, RGBA_Map_Point *p,
                     int smooth, int level)
{
   Evas_Common_Map_RGBA_Cb cb;

   if (dc->anti_alias && smooth)
     {
        cb = evas_common_map_rgba_internal_high;
     }
   else
     {
#ifdef BUILD_MMX
        int mmx, sse, sse2;

        evas_common_cpu_can_do(&mmx, &sse, &sse2);
        if (mmx)
          cb = evas_common_map_rgba_internal_mmx;
        else
#endif
#ifdef BUILD_NEON
          if (evas_common_cpu_has_neon_for(NEON_PART_MAP))
            cb = evas_common_map_rgba_internal_neon;
          else
#endif
            cb = evas_common_map_rgba_internal;
     }

   evas_common_map_rgba_cb(src, dst, dc, npoints, p, smooth, level, cb);
}

EVAS_API void
evas_common_map_rgba_draw(RGBA_Image *src, RGBA_Image *dst, int clip_x, int clip_y, int clip_w, int clip_h, DATA32 mul_col, int render_op, int npoints EINA_UNUSED, RGBA_Map_Point *p, int smooth, Eina_Bool anti_alias, int level, RGBA_Image *mask_ie, int mask_x, int mask_y)
{
   //The best quaility requsted.
   if (anti_alias && smooth)
     {
        _evas_common_map_rgba_internal_high(src, dst,
                                            clip_x, clip_y, clip_w, clip_h,
                                            mul_col, render_op,
                                            p, smooth, anti_alias, level,
                                            mask_ie, mask_x, mask_y);
     }
   else
     {
#ifdef BUILD_MMX
   int mmx, sse, sse2;

   evas_common_cpu_can_do(&mmx, &sse, &sse2);
   if (mmx)
     _evas_common_map_rgba_internal_mmx(src, dst,
                                        clip_x, clip_y, clip_w, clip_h,
                                        mul_col, render_op,
                                        p, smooth, anti_alias, level,
                                        mask_ie, mask_x, mask_y);
   else
#endif
#ifdef BUILD_NEON
   if (evas_common_cpu_has_neon_for(NEON_PART_MAP))
     _evas_common_map_rgba_internal_neon(src, dst,
                                    clip_x, clip_y, clip_w, clip_h,
                                    mul_col, render_op,
                                    p, smooth, anti_alias, level,
                                    mask_ie, mask_x, mask_y);
   else
#endif
     _evas_common_map_rgba_internal(src, dst,
                                    clip_x, clip_y, clip_w, clip_h,
                                    mul_col, render_op,
                                    p, smooth, anti_alias, level,
                                    mask_ie, mask_x, mask_y);
     }
}

EVAS_API void
evas_common_map_rgba_do(const Eina_Rectangle *clip,
                        RGBA_Image *src, RGBA_Image *dst,
			RGBA_Draw_Context *dc,
			const RGBA_Map *m,
			int smooth, int level)
{
#ifdef BUILD_MMX
   int mmx, sse, sse2;
#endif
   const Cutout_Rects *rects;
   const RGBA_Map_Cutout *spans;
   Eina_Rectangle area;
   Cutout_Rect *r;
   int i;

#ifdef BUILD_MMX
   evas_common_cpu_can_do(&mmx, &sse, &sse2);
#endif

   spans = m->engine_data;
   rects = spans->rects;
   /* without a clip or cutouts, prepare keeps no rectangles */
   if ((!rects) || ((rects->active == 0) && (spans->count == 1)))
     {
        evas_common_draw_context_set_clip(dc, clip->x, clip->y, clip->w, clip->h);
#ifdef BUILD_MMX
        if (mmx)
          evas_common_map_rgba_internal_mmx_do(src, dst, dc,
                                               &spans->spans[0], smooth,
                                               dc->anti_alias, level);
        else
#endif
#ifdef BUILD_NEON
        if (evas_common_cpu_has_neon_for(NEON_PART_MAP))
          evas_common_map_rgba_internal_neon_do(src, dst, dc,
                                           &spans->spans[0], smooth,
                                           dc->anti_alias, level);
        else
#endif
          evas_common_map_rgba_internal_do(src, dst, dc,
                                           &spans->spans[0], smooth,
                                           dc->anti_alias, level);
        return;
     }

   for (i = 0; i < rects->active; ++i)
     {
        r = rects->rects + i;

        EINA_RECTANGLE_SET(&area, r->x, r->y, r->w, r->h);
        if (!eina_rectangle_intersection(&area, clip)) continue ;
        evas_common_draw_context_set_clip(dc, area.x, area.y, area.w, area.h);
#ifdef BUILD_MMX
        if (mmx)
          {
             evas_common_map_rgba_internal_mmx_do(src, dst, dc,
                                                  &spans->spans[i], smooth,
                                                  dc->anti_alias, level);
          }
        else
#endif
#ifdef BUILD_NEON
        if (evas_common_cpu_has_neon_for(NEON_PART_MAP))
          evas_common_map_rgba_internal_neon_do(src, dst, dc,
                                               &spans->spans[i], smooth,
                                               dc->anti_alias, level);
        else
#endif
          evas_common_map_rgba_internal_do(src, dst, dc,
                                           &spans->spans[i], smooth,
                                           dc->anti_alias, level);
     }
}
