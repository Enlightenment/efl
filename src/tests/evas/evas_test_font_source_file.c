#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
# include <io.h>
#else
# include <unistd.h>
#endif

#define EFL_INTERNAL_UNSTABLE
#include <Eina.h>
#include <Eet.h>
#include <Evas.h>
#include <Evas_Internal.h>
#include <Ecore_Evas.h>

#include "evas_suite.h"
#include "evas_tests_helpers.h"

#define FONT_A TESTS_SRC_DIR "/fonts/evas_test_font.ttf"
#define FONT_B TESTS_SRC_DIR "/../elementary/fonts/Vera.ttf"
#define FONT_KEY "font"
#define SOURCE_NAME "evas-font-source-file.eet"
#define SAMPLE "Test iiiWWW"
#define FONT_SIZE 40

typedef struct _Font_Source
{
   Eina_Tmpstr *path;
   Eina_File *file;
   void *data;
} Font_Source;

static void
_font_source_make(Font_Source *src, const char *ttf, const char *name)
{
   Eina_File *ttf_file, *eet_file;
   Eet_File *ef;
   void *map;
   size_t size;
   int fd;

   fd = eina_file_mkstemp("evas_font_sourceXXXXXX", &src->path);
   fail_if(fd == -1);
   fail_if(close(fd) != 0);

   ttf_file = eina_file_open(ttf, EINA_FALSE);
   fail_if(!ttf_file);
   map = eina_file_map_all(ttf_file, EINA_FILE_SEQUENTIAL);
   fail_if(!map);
   ef = eet_open(src->path, EET_FILE_MODE_WRITE);
   fail_if(!ef);
   fail_if(eet_write(ef, FONT_KEY, map, eina_file_size_get(ttf_file), 0) <= 0);
   fail_if(eet_close(ef) != EET_ERROR_NONE);
   eina_file_map_free(ttf_file, map);
   eina_file_close(ttf_file);

   eet_file = eina_file_open(src->path, EINA_FALSE);
   fail_if(!eet_file);
   size = eina_file_size_get(eet_file);
   map = eina_file_map_all(eet_file, EINA_FILE_SEQUENTIAL);
   fail_if(!map);
   src->data = malloc(size);
   fail_if(!src->data);
   memcpy(src->data, map, size);
   eina_file_map_free(eet_file, map);
   eina_file_close(eet_file);

   src->file = eina_file_virtualize(name, src->data, size, EINA_FALSE);
   fail_if(!src->file);
}

static void
_font_source_free(Font_Source *src)
{
   if (src->file) eina_file_close(src->file);
   free(src->data);
   fail_if(unlink(src->path) != 0);
   eina_tmpstr_del(src->path);
}

static Evas_Object *
_text_add(Evas *evas, const char *source, Eina_File *file)
{
   Evas_Object *to = evas_object_text_add(evas);

   evas_object_text_font_source_set(to, source);
   if (file) evas_object_text_font_source_file_set(to, file);
   evas_object_text_font_set(to, source ? FONT_KEY : NULL, FONT_SIZE);
   evas_object_text_text_set(to, SAMPLE);
   return to;
}

static Evas_Object *
_text_reference_add(Evas *evas, const char *ttf)
{
   Evas_Object *to = evas_object_text_add(evas);

   evas_object_text_font_set(to, ttf, FONT_SIZE);
   evas_object_text_text_set(to, SAMPLE);
   return to;
}

static int
_text_advance_free(Evas_Object *to)
{
   int advance = evas_object_text_horiz_advance_get(to);

   evas_object_del(to);
   return advance;
}

static Evas_Object *
_textblock_add(Evas *evas, Evas_Textblock_Style **style, const char *font,
               const char *source, Eina_File *file)
{
   Evas_Object *tb = evas_object_textblock_add(evas);
   char buf[PATH_MAX + 128];

   *style = evas_textblock_style_new();
   if (source)
     snprintf(buf, sizeof(buf), "DEFAULT='font=%s font_size=%d font_source=%s'",
              font, FONT_SIZE, source);
   else
     snprintf(buf, sizeof(buf), "DEFAULT='font=%s font_size=%d'", font, FONT_SIZE);
   evas_textblock_style_set(*style, buf);
   if (file) evas_object_textblock_font_source_file_set(tb, file);
   evas_object_textblock_style_set(tb, *style);
   evas_object_textblock_text_markup_set(tb, SAMPLE);
   return tb;
}

static int
_textblock_width_free(Evas_Object *tb, Evas_Textblock_Style *style)
{
   Evas_Coord w = 0, h = 0;

   evas_object_textblock_size_formatted_get(tb, &w, &h);
   evas_object_del(tb);
   evas_textblock_style_free(style);
   return w;
}

EFL_START_TEST(evas_test_font_source_file_text_same_name)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Font_Source a, b;
   Evas_Object *to_a, *to_b;
   int advance_a, advance_b, expected_a, expected_b;

   _font_source_make(&a, FONT_A, SOURCE_NAME);
   _font_source_make(&b, FONT_B, SOURCE_NAME);
   fail_if(a.file == b.file);

   expected_a = _text_advance_free(_text_reference_add(evas, FONT_A));
   expected_b = _text_advance_free(_text_reference_add(evas, FONT_B));
   ck_assert_int_ne(expected_a, expected_b);

   /* both objects are alive at once and share the source name */
   to_a = _text_add(evas, SOURCE_NAME, a.file);
   to_b = _text_add(evas, SOURCE_NAME, b.file);
   advance_a = evas_object_text_horiz_advance_get(to_a);
   advance_b = evas_object_text_horiz_advance_get(to_b);
   ck_assert_int_eq(advance_a, expected_a);
   ck_assert_int_eq(advance_b, expected_b);

   evas_object_del(to_a);
   evas_object_del(to_b);

   /* a font that went back to the cache is still not mistaken for the other */
   ck_assert_int_eq(_text_advance_free(_text_add(evas, SOURCE_NAME, b.file)), expected_b);
   ck_assert_int_eq(_text_advance_free(_text_add(evas, SOURCE_NAME, a.file)), expected_a);

   evas_free(evas);
   _font_source_free(&a);
   _font_source_free(&b);
}
EFL_END_TEST

EFL_START_TEST(evas_test_font_source_file_textblock_same_name)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Font_Source a, b;
   Evas_Textblock_Style *style_a, *style_b;
   Evas_Object *tb_a, *tb_b;
   Evas_Coord w_a = 0, w_b = 0, h;
   int expected_a, expected_b;

   _font_source_make(&a, FONT_A, SOURCE_NAME);
   _font_source_make(&b, FONT_B, SOURCE_NAME);

   tb_a = _textblock_add(evas, &style_a, FONT_A, NULL, NULL);
   expected_a = _textblock_width_free(tb_a, style_a);
   tb_b = _textblock_add(evas, &style_b, FONT_B, NULL, NULL);
   expected_b = _textblock_width_free(tb_b, style_b);
   ck_assert_int_ne(expected_a, expected_b);

   tb_a = _textblock_add(evas, &style_a, FONT_KEY, SOURCE_NAME, a.file);
   tb_b = _textblock_add(evas, &style_b, FONT_KEY, SOURCE_NAME, b.file);
   evas_object_textblock_size_formatted_get(tb_a, &w_a, &h);
   evas_object_textblock_size_formatted_get(tb_b, &w_b, &h);
   ck_assert_int_eq(w_a, expected_a);
   ck_assert_int_eq(w_b, expected_b);

   evas_object_del(tb_a);
   evas_textblock_style_free(style_a);
   evas_object_del(tb_b);
   evas_textblock_style_free(style_b);

   /* a font source that is not the file's name is not read from the file */
   tb_a = _textblock_add(evas, &style_a, FONT_KEY, "other-name.eet", a.file);
   ck_assert_int_ne(_textblock_width_free(tb_a, style_a), expected_a);

   evas_free(evas);
   _font_source_free(&a);
   _font_source_free(&b);
}
EFL_END_TEST

EFL_START_TEST(evas_test_font_source_file_textblock_set_late)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Font_Source a;
   Evas_Textblock_Style *style;
   Evas_Object *tb;
   Evas_Coord w = 0, h;
   int expected;

   _font_source_make(&a, FONT_A, SOURCE_NAME);
   tb = _textblock_add(evas, &style, FONT_A, NULL, NULL);
   expected = _textblock_width_free(tb, style);

   /* the file arrives after the text was laid out with a missing font */
   tb = _textblock_add(evas, &style, FONT_KEY, SOURCE_NAME, NULL);
   evas_object_textblock_size_formatted_get(tb, &w, &h);
   ck_assert_int_ne(w, expected);
   evas_object_textblock_font_source_file_set(tb, a.file);
   evas_object_textblock_size_formatted_get(tb, &w, &h);
   ck_assert_int_eq(w, expected);

   evas_object_del(tb);
   evas_textblock_style_free(style);
   evas_free(evas);
   _font_source_free(&a);
}
EFL_END_TEST

EFL_START_TEST(evas_test_font_source_file_outlives_caller)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Font_Source a;
   Evas_Textblock_Style *style;
   Evas_Object *to, *tb;
   Evas_Coord w = 0, h;
   int expected_text, expected_textblock;

   _font_source_make(&a, FONT_A, SOURCE_NAME);
   expected_text = _text_advance_free(_text_reference_add(evas, FONT_A));
   tb = _textblock_add(evas, &style, FONT_A, NULL, NULL);
   expected_textblock = _textblock_width_free(tb, style);

   to = evas_object_text_add(evas);
   evas_object_text_font_source_set(to, SOURCE_NAME);
   evas_object_text_font_source_file_set(to, a.file);
   tb = evas_object_textblock_add(evas);
   style = evas_textblock_style_new();
   evas_textblock_style_set(style, "DEFAULT='font=" FONT_KEY " font_size=40"
                                   " font_source=" SOURCE_NAME "'");
   evas_object_textblock_font_source_file_set(tb, a.file);
   evas_object_textblock_style_set(tb, style);

   /* the objects own a reference: the caller's one may go away. The memory
    * behind the virtual file stays until the objects are deleted. Only
    * valgrind notices a missing reference here. */
   eina_file_close(a.file);
   a.file = NULL;

   evas_object_text_font_set(to, FONT_KEY, FONT_SIZE);
   evas_object_text_text_set(to, SAMPLE);
   ck_assert_int_eq(evas_object_text_horiz_advance_get(to), expected_text);
   evas_object_textblock_text_markup_set(tb, SAMPLE);
   evas_object_textblock_size_formatted_get(tb, &w, &h);
   ck_assert_int_eq(w, expected_textblock);

   evas_object_del(to);
   evas_object_del(tb);
   evas_textblock_style_free(style);
   evas_free(evas);
   _font_source_free(&a);
}
EFL_END_TEST

EFL_START_TEST(evas_test_font_source_file_string_only)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Font_Source a;
   Eina_File *real;
   int expected;

   _font_source_make(&a, FONT_A, SOURCE_NAME);
   expected = _text_advance_free(_text_reference_add(evas, FONT_A));

   /* without a file, the source is opened by its path as before */
   ck_assert_int_eq(_text_advance_free(_text_add(evas, a.path, NULL)), expected);

   /* a real file given with its own name works too */
   real = eina_file_open(a.path, EINA_FALSE);
   fail_if(!real);
   ck_assert_int_eq(_text_advance_free(_text_add(evas, a.path, real)), expected);
   eina_file_close(real);

   evas_free(evas);
   _font_source_free(&a);
}
EFL_END_TEST

EFL_START_TEST(evas_test_font_source_file_change_on_live_object)
{
   Evas *evas = EVAS_TEST_INIT_EVAS();
   Font_Source a, b;
   Evas_Object *to;
   int expected_a, expected_b;

   _font_source_make(&a, FONT_A, SOURCE_NAME);
   _font_source_make(&b, FONT_B, SOURCE_NAME);
   expected_a = _text_advance_free(_text_reference_add(evas, FONT_A));
   expected_b = _text_advance_free(_text_reference_add(evas, FONT_B));
   ck_assert_int_ne(expected_a, expected_b);

   /* the source path holds font A, the file given on top of it font B */
   to = _text_add(evas, a.path, b.file);
   ck_assert_int_eq(evas_object_text_horiz_advance_get(to), expected_b);

   /* the font is not set again: the object must follow the file anyway */
   evas_object_text_font_source_file_set(to, NULL);
   ck_assert_int_eq(evas_object_text_horiz_advance_get(to), expected_a);
   evas_object_text_font_source_file_set(to, b.file);
   ck_assert_int_eq(evas_object_text_horiz_advance_get(to), expected_b);
   evas_object_text_font_source_file_set(to, a.file);
   ck_assert_int_eq(evas_object_text_horiz_advance_get(to), expected_a);

   evas_object_del(to);
   evas_free(evas);
   _font_source_free(&a);
   _font_source_free(&b);
}
EFL_END_TEST

void
evas_test_font_source_file(TCase *tc)
{
   tcase_add_test(tc, evas_test_font_source_file_text_same_name);
   tcase_add_test(tc, evas_test_font_source_file_textblock_same_name);
   tcase_add_test(tc, evas_test_font_source_file_textblock_set_late);
   tcase_add_test(tc, evas_test_font_source_file_outlives_caller);
   tcase_add_test(tc, evas_test_font_source_file_string_only);
   tcase_add_test(tc, evas_test_font_source_file_change_on_live_object);
}
