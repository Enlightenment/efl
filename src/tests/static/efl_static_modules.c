#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <unistd.h>
#include <dirent.h>
#include <ctype.h>
#include <sys/stat.h>
#include <stdint.h>

#include <Eina.h>
#include <Eet.h>
#include <Evas.h>
#include <Ecore.h>
#include <Ecore_Evas.h>
#include <Ecore_IMF.h>
#include <Elementary.h>
#include <Efreet.h>
#include <Ethumb_Client.h>
#include <Ecore_Con.h>
#include <Efl_Net.h>
#ifdef EFL_STATIC_WL2
# include <Ecore_Wl2.h>
#endif
#ifdef EFL_STATIC_XKB
# include <xkbcommon/xkbcommon.h>
#endif
#ifdef EFL_STATIC_DRM2
# include <Ecore_Drm2.h>
#endif
#ifdef EFL_STATIC_BUFFER
# include <Ecore_Buffer.h>
# include <Ecore_Buffer_Queue.h>
#endif
#ifdef EFL_STATIC_EEZE
# include <Eeze.h>
# include <Eeze_Sensor.h>
#endif
#include <Emotion.h>

#ifndef EFL_STATIC_LOADERS
# define EFL_STATIC_LOADERS ""
#endif

#ifndef EFL_STATIC_SAVERS
# define EFL_STATIC_SAVERS ""
#endif

#ifndef EFL_STATIC_GL_ENGINES
# define EFL_STATIC_GL_ENGINES ""
#endif

#ifndef EFL_STATIC_ECORE_IMF_MODULES
# define EFL_STATIC_ECORE_IMF_MODULES ""
#endif

#ifndef EFL_STATIC_ELEMENTARY_MODULES
# define EFL_STATIC_ELEMENTARY_MODULES ""
#endif

#ifndef EFL_STATIC_EMOTION_ENGINES
# define EFL_STATIC_EMOTION_ENGINES ""
#endif

#ifndef EFL_STATIC_ECORE_SYSTEM_MODULES
# define EFL_STATIC_ECORE_SYSTEM_MODULES ""
#endif

#ifndef EFL_STATIC_ECORE_EVAS_ENGINES
# define EFL_STATIC_ECORE_EVAS_ENGINES ""
#endif

#ifndef EFL_STATIC_ECORE_EVAS_MODULES
# define EFL_STATIC_ECORE_EVAS_MODULES ""
#endif

static int _failures = 0;

static unsigned int _log_problems = 0;
static unsigned int _log_unexpected_errors = 0;
static unsigned int _log_unexpected_total = 0;

/* The errors the libraries log on their own, whatever the modules: they are
 * checked by name so that any other one fails the test.
 * - a second ecore_evas_init() registers the eina_content conversions again
 *   ("already possible"), a bug of eina_content
 * - a second elm_init() sets the command line of ecore again, which
 *   efl_core_command_line refuses ("pd->filled is true")
 * - emotion is asked for an engine that is not built in, on purpose */
static Eina_Bool
_log_is_known_error(const Eina_Log_Domain *d, const char *fnc)
{
   if (!strcmp(d->name, "eina_abstract_content") &&
       !strcmp(fnc, "eina_content_converter_conversion_register"))
     return EINA_TRUE;
   if (!strcmp(d->name, "emotion") && !strcmp(fnc, "emotion_engine_instance_new"))
     return EINA_TRUE;
   return !strcmp(d->name, "eina_safety") &&
     !strcmp(fnc, "_efl_core_command_line_command_array_set");
}

/* swallows the known errors, prints and counts the others */
static void
_log_filter(const Eina_Log_Domain *d, Eina_Log_Level level,
            const char *file, const char *fnc, int line,
            const char *fmt, void *data, va_list args)
{
   if (level <= EINA_LOG_LEVEL_WARN) _log_problems++;
   if (level > EINA_LOG_LEVEL_ERR)
     {
        eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, data, args);
        return;
     }
   if (_log_is_known_error(d, fnc)) return;
   _log_unexpected_errors++;
   _log_unexpected_total++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, data, args);
}

static void
_check(const char *name, Eina_Bool ok)
{
   printf("check:%s:%s\n", name, ok ? "ok" : "fail");
   fflush(stdout);
   if (!ok) _failures++;
}

static Eina_Bool
_image_loads(Evas *e, const char *path, const char *key)
{
   Evas_Object *img = evas_object_image_add(e);
   Eina_Bool ok;

   evas_object_image_file_set(img, path, key);
   ok = (evas_object_image_load_error_get(img) == EVAS_LOAD_ERROR_NONE);
   evas_object_del(img);
   return ok;
}

static Eina_Bool
_eet_image_loads(Evas *e)
{
   char path[] = "/tmp/efl-static-modules-XXXXXX";
   unsigned int pixels[16 * 16];
   Eet_File *ef;
   Eina_Bool ok = EINA_FALSE;
   int fd;
   int i;

   fd = mkstemp(path);
   if (fd < 0) return EINA_FALSE;
   close(fd);

   for (i = 0; i < 16 * 16; i++) pixels[i] = 0xff336699;
   ef = eet_open(path, EET_FILE_MODE_WRITE);
   if (ef)
     {
        eet_data_image_write(ef, "image/0", pixels, 16, 16, 0, 0, 0, EET_IMAGE_LOSSLESS);
        eet_close(ef);
        ok = _image_loads(e, path, "image/0");
     }
   unlink(path);
   return ok;
}

/* The few libtiff calls the test needs, declared here: the application side
 * has no header of the bundled copy. The tags and values are those of
 * tiff.h. The evas saver of tiff is not reachable by the extension of a
 * file, so the file the loader reads is written with libtiff itself. */
extern void *TIFFOpen(const char *path, const char *mode);
extern int TIFFSetField(void *tif, unsigned int tag, ...);
extern int TIFFWriteScanline(void *tif, void *buf, unsigned int row, unsigned short sample);
extern void TIFFClose(void *tif);

static Eina_Bool
_tiff_loads(Evas *e)
{
   char path[] = "/tmp/efl-static-modules-XXXXXX.tiff";
   unsigned char row[16 * 3];
   void *tif;
   Eina_Bool ok = EINA_FALSE;
   int fd;
   int i;

   fd = mkstemps(path, 5);
   if (fd < 0)
     return EINA_FALSE;
   close(fd);

   for (i = 0; i < (int)sizeof(row); i++)
     {
        row[i] = 0x66;
     }
   tif = TIFFOpen(path, "w");
   if (tif)
     {
        Eina_Bool written = EINA_TRUE;

        TIFFSetField(tif, 256, 16);   /* image width */
        TIFFSetField(tif, 257, 16);   /* image length */
        TIFFSetField(tif, 258, 8);    /* bits per sample */
        TIFFSetField(tif, 259, 8);    /* deflate, which is the bundled zlib */
        TIFFSetField(tif, 262, 2);    /* RGB */
        TIFFSetField(tif, 277, 3);    /* samples per pixel */
        TIFFSetField(tif, 278, 16);   /* rows per strip */
        TIFFSetField(tif, 284, 1);    /* contiguous planes */
        for (i = 0; i < 16; i++)
          {
             if (TIFFWriteScanline(tif, row, i, 0) < 0)
               written = EINA_FALSE;
          }
        TIFFClose(tif);
        ok = written && _image_loads(e, path, NULL);
     }
   unlink(path);
   return ok;
}

/* a saver is a module chosen by the extension of the file */
static Eina_Bool
_image_saves(Evas *e, const char *extension)
{
   char path[PATH_MAX];
   unsigned int pixels[16 * 16];
   Evas_Object *img;
   Eina_Bool ok = EINA_FALSE;
   struct stat st;
   int fd;
   int i;

   snprintf(path, sizeof(path), "/tmp/efl-static-modules-XXXXXX.%s", extension);
   fd = mkstemps(path, strlen(extension) + 1);
   if (fd < 0) return EINA_FALSE;
   close(fd);

   for (i = 0; i < 16 * 16; i++) pixels[i] = 0xff336699;
   img = evas_object_image_add(e);
   evas_object_image_size_set(img, 16, 16);
   evas_object_image_data_copy_set(img, pixels);
   if (evas_object_image_save(img, path, NULL, NULL) &&
       !stat(path, &st) && (st.st_size > 0))
     ok = EINA_TRUE;
   evas_object_del(img);
   unlink(path);
   return ok;
}

static Eina_Bool
_engine_listed(const Eina_List *engines, const char *name)
{
   const Eina_List *l;
   const char *engine;

   EINA_LIST_FOREACH(engines, l, engine)
     {
        if (!strcmp(engine, name)) return EINA_TRUE;
     }
   return EINA_FALSE;
}

static Ecore_Evas_Engine_Type
_engine_type_get(const char *name)
{
   if (!strcmp(name, "software_x11")) return ECORE_EVAS_ENGINE_SOFTWARE_XLIB;
   if (!strcmp(name, "opengl_x11")) return ECORE_EVAS_ENGINE_OPENGL_X11;
   if (!strcmp(name, "wayland_shm")) return ECORE_EVAS_ENGINE_WAYLAND_SHM;
   if (!strcmp(name, "wayland_egl")) return ECORE_EVAS_ENGINE_WAYLAND_EGL;
   if (!strcmp(name, "drm")) return ECORE_EVAS_ENGINE_DRM;
   if (!strcmp(name, "gl_drm")) return ECORE_EVAS_ENGINE_OPENGL_DRM;
   if (!strcmp(name, "fb")) return ECORE_EVAS_ENGINE_SOFTWARE_FB;
   return ECORE_EVAS_ENGINE_SOFTWARE_BUFFER;
}

static void
_check_ecore_evas_engines(void)
{
   Eina_List *engines = ecore_evas_engines_get();
   char *names = strdup(EFL_STATIC_ECORE_EVAS_ENGINES);
   char *name;
   char *save = NULL;

   for (name = strtok_r(names, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];

        if (!strcmp(name, "extn"))
          {
             /* not an engine ecore_evas_engines_get() lists: ask the module */
             Ecore_Evas *socket = ecore_evas_extn_socket_new(64, 64);

             _check("ecore-evas-extn", !!socket);
             if (socket) ecore_evas_free(socket);
             continue;
          }
        snprintf(label, sizeof(label), "ecore-evas-engine-%s", name);
        _check(label, _engine_listed(engines, name));
        snprintf(label, sizeof(label), "ecore-evas-supported-%s", name);
        _check(label, !!ecore_evas_engine_type_supported_get(_engine_type_get(name)));
     }
   free(names);
   ecore_evas_engines_free(engines);
}

/* entry is <dir>=<symbol>,<symbol>...: the module is found, loads, and
 * gives every symbol ecore_evas looks up in it */
static Eina_Bool
_ecore_evas_module_resolves(char *entry)
{
   Eina_Module *module;
   char *dir = entry;
   char *symbols = strchr(entry, '=');
   char *symbol;
   char *save = NULL;
   Eina_Bool ok = EINA_TRUE;

   *symbols++ = '\0';
   module = eina_module_builtin_new("ecore_evas/engines", dir);
   if (!module) return EINA_FALSE;
   if (!eina_module_load(module))
     {
        eina_module_free(module);
        return EINA_FALSE;
     }
   for (symbol = strtok_r(symbols, ",", &save); symbol; symbol = strtok_r(NULL, ",", &save))
     {
        if (!eina_module_symbol_get(module, symbol)) ok = EINA_FALSE;
     }
   eina_module_free(module);
   return ok;
}

static void
_check_ecore_evas_modules(void)
{
   char *entries = strdup(EFL_STATIC_ECORE_EVAS_MODULES);
   char *entry;
   char *save = NULL;

   for (entry = strtok_r(entries, " ", &save); entry; entry = strtok_r(NULL, " ", &save))
     {
        char label[64];
        char *equal = strchr(entry, '=');

        snprintf(label, sizeof(label), "ecore-evas-module-%.*s", (int)(equal - entry), entry);
        _check(label, _ecore_evas_module_resolves(entry));
     }
   free(entries);
}

static Eina_Bool
_imf_id_listed(const char *id)
{
   Eina_List *ids = ecore_imf_context_available_ids_get();
   Eina_List *l;
   const char *listed;
   Eina_Bool found = EINA_FALSE;

   EINA_LIST_FOREACH(ids, l, listed)
     {
        if (!strcmp(listed, id)) found = EINA_TRUE;
     }
   eina_list_free(ids);
   return found;
}

/* a module whose init needs the display of its kind is only registered
 * when it is there: the X one only looks at DISPLAY, the Wayland one
 * connects, so the modules are also checked for being linked in */
static void
_check_ecore_imf(void)
{
   char *modules = strdup(EFL_STATIC_ECORE_IMF_MODULES);
   char *name;
   char *save = NULL;
   Eina_Bool xim = !!strstr(EFL_STATIC_ECORE_IMF_MODULES, "xim");
   Eina_Bool fake_display = (xim && !getenv("DISPLAY"));
   int life;

   if (fake_display) setenv("DISPLAY", ":0", 1);
   for (life = 0; life < 2; life++)
     {
        char label[64];

        snprintf(label, sizeof(label), "ecore-imf-init-%d", life);
        _check(label, ecore_imf_init() > 0);
        if (xim)
          {
             snprintf(label, sizeof(label), "ecore-imf-xim-%d", life);
             _check(label, _imf_id_listed("xim"));
          }
        ecore_imf_shutdown();
     }
   if (fake_display) unsetenv("DISPLAY");

   for (name = strtok_r(modules, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];
        Eina_Module *module = eina_module_builtin_new("ecore_imf/modules", name);

        snprintf(label, sizeof(label), "ecore-imf-module-%s", name);
        _check(label, !!module);
        if (module) eina_module_free(module);
     }
   free(modules);
}

static void
_log_problems_count(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                    const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
                    int line EINA_UNUSED, const char *fmt EINA_UNUSED,
                    void *data EINA_UNUSED, va_list args EINA_UNUSED)
{
   if (level <= EINA_LOG_LEVEL_WARN) _log_problems++;
}

/* entry is <name>=<symbol>,<symbol>...: the module is found, loads, and
 * gives every symbol elementary looks up in it */
static Eina_Bool
_module_resolves(const char *type, char *entry)
{
   Eina_Module *module;
   char *name = entry;
   char *symbols = strchr(entry, '=');
   char *symbol;
   char *save = NULL;
   Eina_Bool ok = EINA_TRUE;

   *symbols++ = '\0';
   module = eina_module_builtin_new(type, name);
   if (!module) return EINA_FALSE;
   if (!eina_module_load(module))
     {
        eina_module_free(module);
        return EINA_FALSE;
     }
   for (symbol = strtok_r(symbols, ",", &save); symbol; symbol = strtok_r(NULL, ",", &save))
     {
        if (!eina_module_symbol_get(module, symbol)) ok = EINA_FALSE;
     }
   eina_module_free(module);
   return ok;
}

/* the system modules are loaded by the first ecore_init() of the program */
static void
_check_ecore_system(void)
{
   char *modules = strdup(EFL_STATIC_ECORE_SYSTEM_MODULES);
   char *name;
   char *save = NULL;

   _log_problems = 0;
   eina_log_print_cb_set(_log_problems_count, NULL);
   _check("ecore-init", ecore_init() > 0);
   eina_log_print_cb_set(_log_filter, NULL);
   _check("ecore-system-modules", _log_problems == 0);

   for (name = strtok_r(modules, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];
        Eina_Module *module = eina_module_builtin_new("ecore/system", name);

        snprintf(label, sizeof(label), "ecore-system-module-%s", name);
        _check(label, !!module);
        if (module) eina_module_free(module);
     }
   free(modules);
}

#ifdef EFL_STATIC_WL2
/* set by the dmabuf surface module when it registers itself: the only trace
 * of it a program can see */
extern int ecore_wl2_dmabuf_surface_id;

static void
_check_ecore_wl2(void)
{
   int life;

   for (life = 0; life < 2; life++)
     {
        char label[64];

        ecore_wl2_dmabuf_surface_id = 0;
        _log_problems = 0;
        eina_log_print_cb_set(_log_problems_count, NULL);
        snprintf(label, sizeof(label), "ecore-wl2-init-%d", life);
        _check(label, ecore_wl2_init() > 0);
        eina_log_print_cb_set(_log_filter, NULL);
        snprintf(label, sizeof(label), "ecore-wl2-modules-%d", life);
        _check(label, (_log_problems == 0) && (ecore_wl2_dmabuf_surface_id > 0));
        ecore_wl2_shutdown();
     }
}
#endif

#ifdef EFL_STATIC_BUFFER
/* the shm backend is the module that is linked in whatever the X libraries */
static void
_check_ecore_buffer(void)
{
   int life;

   for (life = 0; life < 2; life++)
     {
        char label[64];
        Ecore_Buffer *buffer = NULL;
        Eina_Bool inited;

        _log_problems = 0;
        eina_log_print_cb_set(_log_problems_count, NULL);
        inited = ecore_buffer_init();
        snprintf(label, sizeof(label), "ecore-buffer-init-%d", life);
        _check(label, inited);
        if (inited)
          buffer = ecore_buffer_new("shm", 16, 16, ECORE_BUFFER_FORMAT_ARGB8888, 0);
        eina_log_print_cb_set(_log_filter, NULL);
        snprintf(label, sizeof(label), "ecore-buffer-shm-%d", life);
        _check(label, !!buffer && (_log_problems == 0));
        if (buffer) ecore_buffer_free(buffer);
        if (inited) ecore_buffer_shutdown();
     }
}

static unsigned int _ecore_buffer_queue_warnings = 0;

static void
_log_ecore_buffer_queue_warnings_count(const Eina_Log_Domain *d, Eina_Log_Level level,
                                       const char *file, const char *fnc, int line,
                                       const char *fmt, void *data, va_list args)
{
   if ((level == EINA_LOG_LEVEL_WARN) && !strcmp(d->name, "ecore_buffer_queue"))
     _ecore_buffer_queue_warnings++;
   _log_filter(d, level, file, fnc, line, fmt, data, args);
}

/* bqmgr is not built: the queues fail to start before any connect to
 * bq_mgr_daemon, with one warning for the process */
static void
_check_ecore_buffer_no_bq_mgr(void)
{
   unsigned int errors = _log_unexpected_total;
   Eina_Bool ok = EINA_TRUE;
   int level;
   int i;

   level = eina_log_domain_level_get("ecore_buffer_queue");
   eina_log_print_cb_set(_log_ecore_buffer_queue_warnings_count, NULL);
   eina_log_domain_level_set("ecore_buffer_queue", EINA_LOG_LEVEL_WARN);
   for (i = 0; i < 2; i++)
     {
        if (ecore_buffer_queue_init() > 0)
          {
             ecore_buffer_queue_shutdown();
             ok = EINA_FALSE;
          }
     }
   eina_log_domain_level_set("ecore_buffer_queue", level);
   eina_log_print_cb_set(_log_filter, NULL);
   _check("ecore-buffer-no-bq-mgr",
          ok && (_ecore_buffer_queue_warnings == 1) &&
          (_log_unexpected_total == errors));
}
#endif

#ifdef EFL_STATIC_EEZE
/* the fake sensor has the highest priority and gives a reading of every
 * type, the udev one registers itself as well */
static void
_check_eeze(void)
{
   int life;

   for (life = 0; life < 2; life++)
     {
        char label[64];
        Eeze_Sensor_Obj *sensor;

        snprintf(label, sizeof(label), "eeze-init-%d", life);
        _check(label, eeze_init() > 0);
        sensor = eeze_sensor_new(EEZE_SENSOR_TYPE_ACCELEROMETER);
        snprintf(label, sizeof(label), "eeze-sensor-%d", life);
        _check(label, !!sensor);
        if (sensor) eeze_sensor_free(sensor);
        eeze_shutdown();
     }
}
#endif

static void
_check_elementary_modules(void)
{
   char *entries = strdup(EFL_STATIC_ELEMENTARY_MODULES);
   char *entry;
   char *save = NULL;

   for (entry = strtok_r(entries, " ", &save); entry; entry = strtok_r(NULL, " ", &save))
     {
        char label[64];
        char *equal = strchr(entry, '=');

        snprintf(label, sizeof(label), "elementary-module-%.*s", (int)(equal - entry), entry);
        _check(label, _module_resolves("elementary/modules", entry));
     }
   free(entries);
}

/* the modules are registered by elm_init(). The theme and the configuration
 * come from the build tree, as nothing is installed in the test prefix. The
 * access module is loaded by the first thing said in access mode, the
 * prefs module by elm_init(): each life of elementary finds them again */
static void
_check_elementary(void)
{
   int life;

   setenv("ELM_ENGINE", "buffer", 1);
   setenv("ELM_MODULES", "prefs>prefs_iface:access_output>access/api", 1);
   setenv("ELM_DATA_DIR", ELM_STATIC_DATA_DIR, 1);

   for (life = 0; life < 2; life++)
     {
        char label[64];
        Evas_Object *win;
        Evas_Object *prefs;

        _log_unexpected_errors = 0;
        eina_log_print_cb_set(_log_filter, NULL);
        snprintf(label, sizeof(label), "elementary-init-%d", life);
        _check(label, elm_init(0, NULL) > 0);
        if (life == 0) _check_elementary_modules();

        win = elm_win_add(NULL, "static", ELM_WIN_BASIC);
        prefs = win ? elm_prefs_add(win) : NULL;
        snprintf(label, sizeof(label), "elementary-prefs-%d", life);
        _check(label, !!prefs);

        _log_problems = 0;
        elm_config_access_set(EINA_TRUE);
        elm_access_say(NULL);
        elm_config_access_set(EINA_FALSE);
        snprintf(label, sizeof(label), "elementary-access-%d", life);
        _check(label, _log_problems == 0);

        if (win) evas_object_del(win);
        elm_shutdown();
        eina_log_print_cb_set(_log_filter, NULL);
        snprintf(label, sizeof(label), "elementary-errors-%d", life);
        _check(label, _log_unexpected_errors == 0);
     }
}

/* an emotion engine is a module found by name when an object asks for it,
 * and registers itself when it is loaded: the object only works when both
 * happened, and again after emotion went through a shutdown. The plugins
 * installed on the host are not what is tested: without any, gstreamer
 * starts at once instead of loading every library they need */
static void
_check_emotion(void)
{
   char *engines = strdup(EFL_STATIC_EMOTION_ENGINES);
   char *name;
   char *save = NULL;
   int life;

   setenv("GST_PLUGIN_SYSTEM_PATH_1_0", "/nonexistent", 1);
   setenv("GST_PLUGIN_PATH_1_0", "/nonexistent", 1);
   setenv("GST_REGISTRY_1_0", "/nonexistent/registry.bin", 1);
   setenv("GST_REGISTRY_FORK", "no", 1);
   for (life = 0; life < 2; life++)
     {
        char label[64];
        Ecore_Evas *ee;
        Evas_Object *unknown;

        snprintf(label, sizeof(label), "emotion-init-%d", life);
        _check(label, emotion_init() > 0);
        ee = ecore_evas_buffer_new(64, 64);
        for (name = strtok_r(engines, " ", &save); name; name = strtok_r(NULL, " ", &save))
          {
             Evas_Object *video = ee ? emotion_object_add(ecore_evas_get(ee)) : NULL;

             snprintf(label, sizeof(label), "emotion-engine-%s-%d", name, life);
             /* any visualization mode is supported by an object with an engine
              * and by none without */
             _check(label, video && emotion_object_init(video, name) &&
                    emotion_object_vis_supported(video, EMOTION_VIS_NONE));
             if (video) evas_object_del(video);
          }
        /* an engine that is not built in is looked up in the table, never in
         * a module directory (the strace runner fails on any), and emotion
         * falls back on another engine when there is one */
        snprintf(label, sizeof(label), "emotion-unknown-%d", life);
        unknown = ee ? emotion_object_add(ecore_evas_get(ee)) : NULL;
        _check(label, unknown && (emotion_object_init(unknown, "no_such_engine") ==
                                  (EFL_STATIC_EMOTION_ENGINES[0] != '\0')));
        if (unknown) evas_object_del(unknown);
        if (ee) ecore_evas_free(ee);
        emotion_shutdown();
        free(engines);
        engines = strdup(EFL_STATIC_EMOTION_ENGINES);
        save = NULL;
     }
   free(engines);
}

/* The few fontconfig calls the test needs, declared here: the application
 * side has no fontconfig header, the bundled copy is only installed as code
 * in the archive. */
typedef struct _Static_Fc_Font_Set
{
   int nfont;
   int sfont;
   void **fonts;
} Static_Fc_Font_Set;

extern int FcInit(void);
extern unsigned char *FcConfigFilename(const unsigned char *name);
extern void *FcPatternCreate(void);
extern void FcPatternDestroy(void *pattern);
extern void *FcObjectSetBuild(const char *first, ...);
extern void FcObjectSetDestroy(void *object_set);
extern Static_Fc_Font_Set *FcFontList(void *config, void *pattern, void *object_set);
extern void FcFontSetDestroy(Static_Fc_Font_Set *font_set);
extern void FcStrFree(unsigned char *str);

/* the bundled fontconfig reads the configuration of the host, not one under
 * the prefix, and finds the fonts that configuration lists */
static void
_check_fontconfig(void)
{
   unsigned char *config_file;
   Static_Fc_Font_Set *fonts = NULL;
   void *pattern;
   void *properties;

   _check("fontconfig-init", FcInit());
   config_file = FcConfigFilename(NULL);
   _check("fontconfig-host-config",
          config_file && !strncmp((char *)config_file, "/etc/fonts/", 11));
   if (config_file)
     FcStrFree(config_file);

   pattern = FcPatternCreate();
   properties = FcObjectSetBuild("family", (char *)NULL);
   if (pattern && properties)
     fonts = FcFontList(NULL, pattern, properties);
   _check("fontconfig_finds_system_fonts", fonts && (fonts->nfont > 0));
   if (fonts)
     FcFontSetDestroy(fonts);
   if (properties)
     FcObjectSetDestroy(properties);
   if (pattern)
     FcPatternDestroy(pattern);
}

/* The few LuaJIT and OpenSSL calls the test needs, declared here: the
 * application side has no header of the bundled copies. */
extern void *luaL_newstate(void);
extern int luaJIT_setmode(void *state, int index, int mode);
extern void lua_close(void *state);
extern void *TLS_client_method(void);
extern void *SSL_CTX_new(const void *method);
extern void SSL_CTX_free(void *ctx);
extern void *SSL_new(void *ctx);
extern void SSL_free(void *ssl);
extern void *EVP_CIPHER_CTX_new(void);
extern void EVP_CIPHER_CTX_free(void *ctx);
extern const void *EVP_aes_128_cbc(void);
extern int EVP_EncryptInit_ex(void *ctx, const void *cipher, void *engine,
                              const unsigned char *key, const unsigned char *iv);
extern const char *X509_get_default_cert_dir(void);
extern int SSL_CTX_set_default_verify_paths(void *ctx);
extern void *SSL_CTX_get_cert_store(const void *ctx);
extern void *X509_STORE_get1_all_certs(void *store);
extern int OPENSSL_sk_num(const void *stack);
extern void OPENSSL_sk_pop_free(void *stack, void (*free_func)(void *));
extern void X509_free(void *cert);

/* a CA directory is read lazily by hash, so it is checked for the
 * hash-named entries (eight hexadecimal digits, a dot, a number) that
 * OpenSSL looks certificates up by */
static Eina_Bool
_ca_dir_has_hashed_entry(const char *dir)
{
   struct dirent *entry;
   Eina_Bool found = EINA_FALSE;
   DIR *handle;

   if (!dir)
     return EINA_FALSE;
   handle = opendir(dir);
   if (!handle)
     return EINA_FALSE;
   while (!found && (entry = readdir(handle)))
     {
        const char *name = entry->d_name;
        int i;

        for (i = 0; i < 8; i++)
          {
             if (!isxdigit((unsigned char)name[i]))
               break;
          }
        found = (i == 8) && (name[8] == '.') && isdigit((unsigned char)name[9]);
     }
   closedir(handle);
   return found;
}

/* the bundled LuaJIT runs a state, and the bundled OpenSSL creates a
 * session and a cipher, and finds CA certificates where the host keeps
 * them rather than under the prefix of EFL: the default verify paths load,
 * and either the default CA file filled the store with certificates or the
 * default CA directory holds hashed entries */
static void
_check_luajit_openssl(void)
{
   const unsigned char key[16] = { 0 };
   const unsigned char iv[16] = { 0 };
   void *state = luaL_newstate();
   void *ctx = SSL_CTX_new(TLS_client_method());
   void *ssl = ctx ? SSL_new(ctx) : NULL;
   void *cipher_ctx = EVP_CIPHER_CTX_new();
   void *certs;
   Eina_Bool ca_ok = EINA_FALSE;

   _check("luajit-state", state && luaJIT_setmode(state, 0, 0x0100));
   if (state)
     lua_close(state);

   _check("openssl-session", ssl != NULL);
   if (ssl)
     SSL_free(ssl);

   _check("openssl-cipher",
          cipher_ctx && EVP_EncryptInit_ex(cipher_ctx, EVP_aes_128_cbc(), NULL, key, iv));
   if (cipher_ctx)
     EVP_CIPHER_CTX_free(cipher_ctx);

   if (ctx && (SSL_CTX_set_default_verify_paths(ctx) == 1))
     {
        certs = X509_STORE_get1_all_certs(SSL_CTX_get_cert_store(ctx));
        if (certs)
          {
             ca_ok = (OPENSSL_sk_num(certs) > 0);
             OPENSSL_sk_pop_free(certs, X509_free);
          }
        if (!ca_ok)
          ca_ok = _ca_dir_has_hashed_entry(X509_get_default_cert_dir());
     }
   _check("openssl_default_ca_path_exists", ca_ok);
   if (ctx)
     SSL_CTX_free(ctx);
}

#ifdef EFL_STATIC_XKB
/* the bundled xkbcommon compiles a keymap from the rules of the host, which
 * live in /usr/share/X11/xkb, not under the prefix of EFL */
static void
_check_xkbcommon(void)
{
   struct xkb_rule_names names = { "evdev", NULL, "us", NULL, NULL };
   struct xkb_context *context = xkb_context_new(XKB_CONTEXT_NO_FLAGS);
   struct xkb_keymap *keymap = NULL;

   if (context)
     keymap = xkb_keymap_new_from_names(context, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
   _check("xkb_keymap_from_system_rules", keymap != NULL);
   if (keymap)
     xkb_keymap_unref(keymap);
   if (context)
     xkb_context_unref(context);
}
#endif

#ifdef EFL_STATIC_DRM2
/* ecore_drm2 calls libdrm through pointers that, in a build of shared
 * libraries, are looked up in a libdrm opened by name. In the bundle they are
 * the functions linked in: the pointers must be the addresses of the
 * functions of this program, a libdrm of the system opened by name has
 * others. libdrm has no header on the application side, so it is declared
 * here. */
extern void *(*sym_drmModeGetResources)(int fd);
extern int (*sym_drmIoctl)(int fd, unsigned long request, void *arg);
extern int (*sym_drmGetCap)(int fd, uint64_t capability, uint64_t *value);
extern void *drmModeGetResources(int fd);
extern int drmIoctl(int fd, unsigned long request, void *arg);
extern int drmGetCap(int fd, uint64_t capability, uint64_t *value);

static void
_check_ecore_drm2(void)
{
   Eina_Bool init = ecore_drm2_init() > 0;

   _check("ecore_drm2-init", init);
   _check("ecore_drm2-libdrm-linked",
          init &&
          ((void *)sym_drmModeGetResources == (void *)drmModeGetResources) &&
          ((void *)sym_drmIoctl == (void *)drmIoctl) &&
          ((void *)sym_drmGetCap == (void *)drmGetCap));
   if (init)
     ecore_drm2_shutdown();
}
#endif

#ifdef EFL_STATIC_LIBINPUT
# include <stdarg.h>

/* The input libraries libinput builds on, declared here: the application
 * side has no header of the bundled copies. libudev is the one of the
 * system. */
typedef struct _Static_Libinput_Interface
{
   int (*open_restricted)(const char *path, int flags, void *data);
   void (*close_restricted)(int fd, void *data);
} Static_Libinput_Interface;

extern void *udev_new(void);
extern void *udev_unref(void *udev);
extern void *libevdev_new(void);
extern void libevdev_free(void *dev);
extern void *mtdev_new_open(int fd);
extern void *libinput_udev_create_context(const Static_Libinput_Interface *interface,
                                          void *user_data, void *udev);
extern int libinput_udev_assign_seat(void *context, const char *seat_id);
extern void *libinput_unref(void *context);
extern void libinput_log_set_handler(void *context,
                                     void (*log_handler)(void *context, int priority,
                                                         const char *format, va_list args));

static unsigned int _libinput_errors = 0;

static void
_libinput_log(void *context EINA_UNUSED, int priority, const char *format EINA_UNUSED,
              va_list args EINA_UNUSED)
{
   /* LIBINPUT_LOG_PRIORITY_ERROR */
   if (priority >= 30)
     _libinput_errors++;
}

static int
_input_open_denied(const char *path EINA_UNUSED, int flags EINA_UNUSED,
                   void *data EINA_UNUSED)
{
   return -1;
}

static void
_input_close(int fd EINA_UNUSED, void *data EINA_UNUSED)
{
}

static const Static_Libinput_Interface _input_interface =
{
   _input_open_denied,
   _input_close
};

/* a libinput context is created and attached to a seat, which loads the
 * device quirks from the data directory of EFL, or from where
 * LIBINPUT_QUIRKS_DIR says (the build tree, where nothing is installed);
 * no device is opened. A quirks file the library cannot read is an error */
static void
_check_libinput(void)
{
   void *udev;
   void *context;
   void *evdev = libevdev_new();

   setenv("LIBINPUT_QUIRKS_DIR", EFL_STATIC_LIBINPUT_QUIRKS_DIR, 0);
   udev = udev_new();
   context = udev ? libinput_udev_create_context(&_input_interface, NULL, udev) : NULL;
   if (context)
     libinput_log_set_handler(context, _libinput_log);

   _check("libevdev-new", evdev != NULL);
   if (evdev)
     libevdev_free(evdev);
   /* a descriptor that is not a device is refused */
   _check("mtdev-refuses-bad-fd", mtdev_new_open(-1) == NULL);
   _check("libinput-context", context != NULL);
   _check("libinput-seat", context && (libinput_udev_assign_seat(context, "seat0") == 0));
   _check("libinput-quirks", _libinput_errors == 0);
   if (context)
     libinput_unref(context);
   if (udev)
     udev_unref(udev);
}
#endif

static unsigned int _efreet_cache_warnings = 0;

static void
_log_efreet_warnings_count(const Eina_Log_Domain *d, Eina_Log_Level level,
                           const char *file, const char *fnc, int line,
                           const char *fmt, void *data, va_list args)
{
   if ((level == EINA_LOG_LEVEL_WARN) && !strcmp(d->name, "efreet_cache"))
     _efreet_cache_warnings++;
   _log_filter(d, level, file, fnc, line, fmt, data, args);
}

/* efreet reads the caches of an installed efreetd but never contacts it:
 * no wait on an efreetd that is not there, and one warning for the missing
 * caches, the mime one included, over the whole life of the process */
static void
_check_efreet_no_efreetd(void)
{
   double t;
   Eina_Bool fast;
   Eina_Bool none;
   Eina_Bool mime_none;
   unsigned int mime_warnings;
   int level;
   int i;

   level = eina_log_domain_level_get("efreet_cache");
   eina_log_print_cb_set(_log_efreet_warnings_count, NULL);
   eina_log_domain_level_set("efreet_cache", EINA_LOG_LEVEL_WARN);
   fast = EINA_TRUE;
   none = EINA_TRUE;
   mime_none = EINA_FALSE;
   mime_warnings = 0;
   for (i = 0; i < 2; i++)
     {
        t = ecore_time_get();
        if (efreet_init() <= 0) fast = EINA_FALSE;
        if (ecore_time_get() - t >= 1.0) fast = EINA_FALSE;
        if (i == 0)
          {
             efreet_mime_init();
             mime_none = !efreet_mime_type_get("/");
             mime_warnings = _efreet_cache_warnings;
          }
        if (efreet_icon_path_find("hicolor", "folder", 48)) none = EINA_FALSE;
        if (efreet_icon_path_find("hicolor", "folder", 48)) none = EINA_FALSE;
        if (i == 0)
          {
             efreet_cache_disable();
             efreet_cache_enable();
             efreet_mime_shutdown();
             efreet_shutdown();
          }
     }
   efreet_shutdown();
   eina_log_domain_level_set("efreet_cache", level);
   eina_log_print_cb_set(_log_filter, NULL);
   _check("efreet-no-efreetd",
          fast && none && mime_none && (mime_warnings == 1) &&
          (_efreet_cache_warnings == 1));
}

static unsigned int _ethumb_client_warnings = 0;
static unsigned int _ethumb_client_calls = 0;
static unsigned int _ethumb_client_freed = 0;
static Eina_Bool _ethumb_client_reported = EINA_FALSE;
static Eina_Bool _ethumb_client_succeeded = EINA_FALSE;

static void
_log_ethumb_client_warnings_count(const Eina_Log_Domain *d, Eina_Log_Level level,
                                  const char *file, const char *fnc, int line,
                                  const char *fmt, void *data, va_list args)
{
   if ((level == EINA_LOG_LEVEL_WARN) && !strcmp(d->name, "ethumb_client"))
     _ethumb_client_warnings++;
   _log_filter(d, level, file, fnc, line, fmt, data, args);
}

static void
_ethumb_client_connected(void *data EINA_UNUSED, Ethumb_Client *client EINA_UNUSED,
                         Eina_Bool success)
{
   _ethumb_client_reported = EINA_TRUE;
   if (success) _ethumb_client_succeeded = EINA_TRUE;
}

static void
_ethumb_client_data_free(void *data EINA_UNUSED)
{
   _ethumb_client_freed++;
}

/* there is no ethumbd to start: the connection fails before the call
 * returns, the callback told first, with one warning for the process */
static void
_check_ethumb_client_no_ethumbd(void)
{
   Ethumb_Client *client;
   unsigned int errors = _log_unexpected_total;
   int level;
   Eina_Bool ok = EINA_TRUE;
   int i;

   if (!ethumb_client_init())
     {
        _check("ethumb-client-no-ethumbd", EINA_FALSE);
        return;
     }
   level = eina_log_domain_level_get("ethumb_client");
   eina_log_print_cb_set(_log_ethumb_client_warnings_count, NULL);
   eina_log_domain_level_set("ethumb_client", EINA_LOG_LEVEL_WARN);
   for (i = 0; i < 2; i++)
     {
        _ethumb_client_reported = EINA_FALSE;
        client = ethumb_client_connect(_ethumb_client_connected, NULL,
                                       _ethumb_client_data_free);
        if (client || !_ethumb_client_reported) ok = EINA_FALSE;
        _ethumb_client_calls++;
        if (_ethumb_client_freed != _ethumb_client_calls) ok = EINA_FALSE;
     }
   eina_log_domain_level_set("ethumb_client", level);
   eina_log_print_cb_set(_log_filter, NULL);
   ethumb_client_shutdown();
   _check("ethumb-client-no-ethumbd",
          ok && !_ethumb_client_succeeded && (_ethumb_client_warnings == 1) &&
          (_log_unexpected_total == errors));
}

static Ecore_Timer *_net_dialer_timer = NULL;
static Eina_Bool _net_dialer_connected = EINA_FALSE;

static void
_net_dialer_connected_cb(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   _net_dialer_connected = EINA_TRUE;
   ecore_main_loop_quit();
}

static Eina_Bool
_net_dialer_timeout_cb(void *data EINA_UNUSED)
{
   _net_dialer_timer = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* a dial with no proxy configured goes straight to the server: the proxy
 * helper is not built, so asking it would be an exec the test rejects */
static void
_check_net_dial_no_proxy_helper(void)
{
   Eo *loop;
   Eo *server;
   Eo *dialer;
   Eina_Bool ok = EINA_FALSE;

   if (!ecore_con_init())
     {
        _check("net-dial-no-proxy-helper", EINA_FALSE);
        return;
     }
   loop = efl_main_loop_get();
   server = efl_add(EFL_NET_SERVER_TCP_CLASS, loop);
   if (server && !efl_net_server_serve(server, "127.0.0.1:0"))
     {
        dialer = efl_add(EFL_NET_DIALER_TCP_CLASS, loop,
                         efl_event_callback_add(efl_added,
                                                EFL_NET_DIALER_EVENT_DIALER_CONNECTED,
                                                _net_dialer_connected_cb, NULL));
        _net_dialer_connected = EINA_FALSE;
        _net_dialer_timer = ecore_timer_add(5.0, _net_dialer_timeout_cb, NULL);
        if (dialer && !efl_net_dialer_dial(dialer, efl_net_server_address_get(server)))
          {
             ecore_main_loop_begin();
             ok = _net_dialer_connected;
          }
        if (_net_dialer_timer) ecore_timer_del(_net_dialer_timer);
        _net_dialer_timer = NULL;
        efl_del(dialer);
     }
   efl_del(server);
   ecore_con_shutdown();
   _check("net-dial-no-proxy-helper", ok);
}

int
main(void)
{
   Ecore_Evas *ee;
   Evas *e;
   Eina_List *listed;
   char *loaders;
   char *savers;
   char *engines;
   char *name;
   char *save = NULL;
   char path[PATH_MAX];

   eina_log_print_cb_set(_log_filter, NULL);
   _check_ecore_system();

   if (!ecore_evas_init()) return 1;

   _check("engine", evas_render_method_lookup("buffer") != 0);
   listed = evas_render_method_list();
   _check("engine-listed-buffer", _engine_listed(listed, "buffer"));

   engines = strdup(EFL_STATIC_GL_ENGINES);
   for (name = strtok_r(engines, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];

        snprintf(label, sizeof(label), "engine-%s", name);
        _check(label, evas_render_method_lookup(name) != 0);
        snprintf(label, sizeof(label), "engine-listed-%s", name);
        _check(label, _engine_listed(listed, name));
     }
   free(engines);
   save = NULL;
   evas_render_method_list_free(listed);

   _check_efreet_no_efreetd();
   _check_ethumb_client_no_ethumbd();
   _check_net_dial_no_proxy_helper();
   _check_ecore_evas_engines();
   _check_ecore_evas_modules();
   _check_ecore_imf();
   _check_elementary();
   _check_emotion();
   _check_fontconfig();
   _check_luajit_openssl();
#ifdef EFL_STATIC_XKB
   _check_xkbcommon();
#endif
#ifdef EFL_STATIC_LIBINPUT
   _check_libinput();
#endif
#ifdef EFL_STATIC_EEZE
   _check_eeze();
#endif
#ifdef EFL_STATIC_DRM2
   _check_ecore_drm2();
#endif
#ifdef EFL_STATIC_WL2
   _check_ecore_wl2();
#endif
#ifdef EFL_STATIC_BUFFER
   _check_ecore_buffer();
   _check_ecore_buffer_no_bq_mgr();
#endif

   ee = ecore_evas_buffer_new(64, 64);
   _check("canvas", !!ee);
   if (!ee) return 1;
   e = ecore_evas_get(ee);

   loaders = strdup(EFL_STATIC_LOADERS);
   for (name = strtok_r(loaders, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];
        Eina_Bool ok;

        snprintf(label, sizeof(label), "loader-%s", name);
        if (!strcmp(name, "eet"))
          {
             ok = _eet_image_loads(e);
          }
        else if (!strcmp(name, "tiff"))
          {
             ok = _tiff_loads(e);
          }
        else if (!strcmp(name, "jp2k"))
          {
             snprintf(path, sizeof(path), "%s/src/tests/evas/images/train.j2k",
                      TESTS_ROOT_DIR);
             ok = _image_loads(e, path, NULL);
          }
        else
          {
             snprintf(path, sizeof(path), "%s/src/tests/evas/images/Pic4.%s",
                      TESTS_ROOT_DIR, name);
             ok = _image_loads(e, path, NULL);
          }
        _check(label, ok);
     }
   free(loaders);

   savers = strdup(EFL_STATIC_SAVERS);
   for (name = strtok_r(savers, " ", &save); name; name = strtok_r(NULL, " ", &save))
     {
        char label[64];

        snprintf(label, sizeof(label), "saver-%s", name);
        _check(label, _image_saves(e, name));
     }
   free(savers);
   save = NULL;

   ecore_evas_free(ee);

   /* a second evas life with eina still alive must find its modules again */
   eina_init();
   ecore_evas_shutdown();
   _check("reinit", ecore_evas_init() && (evas_render_method_lookup("buffer") != 0));
   ee = ecore_evas_buffer_new(64, 64);
   snprintf(path, sizeof(path), "%s/src/tests/evas/images/Pic4.png", TESTS_ROOT_DIR);
   _check("reinit-loader", ee && _image_loads(ecore_evas_get(ee), path, NULL));
   if (ee) ecore_evas_free(ee);

   ecore_evas_shutdown();
   ecore_shutdown();
   eina_shutdown();
   _check("log-errors", _log_unexpected_total == 0);
   return _failures ? 1 : 0;
}
