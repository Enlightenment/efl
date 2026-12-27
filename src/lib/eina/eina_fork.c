#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdlib.h>

#include "Eina.h"
#include "eina_private.h"
#include "eina_internal.h"

/*
 * Groups are kept in creation order. The lock and the TLS flag are the only
 * state shared with a fork: the forking thread holds the lock from
 * eina_fork_prepare() until eina_fork_parent() or eina_fork_child().
 */

typedef enum
{
   FORK_PREPARE,
   FORK_PARENT,
   FORK_CHILD
} Fork_Phase;

struct _Eina_Fork_Group
{
   EINA_INLIST;
   Eina_Inlist *participants;
   const char *name;
};

struct _Eina_Fork_Participant
{
   EINA_INLIST;
   Eina_Fork_Group *group;
   Eina_Fork_Cb prepare;
   Eina_Fork_Cb parent;
   Eina_Fork_Cb child;
   const void *data;
};

static Eina_Inlist *_fork_groups = NULL;
static Eina_Lock _fork_lock;
static Eina_TLS _fork_in_callback;
static int _fork_log_dom = -1;

#ifdef ERR
# undef ERR
#endif
#define ERR(...) EINA_LOG_DOM_ERR(_fork_log_dom, __VA_ARGS__)

static const int _fork_callback_marker = 0;

static Eina_Bool
_fork_in_callback_is(void)
{
   return eina_tls_get(_fork_in_callback) != NULL;
}

static void
_fork_group_free(Eina_Fork_Group *group)
{
   Eina_Fork_Participant *p;

   while (group->participants)
     {
        p = EINA_INLIST_CONTAINER_GET(group->participants, Eina_Fork_Participant);
        group->participants = eina_inlist_remove(group->participants, EINA_INLIST_GET(p));
        free(p);
     }
   _fork_groups = eina_inlist_remove(_fork_groups, EINA_INLIST_GET(group));
   free(group);
}

static void
_fork_group_run(Eina_Fork_Group *group, Fork_Phase phase)
{
   Eina_Fork_Participant *p;
   Eina_Fork_Cb cb;

   EINA_INLIST_FOREACH(group->participants, p)
     {
        if (phase == FORK_PREPARE) cb = p->prepare;
        else if (phase == FORK_PARENT) cb = p->parent;
        else cb = p->child;
        if (cb) cb((void *)p->data);
     }
}

Eina_Bool
eina_fork_init(void)
{
   _fork_log_dom = eina_log_domain_register("eina_fork", EINA_LOG_COLOR_DEFAULT);
   if (_fork_log_dom < 0)
     {
        EINA_LOG_ERR("Could not register log domain: eina_fork");
        return EINA_FALSE;
     }
   if (!eina_lock_new(&_fork_lock))
     goto log_fail;
   if (!eina_tls_new(&_fork_in_callback))
     {
        eina_lock_free(&_fork_lock);
        goto log_fail;
     }
   return EINA_TRUE;

log_fail:
   eina_log_domain_unregister(_fork_log_dom);
   _fork_log_dom = -1;
   return EINA_FALSE;
}

void
eina_fork_spinlock_prepare(void *spinlock)
{
   eina_spinlock_take(spinlock);
}

void
eina_fork_spinlock_parent(void *spinlock)
{
   eina_spinlock_release(spinlock);
}

void
eina_fork_spinlock_child(void *spinlock)
{
   eina_spinlock_fork_reinit(spinlock);
}

void
eina_fork_lock_prepare(void *lock)
{
   eina_lock_take(lock);
}

void
eina_fork_lock_parent(void *lock)
{
   eina_lock_release(lock);
}

void
eina_fork_lock_child(void *lock)
{
   eina_lock_fork_reinit(lock, EINA_FALSE);
}

EINA_API Eina_Fork_Participant *
eina_fork_lock_participant_add(Eina_Fork_Group *group, Eina_Lock *lock)
{
   return eina_fork_participant_add(group,
                                    eina_fork_lock_prepare,
                                    eina_fork_lock_parent,
                                    eina_fork_lock_child,
                                    lock);
}

EINA_API Eina_Fork_Participant *
eina_fork_spinlock_participant_add(Eina_Fork_Group *group, Eina_Spinlock *spinlock)
{
   return eina_fork_participant_add(group,
                                    eina_fork_spinlock_prepare,
                                    eina_fork_spinlock_parent,
                                    eina_fork_spinlock_child,
                                    (void *)spinlock);
}

/*
 * Lock nesting of eina, from the innermost lock to the outermost.
 *
 * A group created first is run last by eina_fork_prepare(), so it holds the
 * innermost locks, and a prepare callback may still take any lock of the
 * groups created before it.
 *
 * Creating or deleting a group, a participant or a mempool takes the
 * registry lock, which a fork holds while it waits for the participants'
 * locks: none of them may be called with one of those locks held.
 *
 * log: the log spinlock is taken while anything else is held, since a mempool
 * or a share_common lock holder may log an error, and eina logs under it
 * without taking any lock of the other groups. A print callback installed by
 * the application runs under it, see eina_log.h. One exception: with
 * libunwind, the print callbacks of eina write a backtrace for ERR and CRI,
 * which takes the debug spinlock under the log lock. The debug spinlock is
 * held across a write to the efl_debugd socket, so a fork may wait for a
 * stalled daemon, and in the child an error logged before the debug group
 * is made anew may wait for a debug spinlock another thread held.
 *
 * mempool: a mempool lock is held while calling malloc(), mmap() and the
 * logger only. No other eina lock is taken under it, and eina_list users
 * allocate from mempools under any other lock, so the mempool group comes
 * right after the log one.
 *
 * share: the stringshare big and small locks are never held together, and
 * neither is held while calling a mempool; only the logger is called under
 * them. Nothing else nests with them.
 *
 * misc: the locks of the small modules (errno messages, tmpstr, rectangle
 * trash, safepointer table, module builtins, rbtree iterator trash, evlog
 * buffers, promise tracks, thread queue block pool). Each is held around a
 * few pointer updates, malloc(), mmap() or the mempool and hash calls those
 * make, and the logger. None of them calls into another one or into a share
 * lock, so they do not nest with each other and come after the share group,
 * which is not nested with them either: only their own use of the mempool
 * and log groups matters. The lock of the table of eina_value pools is one
 * of them.
 *
 * file: the lock of the cache of open files, then the lock of each cached
 * file in it, then the hash, mempool and stringshare calls of both and the
 * logger. A file lock is held around mmap() and munmap(), which may read
 * the file (MAP_POPULATE) and so is bounded by the storage only. The
 * statgen lock is a leaf. It comes after the groups before it since a file
 * call may take any lock of them.
 *
 * debug: no lock of it is taken, see _eina_debug_fork_reset(). Its child
 * callback shuts the debug module down and starts it again, which allocates,
 * logs, lists, stringshares and creates threads, so every other group has
 * made its locks usable by then: the group comes last, and the children run
 * the oldest group first.
 */
Eina_Fork_Group *_eina_fork_group_log = NULL;
Eina_Fork_Group *_eina_fork_group_mempool = NULL;
Eina_Fork_Group *_eina_fork_group_share = NULL;
Eina_Fork_Group *_eina_fork_group_misc = NULL;
Eina_Fork_Group *_eina_fork_group_file = NULL;
Eina_Fork_Group *_eina_fork_group_debug = NULL;

Eina_Bool
eina_fork_groups_init(void)
{
   _eina_fork_group_log = eina_fork_group_add("eina.log");
   _eina_fork_group_mempool = eina_fork_group_add("eina.mempool");
   _eina_fork_group_share = eina_fork_group_add("eina.share");
   _eina_fork_group_misc = eina_fork_group_add("eina.misc");
   _eina_fork_group_file = eina_fork_group_add("eina.file");
   _eina_fork_group_debug = eina_fork_group_add("eina.debug");
   if (!_eina_fork_group_log || !_eina_fork_group_mempool ||
       !_eina_fork_group_share || !_eina_fork_group_misc ||
       !_eina_fork_group_file || !_eina_fork_group_debug)
     goto fail;
   if (!eina_log_fork_init())
     goto fail;
   if (!eina_freeq_fork_init())
     goto fail;
   if (!eina_debug_fork_init())
     goto fail;
   return EINA_TRUE;

fail:
   eina_fork_groups_shutdown();
   return EINA_FALSE;
}

Eina_Bool
eina_fork_groups_shutdown(void)
{
   if (_eina_fork_group_log) eina_log_fork_shutdown();
   if (_eina_fork_group_misc) eina_freeq_fork_shutdown();
   if (_eina_fork_group_debug) eina_debug_fork_shutdown();
   if (_eina_fork_group_debug) eina_fork_group_del(_eina_fork_group_debug);
   if (_eina_fork_group_file) eina_fork_group_del(_eina_fork_group_file);
   if (_eina_fork_group_misc) eina_fork_group_del(_eina_fork_group_misc);
   if (_eina_fork_group_share) eina_fork_group_del(_eina_fork_group_share);
   if (_eina_fork_group_mempool) eina_fork_group_del(_eina_fork_group_mempool);
   if (_eina_fork_group_log) eina_fork_group_del(_eina_fork_group_log);
   _eina_fork_group_debug = NULL;
   _eina_fork_group_file = NULL;
   _eina_fork_group_misc = NULL;
   _eina_fork_group_share = NULL;
   _eina_fork_group_mempool = NULL;
   _eina_fork_group_log = NULL;
   return EINA_TRUE;
}

Eina_Bool
eina_fork_shutdown(void)
{
   while (_fork_groups)
     {
        Eina_Fork_Group *group = EINA_INLIST_CONTAINER_GET(_fork_groups, Eina_Fork_Group);

        ERR("fork group '%s' still registered at shutdown, deleted", group->name);
        _fork_group_free(group);
     }
   eina_tls_free(_fork_in_callback);
   eina_lock_free(&_fork_lock);
   eina_log_domain_unregister(_fork_log_dom);
   _fork_log_dom = -1;
   return EINA_TRUE;
}

EINA_API Eina_Fork_Group *
eina_fork_group_add(const char *name)
{
   Eina_Fork_Group *group;

   EINA_SAFETY_ON_NULL_RETURN_VAL(name, NULL);
   EINA_SAFETY_ON_TRUE_RETURN_VAL(_fork_in_callback_is(), NULL);

   group = calloc(1, sizeof(*group));
   if (!group)
     return NULL;
   group->name = name;

   eina_lock_take(&_fork_lock);
   _fork_groups = eina_inlist_append(_fork_groups, EINA_INLIST_GET(group));
   eina_lock_release(&_fork_lock);

   return group;
}

EINA_API void
eina_fork_group_del(Eina_Fork_Group *group)
{
   EINA_SAFETY_ON_NULL_RETURN(group);
   EINA_SAFETY_ON_TRUE_RETURN(_fork_in_callback_is());

   eina_lock_take(&_fork_lock);
   _fork_group_free(group);
   eina_lock_release(&_fork_lock);
}

EINA_API Eina_Fork_Participant *
eina_fork_participant_add(Eina_Fork_Group *group,
                          Eina_Fork_Cb prepare,
                          Eina_Fork_Cb parent,
                          Eina_Fork_Cb child,
                          const void *data)
{
   Eina_Fork_Participant *p;

   EINA_SAFETY_ON_NULL_RETURN_VAL(group, NULL);
   EINA_SAFETY_ON_TRUE_RETURN_VAL(_fork_in_callback_is(), NULL);

   p = calloc(1, sizeof(*p));
   if (!p)
     return NULL;
   p->group = group;
   p->prepare = prepare;
   p->parent = parent;
   p->child = child;
   p->data = data;

   eina_lock_take(&_fork_lock);
   group->participants = eina_inlist_append(group->participants, EINA_INLIST_GET(p));
   eina_lock_release(&_fork_lock);

   return p;
}

EINA_API void
eina_fork_participant_del(Eina_Fork_Participant *p)
{
   EINA_SAFETY_ON_NULL_RETURN(p);
   EINA_SAFETY_ON_TRUE_RETURN(_fork_in_callback_is());

   eina_lock_take(&_fork_lock);
   p->group->participants = eina_inlist_remove(p->group->participants, EINA_INLIST_GET(p));
   eina_lock_release(&_fork_lock);
   free(p);
}

EINA_API void
eina_fork_prepare(void)
{
   Eina_Fork_Group *group;

   eina_lock_take(&_fork_lock);
   eina_tls_set(_fork_in_callback, &_fork_callback_marker);
   EINA_INLIST_REVERSE_FOREACH(_fork_groups, group)
     _fork_group_run(group, FORK_PREPARE);
#ifdef EINA_HAVE_DEBUG_THREADS
   /* Taken last, so the callbacks above may still lock. Held across the fork
    * so no thread is inside the tracking list when the child gets a copy. */
   pthread_mutex_lock(&_eina_tracking_lock);
#endif
}

EINA_API void
eina_fork_parent(void)
{
   Eina_Fork_Group *group;

#ifdef EINA_HAVE_DEBUG_THREADS
   pthread_mutex_unlock(&_eina_tracking_lock);
#endif
   EINA_INLIST_FOREACH(_fork_groups, group)
     _fork_group_run(group, FORK_PARENT);
   eina_tls_set(_fork_in_callback, NULL);
   eina_lock_release(&_fork_lock);
}

EINA_API void
eina_fork_child(void)
{
   Eina_Fork_Group *group;

#ifdef EINA_HAVE_DEBUG_THREADS
   /* A plain mutex, taken by eina_fork_prepare() in the thread that forked,
    * which is the thread of the child. */
   pthread_mutex_unlock(&_eina_tracking_lock);
#endif
   EINA_INLIST_FOREACH(_fork_groups, group)
     _fork_group_run(group, FORK_CHILD);
   eina_tls_set(_fork_in_callback, NULL);
   /* Not released: with debug threads the lock is owned by the thread id the
    * forking thread had in its parent, releasing it from the child fails,
    * and the next fork of the child would wait for it forever. */
   eina_lock_fork_reinit(&_fork_lock, EINA_FALSE);
}
