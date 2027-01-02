#ifndef EFL_TEST_DBUS_WIN32_H
#define EFL_TEST_DBUS_WIN32_H

/* A dbus-daemon for a whole suite, on Windows. Without it libdbus starts one
 * that stays after the suite with its output open: meson waits for the end of
 * that output until the timeout of the test. */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#undef WIN32_LEAN_AND_MEAN

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <Eina.h>

/* Starts the daemon and sets the address of the session bus to it. The daemon
 * ends with this process, however it ends: the system then closes the handle
 * of the job, which is left open for that. */
static inline Eina_Bool
efl_test_dbus_suite_start(void)
{
   char cmd[] = "dbus-daemon --session --nofork --nopidfile --print-address "
     "--address=nonce-tcp:host=127.0.0.1";
   SECURITY_ATTRIBUTES inherited = { sizeof(inherited), NULL, TRUE };
   JOBOBJECT_EXTENDED_LIMIT_INFORMATION limits = { 0 };
   STARTUPINFOA si = { 0 };
   PROCESS_INFORMATION pi;
   HANDLE job, output, daemon_output;
   char address[1024];
   char *end = NULL;
   DWORD len = 0, r;
   Eina_Bool started;

   job = CreateJobObjectA(NULL, NULL);
   if (!job) return EINA_FALSE;
   limits.BasicLimitInformation.LimitFlags = JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE;
   if (!SetInformationJobObject(job, JobObjectExtendedLimitInformation,
                                &limits, sizeof(limits)))
     return EINA_FALSE;
   if (!CreatePipe(&output, &daemon_output, &inherited, 0)) return EINA_FALSE;
   SetHandleInformation(output, HANDLE_FLAG_INHERIT, 0);

   si.cb = sizeof(si);
   si.dwFlags = STARTF_USESTDHANDLES;
   si.hStdOutput = daemon_output;
   si.hStdError = GetStdHandle(STD_ERROR_HANDLE);
   started = !!CreateProcessA(NULL, cmd, NULL, NULL, TRUE,
                              CREATE_SUSPENDED | CREATE_NO_WINDOW,
                              NULL, NULL, &si, &pi);
   CloseHandle(daemon_output);
   if (started)
     {
        if (AssignProcessToJobObject(job, pi.hProcess)) ResumeThread(pi.hThread);
        else TerminateProcess(pi.hProcess, 1);
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
     }

   while (!end && (len < (sizeof(address) - 1)) &&
          ReadFile(output, address + len, sizeof(address) - 1 - len, &r, NULL) && r)
     {
        len += r;
        address[len] = 0;
        end = strpbrk(address, "\r\n");
     }
   CloseHandle(output);
   if (!end) return EINA_FALSE;
   *end = 0;
   return !_putenv_s("DBUS_SESSION_BUS_ADDRESS", address);
}

#endif
