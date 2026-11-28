/* Unit test cases for the filters submodule.
 * For now, limited to Evas_Object_Text, but I prefer to separate these
 * functions from the core text object.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>

#ifdef _WIN32
# include <evil_private.h> /* setenv */
#endif

#define EFL_GFX_FILTER_BETA

#include "../../lib/evas/include/evas_common_private.h"
#include "../../lib/evas/include/evas_filter.h"
#include <Ecore_Evas.h>

#include "evas_suite.h"

#define TEST_FONT_NAME "DejaVuSans,UnDotum"
#define TEST_FONT_SOURCE TESTS_SRC_DIR "/fonts/TestFont.eet"
#define EVAS_DATA_DIR TESTS_SRC_DIR "/../../lib/evas"

#define START_FILTER_TEST() \
   Ecore_Evas *ee; Evas *evas; \
   Evas_Object *to; \
   setenv("EVAS_DATA_DIR", EVAS_DATA_DIR, 1); \
   ee = ecore_evas_buffer_new(1, 1); \
   ecore_evas_show(ee); \
   ecore_evas_manual_render_set(ee, EINA_TRUE); \
   evas = ecore_evas_get(ee); \
   evas_font_hinting_set(evas, EVAS_FONT_HINTING_AUTO); \
   to = evas_object_text_add(evas); \
   evas_object_text_font_set(to, TEST_FONT_NAME, 20); \
   evas_object_text_text_set(to, "Tests"); \
   evas_object_show(to); \
   evas_object_text_font_source_set(to, TEST_FONT_SOURCE); \
   do {} while (0)

#define END_FILTER_TEST() \
   evas_object_del(to); \
   ecore_evas_free(ee); \
   do {} while (0)

#ifdef LITTLE_ENDIAN
#define ALPHA 3
#define RGB0 0
#define RGB3 3
#define RED 2
#define GREEN 1
#define BLUE 0
#else
#define ALPHA 0
#define RGB0 1
#define RGB3 4
#define RED 0
#define GREEN 1
#define BLUE 2
#endif


EFL_START_TEST(evas_filter_parser)
{
   Evas_Filter_Program *pgm;

   // It's practically impossible to test all combinations since the language
   // itself is full featured. Let's just ensure that our main functions exist
   // and that calling them (kinda) works.

   setenv("EVAS_DATA_DIR", EVAS_DATA_DIR, 1);

#define CHECK_FILTER(_a, _v) do { \
   pgm = evas_filter_program_new("evas_suite", EINA_TRUE); \
   fail_if(evas_filter_program_parse(pgm, _a) != _v, "Filter test failed (result should be %s):\n%s", # _v, _a); \
   evas_filter_program_del(pgm); \
   } while (0)
#define CHKGOOD(_a) CHECK_FILTER(_a, EINA_TRUE)
#define CHKBAAD(_a) CHECK_FILTER(_a, EINA_FALSE)

   static const char *good [] = {
      // Single command names
      "blend()",
      "blur()",
      "grow(10)",
      "fill()",
      "curve('0:0-255:255')",
      "padding_set(10)",
      "transform(output)",
      // Buffer modes
      "a = buffer() blend()",
      "a = buffer('alpha') blend()",
      "a = buffer('rgba') blend()",
      "a = buffer{src = 'partname'} blend()",
      // Lua comments
      "blend() -- comment",
      "--comment\n blend()",
      "--[[ long comment\n blend() continues --]] blend()",
      // Combinations
      "blend() blend()",
      "m = buffer() transform({ m, op = 'vflip', src = input, oy = 0 })",
      // All default commands
      "blend ({ src = input, dst = output, ox = 0, oy = 0, color = 'white', fillmode = 'none' })",
      "blur ({ rx = 3, ry = nil, type = 'default', ox = 0, oy = 0, color = 'white', src = input, dst = output })",
      "bump ({ map, azimuth = 135.0, elevation = 45.0, depth = 8.0, specular = 0.0,"
              "color = 'white', compensate = false, src = input, dst = output,"
              "black = 'black', white = 'white', fillmode = 'repeat' })",
      "curve ({ points, interpolation = 'linear', channel = 'rgb', src = input, dst = output })",
      "m = buffer ('rgba') displace ({ m, intensity = 10, flags = 'default', src = input, dst = output, fillmode = 'repeat' })",
      "fill ({ dst = output, color = 'transparent', l = 0, r = 0, t = 0, b = 0 })",
      "grow ({ radius, smooth = true, src = input, dst = output })",
      "m = buffer('alpha') mask ({ m, src = input, dst = output, color = 'white', fillmode = 'repeat' })",
      "transform ({ output, op = 'vflip', src = input, oy = 0 })",
      "padding_set ({ 1, 2, 3, 4 })",
      NULL
   };

   static const char *bad[] = {
      "", // Empty filters should fail
      "function run () blend () end", // run() won't be called, filter is empty
      // All default commands with one extra invalid argument
      "blend ({ src = input, dst = output, ox = 0, oy = 0, color = 'white', fillmode = 'none', invalid = 42 })",
      "blur ({ rx = 3, ry = nil, type = 'default', ox = 0, oy = 0, color = 'white', src = input, dst = output, invalid = 42 })",
      "bump ({ map, azimuth = 135.0, elevation = 45.0, depth = 8.0, specular = 0.0,"
              "color = 'white', compensate = false, src = input, dst = output,"
              "black = 'black', white = 'white', fillmode = 'repeat', invalid = 42 })",
      "curve ({ points, interpolation = 'linear', channel = 'rgb', src = input, dst = output, invalid = 42 })",
      "m = buffer ('rgba') displace ({ m, intensity = 10, flags = 'default', src = input, dst = output, fillmode = 'repeat', invalid = 42 })",
      "fill ({ dst = output, color = 'transparent', l = 0, r = 0, t = 0, b = 0, invalid = 42 })",
      "grow ({ radius, smooth = true, src = input, dst = output, invalid = 42 })",
      "m = buffer('alpha') mask ({ m, src = input, dst = output, color = 'white', fillmode = 'repeat', invalid = 42 })",
      "transform ({ output, op = 'vflip', src = input, oy = 0, invalid = 42 })",
      "padding_set ({ 1, 2, 3, 4, invalid = 42 })",
      // Wrong order of arguments
      "blur({ 1, ry=12, ox=24, 43 })",
      //"blur({ 1, ox=24, 43 })", // not sure if that's possible to fix with lua
      // Some early check failures
      //"m = buffer ('alpha') displace ({ m, intensity = 10, flags = 'default', src = input, dst = output, fillmode = 'repeat' })",
      "m = buffer ('rgba') displace ({ m, intensity = 10, flags = 'invalid', src = input, dst = output, fillmode = 'repeat', invalid = 42 })",
      NULL
   };

   fprintf(stderr, "Evas filters tests: start invalid cases. Ignore the following ERRs.\n");
   fail_if(evas_filter_program_parse(NULL, "blend()"));

   pgm = evas_filter_program_new("evas_suite", EINA_TRUE);
   fail_if(evas_filter_program_parse(pgm, NULL));
   fprintf(stderr, "Evas filters tests: end of invalid cases.\n");
   evas_filter_program_del(pgm);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
   for (int k = 0; good[k]; k++)
     CHKGOOD(good[k]);
#pragma GCC diagnostic pop

   fprintf(stderr, "Evas filters tests: start invalid cases. Ignore the following ERRs.\n");
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
   for (int k = 0; bad[k]; k++)
     CHKBAAD(bad[k]);
#pragma GCC diagnostic pop
   fprintf(stderr, "Evas filters tests: end of invalid cases.\n");

   // All colors -- FIXME: need to check actual color value
   static const char *colors [] = {
      "white",
      "black",
      "red",
      "green",
      "blue",
      "darkblue",
      "yellow",
      "magenta",
      "cyan",
      "orange",
      "purple",
      "brown",
      "maroon",
      "lime",
      "gray",
      "grey",
      "silver",
      "olive",
      "invisible",
      "transparent",
      "#ABC",
      "#ABCF",
      "#AABBCC",
      "#AABBCCFF",
      "WHITE",
      "White"
   };

   for (size_t c = 0; c < sizeof(colors) / sizeof(colors[0]); c++)
     {
        char buf[64];
        sprintf(buf, "blend { color = '%s' }", colors[c]);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        CHKGOOD(buf);
#pragma GCC diagnostic pop
     }

   // fillmodes are parsed when converting from instructions to commands
}
EFL_END_TEST

struct Filter_Test_Case {
   int l, r, t, b;
   const char *code;
   const char *source;
};

/*
 * The following test case are tailored to cover as much code as possible in
 * evas/filters. This is a bit artificial, but at least we'll verify that all
 * filters produce something and not garbage data.
 *
 * NOTE: If the filters fail to link (program_use()), then Evas_Object_Text
 * will fallback to normal rendering. As a consequence, the pixels will look
 * fine, and there won't be an error.
 */
static struct Filter_Test_Case _test_cases[] = {
   // Single filters. Blend can be used to ensure all filters are valid.
   { 0, 0, 0, 0, "blend ()", NULL },
   { 7, 0, 11, 0, "blend ({ ox = -7, oy = -11 })", NULL },
   { 0, 7, 0, 11, "blend ({ ox = 7, oy = 11 })", NULL },
   { 0, 0, 0, 0, "a = buffer ({ 'rgba' }) b = buffer ({ 'alpha' }) blend ({ dst = a }) blend ({ src = a, dst = b }) blend ({ b })", NULL },

   { 5, 5, 7, 7, "blur ({ rx = 5, ry = 7 })", NULL },
   { 0, 0, 5, 5, "blur ({ rx = 0, ry = 5, type = 'box' })", NULL },
   { 0, 0, 5, 5, "a = buffer ({ 'rgba' })  blend ({ dst = a })  blur ({ src = a, rx = 0, ry = 5, type = 'box' })", NULL },
   { 5, 5, 0, 0, "blur ({ rx = 5, ry = 0, type = 'gaussian' })", NULL },
   { 5, 15, 7, 0, "blur ({ rx = 5, ry = 0, ox = 10, oy = -7, type = 'default' })", NULL },

   { 5, 5, 5, 5, "grow ({ 5 })", NULL },

   { 0, 0, 0, 0, "a = buffer ({ 'alpha' }) blend ({ dst = a }) curve ({ '0:0-255:255', src = a,dst = a }) blend ({ a })", NULL },
   { 0, 0, 0, 0, "a = buffer ({ 'alpha' }) blend ({ dst = a }) curve ({ '0:0-255:255',dst = a }) blend ({ a })", NULL },
// these are broken - why? it's not the interpolation...
//   { 0, 0, 0, 0, "a = buffer ({ 'rgba' }) blend ({ dst = a }) curve ({ '0:0-255:255', src = a, channel = 'r' })", NULL },
//   { 0, 0, 0, 0, "a = buffer ({ 'rgba' }) blend ({ dst = a }) curve ({ '0:128-128:0', src = a, channel = 'rgb', interpolation = 'none' })", NULL },

   { 0, 0, 0, 0, "fill ({ color = 'red' })", NULL },

   { 0, 0, 0, 0, "a = buffer ({ 'alpha' }) blend ({ dst = a }) mask ({ a })", NULL },
   { 0, 0, 0, 0, "a = buffer ({ 'alpha' }) b = buffer ({ 'alpha' }) blend ({ dst = a }) mask ({ a,dst = b }) blend ({ b })", NULL },
   { 0, 0, 0, 0, "a = buffer ({ 'rgba' }) blend ({ dst = a }) mask ({ a })", NULL },
   { 0, 0, 0, 0, "a = buffer ({ 'rgba' }) blend ({ dst = a }) mask ({ mask=input, src = a })", NULL },
   { 0, 0, 0, 0, "a = buffer ({ 'rgba' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = 'red' }) blend ({ dst = a }) mask ({ a, src = b })", NULL },

   // Note: 'alpha' bump is not tested. Its render quality must be improved first.
   { 0, 0, 0, 0, "a = buffer ({ 'alpha' }) blend ({ dst = a }) bump ({ a })", NULL },
   { 0, 0, 0, 0, "a = buffer ({ 'alpha' }) blend ({ dst = a }) bump ({ a,compensate=yes,specular=10.0 })", NULL },

   { 7, 7, 7, 7, "a = buffer ({ 'alpha' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = '#330' }) displace ({ map = b, src = input, dst = a, intensity = 7 }) blend ({ a })", NULL },
   { 7, 7, 7, 7, "a = buffer ({ 'rgba' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = '#330' }) blend ({ dst = a }) displace ({ map = b, src = a, intensity = 7 })", NULL },
   { 7, 7, 7, 7, "a = buffer ({ 'rgba' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = '#330' }) blend ({ dst = a }) displace ({ map = b, src = a, intensity = 7 })", NULL },
   { 7, 7, 7, 7, "a = buffer ({ 'rgba' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = '#330' }) blend ({ dst = a }) displace ({ map = b, src = a, intensity = 7, flags = 'default' })", NULL },
   { 7, 7, 7, 7, "a = buffer ({ 'rgba' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = '#330' }) blend ({ dst = a }) displace ({ map = b, src = a, intensity = 7, flags = 'nearest' })", NULL },
   { 7, 7, 7, 7, "a = buffer ({ 'rgba' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = '#330' }) blend ({ dst = a }) displace ({ map = b, src = a, intensity = 7, flags = 'smooth' })", NULL },
   { 7, 7, 7, 7, "a = buffer ({ 'rgba' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = '#330' }) blend ({ dst = a }) displace ({ map = b, src = a, intensity = 7, flags = 'nearest_stretch' })", NULL },
   { 7, 7, 7, 7, "a = buffer ({ 'rgba' }) b = buffer ({ 'rgba' }) blend ({ dst = b, color = '#330' }) blend ({ dst = a }) displace ({ map = b, src = a, intensity = 7, flags = 'smooth_stretch' })", NULL },

   /* Transform filter. TODO: Improve API and test it more */
   { 0, 0, 0, 40, "a = buffer ({ 'alpha' }) transform ({ a, 'vflip', oy = 20 }) blend ({ src = a })", NULL },
   { 0, 0, 40, 0, "a = buffer ({ 'alpha' }) transform ({ a, 'vflip', oy = -20 }) blend ({ src = a })", NULL },
   { 0, 0, 0, 40, "a = buffer ({ 'alpha' }) blend ({ dst = a }) transform ({ a, 'vflip', oy = 20, src = a }) blend ({ src = a })", NULL },

   // Filter combos. TODO: Add some more tricky cases : })
   { 3, 5, 7, 11, "blend ({ ox = -3, oy = 11 })  blend ({ ox = 5, oy = -7 })", NULL },
   { 15, 15, 15, 15, "a = buffer ({ 'rgba' }) grow ({ 10,dst = a }) blur ({ 5, src = a })", NULL },
   { 10, 15, 10, 17, "a = buffer ({ 'alpha' }) blend ({ dst = a, ox = 5, oy = 7 }) blur ({ 10, src = a }) blend ({ ox = -6, oy = -9 })", NULL },
   { 5, 5, 5, 5, "a = buffer ({ 'alpha' }) blur ({ 5,dst = a }) bump ({ a, azimuth = 45.0, color = 'yellow' })", NULL },

   // Proxy tests  ({ RECT as a proxy object })
   { 0, 0, 0, 0, "m = buffer ({ src = 'rect' }) mask ({ m, fillmode = 'none' })", "rect" },
   { 0, 0, 0, 0, "m = buffer ({ src = 'rect' }) mask ({ m, fillmode = 'repeat_x_stretch_y' })", "rect" },
   { 0, 0, 0, 0, "m = buffer ({ src = 'rect' }) mask ({ m, fillmode = 'repeat' })", "rect" },
   { 0, 0, 0, 0, "m = buffer ({ src = 'rect' }) mask ({ m, fillmode = 'stretch' })", "rect" },
   { 0, 0, 0, 0, "m = buffer ({ src = 'rect' }) b = buffer ({ 'rgba' }) blend ({ m,dst = b, fillmode = 'repeat_x_stretch_y' }) blend ()", "rect" },

   // Padding_set
   { 11, 22, 33, 44, "padding_set ({ 11,22,33,44 }) blend ()", NULL }
};

static const int _test_cases_count = sizeof(_test_cases) / sizeof(_test_cases[0]);

EFL_START_TEST(evas_filter_text_padding_test)
{
   START_FILTER_TEST();
   Evas_Coord x, y, w, h, W, H;
   int l, r, t, b;

   evas_object_geometry_get(to, &x, &y, &w, &h);
   //fprintf(stderr, "Geometry: %dx%d+%d,%d\n", w, h, x, y);

   for (int k = 0; k < _test_cases_count; k++)
     {
        struct Filter_Test_Case *tc = &(_test_cases[k]);
        l = r = t = b = 0;

        // Don't test proxy cases here.
        if (tc->source) continue;

        efl_gfx_filter_program_set(to, tc->code, "evas_test_filter");
        evas_object_text_style_pad_get(to, &l, &r, &t, &b);
        evas_object_geometry_get(to, NULL, NULL, &W, &H);
        //fprintf(stderr, "Case %d: %dx%d for padding %d,%d,%d,%d\n", k, W, H, l, r, t, b);

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        fail_if((l != tc->l) || (r != tc->r) || (t != tc->t) || (b != tc->b),
                "Failed on invalid padding with '%s'\n", tc->code);
        fail_if((W != (tc->l + tc->r + w)) || (H != (tc->t + tc->b + h)),
                "Failed on invalid geometry with '%s'\n", tc->code);
#pragma GCC diagnostic pop
     }

   END_FILTER_TEST();
}
EFL_END_TEST

/* This will only check that all pixels are valid premultiplied values
 * and that they are not all zero.
 */
static Eina_Bool
_ecore_evas_pixels_check(Ecore_Evas *ee)
{
   const DATA32 *pixels;
   Eina_Bool nonzero = EINA_FALSE;
   int w = 0, h = 0;

   pixels = ecore_evas_buffer_pixels_get(ee);
   if (!pixels) return EINA_FALSE;

   ecore_evas_geometry_get(ee, NULL, NULL, &w, &h);
   if (!w || !h) return EINA_FALSE;

   for (int k = w * h; k; k--, pixels++)
     {
        DATA8 *rgba = (DATA8 *) pixels;

        if (*pixels && (*pixels != 0xFF000000)) nonzero = EINA_TRUE;
        if (rgba[ALPHA] < rgba[RED])
          {
             fprintf(stderr, "Invalid RGBA  R value! must %i < %i\n", rgba[ALPHA], rgba[RED]);
             return EINA_FALSE;
          }
        if (rgba[ALPHA] < rgba[GREEN])
          {
             fprintf(stderr, "Invalid RGBA  G value! must %i < %i\n", rgba[ALPHA], rgba[GREEN]);
             return EINA_FALSE;
          }
        if (rgba[ALPHA] < rgba[BLUE])
          {
             fprintf(stderr, "Invalid RGBA  B value! must %i < %i\n", rgba[ALPHA], rgba[BLUE]);
             return EINA_FALSE;
          }
     }

   if (!nonzero) fprintf(stderr, "All pixels are empty!\n");
   return nonzero;
}

EFL_START_TEST(evas_filter_text_render_test)
{
   Evas_Filter_Program *pgm;

   /* FIXME:
    * START_FILTER_TEST should be here instead of in the for loop
    * But there seems to be a problem with ecore_evas_buffer as the second
    * call to pixels_get will return some garbage. Always.
    */

   for (int k = 0; k < _test_cases_count; k++)
     {
        START_FILTER_TEST();

        Evas_Object *rect, *o = NULL, *o2 = NULL;
        Evas_Coord w, h;

        ecore_evas_alpha_set(ee, EINA_TRUE);
        ecore_evas_transparent_set(ee, EINA_TRUE);

        rect = evas_object_rectangle_add(evas);
        evas_object_color_set(rect, 0, 0, 0, 0);
        evas_object_move(rect, 0, 0);
        evas_object_stack_below(rect, to);
        evas_object_show(rect);

        struct Filter_Test_Case *tc = &(_test_cases[k]);
        w = h = 0;

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        CHKGOOD(tc->code);
#pragma GCC diagnostic pop
        if (tc->source)
          {
             o = evas_object_rectangle_add(evas);
             evas_object_color_set(o, 0, 255, 0, 255);
             evas_object_move(o, -999, -9999);
             evas_object_resize(o, 10, 10);
             evas_object_show(o);
             efl_gfx_color_set(to, 255, 255, 255, 255);
             efl_gfx_filter_source_set(to, tc->source, o);
             efl_gfx_filter_program_set(to, tc->code, "evas_test_filter");
             o2 = efl_gfx_filter_source_get(to, tc->source);
             fail_if(o != o2);
          }
        else
          {
             efl_gfx_color_set(to, 255, 255, 255, 255);
             efl_gfx_filter_program_set(to, tc->code, "evas_test_filter");
          }

        evas_object_geometry_get(to, NULL, NULL, &w, &h);
        ecore_evas_resize(ee, w, h);
        evas_object_resize(to, w, h);
        evas_object_resize(rect, w, h);

        ecore_evas_manual_render(ee);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
        fail_if(!_ecore_evas_pixels_check(ee),
                "Render test failed with: [%dx%d] '%s'", w, h, tc->code);
#pragma GCC diagnostic pop

        evas_object_del(o);
        evas_object_del(rect);
        END_FILTER_TEST();
     }

}
EFL_END_TEST

static inline Eina_Bool
strequal(const char *a, const char *b)
{
   if (a == b) return 1;
   if (!a || !b) return 0;
   return !strcmp(a, b);
}

EFL_START_TEST(evas_filter_state_test)
{
   /* dumb code testing state values */
   static const char *code =
         "c = data and color{data.r, data.g, data.b} or color(state.color)\n"
         "blur { state.scale * 10 * state.pos }\n"
         "blend { ox = state.next.value * 10 }\n"
         "fill { color = c }";

   const unsigned int *pixels;
   const char *s1, *s2;
   double v1, v2, p;

   START_FILTER_TEST();
   ecore_evas_alpha_set(ee, EINA_TRUE);
   ecore_evas_transparent_set(ee, EINA_TRUE);

   evas_object_color_set(to, 255, 0, 0, 255);
   efl_gfx_filter_program_set(to, code, "merf");
   efl_gfx_filter_state_set(to, "state1", 0.0, "state2", 1.0, 0.5);

   /* check pixels */
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
   fail_if(!pixels || (*pixels != 0xFFFF0000),
           "state render test failed: %p (%#x)", pixels, pixels ? *pixels : 0);
#pragma GCC diagnostic pop

   efl_gfx_filter_state_get(to, &s1, &v1, &s2, &v2, &p);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
   fail_unless(strequal(s1, "state1") && strequal(s2, "state2") && EINA_DBL_EQ(v1, 0.0) && EINA_DBL_EQ(v2, 1.0) && EINA_DBL_EQ(p, 0.5),
               "got: %s %f %s %f %f", s1, v1, s2, v2, p);
#pragma GCC diagnostic pop

   /* data test */
   efl_gfx_filter_data_set(to, "data", "{r=0, g=255, b=0, a=255}", 1);
   ecore_evas_manual_render(ee);
   pixels = ecore_evas_buffer_pixels_get(ee);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
   fail_if(!pixels || (*pixels != 0xFF00FF00),
           "state render test failed: %p (%#x)", pixels, pixels ? *pixels : 0);
#pragma GCC diagnostic pop

   END_FILTER_TEST();
}
EFL_END_TEST

EFL_START_TEST(evas_filter_parser_missing_lua_classes)
{
   Evas_Filter_Program *pgm;

   setenv("EFL_EVAS_FILTER_LUA_PREFIX", TESTS_BUILD_DIR "/no-such-dir", 1);

   pgm = evas_filter_program_new("evas_suite", EINA_TRUE);
   ck_assert(!evas_filter_program_parse(pgm, "blend()"));
   evas_filter_program_del(pgm);

   unsetenv("EFL_EVAS_FILTER_LUA_PREFIX");
}
EFL_END_TEST

EFL_START_TEST(evas_filter_group_forwards_test)
{
   Ecore_Evas *ee;
   Evas *evas;
   Evas_Smart *smart;
   Evas_Object *group;
   Evas_Smart_Class sc = EVAS_SMART_CLASS_INIT_NAME_VERSION("FilterGroup");
   const char *code = NULL, *name = NULL, *s1 = NULL, *s2 = NULL, *value = NULL;
   Eina_Bool execute = EINA_TRUE;
   double v1 = 1.0, v2 = 1.0, p = 1.0;

   setenv("EVAS_DATA_DIR", EVAS_DATA_DIR, 1);
   ee = ecore_evas_buffer_new(1, 1);
   evas = ecore_evas_get(ee);
   smart = evas_smart_class_new(&sc);
   fail_if(!smart);
   group = evas_object_smart_add(evas, smart);
   fail_if(!group);

   efl_gfx_filter_program_get(group, &code, &name);
   fail_if(code || name);
   efl_gfx_filter_state_get(group, &s1, &v1, &s2, &v2, &p);
   fail_if(s1 || s2 || !EINA_DBL_EQ(v1, 0.0) || !EINA_DBL_EQ(v2, 0.0) || !EINA_DBL_EQ(p, 0.0));
   efl_gfx_filter_data_get(group, "data", &value, &execute);
   fail_if(value || execute);

   efl_gfx_filter_program_set(group, "blur { 2 }", "group_filter");
   efl_gfx_filter_program_get(group, &code, &name);
   fail_if(!strequal(code, "blur { 2 }") || !strequal(name, "group_filter"));

   efl_gfx_filter_state_set(group, "state1", 0.25, "state2", 0.75, 0.5);
   efl_gfx_filter_state_get(group, &s1, &v1, &s2, &v2, &p);
   fail_if(!strequal(s1, "state1") || !strequal(s2, "state2"));
   fail_if(!EINA_DBL_EQ(v1, 0.25) || !EINA_DBL_EQ(v2, 0.75) || !EINA_DBL_EQ(p, 0.5));

   efl_gfx_filter_data_set(group, "data", "{r=0}", EINA_FALSE);
   efl_gfx_filter_data_get(group, "data", &value, &execute);
   fail_if(!strequal(value, "{r=0}") || execute);

   evas_object_del(group);
   evas_smart_free(smart);
   ecore_evas_free(ee);
}
EFL_END_TEST

/* The GL engine renders filters in its own buffers, so their content is
 * checked on a GL canvas, read back through a snapshot. These tests need a
 * display: without one they have nothing to run on, as the Evas GL tests. */
#define GL_W 512
#define GL_H 256

typedef struct _Gl_Canvas Gl_Canvas;
struct _Gl_Canvas
{
   Ecore_Evas *ee, *loader;
   Evas_Object *text, *snap;
   Eina_Tmpstr *file;
   Eina_Bool saved;
};

static void
_gl_snapshot_save(void *data, Evas *e EINA_UNUSED, void *event_info EINA_UNUSED)
{
   Gl_Canvas *c = data;

   c->saved = evas_object_image_save(c->snap, c->file, NULL, NULL);
}

static Eina_Bool
_engine_canvas_new(Gl_Canvas *c, const char *engine)
{
   Evas_Object *bg;
   Evas *evas;

   c->ee = ecore_evas_new(engine, 0, 0, GL_W, GL_H, NULL);
   if (!c->ee)
     {
        printf("Could not create a %s canvas, skipping.\n", engine);
        return EINA_FALSE;
     }
   ecore_evas_show(c->ee);
   ecore_evas_manual_render_set(c->ee, EINA_TRUE);
   evas = ecore_evas_get(c->ee);
   evas_font_hinting_set(evas, EVAS_FONT_HINTING_AUTO);
   evas_font_path_append(evas, TESTS_SRC_DIR "/fonts");

   bg = evas_object_rectangle_add(evas);
   evas_object_resize(bg, GL_W, GL_H);
   evas_object_show(bg);

   c->text = evas_object_text_add(evas);
   evas_object_text_font_set(c->text, "DejaVuSans,UnDotum", 80);
   evas_object_text_text_set(c->text, "Filter");
   evas_object_show(c->text);

   c->snap = evas_object_image_filled_add(evas);
   evas_object_image_snapshot_set(c->snap, EINA_TRUE);
   evas_object_resize(c->snap, GL_W, GL_H);
   evas_object_show(c->snap);

   evas_event_callback_add(evas, EVAS_CALLBACK_RENDER_POST, _gl_snapshot_save, c);
   c->loader = ecore_evas_buffer_new(1, 1);

   return EINA_TRUE;
}

static Eina_Bool
_gl_canvas_new(Gl_Canvas *c)
{
   return _engine_canvas_new(c, "opengl_x11");
}

static void
_gl_canvas_free(Gl_Canvas *c)
{
   ecore_evas_free(c->loader);
   ecore_evas_free(c->ee);
}

/* Renders the text through a filter and returns a copy of the frame. */
static DATA32 *
_gl_filter_render(Gl_Canvas *c, const char *code)
{
   Evas_Object *im;
   DATA32 *pixels, *copy;
   int w = 0, h = 0;
   int fd;

   /* a file per frame: a reused name could be served from the image cache */
   fd = eina_file_mkstemp("evas_test_filter_XXXXXX.png", &c->file);
   fail_if(fd < 0);
   close(fd);

   efl_gfx_filter_program_set(c->text, code, "evas_test_filter");
   evas_damage_rectangle_add(ecore_evas_get(c->ee), 0, 0, GL_W, GL_H);
   c->saved = EINA_FALSE;
   ecore_evas_manual_render(c->ee);
   fail_if(!c->saved);

   im = evas_object_image_add(ecore_evas_get(c->loader));
   evas_object_image_file_set(im, c->file, NULL);
   evas_object_image_size_get(im, &w, &h);
   fail_if((w != GL_W) || (h != GL_H));
   pixels = evas_object_image_data_get(im, EINA_FALSE);
   fail_if(!pixels);
   copy = malloc(GL_W * GL_H * sizeof(DATA32));
   fail_if(!copy);
   memcpy(copy, pixels, GL_W * GL_H * sizeof(DATA32));
   evas_object_image_data_set(im, pixels);
   evas_object_del(im);
   unlink(c->file);
   eina_tmpstr_del(c->file);

   return copy;
}

/* The text is rendered into an alpha buffer: its own color must not reach
 * the filter, which picks the one it blends with. */
EFL_START_TEST(evas_filter_gl_text_color)
{
   Gl_Canvas c;

   if (_gl_canvas_new(&c))
     {
        DATA32 *pixels;
        Eina_Bool blue = EINA_FALSE;

        evas_object_color_set(c.text, 0, 0, 0, 255);
        pixels = _gl_filter_render(&c, "blend { color = '#0000ff' }");
        for (int k = 0; k < GL_W * GL_H; k++)
          {
             /* GL dithers, so not exactly the color asked for */
             const DATA32 p = pixels[k];

             if (((p & 0xff) > 0xf0) && (((p >> 16) & 0xff) < 0x10) &&
                 (((p >> 8) & 0xff) < 0x10))
               blue = EINA_TRUE;
          }
        fail_if(!blue);
        free(pixels);
        _gl_canvas_free(&c);
     }
}
EFL_END_TEST

/* A filter must not see what earlier filters left in GPU memory: after an
 * animation of its radius, a blur renders the same pixels as on a canvas
 * which never ran a filter before. */
static DATA32 *
_gl_filter_animate(int from, int to)
{
   Gl_Canvas c;
   DATA32 *pixels = NULL;
   char code[64];

   if (!_gl_canvas_new(&c)) return NULL;
   evas_object_color_set(c.text, 0, 0, 0, 255);
   for (int radius = from; radius <= to; radius++)
     {
        free(pixels);
        snprintf(code, sizeof(code),
                 "padding_set { 100 } blur { %d, color = 'black' }", radius);
        evas_object_move(c.text, -100, -60);
        pixels = _gl_filter_render(&c, code);
     }
   _gl_canvas_free(&c);

   return pixels;
}

EFL_START_TEST(evas_filter_gl_buffers_start_empty)
{
   DATA32 *animated, *alone;

   animated = _gl_filter_animate(1, 12);
   alone = _gl_filter_animate(12, 12);
   if (animated && alone)
     {
        int differ = 0;

        for (int k = 0; k < GL_W * GL_H; k++)
          if (abs((int) (animated[k] & 0xff) - (int) (alone[k] & 0xff)) > 8)
            differ++;
        ck_assert_int_eq(differ, 0);
     }
   free(animated);
   free(alone);
}
EFL_END_TEST

typedef struct _Gl_Case Gl_Case;
struct _Gl_Case
{
   const char *code;
   const char *reference; /* what software renders, NULL for the same code */
};

static DATA32 *
_engine_filter_render(const char *engine, const char *code)
{
   Gl_Canvas c;
   DATA32 *pixels;

   if (!_engine_canvas_new(&c, engine)) return NULL;
   evas_object_color_set(c.text, 0, 0, 0, 255);
   pixels = _gl_filter_render(&c, code);
   _gl_canvas_free(&c);

   return pixels;
}

/* Pixels which are not close to the software rendering. The engines do not
 * blur and antialias identically, so this is for wrong colors and shapes. */
static int
_gl_software_differ(const Gl_Case *t)
{
   DATA32 *sw, *gl;
   int differ = 0;

   gl = _engine_filter_render("opengl_x11", t->code);
   if (!gl) return 0;
   sw = _engine_filter_render("buffer", t->reference ? t->reference : t->code);
   fail_if(!sw);
   for (int k = 0; k < GL_W * GL_H; k++)
     for (int shift = 0; shift < 24; shift += 8)
       if (abs((int) ((gl[k] >> shift) & 0xff) -
               (int) ((sw[k] >> shift) & 0xff)) > 64)
         {
            differ++;
            break;
         }
   free(sw);
   free(gl);

   return differ;
}

static void
_gl_cases_check(const Gl_Case *cases, int count)
{
   int failed = 0;

   for (int k = 0; k < count; k++)
     {
        int differ = _gl_software_differ(&cases[k]);

        if (differ <= 100) continue;
        fprintf(stderr, "%d pixels differ from software with: %s\n",
                differ, cases[k].code);
        failed++;
     }
   ck_assert_int_eq(failed, 0);
}

EFL_START_TEST(evas_filter_gl_inverse_color)
{
   static const Gl_Case cases[] = {
      { "c = buffer { 'rgba' } blend { dst = c, color = 'red' } "
        "inverse_color { src = c }", NULL },
   };

   _gl_cases_check(cases, EINA_C_ARRAY_LENGTH(cases));
}
EFL_END_TEST

/* An alpha buffer holds coverage only: whatever is drawn in it, the color is
 * not kept, and an RGBA source leaves its luminance or alpha. Each program
 * ends by coloring that buffer in blue, so a color which stayed shows up. */
#define A "a = buffer { 'alpha' } "
#define C "c = buffer { 'rgba' } blend { dst = c, color = 'red' } "
#define SHOW " blend { a, color = 'blue' }"
#define TEXT A "blend { dst = a }" SHOW

EFL_START_TEST(evas_filter_gl_alpha_writes)
{
   static const Gl_Case cases[] = {
      { A "blend { dst = a, color = 'red' }" SHOW, NULL },
      { A "blend { dst = a, color = 'red', fillmode = 'none' }" SHOW, NULL },
      { A "blend { dst = a } fill { dst = a, color = 'red' }" SHOW, NULL },
      { A "blend { dst = a } fill { dst = a, color = '#ff000080' }" SHOW, NULL },
      { A "blur { 2, dst = a, color = 'red' }" SHOW, NULL },
      { C A "blend { src = c, dst = a }" SHOW, NULL },
      { C A "blend { src = c, dst = a, alphaonly = true }" SHOW, NULL },
      { C A "blur { 2, src = c, dst = a }" SHOW, NULL },
      /* large radii take another path in GL: downscale, blur, upscale */
      { C A "blur { 12, src = c, dst = a }" SHOW, NULL },
      { A "blur { 12, dst = a, color = 'red' }" SHOW, NULL },
      { A "curve { points = '0:255-255:0', src = input, dst = a }" SHOW, NULL },
      { A "grayscale { src = input, dst = a }" SHOW, NULL },
      { A "inverse_color { src = input, dst = a }" SHOW, NULL },
      { C A "grayscale { src = c, dst = a }" SHOW, NULL },
      { C A "inverse_color { src = c, dst = a }" SHOW, NULL },
      { "m = buffer { 'rgba' } fill { dst = m, color = '#808080' } "
        A "displace { m, src = input, dst = a, intensity = 4 }" SHOW, NULL },
      { C "m = buffer { 'rgba' } fill { dst = m, color = '#808080' } "
        A "displace { m, src = c, dst = a, intensity = 4 }" SHOW, NULL },
      /* transform runs in software: alpha buffers are read back and written */
      { A "b = buffer { 'alpha' } blend { dst = a } "
        "transform { op = 'vflip', src = a, dst = b } "
        "blend { b, color = 'blue' }", NULL },
      { A "b = buffer { 'alpha' } blend { dst = a } "
        "transform { op = 'vflip', src = a, dst = b } "
        "blur { 2, src = b, dst = a }" SHOW, NULL },
      /* Software unites the mask with the source instead of masking when the
       * destination is an alpha buffer: compare with what a full mask leaves. */
      { "m = buffer { 'alpha' } fill { dst = m, color = 'white' } "
        A "mask { m, dst = a, color = 'red' }" SHOW, TEXT },
      { "m = buffer { 'rgba' } fill { dst = m, color = 'red' } "
        A "mask { m, dst = a }" SHOW, TEXT },
      { C "m = buffer { 'alpha' } fill { dst = m, color = 'white' } "
        A "mask { m, src = c, dst = a }" SHOW, TEXT },
   };

   _gl_cases_check(cases, EINA_C_ARRAY_LENGTH(cases));
}
EFL_END_TEST

#undef A
#undef C
#undef SHOW
#undef TEXT

/* Both engines blur as much: the width matters to the eye where it moves the
 * edge of a glyph by more than the noise of the two implementations. */
EFL_START_TEST(evas_filter_gl_blur_width)
{
   static const int radii[] = { 4, 6, 8, 12, 16, 24, 48 };
   int failed = 0;

   for (unsigned r = 0; r < EINA_C_ARRAY_LENGTH(radii); r++)
     for (int flat = 0; flat < 2; flat++)
       {
          DATA32 *sw, *gl;
          char code[128];
          int differ = 0;

          snprintf(code, sizeof(code),
                   "padding_set { 50 } blur { %s%d, color = 'black' }",
                   flat ? "ry = 0, rx = " : "", radii[r]);
          gl = _engine_filter_render("opengl_x11", code);
          if (!gl) return;
          sw = _engine_filter_render("buffer", code);
          fail_if(!sw);
          for (int k = 0; k < GL_W * GL_H; k++)
            if (abs((int) (gl[k] & 0xff) - (int) (sw[k] & 0xff)) > 12)
              differ++;
          free(sw);
          free(gl);
          /* half a percent of the canvas */
          if (differ <= GL_W * GL_H / 200) continue;
          fprintf(stderr, "%d pixels differ from software with: %s\n",
                  differ, code);
          failed++;
       }
   ck_assert_int_eq(failed, 0);
}
EFL_END_TEST

/* Color glyphs, from a font with one: U+F0000, a square red on the left and
 * green on the right (see fonts/generate_color_test_font.py). */
#define COLOR_FONT "DejaVuSans," TESTS_SRC_DIR "/fonts/evas_test_color.ttf"
#define SQUARE "\xf3\xb0\x80\x80"

static void
_color_text_set(Gl_Canvas *c, const char *text)
{
   evas_object_color_set(c->text, 0, 0, 0, 255);
   evas_object_text_font_set(c->text, COLOR_FONT, 64);
   evas_object_text_text_set(c->text, text);
}

static DATA32 *
_color_render_alpha(const char *engine, const char *text, const char *code,
                    int alpha)
{
   Gl_Canvas c;
   DATA32 *pixels;

   if (!_engine_canvas_new(&c, engine)) return NULL;
   _color_text_set(&c, text);
   evas_object_color_set(c.text, 0, 0, 0, alpha);
   pixels = _gl_filter_render(&c, code);
   _gl_canvas_free(&c);

   return pixels;
}

static DATA32 *
_color_render(const char *engine, const char *text, const char *code)
{
   return _color_render_alpha(engine, text, code, 255);
}

/* pixels close to a color */
static int
_color_count(const DATA32 *pixels, int r, int g, int b)
{
   int count = 0;

   for (int k = 0; k < GL_W * GL_H; k++)
     if ((abs((int) ((pixels[k] >> 16) & 0xff) - r) < 24) &&
         (abs((int) ((pixels[k] >> 8) & 0xff) - g) < 24) &&
         (abs((int) (pixels[k] & 0xff) - b) < 24))
       count++;

   return count;
}

static void
_color_glyphs_check(const char *engine)
{
   DATA32 *plain, *filtered, *tinted;
   int red, green;

   plain = _color_render(engine, SQUARE, NULL);
   if (!plain) return;
   red = _color_count(plain, 255, 0, 0);
   green = _color_count(plain, 0, 255, 0);
   fail_if((red < 500) || (green < 500));

   filtered = _color_render(engine, SQUARE, "blend { }");
   ck_assert_int_lt(abs(_color_count(filtered, 255, 0, 0) - red), red / 10);
   ck_assert_int_lt(abs(_color_count(filtered, 0, 255, 0) - green), green / 10);

   /* a filter color multiplies the glyph's: red stays, green turns black */
   tinted = _color_render(engine, SQUARE, "blend { color = '#ff0000' }");
   ck_assert_int_lt(abs(_color_count(tinted, 255, 0, 0) - red), red / 10);
   ck_assert_int_lt(abs(_color_count(tinted, 0, 0, 0) - green), green / 10);
   ck_assert_int_eq(_color_count(tinted, 0, 255, 0), 0);

   free(plain);
   free(filtered);
   free(tinted);
}

/* Other letters must filter alike with or without a color glyph after them. */
static void
_color_letters_check(const char *engine)
{
   static const char *programs[] = {
      "blend { color = '#ff0000' }",
      "blur { 3, color = '#0000ff' }",
      "a = buffer { 'alpha' } blur { 3, dst = a } blend { a, color = 'red' }",
      "a = buffer { 'alpha' } blend { dst = a } blend { a, color = 'red' }",
      "grow { 3, color = 'blue' } blend { color = 'red' }",
   };
   int failed = 0;

   /* each program with an opaque text, then with a translucent one */
   for (unsigned n = 0; n < 2 * EINA_C_ARRAY_LENGTH(programs); n++)
     {
        const char *code = programs[n % EINA_C_ARRAY_LENGTH(programs)];
        const int alpha = (n < EINA_C_ARRAY_LENGTH(programs)) ? 255 : 64;
        DATA32 *alone, *with;
        int differ = 0;

        alone = _color_render_alpha(engine, "AbAb", code, alpha);
        if (!alone) return;
        with = _color_render_alpha(engine, "AbAb" SQUARE, code, alpha);
        /* the letters, short of where the square and its blur begin */
        for (int y = 0; y < GL_H; y++)
          for (int x = 0; x < 150; x++)
            {
               const DATA32 p = alone[(y * GL_W) + x], q = with[(y * GL_W) + x];

               if ((abs((int) ((p >> 16) & 0xff) - (int) ((q >> 16) & 0xff)) > 32) ||
                   (abs((int) (p & 0xff) - (int) (q & 0xff)) > 32))
                 differ++;
            }
        free(alone);
        free(with);
        if (differ <= 50) continue;
        fprintf(stderr, "%s: %d letter pixels change with a color glyph, "
                "alpha %d: %s\n", engine, differ, alpha, code);
        failed++;
     }
   ck_assert_int_eq(failed, 0);
}

/* The filter follows the text as color glyphs come and go. */
static void
_color_text_change_check(const char *engine)
{
   static const char *code = "blend { }";
   static const char *texts[] = { "AbAb", "Ab" SQUARE, "AbAb", SQUARE };
   Gl_Canvas c;

   if (!_engine_canvas_new(&c, engine)) return;
   _color_text_set(&c, "x");
   free(_gl_filter_render(&c, code));
   for (unsigned n = 0; n < EINA_C_ARRAY_LENGTH(texts); n++)
     {
        DATA32 *changed, *fresh;

        evas_object_text_text_set(c.text, texts[n]);
        changed = _gl_filter_render(&c, code);
        fresh = _color_render(engine, texts[n], code);
        ck_assert_int_eq(memcmp(changed, fresh,
                                GL_W * GL_H * sizeof(DATA32)), 0);
        free(changed);
        free(fresh);
     }
   _gl_canvas_free(&c);
}

EFL_START_TEST(evas_filter_color_glyphs)
{
   _color_glyphs_check("buffer");
   _color_letters_check("buffer");
   _color_text_change_check("buffer");
}
EFL_END_TEST

EFL_START_TEST(evas_filter_gl_color_glyphs)
{
   _color_glyphs_check("opengl_x11");
   _color_letters_check("opengl_x11");
   _color_text_change_check("opengl_x11");
}
EFL_END_TEST

/* A blur with an offset, as of a drop shadow, lands where software puts it */
EFL_START_TEST(evas_filter_gl_blur_offset)
{
   static const Gl_Case cases[] = {
      { "blur { 2, ox = 20, oy = 12, color = 'black' }", NULL },
      { "blur { rx = 3, ry = 0, ox = -20, color = 'black' }", NULL },
      { "blur { rx = 0, ry = 3, oy = -12, color = 'black' }", NULL },
      { "blur { 3, ox = 20, oy = 12, color = '#0008' }", NULL },
      { "blur { 12, ox = 20, oy = 12, color = 'black' }", NULL },
   };

   _gl_cases_check(cases, EINA_C_ARRAY_LENGTH(cases));
}
EFL_END_TEST

/* Agreeing with each other is not enough for what both engines share: these
 * check the coverage a program leaves. Each fills buffers with a known one,
 * and shows the result in black over white. */
typedef struct _Value_Case Value_Case;
struct _Value_Case
{
   const char *code;
   int coverage;
};

#define A "a = buffer { 'alpha' } blend { dst = a } " \
          "fill { dst = a, color = '#00000060' } " /* 96 */
#define B "b = buffer { 'alpha' } blend { dst = b } " \
          "fill { dst = b, color = '#00000060' } "
#define RAISE "points = '0:0-128:192-255:255'" /* 96 gives 144 */
#define ZERO "points = '0:0-255:0'"
#define SHOW_A " blend { a, color = 'black' }"
#define SHOW_B " blend { b, color = 'black' }"

static void
_values_check(const char *engine)
{
   static const Value_Case cases[] = {
      { A "b = buffer { 'alpha' } curve { " RAISE ", src = a, dst = b }"
        SHOW_B, 144 },
      /* a curve replaces what its destination held... */
      { A B "curve { " ZERO ", src = a, dst = b }" SHOW_B, 0 },
      /* ...also when that is its source */
      { A "curve { " RAISE ", src = a, dst = a }" SHOW_A, 144 },
      { A "curve { " ZERO ", src = a, dst = a }" SHOW_A, 0 },
      { "c = buffer { 'rgba' } blend { dst = c } "
        "fill { dst = c, color = '#00000060' } "
        "curve { " ZERO ", channel = 'a', src = c, dst = c } "
        "blend { c }", 0 },
      /* a map of middle grey displaces nothing */
      { "m = buffer { 'rgba' } fill { dst = m, color = '#808080' } " A
        "displace { m, src = a, dst = a, intensity = 1 }" SHOW_A, 96 },
   };
   int failed = 0;

   for (unsigned k = 0; k < EINA_C_ARRAY_LENGTH(cases); k++)
     {
        DATA32 *pixels;
        int got;

        pixels = _engine_filter_render(engine, cases[k].code);
        if (!pixels) return;
        /* inside the text object, which the buffers cover */
        got = 255 - (int) (pixels[(40 * GL_W) + 20] & 0xff);
        free(pixels);
        if (abs(got - cases[k].coverage) <= 6) continue;
        fprintf(stderr, "%s: coverage %d, expected %d, with: %s\n",
                engine, got, cases[k].coverage, cases[k].code);
        failed++;
     }
   ck_assert_int_eq(failed, 0);
}

#undef A
#undef B
#undef RAISE
#undef ZERO
#undef SHOW_A
#undef SHOW_B

EFL_START_TEST(evas_filter_values)
{
   _values_check("buffer");
}
EFL_END_TEST

EFL_START_TEST(evas_filter_gl_values)
{
   _values_check("opengl_x11");
}
EFL_END_TEST

void evas_test_filters(TCase *tc)
{
   tcase_add_test(tc, evas_filter_parser);
   tcase_add_test(tc, evas_filter_text_padding_test);
   tcase_add_test(tc, evas_filter_text_render_test);
   tcase_add_test(tc, evas_filter_state_test);
   tcase_add_test(tc, evas_filter_parser_missing_lua_classes);
   tcase_add_test(tc, evas_filter_group_forwards_test);
   tcase_add_test(tc, evas_filter_color_glyphs);
   tcase_add_test(tc, evas_filter_values);
   if (getenv("DISPLAY"))
     {
        tcase_add_test(tc, evas_filter_gl_color_glyphs);
        tcase_add_test(tc, evas_filter_gl_values);
        tcase_add_test(tc, evas_filter_gl_text_color);
        tcase_add_test(tc, evas_filter_gl_buffers_start_empty);
        tcase_add_test(tc, evas_filter_gl_inverse_color);
        tcase_add_test(tc, evas_filter_gl_alpha_writes);
        tcase_add_test(tc, evas_filter_gl_blur_width);
        tcase_add_test(tc, evas_filter_gl_blur_offset);
     }
}
