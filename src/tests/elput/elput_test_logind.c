#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#ifdef HAVE_ELPUT_ECORE_DRM2_TEST
# define DRM2_NODEFS
# include "ecore_drm2_private.h"
#endif
#include "elput_private.h"
#include "elput_suite.h"
#include "elput_fake_logind.h"

#ifdef HAVE_SYSTEMD

#define LOGIND_OR_SKIP(logind)                                        \
  do                                                                  \
    {                                                                 \
       logind = fake_logind_start();                                  \
       if (!logind)                                                   \
         {                                                            \
            fprintf(stderr, "SKIP %s: no dbus-daemon could start\n",  \
                    __func__);                                        \
            return;                                                   \
         }                                                            \
    }                                                                 \
  while (0)

static int _deactivations;

static Eina_Bool
_session_active_cb(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   Elput_Event_Session_Active *ev = event;

   if (!ev->active) _deactivations++;
   return ECORE_CALLBACK_PASS_ON;
}

/* As ecore_drm2_device_open() does: the card is probed, then opened */
static Elput_Manager *
_session_open(int *card)
{
   Elput_Manager *em;
   int fd;

   em = elput_manager_connect(TEST_SEAT, 0);
   ck_assert_ptr_nonnull(em);
   ck_assert_ptr_eq(em->interface, &_logind_interface);
   fd = elput_manager_open(em, FAKE_LOGIND_CARD, -1);
   ck_assert_int_ge(fd, 0);
   elput_manager_close(em, fd);
   *card = elput_manager_open(em, FAKE_LOGIND_CARD, -1);
   ck_assert_int_ge(*card, 0);
   /* _logind_open() counts those with the major of a DRM device */
   em->drm_opens = 2;
   ck_assert(elput_input_init(em));
   return em;
}

static void
_session_close(Elput_Manager *em, int card)
{
#ifdef HAVE_ELPUT_ECORE_DRM2_TEST
   Ecore_Drm2_Device *device;

   device = calloc(1, sizeof(Ecore_Drm2_Device));
   ck_assert_ptr_nonnull(device);
   device->em = em;
   device->fd = card;
   device->state = calloc(1, sizeof(Ecore_Drm2_Atomic_State));
   device->active_hdlr =
     ecore_event_handler_add(ELPUT_EVENT_SESSION_ACTIVE, _session_active_cb, NULL);
   device->device_change_hdlr =
     ecore_event_handler_add(ELPUT_EVENT_SESSION_ACTIVE, _session_active_cb, NULL);
   ecore_drm2_device_close(device);
#else
   elput_input_shutdown(em);
   elput_manager_close(em, card);
   elput_manager_disconnect(em);
#endif
}

static void
_input_init_wait(Elput_Manager *em)
{
   while (em->input.thread)
     ecore_main_loop_iterate_may_block(EINA_TRUE);
}

static void
_reply_cb(void *data EINA_UNUSED, const Eldbus_Message *msg EINA_UNUSED,
          Eldbus_Pending *pending EINA_UNUSED)
{
   ecore_main_loop_quit();
}

/* What logind has sent before is dispatched, and so are its events */
static void
_logind_signals_wait(Eldbus_Proxy *proxy)
{
   Eldbus_Message *msg;

   msg = eldbus_proxy_method_call_new(proxy, "Activate");
   eldbus_proxy_send(proxy, msg, _reply_cb, NULL, -1);
   ecore_main_loop_begin();
   ecore_main_loop_iterate();
}

static void
_lock_signal_cb(void *data EINA_UNUSED, const Eldbus_Message *msg EINA_UNUSED)
{
}

/* As Enlightenment does for the whole session: eldbus then knows logind, and
 * delivers its signals to a new manager from the start. The proxy is the one
 * that the managers get too. */
static Eldbus_Proxy *
_logind_watch(Eldbus_Connection *conn)
{
   Eldbus_Object *obj;
   Eldbus_Proxy *proxy;

   obj = eldbus_object_get(conn, "org.freedesktop.login1", FAKE_LOGIND_SESSION_PATH);
   proxy = eldbus_proxy_get(obj, "org.freedesktop.login1.Session");
   eldbus_proxy_signal_handler_add(proxy, "Lock", _lock_signal_cb, NULL);
   _logind_signals_wait(proxy);
   return proxy;
}

static void
_reopen_test(Eina_Bool shared_connection, Eina_Bool init_ends)
{
   const volatile Fake_Logind *logind;
   Eldbus_Connection *conn = NULL;
   Eldbus_Proxy *watch = NULL;
   Eina_Stringshare *name;
   Elput_Manager *em;
   int card;

   LOGIND_OR_SKIP(logind);
   eldbus_init();
   if (shared_connection)
     {
        conn = eldbus_connection_get(ELDBUS_CONNECTION_TYPE_SYSTEM);
        watch = _logind_watch(conn);
     }
   elput_test_input_probes_set(50);

   em = _session_open(&card);
   if (init_ends)
     _input_init_wait(em);
   else
     {
        while (logind->takes < 3) ecore_main_loop_iterate_may_block(EINA_TRUE);
     }
   name = eina_stringshare_add(eldbus_connection_unique_name_get(em->dbus.conn));
   _session_close(em, card);

   ecore_event_handler_add(ELPUT_EVENT_SESSION_ACTIVE, _session_active_cb, NULL);
   em = _session_open(&card);
   ck_assert_int_eq(logind->held, 1);
   ck_assert_int_eq(eina_streq(name, eldbus_connection_unique_name_get(em->dbus.conn)),
                    shared_connection);
   _input_init_wait(em);
   _logind_signals_wait(em->dbus.session);
   ck_assert_int_eq(logind->held, 1);
   ck_assert_int_eq(logind->refusals, 0);
   ck_assert_int_eq(_deactivations, 0);
   ck_assert(!em->input.suspended);

   _session_close(em, card);
   eina_stringshare_del(name);
   if (watch)
     {
        Eldbus_Object *obj = eldbus_proxy_object_get(watch);

        eldbus_proxy_unref(watch);
        eldbus_object_unref(obj);
        eldbus_connection_unref(conn);
     }
   eldbus_shutdown();
   fake_logind_stop();
}

/* A DRM device that closes leaves the session to the one that opens next, as
 * when Enlightenment falls back from GL to software */
EFL_START_TEST(elput_test_logind_reopen)
{
   _reopen_test(EINA_TRUE, EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST(elput_test_logind_reopen_during_init)
{
   _reopen_test(EINA_TRUE, EINA_FALSE);
}
EFL_END_TEST

EFL_START_TEST(elput_test_logind_reopen_on_new_connection)
{
   _reopen_test(EINA_FALSE, EINA_FALSE);
}
EFL_END_TEST

#endif

void
elput_test_logind(TCase *tc EINA_UNUSED)
{
#ifdef HAVE_SYSTEMD
   tcase_add_test(tc, elput_test_logind_reopen);
   tcase_add_test(tc, elput_test_logind_reopen_during_init);
   tcase_add_test(tc, elput_test_logind_reopen_on_new_connection);
#endif
}
