#ifndef _EVAS_SUITE_H
#define _EVAS_SUITE_H

#include <check.h>
#include "../efl_check.h"
void evas_test_init(TCase *tc);
void evas_test_focus(TCase *tc);
void evas_test_new(TCase *tc);
void evas_test_object(TCase *tc);
void evas_test_textblock(TCase *tc);
void evas_test_textgrid(TCase *tc);
void evas_test_textgrid_api(TCase *tc);
void evas_test_text(TCase *tc);
void evas_test_font_source_file(TCase *tc);
void evas_test_callbacks(TCase *tc);
void evas_test_render_engines(TCase *tc);
void evas_test_vg(TCase *tc);
void evas_test_filters(TCase *tc);
void evas_test_image_object(TCase *tc);
void evas_test_image_buffer_scale(TCase *tc);
void evas_test_buffer_region(TCase *tc);
void evas_test_buffer_damage(TCase *tc);
void evas_test_image_object2(TCase *tc);
void evas_test_mask(TCase *tc);
void evas_test_evasgl(TCase *tc);
void evas_test_object_smart(TCase *tc);
void evas_test_events(TCase *tc);
void evas_test_gesture(TCase *tc);
void efl_test_canvas_animation(TCase *tc);
void evas_test_map(TCase *tc);
void evas_test_premul(TCase *tc);
void evas_test_render_async(TCase *tc);
void evas_test_fork(TCase *tc);
void evas_test_scalecache(TCase *tc);
#ifdef HAVE_NATIVE_ORIENT_TEST
void evas_test_native_orient(TCase *tc);
#endif

void evas_test_drm(TCase *tc);
void evas_test_gl_drm(TCase *tc);
void evas_test_gl_drm_device(TCase *tc);
void evas_test_gfx_path(TCase *tc);

#endif /* _EVAS_SUITE_H */
