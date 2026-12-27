#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#ifdef HAVE_FORK
# include <pthread.h>
# include <errno.h>
# include <fcntl.h>
# include <signal.h>
# include <sys/types.h>
# include <sys/wait.h>
# include <time.h>
# include <unistd.h>
#endif

#include <Eina.h>

#include "eina_suite.h"
#include "../../lib/eina/eina_internal.h"

#define FORK_MAX_CALLS 8

enum
{
   LOG_PREPARE,
   LOG_PARENT,
   LOG_CHILD,
   LOG_PHASES
};

typedef struct
{
   const char *names[LOG_PHASES][FORK_MAX_CALLS];
   unsigned int count[LOG_PHASES];
} Fork_Log;

typedef struct
{
   Fork_Log *log;
   const char *name;
} Fork_Probe;

typedef struct
{
   int prepare;
   int parent;
   int child;
} Fork_Counter;

static void
_log_push(void *data, unsigned int phase)
{
   Fork_Probe *probe = data;
   Fork_Log *log = probe->log;

   log->names[phase][log->count[phase]++] = probe->name;
}

static void _probe_prepare(void *data) { _log_push(data, LOG_PREPARE); }
static void _probe_parent(void *data) { _log_push(data, LOG_PARENT); }
static void _probe_child(void *data) { _log_push(data, LOG_CHILD); }

static void
_counter_prepare(void *data)
{
   ((Fork_Counter *)data)->prepare++;
}

static void
_counter_parent(void *data)
{
   ((Fork_Counter *)data)->parent++;
}

static void
_counter_child(void *data)
{
   ((Fork_Counter *)data)->child++;
}

static Eina_Fork_Participant *
_probe_add(Eina_Fork_Group *group, Fork_Probe *probe)
{
   return eina_fork_participant_add(group, _probe_prepare, _probe_parent,
                                    _probe_child, probe);
}

static void
_cycle_parent(void)
{
   eina_fork_prepare();
   eina_fork_parent();
}

static void
_cycle_child(void)
{
   eina_fork_prepare();
   eina_fork_child();
}

/* Two participants sharing a group run in any order between themselves. */
static Eina_Bool
_names_are_pair(const char *const *names, const char *a, const char *b)
{
   return (!strcmp(names[0], a) && !strcmp(names[1], b)) ||
          (!strcmp(names[0], b) && !strcmp(names[1], a));
}

EFL_START_TEST(eina_test_fork_order)
{
   Eina_Fork_Group *a, *b, *c;
   Eina_Fork_Participant *pa1, *pa2, *pb, *pc;
   Fork_Log log;
   Fork_Probe probe_a1 = { &log, "a1" }, probe_a2 = { &log, "a2" };
   Fork_Probe probe_b = { &log, "b" }, probe_c = { &log, "c" };

   memset(&log, 0, sizeof(log));
   a = eina_fork_group_add("test.a");
   b = eina_fork_group_add("test.b");
   c = eina_fork_group_add("test.c");
   ck_assert_ptr_nonnull(a);
   ck_assert_ptr_nonnull(b);
   ck_assert_ptr_nonnull(c);

   pa1 = _probe_add(a, &probe_a1);
   pb = _probe_add(b, &probe_b);
   pc = _probe_add(c, &probe_c);
   pa2 = _probe_add(a, &probe_a2);
   ck_assert_ptr_nonnull(pa1);
   ck_assert_ptr_nonnull(pa2);
   ck_assert_ptr_nonnull(pb);
   ck_assert_ptr_nonnull(pc);

   _cycle_parent();
   ck_assert_int_eq(log.count[LOG_PREPARE], 4);
   ck_assert_str_eq(log.names[LOG_PREPARE][0], "c");
   ck_assert_str_eq(log.names[LOG_PREPARE][1], "b");
   fail_unless(_names_are_pair(&log.names[LOG_PREPARE][2], "a1", "a2"));

   ck_assert_int_eq(log.count[LOG_PARENT], 4);
   fail_unless(_names_are_pair(&log.names[LOG_PARENT][0], "a1", "a2"));
   ck_assert_str_eq(log.names[LOG_PARENT][2], "b");
   ck_assert_str_eq(log.names[LOG_PARENT][3], "c");

   memset(&log, 0, sizeof(log));
   _cycle_child();
   ck_assert_int_eq(log.count[LOG_CHILD], 4);
   fail_unless(_names_are_pair(&log.names[LOG_CHILD][0], "a1", "a2"));
   ck_assert_str_eq(log.names[LOG_CHILD][2], "b");
   ck_assert_str_eq(log.names[LOG_CHILD][3], "c");

   eina_fork_group_del(a);
   eina_fork_group_del(b);
   eina_fork_group_del(c);
}
EFL_END_TEST

EFL_START_TEST(eina_test_fork_group_del)
{
   Eina_Fork_Group *a, *b, *d;
   Fork_Log log;
   Fork_Probe probe_a = { &log, "a" }, probe_b = { &log, "b" };
   Fork_Probe probe_d = { &log, "d" };

   memset(&log, 0, sizeof(log));
   a = eina_fork_group_add("test.a");
   b = eina_fork_group_add("test.b");
   ck_assert_ptr_nonnull(a);
   ck_assert_ptr_nonnull(b);
   ck_assert_ptr_nonnull(_probe_add(a, &probe_a));
   ck_assert_ptr_nonnull(_probe_add(b, &probe_b));

   eina_fork_group_del(b);

   _cycle_parent();
   ck_assert_int_eq(log.count[LOG_PREPARE], 1);
   ck_assert_str_eq(log.names[LOG_PREPARE][0], "a");
   ck_assert_int_eq(log.count[LOG_PARENT], 1);
   ck_assert_str_eq(log.names[LOG_PARENT][0], "a");

   d = eina_fork_group_add("test.d");
   ck_assert_ptr_nonnull(d);
   ck_assert_ptr_nonnull(_probe_add(d, &probe_d));

   memset(&log, 0, sizeof(log));
   _cycle_parent();
   ck_assert_int_eq(log.count[LOG_PREPARE], 2);
   ck_assert_str_eq(log.names[LOG_PREPARE][0], "d");
   ck_assert_str_eq(log.names[LOG_PREPARE][1], "a");
   ck_assert_int_eq(log.count[LOG_PARENT], 2);
   ck_assert_str_eq(log.names[LOG_PARENT][0], "a");
   ck_assert_str_eq(log.names[LOG_PARENT][1], "d");

   eina_fork_group_del(d);
   eina_fork_group_del(a);
}
EFL_END_TEST

EFL_START_TEST(eina_test_fork_del)
{
   Eina_Fork_Group *g;
   Eina_Fork_Participant *p1, *p2;
   Fork_Log log;
   Fork_Probe probe_1 = { &log, "p1" }, probe_2 = { &log, "p2" };

   memset(&log, 0, sizeof(log));
   g = eina_fork_group_add("test.g");
   ck_assert_ptr_nonnull(g);
   p1 = _probe_add(g, &probe_1);
   p2 = _probe_add(g, &probe_2);
   ck_assert_ptr_nonnull(p1);
   ck_assert_ptr_nonnull(p2);

   eina_fork_participant_del(p1);

   _cycle_parent();
   ck_assert_int_eq(log.count[LOG_PREPARE], 1);
   ck_assert_str_eq(log.names[LOG_PREPARE][0], "p2");
   ck_assert_int_eq(log.count[LOG_PARENT], 1);
   ck_assert_str_eq(log.names[LOG_PARENT][0], "p2");

   memset(&log, 0, sizeof(log));
   _cycle_child();
   ck_assert_int_eq(log.count[LOG_CHILD], 1);
   ck_assert_str_eq(log.names[LOG_CHILD][0], "p2");

   eina_fork_group_del(g);
}
EFL_END_TEST

EFL_START_TEST(eina_test_fork_data)
{
   Eina_Fork_Group *g;
   Fork_Counter first = { 0, 0, 0 }, second = { 0, 0, 0 };

   g = eina_fork_group_add("test.data");
   ck_assert_ptr_nonnull(g);
   ck_assert_ptr_nonnull(eina_fork_participant_add(g, _counter_prepare,
                                                   _counter_parent,
                                                   _counter_child, &first));
   ck_assert_ptr_nonnull(eina_fork_participant_add(g, _counter_prepare,
                                                   _counter_parent,
                                                   _counter_child, &second));

   _cycle_parent();
   _cycle_child();

   ck_assert_int_eq(first.prepare, 2);
   ck_assert_int_eq(first.parent, 1);
   ck_assert_int_eq(first.child, 1);
   ck_assert_int_eq(second.prepare, 2);
   ck_assert_int_eq(second.parent, 1);
   ck_assert_int_eq(second.child, 1);

   eina_fork_group_del(g);
}
EFL_END_TEST

static void
_add_group_from_callback(void *data)
{
   *(Eina_Fork_Group **)data = eina_fork_group_add("test.late");
}

EFL_START_TEST(eina_test_fork_in_callback)
{
   Eina_Fork_Group *g, *late = (Eina_Fork_Group *)1;

   g = eina_fork_group_add("test.callback");
   ck_assert_ptr_nonnull(g);
   ck_assert_ptr_nonnull(eina_fork_participant_add(g, _add_group_from_callback,
                                                   NULL, NULL, &late));

   EXPECT_ERROR_START;
   eina_fork_prepare();
   EXPECT_ERROR_END;
   eina_fork_parent();

   ck_assert_ptr_null(late);
   eina_fork_group_del(g);
}
EFL_END_TEST

EFL_START_TEST(eina_test_fork_null)
{
   Eina_Fork_Participant *p;

   EXPECT_ERROR_START;
   ck_assert_ptr_null(eina_fork_group_add(NULL));
   p = eina_fork_participant_add(NULL, _probe_prepare, NULL, NULL, NULL);
   ck_assert_ptr_null(p);
   eina_fork_participant_del(NULL);
   eina_fork_group_del(NULL);
   EXPECT_ERROR_END;
}
EFL_END_TEST

#ifdef HAVE_FORK
#define FORK_THREAD_ROUNDS 50
#define FORK_CHILD_TIMEOUT_MS 5000

static int _worker_stop;

/* Keeps taking and releasing its own lock, so the global lock tracking is
 * busy at the moment of the fork. */
static void *
_worker_run(void *data)
{
   Eina_Lock *lock = data;

   while (!__atomic_load_n(&_worker_stop, __ATOMIC_RELAXED))
     {
        eina_lock_take(lock);
        eina_lock_release(lock);
     }
   return NULL;
}

/* Runs in the forked child: the child must be able to take and release a
 * lock after the registry has been handed over to it. */
static void
_fork_child_check(void)
{
   Eina_Lock fresh;
   Eina_Bool ok;

   eina_fork_child();
   ok = eina_lock_new(&fresh);
   if (ok)
     ok = (eina_lock_take(&fresh) == EINA_LOCK_SUCCEED) &&
          (eina_lock_release(&fresh) == EINA_LOCK_SUCCEED);
   if (ok) eina_lock_free(&fresh);
   _exit(ok ? 0 : 1);
}

/* Returns EINA_FALSE if the child did not exit with status 0 in time. The
 * child is killed then, so a hang does not outlive the test. */
static Eina_Bool
_fork_child_wait(pid_t pid)
{
   struct timespec pause = { 0, 10 * 1000 * 1000 };
   int status = 0;
   int i;

   for (i = 0; i < FORK_CHILD_TIMEOUT_MS / 10; i++)
     {
        if (waitpid(pid, &status, WNOHANG) == pid)
          return WIFEXITED(status) && (WEXITSTATUS(status) == 0);
        nanosleep(&pause, NULL);
     }
   kill(pid, SIGKILL);
   waitpid(pid, &status, 0);
   return EINA_FALSE;
}

typedef struct
{
   Eina_Lock lock;
   Eina_Condition cond;
   int holding;
   Eina_Bool wake;
} Fork_Waiter;

static void *
_waiter_run(void *data)
{
   Fork_Waiter *waiter = data;

   eina_lock_take(&waiter->lock);
   __atomic_store_n(&waiter->holding, 1, __ATOMIC_RELEASE);
   while (!waiter->wake)
     {
        eina_condition_wait(&waiter->cond);
     }
   eina_lock_release(&waiter->lock);
   return NULL;
}

static unsigned int _reinit_errors;

static void
_log_print_cb_errors(EINA_UNUSED const Eina_Log_Domain *d,
                     Eina_Log_Level level,
                     EINA_UNUSED const char *file,
                     EINA_UNUSED const char *fnc,
                     EINA_UNUSED int line,
                     EINA_UNUSED const char *fmt,
                     EINA_UNUSED void *data,
                     EINA_UNUSED va_list args)
{
   if (level <= EINA_LOG_LEVEL_ERR) _reinit_errors++;
}

/* The owner of a lock waits on a condition at the fork: it does not hold the
 * mutex then, and with debug threads the lock is out of the tracking list
 * while still marked as taken. The child re-creates the lock without an
 * error. */
EFL_START_TEST(eina_test_fork_lock_reinit_owner_in_condition_wait)
{
   struct timespec pause = { 0, 1000 * 1000 };
   Fork_Waiter waiter = { .holding = 0, .wake = EINA_FALSE };
   pthread_t thread;
   pid_t pid;
   Eina_Bool ok;

   eina_threads_init();
   fail_unless(eina_lock_new(&waiter.lock));
   fail_unless(eina_condition_new(&waiter.cond, &waiter.lock));
   ck_assert_int_eq(pthread_create(&thread, NULL, _waiter_run, &waiter), 0);
   while (!__atomic_load_n(&waiter.holding, __ATOMIC_ACQUIRE))
     {
        nanosleep(&pause, NULL);
     }
   /* The mutex is free once the owner waits. It is taken without Eina, which
    * would mark the lock as the main thread's. */
   while (pthread_mutex_trylock(&waiter.lock.mutex))
     {
        nanosleep(&pause, NULL);
     }
   pthread_mutex_unlock(&waiter.lock.mutex);

   pid = efl_test_fork_eina();
   ck_assert_int_ne(pid, -1);
   if (pid == 0)
     {
        eina_log_print_cb_set(_log_print_cb_errors, NULL);
        eina_lock_fork_reinit(&waiter.lock, EINA_FALSE);
        _exit(_reinit_errors ? 1 : 0);
     }
   ok = _fork_child_wait(pid);

   eina_lock_take(&waiter.lock);
   waiter.wake = EINA_TRUE;
   eina_condition_broadcast(&waiter.cond);
   eina_lock_release(&waiter.lock);
   pthread_join(thread, NULL);
   eina_condition_free(&waiter.cond);
   eina_lock_free(&waiter.lock);
   eina_threads_shutdown();
   ck_assert_msg(ok, "the child logged an error re-creating the lock");
}
EFL_END_TEST

#ifdef EINA_HAVE_DEBUG_THREADS
#define TRACKING_WALK_MAX 4096

typedef struct
{
   Eina_Lock *lock;
   int step;
   Eina_Bool release;
} Fork_Tracking_Racer;

/* Takes the lock and, when asked to, releases it once the main thread holds
 * the lock of the tracking list: either call stops inside that list's
 * update, between the change of locked and the link of the lock. */
static void *
_tracking_racer_run(void *data)
{
   struct timespec pause = { 0, 1000 * 1000 };
   Fork_Tracking_Racer *racer = data;

   if (racer->release)
     {
        int idle = 0;

        eina_lock_take(racer->lock);
        /* Not over the 2 of a test that gave up. */
        __atomic_compare_exchange_n(&racer->step, &idle, 1, EINA_FALSE,
                                    __ATOMIC_RELEASE, __ATOMIC_RELAXED);
        while (__atomic_load_n(&racer->step, __ATOMIC_ACQUIRE) != 2)
          {
             nanosleep(&pause, NULL);
          }
        eina_lock_release(racer->lock);
     }
   else
     {
        eina_lock_take(racer->lock);
        eina_lock_release(racer->lock);
     }
   return NULL;
}

/* In the child: the lock is made anew without an error, and the tracking
 * list stays a list without it, after the lock was taken and released
 * twice. */
static void
_tracking_child_check(Eina_Lock *lock)
{
   Eina_Inlist *l;
   unsigned int i, n;

   pthread_mutex_unlock(&_eina_tracking_lock);
   eina_log_print_cb_set(_log_print_cb_errors, NULL);
   eina_lock_fork_reinit(lock, EINA_FALSE);
   if (_reinit_errors) _exit(4);
   for (i = 0; i < 2; i++)
     {
        if (eina_lock_take(lock) != EINA_LOCK_SUCCEED) _exit(1);
        if (eina_lock_release(lock) != EINA_LOCK_SUCCEED) _exit(1);
     }
   n = 0;
   for (l = _eina_tracking; l; l = l->next)
     {
        if (l == EINA_INLIST_GET(lock)) _exit(2);
        if (++n > TRACKING_WALK_MAX) _exit(3);
     }
   _exit(0);
}

/* Sleeps 1 ms for a wait of _tracking_race_fork(), and ends the test, with
 * the lock of the tracking list released and the racer let go, when the wait
 * has gone on for FORK_CHILD_TIMEOUT_MS ticks: @p what is what the
 * racer did not do. */
static void
_tracking_wait_tick(Fork_Tracking_Racer *racer, unsigned int *waited,
                    Eina_Bool holding, const char *what)
{
   struct timespec pause = { 0, 1000 * 1000 };

   if (++(*waited) <= FORK_CHILD_TIMEOUT_MS)
     {
        nanosleep(&pause, NULL);
        return;
     }
   if (holding) pthread_mutex_unlock(&_eina_tracking_lock);
   __atomic_store_n(&racer->step, 2, __ATOMIC_RELEASE);
   ck_abort_msg("the racer thread did not %s in %d ticks", what,
                FORK_CHILD_TIMEOUT_MS);
}

static Eina_Bool
_tracking_race_fork(Eina_Bool release)
{
   /* On the heap: a test that gives up leaves the racer, which may still run, with it. */
   Fork_Tracking_Racer *racer = calloc(1, sizeof(*racer));
   unsigned int waited = 0;
   pthread_t thread;
   Eina_Bool ok;
   pid_t pid;

   ck_assert_ptr_nonnull(racer);
   racer->release = release;
   /* Garbage in the links of a lock never linked, as malloc() may give. */
   racer->lock = malloc(sizeof(Eina_Lock));
   memset(racer->lock, 0x5a, sizeof(Eina_Lock));
   ck_assert(eina_lock_new(racer->lock));
   ck_assert_int_eq(pthread_create(&thread, NULL, _tracking_racer_run, racer), 0);
   if (release)
     {
        while (__atomic_load_n(&racer->step, __ATOMIC_ACQUIRE) != 1)
          {
             _tracking_wait_tick(racer, &waited, EINA_FALSE, "take the lock");
          }
        pthread_mutex_lock(&_eina_tracking_lock);
        __atomic_store_n(&racer->step, 2, __ATOMIC_RELEASE);
        waited = 0;
        while (((volatile Eina_Lock *)racer->lock)->locked)
          {
             _tracking_wait_tick(racer, &waited, EINA_TRUE, "release the lock");
          }
     }
   else
     {
        pthread_mutex_lock(&_eina_tracking_lock);
        while (!((volatile Eina_Lock *)racer->lock)->locked)
          {
             _tracking_wait_tick(racer, &waited, EINA_TRUE, "take the lock");
          }
     }
   /* The racer now waits for the tracking lock, with locked already set
    * and the list not updated yet. */
   pid = fork();
   if (pid == 0) _tracking_child_check(racer->lock);
   pthread_mutex_unlock(&_eina_tracking_lock);
   ck_assert_int_ne(pid, -1);
   ok = _fork_child_wait(pid);
   pthread_join(thread, NULL);
   eina_lock_free(racer->lock);
   free(racer->lock);
   free(racer);
   return ok;
}

/* A thread is inside the update of the tracking list at fork time. The child
 * finds the lock in the list only when it really is there. */
EFL_START_TEST(eina_test_fork_lock_reinit_tracking_race)
{
   eina_threads_init();
   ck_assert_msg(_tracking_race_fork(EINA_TRUE),
                 "the child broke the tracking list, lock in release");
   ck_assert_msg(_tracking_race_fork(EINA_FALSE),
                 "the child broke the tracking list, lock in take");
   eina_threads_shutdown();
}
EFL_END_TEST
#endif

EFL_START_TEST(eina_test_fork_child_with_busy_lock_tracking)
{
   Eina_Lock worker_lock;
   pthread_t worker;
   int round;

   fail_unless(eina_lock_new(&worker_lock));
   for (round = 0; round < FORK_THREAD_ROUNDS; round++)
     {
        Eina_Bool child_ok;
        pid_t pid;

        __atomic_store_n(&_worker_stop, 0, __ATOMIC_RELAXED);
        ck_assert_int_eq(pthread_create(&worker, NULL, _worker_run, &worker_lock), 0);

        eina_fork_prepare();
        pid = fork();
        if (pid == 0) _fork_child_check();
        eina_fork_parent();
        ck_assert_int_ne(pid, -1);

        child_ok = _fork_child_wait(pid);
        __atomic_store_n(&_worker_stop, 1, __ATOMIC_RELAXED);
        pthread_join(worker, NULL);
        ck_assert_msg(child_ok, "child hung or failed in round %d", round);
     }
   eina_lock_free(&worker_lock);
}
EFL_END_TEST

/* A child forks again, as the process that forked it did: the lock of the
 * registry its first prepare took belongs, with debug threads, to the thread
 * id the forking thread had in the parent, and the second prepare must not
 * wait for it. */
EFL_START_TEST(eina_test_fork_nested)
{
   pid_t pid;

   pid = efl_test_fork_eina();
   ck_assert_int_ne(pid, -1);
   if (pid == 0)
     {
        pid_t grand;

        grand = efl_test_fork_eina();
        if (grand == 0) _exit(0);
        if (grand < 0) _exit(1);
        _exit(_fork_child_wait(grand) ? 0 : 1);
     }
   ck_assert_msg(_fork_child_wait(pid), "the child could not fork again");
}
EFL_END_TEST

#define FORK_BUSY_THREADS 4
#define FORK_BUSY_FORKS 200
#define FORK_BUSY_CHILD_OPS 1000

typedef struct
{
   void (*op)(void *data, unsigned int i);
   void *data;
   int stop;
} Fork_Busy;

static void *
_busy_run(void *data)
{
   Fork_Busy *busy = data;
   unsigned int i = 0;

   while (!__atomic_load_n(&busy->stop, __ATOMIC_RELAXED))
     {
        busy->op(busy->data, i++);
     }
   return NULL;
}

/* Reads the one byte verdict of a child, giving it FORK_CHILD_TIMEOUT_MS. */
static Eina_Bool
_busy_verdict_read(int fd)
{
   struct timespec pause = { 0, 1000 * 1000 };
   char verdict = 0;
   int i;

   for (i = 0; i < FORK_CHILD_TIMEOUT_MS; i++)
     {
        ssize_t n = read(fd, &verdict, 1);

        if (n == 1) return verdict == 'K';
        if ((n == 0) || ((n < 0) && (errno != EAGAIN))) return EINA_FALSE;
        nanosleep(&pause, NULL);
     }
   return EINA_FALSE;
}

/* Threads run @p op nonstop while the main thread forks. Every child runs
 * @p op itself and reports 'K' through a pipe. Returns how many children
 * reported. */
static unsigned int
_busy_fork_run(void (*op)(void *data, unsigned int i), void *data)
{
   Fork_Busy busy = { op, data, 0 };
   pthread_t threads[FORK_BUSY_THREADS];
   unsigned int good = 0;
   int i;

   for (i = 0; i < FORK_BUSY_THREADS; i++)
     ck_assert_int_eq(pthread_create(&threads[i], NULL, _busy_run, &busy), 0);

   for (i = 0; i < FORK_BUSY_FORKS; i++)
     {
        int fds[2];
        pid_t pid;

        ck_assert_int_eq(pipe(fds), 0);
        fcntl(fds[0], F_SETFL, O_NONBLOCK);
        pid = efl_test_fork_eina();
        if (pid == 0)
          {
             unsigned int j;

             close(fds[0]);
             for (j = 0; j < FORK_BUSY_CHILD_OPS; j++)
               op(data, j);
             if (write(fds[1], "K", 1) != 1) _exit(1);
             _exit(0);
          }
        ck_assert_int_ne(pid, -1);
        close(fds[1]);
        if (_busy_verdict_read(fds[0])) good++;
        else kill(pid, SIGKILL);
        close(fds[0]);
        waitpid(pid, NULL, 0);
     }

   __atomic_store_n(&busy.stop, 1, __ATOMIC_RELAXED);
   for (i = 0; i < FORK_BUSY_THREADS; i++)
     pthread_join(threads[i], NULL);
   return good;
}

static void
_stringshare_op(EINA_UNUSED void *data, unsigned int i)
{
   char buf[16];
   Eina_Stringshare *a, *b;

   /* Lengths 1 to 8 reach the single, small and big paths. */
   snprintf(buf, sizeof(buf), "%08x", i);
   buf[1 + (i % 8)] = '\0';
   a = eina_stringshare_add(buf);
   b = eina_stringshare_add(buf);
   eina_stringshare_del(a);
   eina_stringshare_del(b);
}

EFL_START_TEST(eina_test_fork_stringshare_busy)
{
   ck_assert_uint_eq(_busy_fork_run(_stringshare_op, NULL), FORK_BUSY_FORKS);
}
EFL_END_TEST

static void
_log_print_cb_none(EINA_UNUSED const Eina_Log_Domain *d,
                   EINA_UNUSED Eina_Log_Level level,
                   EINA_UNUSED const char *file,
                   EINA_UNUSED const char *fnc,
                   EINA_UNUSED int line,
                   EINA_UNUSED const char *fmt,
                   EINA_UNUSED void *data,
                   EINA_UNUSED va_list args)
{
}

static void
_log_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   EINA_LOG_ERR("fork test message");
}

EFL_START_TEST(eina_test_fork_log_busy)
{
   unsigned int good;

   eina_log_threads_enable();
   eina_log_print_cb_set(_log_print_cb_none, NULL);
   good = _busy_fork_run(_log_op, NULL);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_uint_eq(good, FORK_BUSY_FORKS);
}
EFL_END_TEST

static unsigned int _print_cb_count;

static void
_log_print_cb_count(EINA_UNUSED const Eina_Log_Domain *d,
                    EINA_UNUSED Eina_Log_Level level,
                    EINA_UNUSED const char *file,
                    EINA_UNUSED const char *fnc,
                    EINA_UNUSED int line,
                    EINA_UNUSED const char *fmt,
                    EINA_UNUSED void *data,
                    EINA_UNUSED va_list args)
{
   __atomic_add_fetch(&_print_cb_count, 1, __ATOMIC_RELAXED);
}

/* A print callback installed by the application keeps being called in the
 * child, and the log lock it runs under is usable there. */
EFL_START_TEST(eina_test_fork_log_print_cb)
{
   int fds[2];
   pid_t pid;
   Eina_Bool ok;

   eina_log_threads_enable();
   eina_log_print_cb_set(_log_print_cb_count, NULL);
   ck_assert_int_eq(pipe(fds), 0);
   fcntl(fds[0], F_SETFL, O_NONBLOCK);

   pid = efl_test_fork_eina();
   if (pid == 0)
     {
        unsigned int i;

        close(fds[0]);
        _print_cb_count = 0;
        for (i = 0; i < 100; i++)
          {
             EINA_LOG_ERR("fork test message");
          }
        if (write(fds[1], (_print_cb_count == 100) ? "K" : "N", 1) != 1)
          _exit(1);
        _exit(0);
     }
   ck_assert_int_ne(pid, -1);
   close(fds[1]);
   ok = _busy_verdict_read(fds[0]);
   if (!ok) kill(pid, SIGKILL);
   close(fds[0]);
   waitpid(pid, NULL, 0);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   fail_unless(ok);
}
EFL_END_TEST

static void
_mempool_op(void *data, unsigned int i)
{
   Eina_Mempool *mp = data;
   void *items[4];
   unsigned int j;

   for (j = 0; j < 4; j++)
     {
        items[j] = eina_mempool_malloc(mp, 32);
     }
   for (j = 0; j < 4; j++)
     {
        eina_mempool_free(mp, items[(j + i) % 4]);
     }
}

static void
_mempool_busy_run(const char *backend)
{
   Eina_Mempool *mp;

   mp = eina_mempool_add(backend, "fork_test", NULL, 32, 64);
   ck_assert_ptr_nonnull(mp);
   ck_assert_uint_eq(_busy_fork_run(_mempool_op, mp), FORK_BUSY_FORKS);
   eina_mempool_del(mp);
}

EFL_START_TEST(eina_test_fork_mempool_busy)
{
   _mempool_busy_run("chained_mempool");
}
EFL_END_TEST

EFL_START_TEST(eina_test_fork_one_big_mempool_busy)
{
   _mempool_busy_run("one_big");
}
EFL_END_TEST
#endif

void
eina_test_fork(TCase *tc)
{
   tcase_add_test(tc, eina_test_fork_order);
   tcase_add_test(tc, eina_test_fork_group_del);
   tcase_add_test(tc, eina_test_fork_del);
   tcase_add_test(tc, eina_test_fork_data);
   tcase_add_test(tc, eina_test_fork_in_callback);
   tcase_add_test(tc, eina_test_fork_null);
#ifdef HAVE_FORK
   tcase_add_test(tc, eina_test_fork_lock_reinit_owner_in_condition_wait);
# ifdef EINA_HAVE_DEBUG_THREADS
   tcase_add_test(tc, eina_test_fork_lock_reinit_tracking_race);
# endif
   tcase_add_test(tc, eina_test_fork_child_with_busy_lock_tracking);
   tcase_add_test(tc, eina_test_fork_nested);
   tcase_add_test(tc, eina_test_fork_stringshare_busy);
   tcase_add_test(tc, eina_test_fork_log_busy);
   tcase_add_test(tc, eina_test_fork_log_print_cb);
   tcase_add_test(tc, eina_test_fork_mempool_busy);
   tcase_add_test(tc, eina_test_fork_one_big_mempool_busy);
#endif
}
