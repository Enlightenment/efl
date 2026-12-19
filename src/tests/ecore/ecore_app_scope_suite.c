#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

#include <Ecore.h>
#include <Eldbus.h>

#include <check.h>
#include "../efl_check.h"

/* ecore_app_scope_attach() is tested twice over:
 *
 * - against the systemd user manager of the user, when there is one: the
 *   child it moves is looked for in /proc/<pid>/cgroup. Without one, these
 *   tests say so and do nothing: they run on any Linux desktop with systemd
 * - against a fake user manager on a bus of its own, run by dbus-daemon,
 *   for what a real one does not do on demand: fail a job, end another job
 *   meanwhile, or never answer */

#define TEST_LAUNCHER "efl-test"
#define TEST_APP_ID "org.enlightenment.Test-scope"
// TEST_LAUNCHER and TEST_APP_ID in a unit name, '-' escaped
#define TEST_UNIT_PREFIX "app-efl\\x2dtest-org.enlightenment.Test\\x2dscope-"

typedef struct
{
   char *unit; // what the callback was given
   pid_t again; // for _scope_cb_again() to move
   int calls;
   Eina_Bool cb_in_attach : 1;
} Result;

static char *bus_address_saved = NULL;

static void
_bus_address_set(const char *address)
{
   const char *s = getenv("DBUS_SESSION_BUS_ADDRESS");

   bus_address_saved = s ? strdup(s) : NULL;
   setenv("DBUS_SESSION_BUS_ADDRESS", address, 1);
}

static void
_bus_address_restore(void)
{
   if (bus_address_saved) setenv("DBUS_SESSION_BUS_ADDRESS", bus_address_saved, 1);
   else unsetenv("DBUS_SESSION_BUS_ADDRESS");
   free(bus_address_saved);
   bus_address_saved = NULL;
}

static Eina_Bool in_attach = EINA_FALSE;

static void
_scope_cb(void *data, Ecore_App_Scope *scope EINA_UNUSED, const char *unit)
{
   Result *res = data;

   res->calls++;
   if (in_attach) res->cb_in_attach = EINA_TRUE;
   free(res->unit);
   res->unit = unit ? strdup(unit) : NULL;
   ecore_main_loop_quit();
}

static Ecore_App_Scope *
_attach(pid_t pid, const char *slice, Result *res)
{
   Ecore_App_Scope *scope;

   in_attach = EINA_TRUE;
   scope = ecore_app_scope_attach(pid, TEST_LAUNCHER, TEST_APP_ID, slice,
                                  _scope_cb, res);
   in_attach = EINA_FALSE;
   return scope;
}

static Eina_Bool
_cb_loop_timeout(void *data)
{
   Eina_Bool *expired = data;

   *expired = EINA_TRUE;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

// EINA_FALSE when it ran for seconds without being quit
static Eina_Bool
_loop_run(double seconds)
{
   Eina_Bool expired = EINA_FALSE;
   Ecore_Timer *timer = ecore_timer_add(seconds, _cb_loop_timeout, &expired);

   ecore_main_loop_begin();
   if (!expired) ecore_timer_del(timer);
   return !expired;
}

static pid_t
_child_new(void)
{
   pid_t pid = fork();

   ck_assert_int_ge(pid, 0);
   if (pid == 0)
     {
        for (;;) pause();
     }
   return pid;
}

static void
_child_del(pid_t pid)
{
   kill(pid, SIGKILL);
   waitpid(pid, NULL, 0);
}

// the cgroup of pid, from the "0::" line of cgroup v2, or NULL
static char *
_cgroup_get(pid_t pid)
{
   char path[64], line[4096];
   char *ret = NULL;
   FILE *f;

   snprintf(path, sizeof(path), "/proc/%i/cgroup", (int)pid);
   f = fopen(path, "r");
   if (!f) return NULL;
   while (fgets(line, sizeof(line), f))
     {
        if (strncmp(line, "0::", 3)) continue;
        line[strcspn(line, "\n")] = 0;
        ret = strdup(line + 3);
        break;
     }
   fclose(f);
   return ret;
}

static Eina_Bool
_user_manager_has(void)
{
   const char *dir = getenv("XDG_RUNTIME_DIR");
   char path[4096];
   struct stat st;

   if (dir) snprintf(path, sizeof(path), "%s/systemd/private", dir);
   if ((!dir) || (stat(path, &st) < 0))
     {
        fprintf(stderr, "SKIP: no systemd user manager to test against\n");
        return EINA_FALSE;
     }
   return EINA_TRUE;
}

static void
_unit_name_check(const char *unit)
{
   ck_assert_ptr_nonnull(unit);
   ck_assert_msg(!strncmp(unit, TEST_UNIT_PREFIX, strlen(TEST_UNIT_PREFIX)),
                 "unit %s is not named after the launcher and app", unit);
   ck_assert_msg(eina_str_has_suffix(unit, ".scope"), "unit %s is no scope", unit);
}

// the child is now in its scope, in slice
static void
_moved_check(pid_t pid, const char *slice, const char *unit)
{
   char *cg = _cgroup_get(pid);
   char want[4096];

   snprintf(want, sizeof(want), "/%s/%s", slice, unit);
   ck_assert_ptr_nonnull(cg);
   ck_assert_msg(eina_str_has_suffix(cg, want), "child in %s, not in %s", cg, want);
   free(cg);
}

EFL_START_TEST(ecore_test_app_scope_invalid)
{
   ck_assert_int_eq(ecore_init(), 1);
   ck_assert_ptr_null(ecore_app_scope_attach(0, NULL, TEST_APP_ID, NULL, _scope_cb, NULL));
   ck_assert_ptr_null(ecore_app_scope_attach(getpid(), NULL, NULL, NULL, _scope_cb, NULL));
   ck_assert_ptr_null(ecore_app_scope_attach(getpid(), NULL, TEST_APP_ID, NULL, NULL, NULL));
   ecore_shutdown();
}
EFL_END_TEST

EFL_START_TEST(ecore_test_app_scope_no_bus)
{
   Result res = { 0 };
   pid_t pid;

   _bus_address_set("unix:path=/nonexistent/bus");
   ck_assert_int_eq(ecore_init(), 1);
   pid = _child_new();
   ck_assert_ptr_nonnull(_attach(pid, NULL, &res));
   ck_assert_msg(_loop_run(5.0), "no callback without a bus");
   ck_assert_int_eq(res.calls, 1);
   ck_assert(!res.cb_in_attach);
   ck_assert_ptr_null(res.unit);
   _child_del(pid);
   ecore_shutdown();
   _bus_address_restore();
}
EFL_END_TEST

EFL_START_TEST(ecore_test_app_scope_live_moved)
{
   Result res = { 0 };
   pid_t pid;

   if (!_user_manager_has()) return;
   ck_assert_int_eq(ecore_init(), 1);
   pid = _child_new();
   ck_assert_ptr_nonnull(_attach(pid, NULL, &res));
   ck_assert_int_eq(res.calls, 0);
   ck_assert_msg(_loop_run(15.0), "no callback from the user manager");
   ck_assert_int_eq(res.calls, 1);
   ck_assert(!res.cb_in_attach);
   _unit_name_check(res.unit);
   _moved_check(pid, "app.slice", res.unit);
   free(res.unit);
   _child_del(pid);
   ecore_shutdown();
}
EFL_END_TEST

EFL_START_TEST(ecore_test_app_scope_live_slice)
{
   Result res = { 0 };
   pid_t pid;

   if (!_user_manager_has()) return;
   ck_assert_int_eq(ecore_init(), 1);
   pid = _child_new();
   ck_assert_ptr_nonnull(_attach(pid, "background.slice", &res));
   ck_assert_msg(_loop_run(15.0), "no callback from the user manager");
   _unit_name_check(res.unit);
   _moved_check(pid, "background.slice", res.unit);
   free(res.unit);
   _child_del(pid);
   ecore_shutdown();
}
EFL_END_TEST

// the user manager refuses: the child stays where it was
EFL_START_TEST(ecore_test_app_scope_live_refused)
{
   Result res = { 0 };
   char *before, *after;
   pid_t pid;

   if (!_user_manager_has()) return;
   ck_assert_int_eq(ecore_init(), 1);
   pid = _child_new();
   before = _cgroup_get(pid);
   ck_assert_ptr_nonnull(_attach(pid, "not-a-slice", &res));
   ck_assert_msg(_loop_run(15.0), "no callback from the user manager");
   ck_assert_int_eq(res.calls, 1);
   ck_assert_ptr_null(res.unit);
   after = _cgroup_get(pid);
   ck_assert_str_eq(before, after);
   free(before);
   free(after);
   _child_del(pid);
   ecore_shutdown();
}
EFL_END_TEST

EFL_START_TEST(ecore_test_app_scope_live_dead)
{
   Result res = { 0 };
   pid_t pid;

   if (!_user_manager_has()) return;
   ck_assert_int_eq(ecore_init(), 1);
   pid = _child_new();
   _child_del(pid);
   ck_assert_ptr_nonnull(_attach(pid, NULL, &res));
   ck_assert_msg(_loop_run(15.0), "no callback from the user manager");
   ck_assert_int_eq(res.calls, 1);
   ck_assert_ptr_null(res.unit);
   ecore_shutdown();
}
EFL_END_TEST

static void
_scope_cb_again(void *data, Ecore_App_Scope *scope EINA_UNUSED, const char *unit)
{
   Result *res = data;

   res->calls++;
   free(res->unit);
   res->unit = unit ? strdup(unit) : NULL;
   // from the callback of the last request, when the bus is about to close
   if (res->calls == 1)
     ck_assert_ptr_nonnull(ecore_app_scope_attach(res->again, TEST_LAUNCHER, TEST_APP_ID,
                                                  NULL, _scope_cb_again, res));
   else
     ecore_main_loop_quit();
}

// a request from the callback of another works
EFL_START_TEST(ecore_test_app_scope_live_again)
{
   Result res = { 0 };
   pid_t pid;

   if (!_user_manager_has()) return;
   ck_assert_int_eq(ecore_init(), 1);
   pid = _child_new();
   res.again = _child_new();
   ck_assert_ptr_nonnull(ecore_app_scope_attach(pid, TEST_LAUNCHER, TEST_APP_ID, NULL,
                                                _scope_cb_again, &res));
   ck_assert_msg(_loop_run(15.0), "no second callback from the user manager");
   ck_assert_int_eq(res.calls, 2);
   _unit_name_check(res.unit);
   _moved_check(res.again, "app.slice", res.unit);
   free(res.unit);
   _child_del(res.again);
   _child_del(pid);
   ecore_shutdown();
}
EFL_END_TEST

EFL_START_TEST(ecore_test_app_scope_live_cancel)
{
   Result res = { 0 };
   Ecore_App_Scope *scope;
   pid_t pid;

   if (!_user_manager_has()) return;
   ck_assert_int_eq(ecore_init(), 1);
   pid = _child_new();
   scope = _attach(pid, NULL, &res);
   ck_assert_ptr_nonnull(scope);
   ecore_app_scope_cancel(scope);
   _loop_run(2.0);
   ck_assert_int_eq(res.calls, 0);
   _child_del(pid);
   ecore_shutdown();
}
EFL_END_TEST

// shutting down with a request pending neither calls nor crashes
EFL_START_TEST(ecore_test_app_scope_live_shutdown)
{
   Result res = { 0 };
   pid_t pid;

   if (!_user_manager_has()) return;
   ck_assert_int_eq(ecore_init(), 1);
   pid = _child_new();
   ck_assert_ptr_nonnull(_attach(pid, NULL, &res));
   ecore_shutdown();
   ck_assert_int_eq(res.calls, 0);
   _child_del(pid);
}
EFL_END_TEST

/* The fake user manager, on a bus of its own. */
typedef enum
{
   FAKE_DONE,       // the job of the scope ends "done"
   FAKE_FAILED,     // it ends "failed"
   FAKE_OTHER_FIRST, // another job ends first, then this one "done"
   FAKE_SILENT      // no reply, no job
} Fake_Mode;

typedef struct
{
   Eldbus_Connection *conn;
   Eldbus_Service_Interface *iface;
   char *unit;
   char *slice;
   char *mode;
   pid_t daemon;
   unsigned int pid;
   unsigned int pids;
   Fake_Mode fake_mode;
} Fake;

static Fake fake;

enum
{
   FAKE_SIGNAL_JOB_REMOVED
};

static const Eldbus_Signal _fake_signals[] = {
   [FAKE_SIGNAL_JOB_REMOVED] = { "JobRemoved", ELDBUS_ARGS({ "u", "id" }, { "o", "job" },
                                                           { "s", "unit" },
                                                           { "s", "result" }), 0 },
   { NULL, NULL, 0 }
};

static void
_fake_props_read(Eldbus_Message_Iter *props)
{
   Eldbus_Message_Iter *entry, *var, *pids;
   const char *name, *s;
   unsigned int pid;

   while (eldbus_message_iter_get_and_next(props, 'r', &entry))
     {
        ck_assert(eldbus_message_iter_arguments_get(entry, "sv", &name, &var));
        if (!strcmp(name, "Slice"))
          {
             ck_assert(eldbus_message_iter_arguments_get(var, "s", &s));
             fake.slice = strdup(s);
          }
        else if (!strcmp(name, "PIDs"))
          {
             ck_assert(eldbus_message_iter_arguments_get(var, "au", &pids));
             while (eldbus_message_iter_get_and_next(pids, 'u', &pid))
               {
                  fake.pid = pid;
                  fake.pids++;
               }
          }
     }
}

static void
_fake_job_removed(unsigned int id, const char *unit, const char *result)
{
   char job[64];

   snprintf(job, sizeof(job), "/org/freedesktop/systemd1/job/%u", id);
   eldbus_service_signal_emit(fake.iface, FAKE_SIGNAL_JOB_REMOVED, id, job, unit, result);
}

static Eldbus_Message *
_fake_start_transient_unit(const Eldbus_Service_Interface *iface EINA_UNUSED,
                           const Eldbus_Message *msg)
{
   Eldbus_Message_Iter *it, *props;
   Eldbus_Message *reply;
   const char *unit, *mode;

   it = eldbus_message_iter_get(msg);
   ck_assert(eldbus_message_iter_get_and_next(it, 's', &unit));
   ck_assert(eldbus_message_iter_get_and_next(it, 's', &mode));
   ck_assert(eldbus_message_iter_get_and_next(it, 'a', &props));
   fake.unit = strdup(unit);
   fake.mode = strdup(mode);
   _fake_props_read(props);
   if (fake.fake_mode == FAKE_SILENT) return NULL;
   reply = eldbus_message_method_return_new(msg);
   eldbus_message_arguments_append(reply, "o", "/org/freedesktop/systemd1/job/42");
   eldbus_connection_send(fake.conn, reply, NULL, NULL, -1);
   if (fake.fake_mode == FAKE_OTHER_FIRST)
     _fake_job_removed(41, "app-other-1234.scope", "failed");
   _fake_job_removed(42, unit, (fake.fake_mode == FAKE_FAILED) ? "failed" : "done");
   return NULL;
}

static const Eldbus_Method _fake_methods[] = {
   { "StartTransientUnit",
     ELDBUS_ARGS({ "s", "name" }, { "s", "mode" }, { "a(sv)", "properties" },
                 { "a(sa(sv))", "aux" }),
     ELDBUS_ARGS({ "o", "job" }), _fake_start_transient_unit, 0 },
   { NULL, NULL, NULL, NULL, 0 }
};

static const Eldbus_Service_Interface_Desc _fake_desc = {
   "org.freedesktop.systemd1.Manager", _fake_methods, _fake_signals, NULL, NULL, NULL
};

static void
_fake_cb_name(void *data EINA_UNUSED, const Eldbus_Message *msg,
              Eldbus_Pending *pending EINA_UNUSED)
{
   unsigned int reply;

   ck_assert(!eldbus_message_error_get(msg, NULL, NULL));
   ck_assert(eldbus_message_arguments_get(msg, "u", &reply));
   ck_assert_int_eq(reply, ELDBUS_NAME_REQUEST_REPLY_PRIMARY_OWNER);
   ecore_main_loop_quit();
}

// a dbus-daemon of its own, owning org.freedesktop.systemd1 there
static void
_fake_start(Fake_Mode mode)
{
   char line[4096];
   FILE *f;
   int pid;

   memset(&fake, 0, sizeof(fake));
   fake.fake_mode = mode;
   f = popen("dbus-daemon --session --fork --print-address=1 --print-pid=1", "r");
   ck_assert_ptr_nonnull(f);
   ck_assert_ptr_nonnull(fgets(line, sizeof(line), f));
   line[strcspn(line, "\n")] = 0;
   _bus_address_set(line);
   ck_assert_ptr_nonnull(fgets(line, sizeof(line), f));
   pid = atoi(line);
   pclose(f);
   ck_assert_int_gt(pid, 0);
   fake.daemon = pid;

   ck_assert_int_eq(ecore_init(), 1);
   ck_assert_int_eq(eldbus_init(), 1);
   fake.conn = eldbus_address_connection_get(getenv("DBUS_SESSION_BUS_ADDRESS"));
   ck_assert_ptr_nonnull(fake.conn);
   fake.iface = eldbus_service_interface_register(fake.conn, "/org/freedesktop/systemd1",
                                                  &_fake_desc);
   ck_assert_ptr_nonnull(fake.iface);
   eldbus_name_request(fake.conn, "org.freedesktop.systemd1",
                       ELDBUS_NAME_REQUEST_FLAG_DO_NOT_QUEUE, _fake_cb_name, NULL);
   ck_assert_msg(_loop_run(5.0), "the fake bus did not answer");
}

static void
_fake_stop(void)
{
   eldbus_service_interface_unregister(fake.iface);
   eldbus_connection_unref(fake.conn);
   eldbus_shutdown();
   ecore_shutdown();
   kill(fake.daemon, SIGTERM);
   _bus_address_restore();
   free(fake.unit);
   free(fake.slice);
   free(fake.mode);
}

static void
_fake_run(Fake_Mode mode, const char *slice, Result *res, double seconds)
{
   _fake_start(mode);
   ck_assert_ptr_nonnull(_attach(getpid(), slice, res));
   ck_assert_msg(_loop_run(seconds), "no callback from the fake user manager");
   ck_assert_int_eq(res->calls, 1);
   ck_assert(!res->cb_in_attach);
}

EFL_START_TEST(ecore_test_app_scope_fake_request)
{
   Result res = { 0 };

   _fake_run(FAKE_DONE, NULL, &res, 5.0);
   _unit_name_check(fake.unit);
   ck_assert_str_eq(res.unit, fake.unit);
   ck_assert_str_eq(fake.mode, "fail");
   ck_assert_str_eq(fake.slice, "app.slice");
   ck_assert_int_eq(fake.pids, 1);
   ck_assert_int_eq(fake.pid, (unsigned int)getpid());
   free(res.unit);
   _fake_stop();
}
EFL_END_TEST

EFL_START_TEST(ecore_test_app_scope_fake_failed)
{
   Result res = { 0 };

   _fake_run(FAKE_FAILED, "background.slice", &res, 5.0);
   ck_assert_str_eq(fake.slice, "background.slice");
   ck_assert_ptr_null(res.unit);
   _fake_stop();
}
EFL_END_TEST

// the end of another job is not that of the scope
EFL_START_TEST(ecore_test_app_scope_fake_other_job)
{
   Result res = { 0 };

   _fake_run(FAKE_OTHER_FIRST, NULL, &res, 5.0);
   ck_assert_ptr_nonnull(res.unit);
   ck_assert_str_eq(res.unit, fake.unit);
   free(res.unit);
   _fake_stop();
}
EFL_END_TEST

// a user manager that does not answer does not hold the caller for ever
EFL_START_TEST(ecore_test_app_scope_fake_silent)
{
   Result res = { 0 };

   _fake_run(FAKE_SILENT, NULL, &res, 15.0);
   ck_assert_ptr_nonnull(fake.unit);
   ck_assert_ptr_null(res.unit);
   _fake_stop();
}
EFL_END_TEST

static void
ecore_test_app_scope(TCase *tc)
{
   tcase_add_test(tc, ecore_test_app_scope_invalid);
   tcase_add_test(tc, ecore_test_app_scope_no_bus);
   tcase_add_test(tc, ecore_test_app_scope_live_moved);
   tcase_add_test(tc, ecore_test_app_scope_live_slice);
   tcase_add_test(tc, ecore_test_app_scope_live_refused);
   tcase_add_test(tc, ecore_test_app_scope_live_dead);
   tcase_add_test(tc, ecore_test_app_scope_live_again);
   tcase_add_test(tc, ecore_test_app_scope_live_cancel);
   tcase_add_test(tc, ecore_test_app_scope_live_shutdown);
   tcase_add_test(tc, ecore_test_app_scope_fake_request);
   tcase_add_test(tc, ecore_test_app_scope_fake_failed);
   tcase_add_test(tc, ecore_test_app_scope_fake_other_job);
   tcase_add_test(tc, ecore_test_app_scope_fake_silent);
}

static const Efl_Test_Case etc[] = {
  { "Ecore_App_Scope", ecore_test_app_scope },
  { NULL, NULL }
};

SUITE_INIT(ecore_app_scope)
{
}

SUITE_SHUTDOWN(ecore_app_scope)
{
}

int
main(int argc, char **argv)
{
   int failed_count;

   if (!_efl_test_option_disp(argc, argv, etc))
     return 0;

#ifdef NEED_RUN_IN_TREE
   putenv("EFL_RUN_IN_TREE=1");
#endif

   failed_count = _efl_suite_build_and_run(argc - 1, (const char **)argv + 1,
                                           "Ecore_App_Scope", etc,
                                           SUITE_INIT_FN(ecore_app_scope),
                                           SUITE_SHUTDOWN_FN(ecore_app_scope));

   return (failed_count == 0) ? 0 : 255;
}
