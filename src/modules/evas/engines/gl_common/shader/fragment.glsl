/* General-purpose fragment shader for all operations in Evas.
 * This file can either be used directly by evas at runtime to
 * generate its shaders with the appropriate #defines, or passed
 * through cpp first (in which case the precision must be manually added).
 */

FRAGMENT_SHADER

#define M_PI   3.141592653589793238462643383279502884
#define M_PI_2 1.570796326794896619231321691639751442

#ifndef SHD_NOMUL
varying vec4 col;
#endif

#ifdef SHD_EXTERNAL
uniform SAMPLER_EXTERNAL_OES tex;
varying vec2 tex_c;
#elif defined(SHD_TEX)
uniform sampler2D tex;
varying vec2 tex_c;
#endif

#if defined(SHD_NV12) || defined(SHD_YUY2)
uniform sampler2D texuv;
varying vec2 tex_c2;
#endif

#if defined(SHD_YUV)
uniform sampler2D texu;
uniform sampler2D texv;
varying vec2 tex_c2;
varying vec2 tex_c3;
#endif

#ifdef SHD_TEXA
uniform sampler2D texa;
varying vec2 tex_a;
#endif

#if defined(SHD_SAM12) || defined(SHD_SAM21) || defined(SHD_SAM22)
varying vec4 div_s;
# if defined(SHD_SAM12) || defined(SHD_SAM21)
varying vec2 tex_s[2];
# else
varying vec2 tex_s[4];
# endif
#endif

#ifdef SHD_MASK
uniform sampler2D texm;
varying vec2 tex_m;
# if defined(SHD_MASKSAM12) || defined(SHD_MASKSAM21)
varying float maskdiv_s;
varying vec2 masktex_s[2];
# elif defined(SHD_MASKSAM22)
varying float maskdiv_s;
varying vec2 masktex_s[4];
# endif
#endif

#ifdef SHD_ALPHA
# define SWZ aaaa
#else
# ifndef SHD_BGRA
#  if defined(SHD_IMG) && defined(SHD_BIGENDIAN)
#   define SWZ gbar
#  else
#   define SWZ bgra
#endif
# else
#  if defined(SHD_IMG) && defined(SHD_BIGENDIAN)
#   define SWZ grab
#  else
#   define SWZ rgba
#  endif
# endif
#endif

#ifdef SHD_FILTER_DISPLACE
uniform sampler2D tex_filter;
varying vec2 displace_vector;
varying vec2 displace_min;
varying vec2 displace_max;
#endif

#ifdef SHD_FILTER_CURVE
uniform sampler2D tex_filter;
#endif

#ifdef SHD_FILTER_BUMP
uniform sampler2D tex_filter;
uniform vec2 bump_src_size, bump_src_off, bump_size;
uniform vec2 bump_map_size, bump_map_off, bump_map_pool, bump_tiled, bump_scale;
uniform vec3 bump_light, bump_half;
uniform vec4 bump_color, bump_black, bump_white;
uniform vec4 bump_params; // depth, diffuse scale, specular, specular when flat
uniform float bump_rgba_source;

/* height at a pixel of the surface: a tiled map repeats, else its edge does */
float bump_height(vec2 p)
{
   vec2 q = mix(clamp(clamp(p, vec2(0.5), bump_size - 0.5) * bump_scale,
                      vec2(0.5), bump_map_size - 0.5),
                mod(p, bump_map_size), bump_tiled);
   return texture2D(tex_filter, (q + bump_map_off) / bump_map_pool).a;
}
#endif

#ifdef SHD_FILTER_BLUR
uniform sampler2D tex_filter;
uniform int blur_count;
uniform float blur_texlen;
uniform float blur_div;
#endif

// ----------------------------------------------------------------------------

#ifdef SHD_DITHER

#ifdef DM_HIQ
#define DMMOD 4.0
#define DMDIV (16.0*256.0)
const mat4 dm = mat4(vec4( 0.0/DMDIV,  8.0/DMDIV,  2.0/DMDIV, 10.0/DMDIV),
                     vec4(12.0/DMDIV,  4.0/DMDIV, 14.0/DMDIV,  6.0/DMDIV),
                     vec4( 3.0/DMDIV, 11.0/DMDIV,  1.0/DMDIV,  9.0/DMDIV),
                     vec4(15.0/DMDIV,  7.0/DMDIV, 13.0/DMDIV,  5.0/DMDIV));
#else
#define DMMOD 2.0
#define DMDIV (4.0*256.0)
const mat2 dm = mat2(vec2( 0.0/DMDIV,  2.0/DMDIV),
                     vec2( 3.0/DMDIV,  1.0/DMDIV));
#endif

float dither_closest(ivec2 pos, float val)
{
   float limit = dm[pos.x][pos.y];
   if (val <= limit) return 0.0;
   return (1.0 / 256.0);
}

float dither_8bit(ivec2 modpos, float val)
{
   float val_quant = float(floor(val * 255.0)) / 255.0;
   float val_delta = val - val_quant;
   float val_roundup = dither_closest(modpos, val_delta);
   return val_quant + val_roundup;
}

vec4 dither(vec4 col, vec2 pos)
{
   ivec2 modpos = ivec2(int(mod(pos.x, DMMOD)), int(mod(pos.y, DMMOD)));
   return vec4(dither_8bit(modpos, col.r),
               dither_8bit(modpos, col.g),
               dither_8bit(modpos, col.b),
               dither_8bit(modpos, col.a));
}
#endif

#ifndef SHD_FILTER_BLUR
void main()
{
#if defined(SHD_EXTERNAL) || defined(SHD_TEX)
   vec2 coord = tex_c;
#endif

#else // SHD_FILTER_BLUR

vec4 fetch_pixel(float ox, float oy)
{
   vec2 coord = tex_c + vec2(ox, oy);

#endif // SHD_FILTER_BLUR

   vec4 c;

#ifdef SHD_FILTER_DISPLACE
   /* as documented and as software: (value - 128) * intensity / 128 */
   vec2 dxy = (texture2D(tex_filter, tex_c).rg - vec2(128.0 / 255.0)) *
              (255.0 / 128.0) * displace_vector;
   float fa = texture2D(tex_filter, tex_c).a;
   coord = clamp(tex_c + dxy, displace_min, displace_max);
#endif

#if defined(SHD_YUV) || defined(SHD_NV12) || defined(SHD_YUY2)
   float r, g, b, y, u, v, vmu;
# if defined(SHD_YUV)
   y = texture2D(tex, tex_c).r;
   u = texture2D(texu, tex_c2).r;
   v = texture2D(texv, tex_c3).r;
# elif defined(SHD_NV12) || defined(SHD_YUY2)
   y = texture2D(tex, tex_c).g;
   u = texture2D(texuv, tex_c2).g;
   v = texture2D(texuv, tex_c2).a;
# endif
// center u and v around 0 for uv and y (with 128/255 for u + v, 16/255 for y)
   u = u - 0.5;
   v = v - 0.5;

# if defined (SHD_YUV_709)
// 709 yuv colorspace for hd content
   y = (y - 0.062) * 1.164;
   vmu = (v * 0.534) + (u * 0.213);
   v = v * 1.793;
   u = u * 2.115;
# else
// 601 colorspace constants (older yuv content)
   y = (y - 0.062) * 1.164;
   vmu = (v * 0.813) + (u * 0.391);
   v = v * 1.596;
   u = u * 2.018;
# endif
// common yuv
   r = y + v;
   g = y - vmu;
   b = y + u;
   c = vec4(r, g, b, 1.0);

#elif defined(SHD_SAM12) || defined(SHD_SAM21)
   vec4 col00 = texture2D(tex, coord + tex_s[0]).SWZ;
   vec4 col01 = texture2D(tex, coord + tex_s[1]).SWZ;
   c = (col00 + col01) / div_s;

#elif defined(SHD_SAM22)
   vec4 col00 = texture2D(tex, coord + tex_s[0]).SWZ;
   vec4 col01 = texture2D(tex, coord + tex_s[1]).SWZ;
   vec4 col10 = texture2D(tex, coord + tex_s[2]).SWZ;
   vec4 col11 = texture2D(tex, coord + tex_s[3]).SWZ;
   c = (col00 + col01 + col10 + col11) / div_s;

#elif defined(SHD_TEX) || defined(SHD_EXTERNAL)
   c = texture2D(tex, coord).SWZ;

#else
   c = vec4(1, 1, 1, 1);
#endif

#ifdef SHD_MASK
# ifndef SHD_MASK_COLOR
   // Classic mask: alpha only
   float ma;
#  if defined(SHD_MASKSAM12) || defined(SHD_MASKSAM21)
   float ma00 = texture2D(texm, tex_m + masktex_s[0]).a;
   float ma01 = texture2D(texm, tex_m + masktex_s[1]).a;
   ma = (ma00 + ma01) / maskdiv_s;
#  elif defined(SHD_MASKSAM22)
   float ma00 = texture2D(texm, tex_m + masktex_s[0]).a;
   float ma01 = texture2D(texm, tex_m + masktex_s[1]).a;
   float ma10 = texture2D(texm, tex_m + masktex_s[2]).a;
   float ma11 = texture2D(texm, tex_m + masktex_s[3]).a;
   ma = (ma00 + ma01 + ma10 + ma11) / maskdiv_s;
#  else
   ma = texture2D(texm, tex_m).a;
#  endif
# else
   // Full color mask
   vec4 ma;
#  if defined(SHD_MASKSAM12) || defined(SHD_MASKSAM21)
   vec4 ma00 = texture2D(texm, tex_m + masktex_s[0]);
   vec4 ma01 = texture2D(texm, tex_m + masktex_s[1]);
   ma = (ma00 + ma01) / maskdiv_s;
#  elif defined(SHD_MASKSAM22)
   vec4 ma00 = texture2D(texm, tex_m + masktex_s[0]);
   vec4 ma01 = texture2D(texm, tex_m + masktex_s[1]);
   vec4 ma10 = texture2D(texm, tex_m + masktex_s[2]);
   vec4 ma11 = texture2D(texm, tex_m + masktex_s[3]);
   ma = (ma00 + ma01 + ma10 + ma11) / maskdiv_s;
#  else
   ma = texture2D(texm, tex_m);
#  endif
# endif
#endif

#ifdef SHD_AFILL
   c.a = 1.0;
#endif

#ifdef SHD_TEXA
   c *= texture2D(texa, tex_a).r;
#endif

#if defined(SHD_FILTER_CURVE)
   /* the table is uploaded as BGRA words read as RGBA: red is in blue */
   float old_alpha = max(c.a, 0.00001);
   float new_alpha = texture2D(tex_filter, vec2(old_alpha, 0.0)).a;
   c = vec4(texture2D(tex_filter, vec2(c.r / old_alpha, 0.0)).b * new_alpha,
            texture2D(tex_filter, vec2(c.g / old_alpha, 0.0)).g * new_alpha,
            texture2D(tex_filter, vec2(c.b / old_alpha, 0.0)).r * new_alpha,
            new_alpha);
#endif

#ifdef SHD_FILTER_BUMP
   {
      /* this pixel of the surface; texture rows go down, as the screen */
      vec2 p = tex_c * bump_src_size - bump_src_off;
      float h00 = bump_height(p + vec2(-1.0, -1.0));
      float h10 = bump_height(p + vec2( 0.0, -1.0));
      float h20 = bump_height(p + vec2( 1.0, -1.0));
      float h01 = bump_height(p + vec2(-1.0,  0.0));
      float h21 = bump_height(p + vec2( 1.0,  0.0));
      float h02 = bump_height(p + vec2(-1.0,  1.0));
      float h12 = bump_height(p + vec2( 0.0,  1.0));
      float h22 = bump_height(p + vec2( 1.0,  1.0));
      vec3 n = normalize(vec3(((h00 + h01 + h02) - (h20 + h21 + h22)) *
                              bump_params.x / 6.0,
                              ((h02 + h12 + h22) - (h00 + h10 + h20)) *
                              bump_params.x / 6.0,
                              1.0));
      float ndl = dot(n, bump_light);
      vec4 surface = bump_color;
      vec4 lit;

      if (bump_rgba_source > 0.5)
        surface.rgb *= c.rgb / max(c.a, 0.00001);
      lit = clamp(bump_black + (surface - bump_black) * max(ndl, 0.0) *
                  bump_params.y, 0.0, 1.0);
      lit.rgb = min(lit.rgb, vec3(lit.a));
      if ((bump_params.z > 0.0) && (ndl > 0.0))
        {
           float s = pow(clamp(dot(n, bump_half), 0.00001, 1.0), bump_params.z);

           if (bump_params.w > 0.0)
             s = max(0.0, s - bump_params.w) / (1.0 - bump_params.w);
           lit += (bump_white - lit) * s;
        }
      c = lit * c.a;
   }
#endif

#ifdef SHD_ALPHA_ONLY
   c = vec4(c.a, c.a, c.a, c.a);
#endif

#ifdef SHD_LUMA
   c = vec4(dot(c.rgb, vec3(0.299, 0.587, 0.114)));
#endif

#ifdef SHD_FILTER_GRAYSCALE
   c.r = 0.3 * c.r + 0.59 * c.g + 0.11 * c.b;
   c.g = c.r;
   c.b = c.r;
#endif

#ifdef SHD_FILTER_INVERSE_COLOR
   c.rgb = c.a - c.rgb;
#endif

#ifndef SHD_FILTER_BLUR

   gl_FragColor =
#ifdef SHD_DITHER
   dither(
#endif
       c
#ifndef SHD_NOMUL
     * col
#endif
#ifdef SHD_MASK
     * ma
#endif
#ifdef SHD_FILTER_DISPLACE
     * fa
#endif
#ifdef SHD_DITHER
   , gl_FragCoord.xy)
#endif
   ;
}

#else // SHD_FILTER_BLUR

   return c;
}

#ifndef SHD_FILTER_DIR_Y
# define FETCH_PIXEL(x) fetch_pixel((x), 0.0)
#else
# define FETCH_PIXEL(x) fetch_pixel(0.0, (x))
#endif

float weight_get(float u, float count, float index)
{
   vec4 val = texture2D(tex_filter, vec2(u / count, index)).bgra;
   return val.a * 255.0 + val.r + val.g / 256.0 + val.b / 65536.0;
}

float offset_get(float u, float count, float index)
{
   // val.a is always 0 here ~ discard
   vec4 val = texture2D(tex_filter, vec2(u / count, index)).bgra;
   return val.r + val.g / 256.0 + val.b / 65536.0;
}

void main()
{
   float weight, offset, count;
   vec4 acc, px;
   int k;

   count = float(blur_count);


   // Center pixel, offset is 0.0
   weight = weight_get(0.0, count, 0.0);
   px = FETCH_PIXEL(0.0);
   acc = px * weight;

   // Left & right pixels
   for (k = 1; k <= blur_count; k++)
   {
      float u = float(k);

      weight = weight_get(u, count, 0.0);
      offset = offset_get(u, count, 1.0);

      // Left
      vec4 px1 = FETCH_PIXEL(-((offset + (2.0 * u) - 1.0)) / blur_texlen);

      // Right
      vec4 px2 = FETCH_PIXEL((offset + (2.0 * u) - 1.0) / blur_texlen);

      acc += (px1 + px2) * weight;
   }

#ifndef SHD_NOMUL
   gl_FragColor =
#ifdef SHD_DITHER
     dither(
#endif
            (acc / blur_div) * col, gl_FragCoord.xy
#ifdef SHD_DITHER
           )
#endif
   ;
#else
   gl_FragColor =
#ifdef SHD_DITHER
     dither(
#endif
            (acc / blur_div), gl_FragCoord.xy
#ifdef SHD_DITHER
           )
#endif
   ;
#endif
}

#endif // SHD_FILTER_BLUR
