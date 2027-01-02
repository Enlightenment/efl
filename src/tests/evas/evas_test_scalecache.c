#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <string.h>
#include <time.h>
#include <unistd.h>

#include <Evas.h>
#include <Evas_Loader.h>

#include "../../lib/evas/include/evas_common_private.h"
#include "evas_suite.h"

#define BLOCK_SIZE 8
#define BLOCK_SCALED (BLOCK_SIZE * 2)
#define BLOCK_WAIT_MS 10000

/* A loader whose pixels wait for the test to release them, so that a thread
 * can be held inside an image load. */
static int _block_entered;
static int _block_released;

static Eina_Bool
_block_flag_wait(int *flag, int ms)
{
   struct timespec pause = { 0, 1000 * 1000 };
   int i;

   for (i = 0; i < ms; i++)
     {
        if (__atomic_load_n(flag, __ATOMIC_ACQUIRE)) return EINA_TRUE;
        nanosleep(&pause, NULL);
     }
   return EINA_FALSE;
}

static void *
_block_file_open(Eina_File *f, Eina_Stringshare *key EINA_UNUSED,
                 Evas_Image_Load_Opts *opts EINA_UNUSED,
                 Evas_Image_Animated *animated EINA_UNUSED, int *error)
{
   if (!eina_str_has_extension(eina_file_filename_get(f), ".scaleblock"))
     {
        *error = EVAS_LOAD_ERROR_UNKNOWN_FORMAT;
        return NULL;
     }
   *error = EVAS_LOAD_ERROR_NONE;
   return f;
}

static void
_block_file_close(void *loader_data EINA_UNUSED)
{
}

static Eina_Bool
_block_file_head(void *loader_data EINA_UNUSED, Evas_Image_Property *prop,
                 int *error)
{
   prop->info.w = BLOCK_SIZE;
   prop->info.h = BLOCK_SIZE;
   prop->info.alpha = EINA_TRUE;
   *error = EVAS_LOAD_ERROR_NONE;
   return EINA_TRUE;
}

static Eina_Bool
_block_file_data(void *loader_data EINA_UNUSED, Evas_Image_Property *prop,
                 void *pixels, int *error)
{
   unsigned int *p = pixels;
   unsigned int i;

   __atomic_store_n(&_block_entered, 1, __ATOMIC_RELEASE);
   _block_flag_wait(&_block_released, BLOCK_WAIT_MS);
   for (i = 0; i < (prop->info.w * prop->info.h); i++)
     {
        p[i] = 0xff00ff00;
     }
   *error = EVAS_LOAD_ERROR_NONE;
   return EINA_TRUE;
}

static Evas_Image_Load_Func _block_func =
{
   EVAS_IMAGE_LOAD_VERSION,
   _block_file_open,
   _block_file_close,
   _block_file_head,
   NULL,
   _block_file_data,
   NULL,
   EINA_TRUE,
   EINA_FALSE
};

static int
_block_module_open(Evas_Module *em)
{
   em->functions = (void *)(&_block_func);
   return 1;
}

static void
_block_module_close(Evas_Module *em EINA_UNUSED)
{
}

static const Evas_Module_Api _block_module =
{
   EVAS_MODULE_API_VERSION,
   "scaleblock",
   "none",
   { _block_module_open, _block_module_close }
};

static RGBA_Image *_scaled_src;
static RGBA_Image *_scaled_dst;
static int _size_got;

/* A smooth scale of an image that is not loaded yet, which the scale cache
 * keeps: its pixels are loaded to make the scaled copy. */
static void *
_scale_run(void *data EINA_UNUSED, Eina_Thread thread EINA_UNUSED)
{
   RGBA_Draw_Context *dc = evas_common_draw_context_new();

   evas_common_rgba_image_scalecache_do(&_scaled_src->cache_entry, _scaled_dst,
                                        dc, EINA_TRUE, 0, 0, BLOCK_SIZE, BLOCK_SIZE,
                                        0, 0, BLOCK_SCALED, BLOCK_SCALED);
   evas_common_draw_context_free(dc);
   return NULL;
}

static void *
_size_get_run(void *data EINA_UNUSED, Eina_Thread thread EINA_UNUSED)
{
   evas_common_rgba_image_scalecache_size_get();
   __atomic_store_n(&_size_got, 1, __ATOMIC_RELEASE);
   return NULL;
}

/* While a thread loads the pixels of an image to make a scaled copy of it,
 * the scale cache stays usable: the load also takes the lock of the image
 * cache, and the release of an image takes both locks in the other order. */
EFL_START_TEST(evas_test_scalecache_usable_during_load)
{
   Eina_Tmpstr *path = NULL;
   Evas_Image_Load_Opts lo;
   Eina_Thread scaler, getter;
   RGBA_Draw_Context *dc;
   Eina_Bool entered, got;
   int fd, i, error = 0, cache;

   _block_entered = 0;
   _block_released = 0;
   _size_got = 0;
   ck_assert(evas_module_register(&_block_module, EVAS_MODULE_TYPE_IMAGE_LOADER));
   fd = eina_file_mkstemp("evas_scalecache_XXXXXX.scaleblock", &path);
   ck_assert_int_ge(fd, 0);
   ck_assert_int_eq(write(fd, "scaleblock", 10), 10);
   close(fd);

   memset(&lo, 0, sizeof(lo));
   _scaled_src = evas_common_load_image_from_file(path, NULL, &lo, &error);
   ck_assert_ptr_ne(_scaled_src, NULL);
   ck_assert_ptr_eq(_scaled_src->image.data, NULL);
   _scaled_dst = evas_common_image_new(BLOCK_SCALED, BLOCK_SCALED, 1);
   ck_assert_ptr_ne(_scaled_dst, NULL);

   /* Enough uses for the scale cache to keep a scaled copy. */
   dc = evas_common_draw_context_new();
   for (i = 0; i < 16; i++)
     {
        evas_common_rgba_image_scalecache_prepare(&_scaled_src->cache_entry,
                                                  _scaled_dst, dc, EINA_TRUE,
                                                  0, 0, BLOCK_SIZE, BLOCK_SIZE,
                                                  0, 0, BLOCK_SCALED, BLOCK_SCALED);
     }
   evas_common_draw_context_free(dc);

   ck_assert(eina_thread_create(&scaler, EINA_THREAD_NORMAL, -1, _scale_run, NULL));
   entered = _block_flag_wait(&_block_entered, BLOCK_WAIT_MS);
   got = EINA_FALSE;
   if (entered)
     {
        ck_assert(eina_thread_create(&getter, EINA_THREAD_NORMAL, -1,
                                     _size_get_run, NULL));
        got = _block_flag_wait(&_size_got, 1000);
     }
   __atomic_store_n(&_block_released, 1, __ATOMIC_RELEASE);
   eina_thread_join(scaler);
   if (entered) eina_thread_join(getter);

   evas_common_rgba_image_free(&_scaled_dst->cache_entry);
   /* Out of the image cache, so that nothing refers to the loader any more. */
   cache = evas_common_image_get_cache();
   evas_common_image_set_cache(0);
   evas_cache_image_drop(&_scaled_src->cache_entry);
   evas_common_image_set_cache(cache);
   ck_assert(evas_module_unregister(&_block_module, EVAS_MODULE_TYPE_IMAGE_LOADER));
   unlink(path);
   eina_tmpstr_del(path);

   ck_assert_msg(entered, "the scale did not load the pixels of the image");
   ck_assert_msg(got, "the scale cache was not usable while the pixels loaded");
}
EFL_END_TEST

void
evas_test_scalecache(TCase *tc)
{
   tcase_add_test(tc, evas_test_scalecache_usable_during_load);
}
