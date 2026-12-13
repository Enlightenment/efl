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
/* efl::eina::task and efl::eina::latest, from C++20. Every case records that
 * it got to the other side: a coroutine that never resumes is a test that
 * passes by doing nothing.
 */
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Ecore.hh>
#include <Efl.hh>
#include <Eina.hh>

#include <cerrno>
#include <coroutine>
#include <cstdarg>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#include "ecore_cxx_suite.h"

/* A failed check ends the test it is in, and says which one. */
#define check(ok, what) ck_assert_msg((ok), "%s", (what))

using efl::eina::task;
using efl::eina::latest;

static Eina_Future_Scheduler*
sched(efl::Loop& loop)
{
   return ::efl_loop_future_scheduler_get(loop._eo_ptr());
}

/* A task is lazy. */
static bool ran = false;

static task<void>
lazy_body()
{
   ran = true;
   co_return;
}

/* A result comes through a nested task. */
static int got = 0;

static task<int>
inner_value(efl::Loop& loop)
{
   co_await loop.job();
   co_return 7;
}

static task<void>
outer_value(efl::Loop& loop)
{
   got = co_await inner_value(loop);
   loop.quit(efl::eina::value_view(0));
}

/* So does an exception. */
static std::string what;

static task<int>
inner_throws(efl::Loop& loop)
{
   co_await loop.job();
   throw std::runtime_error("x");
   co_return 1;
}

static task<void>
outer_catches(efl::Loop& loop)
{
   try { (void) co_await inner_throws(loop); }
   catch (std::runtime_error const& e) { what = e.what(); }
   loop.quit(efl::eina::value_view(0));
}

/* Destroying the outer task cancels the wait two levels down. */
static bool hook_ran = false;
static bool after_await = false;

static task<void>
deep(efl::eina::future<int> f)
{
   (void) co_await std::move(f);
   after_await = true;
}

static task<void>
middle(efl::eina::future<int> f)
{
   co_await deep(std::move(f));
   after_await = true;
}

/* latest cancels before it starts. */
static std::vector<std::string> order;

struct guard
{
   ~guard() { order.push_back("A-end"); }
};

static task<void>
task_a(efl::eina::future<int> f)
{
   guard g;
   (void) co_await std::move(f);
   order.push_back("A-resumed");
}

static task<void>
task_b()
{
   order.push_back("B-start");
   co_return;
}

/* latest::cancel from inside the task that is running. */
static latest inside;
static bool a_ran = false, b_ran = false;

static task<void>
cancels_itself(efl::Loop& loop)
{
   inside.cancel();
   a_ran = true;
   co_await loop.job();
   b_ran = true;
}

/* run() from inside the task that is running. */
static latest replacing;
static std::vector<std::string> replaced;

struct note
{
   char const* s;
   ~note() { replaced.push_back(s); }
};

static task<void>
second()
{
   replaced.push_back("second");
   co_return;
}

static task<void>
first(efl::Loop& loop)
{
   note n{"first-end"};
   replacing.run(second());
   replaced.push_back("first-after-run");
   co_await loop.job();
   replaced.push_back("first-resumed");
}

/* An escaped exception is logged, ECANCELED is not. */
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

static task<void>
throws_plain()
{
   throw std::runtime_error("boom");
   co_return;
}

static task<void>
awaits_cancelled(efl::eina::future<int> f)
{
   (void) co_await std::move(f);
}

/* A task that cancels itself and then awaits another task must not go on. */
static latest self_cancel;
static bool child_started = false, after_child = false, child_after_await = false;

static task<void>
child_waits(efl::eina::future<int> f)
{
   child_started = true;
   (void) co_await std::move(f);
   child_after_await = true;
}

static task<void>
cancels_then_awaits_task(efl::eina::future<int> f)
{
   self_cancel.cancel();
   co_await child_waits(std::move(f));
   after_child = true;
}

/* An inner task that cancels the latest holding its outer task. */
static latest outer_holder;
static bool outer_after = false, inner_after = false;

static task<void>
inner_cancels_outer_then_ends()
{
   outer_holder.cancel();
   co_return;
}

static task<void>
inner_cancels_outer_then_waits(efl::Loop& loop)
{
   outer_holder.cancel();
   co_await loop.job();
   inner_after = true;
}

static task<void>
outer_of_ends()
{
   co_await inner_cancels_outer_then_ends();
   outer_after = true;
}

static task<void>
outer_of_waits(efl::Loop& loop)
{
   co_await inner_cancels_outer_then_waits(loop);
   outer_after = true;
}

/* An inner await_suspend that throws: the body handles it, and destroys its
   own task from the handler, which must wait for the next suspension. */
struct throwing_awaiter
{
   bool await_ready() const noexcept { return false; }
   void await_suspend(std::coroutine_handle<>) const { throw std::runtime_error("suspend"); }
   void await_resume() const noexcept {}
};

static latest throw_holder;
static bool throw_caught = false, throw_after = false;

static task<void>
destroys_itself_on_throw(efl::Loop& loop)
{
   try { co_await throwing_awaiter{}; }
   catch (std::runtime_error const&)
     {
        throw_caught = true;
        throw_holder.cancel();
        throw_after = true;      /* still running: the frame is alive */
     }
   co_await loop.job();
   throw_after = false;         /* never reached: destroyed at the suspension */
}

/* Awaiting a task that was already started throws, and leaves it running on
   its own; an empty one throws too. */
static bool started_done = false;
static std::string started_what, empty_what;

static task<void>
started_inner(efl::eina::future<int> f)
{
   (void) co_await std::move(f);
   started_done = true;
}

static task<void>
awaits_started(task<void>& inner)
{
   try { co_await std::move(inner); }
   catch (std::logic_error const& e) { started_what = e.what(); }
}

static task<void>
awaits_empty()
{
   try { co_await task<void>(); }
   catch (std::logic_error const& e) { empty_what = e.what(); }
}

EFL_START_TEST(ecore_cxx_task_lazy)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  ran = false;
  task<void> t = lazy_body();
  check(!ran, "a task does not run until it is started");
  check(!t.done(), "a task that has not run is not done");
  t.start();
  check(ran, "start runs the body");
  check(t.done(), "a body that ends leaves the task done");
  t.start();
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_nested_result)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  task<void> t = outer_value(loop);
  t.start();
  loop.begin();
  check(got == 7, "a result comes through a nested task");
  check(t.done(), "the outer task is done");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_nested_exception)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  task<void> t = outer_catches(loop);
  t.start();
  loop.begin();
  check(what == "x", "an exception comes through a nested task");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_destroying_outer_cancels_inner_wait)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  efl::eina::promise<int> p(sched(loop), [] { hook_ran = true; });
  {
     task<void> t = middle(p.future_get());
     t.start();
     check(!hook_ran, "a suspended task has not cancelled yet");
  }
  check(hook_ran, "destroying the outer task cancels the wait");
  check(!after_await, "nothing after the await ran");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_latest_cancels_before_it_starts)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  efl::eina::promise<int> p(sched(loop), [] { hook_ran = true; });
  latest l;
  l.run(task_a(p.future_get()));
  check(l.running(), "a suspended task is running");
  l.run(task_b());
  check(order.size() == 2 && order[0] == "A-end" && order[1] == "B-start",
        "latest cancels the old task before it starts the new one");
  check(!l.running(), "a finished task is not running");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_latest_cancel_from_inside)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  inside.run(cancels_itself(loop));
  loop.job().then([&loop] (efl::eina::value_view)
                  { loop.quit(efl::eina::value_view(0)); });
  loop.begin();
  check(a_ran, "the body went on after cancelling itself");
  check(!b_ran, "but did not get past its next suspension");
  check(!inside.running(), "latest is not running afterwards");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_latest_run_from_inside)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  replacing.run(first(loop));
  loop.job().then([&loop] (efl::eina::value_view)
                  { loop.quit(efl::eina::value_view(0)); });
  loop.begin();
  check(replaced.size() == 3 && replaced[0] == "second"
        && replaced[1] == "first-after-run" && replaced[2] == "first-end",
        "run from inside the running task defers its destruction");
  check(!replacing.running() , "the replacement finished");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_self_cancel_does_not_start_nested)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  efl::eina::promise<int> p(sched(loop));
  self_cancel.run(cancels_then_awaits_task(p.future_get()));
  check(!child_started, "a self-cancelled task does not start a nested task");
  check(!after_child && !child_after_await, "nothing after the nested await ran");
  check(!self_cancel.running(), "latest is not running after self-cancel");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_inner_ends_after_outer_destroyed)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  outer_holder.run(outer_of_ends());
  check(!outer_after, "an inner task ending does not resume a destroyed outer");
  check(!outer_holder.running(), "the outer is gone");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_inner_waits_after_outer_destroyed)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  outer_holder.run(outer_of_waits(loop));
  loop.job().then([&loop] (efl::eina::value_view)
                  { loop.quit(efl::eina::value_view(0)); });
  loop.begin();
  check(!inner_after, "a destroyed inner task did not go past its await");
  check(!outer_after, "nor did the outer");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_destroyed_on_throwing_await_suspend)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  throw_holder.run(destroys_itself_on_throw(loop));
  check(throw_caught, "the body handled the exception from await_suspend");
  check(throw_after, "and went on after destroying its own task");
  check(!throw_holder.running(), "the task is gone afterwards");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_awaiting_a_started_task_throws)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  efl::eina::promise<int> p(sched(loop));
  task<void> inner = started_inner(p.future_get());
  inner.start();
  task<void> outer = awaits_started(inner);
  outer.start();
  check(!started_what.empty(), "awaiting a started task throws");
  check(outer.done(), "the awaiting task went on and ended");
  /* The awaiting task is gone before the started one ends: the
     started one must not resume it. */
  outer = task<void>();
  p.resolve(efl::eina::value(1));
  loop.job().then([&loop] (efl::eina::value_view)
                  { loop.quit(efl::eina::value_view(0)); });
  loop.begin();
  check(started_done, "the started task ended on its own");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_awaiting_an_empty_task_throws)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  task<void> t = awaits_empty();
  t.start();
  check(t.done() && !empty_what.empty(), "awaiting an empty task throws");
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_task_escaped_exception_logged)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  ::eina_log_print_cb_set(capture, nullptr);
  {
     task<void> t = throws_plain();
     t.start();
  }
  check(logged.size() == 1, "an escaped exception is logged once");
  check(!logged.empty() && logged[0].find("boom") != std::string::npos,
        "the log carries the message");

  logged.clear();
  efl::eina::promise<int> p(sched(loop));
  task<void> t = awaits_cancelled(p.future_get());
  t.start();
  p.reject(ECANCELED);
  loop.job().then([&loop] (efl::eina::value_view)
                  { loop.quit(efl::eina::value_view(0)); });
  loop.begin();
  check(t.done(), "the task ended");
  check(logged.empty(), "ECANCELED is not logged");
  ::eina_log_print_cb_set(eina_log_print_cb_stderr, nullptr);
}
EFL_END_TEST

/* The task a coroutine awaits is the awaiting coroutine's from then on, even
   when the caller still names it by the object it was kept in. The frame
   awaiting it can be destroyed while the awaited task is suspended; the
   awaited task must not outlive it, or ending would resume a frame that is
   gone (valgrind: invalid read in the freed frame of the awaiting task). */
struct holder
{
   task<int> pending;
};

static bool inner_ended = false, outer_resumed = false;
static bool inner_hook_ran = false;

static task<int>
pending_inner(efl::eina::future<int> f)
{
   int v = co_await std::move(f);
   inner_ended = true;
   co_return v;
}

static task<void>
awaits_held(holder& h)
{
   (void) co_await std::move(h.pending);
   outer_resumed = true;
}

EFL_START_TEST(ecore_cxx_task_awaited_task_belongs_to_the_awaiting_task)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  inner_ended = false;
  outer_resumed = false;
  inner_hook_ran = false;

  efl::eina::promise<int> p(sched(loop), [] { inner_hook_ran = true; });
  holder h;
  h.pending = pending_inner(p.future_get());
  {
     task<void> outer = awaits_held(h);
     outer.start();
     check(!h.pending, "the awaited task moved into the awaiting task");
     check(!inner_hook_ran, "the awaited task is waiting");
  }
  check(inner_hook_ran, "destroying the awaiting task cancels what the awaited task waits on");

  p.resolve(efl::eina::value(5));
  loop.job().then([&loop] (efl::eina::value_view)
                  { loop.quit(efl::eina::value_view(0)); });
  loop.begin();
  check(!inner_ended, "the awaited task went with the awaiting one");
  check(!outer_resumed, "and the awaiting task was not resumed");
}
EFL_END_TEST

/* A task still suspended when the loop is torn down is resumed with
   ECANCELED by ecore_shutdown(), and its code runs there. */
static bool in_shutdown = false;
static bool resumed_in_shutdown = false;
static Eina_Error shutdown_error = 0;

static task<void>
suspended_until_shutdown(efl::Loop& loop)
{
   try { co_await loop.timeout(3600.0); }
   catch (efl::eina::system_error const& e)
     {
        shutdown_error = e.code().value();
        resumed_in_shutdown = in_shutdown;
     }
}

EFL_START_TEST(ecore_cxx_task_resumed_with_ecanceled_by_shutdown)
{
  efl::eina::eina_init eina_init;

  in_shutdown = false;
  resumed_in_shutdown = false;
  shutdown_error = 0;

  ::ecore_init();
  task<void> t;
  {
     /* Not held across the shutdown: the loop is torn down when the last
        reference to it goes. */
     efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());
     t = suspended_until_shutdown(loop);
     t.start();
  }
  check(!t.done(), "the task is waiting for the timer");

  in_shutdown = true;
  ::ecore_shutdown();
  in_shutdown = false;

  check(t.done(), "shutting down the loop ended the task");
  check(resumed_in_shutdown, "its code ran inside ecore_shutdown");
  check(shutdown_error == ECANCELED, "with ECANCELED");
}
EFL_END_TEST

void
ecore_cxx_test_task(TCase* tc)
{
  tcase_add_test(tc, ecore_cxx_task_lazy);
  tcase_add_test(tc, ecore_cxx_task_nested_result);
  tcase_add_test(tc, ecore_cxx_task_nested_exception);
  tcase_add_test(tc, ecore_cxx_task_destroying_outer_cancels_inner_wait);
  tcase_add_test(tc, ecore_cxx_task_latest_cancels_before_it_starts);
  tcase_add_test(tc, ecore_cxx_task_latest_cancel_from_inside);
  tcase_add_test(tc, ecore_cxx_task_latest_run_from_inside);
  tcase_add_test(tc, ecore_cxx_task_self_cancel_does_not_start_nested);
  tcase_add_test(tc, ecore_cxx_task_inner_ends_after_outer_destroyed);
  tcase_add_test(tc, ecore_cxx_task_inner_waits_after_outer_destroyed);
  tcase_add_test(tc, ecore_cxx_task_destroyed_on_throwing_await_suspend);
  tcase_add_test(tc, ecore_cxx_task_awaiting_a_started_task_throws);
  tcase_add_test(tc, ecore_cxx_task_awaiting_an_empty_task_throws);
  tcase_add_test(tc, ecore_cxx_task_escaped_exception_logged);
  tcase_add_test(tc, ecore_cxx_task_awaited_task_belongs_to_the_awaiting_task);
  tcase_add_test(tc, ecore_cxx_task_resumed_with_ecanceled_by_shutdown);
}
