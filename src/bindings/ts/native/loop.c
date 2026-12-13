// Hosting of the ecore main loop inside the JavaScript runtime's loop (Node
// or Bun) without any EFL change, through the public
// ecore_main_loop_select_func_set() hook.
//
// Loop design (see README.md for the full argument):
//  - ecore iterations always run on the JS thread, from dispatch().
//  - Our select hook never blocks: it snapshots what ecore wanted to wait
//    for (fd sets and timeout), then polls the fds with a zero timeout.
//  - A helper thread blocks on that snapshot plus a private wake pipe.
//    When something is ready (or the timeout expires) it posts one
//    threadsafe-function call; the call runs dispatch() on the JS thread.
//  - The helper never touches ecore state: only the copied fd sets.
#define _GNU_SOURCE 1 // pipe2
#include "internal.h"

#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <time.h>
#include <unistd.h>

// ------------------------------------------------------------------
// Loop hosting
// ------------------------------------------------------------------

// ecore builds its fd_sets with FD_SETSIZE raised to EFL_MAX_FD_SIZE, so they
// are wider than the ones this file's headers describe. The snapshot is
// therefore a plain list of (fd, events), read from ecore's sets word by
// word, and the helper waits with poll(): no code here depends on the
// width of an fd_set.
typedef struct
{
   struct pollfd  *fds; // malloc'ed, nfds entries
   int             nfds;
   Eina_Bool       forever;
   struct timespec deadline; // CLOCK_MONOTONIC, valid when !forever
} Snapshot;

static pthread_mutex_t _lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t  _cond = PTHREAD_COND_INITIALIZER;
static Snapshot        _snap;
static unsigned        _snap_gen = 0;   // bumped when a dispatch ends
static Eina_Bool       _dispatching = EINA_FALSE; // under _lock: a dispatch
                                                  // started and has not yet
                                                  // published its snapshot
static Eina_Bool       _quit = EINA_FALSE;
static int             _wake[2] = { -1, -1 };
static pthread_t       _helper;
static Eina_Bool       _helper_running = EINA_FALSE;

static napi_threadsafe_function _tsfn = NULL;
static Eina_Bool _started = EINA_FALSE;
static int       _in_dispatch = 0;
static Eina_Bool _touched = EINA_FALSE; // a touched-dispatch is queued

// What the hook saw during the last ecore iteration (JS thread only).
static Eina_Bool _hook_called;
static int       _hook_ret;
static Eina_Bool _hook_zero_timeout;

// Counters exposed to tests.
static unsigned long _n_dispatch = 0, _n_iterations = 0, _n_wakeups = 0;

// Nested loops are refused: the hook quits the inner loop at once and
// records it. NESTED_MAX is the nesting level ecore_main_loop_nested_get()
// reports inside the hook during our own iterate_may_block(): measured as
// 2 (iterate_may_block and the iteration it runs each count one), see the
// nestMax stat. A loop begun inside a handler reports 4.
#define NESTED_MAX 2
static unsigned long _n_nested_refused = 0;
static unsigned long _n_nested_reported = 0;
static int _nest_max = 0;

static void
_snap_clear(Snapshot *s)
{
   free(s->fds);
   memset(s, 0, sizeof(*s));
}

// Whether fd is set in an fd_set of unknown width: only the words that cover
// [0, nfds) are read, which ecore guarantees to be present.
static inline Eina_Bool
_fd_isset(const fd_set *set, int fd)
{
   const fd_mask *m = (const fd_mask *)set;

   return (m[fd / NFDBITS] >> (fd % NFDBITS)) & 1;
}

// Adds the fds of one ecore set to the list, merging with the ones already
// there (the list is sorted by fd, so one pass per set is enough).
static Eina_Bool
_snap_add(Snapshot *s, int *cap, const fd_set *set, int nfds, short ev)
{
   const fd_mask *m = (const fd_mask *)set;
   int fd, at = 0;

   if (!set) return EINA_TRUE;
   for (fd = 0; fd < nfds; fd++)
     {
        if (!(fd % NFDBITS) && !m[fd / NFDBITS])
          {
             fd += NFDBITS - 1;
             continue;
          }
        if (!_fd_isset(set, fd)) continue;
        while ((at < s->nfds) && (s->fds[at].fd < fd)) at++;
        if ((at < s->nfds) && (s->fds[at].fd == fd))
          {
             s->fds[at].events |= ev;
             continue;
          }
        if (s->nfds == *cap)
          {
             struct pollfd *n;

             *cap = *cap ? *cap * 2 : 16;
             n = realloc(s->fds, *cap * sizeof(*n));
             if (!n) return EINA_FALSE;
             s->fds = n;
          }
        memmove(&s->fds[at + 1], &s->fds[at], (s->nfds - at) * sizeof(*s->fds));
        s->fds[at].fd = fd;
        s->fds[at].events = ev;
        s->fds[at].revents = 0;
        s->nfds++;
     }
   return EINA_TRUE;
}

static void
_deadline_from(struct timespec *out, const struct timeval *tv)
{
   clock_gettime(CLOCK_MONOTONIC, out);
   out->tv_sec += tv->tv_sec;
   out->tv_nsec += (long)tv->tv_usec * 1000;
   if (out->tv_nsec >= 1000000000L)
     {
        out->tv_sec++;
        out->tv_nsec -= 1000000000L;
     }
}

static int
_hook_select(int nfds, fd_set *r, fd_set *w, fd_set *e, struct timeval *tv)
{
   struct timeval zero = { 0, 0 };
   Snapshot s;
   int cap = 0;
   int nested = ecore_main_loop_nested_get();

   if (_in_dispatch && (nested > _nest_max)) _nest_max = nested;
   if (!_in_dispatch || (nested > NESTED_MAX))
     {
        // Somebody called ecore_main_loop_begin() (or nested another
        // loop inside a handler): never spin it, the JS loop owns the
        // thread.
        _n_nested_refused++;
        // Ends a begin(); ecore ignores it when no begin() is running.
        ecore_main_loop_quit();
        return select(nfds, r, w, e, &zero);
     }

   memset(&s, 0, sizeof(s));
   if (!_snap_add(&s, &cap, r, nfds, POLLIN) ||
       !_snap_add(&s, &cap, w, nfds, POLLOUT) ||
       !_snap_add(&s, &cap, e, nfds, POLLPRI))
     {
        // Out of memory: publish nothing, the helper keeps the old one.
        _snap_clear(&s);
        return select(nfds, r, w, e, &zero);
     }
   s.forever = !tv;
   if (tv) _deadline_from(&s.deadline, tv);

   pthread_mutex_lock(&_lock);
   _snap_clear(&_snap);
   _snap = s; // published to the helper when the dispatch ends
   pthread_mutex_unlock(&_lock);

   _hook_called = EINA_TRUE;
   _hook_zero_timeout = tv && !tv->tv_sec && !tv->tv_usec;
   _hook_ret = select(nfds, r, w, e, &zero);
   return _hook_ret;
}

static void
_kick_helper(void)
{
   char c = 1;

   if (_wake[1] >= 0)
     {
        // A full pipe is fine: the helper wakes up anyway.
        if ((write(_wake[1], &c, 1) < 0) && (errno != EAGAIN)) return;
     }
}

static void
_drain_wake(void)
{
   char buf[64];

   while (read(_wake[0], buf, sizeof(buf)) > 0);
}

#define MAX_PASSES 16

// Run ecore until it would sleep, on the JS thread. Returns EINA_TRUE when
// it stopped because of the pass cap and more work is pending.
static Eina_Bool
_dispatch(void)
{
   Eina_Bool more = EINA_TRUE;
   int i;

   if (!_started || _in_dispatch) return EINA_FALSE;
   _in_dispatch++;
   _touched = EINA_FALSE;
   _n_dispatch++;
   // Whatever the helper is waiting on is stale from now on. The flag is
   // published before the kick so the helper, seeing the byte, can tell a
   // dispatch in flight from one that already ended.
   pthread_mutex_lock(&_lock);
   _dispatching = EINA_TRUE;
   pthread_mutex_unlock(&_lock);
   _kick_helper();
   for (i = 0; i < MAX_PASSES; i++)
     {
        _hook_called = EINA_FALSE;
        _hook_ret = 0;
        _hook_zero_timeout = EINA_FALSE;
        ecore_main_loop_iterate_may_block(1);
        _n_iterations++;
        // Handlers run after the select in an iteration; what they
        // changed is rendered by the next pass. Keep going until a pass
        // found nothing ready and ecore wants to sleep for a while.
        if (_hook_called && (_hook_ret <= 0) && !_hook_zero_timeout)
          {
             more = EINA_FALSE;
             break;
          }
     }
   pthread_mutex_lock(&_lock);
   _snap_gen++;
   _dispatching = EINA_FALSE;
   pthread_cond_signal(&_cond);
   pthread_mutex_unlock(&_lock);
   _in_dispatch--;
   efl_native_dispatch_done();
   return more;
}

static void
_tsfn_call_js(napi_env env, napi_value js_cb EINA_UNUSED,
              void *context EINA_UNUSED, void *data EINA_UNUSED)
{
   if (!env) return; // tearing down
   if (_dispatch() && _tsfn)
     napi_call_threadsafe_function(_tsfn, NULL, napi_tsfn_nonblocking);
}

static void *
_helper_main(void *data EINA_UNUSED)
{
   unsigned seen = 0;
   Snapshot s;
   Eina_Bool have = EINA_FALSE;
   struct pollfd *pfds = NULL;
   int pcap = 0;

   memset(&s, 0, sizeof(s));

   for (;;)
     {
        int timeout = -1, ret, i;

        pthread_mutex_lock(&_lock);
        // Need a fresh snapshot after we asked for a dispatch; otherwise
        // a kick only means "re-check", and the old one may still hold.
        while (!_quit && !have && (_snap_gen == seen))
          pthread_cond_wait(&_cond, &_lock);
        if (_quit)
          {
             pthread_mutex_unlock(&_lock);
             break;
          }
        if (_snap_gen != seen)
          {
             _snap_clear(&s);
             s = _snap;
             if (_snap.nfds)
               {
                  s.fds = malloc(_snap.nfds * sizeof(*s.fds));
                  if (s.fds) memcpy(s.fds, _snap.fds, _snap.nfds * sizeof(*s.fds));
                  else s.nfds = 0; // still wakes on the timeout and the pipe
               }
             else s.fds = NULL;
             seen = _snap_gen;
          }
        pthread_mutex_unlock(&_lock);
        have = EINA_TRUE;

        if (pcap < (s.nfds + 1))
          {
             struct pollfd *n = realloc(pfds, (s.nfds + 1) * sizeof(*n));

             if (!n) break;
             pfds = n;
             pcap = s.nfds + 1;
          }
        if (s.nfds) memcpy(pfds, s.fds, s.nfds * sizeof(*pfds));
        for (i = 0; i < s.nfds; i++)
          {
             pfds[i].revents = 0;
          }
        pfds[s.nfds].fd = _wake[0];
        pfds[s.nfds].events = POLLIN;
        pfds[s.nfds].revents = 0;
        if (!s.forever)
          {
             struct timespec now;
             long long ns;

             clock_gettime(CLOCK_MONOTONIC, &now);
             ns = ((long long)(s.deadline.tv_sec - now.tv_sec) * 1000000000LL) +
                  (s.deadline.tv_nsec - now.tv_nsec);
             if (ns < 0) ns = 0;
             // Rounded up so the deadline has passed when poll returns.
             ns = (ns + 999999LL) / 1000000LL;
             timeout = (ns > 0x7fffffffLL) ? 0x7fffffff : (int)ns;
          }
        ret = poll(pfds, s.nfds + 1, timeout);
        if (ret < 0)
          {
             if (errno == EINTR) continue;
             // Should not happen: let ecore sort it out on the JS thread.
          }
        if (_quit) break;
        if ((ret > 0) && (pfds[s.nfds].revents & POLLIN))
          {
             _drain_wake();
             if (ret == 1)
               {
                  // Only kicked. If a dispatch is still in flight wait for
                  // the snapshot it publishes. If it already ended (it was
                  // the one we asked for) its snapshot is newer than ours:
                  // go and take it at once instead of sitting blind.
                  pthread_mutex_lock(&_lock);
                  while (!_quit && _dispatching)
                    pthread_cond_wait(&_cond, &_lock);
                  pthread_mutex_unlock(&_lock);
                  continue;
               }
          }
        // Ready fds or timeout: ask the JS thread to dispatch, then wait
        // for the snapshot that dispatch publishes.
        _n_wakeups++;
        napi_call_threadsafe_function(_tsfn, NULL, napi_tsfn_blocking);
        pthread_mutex_lock(&_lock);
        while (!_quit && (_snap_gen == seen))
          pthread_cond_wait(&_cond, &_lock);
        pthread_mutex_unlock(&_lock);
     }
   _snap_clear(&s);
   free(pfds);
   return NULL;
}

// ------------------------------------------------------------------
// Entry points
// ------------------------------------------------------------------

Eina_Bool
loop_start(napi_env env)
{
   napi_value name;

   if (pipe2(_wake, O_NONBLOCK | O_CLOEXEC) < 0)
     {
        napi_throw_error(env, NULL, "pipe2 failed");
        return EINA_FALSE;
     }
   if ((napi_create_string_utf8(env, "efl-loop", NAPI_AUTO_LENGTH, &name) != napi_ok) ||
       (napi_create_threadsafe_function(env, NULL, NULL, name, 0, 1, NULL,
                                        NULL, NULL, _tsfn_call_js, &_tsfn) != napi_ok))
     {
        close(_wake[0]); close(_wake[1]);
        _wake[0] = _wake[1] = -1;
        napi_throw_error(env, NULL, "cannot create the loop function");
        return EINA_FALSE;
     }
   ecore_main_loop_select_func_set(_hook_select);
   // A restart must not see the snapshot of the previous session: its fds
   // are closed or reused. The helper waits for the first fresh one.
   pthread_mutex_lock(&_lock);
   _snap_clear(&_snap);
   _snap_gen = 0;
   _dispatching = EINA_FALSE;
   pthread_mutex_unlock(&_lock);
   _quit = EINA_FALSE;
   _touched = EINA_FALSE;
   _started = EINA_TRUE;
   if (pthread_create(&_helper, NULL, _helper_main, NULL) != 0)
     {
        _started = EINA_FALSE;
        napi_release_threadsafe_function(_tsfn, napi_tsfn_abort);
        _tsfn = NULL;
        ecore_main_loop_select_func_set(select);
        close(_wake[0]); close(_wake[1]);
        _wake[0] = _wake[1] = -1;
        napi_throw_error(env, NULL, "pthread_create failed");
        return EINA_FALSE;
     }
   _helper_running = EINA_TRUE;
   // First pass: lets ecore publish what it waits for.
   _dispatch();
   return EINA_TRUE;
}

void
loop_iterate(void)
{
   if (_dispatch() && _tsfn)
     napi_call_threadsafe_function(_tsfn, NULL, napi_tsfn_nonblocking);
}

// A JS-to-native call outside a dispatch may have changed what ecore waits
// for (timer, fd handler, animator) while the helper sleeps on the old
// snapshot: ask for one dispatch, coalesced until it starts. JS thread.
void
loop_touched(void)
{
   if (!_started || !_tsfn || _in_dispatch || _touched) return;
   _touched = EINA_TRUE;
   if (napi_call_threadsafe_function(_tsfn, NULL, napi_tsfn_nonblocking) != napi_ok)
     _touched = EINA_FALSE;
}

// Whether a refusal happened since the counter read "since" that no call
// reported yet; marks all of them reported. The call that caused a refusal
// throws EFL_NESTED_LOOP, an outer call that merely ran it must not.
Eina_Bool
loop_nested_report(unsigned long since)
{
   Eina_Bool fresh = (_n_nested_refused != since) &&
                     (_n_nested_refused != _n_nested_reported);

   _n_nested_reported = _n_nested_refused;
   return fresh;
}

Eina_Bool
loop_in_dispatch(void)
{
   return _in_dispatch > 0;
}

unsigned long
loop_nested_refused(void)
{
   return _n_nested_refused;
}

// Stops the helper and unhooks the loop; elm_shutdown() is the caller's.
void
loop_stop(void)
{
   if (!_started) return;
   pthread_mutex_lock(&_lock);
   _quit = EINA_TRUE;
   pthread_cond_broadcast(&_cond);
   pthread_mutex_unlock(&_lock);
   _kick_helper();
   // The helper may be blocked handing us a call; release first so a
   // blocking call returns napi_closing instead of waiting forever.

   // A call queued by loop_touched() may still be pending: do not let it
   // keep the runtime alive.
   if (efl_native_env) napi_unref_threadsafe_function(efl_native_env, _tsfn);
   napi_release_threadsafe_function(_tsfn, napi_tsfn_abort);
   if (_helper_running) pthread_join(_helper, NULL);
   _helper_running = EINA_FALSE;
   // The helper is gone, so nothing reads the snapshot any more
   _snap_clear(&_snap);
   _tsfn = NULL;
   _touched = EINA_FALSE;
   _started = EINA_FALSE;
   ecore_main_loop_select_func_set(select);
   close(_wake[0]); close(_wake[1]);
   _wake[0] = _wake[1] = -1;
}

// Runs a nested ecore loop for the tests: the hook refuses it. Returns
// whether the refusal happened.
Eina_Bool
loop_nested_try(void)
{
   unsigned long before = _n_nested_refused;

   ecore_main_loop_begin();
   return loop_nested_report(before);
}

int
loop_nest_max(void)
{
   return _nest_max;
}

void
loop_stats(unsigned long *dispatch, unsigned long *iterations,
           unsigned long *wakeups)
{
   *dispatch = _n_dispatch;
   *iterations = _n_iterations;
   *wakeups = _n_wakeups;
}
