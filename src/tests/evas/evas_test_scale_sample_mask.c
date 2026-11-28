/* The software sample scaler clamps the area it draws to the mask it was
 * given. Moving the left or top edge of that area has to move the source and
 * destination pointers along with it and shrink the span by the same amount,
 * or the masked pixels land at the unclamped origin and the mask rows are read
 * past their end.
 *
 * This draws through evas_common_scale_rgba_in_to_out_clip_sample() with a
 * mask that only partly covers the clip, unscaled and scaled, and checks every
 * destination pixel against what the mask allows. It needs the internal
 * draw context and image structures, so it is its own program. */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>

#include <Evas.h>

#include "evas_common_private.h"

#define DST_W 16
#define DST_H 16

typedef struct
{
   const char *name;
   int src_w, src_h;          /* source image, drawn over the whole dst */
   int clip_x, clip_y, clip_w, clip_h;
   int mask_x, mask_y, mask_w, mask_h;
} Test_Case;

static const Test_Case cases[] = {
   /* clip larger than the mask on every side */
   { "unscaled, mask inside clip", DST_W, DST_H, 0, 0, 16, 16, 4, 4, 8, 8 },
   /* clip starts before the mask but ends inside it: the span must shrink */
   { "unscaled, clip over top-left", DST_W, DST_H, 0, 0, 10, 10, 4, 4, 8, 8 },
   /* clip starts inside the mask and ends after it */
   { "unscaled, clip over bottom-right", DST_W, DST_H, 6, 6, 10, 10, 4, 4, 8, 8 },
   /* no overlap at all: nothing may be drawn */
   { "unscaled, mask outside clip", DST_W, DST_H, 0, 0, 8, 8, 12, 12, 4, 4 },
   { "scaled, mask inside clip", 8, 8, 0, 0, 16, 16, 4, 4, 8, 8 },
   { "scaled, clip over top-left", 8, 8, 0, 0, 10, 10, 4, 4, 8, 8 },
   { "scaled, clip over bottom-right", 8, 8, 6, 6, 10, 10, 4, 4, 8, 8 },
   { "scaled, mask outside clip", 8, 8, 0, 0, 8, 8, 12, 12, 4, 4 },
};

static RGBA_Image *
_image_new(int w, int h, Eina_Bool alpha8)
{
   RGBA_Image *im = calloc(1, sizeof(RGBA_Image));

   im->cache_entry.w = w;
   im->cache_entry.h = h;
   im->cache_entry.flags.alpha = EINA_TRUE;
   if (alpha8)
     {
        im->cache_entry.space = EVAS_COLORSPACE_GRY8;
        /* exactly sized, so a read past the last row leaves the allocation */
        im->image.data8 = malloc(w * h);
     }
   else
     im->image.data = malloc(w * h * sizeof(DATA32));
   return im;
}

static void
_image_free(RGBA_Image *im)
{
   free(im->image.data);
   free(im);
}

/* opaque, and different for every source pixel, so a shifted source shows */
static DATA32
_src_pixel(int x, int y)
{
   return 0xff000000 | ((DATA32)(x + 1) << 16) | ((DATA32)(y + 1) << 8) | 0x80;
}

/* not symmetric in x and y, so a transposed or shifted mask shows */
static DATA8
_mask_value(int mx, int my)
{
   return (((mx / 2) + my) & 1) ? 255 : 0;
}

static int
_run(const Test_Case *tc)
{
   RGBA_Image *src, *dst, *mask;
   RGBA_Draw_Context *dc;
   int x, y, errors = 0;

   src = _image_new(tc->src_w, tc->src_h, EINA_FALSE);
   dst = _image_new(DST_W, DST_H, EINA_FALSE);
   mask = _image_new(tc->mask_w, tc->mask_h, EINA_TRUE);

   for (y = 0; y < tc->src_h; y++)
     for (x = 0; x < tc->src_w; x++)
       src->image.data[y * tc->src_w + x] = _src_pixel(x, y);
   for (y = 0; y < DST_H; y++)
     for (x = 0; x < DST_W; x++)
       dst->image.data[y * DST_W + x] = 0;
   for (y = 0; y < tc->mask_h; y++)
     for (x = 0; x < tc->mask_w; x++)
       mask->image.data8[y * tc->mask_w + x] = _mask_value(x, y);

   dc = evas_common_draw_context_new();
   evas_common_draw_context_set_clip(dc, tc->clip_x, tc->clip_y,
                                     tc->clip_w, tc->clip_h);
   dc->clip.mask = mask;
   dc->clip.mask_x = tc->mask_x;
   dc->clip.mask_y = tc->mask_y;

   evas_common_scale_rgba_in_to_out_clip_sample(src, dst, dc,
                                                0, 0, tc->src_w, tc->src_h,
                                                0, 0, DST_W, DST_H);

   for (y = 0; y < DST_H; y++)
     for (x = 0; x < DST_W; x++)
       {
          DATA32 expected = 0, got = dst->image.data[y * DST_W + x];
          int mx = x - tc->mask_x, my = y - tc->mask_y;

          if ((x >= tc->clip_x) && (x < tc->clip_x + tc->clip_w) &&
              (y >= tc->clip_y) && (y < tc->clip_y + tc->clip_h) &&
              (mx >= 0) && (mx < tc->mask_w) &&
              (my >= 0) && (my < tc->mask_h) &&
              _mask_value(mx, my))
            expected = _src_pixel((x * tc->src_w) / DST_W,
                                  (y * tc->src_h) / DST_H);

          if (got != expected)
            {
               if (errors < 4)
                 fprintf(stderr, "%s: pixel %d,%d is %08x, expected %08x\n",
                         tc->name, x, y, got, expected);
               errors++;
            }
       }

   if (errors)
     fprintf(stderr, "%s: %d wrong pixels\n", tc->name, errors);

   dc->clip.mask = NULL;
   evas_common_draw_context_free(dc);
   _image_free(mask);
   _image_free(dst);
   _image_free(src);
   return errors;
}

int
main(void)
{
   unsigned int i;
   int failed = 0;

   evas_init();
   for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++)
     if (_run(&cases[i])) failed++;
   evas_shutdown();

   return failed ? 1 : 0;
}
