/* evas_common_map_rgba_prepare() limits the source coordinates of a map to
 * the source image before cutting it into spans, u by the width and v by the
 * height. The software engine only takes that way with pipe rendering, so
 * this drives it directly; it needs the internal image and draw context
 * structures and is its own program. */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>

#include <Evas.h>

#include "evas_common_private.h"

#define DST 32

typedef struct
{
   const char *name;
   int src_w, src_h;
   int u, v;          /* bottom right source corner, may be outside */
   int dst_w, dst_h;
   Eina_Bool clip;
} Test_Case;

static const Test_Case cases[] =
{
   /* a v between the width and the height is inside a tall image */
   { "top half of a tall image", 8, 32, 8, 16, 8, 16, EINA_TRUE },
   /* and one between the height and the width is outside a wide one */
   { "v past the bottom of a wide image", 32, 8, 16, 12, 16, 8, EINA_TRUE },
   { "no clip on the draw context", 16, 16, 16, 16, 16, 16, EINA_FALSE },
};

/* different for every source pixel */
static DATA32
_src_pixel(int x, int y)
{
   return 0xff000000 | ((DATA32)(x + 1) << 16) | ((DATA32)(y + 1) << 8) | 0x80;
}

static RGBA_Image *
_image_new(int w, int h)
{
   RGBA_Image *im = calloc(1, sizeof(RGBA_Image));

   im->cache_entry.w = w;
   im->cache_entry.h = h;
   /* exactly sized, so a read past the last row leaves the allocation */
   im->image.data = calloc(w * h, sizeof(DATA32));
   return im;
}

static void
_image_free(RGBA_Image *im)
{
   free(im->image.data);
   free(im);
}

static int
_run(const Test_Case *tc)
{
   RGBA_Image *src = _image_new(tc->src_w, tc->src_h);
   RGBA_Image *dst = _image_new(DST, DST);
   RGBA_Draw_Context *dc = evas_common_draw_context_new();
   RGBA_Map *m = calloc(1, sizeof(RGBA_Map) + (3 * sizeof(RGBA_Map_Point)));
   const int corner[4][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 1 } };
   Eina_Rectangle clip = { 0, 0, DST, DST };
   int x, y, i, wrong = 0;
   /* source rows that the drawn ones map to once v is limited */
   int v_end = (tc->v > tc->src_h) ? tc->src_h : tc->v;

   for (y = 0; y < tc->src_h; y++)
     for (x = 0; x < tc->src_w; x++)
       src->image.data[(y * tc->src_w) + x] = _src_pixel(x, y);

   if (tc->clip) evas_common_draw_context_set_clip(dc, 0, 0, DST, DST);

   m->count = 4;
   for (i = 0; i < 4; i++)
     {
        RGBA_Map_Point *p = &m->pts[i];

        p->x = (corner[i][0] * tc->dst_w) << FP;
        p->y = (corner[i][1] * tc->dst_h) << FP;
        p->fx = corner[i][0] * tc->dst_w;
        p->fy = corner[i][1] * tc->dst_h;
        p->u = (corner[i][0] * tc->u) << FP;
        p->v = (corner[i][1] * tc->v) << FP;
        p->col = 0xffffffff;
     }

   if (!evas_common_map_rgba_prepare(src, dst, dc, m))
     {
        fprintf(stderr, "%s: nothing prepared\n", tc->name);
        return 1;
     }
   evas_common_map_rgba_do(&clip, src, dst, dc, m, 0, 0);

   for (y = 0; y < (tc->dst_h - 1); y++)
     for (x = 0; x < (tc->dst_w - 1); x++)
       {
          DATA32 got = dst->image.data[(y * DST) + x];
          DATA32 want = _src_pixel((x * tc->u) / tc->dst_w, (y * v_end) / tc->dst_h);

          if (got == want) continue;
          if (!wrong++)
            fprintf(stderr, "%s: at %d,%d got %08x want %08x\n",
                    tc->name, x, y, got, want);
       }
   if (wrong) fprintf(stderr, "%s: %d pixels wrong\n", tc->name, wrong);

   evas_common_map_rgba_clean(m);
   free(m);
   evas_common_draw_context_free(dc);
   _image_free(src);
   _image_free(dst);
   return !!wrong;
}

int
main(void)
{
   size_t i;
   int failed = 0;

   evas_init();
   for (i = 0; i < (sizeof(cases) / sizeof(cases[0])); i++)
     failed |= _run(&cases[i]);
   evas_shutdown();
   return failed;
}
