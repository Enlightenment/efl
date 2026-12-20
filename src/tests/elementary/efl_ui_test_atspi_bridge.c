#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_ACCESS_OBJECT_BETA
#define EFL_ACCESS_OBJECT_PROTECTED

#include <Efl_Ui.h>
#include <Elementary.h>
#include "efl_ui_suite.h"

#include <signal.h>
#include <poll.h>
#include <sys/wait.h>
#ifdef __linux__
# include <sys/prctl.h>
#endif

/* These tests talk to the AT-SPI bridge over D-Bus, as a screen reader does.
 * There is no at-spi2-core to depend on: each test starts a private
 * dbus-daemon, which is both its session bus and its accessibility bus, and
 * plays org.a11y.Bus there (it tells the bridge where the accessibility bus
 * is), the registry the bridge embeds itself in, and the screen reader.
 *
 * The private bus is configured without service directories. The real
 * org.a11y.Bus is D-Bus activatable, and the first accessibility test that
 * ran on a bus that honours activation would have started at-spi-bus-launcher,
 * which then owns the name for the rest of the session. Nor is the user's own
 * bus ever touched.
 *
 * The bridge connects to the session bus the first time it is created in a
 * process, and reads where it is from DBUS_SESSION_BUS_ADDRESS then, so
 * the address is set before anything of the test talks to D-Bus. libdbus
 * remembers that first address for good: a process that talked to the
 * session bus before (another test, with CK_FORK=no) cannot be pointed at
 * the private bus any more. The case then says so and does not run: it has
 * to run first or alone with CK_FORK=no, or forked. */

#define A11Y_BUS_NAME "org.a11y.Bus"
#define A11Y_REGISTRY_NAME "org.a11y.atspi.Registry"
#define A11Y_REGISTRY_ROOT "/org/a11y/atspi/accessible/root"
#define A11Y_ACCESSIBLE_IFACE "org.a11y.atspi.Accessible"
#define A11Y_SELECTION_IFACE "org.a11y.atspi.Selection"
#define A11Y_OBJECT_PATH_FORMAT "/org/a11y/atspi/accessible/%llu"
#define A11Y_CALL_TIMEOUT 2000
#define A11Y_CONNECT_TIMEOUT 5.0
#define A11Y_DAEMON_TIMEOUT 5000
#define A11Y_SETTLE_TIME 0.1
#define A11Y_WAIT_TIMEOUT 5.0

/* Nothing in it but what a bus needs: in particular no <servicedir>, so that
 * nothing can be activated on it. The bus listens on an abstract socket where
 * there is one, which keeps the address short, and allows everything, as
 * all it hosts is this process. */
#define A11Y_DAEMON_CONFIG \
   "<busconfig>\n" \
   "  <type>session</type>\n" \
   "  <listen>unix:tmpdir=/tmp</listen>\n" \
   "  <auth>EXTERNAL</auth>\n" \
   "  <policy context=\"default\">\n" \
   "    <allow send_destination=\"*\" eavesdrop=\"true\"/>\n" \
   "    <allow eavesdrop=\"true\"/>\n" \
   "    <allow own=\"*\"/>\n" \
   "  </policy>\n" \
   "</busconfig>\n"

typedef struct _Atspi_Client Atspi_Client;

/* The private bus. libdbus remembers the address of the session bus the
 * first time it is asked for it, so a process that runs several tests
 * (CK_FORK=no, valgrind) starts it once and keeps it until it exits; each
 * forked test starts its own and stops it. */
static pid_t _a11y_daemon;
static char *_a11y_previous_address;

struct _Atspi_Client
{
   Eldbus_Connection *conn;
   Eldbus_Signal_Handler *selection_changed;
   Eldbus_Message *reply;
   Eina_Stringshare *bridge;
   int selection_changed_count;
   Eina_Bool owner;
   Eina_Bool registered;
};

/* The one client of the running test. It is not on the stack of the test:
 * a failed assertion leaves the test without a return when CK_FORK=no, and
 * the fixture stops the client afterwards. */
static Atspi_Client _a11y_client;

static Eina_Bool _a11y_wait_timed_out;

static Eina_Bool
_a11y_wait_timeout(void *data EINA_UNUSED)
{
   _a11y_wait_timed_out = EINA_TRUE;
   ecore_main_loop_quit();
   return EINA_FALSE;
}

/* Runs the main loop until something quits it, or for at most timeout
 * seconds. EINA_FALSE when it was the timeout: what the loop waited for did
 * not happen, and the test fails instead of hanging. */
static Eina_Bool
_a11y_wait(double timeout)
{
   Ecore_Timer *timer;

   _a11y_wait_timed_out = EINA_FALSE;
   timer = ecore_timer_add(timeout, _a11y_wait_timeout, NULL);
   ecore_main_loop_begin();
   if (!_a11y_wait_timed_out) ecore_timer_del(timer);
   return !_a11y_wait_timed_out;
}

/* The bridge embeds itself and asks which events are listened to, in no
 * particular order: it is connected once it has done both. */
static void
_a11y_connected_check(const Atspi_Client *client)
{
   if (client->bridge && client->registered) ecore_main_loop_quit();
}

static Eldbus_Message *
_a11y_bus_address_get(const Eldbus_Service_Interface *iface EINA_UNUSED,
                      const Eldbus_Message *msg)
{
   Eldbus_Message *ret = eldbus_message_method_return_new(msg);

   eldbus_message_arguments_append(ret, "s", getenv("DBUS_SESSION_BUS_ADDRESS"));
   return ret;
}

static Eina_Bool
_a11y_status_get(const Eldbus_Service_Interface *iface EINA_UNUSED,
                 const char *property EINA_UNUSED, Eldbus_Message_Iter *iter,
                 const Eldbus_Message *msg EINA_UNUSED,
                 Eldbus_Message **err EINA_UNUSED)
{
   eldbus_message_iter_basic_append(iter, 'b', EINA_TRUE);
   return EINA_TRUE;
}

typedef struct _Embed_Request Embed_Request;

struct _Embed_Request
{
   Atspi_Client *client;
   Eldbus_Message *msg;
};

/* The reply to Embed waits for the bus to say which process the plug is
 * in: only the bridge of this process is let in. */
static void
_a11y_embed_credentials(void *data, const Eldbus_Message *credentials,
                        Eldbus_Pending *pending EINA_UNUSED)
{
   Embed_Request *request = data;
   Atspi_Client *client = request->client;
   Eldbus_Message *ret;
   Eldbus_Message_Iter *iter, *root;
   unsigned int pid = 0;

   if (eldbus_message_error_get(credentials, NULL, NULL) ||
       !eldbus_message_arguments_get(credentials, "u", &pid) ||
       (pid != (unsigned int)getpid()))
     {
        ret = eldbus_message_error_new(request->msg, "org.freedesktop.DBus.Error.AccessDenied",
                                       "Only the bridge of the process under test may embed.");
     }
   else
     {
        eina_stringshare_replace(&client->bridge, eldbus_message_sender_get(request->msg));
        ret = eldbus_message_method_return_new(request->msg);
        iter = eldbus_message_iter_get(ret);
        root = eldbus_message_iter_container_new(iter, 'r', NULL);
        eldbus_message_iter_arguments_append(root, "so", A11Y_REGISTRY_NAME, A11Y_REGISTRY_ROOT);
        eldbus_message_iter_container_close(iter, root);
     }
   eldbus_connection_send(client->conn, ret, NULL, NULL, -1);
   eldbus_message_unref(request->msg);
   free(request);
   _a11y_connected_check(client);
}

static Eldbus_Message *
_a11y_socket_embed(const Eldbus_Service_Interface *iface, const Eldbus_Message *msg)
{
   Atspi_Client *client = eldbus_service_object_data_get(iface, "client");
   Embed_Request *request = malloc(sizeof(Embed_Request));
   Eldbus_Message *credentials;

   request->client = client;
   request->msg = eldbus_message_ref((Eldbus_Message *)msg);
   credentials = eldbus_message_method_call_new("org.freedesktop.DBus", "/org/freedesktop/DBus",
                                                "org.freedesktop.DBus",
                                                "GetConnectionUnixProcessID");
   eldbus_message_arguments_append(credentials, "s", eldbus_message_sender_get(msg));
   eldbus_connection_send(client->conn, credentials, _a11y_embed_credentials, request,
                          A11Y_CALL_TIMEOUT);
   return NULL;
}

static Eldbus_Message *
_a11y_socket_unembed(const Eldbus_Service_Interface *iface EINA_UNUSED,
                     const Eldbus_Message *msg)
{
   return eldbus_message_method_return_new(msg);
}

/* A screen reader that listens to the selection changes of every object. */
static Eldbus_Message *
_a11y_registered_events_get(const Eldbus_Service_Interface *iface, const Eldbus_Message *msg)
{
   Atspi_Client *client = eldbus_service_object_data_get(iface, "client");
   Eldbus_Message *ret = eldbus_message_method_return_new(msg);
   Eldbus_Message_Iter *iter = eldbus_message_iter_get(ret), *events, *event;

   events = eldbus_message_iter_container_new(iter, 'a', "(ss)");
   event = eldbus_message_iter_container_new(events, 'r', NULL);
   eldbus_message_iter_arguments_append(event, "ss", "", "Object:SelectionChanged");
   eldbus_message_iter_container_close(events, event);
   eldbus_message_iter_container_close(iter, events);
   client->registered = EINA_TRUE;
   _a11y_connected_check(client);
   return ret;
}

static const Eldbus_Method a11y_bus_methods[] = {
   { "GetAddress", NULL, ELDBUS_ARGS({"s", "address"}), _a11y_bus_address_get, 0 },
   { NULL, NULL, NULL, NULL, 0 }
};

static const Eldbus_Property a11y_status_properties[] = {
   { "ScreenReaderEnabled", "b", _a11y_status_get, NULL, 0 },
   { "IsEnabled", "b", _a11y_status_get, NULL, 0 },
   { NULL, NULL, NULL, NULL, 0 }
};

static const Eldbus_Method a11y_socket_methods[] = {
   { "Embed", ELDBUS_ARGS({"(so)", "plug"}), ELDBUS_ARGS({"(so)", "socket"}),
     _a11y_socket_embed, 0 },
   { "Unembed", ELDBUS_ARGS({"(so)", "plug"}), NULL, _a11y_socket_unembed, 0 },
   { NULL, NULL, NULL, NULL, 0 }
};

static const Eldbus_Method a11y_registry_methods[] = {
   { "GetRegisteredEvents", NULL, ELDBUS_ARGS({"a(ss)", "events"}),
     _a11y_registered_events_get, 0 },
   { NULL, NULL, NULL, NULL, 0 }
};

static const Eldbus_Service_Interface_Desc a11y_bus_desc =
   { "org.a11y.Bus", a11y_bus_methods, NULL, NULL, NULL, NULL };
static const Eldbus_Service_Interface_Desc a11y_status_desc =
   { "org.a11y.Status", NULL, NULL, a11y_status_properties, NULL, NULL };
static const Eldbus_Service_Interface_Desc a11y_socket_desc =
   { "org.a11y.atspi.Socket", a11y_socket_methods, NULL, NULL, NULL, NULL };
static const Eldbus_Service_Interface_Desc a11y_registry_desc =
   { "org.a11y.atspi.Registry", a11y_registry_methods, NULL, NULL, NULL, NULL };

static void
_a11y_name_requested(void *data, const Eldbus_Message *msg,
                     Eldbus_Pending *pending EINA_UNUSED)
{
   Eina_Bool *owner = data;
   unsigned int reply = 0;

   *owner = !eldbus_message_error_get(msg, NULL, NULL) &&
            eldbus_message_arguments_get(msg, "u", &reply) &&
            (reply == ELDBUS_NAME_REQUEST_REPLY_PRIMARY_OWNER);
   ecore_main_loop_quit();
}

static Eina_Bool
_a11y_name_own(Atspi_Client *client, const char *name)
{
   Eldbus_Pending *pending;
   Eina_Bool owner = EINA_FALSE;

   pending = eldbus_name_request(client->conn, name, ELDBUS_NAME_REQUEST_FLAG_DO_NOT_QUEUE,
                                 _a11y_name_requested, &owner);
   if (!_a11y_wait(A11Y_WAIT_TIMEOUT))
     {
        eldbus_pending_cancel(pending);
        fprintf(stderr, "efl_ui_atspi_bridge: no answer to the request of %s\n", name);
     }
   return owner;
}

/* A container announces its selection once its main loop is idle again, as
 * it raises selection_changed: the announcements are counted when what was
 * sent had the time to arrive. */
static void
_a11y_settle(void)
{
   _a11y_wait(A11Y_SETTLE_TIME);
}

static void
_a11y_selection_changed(void *data, const Eldbus_Message *msg EINA_UNUSED)
{
   Atspi_Client *client = data;

   client->selection_changed_count++;
}

/* Starts the private bus and makes it the session bus of this process.
 * EINA_FALSE, and a message, when there is no dbus-daemon to start. Any
 * other failure fails the test: the bus can be started wherever it is
 * there. */
static void _a11y_daemon_stop(void);

static Eina_Bool
_a11y_daemon_start(void)
{
   Eina_Tmpstr *config_path;
   char config_arg[PATH_MAX + 16], address[1024] = "";
   struct pollfd pfd;
   int config, out[2];
   size_t len = 0;
   ssize_t n;

   if (_a11y_daemon) return EINA_TRUE;
   if (!ecore_file_app_installed("dbus-daemon"))
     {
        fprintf(stderr, "efl_ui_atspi_bridge: dbus-daemon not found, the test does not run\n");
        return EINA_FALSE;
     }

   config = eina_file_mkstemp("efl_atspi_bus_XXXXXX", &config_path);
   ck_assert_int_ge(config, 0);
   n = write(config, A11Y_DAEMON_CONFIG, strlen(A11Y_DAEMON_CONFIG));
   ck_assert_int_eq(n, strlen(A11Y_DAEMON_CONFIG));
   close(config);
   snprintf(config_arg, sizeof(config_arg), "--config-file=%s", config_path);

   ck_assert_int_eq(pipe(out), 0);
   _a11y_daemon = fork();
   ck_assert_int_ge(_a11y_daemon, 0);
   if (!_a11y_daemon)
     {
        close(out[0]);
        dup2(out[1], STDOUT_FILENO);
#ifdef __linux__
        /* a test that fails leaves without cleaning up */
        prctl(PR_SET_PDEATHSIG, SIGTERM);
#endif
        execlp("dbus-daemon", "dbus-daemon", "--nofork", "--nopidfile", "--print-address",
               config_arg, NULL);
        _exit(127);
     }
   close(out[1]);

   pfd.fd = out[0];
   pfd.events = POLLIN;
   while ((len < sizeof(address) - 1) && !strchr(address, '\n') &&
          (poll(&pfd, 1, A11Y_DAEMON_TIMEOUT) == 1) &&
          ((n = read(out[0], address + len, sizeof(address) - 1 - len)) > 0))
     {
        len += n;
        address[len] = '\0';
     }
   close(out[0]);
   unlink(config_path);
   eina_tmpstr_del(config_path);
   ck_assert_msg(strchr(address, '\n') != NULL, "dbus-daemon did not print its address");
   address[strcspn(address, "\n")] = '\0';

   if (getenv("DBUS_SESSION_BUS_ADDRESS"))
     _a11y_previous_address = strdup(getenv("DBUS_SESSION_BUS_ADDRESS"));
   setenv("DBUS_SESSION_BUS_ADDRESS", address, 1);
   if (!is_forked()) atexit(_a11y_daemon_stop);
   return EINA_TRUE;
}

static void
_a11y_daemon_stop(void)
{
   if (!_a11y_daemon) return;
   kill(_a11y_daemon, SIGTERM);
   waitpid(_a11y_daemon, NULL, 0);
   _a11y_daemon = 0;
   if (_a11y_previous_address)
     setenv("DBUS_SESSION_BUS_ADDRESS", _a11y_previous_address, 1);
   else
     unsetenv("DBUS_SESSION_BUS_ADDRESS");
   free(_a11y_previous_address);
   _a11y_previous_address = NULL;
}

static void
_atspi_client_stop(Atspi_Client *client)
{
   elm_config_atspi_mode_set(EINA_FALSE);
   if (client->selection_changed) eldbus_signal_handler_del(client->selection_changed);
   if (client->owner)
     {
        eldbus_name_release(client->conn, A11Y_BUS_NAME, NULL, NULL);
        eldbus_name_release(client->conn, A11Y_REGISTRY_NAME, NULL, NULL);
     }
   if (client->conn) eldbus_connection_unref(client->conn);
   eina_stringshare_del(client->bridge);
   if (is_forked()) _a11y_daemon_stop();
   memset(client, 0, sizeof(Atspi_Client));
}

static void
_a11y_reply(void *data, const Eldbus_Message *msg, Eldbus_Pending *pending EINA_UNUSED)
{
   Atspi_Client *client = data;

   client->reply = eldbus_message_ref((Eldbus_Message *)msg);
   ecore_main_loop_quit();
}

/* The reply, or the error that stands for it, which the caller unrefs. */
static Eldbus_Message *
_a11y_call(Atspi_Client *client, Eldbus_Message *msg)
{
   Eldbus_Pending *pending;

   client->reply = NULL;
   pending = eldbus_connection_send(client->conn, msg, _a11y_reply, client, A11Y_CALL_TIMEOUT);
   if (!_a11y_wait(A11Y_WAIT_TIMEOUT)) eldbus_pending_cancel(pending);
   ck_assert_msg(client->reply != NULL, "the bus did not answer");
   return client->reply;
}

/* Whether the session bus of this process is the private one: once libdbus
 * has been told an address it keeps it, whatever the environment says
 * afterwards. The bus driver tells the process it runs in, which is the
 * dbus-daemon started here for the private bus and no other. */
static Eina_Bool
_a11y_bus_is_private(Atspi_Client *client)
{
   Eldbus_Message *msg, *reply;
   unsigned int pid = 0;
   Eina_Bool is = EINA_FALSE;

   msg = eldbus_message_method_call_new("org.freedesktop.DBus", "/org/freedesktop/DBus",
                                        "org.freedesktop.DBus", "GetConnectionUnixProcessID");
   eldbus_message_arguments_append(msg, "s", "org.freedesktop.DBus");
   reply = _a11y_call(client, msg);
   if (!eldbus_message_error_get(reply, NULL, NULL) &&
       eldbus_message_arguments_get(reply, "u", &pid))
     is = (pid == (unsigned int)_a11y_daemon);
   eldbus_message_unref(reply);
   return is;
}

/* Starts the private bus, turns the accessibility on and waits for the
 * bridge to be connected. EINA_FALSE, with nothing left running and a
 * message, when the test cannot run: there is no dbus-daemon to start, or
 * this process talked to another session bus before the private one existed
 * (CK_FORK=no, after another test that used D-Bus). Every other failure
 * fails the test. */
static Eina_Bool
_atspi_client_start(Atspi_Client *client)
{
   Eldbus_Service_Interface *iface;

   memset(client, 0, sizeof(Atspi_Client));
   if (!_a11y_daemon_start()) return EINA_FALSE;

   elm_need_eldbus();
   client->conn = eldbus_connection_get(ELDBUS_CONNECTION_TYPE_SESSION);
   ck_assert_ptr_ne(client->conn, NULL);
   if (!_a11y_bus_is_private(client))
     {
        ck_assert_msg(!is_forked(), "the session bus of this process is not the private bus");
        fprintf(stderr, "efl_ui_atspi_bridge: this process already uses another session bus, "
                "the test does not run; run the case first or alone with CK_FORK=no, or forked\n");
        eldbus_connection_unref(client->conn);
        memset(client, 0, sizeof(Atspi_Client));
        return EINA_FALSE;
     }
   ck_assert(_a11y_name_own(client, A11Y_BUS_NAME));
   ck_assert(_a11y_name_own(client, A11Y_REGISTRY_NAME));
   client->owner = EINA_TRUE;

   iface = eldbus_service_interface_register(client->conn, "/org/a11y/bus", &a11y_bus_desc);
   eldbus_service_interface_register(client->conn, "/org/a11y/bus", &a11y_status_desc);
   iface = eldbus_service_interface_register(client->conn, A11Y_REGISTRY_ROOT,
                                             &a11y_socket_desc);
   eldbus_service_object_data_set(iface, "client", client);
   iface = eldbus_service_interface_register(client->conn, "/org/a11y/atspi/registry",
                                             &a11y_registry_desc);
   eldbus_service_object_data_set(iface, "client", client);
   client->selection_changed = eldbus_signal_handler_add(client->conn, NULL, NULL,
                                                         "org.a11y.atspi.Event.Object",
                                                         "SelectionChanged",
                                                         _a11y_selection_changed, client);

   elm_config_atspi_mode_set(EINA_TRUE);
   _a11y_wait(A11Y_CONNECT_TIMEOUT);
   ck_assert_msg(client->registered, "the bridge did not ask for the registered events");
   ck_assert_msg(client->bridge != NULL, "the bridge did not embed itself");
   return EINA_TRUE;
}

static const char *
_a11y_path(const Eo *obj)
{
   static char path[64];

   snprintf(path, sizeof(path), A11Y_OBJECT_PATH_FORMAT, (unsigned long long)(uintptr_t)obj);
   return path;
}

/* What a screen reader does first: it asks for everything, which the bridge
 * answers by knowing every object it will be asked about. */
static void
_a11y_cache_get(Atspi_Client *client)
{
   Eldbus_Message *msg, *reply;

   msg = eldbus_message_method_call_new(client->bridge, "/org/a11y/atspi/cache",
                                        "org.a11y.atspi.Cache", "GetItems");
   reply = _a11y_call(client, msg);
   ck_assert(!eldbus_message_error_get(reply, NULL, NULL));
   eldbus_message_unref(reply);
}

/* Calls a method of the Selection interface of obj, with an index when idx
 * is not negative. EINA_FALSE when the bridge answers with an error. */
static Eina_Bool
_a11y_selection_call(Atspi_Client *client, const Eo *obj, const char *method, int idx,
                     Eina_Bool *result)
{
   Eldbus_Message *msg, *reply;
   Eina_Bool answered;

   msg = eldbus_message_method_call_new(client->bridge, _a11y_path(obj),
                                        A11Y_SELECTION_IFACE, method);
   if (idx >= 0) eldbus_message_arguments_append(msg, "i", idx);
   reply = _a11y_call(client, msg);
   answered = !eldbus_message_error_get(reply, NULL, NULL) &&
              eldbus_message_arguments_get(reply, "b", result);
   eldbus_message_unref(reply);
   return answered;
}

/* The answer of a Selection method that must answer. */
static Eina_Bool
_a11y_selection(Atspi_Client *client, const Eo *obj, const char *method, int idx)
{
   Eina_Bool result = EINA_FALSE;

   ck_assert(_a11y_selection_call(client, obj, method, idx, &result));
   return result;
}

static int
_a11y_selected_count(Atspi_Client *client, const Eo *obj)
{
   Eldbus_Message *msg, *reply;
   Eldbus_Message_Iter *variant;
   int count = -1;

   msg = eldbus_message_method_call_new(client->bridge, _a11y_path(obj),
                                        "org.freedesktop.DBus.Properties", "Get");
   eldbus_message_arguments_append(msg, "ss", A11Y_SELECTION_IFACE, "NSelectedChildren");
   reply = _a11y_call(client, msg);
   if (!eldbus_message_error_get(reply, NULL, NULL) &&
       eldbus_message_arguments_get(reply, "v", &variant))
     eldbus_message_iter_arguments_get(variant, "i", &count);
   eldbus_message_unref(reply);
   return count;
}

/* Whether the child a method of an interface of parent hands out is expected. */
static Eina_Bool
_a11y_child_is(Atspi_Client *client, const Eo *parent, const char *interface,
               const char *method, int idx, const Eo *expected)
{
   Eldbus_Message *msg, *reply;
   Eldbus_Message_Iter *child;
   const char *bus, *path = NULL;
   Eina_Bool is = EINA_FALSE;

   msg = eldbus_message_method_call_new(client->bridge, _a11y_path(parent), interface, method);
   eldbus_message_arguments_append(msg, "i", idx);
   reply = _a11y_call(client, msg);
   if (!eldbus_message_error_get(reply, NULL, NULL) &&
       eldbus_message_arguments_get(reply, "(so)", &child) &&
       eldbus_message_iter_arguments_get(child, "so", &bus, &path))
     is = !strcmp(path, _a11y_path(expected));
   eldbus_message_unref(reply);
   return is;
}

static Eina_Bool
_a11y_has_interface(Atspi_Client *client, const Eo *obj, const char *name)
{
   Eldbus_Message *msg, *reply;
   Eldbus_Message_Iter *names;
   const char *ifc;
   Eina_Bool found = EINA_FALSE;

   msg = eldbus_message_method_call_new(client->bridge, _a11y_path(obj),
                                        A11Y_ACCESSIBLE_IFACE, "GetInterfaces");
   reply = _a11y_call(client, msg);
   if (!eldbus_message_error_get(reply, NULL, NULL) &&
       eldbus_message_arguments_get(reply, "as", &names))
     {
        while (eldbus_message_iter_get_and_next(names, 's', &ifc))
          {
             if (!strcmp(ifc, name)) found = EINA_TRUE;
          }
     }
   eldbus_message_unref(reply);
   return found;
}

static void
_count_selection_changed(void *data, const Efl_Event *ev EINA_UNUSED)
{
   (*(int *)data)++;
}

static Eo *
_list_add(Eo *win, Efl_Ui_Select_Mode mode, int count, Eo **items)
{
   Eo *list;
   int i;

   list = efl_add(EFL_UI_LIST_CLASS, win);
   efl_ui_multi_selectable_select_mode_set(list, mode);
   for (i = 0; i < count; i++)
     {
        items[i] = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, list);
        efl_pack_end(list, items[i]);
     }
   efl_content_set(win, list);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
   return list;
}

/* A list that also exposes something that is not an item, ahead of them. */
typedef struct
{
   /* NULL terminated, so eina_carray_iterator_new() can walk it. */
   Efl_Access_Object *exposed[4];
} Mixed_List_Data;

static const Efl_Class *_mixed_list_class_get(void);
#define MIXED_LIST_CLASS _mixed_list_class_get()

static Eina_Iterator *
_mixed_list_access_children_get(const Eo *obj EINA_UNUSED, Mixed_List_Data *pd)
{
   return eina_carray_iterator_new((void **)pd->exposed);
}

static Eina_Bool
_mixed_list_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(efl_access_object_access_children_get,
                         _mixed_list_access_children_get),
   );

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description _mixed_list_class_desc = {
   EO_VERSION,
   "Mixed_List",
   EFL_CLASS_TYPE_REGULAR,
   sizeof(Mixed_List_Data),
   _mixed_list_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(_mixed_list_class_get, &_mixed_list_class_desc, EFL_UI_LIST_CLASS, NULL)

/* A multi selection list: everything a screen reader can ask. */
EFL_START_TEST(efl_ui_atspi_bridge_selection_multi)
{
   Atspi_Client *client = &_a11y_client;
   Eo *win, *list, *items[3];

   if (!_atspi_client_start(client)) return;
   win = win_add(NULL, "selection", EFL_UI_WIN_TYPE_BASIC);
   list = _list_add(win, EFL_UI_SELECT_MODE_MULTI, 3, items);
   _a11y_cache_get(client);

   ck_assert(_a11y_has_interface(client, list, A11Y_SELECTION_IFACE));
   ck_assert_int_eq(_a11y_selected_count(client, list), 0);

   ck_assert(_a11y_selection(client, list, "SelectChild", 1));
   ck_assert(efl_ui_selectable_selected_get(items[1]));
   ck_assert(!efl_ui_selectable_selected_get(items[0]));
   ck_assert_int_eq(_a11y_selected_count(client, list), 1);
   ck_assert(_a11y_selection(client, list, "IsChildSelected", 1));
   ck_assert(!_a11y_selection(client, list, "IsChildSelected", 0));
   ck_assert(_a11y_child_is(client, list, A11Y_ACCESSIBLE_IFACE, "GetChildAtIndex", 1, items[1]));
   ck_assert(!_a11y_selection(client, list, "SelectChild", 7));

   ck_assert(_a11y_selection(client, list, "SelectAll", -1));
   ck_assert_int_eq(_a11y_selected_count(client, list), 3);
   ck_assert(_a11y_selection(client, list, "DeselectChild", 1));
   ck_assert(!efl_ui_selectable_selected_get(items[1]));
   ck_assert_int_eq(_a11y_selected_count(client, list), 2);

   /* the index of a selected child counts the selected children only */
   ck_assert(_a11y_child_is(client, list, A11Y_SELECTION_IFACE, "GetSelectedChild", 1, items[2]));
   ck_assert(_a11y_selection(client, list, "DeselectSelectedChild", 0));
   ck_assert(!efl_ui_selectable_selected_get(items[0]));
   ck_assert(efl_ui_selectable_selected_get(items[2]));

   ck_assert(_a11y_selection(client, list, "ClearSelection", -1));
   ck_assert_int_eq(_a11y_selected_count(client, list), 0);

   _atspi_client_stop(client);
   efl_del(win);
}
EFL_END_TEST

/* A single selection list holds one item and cannot select them all. */
EFL_START_TEST(efl_ui_atspi_bridge_selection_single)
{
   Atspi_Client *client = &_a11y_client;
   Eo *win, *list, *items[3];

   if (!_atspi_client_start(client)) return;
   win = win_add(NULL, "single", EFL_UI_WIN_TYPE_BASIC);
   list = _list_add(win, EFL_UI_SELECT_MODE_SINGLE, 3, items);
   _a11y_cache_get(client);

   ck_assert(_a11y_selection(client, list, "SelectChild", 0));
   ck_assert(_a11y_selection(client, list, "SelectChild", 2));
   ck_assert(!efl_ui_selectable_selected_get(items[0]));
   ck_assert(efl_ui_selectable_selected_get(items[2]));
   ck_assert_int_eq(_a11y_selected_count(client, list), 1);

   ck_assert(!_a11y_selection(client, list, "SelectAll", -1));
   ck_assert_int_eq(_a11y_selected_count(client, list), 1);
   ck_assert(_a11y_selection(client, list, "ClearSelection", -1));
   ck_assert(!efl_ui_selectable_selected_get(items[2]));
   ck_assert_int_eq(_a11y_selected_count(client, list), 0);
   /* it is clear, as asked */
   ck_assert(_a11y_selection(client, list, "ClearSelection", -1));

   _atspi_client_stop(client);
   efl_del(win);
}
EFL_END_TEST

/* The index of a child of a Selection is its index in the children of the
 * object, the one GetChildAtIndex uses, whatever the other children are. */
EFL_START_TEST(efl_ui_atspi_bridge_selection_index)
{
   Atspi_Client *client = &_a11y_client;
   Mixed_List_Data *pd;
   Eo *win, *list, *items[2], *button;

   if (!_atspi_client_start(client)) return;
   win = win_add(NULL, "index", EFL_UI_WIN_TYPE_BASIC);
   list = efl_add(MIXED_LIST_CLASS, win);
   efl_ui_multi_selectable_select_mode_set(list, EFL_UI_SELECT_MODE_MULTI);
   button = efl_add(EFL_UI_BUTTON_CLASS, list);
   items[0] = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, list);
   efl_pack_end(list, items[0]);
   items[1] = efl_add(EFL_UI_LIST_DEFAULT_ITEM_CLASS, list);
   efl_pack_end(list, items[1]);
   efl_content_set(win, list);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
   pd = efl_data_scope_get(list, MIXED_LIST_CLASS);
   pd->exposed[0] = button;
   pd->exposed[1] = items[0];
   pd->exposed[2] = items[1];
   _a11y_cache_get(client);

   ck_assert(_a11y_child_is(client, list, A11Y_ACCESSIBLE_IFACE, "GetChildAtIndex", 0, button));
   ck_assert(_a11y_child_is(client, list, A11Y_ACCESSIBLE_IFACE, "GetChildAtIndex", 2, items[1]));

   /* a child that cannot be selected is not selected, and does not count */
   ck_assert(!_a11y_selection(client, list, "SelectChild", 0));
   ck_assert(!_a11y_selection(client, list, "IsChildSelected", 0));
   ck_assert(!_a11y_selection(client, list, "DeselectChild", 0));
   ck_assert_int_eq(_a11y_selected_count(client, list), 0);

   ck_assert(_a11y_selection(client, list, "SelectChild", 2));
   ck_assert(!efl_ui_selectable_selected_get(items[0]));
   ck_assert(efl_ui_selectable_selected_get(items[1]));
   ck_assert(_a11y_selection(client, list, "IsChildSelected", 2));
   ck_assert(!_a11y_selection(client, list, "IsChildSelected", 1));
   ck_assert(_a11y_child_is(client, list, A11Y_SELECTION_IFACE, "GetSelectedChild", 0, items[1]));
   ck_assert(_a11y_selection(client, list, "DeselectChild", 2));
   ck_assert(!efl_ui_selectable_selected_get(items[1]));

   _atspi_client_stop(client);
   efl_del(win);
}
EFL_END_TEST

/* What cannot be selected says so: an object that is not a selection has no
 * Selection interface, an item that cannot change is not changed. */
EFL_START_TEST(efl_ui_atspi_bridge_selection_unavailable)
{
   Atspi_Client *client = &_a11y_client;
   Eina_Bool result = EINA_FALSE;
   Eo *win, *list, *items[2], *button;

   if (!_atspi_client_start(client)) return;
   win = win_add(NULL, "unavailable", EFL_UI_WIN_TYPE_BASIC);
   list = _list_add(win, EFL_UI_SELECT_MODE_MULTI, 2, items);
   button = efl_add(EFL_UI_BUTTON_CLASS, win);
   _a11y_cache_get(client);

   ck_assert(!_a11y_has_interface(client, button, A11Y_SELECTION_IFACE));
   ck_assert(!_a11y_selection_call(client, button, "SelectChild", 0, &result));

   efl_ui_widget_disabled_set(items[0], EINA_TRUE);
   ck_assert(!_a11y_selection(client, list, "SelectChild", 0));
   ck_assert(!efl_ui_selectable_selected_get(items[0]));

   efl_ui_multi_selectable_select_mode_set(list, EFL_UI_SELECT_MODE_NONE);
   ck_assert(!_a11y_selection(client, list, "SelectChild", 1));
   ck_assert(!efl_ui_selectable_selected_get(items[1]));
   ck_assert(!_a11y_selection(client, list, "ClearSelection", -1));

   _atspi_client_stop(client);
   efl_del(win);
}
EFL_END_TEST

/* A screen reader listening to selection changes hears each one, once, and
 * as often as the list says that its selection changed. */
EFL_START_TEST(efl_ui_atspi_bridge_selection_signal)
{
   Atspi_Client *client = &_a11y_client;
   Eo *win, *list, *items[3];
   int changes = 0;

   if (!_atspi_client_start(client)) return;
   win = win_add(NULL, "signal", EFL_UI_WIN_TYPE_BASIC);
   list = _list_add(win, EFL_UI_SELECT_MODE_MULTI, 3, items);
   efl_event_callback_add(list, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                          _count_selection_changed, &changes);
   _a11y_cache_get(client);

   ck_assert(_a11y_selection(client, list, "SelectChild", 1));
   _a11y_settle();
   ck_assert_int_eq(client->selection_changed_count, 1);
   ck_assert_int_eq(changes, 1);
   /* nothing changes when it was selected already */
   ck_assert(_a11y_selection(client, list, "SelectChild", 1));
   _a11y_settle();
   ck_assert_int_eq(client->selection_changed_count, 1);
   /* selecting what is left is one change, however many items it takes */
   ck_assert(_a11y_selection(client, list, "SelectAll", -1));
   _a11y_settle();
   ck_assert_int_eq(client->selection_changed_count, 2);
   ck_assert_int_eq(changes, 2);
   ck_assert(_a11y_selection(client, list, "ClearSelection", -1));
   _a11y_settle();
   ck_assert_int_eq(client->selection_changed_count, 3);
   ck_assert_int_eq(changes, 3);

   _atspi_client_stop(client);
   efl_del(win);
}
EFL_END_TEST

/* Selecting an item of a single selection list deselects another one: it is
 * one change of the selection, and one announcement. */
EFL_START_TEST(efl_ui_atspi_bridge_selection_signal_single)
{
   Atspi_Client *client = &_a11y_client;
   Eo *win, *list, *items[3];
   int changes = 0;

   if (!_atspi_client_start(client)) return;
   win = win_add(NULL, "signal single", EFL_UI_WIN_TYPE_BASIC);
   list = _list_add(win, EFL_UI_SELECT_MODE_SINGLE, 3, items);
   efl_event_callback_add(list, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                          _count_selection_changed, &changes);
   _a11y_cache_get(client);

   ck_assert(_a11y_selection(client, list, "SelectChild", 0));
   _a11y_settle();
   ck_assert_int_eq(client->selection_changed_count, 1);
   ck_assert_int_eq(changes, 1);
   ck_assert(_a11y_selection(client, list, "SelectChild", 2));
   _a11y_settle();
   ck_assert(!efl_ui_selectable_selected_get(items[0]));
   ck_assert(efl_ui_selectable_selected_get(items[2]));
   ck_assert_int_eq(client->selection_changed_count, 2);
   ck_assert_int_eq(changes, 2);
   ck_assert(_a11y_selection(client, list, "ClearSelection", -1));
   _a11y_settle();
   ck_assert_int_eq(client->selection_changed_count, 3);
   ck_assert_int_eq(changes, 3);

   _atspi_client_stop(client);
   efl_del(win);
}
EFL_END_TEST

static void
_item_realized(void *data, const Efl_Event *ev)
{
   Eo **first = data;

   if (!*first) *first = ev->info;
}

/* A collection view advertises the Selection interface as the lists do, and
 * announces its selection as it raises selection_changed. */
EFL_START_TEST(efl_ui_atspi_bridge_selection_view)
{
   Atspi_Client *client = &_a11y_client;
   Eo *win, *model, *factory, *view, *item = NULL;
   int i, changes = 0;

   if (!_atspi_client_start(client)) return;
   win = win_add(NULL, "view", EFL_UI_WIN_TYPE_BASIC);
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   for (i = 0; i < 5; i++) efl_model_child_add(model);
   factory = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                     efl_ui_widget_factory_item_class_set(efl_added,
                                                          EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   view = efl_add(EFL_UI_COLLECTION_VIEW_CLASS, win,
                  efl_ui_collection_view_factory_set(efl_added, factory),
                  efl_ui_view_model_set(efl_added, model),
                  efl_event_callback_add(efl_added, EFL_UI_COLLECTION_VIEW_EVENT_ITEM_REALIZED,
                                         _item_realized, &item));
   efl_ui_multi_selectable_select_mode_set(view, EFL_UI_SELECT_MODE_MULTI);
   efl_event_callback_add(view, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED,
                          _count_selection_changed, &changes);
   efl_content_set(win, view);
   get_me_to_those_events(view);
   _a11y_cache_get(client);
   ck_assert_ptr_ne(item, NULL);

   ck_assert(_a11y_has_interface(client, view, A11Y_SELECTION_IFACE));
   efl_ui_selectable_selected_set(item, EINA_TRUE);
   _a11y_settle();
   ck_assert(efl_ui_selectable_selected_get(item));
   ck_assert_int_eq(changes, 1);
   ck_assert_int_eq(client->selection_changed_count, 1);

   _atspi_client_stop(client);
   efl_del(win);
}
EFL_END_TEST

/* A failed assertion leaves a test without running its end when CK_FORK=no:
 * nothing of it may stay connected to the bus for the tests after it. */
static void
_a11y_fixture_teardown(void)
{
   if (_a11y_client.conn) _atspi_client_stop(&_a11y_client);
}

void
efl_ui_test_atspi_bridge(TCase *tc)
{
   tcase_add_checked_fixture(tc, NULL, _a11y_fixture_teardown);
   tcase_add_test(tc, efl_ui_atspi_bridge_selection_multi);
   tcase_add_test(tc, efl_ui_atspi_bridge_selection_single);
   tcase_add_test(tc, efl_ui_atspi_bridge_selection_index);
   tcase_add_test(tc, efl_ui_atspi_bridge_selection_unavailable);
   tcase_add_test(tc, efl_ui_atspi_bridge_selection_signal);
   tcase_add_test(tc, efl_ui_atspi_bridge_selection_signal_single);
   tcase_add_test(tc, efl_ui_atspi_bridge_selection_view);
}
