#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <errno.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/sysmacros.h>
#include <dbus/dbus.h>

#include <check.h>
#include "elput_private.h"
#include "elput_fake_logind.h"
#include "../efl_test_dbus.h"

#define LOGIND_NAME "org.freedesktop.login1"
#define LOGIND_SESSION_IFACE "org.freedesktop.login1.Session"
#define DRM_MAJOR 226

/* ld wraps the calls of the libraries it links with too, and has to find the
 * wrappers for them */
#define WRAPPER __attribute__((visibility("default")))

typedef struct
{
   dbus_uint32_t maj, min;
   const char *path;
   Eina_Bool taken : 1;
} Fake_Node;

static Fake_Logind *_logind;
static pid_t _logind_pid;
static char _controller[256];
static Fake_Node _nodes[] = { { .path = "/dev/null" }, { .path = FAKE_LOGIND_CARD } };

/* elput looks for its session with libsystemd, which a test has none of */
static int
_fake_sd_pid_get_session(pid_t pid EINA_UNUSED, char **session)
{
   *session = strdup("test");
   return 0;
}

static int
_fake_sd_session_get_seat(const char *session EINA_UNUSED, char **seat)
{
   *seat = NULL;
   return 0;
}

static int
_fake_sd_session_get_vt(const char *session EINA_UNUSED, unsigned *vt)
{
   *vt = 1;
   return 0;
}

static int
_fake_sd_seat_can_tty(const char *seat EINA_UNUSED)
{
   return 0;
}

WRAPPER Eina_Bool
__wrap_eina_module_load(Eina_Module *module EINA_UNUSED)
{
   return EINA_TRUE;
}

WRAPPER void *
__wrap_eina_module_symbol_get(const Eina_Module *module EINA_UNUSED, const char *symbol)
{
   if (!strcmp(symbol, "sd_pid_get_session")) return _fake_sd_pid_get_session;
   if (!strcmp(symbol, "sd_session_get_seat")) return _fake_sd_session_get_seat;
   if (!strcmp(symbol, "sd_session_get_vt")) return _fake_sd_session_get_vt;
   if (!strcmp(symbol, "sd_seat_can_tty")) return _fake_sd_seat_can_tty;
   return NULL;
}

static Fake_Node *
_node_find(DBusMessage *msg)
{
   dbus_uint32_t maj, min;
   unsigned int i;

   if (!dbus_message_get_args(msg, NULL, DBUS_TYPE_UINT32, &maj,
                              DBUS_TYPE_UINT32, &min, DBUS_TYPE_INVALID))
     return NULL;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(_nodes); i++)
     if ((_nodes[i].maj == maj) && (_nodes[i].min == min)) return &_nodes[i];
   return NULL;
}

static void
_control_drop(void)
{
   unsigned int i;

   /* the devices go without a signal */
   for (i = 0; i < EINA_C_ARRAY_LENGTH(_nodes); i++)
     _nodes[i].taken = EINA_FALSE;
   _controller[0] = 0;
   _logind->held = 0;
   _logind->controlled = 0;
}

static DBusMessage *
_device_take(DBusMessage *msg)
{
   Fake_Node *node = _node_find(msg);
   DBusMessage *reply;
   dbus_bool_t inactive = FALSE;
   int fd;

   if (!node) return dbus_message_new_error(msg, DBUS_ERROR_FAILED, "No such device");
   if (node->taken)
     return dbus_message_new_error(msg, LOGIND_NAME ".DeviceIsTaken", "Device already taken");
   node->taken = EINA_TRUE;
   _logind->takes++;
   _logind->held++;
   fd = open(node->path, O_RDWR | O_CLOEXEC);
   reply = dbus_message_new_method_return(msg);
   dbus_message_append_args(reply, DBUS_TYPE_UNIX_FD, &fd,
                            DBUS_TYPE_BOOLEAN, &inactive, DBUS_TYPE_INVALID);
   close(fd);
   return reply;
}

static DBusMessage *
_device_release(DBusConnection *conn, DBusMessage *msg)
{
   Fake_Node *node = _node_find(msg);
   DBusMessage *sig;
   const char *type = "gone";
   dbus_uint32_t maj;

   if ((!node) || (!node->taken))
     return dbus_message_new_error(msg, LOGIND_NAME ".DeviceNotTaken", "Device not taken");
   node->taken = EINA_FALSE;
   _logind->held--;
   maj = strcmp(node->path, FAKE_LOGIND_CARD) ? node->maj : DRM_MAJOR;
   sig = dbus_message_new_signal(FAKE_LOGIND_SESSION_PATH, LOGIND_SESSION_IFACE, "PauseDevice");
   dbus_message_set_destination(sig, _controller);
   dbus_message_append_args(sig, DBUS_TYPE_UINT32, &maj, DBUS_TYPE_UINT32, &node->min,
                            DBUS_TYPE_STRING, &type, DBUS_TYPE_INVALID);
   dbus_connection_send(conn, sig, NULL);
   dbus_message_unref(sig);
   return dbus_message_new_method_return(msg);
}

static DBusMessage *
_call_answer(DBusConnection *conn, DBusMessage *msg)
{
   const char *member = dbus_message_get_member(msg);
   const char *sender = dbus_message_get_sender(msg);
   const char *path = FAKE_LOGIND_SESSION_PATH;
   DBusMessage *reply;

   if (!strcmp(member, "GetSession"))
     {
        reply = dbus_message_new_method_return(msg);
        dbus_message_append_args(reply, DBUS_TYPE_OBJECT_PATH, &path, DBUS_TYPE_INVALID);
        return reply;
     }
   if (!strcmp(member, "Activate")) return dbus_message_new_method_return(msg);
   if (!strcmp(member, "TakeControl"))
     {
        /* the same connection can take it again, and keeps its devices */
        if ((_controller[0]) && strcmp(_controller, sender))
          return dbus_message_new_error(msg, DBUS_ERROR_FAILED, "Session is controlled");
        snprintf(_controller, sizeof(_controller), "%s", sender);
        _logind->controlled = 1;
        return dbus_message_new_method_return(msg);
     }
   if (strcmp(_controller, sender))
     return dbus_message_new_error(msg, LOGIND_NAME ".NotInControl", "Not in control");
   if (!strcmp(member, "ReleaseControl"))
     {
        _control_drop();
        return dbus_message_new_method_return(msg);
     }
   if (!strcmp(member, "TakeDevice")) return _device_take(msg);
   if (!strcmp(member, "ReleaseDevice")) return _device_release(conn, msg);
   return dbus_message_new_error(msg, DBUS_ERROR_UNKNOWN_METHOD, member);
}

static void
_logind_run(int ready)
{
   DBusConnection *conn;
   DBusMessage *msg, *reply;
   struct stat st;
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(_nodes); i++)
     {
        if (stat(_nodes[i].path, &st)) _exit(1);
        _nodes[i].maj = major(st.st_rdev);
        _nodes[i].min = minor(st.st_rdev);
     }

   conn = dbus_connection_open_private(efl_test_dbus_address, NULL);
   if ((!conn) || (!dbus_bus_register(conn, NULL))) _exit(1);
   if (dbus_bus_request_name(conn, LOGIND_NAME, 0, NULL) !=
       DBUS_REQUEST_NAME_REPLY_PRIMARY_OWNER) _exit(1);
   if (write(ready, "", 1) != 1) _exit(1);
   close(ready);

   while (dbus_connection_read_write(conn, -1))
     {
        while ((msg = dbus_connection_pop_message(conn)))
          {
             if (dbus_message_get_type(msg) == DBUS_MESSAGE_TYPE_METHOD_CALL)
               {
                  reply = _call_answer(conn, msg);
                  if (dbus_message_get_type(reply) == DBUS_MESSAGE_TYPE_ERROR)
                    _logind->refusals++;
                  dbus_connection_send(conn, reply, NULL);
                  dbus_message_unref(reply);
               }
             dbus_message_unref(msg);
          }
     }
   _exit(0);
}

const volatile Fake_Logind *
fake_logind_start(void)
{
   int ready[2];
   char c;

   if (!efl_test_dbus_start())
     {
        efl_test_dbus_stop();
        return NULL;
     }
   _logind = mmap(NULL, sizeof(Fake_Logind), PROT_READ | PROT_WRITE,
                  MAP_SHARED | MAP_ANONYMOUS, -1, 0);
   ck_assert(_logind != MAP_FAILED);
   ck_assert_int_eq(pipe(ready), 0);
   _logind_pid = fork();
   ck_assert_int_ge(_logind_pid, 0);
   if (!_logind_pid)
     {
#ifdef __linux__
        prctl(PR_SET_PDEATHSIG, SIGKILL);
#endif
        close(ready[0]);
        _logind_run(ready[1]);
     }
   close(ready[1]);
   ck_assert_int_eq(read(ready[0], &c, 1), 1);
   close(ready[0]);
   return _logind;
}

void
fake_logind_stop(void)
{
   kill(_logind_pid, SIGKILL);
   waitpid(_logind_pid, NULL, 0);
   munmap(_logind, sizeof(Fake_Logind));
   efl_test_dbus_stop();
}
