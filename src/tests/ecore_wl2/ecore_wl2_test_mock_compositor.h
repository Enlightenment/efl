#ifndef ECORE_WL2_TEST_MOCK_COMPOSITOR_H
# define ECORE_WL2_TEST_MOCK_COMPOSITOR_H

/* A compositor just big enough for an ecore_wl2 client, run in the process
 * of the test and driven by its main loop: wl_compositor, wl_shm, xdg_wm_base,
 * a wl_seat with a pointer, a keyboard and a touch, and optionally
 * efl_input_ack_manager_v1 and wp_cursor_shape_manager_v1. It never touches the session the test is run
 * from: it listens on its own socket in a private XDG_RUNTIME_DIR.
 *
 * It records what the client says, and lets the test send input.
 */

# include <wayland-server.h>
# include <xkbcommon/xkbcommon.h>
# include <sys/mman.h>
# include <sys/stat.h>
# include <sys/types.h>
# include <stdlib.h>
# include <string.h>
# include <fcntl.h>
# include <unistd.h>

# include "cursor-shape-v1-server-protocol.h"
# include "efl-input-ack-server-protocol.h"
# include "xdg-shell-server-protocol.h"

# define MOCK_MAX_COMMITS 256

typedef struct _Mock_Surface Mock_Surface;

typedef struct _Mock_Commit
{
   unsigned int surface_id;
   uint32_t time;
   Eina_Bool has_time;
   Eina_Bool has_buffer;
} Mock_Commit;

struct _Mock_Surface
{
   struct wl_resource *res;
   struct wl_resource *ack;
   struct wl_resource *frames[8];
   struct wl_resource *buffer;
   struct wl_resource *xdg_surface;
   struct wl_resource *xdg_toplevel;
   uint32_t time;
   int nframes;
   /* The last min and max sizes of the toplevel, and how many came */
   int min_w, min_h, max_w, max_h;
   unsigned int min_sizes, max_sizes;
   /* The last window geometry of the xdg_surface, and how many came */
   int geom_x, geom_y, geom_w, geom_h;
   unsigned int geometries;
   /* The configures of its xdg_surfaces the client acked */
   unsigned int acks;
   Eina_Bool time_set : 1;
   Eina_Bool configured : 1;
};

typedef struct _Mock
{
   Ecore_Wl2_Display *ewd;
   struct wl_display *display;
   char *dir;
   char *name;
   char *old_runtime_dir;

   Eina_List *surfaces;
   struct wl_resource *seat;
   struct wl_resource *pointer;
   struct wl_resource *keyboard;
   struct wl_resource *touch;

   Mock_Commit commits[MOCK_MAX_COMMITS];
   unsigned int ncommits;
   int acks_created;
   int acks_destroyed;
   int ack_errors;

   /* The serial of the last enter of the pointer, and the last cursor set
    * with that serial: a shape, or a surface when the shape is 0. Of the
    * others, only the count is kept. */
   uint32_t enter_serial;
   uint32_t cursor_shape;
   unsigned int cursor_surface_id;
   int cursor_hot_x, cursor_hot_y;
   unsigned int cursor_shapes_set, cursor_surfaces_set, cursors_ignored;
   int cursor_shape_devices;
   Eina_Bool with_ack;
} Mock;

static Mock mock;

static Mock_Surface *
_mock_surface_find(struct wl_resource *res)
{
   return wl_resource_get_user_data(res);
}

/* wl_region */

static void
_mock_destroy_request(struct wl_client *client EINA_UNUSED, struct wl_resource *res)
{
   wl_resource_destroy(res);
}

static void
_mock_region_rect(struct wl_client *client EINA_UNUSED, struct wl_resource *res EINA_UNUSED, int32_t x EINA_UNUSED, int32_t y EINA_UNUSED, int32_t w EINA_UNUSED, int32_t h EINA_UNUSED)
{
}

static const struct wl_region_interface _mock_region_impl =
{
   _mock_destroy_request,
   _mock_region_rect,
   _mock_region_rect,
};

/* efl_input_ack_v1 */

static void
_mock_ack_set_time(struct wl_client *client EINA_UNUSED, struct wl_resource *res, uint32_t time)
{
   Mock_Surface *s = wl_resource_get_user_data(res);

   if (!s) return;
   s->time = time;
   s->time_set = EINA_TRUE;
}

static const struct efl_input_ack_v1_interface _mock_ack_impl =
{
   _mock_destroy_request,
   _mock_ack_set_time,
};

static void
_mock_ack_resource_destroy(struct wl_resource *res)
{
   Mock_Surface *s = wl_resource_get_user_data(res);

   mock.acks_destroyed++;
   if (s) s->ack = NULL;
}

static void
_mock_ack_manager_get_input_ack(struct wl_client *client, struct wl_resource *manager, uint32_t id, struct wl_resource *surface_res)
{
   Mock_Surface *s = _mock_surface_find(surface_res);
   struct wl_resource *res;

   if (s->ack)
     {
        mock.ack_errors++;
        wl_resource_post_error(manager,
                               EFL_INPUT_ACK_MANAGER_V1_ERROR_ALREADY_CONSTRUCTED,
                               "surface already has an input ack");
        return;
     }
   res = wl_resource_create(client, &efl_input_ack_v1_interface,
                            wl_resource_get_version(manager), id);
   wl_resource_set_implementation(res, &_mock_ack_impl, s,
                                  _mock_ack_resource_destroy);
   s->ack = res;
   mock.acks_created++;
}

static const struct efl_input_ack_manager_v1_interface _mock_ack_manager_impl =
{
   _mock_destroy_request,
   _mock_ack_manager_get_input_ack,
};

static void
_mock_ack_manager_bind(struct wl_client *client, void *data EINA_UNUSED, uint32_t version, uint32_t id)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &efl_input_ack_manager_v1_interface,
                            version, id);
   wl_resource_set_implementation(res, &_mock_ack_manager_impl, NULL, NULL);
}

/* wl_surface */

static void
_mock_xdg_configure_send(Mock_Surface *s)
{
   struct wl_array states;

   wl_array_init(&states);
   xdg_toplevel_send_configure(s->xdg_toplevel, 0, 0, &states);
   wl_array_release(&states);
   xdg_surface_send_configure(s->xdg_surface,
                              wl_display_next_serial(mock.display));
   s->configured = EINA_TRUE;
}

static void
_mock_surface_attach(struct wl_client *client EINA_UNUSED, struct wl_resource *res, struct wl_resource *buffer, int32_t x EINA_UNUSED, int32_t y EINA_UNUSED)
{
   _mock_surface_find(res)->buffer = buffer;
}

static void
_mock_surface_damage(struct wl_client *client EINA_UNUSED, struct wl_resource *res EINA_UNUSED, int32_t x EINA_UNUSED, int32_t y EINA_UNUSED, int32_t w EINA_UNUSED, int32_t h EINA_UNUSED)
{
}

static void
_mock_surface_frame(struct wl_client *client, struct wl_resource *res, uint32_t id)
{
   Mock_Surface *s = _mock_surface_find(res);
   struct wl_resource *cb;

   cb = wl_resource_create(client, &wl_callback_interface, 1, id);
   if (s->nframes < 8) s->frames[s->nframes++] = cb;
}

static void
_mock_surface_region(struct wl_client *client EINA_UNUSED, struct wl_resource *res EINA_UNUSED, struct wl_resource *region EINA_UNUSED)
{
}

static void
_mock_surface_int(struct wl_client *client EINA_UNUSED, struct wl_resource *res EINA_UNUSED, int32_t v EINA_UNUSED)
{
}

static void
_mock_surface_commit(struct wl_client *client EINA_UNUSED, struct wl_resource *res)
{
   Mock_Surface *s = _mock_surface_find(res);
   Mock_Commit *c;
   int i;

   if (s->xdg_surface && (!s->configured))
     {
        _mock_xdg_configure_send(s);
        return;
     }

   c = &mock.commits[mock.ncommits];
   c->surface_id = wl_resource_get_id(res);
   c->has_time = s->time_set;
   c->time = s->time;
   c->has_buffer = (s->buffer != NULL);
   s->time_set = EINA_FALSE;
   mock.ncommits++;

   for (i = 0; i < s->nframes; i++)
     {
        wl_callback_send_done(s->frames[i], 0);
        wl_resource_destroy(s->frames[i]);
     }
   s->nframes = 0;

   if (s->buffer)
     {
        wl_buffer_send_release(s->buffer);
        s->buffer = NULL;
     }
}

static const struct wl_surface_interface _mock_surface_impl =
{
   _mock_destroy_request,
   _mock_surface_attach,
   _mock_surface_damage,
   _mock_surface_frame,
   _mock_surface_region,
   _mock_surface_region,
   _mock_surface_commit,
   _mock_surface_int,
   _mock_surface_int,
   _mock_surface_damage,
};

static void
_mock_surface_resource_destroy(struct wl_resource *res)
{
   Mock_Surface *s = _mock_surface_find(res);

   if (s->ack) wl_resource_set_user_data(s->ack, NULL);
   mock.surfaces = eina_list_remove(mock.surfaces, s);
   free(s);
}

static void
_mock_compositor_create_surface(struct wl_client *client, struct wl_resource *comp, uint32_t id)
{
   Mock_Surface *s;

   s = calloc(1, sizeof(*s));
   s->res = wl_resource_create(client, &wl_surface_interface,
                               wl_resource_get_version(comp), id);
   wl_resource_set_implementation(s->res, &_mock_surface_impl, s,
                                  _mock_surface_resource_destroy);
   mock.surfaces = eina_list_append(mock.surfaces, s);
}

static void
_mock_compositor_create_region(struct wl_client *client, struct wl_resource *comp, uint32_t id)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &wl_region_interface,
                            wl_resource_get_version(comp), id);
   wl_resource_set_implementation(res, &_mock_region_impl, NULL, NULL);
}

static const struct wl_compositor_interface _mock_compositor_impl =
{
   _mock_compositor_create_surface,
   _mock_compositor_create_region,
};

static void
_mock_compositor_bind(struct wl_client *client, void *data EINA_UNUSED, uint32_t version, uint32_t id)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &wl_compositor_interface, version, id);
   wl_resource_set_implementation(res, &_mock_compositor_impl, NULL, NULL);
}

/* wl_shm: the buffers are never read */

static const struct wl_buffer_interface _mock_buffer_impl =
{
   _mock_destroy_request,
};

static void
_mock_pool_create_buffer(struct wl_client *client, struct wl_resource *pool EINA_UNUSED, uint32_t id, int32_t offset EINA_UNUSED, int32_t w EINA_UNUSED, int32_t h EINA_UNUSED, int32_t stride EINA_UNUSED, uint32_t format EINA_UNUSED)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &wl_buffer_interface, 1, id);
   wl_resource_set_implementation(res, &_mock_buffer_impl, NULL, NULL);
}

static void
_mock_pool_resize(struct wl_client *client EINA_UNUSED, struct wl_resource *res EINA_UNUSED, int32_t size EINA_UNUSED)
{
}

static const struct wl_shm_pool_interface _mock_pool_impl =
{
   _mock_pool_create_buffer,
   _mock_destroy_request,
   _mock_pool_resize,
};

static void
_mock_shm_create_pool(struct wl_client *client, struct wl_resource *shm, uint32_t id, int32_t fd, int32_t size EINA_UNUSED)
{
   struct wl_resource *res;

   close(fd);
   res = wl_resource_create(client, &wl_shm_pool_interface,
                            wl_resource_get_version(shm), id);
   wl_resource_set_implementation(res, &_mock_pool_impl, NULL, NULL);
}

static const struct wl_shm_interface _mock_shm_impl =
{
   _mock_shm_create_pool,
};

static void
_mock_shm_bind(struct wl_client *client, void *data EINA_UNUSED, uint32_t version, uint32_t id)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &wl_shm_interface, version, id);
   wl_resource_set_implementation(res, &_mock_shm_impl, NULL, NULL);
   wl_shm_send_format(res, WL_SHM_FORMAT_ARGB8888);
   wl_shm_send_format(res, WL_SHM_FORMAT_XRGB8888);
}

/* Requests of which the mock does not care */

# define MOCK_NOOP(name, ...) \
  static void \
  name(struct wl_client *client EINA_UNUSED, struct wl_resource *res EINA_UNUSED, __VA_ARGS__) \
  { \
  }

MOCK_NOOP(_mock_noop_res, struct wl_resource *a EINA_UNUSED)
MOCK_NOOP(_mock_noop_str, const char *a EINA_UNUSED)
MOCK_NOOP(_mock_noop_res_u, struct wl_resource *a EINA_UNUSED, uint32_t b EINA_UNUSED)
MOCK_NOOP(_mock_noop_res_u_u, struct wl_resource *a EINA_UNUSED, uint32_t b EINA_UNUSED, uint32_t c EINA_UNUSED)
MOCK_NOOP(_mock_noop_res_u_i_i, struct wl_resource *a EINA_UNUSED, uint32_t b EINA_UNUSED, int32_t c EINA_UNUSED, int32_t d EINA_UNUSED)
MOCK_NOOP(_mock_noop_u, uint32_t a EINA_UNUSED)

static void
_mock_noop(struct wl_client *client EINA_UNUSED, struct wl_resource *res EINA_UNUSED)
{
}

/* xdg_shell: a window is configured once, at its first commit */

static void
_mock_xdg_toplevel_max_size(struct wl_client *client EINA_UNUSED, struct wl_resource *res, int32_t w, int32_t h)
{
   Mock_Surface *s = wl_resource_get_user_data(res);

   s->max_w = w;
   s->max_h = h;
   s->max_sizes++;
}

static void
_mock_xdg_toplevel_min_size(struct wl_client *client EINA_UNUSED, struct wl_resource *res, int32_t w, int32_t h)
{
   Mock_Surface *s = wl_resource_get_user_data(res);

   s->min_w = w;
   s->min_h = h;
   s->min_sizes++;
}

static const struct xdg_toplevel_interface _mock_xdg_toplevel_impl =
{
   _mock_destroy_request,
   _mock_noop_res,
   _mock_noop_str,
   _mock_noop_str,
   _mock_noop_res_u_i_i,
   _mock_noop_res_u,
   _mock_noop_res_u_u,
   _mock_xdg_toplevel_max_size,
   _mock_xdg_toplevel_min_size,
   _mock_noop,
   _mock_noop,
   _mock_noop_res,
   _mock_noop,
   _mock_noop,
};

static void
_mock_xdg_surface_get_toplevel(struct wl_client *client, struct wl_resource *res, uint32_t id)
{
   Mock_Surface *s = wl_resource_get_user_data(res);

   s->xdg_toplevel = wl_resource_create(client, &xdg_toplevel_interface,
                                        wl_resource_get_version(res), id);
   wl_resource_set_implementation(s->xdg_toplevel, &_mock_xdg_toplevel_impl,
                                  s, NULL);
}

static void
_mock_xdg_surface_get_popup(struct wl_client *client EINA_UNUSED, struct wl_resource *res, uint32_t id EINA_UNUSED, struct wl_resource *parent EINA_UNUSED, struct wl_resource *positioner EINA_UNUSED)
{
   wl_resource_post_error(res, XDG_WM_BASE_ERROR_ROLE, "no popups in the mock");
}

static void
_mock_xdg_surface_window_geometry(struct wl_client *client EINA_UNUSED, struct wl_resource *res, int32_t x, int32_t y, int32_t w, int32_t h)
{
   Mock_Surface *s = wl_resource_get_user_data(res);

   s->geom_x = x;
   s->geom_y = y;
   s->geom_w = w;
   s->geom_h = h;
   s->geometries++;
}

static void
_mock_xdg_surface_ack_configure(struct wl_client *client EINA_UNUSED, struct wl_resource *res, uint32_t serial EINA_UNUSED)
{
   Mock_Surface *s = wl_resource_get_user_data(res);

   s->acks++;
}

static const struct xdg_surface_interface _mock_xdg_surface_impl =
{
   _mock_destroy_request,
   _mock_xdg_surface_get_toplevel,
   _mock_xdg_surface_get_popup,
   _mock_xdg_surface_window_geometry,
   _mock_xdg_surface_ack_configure,
};

static void
_mock_wm_base_create_positioner(struct wl_client *client EINA_UNUSED, struct wl_resource *res, uint32_t id EINA_UNUSED)
{
   wl_resource_post_error(res, XDG_WM_BASE_ERROR_ROLE, "no popups in the mock");
}

static void
_mock_wm_base_get_xdg_surface(struct wl_client *client, struct wl_resource *res, uint32_t id, struct wl_resource *surface_res)
{
   Mock_Surface *s = _mock_surface_find(surface_res);

   s->xdg_surface = wl_resource_create(client, &xdg_surface_interface,
                                       wl_resource_get_version(res), id);
   /* A new xdg_surface is mapped as a new window: its first commit is the
    * initial one, that the compositor answers with a configure */
   s->configured = EINA_FALSE;
   wl_resource_set_implementation(s->xdg_surface, &_mock_xdg_surface_impl,
                                  s, NULL);
}

static const struct xdg_wm_base_interface _mock_wm_base_impl =
{
   _mock_destroy_request,
   _mock_wm_base_create_positioner,
   _mock_wm_base_get_xdg_surface,
   _mock_noop_u,
};

static void
_mock_wm_base_bind(struct wl_client *client, void *data EINA_UNUSED, uint32_t version, uint32_t id)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &xdg_wm_base_interface, version, id);
   wl_resource_set_implementation(res, &_mock_wm_base_impl, NULL, NULL);
}

/* wl_seat */

static void
_mock_pointer_set_cursor(struct wl_client *client EINA_UNUSED, struct wl_resource *res EINA_UNUSED, uint32_t serial, struct wl_resource *surface, int32_t x, int32_t y)
{
   if ((!serial) || (serial != mock.enter_serial))
     {
        mock.cursors_ignored++;
        return;
     }
   mock.cursor_shape = 0;
   mock.cursor_surface_id = surface ? wl_resource_get_id(surface) : 0;
   mock.cursor_hot_x = x;
   mock.cursor_hot_y = y;
   mock.cursor_surfaces_set++;
}

static const struct wl_pointer_interface _mock_pointer_impl =
{
   _mock_pointer_set_cursor,
   _mock_destroy_request,
};

static const struct wl_keyboard_interface _mock_keyboard_impl =
{
   _mock_destroy_request,
};

static const struct wl_touch_interface _mock_touch_impl =
{
   _mock_destroy_request,
};

/* wp_cursor_shape_v1 */

static void
_mock_cursor_shape_set(struct wl_client *client EINA_UNUSED, struct wl_resource *res, uint32_t serial, uint32_t shape)
{
   if ((shape < WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_DEFAULT) ||
       (shape > WP_CURSOR_SHAPE_DEVICE_V1_SHAPE_ZOOM_OUT))
     {
        wl_resource_post_error(res, WP_CURSOR_SHAPE_DEVICE_V1_ERROR_INVALID_SHAPE,
                               "no shape %u", shape);
        return;
     }
   if ((!serial) || (serial != mock.enter_serial))
     {
        mock.cursors_ignored++;
        return;
     }
   mock.cursor_shape = shape;
   mock.cursor_surface_id = 0;
   mock.cursor_shapes_set++;
}

static const struct wp_cursor_shape_device_v1_interface _mock_cursor_shape_device_impl =
{
   _mock_destroy_request,
   _mock_cursor_shape_set,
};

static void
_mock_cursor_shape_device_destroy(struct wl_resource *res EINA_UNUSED)
{
   mock.cursor_shape_devices--;
}

static void
_mock_cursor_shape_get_device(struct wl_client *client, struct wl_resource *manager, uint32_t id, struct wl_resource *device EINA_UNUSED)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &wp_cursor_shape_device_v1_interface,
                            wl_resource_get_version(manager), id);
   wl_resource_set_implementation(res, &_mock_cursor_shape_device_impl, NULL,
                                  _mock_cursor_shape_device_destroy);
   mock.cursor_shape_devices++;
}

static const struct wp_cursor_shape_manager_v1_interface _mock_cursor_shape_manager_impl =
{
   _mock_destroy_request,
   _mock_cursor_shape_get_device,
   _mock_cursor_shape_get_device,
};

static void
_mock_cursor_shape_bind(struct wl_client *client, void *data EINA_UNUSED, uint32_t version, uint32_t id)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &wp_cursor_shape_manager_v1_interface,
                            version, id);
   wl_resource_set_implementation(res, &_mock_cursor_shape_manager_impl, NULL, NULL);
}

static void
_mock_seat_resource_cleared(struct wl_resource *res)
{
   if (mock.pointer == res) mock.pointer = NULL;
   if (mock.keyboard == res) mock.keyboard = NULL;
   if (mock.touch == res) mock.touch = NULL;
}

static void
_mock_keymap_send(struct wl_resource *keyboard)
{
   struct xkb_context *context;
   struct xkb_keymap *keymap;
   char *text;
   size_t size;
   int fd;

   context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
   keymap = xkb_keymap_new_from_names(context, NULL, XKB_KEYMAP_COMPILE_NO_FLAGS);
   text = xkb_keymap_get_as_string(keymap, XKB_KEYMAP_FORMAT_TEXT_V1);
   size = strlen(text) + 1;
   fd = memfd_create("mock-keymap", MFD_CLOEXEC);
   if ((fd >= 0) && (ftruncate(fd, size) == 0) && (write(fd, text, size) == (ssize_t)size))
     wl_keyboard_send_keymap(keyboard, WL_KEYBOARD_KEYMAP_FORMAT_XKB_V1, fd, size);
   if (fd >= 0) close(fd);
   free(text);
   xkb_keymap_unref(keymap);
   xkb_context_unref(context);
}

static void
_mock_seat_get_pointer(struct wl_client *client, struct wl_resource *seat, uint32_t id)
{
   mock.pointer = wl_resource_create(client, &wl_pointer_interface,
                                     wl_resource_get_version(seat), id);
   wl_resource_set_implementation(mock.pointer, &_mock_pointer_impl, NULL,
                                  _mock_seat_resource_cleared);
}

static void
_mock_seat_get_keyboard(struct wl_client *client, struct wl_resource *seat, uint32_t id)
{
   mock.keyboard = wl_resource_create(client, &wl_keyboard_interface,
                                      wl_resource_get_version(seat), id);
   wl_resource_set_implementation(mock.keyboard, &_mock_keyboard_impl, NULL,
                                  _mock_seat_resource_cleared);
   _mock_keymap_send(mock.keyboard);
   wl_keyboard_send_repeat_info(mock.keyboard, 0, 0);
}

static void
_mock_seat_get_touch(struct wl_client *client, struct wl_resource *seat, uint32_t id)
{
   mock.touch = wl_resource_create(client, &wl_touch_interface,
                                   wl_resource_get_version(seat), id);
   wl_resource_set_implementation(mock.touch, &_mock_touch_impl, NULL,
                                  _mock_seat_resource_cleared);
}

static const struct wl_seat_interface _mock_seat_impl =
{
   _mock_seat_get_pointer,
   _mock_seat_get_keyboard,
   _mock_seat_get_touch,
   _mock_destroy_request,
};

static void
_mock_seat_bind(struct wl_client *client, void *data EINA_UNUSED, uint32_t version, uint32_t id)
{
   struct wl_resource *res;

   res = wl_resource_create(client, &wl_seat_interface, version, id);
   wl_resource_set_implementation(res, &_mock_seat_impl, NULL, NULL);
   mock.seat = res;
   wl_seat_send_capabilities(res, WL_SEAT_CAPABILITY_POINTER |
                                  WL_SEAT_CAPABILITY_KEYBOARD |
                                  WL_SEAT_CAPABILITY_TOUCH);
   if (version >= WL_SEAT_NAME_SINCE_VERSION)
     wl_seat_send_name(res, "mock-seat");
}

/* Start and stop. A test calls mock_start() before it connects a client. */

static inline void mock_remove_dir(void);

static inline void
mock_start(Eina_Bool with_ack)
{
   static Eina_Bool atexit_set = EINA_FALSE;
   char dir[256];

   memset(&mock, 0, sizeof(mock));
   mock.with_ack = with_ack;

   if (!atexit_set)
     {
        atexit(mock_remove_dir);
        atexit_set = EINA_TRUE;
     }
   snprintf(dir, sizeof(dir), "%s/ecore_wl2_mock_XXXXXX",
            eina_environment_tmp_get());
   mock.dir = strdup(mkdtemp(dir));
   mock.old_runtime_dir = getenv("XDG_RUNTIME_DIR");
   if (mock.old_runtime_dir) mock.old_runtime_dir = strdup(mock.old_runtime_dir);
   setenv("XDG_RUNTIME_DIR", mock.dir, 1);
   /* Nothing here must ever reach the session the test was started from */
   unsetenv("DISPLAY");
   unsetenv("WAYLAND_DISPLAY");

   snprintf(dir, sizeof(dir), "efl-mock-%d", (int)getpid());
   mock.name = strdup(dir);
   mock.ewd = ecore_wl2_display_create(mock.name);
   mock.display = ecore_wl2_display_get(mock.ewd);

   wl_global_create(mock.display, &wl_compositor_interface, 4, NULL,
                    _mock_compositor_bind);
   wl_global_create(mock.display, &wl_shm_interface, 1, NULL, _mock_shm_bind);
   wl_global_create(mock.display, &xdg_wm_base_interface, 1, NULL,
                    _mock_wm_base_bind);
   wl_global_create(mock.display, &wl_seat_interface, 4, NULL, _mock_seat_bind);
   if (with_ack)
     wl_global_create(mock.display, &efl_input_ack_manager_v1_interface, 1,
                      NULL, _mock_ack_manager_bind);
}

/* A test that fails ends its process: the directory goes away all the same */
static inline void
mock_remove_dir(void)
{
   char path[512];

   if (!mock.dir) return;
   if (mock.name)
     {
        snprintf(path, sizeof(path), "%s/%s", mock.dir, mock.name);
        unlink(path);
        snprintf(path, sizeof(path), "%s/%s.lock", mock.dir, mock.name);
        unlink(path);
     }
   rmdir(mock.dir);
   free(mock.dir);
   mock.dir = NULL;
}

/* The compositor tells the clients of a global that comes after them */
static inline void
mock_ack_global_add(void)
{
   mock.with_ack = EINA_TRUE;
   wl_global_create(mock.display, &efl_input_ack_manager_v1_interface, 1,
                    NULL, _mock_ack_manager_bind);
}

static inline void
mock_cursor_shape_global_add(void)
{
   wl_global_create(mock.display, &wp_cursor_shape_manager_v1_interface, 1,
                    NULL, _mock_cursor_shape_bind);
}

static inline void
mock_stop(void)
{
   if (mock.ewd) ecore_wl2_display_destroy(mock.ewd);
   mock.ewd = NULL;
   mock_remove_dir();
   if (mock.old_runtime_dir) setenv("XDG_RUNTIME_DIR", mock.old_runtime_dir, 1);
   free(mock.old_runtime_dir);
   mock.old_runtime_dir = NULL;
   free(mock.name);
   mock.name = NULL;
}

/* The input the test makes the compositor send */

static inline void
mock_flush(void)
{
   wl_display_flush_clients(mock.display);
}

static inline Mock_Surface *
mock_surface_of(Ecore_Wl2_Window *win)
{
   struct wl_surface *surface = ecore_wl2_window_surface_get(win);
   unsigned int id = wl_proxy_get_id((struct wl_proxy *)surface);
   Mock_Surface *s;
   Eina_List *l;

   EINA_LIST_FOREACH(mock.surfaces, l, s)
     if (wl_resource_get_id(s->res) == id) return s;
   return NULL;
}

static inline void
mock_toplevel_close(Mock_Surface *s)
{
   xdg_toplevel_send_close(s->xdg_toplevel);
   mock_flush();
}

/* Several motions in one write: the client gets them in one dispatch */
static inline void
mock_pointer_motions(const uint32_t *times, unsigned int count)
{
   unsigned int i;

   for (i = 0; i < count; i++)
     wl_pointer_send_motion(mock.pointer, times[i],
                            wl_fixed_from_int(5 + i), wl_fixed_from_int(5));
   mock_flush();
}

static inline void
mock_pointer_enter(Mock_Surface *s)
{
   mock.enter_serial = wl_display_next_serial(mock.display);
   wl_pointer_send_enter(mock.pointer, mock.enter_serial, s->res,
                         wl_fixed_from_int(10), wl_fixed_from_int(10));
   mock_flush();
}

static inline void
mock_pointer_leave(Mock_Surface *s)
{
   mock.enter_serial = 0;
   wl_pointer_send_leave(mock.pointer, wl_display_next_serial(mock.display),
                         s->res);
   mock_flush();
}

static inline void
mock_pointer_motion(uint32_t time, int x, int y)
{
   wl_pointer_send_motion(mock.pointer, time, wl_fixed_from_int(x),
                          wl_fixed_from_int(y));
   mock_flush();
}

static inline void
mock_pointer_button(uint32_t time, uint32_t button, uint32_t state)
{
   wl_pointer_send_button(mock.pointer, wl_display_next_serial(mock.display),
                          time, button, state);
   mock_flush();
}

static inline void
mock_pointer_axis(uint32_t time, int value)
{
   wl_pointer_send_axis(mock.pointer, time, WL_POINTER_AXIS_VERTICAL_SCROLL,
                        wl_fixed_from_int(value));
   mock_flush();
}

static inline void
mock_keyboard_enter(Mock_Surface *s)
{
   struct wl_array keys;

   wl_array_init(&keys);
   wl_keyboard_send_enter(mock.keyboard, wl_display_next_serial(mock.display),
                          s->res, &keys);
   wl_array_release(&keys);
   mock_flush();
}

static inline void
mock_keyboard_key(uint32_t time, uint32_t key, uint32_t state)
{
   wl_keyboard_send_key(mock.keyboard, wl_display_next_serial(mock.display),
                        time, key, state);
   mock_flush();
}

static inline void
mock_touch_down(Mock_Surface *s, uint32_t time, int id)
{
   wl_touch_send_down(mock.touch, wl_display_next_serial(mock.display), time,
                      s->res, id, wl_fixed_from_int(20), wl_fixed_from_int(20));
   mock_flush();
}

static inline void
mock_touch_motion(uint32_t time, int id)
{
   wl_touch_send_motion(mock.touch, time, id, wl_fixed_from_int(30),
                        wl_fixed_from_int(30));
   mock_flush();
}

static inline void
mock_touch_up(uint32_t time, int id)
{
   wl_touch_send_up(mock.touch, wl_display_next_serial(mock.display), time, id);
   mock_flush();
}

#endif
