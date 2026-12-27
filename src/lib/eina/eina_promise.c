#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include "eina_private.h"
#include "eina_lock.h"
#include "eina_promise.h"
#include "eina_mempool.h"
#include "eina_promise_private.h"
#include "eina_internal.h"
#include "eina_iterator.h"
#include "eina_inlist.h"
#include "eina_hash.h"

#include <errno.h>
#include <stdarg.h>
#include <assert.h>

#define EINA_FUTURE_DISPATCHED ((Eina_Future_Cb)(0x01))

#define EFL_MEMPOOL_CHECK_RETURN(_type, _mp, _p)                        \
  if (!eina_mempool_from((_mp), (_p)))                                  \
    {                                                                   \
       ERR("The %s %p is not alive at mempool %p", (_type), (_p), (_mp)); \
       return;                                                          \
    }

#define EFL_MEMPOOL_CHECK_RETURN_VAL(_type, _mp, _p, _val)              \
  if (!eina_mempool_from((_mp), (_p)))                                  \
    {                                                                   \
       ERR("The %s %p is not alive at mempool %p", (_type),(_p), (_mp)); \
       return (_val);                                                   \
    }

#define EFL_MEMPOOL_CHECK_GOTO(_type, _mp, _p, _goto)                   \
  if (!eina_mempool_from((_mp), (_p)))                                  \
    {                                                                   \
       ERR("The %s %p is not alive at mempool %p", (_type), (_p), (_mp)); \
       goto _goto;                                                      \
    }

#define EINA_PROMISE_CHECK_RETURN(_p)                           \
  do {                                                          \
     EINA_SAFETY_ON_NULL_RETURN((_p));                          \
     EFL_MEMPOOL_CHECK_RETURN("promise", _promise_mp, (_p));    \
  } while (0);

#define EINA_PROMISE_CHECK_RETURN_VAL(_p, _val)                         \
  do {                                                                  \
     EINA_SAFETY_ON_NULL_RETURN_VAL((_p), (_val));                      \
     EFL_MEMPOOL_CHECK_RETURN_VAL("promise", _promise_mp, (_p), (_val)); \
  } while (0);

#define EINA_PROMISE_CHECK_GOTO(_p, _goto)                              \
  do {                                                                  \
     EINA_SAFETY_ON_NULL_GOTO((_p), _goto);                             \
     EFL_MEMPOOL_CHECK_GOTO("promise", _promise_mp, (_p), _goto);       \
  } while (0);

#define EINA_FUTURE_CHECK_GOTO(_p, _goto)                               \
  do {                                                                  \
     EINA_SAFETY_ON_NULL_GOTO((_p), _goto);                             \
     EFL_MEMPOOL_CHECK_GOTO("future", _future_mp, (_p), _goto);         \
  } while (0);

#define EINA_FUTURE_CHECK_RETURN(_p)                            \
  do {                                                          \
     EINA_SAFETY_ON_NULL_RETURN((_p));                          \
     EFL_MEMPOOL_CHECK_RETURN("future", _future_mp, (_p));      \
     if (_p->cb == EINA_FUTURE_DISPATCHED)                      \
       {                                                        \
          ERR("Future %p already dispatched", _p);              \
          return;                                               \
       }                                                        \
  } while (0);

#define EINA_FUTURE_CHECK_RETURN_VAL(_p, _val)                         \
  do {                                                                 \
     EINA_SAFETY_ON_NULL_RETURN_VAL((_p), (_val));                     \
     EFL_MEMPOOL_CHECK_RETURN_VAL("future", _future_mp, (_p), (_val)); \
     if (_p->cb == EINA_FUTURE_DISPATCHED)                             \
       {                                                               \
          ERR("Future %p already dispatched", _p);                     \
          return (_val);                                               \
       }                                                               \
  } while (0);

#undef ERR
#define ERR(...) EINA_LOG_DOM_ERR(_promise_log_dom, __VA_ARGS__)

#undef DBG
#define DBG(...) EINA_LOG_DOM_DBG(_promise_log_dom, __VA_ARGS__)

#undef INF
#define INF(...) EINA_LOG_DOM_INFO(_promise_log_dom, __VA_ARGS__)

#undef WRN
#define WRN(...) EINA_LOG_DOM_WARN(_promise_log_dom, __VA_ARGS__)

#undef CRI
#define CRI(...) EINA_LOG_DOM_CRIT(_promise_log_dom, __VA_ARGS__)

#define _eina_promise_value_dbg(_msg, _p, _v) __eina_promise_value_dbg(_msg, _p, _v, __LINE__, __func__)

struct _Eina_Promise {
   // The promises that share a scheduler are listed under it (see
   // _promise_track()), so that they can be canceled when it goes.
   EINA_INLIST;
   Eina_Future *future;
   Eina_Future_Scheduler *scheduler;
   Eina_Promise_Cancel_Cb cancel;
   const void *data;
   Eina_Bool tracked : 1;
};

struct _Eina_Future {
   Eina_Promise *promise;
   Eina_Future *next;
   Eina_Future *prev;
   Eina_Future_Cb cb;
   const void *data;
   Eina_Future **storage;
   Eina_Future_Schedule_Entry *scheduled_entry;
};

static Eina_Mempool *_promise_mp = NULL;
static Eina_Mempool *_future_mp = NULL;
static Eina_Lock _pending_futures_lock;
static Eina_List *_pending_futures = NULL;
static Eina_Fork_Participant *_promise_fork_participant = NULL;
static int _promise_log_dom = -1;

static void _eina_promise_cancel(Eina_Promise *p);

// The promises of a scheduler. A promise keeps the scheduler it was made with,
// and the scheduler of an object does not outlive the object: a promise that is
// resolved after that would schedule on a scheduler that is gone (or, once its
// memory is reused, on the scheduler of another object). The scheduler tells
// us when it goes, with __eina_promise_scheduler_cancel(), and what it still
// has is canceled. All of it is under _promise_track_lock, a spinlock: it is
// taken for a few pointers, twice for every promise, and never held while
// anything else is called (the callbacks of a cancel run with no lock of ours
// held, so that a thread that resolves a promise meanwhile is not blocked).
//
// A track stays, empty, until its scheduler tells us it goes or Eina shuts
// down: a scheduler that is not an eo one never tells us, so each distinct
// scheduler address costs a hash entry and a few bytes until Eina shuts down.
// That is bounded by the number of schedulers a program ever makes.
//
// A promise taken from a scheduler that goes is not freed (see
// __eina_promise_scheduler_cancel()): its owner may still resolve it.
typedef struct _Promise_Track
{
   Eina_Inlist *promises;
} Promise_Track;

static Eina_Spinlock _promise_track_lock;
// (NULL when the lock or the hash could not be made: nothing is tracked then,
// and the lock is never taken)
static Eina_Hash *_promise_tracks = NULL;
static Eina_Future_Scheduler *_promise_track_last_scheduler = NULL;
static Promise_Track *_promise_track_last = NULL;

/* Lock: _promise_track_lock. Bounded: held for a few pointers, and the hash
 * and inlist calls that make (mempool, malloc and the logger).
 *
 * Lock: _pending_futures_lock. Not taken because the callbacks of a future
 * cancelled by __eina_promise_cancel_all() and __eina_promise_cancel_data()
 * run under it, and they are the application's. In the child a lock that is
 * still held by a thread that is gone marks _pending_futures lost: the thread
 * may have been in the middle of changing the list, or of cancelling one of
 * its futures. An idle lock leaves the list alone. */
static void
_promise_fork_prepare(EINA_UNUSED void *data)
{
   if (_promise_tracks) eina_spinlock_take(&_promise_track_lock);
}

static void
_promise_fork_parent(EINA_UNUSED void *data)
{
   if (_promise_tracks) eina_spinlock_release(&_promise_track_lock);
}

static void
_promise_fork_child(EINA_UNUSED void *data)
{
   if (_promise_tracks) eina_spinlock_fork_reinit(&_promise_track_lock);
   if (eina_lock_take_try(&_pending_futures_lock) == EINA_LOCK_SUCCEED)
     {
        eina_lock_release(&_pending_futures_lock);
        return;
     }
   eina_lock_fork_reinit(&_pending_futures_lock, EINA_TRUE);
   _pending_futures = NULL;
}

// What the promises of a scheduler that went are given: it takes nothing, and
// the future that would have been scheduled is canceled.
static Eina_Future_Schedule_Entry *
_released_schedule(Eina_Future_Scheduler *scheduler EINA_UNUSED,
                   Eina_Future_Scheduler_Cb cb EINA_UNUSED,
                   Eina_Future *f EINA_UNUSED, Eina_Value value EINA_UNUSED)
{
   return NULL;
}

static void
_released_recall(Eina_Future_Schedule_Entry *entry EINA_UNUSED)
{
}

static Eina_Future_Scheduler _released_scheduler = {
   .schedule = _released_schedule,
   .recall = _released_recall
};

static Promise_Track *
_promise_track_find(Eina_Future_Scheduler *scheduler)
{
   Promise_Track *t;

   if (scheduler == _promise_track_last_scheduler) return _promise_track_last;
   t = eina_hash_find(_promise_tracks, &scheduler);
   if (t)
     {
        _promise_track_last_scheduler = scheduler;
        _promise_track_last = t;
     }
   return t;
}

static Eina_Bool
_promise_track(Eina_Promise *p)
{
   Promise_Track *t;

   // (not being able to track is not an error: the promise works as before)
   if (!_promise_tracks) return EINA_FALSE;
   eina_spinlock_take(&_promise_track_lock);
   t = _promise_track_find(p->scheduler);
   if (!t)
     {
        t = calloc(1, sizeof(Promise_Track));
        if (t && !eina_hash_add(_promise_tracks, &p->scheduler, t))
          {
             free(t);
             t = NULL;
          }
        if (t)
          {
             _promise_track_last_scheduler = p->scheduler;
             _promise_track_last = t;
          }
     }
   if (t)
     {
        t->promises = eina_inlist_append(t->promises, EINA_INLIST_GET(p));
        p->tracked = EINA_TRUE;
     }
   eina_spinlock_release(&_promise_track_lock);
   return !!t;
}

static void
_promise_untrack(Eina_Promise *p)
{
   Promise_Track *t;

   if (!p->tracked || !_promise_tracks) return;
   eina_spinlock_take(&_promise_track_lock);
   t = _promise_track_find(p->scheduler);
   // (the track stays when its list is empty: promises are made and resolved
   // one after the other on the same scheduler, and making it again each time
   // costs more than the promise. It goes with the scheduler, or with Eina.)
   if (t) t->promises = eina_inlist_remove(t->promises, EINA_INLIST_GET(p));
   p->tracked = EINA_FALSE;
   eina_spinlock_release(&_promise_track_lock);
}

static void
_eina_promise_free(Eina_Promise *p)
{
   _promise_untrack(p);
   eina_mempool_free(_promise_mp, p);
}

static Eina_Value_Struct_Member RACE_STRUCT_MEMBERS[] = {
  EINA_VALUE_STRUCT_MEMBER(NULL, Eina_Future_Race_Result, value),
  EINA_VALUE_STRUCT_MEMBER(NULL, Eina_Future_Race_Result, index),
  EINA_VALUE_STRUCT_MEMBER_SENTINEL
};

static const Eina_Value_Struct_Desc RACE_STRUCT_DESC = {
  .version = EINA_VALUE_STRUCT_DESC_VERSION,
  .ops = NULL,
  .members = RACE_STRUCT_MEMBERS,
  .member_count = 2,
  .size = sizeof(Eina_Future_Race_Result)
};

/** @cond local */
EINA_API const Eina_Value_Struct_Desc *EINA_PROMISE_RACE_STRUCT_DESC = &RACE_STRUCT_DESC;
/** @endcond */

static inline void
__eina_promise_value_dbg(const char *msg,
                         const Eina_Promise *p,
                         const Eina_Value v,
                         int line,
                         const char *fname)
{
   if (EINA_UNLIKELY(eina_log_domain_level_check(_promise_log_dom,
                                                 EINA_LOG_LEVEL_DBG)))
     {
        if (!v.type)
          {
             eina_log_print(_promise_log_dom, EINA_LOG_LEVEL_DBG,
                            __FILE__, fname, line, "%s: %p with no value",
                            msg, p);
          }
        else
          {
             char *str = eina_value_to_string(&v);
             eina_log_print(_promise_log_dom, EINA_LOG_LEVEL_DBG,
                            __FILE__, fname, line,
                            "%s: %p - Value Type: %s Content: %s", msg, p,
                            eina_value_type_name_get(eina_value_type_get(&v)),
                            str);
             free(str);
          }
     }
}

static Eina_Bool
_promise_setup(const Eina_Value_Type *type EINA_UNUSED, void *mem)
{
   Eina_Promise **tmem = mem;
   *tmem = NULL;
   return EINA_TRUE;
}

static Eina_Bool
_promise_flush(const Eina_Value_Type *type EINA_UNUSED, void *mem)
{
   Eina_Promise **tmem = mem;
   if (*tmem)
     {
        _eina_promise_cancel(*tmem);
        *tmem = NULL;
     }
   return EINA_TRUE;
}

static void
_promise_replace(Eina_Promise **dst, Eina_Promise * const *src)
{
   if (*src == *dst) return;
   if (*dst) _eina_promise_cancel(*dst);
   *dst = *src;
}

static Eina_Bool
_promise_vset(const Eina_Value_Type *type EINA_UNUSED, void *mem, va_list args)
{
   Eina_Promise **dst = mem;
   Eina_Promise **src = va_arg(args, Eina_Promise **);
   _promise_replace(dst, src);
   return EINA_TRUE;
}

static Eina_Bool
_promise_pset(const Eina_Value_Type *type EINA_UNUSED,
              void *mem, const void *ptr)
{
   Eina_Promise **dst = mem;
   Eina_Promise * const *src = ptr;
   _promise_replace(dst, src);
   return EINA_TRUE;
}

static Eina_Bool
_promise_pget(const Eina_Value_Type *type EINA_UNUSED,
              const void *mem, void *ptr)
{
   Eina_Promise * const *src = mem;
   Eina_Promise **dst = ptr;
   *dst = *src;
   return EINA_TRUE;
}

static Eina_Bool
_promise_convert_to(const Eina_Value_Type *type EINA_UNUSED, const Eina_Value_Type *convert, const void *type_mem, void *convert_mem)
{
   Eina_Promise * const *p = type_mem;

   if (convert == EINA_VALUE_TYPE_STRINGSHARE ||
       convert == EINA_VALUE_TYPE_STRING)
     {
        const char *other_mem;
        char buf[128];
        snprintf(buf, sizeof(buf), "Promise %p (cancel: %p, data: %p)",
                 *p, (*p)->cancel, (*p)->data);
        other_mem = buf;
        return eina_value_type_pset(convert, convert_mem, &other_mem);
     }
   return EINA_FALSE;
}

const Eina_Value_Type EINA_VALUE_TYPE_PROMISE = {
  .version = EINA_VALUE_TYPE_VERSION,
  .value_size = sizeof(Eina_Promise *),
  .name = "Eina_Promise",
  .setup = _promise_setup,
  .flush = _promise_flush,
  .copy = NULL,
  .compare = NULL,
  .convert_to = _promise_convert_to,
  .convert_from = NULL,
  .vset = _promise_vset,
  .pset = _promise_pset,
  .pget = _promise_pget
};

static Eina_Promise *
_eina_value_promise_steal(Eina_Value *value)
{
   Eina_Promise **p, *r;
   /*
     Do not use eina_value_flush()/eina_value_pset() in here,
     otherwise it would cancel the promise!
   */
   p = eina_value_memory_get(value);
   r = *p;
   *p = NULL;
   return r;
}

static Eina_Future *
_eina_future_free(Eina_Future *f)
{
   DBG("Free future %p", f);
   Eina_Future *next = f->next;
   Eina_Future *prev = f->prev;
   if (next) next->prev = NULL;
   if (prev) prev->next = NULL;
   eina_mempool_free(_future_mp, f);
   return next;
}

static void
_eina_promise_unlink(Eina_Promise *p)
{
   if (p->future)
     {
        DBG("Unliking promise %p and future %p", p, p->future);
        p->future->promise = NULL;
        p->future = NULL;
     }
}

static void
_eina_promise_link(Eina_Promise *p, Eina_Future *f)
{
   assert(f != NULL);
   if (p) p->future = f;
   f->promise = p;
   DBG("Linking future %p with promise %p", f, p);
}

static void
_eina_promise_cancel(Eina_Promise *p)
{
   DBG("Cancelling promise: %p, data: %p, future: %p", p, p->data, p->future);
   // (out of its scheduler's list before its callback runs: a cancel of that
   // scheduler from the callback must not find it again)
   _promise_untrack(p);
   _eina_promise_unlink(p);
   p->cancel((void *)p->data, p);
   _eina_promise_free(p);
}

static void
_eina_promise_value_steal_and_link(Eina_Future_Scheduler *scheduler,
                                   Eina_Value value,
                                   Eina_Future *f)
{
   Eina_Promise *p = _eina_value_promise_steal(&value);
   DBG("Promise %p stolen from value", p);
   eina_value_flush(&value);
   // In the case of continue promise, define a scheduler when steal&link
   if (!p->scheduler)
     {
        p->scheduler = scheduler;
        _promise_track(p);
     }
   if (f) _eina_promise_link(p, f);
   else _eina_promise_unlink(p);
}

static Eina_Value
_eina_future_cb_dispatch(Eina_Future *f, const Eina_Value value)
{
   Eina_Future_Cb cb = f->cb;

   // Cleaning up prev to avoid recursion. next->prev is kept on purpose:
   // the callback may cancel the next future (an object dying in its own
   // callback does), and that cancel must still see f as being dispatched
   // (see _eina_future_cancel) and must unlink the freed future from f
   // through its prev, or f would hand it back to the dispatch afterwards.
   if (f->prev) f->prev->next = NULL;

   f->cb = EINA_FUTURE_DISPATCHED;
   if (f->storage) *f->storage = NULL;

   if (EINA_UNLIKELY(eina_log_domain_level_check(_promise_log_dom, EINA_LOG_LEVEL_DBG)))
     {
        if (!value.type) DBG("Distach cb: %p, data: %p with no value", cb, f->data);
        else
          {
             char *str = eina_value_to_string(&value);
             DBG("Dispatch cb: %p, data: %p, value type: %s content: '%s'",
                 cb, f->data,
                 eina_value_type_name_get(eina_value_type_get(&value)), str);
             free(str);
          }
     }
   return cb((void *)f->data, value, f);
}

static Eina_Value
_eina_future_dispatch_internal(Eina_Future **f,
                               const Eina_Value value)
{
   Eina_Value next_value = EINA_VALUE_EMPTY;

   assert(value.type != &EINA_VALUE_TYPE_PROMISE);
   while ((*f) && (!(*f)->cb)) *f = _eina_future_free(*f);
   if (!*f)
     {
        _eina_promise_value_dbg("No future to deliver value", NULL, value);
        return value;
     }
   if ((*f)->cb == EINA_FUTURE_DISPATCHED) return value;
   next_value = _eina_future_cb_dispatch(*f, value);
   *f = _eina_future_free(*f);
   return next_value;
}

static Eina_Bool
_eina_value_is(const Eina_Value v1, const Eina_Value v2)
{
   if (v1.type != v2.type) return EINA_FALSE;
   //Both types are NULL at this point... so they are equal...
   if (!v1.type) return EINA_TRUE;
   return !memcmp(eina_value_memory_get(&v1),
                  eina_value_memory_get(&v2),
                  v1.type->value_size);
}

static void
_eina_future_dispatch(Eina_Future_Scheduler *scheduler, Eina_Future *f, Eina_Value value)
{
    Eina_Value next_value = _eina_future_dispatch_internal(&f, value);
    if (!_eina_value_is(next_value, value)) eina_value_flush(&value);
    if (!f)
      {
         if (next_value.type == &EINA_VALUE_TYPE_PROMISE)
           {
              DBG("There are no more futures, but next_value is a promise setting p->future to NULL.");
              _eina_promise_value_steal_and_link(scheduler, next_value, NULL);
           }
         else eina_value_flush(&next_value);
         return;
      }

    // Break early if finding a cb that is already dispatching
    if (f->cb == EINA_FUTURE_DISPATCHED)
      {
         eina_value_flush(&next_value);
         return;
      }
    if (next_value.type == &EINA_VALUE_TYPE_PROMISE)
      {
         if (EINA_UNLIKELY(eina_log_domain_level_check(_promise_log_dom, EINA_LOG_LEVEL_DBG)))
           {
              Eina_Promise *p = NULL;

              eina_value_pget(&next_value, &p);
              DBG("Future %p will wait for a new promise %p", f, p);
           }
         _eina_promise_value_steal_and_link(scheduler, next_value, f);
      }
    else _eina_future_dispatch(scheduler, f, next_value);
 }

static void
_scheduled_entry_cb(Eina_Future *f, Eina_Value value)
{
   EINA_SAFETY_ON_NULL_RETURN(f->scheduled_entry);
   // This function is called by the scheduler, so it has to be defined
   Eina_Future_Scheduler *scheduler = f->scheduled_entry->scheduler;

   eina_lock_take(&_pending_futures_lock);
   _pending_futures = eina_list_remove(_pending_futures, f);
   eina_lock_release(&_pending_futures_lock);
   f->scheduled_entry = NULL;
   _eina_future_dispatch(scheduler, f, value);
}

void
eina_future_schedule_entry_recall(Eina_Future_Schedule_Entry *entry)
{
   entry->scheduler->recall(entry);
}

static void
_eina_future_cancel(Eina_Future *f, int err)
{
   Eina_Value value = EINA_VALUE_EMPTY;

   DBG("Cancelling future %p, cb: %p data: %p with error: %d - msg: '%s'",
       f, f->cb, f->data, err, eina_error_msg_get(err));

   // A future whose previous one is mid-dispatch is the root of what can
   // still be cancelled.
   for (; (f->prev != NULL) && (f->prev->cb != EINA_FUTURE_DISPATCHED); f = f->prev)
     {
        assert(f->promise == NULL); /* intermediate futures shouldn't have a promise */
        assert(f->scheduled_entry == NULL); /* intermediate futures shouldn't have pending dispatch */
     }

   if (f->scheduled_entry)
     {
        eina_future_schedule_entry_recall(f->scheduled_entry);
        f->scheduled_entry = NULL;
        eina_lock_take(&_pending_futures_lock);
        _pending_futures = eina_list_remove(_pending_futures, f);
        eina_lock_release(&_pending_futures_lock);
     }

   if (f->promise)
     {
        _eina_promise_cancel(f->promise);
        f->promise = NULL;
     }

   eina_value_setup(&value, EINA_VALUE_TYPE_ERROR);
   eina_value_set(&value, err);

   while (f)
     {
        // Stop on partially dispatched future
        if (f->cb == EINA_FUTURE_DISPATCHED) break;
        if (f->cb)
          {
             Eina_Value r = _eina_future_cb_dispatch(f, value);
             if (!_eina_value_is(value, r)) eina_value_flush(&r);
          }
        f = _eina_future_free(f);
     }
   eina_value_flush(&value);
}

static void
_eina_future_schedule(Eina_Promise *p,
                      Eina_Future *f,
                      Eina_Value value)
{
   if (!p->scheduler)
     {
        ERR("Trying to resolve a continue promise during a future callback. Directly return Eina_Value instead.");
        goto err;
     }
   if (p->scheduler == &_released_scheduler)
     {
        // its scheduler went before the future was attached or the promise resolved
        _eina_future_cancel(f, ECANCELED);
        eina_value_flush(&value);
        return;
     }
   f->scheduled_entry = p->scheduler->schedule(p->scheduler,
                                               _scheduled_entry_cb,
                                               f, value);
   EINA_SAFETY_ON_NULL_GOTO(f->scheduled_entry, err);
   assert(f->scheduled_entry->scheduler != NULL);
   eina_lock_take(&_pending_futures_lock);
   _pending_futures = eina_list_append(_pending_futures, f);
   eina_lock_release(&_pending_futures_lock);
   DBG("The promise %p schedule the future %p with cb: %p and data: %p",
       p, f, f->cb, f->data);
   return;
 err:
   _eina_future_cancel(p->future, ENOMEM);
   eina_value_flush(&value);
}

static void
_eina_promise_deliver(Eina_Promise *p,
                      Eina_Value value)
{
   if (p->future)
     {
        Eina_Future *f = p->future;
        _eina_promise_unlink(p);
        if (value.type == &EINA_VALUE_TYPE_PROMISE)
          _eina_promise_value_steal_and_link(p->scheduler, value, f);
        else _eina_future_schedule(p, f, value);
     }
   else
     {
        DBG("Promise %p has no future", p);
        eina_value_flush(&value);
     }
   _eina_promise_free(p);
}

Eina_Bool
eina_promise_init(void)
{
   const char *choice = getenv("EINA_MEMPOOL");
   if ((!choice) || (!choice[0])) choice = "chained_mempool";

   RACE_STRUCT_MEMBERS[0].type = EINA_VALUE_TYPE_VALUE;
   RACE_STRUCT_MEMBERS[1].type = EINA_VALUE_TYPE_UINT;

   _promise_log_dom = eina_log_domain_register("eina_promise", EINA_COLOR_CYAN);
   if (_promise_log_dom < 0)
     {
        EINA_LOG_ERR("Could not creae the Eina_Promise domain");
        return EINA_FALSE;
     }

   //FIXME: Is 512 too high?
   _promise_mp = eina_mempool_add(choice, "Eina_Promise",
                                  NULL, sizeof(Eina_Promise), 512);
   EINA_SAFETY_ON_NULL_GOTO(_promise_mp, err_promise);

   _future_mp = eina_mempool_add(choice, "Eina_Future",
                                 NULL, sizeof(Eina_Future), 512);
   EINA_SAFETY_ON_NULL_GOTO(_future_mp, err_future);

   eina_lock_recursive_new(&_pending_futures_lock);
   // (no tracking if this fails: promises work as they did)
   if (eina_spinlock_new(&_promise_track_lock))
     {
        _promise_tracks = eina_hash_pointer_new(NULL);
        if (!_promise_tracks) eina_spinlock_free(&_promise_track_lock);
     }

   _promise_fork_participant = eina_fork_participant_add(_eina_fork_group_misc,
                                                         _promise_fork_prepare,
                                                         _promise_fork_parent,
                                                         _promise_fork_child,
                                                         NULL);
   EINA_SAFETY_ON_NULL_GOTO(_promise_fork_participant, err_participant);

   return EINA_TRUE;

 err_participant:
   if (_promise_tracks)
     {
        eina_hash_free(_promise_tracks);
        _promise_tracks = NULL;
        eina_spinlock_free(&_promise_track_lock);
     }
   eina_lock_free(&_pending_futures_lock);
   eina_mempool_del(_future_mp);
   _future_mp = NULL;
 err_future:
   eina_mempool_del(_promise_mp);
   _promise_mp = NULL;
 err_promise:
   eina_log_domain_unregister(_promise_log_dom);
   _promise_log_dom = -1;
   return EINA_FALSE;
}

EINA_API void
__eina_promise_cancel_all(void)
{
   eina_lock_take(&_pending_futures_lock);
   while (_pending_futures)
     _eina_future_cancel(_pending_futures->data, ECANCELED);
   eina_lock_release(&_pending_futures_lock);
}

EINA_API unsigned int
__eina_promise_scheduler_cancel(Eina_Future_Scheduler *scheduler)
{
   unsigned int count = 0;

   EINA_SAFETY_ON_NULL_RETURN_VAL(scheduler, 0);
   if (!_promise_tracks) return 0;

   // Each promise leaves the list under the lock, then is handled with none
   // held: its callbacks, and those of its futures, run free (a cancel callback
   // may free other promises, or ask for this scheduler again). This is not
   // thread safe against a thread that resolves one of these promises at the
   // same time (the promise is read and written without a lock once it left the
   // list); what it does is not to hold the lock of the futures, which such a
   // thread, resolving a promise of another scheduler, takes.
   for (;;)
     {
        Promise_Track *t;
        Eina_Promise *p = NULL;

        eina_spinlock_take(&_promise_track_lock);
        t = _promise_track_find(scheduler);
        if (t && t->promises)
          {
             p = EINA_INLIST_CONTAINER_GET(t->promises, Eina_Promise);
             t->promises = eina_inlist_remove(t->promises, EINA_INLIST_GET(p));
             p->tracked = EINA_FALSE;
          }
        else if (t)
          {
             // nothing left, and the scheduler is going: its track goes too
             eina_hash_del(_promise_tracks, &scheduler, t);
             if (_promise_track_last == t)
               {
                  _promise_track_last = NULL;
                  _promise_track_last_scheduler = NULL;
               }
             free(t);
          }
        eina_spinlock_release(&_promise_track_lock);
        if (!p) break;

        count++;
        if (p->future)
          {
             // As eina_future_cancel() does: the owner is told (and, by the
             // contract of the cancel callback, lets go of the promise), the
             // promise is freed, then the chain is told. Nothing is kept: a
             // program that makes promises for objects that die would grow.
             Eina_Future *f = p->future;

             _eina_promise_unlink(p);
             p->cancel((void *)p->data, p);
             eina_mempool_free(_promise_mp, p);
             _eina_future_cancel(f, ECANCELED);
          }
        else
          {
             // No future: its owner was not told and may resolve it later (it
             // may also sit in a PROMISE value). It is kept, with the scheduler
             // of the ones that went, listed under it so that Eina frees what is
             // never resolved when it shuts down. If it cannot be listed (no
             // memory) it stays unlisted and leaks if it is never resolved:
             // freeing it would leave its owner a dangling promise.
             p->scheduler = &_released_scheduler;
             _promise_track(p);
          }
     }
   return count;
}

EINA_API void
__eina_promise_cancel_data(void *data)
{
   Eina_List *del = NULL, *l;
   Eina_Future *f;

   eina_lock_take(&_pending_futures_lock);
   EINA_LIST_FOREACH(_pending_futures, l, f)
     {
        if (f->data == data)
          {
             del = eina_list_append(del, f);
          }
     }
   EINA_LIST_FREE(del, f)
     {
        _eina_future_cancel(f, ECANCELED);
     }
   eina_lock_release(&_pending_futures_lock);
}

Eina_Bool
eina_promise_shutdown(void)
{
   eina_fork_participant_del(_promise_fork_participant);
   _promise_fork_participant = NULL;
   __eina_promise_cancel_all();
   if (_promise_tracks)
     {
        Eina_Iterator *it;
        Eina_Future_Scheduler *released = &_released_scheduler;
        Promise_Track *rt = eina_hash_find(_promise_tracks, &released);

        // the promises that were taken from schedulers that went, and that
        // their owners never resolved
        while (rt && rt->promises)
          {
             Eina_Promise *p = EINA_INLIST_CONTAINER_GET(rt->promises, Eina_Promise);

             rt->promises = eina_inlist_remove(rt->promises, EINA_INLIST_GET(p));
             eina_mempool_free(_promise_mp, p);
          }
        it = eina_hash_iterator_data_new(_promise_tracks);
        Promise_Track *t;

        EINA_ITERATOR_FOREACH(it, t)
          {
             free(t);
          }
        eina_iterator_free(it);
        eina_hash_free(_promise_tracks);
        _promise_tracks = NULL;
        _promise_track_last = NULL;
        _promise_track_last_scheduler = NULL;
        eina_spinlock_free(&_promise_track_lock);
     }
   eina_lock_free(&_pending_futures_lock);
   eina_mempool_del(_future_mp);
   eina_mempool_del(_promise_mp);
   eina_log_domain_unregister(_promise_log_dom);
   _promise_log_dom = -1;
   _promise_mp = NULL;
   _future_mp = NULL;
   return EINA_TRUE;
}

EINA_API Eina_Value
eina_promise_as_value(Eina_Promise *p)
{
   Eina_Value v = EINA_VALUE_EMPTY;
   Eina_Bool r;
   EINA_PROMISE_CHECK_RETURN_VAL(p, v);
   r = eina_value_setup(&v, &EINA_VALUE_TYPE_PROMISE);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_setup);
   r = eina_value_pset(&v, &p);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_pset);
   DBG("Created value from promise %p", p);
   return v;

 err_pset:
   eina_value_flush(&v);
   memset(&v, 0, sizeof(Eina_Value));
 err_setup:
   if (p->future) _eina_future_cancel(p->future, ENOMEM);
   else _eina_promise_cancel(p);
   return v;
}

static void
_eina_promise_clean_dispatch(Eina_Promise *p, Eina_Value v)
{
   Eina_Future *f = p->future;

   if (f)
     {
        _eina_promise_value_dbg("Clean contenxt - Resolving promise", p, v);
        _eina_promise_unlink(p);
        // This function is called on a promise created with a scheduler, not a continue one.
        _eina_future_dispatch(p->scheduler, f, v);
     }
   else
     {
        // Nobody is going to flush this value if we don't
        eina_value_flush(&v);
     }
   _eina_promise_free(p);
}

/* The two sides of eina_future_as_value, and what one knows about the other.
 *
 * The promise below stands between a future that is still running and a chain
 * that is waiting for it. Either can end first, and each has to be able to
 * tell. The link is this box rather than the promise itself, because a
 * promise does not survive being dispatched or cancelled -- which is what the
 * documentation of Eina_Promise_Cancel_Cb says to do about exactly this:
 * hold the promise behind a pointer the cancel callback clears and the
 * resolution checks.
 */
typedef struct _Eina_Future_Proxy_Link Eina_Future_Proxy_Link;
struct _Eina_Future_Proxy_Link
{
   Eina_Promise *promise;
};

static void
_future_proxy_cancel(void *data, const Eina_Promise *dead EINA_UNUSED)
{
   Eina_Future_Proxy_Link *link = data;

   /* The waiting chain gave up and the promise went with it. The future on
      the other side is still running and will come back here; finding this
      empty is how it learns there is nobody left to answer. */
   link->promise = NULL;
}

static Eina_Value
_future_proxy(void *data, const Eina_Value v,
              const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Future_Proxy_Link *link = data;
   Eina_Value copy = EINA_VALUE_EMPTY;

   /* Called exactly once, whether the future was answered or cancelled, and
      it owns the link: Eina_Future_Desc carries no free callback, so a
      callback's data is the callback's to release. */

   // Nobody is waiting on this any more.
   if (!link->promise)
     {
        free(link);
        return v;
     }

   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR)
     {
        Eina_Error err = 0;

        /* Pass the failure on. Returning it here instead would leave the
           waiting chain waiting for a value that is never coming, and the
           promise it is waiting on never freed. */
        eina_value_get(&v, &err);
        eina_value_setup(&copy, EINA_VALUE_TYPE_ERROR);
        eina_value_set(&copy, err);

        _eina_promise_clean_dispatch(link->promise, copy);
        free(link);
        return v;
     }

   //We're in a safe context (from mainloop), so we can avoid scheduling a new dispatch
   if (!v.type || !memcmp(&v, &copy, sizeof (Eina_Value))) copy = v;
   else if (!eina_value_copy(&v, &copy))
     {
        ERR("Value cannot be copied - unusable with Eina_Future: %p (%s)", v.type, v.type->name);
        eina_value_setup(&copy, EINA_VALUE_TYPE_ERROR);
        eina_value_set(&copy, ENOTSUP);
     }
   _eina_promise_clean_dispatch(link->promise, copy);
   free(link);
   return v;
}

static void
_dummy_cancel(void *data EINA_UNUSED, const Eina_Promise *dead_ptr EINA_UNUSED)
{
}

static Eina_Future_Scheduler *
_scheduler_get(Eina_Future *f)
{
   do
     {
        if (f->promise) return f->promise->scheduler;
        else if (f->scheduled_entry) return f->scheduled_entry->scheduler;
	f = f->prev;
     }
   while (f);
   assert(EINA_FALSE && "no scheduler for future!");
   return NULL;
}

EINA_API Eina_Value
eina_future_as_value(Eina_Future *f)
{
   Eina_Value v = EINA_VALUE_EMPTY;
   Eina_Future_Proxy_Link *link;
   Eina_Promise *p;
   Eina_Future *r_future;

   EINA_FUTURE_CHECK_RETURN_VAL(f, v);

   link = calloc(1, sizeof (Eina_Future_Proxy_Link));
   EINA_SAFETY_ON_NULL_GOTO(link, err_promise);

   p = eina_promise_new(_scheduler_get(f), _future_proxy_cancel, link);
   if (!p)
     {
        free(link);
        goto err_promise;
     }
   link->promise = p;
   r_future = eina_future_then(f, _future_proxy, link);
   //If eina_future_then() fails f will be cancelled
   EINA_SAFETY_ON_NULL_GOTO(r_future, err_future);

   v = eina_promise_as_value(p);
   if (v.type == &EINA_VALUE_TYPE_PROMISE)
     {
        DBG("Creating future proxy for future: %p - promise %p", f, p);
        return v;
     }

   //The promise was freed by eina_promise_as_value()
   ERR("Could not create a Eina_Value for future %p", f);
   //The promise is gone, so there is nothing left for the proxy to answer.
   link->promise = NULL;
   //Futures will be unlinked
   _eina_future_free(r_future);
   _eina_future_cancel(f, ENOMEM);
   return v;

 err_future:
   /*
     Do not cancel the _eina_future_cancel(f,..) here, it
     was already canceled by eina_future_then().
   */
   //Cancelling clears the link; nothing is attached to free it, so do it here.
   _eina_promise_cancel(p);
   free(link);
   return v;

 err_promise:
   _eina_future_cancel(f, ENOMEM);
   return v;
}

EINA_API Eina_Promise *
eina_promise_new(Eina_Future_Scheduler *scheduler,
                 Eina_Promise_Cancel_Cb cancel_cb, const void *data)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(cancel_cb, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(scheduler, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(scheduler->schedule, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(scheduler->recall, NULL);

   Eina_Promise *p = eina_mempool_calloc(_promise_mp, sizeof(Eina_Promise));
   EINA_SAFETY_ON_NULL_RETURN_VAL(p, NULL);
   p->cancel = cancel_cb;
   p->data = data;
   p->scheduler = scheduler;
   _promise_track(p);
   DBG("Creating new promise - Promise:%p, cb: %p, data:%p", p,
       p->cancel, p->data);
   return p;
}

EINA_API Eina_Promise *
eina_promise_continue_new(const Eina_Future *dead_future,
                          Eina_Promise_Cancel_Cb cancel_cb, const void *data)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(cancel_cb, NULL);
   EINA_SAFETY_ON_NULL_RETURN_VAL(dead_future, NULL);
   EINA_SAFETY_ON_TRUE_RETURN_VAL(dead_future->scheduled_entry != NULL, NULL);
   EINA_SAFETY_ON_TRUE_RETURN_VAL(dead_future->promise != NULL, NULL);

   Eina_Promise *p = eina_mempool_calloc(_promise_mp, sizeof(Eina_Promise));
   EINA_SAFETY_ON_NULL_RETURN_VAL(p, NULL);
   p->cancel = cancel_cb;
   p->data = data;
   p->scheduler = NULL;
   DBG("Creating continuing new promise - Promise:%p, cb: %p, data:%p", p,
       p->cancel, p->data);
   return p;
}

EINA_API void
eina_future_cancel(Eina_Future *f)
{
   EINA_FUTURE_CHECK_RETURN(f);
   _eina_future_cancel(f, ECANCELED);
}

EINA_API void
eina_promise_resolve(Eina_Promise *p, Eina_Value value)
{
   EINA_PROMISE_CHECK_GOTO(p, err);
   _eina_promise_value_dbg("Resolve promise", p, value);
   _eina_promise_deliver(p, value);
   return;
 err:
   eina_value_flush(&value);
}

EINA_API void
eina_promise_reject(Eina_Promise *p, Eina_Error err)
{
   Eina_Value value;
   Eina_Bool r;

   EINA_PROMISE_CHECK_RETURN(p);
   r = eina_value_setup(&value, EINA_VALUE_TYPE_ERROR);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_setup);
   r = eina_value_set(&value, err);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_set);
   DBG("Reject promise %p - Error msg: '%s' - Error code: %d", p,
       eina_error_msg_get(err), err);
   _eina_promise_deliver(p, value);
   return;

 err_set:
   eina_value_flush(&value);
 err_setup:
   if (p->future) _eina_future_cancel(p->future, ENOMEM);
   else _eina_promise_cancel(p);
}

static void
_fake_future_dispatch(const Eina_Future_Desc desc, int err)
{
   /*
     This function is used to dispatch the Eina_Future_Cb in case,
     the future creation fails. By calling the Eina_Future_Cb
     the user has a chance to free allocated resources.
    */
   Eina_Value v, r;

   if (desc.storage) *desc.storage = NULL;
   if (!desc.cb) return;
   eina_value_setup(&v, EINA_VALUE_TYPE_ERROR);
   eina_value_set(&v, err);
   //Since the future was not created the dead_ptr is NULL.
   r = desc.cb((void *)desc.data, v, NULL);
   eina_value_flush(&r);
   eina_value_flush(&v);
}

static Eina_Future *
_eina_future_new(Eina_Promise *p, const Eina_Future_Desc desc)
{
   Eina_Future *f;

   f = eina_mempool_calloc(_future_mp, sizeof(Eina_Future));
   EINA_SAFETY_ON_NULL_GOTO(f, err_future);
   _eina_promise_link(p, f);
   f->cb = desc.cb;
   f->data = desc.data;
   if (desc.storage)
     {
        *desc.storage = f;
        f->storage = desc.storage;
     }
   DBG("Creating new future - Promise:%p, Future:%p, cb: %p, data: %p ",
       p, f, f->cb, f->data);
   return f;

 err_future:
   _fake_future_dispatch(desc, ENOMEM);
   if (p) _eina_promise_cancel(p);
   return NULL;
}

EINA_API Eina_Future *
eina_future_new(Eina_Promise *p)
{
   static const Eina_Future_Desc desc = {
     .cb = NULL,
     .data = NULL
   };

   EINA_PROMISE_CHECK_RETURN_VAL(p, NULL);
   EINA_SAFETY_ON_TRUE_GOTO(p->future != NULL, err_has_future);

   return _eina_future_new(p, desc);

 err_has_future:
   //_eina_future_cancel() will also cancel the promise
   _eina_future_cancel(p->future, EINVAL);
   return NULL;
}

static Eina_Future *
_eina_future_then(Eina_Future *prev, const Eina_Future_Desc desc)
{
   Eina_Future *next = _eina_future_new(NULL, desc);
   EINA_SAFETY_ON_NULL_GOTO(next, err_next);
   next->prev = prev;
   prev->next = next;
   DBG("Linking futures - Prev:%p Next:%p", prev, next);
   return next;

 err_next:
   //_fake_future_dispatch() already called by _eina_future_new()
   _eina_future_cancel(prev, ENOMEM);
   return NULL;
}

EINA_API Eina_Future *
eina_future_resolved(Eina_Future_Scheduler *scheduler, Eina_Value value)
{
   Eina_Promise *p;
   Eina_Future *f;

   EINA_SAFETY_ON_NULL_GOTO(scheduler, error);

   p = eina_promise_new(scheduler, _dummy_cancel, NULL);
   EINA_SAFETY_ON_NULL_GOTO(p, error);

   f = eina_future_new(p);
   EINA_SAFETY_ON_NULL_GOTO(f, error);

   eina_promise_resolve(p, value);
   return f;

 error:
   eina_value_flush(&value);
   return NULL;
}

EINA_API Eina_Future *
eina_future_rejected(Eina_Future_Scheduler *scheduler, Eina_Error err)
{
   Eina_Promise *p;
   Eina_Future *f;

   EINA_SAFETY_ON_NULL_GOTO(scheduler, error);

   p = eina_promise_new(scheduler, _dummy_cancel, NULL);
   EINA_SAFETY_ON_NULL_GOTO(p, error);

   f = eina_future_new(p);
   EINA_SAFETY_ON_NULL_GOTO(f, error);

   eina_promise_reject(p, err);
   return f;

 error:
   return NULL;
}

EINA_API Eina_Future *
eina_future_then_from_desc(Eina_Future *prev, const Eina_Future_Desc desc)
{
   EINA_FUTURE_CHECK_GOTO(prev, err_future);
   EINA_SAFETY_ON_TRUE_GOTO(prev->next != NULL, err_next);
   return _eina_future_then(prev, desc);

 err_next:
   _eina_future_cancel(prev->next, EINVAL);
 err_future:
   _fake_future_dispatch(desc, EINVAL);
   return NULL;
}

EINA_API Eina_Future *
eina_future_chain_array(Eina_Future *prev, const Eina_Future_Desc descs[])
{
   Eina_Future *f = prev;
   ssize_t i = -1;
   int err = EINVAL;

   EINA_FUTURE_CHECK_GOTO(prev, err_prev);
   EINA_SAFETY_ON_TRUE_GOTO(prev->next != NULL, err_next);

   err = ENOMEM;
   for (i = 0; descs[i].cb; i++)
     {
        f = _eina_future_then(f, descs[i]);
        /*
          If _eina_future_then() fails the whole chain will be cancelled by it.
          All we need to do is free the remaining descs..
        */
        EINA_SAFETY_ON_NULL_GOTO(f, err_prev);
     }

   return f;

 err_next:
   _eina_future_cancel(f, err);
 err_prev:
   /*
     If i > 0 we'll start to dispatch fake futures
     at i + 1, since the descs[i] was already freed
     by _eina_future_then()
    */
   for (i = i + 1; descs[i].cb; i++)
     _fake_future_dispatch(descs[i], err);
   return NULL;
}

EINA_API Eina_Future *
eina_future_chain_easy_array(Eina_Future *prev, const Eina_Future_Cb_Easy_Desc descs[])
{
   size_t i = -1;
   Eina_Future *f = prev;
   int err = EINVAL;

   EINA_FUTURE_CHECK_GOTO(prev, err_prev);
   EINA_SAFETY_ON_TRUE_GOTO(prev->next != NULL, err_next);

   err = ENOMEM;
   for (i = 0; descs[i].success || descs[i].error || descs[i].free || descs[i].success_type; i++)
     {
        Eina_Future_Desc fdesc = eina_future_cb_easy_from_desc(descs[i]);
        f = _eina_future_then(f, fdesc);
        EINA_SAFETY_ON_NULL_GOTO(f, err_prev);
     }

   return f;

 err_next:
   _eina_future_cancel(f, err);
 err_prev:
   /*
     If i > 0 we'll start to dispatch fake futures
     at i + 1, since the descs[i] was already freed
     by _eina_future_then()
    */
   for (i = i + 1; descs[i].error || descs[i].free; i++)
     {
        if (descs[i].error)
          {
             Eina_Value v = descs[i].error((void *)descs[i].data, err);
             eina_value_flush(&v);
          }
        if (descs[i].free) descs[i].free((void *)descs[i].data, NULL);
     }
   return NULL;
}

static Eina_Value
_eina_future_cb_console(void *data,
                        const Eina_Value value,
                        const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Future_Cb_Console_Desc *c = data;
   const char *prefix = c ? c->prefix : NULL;
   const char *suffix = c ? c->suffix : NULL;
   const char *content = "no value";
   char *str = NULL;

   if (value.type)
     {
        str = eina_value_to_string(&value);
        content = str;
     }

   if (!prefix) prefix = "";
   if (!suffix) suffix = "\n";
   printf("%s%s%s", prefix, content, suffix);
   free(str);
   if (c) {
      free((void *)c->prefix);
      free((void *)c->suffix);
      free(c);
   }
   return value;
}

EINA_API Eina_Future_Desc
eina_future_cb_console_from_desc(const Eina_Future_Cb_Console_Desc desc)
{
   Eina_Future_Cb_Console_Desc *c;
   Eina_Future_Desc fdesc = {
     .cb = _eina_future_cb_console,
     .data = NULL
   };

   if (desc.prefix || desc.suffix) {
      fdesc.data = c = calloc(1, sizeof(Eina_Future_Cb_Console_Desc));
      EINA_SAFETY_ON_NULL_GOTO(c, exit);
      c->prefix = desc.prefix ? strdup(desc.prefix) : NULL;
      c->suffix = desc.suffix ? strdup(desc.suffix) : NULL;
   }
 exit:
   return fdesc;
}

static Eina_Value
_eina_future_cb_convert_to(void *data, const Eina_Value src,
                           const Eina_Future *dead_future EINA_UNUSED)
{
    const Eina_Value_Type *type = data;
    Eina_Value dst = EINA_VALUE_EMPTY;

    if (!type)
      {
         DBG("Trying to convert type '%s' to a NULL type - Ignoring (pass thru)",
             src.type->name);
         return src; // pass thru
      }

    if (!eina_value_setup(&dst, type))
      {
         ERR("Could not setup an Eina_Value with type named: '%s'", type->name);
         eina_value_setup(&dst, EINA_VALUE_TYPE_ERROR);
         eina_value_set(&dst, ENOMEM);
      }
    else if (src.type && !eina_value_convert(&src, &dst))
      {
         //Clean the type
         ERR("Could not convert the Eina_Value type %s to %s",
             src.type->name, dst.type->name);
         eina_value_flush(&dst);
         eina_value_setup(&dst, EINA_VALUE_TYPE_ERROR);
         eina_value_set(&dst, ENOTSUP);
      }// otherwise leave initial value for empty

    return dst;
}

EINA_API Eina_Future_Desc
eina_future_cb_convert_to(const Eina_Value_Type *type)
{
   return (Eina_Future_Desc){.cb = _eina_future_cb_convert_to, .data = type};
}

static Eina_Value
_eina_future_cb_easy(void *data, const Eina_Value value,
                     const Eina_Future *dead_future)
{
    Eina_Future_Cb_Easy_Desc *d = data;
    Eina_Value ret = EINA_VALUE_EMPTY;
    if (!d)
      {
         if (eina_value_setup(&ret, EINA_VALUE_TYPE_ERROR)) eina_value_set(&ret, ENOMEM);
         return ret;
      }
    EASY_FUTURE_DISPATCH(ret, value, dead_future, d, (void*)d->data);
    free(d);
    return ret;
}

EINA_API Eina_Future_Desc
eina_future_cb_easy_from_desc(const Eina_Future_Cb_Easy_Desc desc)
{
   Eina_Future_Cb_Easy_Desc *d = calloc(1, sizeof(Eina_Future_Cb_Easy_Desc));
   EINA_SAFETY_ON_NULL_GOTO(d, end);
   *d = desc;
 end:
   return (Eina_Future_Desc){ .cb = _eina_future_cb_easy, .data = d };
}

typedef struct _Base_Ctx {
   Eina_Promise *promise;
   Eina_Future **futures;
   unsigned int futures_len;
   Eina_Bool cancelled : 1;
} Base_Ctx;

typedef struct _All_Promise_Ctx {
   Base_Ctx base;
   Eina_Value values;
   unsigned int processed;
} All_Promise_Ctx;

typedef struct _Race_Promise_Ctx {
   Base_Ctx base;
   Eina_Bool dispatching;
} Race_Promise_Ctx;

static void
_base_ctx_clean(Base_Ctx *ctx)
{
   unsigned int i;
   for (i = 0; i < ctx->futures_len; i++)
     if (ctx->futures[i]) _eina_future_cancel(ctx->futures[i], ECANCELED);
   free(ctx->futures);
}

static void
_all_promise_ctx_free(All_Promise_Ctx *ctx)
{
   DBG("Cleaning base_ctx for %p", ctx);
   _base_ctx_clean(&ctx->base);
   eina_value_flush(&ctx->values);
   free(ctx);
}

static void
_all_promise_cancel(void *data, const Eina_Promise *dead EINA_UNUSED)
{
   All_Promise_Ctx *ctx = data;

   ctx->base.cancelled = 1;
   _all_promise_ctx_free(ctx);
}

static void
_race_promise_ctx_free(Race_Promise_Ctx *ctx)
{
   DBG("Cleaning base_ctx for %p", ctx);
   _base_ctx_clean(&ctx->base);
   free(ctx);
}

static void
_race_promise_cancel(void *data, const Eina_Promise *dead EINA_UNUSED)
{
   Race_Promise_Ctx *ctx = data;

   ctx->base.cancelled = 1;
   _race_promise_ctx_free(data);
}

static Eina_Bool
_future_unset(Base_Ctx *ctx, unsigned int *pos, const Eina_Future *dead_ptr)
{
   unsigned int i;

   for (i = 0; i < ctx->futures_len; i++)
     {
        if (ctx->futures[i] == dead_ptr)
          {
             ctx->futures[i] = NULL;
             *pos = i;
             return EINA_TRUE;
          }
     }
   return EINA_FALSE;
}

static Eina_Value
_race_then_cb(void *data, const Eina_Value v,
              const Eina_Future *dead_ptr)
{
   Race_Promise_Ctx *ctx = data;
   Eina_Promise *p = ctx->base.promise;
   Eina_Bool found, r;
   Eina_Value result;
   unsigned int i = 0;

   //This is not allowed!
   assert(v.type != &EINA_VALUE_TYPE_PROMISE);
   found = _future_unset(&ctx->base, &i, dead_ptr);
   assert(found); (void) found;

   if (ctx->dispatching) return EINA_VALUE_EMPTY;
   ctx->dispatching = EINA_TRUE;

   /* The race promise itself is being cancelled, which is what cancelled
    * this future: the canceller frees the promise, so it must not be
    * dispatched here as well. */
   if (ctx->base.cancelled) return v;

   //By freeing the race_ctx all the other futures will be cancelled.
   if (!ctx->base.cancelled)
     _race_promise_ctx_free(ctx);

   r = eina_value_struct_setup(&result, &RACE_STRUCT_DESC);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_setup);
   r = eina_value_struct_set(&result, "value", v);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_set);
   r = eina_value_struct_set(&result, "index", i);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_set);
   //We're in a safe context (from mainloop), so we can avoid scheduling a new dispatch
   _eina_promise_clean_dispatch(p, result);
   return v;

 err_set:
   eina_value_flush(&result);
 err_setup:
   eina_value_setup(&result, EINA_VALUE_TYPE_ERROR);
   eina_value_set(&result, ENOMEM);
   _eina_promise_clean_dispatch(p, result);
   return v;
}

static Eina_Value
_all_then_cb(void *data, const Eina_Value v,
             const Eina_Future *dead_ptr)
{
   All_Promise_Ctx *ctx = data;
   unsigned int i = 0;
   Eina_Bool found;

   //This is not allowed!
   assert(v.type != &EINA_VALUE_TYPE_PROMISE);

   found = _future_unset(&ctx->base, &i, dead_ptr);
   assert(found); (void) found;

   ctx->processed++;
   eina_value_array_set(&ctx->values, i, v);
   /* The all promise itself is being cancelled, which is what cancelled
    * this future: the canceller frees the promise and the context, so the
    * promise must not be dispatched here as well. */
   if (ctx->base.cancelled) return v;
   if (ctx->processed == ctx->base.futures_len)
     {
        //We're in a safe context (from mainloop), so we can avoid scheduling a new dispatch
        _eina_promise_clean_dispatch(ctx->base.promise, ctx->values);
        ctx->values = EINA_VALUE_EMPTY; /* flushed in _eina_promise_clean_dispatch() */
        if (!ctx->base.cancelled)
          _all_promise_ctx_free(ctx);
     }
   return v;
}

static void
_future_array_cancel(Eina_Future *array[])
{
   size_t i;
   for (i = 0; array[i]; i++) _eina_future_cancel(array[i], ENOMEM);
}

static Eina_Bool
promise_proxy_of_future_array_create(Eina_Future *array[],
                                     Base_Ctx *ctx,
                                     Eina_Promise_Cancel_Cb cancel_cb,
                                     Eina_Future_Cb future_cb)
{
   unsigned int i;

   //Count how many futures...
   for (i = 0; array[i] != EINA_FUTURE_SENTINEL; i++)
     //NULL futures are not allowed.
     EINA_SAFETY_ON_NULL_RETURN_VAL(array[i], EINA_FALSE);

   EINA_SAFETY_ON_FALSE_RETURN_VAL(i > 0, EINA_FALSE);

   ctx->promise = eina_promise_new(_scheduler_get(array[0]), cancel_cb, ctx);
   EINA_SAFETY_ON_NULL_RETURN_VAL(ctx->promise, EINA_FALSE);

   ctx->futures_len = i;
   ctx->futures = calloc(ctx->futures_len, sizeof(Eina_Future *));
   EINA_SAFETY_ON_NULL_GOTO(ctx->futures, err_futures);

   for (i = 0; i < ctx->futures_len; i++)
     {
        ctx->futures[i] = eina_future_then(array[i], future_cb, ctx, NULL);
        //Futures will be cancelled by the caller...
        EINA_SAFETY_ON_NULL_GOTO(ctx->futures[i], err_then);
     }
   return EINA_TRUE;

 err_then:
   //This will also unlink the prev future...
   while (i >= 1) _eina_future_free(ctx->futures[--i]);
   free(ctx->futures);
   ctx->futures = NULL;
 err_futures:
   ctx->futures_len = 0;
   _eina_promise_free(ctx->promise);
   ctx->promise = NULL;
   return EINA_FALSE;
}

EINA_API Eina_Promise *
eina_promise_all_iterator(Eina_Iterator *it)
{
   All_Promise_Ctx *ctx;
   Eina_Future *f;
   unsigned int i = 1;
   Eina_Bool r;

   EINA_SAFETY_ON_NULL_RETURN_VAL(it, NULL);
   ctx = calloc(1, sizeof(All_Promise_Ctx));
   EINA_SAFETY_ON_NULL_GOTO(ctx, err_ctx);
   r = eina_value_array_setup(&ctx->values, EINA_VALUE_TYPE_VALUE, 0);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_array);
   r = eina_iterator_next(it, (void**) &f);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_values);

   ctx->base.promise = eina_promise_new(_scheduler_get(f), _all_promise_cancel, ctx);
   EINA_SAFETY_ON_NULL_GOTO(ctx->base.promise, err_values);

   ctx->base.futures_len = 1;
   ctx->base.futures = calloc(1, sizeof (Eina_Future *));
   EINA_SAFETY_ON_NULL_GOTO(ctx->base.futures, err_futures);

   ctx->base.futures[0] = eina_future_then(f, _all_then_cb, ctx, NULL);

   EINA_ITERATOR_FOREACH(it, f)
     {
        Eina_Future **tmp;

        ctx->base.futures_len++;
        tmp = realloc(ctx->base.futures, ctx->base.futures_len * sizeof (Eina_Future *));

        EINA_SAFETY_ON_NULL_GOTO(tmp, err_futures);
        ctx->base.futures = tmp;
        ctx->base.futures[i] = eina_future_then(f, _all_then_cb, ctx, NULL);
        EINA_SAFETY_ON_NULL_GOTO(ctx->base.futures[i++], err_futures);
     }

   for (i = 0; i < ctx->base.futures_len; i++)
     {
        Eina_Value v = { 0 };
        //Stub values...
        r = eina_value_setup(&v, EINA_VALUE_TYPE_INT);
        EINA_SAFETY_ON_FALSE_GOTO(r, err_futures);
        r = eina_value_array_append(&ctx->values, v);
        eina_value_flush(&v);
        EINA_SAFETY_ON_FALSE_GOTO(r, err_futures);
     }
   eina_iterator_free(it);
   return ctx->base.promise;

 err_futures:
   while (i >= 1) _eina_future_free(ctx->base.futures[--i]);
   free(ctx->base.futures);
   ctx->base.futures = NULL;

   _eina_promise_free(ctx->base.promise);
 err_values:
   eina_value_flush(&ctx->values);
 err_array:
   free(ctx);
 err_ctx:
   eina_iterator_free(it);
   return NULL;
}

EINA_API Eina_Promise *
eina_promise_all_array(Eina_Future *array[])
{
   All_Promise_Ctx *ctx;
   unsigned int i;
   Eina_Bool r;

   EINA_SAFETY_ON_NULL_RETURN_VAL(array, NULL);
   ctx = calloc(1, sizeof(All_Promise_Ctx));
   EINA_SAFETY_ON_NULL_GOTO(ctx, err_ctx);
   r = eina_value_array_setup(&ctx->values, EINA_VALUE_TYPE_VALUE, 0);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_array);
   r = promise_proxy_of_future_array_create(array, &ctx->base,
                                            _all_promise_cancel, _all_then_cb);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_promise);

   for (i = 0; i < ctx->base.futures_len; i++)
     {
        Eina_Value v = { 0 };

        //Stub values...
        r = eina_value_setup(&v, EINA_VALUE_TYPE_INT);
        EINA_SAFETY_ON_FALSE_GOTO(r, err_stub);
        r = eina_value_array_append(&ctx->values, v);
        eina_value_flush(&v);
        EINA_SAFETY_ON_FALSE_GOTO(r, err_stub);
     }

   return ctx->base.promise;

 err_stub:
   for (i = 0; i < ctx->base.futures_len; i++) _eina_future_free(ctx->base.futures[i]);
   free(ctx->base.futures);
   _eina_promise_free(ctx->base.promise);
 err_promise:
   eina_value_flush(&ctx->values);
 err_array:
   free(ctx);
 err_ctx:
   _future_array_cancel(array);
   return NULL;
}

EINA_API Eina_Promise *
eina_promise_race_array(Eina_Future *array[])
{
   Race_Promise_Ctx *ctx;
   Eina_Bool r;

   EINA_SAFETY_ON_NULL_RETURN_VAL(array, NULL);
   ctx = calloc(1, sizeof(Race_Promise_Ctx));
   EINA_SAFETY_ON_NULL_GOTO(ctx, err_ctx);
   r = promise_proxy_of_future_array_create(array, &ctx->base,
                                            _race_promise_cancel,
                                            _race_then_cb);
   EINA_SAFETY_ON_FALSE_GOTO(r, err_promise);

   return ctx->base.promise;

 err_promise:
   free(ctx);
 err_ctx:
   _future_array_cancel(array);
   return NULL;
}

static Eina_Value
_eina_future_cb_ignore_error(void *data, const Eina_Value value,
                             const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Error expected_err = (Eina_Error)(intptr_t)data;

   if (value.type == EINA_VALUE_TYPE_ERROR)
     {
        Eina_Error err;

        if (!eina_value_get(&value, &err))
          return EINA_VALUE_EMPTY;
        if ((!expected_err) || (expected_err == err))
          {
             DBG("ignored error %d (%s)", err, eina_error_msg_get(err));
             return EINA_VALUE_EMPTY;
          }
     }
   return value;
}

EINA_API Eina_Future_Desc
eina_future_cb_ignore_error(Eina_Error err)
{
   return (Eina_Future_Desc){ _eina_future_cb_ignore_error, (void*)(uintptr_t)err, NULL };
}

EINA_API void
eina_future_desc_flush(Eina_Future_Desc *desc)
{
   if (!desc) return;
   _fake_future_dispatch(*desc, ECANCELED);
   memset(desc, 0, sizeof(Eina_Future_Desc));
}

EINA_API void
eina_future_cb_easy_desc_flush(Eina_Future_Cb_Easy_Desc *desc)
{
   if (!desc) return;

   if (desc->error)
     {
        Eina_Value r;

        r = desc->error((void *)desc->data, ECANCELED);
        eina_value_flush(&r);
     }

   if (desc->free) desc->free((void *)desc->data, NULL);
   memset(desc, 0, sizeof(Eina_Future_Cb_Easy_Desc));
}

static Eina_Value
_future_cb_log(void *data, const Eina_Value value,
               const Eina_Future *dead EINA_UNUSED)
{
   Eina_Future_Cb_Log_Desc *ctx = data;
   const char *content = "no value";
   char *str = NULL;

   EINA_SAFETY_ON_NULL_RETURN_VAL(ctx, value);

   if (value.type)
     {
        str = eina_value_to_string(&value);
        content = str;
     }

   eina_log_print(ctx->domain, ctx->level,
                  ctx->file ? ctx->file : "Unknown file",
                  ctx->func ? ctx->func : "Unknown function",
                  ctx->line, "%s%s%s",
                  ctx->prefix ? ctx->prefix : "",
                  content,
                  ctx->suffix ? ctx->suffix : "");
   free(str);
   free((void *)ctx->func);
   free((void *)ctx->file);
   free((void *)ctx->prefix);
   free((void *)ctx->suffix);
   free(ctx);
   return value;
}

EINA_API Eina_Future_Desc
eina_future_cb_log_from_desc(const Eina_Future_Cb_Log_Desc desc)
{
   Eina_Future_Cb_Log_Desc *ctx = calloc(1, sizeof(Eina_Future_Cb_Log_Desc));
   EINA_SAFETY_ON_NULL_GOTO(ctx, exit);

   if (desc.prefix) ctx->prefix = strdup(desc.prefix);
   if (desc.suffix) ctx->suffix = strdup(desc.suffix);
   if (desc.file) ctx->file = strdup(desc.file);
   if (desc.func) ctx->func = strdup(desc.func);
   ctx->domain = desc.domain;
   ctx->level = desc.level;
   ctx->line = desc.line;

 exit:
   return (Eina_Future_Desc){ .cb = _future_cb_log, .data = ctx };
}
