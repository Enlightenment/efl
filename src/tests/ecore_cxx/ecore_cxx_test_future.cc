/*
 * Copyright 2026 by its authors. See AUTHORS.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
/* Futures through the C++ binding, on a real loop: a future is only
 * interesting once something resolves it. They cover attaching a handler,
 * separating success from failure, chaining, cancelling, racing several
 * futures, and the writing end of one.
 */
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Ecore.hh>
#include <Efl.hh>
#include <Eina.hh>

#include <cstdarg>
#include <cstdio>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "ecore_cxx_suite.h"

/* A failed check ends the test it is in, and says which one. */
#define check(ok, what) ck_assert_msg((ok), "%s", (what))

/* A handler that runs at all, given a value rather than an error. */
static void
plain_then(efl::Loop& loop)
{
   bool ran = false;

   loop.job().then([&] (efl::eina::value_view v)
     {
        ran = true;
        check(::eina_value_type_get(v.native_handle()) != EINA_VALUE_TYPE_ERROR,
              "a job resolves to a value rather than an error");
        loop.quit(efl::eina::value_view(0));
     });

   loop.begin();
   check(ran, "the handler ran");
}

/* Success and failure separated, which is what the two-argument form is for:
   the handler does not have to ask whether what it was given is an error. */
static void
success_and_error(efl::Loop& loop)
{
   bool succeeded = false, errored = false;

   loop.job().then
     ([&] (efl::eina::value_view) { succeeded = true; loop.quit(efl::eina::value_view(0)); },
      [&] (Eina_Error) { errored = true; loop.quit(efl::eina::value_view(0)); });

   loop.begin();
   check(succeeded, "a job reaches the success handler");
   check(!errored, "and not the error handler");
}

/* Cancelling reaches the error handler with ECANCELED, rather than leaving
   the caller waiting for something that will never arrive. */
static void
cancelling(efl::Loop& loop)
{
   Eina_Error seen = 0;

   efl::eina::future<void> pending = loop.timeout(3600.0).then
     ([&] (efl::eina::value_view) { check(false, "a cancelled future must not succeed"); },
      [&] (Eina_Error err) { seen = err; });

   pending.cancel();

   check(seen == ECANCELED, "cancelling reports ECANCELED");
}

/* Handlers run in sequence, and one that returns nothing leaves the value
   alone for the next. */
static void
chaining(efl::Loop& loop)
{
   int order = 0;

   loop.job()
     .then([&] (efl::eina::value_view) { check(order == 0, "first handler is first"); order = 1; })
     .then([&] (efl::eina::value_view v)
       {
          check(order == 1, "second handler follows the first");
          check(::eina_value_type_get(v.native_handle()) != EINA_VALUE_TYPE_ERROR,
                "the value carried through the first handler");
          order = 2;
          loop.quit(efl::eina::value_view(0));
       });

   loop.begin();
   check(order == 2, "both handlers ran");
}

/* A handler that returns a value replaces what the rest of the chain sees. */
static void
transforming(efl::Loop& loop)
{
   int got = 0;

   loop.job()
     .then([] (efl::eina::value_view) { return efl::eina::value(42); })
     .then([&] (efl::eina::value_view v)
       {
          got = efl::eina::get<int>(v);
          loop.quit(efl::eina::value_view(0));
       });

   loop.begin();
   check(got == 42, "the second handler saw what the first returned");
}

#ifndef EFL_CXX_NO_EXCEPTIONS
/* A handler that throws must not let the exception out into C, where it would
   be undefined. It becomes a rejection, which the rest of the chain sees. */
static void
throwing(efl::Loop& loop)
{
   Eina_Error seen = 0;

   loop.job()
     .then([] (efl::eina::value_view) -> efl::eina::value { throw std::runtime_error("nope"); })
     .then([&] (efl::eina::value_view) { check(false, "a thrown handler must not look like success"); },
           [&] (Eina_Error err) { seen = err; loop.quit(efl::eina::value_view(0)); });

   loop.begin();
   check(seen != 0, "throwing rejects the chain");
   check(seen != ECANCELED, "and not by cancelling it");
}
#endif

/* Several at once. */
static void
waiting_for_all(efl::Loop& loop)
{
   bool ran = false;

   efl::eina::all(loop.job(), loop.job(), loop.job()).then
     ([&] (efl::eina::value_view v)
       {
          ran = true;
          check(::eina_value_type_get(v.native_handle()) == EINA_VALUE_TYPE_ARRAY,
                "all resolves to an array");
          check(::eina_value_array_count(v.native_handle()) == 3,
                "one entry for each future");
          loop.quit(efl::eina::value_view(0));
       });

   loop.begin();
   check(ran, "the combined handler ran");
}

/* Several handlers attached in one call, each feeding the next. */
static void
chaining_at_once(efl::Loop& loop)
{
   int steps = 0;

   loop.job().chain
     ([&] (efl::eina::value_view) { check(steps == 0, "chain runs in order"); steps = 1; },
      [&] (efl::eina::value_view) { check(steps == 1, "and keeps running"); steps = 2; },
      [&] (efl::eina::value_view) { steps = 3; loop.quit(efl::eina::value_view(0)); });

   loop.begin();
   check(steps == 3, "every link of the chain ran");
}

/* First past the post, and which one it was. */
static void
racing(efl::Loop& loop)
{
   bool ran = false;

   /* A job resolves on the next loop pass; an hour's timeout does not. */
   efl::eina::race(loop.timeout(3600.0), loop.job()).then
     ([&] (efl::eina::value_view v)
       {
          efl::eina::race_result r = efl::eina::race_result_get(v);

          ran = true;
          check(r.index == 1, "the job won, not the hour-long timeout");
          loop.quit(efl::eina::value_view(0));
       });

   loop.begin();
   check(ran, "the race finished");
}

/* Racing something that carries an answer, rather than a job that carries
   nothing: the winner's value has to survive being read out of the struct
   the race resolved to. */
static void
racing_for_a_value(efl::Loop& loop)
{
   int got = 0;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()));

   /* The race is built before the promise is answered: handing a future to
      the race is what attaches anybody to it, and resolving one nobody is
      listening to delivers the answer to nowhere. */
   efl::eina::race(p.future_get(), loop.timeout(3600.0)).then
     ([&] (efl::eina::value_view v)
       {
          efl::eina::race_result r = efl::eina::race_result_get(v);

          check(r.index == 0, "the answered promise won");
          if (r.value.native_handle()) got = efl::eina::get<int>(r.value);
          loop.quit(efl::eina::value_view(0));
       });

   p.resolve(efl::eina::value(9));

   loop.begin();
   check(got == 9, "and its value came through the race");
}

/* The writing end: a future a C++ program produced rather than received. */
static void
promising(efl::Loop& loop)
{
   int got = 0;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()));
   check(p.valid(), "a promise is made valid");

   p.future_get().then([&] (efl::eina::value_view v)
     {
        got = efl::eina::get<int>(v);
        loop.quit(efl::eina::value_view(0));
     });

   p.resolve(efl::eina::value(7));
   check(!p.valid(), "answering it uses it up");

   loop.begin();
   check(got == 7, "the handler saw what was promised");
}

/* And the failing end. */
static void
promising_a_failure(efl::Loop& loop)
{
   Eina_Error seen = 0;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()));

   p.future_get().then
     ([&] (efl::eina::value_view) { check(false, "a rejected promise must not succeed"); },
      [&] (Eina_Error err) { seen = err; loop.quit(efl::eina::value_view(0)); });

   p.reject(ENOENT);

   loop.begin();
   check(seen == ENOENT, "the error reached the handler unchanged");
}

/* Dropping a promise without answering tells whoever was waiting, rather
   than leaving them waiting. */
static void
promise_broken(efl::Loop& loop)
{
   Eina_Error seen = 0;

   {
      efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()));

      /* Attached before the promise goes: rejecting schedules delivery on the
         loop rather than calling anybody on the spot, so a handler added
         afterwards would have nothing to be attached to. */
      p.future_get().then
        ([&] (efl::eina::value_view) { check(false, "a broken promise must not succeed"); },
         [&] (Eina_Error err) { seen = err; loop.quit(efl::eina::value_view(0)); });
   }

   loop.begin();
   check(seen == ECANCELED, "a promise dropped unanswered reports ECANCELED");
}

/* And the other direction: the reader giving up reaches the writer. */
static void
promise_cancelled_from_the_other_end(efl::Loop& loop)
{
   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()));

   p.future_get().cancel();

   check(p.cancelled(), "the promise heard that the future was cancelled");
   check(!p.valid(), "and will not try to answer it");

   /* Must be a no-op rather than a write into a promise eina has freed. */
   p.resolve(efl::eina::value(1));
}

/* A promise can be given something to run when the future side cancels, so
   that code wrapping a C async API can stop the work it started. */
static void
cancel_hook_runs_when_the_future_is_cancelled(efl::Loop& loop)
{
   int calls = 0;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()),
                             [&calls] { ++calls; });

   p.future_get().cancel();

   check(calls == 1, "the cancel hook ran once when the future was cancelled");
   check(p.cancelled(), "and the promise still knows it was cancelled");
}

/* The hook is called from C: a throw is logged, not unwound through it. */
static std::vector<std::string> logged;

static void
capture(Eina_Log_Domain const*, Eina_Log_Level level, char const*, char const*,
        int, char const* fmt, void*, va_list args)
{
   if (level != EINA_LOG_LEVEL_ERR) return;
   char buf[512];
   vsnprintf(buf, sizeof buf, fmt, args);
   logged.push_back(buf);
}

static void
cancel_hook_that_throws_is_contained(efl::Loop& loop)
{
   int calls = 0;
   ::eina_log_print_cb_set(capture, nullptr);

   efl::eina::promise<int> a(::efl_loop_future_scheduler_get(loop._eo_ptr()),
                             [&calls] { ++calls; throw std::runtime_error("hook boom"); });
   a.future_get().cancel();
   check(calls == 1, "a throwing cancel hook ran");
   check(a.cancelled(), "and the promise knows it was cancelled");

   efl::eina::promise<int> b(::efl_loop_future_scheduler_get(loop._eo_ptr()),
                             [&calls] { ++calls; throw 42; });
   b.future_get().cancel();
   check(calls == 2, "a hook throwing a non-exception ran and was contained");
   ::eina_log_print_cb_set(eina_log_print_cb_stderr, nullptr);
   check(logged.size() == 2, "each throw was logged once");
   check(!logged.empty() && logged[0].find("hook boom") != std::string::npos,
         "the log carries the message");
}

/* Cancelling a future further down a chain reaches the promise as well. */
static void
cancel_hook_runs_when_the_chain_is_cancelled(efl::Loop& loop)
{
   int calls = 0;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()),
                             [&calls] { ++calls; });

   auto next = p.future_get().then([] (efl::eina::value_view) {});
   next.cancel();

   check(calls == 1, "the cancel hook ran once when the chain was cancelled");
}

static void
cancel_hook_not_run_on_resolve(efl::Loop& loop)
{
   int calls = 0;
   bool done = false;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()),
                             [&calls] { ++calls; });

   p.future_get().then
     ([&] (efl::eina::value_view) { done = true; loop.quit(efl::eina::value_view(0)); },
      [&] (Eina_Error) { done = true; loop.quit(efl::eina::value_view(0)); });
   p.resolve(efl::eina::value(1));

   loop.begin();
   check(done, "the resolved future was delivered");
   check(calls == 0, "the cancel hook does not run on resolve");
}

static void
cancel_hook_not_run_on_reject(efl::Loop& loop)
{
   int calls = 0;
   bool done = false;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()),
                             [&calls] { ++calls; });

   p.future_get().then
     ([&] (efl::eina::value_view) { done = true; loop.quit(efl::eina::value_view(0)); },
      [&] (Eina_Error) { done = true; loop.quit(efl::eina::value_view(0)); });
   p.reject(EINVAL);

   loop.begin();
   check(done, "the rejected future was delivered");
   check(calls == 0, "the cancel hook does not run on reject");
}

static void
cancel_hook_not_run_when_the_promise_dies_unanswered(efl::Loop& loop)
{
   int calls = 0;
   Eina_Error seen = 0;

   {
      efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()),
                                [&calls] { ++calls; });

      p.future_get().then
        ([&] (efl::eina::value_view) { check(false, "a broken promise must not succeed"); },
         [&] (Eina_Error err) { seen = err; loop.quit(efl::eina::value_view(0)); });
   }

   loop.begin();
   check(seen == ECANCELED, "the dead promise still reports ECANCELED");
   check(calls == 0, "but its cancel hook does not run");
}

/* The hook is the natural place to free whatever owns the promise, so it
   must be safe for it to do exactly that. */
static void
cancel_hook_may_destroy_its_owner(efl::Loop& loop)
{
   struct owner { efl::eina::promise<int> p; };

   std::unique_ptr<owner> holder;
   efl::eina::future<int> f;

   holder.reset(new owner{efl::eina::promise<int>(
      ::efl_loop_future_scheduler_get(loop._eo_ptr()),
      [&holder] { holder.reset(); })});
   f = holder->p.future_get();

   f.cancel();

   check(holder == nullptr, "the hook destroyed the promise's owner");
}

/* A success handler that asks for the T the future declares gets a T, not a
   value_view to unpack. The check is eina's own: success_type is set from T. */
static void
typed_success(efl::Loop& loop)
{
   int got = 0;
   bool errored = false;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()));

   p.future_get().then
     ([&] (int n) { got = n; loop.quit(efl::eina::value_view(0)); },
      [&] (Eina_Error) { errored = true; loop.quit(efl::eina::value_view(0)); });

   p.resolve(efl::eina::value(11));

   loop.begin();
   check(got == 11, "a typed success handler is given the value itself");
   check(!errored, "and the error handler is left alone");
}

/* And when the future resolves to something else, the typed handler is not
   called at all -- eina routes the mismatch to the error arm as EINVAL. This
   is the reason the conversion inside the success handler is safe. */
static void
typed_mismatch(efl::Loop& loop)
{
   bool succeeded = false;
   Eina_Error seen = 0;

   efl::eina::promise<int> p(::efl_loop_future_scheduler_get(loop._eo_ptr()));

   p.future_get().then
     ([&] (int) { succeeded = true; loop.quit(efl::eina::value_view(0)); },
      [&] (Eina_Error err) { seen = err; loop.quit(efl::eina::value_view(0)); });

   /* Deliberately not an int. Eina logs an ERR about the mismatch, with a
      backtrace -- that is the contract working, not the test misbehaving, so
      the log is quieted for exactly this call rather than left to alarm
      whoever reads the suite output. */
   int const level = ::eina_log_domain_level_get("eina_promise");
   ::eina_log_domain_level_set("eina_promise", EINA_LOG_LEVEL_CRITICAL);
   p.resolve(efl::eina::value(std::string("not an int")));

   /* The mismatch is reported when the loop dispatches, not when the promise
      is answered, so the level goes back only after that has happened. The
      domain is quieted by name rather than globally: eina_log_level_set does
      not reach a domain that already has a level of its own. */
   loop.begin();
   ::eina_log_domain_level_set("eina_promise", level);
   check(!succeeded, "a mismatched value never reaches the typed handler");
   check(seen == EINVAL, "it arrives at the error handler as EINVAL");
}

EFL_START_TEST(ecore_cxx_future_plain_then)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  plain_then(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_success_and_error)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  success_and_error(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_cancelling)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  cancelling(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_chaining)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  chaining(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_transforming)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  transforming(loop);
}
EFL_END_TEST

#ifndef EFL_CXX_NO_EXCEPTIONS
EFL_START_TEST(ecore_cxx_future_throwing)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  throwing(loop);
}
EFL_END_TEST
#endif

EFL_START_TEST(ecore_cxx_future_waiting_for_all)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  waiting_for_all(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_chaining_at_once)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  chaining_at_once(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_racing)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  racing(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_racing_for_a_value)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  racing_for_a_value(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_promising)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  promising(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_promising_a_failure)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  promising_a_failure(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_promise_broken)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  promise_broken(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_promise_cancelled_from_the_other_end)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  promise_cancelled_from_the_other_end(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_cancel_hook_runs_when_the_future_is_cancelled)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  cancel_hook_runs_when_the_future_is_cancelled(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_cancel_hook_runs_when_the_chain_is_cancelled)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  cancel_hook_runs_when_the_chain_is_cancelled(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_cancel_hook_that_throws_is_contained)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  cancel_hook_that_throws_is_contained(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_cancel_hook_not_run_on_resolve)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  cancel_hook_not_run_on_resolve(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_cancel_hook_not_run_on_reject)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  cancel_hook_not_run_on_reject(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_cancel_hook_not_run_when_the_promise_dies_unanswered)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  cancel_hook_not_run_when_the_promise_dies_unanswered(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_cancel_hook_may_destroy_its_owner)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  cancel_hook_may_destroy_its_owner(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_typed_success)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  typed_success(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_future_typed_mismatch)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  typed_mismatch(loop);
}
EFL_END_TEST

void
ecore_cxx_test_future(TCase* tc)
{
  tcase_add_test(tc, ecore_cxx_future_plain_then);
  tcase_add_test(tc, ecore_cxx_future_success_and_error);
  tcase_add_test(tc, ecore_cxx_future_cancelling);
  tcase_add_test(tc, ecore_cxx_future_chaining);
  tcase_add_test(tc, ecore_cxx_future_transforming);
#ifndef EFL_CXX_NO_EXCEPTIONS
  tcase_add_test(tc, ecore_cxx_future_throwing);
#endif
  tcase_add_test(tc, ecore_cxx_future_waiting_for_all);
  tcase_add_test(tc, ecore_cxx_future_chaining_at_once);
  tcase_add_test(tc, ecore_cxx_future_racing);
  tcase_add_test(tc, ecore_cxx_future_racing_for_a_value);
  tcase_add_test(tc, ecore_cxx_future_promising);
  tcase_add_test(tc, ecore_cxx_future_promising_a_failure);
  tcase_add_test(tc, ecore_cxx_future_promise_broken);
  tcase_add_test(tc, ecore_cxx_future_promise_cancelled_from_the_other_end);
  tcase_add_test(tc, ecore_cxx_future_cancel_hook_runs_when_the_future_is_cancelled);
  tcase_add_test(tc, ecore_cxx_future_cancel_hook_runs_when_the_chain_is_cancelled);
  tcase_add_test(tc, ecore_cxx_future_cancel_hook_that_throws_is_contained);
  tcase_add_test(tc, ecore_cxx_future_cancel_hook_not_run_on_resolve);
  tcase_add_test(tc, ecore_cxx_future_cancel_hook_not_run_on_reject);
  tcase_add_test(tc, ecore_cxx_future_cancel_hook_not_run_when_the_promise_dies_unanswered);
  tcase_add_test(tc, ecore_cxx_future_cancel_hook_may_destroy_its_owner);
  tcase_add_test(tc, ecore_cxx_future_typed_success);
  tcase_add_test(tc, ecore_cxx_future_typed_mismatch);
}
