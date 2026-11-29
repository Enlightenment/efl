#ifndef EVAS_MAP_IMAGE_SPAN_H
#define EVAS_MAP_IMAGE_SPAN_H

/* Vector versions of the span loops in evas_map_image_loop.c. They must
 * produce the same pixels as those loops: a frame is drawn with whichever
 * the CPU offers. */

typedef enum
{
   EVAS_MAP_SPAN_PLAIN,
   EVAS_MAP_SPAN_COLOR,
   EVAS_MAP_SPAN_GRADIENT,
   EVAS_MAP_SPAN_SHADE_LAST
} Evas_Map_Span_Shade;

/* One horizontal span. u, v and their bounds are 16.16 source coordinates,
 * cv is the 16.16 position between the colors c1 and c2.
 *
 * A face seen at an angle has no constant step through the source or between
 * the colors. uq, vq, cq and q, the 16.16 positions over depth and 1 over
 * depth, do: they are given for the first pixel, with their step to the
 * next one, and used in place of u, v and cv. */
typedef struct _Evas_Map_Span_Run
{
   const DATA32 *texels;
   int stride;
   int u_end, v_end;
   int u, v, ud, vd;
   int cv, cd;
   float uq, vq, cq, q, duq, dvq, dcq, dq;
   DATA32 c1, c2;
} Evas_Map_Span_Run;

/* Draws as many whole groups of pixels as fit in w and returns that count,
 * leaving the rest to the caller. */
typedef int (*Evas_Map_Span_Func)(DATA32 *d, int w, const Evas_Map_Span_Run *run);

/* Indexed by [smooth][shade]: flat spans, then perspective ones.
 *
 * Flat spans of the scanline loops never start before the source. Those of
 * the anti-aliased triangles may, by a hair at their edges, and take their
 * blending weights from the limited position: inexact, by shade only, for
 * smooth ones. */
typedef struct _Evas_Map_Span_Funcs
{
   Evas_Map_Span_Func flat[2][EVAS_MAP_SPAN_SHADE_LAST];
   Evas_Map_Span_Func persp[2][EVAS_MAP_SPAN_SHADE_LAST];
   Evas_Map_Span_Func outside[EVAS_MAP_SPAN_SHADE_LAST];
} Evas_Map_Span_Funcs;

extern const Evas_Map_Span_Funcs evas_common_map_span_sse3;
extern const Evas_Map_Span_Funcs evas_common_map_span_avx2;

#endif
