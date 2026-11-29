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
 * cv is the 16.16 position between the colors c1 and c2. */
typedef struct _Evas_Map_Span_Run
{
   const DATA32 *texels;
   int stride;
   int u_end, v_end;
   int u, v, ud, vd;
   int cv, cd;
   DATA32 c1, c2;
} Evas_Map_Span_Run;

/* Draws as many whole groups of pixels as fit in w and returns that count,
 * leaving the rest to the caller. */
typedef int (*Evas_Map_Span_Func)(DATA32 *d, int w, const Evas_Map_Span_Run *run);

/* Indexed by [smooth][shade]. */
extern const Evas_Map_Span_Func evas_common_map_span_sse3[2][EVAS_MAP_SPAN_SHADE_LAST];
extern const Evas_Map_Span_Func evas_common_map_span_avx2[2][EVAS_MAP_SPAN_SHADE_LAST];

#endif
