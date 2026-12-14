#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <unistd.h>

#include <Evas.h>
#include <Ecore_Evas.h>
#include <Ecore.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

#define TESTS_IMG_DIR TESTS_SRC_DIR"/images"

static const char *exts[] = {
  "png"
#ifdef BUILD_LOADER_TGA
  ,"tga"
#endif
#ifdef BUILD_LOADER_WBMP
  ,"wbmp"
#endif
#ifdef BUILD_LOADER_XPM
  ,"xpm"
#endif
#ifdef BUILD_LOADER_BMP
  ,"bmp"
#endif
#ifdef BUILD_LOADER_GIF
  ,"gif"
#endif
#ifdef BUILD_LOADER_PSD
  ,"psd"
#endif
#ifdef BUILD_LOADER_WEBP
  ,"webp"
#endif
#ifdef BUILD_LOADER_TGV
  ,"tgv"
#endif
#ifdef BUILD_LOADER_JP2K
  ,"jp2"
  ,"j2k"
#endif
/* ADD NEW FORMATS HERE
 * JPEG MUST BE LAST
 */
#ifdef BUILD_LOADER_JPEG
  ,"jpeg"
  ,"jpg"
#endif
#ifdef BUILD_LOADER_HEIF
  ,"heif"
  ,"heic"
//   ,"avif"
#endif
};

EFL_START_TEST(evas_object_image_missing_file_error)
{
   Evas *e = _setup_evas();
   Evas_Object *o = evas_object_image_add(e);

   evas_object_image_file_set(o, "/nonexistent/missing.png", NULL);
   ck_assert_int_eq(evas_object_image_load_error_get(o), EVAS_LOAD_ERROR_DOES_NOT_EXIST);

   evas_object_image_file_set(o, TESTS_IMG_DIR "/Light-50.png", NULL);
   ck_assert_int_eq(evas_object_image_load_error_get(o), EVAS_LOAD_ERROR_NONE);

   evas_object_image_file_set(o, "/nonexistent/missing.png", NULL);
   ck_assert_int_eq(evas_object_image_load_error_get(o), EVAS_LOAD_ERROR_DOES_NOT_EXIST);

   evas_object_image_file_set(o, TESTS_IMG_DIR "/Light-50.png", NULL);
   ck_assert_int_eq(evas_object_image_load_error_get(o), EVAS_LOAD_ERROR_NONE);

   evas_object_del(o);
}
EFL_END_TEST

EFL_START_TEST(evas_canvas_image_missing_file_error)
{
   Evas *e = _setup_evas();
   Evas_Object *o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);

   ck_assert_int_eq(efl_file_simple_load(o, "/nonexistent/missing.png", NULL), EINA_FALSE);
   ck_assert_int_eq(efl_gfx_image_load_error_get(o), EFL_GFX_IMAGE_LOAD_ERROR_DOES_NOT_EXIST);

   ck_assert_int_eq(efl_file_simple_load(o, TESTS_IMG_DIR "/Light-50.png", NULL), EINA_TRUE);
   ck_assert_int_eq(efl_gfx_image_load_error_get(o), EFL_GFX_IMAGE_LOAD_ERROR_NONE);

   ck_assert_int_eq(efl_file_simple_load(o, "/nonexistent/missing.png", NULL), EINA_FALSE);
   ck_assert_int_eq(efl_gfx_image_load_error_get(o), EFL_GFX_IMAGE_LOAD_ERROR_DOES_NOT_EXIST);

   ck_assert_int_eq(efl_file_simple_load(o, TESTS_IMG_DIR "/Light-50.png", NULL), EINA_TRUE);
   ck_assert_int_eq(efl_gfx_image_load_error_get(o), EFL_GFX_IMAGE_LOAD_ERROR_NONE);

   efl_del(o);
}
EFL_END_TEST

EFL_START_TEST(evas_canvas_image_file_set_error)
{
   Evas *e = _setup_evas();
   Evas_Object *o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);

   /* setting a file is enough, nothing here asks for it to be loaded */
   fail_if(efl_file_set(o, "/nonexistent/missing.png") == 0);
   ck_assert_int_eq(efl_gfx_image_load_error_get(o), EFL_GFX_IMAGE_LOAD_ERROR_DOES_NOT_EXIST);

   efl_del(o);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_loader)
{
   Evas *e = _setup_evas();
   Evas_Object *o;
   Eina_Iterator *it;
   const Eina_File_Direct_Info *file;

   o = evas_object_image_add(e);

   it = eina_file_direct_ls(TESTS_IMG_DIR);
   EINA_ITERATOR_FOREACH(it, file)
     {
        Eina_Bool found = EINA_FALSE;
        unsigned int i;
        int w, h;

        for (i = 0; i < (sizeof (exts) / sizeof (exts[0])); i++)
          if (!strcasecmp(file->path + file->path_length - strlen(exts[i]),
                          exts[i]))
            {
               found = EINA_TRUE;
               break;
            }

        if (!found) continue;

        evas_object_image_file_set(o, file->path, NULL);
        fail_if(evas_object_image_load_error_get(o) != EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(o, &w, &h);
        fail_if(w == 0 || h == 0);
     }
   eina_iterator_free(it);

   evas_object_del(o);

   evas_free(e);
}
EFL_END_TEST

typedef struct _Orientation_Test_Res Orientation_Test_Res;
struct _Orientation_Test_Res {
   const char *img;
   const char *desc;
   Evas_Image_Orient orient;
   int (*compare_func)(const uint32_t *d1, const uint32_t *d2, int w2, int h2);
};

typedef struct _orient_Test {
   Evas_Image_Orient orient;
   const char *desc;
   int (*compare_func)(const uint32_t *d1, const uint32_t *d2, int w2, int h2);
} Orient_Test;

static int _compare_img(const uint32_t *d1, const uint32_t *d2, int w2, int h2)
{
   return memcmp(d1, d2, w2 * h2 * 4);
}

static int _compare_img_90(const uint32_t *d1, const uint32_t *d2, int w2, int h2)
{
   int x, y;
   int r;

   for (x = w2 - 1; x >= 0; x--)
     {
        for (y = 0; y < h2; y++)
          {
             r = *d1 - *(d2 + x + y * w2);
             if (r != 0) return r;
             d1++;
          }
     }

   return 0;
}

static int _compare_img_180(const uint32_t *d1, const uint32_t *d2, int w2, int h2)
{
   int x, y;
   int r;

   for (y = h2 - 1; y >= 0; y--)
     {
        for (x = w2 - 1; x >= 0; x--)
          {
             r = *d1 - *(d2 + x + y * w2);
             if (r != 0) return r;
             d1++;
          }
     }

   return 0;
}

static int _compare_img_270(const uint32_t *d1, const uint32_t *d2, int w2, int h2)
{
   int x, y;
   int r;

   for (x = 0; x < w2; x++)
     {
        for (y = h2 - 1; y >= 0; y--)
          {
             r = *d1 - *(d2 + x + y * w2);
             if (r != 0) return r;
             d1++;
          }
     }

   return 0;
}

static int _compare_img_flip_h(const uint32_t *d1, const uint32_t *d2, int w2, int h2)
{
   int x, y;
   int r;

   for (y = 0; y < h2; y++)
     {
        for (x = w2 - 1; x >= 0; x--)
          {
             r = *d1 - *(d2 + x + y * w2);
             if (r != 0) return r;
             d1++;
          }
     }

   return 0;
}

static int _compare_img_flip_v(const uint32_t *d1, const uint32_t *d2, int w2, int h2)
{
   int x, y;
   int r;

   for (y = h2 - 1; y >= 0; y--)
     {
        for (x = 0; x < w2; x++)
          {
             r = *d1 - *(d2 + x + y * w2);
             if (r != 0) return r;
             d1++;
          }
     }

   return 0;
}

static int _compare_img_transpose(const uint32_t *d1, const uint32_t *d2, int w2, int h2)
{
   int x, y;
   int r;

   for (x = 0; x < w2; x++)
     {
        for (y = 0; y < h2; y++)
          {
             r = *d1 - *(d2 + x + y * w2);
             if (r != 0) return r;
             d1++;
          }
     }

   return 0;
}

static int _compare_img_transverse(const uint32_t *d1, const uint32_t *d2, int w2, int h2)
{
   int x, y;
   int r;

   for (x = w2 - 1; x >= 0; x--)
     {
        for (y = h2 - 1; y >= 0; y--)
          {
             r = *d1 - *(d2 + x + y * w2);
             if (r != 0) return r;
             d1++;
          }
     }

   return 0;
}

EFL_START_TEST(evas_object_image_loader_orientation)
{
   Evas *e = _setup_evas();
   Evas_Object *orig, *rot;
   static const Orientation_Test_Res res[] = {
     { TESTS_IMG_DIR"/Light_exif.jpg", "Original", EVAS_IMAGE_ORIENT_NONE, _compare_img },
     { TESTS_IMG_DIR"/Light_exif_flip_h.jpg", "Flip horizontally", EVAS_IMAGE_FLIP_HORIZONTAL, _compare_img_flip_h },
     { TESTS_IMG_DIR"/Light_exif_180.jpg", "Rotate 180° CW", EVAS_IMAGE_ORIENT_180, _compare_img_180 },
     { TESTS_IMG_DIR"/Light_exif_flip_v.jpg", "Flip vertically", EVAS_IMAGE_FLIP_VERTICAL, _compare_img_flip_v },
     { TESTS_IMG_DIR"/Light_exif_transpose.jpg", "Transpose", EVAS_IMAGE_FLIP_TRANSPOSE, _compare_img_transpose },
     { TESTS_IMG_DIR"/Light_exif_90.jpg", "Rotate 90° CW", EVAS_IMAGE_ORIENT_90, _compare_img_90 },
     { TESTS_IMG_DIR"/Light_exif_transverse.jpg", "Transverse", EVAS_IMAGE_FLIP_TRANSVERSE, _compare_img_transverse },
     { TESTS_IMG_DIR"/Light_exif_270.jpg", "Rotate 90° CCW", EVAS_IMAGE_ORIENT_270, _compare_img_270 },
     { NULL, NULL, EVAS_IMAGE_ORIENT_NONE, NULL }
   };
   int w, h, r_w, r_h;
   const uint32_t *d, *r_d;
   int i;

   orig = evas_object_image_add(e);
   evas_object_image_file_set(orig, TESTS_IMG_DIR"/Light.jpg", NULL);
   fail_if(evas_object_image_load_error_get(orig) != EVAS_LOAD_ERROR_NONE);
   evas_object_image_size_get(orig, &w, &h);
   fail_if(w == 0 || h == 0);
   d = evas_object_image_data_get(orig, EINA_FALSE);

   rot = evas_object_image_add(e);
   evas_object_image_load_orientation_set(rot, EINA_TRUE);

   for (i = 0; res[i].img; i++)
     {
        evas_object_image_file_set(rot, res[i].img, NULL);
        fail_if(evas_object_image_load_error_get(rot) != EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(rot, &r_w, &r_h);
        fail_if(w * h != r_w * r_h);

        r_d = evas_object_image_data_get(rot, EINA_FALSE);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        fail_if(res[i].compare_func(d, r_d, r_w, r_h),
                "Image orientation test failed: exif orientation flag: %s\n", res[i].desc);
#pragma GCC diagnostic pop
     }

   evas_object_del(orig);
   evas_object_del(rot);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_orient)
{
   Evas *e = _setup_evas();
   Evas_Object *orig;
   Orient_Test res[] = {
       {EVAS_IMAGE_ORIENT_0, "Original", _compare_img},
       {EVAS_IMAGE_FLIP_HORIZONTAL, "Flip horizontally", _compare_img_flip_h},
       {EVAS_IMAGE_ORIENT_180, "Rotate 180° CW", _compare_img_180},
       {EVAS_IMAGE_FLIP_VERTICAL, "Flip vertically", _compare_img_flip_v},
       {EVAS_IMAGE_FLIP_TRANSPOSE, "Transpose", _compare_img_transpose},
       {EVAS_IMAGE_ORIENT_90, "Rotate 90° CW", _compare_img_90},
       {EVAS_IMAGE_FLIP_TRANSVERSE, "Transverse", _compare_img_transverse},
       {EVAS_IMAGE_ORIENT_270, "Rotate 90° CCW", _compare_img_270},
       {0, NULL, NULL}
   };
   int w, h, r_w, r_h;
   uint32_t *d, *r_d;
   int i;

   orig = evas_object_image_add(e);
   evas_object_image_file_set(orig, TESTS_IMG_DIR"/Light.jpg", NULL);
   fail_if(evas_object_image_load_error_get(orig) != EVAS_LOAD_ERROR_NONE);
   evas_object_image_size_get(orig, &w, &h);
   fail_if(w == 0 || h == 0);

   d = malloc(w * h * 4);
   fail_if(!d);
   r_d = evas_object_image_data_get(orig, EINA_FALSE);
   memcpy(d, r_d, w * h * 4);

   for (i = 0; res[i].desc; i++)
     {
        evas_object_image_orient_set(orig, res[i].orient);
        fail_if(evas_object_image_orient_get(orig) != res[i].orient);
        evas_object_image_size_get(orig, &r_w, &r_h);
        fail_if(w * h != r_w * r_h);

        r_d = evas_object_image_data_get(orig, EINA_FALSE);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        fail_if(res[i].compare_func(d, r_d, r_w, r_h),
                "Image orientation test failed: orient flag: %s\n", res[i].desc);
#pragma GCC diagnostic pop
     }

   evas_object_del(orig);

   evas_free(e);
}
EFL_END_TEST

#define ORIENT_TL 0xffff0000
#define ORIENT_TR 0xff00ff00
#define ORIENT_BL 0xff0000ff
#define ORIENT_BR 0xffffff00

static unsigned int *
_orient_quadrants_new(int w, int h)
{
   unsigned int *data = malloc(w * h * 4);
   int x, y;

   fail_if(!data);
   for (y = 0; y < h; y++)
     for (x = 0; x < w; x++)
       {
          if (y < (h / 2))
            data[(y * w) + x] = (x < (w / 2)) ? ORIENT_TL : ORIENT_TR;
          else
            data[(y * w) + x] = (x < (w / 2)) ? ORIENT_BL : ORIENT_BR;
       }
   return data;
}

/* Hands the image a new buffer of w x h, as a compositor does for every
 * frame a client draws, and returns the rendered top-left corner. */
static unsigned int
_orient_frame_render(Ecore_Evas *ee, Evas_Object *o, int w, int h)
{
   unsigned int *data = _orient_quadrants_new(w, h);
   const unsigned int *pix;
   unsigned int tl;

   evas_object_image_size_set(o, w, h);
   evas_object_image_data_set(o, data);
   evas_object_image_data_update_add(o, 0, 0, w, h);
   ecore_evas_manual_render(ee);
   pix = ecore_evas_buffer_pixels_get(ee);
   fail_if(!pix);
   tl = pix[0];
   evas_object_image_data_set(o, NULL);
   free(data);
   return tl;
}

EFL_START_TEST(evas_object_image_orient_data_set)
{
   static const struct {
      Evas_Image_Orient orient;
      unsigned int tl;
   } tc[] = {
      { EVAS_IMAGE_ORIENT_90, ORIENT_BL },
      { EVAS_IMAGE_ORIENT_180, ORIENT_BR },
      { EVAS_IMAGE_ORIENT_270, ORIENT_TR },
      { EVAS_IMAGE_FLIP_HORIZONTAL, ORIENT_TR },
      { EVAS_IMAGE_FLIP_VERTICAL, ORIENT_BL },
      { EVAS_IMAGE_FLIP_TRANSPOSE, ORIENT_TL },
      { EVAS_IMAGE_FLIP_TRANSVERSE, ORIENT_BR },
   };
   unsigned int i, tl;
   int frame;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(tc); i++)
     {
        Ecore_Evas *ee = ecore_evas_buffer_new(8, 8);
        Evas_Object *o;

        fail_if(!ee);
        ecore_evas_show(ee);
        ecore_evas_manual_render_set(ee, EINA_TRUE);
        o = evas_object_image_add(ecore_evas_get(ee));
        evas_object_image_alpha_set(o, EINA_FALSE);
        evas_object_image_filled_set(o, EINA_TRUE);
        evas_object_resize(o, 8, 8);
        evas_object_show(o);

        for (frame = 0; frame < 2; frame++)
          {
             if (frame == 0)
               {
                  evas_object_image_size_set(o, 8, 4);
                  evas_object_image_orient_set(o, tc[i].orient);
               }
             tl = _orient_frame_render(ee, o, 8, 4);
             ck_assert_msg(tl == tc[i].tl,
                           "orient %d, frame %d: top-left was %#x, wanted %#x",
                           tc[i].orient, frame, tl, tc[i].tl);
             ck_assert_int_eq(evas_object_image_orient_get(o), tc[i].orient);
          }

        evas_object_del(o);
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

#ifdef BUILD_LOADER_TGV
EFL_START_TEST(evas_object_image_tgv_loader_data)
{
   Evas *e = _setup_evas();
   Evas_Object *obj, *ref;
   Eina_Strbuf *str;

   const char *files[] = {
     "Light-50",
     "Pic1-10",
     "Pic1-100",
     "Pic1-50",
     "Pic4-10",
     "Pic4-100",
     "Pic4-50",
     "Train-10"
   };
   unsigned int i;

   obj = evas_object_image_add(e);
   ref = evas_object_image_add(e);
   str = eina_strbuf_new();

   for (i = 0; i < sizeof (files) / sizeof (files[0]); i++)
     {
        int w, h, r_w, r_h;
        const uint32_t *d, *r_d;

        eina_strbuf_append_printf(str, "%s/%s.tgv", TESTS_IMG_DIR, files[i]);
        evas_object_image_file_set(obj, eina_strbuf_string_get(str), NULL);
        fail_if(evas_object_image_load_error_get(obj) != EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(obj, &w, &h);
        d = evas_object_image_data_get(obj, EINA_FALSE);

        eina_strbuf_reset(str);

        eina_strbuf_append_printf(str, "%s/%s.png", TESTS_IMG_DIR, files[i]);
        evas_object_image_file_set(ref, eina_strbuf_string_get(str), NULL);
        fail_if(evas_object_image_load_error_get(ref) != EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(ref, &r_w, &r_h);
        r_d = evas_object_image_data_get(ref, EINA_FALSE);

        eina_strbuf_reset(str);

        fail_if(w != r_w || h != r_h);
        fail_if(memcmp(d, r_d, w * h * 4));
     }

   evas_object_del(obj);
   evas_object_del(ref);

   eina_strbuf_free(str);

   evas_free(e);
}
EFL_END_TEST
#endif

EFL_START_TEST(evas_object_image_all_loader_data)
{
   Evas *e = _setup_evas();
   Evas_Object *obj, *ref;
   Eina_Strbuf *str;
   struct stat st;
   int w, h, s, r_w, r_h, r_s;
   const uint32_t *d, *r_d;
   Evas_Colorspace c, r_c;

   obj = evas_object_image_add(e);
   ref = evas_object_image_add(e);
   str = eina_strbuf_new();

   eina_strbuf_reset(str);

   eina_strbuf_append_printf(str, "%s/Pic4-%s.png", TESTS_IMG_DIR, exts[_i]);

   if (stat(eina_strbuf_string_get(str), &st) != 0) goto end;

   evas_object_image_file_set(obj, eina_strbuf_string_get(str), NULL);
   fail_if(evas_object_image_load_error_get(obj) != EVAS_LOAD_ERROR_NONE);
   evas_object_image_size_get(obj, &w, &h);
   s = evas_object_image_stride_get(obj);
   c = evas_object_image_colorspace_get(obj);
   d = evas_object_image_data_get(obj, EINA_FALSE);

   eina_strbuf_reset(str);

   eina_strbuf_append_printf(str, "%s/Pic4.%s", TESTS_IMG_DIR, exts[_i]);
   evas_object_image_file_set(ref, eina_strbuf_string_get(str), NULL);
   fail_if(evas_object_image_load_error_get(ref) != EVAS_LOAD_ERROR_NONE);
   evas_object_image_size_get(ref, &r_w, &r_h);
   r_s = evas_object_image_stride_get(ref);
   r_c = evas_object_image_colorspace_get(ref);
   r_d = evas_object_image_data_get(ref, EINA_FALSE);

   fail_if(w != r_w || h != r_h);
   fail_if(s != r_s);
   fail_if(c != r_c);
   fail_if(w*4 != s);
   if (strcmp(exts[_i], "jpeg") == 0 || strcmp(exts[_i], "jpg") == 0)
     {
        //jpeg norm allows a variation of 1 bit per component
        for (int j = 0; j < s * h; j++)
          {
             fail_if(abs(((char*)d)[j] - ((char*)r_d)[j]) > 1);
          }
     }
   else
     {
        fail_if(memcmp(d, r_d, w * h * 4));
     }
end:
   evas_object_del(obj);
   evas_object_del(ref);

   eina_strbuf_free(str);

   evas_free(e);
}
EFL_END_TEST

const char *buggy[] = {
  "BMP301K"
};

EFL_START_TEST(evas_object_image_buggy)
{
   Evas *e = _setup_evas();
   Evas_Object *obj, *ref;
   Eina_Strbuf *str;
   unsigned int i, j;

   obj = evas_object_image_add(e);
   ref = evas_object_image_add(e);
   str = eina_strbuf_new();

   for (i = 0; i < sizeof (buggy) / sizeof (buggy[0]); i++)
     {
        for (j = 0; j < sizeof (exts) / sizeof (exts[0]); j++)
          {
             struct stat st;
             int w, h, r_w, r_h;
             const uint32_t *d, *r_d;

             eina_strbuf_reset(str);

             if (!strcmp(exts[j], "png")) continue ;

             eina_strbuf_append_printf(str, "%s/%s.%s", TESTS_IMG_DIR,
                                       buggy[i], exts[j]);

             if (stat(eina_strbuf_string_get(str), &st) != 0) continue;

             evas_object_image_file_set(obj, eina_strbuf_string_get(str), NULL);
             fail_if(evas_object_image_load_error_get(obj) != EVAS_LOAD_ERROR_NONE);
             evas_object_image_size_get(obj, &w, &h);
             d = evas_object_image_data_get(obj, EINA_FALSE);

             eina_strbuf_reset(str);

             eina_strbuf_append_printf(str, "%s/%s.png", TESTS_IMG_DIR,
                                       buggy[i]);
             evas_object_image_file_set(ref, eina_strbuf_string_get(str), NULL);
             fail_if(evas_object_image_load_error_get(ref) != EVAS_LOAD_ERROR_NONE);
             evas_object_image_size_get(ref, &r_w, &r_h);
             r_d = evas_object_image_data_get(ref, EINA_FALSE);

             fail_if(w != r_w || h != r_h);
             fail_if(memcmp(d, r_d, w * h * 4));
          }
     }

   evas_object_del(obj);
   evas_object_del(ref);

   eina_strbuf_free(str);

   evas_free(e);
}
EFL_END_TEST

static void check_rotate_region(Evas_Image_Orient orientation, int *r_x, int *r_y, int *r_w, int *r_h, int w, int h)
{
   int tmp;

   switch (orientation)
     {
      case EVAS_IMAGE_FLIP_HORIZONTAL:
         *r_x = w - *r_w;
         break;
      case EVAS_IMAGE_FLIP_VERTICAL:
         *r_y = h - *r_h;
         break;
      case EVAS_IMAGE_ORIENT_180:
        *r_x = w - *r_w;
        *r_y = h - *r_h;
        break;
      case EVAS_IMAGE_ORIENT_90:
        tmp = *r_x;
        *r_x = w - (*r_y + *r_h);
        *r_y = tmp;
        tmp = *r_w;
        *r_w = *r_h;
        *r_h = tmp;
        break;
      case EVAS_IMAGE_ORIENT_270:
        tmp = *r_y;
        *r_y = h - (*r_x + *r_w);
        *r_x = tmp;
        tmp = *r_w;
        *r_w = *r_h;
        *r_h = tmp;
        break;
      case EVAS_IMAGE_FLIP_TRANSPOSE:
        tmp = *r_x;
        *r_x = *r_y;
        *r_y = tmp;
        tmp = *r_w;
        *r_w = *r_h;
        *r_h = tmp;
        break;
      case EVAS_IMAGE_FLIP_TRANSVERSE:
        tmp = *r_x;
        *r_x = w - (*r_y + *r_h);
        *r_y = h - (tmp + *r_w);
        tmp = *r_w;
        *r_w = *r_h;
        *r_h = tmp;
        break;
      case EVAS_IMAGE_ORIENT_0:
         break;
     }
}


EFL_START_TEST(evas_object_image_partially_load_orientation)
{
   static const Orientation_Test_Res res[] = {
     { TESTS_IMG_DIR"/Light_exif.jpg", "Original", EVAS_IMAGE_ORIENT_NONE, _compare_img },
     { TESTS_IMG_DIR"/Light_exif_flip_h.jpg", "Flip horizontally", EVAS_IMAGE_FLIP_HORIZONTAL, _compare_img_flip_h },
     { TESTS_IMG_DIR"/Light_exif_180.jpg", "Rotate 180° CW", EVAS_IMAGE_ORIENT_180, _compare_img_180 },
     { TESTS_IMG_DIR"/Light_exif_flip_v.jpg", "Flip vertically", EVAS_IMAGE_FLIP_VERTICAL, _compare_img_flip_v },
     { TESTS_IMG_DIR"/Light_exif_transpose.jpg", "Transpose", EVAS_IMAGE_FLIP_TRANSPOSE, _compare_img_transpose },
     { TESTS_IMG_DIR"/Light_exif_90.jpg", "Rotate 90° CW", EVAS_IMAGE_ORIENT_90, _compare_img_90 },
     { TESTS_IMG_DIR"/Light_exif_transverse.jpg", "Transverse", EVAS_IMAGE_FLIP_TRANSVERSE, _compare_img_transverse },
     { TESTS_IMG_DIR"/Light_exif_270.jpg", "Rotate 90° CCW", EVAS_IMAGE_ORIENT_270, _compare_img_270 },
     { NULL, NULL, EVAS_IMAGE_ORIENT_NONE, NULL }
   };

   Evas *e = _setup_evas();
   Evas_Object *orig, *rot;
   int x, y, w, h, r_w, r_h;
   int region_x, region_y, region_w, region_h;
   const uint32_t *d, *r_d;
   int i;

   orig = evas_object_image_add(e);
   evas_object_image_file_set(orig, TESTS_IMG_DIR"/Light.jpg", NULL);
   fail_if(evas_object_image_load_error_get(orig) != EVAS_LOAD_ERROR_NONE);
   evas_object_image_size_get(orig, &w, &h);
   x = 0; y = 0; w = w / 2; h = h / 2;;
   evas_object_image_load_region_set(orig, x, y, w, h);
   evas_object_image_size_get(orig, &w, &h);
   d = evas_object_image_data_get(orig, EINA_FALSE);
   for (i = 0; res[i].img; i++)
     {
        region_x = x;
        region_y = y;
        region_w = w;
        region_h = h;
        rot = evas_object_image_add(e);
        evas_object_image_load_orientation_set(rot, EINA_TRUE);
        evas_object_image_file_set(rot, res[i].img, NULL);
        fail_if(evas_object_image_load_error_get(rot) != EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(rot, &r_w, &r_h);
        check_rotate_region(res[i].orient, &region_x, &region_y, &region_w, &region_h, r_w, r_h);
        evas_object_image_load_region_set(rot, region_x, region_y, region_w, region_h);
        evas_object_image_size_get(rot, &r_w, &r_h);
        fail_if(w * h != r_w * r_h);
        r_d = evas_object_image_data_get(rot, EINA_FALSE);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        fail_if(res[i].compare_func(d, r_d, r_w, r_h),
                "Image orientation partially load test failed: exif orientation flag: %s\n", res[i].desc);
#pragma GCC diagnostic pop
        evas_object_del(rot);
     }

   evas_object_del(orig);

   evas_free(e);
}
EFL_END_TEST

static int
_file_to_memory(const char *filename, char **result)
{
   int size;
   FILE *f;

   f = fopen(filename, "rb");
   if (f == NULL)
     {
        *result = NULL;
        return -1;
     }

   fseek(f, 0, SEEK_END);
   size = ftell(f);
   if (size <= 0)
     {
        fclose(f);
        return -1;
     }
   fseek(f, 0, SEEK_SET);
   *result = (char *)malloc(size + 1);
   if (*result == NULL)
     {
        fclose(f);
        return -1;
     }
   if ((size_t)size != fread(*result, sizeof(char), size, f))
     {
        free(*result);
        fclose(f);
        return -1;
     }
   fclose(f);
   (*result)[size] = 0;
   return size;
}

static const Efl_Gfx_Image_Stretch_Region hsz[] = { { 8, 8 }, { 16, 555 } };
static const Efl_Gfx_Image_Stretch_Region vsz[] = { { 8, 8 }, { 16, 512 } };

EFL_START_TEST(evas_object_image_cached_data_comparision)
{
   int i;
   int size, size2;
   char *content, *content2;
   int w, h, n_w, n_h;
   int w2, h2, n_w2, n_h2;
   const uint32_t *d, *n_d;
   const uint32_t *d2, *n_d2;
   const char *img_path, *img_path2;
   Evas_Object *img, *img2, *img3, *img4;
   Eina_Rect region;

   Evas *e = _setup_evas();

   img_path = TESTS_IMG_DIR "/Pic1.png";
   size = _file_to_memory(img_path, &content);
   fail_if(size < 0);

   img = evas_object_image_add(e);
   evas_object_image_memfile_set(img, content, size, "png", NULL);
   evas_object_image_fill_set(img, 0, 0, 250, 250);
   evas_object_resize(img, 250, 250);
   evas_object_move(img, 0, 0);
   evas_object_show(img);

   evas_object_image_size_get(img, &w, &h);
   d = evas_object_image_data_get(img, EINA_FALSE);

   img_path2 = TESTS_IMG_DIR "/Pic4.png";
   size2 = _file_to_memory(img_path2, &content2);

   img2 = evas_object_image_add(e);
   evas_object_image_memfile_set(img2, content2, size2, "png", NULL);
   evas_object_image_fill_set(img2, 0, 0, 250, 250);
   evas_object_resize(img2, 250, 250);
   evas_object_move(img2, 250, 250);
   evas_object_show(img2);

   evas_object_image_size_get(img2, &w2, &h2);
   d2 = evas_object_image_data_get(img2, EINA_FALSE);

   for (i = 0; i < 100; i++)
     {
        img3 = evas_object_image_add(e);
        evas_object_image_memfile_set(img3, content, size, "png", NULL);
        evas_object_image_fill_set(img3, 0, 0, 250, 250);
        evas_object_resize(img3, 250, 250);
        evas_object_move(img3, 0, 0);
        evas_object_show(img3);

        evas_object_image_size_get(img3, &n_w, &n_h);
        n_d = evas_object_image_data_get(img3, EINA_FALSE);

        fail_if(w != n_w || h != n_h);
        fail_if(memcmp(d, n_d, w * h * 4));

        img4 = evas_object_image_add(e);
        evas_object_image_memfile_set(img4, content2, size2, "png", NULL);
        evas_object_image_fill_set(img4, 0, 0, 250, 250);
        evas_object_resize(img4, 250, 250);
        evas_object_move(img4, 250, 250);
        evas_object_show(img4);

        evas_object_image_size_get(img4, &n_w2, &n_h2);
        n_d2 = evas_object_image_data_get(img4, EINA_FALSE);

        fail_if(w2 != n_w2 || h2 != n_h2);
        fail_if(memcmp(d2, n_d2, w2 * h2 * 4));

        evas_object_del(img3);
        evas_object_del(img4);
     }

   region = efl_gfx_image_content_region_get(img);
   ck_assert_int_eq(region.x, 0);
   ck_assert_int_eq(region.y, 0);
   ck_assert_int_eq(region.w, 250);
   ck_assert_int_eq(region.h, 250);
   efl_gfx_image_border_insets_set(img, 7, 14, 5, 10);
   region = efl_gfx_image_content_region_get(img);
   ck_assert_int_eq(region.x, 7);
   ck_assert_int_eq(region.y, 5);
   ck_assert_int_eq(region.w, 250 - 7 - 14);
   ck_assert_int_eq(region.h, 250 - 5 - 10);

   efl_gfx_image_stretch_region_set(img, EINA_C_ARRAY_ITERATOR_NEW(hsz),
                                    EINA_C_ARRAY_ITERATOR_NEW(vsz));
   region = efl_gfx_image_content_region_get(img);
   ck_assert_int_eq(region.x, 8);
   ck_assert_int_eq(region.y, 8);
   ck_assert_int_eq(region.w, 120);
   ck_assert_int_eq(region.h, 77);

   evas_object_del(img);
   evas_object_del(img2);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_api)
{
   Evas *e = _setup_evas();
   Evas_Object *o;
   void *pix;
   int w, h;

   o = evas_object_image_filled_add(e);
   /* test file load */
   evas_object_image_file_set(o, TESTS_IMG_DIR"/Light.jpg", NULL);
   ck_assert(!!efl_file_get(o));
   pix = evas_object_image_data_get(o, EINA_FALSE);
   ck_assert(!!pix);
   evas_object_image_size_get(o, &w, &h);
   ck_assert(w && h);
   /* test file unload */
   evas_object_image_file_set(o, NULL, NULL);
   ck_assert(!efl_file_get(o));
   pix = evas_object_image_data_get(o, EINA_FALSE);
   ck_assert(!pix);
   evas_object_image_size_get(o, &w, &h);
   ck_assert(!w && !h);
   /* test file load after unload */
   evas_object_image_file_set(o, TESTS_IMG_DIR"/Light.jpg", NULL);
   ck_assert(!!efl_file_get(o));
   pix = evas_object_image_data_get(o, EINA_FALSE);
   ck_assert(!!pix);
   evas_object_image_size_get(o, &w, &h);
   ck_assert(w && h);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_defaults)
{
   Evas *e = _setup_evas();
   Evas_Object *o;
   int x, y, w, h;

   /* test legacy defaults */
   o = evas_object_image_add(e);
   fail_if(evas_object_image_filled_get(o));
   evas_object_image_fill_get(o, &x, &y, &w, &h);
   fail_if(x || y || w || h);
   efl_del(o);

   o = evas_object_image_filled_add(e);
   fail_if(!evas_object_image_filled_get(o));
   efl_del(o);

   /* test eo defaults */
   o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);
   fail_if(!efl_gfx_fill_auto_get(o));
   efl_del(o);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_scale_method)
{
   Evas *e = _setup_evas();
   const char *imgpath = TESTS_IMG_DIR "/Pic4.png";
   Eina_Size2D img, sz;
   Eina_Rect fill;
   Eo *o;

   o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);
   efl_file_simple_load(o, imgpath, NULL);
   img = efl_gfx_view_size_get(o);
   fail_if((img.w < 4) || (img.h < 4));

   /* an object deliberately wider and shorter than the image, so fit and fill
    * cannot accidentally agree */
   sz = EINA_SIZE2D(img.w * 2, img.h / 2);
   efl_gfx_entity_size_set(o, sz);
   efl_gfx_fill_auto_set(o, EINA_TRUE);

   // fill_auto has always stretched to the object, and still reports that
   fail_if(efl_gfx_image_scale_method_get(o) != EFL_GFX_IMAGE_SCALE_METHOD_FILL);
   fill = efl_gfx_fill_get(o);
   fail_if((fill.w != sz.w) || (fill.h != sz.h));

   // fit keeps the aspect ratio and stays inside the object
   efl_gfx_image_scale_method_set(o, EFL_GFX_IMAGE_SCALE_METHOD_FIT);
   fill = efl_gfx_fill_get(o);
   fail_if((fill.w > sz.w) || (fill.h > sz.h));
   fail_if(fill.h != sz.h); // the object is the limiting dimension here
   fail_if(abs((fill.w * img.h) - (fill.h * img.w)) > img.w);

   // none leaves the image at its own size, centred
   efl_gfx_image_scale_method_set(o, EFL_GFX_IMAGE_SCALE_METHOD_NONE);
   fill = efl_gfx_fill_get(o);
   fail_if((fill.w != img.w) || (fill.h != img.h));
   fail_if(fill.x != (sz.w - img.w) / 2);

   // refusing to upscale clamps fill back to the native width
   efl_gfx_image_scale_method_set(o, EFL_GFX_IMAGE_SCALE_METHOD_FILL);
   efl_gfx_image_can_upscale_set(o, EINA_FALSE);
   fail_if(efl_gfx_image_can_upscale_get(o));
   fill = efl_gfx_fill_get(o);
   fail_if(fill.w != img.w); // object is wider than the image, so no upscale
   fail_if(fill.h != sz.h);  // object is shorter, so downscale still applies

   // refusing to downscale clamps fill back to the native height
   efl_gfx_image_can_upscale_set(o, EINA_TRUE);
   efl_gfx_image_can_downscale_set(o, EINA_FALSE);
   fail_if(efl_gfx_image_can_downscale_get(o));
   fill = efl_gfx_fill_get(o);
   fail_if(fill.w != sz.w);
   fail_if(fill.h != img.h);
   efl_gfx_image_can_downscale_set(o, EINA_TRUE);

   // fit width follows the object width and lets the height overflow
   efl_gfx_image_scale_method_set(o, EFL_GFX_IMAGE_SCALE_METHOD_FIT_WIDTH);
   fill = efl_gfx_fill_get(o);
   fail_if(fill.w != sz.w);
   fail_if(fill.h != ((img.h * sz.w) / img.w));

   // fit height follows the object height and leaves the width short
   efl_gfx_image_scale_method_set(o, EFL_GFX_IMAGE_SCALE_METHOD_FIT_HEIGHT);
   fill = efl_gfx_fill_get(o);
   fail_if(fill.h != sz.h);
   fail_if(fill.w != ((img.w * sz.h) / img.h));

   // expand covers the object, here by following its width
   efl_gfx_image_scale_method_set(o, EFL_GFX_IMAGE_SCALE_METHOD_EXPAND);
   fill = efl_gfx_fill_get(o);
   fail_if(fill.w != sz.w);
   fail_if(fill.h < sz.h);

   // tile repeats the image at its own size
   efl_gfx_image_scale_method_set(o, EFL_GFX_IMAGE_SCALE_METHOD_TILE);
   fill = efl_gfx_fill_get(o);
   fail_if((fill.x != 0) || (fill.y != 0));
   fail_if((fill.w != img.w) || (fill.h != img.h));

   efl_del(o);
   evas_free(e);
}
EFL_END_TEST

/* efl_gfx_buffer_map() fills a caller-provided run of planes. Every mapping
 * below uses a single-plane colorspace, so wrap the run handling once. */
typedef struct
{
   Efl_Gfx_Buffer_Rw_Plane plane;
   Eina_Rw_Slice run;
} Test_Map;

static Eina_Bool
_test_map(Test_Map *m, Eo *o, Efl_Gfx_Buffer_Access_Mode mode,
          const Eina_Rect *region, Efl_Gfx_Colorspace cs)
{
   m->run = (Eina_Rw_Slice) { .len = sizeof(m->plane), .mem = &m->plane };
   return efl_gfx_buffer_map(o, mode, &m->run, region, cs);
}

static Eina_Bool
_test_unmap(Test_Map *m, Eo *o)
{
   return efl_gfx_buffer_unmap(o, (Eina_Slice) { .len = m->run.len, .mem = m->run.mem });
}

EFL_START_TEST(evas_object_image_planar)
{
   Evas *e = _setup_evas();
   const int w = 64, h = 32;
   Efl_Gfx_Buffer_Plane in[2] = { { { 0 } } }, out[2] = { { { 0 } } };
   unsigned char *luma, *chroma;
   Eina_Rw_Slice got;
   Eina_Slice run;
   Eo *o;

   luma = malloc(w * h);
   chroma = malloc(w * (h / 2));
   fail_if(!luma || !chroma);
   memset(luma, 0x40, w * h);
   memset(chroma, 0x80, w * (h / 2));

   o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);

   /* NV12: a full-size luma plane and one chroma plane at half the height,
    * with Cb and Cr interleaved. */
   in[0].pixels = (Eina_Slice) { .len = w * h, .mem = luma };
   in[0].stride = w;
   in[0].size = EINA_SIZE2D(w, h);
   in[1].pixels = (Eina_Slice) { .len = w * (h / 2), .mem = chroma };
   in[1].stride = w;
   in[1].size = EINA_SIZE2D(w, h / 2);
   run = (Eina_Slice) { .len = sizeof(in), .mem = in };

   fail_if(!efl_gfx_buffer_managed_set(o, run, EINA_SIZE2D(w, h),
                                       EFL_GFX_COLORSPACE_YCBCR420NV12601_PL));

   fail_if(efl_gfx_buffer_plane_count_get(o) != 2);

   // a run that is too short fills nothing and reports what is needed
   got = (Eina_Rw_Slice) { 0 };
   fail_if(efl_gfx_buffer_managed_get(o, &got));
   fail_if(got.len != sizeof(out));

   got = (Eina_Rw_Slice) { .len = sizeof(out), .mem = out };
   fail_if(!efl_gfx_buffer_managed_get(o, &got));
   fail_if(got.len != sizeof(out));

   // the pixels come back unchanged, and the chroma plane is the smaller one
   fail_if(out[0].pixels.mem != luma);
   fail_if(out[1].pixels.mem != chroma);
   fail_if(out[0].size.w != w || out[0].size.h != h);
   fail_if(out[1].size.h != (h / 2));
   fail_if(out[1].pixels.len >= out[0].pixels.len);

   // and each plane reports the stride it was handed in with
   fail_if(out[0].stride != w);
   fail_if(out[1].stride != w);

   // detaching takes an empty run
   fail_if(!efl_gfx_buffer_managed_set(o, (Eina_Slice) { 0 }, EINA_SIZE2D(w, h),
                                       EFL_GFX_COLORSPACE_ARGB8888));
   fail_if(efl_gfx_buffer_plane_count_get(o) != 1);

   efl_del(o);
   free(luma);
   free(chroma);
   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_planar_strides)
{
   Evas *e = _setup_evas();
   const int w = 64, h = 32, luma_stride = w + 16, chroma_stride = (w / 2) + 8;
   Efl_Gfx_Buffer_Plane in[3] = { { { 0 } } }, out[3] = { { { 0 } } };
   unsigned char *luma, *cb, *cr;
   Eina_Rw_Slice got = { .len = sizeof(out), .mem = out };
   Eo *o;

   luma = calloc(luma_stride, h);
   cb = calloc(chroma_stride, h / 2);
   cr = calloc(chroma_stride, h / 2);
   fail_if(!luma || !cb || !cr);

   /* 4:2:2 planar: the chroma planes are half as wide as the luma one, and
    * every plane here carries padding after its rows. */
   in[0].pixels = (Eina_Slice) { .len = luma_stride * h, .mem = luma };
   in[0].stride = luma_stride;
   in[1].pixels = (Eina_Slice) { .len = chroma_stride * (h / 2), .mem = cb };
   in[1].stride = chroma_stride;
   in[2].pixels = (Eina_Slice) { .len = chroma_stride * (h / 2), .mem = cr };
   in[2].stride = chroma_stride;

   o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);
   fail_if(!efl_gfx_buffer_managed_set(o, (Eina_Slice) { .len = sizeof(in), .mem = in },
                                       EINA_SIZE2D(w, h),
                                       EFL_GFX_COLORSPACE_YCBCR422P601_PL));
   fail_if(efl_gfx_buffer_plane_count_get(o) != 3);
   fail_if(!efl_gfx_buffer_managed_get(o, &got));

   fail_if(out[0].pixels.mem != luma);
   fail_if(out[1].pixels.mem != cb);
   fail_if(out[2].pixels.mem != cr);
   ck_assert_int_eq(out[0].stride, luma_stride);
   ck_assert_int_eq(out[1].stride, chroma_stride);
   ck_assert_int_eq(out[2].stride, chroma_stride);
   ck_assert_int_eq(out[0].size.w, w);
   ck_assert_int_eq(out[1].size.w, w / 2);
   ck_assert_int_eq(out[2].size.w, w / 2);

   efl_del(o);
   free(luma);
   free(cb);
   free(cr);
   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_packed_422_stride)
{
   Evas *e = _setup_evas();
   const int w = 32, h = 8, pitch = (w * 2) + 16;
   Efl_Gfx_Buffer_Plane in[1] = { { { 0 } } }, out[1] = { { { 0 } } };
   Eina_Rw_Slice got = { .len = sizeof(out), .mem = out };
   unsigned char *pixels;
   Eo *o;

   pixels = calloc(pitch, h);
   fail_if(!pixels);

   /* One plane of interleaved Y,Cb,Y,Cr: two bytes per pixel, plus padding
    * after every row. */
   in[0].pixels = (Eina_Slice) { .len = pitch * h, .mem = pixels };
   in[0].stride = pitch;

   o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);
   fail_if(!efl_gfx_buffer_managed_set(o, (Eina_Slice) { .len = sizeof(in), .mem = in },
                                       EINA_SIZE2D(w, h),
                                       EFL_GFX_COLORSPACE_YCBCR422601_PL));
   ck_assert_int_eq(efl_gfx_buffer_plane_count_get(o), 1);
   fail_if(!efl_gfx_buffer_managed_get(o, &got));

   fail_if(out[0].pixels.mem != pixels);
   ck_assert_int_eq(out[0].stride, pitch);
   ck_assert_int_eq(out[0].pixels.len, pitch * h);
   ck_assert_int_eq(out[0].size.w, w);
   ck_assert_int_eq(out[0].size.h, h);

   efl_del(o);
   free(pixels);
   evas_free(e);
}
EFL_END_TEST

// FIXME: belongs to another file
EFL_START_TEST(evas_object_image_map_unmap)
{
   Evas *e = _setup_evas();
   Evas_Object *o, *o2;
   int stride, w, h;
   Efl_Gfx_Colorspace cs;
   Eina_Tmpstr *tmp;
   int fd;
   uint32_t *data32;
   Eina_Bool all_white = 1, all_transparent = 1;
   Eina_Rw_Slice slice;
   Test_Map m = { 0 };
   Eina_Rect r, r2;
   Eina_Size2D sz;

   const char *imgpath = TESTS_IMG_DIR "/Pic4.png";

   o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);
   efl_file_simple_load(o, imgpath, NULL);
   sz = efl_gfx_view_size_get(o);
   cs = efl_gfx_buffer_colorspace_get(o);

   w = sz.w;
   h = sz.h;
   r.x = (w / 4) & ~3;
   r.y = (h / 4) & ~3;
   r.w = (w / 2) & ~3;
   r.h = (h / 2) & ~3;

   // a run that is too short maps nothing and reports what is needed
     {
        Eina_Rw_Slice query = { 0 };

        fail_if(efl_gfx_buffer_map(o, EFL_GFX_BUFFER_ACCESS_MODE_READ, &query,
                                   NULL, cs));
        fail_if(query.len != (size_t) efl_gfx_buffer_plane_count_get(o) *
                             sizeof(Efl_Gfx_Buffer_Rw_Plane));
     }

   // same cspace, full image
   fail_if(!_test_map(&m, o, EFL_GFX_BUFFER_ACCESS_MODE_READ,
                     NULL, cs));
   slice = m.plane.pixels;
   stride = m.plane.stride;
   fail_if(!slice.len || !slice.mem);
   fail_if(!stride);
   fail_if(!_test_unmap(&m, o));

   // same cspace, partial image
   fail_if(!_test_map(&m, o, EFL_GFX_BUFFER_ACCESS_MODE_READ,
                     &r, cs));
   slice = m.plane.pixels;
   stride = m.plane.stride;
   fail_if(!slice.len || !slice.mem);
   fail_if(!stride);
   fail_if(!_test_unmap(&m, o));

   // argb cspace, full image
   fail_if(!_test_map(&m, o, EFL_GFX_BUFFER_ACCESS_MODE_READ,
                     NULL, EFL_GFX_COLORSPACE_ARGB8888));
   slice = m.plane.pixels;
   stride = m.plane.stride;
   fail_if(!slice.len || !slice.mem);
   fail_if(!stride);
   data32 = slice.mem;
   for (unsigned int k = 0; (k < slice.len) && (all_white || all_transparent); k++)
     {
        if (data32[k])
          all_transparent = 0;
        if (data32[k] != 0xFFFFFFFF)
          all_white = 0;
     }
   fail_if(all_white || all_transparent);
   fail_if(!_test_unmap(&m, o));

   // argb cspace, partial image
   fail_if(!_test_map(&m, o, EFL_GFX_BUFFER_ACCESS_MODE_READ,
                     &r, EFL_GFX_COLORSPACE_ARGB8888));
   slice = m.plane.pixels;
   stride = m.plane.stride;
   fail_if(!slice.len || !slice.mem);
   fail_if(!stride);
   fail_if(!_test_unmap(&m, o));

   // argb cspace, partial image, write
   fail_if(!_test_map(&m, o, EFL_GFX_BUFFER_ACCESS_MODE_WRITE,
                     &r, EFL_GFX_COLORSPACE_ARGB8888));
   slice = m.plane.pixels;
   stride = m.plane.stride;
   fail_if(!slice.len || !slice.mem);
   fail_if(!stride);
   data32 = slice.mem;
   for (int y = 0; y < r.h; y += 2)
     for (int x = 0; x < r.w; x++)
       {
          data32[y*stride/4 + x] = 0xFF00FF00;
          data32[(y+1)*stride/4 + x] = 0xFFFF0000;
       }
   fail_if(!_test_unmap(&m, o));

   // argb cspace, partial image, write
   r2 = r;
   r2.h = r.h / 2;
   fail_if(!_test_map(&m, o, EFL_GFX_BUFFER_ACCESS_MODE_READ | EFL_GFX_BUFFER_ACCESS_MODE_WRITE,
                     &r2, EFL_GFX_COLORSPACE_GRY8));
   slice = m.plane.pixels;
   stride = m.plane.stride;
   fail_if(!slice.len || !slice.mem);
   fail_if(!stride);
   for (int y = 0; y < r.h / 4; y++)
     for (int x = 0; x < r.w; x++)
       slice.bytes[y*stride + x] = x & 0xFF;
   fail_if(!_test_unmap(&m, o));

   // save file, verify its pixels
   fd = eina_file_mkstemp("/tmp/evas-test.XXXXXX.png", &tmp);
   fail_if(fd <= 0);
   fail_if(close(fd));
   if (efl_file_save(o, tmp, NULL, NULL))
     {
        Eina_Rw_Slice sorig, sdest;
        Test_Map morig = { 0 }, mdest = { 0 };
        int w2, h2, stride2, x, y;
        uint32_t *dest, *orig;

        o2 = efl_add(EFL_CANVAS_IMAGE_CLASS, e);
        efl_file_simple_load(o2, tmp, NULL);
        sz = efl_gfx_view_size_get(o);
        w2 = sz.w;
        h2 = sz.h;

        // unlink now to not leave any crap after failing the test
        unlink(tmp);

        fail_if(w2 != w);
        fail_if(h2 != h);

        fail_if(!_test_map(&morig, o, EFL_GFX_BUFFER_ACCESS_MODE_READ,
                           NULL, EFL_GFX_COLORSPACE_ARGB8888));
        sorig = morig.plane.pixels;
        stride = morig.plane.stride;
        fail_if(!sorig.len || !sorig.mem);
        fail_if(!stride);

        fail_if(!_test_map(&mdest, o2, EFL_GFX_BUFFER_ACCESS_MODE_READ,
                           NULL, EFL_GFX_COLORSPACE_ARGB8888));
        sdest = mdest.plane.pixels;
        stride2 = mdest.plane.stride;
        fail_if(sorig.len != sdest.len);
        fail_if(stride2 != stride);

        dest = sdest.mem;
        orig = sorig.mem;

        // first quarter: same image
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        for (y = 0; y < h / 4; y++)
          for (x = 0; x < w; x++)
            fail_if(orig[y*stride/4 + x] != dest[y*stride2/4+x], "pixels differ [1]");

        // middle zone top: grey gradient
        for (y = r.y; y < (r.y + r.h / 4); y++)
          for (x = r.x; x < r.x + r.w; x++)
            {
               uint32_t c = (x - r.x) & 0xFF;
               c = 0xFF000000 | (c << 16) | (c << 8) | c;
               fail_if(dest[y*stride/4 + x] != c, "pixels differ [2]");
            }

        // middle zone: grey image
        for (y = (r.y + r.h / 4 + 1); y < (r.y + r.h / 2); y++)
          for (x = r.x; x < r.x + r.w; x++)
            {
               uint32_t c = dest[y*stride/4 + x] & 0xFF;
               c = 0xFF000000 | (c << 16) | (c << 8) | c;
               fail_if(dest[y*stride/4 + x] != c, "pixels differ [2bis]");
            }

        // next lines: green & red
        y = r.y + r.h / 2;
        for (x = r.x; x < r.x + r.w; x++)
          {
             fail_if(dest[y*stride/4 + x] != 0xFF00FF00, "pixels differ [3]");
             fail_if(dest[(y+1)*stride/4 + x] != 0xFFFF0000, "pixels differ [4]");
          }
#pragma GCC diagnostic pop

        fail_if(!_test_unmap(&morig, o));
        fail_if(!_test_unmap(&mdest, o2));
     }
   else unlink(tmp);
   eina_tmpstr_del(tmp);

   // TODO: test copy-on-write
   // TODO: test more color conversions

   evas_free(e);
}
EFL_END_TEST

/* A copy has to arrive: every row of it, at the right offset, from a source
 * that may be strided. This copied one row from past the end of the source
 * over the second row of the destination h times, which left the image blank
 * and read out of bounds on the way -- and nothing noticed, because the only
 * test of the buffer API used the zero-copy path and the only test of this
 * path checked the size rather than the pixels.
 */
EFL_START_TEST(evas_object_image_buffer_copy)
{
   Evas *e = _setup_evas();
   const int w = 8, h = 4;
   const int stride = (w + 3) * 4;   /* padded rows: the harder case */
   Efl_Gfx_Buffer_Plane plane = { { 0 } };
   unsigned int *src, *back;
   Eina_Slice run;
   Eo *o;
   int x, y;

   src = malloc((size_t) stride * h);
   fail_if(!src);
   for (y = 0; y < h; y++)
     {
        unsigned int *row = (unsigned int *) (((unsigned char *) src) + ((size_t) y * stride));

        for (x = 0; x < w; x++)
          row[x] = 0xff000000 | (unsigned int) ((y << 16) | (x << 8) | 0x11);
     }

   o = efl_add(EFL_CANVAS_IMAGE_CLASS, e);

   plane.pixels = (Eina_Slice) { .len = (size_t) stride * h, .mem = src };
   plane.stride = stride;
   plane.size = EINA_SIZE2D(w, h);
   run = (Eina_Slice) { .len = sizeof(plane), .mem = &plane };

   fail_if(!efl_gfx_buffer_copy_set(o, run, EINA_SIZE2D(w, h),
                                    EFL_GFX_COLORSPACE_ARGB8888));

   /* Copied means copied: the source goes away and the image keeps its
      pixels. */
   memset(src, 0xa5, (size_t) stride * h);
   free(src);

   back = evas_object_image_data_get(o, EINA_FALSE);
   fail_if(!back);

   for (y = 0; y < h; y++)
     for (x = 0; x < w; x++)
       {
          unsigned int want = 0xff000000 | (unsigned int) ((y << 16) | (x << 8) | 0x11);

          fail_if(back[(y * w) + x] != want);
       }

   efl_del(o);
   evas_free(e);
}
EFL_END_TEST

/* The GL engine has its own image_data_slice_add(), so the buffer API is
 * checked again on a GL canvas. It needs a display: without one these tests
 * have nothing to run on and pass, as the Evas GL tests do. */
static void
_buffer_pattern_fill(unsigned char *pixels, int w, int h, int stride)
{
   int x, y;

   for (y = 0; y < h; y++)
     {
        unsigned int *row = (unsigned int *) (pixels + ((size_t) y * stride));

        for (x = 0; x < w; x++)
          row[x] = 0xff000000 | (unsigned int) ((y << 16) | (x << 8) | 0x11);
     }
}

static void
_buffer_pattern_check(Eo *o, int w, int h)
{
   Test_Map m = { 0 };
   Eina_Rw_Slice map;
   int stride;
   int x, y;

   fail_if(!_test_map(&m, o, EFL_GFX_BUFFER_ACCESS_MODE_READ,
                      &EINA_RECT(0, 0, w, h), EFL_GFX_COLORSPACE_ARGB8888));
   map = m.plane.pixels;
   stride = m.plane.stride;
   fail_if(!map.mem);

   for (y = 0; y < h; y++)
     {
        const unsigned int *row = (const unsigned int *) (map.bytes + ((size_t) y * stride));

        for (x = 0; x < w; x++)
          {
             unsigned int want = 0xff000000 | (unsigned int) ((y << 16) | (x << 8) | 0x11);

             fail_if(row[x] != want);
          }
     }

   fail_if(!_test_unmap(&m, o));
}

static Ecore_Evas *
_gl_ecore_evas_new(void)
{
   Ecore_Evas *ee;

   ee = ecore_evas_new("opengl_x11", 0, 0, 16, 16, NULL);
   if (!ee)
     {
        printf("Could not create an opengl_x11 canvas, skipping.\n");
        return NULL;
     }
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   ecore_evas_manual_render(ee);
   return ee;
}

/* A managed buffer hands its pointer over: the image is created without
 * pixels of its own and takes the caller's. */
EFL_START_TEST(evas_object_image_buffer_managed_gl)
{
   const int w = 8, h = 4;
   unsigned char *pixels;
   Efl_Gfx_Buffer_Plane plane, managed = { 0 };
   Ecore_Evas *ee;
   Eo *o;

   ee = _gl_ecore_evas_new();
   if (ee)
     {
        pixels = malloc((size_t) w * h * 4);
        fail_if(!pixels);
        _buffer_pattern_fill(pixels, w, h, w * 4);

        o = efl_add(EFL_CANVAS_IMAGE_CLASS, ecore_evas_get(ee));
        plane = (Efl_Gfx_Buffer_Plane) {
           .pixels = { .len = (size_t) w * h * 4, .mem = pixels },
           .stride = w * 4, .size = EINA_SIZE2D(w, h) };
        fail_if(!efl_gfx_buffer_managed_set(o, (Eina_Slice) { .len = sizeof(plane), .mem = &plane },
                                            EINA_SIZE2D(w, h),
                                            EFL_GFX_COLORSPACE_ARGB8888));

        fail_if(!efl_gfx_buffer_managed_get(o, &(Eina_Rw_Slice) { .len = sizeof(managed), .mem = &managed }));
        fail_if(managed.pixels.mem != pixels);
        _buffer_pattern_check(o, w, h);

        efl_del(o);
        free(pixels);
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

/* As evas_object_image_buffer_copy, on a GL canvas: a strided source, freed
 * before the pixels are read back. */
EFL_START_TEST(evas_object_image_buffer_copy_gl)
{
   const int w = 8, h = 4;
   const int stride = (w + 3) * 4;
   unsigned char *src;
   Efl_Gfx_Buffer_Plane plane;
   Ecore_Evas *ee;
   Eo *o;

   ee = _gl_ecore_evas_new();
   if (ee)
     {
        src = malloc((size_t) stride * h);
        fail_if(!src);
        _buffer_pattern_fill(src, w, h, stride);

        o = efl_add(EFL_CANVAS_IMAGE_CLASS, ecore_evas_get(ee));
        plane = (Efl_Gfx_Buffer_Plane) {
           .pixels = { .len = (size_t) stride * h, .mem = src },
           .stride = stride, .size = EINA_SIZE2D(w, h) };
        fail_if(!efl_gfx_buffer_copy_set(o, (Eina_Slice) { .len = sizeof(plane), .mem = &plane },
                                         EINA_SIZE2D(w, h),
                                         EFL_GFX_COLORSPACE_ARGB8888));

        memset(src, 0xa5, (size_t) stride * h);
        free(src);
        _buffer_pattern_check(o, w, h);

        efl_del(o);
        ecore_evas_free(ee);
     }
}
EFL_END_TEST

#if BUILD_LOADER_JP2K
EFL_START_TEST(evas_object_image_jp2k_loader_data)
{
   Evas *e = _setup_evas();
   Evas_Object *obj, *ref;
   Eina_Strbuf *str;

   const char *files[] = {
     "train.j2k",
     "flower.jp2"
   };
   unsigned int i;

   obj = evas_object_image_add(e);
   ref = evas_object_image_add(e);
   str = eina_strbuf_new();

   for (i = 0; i < sizeof (files) / sizeof (files[0]); i++)
     {
        int w, h, r_w, r_h;
        const uint32_t *d, *r_d;

        eina_strbuf_append_printf(str, "%s/%s", TESTS_IMG_DIR, files[i]);
        evas_object_image_file_set(obj, eina_strbuf_string_get(str), NULL);
        fail_if(evas_object_image_load_error_get(obj) != EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(obj, &w, &h);
        d = evas_object_image_data_get(obj, EINA_FALSE);

        eina_strbuf_reset(str);

        eina_strbuf_append_printf(str, "%s/%s.png", TESTS_IMG_DIR, files[i]);
        evas_object_image_file_set(ref, eina_strbuf_string_get(str), NULL);
        fail_if(evas_object_image_load_error_get(ref) != EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(ref, &r_w, &r_h);
        r_d = evas_object_image_data_get(ref, EINA_FALSE);

        eina_strbuf_reset(str);

        fail_if(w != r_w || h != r_h);
        fail_if(memcmp(d, r_d, w * h * 4));
     }

   evas_object_del(obj);
   evas_object_del(ref);

   eina_strbuf_free(str);

   evas_free(e);
}
EFL_END_TEST
#endif

EFL_START_TEST(evas_object_image_9patch)
{
   Evas *e = _setup_evas();
   Evas *sub_e;
   Ecore_Evas *ee, *sub_ee;
   Evas_Object *obj, *cmp, *ref;
   Eina_Strbuf *str;

   const char *files[] = {
     "9patch_test.9.png"
   };
   unsigned int i;

   ee = ecore_evas_ecore_evas_get(e);

   cmp = ecore_evas_object_image_new(ee);
   evas_object_image_filled_set(cmp, EINA_TRUE);
   evas_object_image_size_set(cmp, 1024, 1024);
   evas_object_resize(cmp, 1024, 1024);
   evas_object_show(cmp);

   sub_ee = ecore_evas_object_ecore_evas_get(cmp);
   sub_e = ecore_evas_object_evas_get(cmp);

   ecore_evas_alpha_set(sub_ee, EINA_TRUE);

   obj = evas_object_rectangle_add(sub_e);
   evas_object_color_set(obj, 0, 0, 0, 0);
   evas_object_move(obj, 0, 0);
   evas_object_resize(obj, 1024, 1024);
   evas_object_show(obj);

   obj = evas_object_image_filled_add(sub_e);
   evas_object_image_alpha_set(obj, 1);
   evas_object_move(obj, 0, 0);
   evas_object_resize(obj, 1024, 1024);
   ecore_evas_resize(sub_ee, 1024, 1024);
   evas_object_show(obj);

   Evas_Object *rect = evas_object_rectangle_add(sub_e);
   evas_object_color_set(rect, 128, 0, 0, 128);
   evas_object_show(rect);

   ref = evas_object_image_add(e);
   str = eina_strbuf_new();

   for (i = 0; i < sizeof (files) / sizeof (files[0]); i++)
     {
        Eina_Rect content;
        int r_w, r_h;
        const uint32_t *d, *r_d;

        eina_strbuf_append_printf(str, "%s/%s", TESTS_IMG_DIR, files[i]);
        evas_object_image_file_set(obj, eina_strbuf_string_get(str), NULL);
        ck_assert_int_eq(evas_object_image_load_error_get(obj), EVAS_LOAD_ERROR_NONE);
        content = efl_gfx_image_content_region_get(obj);

        evas_object_move(rect, content.x, content.y);
        evas_object_resize(rect, content.w, content.h);

        eina_strbuf_reset(str);

        ecore_evas_manual_render(ee);

        d = evas_object_image_data_get(cmp, EINA_FALSE);

        eina_strbuf_append_printf(str, "%s/%s.png", TESTS_IMG_DIR, files[i]);
        evas_object_image_file_set(ref, eina_strbuf_string_get(str), NULL);
        ck_assert_int_eq(evas_object_image_load_error_get(ref), EVAS_LOAD_ERROR_NONE);
        evas_object_image_size_get(ref, &r_w, &r_h);
        r_d = evas_object_image_data_get(ref, EINA_FALSE);

        eina_strbuf_reset(str);

        fail_if(r_w != 1024 || r_h != 1024);
        for (int i = 0; i < r_w * r_h; i++)
         {
           int pixa, pixr, pixg, pixb, refa, refr, refg, refb;

           pixa = (d[i] >> 24) & 0xff;
           pixr = (d[i] >> 16) & 0xff;
           pixg = (d[i] >>  8) & 0xff;
           pixb = (d[i]      ) & 0xff;
           refa = (r_d[i] >> 24) & 0xff;
           refr = (r_d[i] >> 16) & 0xff;
           refg = (r_d[i] >>  8) & 0xff;
           refb = (r_d[i]      ) & 0xff;
           pixa = abs(pixa - refa);
           fail_if(pixa > 32);
           pixr = abs(pixr - refr);
           fail_if(pixr > 32);
           pixg = abs(pixg - refg);
           fail_if(pixg > 32);
           pixb = abs(pixb - refb);
           fail_if(pixb > 32);
         }
     }

   evas_object_del(obj);
   evas_object_del(ref);

   eina_strbuf_free(str);

   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_proxy_source_null)
{
   Evas *e;
   Evas_Object *obj, *proxy;

   e = _setup_evas();
   obj = evas_object_image_add(e);
   proxy = efl_add(EFL_CANVAS_PROXY_CLASS, e);
   fail_if(!proxy);

   /* Efl.Canvas.Proxy.source is @nullable: nothing is set on a new proxy. */
   ck_assert_ptr_eq(efl_canvas_proxy_source_get(proxy), NULL);

   efl_canvas_proxy_source_set(proxy, obj);
   ck_assert_ptr_eq(efl_canvas_proxy_source_get(proxy), obj);

   /* ... and setting $null removes it again. */
   efl_canvas_proxy_source_set(proxy, NULL);
   ck_assert_ptr_eq(efl_canvas_proxy_source_get(proxy), NULL);

   evas_object_del(proxy);
   evas_object_del(obj);
   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_save_from_proxy)
{
   Evas *e;
   Evas_Object *obj, *proxy, *ref;
   int w, h, r_w, r_h;
   const uint32_t *d, *r_d;
   const char *img_path, *img_path2;
   Eina_Bool ret;

   e = _setup_evas();
   img_path = TESTS_IMG_DIR "/Pic1.png";
   img_path2 = TESTS_IMG_DIR "/Pic1_saved.png";

   obj = evas_object_image_add(e);
   proxy = evas_object_image_add(e);
   ref = evas_object_image_add(e);

   evas_object_image_file_set(obj, img_path, NULL);
   fail_if(evas_object_image_load_error_get(obj) != EVAS_LOAD_ERROR_NONE);
   evas_object_image_size_get(obj, &w, &h);
   d = evas_object_image_data_get(obj, EINA_FALSE);

   evas_object_image_source_set(proxy, obj);
   ret = evas_object_image_save(proxy, img_path2, NULL, NULL);
   fail_if(!ret);

   evas_object_image_file_set(ref, img_path2, NULL);
   fail_if(evas_object_image_load_error_get(ref) != EVAS_LOAD_ERROR_NONE);
   evas_object_image_size_get(ref, &r_w, &r_h);
   r_d = evas_object_image_data_get(ref, EINA_FALSE);

   fail_if(w != r_w || h != r_h);
   fail_if(memcmp(d, r_d, w * h * 4));

   evas_object_del(proxy);
   evas_object_del(obj);
   evas_object_del(ref);

   remove(img_path2);

   evas_free(e);
}
EFL_END_TEST

static void
_preload(void *data, Evas *e EINA_UNUSED, Evas_Object *obj, void *event_info EINA_UNUSED)
{
   int *called = data;
   int w, h;

   *called = 1;
   evas_object_image_size_get(obj, &w, &h);
   ck_assert_int_ge(w, 1);
   ck_assert_int_ge(h, 1);
   ecore_main_loop_quit();
}

EFL_START_TEST(evas_object_image_load_head_skip)
{
   Evas *e;
   Evas_Object *obj;
   const char *img_path;
   int called = 0;

   e = _setup_evas();
   img_path = TESTS_IMG_DIR "/Pic1.png";

   obj = evas_object_image_filled_add(e);
   evas_object_resize(obj, 100, 100);

   evas_object_image_load_head_skip_set(obj, EINA_TRUE);
   evas_object_event_callback_add(obj, EVAS_CALLBACK_IMAGE_PRELOADED, _preload, &called);
   evas_object_image_file_set(obj, img_path, NULL);
   evas_object_image_preload(obj, EINA_FALSE);

   ck_assert(!efl_file_mmap_get(obj));
   ck_assert(!efl_file_loaded_get(obj));
   ecore_main_loop_begin();
   ck_assert_int_eq(called, 1);
   ck_assert(efl_file_loaded_get(obj));
   ck_assert(efl_file_mmap_get(obj));

   evas_free(e);
}
EFL_END_TEST

#ifdef BUILD_ENGINE_BUFFER
/* The crop tests draw a 4x4 buffer of four solid 2x2 quadrants over a 20x20
 * object. A crop pinned to one quadrant must paint the object in exactly one
 * color, whatever the scaler does, so every check is an exact comparison. */
#define CROP_IMG_W 4
#define CROP_IMG_H 4
#define CROP_OBJ_W 20
#define CROP_OBJ_H 20

#define CROP_TL 0xffff0000
#define CROP_TR 0xff00ff00
#define CROP_BL 0xff0000ff
#define CROP_BR 0xffffff00
#define CROP_BG 0xff123456

typedef struct _Crop_Canvas Crop_Canvas;
struct _Crop_Canvas
{
   Ecore_Evas *ee;
   Evas *e;
   Evas_Object *bg;
   Evas_Object *img;
};

static void
_crop_quadrant_fill(Evas_Object *img, int qx, int qy, unsigned int color)
{
   unsigned int *data;
   int x, y;

   data = evas_object_image_data_get(img, EINA_TRUE);
   fail_if(!data);
   for (y = qy * (CROP_IMG_H / 2); y < (qy + 1) * (CROP_IMG_H / 2); y++)
     {
        for (x = qx * (CROP_IMG_W / 2); x < (qx + 1) * (CROP_IMG_W / 2); x++)
          data[(y * CROP_IMG_W) + x] = color;
     }
   evas_object_image_data_set(img, data);
   evas_object_image_data_update_add(img, qx * (CROP_IMG_W / 2),
                                     qy * (CROP_IMG_H / 2),
                                     CROP_IMG_W / 2, CROP_IMG_H / 2);
}

static void
_crop_canvas_init(Crop_Canvas *cc)
{
   cc->ee = ecore_evas_buffer_new(CROP_OBJ_W, CROP_OBJ_H);
   fail_if(!cc->ee);
   ecore_evas_show(cc->ee);
   ecore_evas_manual_render_set(cc->ee, EINA_TRUE);
   cc->e = ecore_evas_get(cc->ee);

   cc->bg = evas_object_rectangle_add(cc->e);
   evas_object_color_set(cc->bg, 0x12, 0x34, 0x56, 0xff);
   evas_object_resize(cc->bg, CROP_OBJ_W, CROP_OBJ_H);
   evas_object_show(cc->bg);

   cc->img = evas_object_image_add(cc->e);
   evas_object_image_colorspace_set(cc->img, EVAS_COLORSPACE_ARGB8888);
   evas_object_image_alpha_set(cc->img, EINA_FALSE);
   evas_object_image_size_set(cc->img, CROP_IMG_W, CROP_IMG_H);
   evas_object_image_smooth_scale_set(cc->img, EINA_FALSE);
   _crop_quadrant_fill(cc->img, 0, 0, CROP_TL);
   _crop_quadrant_fill(cc->img, 1, 0, CROP_TR);
   _crop_quadrant_fill(cc->img, 0, 1, CROP_BL);
   _crop_quadrant_fill(cc->img, 1, 1, CROP_BR);
   evas_object_image_filled_set(cc->img, EINA_TRUE);
   evas_object_resize(cc->img, CROP_OBJ_W, CROP_OBJ_H);
   evas_object_show(cc->img);
}

static void
_crop_canvas_shutdown(Crop_Canvas *cc)
{
   evas_object_del(cc->img);
   evas_object_del(cc->bg);
   ecore_evas_free(cc->ee);
}

static const unsigned int *
_crop_canvas_render(Crop_Canvas *cc)
{
   const unsigned int *pix;

   ecore_evas_manual_render(cc->ee);
   pix = ecore_evas_buffer_pixels_get(cc->ee);
   fail_if(!pix);
   return pix;
}

static int
_crop_pixels_not(const unsigned int *pix, unsigned int expected)
{
   int i, count = 0;

   for (i = 0; i < (CROP_OBJ_W * CROP_OBJ_H); i++)
     {
        if (pix[i] != expected)
          count++;
     }
   return count;
}

static Eina_Bool
_crop_pixels_have(const unsigned int *pix, unsigned int color)
{
   return _crop_pixels_not(pix, color) < (CROP_OBJ_W * CROP_OBJ_H);
}

EFL_START_TEST(evas_object_image_buffer_crop_property)
{
   Evas *e = _setup_evas();
   Evas_Object *o = evas_object_image_add(e);
   int x, y, w, h;

   evas_object_image_buffer_crop_get(o, &x, &y, &w, &h);
   fail_if((x != 0) || (y != 0) || (w != 0) || (h != 0));

   evas_object_image_buffer_crop_set(o, 3, 5, 7, 11);
   evas_object_image_buffer_crop_get(o, &x, &y, &w, &h);
   fail_if((x != 3) || (y != 5) || (w != 7) || (h != 11));

   w = -1;
   evas_object_image_buffer_crop_get(o, NULL, NULL, &w, NULL);
   fail_if(w != 7);

   /* Any empty extent unsets the crop, and unset has a single value. */
   evas_object_image_buffer_crop_set(o, 3, 5, 0, 11);
   evas_object_image_buffer_crop_get(o, &x, &y, &w, &h);
   fail_if((x != 0) || (y != 0) || (w != 0) || (h != 0));

   evas_object_image_buffer_crop_set(o, 3, 5, 7, -1);
   evas_object_image_buffer_crop_get(o, &x, &y, &w, &h);
   fail_if((x != 0) || (y != 0) || (w != 0) || (h != 0));

   evas_object_del(o);
   evas_free(e);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_buffer_crop_render)
{
   static const struct {
      int x, y;
      unsigned int color;
   } quad[] = {
      { 0, 0, CROP_TL },
      { 2, 0, CROP_TR },
      { 0, 2, CROP_BL },
      { 2, 2, CROP_BR },
   };
   Crop_Canvas cc;
   const unsigned int *pix;
   unsigned int i;

   _crop_canvas_init(&cc);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(quad); i++)
     {
        evas_object_image_buffer_crop_set(cc.img, quad[i].x, quad[i].y, 2, 2);
        pix = _crop_canvas_render(&cc);
        ck_assert_msg(_crop_pixels_not(pix, quad[i].color) == 0,
                      "crop at %d,%d did not fill the object with %#x",
                      quad[i].x, quad[i].y, quad[i].color);
     }

   evas_object_image_buffer_crop_set(cc.img, 0, 0, 0, 0);
   pix = _crop_canvas_render(&cc);
   ck_assert_msg(_crop_pixels_have(pix, CROP_TL) &&
                 _crop_pixels_have(pix, CROP_TR) &&
                 _crop_pixels_have(pix, CROP_BL) &&
                 _crop_pixels_have(pix, CROP_BR),
                 "unsetting the crop did not restore the whole buffer");

   _crop_canvas_shutdown(&cc);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_buffer_crop_clamp)
{
   Crop_Canvas cc;
   const unsigned int *pix;

   _crop_canvas_init(&cc);

   evas_object_image_buffer_crop_set(cc.img, 2, 2, 100, 100);
   pix = _crop_canvas_render(&cc);
   ck_assert_msg(_crop_pixels_not(pix, CROP_BR) == 0,
                 "an oversized crop did not clamp to the buffer");

   evas_object_image_buffer_crop_set(cc.img, -2, -2, 4, 4);
   pix = _crop_canvas_render(&cc);
   ck_assert_msg(_crop_pixels_not(pix, CROP_TL) == 0,
                 "a negative crop origin was not clamped to the buffer");

   /* If the object still claimed to be opaque, the background under it
    * would not be drawn. */
   evas_object_image_buffer_crop_set(cc.img, CROP_IMG_W + 4, 0, 2, 2);
   pix = _crop_canvas_render(&cc);
   ck_assert_msg(_crop_pixels_not(pix, CROP_BG) == 0,
                 "a crop outside the buffer still drew something");

   _crop_canvas_shutdown(&cc);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_buffer_crop_damage)
{
   Crop_Canvas cc;
   const unsigned int *pix;

   _crop_canvas_init(&cc);
   evas_object_image_buffer_crop_set(cc.img, 0, 0, 2, 2);
   _crop_canvas_render(&cc);

   _crop_quadrant_fill(cc.img, 0, 0, CROP_BR);
   pix = _crop_canvas_render(&cc);
   ck_assert_msg(_crop_pixels_not(pix, CROP_BR) == 0,
                 "damage inside the crop was not painted");

   _crop_quadrant_fill(cc.img, 1, 1, CROP_TR);
   pix = _crop_canvas_render(&cc);
   ck_assert_msg(_crop_pixels_not(pix, CROP_BR) == 0,
                 "damage outside the crop leaked onto the canvas");

   _crop_canvas_shutdown(&cc);
}
EFL_END_TEST

static void
_crop_mouse_move_cb(void *data, Evas *e EINA_UNUSED,
                    Evas_Object *obj EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Eina_Bool *hit = data;

   *hit = EINA_TRUE;
}

EFL_START_TEST(evas_object_image_buffer_crop_hittest)
{
   Crop_Canvas cc;
   Eina_Bool hit;

   _crop_canvas_init(&cc);

   /* evas_object_top_at_xy_get() never asks precise_is_inside, only event
    * delivery does, so feed real pointer events. */
   evas_object_image_alpha_set(cc.img, EINA_TRUE);
   _crop_quadrant_fill(cc.img, 0, 0, 0x00000000);
   evas_object_precise_is_inside_set(cc.img, EINA_TRUE);
   evas_object_event_callback_add(cc.img, EVAS_CALLBACK_MOUSE_MOVE,
                                  _crop_mouse_move_cb, &hit);
   evas_event_feed_mouse_in(cc.e, 0, NULL);

   evas_object_image_buffer_crop_set(cc.img, 2, 2, 2, 2);
   _crop_canvas_render(&cc);
   hit = EINA_FALSE;
   evas_event_feed_mouse_move(cc.e, (CROP_OBJ_W / 2) + 1, (CROP_OBJ_H / 2) + 1,
                              0, NULL);
   ck_assert_msg(hit, "hit testing missed an opaque cropped region");

   evas_object_image_buffer_crop_set(cc.img, 0, 0, 2, 2);
   _crop_canvas_render(&cc);
   hit = EINA_FALSE;
   evas_event_feed_mouse_move(cc.e, CROP_OBJ_W / 2, CROP_OBJ_H / 2, 0, NULL);
   ck_assert_msg(!hit,
                 "hit testing did not follow the crop into a transparent region");

   _crop_canvas_shutdown(&cc);
}
EFL_END_TEST

EFL_START_TEST(evas_object_image_buffer_crop_border)
{
   Crop_Canvas cc;
   const unsigned int *pix;

   _crop_canvas_init(&cc);

   /* Every cell of the nine-patch must come from inside the crop. */
   evas_object_image_border_set(cc.img, 1, 1, 1, 1);
   evas_object_image_buffer_crop_set(cc.img, 2, 2, 2, 2);
   pix = _crop_canvas_render(&cc);
   ck_assert_msg(_crop_pixels_not(pix, CROP_BR) == 0,
                 "the bordered draw path read outside the crop");

   _crop_canvas_shutdown(&cc);
}
EFL_END_TEST
#endif

void evas_test_image_object(TCase *tc)
{
   tcase_add_test(tc, evas_object_image_api);
   tcase_add_test(tc, evas_object_image_defaults);
   tcase_add_test(tc, evas_object_image_loader);
   tcase_add_test(tc, evas_object_image_loader_orientation);
   tcase_add_test(tc, evas_object_image_orient);
   tcase_add_test(tc, evas_object_image_orient_data_set);
#if BUILD_LOADER_PNG
# if BUILD_LOADER_TGV
   tcase_add_test(tc, evas_object_image_tgv_loader_data);
# endif
# if BUILD_LOADER_JP2K
   tcase_add_test(tc, evas_object_image_jp2k_loader_data);
# endif
#ifdef BUILD_LOADER_JPEG
   /* jpeg takes forever from manual value comparisons */
   tcase_add_loop_test(tc, evas_object_image_all_loader_data, 0, EINA_C_ARRAY_LENGTH(exts) - 2);
#else
   tcase_add_loop_test(tc, evas_object_image_all_loader_data, 0, EINA_C_ARRAY_LENGTH(exts));
#endif
   tcase_add_test(tc, evas_object_image_buggy);
   tcase_add_test(tc, evas_object_image_map_unmap);
   tcase_add_test(tc, evas_object_image_scale_method);
   tcase_add_test(tc, evas_object_image_buffer_copy);
   tcase_add_test(tc, evas_object_image_planar);
   tcase_add_test(tc, evas_object_image_planar_strides);
   tcase_add_test(tc, evas_object_image_packed_422_stride);
#endif
   if (getenv("DISPLAY"))
     {
        tcase_add_test(tc, evas_object_image_buffer_managed_gl);
        tcase_add_test(tc, evas_object_image_buffer_copy_gl);
     }
   tcase_add_test(tc, evas_object_image_partially_load_orientation);
   tcase_add_test(tc, evas_object_image_cached_data_comparision);
   tcase_add_test(tc, evas_object_image_9patch);
   tcase_add_test(tc, evas_object_image_save_from_proxy);
   tcase_add_test(tc, evas_object_image_proxy_source_null);
   tcase_add_test(tc, evas_object_image_load_head_skip);
   tcase_add_test(tc, evas_object_image_missing_file_error);
   tcase_add_test(tc, evas_canvas_image_missing_file_error);
   tcase_add_test(tc, evas_canvas_image_file_set_error);
#ifdef BUILD_ENGINE_BUFFER
   tcase_add_test(tc, evas_object_image_buffer_crop_property);
   tcase_add_test(tc, evas_object_image_buffer_crop_render);
   tcase_add_test(tc, evas_object_image_buffer_crop_clamp);
   tcase_add_test(tc, evas_object_image_buffer_crop_damage);
   tcase_add_test(tc, evas_object_image_buffer_crop_hittest);
   tcase_add_test(tc, evas_object_image_buffer_crop_border);
#endif
}


void evas_test_image_object2(TCase *tc)
{
#if BUILD_LOADER_PNG
#ifdef BUILD_LOADER_JPEG
   /* jpeg takes forever from manual value comparisons */
   tcase_add_loop_test(tc, evas_object_image_all_loader_data, EINA_C_ARRAY_LENGTH(exts) - 2, EINA_C_ARRAY_LENGTH(exts));
#endif
#endif
}
