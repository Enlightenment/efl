#ifndef EFL_TEST_DBUS_H
#define EFL_TEST_DBUS_H

/* A dbus-daemon of a test, so that it never touches the buses of the user. */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <poll.h>
#include <signal.h>
#include <unistd.h>
#include <sys/wait.h>
#ifdef __linux__
# include <sys/prctl.h>
#endif

#include <Eina.h>

static pid_t efl_test_dbus_pid;
static char efl_test_dbus_address[256];
static const char *const efl_test_dbus_vars[] =
{
   "DBUS_SESSION_BUS_ADDRESS", "DBUS_SYSTEM_BUS_ADDRESS"
};
static char *efl_test_dbus_saved[EINA_C_ARRAY_LENGTH(efl_test_dbus_vars)];

/* Starts the daemon and points the addresses of the session and system buses
 * at it, so that nothing that runs in between reaches another bus. EINA_FALSE
 * when no daemon can be started: the test is to skip, without connecting to
 * anything. */
static inline Eina_Bool
efl_test_dbus_start(void)
{
   struct pollfd pfd;
   size_t len = 0;
   char *end = NULL;
   unsigned int i;
   int fds[2];

   if (pipe(fds)) return EINA_FALSE;
   efl_test_dbus_pid = fork();
   if (efl_test_dbus_pid < 0) return EINA_FALSE;
   if (!efl_test_dbus_pid)
     {
        char arg[32];

#ifdef __linux__
        prctl(PR_SET_PDEATHSIG, SIGKILL);
#endif
        close(fds[0]);
        snprintf(arg, sizeof(arg), "--print-address=%d", fds[1]);
        execlp("dbus-daemon", "dbus-daemon", "--session", "--nofork",
               "--nopidfile", arg, NULL);
        _exit(127);
     }
   close(fds[1]);
   pfd.fd = fds[0];
   pfd.events = POLLIN;
   while (!end && (len < (sizeof(efl_test_dbus_address) - 1)) &&
          (poll(&pfd, 1, 10000) > 0))
     {
        ssize_t r = read(fds[0], efl_test_dbus_address + len,
                         sizeof(efl_test_dbus_address) - 1 - len);

        if (r <= 0) break;
        len += r;
        efl_test_dbus_address[len] = 0;
        end = strchr(efl_test_dbus_address, '\n');
     }
   close(fds[0]);
   if (!end)
     {
        /* Nothing was set: efl_test_dbus_stop() has nothing to restore. */
        efl_test_dbus_address[0] = 0;
        return EINA_FALSE;
     }
   *end = 0;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(efl_test_dbus_vars); i++)
     {
        const char *old = getenv(efl_test_dbus_vars[i]);

        efl_test_dbus_saved[i] = old ? strdup(old) : NULL;
        setenv(efl_test_dbus_vars[i], efl_test_dbus_address, 1);
     }
   return EINA_TRUE;
}

static inline void
efl_test_dbus_stop(void)
{
   unsigned int i;

   if (efl_test_dbus_pid <= 0) return;
   kill(efl_test_dbus_pid, SIGTERM);
   waitpid(efl_test_dbus_pid, NULL, 0);
   efl_test_dbus_pid = 0;
   if (!efl_test_dbus_address[0]) return;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(efl_test_dbus_vars); i++)
     {
        if (efl_test_dbus_saved[i])
          setenv(efl_test_dbus_vars[i], efl_test_dbus_saved[i], 1);
        else
          unsetenv(efl_test_dbus_vars[i]);
        free(efl_test_dbus_saved[i]);
        efl_test_dbus_saved[i] = NULL;
     }
   efl_test_dbus_address[0] = 0;
}

#endif
