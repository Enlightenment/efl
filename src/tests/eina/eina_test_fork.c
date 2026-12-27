#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <string.h>
#ifdef HAVE_FORK
# include <pthread.h>
# include <errno.h>
# include <fcntl.h>
# ifdef HAVE_MALLOPT
#  include <malloc.h>
# endif
# include <signal.h>
# include <sys/socket.h>
# include <sys/stat.h>
# include <sys/un.h>
# include <sys/types.h>
# include <sys/wait.h>
# include <time.h>
# include <unistd.h>
#endif

#include <Eina.h>

#include "eina_suite.h"
#include "../../lib/eina/eina_internal.h"
#include "../../lib/eina/eina_debug_private.h"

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
/* The slower tests fork less, and their children do less: every child of a
 * busy run waits for the others to be scheduled, and the suite is killed
 * after 180 s. */
#define FORK_BRIEF_FORKS 50
#define FORK_BRIEF_CHILD_OPS 250
/* More threads than cores: one of them is often preempted inside a short
 * critical section, which a fork then catches. Twice the cores is enough for
 * that, and keeps the cost of a child, which waits to be scheduled among
 * them, bounded when other runs share the machine. */
#define FORK_BUSY_MANY_THREADS 64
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
_busy_fork_run_shaped(void (*op)(void *data, unsigned int i), void *data,
                      unsigned int thread_count, unsigned int fork_count,
                      unsigned int child_ops)
{
   Fork_Busy busy = { op, data, 0 };
   pthread_t threads[FORK_BUSY_MANY_THREADS];
   unsigned int good = 0;
   int i;

   for (i = 0; i < (int)thread_count; i++)
     {
        ck_assert_int_eq(pthread_create(&threads[i], NULL, _busy_run, &busy), 0);
     }

   for (i = 0; i < (int)fork_count; i++)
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
             for (j = 0; j < child_ops; j++)
               {
                  op(data, j);
               }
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
   for (i = 0; i < (int)thread_count; i++)
     {
        pthread_join(threads[i], NULL);
     }
   return good;
}

static unsigned int
_busy_fork_run(void (*op)(void *data, unsigned int i), void *data)
{
   return _busy_fork_run_shaped(op, data, FORK_BUSY_THREADS, FORK_BUSY_FORKS,
                                FORK_BUSY_CHILD_OPS);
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

static void
_small_locks_cancel_cb(EINA_UNUSED void *data, EINA_UNUSED const Eina_Promise *p)
{
}

static Eina_Future_Scheduler _small_locks_scheduler;

static Eina_Future_Schedule_Entry _small_locks_entry =
{
   &_small_locks_scheduler
};

static Eina_Future_Schedule_Entry *
_small_locks_schedule(EINA_UNUSED Eina_Future_Scheduler *scheduler,
                      EINA_UNUSED Eina_Future_Scheduler_Cb cb,
                      EINA_UNUSED Eina_Future *future,
                      EINA_UNUSED Eina_Value value)
{
   return &_small_locks_entry;
}

static void
_small_locks_recall(EINA_UNUSED Eina_Future_Schedule_Entry *entry)
{
}

static Eina_Future_Scheduler _small_locks_scheduler =
{
   _small_locks_schedule,
   _small_locks_recall
};

static Eina_Rbtree _small_locks_node;
static Eina_Rbtree *_small_locks_root;

static Eina_Rbtree_Direction
_small_locks_rbtree_cmp(EINA_UNUSED const Eina_Rbtree *left,
                        EINA_UNUSED const Eina_Rbtree *right,
                        EINA_UNUSED void *data)
{
   return EINA_RBTREE_LEFT;
}

#define SMALL_LOCKS_REPEAT 4

static void
_error_op(EINA_UNUSED void *data, unsigned int i)
{
   unsigned int j;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        (void)eina_error_msg_get(1 + ((i + j) % 30));
     }
}

static void
_tmpstr_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   unsigned int j;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        eina_tmpstr_del(eina_tmpstr_add("fork test"));
     }
}

static void
_rectangle_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   unsigned int j;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        eina_rectangle_free(eina_rectangle_new(0, 0, 1, 1));
     }
}

static void
_safepointer_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   unsigned int j;
   int dummy;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        eina_safepointer_unregister(eina_safepointer_register(&dummy));
     }
}

static void
_module_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   unsigned int j;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        eina_array_free(eina_module_builtin_list_get(NULL, "fork_test"));
     }
}

static void
_rbtree_op(void *data, EINA_UNUSED unsigned int i)
{
   unsigned int j;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        eina_iterator_free(eina_rbtree_iterator_prefix(data));
     }
}

static void
_evlog_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   unsigned int j;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        eina_evlog("fork_test", NULL, 0.0, NULL);
     }
}

static void
_promise_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   unsigned int j;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        Eina_Promise *promise = eina_promise_new(&_small_locks_scheduler,
                                                 _small_locks_cancel_cb,
                                                 NULL);

        if (promise) eina_promise_resolve(promise, eina_value_int_init(1));
     }
}

static void
_freeq_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   unsigned int j;

   for (j = 0; j < SMALL_LOCKS_REPEAT; j++)
     {
        eina_freeq_ptr_add(eina_freeq_main_get(), malloc(16), NULL, 16);
     }
}

typedef struct
{
   const char *name;
   void (*op)(void *data, unsigned int i);
} Small_Lock;

/* One lock each, so that a thread is inside its critical section as often
 * as it can be: these locks are held for a few instructions. */
EFL_START_TEST(eina_test_fork_small_locks_busy)
{
   static const Small_Lock locks[] = {
      { "error", _error_op },
      { "tmpstr", _tmpstr_op },
      { "rectangle", _rectangle_op },
      { "safepointer", _safepointer_op },
      { "module", _module_op },
      { "rbtree", _rbtree_op },
      { "evlog", _evlog_op },
      { "promise", _promise_op },
      { "freeq", _freeq_op },
   };
   unsigned int i;

   _small_locks_root = eina_rbtree_inline_insert(NULL, &_small_locks_node,
                                                 _small_locks_rbtree_cmp,
                                                 NULL);
   eina_evlog_start();
   for (i = 0; i < EINA_C_ARRAY_LENGTH(locks); i++)
     {
        unsigned int good = _busy_fork_run_shaped(locks[i].op,
                                                  _small_locks_root,
                                                  FORK_BUSY_THREADS,
                                                  FORK_BRIEF_FORKS,
                                                  FORK_BRIEF_CHILD_OPS);

        ck_assert_msg(good == FORK_BRIEF_FORKS,
                      "%s: %u of %u children finished", locks[i].name, good,
                      FORK_BRIEF_FORKS);
     }
   eina_evlog_stop();
}
EFL_END_TEST

/* A lock that an application callback runs under cannot be taken before a
 * fork. A thread stays inside such a callback while the main thread forks,
 * and the child must find the lock usable. */
typedef struct
{
   void (*enter)(void);
   int ready[2];
   int release[2];
} Fork_Held;

static Fork_Held *_held_current;

static void
_held_block(void)
{
   char c = 'R';

   if (write(_held_current->ready[1], &c, 1) != 1) return;
   if (read(_held_current->release[0], &c, 1) != 1) return;
}

static void *
_held_run(EINA_UNUSED void *data)
{
   _held_current->enter();
   return NULL;
}

static Eina_Bool
_held_fork_run(void (*enter)(void), void (*child_op)(void))
{
   Fork_Held held = { enter, { -1, -1 }, { -1, -1 } };
   pthread_t thread;
   int fds[2];
   char c;
   pid_t pid;
   Eina_Bool ok;

   ck_assert_int_eq(pipe(held.ready), 0);
   ck_assert_int_eq(pipe(held.release), 0);
   _held_current = &held;
   ck_assert_int_eq(pthread_create(&thread, NULL, _held_run, NULL), 0);
   ck_assert_int_eq(read(held.ready[0], &c, 1), 1);

   ck_assert_int_eq(pipe(fds), 0);
   fcntl(fds[0], F_SETFL, O_NONBLOCK);
   pid = efl_test_fork_eina();
   if (pid == 0)
     {
        close(fds[0]);
        child_op();
        if (write(fds[1], "K", 1) != 1) _exit(1);
        _exit(0);
     }
   ck_assert_int_ne(pid, -1);
   close(fds[1]);
   ok = _busy_verdict_read(fds[0]);
   if (!ok) kill(pid, SIGKILL);
   close(fds[0]);
   waitpid(pid, NULL, 0);

   /* One byte per blocked callback, and there are never more than 8. */
   ck_assert_int_eq(write(held.release[1], "GGGGGGGG", 8), 8);
   pthread_join(thread, NULL);
   close(held.ready[0]);
   close(held.ready[1]);
   close(held.release[0]);
   close(held.release[1]);
   return ok;
}

static void
_held_freeq_blocking_free(void *ptr)
{
   _held_block();
   free(ptr);
}

static void
_held_freeq_enter(void)
{
   Eina_FreeQ *fq = eina_freeq_main_get();

   eina_freeq_ptr_add(fq, malloc(16), _held_freeq_blocking_free, 16);
   eina_freeq_ptr_add(fq, malloc(16), NULL, 16);
}

static void
_held_freeq_child(void)
{
   Eina_FreeQ *fq = eina_freeq_main_get();
   unsigned int i;

   for (i = 0; i < 4; i++)
     {
        eina_freeq_ptr_add(fq, malloc(16), NULL, 16);
     }
}

/* The free function of a queued item runs under the lock of the queue. */
EFL_START_TEST(eina_test_fork_freeq_held)
{
   Eina_FreeQ *fq = eina_freeq_main_get();
   int count_max = eina_freeq_count_max_get(fq);
   size_t mem_max = eina_freeq_mem_max_get(fq);
   Eina_Bool ok;

   eina_freeq_clear(fq);
   eina_freeq_count_max_set(fq, 1);
   eina_freeq_mem_max_set(fq, 1024 * 1024);
   ok = _held_fork_run(_held_freeq_enter, _held_freeq_child);
   eina_freeq_count_max_set(fq, count_max);
   eina_freeq_mem_max_set(fq, mem_max);
   ck_assert(ok);
}
EFL_END_TEST

static Eina_Value
_held_future_cb(EINA_UNUSED void *data, const Eina_Value value,
                EINA_UNUSED const Eina_Future *dead_future)
{
   _held_block();
   return value;
}

static void
_held_future_enter(void)
{
   /* The head future of a chain, the one a promise delivers to, has no data. */
   __eina_promise_cancel_data(NULL);
}

static void
_held_future_child(void)
{
   unsigned int i;

   /* The second future the thread was going to cancel is not pending here:
    * cancelling it would run its callback and block. */
   __eina_promise_cancel_all();
   for (i = 0; i < 4; i++)
     {
        Eina_Promise *promise = eina_promise_new(&_small_locks_scheduler,
                                                 _small_locks_cancel_cb,
                                                 NULL);
        Eina_Future *future = eina_future_new(promise);

        eina_future_then(future, _held_future_cb, NULL, NULL);
        eina_promise_resolve(promise, eina_value_int_init(1));
     }
}

/* The callback of a future cancelled by __eina_promise_cancel_data() runs
 * under the lock of the pending futures, while the other futures it is about
 * to cancel are still in the list. */
EFL_START_TEST(eina_test_fork_pending_futures_held)
{
   unsigned int i;

   for (i = 0; i < 2; i++)
     {
        Eina_Promise *promise = eina_promise_new(&_small_locks_scheduler,
                                                 _small_locks_cancel_cb, NULL);
        Eina_Future *future = eina_future_new(promise);

        eina_future_then(future, _held_future_cb, NULL, NULL);
        eina_promise_resolve(promise, eina_value_int_init(1));
     }
   ck_assert(_held_fork_run(_held_future_enter, _held_future_child));
}
EFL_END_TEST

static void
_value_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   void *mem[4];
   unsigned int j;

   /* Each size has its own pool, made with the first allocation and deleted
    * with the last free. */
   for (j = 0; j < 4; j++)
     {
        mem[j] = eina_value_inner_alloc(16 * (j + 1));
     }
   for (j = 0; j < 4; j++)
     {
        eina_value_inner_free(16 * (j + 1), mem[j]);
     }
}

/* The pools of eina_value are made and deleted under its lock, and every
 * pool takes a place in the fork registry. */
EFL_START_TEST(eina_test_fork_value_busy)
{
   ck_assert_uint_eq(_busy_fork_run(_value_op, NULL), FORK_BUSY_FORKS);
}
EFL_END_TEST

static void
_file_op(void *data, EINA_UNUSED unsigned int i)
{
   Eina_File *file = eina_file_open(data, EINA_FALSE);
   void *map;

   if (!file) return;
   map = eina_file_map_all(file, EINA_FILE_RANDOM);
   eina_file_map_free(file, map);
   map = eina_file_map_new(file, EINA_FILE_RANDOM, 0, 1024);
   eina_file_map_free(file, map);
   eina_file_statgen_next();
   eina_file_close(file);
}

/* Threads open, map and close one file: the cache lock, the lock of the file
 * and the statgen lock are all in use. */
EFL_START_TEST(eina_test_fork_file_busy)
{
   Eina_Tmpstr *path = NULL;
   char content[4096] = { 0 };
   int fd = eina_file_mkstemp("eina_fork_test_XXXXXX", &path);
   unsigned int good;

   ck_assert_int_ge(fd, 0);
   ck_assert_int_eq(write(fd, content, sizeof(content)), sizeof(content));
   close(fd);

   good = _busy_fork_run_shaped(_file_op, (void *)path, FORK_BUSY_THREADS,
                                FORK_BRIEF_FORKS, FORK_BRIEF_CHILD_OPS);
   unlink(path);
   eina_tmpstr_del(path);
   ck_assert_uint_eq(good, FORK_BRIEF_FORKS);
}
EFL_END_TEST

static int _debug_timer_stop;

static Eina_Bool
_debug_timer_busy_cb(EINA_UNUSED void *data)
{
   struct timespec pause = { 0, 300 * 1000 };

   nanosleep(&pause, NULL);
   return !__atomic_load_n(&_debug_timer_stop, __ATOMIC_RELAXED);
}

static Eina_Bool
_debug_timer_once_cb(EINA_UNUSED void *data)
{
   return EINA_FALSE;
}

static void *
_debug_thread_noop(EINA_UNUSED void *data, EINA_UNUSED Eina_Thread t)
{
   return NULL;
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

static const Eina_Debug_Opcode _debug_test_ops[] =
{
   { NULL, NULL, NULL }
};

/* The child runs with every free memory filled with garbage: a pointer to a
 * session freed by the reset makes it crash instead of looking fine. */
static Eina_Bool
_debug_child_step(unsigned int i)
{
   Eina_Debug_Timer *timer;

   if (!i) eina_debug_opcodes_register(NULL, _debug_test_ops, NULL, NULL);
   timer = eina_debug_timer_add(1, _debug_timer_once_cb, NULL);
   if (!timer) return EINA_FALSE;
   eina_debug_timer_del(timer);
   return EINA_TRUE;
}

/* Starting and ending a thread takes the debug thread lock, and adding a
 * timer takes the lock of the timers, which the timer thread holds around
 * every timer callback. Only the child adds timers: in the parent each one
 * wakes the timer thread, which then has no time to run the callback. */
static pid_t _debug_test_pid;

static void
_debug_op(EINA_UNUSED void *data, unsigned int i)
{
   Eina_Thread thread;

   if (eina_thread_create(&thread, EINA_THREAD_NORMAL, -1,
                          _debug_thread_noop, NULL))
     eina_thread_join(thread);
   if (getpid() == _debug_test_pid) return;
   _debug_child_step(i);
}

/* Fills the memory that is freed with garbage where the C library can. */
static void
_debug_test_perturb(int value)
{
#if defined(HAVE_MALLOPT) && defined(M_PERTURB)
   mallopt(M_PERTURB, value);
#else
   (void)value;
#endif
}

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
   ck_assert_int_eq(bind(fd, (struct sockaddr *)&addr, sizeof(addr)), 0);
   /* Nobody accepts: every child that connects waits in the backlog. */
   ck_assert_int_eq(listen(fd, 256), 0);
   return fd;
}

EFL_START_TEST(eina_test_fork_debug_busy)
{
   Eina_Debug_Timer *timer;
   char path[108];
   int listener;
   unsigned int good;

   listener = _debug_listener_open(path, sizeof(path));
   ck_assert_ptr_nonnull(eina_debug_local_connect(EINA_FALSE));
   _debug_test_perturb(0x5a);
   _debug_test_pid = getpid();
   __atomic_store_n(&_debug_timer_stop, 0, __ATOMIC_RELAXED);
   timer = eina_debug_timer_add(1, _debug_timer_busy_cb, NULL);
   ck_assert_ptr_nonnull(timer);
   good = _busy_fork_run_shaped(_debug_op, NULL, FORK_BUSY_THREADS,
                                FORK_BRIEF_FORKS, FORK_BRIEF_CHILD_OPS);
   __atomic_store_n(&_debug_timer_stop, 1, __ATOMIC_RELAXED);
   _debug_test_perturb(0);
   _debug_listener_close(listener, path);
   ck_assert_uint_eq(good, FORK_BRIEF_FORKS);
}
EFL_END_TEST

/* A plain fork() followed by eina_debug_fork_reset(), as ecore_fork_reset()
 * does, with a debug session up. */
EFL_START_TEST(eina_test_fork_debug_plain_fork)
{
   char path[108];
   int listener;
   unsigned int i, good = 0;

   listener = _debug_listener_open(path, sizeof(path));
   ck_assert_ptr_nonnull(eina_debug_local_connect(EINA_FALSE));
   _debug_test_perturb(0x5a);
   for (i = 0; i < FORK_BRIEF_FORKS; i++)
     {
        int fds[2];
        pid_t pid;

        ck_assert_int_eq(pipe(fds), 0);
        fcntl(fds[0], F_SETFL, O_NONBLOCK);
        pid = fork();
        if (pid == 0)
          {
             close(fds[0]);
             eina_debug_fork_reset();
             if (write(fds[1], _debug_child_step(0) ? "K" : "N", 1) != 1)
               _exit(1);
             _exit(0);
          }
        ck_assert_int_ne(pid, -1);
        close(fds[1]);
        if (_busy_verdict_read(fds[0])) good++;
        else kill(pid, SIGKILL);
        close(fds[0]);
        waitpid(pid, NULL, 0);
     }
   _debug_test_perturb(0);
   _debug_listener_close(listener, path);
   ck_assert_uint_eq(good, FORK_BRIEF_FORKS);
}
EFL_END_TEST

static void
_file_map_op(void *data, EINA_UNUSED unsigned int i)
{
   Eina_File *file = data;
   void *map;

   map = eina_file_map_all(file, EINA_FILE_RANDOM);
   eina_file_map_free(file, map);
   map = eina_file_map_new(file, EINA_FILE_RANDOM, 0, 1024);
   eina_file_map_free(file, map);
}

/* A file that changed on disk while it was in use leaves the cache and
 * stays in use: threads keep mapping it while the main thread forks. */
EFL_START_TEST(eina_test_fork_file_replaced_busy)
{
   Eina_Tmpstr *path = NULL;
   char content[4096] = { 0 };
   Eina_File *old, *current;
   int fd = eina_file_mkstemp("eina_fork_test_XXXXXX", &path);
   unsigned int good;

   ck_assert_int_ge(fd, 0);
   ck_assert_int_eq(write(fd, content, sizeof(content)), sizeof(content));
   old = eina_file_open(path, EINA_FALSE);
   ck_assert_ptr_nonnull(old);
   ck_assert_int_eq(write(fd, content, sizeof(content)), sizeof(content));
   close(fd);
   eina_file_statgen_next();
   current = eina_file_open(path, EINA_FALSE);
   ck_assert_ptr_nonnull(current);
   ck_assert_ptr_ne(current, old);

   good = _busy_fork_run_shaped(_file_map_op, old, FORK_BUSY_THREADS,
                                FORK_BRIEF_FORKS, FORK_BRIEF_CHILD_OPS);
   eina_file_close(current);
   eina_file_close(old);
   unlink(path);
   eina_tmpstr_del(path);
   ck_assert_uint_eq(good, FORK_BRIEF_FORKS);
}
EFL_END_TEST

/* A session whose daemon went away is closed by its monitor thread and stays
 * in the list. The number of its fd is free then, and the parent may give it
 * to something else (the pipes of a process it is about to start, for
 * instance): a child must not close it while it resets the debug module. */
EFL_START_TEST(eina_test_fork_debug_fd_reuse)
{
   struct stat reused, seen;
   char path[108];
   int listener, peer, fd, verdict[2], probe, i;
   Eina_Bool ok;
   pid_t pid;

   listener = _debug_listener_open(path, sizeof(path));
   probe = dup(0);
   ck_assert_int_ge(probe, 0);
   close(probe);
   ck_assert_ptr_nonnull(eina_debug_local_connect(EINA_FALSE));
   ck_assert_int_ge(fcntl(probe, F_GETFD), 0);
   peer = accept(listener, NULL, NULL);
   ck_assert_int_ge(peer, 0);
   close(peer);
   for (i = 0; (i < FORK_CHILD_TIMEOUT_MS) && (fcntl(probe, F_GETFD) >= 0); i++)
     {
        struct timespec pause = { 0, 1000 * 1000 };

        nanosleep(&pause, NULL);
     }
   ck_assert_int_lt(fcntl(probe, F_GETFD), 0);

   fd = open("/dev/null", O_RDONLY);
   ck_assert_int_ge(fd, 0);
   ck_assert_int_eq(fstat(fd, &reused), 0);
   if (fd != probe)
     {
        ck_assert_int_eq(dup2(fd, probe), probe);
        close(fd);
     }

   ck_assert_int_eq(pipe(verdict), 0);
   fcntl(verdict[0], F_SETFL, O_NONBLOCK);
   pid = efl_test_fork_eina();
   if (pid == 0)
     {
        close(verdict[0]);
        if ((fstat(probe, &seen) != 0) || (seen.st_rdev != reused.st_rdev) ||
            !S_ISCHR(seen.st_mode))
          _exit(0);
        if (write(verdict[1], "K", 1) != 1) _exit(1);
        _exit(0);
     }
   ck_assert_int_ne(pid, -1);
   close(verdict[1]);
   ok = _busy_verdict_read(verdict[0]);
   if (!ok) kill(pid, SIGKILL);
   close(verdict[0]);
   waitpid(pid, NULL, 0);
   close(probe);
   _debug_listener_close(listener, path);
   ck_assert(ok);
}
EFL_END_TEST

static void
_thread_queue_op(EINA_UNUSED void *data, EINA_UNUSED unsigned int i)
{
   Eina_Thread_Queue *queue = eina_thread_queue_new();
   Eina_Thread_Queue_Msg *msg;
   void *ref;

   msg = eina_thread_queue_send(queue, sizeof(*msg) + sizeof(int), &ref);
   eina_thread_queue_send_done(queue, ref);
   msg = eina_thread_queue_wait(queue, &ref);
   eina_thread_queue_wait_done(queue, ref);
   eina_thread_queue_free(queue);
}

EFL_START_TEST(eina_test_fork_thread_queue_busy)
{
   unsigned int threads = 2 * eina_cpu_count();

   if (threads > FORK_BUSY_MANY_THREADS) threads = FORK_BUSY_MANY_THREADS;
   if (threads <= FORK_BUSY_THREADS) threads = FORK_BUSY_THREADS + 1;
   ck_assert_uint_eq(_busy_fork_run_shaped(_thread_queue_op, NULL, threads,
                                           FORK_BRIEF_FORKS,
                                           FORK_BRIEF_CHILD_OPS),
                     FORK_BRIEF_FORKS);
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
   tcase_add_test(tc, eina_test_fork_small_locks_busy);
   tcase_add_test(tc, eina_test_fork_value_busy);
   tcase_add_test(tc, eina_test_fork_file_busy);
   tcase_add_test(tc, eina_test_fork_file_replaced_busy);
   tcase_add_test(tc, eina_test_fork_debug_busy);
   tcase_add_test(tc, eina_test_fork_debug_plain_fork);
   tcase_add_test(tc, eina_test_fork_debug_fd_reuse);
   tcase_add_test(tc, eina_test_fork_thread_queue_busy);
   tcase_add_test(tc, eina_test_fork_freeq_held);
   tcase_add_test(tc, eina_test_fork_pending_futures_held);
#endif
}
