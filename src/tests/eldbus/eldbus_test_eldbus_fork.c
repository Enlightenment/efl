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

#include "eldbus_suite.h"
#include "../efl_test_dbus.h"

#ifdef HAVE_FORK
# include <poll.h>
# include <signal.h>
# include <sys/wait.h>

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

/* Runs the loop until *count reaches wanted, for 5 seconds at most. */
static Eina_Bool
_loop_until(const int *count, int wanted)
{
   double end = ecore_time_get() + 5.0;

   while ((*count < wanted) && (ecore_time_get() < end))
     {
        _loop_run(0.01);
     }
   return *count >= wanted;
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

#endif

void eldbus_test_eldbus_fork(TCase *tc)
{
#ifdef HAVE_FORK
   tcase_add_test(tc, eldbus_fork_reset_leaves_messages_to_the_parent);
   tcase_add_test(tc, eldbus_fork_reset_keeps_the_connections_of_the_child);
#else
   (void)tc;
#endif
}
