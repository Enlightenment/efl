#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Elementary.h>
#include <Eldbus.h>
#include "elm_suite.h"

#ifdef HAVE_FORK
# include <fcntl.h>
# include <signal.h>
# include <sys/wait.h>
# include <unistd.h>
# include "../efl_test_dbus.h"

# define FORK_PATH "/org/efl/test/Fork"
# define FORK_IFACE "org.efl.test.Fork"

/* One quicklaunch fork of an idle process; the child runs the main function of
 * the module, which reports through a pipe whether the child works. The first
 * argument after the module is filled with that pipe. */
static Eina_Bool
_quicklaunch_once(int argc, char **argv)
{
   char fdarg[16];
   Eina_Bool ok;
   int fds[2];
   pid_t pid;

   ck_assert(elm_quicklaunch_prepare(argc, argv, NULL));
   ck_assert_int_eq(pipe(fds), 0);
   fcntl(fds[0], F_SETFL, O_NONBLOCK);
   snprintf(fdarg, sizeof(fdarg), "%d", fds[1]);
   argv[1] = fdarg;
   pid = elm_quicklaunch_fork(argc, argv, "/", NULL, NULL);
   ck_assert_int_gt(pid, 0);
   close(fds[1]);
   ok = efl_test_fork_verdict_read(fds[0]);
   close(fds[0]);
   if (!ok) kill(pid, SIGKILL);
   waitpid(pid, NULL, 0);
   elm_quicklaunch_cleanup();
   return ok;
}

EFL_START_TEST(elm_quicklaunch_fork_child_works)
{
   char *argv[] = { ELM_QUICKLAUNCH_TEST_MODULE, NULL, NULL };

   ck_assert_msg(_quicklaunch_once(2, argv),
                 "the quicklaunch child did not work");
}
EFL_END_TEST

static Eldbus_Connection *_service_conn;
static Eldbus_Signal_Handler *_service_handler;
static int _pings;

static void
_ping_cb(void *data EINA_UNUSED, const Eldbus_Message *msg EINA_UNUSED)
{
   _pings++;
}

static void
_service_start(void)
{
   _service_conn = eldbus_address_connection_get(efl_test_dbus_address);
   _service_handler = eldbus_signal_handler_add(_service_conn, NULL, FORK_PATH,
                                                FORK_IFACE, "Ping",
                                                _ping_cb, NULL);
}

/* What a service does after a fork, as ecore_system_upower does: it lets go
 * of the connection of the parent and takes one again. It runs in the child,
 * which asserts nothing: the verdict of elm_main() tells if it went wrong. */
static void
_service_reset(void *data EINA_UNUSED)
{
   eldbus_signal_handler_del(_service_handler);
   eldbus_connection_unref(_service_conn);
   _service_start();
}

static void
_reply_cb(void *data, const Eldbus_Message *msg,
          Eldbus_Pending *pending EINA_UNUSED)
{
   const char *unused;

   if (!eldbus_message_error_get(msg, &unused, &unused))
     *(Eina_Bool *)data = EINA_TRUE;
   ecore_main_loop_quit();
}

static Eina_Bool
_loop_quit_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* A call to the bus and its reply: what conn asked before is done. */
static Eina_Bool
_round_trip(Eldbus_Connection *conn, const char *method)
{
   Eldbus_Message *msg;
   Ecore_Timer *timeout;
   Eina_Bool replied = EINA_FALSE;

   msg = eldbus_message_method_call_new(ELDBUS_FDO_BUS, ELDBUS_FDO_PATH,
                                        ELDBUS_FDO_INTERFACE, method);
   if (!eldbus_connection_send(conn, msg, _reply_cb, &replied, 2000))
     return EINA_FALSE;
   timeout = ecore_timer_add(3.0, _loop_quit_cb, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(timeout);
   return replied;
}

/* The parent has a connection of a service on a bus. The child of a
 * quicklaunch fork gets one of its own, with another name, and writes nothing
 * on the one of its parent: the parent still gets its signals afterwards. */
EFL_START_TEST(elm_quicklaunch_fork_dbus)
{
   Eldbus_Connection *emitter;
   char name[64];
   char *argv[] =
     {
        ELM_QUICKLAUNCH_TEST_MODULE, NULL, name, efl_test_dbus_address, NULL
     };
   Ecore_Timer *timeout;
   Eina_Bool ok;

   if (!efl_test_dbus_start())
     {
        fprintf(stderr, "SKIP %s: no dbus-daemon could start\n", __func__);
        efl_test_dbus_stop();
        return;
     }
   ck_assert(eldbus_init());
   emitter = eldbus_private_address_connection_get(efl_test_dbus_address);
   ck_assert_ptr_nonnull(emitter);
   _service_start();
   ck_assert_ptr_nonnull(_service_conn);
   ck_assert(_round_trip(_service_conn, "GetId"));
   snprintf(name, sizeof(name), "%s",
            eldbus_connection_unique_name_get(_service_conn));
   ck_assert(ecore_fork_reset_callback_add(_service_reset, NULL));

   ok = _quicklaunch_once(4, argv);
   ecore_fork_reset_callback_del(_service_reset, NULL);
   ck_assert_msg(ok, "the connection of the quicklaunch child did not work");

   eldbus_connection_send(emitter,
                          eldbus_message_signal_new(FORK_PATH, FORK_IFACE,
                                                    "Ping"),
                          NULL, NULL, -1);
   timeout = ecore_timer_add(3.0, _loop_quit_cb, NULL);
   while (!_pings && ecore_timer_pending_get(timeout) > 0.0)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_pings, 1);
   ecore_timer_del(timeout);
   ck_assert(_round_trip(_service_conn, "GetId"));

   eldbus_signal_handler_del(_service_handler);
   eldbus_connection_unref(_service_conn);
   eldbus_connection_unref(emitter);
   eldbus_shutdown();
   efl_test_dbus_stop();
}
EFL_END_TEST
#endif

void elm_test_quicklaunch(TCase *tc)
{
#ifdef HAVE_FORK
   tcase_add_test(tc, elm_quicklaunch_fork_child_works);
   tcase_add_test(tc, elm_quicklaunch_fork_dbus);
#else
   (void)tc;
#endif
}
