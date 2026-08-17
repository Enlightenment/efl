/* Image orientation on a GL native surface.
 *
 * A native surface has no RGBA_Image behind it - its pixels are a texture
 * imported from outside - so eng_image_orient_set() cannot rebuild the image
 * from a buffer the way it does for a loaded one, and the draw path has to
 * rotate the texture's UVs instead. Both halves used to be missing: the engine
 * dereferenced a NULL RGBA_Image, and the push path skipped the UV rotation
 * for y-inverted textures while still adjusting the source rectangle for it.
 *
 * An X11 pixmap is used as the native surface because it lands on the same
 * push path as a dmabuf import: neither installs a native.func.yinvert
 * callback, so evas_gl_common_context_image_push() reads native.yinvert
 * directly for both.
 *
 * This needs a real GL X11 canvas and returns quietly when it cannot have one.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#include <unistd.h>

#include <Evas.h>
#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Ecore_X.h>

#include <X11/Xlib.h>
#include <X11/Xutil.h>

#include "evas_suite.h"

/* Deliberately non-square, so the w/h swap the quarter turns and the two
 * diagonal flips are supposed to report is actually visible. */
#define IW 64
#define IH 32
#define WW 256
#define WH 256

#define C_TL 0x00ff0000u /* R */
#define C_TR 0x0000ff00u /* G */
#define C_BL 0x000000ffu /* B */
#define C_BR 0x00ffff00u /* Y */

typedef struct
{
   Evas_Image_Orient orient;
   const char       *name;
   const char       *quadrants; /* TL TR BL BR of the drawn result */
   int               w, h;      /* what image_size_get should report */
} Orient_Case;

/* Measured, not derived. Source arrangement is TL=R TR=G BL=B BR=Y, and Evas
 * ORIENT_N is N degrees clockwise. Note TRANSPOSE comes out as the main
 * diagonal and TRANSVERSE as the anti-diagonal, which is the opposite of how
 * Evas' own documentation names them - trust these, they are what it draws. */
static const Orient_Case cases[] = {
   { EVAS_IMAGE_ORIENT_0,        "ORIENT_0",        "RGBY", IW, IH },
   { EVAS_IMAGE_ORIENT_90,       "ORIENT_90",       "BRYG", IH, IW },
   { EVAS_IMAGE_ORIENT_180,      "ORIENT_180",      "YBGR", IW, IH },
   { EVAS_IMAGE_ORIENT_270,      "ORIENT_270",      "GYRB", IH, IW },
   { EVAS_IMAGE_FLIP_HORIZONTAL, "FLIP_HORIZONTAL", "GRYB", IW, IH },
   { EVAS_IMAGE_FLIP_VERTICAL,   "FLIP_VERTICAL",   "BYRG", IW, IH },
   { EVAS_IMAGE_FLIP_TRANSPOSE,  "FLIP_TRANSPOSE",  "RBGY", IH, IW },
   { EVAS_IMAGE_FLIP_TRANSVERSE, "FLIP_TRANSVERSE", "YGBR", IH, IW },
};

#define NCASES ((int)(sizeof(cases) / sizeof(cases[0])))

static char
_name_of(unsigned int px)
{
   unsigned int r = (px >> 16) & 0xff, g = (px >> 8) & 0xff, b = px & 0xff;
   int hr = r > 0x80, hg = g > 0x80, hb = b > 0x80;

   if (hr && !hg && !hb) return 'R';
   if (!hr && hg && !hb) return 'G';
   if (!hr && !hg && hb) return 'B';
   if (hr && hg && !hb) return 'Y';
   if (!hr && !hg && !hb) return '.';
   return '?';
}

static Eina_Bool
_readback(Display *dpy, Window win, char out[5])
{
   XImage *xi;
   int qx[4] = { WW / 4, (WW * 3) / 4, WW / 4,       (WW * 3) / 4 };
   int qy[4] = { WH / 4, WH / 4,       (WH * 3) / 4, (WH * 3) / 4 };
   int i;

   xi = XGetImage(dpy, win, 0, 0, WW, WH, AllPlanes, ZPixmap);
   if (!xi) return EINA_FALSE;

   for (i = 0; i < 4; i++)
     out[i] = _name_of((unsigned int)XGetPixel(xi, qx[i], qy[i]));
   out[4] = '\0';

   XDestroyImage(xi);
   return EINA_TRUE;
}

static Pixmap
_pixmap_make(Display *dpy, Visual **vis_out)
{
   XVisualInfo vinfo;
   Pixmap pm;
   GC gc;
   XGCValues gcv;

   if (!XMatchVisualInfo(dpy, DefaultScreen(dpy), 32, TrueColor, &vinfo))
     return None;

   pm = XCreatePixmap(dpy, DefaultRootWindow(dpy), IW, IH, 32);
   if (!pm) return None;

   memset(&gcv, 0, sizeof(gcv));
   gc = XCreateGC(dpy, pm, 0, &gcv);

   XSetForeground(dpy, gc, 0xff000000u | C_TL);
   XFillRectangle(dpy, pm, gc, 0,      0,      IW / 2, IH / 2);
   XSetForeground(dpy, gc, 0xff000000u | C_TR);
   XFillRectangle(dpy, pm, gc, IW / 2, 0,      IW / 2, IH / 2);
   XSetForeground(dpy, gc, 0xff000000u | C_BL);
   XFillRectangle(dpy, pm, gc, 0,      IH / 2, IW / 2, IH / 2);
   XSetForeground(dpy, gc, 0xff000000u | C_BR);
   XFillRectangle(dpy, pm, gc, IW / 2, IH / 2, IW / 2, IH / 2);

   XFreeGC(dpy, gc);
   XSync(dpy, False);

   *vis_out = vinfo.visual;
   return pm;
}

static void
_plain_fill(Evas_Object *o)
{
   unsigned int *d;
   int x, y;

   evas_object_image_size_set(o, IW, IH);
   evas_object_image_alpha_set(o, EINA_TRUE);
   d = evas_object_image_data_get(o, EINA_TRUE);
   if (!d) return;

   for (y = 0; y < IH; y++)
     for (x = 0; x < IW; x++)
       {
          unsigned int c;
          if (y < IH / 2) c = (x < IW / 2) ? C_TL : C_TR;
          else            c = (x < IW / 2) ? C_BL : C_BR;
          d[(y * IW) + x] = 0xff000000u | c;
       }

   evas_object_image_data_set(o, d);
   evas_object_image_data_update_add(o, 0, 0, IW, IH);
}

/* Walk the eight orientations. Always checks the reported size; fills got[] if
 * the window could be read back. Returns EINA_FALSE if readback failed. */
static Eina_Bool
_walk(Ecore_Evas *ee, Evas *e, Evas_Object *o, Display *dpy, Window win,
      char got[NCASES][5], const char *what)
{
   Eina_Bool readable = EINA_TRUE;
   int i;

   for (i = 0; i < NCASES; i++)
     {
        int w = 0, h = 0;

        evas_object_image_orient_set(o, cases[i].orient);
        ck_assert_int_eq(evas_object_image_orient_get(o), cases[i].orient);

        /* The size has to come back swapped for the quarter turns and the two
         * diagonals - the canvas re-reads it from the engine after every
         * orientation change. */
        evas_object_image_size_get(o, &w, &h);
        ck_assert_msg((w == cases[i].w) && (h == cases[i].h),
                      "%s %s: size is %dx%d, expected %dx%d",
                      what, cases[i].name, w, h, cases[i].w, cases[i].h);

        evas_object_image_pixels_dirty_set(o, EINA_TRUE);
        evas_damage_rectangle_add(e, 0, 0, WW, WH);
        ecore_evas_manual_render(ee);
        XSync(dpy, False);
        ecore_main_loop_iterate();

        if (!_readback(dpy, win, got[i])) readable = EINA_FALSE;
     }

   return readable;
}

EFL_START_TEST(evas_object_image_native_orient)
{
   Ecore_Evas *ee;
   Evas *e;
   Evas_Object *o;
   Evas_Native_Surface ns;
   Display *dpy;
   Window win;
   Pixmap pm;
   Visual *vis = NULL;
   char plain[NCASES][5], native[NCASES][5];
   Eina_Bool plain_ok, native_ok;
   int i;

   ee = ecore_evas_gl_x11_new(NULL, 0, 0, 0, WW, WH);
   if (!ee)
     {
        fprintf(stderr, "no gl_x11 canvas, skipping native orient test\n");
        return;
     }

   ecore_evas_show(ee);
   ecore_evas_manual_render_set(ee, EINA_TRUE);
   e = ecore_evas_get(ee);
   win = ecore_evas_gl_x11_window_get(ee);

   dpy = ecore_x_display_get();
   if (!dpy) { ecore_evas_free(ee); return; }

   pm = _pixmap_make(dpy, &vis);
   if (pm == None)
     {
        fprintf(stderr, "no 32bit visual, skipping native orient test\n");
        ecore_evas_free(ee);
        return;
     }

   /* XGetImage on an unmapped window fails. */
   for (i = 0; i < 500; i++)
     {
        XWindowAttributes wa;
        ecore_main_loop_iterate();
        if (XGetWindowAttributes(dpy, win, &wa) && (wa.map_state == IsViewable))
          break;
        usleep(10000);
     }
   for (i = 0; i < 20; i++) ecore_main_loop_iterate();

   /* Control first: a plain image on the same canvas goes down the already
    * working non-native path, and is what the native one has to match. */
   o = evas_object_image_add(e);
   evas_object_image_filled_set(o, EINA_TRUE);
   evas_object_geometry_set(o, 0, 0, WW, WH);
   evas_object_show(o);
   _plain_fill(o);
   plain_ok = _walk(ee, e, o, dpy, win, plain, "plain");
   evas_object_del(o);

   /* Then the native surface. eng_image_native_set() returns NULL when the
    * object has no engine image yet and the surface is not of type OPENGL, so
    * give it a size before handing over the pixmap. */
   o = evas_object_image_add(e);
   evas_object_image_filled_set(o, EINA_TRUE);
   evas_object_geometry_set(o, 0, 0, WW, WH);
   evas_object_show(o);
   evas_object_image_alpha_set(o, EINA_TRUE);
   evas_object_image_size_set(o, IW, IH);

   memset(&ns, 0, sizeof(ns));
   ns.version = EVAS_NATIVE_SURFACE_VERSION;
   ns.type = EVAS_NATIVE_SURFACE_X11;
   ns.data.x11.visual = vis;
   ns.data.x11.pixmap = pm;
   evas_object_image_native_surface_set(o, &ns);

   if (!evas_object_image_native_surface_get(o))
     {
        fprintf(stderr, "native surface did not attach, skipping\n");
        evas_object_del(o);
        XFreePixmap(dpy, pm);
        ecore_evas_free(ee);
        return;
     }

   /* Reaching here at all is the first half of the fix: this used to take the
    * compositor down inside evas_gl_common_image_new_from_rgbaimage(). */
   native_ok = _walk(ee, e, o, dpy, win, native, "native");

   /* Only trust the pixels if the control read back the way it must. If it did
    * not, the window is obscured or unredirected and neither result means
    * anything - the size checks above have already run either way. */
   if (!plain_ok || !native_ok)
     fprintf(stderr, "window not readable, skipping pixel comparison\n");
   else
     {
        Eina_Bool control_sane = EINA_TRUE;

        for (i = 0; i < NCASES; i++)
          if (strcmp(plain[i], cases[i].quadrants)) control_sane = EINA_FALSE;

        if (!control_sane)
          fprintf(stderr, "control did not match, skipping pixel comparison\n");
        else
          for (i = 0; i < NCASES; i++)
            ck_assert_msg(!strcmp(native[i], cases[i].quadrants),
                          "native %s: drew %s, expected %s",
                          cases[i].name, native[i], cases[i].quadrants);
     }

   evas_object_del(o);
   XFreePixmap(dpy, pm);
   ecore_evas_free(ee);
}
EFL_END_TEST

void
evas_test_native_orient(TCase *tc)
{
   tcase_add_test(tc, evas_object_image_native_orient);
}
