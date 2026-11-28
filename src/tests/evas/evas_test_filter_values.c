#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdint.h>
#include <unistd.h>

#include <Ecore_Evas.h>

#include "evas_suite.h"

/* What the filter commands leave in their buffers, checked against values
 * derived from their documentation, on each engine on its own: comparing the
 * engines with each other can not see what they share.
 *
 * The program runs on an image object of W x H, which all its buffers then
 * are, over white. "a" and "b" are alpha buffers and "c", "d" RGBA ones, all
 * starting empty. The object "s" is a 16x8 source, red on its left half and
 * blue on its right one. */

#define W 128
#define H 64

/* "input" is read into a buffer of its own: Evas logs errors for a program
 * which never uses it. */
#define BUFFERS \
   "a = buffer { 'alpha' } b = buffer { 'alpha' } " \
   "c = buffer { 'rgba' } d = buffer { 'rgba' } " \
   "z = buffer { 'rgba' } blend { dst = z } "

typedef struct _Probe Probe;
struct _Probe
{
   int x, y, r, g, b;
};

typedef struct _Value_Case Value_Case;
struct _Value_Case
{
   const char *name;
   const char *code;
   Probe probes[8];
   int count;
};

#define CASE(Name, Code, ...) \
   { Name, Code, { __VA_ARGS__ }, \
     sizeof((Probe[]) { __VA_ARGS__ }) / sizeof(Probe) }

/* a pixel of a color, and one showing a coverage in black over white */
#define RGB(x, y, r, g, b) { x, y, r, g, b }
#define COV(x, y, v) { x, y, 255 - (v), 255 - (v), 255 - (v) }
#define WHITE(x, y) { x, y, 255, 255, 255 }
#define RED(x, y) { x, y, 255, 0, 0 }
#define BLUE(x, y) { x, y, 0, 0, 255 }

/* fills of [32, 64[ x [16, 48[ and other shapes */
#define SQUARE "l = 32, r = 64, t = 16, b = 16"
#define SHOW_A " blend { a, color = 'black' }"
#define SHOW_B " blend { b, color = 'black' }"
#define SHOW_C " blend { c }"
#define SHOW_D " blend { d }"

static const Value_Case _fill_cases[] = {
   CASE("fill covers its margins",
        "fill { dst = c, color = 'red', " SQUARE " }" SHOW_C,
        RED(32, 16), RED(63, 47), WHITE(31, 32), WHITE(64, 32),
        WHITE(48, 15), WHITE(48, 48)),
   CASE("fill of an alpha buffer takes the color's alpha",
        "fill { dst = a, color = '#ff000060', " SQUARE " }" SHOW_A,
        COV(48, 32, 96), WHITE(16, 32)),
   CASE("fill with a translucent color",
        "fill { dst = c, color = '#ff000080' }" SHOW_C,
        RGB(64, 32, 255, 127, 127)),
   CASE("fill replaces",
        "fill { dst = c, color = 'red' } "
        "fill { dst = c, color = '#00000000', " SQUARE " }" SHOW_C,
        WHITE(48, 32), RED(16, 32)),
   CASE("fill with margins wider than the buffer",
        "fill { dst = a, color = 'black', l = 200 } "
        "fill { dst = a, color = 'black', t = 100 } "
        "fill { dst = a, color = 'black', l = 80, r = 80 } "
        "fill { dst = c, color = 'red', l = 200, t = 100 }"
        SHOW_A SHOW_C,
        WHITE(64, 32), WHITE(2, 2), WHITE(126, 62)),
};

static const Value_Case _blend_cases[] = {
   CASE("blend between alpha buffers adds coverage",
        "fill { dst = a, color = '#00000060' } "
        "fill { dst = b, color = '#00000060' } "
        "blend { src = a, dst = b }" SHOW_B,
        COV(64, 32, 156)),
   CASE("blend with an offset",
        "fill { dst = a, color = 'black', " SQUARE " } "
        "blend { src = a, dst = b, ox = 20, oy = 10 }" SHOW_B,
        COV(52, 26, 255), COV(83, 57, 255), WHITE(51, 30), WHITE(60, 25),
        WHITE(84, 30)),
   CASE("blend with a negative offset",
        "fill { dst = a, color = 'black', " SQUARE " } "
        "blend { src = a, dst = b, ox = -20, oy = -10 }" SHOW_B,
        COV(12, 6, 255), COV(43, 37, 255), WHITE(44, 20), WHITE(20, 38)),
   CASE("blend of alpha into rgba takes the color",
        "fill { dst = a, color = '#00000060' } "
        "blend { src = a, dst = c, color = 'red' }" SHOW_C,
        RGB(64, 32, 255, 159, 159)),
   CASE("blend between rgba buffers with an offset",
        "fill { dst = c, color = 'red', " SQUARE " } "
        "blend { src = c, dst = d, ox = 20, oy = 10 }" SHOW_D,
        RED(52, 26), RED(83, 57), WHITE(51, 30), WHITE(84, 30)),
   CASE("blend between rgba buffers over a color",
        "fill { dst = c, color = 'red', " SQUARE " } "
        "fill { dst = d, color = 'blue' } "
        "blend { src = c, dst = d }" SHOW_D,
        RED(48, 32), BLUE(16, 32)),
   CASE("blend of rgba into alpha takes the grey level",
        "fill { dst = c, color = 'red' } blend { src = c, dst = a }" SHOW_A,
        COV(64, 32, 76)),
   CASE("blend of rgba into alpha, alphaonly",
        "fill { dst = c, color = 'red' } "
        "blend { src = c, dst = a, alphaonly = true }" SHOW_A,
        COV(64, 32, 255)),
};

static const Value_Case _fillmode_cases[] = {
   CASE("fillmode none",
        "s = buffer { src = 's' } blend { src = s }",
        RED(4, 4), BLUE(12, 4), WHITE(20, 4), WHITE(4, 12)),
   CASE("fillmode none with an offset",
        "s = buffer { src = 's' } blend { src = s, ox = 40, oy = 20 }",
        RED(44, 24), BLUE(52, 24), WHITE(36, 24), WHITE(44, 16),
        WHITE(60, 24)),
   CASE("fillmode repeat",
        "s = buffer { src = 's' } blend { src = s, fillmode = 'repeat' }",
        RED(4, 4), RED(20, 4), BLUE(28, 4), RED(4, 12), BLUE(124, 60)),
   CASE("fillmode repeat with an offset",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat', ox = 4, oy = 2 }",
        BLUE(2, 4), RED(6, 4), BLUE(14, 4), RED(22, 30)),
   CASE("fillmode repeat_x",
        "s = buffer { src = 's' } blend { src = s, fillmode = 'repeat_x' }",
        RED(100, 4), BLUE(108, 4), WHITE(4, 12)),
   CASE("fillmode repeat_y",
        "s = buffer { src = 's' } blend { src = s, fillmode = 'repeat_y' }",
        RED(4, 60), BLUE(12, 60), WHITE(20, 4)),
   CASE("fillmode stretch",
        "s = buffer { src = 's' } blend { src = s, fillmode = 'stretch' }",
        RED(16, 4), RED(16, 60), BLUE(112, 4), BLUE(112, 60)),
   CASE("fillmode stretch_x",
        "s = buffer { src = 's' } blend { src = s, fillmode = 'stretch_x' }",
        RED(16, 4), BLUE(112, 4), WHITE(16, 12)),
   CASE("fillmode stretch_y",
        "s = buffer { src = 's' } blend { src = s, fillmode = 'stretch_y' }",
        RED(4, 60), BLUE(12, 60), WHITE(20, 4)),
   CASE("fillmode repeat_x_stretch_y",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat_x_stretch_y' }",
        RED(4, 60), RED(100, 60), BLUE(108, 60)),
   CASE("fillmode repeat_y_stretch_x",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat_y_stretch_x' }",
        RED(16, 60), BLUE(112, 60), BLUE(112, 4)),
   CASE("fillmode repeat with a negative offset",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat', ox = -4, oy = -2 }",
        RED(2, 2), BLUE(6, 2), RED(14, 2), BLUE(122, 60)),
   CASE("fillmode repeat_x with offsets",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat_x', ox = 4, oy = 20 }",
        BLUE(2, 24), RED(6, 24), RED(118, 24), WHITE(6, 16), WHITE(6, 32)),
   CASE("fillmode repeat_x with a negative offset",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat_x', ox = -4, oy = -4 }",
        RED(2, 2), BLUE(6, 2), WHITE(2, 6)),
   CASE("fillmode repeat_y with offsets",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat_y', ox = 40, oy = 4 }",
        RED(44, 2), BLUE(52, 60), WHITE(36, 30), WHITE(60, 30)),
   CASE("fillmode repeat_x far down",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat_x', oy = 40 }",
        RED(4, 44), BLUE(124, 44), WHITE(4, 36), WHITE(4, 52)),
   CASE("fillmode repeat_y far right",
        "s = buffer { src = 's' } "
        "blend { src = s, fillmode = 'repeat_y', ox = 80 }",
        RED(84, 60), BLUE(92, 4), WHITE(76, 30), WHITE(100, 30)),
};

/* a vertical stripe, [32, 96[ over the whole height, then a horizontal one */
#define VSTRIPE "fill { dst = a, color = 'black', l = 32, r = 32 } "
#define HSTRIPE "fill { dst = a, color = 'black', t = 16, b = 16 } "

static const Value_Case _blur_cases[] = {
   CASE("blur keeps a flat area",
        "fill { dst = a, color = '#00000060' } "
        "blur { 6, src = a, dst = b }" SHOW_B,
        COV(64, 32, 96), COV(40, 32, 96)),
   CASE("blur rx spreads across a vertical edge",
        VSTRIPE "blur { rx = 8, ry = 0, src = a, dst = b }" SHOW_B,
        COV(64, 32, 255), COV(16, 32, 0), COV(112, 32, 0)),
   CASE("blur ry leaves a vertical edge",
        VSTRIPE "blur { rx = 0, ry = 8, src = a, dst = b }" SHOW_B,
        COV(31, 32, 0), COV(32, 32, 255), COV(95, 32, 255), COV(96, 32, 0)),
   CASE("blur rx leaves a horizontal edge",
        HSTRIPE "blur { rx = 8, ry = 0, src = a, dst = b }" SHOW_B,
        COV(64, 15, 0), COV(64, 16, 255), COV(64, 47, 255), COV(64, 48, 0)),
   CASE("2D blur keeps the middle of a large shape",
        "fill { dst = a, color = 'black', l = 32, r = 32, t = 8, b = 8 } "
        "blur { 6, src = a, dst = b }" SHOW_B,
        COV(64, 32, 255), COV(8, 32, 0)),
   CASE("blur in place",
        VSTRIPE "blur { rx = 8, ry = 0, src = a, dst = a }" SHOW_A,
        COV(64, 32, 255), COV(16, 32, 0)),
   CASE("2D blur in place",
        "fill { dst = a, color = 'black', l = 32, r = 32, t = 8, b = 8 } "
        "blur { 6, src = a, dst = a }" SHOW_A,
        COV(64, 32, 255), COV(8, 32, 0)),
   CASE("box blur",
        VSTRIPE "blur { rx = 6, ry = 0, type = 'box', src = a, dst = b }"
        SHOW_B,
        COV(64, 32, 255), COV(16, 32, 0)),
   CASE("box blur repeated",
        VSTRIPE "blur { rx = 4, ry = 0, type = 'box', count = 3, "
        "src = a, dst = b }" SHOW_B,
        COV(64, 32, 255), COV(16, 32, 0)),
   CASE("gaussian blur",
        VSTRIPE "blur { rx = 8, ry = 0, type = 'gaussian', src = a, dst = b }"
        SHOW_B,
        COV(64, 32, 255), COV(16, 32, 0)),
   CASE("blur of alpha into rgba takes the color",
        VSTRIPE "blur { 4, src = a, dst = c, color = 'red' }" SHOW_C,
        RED(64, 32), WHITE(16, 32)),
   CASE("blur of an rgba buffer",
        "fill { dst = c, color = 'red', l = 32, r = 32 } "
        "blur { 4, src = c, dst = d }" SHOW_D,
        RED(64, 32), WHITE(16, 32)),
   CASE("blur with an offset",
        VSTRIPE "blur { rx = 4, ry = 0, ox = 24, src = a, dst = b }" SHOW_B,
        COV(40, 32, 0), COV(88, 32, 255), COV(112, 32, 255)),
   CASE("blur adds to its destination",
        VSTRIPE "fill { dst = b, color = '#00000060' } "
        "blur { rx = 4, ry = 0, src = a, dst = b }" SHOW_B,
        COV(64, 32, 255), COV(8, 32, 96)),
   CASE("blur ry in place",
        HSTRIPE "blur { rx = 0, ry = 8, src = a, dst = a }" SHOW_A,
        COV(64, 32, 255), COV(64, 4, 0)),
   CASE("blur of an rgba buffer in place",
        "fill { dst = c, color = 'red', l = 32, r = 32 } "
        "blur { rx = 4, ry = 0, src = c, dst = c }" SHOW_C,
        RED(64, 32), WHITE(16, 32)),
};

#define BOX "fill { dst = a, color = 'black', l = 48, r = 48, t = 16, b = 16 } "

static const Value_Case _grow_cases[] = {
   CASE("grow expands",
        BOX "grow { 4, src = a, dst = b }" SHOW_B,
        COV(64, 32, 255), COV(46, 32, 255), COV(81, 32, 255),
        COV(64, 14, 255), COV(36, 32, 0), COV(92, 32, 0), COV(64, 4, 0)),
   CASE("grow by a negative radius shrinks",
        BOX "grow { -4, src = a, dst = b }" SHOW_B,
        COV(64, 32, 255), COV(49, 32, 0), COV(79, 32, 0), COV(64, 17, 0),
        COV(56, 32, 255)),
   CASE("grow in place",
        BOX "grow { 4, src = a, dst = a }" SHOW_A,
        COV(64, 32, 255), COV(46, 32, 255), COV(36, 32, 0)),
   CASE("grow over a destination with content",
        "fill { dst = b, color = '#00000060', r = 112 } " BOX
        "grow { 4, src = a, dst = b }" SHOW_B,
        COV(64, 32, 255), COV(8, 32, 96), COV(36, 32, 0)),
   CASE("shrink in place",
        BOX "grow { -4, src = a, dst = a }" SHOW_A,
        COV(56, 32, 255), COV(49, 32, 0)),
};

/* a mask of [48, 96[ over the whole height */
#define MASK96 "fill { dst = b, color = '#00000060', l = 48, r = 32 } "

static const Value_Case _mask_cases[] = {
   CASE("mask between alpha buffers multiplies",
        "fill { dst = a, color = 'black', " SQUARE " } " MASK96
        "m = buffer { 'alpha' } mask { b, src = a, dst = m } "
        "blend { m, color = 'black' }",
        COV(56, 32, 96), COV(40, 32, 0), COV(80, 32, 0), COV(56, 8, 0)),
   CASE("mask of an rgba buffer by an alpha one",
        "fill { dst = c, color = 'red' } "
        "fill { dst = a, color = 'black', " SQUARE " } "
        "mask { a, src = c, dst = d }" SHOW_D,
        RED(48, 32), WHITE(16, 32), WHITE(80, 32)),
   CASE("mask of an alpha buffer by an rgba one",
        "fill { dst = a, color = 'black', " SQUARE " } "
        "fill { dst = c, color = 'red' } "
        "mask { c, src = a, dst = d }" SHOW_D,
        RED(48, 32), WHITE(16, 32), WHITE(80, 32)),
   CASE("mask of alpha into rgba takes the color",
        "fill { dst = a, color = 'black', " SQUARE " } "
        "fill { dst = b, color = 'black' } "
        "mask { b, src = a, dst = c, color = 'blue' }" SHOW_C,
        BLUE(48, 32), WHITE(16, 32)),
   CASE("mask between rgba buffers",
        "fill { dst = c, color = 'white' } "
        "fill { dst = d, color = 'red', " SQUARE " } "
        "e = buffer { 'rgba' } mask { d, src = c, dst = e } blend { e }",
        RED(48, 32), WHITE(16, 32)),
   CASE("mask repeats a smaller texture",
        "s = buffer { src = 's' } fill { dst = a, color = 'black' } "
        "mask { s, src = a, dst = c }" SHOW_C,
        RED(4, 4), BLUE(12, 4), RED(20, 4), BLUE(124, 60)),
   CASE("mask stretches a smaller texture",
        "s = buffer { src = 's' } fill { dst = a, color = 'black' } "
        "mask { s, src = a, dst = c, fillmode = 'stretch' }" SHOW_C,
        RED(16, 4), RED(16, 60), BLUE(112, 60)),
   CASE("mask in place",
        "fill { dst = a, color = 'black', " SQUARE " } "
        "fill { dst = b, color = '#00000060' } "
        "mask { b, src = a, dst = a }" SHOW_A,
        /* blended over itself, as any destination */
        COV(48, 32, 255), WHITE(16, 32)),
   CASE("mask of an rgba buffer in place",
        "fill { dst = c, color = 'red' } "
        "fill { dst = a, color = 'black', " SQUARE " } "
        "mask { a, src = c, dst = c }" SHOW_C,
        RED(48, 32), RED(16, 32)),
   CASE("mask repeats a smaller texture over alpha coverage",
        "s = buffer { src = 's' } "
        "fill { dst = a, color = 'black', " SQUARE " } "
        "mask { s, src = a, dst = c }" SHOW_C,
        RED(36, 20), BLUE(44, 20), RED(52, 20), BLUE(60, 44), WHITE(68, 20)),
};

static const Value_Case _curve_cases[] = {
   CASE("curve to another buffer",
        "fill { dst = a, color = '#00000060' } "
        "curve { points = '0:0-128:192-255:255', src = a, dst = b }" SHOW_B,
        COV(64, 32, 144)),
   CASE("curve replaces its destination",
        "fill { dst = a, color = '#00000060' } "
        "fill { dst = b, color = '#00000060' } "
        "curve { points = '0:0-255:0', src = a, dst = b }" SHOW_B,
        COV(64, 32, 0)),
   CASE("curve in place",
        "fill { dst = a, color = '#00000060' } "
        "curve { points = '0:0-128:192-255:255', src = a, dst = a }" SHOW_A,
        COV(64, 32, 144)),
   CASE("curve in place down to nothing",
        "fill { dst = a, color = '#00000060' } "
        "curve { points = '0:0-255:0', src = a, dst = a }" SHOW_A,
        COV(64, 32, 0)),
   CASE("rgba curve in place down to nothing",
        "fill { dst = c, color = '#00000060' } "
        "curve { points = '0:0-255:0', channel = 'a', src = c, dst = c }"
        SHOW_C,
        COV(64, 32, 0)),
   CASE("curve without interpolation",
        "fill { dst = a, color = '#00000060', r = 64 } "
        "fill { dst = a, color = '#000000a0', l = 64 } "
        "curve { points = '0:0-128:200', interpolation = 'none', "
        "src = a, dst = b }" SHOW_B,
        COV(32, 32, 0), COV(96, 32, 200)),
   CASE("curve of a channel is ignored on alpha",
        "fill { dst = a, color = '#00000060' } "
        "curve { points = '0:0-128:192-255:255', channel = 'r', "
        "src = a, dst = b }" SHOW_B,
        COV(64, 32, 144)),
   CASE("curve of the red channel",
        "fill { dst = c, color = 'black' } "
        "curve { points = '0:200-255:200', channel = 'r', src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 200, 0, 0)),
   CASE("curve of the green channel",
        "fill { dst = c, color = 'black' } "
        "curve { points = '0:200-255:200', channel = 'g', src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 0, 200, 0)),
   CASE("curve of the blue channel",
        "fill { dst = c, color = 'black' } "
        "curve { points = '0:200-255:200', channel = 'b', src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 0, 0, 200)),
   CASE("curve of the color channels",
        "fill { dst = c, color = 'black' } "
        "curve { points = '0:128-255:128', channel = 'rgb', src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 128, 128, 128)),
   CASE("curve of the alpha channel",
        "fill { dst = c, color = 'red' } "
        "curve { points = '0:0-255:128', channel = 'a', src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 255, 127, 127)),
};

/* a map moving by its red and green, 255 reaching 16 * 127 / 128 */
#define MAP(Color) "fill { dst = c, color = '" Color "' } "
#define DISPLACED "displace { c, src = a, dst = b, intensity = 16 }" SHOW_B
#define COLUMN "fill { dst = a, color = 'black', l = 48, r = 48 } "
#define ROW "fill { dst = a, color = 'black', t = 16, b = 16 } "

static const Value_Case _displace_cases[] = {
   CASE("displace by nothing",
        MAP("#808080") COLUMN DISPLACED,
        COV(56, 32, 255), COV(72, 32, 255), COV(40, 32, 0), COV(88, 32, 0)),
   CASE("displace takes pixels from the right",
        MAP("#ff8080") COLUMN DISPLACED,
        /* 16px: from [48, 80[ to [32, 64[ */
        COV(34, 32, 255), COV(61, 32, 255), COV(68, 32, 0), COV(29, 32, 0)),
   CASE("displace takes pixels from the left",
        MAP("#008080") COLUMN DISPLACED,
        COV(67, 32, 255), COV(93, 32, 255), COV(61, 32, 0), COV(99, 32, 0)),
   CASE("displace takes pixels from below",
        MAP("#80ff80") ROW DISPLACED,
        COV(64, 4, 255), COV(64, 40, 0)),
   CASE("displace takes pixels from above",
        MAP("#800080") ROW DISPLACED,
        COV(64, 56, 255), COV(64, 24, 0)),
   CASE("displace through a transparent map",
        MAP("#00000000") COLUMN DISPLACED,
        COV(64, 32, 0)),
   CASE("displace in place",
        MAP("#808080") "fill { dst = a, color = '#00000060' } "
        "displace { c, src = a, dst = a, intensity = 1 }" SHOW_A,
        COV(64, 32, 96)),
   CASE("displace an rgba buffer",
        MAP("#ff8080") "fill { dst = d, color = 'red', l = 48, r = 48 } "
        "e = buffer { 'rgba' } "
        "displace { c, src = d, dst = e, intensity = 16 } blend { e }",
        RED(40, 32), WHITE(72, 32)),
};

#define TOP "fill { dst = a, color = 'black', b = 48 } "

static const Value_Case _transform_cases[] = {
   CASE("vflip of an alpha buffer",
        TOP "transform { op = 'vflip', src = a, dst = b }" SHOW_B,
        COV(64, 56, 255), COV(64, 8, 0), COV(64, 32, 0)),
   CASE("vflip of an rgba buffer",
        "fill { dst = c, color = 'red', b = 48 } "
        "transform { op = 'vflip', src = c, dst = d }" SHOW_D,
        RED(64, 56), WHITE(64, 8)),
   CASE("vflip in place",
        TOP "transform { op = 'vflip', src = a, dst = a }" SHOW_A,
        COV(64, 56, 255), COV(64, 8, 0)),
   /* oy moves the mirror line, from the middle of the object, by oy: the row
    * y of the source lands at 2 * (32 + oy) - y */
#define BAND24 "fill { dst = a, color = 'black', t = 24, b = 32 } "
   CASE("vflip with an offset",
        "padding_set { 0 } " BAND24
        "transform { op = 'vflip', src = a, dst = b, oy = 8 }" SHOW_B,
        COV(64, 52, 255), COV(64, 44, 0), COV(64, 60, 0), COV(64, 28, 0)),
   CASE("vflip with a negative offset",
        "padding_set { 0 } " BAND24
        "transform { op = 'vflip', src = a, dst = b, oy = -8 }" SHOW_B,
        COV(64, 20, 255), COV(64, 12, 0), COV(64, 28, 0)),
   /* the padding the offset asks for leaves the object 48px, mirrored about
    * the middle of the buffer */
   CASE("vflip with an offset and its own padding",
        "fill { dst = a, color = 'black', t = 8, b = 48 } "
        "transform { op = 'vflip', src = a, dst = b, oy = 8 }" SHOW_B,
        COV(64, 51, 255), COV(64, 12, 0), COV(64, 40, 0), COV(64, 60, 0)),
#undef BAND24
};

static const Value_Case _color_cases[] = {
   CASE("grayscale of red",
        "fill { dst = c, color = 'red' } grayscale { src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 76, 76, 76)),
   CASE("grayscale of green",
        "fill { dst = c, color = '#0f0' } grayscale { src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 150, 150, 150)),
   CASE("grayscale of blue",
        "fill { dst = c, color = 'blue' } grayscale { src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 29, 29, 29)),
   CASE("grayscale keeps alpha",
        "fill { dst = c, color = '#ff000080' } grayscale { src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 165, 165, 165)),
   CASE("grayscale in place",
        "fill { dst = c, color = 'red' } grayscale { src = c, dst = c }"
        SHOW_C,
        RGB(64, 32, 76, 76, 76)),
   CASE("inverse color",
        "fill { dst = c, color = 'red' } inverse_color { src = c, dst = d }"
        SHOW_D,
        RGB(64, 32, 0, 255, 255)),
   CASE("inverse color keeps alpha",
        "fill { dst = c, color = '#ff000080' } "
        "inverse_color { src = c, dst = d }" SHOW_D,
        RGB(64, 32, 127, 255, 255)),
   CASE("inverse color in place",
        "fill { dst = c, color = 'red' } inverse_color { src = c, dst = c }"
        SHOW_C,
        RGB(64, 32, 0, 255, 255)),
};

/* bump lights a height map, the alpha of "map" from 0 to 1, as documented:
 *   normal  N = normalize(-depth * dh/dx, -depth * dh/dy, 1), y up
 *   light   L = (cos(el) cos(az), cos(el) sin(az), sin(el))
 *   k       max(0, N.L), divided by sin(el) when compensate
 *   color   black + (color - black) * k, then towards white by the specular
 *
 * The source "h" is a ramp rising to the right, 2/255 a pixel, and "v" one
 * rising downwards, 4/255 a pixel: with depths of 127.5 and 63.75 both make a
 * 45 degree slope. */
#define FLAT "m = buffer { 'alpha' } fill { dst = m, color = 'black' } "
#define HRAMP "m = buffer { src = 'h' } "
#define VRAMP "m = buffer { src = 'v' } "
#define FULL "fill { dst = a, color = 'black' } "
#define LIT(Args) "bump { map = m, src = a, dst = c, " Args " }" SHOW_C
#define GREY "color = '#808080', "
#define HSLOPE "depth = 127.5, "
#define VSLOPE "depth = 63.75, "
#define MID(r, g, b) RGB(64, 32, r, g, b)

static const Value_Case _bump_cases[] = {
   /* a flat map shows the color, with the default compensation */
   CASE("bump of a flat map is its color", FLAT FULL LIT("color = 'red'"),
        RED(64, 32), RED(0, 0), RED(127, 63)),
   CASE("bump of a flat map without compensation",
        FLAT FULL LIT("color = 'red', compensate = false"),
        MID(180, 0, 0)),
   CASE("bump lit from straight above",
        FLAT FULL LIT("color = 'red', compensate = false, elevation = 90"),
        MID(255, 0, 0)),
   CASE("bump specular leaves a flat map alone when compensated",
        FLAT FULL LIT("color = 'red', specular = 40"),
        MID(255, 0, 0)),
   CASE("bump specular of a flat map without compensation",
        FLAT FULL LIT("color = 'red', compensate = false, specular = 2"),
        MID(244, 218, 218)),
   CASE("bump with no depth is flat",
        HRAMP FULL LIT("color = 'red', depth = 0, azimuth = 0"),
        MID(255, 0, 0)),

   /* azimuth turns counter clockwise from the right, 90 being the top */
   CASE("bump of a slope facing the light",
        HRAMP FULL LIT(GREY HSLOPE "azimuth = 180"),
        MID(181, 181, 181)),
   CASE("bump of a slope facing the light without compensation",
        HRAMP FULL LIT(GREY HSLOPE "azimuth = 180, compensate = false"),
        MID(128, 128, 128)),
   CASE("bump of a slope facing away",
        HRAMP FULL LIT(GREY HSLOPE "azimuth = 0"),
        MID(0, 0, 0)),
   CASE("bump shadows take the black color",
        HRAMP FULL LIT("color = 'red', black = 'blue', " HSLOPE "azimuth = 0"),
        MID(0, 0, 255)),
   CASE("bump of a slope lit from above it",
        HRAMP FULL LIT(GREY HSLOPE "azimuth = 90"),
        MID(91, 91, 91)),
   CASE("bump light from the top left by default",
        HRAMP FULL LIT(GREY HSLOPE "elevation = 45"),
        MID(155, 155, 155)),
   CASE("bump light from the top right",
        HRAMP FULL LIT(GREY HSLOPE "azimuth = 45"),
        MID(27, 27, 27)),
   CASE("bump of a slope facing up, lit from the top",
        VRAMP FULL LIT(GREY VSLOPE "azimuth = 90"),
        MID(181, 181, 181)),
   CASE("bump of a slope facing up, lit from the bottom",
        VRAMP FULL LIT(GREY VSLOPE "azimuth = 270"),
        MID(0, 0, 0)),
   CASE("bump of a slope facing up, lit from the top left",
        VRAMP FULL LIT(GREY VSLOPE "azimuth = 135"),
        MID(155, 155, 155)),
   CASE("bump of a slope facing up, lit from the bottom left",
        VRAMP FULL LIT(GREY VSLOPE "azimuth = 225"),
        MID(27, 27, 27)),

   /* the specular highlight is where the slope mirrors the light */
   CASE("bump highlight takes the white color",
        HRAMP FULL LIT("color = 'red', white = '#0f0', specular = 8, " HSLOPE
                       "azimuth = 180, elevation = 0, compensate = false"),
        MID(0, 255, 0)),
   CASE("bump has no highlight on a slope facing away",
        HRAMP FULL LIT("color = 'red', specular = 1, " HSLOPE "azimuth = 0"),
        MID(0, 0, 0)),

   /* an RGBA source gives the color which is lit */
   CASE("bump of an rgba source keeps its colors",
        FLAT "fill { dst = d, color = '#0f0' } "
        "bump { map = m, src = d, dst = c }" SHOW_C,
        MID(0, 255, 0)),
   CASE("bump of an rgba source is tinted by color",
        FLAT "fill { dst = d, color = '#0f0' } "
        "bump { map = m, src = d, dst = c, color = '#808080' }" SHOW_C,
        MID(0, 128, 0)),
   CASE("bump of an rgba source on a slope",
        HRAMP "fill { dst = d, color = '#808080' } "
        "bump { map = m, src = d, dst = c, " HSLOPE "azimuth = 180, "
        "compensate = false }" SHOW_C,
        MID(128, 128, 128)),
   CASE("bump of a translucent rgba source",
        FLAT "fill { dst = d, color = '#00ff0080' } "
        "bump { map = m, src = d, dst = c }" SHOW_C,
        MID(127, 255, 127)),

   /* the source's coverage cuts the result, drawn over the destination */
   CASE("bump cuts to an alpha source",
        FLAT "fill { dst = a, color = 'black', " SQUARE " } " LIT("color = 'red'"),
        RED(48, 32), WHITE(16, 32), WHITE(80, 32)),
   CASE("bump with a translucent alpha source",
        FLAT "fill { dst = a, color = '#00000080' } " LIT("color = 'red'"),
        MID(255, 127, 127)),
   CASE("bump draws over its destination",
        FLAT "fill { dst = c, color = 'blue' } "
        "fill { dst = a, color = '#00000080' } " LIT("color = 'red'"),
        MID(128, 0, 127)),
   CASE("bump into an alpha buffer leaves its luminance",
        FLAT FULL "bump { map = m, src = a, dst = b, color = '#808080' }"
        SHOW_B,
        COV(64, 32, 128)),
   CASE("bump in place",
        FLAT "fill { dst = c, color = '#0f0' } "
        "bump { map = m, src = c, dst = c }" SHOW_C,
        MID(0, 255, 0)),
   CASE("bump repeats a smaller map",
        "m = buffer { src = 's' } " FULL LIT("color = 'red'"),
        RED(64, 32), RED(3, 3), RED(127, 63)),
   CASE("bump stretches a smaller map",
        "m = buffer { src = 's' } " FULL LIT("color = 'red', fillmode = 'stretch'"),
        RED(64, 32), RED(3, 3), RED(127, 63)),
};

typedef struct _Snapshot Snapshot;
struct _Snapshot
{
   Evas_Object *snap;
   const char *file;
};

static void
_snapshot_save(void *data, Evas *e, void *event_info EINA_UNUSED)
{
   Snapshot *s = data;

   evas_event_callback_del(e, EVAS_CALLBACK_RENDER_POST, _snapshot_save);
   evas_object_image_save(s->snap, s->file, NULL, NULL);
}

/* the color of the pixels of the filtered image */
static uint32_t _input = 0;

/* an image of the size of the buffers, its alpha growing by dx per pixel to
 * the right or by dy per pixel downwards */
static Evas_Object *
_ramp_add(Evas *evas, int dx, int dy)
{
   Evas_Object *o;
   uint32_t *pixels;

   o = evas_object_image_filled_add(evas);
   evas_object_image_size_set(o, W, H);
   evas_object_image_alpha_set(o, EINA_TRUE);
   pixels = evas_object_image_data_get(o, EINA_TRUE);
   for (int y = 0; y < H; y++)
     for (int x = 0; x < W; x++)
       pixels[(y * evas_object_image_stride_get(o) / 4) + x] =
         (uint32_t) ((x * dx) + (y * dy)) << 24;
   evas_object_image_data_set(o, pixels);
   evas_object_image_data_update_add(o, 0, 0, W, H);
   evas_object_resize(o, W, H);
   /* rendered for the filter, not on the canvas */
   evas_object_move(o, -2 * W, -2 * H);
   evas_object_show(o);

   return o;
}

static Eina_Bool
_render(const char *engine, const char *code, uint32_t *out)
{
   Ecore_Evas *ee;
   Evas_Object *bg, *source, *o, *snap, *ramps[2];
   Evas *evas;
   uint32_t *pixels;
   int x, y;

   ee = ecore_evas_new(engine, 0, 0, W, H, NULL);
   if (!ee) return EINA_FALSE;
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   evas = ecore_evas_get(ee);

   bg = evas_object_rectangle_add(evas);
   evas_object_resize(bg, W, H);
   evas_object_show(bg);

   source = evas_object_image_filled_add(evas);
   evas_object_image_size_set(source, 16, 8);
   evas_object_image_alpha_set(source, EINA_TRUE);
   pixels = evas_object_image_data_get(source, EINA_TRUE);
   for (y = 0; y < 8; y++)
     for (x = 0; x < 16; x++)
       pixels[(y * evas_object_image_stride_get(source) / 4) + x] =
         (x < 8) ? 0xffff0000 : 0xff0000ff;
   evas_object_image_data_set(source, pixels);
   evas_object_image_data_update_add(source, 0, 0, 16, 8);
   /* rendered for the filter, not on the canvas */
   evas_object_resize(source, 16, 8);
   evas_object_move(source, -100, -100);
   evas_object_show(source);

   ramps[0] = _ramp_add(evas, 2, 0);
   ramps[1] = _ramp_add(evas, 0, 4);

   o = evas_object_image_filled_add(evas);
   evas_object_image_size_set(o, W, H);
   evas_object_image_alpha_set(o, EINA_TRUE);
   pixels = evas_object_image_data_get(o, EINA_TRUE);
   for (y = 0; y < H; y++)
     for (x = 0; x < W; x++)
       pixels[(y * evas_object_image_stride_get(o) / 4) + x] = _input;
   evas_object_image_data_set(o, pixels);
   evas_object_image_data_update_add(o, 0, 0, W, H);
   evas_object_resize(o, W, H);
   /* in this order: a source set before any program logs errors */
   efl_gfx_filter_program_set(o, code, "evas_test_filter_values");
   if (strstr(code, "src = 's'"))
     efl_gfx_filter_source_set(o, "s", source);
   if (strstr(code, "src = 'h'"))
     efl_gfx_filter_source_set(o, "h", ramps[0]);
   if (strstr(code, "src = 'v'"))
     efl_gfx_filter_source_set(o, "v", ramps[1]);
   evas_object_show(o);

   snap = evas_object_image_filled_add(evas);
   evas_object_image_snapshot_set(snap, EINA_TRUE);
   evas_object_resize(snap, W, H);
   evas_object_show(snap);

   ecore_evas_manual_render(ee);
   if (!strcmp(engine, "buffer"))
     memcpy(out, ecore_evas_buffer_pixels_get(ee), W * H * sizeof(uint32_t));
   else
     {
        Eina_Tmpstr *file = NULL;
        Ecore_Evas *loader;
        Evas_Object *im;
        Snapshot shot;
        int fd;

        fd = eina_file_mkstemp("evas_test_filter_XXXXXX.png", &file);
        fail_if(fd < 0);
        close(fd);
        /* a snapshot is only readable once rendered */
        shot.snap = snap;
        shot.file = file;
        evas_damage_rectangle_add(evas, 0, 0, W, H);
        evas_event_callback_add(evas, EVAS_CALLBACK_RENDER_POST,
                                _snapshot_save, &shot);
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
     }
   ecore_evas_free(ee);

   return EINA_TRUE;
}

/* A program which fails to parse or to run only says so in the log: count
 * those errors, or a case expecting nothing would pass. */
static int _errors;

static void
_error_count(const Eina_Log_Domain *d, Eina_Log_Level level, const char *file,
             const char *fnc, int line, const char *fmt, void *data,
             va_list args)
{
   if (level <= EINA_LOG_LEVEL_ERR) _errors++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, data, args);
}

/* the same with an opaque black input */
static Eina_Bool
_image_render(const char *engine, const char *code, uint32_t *out)
{
   Eina_Bool ret;

   _input = 0xff000000;
   ret = _render(engine, code, out);
   _input = 0;

   return ret;
}

static void
_cases_check(const char *engine, const Value_Case *cases, int count)
{
   static uint32_t out[W * H];
   int failed = 0;

   for (int n = 0; n < count; n++)
     {
        const Value_Case *t = &cases[n];
        char code[1024];

        snprintf(code, sizeof(code), BUFFERS "%s", t->code);
        _errors = 0;
        eina_log_print_cb_set(_error_count, NULL);
        if (!_render(engine, code, out)) return;
        eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
        if (_errors)
          {
             fprintf(stderr, "VALUE %s: %s: %d errors logged\n",
                     engine, t->name, _errors);
             failed++;
             continue;
          }

        for (int k = 0; k < t->count; k++)
          {
             const Probe *p = &t->probes[k];
             const uint32_t got = out[(p->y * W) + p->x];
             const int r = (got >> 16) & 0xff, g = (got >> 8) & 0xff,
                       b = got & 0xff;

             if ((abs(r - p->r) <= 8) && (abs(g - p->g) <= 8) &&
                 (abs(b - p->b) <= 8))
               continue;
             fprintf(stderr, "VALUE %s: %s: at %d,%d got %d,%d,%d "
                     "expected %d,%d,%d\n", engine, t->name, p->x, p->y,
                     r, g, b, p->r, p->g, p->b);
             failed++;
             break;
          }
     }
   ck_assert_int_eq(failed, 0);
}

#define GROUP(Name) \
   EFL_START_TEST(evas_filter_values_##Name) \
   { \
      _cases_check("buffer", _##Name##_cases, \
                   EINA_C_ARRAY_LENGTH(_##Name##_cases)); \
   } \
   EFL_END_TEST \
   EFL_START_TEST(evas_filter_gl_values_##Name) \
   { \
      _cases_check("opengl_x11", _##Name##_cases, \
                   EINA_C_ARRAY_LENGTH(_##Name##_cases)); \
   } \
   EFL_END_TEST

GROUP(fill)
GROUP(blend)
GROUP(fillmode)
GROUP(blur)
GROUP(grow)
GROUP(mask)
GROUP(curve)
GROUP(displace)
GROUP(transform)
GROUP(color)
GROUP(bump)

/* Neither of these is a mistake of the program: they must not log errors. */
static void
_quiet_check(const char *engine)
{
   Ecore_Evas *ee;
   Evas_Object *o, *text, *source;

   ee = ecore_evas_new(engine, 0, 0, W, H, NULL);
   if (!ee) return;
   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   _errors = 0;
   eina_log_print_cb_set(_error_count, NULL);

   source = evas_object_rectangle_add(ecore_evas_get(ee));
   evas_object_resize(source, 16, 8);
   evas_object_show(source);

   /* a source set ahead of the program using it */
   o = evas_object_image_filled_add(ecore_evas_get(ee));
   evas_object_image_size_set(o, W, H);
   evas_object_resize(o, W, H);
   efl_gfx_filter_source_set(o, "s", source);
   efl_gfx_filter_program_set(o, "s = buffer { src = 's' } blend { src = s } "
                              "blend { }", "quiet");
   evas_object_show(o);

   /* programs which never read their input */
   o = evas_object_image_filled_add(ecore_evas_get(ee));
   evas_object_image_size_set(o, W, H);
   evas_object_resize(o, W, H);
   efl_gfx_filter_program_set(o, "fill { color = 'red' }", "quiet");
   evas_object_show(o);
   text = evas_object_text_add(ecore_evas_get(ee));
   evas_object_text_font_set(text, "DejaVuSans", 20);
   evas_object_text_text_set(text, "Text");
   efl_gfx_filter_program_set(text, "fill { color = 'red' }", "quiet");
   evas_object_show(text);

   ecore_evas_manual_render(ee);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(_errors, 0);
   ecore_evas_free(ee);
}

EFL_START_TEST(evas_filter_quiet)
{
   _quiet_check("buffer");
}
EFL_END_TEST

EFL_START_TEST(evas_filter_gl_quiet)
{
   _quiet_check("opengl_x11");
}
EFL_END_TEST

/* A translucent or clipped object is so once, filtered or not. Colors given to
 * Evas are premultiplied. */
typedef struct _Alpha_Case Alpha_Case;
struct _Alpha_Case
{
   const char *name;
   int image;   /* 0 a Text, 1 a black image, 2 a white one, 3 scaled */
   int red, alpha, clip_alpha;
   const char *code;
   Probe darkest;
};

static void
_alpha_check(const char *engine)
{
#define BLACK "blend { color = 'black' }"
#define GROWN "a = buffer { 'alpha' } grow { 2, dst = a } " \
              "blend { a, color = 'black' }"
#define GREY(v) { 0, 0, v, v, v }
   static const Alpha_Case cases[] = {
      { "opaque text", 0, 0, 255, 255, BLACK, GREY(0) },
      { "translucent text", 0, 0, 64, 255, BLACK, GREY(191) },
      { "clipped text", 0, 0, 255, 64, BLACK, GREY(191) },
      { "translucent clipped text", 0, 0, 128, 128, BLACK, GREY(191) },
      { "translucent text grown", 0, 0, 64, 255, GROWN, GREY(191) },
      { "translucent text in its color", 0, 64, 64, 255,
        "blend { color = state.color }", { 0, 0, 255, 191, 191 } },
      { "opaque text in its color", 0, 255, 255, 255,
        "blend { color = state.color }", { 0, 0, 255, 0, 0 } },
      { "opaque image", 1, 0, 255, 255, "blend { }", GREY(0) },
      { "translucent image", 1, 0, 64, 255, "blend { }", GREY(191) },
      { "clipped image", 1, 0, 255, 64, "blend { }", GREY(191) },
      { "translucent clipped image", 1, 0, 128, 128, "blend { }", GREY(191) },
      /* the color of an image modulates it, filtered or not */
      { "tinted image", 2, 128, 255, 255, "blend { }", { 0, 0, 128, 0, 0 } },
      { "tinted image, no filter", 2, 128, 255, 255, NULL,
        { 0, 0, 128, 0, 0 } },
      { "tinted scaled image", 3, 128, 255, 255, "blend { }",
        { 0, 0, 128, 0, 0 } },
      { "tinted translucent image", 2, 64, 128, 255, "blend { }",
        { 0, 0, 191, 127, 127 } },
      { "tinted clipped image", 2, 128, 255, 128, "blend { }",
        { 0, 0, 191, 127, 127 } },
      { "tinted image blended in its color", 2, 128, 255, 255,
        "blend { color = state.color }", { 0, 0, 128, 0, 0 } },
      /* that of a Text is its text color, a filter picks its own */
      { "text color left to the filter", 0, 255, 255, 255,
        "blend { color = '#0f0' }", { 0, 0, 0, 255, 0 } },
   };
   int failed = 0;

   for (unsigned n = 0; n < EINA_C_ARRAY_LENGTH(cases); n++)
     {
        const Alpha_Case *t = &cases[n];
        Ecore_Evas *ee;
        Evas_Object *bg, *clip, *o, *snap;
        Eina_Tmpstr *file = NULL;
        Snapshot shot;
        Ecore_Evas *loader;
        Evas_Object *im;
        uint32_t *pixels, darkest = 0xffffffff;
        int fd, best = 1000, r, g, b;
        Evas *evas;

        ee = ecore_evas_new(engine, 0, 0, W, H, NULL);
        if (!ee) return;
        ecore_evas_show(ee);
        ecore_evas_manual_render_set(ee, EINA_TRUE);
        evas = ecore_evas_get(ee);

        bg = evas_object_rectangle_add(evas);
        evas_object_resize(bg, W, H);
        evas_object_show(bg);
        clip = evas_object_rectangle_add(evas);
        evas_object_color_set(clip, t->clip_alpha, t->clip_alpha,
                              t->clip_alpha, t->clip_alpha);
        evas_object_resize(clip, W, H);
        evas_object_show(clip);

        if (!t->image)
          {
             o = evas_object_text_add(evas);
             evas_object_text_font_set(o, "DejaVuSans:style=Bold", 48);
             evas_object_text_text_set(o, "MMM");
          }
        else
          {
             const int w = (t->image == 3) ? W / 4 : W;
             const int h = (t->image == 3) ? H / 4 : H;

             o = evas_object_image_filled_add(evas);
             evas_object_image_size_set(o, w, h);
             pixels = evas_object_image_data_get(o, EINA_TRUE);
             for (int k = 0; k < w * h; k++)
               pixels[k] = (t->image == 1) ? 0xff000000 : 0xffffffff;
             evas_object_image_data_set(o, pixels);
             evas_object_image_data_update_add(o, 0, 0, w, h);
             evas_object_resize(o, W, H);
          }
        evas_object_color_set(o, t->red, 0, 0, t->alpha);
        evas_object_clip_set(o, clip);
        efl_gfx_filter_program_set(o, t->code, "alpha");
        evas_object_show(o);

        snap = evas_object_image_filled_add(evas);
        evas_object_image_snapshot_set(snap, EINA_TRUE);
        evas_object_resize(snap, W, H);
        evas_object_show(snap);

        fd = eina_file_mkstemp("evas_test_filter_XXXXXX.png", &file);
        fail_if(fd < 0);
        close(fd);
        shot.snap = snap;
        shot.file = file;
        evas_event_callback_add(evas, EVAS_CALLBACK_RENDER_POST,
                                _snapshot_save, &shot);
        ecore_evas_manual_render(ee);

        loader = ecore_evas_buffer_new(1, 1);
        im = evas_object_image_add(ecore_evas_get(loader));
        evas_object_image_file_set(im, file, NULL);
        pixels = evas_object_image_data_get(im, EINA_FALSE);
        fail_if(!pixels);
        for (int k = 0; k < W * H; k++)
          {
             const int sum = ((pixels[k] >> 16) & 0xff) +
               ((pixels[k] >> 8) & 0xff) + (pixels[k] & 0xff);

             if (sum < best)
               {
                  best = sum;
                  darkest = pixels[k];
               }
          }
        evas_object_image_data_set(im, pixels);
        ecore_evas_free(loader);
        unlink(file);
        eina_tmpstr_del(file);
        ecore_evas_free(ee);

        r = (darkest >> 16) & 0xff;
        g = (darkest >> 8) & 0xff;
        b = darkest & 0xff;
        if ((abs(r - t->darkest.r) <= 8) && (abs(g - t->darkest.g) <= 8) &&
            (abs(b - t->darkest.b) <= 8))
          continue;
        fprintf(stderr, "VALUE %s: %s: got %d,%d,%d expected %d,%d,%d\n",
                engine, t->name, r, g, b,
                t->darkest.r, t->darkest.g, t->darkest.b);
        failed++;
     }
   ck_assert_int_eq(failed, 0);
#undef BLACK
#undef GROWN
#undef GREY
}

EFL_START_TEST(evas_filter_alpha)
{
   _alpha_check("buffer");
}
EFL_END_TEST

EFL_START_TEST(evas_filter_gl_alpha)
{
   _alpha_check("opengl_x11");
}
EFL_END_TEST

typedef struct _Padding_Case Padding_Case;
struct _Padding_Case
{
   const char *code;
   int l, r, t, b;
};

static const Padding_Case _paddings[] = {
   { "padding_set { 8 } blend { }", 8, 8, 8, 8 },
   { "padding_set { l = 4, r = 8, t = 12, b = 16 } blend { }", 4, 8, 12, 16 },
   { "padding_set { 4, 8, 12, 16 } blend { }", 4, 8, 12, 16 },
   /* r defaults to l, t to r, b to t */
   { "padding_set { l = 6 } blend { }", 6, 6, 6, 6 },
   { "padding_set { l = 4, r = 8 } blend { }", 4, 8, 8, 8 },
   { "padding_set { l = 4, r = 8, t = 12 } blend { }", 4, 8, 12, 12 },
   /* invalid values reset all of them */
   { "padding_set { l = -4, r = 8 } blend { }", 0, 0, 0, 0 },
};

/* A Text object grows by the padding of its filter, and its text moves by the
 * left and top ones; an image keeps its size and shrinks its content. */
static void
_padding_check(const char *engine)
{
   static uint32_t out[W * H];
   Ecore_Evas *ee;
   Evas_Object *text;
   Evas_Coord w0, h0, w, h;
   int failed = 0;

   for (unsigned n = 0; n < EINA_C_ARRAY_LENGTH(_paddings); n++)
     {
        const Padding_Case *t = &_paddings[n];
        int x0 = W, y0 = H, x1 = -1, y1 = -1;

        ee = ecore_evas_new(engine, 0, 0, W, H, NULL);
        if (!ee) return;
        text = evas_object_text_add(ecore_evas_get(ee));
        evas_object_text_font_set(text, "DejaVuSans", 20);
        evas_object_text_text_set(text, "Text");
        evas_object_geometry_get(text, NULL, NULL, &w0, &h0);
        efl_gfx_filter_program_set(text, t->code, "padding");
        evas_object_geometry_get(text, NULL, NULL, &w, &h);
        ecore_evas_free(ee);
        if ((w != w0 + t->l + t->r) || (h != h0 + t->t + t->b))
          {
             fprintf(stderr, "VALUE %s: text is %dx%d, expected %dx%d: %s\n",
                     engine, w, h, w0 + t->l + t->r, h0 + t->t + t->b, t->code);
             failed++;
          }

        if (!_image_render(engine, t->code, out)) return;
        for (int y = 0; y < H; y++)
          for (int x = 0; x < W; x++)
            if ((out[(y * W) + x] & 0xff) < 128)
              {
                 if (x < x0) x0 = x;
                 if (x > x1) x1 = x;
                 if (y < y0) y0 = y;
                 if (y > y1) y1 = y;
              }
        if ((x0 != t->l) || (y0 != t->t) ||
            (x1 != W - t->r - 1) || (y1 != H - t->b - 1))
          {
             fprintf(stderr, "VALUE %s: image covers %d,%d to %d,%d, expected "
                     "%d,%d to %d,%d: %s\n", engine, x0, y0, x1, y1, t->l,
                     t->t, W - t->r - 1, H - t->b - 1, t->code);
             failed++;
          }
     }
   ck_assert_int_eq(failed, 0);
}

EFL_START_TEST(evas_filter_padding_set)
{
   _padding_check("buffer");
}
EFL_END_TEST

EFL_START_TEST(evas_filter_gl_padding_set)
{
   _padding_check("opengl_x11");
}
EFL_END_TEST

void evas_test_filter_values(TCase *tc)
{
   tcase_add_test(tc, evas_filter_padding_set);
   if (getenv("DISPLAY")) tcase_add_test(tc, evas_filter_gl_padding_set);
   tcase_add_test(tc, evas_filter_alpha);
   if (getenv("DISPLAY")) tcase_add_test(tc, evas_filter_gl_alpha);
   tcase_add_test(tc, evas_filter_quiet);
   if (getenv("DISPLAY")) tcase_add_test(tc, evas_filter_gl_quiet);

#define ADD(Name) \
   tcase_add_test(tc, evas_filter_values_##Name); \
   if (getenv("DISPLAY")) tcase_add_test(tc, evas_filter_gl_values_##Name);

   ADD(fill);
   ADD(blend);
   ADD(fillmode);
   ADD(blur);
   ADD(grow);
   ADD(mask);
   ADD(curve);
   ADD(displace);
   ADD(transform);
   ADD(color);
   ADD(bump);
}
