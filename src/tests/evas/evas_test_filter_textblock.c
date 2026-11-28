#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdint.h>
#include <unistd.h>

#include <Ecore_Evas.h>

#include "evas_suite.h"

/* Filters on a Textblock are applied to spans of its text, in their own path.
 * Its input keeps the colors of the text, so that a filter which only blends
 * it must look like the text without any filter. */

#define W 256
#define H 80
#define COLOR_FONT "DejaVuSans," TESTS_SRC_DIR "/fonts/evas_test_color.ttf"
#define SQUARE "\xf3\xb0\x80\x80"

typedef struct _Scene Scene;
struct _Scene
{
   const char *markup;
   const char *code;        /* of the filter "f", NULL for none */
   const char *next_code;   /* set after a first frame */
   int object_alpha, clip_alpha;
   Eina_Bool redraw;        /* checked on a second frame */
};

typedef struct _Shot Shot;
struct _Shot
{
   Evas_Object *snap;
   const char *file;
};

static int _errors;

static void
_error_count(const Eina_Log_Domain *d, Eina_Log_Level level, const char *file,
             const char *fnc, int line, const char *fmt, void *data,
             va_list args)
{
   if (level <= EINA_LOG_LEVEL_ERR) _errors++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, data, args);
}

static void
_shot_save(void *data, Evas *e, void *event_info EINA_UNUSED)
{
   Shot *s = data;

   evas_event_callback_del(e, EVAS_CALLBACK_RENDER_POST, _shot_save);
   evas_object_image_save(s->snap, s->file, NULL, NULL);
}

static Eina_Bool
_render(const char *engine, const Scene *s, uint32_t *out)
{
   Evas_Object *bg, *clip, *tb, *im;
   Evas_Textblock_Style *style;
   Ecore_Evas *ee, *loader;
   Eina_Tmpstr *file = NULL;
   uint32_t *pixels;
   Shot shot;
   Evas *evas;
   int fd;

   ee = ecore_evas_new(engine, 0, 0, W, H, NULL);
   if (!ee) return EINA_FALSE;
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   evas = ecore_evas_get(ee);
   _errors = 0;
   eina_log_print_cb_set(_error_count, NULL);

   bg = evas_object_rectangle_add(evas);
   evas_object_resize(bg, W, H);
   evas_object_show(bg);
   clip = evas_object_rectangle_add(evas);
   evas_object_color_set(clip, s->clip_alpha, s->clip_alpha, s->clip_alpha,
                         s->clip_alpha);
   evas_object_resize(clip, W, H);
   evas_object_show(clip);

   tb = evas_object_textblock_add(evas);
   style = evas_textblock_style_new();
   evas_textblock_style_set(style, "DEFAULT='font=DejaVuSans:style=Bold "
                            "font_size=40 color=#000'");
   evas_object_textblock_style_set(tb, style);
   if (s->code) efl_gfx_filter_program_set(tb, s->code, "f");
   /* more programs, for the markups which name them */
   efl_gfx_filter_program_set(tb, "blend { color = '#00f' }", "blue");
   efl_gfx_filter_data_set(tb, "tint", "'#0f0'", EINA_TRUE);
   efl_gfx_filter_program_set(tb, "blend { color = tint }", "tinted");
   evas_object_textblock_text_markup_set(tb, s->markup);
   evas_object_move(tb, 8, 8);
   evas_object_resize(tb, W - 16, H - 16);
   evas_object_color_set(tb, s->object_alpha, s->object_alpha,
                         s->object_alpha, s->object_alpha);
   evas_object_clip_set(tb, clip);
   evas_object_show(tb);

   if (s->next_code)
     {
        ecore_evas_manual_render(ee);
        efl_gfx_filter_program_set(tb, s->next_code, "f");
     }

   im = evas_object_image_filled_add(evas);
   evas_object_image_snapshot_set(im, EINA_TRUE);
   evas_object_resize(im, W, H);
   evas_object_show(im);
   fd = eina_file_mkstemp("evas_test_filter_XXXXXX.png", &file);
   fail_if(fd < 0);
   close(fd);
   shot.snap = im;
   shot.file = file;
   if (s->redraw)
     {
        ecore_evas_manual_render(ee);
        evas_damage_rectangle_add(evas, 0, 0, W, H);
     }
   evas_event_callback_add(evas, EVAS_CALLBACK_RENDER_POST, _shot_save, &shot);
   ecore_evas_manual_render(ee);

   loader = ecore_evas_buffer_new(1, 1);
   im = evas_object_image_add(ecore_evas_get(loader));
   evas_object_image_file_set(im, file, NULL);
   pixels = evas_object_image_data_get(im, EINA_FALSE);
   fail_if(!pixels);
   memcpy(out, pixels, W * H * sizeof(uint32_t));
   evas_object_image_data_set(im, pixels);
   ecore_evas_free(loader);
   unlink(file);
   eina_tmpstr_del(file);
   evas_textblock_style_free(style);
   ecore_evas_free(ee);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);

   return EINA_TRUE;
}

/* pixels further apart than antialiasing explains */
static int
_differ(const uint32_t *a, const uint32_t *b)
{
   int count = 0;

   for (int k = 0; k < W * H; k++)
     for (int shift = 0; shift < 24; shift += 8)
       if (abs((int) ((a[k] >> shift) & 0xff) -
               (int) ((b[k] >> shift) & 0xff)) > 24)
         {
            count++;
            break;
         }

   return count;
}

static int
_count(const uint32_t *p, int r, int g, int b)
{
   int count = 0;

   for (int k = 0; k < W * H; k++)
     if ((abs((int) ((p[k] >> 16) & 0xff) - r) < 24) &&
         (abs((int) ((p[k] >> 8) & 0xff) - g) < 24) &&
         (abs((int) (p[k] & 0xff) - b) < 24))
       count++;

   return count;
}

/* the box of what is not white */
static Eina_Rectangle
_box(const uint32_t *p)
{
   int x0 = W, y0 = H, x1 = -1, y1 = -1;

   for (int y = 0; y < H; y++)
     for (int x = 0; x < W; x++)
       if ((p[(y * W) + x] & 0xff) < 128)
         {
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
         }

   return (Eina_Rectangle) { x0, y0, x1 - x0, y1 - y0 };
}

#define TEXT "Filter"
#define SPAN "<gfx_filter=f>Filter</gfx_filter>"

static int
_same_as_plain(const char *engine, const char *name, Scene scene,
               const char *plain_markup)
{
   static uint32_t got[W * H], want[W * H];
   Scene plain = scene;
   int differ;

   plain.markup = plain_markup;
   plain.code = NULL;
   plain.next_code = NULL;
   if (!_render(engine, &plain, want)) return 0;
   if (!_render(engine, &scene, got)) return 0;
   differ = _differ(got, want);
   if ((differ <= 60) && !_errors) return 0;
   fprintf(stderr, "VALUE %s: textblock %s: %d pixels differ from the plain "
           "text, %d errors\n", engine, name, differ, _errors);
   return 1;
}

static void
_textblock_check(const char *engine)
{
   static uint32_t got[W * H], want[W * H];
   Eina_Rectangle a, b;
   int failed = 0;
   Scene s;

#define SCENE(Markup, Code) (Scene) { Markup, Code, NULL, 255, 255, 0 }
   failed += _same_as_plain(engine, "blend", SCENE(SPAN, "blend { }"), TEXT);
   failed += _same_as_plain(engine, "colored text",
                            SCENE("<color=#0a0>" SPAN "</color>", "blend { }"),
                            "<color=#0a0>" TEXT "</color>");
   failed += _same_as_plain(engine, "filtered and plain spans",
                            SCENE("Ab " SPAN " cd", "blend { }"),
                            "Ab " TEXT " cd");
   failed += _same_as_plain(engine, "translucent",
                            (Scene) { SPAN, "blend { }", NULL, 64, 255, 0 }, TEXT);
   failed += _same_as_plain(engine, "clipped",
                            (Scene) { SPAN, "blend { }", NULL, 255, 64, 0 }, TEXT);
   failed += _same_as_plain(engine, "translucent, redrawn",
                            (Scene) { SPAN, "blend { }", NULL, 64, 255, 1 },
                            TEXT);
   failed += _same_as_plain(engine, "after a plain span",
                            SCENE("Ab " SPAN, "blend { }"), "Ab " TEXT);
   failed += _same_as_plain(engine, "after a plain span, with a shadow",
                            SCENE("Ab <style=shadow shadow_color=#f00>" SPAN
                                  "</style>", "blend { }"),
                            "Ab <style=shadow shadow_color=#f00>" TEXT
                            "</style>");
   failed += _same_as_plain(engine, "program changed",
                            (Scene) { SPAN, "fill { color = 'red' }",
                                      "blend { }", 255, 255, 0 }, TEXT);
   failed += _same_as_plain(engine, "program which reads nothing",
                            SCENE("Ab " SPAN, "fill { color = '#00000000' }"),
                            "Ab ");

   /* a filter color multiplies the color of the text */
   s = SCENE("<color=#fff><gfx_filter=f>Filter</gfx_filter></color>",
             "blend { color = '#0000ff' }");
   if (!_render(engine, &s, got)) return;
   if (_count(got, 0, 0, 255) < 200)
     {
        fprintf(stderr, "VALUE %s: textblock filter color: %d blue pixels\n",
                engine, _count(got, 0, 0, 255));
        failed++;
     }

   /* plain text again after filtered spans, of two programs */
   failed += _same_as_plain(engine, "two programs and a plain end",
                            SCENE(SPAN " <gfx_filter=other>x</gfx_filter>"
                                  " end", "blend { }"),
                            TEXT " x end");
   failed += _same_as_plain(engine, "span over two lines",
                            SCENE("<gfx_filter=f>Fil<br/>ter</gfx_filter>",
                                  "blend { }"),
                            "Fil<br/>ter");
   /* white text takes the color of each program */
   s = SCENE("<color=#fff><gfx_filter=blue>Fil</gfx_filter>"
             "<gfx_filter=tinted>ter</gfx_filter></color>", NULL);
   if (!_render(engine, &s, got)) return;
   if ((_count(got, 0, 0, 255) < 80) || (_count(got, 0, 255, 0) < 80) ||
       _errors)
     {
        fprintf(stderr, "VALUE %s: textblock programs and data: %d blue, %d "
                "green, %d errors\n", engine, _count(got, 0, 0, 255),
                _count(got, 0, 255, 0), _errors);
        failed++;
     }

   /* A padding moves the text of the whole block, as that of a style does,
    * and none of the span is cut */
   s = SCENE("Ab " TEXT, NULL);
   if (!_render(engine, &s, want)) return;
   s = SCENE("Ab " SPAN, "padding_set { 6 } blend { }");
   if (!_render(engine, &s, got)) return;
   for (int y = H - 1; y >= 6; y--)
     for (int x = W - 1; x >= 6; x--)
       want[(y * W) + x] = want[((y - 6) * W) + x - 6];
   if ((_differ(got, want) > 60) || _errors)
     {
        fprintf(stderr, "VALUE %s: textblock forced padding: %d pixels differ "
                "from the moved plain text, %d errors\n", engine,
                _differ(got, want), _errors);
        failed++;
     }

   /* a grown outline keeps around the glyphs */
   s = SCENE(TEXT, NULL);
   if (!_render(engine, &s, want)) return;
   s = SCENE(SPAN, "a = buffer { 'alpha' } grow { 3, dst = a } "
             "blend { a, color = 'black' }");
   if (!_render(engine, &s, got)) return;
   a = _box(want);
   b = _box(got);
   /* grow moves edges by less than its radius */
   if ((b.w < a.w + 2) || (b.h < a.h + 2) || (abs(a.x - b.x) > 6) || _errors)
     {
        fprintf(stderr, "VALUE %s: textblock grow covers %d,%d %dx%d, the "
                "text %d,%d %dx%d, %d errors\n", engine, b.x, b.y, b.w, b.h,
                a.x, a.y, a.w, a.h, _errors);
        failed++;
     }

   /* a blur stays where the text is */
   s = SCENE(TEXT, NULL);
   if (!_render(engine, &s, want)) return;
   s = SCENE(SPAN, "blur { 3 }");
   if (!_render(engine, &s, got)) return;
   a = _box(want);
   b = _box(got);
   if ((abs(a.x - b.x) > 3) || (abs(a.y - b.y) > 3) ||
       (abs(a.w - b.w) > 6) || (abs(a.h - b.h) > 6) || _errors)
     {
        fprintf(stderr, "VALUE %s: textblock blur covers %d,%d %dx%d, the "
                "text %d,%d %dx%d, %d errors\n", engine, b.x, b.y, b.w, b.h,
                a.x, a.y, a.w, a.h, _errors);
        failed++;
     }

   /* color glyphs keep their colors */
   s = SCENE("<font=" COLOR_FONT "><gfx_filter=f>Ab" SQUARE
             "</gfx_filter></font>", "blend { }");
   if (!_render(engine, &s, got)) return;
   if ((_count(got, 255, 0, 0) < 200) || (_count(got, 0, 255, 0) < 200) ||
       _errors)
     {
        fprintf(stderr, "VALUE %s: textblock color glyph: %d red, %d green, "
                "%d errors\n", engine, _count(got, 255, 0, 0),
                _count(got, 0, 255, 0), _errors);
        failed++;
     }
   ck_assert_int_eq(failed, 0);
#undef SCENE
}

EFL_START_TEST(evas_filter_textblock)
{
   _textblock_check("buffer");
}
EFL_END_TEST

EFL_START_TEST(evas_filter_gl_textblock)
{
   _textblock_check("opengl_x11");
}
EFL_END_TEST

void evas_test_filter_textblock(TCase *tc)
{
   tcase_add_test(tc, evas_filter_textblock);
   if (getenv("DISPLAY")) tcase_add_test(tc, evas_filter_gl_textblock);
}
