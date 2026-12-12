#include "../../modules/evas/engines/drm/evas_engine.h"
#include "evas_suite.h"

int _evas_engine_drm_log_dom;

static unsigned int flips;

static int
_test_fb_flip(Ecore_Drm2_Fb *fb EINA_UNUSED, Ecore_Drm2_Output *output EINA_UNUSED)
{
   flips++;
   return 0;
}

static Ecore_Drm2_Plane *
_test_plane_assign(Ecore_Drm2_Output *output EINA_UNUSED, Ecore_Drm2_Fb *fb EINA_UNUSED,
                   int x EINA_UNUSED, int y EINA_UNUSED)
{
   return NULL;
}

#define ecore_drm2_fb_flip _test_fb_flip
#define ecore_drm2_plane_assign _test_plane_assign
#include "../../modules/evas/engines/drm/evas_outbuf.c"
#undef ecore_drm2_plane_assign
#undef ecore_drm2_fb_flip

EFL_START_TEST(evas_test_drm_async_swap)
{
   Outbuf ob = { 0 };
   Outbuf_Fb draw = { 0 };

   flips = 0;
   ob.w = ob.h = 16;
   ob.priv.draw = &draw;

   ck_assert_ptr_nonnull(eng_drm_outbuf_update_region_new(&ob, 0, 0, 16, 16,
                                                          NULL, NULL, NULL, NULL));
   eng_drm_outbuf_flush(&ob, NULL, NULL, EVAS_RENDER_MODE_ASYNC_END);
   ck_assert_uint_eq(flips, 0);
   evas_async_events_process();
   ck_assert_uint_eq(flips, 1);

   ck_assert_ptr_nonnull(eng_drm_outbuf_update_region_new(&ob, 0, 0, 16, 16,
                                                          NULL, NULL, NULL, NULL));
   eng_drm_outbuf_flush(&ob, NULL, NULL, EVAS_RENDER_MODE_SYNC);
   ck_assert_uint_eq(flips, 2);
   free(ob.priv.rects);
}
EFL_END_TEST

void
evas_test_drm(TCase *tc)
{
   tcase_add_test(tc, evas_test_drm_async_swap);
}
