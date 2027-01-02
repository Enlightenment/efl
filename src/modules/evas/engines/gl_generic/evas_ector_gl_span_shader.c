// Span-lookup GLSL shaders for the Ector GL engine.
//
// Provides shader compilation, texture upload, and draw functions for the
// span-buffer GL rendering path.  These functions are the real implementations
// of the stubs declared in evas_ector_gl_span.h; the stubs in
// evas_ector_gl_span.c are compiled only under SPAN_COLLECTOR_TEST_BUILD.
//
// GL function access: evas_gl_private.h -> evas_gl_common.h pulls in
// <GLES2/gl2.h> (when GL_GLES) or the desktop GL headers, providing all
// glCreateShader/glGenTextures/etc. symbols directly.

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include "evas_common_private.h"
#include "evas_gl_private.h"
#include "evas_ector_log_restore.h"

#include "evas_ector_gl_span.h"
#include "evas_ector_gl_grad_atlas.h"

// Paste a C integer constant into GLSL source, so C and the shaders share
// one definition.  The indirection expands the macro before stringifying.
#define SPAN_GLSL_INT_(x) #x
#define SPAN_GLSL_INT(x)  SPAN_GLSL_INT_(x)

// Scratch buffer for the no-EXT_unpack_subimage upload path: span rows are
// copied here tightly packed so one glTexSubImage2D covers the whole
// sub-rect.  Grown on demand, never shrunk; freed in evas_gl_span_shader_shutdown.
static uint8_t *_span_pack_buf = NULL;
static size_t   _span_pack_sz  = 0;

// ------------------------------------------------------------------
// Pixel-unpack buffer staging
// ------------------------------------------------------------------

// Uploading span rows straight from client memory makes the driver swizzle
// them into the texture's tiled layout on the CPU.  Staging them through a
// pixel-unpack buffer instead lets the GPU do that as a blit, which measured
// ~20% off the span upload cost on Gen9/iris.
//
// Needs GLES 3 or GL_NV_pixel_buffer_object; where neither is present the
// client-memory path below is used unchanged.
#ifndef GL_PIXEL_UNPACK_BUFFER
# define GL_PIXEL_UNPACK_BUFFER 0x88EC
#endif

static GLuint _span_pbo = 0;
static size_t _span_pbo_size = 0;
static int    _span_pbo_ok = -1;   // -1 unprobed, 0 unusable, 1 usable

// Bind the staging buffer and make sure it holds @p need bytes, growing it
// on a high-water mark.
//
// Respecifying the store on every upload orphans it, which avoids waiting on
// a copy the GPU may still be reading - but it also makes the driver take a
// fresh buffer object from the kernel each time.  At the sizes a whole pass
// reaches that showed up as four times the ioctl time.  Allocate once and
// refill instead; a single upload per pass leaves more than enough slack for
// the previous blit to have drained.
static void
_span_pbo_bind(size_t need)
{
   if (!_span_pbo) glGenBuffers(1, &_span_pbo);
   glBindBuffer(GL_PIXEL_UNPACK_BUFFER, _span_pbo);
   if (need > _span_pbo_size)
     {
        glBufferData(GL_PIXEL_UNPACK_BUFFER, (GLsizeiptr)need, NULL,
                     GL_STREAM_DRAW);
        _span_pbo_size = need;
     }
}

static int
_span_pbo_usable(void)
{
   const char *ver, *ext;

   if (_span_pbo_ok >= 0) return _span_pbo_ok;

   _span_pbo_ok = 0;
   ver = (const char *)glGetString(GL_VERSION);
   ext = (const char *)glGetString(GL_EXTENSIONS);

   // "OpenGL ES 3.x" has it in core; on ES 2 it needs the NV extension.
   // Desktop GL has had it since 2.1.
   if ((ver && (strstr(ver, "OpenGL ES 3") || !strstr(ver, "OpenGL ES"))) ||
       (ext && strstr(ext, "pixel_buffer_object")))
     _span_pbo_ok = 1;

   if (!_span_pbo_ok)
     INF("span shader: no pixel buffer objects, uploading from client memory");
   return _span_pbo_ok;
}

static uint8_t *
_span_pack_buf_get(size_t need)
{
   if (need > _span_pack_sz)
     {
        uint8_t *p = realloc(_span_pack_buf, need);
        if (!p) return NULL;
        _span_pack_buf = p;
        _span_pack_sz  = need;
     }
   return _span_pack_buf;
}

// ------------------------------------------------------------------
// GLSL shader source strings
// ------------------------------------------------------------------

// ------------------------------------------------------------------
// Varying declaration blocks (VS writes, FS reads)
// ------------------------------------------------------------------

// Common varyings present in all variants.
static const char _glsl_varyings_common[] =
   "varying SPAN_HP vec2 v_pos;\n"
   "varying SPAN_HP vec2 v_fill_off;\n"
   "varying SPAN_HP vec2 v_stroke_off;\n"
   "varying SPAN_HP float v_max_spans;\n"
   "varying SPAN_HP float v_has_flags;\n"  // (has_fill | has_stroke<<1) as float
   "varying SPAN_HP float v_fill_x_min;\n"
   "varying SPAN_HP float v_stroke_x_min;\n"
   "varying mediump vec4 v_mul_col;\n";

static const char _glsl_varyings_solid[] =
   "varying mediump vec4 v_fill_col;\n"
   "varying mediump vec4 v_stroke_col;\n";

static const char _glsl_varyings_gradient[] =
   "varying SPAN_HP vec4 v_fill_grad_abc_y;\n"
   "varying SPAN_HP vec4 v_fill_grad_def;\n"
   "varying SPAN_HP vec4 v_fill_grad_radial;\n"
   "varying SPAN_HP vec4 v_stroke_grad_abc_y;\n"
   "varying SPAN_HP vec4 v_stroke_grad_def;\n"
   "varying SPAN_HP vec4 v_stroke_grad_radial;\n";

static const char _glsl_varyings_mask[] =
   "varying SPAN_HP vec4 v_mask_off_size;\n"
   "varying mediump vec2 v_mask_comp_inv;\n";

// ------------------------------------------------------------------
// Attribute declaration blocks (per-vertex data -> VS input)
// ------------------------------------------------------------------

static const char _glsl_attributes_common[] =
   "attribute highp vec2  a_position;\n"
   "attribute highp vec4  a_pos_fill_off;\n"
   "attribute highp vec4  a_stroke_off_flags;\n"
   "attribute highp vec2  a_x_min;\n"
   "attribute mediump vec4 a_mul_col;\n";

static const char _glsl_attributes_solid[] =
   "attribute mediump vec4 a_fill_col;\n"
   "attribute mediump vec4 a_stroke_col;\n";

static const char _glsl_attributes_gradient[] =
   "attribute highp vec4 a_fill_grad_abc_y;\n"
   "attribute highp vec4 a_fill_grad_def;\n"
   "attribute highp vec4 a_fill_grad_radial;\n"
   "attribute highp vec4 a_stroke_grad_abc_y;\n"
   "attribute highp vec4 a_stroke_grad_def;\n"
   "attribute highp vec4 a_stroke_grad_radial;\n";

static const char _glsl_attributes_mask[] =
   "attribute highp vec4 a_mask_off_size;\n"
   "attribute mediump vec2 a_mask_comp_inv;\n";

// ------------------------------------------------------------------
// Vertex shader main bodies - one per variant family
// ------------------------------------------------------------------

// Solid, no mask.
static const char _glsl_vs_main_solid[] =
   "void main() {\n"
   "   gl_Position    = vec4(a_position, 0.0, 1.0);\n"
   "   v_pos          = a_pos_fill_off.xy;\n"
   "   v_fill_off     = a_pos_fill_off.zw;\n"
   "   v_stroke_off   = a_stroke_off_flags.xy;\n"
   "   v_max_spans    = a_stroke_off_flags.z;\n"
   "   v_has_flags    = a_stroke_off_flags.w;\n"
   "   v_fill_x_min   = a_x_min.x;\n"
   "   v_stroke_x_min = a_x_min.y;\n"
   "   v_mul_col      = a_mul_col;\n"
   "   v_fill_col     = a_fill_col;\n"
   "   v_stroke_col   = a_stroke_col;\n"
   "}\n";

// Solid with composite mask.
// Decodes comp_method (slot 0) -> mask_op (0=multiply,1=add,2=difference)
// so the FS can keep its existing mop < 0.5 / mop < 1.5 logic.
// Slot 1 (mask_inv) is already pre-decoded by _span_fill_vertices.
static const char _glsl_vs_main_solid_mask[] =
   "void main() {\n"
   "   gl_Position    = vec4(a_position, 0.0, 1.0);\n"
   "   v_pos          = a_pos_fill_off.xy;\n"
   "   v_fill_off     = a_pos_fill_off.zw;\n"
   "   v_stroke_off   = a_stroke_off_flags.xy;\n"
   "   v_max_spans    = a_stroke_off_flags.z;\n"
   "   v_has_flags    = a_stroke_off_flags.w;\n"
   "   v_fill_x_min   = a_x_min.x;\n"
   "   v_stroke_x_min = a_x_min.y;\n"
   "   v_mul_col      = a_mul_col;\n"
   "   v_fill_col     = a_fill_col;\n"
   "   v_stroke_col   = a_stroke_col;\n"
   "   v_mask_off_size = a_mask_off_size;\n"
   "   /* Decode comp_method in slot 0 to mask_op (0=multiply,1=add,2=difference).\n"
   "    * Slot 1 carries pre-decoded mask_inv (0=normal, 1=invert).\n"
   "    * comp_method 3 = ADD, 6 = DIFFERENCE, all others = MULTIPLY.\n"
   "    * Use tight range [2.5,3.5) so method 4 falls through to mop=0.0. */\n"
   "   highp float cm = a_mask_comp_inv.x;\n"
   "   highp float mop;\n"
   "   if (cm > 5.5)                    mop = 2.0;\n"  // comp_method == 6: MASK_DIFFERENCE
   "   else if (cm > 2.5 && cm < 3.5)  mop = 1.0;\n"  // comp_method == 3 only: MASK_ADD
   "   else                             mop = 0.0;\n"  // methods 1,2,4,5: MULTIPLY
   "   v_mask_comp_inv = vec2(mop, a_mask_comp_inv.y);\n"
   "}\n";

// Gradient, no mask.
static const char _glsl_vs_main_gradient[] =
   "void main() {\n"
   "   gl_Position    = vec4(a_position, 0.0, 1.0);\n"
   "   v_pos          = a_pos_fill_off.xy;\n"
   "   v_fill_off     = a_pos_fill_off.zw;\n"
   "   v_stroke_off   = a_stroke_off_flags.xy;\n"
   "   v_max_spans    = a_stroke_off_flags.z;\n"
   "   v_has_flags    = a_stroke_off_flags.w;\n"
   "   v_fill_x_min   = a_x_min.x;\n"
   "   v_stroke_x_min = a_x_min.y;\n"
   "   v_mul_col      = a_mul_col;\n"
   "   v_fill_grad_abc_y    = a_fill_grad_abc_y;\n"
   "   v_fill_grad_def      = a_fill_grad_def;\n"
   "   v_fill_grad_radial   = a_fill_grad_radial;\n"
   "   v_stroke_grad_abc_y  = a_stroke_grad_abc_y;\n"
   "   v_stroke_grad_def    = a_stroke_grad_def;\n"
   "   v_stroke_grad_radial = a_stroke_grad_radial;\n"
   "}\n";

// Gradient with composite mask.
static const char _glsl_vs_main_gradient_mask[] =
   "void main() {\n"
   "   gl_Position    = vec4(a_position, 0.0, 1.0);\n"
   "   v_pos          = a_pos_fill_off.xy;\n"
   "   v_fill_off     = a_pos_fill_off.zw;\n"
   "   v_stroke_off   = a_stroke_off_flags.xy;\n"
   "   v_max_spans    = a_stroke_off_flags.z;\n"
   "   v_has_flags    = a_stroke_off_flags.w;\n"
   "   v_fill_x_min   = a_x_min.x;\n"
   "   v_stroke_x_min = a_x_min.y;\n"
   "   v_mul_col      = a_mul_col;\n"
   "   v_fill_grad_abc_y    = a_fill_grad_abc_y;\n"
   "   v_fill_grad_def      = a_fill_grad_def;\n"
   "   v_fill_grad_radial   = a_fill_grad_radial;\n"
   "   v_stroke_grad_abc_y  = a_stroke_grad_abc_y;\n"
   "   v_stroke_grad_def    = a_stroke_grad_def;\n"
   "   v_stroke_grad_radial = a_stroke_grad_radial;\n"
   "   v_mask_off_size      = a_mask_off_size;\n"
   "   /* comp_method 3 = ADD, 6 = DIFFERENCE, all others = MULTIPLY.\n"
   "    * Tight range [2.5,3.5) excludes method 4 from the ADD branch. */\n"
   "   highp float cm = a_mask_comp_inv.x;\n"
   "   highp float mop;\n"
   "   if (cm > 5.5)                    mop = 2.0;\n"  // comp_method == 6: MASK_DIFFERENCE
   "   else if (cm > 2.5 && cm < 3.5)  mop = 1.0;\n"  // comp_method == 3 only: MASK_ADD
   "   else                             mop = 0.0;\n"  // methods 1,2,4,5: MULTIPLY
   "   v_mask_comp_inv = vec2(mop, a_mask_comp_inv.y);\n"
   "}\n";

// ------------------------------------------------------------------
// Shared GLSL fragment shader source fragments
// ------------------------------------------------------------------

// Fragment-stage highp is optional in GLSL ES 1.00.  glGetShaderPrecisionFormat
// reports range == 0 and precision == 0 when a format is unsupported, which is
// how we detect it.  The result is injected as the SPAN_HP macro into *both*
// stages, because a varying's precision qualifier has to agree across them.
static int _span_fs_highp = -1;   // -1 unprobed, 0 unsupported, 1 supported

static int
_span_fragment_highp_supported(void)
{
   GLint range[2] = { 0, 0 };
   GLint precision = 0;

   if (_span_fs_highp >= 0) return _span_fs_highp;

   glGetShaderPrecisionFormat(GL_FRAGMENT_SHADER, GL_HIGH_FLOAT,
                              range, &precision);
   _span_fs_highp = ((range[0] != 0) || (range[1] != 0) || (precision != 0)) ? 1 : 0;
   if (!_span_fs_highp)
     INF("span shader: fragment highp unsupported, falling back to mediump");
   return _span_fs_highp;
}

static const char _glsl_hp_highp[]   = "#define SPAN_HP highp\n";
static const char _glsl_hp_mediump[] = "#define SPAN_HP mediump\n";

// Widest variant (gradient + mask) resource usage, counted from the shader
// source blocks: 5 common + 6 gradient + 2 mask attributes, and roughly 11
// packed varying vectors.  GLES2 guarantees only 8 of each.
// Both sides of a shape, split as much as they can be, fit in this width.
#define SPAN_PAGE_W     1280
#define SPAN_PAGE_H_MIN 1024

#define SPAN_WIDE_MAX_ATTRIBS   13
#define SPAN_WIDE_MAX_VARYINGS  11

typedef enum {
   SPAN_TIER_AUTO = 0,
   SPAN_TIER_WIDE = 1,
   SPAN_TIER_OFF  = 2
} Span_Tier;

static int _span_tier_resolved = -1;  // -1 unresolved, else Span_Tier

static Span_Tier
_span_tier_get(void)
{
   const char *env;
   GLint attribs = 0, varyings = 0, texture = 0;

   if (_span_tier_resolved >= 0) return (Span_Tier)_span_tier_resolved;

   env = getenv("EVAS_GL_SPAN_TIER");
   if (env)
     {
        if (!strcmp(env, "wide"))
          {
             _span_tier_resolved = SPAN_TIER_WIDE;
             goto done;
          }
        if (!strcmp(env, "off"))
          {
             _span_tier_resolved = SPAN_TIER_OFF;
             goto done;
          }
        if (!strcmp(env, "compact"))
          {
             ERR("EVAS_GL_SPAN_TIER=compact is not implemented yet "
                 "(Stage 2); falling back to auto");
          }
        else if (strcmp(env, "auto"))
          {
             ERR("EVAS_GL_SPAN_TIER: unknown value '%s'; falling back to auto", env);
          }
     }

   glGetIntegerv(GL_MAX_TEXTURE_SIZE,    &texture);
   glGetIntegerv(GL_MAX_VERTEX_ATTRIBS,  &attribs);
#ifdef GL_MAX_VARYING_VECTORS
   glGetIntegerv(GL_MAX_VARYING_VECTORS, &varyings);
#else
   glGetIntegerv(GL_MAX_VARYING_FLOATS, &varyings);
   varyings /= 4;
#endif

   if ((attribs == 0) && (varyings == 0))
     {
        // Both queries came back 0: this means glGetIntegerv failed (e.g. no
        // current GL context yet), not that the device genuinely reports 0
        // attributes/varyings.  Do not memoize - leave _span_tier_resolved
        // unresolved so the next call (once a context is current) retries.
        INF("span tier query returned 0/0; assuming no current GL context, "
            "will retry on next call");
        return SPAN_TIER_OFF;
     }

   if ((attribs  < SPAN_WIDE_MAX_ATTRIBS) ||
       (varyings < SPAN_WIDE_MAX_VARYINGS))
     {
        INF("span path disabled: device reports %d vertex attributes and %d "
            "varying vectors, the span shaders need %d and %d",
            (int)attribs, (int)varyings,
            SPAN_WIDE_MAX_ATTRIBS, SPAN_WIDE_MAX_VARYINGS);
        _span_tier_resolved = SPAN_TIER_OFF;
     }
   else if (texture < SPAN_PAGE_W)
     {
        INF("span path disabled: textures of %d at most, the page is %d wide",
            (int)texture, SPAN_PAGE_W);
        _span_tier_resolved = SPAN_TIER_OFF;
     }
   else
     _span_tier_resolved = SPAN_TIER_WIDE;

done:
   return (Span_Tier)_span_tier_resolved;
}

// Default precision: mediump for register pressure on tilers (V3D 4.2 / Mali).
// Locals and uniforms that need fp32 (gradient coefficients, pixel
// positions) are explicitly qualified highp at their declaration site.
static const char _glsl_precision[] =
   "precision mediump float;\n";

// Which span-data bindings the variant declares uniforms for.  The
// shader source is assembled from a binding-specific uniforms block so
// that the GLSL compiler never sees a sampler the variant does not use,
// removing the need for the "* 0.0" sampler-keep workaround.
typedef enum {
   SPAN_BIND_FILL_AND_STROKE = 0,  // fill texture + stroke texture
   SPAN_BIND_FILL_ONLY       = 1,  // fill texture only
   SPAN_BIND_STROKE_ONLY     = 2,  // stroke texture only
   SPAN_BIND_COUNT
} Span_Bind_Set;

// Always present, regardless of bindings.
// #define MAX_SPANS must match SPAN_COLLECTOR_DEFAULT_MAX_SPANS (64).
// Per-shape data (mul_col, offsets, max_spans) are now varyings;
// only the shared pool reciprocals and atlas sampler remain as uniforms.
// u_mask_tex is also a uniform (sampler); only present in mask variants.
static const char _glsl_uniforms_shared[] =
   "uniform SPAN_HP float u_inv_tw;\n"
   "uniform SPAN_HP float u_inv_th;\n"
   "uniform sampler2D u_grad_ramp_atlas;\n"
   "#define MAX_SPANS 64\n";

// Fill-and-stroke binding set: both span samplers.
//
// Per-shape data (offsets, x_min, has_fill/has_stroke) moved to varyings.
// Samplers still declared as uniforms; the has_fill/has_stroke values are
// decoded from v_has_flags in main() - no per-binding defines needed.
static const char _glsl_uniforms_bind_fs[] =
   "uniform sampler2D u_fill_spans;\n"
   "uniform sampler2D u_stroke_spans;\n";

// Fill-only binding set: fill sampler only.
//
// u_stroke_spans is also declared so that identifiers in dead branches
// resolve on strict GLSL ES 2.0 front-ends (V3D 4.2).  The has_s integer
// (decoded from v_has_flags) will be 0 for fill-only shapes, making the
// stroke branch statically dead after constant folding.
static const char _glsl_uniforms_bind_f[] =
   "uniform sampler2D u_fill_spans;\n"
   "uniform sampler2D u_stroke_spans;\n";

// Stroke-only binding set: stroke sampler only.
//
// u_fill_spans is also declared for dead-branch resolution (see fill-only
// comment above).  has_f decoded from v_has_flags will be 0.
static const char _glsl_uniforms_bind_s[] =
   "uniform sampler2D u_stroke_spans;\n"
   "uniform sampler2D u_fill_spans;\n";

// Composite mask uniforms (present only in *_mask variants).
// Only the sampler remains; size, offset, op, inv moved to varyings.
static const char _glsl_uniforms_mask[] =
   "uniform sampler2D u_mask_tex;\n";

// scan_spans() - shared by solid and solid_mask shaders.
//
// Each span entry is 1 texel (4 bytes) in the span texture:
//   byte0 (B): coverage - AA coverage 0-255
//   byte1 (G): len      - span length (max 255; longer spans are split)
//   byte2 (R): gap      - distance from end of previous span on this row
//   byte3 (A): reserved - zero
static const char _glsl_scan_spans[] =
   "\n"
   "/* Scan one span texture row, accumulating coverage-weighted base_col\n"
   " * via premultiplied-alpha src-over into result. */\n"
   "vec4 scan_spans(sampler2D tex, SPAN_HP vec2 off, vec4 base_col, SPAN_HP float px,\n"
   "                SPAN_HP float fy, SPAN_HP float inv_tw, int max_s, int x_min, vec4 res) {\n"
   "   int sx = x_min;\n"
   "   for (int i = 0; i < MAX_SPANS; i++) {\n"
   "      if (i >= max_s) break;\n"
   "      SPAN_HP float fx = (off.x + float(i) + 0.5) * inv_tw;\n"
   "      vec4 t = texture2D(tex, vec2(fx, fy));\n"
   "      int gap = int(t.r * 255.0 + 0.5);\n"
   "      int len = int(t.g * 255.0 + 0.5);\n"
   "      float cov = t.b;\n"
   "      if (len == 0) break;\n"
   "      sx += gap;\n"
   "      if (int(px) >= sx && int(px) < sx + len) {\n"
   "         vec4 col = base_col * cov;\n"
   "         res.rgb = col.rgb + res.rgb * (1.0 - col.a);\n"
   "         res.a   = col.a  + res.a   * (1.0 - col.a);\n"
   "         break;\n" // spans of a row never overlap
   "      }\n"
   "      sx += len;\n"
   "   }\n"
   "   return res;\n"
   "}\n";

// grad_spread() - shared by gradient and gradient_mask shaders.
//
// Spread modes:
//   spread == 0 (PAD):     t = clamp(t, 0.0, 1.0)
//   spread == 1 (REFLECT): t = 1.0 - abs(fract(t*0.5)*2.0 - 1.0)
//   spread == 2 (REPEAT):  t = fract(t)
static const char _glsl_grad_spread[] =
   "\n"
   "/* Apply gradient spread mode to t in [-inf, +inf] -> [0, 1].\n"
   " * Parameter and return type are SPAN_HP to preserve precision for\n"
   " * REFLECT/REPEAT on surfaces wider than ~1024 px (mediump fract\n"
   " * loses mantissa bits once t > 1024). */\n"
   "SPAN_HP float grad_spread(SPAN_HP float t, int spread) {\n"
   "   if (spread == 1) {\n"
   "      /* REFLECT: mirror at 0 and 1; arithmetic stays SPAN_HP */\n"
   "      t = 1.0 - abs(fract(t * 0.5) * 2.0 - 1.0);\n"
   "   } else if (spread == 2) {\n"
   "      /* REPEAT; fract in SPAN_HP */\n"
   "      t = fract(t);\n"
   "   } else {\n"
   "      /* PAD (default) */\n"
   "      t = clamp(t, 0.0, 1.0);\n"
   "   }\n"
   "   return t;\n"
   "}\n";

// scan_gradient_spans() - shared by gradient and gradient_mask shaders.
//
// Span buffer format identical to the solid shader (gap, len, coverage).
// On hit, computes gradient parameter t per-pixel (linear or radial) and
// samples the gradient ramp texture.
static const char _glsl_scan_gradient_spans[] =
   "\n"
   "/* Scan one gradient span texture row.  On hit, compute t per-pixel\n"
   " * (linear or radial) and sample the gradient ramp atlas at ramp_v,\n"
   " * then src-over blend into result. */\n"
   "vec4 scan_gradient_spans(sampler2D span_tex, SPAN_HP vec2 off,\n"
   "                         SPAN_HP float ramp_v,\n"
   "                         SPAN_HP float ga, SPAN_HP float gb, SPAN_HP float gc,\n"
   "                         int gspread, int gtype,\n"
   "                         SPAN_HP float gd, SPAN_HP float ge, SPAN_HP float gf,\n"
   "                         SPAN_HP float gra, SPAN_HP float grdx, SPAN_HP float grdy,\n"
   "                         SPAN_HP float px, SPAN_HP float py,\n"
   "                         SPAN_HP float fy, SPAN_HP float inv_tw, int max_s, int x_min, vec4 res) {\n"
   "   int sx = x_min;\n"
   "   for (int i = 0; i < MAX_SPANS; i++) {\n"
   "      if (i >= max_s) break;\n"
   "      SPAN_HP float fx = (off.x + float(i) + 0.5) * inv_tw;\n"
   "      vec4 s = texture2D(span_tex, vec2(fx, fy));\n"
   "      int gap = int(s.r * 255.0 + 0.5);\n"
   "      int len = int(s.g * 255.0 + 0.5);\n"
   "      float cov = s.b;\n"
   "      if (len == 0) break;\n"
   "      sx += gap;\n"
   "      if (int(px) >= sx && int(px) < sx + len) {\n"
   "         vec4 grad_col;\n"
   "         SPAN_HP float t;\n"
   "         if (gtype < " SPAN_GLSL_INT(SPAN_FILL_TYPE_GRADIENT_MIN) ") {\n"
   "            /* Plain colour riding in a gradient variant: the four\n"
   "             * gradient-coefficient slots carry it verbatim, so that a\n"
   "             * shape with a gradient fill and a solid stroke needs one\n"
   "             * program and one draw rather than two. */\n"
   "            grad_col = vec4(ga, gb, gc, ramp_v);\n"
   "         } else {\n"
   "         if (gtype == " SPAN_GLSL_INT(SPAN_FILL_TYPE_RADIAL_GRADIENT) ") {\n"
   "            /* Radial gradient: quadratic solve in gradient space */\n"
   "            SPAN_HP float rx = ga * px + gb * py + gc;\n"
   "            SPAN_HP float ry = gd * px + ge * py + gf;\n"
   "            SPAN_HP float b_val = 2.0 * (rx * grdx + ry * grdy);\n"
   "            /* gra = inv2a = 0.5/a, precomputed on CPU to avoid\n"
   "             * per-fragment division.  Pre-scale b and det like\n"
   "             * the software forward-differencing path does. */\n"
   "            SPAN_HP float b_s = b_val * gra;\n"
   "            SPAN_HP float det = b_s * b_s + (rx * rx + ry * ry) * 2.0 * gra;\n"
   "            t = sqrt(max(det, 0.0)) - b_s;\n"
   "         } else {\n"
   "            /* Linear gradient: affine dot product.\n"
   "             * All operands (ga, gb, gc, px, py) and destination t\n"
   "             * are SPAN_HP; result lands in SPAN_HP t. */\n"
   "            t = ga * px + gb * py + gc;\n"
   "         }\n"
   "         t = grad_spread(t, gspread);\n"
   "         grad_col = texture2D(u_grad_ramp_atlas, vec2(t, ramp_v));\n"
   "         }\n"
   "         vec4 col = grad_col * cov;\n"
   "         res.rgb = col.rgb + res.rgb * (1.0 - col.a);\n"
   "         res.a   = col.a  + res.a   * (1.0 - col.a);\n"
   "         break;\n" // spans of a row never overlap
   "      }\n"
   "      sx += len;\n"
   "   }\n"
   "   return res;\n"
   "}\n";

// main() body for solid shaders: px/py setup, fill/stroke dispatch.
// Everything up to but not including gl_FragColor.
// Reads per-shape data from varyings (not uniforms).
static const char _glsl_main_solid_body[] =
   "\n"
   "void main() {\n"
   "   int max_s  = int(v_max_spans + 0.5);\n"
   "   int has_f  = int(mod(v_has_flags + 0.5, 2.0));\n"
   "   int has_s  = int(v_has_flags + 0.5) / 2;\n"
   "   int fill_xm = int(v_fill_x_min + 0.5);\n"
   "   int stk_xm  = int(v_stroke_x_min + 0.5);\n"
   "   /* Interpolated values are only close to the pixel centers, and a\n"
   "    * steep gradient shows it. */\n"
   "   SPAN_HP float px = floor(v_pos.x) + 0.5;\n"
   "   SPAN_HP float py = floor(v_pos.y) + 0.5;\n"
   "   vec4 result = vec4(0.0);\n"
   "\n"
   "   if (has_f == 1) {\n"
   "      SPAN_HP float fy = (v_fill_off.y + py) * u_inv_th;\n"
   "      result = scan_spans(u_fill_spans, v_fill_off, v_fill_col,\n"
   "                          px, fy, u_inv_tw, max_s, fill_xm, result);\n"
   "   }\n"
   "   if (has_s == 1) {\n"
   "      SPAN_HP float fy = (v_stroke_off.y + py) * u_inv_th;\n"
   "      result = scan_spans(u_stroke_spans, v_stroke_off, v_stroke_col,\n"
   "                          px, fy, u_inv_tw, max_s, stk_xm, result);\n"
   "   }\n";

// main() body for gradient shaders.
// Reads per-shape data from varyings (not uniforms).
static const char _glsl_main_gradient_body[] =
   "\n"
   "void main() {\n"
   "   int max_s   = int(v_max_spans + 0.5);\n"
   "   int has_f   = int(mod(v_has_flags + 0.5, 2.0));\n"
   "   int has_s   = int(v_has_flags + 0.5) / 2;\n"
   "   int fill_xm = int(v_fill_x_min + 0.5);\n"
   "   int stk_xm  = int(v_stroke_x_min + 0.5);\n"
   "   /* Gradient type/spread packed in .w: type in fill_grad_def.w, spread in fill_grad_radial.w */\n"
   "   int fill_gtype   = int(v_fill_grad_def.w + 0.5);\n"
   "   int fill_gspread = int(v_fill_grad_radial.w + 0.5);\n"
   "   int stk_gtype    = int(v_stroke_grad_def.w + 0.5);\n"
   "   int stk_gspread  = int(v_stroke_grad_radial.w + 0.5);\n"
   "   /* Interpolated values are only close to the pixel centers, and a\n"
   "    * steep gradient shows it. */\n"
   "   SPAN_HP float px = floor(v_pos.x) + 0.5;\n"
   "   SPAN_HP float py = floor(v_pos.y) + 0.5;\n"
   "   vec4 result = vec4(0.0);\n"
   "\n"
   "   if (has_f == 1) {\n"
   "      SPAN_HP float fy = (v_fill_off.y + py) * u_inv_th;\n"
   "      result = scan_gradient_spans(\n"
   "                  u_fill_spans, v_fill_off,\n"
   "                  v_fill_grad_abc_y.w,\n"
   "                  v_fill_grad_abc_y.x, v_fill_grad_abc_y.y, v_fill_grad_abc_y.z,\n"
   "                  fill_gspread, fill_gtype,\n"
   "                  v_fill_grad_def.x, v_fill_grad_def.y, v_fill_grad_def.z,\n"
   "                  v_fill_grad_radial.x, v_fill_grad_radial.y, v_fill_grad_radial.z,\n"
   "                  px, py, fy, u_inv_tw, max_s, fill_xm, result);\n"
   "   }\n"
   "   if (has_s == 1) {\n"
   "      SPAN_HP float fy = (v_stroke_off.y + py) * u_inv_th;\n"
   "      result = scan_gradient_spans(\n"
   "                  u_stroke_spans, v_stroke_off,\n"
   "                  v_stroke_grad_abc_y.w,\n"
   "                  v_stroke_grad_abc_y.x, v_stroke_grad_abc_y.y, v_stroke_grad_abc_y.z,\n"
   "                  stk_gspread, stk_gtype,\n"
   "                  v_stroke_grad_def.x, v_stroke_grad_def.y, v_stroke_grad_def.z,\n"
   "                  v_stroke_grad_radial.x, v_stroke_grad_radial.y, v_stroke_grad_radial.z,\n"
   "                  px, py, fy, u_inv_tw, max_s, stk_xm, result);\n"
   "   }\n";

// Common main() ending: multiply by color and close.
// Uses v_mul_col (varying) instead of u_mul_col (uniform).
static const char _glsl_main_end[] =
   "   gl_FragColor = result * v_mul_col;\n"
   "}\n";

// Mask epilogue: sample the composite mask texture and apply it.
// v_mask_comp_inv.x: decoded mask_op (0=multiply, 1=add, 2=difference)
//   - decoded in the VS from raw comp_method to save per-fragment work.
// v_mask_comp_inv.y: mask_inv (0=normal, 1=invert, multiply path only).
static const char _glsl_mask_epilogue[] =
   "\n"
   "   vec2 mask_uv = vec2((px + v_mask_off_size.x) / v_mask_off_size.z,\n"
   "                       (py + v_mask_off_size.y) / v_mask_off_size.w);\n"
   "   float mask_a = texture2D(u_mask_tex, mask_uv).a;\n"
   "   float mop = v_mask_comp_inv.x;\n"
   "   float mvi = v_mask_comp_inv.y;\n"
   "   if (mop < 0.5)\n"
   "      result *= mix(mask_a, 1.0 - mask_a, mvi);\n"
   "   else if (mop < 1.5)\n"
   "      result = vec4(result.rgb, min(result.a + mask_a, 1.0));\n"
   "   else\n"
   "      result *= abs(result.a - mask_a);\n";

// ------------------------------------------------------------------
// Per-binding-set uniform block selectors
// ------------------------------------------------------------------

static const char *
_uniforms_bind_for(Span_Bind_Set bind)
{
   switch (bind)
     {
      case SPAN_BIND_FILL_AND_STROKE: return _glsl_uniforms_bind_fs;
      case SPAN_BIND_FILL_ONLY:       return _glsl_uniforms_bind_f;
      case SPAN_BIND_STROKE_ONLY:     return _glsl_uniforms_bind_s;
      default:                        return _glsl_uniforms_bind_fs;
     }
}

// Build fragment-shader source parts for the (kind, bind, mask) combination.
// kind: 0=solid, 1=gradient; bind: Span_Bind_Set; mask: 0 or 1.
//
// Returns a heap-allocated array of static string pointers; caller
// must free() the array (not the strings).
static const char **
_span_shader_parts_build(int kind, Span_Bind_Set bind, int mask, int *out_count)
{
   const char *parts[20];
   const char **out;
   int n = 0;

   parts[n++] = _span_fragment_highp_supported() ? _glsl_hp_highp : _glsl_hp_mediump;
   parts[n++] = _glsl_precision;
   // Shared uniforms: pool reciprocals + atlas sampler.
   parts[n++] = _glsl_uniforms_shared;
   // Binding-set: span samplers + u_has_fill/u_has_stroke defines.
   parts[n++] = _uniforms_bind_for(bind);
   // Mask sampler uniform (only in mask variants).
   if (mask) parts[n++] = _glsl_uniforms_mask;
   // Varyings: varying declarations read by this FS.
   parts[n++] = _glsl_varyings_common;
   if (kind == 0) parts[n++] = _glsl_varyings_solid;
   else           parts[n++] = _glsl_varyings_gradient;
   if (mask)      parts[n++] = _glsl_varyings_mask;

   if (kind == 1) parts[n++] = _glsl_grad_spread;
   parts[n++] = (kind == 0) ? _glsl_scan_spans : _glsl_scan_gradient_spans;
   parts[n++] = (kind == 0) ? _glsl_main_solid_body : _glsl_main_gradient_body;
   if (mask) parts[n++] = _glsl_mask_epilogue;
   parts[n++] = _glsl_main_end;

   out = malloc(sizeof(*out) * (size_t)n);
   if (!out)
     {
        *out_count = 0;
        return NULL;
     }
   memcpy(out, parts, sizeof(*out) * (size_t)n);
   *out_count = n;
   return out;
}

// Build vertex-shader source parts for the (kind, mask) combination.
// Returns a heap-allocated array of static string pointers; caller
// must free() the array (not the strings).
static const char **
_span_vs_parts_build(int kind, int mask, int *out_count)
{
   const char *parts[13];
   const char **out;
   int n = 0;

   parts[n++] = _span_fragment_highp_supported() ? _glsl_hp_highp : _glsl_hp_mediump;
   parts[n++] = _glsl_precision;
   // Attribute declarations.
   parts[n++] = _glsl_attributes_common;
   if (kind == 0) parts[n++] = _glsl_attributes_solid;
   else           parts[n++] = _glsl_attributes_gradient;
   if (mask)      parts[n++] = _glsl_attributes_mask;
   // Varying declarations (same set as FS).
   parts[n++] = _glsl_varyings_common;
   if (kind == 0) parts[n++] = _glsl_varyings_solid;
   else           parts[n++] = _glsl_varyings_gradient;
   if (mask)      parts[n++] = _glsl_varyings_mask;
   // VS main body.
   if (kind == 0)
     parts[n++] = mask ? _glsl_vs_main_solid_mask    : _glsl_vs_main_solid;
   else
     parts[n++] = mask ? _glsl_vs_main_gradient_mask : _glsl_vs_main_gradient;

   out = malloc(sizeof(*out) * (size_t)n);
   if (!out)
     {
        *out_count = 0;
        return NULL;
     }
   memcpy(out, parts, sizeof(*out) * (size_t)n);
   *out_count = n;
   return out;
}

// ------------------------------------------------------------------
// Fixed vertex attribute locations
// ------------------------------------------------------------------

// Bound with glBindAttribLocation before every link so that all twelve
// programs agree.  Solid and gradient variants reuse 5 and 6 because no
// variant declares both sets.  The widest variant (gradient + mask) uses
// 13, and GLES2 only guarantees 8 (as it does varying vectors, of which the
// programs need 11): where a device has less, the span path is not used.
#define SPAN_ATTR_POSITION          0
#define SPAN_ATTR_POS_FILL_OFF      1
#define SPAN_ATTR_STROKE_OFF_FLAGS  2
#define SPAN_ATTR_X_MIN             3
#define SPAN_ATTR_MUL_COL           4
#define SPAN_ATTR_FILL_COL          5   // solid variants
#define SPAN_ATTR_STROKE_COL        6   // solid variants
#define SPAN_ATTR_F_GRAD_ABC_Y      5   // gradient variants
#define SPAN_ATTR_F_GRAD_DEF        6
#define SPAN_ATTR_F_GRAD_RADIAL     7
#define SPAN_ATTR_S_GRAD_ABC_Y      8
#define SPAN_ATTR_S_GRAD_DEF        9
#define SPAN_ATTR_S_GRAD_RADIAL    10
#define SPAN_ATTR_MASK_OFF_SIZE    11
#define SPAN_ATTR_MASK_COMP_INV    12

// ------------------------------------------------------------------
// Internal shader state
// ------------------------------------------------------------------

typedef struct
{
   unsigned int program;
   // Uniform locations - samplers and pool reciprocals only.
   // Per-shape data travels in vertex attributes, whose locations are the
   // fixed SPAN_ATTR_* constants bound before linking.
   int          loc_fill_spans;
   int          loc_stroke_spans;
   int          loc_inv_tw;
   int          loc_inv_th;
   // Gradient atlas sampler - valid only in gradient variants (-1 otherwise).
   int          loc_grad_ramp_atlas;
   // Mask sampler - valid only in mask variants (-1 otherwise).
   int          loc_mask_tex;
   // Sampler uniforms are program state; assign the texture units once.
   Eina_Bool    samplers_bound : 1;
} Span_Shader;

// [kind][bind][mask] - kind 0=solid 1=gradient, bind in Span_Bind_Set, mask 0/1.
// 12 variants total: eliminates unused sampler declarations per binding set.
static Span_Shader _span_shaders[2][SPAN_BIND_COUNT][2];

static Span_Shader *
_span_shader_pick(int kind, Span_Bind_Set bind, int mask)
{
   return &_span_shaders[kind][(int)bind][mask ? 1 : 0];
}

// Shader init memo.  A failed compile must never be retried: without this
// the whole 12-program build is re-attempted on every eng_ector_end, which
// on a device that cannot compile them costs a full compile plus an
// unbounded ERR log flood every frame.
typedef enum {
   SPAN_SHADER_UNTRIED = 0,
   SPAN_SHADER_OK      = 1,
   SPAN_SHADER_FAILED  = 2
} Span_Shader_State;

static Span_Shader_State _span_shader_state = SPAN_SHADER_UNTRIED;

// 1x1 white texture - kept for potential fallback use; not bound during
// normal rendering (non-mask shaders have no mask sampler at all).
static GLuint _white_mask_tex = 0;

// ------------------------------------------------------------------
// Per-draw state: shared VBO, binding cache
// ------------------------------------------------------------------

// One streaming VBO for every span pipe instead of one per pipe entry.
static GLuint _span_vbo = 0;

// The attribute layout is set for every draw, not kept in vertex array
// objects: those belong to one GL context, and the canvases and windows of a
// process each have their own.

// Describe one attribute: location, component count, byte offset.
typedef struct
{
   int loc;
   int cnt;
   int off;
} Span_Attr_Desc;

// Fill @p out with the attribute layout of @p variant; returns the count.
static int
_span_attr_layout(Span_Variant variant, Span_Attr_Desc *out)
{
   int n = 0;
#define A(l, c, o) do { out[n].loc = (l); out[n].cnt = (c); out[n].off = (int)(o); n++; } while (0)
#define COMMON(base) \
   A(SPAN_ATTR_POSITION,         2, (base) + offsetof(Span_Vertex_Common, pos)); \
   A(SPAN_ATTR_POS_FILL_OFF,     4, (base) + offsetof(Span_Vertex_Common, pos_fill_off)); \
   A(SPAN_ATTR_STROKE_OFF_FLAGS, 4, (base) + offsetof(Span_Vertex_Common, stroke_off_flags)); \
   A(SPAN_ATTR_X_MIN,            2, (base) + offsetof(Span_Vertex_Common, x_min)); \
   A(SPAN_ATTR_MUL_COL,          4, (base) + offsetof(Span_Vertex_Common, mul_col))

   switch (variant)
     {
      case SPAN_VARIANT_SOLID:
        COMMON(offsetof(Span_Vertex_Solid, c));
        A(SPAN_ATTR_FILL_COL,   4, offsetof(Span_Vertex_Solid, fill_col));
        A(SPAN_ATTR_STROKE_COL, 4, offsetof(Span_Vertex_Solid, stroke_col));
        break;
      case SPAN_VARIANT_SOLID_MASK:
        COMMON(offsetof(Span_Vertex_Solid_Mask, s) + offsetof(Span_Vertex_Solid, c));
        A(SPAN_ATTR_FILL_COL,   4,
          offsetof(Span_Vertex_Solid_Mask, s) + offsetof(Span_Vertex_Solid, fill_col));
        A(SPAN_ATTR_STROKE_COL, 4,
          offsetof(Span_Vertex_Solid_Mask, s) + offsetof(Span_Vertex_Solid, stroke_col));
        A(SPAN_ATTR_MASK_OFF_SIZE, 4, offsetof(Span_Vertex_Solid_Mask, mask_off_size));
        A(SPAN_ATTR_MASK_COMP_INV, 2, offsetof(Span_Vertex_Solid_Mask, mask_comp_inv));
        break;
      case SPAN_VARIANT_GRADIENT:
        COMMON(offsetof(Span_Vertex_Gradient, c));
        A(SPAN_ATTR_F_GRAD_ABC_Y,  4, offsetof(Span_Vertex_Gradient, fill_grad_abc_y));
        A(SPAN_ATTR_F_GRAD_DEF,    4, offsetof(Span_Vertex_Gradient, fill_grad_def));
        A(SPAN_ATTR_F_GRAD_RADIAL, 4, offsetof(Span_Vertex_Gradient, fill_grad_radial));
        A(SPAN_ATTR_S_GRAD_ABC_Y,  4, offsetof(Span_Vertex_Gradient, stroke_grad_abc_y));
        A(SPAN_ATTR_S_GRAD_DEF,    4, offsetof(Span_Vertex_Gradient, stroke_grad_def));
        A(SPAN_ATTR_S_GRAD_RADIAL, 4, offsetof(Span_Vertex_Gradient, stroke_grad_radial));
        break;
      case SPAN_VARIANT_GRADIENT_MASK:
        COMMON(offsetof(Span_Vertex_Gradient_Mask, g) + offsetof(Span_Vertex_Gradient, c));
#define G(f) (offsetof(Span_Vertex_Gradient_Mask, g) + offsetof(Span_Vertex_Gradient, f))
        A(SPAN_ATTR_F_GRAD_ABC_Y,  4, G(fill_grad_abc_y));
        A(SPAN_ATTR_F_GRAD_DEF,    4, G(fill_grad_def));
        A(SPAN_ATTR_F_GRAD_RADIAL, 4, G(fill_grad_radial));
        A(SPAN_ATTR_S_GRAD_ABC_Y,  4, G(stroke_grad_abc_y));
        A(SPAN_ATTR_S_GRAD_DEF,    4, G(stroke_grad_def));
        A(SPAN_ATTR_S_GRAD_RADIAL, 4, G(stroke_grad_radial));
#undef G
        A(SPAN_ATTR_MASK_OFF_SIZE, 4, offsetof(Span_Vertex_Gradient_Mask, mask_off_size));
        A(SPAN_ATTR_MASK_COMP_INV, 2, offsetof(Span_Vertex_Gradient_Mask, mask_comp_inv));
        break;
      default: break;
     }
#undef COMMON
#undef A
   return n;
}

// Apply @p n attribute descriptors against the currently bound VBO.
static void
_span_attr_apply(const Span_Attr_Desc *d, int n, GLsizei stride)
{
   int i;
   for (i = 0; i < n; i++)
     {
        glEnableVertexAttribArray((GLuint)d[i].loc);
        glVertexAttribPointer((GLuint)d[i].loc, d[i].cnt, GL_FLOAT, GL_FALSE,
                              stride, (const void *)(uintptr_t)d[i].off);
     }
}

// ------------------------------------------------------------------
// Shader compilation helpers
// ------------------------------------------------------------------

// Compile a single shader stage from an array of source fragments.
//
// @param type    GL_VERTEX_SHADER or GL_FRAGMENT_SHADER.
// @param parts   Array of null-terminated GLSL source strings.
// @param count   Number of strings in @p parts.
// @return        GL shader object name, or 0 on failure.
static unsigned int
_compile_shader_parts(unsigned int type, const char **parts, int count)
{
   unsigned int shd;
   int          ok = 0;

   shd = glCreateShader(type);
   if (!shd) return 0;

   glShaderSource(shd, count, parts, NULL);
   glCompileShader(shd);
   glGetShaderiv(shd, GL_COMPILE_STATUS, &ok);
   if (!ok)
     {
        char log[512];
        glGetShaderInfoLog(shd, sizeof(log), NULL, log);
        ERR("Span shader compile error: %s", log);
        glDeleteShader(shd);
        return 0;
     }
   return shd;
}

// Compile and link a span shader program from FS + VS source fragment arrays.
//
// Idempotent: returns EINA_TRUE immediately if the program is already
// compiled (ss->program != 0).
//
// @param ss          Shader state to populate.
// @param vert_parts  Array of vertex shader GLSL source strings.
// @param vert_count  Number of strings in @p vert_parts.
// @param frag_parts  Array of fragment shader GLSL source strings.
// @param frag_count  Number of strings in @p frag_parts.
// @return            EINA_TRUE on success, EINA_FALSE on compile/link error.
static Eina_Bool
_link_program(Span_Shader *ss,
              const char **vert_parts, int vert_count,
              const char **frag_parts, int frag_count)
{
   unsigned int vs, fs;
   int          ok = 0;

   if (ss->program) return EINA_TRUE; // already compiled

   vs = _compile_shader_parts(GL_VERTEX_SHADER,   vert_parts, vert_count);
   fs = _compile_shader_parts(GL_FRAGMENT_SHADER, frag_parts, frag_count);
   if ((!vs) || (!fs))
     {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return EINA_FALSE;
     }

   ss->program = glCreateProgram();
   glAttachShader(ss->program, vs);
   glAttachShader(ss->program, fs);

   // Bind attribute locations explicitly, before linking, so that every
   // variant places a given semantic at the index _span_attr_layout() gives
   // it.
   glBindAttribLocation(ss->program, SPAN_ATTR_POSITION,         "a_position");
   glBindAttribLocation(ss->program, SPAN_ATTR_POS_FILL_OFF,     "a_pos_fill_off");
   glBindAttribLocation(ss->program, SPAN_ATTR_STROKE_OFF_FLAGS, "a_stroke_off_flags");
   glBindAttribLocation(ss->program, SPAN_ATTR_X_MIN,            "a_x_min");
   glBindAttribLocation(ss->program, SPAN_ATTR_MUL_COL,          "a_mul_col");
   glBindAttribLocation(ss->program, SPAN_ATTR_FILL_COL,         "a_fill_col");
   glBindAttribLocation(ss->program, SPAN_ATTR_STROKE_COL,       "a_stroke_col");
   glBindAttribLocation(ss->program, SPAN_ATTR_F_GRAD_ABC_Y,     "a_fill_grad_abc_y");
   glBindAttribLocation(ss->program, SPAN_ATTR_F_GRAD_DEF,       "a_fill_grad_def");
   glBindAttribLocation(ss->program, SPAN_ATTR_F_GRAD_RADIAL,    "a_fill_grad_radial");
   glBindAttribLocation(ss->program, SPAN_ATTR_S_GRAD_ABC_Y,     "a_stroke_grad_abc_y");
   glBindAttribLocation(ss->program, SPAN_ATTR_S_GRAD_DEF,       "a_stroke_grad_def");
   glBindAttribLocation(ss->program, SPAN_ATTR_S_GRAD_RADIAL,    "a_stroke_grad_radial");
   glBindAttribLocation(ss->program, SPAN_ATTR_MASK_OFF_SIZE,    "a_mask_off_size");
   glBindAttribLocation(ss->program, SPAN_ATTR_MASK_COMP_INV,    "a_mask_comp_inv");

   glLinkProgram(ss->program);
   glGetProgramiv(ss->program, GL_LINK_STATUS, &ok);

   // Shaders are detached/deleted after linking regardless of outcome.
   glDetachShader(ss->program, vs);
   glDetachShader(ss->program, fs);
   glDeleteShader(vs);
   glDeleteShader(fs);

   if (!ok)
     {
        char log[512];
        glGetProgramInfoLog(ss->program, sizeof(log), NULL, log);
        ERR("Span shader link error: %s", log);
        glDeleteProgram(ss->program);
        ss->program = 0;
        return EINA_FALSE;
     }

   // Uniform locations - only samplers and pool reciprocals remain.
   ss->loc_fill_spans     = glGetUniformLocation(ss->program, "u_fill_spans");
   ss->loc_stroke_spans   = glGetUniformLocation(ss->program, "u_stroke_spans");
   ss->loc_inv_tw         = glGetUniformLocation(ss->program, "u_inv_tw");
   ss->loc_inv_th         = glGetUniformLocation(ss->program, "u_inv_th");
   // Gradient atlas - location -1 in solid shaders (safe no-op).
   ss->loc_grad_ramp_atlas = glGetUniformLocation(ss->program, "u_grad_ramp_atlas");
   // Mask sampler - location -1 in non-mask shaders (safe no-op).
   ss->loc_mask_tex       = glGetUniformLocation(ss->program, "u_mask_tex");

   // Attribute locations are the constants bound above, not queried: an
   // attribute the linker optimised out would report -1, but enabling an
   // unused array is harmless.

   return EINA_TRUE;
}

// ------------------------------------------------------------------
// Debug: pool texture readback at pipeline checkpoints
// ------------------------------------------------------------------

// Define SPAN_DEBUG_PROBES at compile time to enable readback diagnostics.
#ifdef SPAN_DEBUG_PROBES
void
evas_gl_span_debug_readback(const char *label, GLuint tex_id, int px_x, int px_y)
{
   static int fire_count = 0;
   GLuint     tmp_fbo = 0;
   GLint      prev_fbo = 0;
   uint8_t    px[4] = {0};
   GLenum     status;
   int        err;

   if (fire_count >= 30) return;
   fire_count++;

   // Drain any error left by earlier unrelated GL work, so the check after
   // the readback below only reports what this probe itself caused.
   err = glGetError();

   glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prev_fbo);
   glGenFramebuffers(1, &tmp_fbo);
   glBindFramebuffer(GL_FRAMEBUFFER, tmp_fbo);
   glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                          GL_TEXTURE_2D, tex_id, 0);
   status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
   if (status == GL_FRAMEBUFFER_COMPLETE)
     {
        glReadPixels(px_x, px_y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);

        err = glGetError();
        if (err != GL_NO_ERROR)
          evas_gl_err(err, __FILE__, __func__, __LINE__, "glReadPixels");

        fprintf(stderr, "SPAN_PROBE [%s]: tex=%u at (%d,%d) -> (%d,%d,%d,%d)\n",
                label, tex_id, px_x, px_y,
                px[0], px[1], px[2], px[3]);
     }
   else
     {
        fprintf(stderr, "SPAN_PROBE [%s]: tex=%u framebuffer incomplete (%#x)\n",
                label, tex_id, status);
     }
   glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)prev_fbo);
   glDeleteFramebuffers(1, &tmp_fbo);
}
#endif // SPAN_DEBUG_PROBES

// ------------------------------------------------------------------
// Public API: shader init / shutdown
// ------------------------------------------------------------------

Eina_Bool
evas_gl_span_shader_init(void)
{
   static const char *kind_name[2] = { "solid", "gradient" };
   static const char *bind_name[SPAN_BIND_COUNT] = {
      "fill+stroke", "fill-only", "stroke-only"
   };
   int kind, b, mask;

   if (_span_shader_state == SPAN_SHADER_OK)     return EINA_TRUE;
   if (_span_shader_state == SPAN_SHADER_FAILED) return EINA_FALSE;

   if (_span_tier_get() == SPAN_TIER_OFF)
     {
        _span_shader_state = SPAN_SHADER_FAILED;
        return EINA_FALSE;
     }

   for (kind = 0; kind < 2; kind++)
     {
        for (b = 0; b < (int)SPAN_BIND_COUNT; b++)
          {
             for (mask = 0; mask < 2; mask++)
               {
                  Span_Shader *ss = &_span_shaders[kind][b][mask];
                  const char **fs_parts, **vs_parts;
                  int fn, vn;

                  fs_parts = _span_shader_parts_build(kind, (Span_Bind_Set)b, mask, &fn);
                  vs_parts = _span_vs_parts_build(kind, mask, &vn);
                  if ((!fs_parts) || (!vs_parts))
                    {
                       free(fs_parts);
                       free(vs_parts);
                       ERR("span shader parts alloc failed (%s %s %s)",
                           kind_name[kind], bind_name[b], mask ? "mask" : "no-mask");
                       _span_shader_state = SPAN_SHADER_FAILED;
                       return EINA_FALSE;
                    }
                  if (!_link_program(ss, vs_parts, vn, fs_parts, fn))
                    {
                       free(fs_parts);
                       free(vs_parts);
                       ERR("span shader link failed (%s %s %s)",
                           kind_name[kind], bind_name[b], mask ? "mask" : "no-mask");
                       _span_shader_state = SPAN_SHADER_FAILED;
                       return EINA_FALSE;
                    }
                  free(fs_parts);
                  free(vs_parts);
               }
          }
     }

   // Create 1x1 white texture - kept as a potential no-mask fallback.
   if (!_white_mask_tex)
     {
        uint8_t white[4] = { 255, 255, 255, 255 };
        glGenTextures(1, &_white_mask_tex);
        glBindTexture(GL_TEXTURE_2D, _white_mask_tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 1, 1, 0,
                     GL_RGBA, GL_UNSIGNED_BYTE, white);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D, 0);
     }

   _span_shader_state = SPAN_SHADER_OK;
   return EINA_TRUE;
}

Eina_Bool
evas_gl_span_path_usable(void)
{
   if (_span_tier_get() == SPAN_TIER_OFF) return EINA_FALSE;
   return evas_gl_span_shader_init();
}

void
evas_gl_span_shader_shutdown(void)
{
   int kind, b, mask;

   _span_shader_state = SPAN_SHADER_UNTRIED;
   _span_tier_resolved = -1;
   _span_fs_highp = -1;

   for (kind = 0; kind < 2; kind++)
     {
        for (b = 0; b < (int)SPAN_BIND_COUNT; b++)
          {
             for (mask = 0; mask < 2; mask++)
               {
                  Span_Shader *ss = &_span_shaders[kind][b][mask];
                  if (ss->program)
                    {
                       glDeleteProgram(ss->program);
                       ss->program = 0;
                    }
                  ss->samplers_bound = EINA_FALSE;
               }
          }
     }

   if (_white_mask_tex)
     {
        glDeleteTextures(1, &_white_mask_tex);
        _white_mask_tex = 0;
     }

   if (_span_vbo)
     {
        glDeleteBuffers(1, &_span_vbo);
        _span_vbo = 0;
     }
   if (_span_pbo)
     {
        glDeleteBuffers(1, &_span_pbo);
        _span_pbo = 0;
        _span_pbo_size = 0;
     }
   _span_pbo_ok = -1;

   free(_span_pack_buf);
   _span_pack_buf = NULL;
   _span_pack_sz  = 0;
}

// ------------------------------------------------------------------
// Public API: texture upload / delete
// ------------------------------------------------------------------

Span_Page *
evas_gl_span_page_new(void)
{
   return calloc(1, sizeof(Span_Page));
}

void
evas_gl_span_page_free(Span_Page *page)
{
   if (!page) return;
   if (page->evas_tex)
     evas_gl_common_texture_free((Evas_GL_Texture *)page->evas_tex, EINA_TRUE);
   free(page);
}

unsigned int
evas_gl_span_page_tex_id(const Span_Page *page)
{
   const Evas_GL_Texture *t = page ? (const Evas_GL_Texture *)page->evas_tex : NULL;
   return (t && t->pt) ? t->pt->texture : 0;
}

void
evas_gl_span_page_pool_size(const Span_Page *page, int *w, int *h)
{
   const Evas_GL_Texture *t = page ? (const Evas_GL_Texture *)page->evas_tex : NULL;

   if (w) *w = (t && t->pt) ? t->pt->w : 1;
   if (h) *h = (t && t->pt) ? t->pt->h : 1;
}

// Ensure the page texture can hold w x h texels, growing it if not.  The
// texture is created through the Evas pool so that it lives in the same
// atlas machinery as every other engine texture.
static Eina_Bool
_span_page_ensure(Span_Page *page, Evas_Engine_GL_Context *gc, int w, int h)
{
   Evas_GL_Texture *t = (Evas_GL_Texture *)page->evas_tex;
   RGBA_Image  *im;
   Image_Entry *ie;

   if (t && (page->w >= w) && (page->h >= h)) return EINA_TRUE;

   // Grow to at least what is asked, never shrink.
   if (w < page->w) w = page->w;
   if (h < page->h) h = page->h;

   if (t)
     {
        evas_gl_common_texture_free(t, EINA_TRUE);
        page->evas_tex  = NULL;
     }

   ie = evas_cache_image_copied_data(evas_common_image_cache_get(), w, h,
                                     NULL, EINA_TRUE, EVAS_COLORSPACE_ARGB8888);
   if (!ie) return EINA_FALSE;
   ie->flags.preload_done = 0;
   im = (RGBA_Image *)ie;
   if (im->image.data) memset(im->image.data, 0, (size_t)w * h * 4);

   t = evas_gl_common_texture_new(gc, im, EINA_FALSE);
   evas_cache_image_drop(ie);
   if (!t) return EINA_FALSE;

   page->evas_tex = t;
   page->w = w;
   page->h = h;
   return EINA_TRUE;
}

// The rows of tex, tightly packed and ended, in the scratch buffer.
static const uint8_t *
_span_rows_pack(const Span_Collector *sc, const Span_Texture *tex, int w)
{
   size_t row_bytes = (size_t)w * 4;
   uint8_t *packed = _span_pack_buf_get(row_bytes * sc->h);
   int y;

   if (!packed) return NULL;
   for (y = 0; y < sc->h; y++)
     {
        uint8_t *row = packed + (y * row_bytes);
        int count = tex->span_counts[y];

        memcpy(row, tex->buffer + ((size_t)y * sc->stride), count * 4);
        memset(row + (count * 4), 0, row_bytes - (count * 4));
     }
   return packed;
}

static void
_span_rows_upload(const Evas_GL_Texture *pt, const Span_Slot *slot,
                  const uint8_t *packed)
{
   size_t need = (size_t)slot->w * slot->rows * 4;

   glBindTexture(GL_TEXTURE_2D, pt->pt->texture);
   glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
   // The rows are packed tight.  Evas' own upload paths leave
   // GL_UNPACK_ROW_LENGTH set to the stride they used, so it has to be
   // cleared or the driver reads these rows with the wrong pitch.
   glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);

   if (_span_pbo_usable())
     {
        _span_pbo_bind(need);
        glBufferSubData(GL_PIXEL_UNPACK_BUFFER, 0, (GLsizeiptr)need, packed);
        glTexSubImage2D(GL_TEXTURE_2D, 0, pt->x + slot->x, pt->y + slot->y,
                        slot->w, slot->rows, pt->pt->format,
                        GL_UNSIGNED_BYTE, (const void *)0);
        glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
     }
   else
     glTexSubImage2D(GL_TEXTURE_2D, 0, pt->x + slot->x, pt->y + slot->y,
                     slot->w, slot->rows, pt->pt->format,
                     GL_UNSIGNED_BYTE, packed);
}

static Eina_Bool
_span_page_rows_get(Span_Page *page, const Span_Collector *sc, Span_Texture *tex)
{
   int w = MAX(1, MIN(sc->actual_max_spans + 1, sc->max_spans));
   const uint8_t *packed = _span_rows_pack(sc, tex, w);
   const Evas_GL_Texture *pt = page->evas_tex;
   const Span_Slot *slot;
   uint64_t key;

   if (!packed) return EINA_FALSE;
   key = ((uint64_t)tex->rolling_hash << 32) |
      (uint32_t)eina_crc((const char *)packed, w * 4 * sc->h, 0xffffffff, EINA_TRUE);
   slot = evas_gl_span_slots_find(&page->slots, key, w, sc->h);
   if (!slot)
     {
        slot = evas_gl_span_slots_add(&page->slots, key, w, sc->h);
        if (!slot) return EINA_FALSE;
        _span_rows_upload(pt, slot, packed);
     }
   tex->page_x = pt->x + slot->x;
   tex->page_y = pt->y + slot->y;
   return EINA_TRUE;
}

Eina_Bool
evas_gl_span_page_upload(void *gc_ptr, Span_Page *page,
                         Span_Collector *fill, Span_Collector *stroke)
{
   Evas_Engine_GL_Context *gc = (Evas_Engine_GL_Context *)gc_ptr;
   Span_Collector *sides[] = { fill, stroke };
   Eina_Bool done = EINA_TRUE;
   unsigned int i;
   int t;

   if ((!gc) || (!page) || (!page->evas_tex)) return EINA_FALSE;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(sides); i++)
     {
        if (!sides[i]) continue;
        for (t = 0; done && (t < sides[i]->texture_count); t++)
          done = _span_page_rows_get(page, sides[i], &sides[i]->textures[t]);
     }
   // An upload bound the page: put back what the context thinks is bound.
   glBindTexture(gc->state.current.tex_target, gc->state.current.cur_tex);
   return done;
}

Eina_Bool
evas_gl_span_page_restart(void *gc_ptr, Span_Page *page, int rows)
{
   Evas_Engine_GL_Context *gc = (Evas_Engine_GL_Context *)gc_ptr;

   if (rows > gc->shared->info.max_texture_size)
     {
        ERR("A vector object of %i rows is over the texture size", rows);
        return EINA_FALSE;
     }
   evas_gl_common_context_flush(gc);
   if (!_span_page_ensure(page, gc, SPAN_PAGE_W, MAX(rows, SPAN_PAGE_H_MIN)))
     return EINA_FALSE;
   evas_gl_span_slots_reset(&page->slots, page->w, page->h);
   return EINA_TRUE;
}

// ------------------------------------------------------------------
// Span drawing
// ------------------------------------------------------------------

// Which program a quad needs.  A plain colour rides in the gradient variant,
// so only a genuine gradient on either side selects it.
static Span_Variant
_span_variant_of(const Span_Pipe_Params *p)
{
   int grad = ((p->fill.tex   && (p->fill.type   >= SPAN_FILL_TYPE_GRADIENT_MIN)) ||
               (p->stroke.tex && (p->stroke.type >= SPAN_FILL_TYPE_GRADIENT_MIN)));

   if (grad) return (p->mask_tex != 0) ? SPAN_VARIANT_GRADIENT_MASK
                                       : SPAN_VARIANT_GRADIENT;
   return (p->mask_tex != 0) ? SPAN_VARIANT_SOLID_MASK : SPAN_VARIANT_SOLID;
}

/* How a quad combines with what is under it.  The method of a masked quad is
 * applied by its shader instead. */
static inline Efl_Gfx_Vg_Composite_Method
_span_combine_of(const Span_Pipe_Params *q)
{
   return q->mask_tex ? EFL_GFX_VG_COMPOSITE_METHOD_NONE : q->comp_method;
}

// Issue one batch of span quads.  Shared by the pipe path and by the direct
// VG pass, which cannot use a pipe entry because it renders into its own
// framebuffer.
static void
_span_draw_batch(Evas_Engine_GL_Context *gc, Span_Variant variant,
                 const void *vdata, size_t vbytes, int nverts,
                 GLuint fill_tex, GLuint stroke_tex, GLuint atlas_tex,
                 GLuint mask_tex, Efl_Gfx_Vg_Composite_Method combine,
                 float inv_tw, float inv_th)
{
   GLsizei        stride = (GLsizei)span_vertex_size(variant);
   Span_Attr_Desc desc[16];
   int            nattrs;

   // Determine kind (0=solid, 1=gradient) and bind set from variant + textures.
   int kind     = ((variant == SPAN_VARIANT_GRADIENT) ||
                   (variant == SPAN_VARIANT_GRADIENT_MASK)) ? 1 : 0;
   int has_mask = ((variant == SPAN_VARIANT_SOLID_MASK) ||
                   (variant == SPAN_VARIANT_GRADIENT_MASK)) ? 1 : 0;
   Span_Bind_Set bind;
   if (fill_tex && stroke_tex) bind = SPAN_BIND_FILL_AND_STROKE;
   else if (fill_tex)          bind = SPAN_BIND_FILL_ONLY;
   else                        bind = SPAN_BIND_STROKE_ONLY;

   Span_Shader *ss = _span_shader_pick(kind, bind, has_mask);

   if ((!vdata) || (nverts == 0)) return;

   // Ensure all 12 shader programs are compiled.  Checking the specific
   // variant matters: evas_gl_span_shader_init() aborts at the first failing
   // variant, so [0][0][0] linking says nothing about the one we are about
   // to bind, and glUseProgram(0) yields GL_INVALID_OPERATION.
   if (!evas_gl_span_shader_init()) return;
   if (!ss->program) return;

   glUseProgram(ss->program);

   // Sampler uniforms are program state and never change: unit 0 is always
   // the fill span texture, 1 the stroke, 2 the gradient ramp atlas, 3 the
   // composite mask.  Assign them once per program rather than on every
   // draw.
   if (!ss->samplers_bound)
     {
        if (ss->loc_fill_spans      >= 0) glUniform1i(ss->loc_fill_spans, 0);
        if (ss->loc_stroke_spans    >= 0) glUniform1i(ss->loc_stroke_spans, 1);
        if (ss->loc_grad_ramp_atlas >= 0) glUniform1i(ss->loc_grad_ramp_atlas, 2);
        if (ss->loc_mask_tex        >= 0) glUniform1i(ss->loc_mask_tex, 3);
        ss->samplers_bound = EINA_TRUE;
     }

   glActiveTexture(GL_TEXTURE0);
   glBindTexture(GL_TEXTURE_2D, fill_tex ? fill_tex : stroke_tex);
   glActiveTexture(GL_TEXTURE1);
   glBindTexture(GL_TEXTURE_2D, stroke_tex ? stroke_tex : fill_tex);
   if ((ss->loc_grad_ramp_atlas >= 0) && atlas_tex)
     {
        glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, atlas_tex);
     }
   if ((ss->loc_mask_tex >= 0) && mask_tex)
     {
        glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, mask_tex);
     }

   if (ss->loc_inv_tw >= 0) glUniform1f(ss->loc_inv_tw, inv_tw);
   if (ss->loc_inv_th >= 0) glUniform1f(ss->loc_inv_th, inv_th);

   // One streaming VBO shared by every span pipe.  Re-specifying it with
   // glBufferData orphans the previous storage, so the driver never has to
   // stall on data the GPU may still be reading.
   if (!_span_vbo) glGenBuffers(1, &_span_vbo);
   glBindBuffer(GL_ARRAY_BUFFER, _span_vbo);

   glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vbytes, vdata, GL_STREAM_DRAW);

   // Locations left enabled afterwards are benign - image/font shaders
   // bind their own slots explicitly and never fetch from ours.
   nattrs = _span_attr_layout(variant, desc);
   _span_attr_apply(desc, nattrs, stride);

   glEnable(GL_BLEND);
   // Only the alpha of a mask is used.
   switch (combine)
     {
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT:
        glBlendFunc(GL_ZERO, GL_ONE_MINUS_SRC_ALPHA);
        break;
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT:
        glBlendFunc(GL_ZERO, GL_SRC_ALPHA);
        break;
      case EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE:
        glBlendFunc(GL_ONE_MINUS_DST_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        break;
      default:
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        break;
     }
   glDisable(GL_SCISSOR_TEST);

   glDrawArrays(GL_TRIANGLES, 0, nverts);
   // The other pipes expect this one to be left.
   if (combine) glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

   // Leave no array buffer bound so that the client-side array draws of the
   // image/font pipes are unaffected, and hand back texture unit 0 which
   // those paths bind without selecting.
   glBindBuffer(GL_ARRAY_BUFFER, 0);
   glActiveTexture(GL_TEXTURE0);

   // Invalidate Evas GL state cache fields touched by the span shader.
   gc->state.current.prog       = NULL;
   gc->state.current.cur_tex    = 0;
   gc->state.current.cur_texu   = 0;
   gc->state.current.render_op  = -1;
   gc->state.current.blend      = -1;
   gc->state.current.clip       = 0;
   gc->state.current.cx         = 0;
   gc->state.current.cy         = 0;
   gc->state.current.cw         = 0;
   gc->state.current.ch         = 0;
}

// ------------------------------------------------------------------
// Direct VG pass
// ------------------------------------------------------------------

// Vertex scratch for the direct pass, grown on demand.
static void  *_span_pass_buf = NULL;
static size_t _span_pass_sz  = 0;

static void *
_span_pass_buf_get(size_t need)
{
   if (need > _span_pass_sz)
     {
        void *p = realloc(_span_pass_buf, need);
        if (!p) return NULL;
        _span_pass_buf = p;
        _span_pass_sz  = need;
     }
   return _span_pass_buf;
}

// Restore the framebuffer and viewport the Evas pipe expects, given whatever
// surface it is currently targeting.
static void
_span_pass_restore(Evas_Engine_GL_Context *gc)
{
   Evas_GL_Image *s = gc->pipe[0].shader.surface;

   if ((!s) || (s == gc->def_surface))
     {
        glsym_glBindFramebuffer(GL_FRAMEBUFFER, 0);
        if ((gc->rot == 0) || (gc->rot == 180))
          glViewport(0, 0, gc->w, gc->h);
        else
          glViewport(0, 0, gc->h, gc->w);
     }
   else
     {
        glsym_glBindFramebuffer(GL_FRAMEBUFFER, s->tex->pt->fb);
        glViewport(s->tex->x, s->tex->y, s->w, s->h);
     }
}

void
evas_gl_span_pass_draw(Evas_Engine_GL_Context *gc, Evas_GL_Image *target,
                       const Span_Pipe_Params *quads, const GLfloat *ndc, int n,
                       Eina_Bool clear, Eina_Bool full,
                       int clear_x, int clear_y, int clear_w, int clear_h)
{
   int run_start;

   if ((!gc) || (!target) || (!target->tex) || (!target->tex->pt)) return;
   if (!evas_gl_span_shader_init()) return;

   // Bind directly rather than through evas_gl_common_context_target_surface_set:
   // that flushes the pipe, and the pipe is holding the composite draws of
   // every vector object rendered so far this frame.  Leaving them queued is
   // the point - they can then batch into one draw instead of one each.
   glsym_glBindFramebuffer(GL_FRAMEBUFFER, target->tex->pt->fb);
   glViewport(target->tex->x, target->tex->y, target->w, target->h);

   if (clear)
     {
        glEnable(GL_SCISSOR_TEST);
        glScissor(clear_x, clear_y, clear_w, clear_h);
        if (full) glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
        else glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        glClear(GL_COLOR_BUFFER_BIT);
     }
   glDisable(GL_SCISSOR_TEST);
   gc->state.current.clip = 0;
   gc->state.current.cx = 0;
   gc->state.current.cy = 0;
   gc->state.current.cw = 0;
   gc->state.current.ch = 0;

   // Walk the quads in runs that share a program and its bindings, so a pass
   // of many shapes costs one draw per distinct binding rather than one per
   // shape.
   run_start = 0;
   while (run_start < n)
     {
        Span_Variant variant = _span_variant_of(&quads[run_start]);
        size_t vsize, need;
        void *buf;
        int end = run_start + 1, k;

        while ((end < n) &&
               (_span_variant_of(&quads[end]) == variant) &&
               (quads[end].fill.tex        == quads[run_start].fill.tex) &&
               (quads[end].stroke.tex      == quads[run_start].stroke.tex) &&
               (quads[end].grad_atlas_tex  == quads[run_start].grad_atlas_tex) &&
               (quads[end].mask_tex        == quads[run_start].mask_tex) &&
               (_span_combine_of(&quads[end]) == _span_combine_of(&quads[run_start])))
          end++;

        vsize = span_vertex_size(variant);
        need  = vsize * 6 * (size_t)(end - run_start);
        buf   = _span_pass_buf_get(need);
        if (!buf) break;

        for (k = run_start; k < end; k++)
          {
             evas_gl_common_span_fill_vertices((char *)buf +
                                               (vsize * 6 * (size_t)(k - run_start)),
                                               variant, &quads[k], ndc + (k * 8));
          }

        _span_draw_batch(gc, variant, buf, need, 6 * (end - run_start),
                         quads[run_start].fill.tex, quads[run_start].stroke.tex,
                         quads[run_start].grad_atlas_tex, quads[run_start].mask_tex,
                         _span_combine_of(&quads[run_start]),
                         1.0f / (float)quads[run_start].pool_w,
                         1.0f / (float)quads[run_start].pool_h);
        run_start = end;
     }

   _span_pass_restore(gc);
}
