#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <string.h>

#include <Ecore.h>
#include <Ecore_Con.h>

#include "ecore_con_suite.h"

typedef struct _Http_Server Http_Server;

struct _Http_Server
{
   Eo *server;
   char address[64];
   unsigned int requests;
};

static unsigned int _log_errors = 0;

static void
_http_client_can_read_changed(void *data EINA_UNUSED, const Efl_Event *ev)
{
   static const char answer[] =
     "HTTP/1.1 200 OK\r\nContent-Length: 0\r\nConnection: close\r\n\r\n";
   Eina_Slice slice = { .mem = answer, .len = sizeof(answer) - 1 };
   char buf[4096];
   Eina_Rw_Slice rw = { .mem = buf, .len = sizeof(buf) };

   if (!efl_io_reader_can_read_get(ev->object)) return;
   if (efl_io_reader_read(ev->object, &rw)) return;
   if (!eina_rw_slice_find(rw, (Eina_Slice)EINA_SLICE_STR_LITERAL("\r\n\r\n"))) return;

   efl_io_writer_write(ev->object, &slice, NULL);
   efl_io_closer_close(ev->object);
   efl_unref(ev->object);
}

static void
_http_server_client_add(void *data, const Efl_Event *ev)
{
   Http_Server *hs = data;
   Eo *client = ev->info;

   hs->requests++;
   efl_ref(client);
   efl_event_callback_add(client, EFL_IO_READER_EVENT_CAN_READ_CHANGED,
                          _http_client_can_read_changed, NULL);
}

static void
_dialer_closed(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   ecore_main_loop_quit();
}

static Eina_Bool
_run_for_done(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_run_for(double seconds)
{
   ecore_timer_add(seconds, _run_for_done, NULL);
   ecore_main_loop_begin();
}

static Eo *
_dialer_dial(const Http_Server *hs)
{
   Eo *dialer;

   dialer = efl_add(EFL_NET_DIALER_HTTP_CLASS, efl_main_loop_get());
   fail_if(!dialer);
   fail_if(efl_net_dialer_dial(dialer, hs->address) != 0);
   return dialer;
}

static void
_dialer_fetch(const Http_Server *hs)
{
   Eo *dialer = _dialer_dial(hs);

   efl_event_callback_add(dialer, EFL_IO_CLOSER_EVENT_CLOSED, _dialer_closed, NULL);
   ecore_main_loop_begin();
   fail_if(!efl_io_closer_closed_get(dialer));
   efl_del(dialer);
}

static void
_log_count_errors(const Eina_Log_Domain *d, Eina_Log_Level level, const char *file,
                  const char *fnc, int line, const char *fmt, void *data, va_list args)
{
   if (level <= EINA_LOG_LEVEL_ERR) _log_errors++;
   eina_log_print_cb_stderr(d, level, file, fnc, line, fmt, data, args);
}

/* The proxy lookup of a dialer runs in a thread and the dialer starts its
 * request when the main loop delivers the answer. A dialer closed in
 * between must not start: it would send a request nobody waits for, and
 * once deleted it would stay in the curl multi list of the process, which
 * would then never be empty again. */
EFL_START_TEST(efl_net_dialer_http_test_closed_during_proxy_lookup)
{
   Http_Server hs = { NULL, "", 0 };
   Eo *closed_early;

   hs.server = efl_add(EFL_NET_SERVER_TCP_CLASS, efl_main_loop_get(),
                       efl_event_callback_add(efl_added, EFL_NET_SERVER_EVENT_CLIENT_ADD,
                                              _http_server_client_add, &hs));
   fail_if(!hs.server);
   fail_if(efl_net_server_serve(hs.server, "127.0.0.1:0") != 0);
   snprintf(hs.address, sizeof(hs.address), "http://%s/",
            efl_net_server_address_get(hs.server));

   /* the first lookup spawns the proxy helper: past it, lookups are
    * answered in the order they are asked */
   _dialer_fetch(&hs);
   fail_if(hs.requests != 1);

   closed_early = _dialer_dial(&hs);
   efl_io_closer_close(closed_early);

   _dialer_fetch(&hs);
   _dialer_fetch(&hs);
   _run_for(0.1);
   fail_if(hs.requests != 3);

   /* the fetch after the delete walks the list of the multi: a dialer
    * left in it is reported as an invalid object */
   eina_log_print_cb_set(_log_count_errors, NULL);
   efl_del(closed_early);
   _dialer_fetch(&hs);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   fail_if(hs.requests != 4);
   fail_if(_log_errors != 0);

   efl_del(hs.server);
}
EFL_END_TEST

void ecore_con_test_efl_net_dialer_http(TCase *tc)
{
   tcase_add_test(tc, efl_net_dialer_http_test_closed_during_proxy_lookup);
}
