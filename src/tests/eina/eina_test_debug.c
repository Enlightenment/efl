#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>

#include "eina_suite.h"
#include "../../lib/eina/eina_debug_private.h"
#ifndef _WIN32
# ifdef __linux__
#  include <dirent.h>
# endif
# include <signal.h>
# include <sys/socket.h>
# include <sys/un.h>
# include <sys/wait.h>
# include <time.h>
# ifdef __GLIBC__
#  include <malloc.h>
# endif
#endif
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#ifdef _WIN32
# define NULL_DEVICE "NUL"
#else
# define NULL_DEVICE "/dev/null"
#endif

/* There is no pipe behind the debug timer on Windows: shutting down must leave
 * alone descriptor zero, which is the standard input or whatever was opened in
 * its place. */
EFL_START_TEST(eina_test_debug_shutdown_keeps_descriptor_zero)
{
   struct stat st;

   /* open hands out the lowest descriptor that is free */
   if (fstat(0, &st) != 0)
     ck_assert_int_eq(open(NULL_DEVICE, O_RDONLY), 0);

   ck_assert_int_eq(eina_shutdown(), 0);
   ck_assert_int_eq(eina_init(), 1);

   ck_assert_int_eq(fstat(0, &st), 0);
}
EFL_END_TEST

#ifdef SIGPROF
EFL_START_TEST(eina_test_debug_sighandler)
{
   /* ensure this doesn't crash */
   raise(SIGPROF);
}
EFL_END_TEST
#endif

#ifndef _WIN32
static int _churn_stop = 0;

static void *
_thread_noop(void *data EINA_UNUSED, Eina_Thread t EINA_UNUSED)
{
   return NULL;
}

static void *
_thread_churn(void *data EINA_UNUSED, Eina_Thread t EINA_UNUSED)
{
   Eina_Thread th;

   while (!__atomic_load_n(&_churn_stop, __ATOMIC_ACQUIRE))
     {
        if (eina_thread_create(&th, EINA_THREAD_NORMAL, -1, _thread_noop, NULL))
          eina_thread_join(th);
     }
   return NULL;
}

/* Every thread start and exit takes the debug thread lock. A fork while
 * one of them holds it used to leave the child spinning on it forever in
 * eina_debug_fork_reset(). */
EFL_START_TEST(eina_test_debug_fork_reset_while_threads_start)
{
   Eina_Thread churn[8];
   unsigned int i, hung = 0;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(churn); i++)
     fail_if(!eina_thread_create(&churn[i], EINA_THREAD_NORMAL, -1, _thread_churn, NULL));
   for (i = 0; (i < 300) && !hung; i++)
     {
        pid_t child = fork();
        int status, t;

        if (!child)
          {
             eina_debug_fork_reset();
             _exit(0);
          }
        fail_if(child < 0);
        for (t = 0; t < 200; t++)
          {
             if (waitpid(child, &status, WNOHANG) == child) break;
             usleep(5000);
          }
        if (t == 200)
          {
             hung++;
             kill(child, SIGKILL);
             waitpid(child, &status, 0);
          }
     }
   __atomic_store_n(&_churn_stop, 1, __ATOMIC_RELEASE);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(churn); i++)
     eina_thread_join(churn[i]);
   ck_assert_msg(!hung, "a child hung in eina_debug_fork_reset() after %u forks", i);
}
EFL_END_TEST
#endif

#ifdef HAVE_FORK
/* A debug session needs no efl_debugd, only something listening where the
 * local session connects: connecting makes the session the one that
 * eina_debug_opcodes_register(NULL, ...) uses. */
static int
_debug_listener_open(char *path, size_t size)
{
   struct sockaddr_un addr;
   char *slash;
   int fd;

   eina_vpath_resolve_snprintf(path, size, "(:usr.run:)/%s/%s/%i",
                               LOCAL_SERVER_PATH, LOCAL_SERVER_NAME,
                               LOCAL_SERVER_PORT);
   /* Never the runtime directory of the user: the suite points it to a
    * directory of its own. */
   ck_assert_ptr_nonnull(getenv("EINA_SUITE_RUN_DIR"));
   ck_assert_int_eq(strncmp(path, getenv("EINA_SUITE_RUN_DIR"),
                            strlen(getenv("EINA_SUITE_RUN_DIR"))), 0);
   for (slash = strchr(path + 1, '/'); slash; slash = strchr(slash + 1, '/'))
     {
        *slash = '\0';
        mkdir(path, 0700);
        *slash = '/';
     }
   fd = socket(AF_UNIX, SOCK_STREAM, 0);
   ck_assert_int_ge(fd, 0);
   memset(&addr, 0, sizeof(addr));
   addr.sun_family = AF_UNIX;
   snprintf(addr.sun_path, sizeof(addr.sun_path), "%s", path);
   /* a test that failed leaves its socket behind */
   unlink(path);
   ck_assert_int_eq(bind(fd, (struct sockaddr *)&addr, sizeof(addr)), 0);
   ck_assert_int_eq(listen(fd, 4), 0);
   return fd;
}

static void
_debug_listener_close(int fd, char *path)
{
   char *slash;
   int i;

   close(fd);
   unlink(path);
   for (i = 0; i < 2; i++)
     {
        slash = strrchr(path, '/');
        *slash = '\0';
        rmdir(path);
     }
}

# ifdef __linux__
static Eina_Bool
_debug_monitor_thread_runs(void)
{
   struct dirent *de;
   Eina_Bool runs = EINA_FALSE;
   DIR *dir;

   dir = opendir("/proc/self/task");
   ck_assert_ptr_nonnull(dir);
   while ((!runs) && (de = readdir(dir)))
     {
        char path[64], name[32] = "";
        FILE *f;

        if (de->d_name[0] == '.') continue;
        snprintf(path, sizeof(path), "/proc/self/task/%.20s/comm", de->d_name);
        f = fopen(path, "r");
        if (!f) continue;
        runs = fgets(name, sizeof(name), f) && !strcmp(name, "Edbg-mon\n");
        fclose(f);
     }
   closedir(dir);
   return runs;
}
# endif

/* Waits until the monitor thread has ended: it is then done with the
 * session and its lock. Where that cannot be seen, it is given time. */
static void
_debug_monitor_thread_wait(void)
{
   struct timespec pause = { 0, 1000 * 1000 };
   int i;

# ifdef __linux__
   for (i = 0; (i < 5000) && _debug_monitor_thread_runs(); i++)
     {
        nanosleep(&pause, NULL);
     }
   ck_assert(!_debug_monitor_thread_runs());
# else
   for (i = 0; i < 100; i++)
     {
        nanosleep(&pause, NULL);
     }
# endif
}

/* Connects a session and makes the daemon go away: its monitor thread
 * closes it, and it stays in the list of sessions. Returns the number that
 * was the fd of the session. */
static int
_debug_session_left_by_daemon(int listener)
{
   struct timespec pause = { 0, 1000 * 1000 };
   int peer, probe, i;

   probe = open(NULL_DEVICE, O_RDONLY);
   ck_assert_int_ge(probe, 0);
   close(probe);
   ck_assert_ptr_nonnull(eina_debug_local_connect(EINA_FALSE));
   ck_assert_int_ge(fcntl(probe, F_GETFD), 0);
   peer = accept(listener, NULL, NULL);
   ck_assert_int_ge(peer, 0);
   close(peer);
   for (i = 0; (i < 5000) && (fcntl(probe, F_GETFD) >= 0); i++)
     {
        nanosleep(&pause, NULL);
     }
   ck_assert_int_lt(fcntl(probe, F_GETFD), 0);
   _debug_monitor_thread_wait();
   return probe;
}

/* A plain fork() and eina_debug_fork_reset() in the child, which tells 'K' if
 * child_ok does. The memory the child frees is filled with garbage where the C
 * library can, for a use of a freed session to crash. */
static Eina_Bool
_debug_fork_reset_run(Eina_Bool (*child_ok)(void *data), void *data)
{
   int fds[2];
   pid_t pid;
   Eina_Bool ok;

   ck_assert_int_eq(pipe(fds), 0);
   fcntl(fds[0], F_SETFL, O_NONBLOCK);
   pid = fork();
   if (pid == 0)
     {
        close(fds[0]);
# ifdef M_PERTURB
        mallopt(M_PERTURB, 0x5a);
# endif
        eina_debug_fork_reset();
        efl_test_fork_verdict_write(fds[1], child_ok(data));
     }
   ck_assert_int_ne(pid, -1);
   close(fds[1]);
   ok = efl_test_fork_verdict_read(fds[0]);
   if (!ok) kill(pid, SIGKILL);
   close(fds[0]);
   waitpid(pid, NULL, 0);
   return ok;
}

static const Eina_Debug_Opcode _debug_test_ops[] =
{
   { NULL, NULL, NULL }
};

static Eina_Bool
_debug_register_ok(void *data EINA_UNUSED)
{
   eina_debug_opcodes_register(NULL, _debug_test_ops, NULL, NULL);
   return EINA_TRUE;
}

/* The reset of the child terminates and frees the session its parent had
 * already terminated: the restart must not register on it. */
EFL_START_TEST(eina_test_debug_fork_reset_forgets_session)
{
   char path[108];
   int listener;

   listener = _debug_listener_open(path, sizeof(path));
   _debug_session_left_by_daemon(listener);
   ck_assert_msg(_debug_fork_reset_run(_debug_register_ok, NULL),
                 "the child used the session its reset freed");
   _debug_listener_close(listener, path);
}
EFL_END_TEST

typedef struct
{
   struct stat file;
   int fd;
} Debug_Reused_Fd;

static Eina_Bool
_debug_reused_fd_ok(void *data)
{
   Debug_Reused_Fd *reused = data;
   struct stat seen;

   return (fstat(reused->fd, &seen) == 0) && S_ISCHR(seen.st_mode) &&
          (seen.st_rdev == reused->file.st_rdev);
}

/* The number of the fd of a terminated session is free, and the parent may
 * give it to something else (the pipes of a process it is about to start,
 * for instance): a child must not close it while it resets the debug
 * module. */
EFL_START_TEST(eina_test_debug_fork_reset_keeps_reused_fd)
{
   Debug_Reused_Fd reused;
   char path[108];
   int listener, fd;

   listener = _debug_listener_open(path, sizeof(path));
   reused.fd = _debug_session_left_by_daemon(listener);
   fd = open(NULL_DEVICE, O_RDONLY);
   ck_assert_int_ge(fd, 0);
   ck_assert_int_eq(fstat(fd, &reused.file), 0);
   if (fd != reused.fd)
     {
        ck_assert_int_eq(dup2(fd, reused.fd), reused.fd);
        close(fd);
     }
   ck_assert_msg(_debug_fork_reset_run(_debug_reused_fd_ok, &reused),
                 "the child closed the fd the parent had given away");
   close(reused.fd);
   _debug_listener_close(listener, path);
}
EFL_END_TEST
#endif

void
eina_test_debug(TCase *tc)
{
   tcase_add_test(tc, eina_test_debug_shutdown_keeps_descriptor_zero);
#ifdef SIGPROF
   if (!eina_streq(getenv("CK_FORK"), "no"))
     tcase_add_test_raise_signal(tc, eina_test_debug_sighandler, SIGPROF);
#endif
#ifndef _WIN32
   tcase_add_test(tc, eina_test_debug_fork_reset_while_threads_start);
#endif
#ifdef HAVE_FORK
   tcase_add_test(tc, eina_test_debug_fork_reset_forgets_session);
   tcase_add_test(tc, eina_test_debug_fork_reset_keeps_reused_fd);
#endif
}
