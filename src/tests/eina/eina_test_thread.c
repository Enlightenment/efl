/* EINA - EFL data type library
 * Copyright (C) 2020 Expertise Solutions Cons em Inf
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library;
 * if not, see <http://www.gnu.org/licenses/>.
 */

#include <check.h>
#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifdef HAVE_UNISTD
# include <unistd.h>
#endif

#ifdef _WIN32
# include <evil_private.h> /* mkdir */
#endif

#include <Eina.h>
#include "eina_suite.h"

static void
thread_cleanup_fn(void *arg)
{
   *(int *) arg  = 1;
}

static void *
thread_fn_execute(void *arg, Eina_Thread t EINA_UNUSED)
{
   EINA_THREAD_CLEANUP_PUSH(thread_cleanup_fn, arg);
   EINA_THREAD_CLEANUP_POP(1);
   return NULL;
}

static void *
thread_fn_skip(void *arg, Eina_Thread t EINA_UNUSED)
{
   EINA_THREAD_CLEANUP_PUSH(thread_cleanup_fn, arg);
   EINA_THREAD_CLEANUP_POP(0);
   return NULL;
}

typedef struct
{
   int outer;
   int outer_before_its_pop;
   int inner;
} Cleanup_Nested;

static int null_cleanup_count;

static void
thread_cleanup_null_fn(void *arg)
{
   if (!arg) null_cleanup_count++;
}

static void *
thread_fn_cleanup_null(void *arg, Eina_Thread t EINA_UNUSED)
{
   Cleanup_Nested *nested = arg;

   EINA_THREAD_CLEANUP_PUSH(thread_cleanup_fn, &nested->outer);
   EINA_THREAD_CLEANUP_PUSH(thread_cleanup_null_fn, NULL);
   EINA_THREAD_CLEANUP_POP(1);
   nested->inner = null_cleanup_count;
   nested->outer_before_its_pop = nested->outer;
   EINA_THREAD_CLEANUP_POP(1);
   return NULL;
}

typedef struct
{
   Eina_Lock lock;
   Eina_Condition cond;
   Eina_Bool waiting_to_be_cancelled;
   Eina_Bool cancellable_set;
} Cancel_Sync;

static void *
thread_fn_cancel(void *arg, Eina_Thread t EINA_UNUSED)
{
   Cancel_Sync *sync = arg;

   ck_assert(eina_lock_take(&sync->lock) == EINA_LOCK_SUCCEED);
   sync->waiting_to_be_cancelled = EINA_TRUE;
   ck_assert(eina_condition_signal(&sync->cond));
   ck_assert(eina_lock_release(&sync->lock) == EINA_LOCK_SUCCEED);

   /* No check assertion from here on. Even one that passes writes to the
    * stream check reports through, and a thread cancelled in that write
    * leaves the stream locked for good: the next assertion never returns.
    * Threads start with cancellation disabled, and a request made before
    * this enables it waits for the next cancellation point. */
   sync->cancellable_set = eina_thread_cancellable_set(EINA_TRUE, NULL);

   for (size_t i = 0; i < 100; ++i)
     {
        eina_thread_cancel_checkpoint();
#ifdef _WIN32
        Sleep(100);
#else
        usleep(100 * 1000);
#endif
     }

   return NULL;
}

EFL_START_TEST(eina_thread_test_cleanup_execute)
{
   Eina_Thread t;
   int flag = 0;
   ck_assert(eina_thread_create(&t, EINA_THREAD_NORMAL, -1, thread_fn_execute, &flag));
   eina_thread_join(t);
   ck_assert_uint_eq(flag, 1);
}
EFL_END_TEST

EFL_START_TEST(eina_thread_test_cleanup_skip)
{
   Eina_Thread t;
   int flag = 2;
   ck_assert(eina_thread_create(&t, EINA_THREAD_NORMAL, -1, thread_fn_skip, &flag));
   eina_thread_join(t);
   ck_assert_uint_eq(flag, 2);
}
EFL_END_TEST

/* A cleanup without data is popped as any other, not the one around it. */
EFL_START_TEST(eina_thread_test_cleanup_null_data)
{
   Eina_Thread t;
   Cleanup_Nested nested = { 0 };

   null_cleanup_count = 0;
   ck_assert(eina_thread_create(&t, EINA_THREAD_NORMAL, -1, thread_fn_cleanup_null, &nested));
   eina_thread_join(t);
   ck_assert_int_eq(nested.inner, 1);
   ck_assert_int_eq(nested.outer_before_its_pop, 0);
   ck_assert_int_eq(nested.outer, 1);
}
EFL_END_TEST

EFL_START_TEST(eina_thread_test_cancel)
{
   Eina_Thread t;
   Cancel_Sync sync = { .waiting_to_be_cancelled = EINA_FALSE };

   ck_assert(eina_lock_new(&sync.lock));
   ck_assert(eina_condition_new(&sync.cond, &sync.lock));

   /* held until the wait, so the signal cannot come before it */
   ck_assert(eina_lock_take(&sync.lock) == EINA_LOCK_SUCCEED);
   ck_assert(eina_thread_create(&t, EINA_THREAD_NORMAL, -1, thread_fn_cancel, &sync));
   while (!sync.waiting_to_be_cancelled)
     {
        ck_assert(eina_condition_wait(&sync.cond));
     }
   ck_assert(eina_lock_release(&sync.lock) == EINA_LOCK_SUCCEED);

   ck_assert(eina_thread_cancel(t));
   ck_assert_ptr_eq(eina_thread_join(t), EINA_THREAD_JOIN_CANCELED);
   ck_assert(sync.cancellable_set);

   eina_condition_free(&sync.cond);
   eina_lock_free(&sync.lock);
}
EFL_END_TEST

typedef struct
{
   Eina_Semaphore cancel_requested;
   Eina_Bool ran_while_not_cancellable;
   Eina_Bool ran_once_cancellable;
} Early_Cancel;

static void *
thread_fn_cancellable_late(void *arg, Eina_Thread t EINA_UNUSED)
{
   Early_Cancel *early = arg;

   eina_semaphore_lock(&early->cancel_requested);
   eina_thread_cancel_checkpoint();
   early->ran_while_not_cancellable = EINA_TRUE;

   eina_thread_cancellable_set(EINA_TRUE, NULL);
   eina_thread_cancel_checkpoint();
   early->ran_once_cancellable = EINA_TRUE;

   return NULL;
}

EFL_START_TEST(eina_thread_test_cancel_before_cancellable)
{
   Eina_Thread t;
   Early_Cancel early = { .ran_while_not_cancellable = EINA_FALSE };
   Eina_Bool requested;
   void *ret;

   ck_assert(eina_semaphore_new(&early.cancel_requested, 0));
   ck_assert(eina_thread_create(&t, EINA_THREAD_NORMAL, -1, thread_fn_cancellable_late, &early));

   requested = eina_thread_cancel(t);
   eina_semaphore_release(&early.cancel_requested, 1);
   ret = eina_thread_join(t);

   ck_assert(requested);
   ck_assert(early.ran_while_not_cancellable);
   ck_assert(!early.ran_once_cancellable);
   ck_assert_ptr_eq(ret, EINA_THREAD_JOIN_CANCELED);

   eina_semaphore_free(&early.cancel_requested);
}
EFL_END_TEST

void
eina_test_thread(TCase *tc)
{
   tcase_add_test(tc, eina_thread_test_cleanup_skip);
   tcase_add_test(tc, eina_thread_test_cleanup_execute);
   tcase_add_test(tc, eina_thread_test_cleanup_null_data);
   tcase_add_test(tc, eina_thread_test_cancel);
   tcase_add_test(tc, eina_thread_test_cancel_before_cancellable);
}
