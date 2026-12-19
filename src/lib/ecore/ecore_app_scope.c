#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdlib.h>

#ifdef HAVE_SYSTEMD
# include <poll.h>
# include <stdint.h>
# include <string.h>
# include <time.h>
#endif

#include "Ecore.h"
#include "ecore_private.h"

/* All a request may take, the reply and the job of the scope included. A
 * user manager that takes longer is stuck, and the caller may hold back a
 * child until the request is over. */
#define APP_SCOPE_TIMEOUT 10.0

struct _Ecore_App_Scope
{
   Ecore_App_Scope_Cb cb;
   const void *data;
   char *unit;
   void *call; // the sd_bus_slot of StartTransientUnit
   void *job_match; // the sd_bus_slot of the match on JobRemoved
   Ecore_Timer *timeout;
   Ecore_Job *failed; // ends a request that could not even be sent
};

static Eina_List *_requests = NULL;

static void
_ecore_app_scope_free(Ecore_App_Scope *scope);

static void
_ecore_app_scope_end(Ecore_App_Scope *scope, const char *unit)
{
   _requests = eina_list_remove(_requests, scope);
   scope->cb((void *)scope->data, scope, unit);
   _ecore_app_scope_free(scope);
}

static void
_ecore_app_scope_cb_failed(void *data)
{
   Ecore_App_Scope *scope = data;

   scope->failed = NULL;
   _ecore_app_scope_end(scope, NULL);
}

static void
_ecore_app_scope_fail_later(Ecore_App_Scope *scope)
{
   scope->failed = ecore_job_add(_ecore_app_scope_cb_failed, scope);
}

#ifdef HAVE_SYSTEMD
/* libsystemd is loaded when first needed, as for sd_notify() in ecore.c:
 * its types are declared here as its ABI has them. */
typedef struct _sd_bus sd_bus;
typedef struct _sd_bus_message sd_bus_message;
typedef struct _sd_bus_slot sd_bus_slot;

typedef struct
{
   const char *name;
   const char *message;
   int _need_free;
} Sd_Bus_Error;

typedef union
{
   unsigned char bytes[16];
   uint64_t qwords[2];
} Sd_Id128;

typedef int (*Sd_Bus_Message_Handler)(sd_bus_message *m, void *data, Sd_Bus_Error *err);

static struct
{
   Eina_Module *lib;
   int (*bus_open_user)(sd_bus **bus);
   sd_bus *(*bus_flush_close_unref)(sd_bus *bus);
   int (*bus_get_fd)(sd_bus *bus);
   int (*bus_get_events)(sd_bus *bus);
   int (*bus_get_timeout)(sd_bus *bus, uint64_t *usec);
   int (*bus_process)(sd_bus *bus, sd_bus_message **r);
   int (*bus_message_new_method_call)(sd_bus *bus, sd_bus_message **m,
                                      const char *dest, const char *path,
                                      const char *iface, const char *member);
   int (*bus_message_append)(sd_bus_message *m, const char *types, ...);
   int (*bus_message_read)(sd_bus_message *m, const char *types, ...);
   const Sd_Bus_Error *(*bus_message_get_error)(sd_bus_message *m);
   sd_bus_message *(*bus_message_unref)(sd_bus_message *m);
   int (*bus_call_async)(sd_bus *bus, sd_bus_slot **slot, sd_bus_message *m,
                         Sd_Bus_Message_Handler cb, void *data, uint64_t usec);
   int (*bus_add_match_async)(sd_bus *bus, sd_bus_slot **slot,
                              const char *match, Sd_Bus_Message_Handler cb,
                              Sd_Bus_Message_Handler install_cb, void *data);
   sd_bus_slot *(*bus_slot_unref)(sd_bus_slot *slot);
   int (*id128_randomize)(Sd_Id128 *ret);
   Eina_Bool tried : 1;
} _sd;

static sd_bus *_bus = NULL;
static Ecore_Fd_Handler *_bus_fd_handler = NULL;
static Ecore_Timer *_bus_timer = NULL;
static Ecore_Job *_bus_close_job = NULL;

static Eina_Bool
_ecore_app_scope_sd_load(void)
{
   if (_sd.lib) return EINA_TRUE;
   if (_sd.tried) return EINA_FALSE;
   _sd.tried = EINA_TRUE;
   _sd.lib = eina_module_new("libsystemd.so.0");
   if ((!_sd.lib) || (!eina_module_load(_sd.lib))) goto fail;
#define SYM(f) \
   if (!(*(void **)(&_sd.f) = eina_module_symbol_get(_sd.lib, "sd_" #f))) goto fail
   SYM(bus_open_user);
   SYM(bus_flush_close_unref);
   SYM(bus_get_fd);
   SYM(bus_get_events);
   SYM(bus_get_timeout);
   SYM(bus_process);
   SYM(bus_message_new_method_call);
   SYM(bus_message_append);
   SYM(bus_message_read);
   SYM(bus_message_get_error);
   SYM(bus_message_unref);
   SYM(bus_call_async);
   SYM(bus_add_match_async); // libsystemd >= 237
   SYM(bus_slot_unref);
   SYM(id128_randomize);
#undef SYM
   return EINA_TRUE;
fail:
   DBG("no usable libsystemd: processes stay where they are");
   if (_sd.lib) eina_module_free(_sd.lib);
   _sd.lib = NULL;
   return EINA_FALSE;
}

static void
_ecore_app_scope_bus_close(void)
{
   if (_bus_close_job) ecore_job_del(_bus_close_job);
   _bus_close_job = NULL;
   if (_bus_timer) ecore_timer_del(_bus_timer);
   _bus_timer = NULL;
   if (_bus_fd_handler) ecore_main_fd_handler_del(_bus_fd_handler);
   _bus_fd_handler = NULL;
   if (_bus) _sd.bus_flush_close_unref(_bus);
   _bus = NULL;
}

static void
_ecore_app_scope_cb_bus_close(void *data EINA_UNUSED)
{
   _bus_close_job = NULL;
   if (!_requests) _ecore_app_scope_bus_close();
}

static void
_ecore_app_scope_bus_dispatch(void);

static Eina_Bool
_ecore_app_scope_cb_bus_fd(void *data EINA_UNUSED, Ecore_Fd_Handler *fdh EINA_UNUSED)
{
   _ecore_app_scope_bus_dispatch();
   return ECORE_CALLBACK_RENEW;
}

static Eina_Bool
_ecore_app_scope_cb_bus_timer(void *data EINA_UNUSED)
{
   _bus_timer = NULL;
   _ecore_app_scope_bus_dispatch();
   return ECORE_CALLBACK_CANCEL;
}

// the connection is lost: every request is over
static void
_ecore_app_scope_bus_lost(void)
{
   Eina_List *lost = _requests;
   Ecore_App_Scope *scope;

   WRN("the connection to the systemd user manager is lost");
   _requests = NULL;
   _ecore_app_scope_bus_close();
   EINA_LIST_FREE(lost, scope)
     {
        scope->cb((void *)scope->data, scope, NULL);
        _ecore_app_scope_free(scope);
     }
}

// watches what sd-bus waits for: the fd, and a timeout of its own
static void
_ecore_app_scope_bus_arm(int events)
{
   Ecore_Fd_Handler_Flags flags = 0;
   struct timespec now;
   uint64_t usec, now_usec;

   if (events & POLLIN) flags |= ECORE_FD_READ;
   if (events & POLLOUT) flags |= ECORE_FD_WRITE;
   ecore_main_fd_handler_active_set(_bus_fd_handler, flags);
   if (_bus_timer) ecore_timer_del(_bus_timer);
   _bus_timer = NULL;
   if ((_sd.bus_get_timeout(_bus, &usec) <= 0) || (usec == UINT64_MAX)) return;
   // an absolute time on CLOCK_MONOTONIC
   clock_gettime(CLOCK_MONOTONIC, &now);
   now_usec = ((uint64_t)now.tv_sec * 1000000) + (now.tv_nsec / 1000);
   _bus_timer = ecore_timer_add((usec > now_usec) ? (usec - now_usec) / 1000000.0 : 0.0,
                                _ecore_app_scope_cb_bus_timer, NULL);
}

// sd-bus does its work, callbacks included, in sd_bus_process()
static void
_ecore_app_scope_bus_dispatch(void)
{
   int r = 0, events;

   while ((_bus) && ((r = _sd.bus_process(_bus, NULL)) > 0));
   if (!_bus) return;
   events = (r < 0) ? r : _sd.bus_get_events(_bus);
   if (events < 0)
     {
        _ecore_app_scope_bus_lost();
        return;
     }
   _ecore_app_scope_bus_arm(events);
}

static Eina_Bool
_ecore_app_scope_bus_open(void)
{
   int r;

   if (_bus_close_job) ecore_job_del(_bus_close_job);
   _bus_close_job = NULL;
   if (_bus) return EINA_TRUE;
   if (!_ecore_app_scope_sd_load()) return EINA_FALSE;
   r = _sd.bus_open_user(&_bus);
   if (r < 0)
     {
        DBG("no systemd user manager to talk to: %s", strerror(-r));
        _bus = NULL;
        return EINA_FALSE;
     }
   _bus_fd_handler = ecore_main_fd_handler_add(_sd.bus_get_fd(_bus), ECORE_FD_READ,
                                               _ecore_app_scope_cb_bus_fd, NULL,
                                               NULL, NULL);
   if (!_bus_fd_handler)
     {
        _ecore_app_scope_bus_close();
        return EINA_FALSE;
     }
   return EINA_TRUE;
}

static void
_ecore_app_scope_error_log(Ecore_App_Scope *scope, sd_bus_message *m, const char *what)
{
   const Sd_Bus_Error *err = _sd.bus_message_get_error(m);

   WRN("cannot start %s: %s: %s: %s", scope->unit, what,
       err ? err->name : "?", err ? err->message : "?");
}

static int
_ecore_app_scope_cb_started(sd_bus_message *m, void *data, Sd_Bus_Error *err EINA_UNUSED)
{
   Ecore_App_Scope *scope = data;

   if (!_sd.bus_message_get_error(m)) return 0;
   _ecore_app_scope_error_log(scope, m, "StartTransientUnit");
   _ecore_app_scope_end(scope, NULL);
   return 0;
}

// the job of the scope is over: the process is in it if it is "done"
static int
_ecore_app_scope_cb_job_removed(sd_bus_message *m, void *data, Sd_Bus_Error *err EINA_UNUSED)
{
   Ecore_App_Scope *scope = data;
   const char *job = NULL, *unit = NULL, *result = NULL;
   uint32_t id;

   if (_sd.bus_message_read(m, "uoss", &id, &job, &unit, &result) < 0) return 0;
   if (strcmp(unit, scope->unit)) return 0;
   if (strcmp(result, "done"))
     {
        WRN("cannot start %s: its job ended as %s", scope->unit, result);
        _ecore_app_scope_end(scope, NULL);
        return 0;
     }
   _ecore_app_scope_end(scope, scope->unit);
   return 0;
}

static int
_ecore_app_scope_cb_job_match_added(sd_bus_message *m, void *data, Sd_Bus_Error *err EINA_UNUSED)
{
   Ecore_App_Scope *scope = data;

   if (!_sd.bus_message_get_error(m)) return 0;
   _ecore_app_scope_error_log(scope, m, "AddMatch");
   _ecore_app_scope_end(scope, NULL);
   return 0;
}

/* A unit name only holds [a-zA-Z0-9:_.], the rest is escaped as \xNN, '-'
 * included, as it separates the parts of the name, as in systemd-escape. */
static void
_ecore_app_scope_escape(Eina_Strbuf *buf, const char *s)
{
   const unsigned char *p;

   for (p = (const unsigned char *)s; *p; p++)
     {
        if ((((*p >= 'a') && (*p <= 'z')) || ((*p >= 'A') && (*p <= 'Z')) ||
             ((*p >= '0') && (*p <= '9')) || (*p == ':') || (*p == '_') ||
             (*p == '.')) && (!((*p == '.') && (p == (const unsigned char *)s))))
          eina_strbuf_append_char(buf, *p);
        else
          eina_strbuf_append_printf(buf, "\\x%02x", *p);
     }
}

static char *
_ecore_app_scope_unit_name(const char *launcher, const char *app_id)
{
   Eina_Strbuf *buf = eina_strbuf_new();
   Sd_Id128 id;

   if (!buf) return NULL;
   if (_sd.id128_randomize(&id) < 0)
     {
        eina_strbuf_free(buf);
        return NULL;
     }
   eina_strbuf_append(buf, "app-");
   if (launcher)
     {
        _ecore_app_scope_escape(buf, launcher);
        eina_strbuf_append_char(buf, '-');
     }
   _ecore_app_scope_escape(buf, app_id);
   eina_strbuf_append_printf(buf, "-%016llx.scope", (unsigned long long)id.qwords[0]);
   return eina_strbuf_string_steal(buf);
}

static Eina_Bool
_ecore_app_scope_send(Ecore_App_Scope *scope, pid_t pid, const char *slice)
{
   sd_bus_message *m = NULL;
   int r;

   /* before the call, so that the daemon has the match when the job ends.
    * no arg2= on the unit: a backslash in it is not read the same by sd-bus
    * and the bus daemon */
   r = _sd.bus_add_match_async(_bus, (sd_bus_slot **)&scope->job_match,
                               "type='signal',sender='org.freedesktop.systemd1',"
                               "path='/org/freedesktop/systemd1',"
                               "interface='org.freedesktop.systemd1.Manager',"
                               "member='JobRemoved'",
                               _ecore_app_scope_cb_job_removed,
                               _ecore_app_scope_cb_job_match_added, scope);
   if (r < 0) return EINA_FALSE;
   r = _sd.bus_message_new_method_call(_bus, &m, "org.freedesktop.systemd1",
                                       "/org/freedesktop/systemd1",
                                       "org.freedesktop.systemd1.Manager",
                                       "StartTransientUnit");
   if (r < 0) return EINA_FALSE;
   r = _sd.bus_message_append(m, "ssa(sv)a(sa(sv))", scope->unit, "fail",
                              2, "PIDs", "au", 1, (uint32_t)pid,
                              "Slice", "s", slice ? slice : "app.slice",
                              0);
   if (r >= 0)
     r = _sd.bus_call_async(_bus, (sd_bus_slot **)&scope->call, m,
                            _ecore_app_scope_cb_started, scope, 0);
   _sd.bus_message_unref(m);
   return r >= 0;
}

static Eina_Bool
_ecore_app_scope_cb_timeout(void *data)
{
   Ecore_App_Scope *scope = data;

   scope->timeout = NULL;
   WRN("cannot start %s: the systemd user manager did not answer", scope->unit);
   _ecore_app_scope_end(scope, NULL);
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Bool
_ecore_app_scope_start(Ecore_App_Scope *scope, pid_t pid, const char *launcher,
                       const char *app_id, const char *slice)
{
   if (!_ecore_app_scope_bus_open()) return EINA_FALSE;
   scope->unit = _ecore_app_scope_unit_name(launcher, app_id);
   if ((!scope->unit) || (!_ecore_app_scope_send(scope, pid, slice))) return EINA_FALSE;
   scope->timeout = ecore_timer_add(APP_SCOPE_TIMEOUT, _ecore_app_scope_cb_timeout, scope);
   // not sd_bus_process(): it could end the request before attach returns
   _ecore_app_scope_bus_arm(_sd.bus_get_events(_bus));
   return EINA_TRUE;
}
#endif

static void
_ecore_app_scope_free(Ecore_App_Scope *scope)
{
#ifdef HAVE_SYSTEMD
   if (scope->call) _sd.bus_slot_unref(scope->call);
   if (scope->job_match) _sd.bus_slot_unref(scope->job_match);
   if ((!_requests) && (_bus) && (!_bus_close_job))
     _bus_close_job = ecore_job_add(_ecore_app_scope_cb_bus_close, NULL);
#endif
   if (scope->timeout) ecore_timer_del(scope->timeout);
   if (scope->failed) ecore_job_del(scope->failed);
   free(scope->unit);
   free(scope);
}

EAPI Ecore_App_Scope *
ecore_app_scope_attach(pid_t pid, const char *launcher, const char *app_id,
                       const char *slice, Ecore_App_Scope_Cb cb, const void *data)
{
   Ecore_App_Scope *scope;

   EINA_MAIN_LOOP_CHECK_RETURN_VAL(NULL);
   EINA_SAFETY_ON_TRUE_RETURN_VAL(pid <= 0, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(app_id, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(cb, NULL);

   scope = calloc(1, sizeof(Ecore_App_Scope));
   if (!scope) return NULL;
   scope->cb = cb;
   scope->data = data;
   _requests = eina_list_append(_requests, scope);
#ifdef HAVE_SYSTEMD
   if (_ecore_app_scope_start(scope, pid, launcher, app_id, slice)) return scope;
   if (scope->call) _sd.bus_slot_unref(scope->call);
   if (scope->job_match) _sd.bus_slot_unref(scope->job_match);
   scope->call = scope->job_match = NULL;
#else
   (void)launcher;
   (void)slice;
#endif
   _ecore_app_scope_fail_later(scope);
   return scope;
}

EAPI void
ecore_app_scope_cancel(Ecore_App_Scope *scope)
{
   EINA_MAIN_LOOP_CHECK_RETURN;
   EINA_SAFETY_ON_NULL_RETURN(scope);

   _requests = eina_list_remove(_requests, scope);
   _ecore_app_scope_free(scope);
}

void
_ecore_app_scope_shutdown(void)
{
   Ecore_App_Scope *scope;

   EINA_LIST_FREE(_requests, scope)
     _ecore_app_scope_free(scope);
#ifdef HAVE_SYSTEMD
   _ecore_app_scope_bus_close();
   if (_sd.lib) eina_module_free(_sd.lib);
   memset(&_sd, 0, sizeof(_sd));
#endif
}
