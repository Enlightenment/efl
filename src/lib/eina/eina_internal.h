#ifndef EINA_INTERNAL_H
# define EINA_INTERNAL_H

/*
 * eina_internal.h
 *
 * Lists public functions that are meant for internal use by EFL only and are
 * not stable API.
 */

#include "eina_types.h"
#include "eina_prefix.h"
#include "eina_promise.h"
#include "eina_lock.h"

typedef struct _Eina_Vpath_Interface_User Eina_Vpath_Interface_User;

struct _Eina_Vpath_Interface_User
{
   const char *desktop;
   const char *documents;
   const char *downloads;
   const char *music;
   const char *pictures;
   const char *pub;
   const char *templates;
   const char *videos;
   const char *data;
   const char *config;
   const char *cache;
   const char *run;
   const char *tmp;
};

/**
 * Callback run around a fork. @p data is the pointer given to
 * eina_fork_participant_add().
 *
 * Internal function. Do not use.
 *
 * @internal
 */
typedef void (*Eina_Fork_Cb)(void *data);

/**
 * A named set of fork participants, one per lock nesting level of a library.
 *
 * Internal type. Do not use.
 *
 * @internal
 */
typedef struct _Eina_Fork_Group Eina_Fork_Group;

/**
 * A callback set registered in a group with eina_fork_participant_add().
 *
 * Internal type. Do not use.
 *
 * @internal
 */
typedef struct _Eina_Fork_Participant Eina_Fork_Participant;

/**
 * @brief Cancels all pending promise/futures.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API void __eina_promise_cancel_all(void);

EINA_API void __eina_promise_cancel_data(void *data);

/**
 * Cancels the promises made with a scheduler that is going away, as if
 * eina_future_cancel() had been called on their futures. Returns how many
 * there were.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API unsigned int __eina_promise_scheduler_cancel(Eina_Future_Scheduler *scheduler);

/**
 * Creates a fork group, placed after the groups already registered.
 *
 * Call it in a library's init, one group per lock nesting level, the outermost
 * level created last. @p name must stay valid until eina_fork_group_del() and
 * is used for logs only. Returns NULL on allocation failure. Must not be called
 * from a participant callback.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API Eina_Fork_Group *eina_fork_group_add(const char *name);

/**
 * Deletes a fork group and every participant still in it, without calling
 * them. Call it in the library's shutdown. Must not be called from a
 * participant callback.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API void eina_fork_group_del(Eina_Fork_Group *group);

/**
 * Adds a participant to @p group. Any of @p prepare, @p parent and @p child
 * may be NULL. @p data is given to them and must stay valid until
 * eina_fork_participant_del(). Returns NULL on allocation failure. Must not
 * be called from a participant callback.
 *
 * The prepare callback takes the locks of the participant, and only locks
 * that are held for bounded work. The parent callback releases them. The
 * child callback makes them anew and never releases them.
 *
 * The participants of one group never hold the lock of one while taking the
 * lock of another. A callback may only take the locks of older groups: in
 * prepare, the newer groups are held by this thread; in child, they are not
 * made anew yet.
 *
 * Takes the registry lock, which a fork holds while its prepare callbacks
 * wait for the participants' locks. Do not call it, nor
 * eina_fork_participant_del(), nor anything that does (creating or
 * destroying a mempool, initialising or shutting down a module that
 * registers one), while holding a lock some participant's prepare callback
 * takes: that deadlocks against a concurrent fork.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API Eina_Fork_Participant *eina_fork_participant_add(Eina_Fork_Group *group,
                                                         Eina_Fork_Cb prepare,
                                                         Eina_Fork_Cb parent,
                                                         Eina_Fork_Cb child,
                                                         const void *data);

/**
 * Removes a participant and frees it. Must not be called from a participant
 * callback. Takes the registry lock: see eina_fork_participant_add() for what
 * must not be held when calling it.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API void eina_fork_participant_del(Eina_Fork_Participant *p);

/**
 * Adds a participant to @p group for one lock, a non recursive @p lock that
 * is taken before the fork, released in the parent and made anew with
 * eina_lock_fork_reinit() in the child. See eina_fork_participant_add().
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API Eina_Fork_Participant *eina_fork_lock_participant_add(Eina_Fork_Group *group,
                                                              Eina_Lock *lock);

/**
 * Same as eina_fork_lock_participant_add() for @p spinlock, made anew with
 * eina_spinlock_fork_reinit() in the child.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API Eina_Fork_Participant *eina_fork_spinlock_participant_add(Eina_Fork_Group *group,
                                                                  Eina_Spinlock *spinlock);

/**
 * Runs the prepare callbacks, newest group first, before a fork. Holds the
 * registry lock until eina_fork_parent() or eina_fork_child().
 *
 * From eina_fork_prepare() until it calls eina_fork_parent() or
 * eina_fork_child(), on both sides of fork(), the calling thread must take
 * no EFL lock and must not log, because the locks are held.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API void eina_fork_prepare(void);

/**
 * Runs the parent callbacks, oldest group first, in the process that forked.
 * Releases the registry lock.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API void eina_fork_parent(void);

/**
 * Runs the child callbacks, oldest group first, in the new process. Makes the
 * registry lock anew: in a debug-threads build it belongs to the thread id
 * the forking thread had in the parent, and the child cannot release it.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API void eina_fork_child(void);

/**
 * Makes @p mutex usable again in a forked child, whoever held it at fork
 * time. The mutex is re-initialised, not destroyed, and in a debug-threads
 * build it leaves the list of taken locks. @p recursive tells how it was
 * created. A condition made on @p mutex is made anew with
 * eina_condition_new(), which keeps no debug-threads state.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API void eina_lock_fork_reinit(Eina_Lock *mutex, Eina_Bool recursive);

/**
 * Same as eina_lock_fork_reinit() for a spinlock.
 *
 * Internal function. Do not use.
 *
 * @internal
 */
EINA_API void eina_spinlock_fork_reinit(Eina_Spinlock *spinlock);

/**
 * Make the app specific paths accessible as virtual path
 *
 * This will create :
 *   - app.dir
 *   - app.bin
 *   - app.lib
 *   - app.data
 *   - app.locale
 *   - app.config
 *   - app.cache
 *   - app.local
 *
 * If you do NOT call this api the virtual paths for app.* will be unset
 */
EINA_API void eina_vpath_interface_app_set(const char *app_name, Eina_Prefix *p);

/**
 * Create the desktop specific vpaths
 *
 * The virtual paths will be named usr.<field-name-of-struct>
 *
 * If you do NOT call this api the virtual paths for usr.* will be unset.
 */
EINA_API void eina_vpath_interface_user_set(Eina_Vpath_Interface_User *user);

void eina_xdg_env_init(void);

#endif
