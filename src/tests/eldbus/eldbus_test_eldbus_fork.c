#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <Eina.h>
#include <Ecore.h>
#include <Eldbus.h>

#include "ecore_internal.h"
#include "eldbus_internal.h"

#include "eldbus_suite.h"

#ifdef HAVE_FORK
# include <poll.h>
# include <signal.h>
# include <fcntl.h>
# include <sys/resource.h>
# include <sys/wait.h>
# include "../efl_test_dbus.h"

# define FORK_PATH "/org/efl/test/Fork"
# define FORK_IFACE "org.efl.test.Fork"

# define DAEMON_OR_SKIP()                                             \
  do                                                                  \
    {                                                                 \
       if (!efl_test_dbus_start())                                    \
         {                                                            \
            fprintf(stderr, "SKIP %s: no dbus-daemon could start\n",  \
                    __func__);                                        \
            efl_test_dbus_stop();                                     \
            return;                                                   \
         }                                                            \
    }                                                                 \
  while (0)

static Eina_Bool
_loop_quit_cb(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_loop_run(double seconds)
{
   ecore_timer_add(seconds, _loop_quit_cb, NULL);
   ecore_main_loop_begin();
}

/* Runs the loop until *count reaches wanted, for some seconds at most. */
static Eina_Bool
_loop_until_within(const int *count, int wanted, double seconds)
{
   double end = ecore_time_get() + seconds;

   while ((*count < wanted) && (ecore_time_get() < end))
     {
        _loop_run(0.01);
     }
   return *count >= wanted;
}

static Eina_Bool
_loop_until(const int *count, int wanted)
{
   return _loop_until_within(count, wanted, 5.0);
}

static void
_reply_cb(void *data, const Eldbus_Message *msg,
          Eldbus_Pending *pending EINA_UNUSED)
{
   int *replies = data;

   if (!eldbus_message_error_get(msg, NULL, NULL)) (*replies)++;
}

/* A call to the bus and its reply: what conn asked before is done. */
static Eina_Bool
_round_trip(Eldbus_Connection *conn)
{
   Eldbus_Message *msg;
   int replies = 0;

   msg = eldbus_message_method_call_new(ELDBUS_FDO_BUS, ELDBUS_FDO_PATH,
                                        ELDBUS_FDO_INTERFACE, "GetId");
   if (!eldbus_connection_send(conn, msg, _reply_cb, &replies, 2000))
     return EINA_FALSE;
   return _loop_until(&replies, 1);
}

static void
_ping_cb(void *data, const Eldbus_Message *msg EINA_UNUSED)
{
   int *pings = data;

   (*pings)++;
}

static void
_ping_send(Eldbus_Connection *conn)
{
   eldbus_connection_send(conn,
                          eldbus_message_signal_new(FORK_PATH, FORK_IFACE,
                                                    "Ping"),
                          NULL, NULL, -1);
}

/* What the child of a fork and its parent tell each other. */
typedef struct
{
   int to_child[2];
   int to_parent[2];
   pid_t pid;
} Fork_Pipes;

static void
_byte_write(int fd)
{
   ssize_t r = write(fd, "K", 1);

   (void)r;
}

static Eina_Bool
_byte_read(int fd)
{
   struct pollfd pfd = { fd, POLLIN, 0 };
   char c;

   if (poll(&pfd, 1, 10000) <= 0) return EINA_FALSE;
   return read(fd, &c, 1) == 1;
}

static int
_child_status(pid_t pid)
{
   int status = -1;

   ck_assert_int_eq(waitpid(pid, &status, 0), pid);
   return status;
}

/* The child has none of the sockets of its parent: what the parent is sent
 * while the child runs its loop is for the parent, for every kind of
 * connection. */
EFL_START_TEST(eldbus_fork_reset_leaves_messages_to_the_parent)
{
   Eldbus_Connection *private, *shared, *emitter;
   Fork_Pipes p;
   int private_pings = 0, shared_pings = 0, status;

   DAEMON_OR_SKIP();
   private = eldbus_private_address_connection_get(efl_test_dbus_address);
   shared = eldbus_address_connection_get(efl_test_dbus_address);
   emitter = eldbus_private_address_connection_get(efl_test_dbus_address);
   ck_assert(private && shared && emitter);
   eldbus_signal_handler_add(private, NULL, FORK_PATH, FORK_IFACE, "Ping",
                             _ping_cb, &private_pings);
   eldbus_signal_handler_add(shared, NULL, FORK_PATH, FORK_IFACE, "Ping",
                             _ping_cb, &shared_pings);
   ck_assert(_round_trip(private));
   ck_assert(_round_trip(shared));

   ck_assert_int_eq(pipe(p.to_child), 0);
   ck_assert_int_eq(pipe(p.to_parent), 0);
   p.pid = fork();
   ck_assert_int_ge(p.pid, 0);
   if (!p.pid)
     {
        ecore_fork_reset();
        _byte_write(p.to_parent[1]);
        if (!_byte_read(p.to_child[0])) _exit(2);
        _loop_run(0.5);
        _exit(0);
     }
   ck_assert(_byte_read(p.to_parent[0]));
   _ping_send(emitter);
   _byte_write(p.to_child[1]);
   status = _child_status(p.pid);
   ck_assert_msg(WIFEXITED(status) && !WEXITSTATUS(status),
                 "child ended with status %#x", status);

   ck_assert(_loop_until(&private_pings, 1));
   ck_assert(_loop_until(&shared_pings, 1));

   eldbus_connection_unref(emitter);
   eldbus_connection_unref(shared);
   eldbus_connection_unref(private);
   close(p.to_child[0]);
   close(p.to_child[1]);
   close(p.to_parent[0]);
   close(p.to_parent[1]);
   efl_test_dbus_stop();
}
EFL_END_TEST

static Eldbus_Connection *_child_conn;

/* What the reset of a service does when it is the only user of eldbus: it
 * shuts eldbus down and starts it again. */
static void
_restart_reset(void *data EINA_UNUSED)
{
   if (eldbus_shutdown() != 0) _exit(3);
   if (eldbus_init() != 1) _exit(4);
   _child_conn = eldbus_address_connection_get(efl_test_dbus_address);
}

/* A connection made by a fork reset callback works in the child. */
EFL_START_TEST(eldbus_fork_reset_keeps_the_connections_of_the_child)
{
   pid_t pid;
   int status;

   DAEMON_OR_SKIP();
   /* The program holds Ecore, as a service that restarts eldbus does. */
   ck_assert(ecore_init());
   ck_assert(ecore_fork_reset_callback_add(_restart_reset, NULL));
   pid = fork();
   ck_assert_int_ge(pid, 0);
   if (!pid)
     {
        ecore_fork_reset();
        if (!_child_conn) _exit(5);
        _exit(_round_trip(_child_conn) ? 0 : 6);
     }
   status = _child_status(pid);
   ck_assert_msg(WIFEXITED(status) && !WEXITSTATUS(status),
                 "child ended with status %#x", status);
   ecore_fork_reset_callback_del(_restart_reset, NULL);
   ecore_shutdown();
   efl_test_dbus_stop();
}
EFL_END_TEST

static Eldbus_Connection *_inherited;
static Eldbus_Signal_Handler *_inherited_handler;
static int _pending_calls;

/* The reset of a service: it lets go of what it had in the parent. */
static void
_service_reset(void *data EINA_UNUSED)
{
   eldbus_signal_handler_del(_inherited_handler);
   eldbus_connection_unref(_inherited);
}

static void
_pending_cb(void *data EINA_UNUSED, const Eldbus_Message *msg EINA_UNUSED,
            Eldbus_Pending *pending EINA_UNUSED)
{
   _pending_calls++;
}

/* fork() as a child that keeps using D-Bus does it. */
static pid_t
_forgetful_fork(void)
{
   pid_t pid;

   eldbus_fork_forget_set(EINA_TRUE);
   pid = fork();
   if (!pid) ecore_fork_reset();
   eldbus_fork_forget_set(EINA_FALSE);
   return pid;
}

/* Returns the number of the first thing that fails in the child. */
static int
_forgetful_child(const char *parent_name)
{
   Eldbus_Connection *conn;
   const char *name;

   _loop_run(0.5);
   if (_pending_calls) return 3;
   conn = eldbus_address_connection_get(efl_test_dbus_address);
   if (!conn) return 4;
   if (!_round_trip(conn)) return 5;
   name = eldbus_connection_unique_name_get(conn);
   if (!name || !strcmp(name, parent_name)) return 6;
   eldbus_connection_unref(conn);
   return 0;
}

/* A child told to forget the connections of its parent writes nothing on
 * them, and runs none of their callbacks unless a service unrefs them: the
 * parent keeps its match rules and its calls, and the child gets connections
 * of its own. */
EFL_START_TEST(eldbus_fork_forget)
{
   Eldbus_Connection *emitter, *busy;
   Eldbus_Pending *pending;
   char *name;
   int pings = 0, status;
   pid_t pid;

   DAEMON_OR_SKIP();
   ck_assert(ecore_init());
   /* The service registers before eldbus does, as one that starts eldbus
    * later would. */
   ck_assert_int_eq(eldbus_shutdown(), 0);
   ck_assert(ecore_fork_reset_callback_add(_service_reset, NULL));
   ck_assert_int_eq(eldbus_init(), 1);
   _inherited = eldbus_address_connection_get(efl_test_dbus_address);
   emitter = eldbus_private_address_connection_get(efl_test_dbus_address);
   busy = eldbus_private_address_connection_get(efl_test_dbus_address);
   ck_assert(_inherited && emitter && busy);
   ck_assert(_round_trip(busy));
   _inherited_handler = eldbus_signal_handler_add(_inherited, NULL, FORK_PATH,
                                                  FORK_IFACE, "Ping",
                                                  _ping_cb, &pings);
   ck_assert(_round_trip(_inherited));
   ck_assert_ptr_nonnull(eldbus_connection_unique_name_get(_inherited));
   /* libdbus frees its own copy with the connection. */
   name = strdup(eldbus_connection_unique_name_get(_inherited));
   /* One that no service touches in the child, with a timeout there. */
   pending = eldbus_connection_send(busy,
                                    eldbus_message_method_call_new(ELDBUS_FDO_BUS,
                                                                   ELDBUS_FDO_PATH,
                                                                   ELDBUS_FDO_INTERFACE,
                                                                   "GetId"),
                                    _pending_cb, NULL, 200);
   ck_assert_ptr_nonnull(pending);

   pid = _forgetful_fork();
   ck_assert_int_ge(pid, 0);
   if (!pid) _exit(_forgetful_child(name));
   status = _child_status(pid);
   ck_assert_msg(WIFEXITED(status) && !WEXITSTATUS(status),
                 "child ended with status %#x", status);
   ecore_fork_reset_callback_del(_service_reset, NULL);

   ck_assert(_loop_until(&_pending_calls, 1));
   _ping_send(emitter);
   ck_assert(_loop_until(&pings, 1));
   ck_assert(_round_trip(_inherited));

   eldbus_signal_handler_del(_inherited_handler);
   eldbus_connection_unref(_inherited);
   eldbus_connection_unref(emitter);
   eldbus_connection_unref(busy);
   free(name);
   ecore_shutdown();
   efl_test_dbus_stop();
}
EFL_END_TEST

/* More than the fds libdbus accepts to hold in the messages it was asked to
 * keep, by the size of the batches. */
# define HELD_MAX 8000
# define HELD_BATCH 100
# define HELD_FDS (HELD_MAX + 1024)

static Eldbus_Message *_held[HELD_MAX];
static int _held_count;

static void
_hold_cb(void *data EINA_UNUSED, const Eldbus_Message *msg)
{
   if (_held_count < HELD_MAX)
     _held[_held_count++] = eldbus_message_ref((Eldbus_Message *)msg);
}

static void
_held_release(int count)
{
   int i;

   for (i = 0; i < count; i++)
     {
        eldbus_message_unref(_held[i]);
        _held[i] = NULL;
     }
}

/* Room for every message held, its fd included, in this process and in the
 * daemon it starts. old is what to set back. */
static Eina_Bool
_fd_limit_raise(struct rlimit *old)
{
   struct rlimit limit;

   if (getrlimit(RLIMIT_NOFILE, old)) return EINA_FALSE;
   if (old->rlim_cur >= HELD_FDS) return EINA_TRUE;
   limit = *old;
   limit.rlim_cur = HELD_FDS;
   return !setrlimit(RLIMIT_NOFILE, &limit);
}

/* Takes back what was freed last, whatever its size up to 256 bytes, where
 * malloc() reuses that first, as glibc does by default, and fills it: a
 * function pointer read from there later is not NULL nor valid. */
static void
_freed_memory_take(void)
{
   static void *volatile blocks[16 * 64];
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(blocks); i++)
     {
        size_t size = ((i / 64) + 1) * 16;
        void *block = malloc(size);

        if (block) memset(block, 0xa5, size);
        blocks[i] = block;
     }
}

/* The forgetful child forks again. Returns how its own child ended. */
static int
_forgetful_child_forks(void)
{
   pid_t pid;
   int status;

   _freed_memory_take();
   pid = fork();
   if (pid < 0) return 2;
   if (!pid)
     {
        ecore_fork_reset();
        _exit(0);
     }
   if (waitpid(pid, &status, 0) != pid) return 3;
   if (!WIFEXITED(status)) return 4;
   return WEXITSTATUS(status);
}

/* libdbus stops reading a connection while the messages held from it have too
 * many fds: its read watch is off when the child forgets it, and is freed by
 * the close. The child must not keep a pointer to it, as a later fork reset
 * would write there. It would then crash where malloc() gives the freed block
 * back, as glibc does by default, and valgrind reports the accesses
 * anywhere. */
EFL_START_TEST(eldbus_fork_forget_then_reset_again)
{
   Eldbus_Connection *conn, *emitter;
   Eldbus_Signal_Handler *handler;
   struct rlimit old_limit;
   int fd, sent = 0, held, status, i;
   pid_t pid;

   if (!_fd_limit_raise(&old_limit))
     {
        fprintf(stderr, "SKIP %s: cannot have %d fds\n", __func__, HELD_FDS);
        return;
     }
   if (!efl_test_dbus_start())
     {
        fprintf(stderr, "SKIP %s: no dbus-daemon could start\n", __func__);
        efl_test_dbus_stop();
        setrlimit(RLIMIT_NOFILE, &old_limit);
        return;
     }
   ck_assert(ecore_init());
   fd = open("/dev/null", O_RDONLY);
   ck_assert_int_ge(fd, 0);
   conn = eldbus_address_connection_get(efl_test_dbus_address);
   emitter = eldbus_private_address_connection_get(efl_test_dbus_address);
   ck_assert(conn && emitter);
   handler = eldbus_signal_handler_add(conn, NULL, FORK_PATH, FORK_IFACE,
                                       "Fd", _hold_cb, NULL);
   ck_assert(_round_trip(conn));

   /* By batches, as eldbus does not watch for a socket to be writable. */
   while ((sent < HELD_MAX) && (_held_count == sent))
     {
        for (i = 0; i < HELD_BATCH; i++, sent++)
          {
             Eldbus_Message *msg;

             msg = eldbus_message_signal_new(FORK_PATH, FORK_IFACE, "Fd");
             ck_assert(eldbus_message_arguments_append(msg, "h", fd));
             eldbus_connection_send(emitter, msg, NULL, NULL, -1);
          }
        /* A batch takes milliseconds: a second without its end is libdbus
         * not reading any more. */
        _loop_until_within(&_held_count, sent, 1.0);
     }
   held = _held_count;
   if (held && (held < sent)) _loop_run(1.0);
   if (!held)
     fprintf(stderr, "SKIP %s: the bus passes no fd\n", __func__);
   else if ((held == sent) || (_held_count != held))
     {
        fprintf(stderr, "SKIP %s: libdbus did not stop reading\n", __func__);
        _held_release(_held_count);
     }
   else
     {
        pid = _forgetful_fork();
        ck_assert_int_ge(pid, 0);
        if (!pid) _exit(_forgetful_child_forks());
        status = _child_status(pid);
        ck_assert_msg(WIFEXITED(status) && !WEXITSTATUS(status),
                      "child ended with status %#x", status);

        /* The parent reads the rest once it lets go of the messages. */
        _held_release(held);
        ck_assert(_loop_until(&_held_count, sent));
        for (i = held; i < sent; i++)
          {
             eldbus_message_unref(_held[i]);
          }
     }

   eldbus_signal_handler_del(handler);
   eldbus_connection_unref(emitter);
   eldbus_connection_unref(conn);
   close(fd);
   ecore_shutdown();
   efl_test_dbus_stop();
   setrlimit(RLIMIT_NOFILE, &old_limit);
}
EFL_END_TEST
#endif

void eldbus_test_eldbus_fork(TCase *tc)
{
#ifdef HAVE_FORK
   tcase_add_test(tc, eldbus_fork_reset_leaves_messages_to_the_parent);
   tcase_add_test(tc, eldbus_fork_reset_keeps_the_connections_of_the_child);
   tcase_add_test(tc, eldbus_fork_forget);
   tcase_add_test(tc, eldbus_fork_forget_then_reset_again);
#else
   (void)tc;
#endif
}
