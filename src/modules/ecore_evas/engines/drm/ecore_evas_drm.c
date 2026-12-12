#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Eina.h>
#include <Ecore.h>
#include "ecore_private.h"
#include <Ecore_Input.h>
#include <Ecore_Input_Evas.h>
#include <Ecore_Evas.h>
#include "ecore_evas_private.h"
#include <dirent.h>
#include <limits.h>
#include <stdio.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <unistd.h>
#include "ecore_evas_drm.h"
#include <Ecore_Drm2.h>
#include <Evas_Engine_Drm.h>

#define DRM2_NODEFS
#include "ecore_drm2_private.h"

#define ELPUT_NODEFS
#include "elput_private.h"

#ifdef BUILD_ECORE_EVAS_GL_DRM
# include <Evas_Engine_GL_Drm.h>
# include <dlfcn.h>
# include <errno.h>
# include <fcntl.h>
# include <limits.h>
# include <sys/stat.h>
# include <sys/sysmacros.h>
# include <unistd.h>
#endif

#ifdef _WIN32
# ifndef EFL_MODULE_STATIC
#  define EMODAPI __declspec(dllexport)
# else
#  define EMODAPI
# endif
#else
# ifdef __GNUC__
#  if __GNUC__ >= 4
#   define EMODAPI __attribute__ ((visibility("default")))
#  endif
# endif
#endif /* ! _WIN32 */

#ifndef EMODAPI
# define EMODAPI
#endif

#define VSYNC_ANIMATOR 1

typedef struct _Ecore_Evas_Engine_Drm_Data
{
   int cw, ch;
   int clockid;
   int x, y, w, h;
   int depth, bpp;
   unsigned int format;
   double offset;
   double tick_job_timestamp;
   Ecore_Drm2_Context ctx;
   Ecore_Fd_Handler *hdlr;
   Ecore_Drm2_Device *dev;
   Ecore_Drm2_Output *output;
   Evas_Device *seat;
   Eina_Bool ticking : 1;
   Eina_Bool once : 1;
   Ecore_Job *tick_job;
   Ecore_Job *focus_job;
   /* The consumer of the frames of a canvas of gl_drm, made when the first
    * is set, and what it needs of the canvas */
   struct _Ecore_Evas_Gl_Drm_Offscreen_Data *frames;
} Ecore_Evas_Engine_Drm_Data;

#ifdef BUILD_ECORE_EVAS_GL_DRM
static void _drm_frames_unthrottle(Ecore_Evas *ee);
static void _drm_frames_free(Ecore_Evas *ee);
static Eina_Bool _drm_prepare(Ecore_Evas *ee);
static void _drm_frame_callbacks_set(Ecore_Evas *ee,
                                     Ecore_Evas_Gl_Drm_Frame_Cb frame_func,
                                     Ecore_Evas_Gl_Drm_Buffer_Free_Cb buffer_free_func,
                                     const void *data);
#else
static void
_drm_frames_unthrottle(Ecore_Evas *ee EINA_UNUSED)
{
}

static void
_drm_frames_free(Ecore_Evas *ee EINA_UNUSED)
{
}

# define _drm_prepare NULL
#endif

static int _drm_init_count = 0;
static Eina_List *handlers;
static Eina_List *canvases;

static Eina_Bool
_drm_device_change(void *d EINA_UNUSED, int t EINA_UNUSED, void *event)
{
   Elput_Event_Device_Change *ev = event;
   const Eina_List *l;
   Ecore_Evas *ee;
   Ecore_Evas_Engine_Drm_Data *edata;
   Elput_Seat *seat;
   Elput_Manager *manager;
   Eina_Bool found = EINA_FALSE;
   Elput_Device_Caps caps;
   Evas_Device_Class devclass = EVAS_DEVICE_CLASS_NONE;
   Eo *dev;

   seat = elput_device_seat_get(ev->device);
   manager = elput_seat_manager_get(seat);
   caps = elput_device_caps_get(ev->device);

   EINA_LIST_FOREACH(canvases, l, ee)
     {
        edata = ee->engine.data;
        found = edata->dev->em == manager;
        if (found) break;
     }

   if (!found) return ECORE_CALLBACK_RENEW;
   if (caps & ELPUT_DEVICE_CAPS_TABLET_TOOL)
     devclass = EVAS_DEVICE_CLASS_PEN; // idk how "pen" is a device class?
   else if (caps & ELPUT_DEVICE_CAPS_POINTER)
     devclass = EVAS_DEVICE_CLASS_MOUSE;
   else if (caps & ELPUT_DEVICE_CAPS_TOUCH)
     devclass = EVAS_DEVICE_CLASS_TOUCH;
   else if (caps & ELPUT_DEVICE_CAPS_KEYBOARD)
     devclass = EVAS_DEVICE_CLASS_KEYBOARD;
   switch (ev->type)
     {
      case ELPUT_DEVICE_ADDED:
        {
           if (!edata->seat)
             {
                Eina_Stringshare *name = elput_seat_name_get(seat);
                edata->seat = evas_device_add_full(ee->evas, name,
                  "drm seat", NULL, NULL, EVAS_DEVICE_CLASS_SEAT, EVAS_DEVICE_SUBCLASS_NONE);
                evas_device_seat_id_set(edata->seat, strtol(name, NULL, 10));
             }

           dev = evas_device_add_full(ee->evas, elput_device_output_name_get(ev->device),
             "drm device", edata->seat, NULL, devclass, EVAS_DEVICE_SUBCLASS_NONE);
           ev->device->evas_device = dev;
           break;
        }
      case ELPUT_DEVICE_REMOVED:
        {
           EINA_LIST_FOREACH(evas_device_list(ee->evas, edata->seat), l, dev)
             {
                if (dev != ev->device->evas_device) continue;
                evas_device_del(dev);
                ev->device->evas_device = NULL;
                break;
             }
           break;
        }
     }

   return ECORE_CALLBACK_RENEW;
}

static int
_ecore_evas_drm_init(Ecore_Evas *ee, Ecore_Evas_Engine_Drm_Data *edata, const char *device)
{
   _drm_init_count++;
   if (_drm_init_count > 1) return _drm_init_count;

   if (!ecore_drm2_init())
     {
        ERR("Failed to init Ecore_Drm2 library");
        goto init_err;
     }

   /* NB: No seat name passed in, try to get from env */
   if (!device) device = getenv("XDG_SEAT");

   /* NB: fallback to seat0 if env var is not set */
   if (!device) device = "seat0";

   edata->dev = ecore_drm2_device_open(device, 0);
   if (!edata->dev)
     {
        ERR("Failed to open device");
        goto open_err;
     }

   edata->clockid = ecore_drm2_device_clock_id_get(edata->dev);
   ecore_drm2_device_cursor_size_get(edata->dev, &edata->cw, &edata->ch);

   if (!ecore_drm2_outputs_create(edata->dev))
     {
        ERR("Could not create outputs");
        goto output_err;
     }

   edata->output = ecore_drm2_output_find(edata->dev, edata->x, edata->y);
   if (edata->output) ecore_drm2_output_user_data_set(edata->output, ee);
   else WRN("Could not find output at %d %d", edata->x, edata->y);

   ecore_drm2_device_preferred_depth_get(edata->dev,
                                         &edata->depth, &edata->bpp);

   ecore_event_evas_init();
   if (!handlers)
     {
        handlers =
          eina_list_append(handlers,
                           ecore_event_handler_add(ELPUT_EVENT_DEVICE_CHANGE,
                                                   _drm_device_change, NULL));
     }

   return _drm_init_count;

output_err:
   ecore_drm2_device_close(edata->dev);
open_err:
   ecore_drm2_shutdown();
init_err:
   return --_drm_init_count;
}

static int
_ecore_evas_drm_shutdown(Ecore_Evas_Engine_Drm_Data *edata)
{
   Ecore_Event_Handler *h;

   _drm_init_count--;
   if (_drm_init_count == 0)
     {
        if (edata->focus_job)
          {
             ecore_job_del(edata->focus_job);
             edata->focus_job = NULL;
          }

        if (edata->dev)
          {
             ecore_drm2_outputs_destroy(edata->dev);
             ecore_drm2_device_close(edata->dev);
             edata->dev = NULL;
          }

        ecore_drm2_shutdown();
        ecore_event_evas_shutdown();

        EINA_LIST_FREE(handlers, h)
          ecore_event_handler_del(h);
     }

   if (_drm_init_count < 0) _drm_init_count = 0;
   return _drm_init_count;
}

static void
_drm_free(Ecore_Evas *ee)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   ecore_evas_input_event_unregister(ee);

   edata = ee->engine.data;
   _drm_frames_free(ee);
   canvases = eina_list_remove(canvases, ee);
   ecore_main_fd_handler_del(edata->hdlr);
   edata->hdlr = NULL;
   _ecore_evas_drm_shutdown(edata);
   free(edata);
}

static void
_drm_rotation_do(Ecore_Evas *ee, int rotation, int resize)
{
   Evas_Engine_Info *einfo;
   int diff;

   einfo = evas_engine_info_get(ee->evas);
   if (!einfo) return;

   diff = ee->rotation - rotation;
   if (diff < 0) diff = -diff;

   _drm_frames_unthrottle(ee);

#ifdef BUILD_ECORE_EVAS_GL_DRM
   if (!strcmp(ee->driver, "gl_drm"))
     ((Evas_Engine_Info_GL_Drm *)einfo)->info.rotation = rotation;
   else
#endif
     ((Evas_Engine_Info_Drm *)einfo)->info.rotation = rotation;

   if (diff != 180)
     {
        if (!evas_engine_info_set(ee->evas, einfo))
          ERR("evas_engine_info_set() for engine '%s' failed", ee->driver);

        if (!resize)
          {
             if (!ee->prop.fullscreen)
               {
                  ee->expecting_resize.w = ee->h;
                  ee->expecting_resize.h = ee->w;
                  evas_output_size_set(ee->evas, ee->req.h, ee->req.w);
                  evas_output_viewport_set(ee->evas, 0, 0, ee->req.h, ee->req.w);
               }
             else
               {
                  if (PORTRAIT_CHECK(rotation))
                    {
                       evas_output_size_set(ee->evas, ee->req.w, ee->req.h);
                       evas_output_viewport_set(ee->evas, 0, 0, ee->req.w, ee->req.h);
                    }
                  else
                    {
                       evas_output_size_set(ee->evas, ee->req.h, ee->req.w);
                       evas_output_viewport_set(ee->evas, 0, 0, ee->req.h, ee->req.w);
                    }
                  if (ee->func.fn_resize) ee->func.fn_resize(ee);
               }
             if (PORTRAIT_CHECK(rotation))
               evas_damage_rectangle_add(ee->evas, 0, 0, ee->req.w, ee->req.h);
             else
               evas_damage_rectangle_add(ee->evas, 0, 0, ee->req.h, ee->req.w);
          }
        else
          {
             if (PORTRAIT_CHECK(rotation))
               {
                  evas_output_size_set(ee->evas, ee->w, ee->h);
                  evas_output_viewport_set(ee->evas, 0, 0, ee->w, ee->h);
               }
             else
               {
                  evas_output_size_set(ee->evas, ee->h, ee->w);
                  evas_output_viewport_set(ee->evas, 0, 0, ee->h, ee->w);
               }
             if (ee->func.fn_resize) ee->func.fn_resize(ee);
             if (PORTRAIT_CHECK(rotation))
               evas_damage_rectangle_add(ee->evas, 0, 0, ee->w, ee->h);
             else
               evas_damage_rectangle_add(ee->evas, 0, 0, ee->h, ee->w);
          }
        ee->rotation = rotation;
     }
   else
     {
        if (!evas_engine_info_set(ee->evas, einfo))
          ERR("evas_engine_info_set() for engine '%s' failed", ee->driver);
        ee->rotation = rotation;
        if (ee->func.fn_resize) ee->func.fn_resize(ee);
        if (PORTRAIT_CHECK(rotation))
          evas_damage_rectangle_add(ee->evas, 0, 0, ee->w, ee->h);
        else
          evas_damage_rectangle_add(ee->evas, 0, 0, ee->h, ee->w);
     }
}

static void
_drm_render_updates(void *data, Evas *evas EINA_UNUSED, void *event EINA_UNUSED)
{
   Ecore_Evas *ee = data;

   if (ee->delayed.rotation_changed)
     {
        _drm_rotation_do(ee, ee->delayed.rotation, ee->delayed.rotation_resize);
        ee->delayed.rotation_changed = EINA_FALSE;
     }
}

static void
_drm_screen_geometry_get(const Ecore_Evas *ee, int *x, int *y, int *w, int *h)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   edata = ee->engine.data;
   ecore_drm2_output_info_get(edata->output, x, y, w, h, NULL);
}

static void
_drm_screen_dpi_get(const Ecore_Evas *ee, int *xdpi, int *ydpi)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   edata = ee->engine.data;
   ecore_drm2_output_dpi_get(edata->output, xdpi, ydpi);
}

static void
_drm_pointer_xy_get(const Ecore_Evas *ee, Evas_Coord *x, Evas_Coord *y)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   edata = ee->engine.data;
   ecore_drm2_device_pointer_xy_get(edata->dev, x, y);
}

static Eina_Bool
_drm_pointer_warp(const Ecore_Evas *ee, Evas_Coord x, Evas_Coord y)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   edata = ee->engine.data;
   ecore_drm2_device_pointer_warp(edata->dev, x, y);
   return EINA_TRUE;
}

static void
_drm_show_focus_job(void *data)
{
   Ecore_Evas *ee = data;
   Ecore_Evas_Engine_Drm_Data *edata;

   _ecore_evas_focus_device_set(ee, NULL, EINA_TRUE);
   edata = ee->engine.data;
   edata->focus_job = NULL;
}

static void
_drm_show(Ecore_Evas *ee)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   if ((!ee) || (ee->visible)) return;

   ee->should_be_visible = 1;

   if (ee->prop.avoid_damage)
     {
        ecore_evas_render(ee);
        ecore_evas_render_wait(ee);
     }

   if (ee->prop.override)
     {
        ee->prop.withdrawn = EINA_FALSE;
        if (ee->func.fn_state_change) ee->func.fn_state_change(ee);
     }

   ee->visible = 1;
   if (ee->func.fn_show) ee->func.fn_show(ee);

   edata = ee->engine.data;
   edata->focus_job = ecore_job_add(_drm_show_focus_job, ee);
   /* HACK: sometimes we still have an animator ticking when we vc switch
    * so for now we just fire off a flip here to kick it when we come back.
    * This is just papering over a bug for now until I have time to track
    * it down properly. :(
    */
   ecore_drm2_fb_flip(NULL, edata->output);
}

static void
_drm_hide(Ecore_Evas *ee)
{
   if ((!ee) || (!ee->visible)) return;

   if (ee->prop.override)
     {
        ee->prop.withdrawn = EINA_TRUE;
        if (ee->func.fn_state_change) ee->func.fn_state_change(ee);
     }

   if (!ee->visible) return;

   ee->visible = 0;
   ee->should_be_visible = 0;
   evas_sync(ee->evas);
   if (ee->func.fn_hide) ee->func.fn_hide(ee);
}

static void
_drm_move(Ecore_Evas *ee, int x, int y)
{
   ee->req.x = x;
   ee->req.y = y;
   if ((ee->x == x) && (ee->y == y)) return;
   ee->x = x;
   ee->y = y;
   if (ee->func.fn_move) ee->func.fn_move(ee);
}

static void
_drm_resize(Ecore_Evas *ee, int w, int h)
{
   ee->req.w = w;
   ee->req.h = h;
   if ((ee->w == w) && (ee->h == h)) return;
   ee->w = w;
   ee->h = h;
   _drm_frames_unthrottle(ee);
   evas_output_size_set(ee->evas, w, h);
   evas_output_viewport_set(ee->evas, 0, 0, w, h);
   if (ee->func.fn_resize) ee->func.fn_resize(ee);
}

static void
_drm_move_resize(Ecore_Evas *ee, int x, int y, int w, int h)
{
   if ((ee->x != x) || (ee->y != y))
     _drm_move(ee, x, y);
   if ((ee->w != w) || (ee->h != h))
     _drm_resize(ee, w, h);
}

static void
_drm_rotation_set(Ecore_Evas *ee, int rotation, int resize)
{
   if (ee->rotation == rotation) return;

   if (ee->in_async_render)
     {
        ee->delayed.rotation = rotation;
        ee->delayed.rotation_resize = resize;
        ee->delayed.rotation_changed = EINA_TRUE;
     }
   else
     _drm_rotation_do(ee, rotation, resize);
}

static void
_drm_title_set(Ecore_Evas *ee, const char *title)
{
   if (eina_streq(ee->prop.title, title)) return;
   if (ee->prop.title) free(ee->prop.title);
   ee->prop.title = NULL;
   if (title) ee->prop.title = strdup(title);
}

static void
_drm_name_class_set(Ecore_Evas *ee, const char *n, const char *c)
{
   if (!eina_streq(ee->prop.name, n))
     {
        if (ee->prop.name) free(ee->prop.name);
        ee->prop.name = NULL;
        if (n) ee->prop.name = strdup(n);
     }

   if (!eina_streq(ee->prop.clas, c))
     {
        if (ee->prop.clas) free(ee->prop.clas);
        ee->prop.clas = NULL;
        if (c) ee->prop.clas = strdup(c);
     }
}

static void
_drm_size_min_set(Ecore_Evas *ee, int w, int h)
{
   if ((ee->prop.min.w == w) && (ee->prop.min.h == h)) return;
   ee->prop.min.w = w;
   ee->prop.min.h = h;
}

static void
_drm_size_max_set(Ecore_Evas *ee, int w, int h)
{
   if ((ee->prop.max.w == w) && (ee->prop.max.h == h)) return;
   ee->prop.max.w = w;
   ee->prop.max.h = h;
}

static void
_drm_size_base_set(Ecore_Evas *ee, int w, int h)
{
   if ((ee->prop.base.w == w) && (ee->prop.base.h == h)) return;
   ee->prop.base.w = w;
   ee->prop.base.h = h;
}

static void
_drm_size_step_set(Ecore_Evas *ee, int w, int h)
{
   if ((ee->prop.step.w == w) && (ee->prop.step.h == h)) return;
   ee->prop.step.w = w;
   ee->prop.step.h = h;
}

static void
_drm_layer_set(Ecore_Evas *ee, int layer)
{
   if (layer < 1) layer = 1;
   else if (layer > 255) layer = 255;
   if (ee->prop.layer == layer) return;
   ee->prop.layer = layer;
}

static void
_drm_iconified_set(Ecore_Evas *ee, Eina_Bool on)
{
   if (ee->prop.iconified == on) return;
   ee->prop.iconified = on;
}

static void
_drm_borderless_set(Ecore_Evas *ee, Eina_Bool on)
{
   if (ee->prop.borderless == on) return;
   ee->prop.borderless = on;
}

static void
_drm_maximized_set(Ecore_Evas *ee, Eina_Bool on)
{
   if (ee->prop.maximized == on) return;
   ee->prop.maximized = on;
}

static void
_drm_fullscreen_set(Ecore_Evas *ee, Eina_Bool on)
{
   Eina_Bool resized = EINA_FALSE;
   Ecore_Evas_Engine_Drm_Data *edata;

   edata = ee->engine.data;
   if (ee->prop.fullscreen == on) return;
   ee->prop.fullscreen = on;

   if (on)
     {
        int ow = 0, oh = 0;

        edata->w = ee->w;
        edata->h = ee->h;

        ecore_drm2_output_info_get(edata->output, NULL, NULL, &ow, &oh, NULL);
        if ((ow == 0) || (oh == 0))
          {
             ow = ee->w;
             oh = ee->h;
          }
        if ((ow != ee->w) || (oh != ee->h)) resized = EINA_TRUE;
        ee->w = ow;
        ee->h = oh;
     }
   else
     {
        if ((edata->w != ee->w) || (edata->h != ee->h)) resized = EINA_TRUE;
        ee->w = edata->w;
        ee->h = edata->h;
     }

   ee->req.w = ee->w;
   ee->req.h = ee->h;
   ee->prop.fullscreen = on;
   _drm_frames_unthrottle(ee);
   evas_output_size_set(ee->evas, ee->w, ee->h);
   evas_output_viewport_set(ee->evas, 0, 0, ee->w, ee->h);
   evas_damage_rectangle_add(ee->evas, 0, 0, ee->w, ee->h);

   if (resized)
     {
        if (ee->func.fn_resize) ee->func.fn_resize(ee);
     }
}

static void
_drm_withdrawn_set(Ecore_Evas *ee, Eina_Bool on)
{
   if (ee->prop.withdrawn == on) return;
   ee->prop.withdrawn = on;
   if (on) ecore_evas_hide(ee);
   else ecore_evas_show(ee);
}

static void
_drm_ignore_events_set(Ecore_Evas *ee, int on)
{
   if (ee->ignore_events == on) return;
   ee->ignore_events = on;
}

static void
_drm_alpha_set(Ecore_Evas *ee, int alpha)
{
   if (ee->in_async_render)
     {
        ee->delayed.alpha = alpha;
        ee->delayed.alpha_changed = EINA_TRUE;
     }
}

static void
_drm_transparent_set(Ecore_Evas *ee, int transparent)
{
   if (ee->in_async_render)
     {
        ee->delayed.transparent = transparent;
        ee->delayed.transparent_changed = EINA_TRUE;
     }
}

static void
_drm_aspect_set(Ecore_Evas *ee, double aspect)
{
   if (EINA_FLT_EQ(ee->prop.aspect, aspect)) return;
   ee->prop.aspect = aspect;
}

static Ecore_Evas_Interface_Drm *
_ecore_evas_drm_interface_new(void)
{
   Ecore_Evas_Interface_Drm *iface;

   iface = calloc(1, sizeof(Ecore_Evas_Interface_Drm));
   if (!iface) return NULL;

   iface->base.name = "drm";
   iface->base.version = 1;

   return iface;
}

/* The render node of the GPU that fd, the primary node of the device,
 * belongs to. DRM core puts the nodes of a GPU side by side in sysfs, as
 * .../<device>/drm/card0 and .../<device>/drm/renderD128, and the node file
 * of a render node is the one of /dev/dri that has its device number.
 * libdrm is not linked in, see _offscreen_node_is_render(). The link is
 * resolved here to list the directory; evas_engine.c of gl_drm reads it
 * as it is to compare devices, and the two are not to be mixed. */
static Eina_Bool
_drm_render_node_get(const Ecore_Evas *ee, char **path)
{
   Ecore_Evas_Engine_Drm_Data *edata = ee->engine.data;
   char link[64], real[PATH_MAX], file[PATH_MAX + 300], node[PATH_MAX];
   struct dirent *entry;
   struct stat st;
   DIR *dir;
   int fd;

   fd = ecore_drm2_device_fd_get(edata->dev);
   if ((fd < 0) || (fstat(fd, &st) < 0)) return EINA_FALSE;

   snprintf(link, sizeof(link), "/sys/dev/char/%u:%u",
            major(st.st_rdev), minor(st.st_rdev));
   if (!realpath(link, real)) return EINA_FALSE;
   *strrchr(real, '/') = 0;

   dir = opendir(real);
   if (!dir) return EINA_FALSE;
   while ((entry = readdir(dir)))
     {
        unsigned int maj, min;
        FILE *f;
        int n;

        if (strncmp(entry->d_name, "renderD", strlen("renderD"))) continue;

        snprintf(file, sizeof(file), "%s/%s/dev", real, entry->d_name);
        f = fopen(file, "r");
        if (!f) continue;
        n = fscanf(f, "%u:%u", &maj, &min);
        fclose(f);
        if (n != 2) continue;

        snprintf(node, sizeof(node), "/dev/dri/%s", entry->d_name);
        if ((stat(node, &st) < 0) || (!S_ISCHR(st.st_mode)) ||
            (st.st_rdev != makedev(maj, min)))
          continue;

        closedir(dir);
        *path = strdup(node);
        return !!*path;
     }
   closedir(dir);
   return EINA_FALSE;
}

static Eina_Bool
_cb_drm_event(void *data, Ecore_Fd_Handler *hdlr EINA_UNUSED)
{
   Ecore_Evas *ee;
   Ecore_Evas_Engine_Drm_Data *edata;
   int ret;

   ee = data;
   edata = ee->engine.data;
   ret = ecore_drm2_event_handle(edata->dev, &edata->ctx);
   if (ret)
     {
        WRN("drmHandleEvent failed to read an event");
        return EINA_FALSE;
     }

   return EINA_TRUE;
}

static void
_cb_pageflip(int fd EINA_UNUSED, unsigned int frame EINA_UNUSED,
             unsigned int sec EINA_UNUSED, unsigned int usec EINA_UNUSED,
             void *data)
{
   Ecore_Evas *ee;
   Ecore_Drm2_Output *output;
   Ecore_Evas_Engine_Drm_Data *edata;
   int ret;

   output = data;

   ee = ecore_drm2_output_user_data_get(output);
   if (!ee) return;

   edata = ee->engine.data;

   ret = ecore_drm2_fb_flip_complete(output);
   /* The buffer that the flip gave up may be the one the canvas waited for */
   _drm_frames_unthrottle(ee);

   if (edata->ticking)
     {
        int x, y, w, h;
// using the pge flip timestamp uses the time when the first pixel in the
// frame WILL get displayed. this may be int he past or in the future because
// the interrupt fires at vblank time but the top left fist pixel appears
// later than this. kernel drivers are doing some math to estimate when
// this time will be and poviding that. we can't use it because it may be
// in the future, so the best we can do is use th current time or loop time.
//        double t = (double)sec + ((double)usec / 1000000);
        double t = ecore_loop_time_get();

        ecore_drm2_output_info_get(output, &x, &y, &w, &h, NULL);

        if (!edata->once) t = ecore_time_get();
//        printf("ECORE_EVAS: drm tick %1.5f @ %1.5f\n", t, ecore_time_get());
        ecore_evas_animator_tick(ee, &(Eina_Rectangle){x, y, w, h},
                                 t - edata->offset);
     }
   else if (ret)
     ecore_drm2_fb_flip(NULL, output);
}

static void
_drm_evas_changed(Ecore_Evas *ee, Eina_Bool changed)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   if (changed) return;

   edata = ee->engine.data;
   if (edata->ticking && !ecore_drm2_output_pending_get(edata->output))
     ecore_drm2_fb_flip(NULL, edata->output);
}

static void
_tick_job(void *data)
{
   Ecore_Evas_Engine_Drm_Data *edata;
   Ecore_Evas *ee;
   int x, y, w, h;

   ee = data;
   edata = ee->engine.data;
   edata->tick_job = NULL;

   ecore_drm2_output_info_get(edata->output, &x, &y, &w, &h, NULL);

   ecore_evas_animator_tick(ee, &(Eina_Rectangle){x, y, w, h},
                            edata->tick_job_timestamp - edata->offset);
}

static void
_drm_animator_register(Ecore_Evas *ee)
{
   double t;
   long sec, usec;
   Ecore_Evas_Engine_Drm_Data *edata;
   Eina_Bool r;

   if (ee->manual_render)
     ERR("Attempt to schedule tick for manually rendered canvas");

   edata = ee->engine.data;

   /* Some graphics stacks appear to lie about their clock sources
    * so attempt to measure the difference between our clock and the
    * GPU's source of timestamps once at startup and apply that.
    * If it's tiny, just assume they're the same clock and it's
    * measurement error.
    *
    * <cedric> what happen when you suspend ?
    * <cedric> what about drift ?
    *
    * If someone could relay the message to cedric that I'm not
    * talking to him anymore, that would be helpful.
    */
   if (!edata->once)
     {
        r = ecore_drm2_output_blanktime_get(edata->output, 1, &sec, &usec);
        if (r)
          {
             t = (double)sec + ((double)usec / 1000000.0);
             edata->offset = t - ecore_time_get();
             if (fabs(edata->offset) < 0.010)
               edata->offset = 0.0;

             edata->once = EINA_TRUE;
          }
     }

   if (ee->animator_ticked || ee->animator_ran)
     {
        edata->ticking = EINA_TRUE;
        return;
     }

   if (edata->tick_job) ERR("Double animator register");
   else
   if (!edata->ticking &&
       !(ecore_drm2_output_pending_get(edata->output) || ee->in_async_render))
     {
        r = ecore_drm2_output_blanktime_get(edata->output, 0, &sec, &usec);
        if (r)
          {
             edata->tick_job_timestamp = (double)sec
                                       + ((double)usec / 1000000);
             edata->tick_job = ecore_job_add(_tick_job, ee);
          }
        else
          ecore_drm2_fb_flip(NULL, edata->output);
     }

   edata->ticking = EINA_TRUE;
}

static void
_drm_animator_unregister(Ecore_Evas *ee)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   edata = ee->engine.data;
   edata->ticking = EINA_FALSE;
   if (edata->tick_job)
     {
        ERR("Animator unregister before first tick");
        ecore_job_del(edata->tick_job);
        edata->tick_job = NULL;
     }
}

static double
_drm_last_tick_get(Ecore_Evas *ee)
{
   Ecore_Evas_Engine_Drm_Data *edata;
   long sec, usec;

   edata = ee->engine.data;
   if (!ecore_drm2_output_blanktime_get(edata->output, 0, &sec, &usec))
     return -1.0;

   return sec + usec / 1000000.0;
}

static Ecore_Evas_Engine_Func _ecore_evas_drm_engine_func =
{
   _drm_free,
   NULL, //void (*fn_callback_resize_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   NULL, //void (*fn_callback_move_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   NULL, //void (*fn_callback_show_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   NULL, //void (*fn_callback_hide_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   NULL, //_ecore_evas_drm_delete_request_set,
   NULL, //void (*fn_callback_destroy_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   NULL, //_ecore_evas_drm_callback_focus_in_set,
   NULL, //_ecore_evas_drm_callback_focus_out_set,
   NULL, //_ecore_evas_drm_callback_mouse_in_set,
   NULL, //_ecore_evas_drm_callback_mouse_out_set,
   NULL, //void (*fn_callback_sticky_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   NULL, //void (*fn_callback_unsticky_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   NULL, //void (*fn_callback_pre_render_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   NULL, //void (*fn_callback_post_render_set) (Ecore_Evas *ee, Ecore_Evas_Event_Cb func);
   _drm_move,
   NULL, //void (*fn_managed_move) (Ecore_Evas *ee, int x, int y);
   _drm_resize,
   _drm_move_resize,
   _drm_rotation_set,
   NULL, //void (*fn_shaped_set) (Ecore_Evas *ee, int shaped);
   _drm_show,
   _drm_hide,
   NULL, //void (*fn_raise) (Ecore_Evas *ee);
   NULL, //void (*fn_lower) (Ecore_Evas *ee);
   NULL, //void (*fn_activate) (Ecore_Evas *ee);
   _drm_title_set,
   _drm_name_class_set,
   _drm_size_min_set,
   _drm_size_max_set,
   _drm_size_base_set,
   _drm_size_step_set,
   NULL,
   NULL,
   _drm_layer_set,
   NULL, //void (*fn_focus_set) (Ecore_Evas *ee, Eina_Bool on);
   _drm_iconified_set,
   _drm_borderless_set,
   NULL, //void (*fn_override_set) (Ecore_Evas *ee, Eina_Bool on);
   _drm_maximized_set,
   _drm_fullscreen_set,
   NULL, //void (*fn_avoid_damage_set) (Ecore_Evas *ee, int on);
   _drm_withdrawn_set,
   NULL, //void (*fn_sticky_set) (Ecore_Evas *ee, Eina_Bool on);
   _drm_ignore_events_set,
   _drm_alpha_set,
   _drm_transparent_set,
   NULL, //void (*fn_profiles_set) (Ecore_Evas *ee, const char **profiles, int count);
   NULL, //void (*fn_profile_set) (Ecore_Evas *ee, const char *profile);

   NULL, //void (*fn_window_group_set) (Ecore_Evas *ee, const Ecore_Evas *ee_group);
   _drm_aspect_set,
   NULL, //void (*fn_urgent_set) (Ecore_Evas *ee, Eina_Bool on);
   NULL, //void (*fn_modal_set) (Ecore_Evas *ee, Eina_Bool on);
   NULL, //void (*fn_demands_attention_set) (Ecore_Evas *ee, Eina_Bool on);
   NULL, //void (*fn_focus_skip_set) (Ecore_Evas *ee, Eina_Bool on);

   NULL,

   _drm_screen_geometry_get,
   _drm_screen_dpi_get,
   NULL, //void (*fn_msg_parent_send) (Ecore_Evas *ee, int maj, int min, void *data, int size);
   NULL, //void (*fn_msg_send) (Ecore_Evas *ee, int maj, int min, void *data, int size);

   _drm_pointer_xy_get,
   _drm_pointer_warp,

   NULL, // wm_rot_preferred_rotation_set
   NULL, // wm_rot_available_rotations_set
   NULL, // wm_rot_manual_rotation_done_set
   NULL, // wm_rot_manual_rotation_done

   NULL, // aux_hints_set

#ifndef VSYNC_ANIMATOR
   NULL,
   NULL,
#else
   _drm_animator_register, // animator_register
   _drm_animator_unregister, // animator_unregister
#endif

   _drm_evas_changed, // evas_changed
   NULL, //fn_focus_device_set
   NULL, //fn_callback_focus_device_in_set
   NULL, //fn_callback_focus_device_out_set
   NULL, //fn_callback_device_mouse_in_set
   NULL, //fn_callback_device_mouse_out_set
   NULL, //fn_pointer_device_xy_get
   _drm_prepare,
   _drm_last_tick_get,
};

#ifdef BUILD_ECORE_EVAS_GL_DRM
static void *
_drm_gl_canvas_setup(Ecore_Evas *ee, Ecore_Evas_Engine_Drm_Data *edata)
{
   Evas_Engine_Info_GL_Drm *einfo;
   char *num;

   einfo = (Evas_Engine_Info_GL_Drm *)evas_engine_info_get(ee->evas);
   if (!einfo) return NULL;

   einfo->info.vsync = EINA_TRUE;

   num = getenv("EVAS_DRM_VSYNC");
   if ((num) && (!atoi(num)))
     einfo->info.vsync = EINA_FALSE;

   einfo->info.dev = edata->dev;
   einfo->info.bpp = edata->bpp;
   einfo->info.depth = edata->depth;
   einfo->info.format = edata->format;
   einfo->info.rotation = ee->rotation;
   einfo->info.output = edata->output;

   return einfo;
}
#endif

static void *
_drm_canvas_setup(Ecore_Evas *ee, Ecore_Evas_Engine_Drm_Data *edata)
{
   Evas_Engine_Info_Drm *einfo;

   einfo = (Evas_Engine_Info_Drm *)evas_engine_info_get(ee->evas);
   if (!einfo) return NULL;

   einfo->info.dev = edata->dev;
   einfo->info.bpp = edata->bpp;
   einfo->info.depth = edata->depth;
   einfo->info.format = edata->format;
   einfo->info.rotation = ee->rotation;
   einfo->info.output = edata->output;

   return einfo;
}

static Ecore_Evas *
_ecore_evas_new_internal(const char *device, int x, int y, int w, int h, Eina_Bool gl)
{
   Ecore_Evas *ee;
   Ecore_Evas_Interface_Drm *iface;
   Ecore_Evas_Engine_Drm_Data *edata;
   int method, mw, mh;
   void *tinfo;

   if (gl)
     method = evas_render_method_lookup("gl_drm");
   else
     method = evas_render_method_lookup("drm");

   /* Callers treat NULL as "try the software engine instead", so failing
    * mutely here just moves the confusion downstream - say why. */
   if (!method)
     {
        ERR("Evas engine '%s' is unavailable", gl ? "gl_drm" : "drm");
        return NULL;
     }

   ee = calloc(1, sizeof(Ecore_Evas));
   if (!ee) return NULL;

   edata = calloc(1, sizeof(Ecore_Evas_Engine_Drm_Data));
   if (!edata)
     {
        free(ee);
        return NULL;
     }

   if (!getenv("ECORE_EVAS_DRM_GPU_CLOCK_WRONG"))
     {
        edata->once = EINA_TRUE;
        edata->offset = 0.0;
     }

   edata->x = x;
   edata->y = y;
   edata->w = w;
   edata->h = h;
   edata->format = DRM_FORMAT_XRGB8888;

   if (_ecore_evas_drm_init(ee, edata, device) < 1)
     {
        free(edata);
        free(ee);
        return NULL;
     }

   ECORE_MAGIC_SET(ee, ECORE_MAGIC_EVAS);

   if (gl) ee->driver = "gl_drm";
   else ee->driver = "drm";

   ee->engine.func = (Ecore_Evas_Engine_Func *)&_ecore_evas_drm_engine_func;
   ee->engine.data = edata;

   if (!ecore_drm2_vblank_supported(edata->dev))
     {
        ee->engine.func->fn_animator_register = NULL;
        ee->engine.func->fn_animator_unregister = NULL;
     }
   else
     {
        ee->engine.func->fn_animator_register = _drm_animator_register;
        ee->engine.func->fn_animator_unregister = _drm_animator_unregister;
     }

   /* FIXME */
   /* if (edata->device) ee->name = strdup(edata->device); */

   iface = _ecore_evas_drm_interface_new();
   if (gl)
     {
        /* 4 has the frame functions, which this canvas takes: not the ticks
         * and the targets, which only a canvas with no device has.  6 has
         * render_node_get */
        iface->base.version = 6;
#ifdef BUILD_ECORE_EVAS_GL_DRM
        iface->frame_callbacks_set = _drm_frame_callbacks_set;
#endif
        iface->render_node_get = _drm_render_node_get;
     }
   ee->engine.ifaces = eina_list_append(ee->engine.ifaces, iface);

   ee->x = ee->req.x = x;
   ee->y = ee->req.y = y;
   ee->w = ee->req.w = w;
   ee->h = ee->req.h = h;

   ee->prop.max.w = 32767;
   ee->prop.max.h = 32767;
   ee->prop.layer = 4;
   ee->prop.request_pos = 0;
   ee->prop.sticky = 0;
   ee->prop.withdrawn = EINA_TRUE;
   ee->alpha = EINA_FALSE;

   ee->can_async_render = !gl;
   if (getenv("ECORE_EVAS_FORCE_SYNC_RENDER"))
     ee->can_async_render = 0;

   if (!ecore_evas_evas_new(ee, w, h))
     {
        ERR("Can not create a Canvas.");
        goto eng_err;
     }

   evas_output_method_set(ee->evas, method);

   if (ee->can_async_render)
     evas_event_callback_add(ee->evas, EVAS_CALLBACK_RENDER_POST,
                             _drm_render_updates, ee);

#ifdef BUILD_ECORE_EVAS_GL_DRM
   if (gl)
     tinfo = _drm_gl_canvas_setup(ee, edata);
   else
#endif
     tinfo = _drm_canvas_setup(ee, edata);

   if (!tinfo)
     {
        ERR("evas_engine_info_get() for engine '%s' failed", ee->driver);
        goto eng_err;
     }

   if (!evas_engine_info_set(ee->evas, (Evas_Engine_Info *)tinfo))
     {
        ERR("evas_engine_info_set() for engine '%s' failed", ee->driver);
        goto eng_err;
     }

   ee->prop.window = ecore_drm2_output_crtc_get(edata->output);
   ecore_drm2_device_window_set(edata->dev, ee->prop.window);

   ecore_evas_data_set(ee, "device", edata->dev);

   ecore_evas_done(ee, EINA_FALSE);

   ecore_drm2_output_info_get(edata->output, NULL, NULL, &mw, &mh, NULL);

   ecore_drm2_device_calibrate(edata->dev, mw, mh);
   ecore_drm2_device_pointer_max_set(edata->dev, mw, mh);
   ecore_drm2_device_pointer_warp(edata->dev, mw / 2, mh / 2);

   /* setup vblank handler */
   memset(&edata->ctx, 0, sizeof(edata->ctx));
   edata->ctx.page_flip_handler = _cb_pageflip;

   edata->hdlr =
     ecore_main_fd_handler_add(ecore_drm2_device_fd_get(edata->dev),
                               ECORE_FD_READ, _cb_drm_event, ee,
                               NULL, NULL);

   canvases = eina_list_append(canvases, ee);
   return ee;

eng_err:
   ecore_evas_free(ee);
   return NULL;
}

EMODAPI Ecore_Evas *
ecore_evas_drm_new_internal(const char *device, unsigned int parent EINA_UNUSED, int x, int y, int w, int h)
{
   return _ecore_evas_new_internal(device, x, y, w, h, EINA_FALSE);
}

#ifdef BUILD_ECORE_EVAS_GL_DRM
EMODAPI Ecore_Evas *
ecore_evas_gl_drm_new_internal(const char *device, unsigned int parent EINA_UNUSED, int x, int y, int w, int h)
{
   static Eina_Bool tried = EINA_FALSE;

   /* We used to force-load libglapi so the GL dispatch symbols were visible
    * to the dlsym(RTLD_DEFAULT, "gl*") lookups gl_common does.  Mesa 25.1
    * folded libglapi into libgallium and stopped shipping it, so it being
    * missing is now the normal case and must not be fatal - libEGL brings
    * the dispatch in either way.  Still try it for older stacks where it
    * really is a separate object.
    * NB: dlerror() is not a reliable failure test here.  It also reports
    * errors left over from unrelated earlier dlopen()s, which is how this
    * turned into a silent "no GL for you" on every mesa >= 25.1 system. */
   if (!tried)
     {
        tried = EINA_TRUE;
        if (!dlopen("libglapi.so.0", RTLD_LAZY | RTLD_GLOBAL))
          DBG("libglapi.so.0 unavailable (expected on mesa >= 25.1): %s",
              dlerror());
     }

   return _ecore_evas_new_internal(device, x, y, w, h, EINA_TRUE);
}
#endif

#ifdef BUILD_ECORE_EVAS_GL_DRM

typedef struct _Ecore_Evas_Gl_Drm_Offscreen_Data Ecore_Evas_Gl_Drm_Offscreen_Data;
typedef struct _Ecore_Evas_Gl_Drm_Offscreen_Frame Ecore_Evas_Gl_Drm_Offscreen_Frame;
typedef struct _Ecore_Evas_Gl_Drm_Offscreen_Target Ecore_Evas_Gl_Drm_Offscreen_Target;
typedef struct _Ecore_Evas_Gl_Drm_Offscreen_Link Ecore_Evas_Gl_Drm_Offscreen_Link;

/* What the engine has as the data of its callbacks, and what the frames
 * know of the canvas. The engine outlives the canvas when something still
 * holds a reference on its Evas, and a frame held by the consumer always
 * does: both reach the canvas here, and find that it is gone when ee is
 * NULL. The references are the canvas and each frame. */
struct _Ecore_Evas_Gl_Drm_Offscreen_Link
{
   Ecore_Evas *ee;
   void (*engine_release)(Evas_Engine_GL_Drm_Frame *frame);
   unsigned int refs;
   /* The Evas did not start to be deleted: its engine is there to be
    * told that the canvas is not */
   Eina_Bool evas_alive : 1;
};

struct _Ecore_Evas_Gl_Drm_Offscreen_Data
{
   Evas_Engine_Info_GL_Drm *info;
   Ecore_Evas_Gl_Drm_Offscreen_Link *link;
   Evas *evas;
   Ecore_Evas_Gl_Drm_Frame_Cb frame_func;
   Ecore_Evas_Gl_Drm_Buffer_Free_Cb buffer_free_func;
   Ecore_Evas_Gl_Drm_Tick_Cb tick_begin;
   Ecore_Evas_Gl_Drm_Tick_Cb tick_end;
   const void *tick_data;
   /* Ticks the canvas when the consumer does not */
   Ecore_Timer *tick_timer;
   const void *frame_data;
   /* ecore_event_evas_init() worked, and is to be undone with the canvas */
   Eina_Bool input_events : 1;
   /* The buffers given to frame_func that buffer_free_func was not told
    * the end of yet, as uint64_t */
   Eina_Inarray *buffers_known;
   /* The modifiers asked for, which the engine reads again whenever it
    * makes its output again */
   uint64_t *modifiers;
   /* The size of the last frame given to frame_func */
   int frame_w, frame_h;
   /* The loop time of the last tick, which the render that follows it
    * carries if tick_unframed */
   double tick_time;
   /* What the next frame holds is not relative to the last one given to the
    * callback in use: it covers the canvas */
   Eina_Bool damage_whole : 1;
   /* The render was withheld for want of a buffer, and the canvas is kept
    * from asking for ticks again until one comes, with draw_block */
   Eina_Bool throttled : 1;
   /* The library asked for ticks, and has not said it is done */
   Eina_Bool ticking : 1;
   /* A tick came and the render it leads to was not tried yet */
   Eina_Bool tick_unframed : 1;
   /* The canvas is between the start and the end of a render of its own, the
    * delivery of its frames included: a render into a target does not nest in
    * it */
   Eina_Bool rendering : 1;
};

/* Made for each frame the engine delivers, and freed when the consumer
 * gives it back, whether or not the canvas is still there. */
struct _Ecore_Evas_Gl_Drm_Offscreen_Frame
{
   Ecore_Evas_Gl_Drm_Frame base;
   Ecore_Evas_Gl_Drm_Offscreen_Link *link;
   Evas_Engine_GL_Drm_Frame *engine_frame;
   /* The info goes with the canvas, so the function is kept apart */
   void (*engine_release)(Evas_Engine_GL_Drm_Frame *frame);
   Eina_Bool (*engine_dmabuf_get)(const Evas_Engine_GL_Drm_Frame *frame,
                                  Evas_Engine_GL_Drm_Dmabuf *dmabuf);
   Eina_Bool (*engine_pixels_read)(const Evas_Engine_GL_Drm_Frame *frame,
                                   int x, int y, int w, int h, void *pixels, int stride);
};

/* The engine draws on one node per process, and tells nodes apart by
 * descriptor: the canvases share one descriptor for the node. */
static struct
{
   dev_t rdev;
   int fd;
   unsigned int refs;
} _offscreen_node = { 0, -1, 0 };

/* libdrm is not linked in: ecore_drm2 dlopens it, so drmGetNodeTypeFromFd()
 * cannot be called from here.  DRM core names the device of every render
 * node renderD<minor> under the drm class of its GPU, whatever the driver,
 * and since Linux 6.12 a render node can have a minor above 191, so the
 * name is what tells the type, as it is for libdrm since 2.4.116. */
static Eina_Bool
_offscreen_node_is_render(const struct stat *st)
{
   char path[64], target[PATH_MAX];
   const char *name;
   ssize_t len;

   if (!S_ISCHR(st->st_mode)) return EINA_FALSE;

   snprintf(path, sizeof(path), "/sys/dev/char/%u:%u",
            major(st->st_rdev), minor(st->st_rdev));
   len = readlink(path, target, sizeof(target) - 1);
   if (len < 0) return EINA_FALSE;
   target[len] = 0;

   name = strrchr(target, '/');
   if ((!name) || (name - target < 4) || (strncmp(name - 4, "/drm/", 5)))
     return EINA_FALSE;
   return !strncmp(name + 1, "renderD", strlen("renderD"));
}

static int
_offscreen_node_ref(const char *path)
{
   struct stat st;
   int fd;

   fd = open(path, O_RDWR | O_CLOEXEC);
   if (fd < 0)
     {
        ERR("Could not open %s: %s", path, strerror(errno));
        return -1;
     }

   if (fstat(fd, &st) < 0)
     {
        ERR("Could not stat %s: %s", path, strerror(errno));
        close(fd);
        return -1;
     }

   if (!_offscreen_node_is_render(&st))
     {
        ERR("%s is not a DRM render node", path);
        close(fd);
        return -1;
     }

   if (!_offscreen_node.refs)
     {
        _offscreen_node.rdev = st.st_rdev;
        _offscreen_node.fd = fd;
     }
   else
     {
        close(fd);
        if (st.st_rdev != _offscreen_node.rdev)
          {
             ERR("A canvas already draws on another node than %s", path);
             return -1;
          }
     }

   _offscreen_node.refs++;
   return _offscreen_node.fd;
}

static void
_offscreen_node_unref(void)
{
   if (--_offscreen_node.refs) return;

   close(_offscreen_node.fd);
   _offscreen_node.fd = -1;
}

static const Ecore_Evas_Engine_Func _ecore_evas_gl_drm_offscreen_engine_func;

/* What the consumer of the frames of a canvas is kept in: the data of the
 * canvas with no device, and what a canvas of a device made when it got a
 * consumer. NULL for a canvas of a device that never had one. */
static Ecore_Evas_Gl_Drm_Offscreen_Data *
_frames_data_get(const Ecore_Evas *ee)
{
   Ecore_Evas_Engine_Drm_Data *edata;

   if (ee->engine.func == &_ecore_evas_gl_drm_offscreen_engine_func)
     return ee->engine.data;

   edata = ee->engine.data;
   return edata->frames;
}

static void
_offscreen_unthrottle(Ecore_Evas *ee)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = _frames_data_get(ee);

   if ((!odata) || (!odata->throttled)) return;

   odata->throttled = EINA_FALSE;
   ee->draw_block = EINA_FALSE;
}

static void
_offscreen_link_unref(Ecore_Evas_Gl_Drm_Offscreen_Link *link)
{
   if (--link->refs) return;

   free(link);
}

static void
_offscreen_evas_del_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Ecore_Evas_Gl_Drm_Offscreen_Link *link = data;

   link->evas_alive = EINA_FALSE;
}

static void
_offscreen_frame_release(Ecore_Evas_Gl_Drm_Frame *released)
{
   Ecore_Evas_Gl_Drm_Offscreen_Frame *frame =
     (Ecore_Evas_Gl_Drm_Offscreen_Frame *)released;
   Ecore_Evas_Gl_Drm_Offscreen_Link *link = frame->link;

   frame->engine_release(frame->engine_frame);
   free(frame);
   if (link->ee) _offscreen_unthrottle(link->ee);
   _offscreen_link_unref(link);
}

static Eina_Bool
_offscreen_frame_dmabuf_get(const Ecore_Evas_Gl_Drm_Frame *exported,
                            Ecore_Evas_Gl_Drm_Dmabuf *dmabuf)
{
   const Ecore_Evas_Gl_Drm_Offscreen_Frame *frame =
     (const Ecore_Evas_Gl_Drm_Offscreen_Frame *)exported;
   Evas_Engine_GL_Drm_Dmabuf engine_dmabuf;
   int i;

   /* The buffer may be alive, if the Evas is: the canvas was freed */
   if (!frame->link->ee) return EINA_FALSE;

   if (!frame->engine_dmabuf_get(frame->engine_frame, &engine_dmabuf))
     return EINA_FALSE;

   dmabuf->modifier = engine_dmabuf.modifier;
   dmabuf->format = engine_dmabuf.format;
   dmabuf->w = engine_dmabuf.w;
   dmabuf->h = engine_dmabuf.h;
   dmabuf->plane_count = engine_dmabuf.plane_count;
   for (i = 0; i < 4; i++)
     {
        dmabuf->fd[i] = engine_dmabuf.fd[i];
        dmabuf->stride[i] = engine_dmabuf.stride[i];
        dmabuf->offset[i] = engine_dmabuf.offset[i];
     }

   return EINA_TRUE;
}

static Eina_Bool
_offscreen_frame_pixels_read(const Ecore_Evas_Gl_Drm_Frame *exported, int x, int y, int w, int h,
                             void *pixels, int stride)
{
   const Ecore_Evas_Gl_Drm_Offscreen_Frame *frame =
     (const Ecore_Evas_Gl_Drm_Offscreen_Frame *)exported;

   /* The buffer may be alive, if the Evas is: the canvas was freed */
   if (!frame->link->ee) return EINA_FALSE;

   return frame->engine_pixels_read(frame->engine_frame, x, y, w, h, pixels, stride);
}

static int
_offscreen_buffer_find(const Ecore_Evas_Gl_Drm_Offscreen_Data *odata, uint64_t id)
{
   unsigned int i, count;

   if (!odata->buffers_known) return -1;

   count = eina_inarray_count(odata->buffers_known);
   for (i = 0; i < count; i++)
     {
        if (*(uint64_t *)eina_inarray_nth(odata->buffers_known, i) == id)
          return i;
     }
   return -1;
}

static Eina_Bool
_offscreen_buffer_know(Ecore_Evas_Gl_Drm_Offscreen_Data *odata, uint64_t id)
{
   if (_offscreen_buffer_find(odata, id) >= 0) return EINA_TRUE;

   if (!odata->buffers_known)
     {
        odata->buffers_known = eina_inarray_new(sizeof(uint64_t), 8);
        if (!odata->buffers_known) return EINA_FALSE;
     }

   return eina_inarray_push(odata->buffers_known, &id) >= 0;
}

/* The engine tells of every buffer it gave to a frame, to whichever
 * consumer the frames went to. Only the ones the current consumer got a
 * frame of are told on. */
static void
_offscreen_buffer_free_cb(void *data, uint64_t id)
{
   Ecore_Evas_Gl_Drm_Offscreen_Link *link = data;
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata;
   int known;

   /* The consumer was told when the canvas was freed */
   if (!link->ee) return;

   odata = _frames_data_get(link->ee);
   known = _offscreen_buffer_find(odata, id);
   if (known < 0) return;

   eina_inarray_remove_at(odata->buffers_known, known);
   odata->buffer_free_func((void *)odata->frame_data, id);
}

/* The consumer that goes away is not told of the end of the buffers later:
 * it is told now, so that it has dropped all it kept for them. */
static void
_offscreen_buffers_forget(Ecore_Evas_Gl_Drm_Offscreen_Data *odata)
{
   unsigned int count;

   if (!odata->buffers_known) return;

   while ((count = eina_inarray_count(odata->buffers_known)))
     {
        uint64_t id = *(uint64_t *)eina_inarray_nth(odata->buffers_known, count - 1);

        eina_inarray_pop(odata->buffers_known);
        odata->buffer_free_func((void *)odata->frame_data, id);
     }
}

static void
_offscreen_frame_cb(void *data, Evas_Engine_GL_Drm_Frame *engine_frame,
                    const Eina_Rectangle *damage, unsigned int damage_count)
{
   Ecore_Evas_Gl_Drm_Offscreen_Link *link = data;
   Ecore_Evas *ee = link->ee;
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata;
   Ecore_Evas_Gl_Drm_Offscreen_Frame *frame;
   Eina_Rectangle whole;

   if (!ee)
     {
        link->engine_release(engine_frame);
        return;
     }

   odata = _frames_data_get(ee);

   /* Before anything can fail: fn_prepare must see the size of the surface
    * that drew this frame. */
   odata->frame_w = engine_frame->w;
   odata->frame_h = engine_frame->h;

   frame = malloc(sizeof(Ecore_Evas_Gl_Drm_Offscreen_Frame));
   if (!frame)
     {
        ERR("Could not allocate a frame");
        odata->info->func.frame_release(engine_frame);
        odata->damage_whole = EINA_TRUE;
        return;
     }

   if ((odata->buffer_free_func) && (!_offscreen_buffer_know(odata, engine_frame->id)))
     {
        ERR("Could not keep the buffer of a frame");
        odata->info->func.frame_release(engine_frame);
        free(frame);
        odata->damage_whole = EINA_TRUE;
        return;
     }

   frame->link = link;
   link->refs++;
   frame->base.release = _offscreen_frame_release;
   frame->base.dmabuf_get = _offscreen_frame_dmabuf_get;
   frame->base.pixels_read = _offscreen_frame_pixels_read;
   frame->base.buffer_id = engine_frame->id;
   if (odata->tick_unframed)
     {
        frame->base.time = odata->tick_time;
     }
   else
     frame->base.time = ecore_time_get();
   frame->base.w = engine_frame->w;
   frame->base.h = engine_frame->h;
   frame->engine_frame = engine_frame;
   frame->engine_release = odata->info->func.frame_release;
   frame->engine_dmabuf_get = odata->info->func.frame_dmabuf_get;
   frame->engine_pixels_read = odata->info->func.frame_pixels_read;

   if (odata->damage_whole)
     {
        EINA_RECTANGLE_SET(&whole, 0, 0, engine_frame->w, engine_frame->h);
        damage = &whole;
        damage_count = 1;
        odata->damage_whole = EINA_FALSE;
     }

   odata->frame_func((void *)odata->frame_data, ee, &frame->base,
                     damage, damage_count);
}

static void
_offscreen_frame_callbacks_set(Ecore_Evas *ee,
                               Ecore_Evas_Gl_Drm_Frame_Cb frame_func,
                               Ecore_Evas_Gl_Drm_Buffer_Free_Cb buffer_free_func,
                               const void *data)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = _frames_data_get(ee);

   _offscreen_buffers_forget(odata);

   odata->frame_func = frame_func;
   odata->buffer_free_func = buffer_free_func;
   odata->frame_data = data;
   odata->damage_whole = EINA_TRUE;
   odata->info->frame.func = frame_func ? _offscreen_frame_cb : NULL;
   odata->info->frame.buffer_free = buffer_free_func ? _offscreen_buffer_free_cb : NULL;
   odata->info->frame.data = odata->link;
}

/* Renders only when the engine has a buffer to draw in, so that no render
 * is skipped and what changed meanwhile stays to be drawn: evas keeps the
 * damage of a render that did not start, and renders again when the main
 * loop is idle after the consumer released a frame. */
static Eina_Bool
_offscreen_prepare(Ecore_Evas *ee)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = _frames_data_get(ee);

   /* The engine learns of a resize with the render that follows it, and the
    * surface it makes then has all its buffers free, whatever the consumer
    * holds of the old one. */
   if ((ee->w != odata->frame_w) || (ee->h != odata->frame_h)) return EINA_TRUE;

   if (odata->info->func.frame_buffer_available(odata->info)) return EINA_TRUE;

   /* The change that waits is still there. Left to the library, it would ask
    * for a tick at each wake up of the main loop, to drop it each time:
    * nothing is asked for until the consumer gives a frame back, or the
    * canvas is resized. */
   odata->throttled = EINA_TRUE;
   ee->draw_block = EINA_TRUE;
   return EINA_FALSE;
}

/* Made for each target, and freed by the consumer whether or not the canvas
 * is still there. */
struct _Ecore_Evas_Gl_Drm_Offscreen_Target
{
   Ecore_Evas_Gl_Drm_Target base;
   Evas_Engine_GL_Drm_Target *engine_target;
   /* The info goes with the canvas, so the function is kept apart */
   void (*engine_free)(Evas_Engine_GL_Drm_Target *target);
};

static void
_offscreen_target_free(Ecore_Evas_Gl_Drm_Target *exported)
{
   Ecore_Evas_Gl_Drm_Offscreen_Target *target = (Ecore_Evas_Gl_Drm_Offscreen_Target *)exported;

   target->engine_free(target->engine_target);
   free(target);
}

static Ecore_Evas_Gl_Drm_Target *
_offscreen_target_new(Ecore_Evas *ee, const Ecore_Evas_Gl_Drm_Dmabuf *dmabuf)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;
   Ecore_Evas_Gl_Drm_Offscreen_Target *target;
   Evas_Engine_GL_Drm_Dmabuf engine_dmabuf;
   int i;

   if (dmabuf->plane_count > 4) return NULL;

   engine_dmabuf.modifier = dmabuf->modifier;
   engine_dmabuf.format = dmabuf->format;
   engine_dmabuf.w = dmabuf->w;
   engine_dmabuf.h = dmabuf->h;
   engine_dmabuf.plane_count = dmabuf->plane_count;
   for (i = 0; i < 4; i++)
     {
        engine_dmabuf.fd[i] = dmabuf->fd[i];
        engine_dmabuf.stride[i] = dmabuf->stride[i];
        engine_dmabuf.offset[i] = dmabuf->offset[i];
     }

   target = calloc(1, sizeof(Ecore_Evas_Gl_Drm_Offscreen_Target));
   if (!target) return NULL;

   target->engine_target = odata->info->func.target_new(odata->info, &engine_dmabuf);
   if (!target->engine_target)
     {
        free(target);
        return NULL;
     }

   target->base.free = _offscreen_target_free;
   target->base.w = target->engine_target->w;
   target->base.h = target->engine_target->h;
   target->engine_free = odata->info->func.target_free;
   return &target->base;
}

static void
_offscreen_render_pre_cb(void *data, Evas *evas EINA_UNUSED,
                         void *event_info EINA_UNUSED)
{
   Ecore_Evas *ee = data;
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   odata->rendering = EINA_TRUE;
}

/* After the callbacks of the application and of ecore_evas (fn_post_render):
 * evas does not render from inside RENDER_POST either */
static void
_offscreen_render_post_cb(void *data, Evas *evas EINA_UNUSED,
                          void *event_info EINA_UNUSED)
{
   Ecore_Evas *ee = data;
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   odata->rendering = EINA_FALSE;
}

static Eina_Bool
_offscreen_render_into(Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Target *exported,
                       const Eina_Rectangle *stale, unsigned int stale_count)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;
   Ecore_Evas_Gl_Drm_Offscreen_Target *target = (Ecore_Evas_Gl_Drm_Offscreen_Target *)exported;
   Eina_List *updates;
   unsigned int i;

   /* The render under way is the canvas's, and evas does not render a canvas
    * from inside its own render */
   if (odata->rendering) return EINA_FALSE;

   /* The canvas as it is now: the engine learns of a resize with the render */
   if ((target->base.w != ee->w) || (target->base.h != ee->h)) return EINA_FALSE;

   if (!odata->info->func.target_render_begin(odata->info, target->engine_target))
     return EINA_FALSE;

   for (i = 0; i < stale_count; i++)
     {
        /* In 64 bits, as a rectangle may end past what an int holds */
        int64_t x1 = MAX((int64_t)stale[i].x, 0);
        int64_t y1 = MAX((int64_t)stale[i].y, 0);
        int64_t x2 = MIN((int64_t)stale[i].x + stale[i].w, (int64_t)ee->w);
        int64_t y2 = MIN((int64_t)stale[i].y + stale[i].h, (int64_t)ee->h);

        if ((stale[i].w < 1) || (stale[i].h < 1) || (x2 <= x1) || (y2 <= y1))
          continue;

        evas_damage_rectangle_add(ee->evas, x1, y1, x2 - x1, y2 - y1);
     }

   updates = evas_render_updates(ee->evas);
   evas_render_updates_free(updates);
   if (odata->info->func.target_render_end(odata->info)) return EINA_TRUE;

   /* The output was replaced meanwhile: what the render drew, and the changes
    * it took, went to the buffers of the new output and not to the target */
   evas_damage_rectangle_add(ee->evas, 0, 0, ee->w, ee->h);
   return EINA_FALSE;
}

static Eina_Bool
_offscreen_target_modifiers_get(const Ecore_Evas *ee, unsigned int format,
                                uint64_t **modifiers, unsigned int *count)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   return odata->info->func.target_modifiers_get(odata->info, format, modifiers, count);
}

static Eina_Bool
_offscreen_node_get(const Ecore_Evas *ee EINA_UNUSED, dev_t *node)
{
   *node = _offscreen_node.rdev;
   return EINA_TRUE;
}

static void
_offscreen_resize(Ecore_Evas *ee, int w, int h)
{
   _drm_resize(ee, w, h);
   _offscreen_unthrottle(ee);
}

static void
_offscreen_move_resize(Ecore_Evas *ee, int x, int y, int w, int h)
{
   _drm_move_resize(ee, x, y, w, h);
   _offscreen_unthrottle(ee);
}

static void
_offscreen_tick_run(Ecore_Evas *ee, double loop_time)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   odata->tick_time = loop_time;
   odata->tick_unframed = EINA_TRUE;
   ecore_evas_animator_tick(ee, NULL, loop_time);
}

static Eina_Bool
_offscreen_tick_timer_cb(void *data)
{
   _offscreen_tick_run(data, ecore_loop_time_get());

   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool
_offscreen_tick_consumer_driven(const Ecore_Evas_Gl_Drm_Offscreen_Data *odata)
{
   return (odata->tick_begin) || (odata->tick_end);
}

static void
_offscreen_tick_start(Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Offscreen_Data *odata)
{
   if (!_offscreen_tick_consumer_driven(odata))
     {
        odata->tick_timer = ecore_timer_add(ecore_animator_frametime_get(),
                                            _offscreen_tick_timer_cb, ee);
        return;
     }

   if (odata->tick_begin) odata->tick_begin((void *)odata->tick_data, ee);
}

static void
_offscreen_tick_stop(Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Offscreen_Data *odata)
{
   if (!_offscreen_tick_consumer_driven(odata))
     {
        if (odata->tick_timer) ecore_timer_del(odata->tick_timer);
        odata->tick_timer = NULL;
        return;
     }

   if (odata->tick_end) odata->tick_end((void *)odata->tick_data, ee);
}

static void
_offscreen_animator_register(Ecore_Evas *ee)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   if (odata->ticking) return;

   odata->ticking = EINA_TRUE;
   _offscreen_tick_start(ee, odata);
}

static void
_offscreen_animator_unregister(Ecore_Evas *ee)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   if (!odata->ticking) return;

   odata->ticking = EINA_FALSE;
   _offscreen_tick_stop(ee, odata);
}

/* The consumer that leaves is told that the canvas does not want ticks
 * before the one that comes is told that it does. */
static void
_offscreen_tick_callbacks_set(Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Tick_Cb begin,
                              Ecore_Evas_Gl_Drm_Tick_Cb end, const void *data)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   if (odata->ticking) _offscreen_tick_stop(ee, odata);

   odata->tick_begin = begin;
   odata->tick_end = end;
   odata->tick_data = data;

   if (odata->ticking) _offscreen_tick_start(ee, odata);
}

static void
_offscreen_tick(Ecore_Evas *ee, double loop_time)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   if ((!odata->ticking) || (!_offscreen_tick_consumer_driven(odata))) return;

   _offscreen_tick_run(ee, loop_time);
}

/* Called by the main loop after each render it tried, whether or not it
 * drew: the tick it followed has had its render, and a later frame, such as
 * the one of a change that no tick led to, must not carry its time. */
static void
_offscreen_evas_changed(Ecore_Evas *ee, Eina_Bool changed EINA_UNUSED)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;

   odata->tick_unframed = EINA_FALSE;
}

/* The canvas goes: what it kept for the consumer of its frames goes too, and
 * the frames that the consumer still holds are no more of a canvas. */
static void
_frames_free(Ecore_Evas_Gl_Drm_Offscreen_Data *odata)
{
   /* The Evas told of the buffers it destroyed, as it was freed with the
    * canvas; if something still holds it, the buffers are told of now. */
   odata->link->ee = NULL;
   _offscreen_buffers_forget(odata);
   if (odata->link->evas_alive)
     {
        /* It goes on without the canvas, and nothing is there to tell */
        efl_event_callback_del(odata->evas, EFL_EVENT_DEL,
                               _offscreen_evas_del_cb, odata->link);
        odata->info->frame.func = NULL;
        odata->info->frame.buffer_free = NULL;
        odata->info->frame.data = NULL;
     }
   _offscreen_link_unref(odata->link);
   if (odata->buffers_known) eina_inarray_free(odata->buffers_known);
   free(odata->modifiers);
   free(odata);
}

static void
_offscreen_free(Ecore_Evas *ee)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata = ee->engine.data;
   Eina_Bool input_events = odata->input_events;

   /* ecore_evas_input_event_register() adds an entry for the window every time
    * it is called, and a consumer written for ecore_evas_buffer_new() calls it
    * again: none may outlive the canvas */
   if (input_events)
     while (ecore_event_window_match(ee->prop.window))
       ecore_event_window_unregister(ee->prop.window);

   if (odata->link->evas_alive)
     {
        /* Their data is the canvas, which goes with this call */
        evas_event_callback_del_full(odata->evas, EVAS_CALLBACK_RENDER_PRE,
                                     _offscreen_render_pre_cb, ee);
        evas_event_callback_del_full(odata->evas, EVAS_CALLBACK_RENDER_POST,
                                     _offscreen_render_post_cb, ee);
     }
   _frames_free(odata);
   ee->engine.data = NULL;
   _offscreen_node_unref();
   if (input_events) ecore_event_evas_shutdown();
}

static void
_offscreen_show(Ecore_Evas *ee)
{
   if (ee->visible) return;

   ee->should_be_visible = 1;
   ee->visible = 1;
   evas_damage_rectangle_add(ee->evas, 0, 0, ee->w, ee->h);
   if (ee->func.fn_show) ee->func.fn_show(ee);
}

static void
_offscreen_hide(Ecore_Evas *ee)
{
   if (!ee->visible) return;

   ee->visible = 0;
   ee->should_be_visible = 0;
   if (ee->func.fn_hide) ee->func.fn_hide(ee);
}

static void
_offscreen_rotation_set(Ecore_Evas *ee, int rotation, int resize EINA_UNUSED)
{
   if (ee->rotation == rotation) return;

   ERR("A canvas with no DRM device cannot be rotated");
}

static void
_offscreen_fullscreen_set(Ecore_Evas *ee EINA_UNUSED, Eina_Bool on)
{
   if (on) ERR("A canvas with no screen cannot be fullscreen");
}

static void
_offscreen_screen_geometry_get(const Ecore_Evas *ee, int *x, int *y, int *w, int *h)
{
   if (x) *x = ee->x;
   if (y) *y = ee->y;
   if (w) *w = ee->w;
   if (h) *h = ee->h;
}

static void
_offscreen_pointer_xy_get(const Ecore_Evas *ee, Evas_Coord *x, Evas_Coord *y)
{
   evas_pointer_canvas_xy_get(ee->evas, x, y);
}

/* The gl_drm engine leaves the input devices of a canvas to the code that
 * owns the real input devices (elput), and a canvas with no output has
 * none. Give it the default ones that a canvas of ecore_evas_buffer_new()
 * has, so that events can be fed to it. Evas makes the first seat, mouse
 * and keyboard added the defaults. */
static Eina_Bool
_offscreen_input_setup(Ecore_Evas *ee)
{
   Evas_Device *seat;

   seat = evas_device_add_full(ee->evas, "default", "The default seat", NULL,
                               NULL, EVAS_DEVICE_CLASS_SEAT,
                               EVAS_DEVICE_SUBCLASS_NONE);
   if (!seat) return EINA_FALSE;
   evas_device_seat_id_set(seat, 1);
   if (!evas_device_add_full(ee->evas, "Mouse", "The default mouse", seat, NULL,
                             EVAS_DEVICE_CLASS_MOUSE, EVAS_DEVICE_SUBCLASS_NONE))
     return EINA_FALSE;
   if (!evas_device_add_full(ee->evas, "Keyboard", "The default keyboard", seat,
                             NULL, EVAS_DEVICE_CLASS_KEYBOARD,
                             EVAS_DEVICE_SUBCLASS_NONE))
     return EINA_FALSE;

   evas_key_modifier_add(ee->evas, "Shift");
   evas_key_modifier_add(ee->evas, "Control");
   evas_key_modifier_add(ee->evas, "Alt");
   evas_key_modifier_add(ee->evas, "Meta");
   evas_key_modifier_add(ee->evas, "Hyper");
   evas_key_modifier_add(ee->evas, "Super");
   evas_key_lock_add(ee->evas, "Caps_Lock");
   evas_key_lock_add(ee->evas, "Num_Lock");
   evas_key_lock_add(ee->evas, "Scroll_Lock");

   return EINA_TRUE;
}

/* As the canvas of ecore_evas_buffer_new() does: the pointer moves when the
 * Ecore event for the window of the canvas is dispatched, as it does for
 * every consumer that listens to ECORE_EVENT_MOUSE_MOVE. */
static Eina_Bool
_offscreen_pointer_warp(const Ecore_Evas *ee, Evas_Coord x, Evas_Coord y)
{
   Ecore_Event_Mouse_Move *ev;

   if (ee->ignore_events) return EINA_TRUE;

   ev = calloc(1, sizeof(Ecore_Event_Mouse_Move));
   EINA_SAFETY_ON_NULL_RETURN_VAL(ev, EINA_FALSE);

   ev->window = ee->prop.window;
   ev->event_window = ee->prop.window;
   ev->root_window = ee->prop.window;
   ev->timestamp = (unsigned int)((unsigned long long)(ecore_time_get() * 1000.0) & 0xffffffff);
   ev->same_screen = 1;

   ev->x = x;
   ev->y = y;
   ev->root.x = x;
   ev->root.y = y;

   {
      const char *mods[] = { "Shift", "Control", "Alt", "Super", NULL };
      int modifiers[] = { ECORE_EVENT_MODIFIER_SHIFT, ECORE_EVENT_MODIFIER_CTRL,
                          ECORE_EVENT_MODIFIER_ALT, ECORE_EVENT_MODIFIER_WIN, 0 };
      int i;

      for (i = 0; mods[i]; i++)
        if (evas_key_modifier_is_set(evas_key_modifier_get(ee->evas), mods[i]))
          ev->modifiers |= modifiers[i];
   }

   ev->multi.radius = 1;
   ev->multi.radius_x = 1;
   ev->multi.radius_y = 1;
   ev->multi.pressure = 1.0;
   ev->multi.angle = 0.0;
   ev->multi.x = ev->x;
   ev->multi.y = ev->y;
   ev->multi.root.x = ev->x;
   ev->multi.root.y = ev->y;

   ecore_event_add(ECORE_EVENT_MOUSE_MOVE, ev, NULL, NULL);
   return EINA_TRUE;
}

/* The canvas of a device gets the consumer of its frames when the first is
 * set. It is the data of the canvas with no device, of which only what the
 * frames need is used: the buffer is drawn in, and presented, by the
 * canvas as ever. */
static Ecore_Evas_Gl_Drm_Offscreen_Data *
_drm_frames_new(Ecore_Evas *ee, Ecore_Evas_Engine_Drm_Data *edata)
{
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata;
   Ecore_Evas_Gl_Drm_Offscreen_Link *link;
   Evas_Engine_Info_GL_Drm *einfo;

   einfo = (Evas_Engine_Info_GL_Drm *)evas_engine_info_get(ee->evas);
   if (!einfo) return NULL;

   odata = calloc(1, sizeof(Ecore_Evas_Gl_Drm_Offscreen_Data));
   link = calloc(1, sizeof(Ecore_Evas_Gl_Drm_Offscreen_Link));
   if ((!odata) || (!link))
     {
        free(odata);
        free(link);
        return NULL;
     }

   link->ee = ee;
   link->refs = 1;
   link->evas_alive = EINA_TRUE;
   link->engine_release = einfo->func.frame_release;
   odata->link = link;
   odata->evas = ee->evas;
   odata->info = einfo;
   efl_event_callback_add(ee->evas, EFL_EVENT_DEL, _offscreen_evas_del_cb, link);
   edata->frames = odata;
   return odata;
}

static void
_drm_frame_callbacks_set(Ecore_Evas *ee, Ecore_Evas_Gl_Drm_Frame_Cb frame_func,
                         Ecore_Evas_Gl_Drm_Buffer_Free_Cb buffer_free_func,
                         const void *data)
{
   Ecore_Evas_Engine_Drm_Data *edata = ee->engine.data;

   if (!edata->frames)
     {
        if (!frame_func) return;
        if (!_drm_frames_new(ee, edata))
          {
             ERR("Could not make what gives the frames of the canvas");
             return;
          }
     }

   _offscreen_frame_callbacks_set(ee, frame_func, buffer_free_func, data);
}

/* Renders only when the engine has a buffer to draw in, as the canvas with no
 * device does.  It asks whenever the canvas ever had a consumer, as frames
 * may still be held after the callbacks are unset; the engine answers TRUE
 * while none is, so a canvas that holds nothing never waits. */
static Eina_Bool
_drm_prepare(Ecore_Evas *ee)
{
   Ecore_Evas_Engine_Drm_Data *edata = ee->engine.data;

   if (!edata->frames) return EINA_TRUE;

   return _offscreen_prepare(ee);
}

static void
_drm_frames_unthrottle(Ecore_Evas *ee)
{
   _offscreen_unthrottle(ee);
}

static void
_drm_frames_free(Ecore_Evas *ee)
{
   Ecore_Evas_Engine_Drm_Data *edata = ee->engine.data;

   if (!edata->frames) return;

   _frames_free(edata->frames);
   edata->frames = NULL;
}

static const Ecore_Evas_Engine_Func _ecore_evas_gl_drm_offscreen_engine_func =
{
   .fn_free = _offscreen_free,
   .fn_evas_changed = _offscreen_evas_changed,
   .fn_move = _drm_move,
   .fn_resize = _offscreen_resize,
   .fn_move_resize = _offscreen_move_resize,
   .fn_rotation_set = _offscreen_rotation_set,
   .fn_show = _offscreen_show,
   .fn_hide = _offscreen_hide,
   .fn_title_set = _drm_title_set,
   .fn_name_class_set = _drm_name_class_set,
   .fn_size_min_set = _drm_size_min_set,
   .fn_size_max_set = _drm_size_max_set,
   .fn_size_base_set = _drm_size_base_set,
   .fn_size_step_set = _drm_size_step_set,
   .fn_fullscreen_set = _offscreen_fullscreen_set,
   .fn_ignore_events_set = _drm_ignore_events_set,
   .fn_aspect_set = _drm_aspect_set,
   .fn_screen_geometry_get = _offscreen_screen_geometry_get,
   .fn_pointer_xy_get = _offscreen_pointer_xy_get,
   .fn_pointer_warp = _offscreen_pointer_warp,
   .fn_prepare = _offscreen_prepare,
   .fn_animator_register = _offscreen_animator_register,
   .fn_animator_unregister = _offscreen_animator_unregister,
};

EMODAPI Ecore_Evas *
ecore_evas_gl_drm_offscreen_new_internal(const char *render_node, int w, int h,
                                         const uint64_t *modifiers,
                                         unsigned int modifier_count)
{
   Ecore_Evas *ee;
   Ecore_Evas_Interface_Drm *iface;
   Ecore_Evas_Gl_Drm_Offscreen_Data *odata;
   Evas_Engine_Info_GL_Drm *einfo;
   Ecore_Evas_Gl_Drm_Offscreen_Link *link;
   int method, fd;

   method = evas_render_method_lookup("gl_drm");
   if (!method)
     {
        ERR("Evas engine 'gl_drm' is unavailable");
        return NULL;
     }

   if (w < 1) w = 1;
   if (h < 1) h = 1;

   fd = _offscreen_node_ref(render_node);
   if (fd < 0) return NULL;

   ee = calloc(1, sizeof(Ecore_Evas));
   odata = calloc(1, sizeof(Ecore_Evas_Gl_Drm_Offscreen_Data));
   link = calloc(1, sizeof(Ecore_Evas_Gl_Drm_Offscreen_Link));
   if ((!ee) || (!odata) || (!link))
     {
        free(link);
        free(odata);
        free(ee);
        _offscreen_node_unref();
        return NULL;
     }

   if (modifier_count)
     {
        odata->modifiers = malloc(sizeof(uint64_t) * modifier_count);
        if (!odata->modifiers)
          {
             free(link);
             free(odata);
             free(ee);
             _offscreen_node_unref();
             return NULL;
          }
        memcpy(odata->modifiers, modifiers, sizeof(uint64_t) * modifier_count);
     }

   ECORE_MAGIC_SET(ee, ECORE_MAGIC_EVAS);

   /* No native window to name the canvas in its events: its own address is
    * an identifier that no other canvas has, and that is not 0, which every
    * canvas of ecore_evas_buffer_new() has. Set before anything can fail:
    * freeing the canvas unregisters it. */
   ee->prop.window = (Ecore_Window)(uintptr_t)ee;

   ee->driver = "gl_drm";
   ee->engine.func = (Ecore_Evas_Engine_Func *)&_ecore_evas_gl_drm_offscreen_engine_func;
   ee->engine.data = odata;
   link->ee = ee;
   link->refs = 1;
   odata->link = link;
   /* What delivers the Ecore events to a registered window; undone with the
    * canvas, by _offscreen_free() */
   if (!ecore_event_evas_init())
     {
        ERR("Can not start the delivery of input events.");
        goto eng_err;
     }
   odata->input_events = EINA_TRUE;
   /* The ticks of this canvas are its own, and not those of the animators
    * of the process */
   ee->animator_tick_local = 1;

   iface = _ecore_evas_drm_interface_new();
   if (!iface) goto eng_err;
   /* 3 has the functions of a canvas with no device, 4 the time of a frame,
    * 5 the targets, 6 render_node_get, which this canvas leaves NULL */
   iface->base.version = 6;
   iface->frame_callbacks_set = _offscreen_frame_callbacks_set;
   iface->tick_callbacks_set = _offscreen_tick_callbacks_set;
   iface->tick = _offscreen_tick;
   iface->target_new = _offscreen_target_new;
   iface->render_into = _offscreen_render_into;
   iface->target_modifiers_get = _offscreen_target_modifiers_get;
   iface->node_get = _offscreen_node_get;
   ee->engine.ifaces = eina_list_append(ee->engine.ifaces, iface);

   ee->w = ee->req.w = w;
   ee->h = ee->req.h = h;

   ee->prop.max.w = 32767;
   ee->prop.max.h = 32767;
   ee->prop.layer = 4;

   if (!ecore_evas_evas_new(ee, w, h))
     {
        ERR("Can not create a Canvas.");
        goto eng_err;
     }

   odata->evas = ee->evas;
   /* The guard is the first to know of a render and the last to forget it,
    * whatever priority the callbacks of the application have. Callbacks of
    * one priority run newest first, so one added later at SHRT_MIN still
    * runs before the pre callback. */
   evas_event_callback_priority_add(ee->evas, EVAS_CALLBACK_RENDER_PRE,
                                    SHRT_MIN, _offscreen_render_pre_cb, ee);
   evas_event_callback_priority_add(ee->evas, EVAS_CALLBACK_RENDER_POST,
                                    SHRT_MAX, _offscreen_render_post_cb, ee);
   efl_event_callback_add(ee->evas, EFL_EVENT_DEL, _offscreen_evas_del_cb, link);
   link->evas_alive = EINA_TRUE;

   evas_output_method_set(ee->evas, method);

   einfo = (Evas_Engine_Info_GL_Drm *)evas_engine_info_get(ee->evas);
   if (!einfo)
     {
        ERR("evas_engine_info_get() for engine '%s' failed", ee->driver);
        goto eng_err;
     }

   einfo->info.fd = fd;
   einfo->info.format = DRM_FORMAT_XRGB8888;
   einfo->info.modifiers = odata->modifiers;
   einfo->info.modifier_count = modifier_count;
   if (!evas_engine_info_set(ee->evas, (Evas_Engine_Info *)einfo))
     {
        ERR("evas_engine_info_set() for engine '%s' failed", ee->driver);
        goto eng_err;
     }
   odata->info = einfo;
   link->engine_release = einfo->func.frame_release;

   if (!_offscreen_input_setup(ee))
     {
        ERR("Can not create the input devices of the canvas.");
        goto eng_err;
     }

   /* Registered for input as ecore_evas_buffer_new() does it */
   ecore_evas_done(ee, EINA_TRUE);
   _ecore_evas_focus_device_set(ee, NULL, EINA_TRUE);
   return ee;

eng_err:
   ecore_evas_free(ee);
   return NULL;
}

#endif

/* what ecore_evas looks up in this module: a static binary has no dynamic
 * symbol table to find them in */
#ifdef BUILD_ECORE_EVAS_GL_DRM
# define ECORE_EVAS_DRM_GL_SYMBOLS \
   , EINA_MODULE_BUILTIN_SYMBOL(ecore_evas_gl_drm_new_internal) \
   , EINA_MODULE_BUILTIN_SYMBOL(ecore_evas_gl_drm_offscreen_new_internal)
#else
# define ECORE_EVAS_DRM_GL_SYMBOLS
#endif

EINA_MODULE_BUILTIN_SYMBOLS(EINA_MODULE_BUILTIN_SYMBOL(ecore_evas_drm_new_internal)
                            ECORE_EVAS_DRM_GL_SYMBOLS);
