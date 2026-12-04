#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifdef BUILD_ENGINE_BUFFER

#include <stdlib.h>
#include <string.h>

#include <Eina.h>
#include <Evas.h>
#include <Evas_Engine_Buffer.h>

#include "evas_suite.h"

/* A buffer canvas without a switch_buffer callback draws into the same
 * memory every frame, so what was drawn before is still there and only the
 * changed area has to be redrawn. The areas evas_render_updates() returns
 * are what a remote desktop encoder gets to look at, so they have to cover
 * the change and not be the whole canvas.
 *
 * Every test builds the scene a second time in a fresh canvas that renders
 * it in one frame, and compares the two buffers byte for byte. */
#define CANVAS_W 200
#define CANVAS_H 120

#define MOVER_W 16
#define MOVER_H 16
#define MOVER_X 20
#define MOVER_Y 80
#define MOVER_NEW_X 150
#define MOVER_NEW_Y 90

/* A pixel nothing draws on, used to see whether it is redrawn */
#define SENTINEL_X (CANVAS_W - 1)
#define SENTINEL_Y 2

typedef struct _Damage_Canvas Damage_Canvas;
typedef struct _Damage_Variant Damage_Variant;

struct _Damage_Canvas
{
   Evas          *e;
   Evas_Object   *mover;
   unsigned char *pixels;
   int            w;
   int            h;
   int            row_bytes;
};

struct _Damage_Variant
{
   int       depth_type;
   int       bytes_per_pixel;
   int       row_padding;
   Eina_Bool alpha : 1;
};

static const Damage_Variant _argb32 = { EVAS_ENGINE_BUFFER_DEPTH_ARGB32, 4, 0, EINA_TRUE };
static const Damage_Variant _rgb32 = { EVAS_ENGINE_BUFFER_DEPTH_RGB32, 4, 0, EINA_FALSE };
static const Damage_Variant _rgb32_padded = { EVAS_ENGINE_BUFFER_DEPTH_RGB32, 4, 12, EINA_FALSE };
static const Damage_Variant _rgb24 = { EVAS_ENGINE_BUFFER_DEPTH_RGB24, 3, 0, EINA_FALSE };
static const Damage_Variant _bgr24_padded = { EVAS_ENGINE_BUFFER_DEPTH_BGR24, 3, 7, EINA_FALSE };
static const Damage_Variant _bgra32 = { EVAS_ENGINE_BUFFER_DEPTH_BGRA32, 4, 0, EINA_FALSE };

static void
_buffer_attach(Damage_Canvas *dc, const Damage_Variant *variant, int w, int h)
{
   Evas_Engine_Info_Buffer *einfo;

   dc->w = w;
   dc->h = h;
   dc->row_bytes = (w * variant->bytes_per_pixel) + variant->row_padding;
   dc->pixels = malloc(dc->row_bytes * h);
   fail_if(!dc->pixels);
   /* what a fresh buffer holds is up to the caller; make it recognisable */
   memset(dc->pixels, 0x5a, dc->row_bytes * h);

   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(dc->e);
   fail_if(!einfo);
   einfo->info.depth_type = variant->depth_type;
   einfo->info.dest_buffer = dc->pixels;
   einfo->info.dest_buffer_row_bytes = dc->row_bytes;
   einfo->info.use_color_key = 0;
   einfo->info.alpha_threshold = 0;
   einfo->info.func.new_update_region = NULL;
   einfo->info.func.free_update_region = NULL;
   einfo->info.func.switch_buffer = NULL;
   fail_if(!evas_engine_info_set(dc->e, (Evas_Engine_Info *)einfo));
}

static void
_scene_populate(Damage_Canvas *dc, const Damage_Variant *variant,
                int mover_x, int mover_y, int mover_color)
{
   Evas_Object *o;

   if (!variant->alpha)
     {
        o = evas_object_rectangle_add(dc->e);
        evas_object_color_set(o, 30, 60, 90, 255);
        evas_object_move(o, 0, 0);
        evas_object_resize(o, dc->w, dc->h);
        evas_object_show(o);
     }

   o = evas_object_rectangle_add(dc->e);
   evas_object_color_set(o, 200, 30, 10, 255);
   evas_object_move(o, 10, 10);
   evas_object_resize(o, 40, 40);
   evas_object_show(o);

   o = evas_object_rectangle_add(dc->e);
   evas_object_color_set(o, 0, 100, 0, 100);
   evas_object_move(o, 100, 50);
   evas_object_resize(o, 60, 30);
   evas_object_show(o);

   dc->mover = evas_object_rectangle_add(dc->e);
   evas_object_color_set(dc->mover, 0, 0, mover_color, mover_color);
   evas_object_move(dc->mover, mover_x, mover_y);
   evas_object_resize(dc->mover, MOVER_W, MOVER_H);
   evas_object_show(dc->mover);
}

static void
_canvas_new(Damage_Canvas *dc, const Damage_Variant *variant,
            int mover_x, int mover_y, int mover_color)
{
   int method;

   memset(dc, 0, sizeof(*dc));
   method = evas_render_method_lookup("buffer");
   fail_if(method <= 0);
   dc->e = evas_new();
   fail_if(!dc->e);
   evas_output_method_set(dc->e, method);
   evas_output_size_set(dc->e, CANVAS_W, CANVAS_H);
   evas_output_viewport_set(dc->e, 0, 0, CANVAS_W, CANVAS_H);
   _buffer_attach(dc, variant, CANVAS_W, CANVAS_H);
   _scene_populate(dc, variant, mover_x, mover_y, mover_color);
}

static void
_canvas_free(Damage_Canvas *dc)
{
   evas_free(dc->e);
   free(dc->pixels);
}

static int
_updates_area(const Eina_List *updates)
{
   const Eina_List *l;
   const Eina_Rectangle *r;
   int area = 0;

   EINA_LIST_FOREACH(updates, l, r)
     area += r->w * r->h;
   return area;
}

static Eina_Bool
_updates_cover(const Eina_List *updates, int x, int y, int w, int h)
{
   int px, py;

   for (py = y; py < y + h; py++)
     for (px = x; px < x + w; px++)
       {
          const Eina_List *l;
          const Eina_Rectangle *r;
          Eina_Bool covered = EINA_FALSE;

          EINA_LIST_FOREACH(updates, l, r)
            if ((px >= r->x) && (px < r->x + r->w) &&
                (py >= r->y) && (py < r->y + r->h))
              {
                 covered = EINA_TRUE;
                 break;
              }
          if (!covered) return EINA_FALSE;
       }
   return EINA_TRUE;
}

static Eina_Bool
_updates_touch(const Eina_List *updates, int x, int y)
{
   return _updates_cover(updates, x, y, 1, 1);
}

/* Compare the visible pixels only: what sits in the row padding is nobody's
 * business. */
static void
_buffers_same(const Damage_Canvas *a, const Damage_Canvas *b,
              const Damage_Variant *variant)
{
   int y;

   ck_assert_int_eq(a->w, b->w);
   ck_assert_int_eq(a->h, b->h);
   for (y = 0; y < a->h; y++)
     {
        const unsigned char *ra = a->pixels + (y * a->row_bytes);
        const unsigned char *rb = b->pixels + (y * b->row_bytes);
        int x;

        for (x = 0; x < a->w * variant->bytes_per_pixel; x++)
          if (ra[x] != rb[x])
            ck_abort_msg("pixel byte %d,%d differs: %02x instead of %02x",
                         x, y, ra[x], rb[x]);
     }
}

/* The first frame draws everything; after that moving and recoloring the
 * small rectangle must redraw about that and keep the rest of the buffer. */
static void
_partial_update_check(const Damage_Variant *variant)
{
   Damage_Canvas dc, ref;
   Eina_List *updates;
   unsigned char *sentinel;
   unsigned char sentinel_before[4];

   _canvas_new(&dc, variant, MOVER_X, MOVER_Y, 255);

   updates = evas_render_updates(dc.e);
   ck_assert_int_eq(eina_list_count(updates), 1);
   fail_unless(_updates_cover(updates, 0, 0, CANVAS_W, CANVAS_H));
   evas_render_updates_free(updates);

   /* Nothing redraws this pixel when only the rectangle changes. A marker
    * left in it shows whether the frame touched it. */
   sentinel = dc.pixels + (SENTINEL_Y * dc.row_bytes) +
     (SENTINEL_X * variant->bytes_per_pixel);
   memcpy(sentinel_before, sentinel, variant->bytes_per_pixel);
   memset(sentinel, 0xc3, variant->bytes_per_pixel);

   evas_object_move(dc.mover, MOVER_NEW_X, MOVER_NEW_Y);
   evas_object_color_set(dc.mover, 0, 0, 128, 128);
   updates = evas_render_updates(dc.e);

   fail_unless(_updates_cover(updates, MOVER_X, MOVER_Y, MOVER_W, MOVER_H));
   fail_unless(_updates_cover(updates, MOVER_NEW_X, MOVER_NEW_Y,
                              MOVER_W, MOVER_H));
   fail_if(_updates_touch(updates, SENTINEL_X, SENTINEL_Y));
   fail_unless(_updates_area(updates) < (CANVAS_W * CANVAS_H) / 4);
   evas_render_updates_free(updates);

   ck_assert_int_eq(sentinel[0], 0xc3);
   memcpy(sentinel, sentinel_before, variant->bytes_per_pixel);

   _canvas_new(&ref, variant, MOVER_NEW_X, MOVER_NEW_Y, 128);
   updates = evas_render_updates(ref.e);
   evas_render_updates_free(updates);
   _buffers_same(&dc, &ref, variant);

   /* A frame with nothing to draw stays that way */
   updates = evas_render_updates(dc.e);
   ck_assert_int_eq(eina_list_count(updates), 0);
   evas_render_updates_free(updates);

   _canvas_free(&ref);
   _canvas_free(&dc);
}

EFL_START_TEST(evas_buffer_damage_argb32)
{
   _partial_update_check(&_argb32);
}
EFL_END_TEST

EFL_START_TEST(evas_buffer_damage_rgb32)
{
   _partial_update_check(&_rgb32);
}
EFL_END_TEST

EFL_START_TEST(evas_buffer_damage_bgra32)
{
   _partial_update_check(&_bgra32);
}
EFL_END_TEST

/* The row is wider than the canvas, so the engine cannot draw in place and
 * copies each region. The copy has to land at the region's column. */
EFL_START_TEST(evas_buffer_damage_rgb32_padded)
{
   _partial_update_check(&_rgb32_padded);
}
EFL_END_TEST

EFL_START_TEST(evas_buffer_damage_rgb24)
{
   _partial_update_check(&_rgb24);
}
EFL_END_TEST

EFL_START_TEST(evas_buffer_damage_bgr24_padded)
{
   _partial_update_check(&_bgr24_padded);
}
EFL_END_TEST

/* The engine API has no user data for the region callbacks, so the buffer
 * they hand out is a global of the test. */
static unsigned char *_region_pixels;
static int _region_row_bytes;
static int _region_requests;
static int _region_released;
static int _region_area;

static void *
_region_new(int x, int y, int w, int h, int *row_bytes)
{
   _region_requests++;
   _region_area += w * h;
   *row_bytes = _region_row_bytes;
   return _region_pixels + (y * _region_row_bytes) + (x * 4);
}

static void
_region_free(int x EINA_UNUSED, int y EINA_UNUSED, int w EINA_UNUSED,
             int h EINA_UNUSED, void *region EINA_UNUSED)
{
   _region_released++;
}

/* The caller hands out the memory of each region. It has to be asked for the
 * changed region only, and be given the pixels of that region. */
EFL_START_TEST(evas_buffer_damage_update_region_callbacks)
{
   Damage_Canvas dc, ref;
   Evas_Engine_Info_Buffer *einfo;
   Eina_List *updates;

   _canvas_new(&dc, &_rgb32_padded, MOVER_X, MOVER_Y, 255);
   _region_pixels = dc.pixels;
   _region_row_bytes = dc.row_bytes;
   einfo = (Evas_Engine_Info_Buffer *)evas_engine_info_get(dc.e);
   fail_if(!einfo);
   einfo->info.func.new_update_region = _region_new;
   einfo->info.func.free_update_region = _region_free;
   fail_if(!evas_engine_info_set(dc.e, (Evas_Engine_Info *)einfo));

   updates = evas_render_updates(dc.e);
   evas_render_updates_free(updates);
   ck_assert_int_eq(_region_requests, _region_released);

   _region_requests = 0;
   _region_released = 0;
   _region_area = 0;
   evas_object_move(dc.mover, MOVER_NEW_X, MOVER_NEW_Y);
   evas_object_color_set(dc.mover, 0, 0, 128, 128);
   updates = evas_render_updates(dc.e);
   evas_render_updates_free(updates);
   fail_unless(_region_requests > 0);
   ck_assert_int_eq(_region_requests, _region_released);
   fail_unless(_region_area < (CANVAS_W * CANVAS_H) / 4);

   _canvas_new(&ref, &_rgb32_padded, MOVER_NEW_X, MOVER_NEW_Y, 128);
   updates = evas_render_updates(ref.e);
   evas_render_updates_free(updates);
   _buffers_same(&dc, &ref, &_rgb32_padded);

   _canvas_free(&ref);
   _canvas_free(&dc);
}
EFL_END_TEST

/* A new destination buffer holds nothing of what was drawn before, so the
 * next frame has to be a whole one. */
static void
_destination_change_check(const Damage_Variant *variant)
{
   Damage_Canvas dc, ref;
   Eina_List *updates;
   unsigned char *old_pixels;

   _canvas_new(&dc, variant, MOVER_X, MOVER_Y, 255);
   updates = evas_render_updates(dc.e);
   evas_render_updates_free(updates);

   old_pixels = dc.pixels;
   _buffer_attach(&dc, variant, CANVAS_W, CANVAS_H);
   free(old_pixels);
   evas_object_move(dc.mover, MOVER_NEW_X, MOVER_NEW_Y);
   updates = evas_render_updates(dc.e);
   fail_unless(_updates_cover(updates, 0, 0, CANVAS_W, CANVAS_H));
   evas_render_updates_free(updates);

   _canvas_new(&ref, variant, MOVER_NEW_X, MOVER_NEW_Y, 255);
   updates = evas_render_updates(ref.e);
   evas_render_updates_free(updates);
   _buffers_same(&dc, &ref, variant);
   _canvas_free(&ref);

   /* and from there on only what changes is drawn again */
   evas_object_move(dc.mover, MOVER_X, MOVER_Y);
   updates = evas_render_updates(dc.e);
   fail_unless(_updates_area(updates) < (CANVAS_W * CANVAS_H) / 4);
   evas_render_updates_free(updates);
   _canvas_new(&ref, variant, MOVER_X, MOVER_Y, 255);
   updates = evas_render_updates(ref.e);
   evas_render_updates_free(updates);
   _buffers_same(&dc, &ref, variant);

   _canvas_free(&ref);
   _canvas_free(&dc);
}

EFL_START_TEST(evas_buffer_damage_destination_change_argb32)
{
   _destination_change_check(&_argb32);
}
EFL_END_TEST

EFL_START_TEST(evas_buffer_damage_destination_change_rgb24)
{
   _destination_change_check(&_rgb24);
}
EFL_END_TEST

/* A different size comes with a new buffer: one whole frame at the new size */
EFL_START_TEST(evas_buffer_damage_resize)
{
   Damage_Canvas dc, ref;
   Eina_List *updates;
   unsigned char *old_pixels;
   const int new_w = CANVAS_W + 40;
   const int new_h = CANVAS_H - 20;

   _canvas_new(&dc, &_argb32, MOVER_X, MOVER_Y, 255);
   updates = evas_render_updates(dc.e);
   evas_render_updates_free(updates);

   old_pixels = dc.pixels;
   evas_output_size_set(dc.e, new_w, new_h);
   evas_output_viewport_set(dc.e, 0, 0, new_w, new_h);
   _buffer_attach(&dc, &_argb32, new_w, new_h);
   free(old_pixels);
   updates = evas_render_updates(dc.e);
   fail_unless(_updates_cover(updates, 0, 0, new_w, new_h));
   evas_render_updates_free(updates);

   memset(&ref, 0, sizeof(ref));
   ref.e = evas_new();
   fail_if(!ref.e);
   evas_output_method_set(ref.e, evas_render_method_lookup("buffer"));
   evas_output_size_set(ref.e, new_w, new_h);
   evas_output_viewport_set(ref.e, 0, 0, new_w, new_h);
   _buffer_attach(&ref, &_argb32, new_w, new_h);
   _scene_populate(&ref, &_argb32, MOVER_X, MOVER_Y, 255);
   updates = evas_render_updates(ref.e);
   evas_render_updates_free(updates);
   _buffers_same(&dc, &ref, &_argb32);

   _canvas_free(&ref);
   _canvas_free(&dc);
}
EFL_END_TEST

/* Asking for the updates of a frame without drawing it, as the elementary
 * tests do to run their layout and events, must not make the canvas forget
 * what changes next. The frame that was not drawn leaves the buffer as it
 * was, so the next one has to erase the mover where the last real frame
 * drew it. The generic engine redraws everything after such a pass, as
 * what the pass reported reached no buffer, so the size of the update is
 * not checked here. */
EFL_START_TEST(evas_buffer_damage_after_norender_with_updates)
{
   Damage_Canvas dc, ref;
   Eina_List *updates;

   _canvas_new(&dc, &_rgb32, MOVER_X, MOVER_Y, 255);
   updates = evas_render_updates(dc.e);
   evas_render_updates_free(updates);

   evas_object_move(dc.mover, MOVER_NEW_X, MOVER_NEW_Y);
   evas_norender_with_updates(dc.e);

   evas_object_move(dc.mover, 60, 30);
   updates = evas_render_updates(dc.e);
   fail_unless(_updates_cover(updates, 60, 30, MOVER_W, MOVER_H));
   fail_unless(_updates_cover(updates, MOVER_X, MOVER_Y, MOVER_W, MOVER_H));
   evas_render_updates_free(updates);

   _canvas_new(&ref, &_rgb32, 60, 30, 255);
   updates = evas_render_updates(ref.e);
   evas_render_updates_free(updates);
   _buffers_same(&dc, &ref, &_rgb32);

   _canvas_free(&ref);
   _canvas_free(&dc);
}
EFL_END_TEST

void
evas_test_buffer_damage(TCase *tc)
{
   tcase_add_test(tc, evas_buffer_damage_argb32);
   tcase_add_test(tc, evas_buffer_damage_rgb32);
   tcase_add_test(tc, evas_buffer_damage_bgra32);
   tcase_add_test(tc, evas_buffer_damage_rgb32_padded);
   tcase_add_test(tc, evas_buffer_damage_rgb24);
   tcase_add_test(tc, evas_buffer_damage_bgr24_padded);
   tcase_add_test(tc, evas_buffer_damage_update_region_callbacks);
   tcase_add_test(tc, evas_buffer_damage_destination_change_argb32);
   tcase_add_test(tc, evas_buffer_damage_destination_change_rgb24);
   tcase_add_test(tc, evas_buffer_damage_resize);
   tcase_add_test(tc, evas_buffer_damage_after_norender_with_updates);
}

#else

void
evas_test_buffer_damage(TCase *tc EINA_UNUSED)
{
}

#endif
