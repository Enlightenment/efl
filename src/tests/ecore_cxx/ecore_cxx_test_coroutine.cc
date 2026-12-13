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
/* co_await over Eina_Future, from C++20.
 *
 * EFL itself is built as C++11 and stays that way: the coroutine support in
 * eina_future.hh is declared only when the *consumer's* compiler is in C++20
 * mode, which is the situation this file reproduces. A C++11 consumer sees
 * none of it and is unaffected.
 *
 * Every case records that it got to the other side: a coroutine that never
 * resumes is a test that passes by doing nothing.
 */
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Ecore.hh>
#include <Efl.hh>
#include <Eina.hh>

#include <coroutine>
#include <string>
#include <type_traits>

#include "ecore_cxx_suite.h"

/* The smallest coroutine return type that will hold still: eager, and it
   cleans itself up. Enough to drive co_await; not a general task type. */
struct eager
{
   struct promise_type
   {
      eager get_return_object() { return {}; }
      std::suspend_never initial_suspend() const noexcept { return {}; }
      std::suspend_never final_suspend() const noexcept { return {}; }
      void return_void() const noexcept {}
      void unhandled_exception() const noexcept {}
   };
};

static Eina_Future_Scheduler*
scheduler_of(efl::Loop const& loop)
{
   return efl::ecore::future_scheduler_get(loop);
}

static void
quit_on_next_job(efl::Loop& loop)
{
   loop.job().then([&loop] (efl::eina::value_view)
                   { loop.quit(efl::eina::value_view(0)); });
}

/* A future that resolves reaches the line after the co_await. */
static bool resumed = false;

static eager
awaiting(efl::Loop& loop)
{
   co_await loop.job();
   resumed = true;
   loop.quit(efl::eina::value_view(0));
}

EFL_START_TEST(ecore_cxx_coroutine_resumes)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  resumed = false;
  awaiting(loop);
  loop.begin();
  ck_assert(resumed);
}
EFL_END_TEST

/* A future that resolves to a value hands it over, typed. */
static int got = 0;

static eager
awaiting_a_value(efl::Loop& loop)
{
   efl::eina::promise<int> p(scheduler_of(loop));
   efl::eina::future<int> f = p.future_get();

   p.resolve(efl::eina::value(7));

   got = co_await std::move(f);
   loop.quit(efl::eina::value_view(0));
}

EFL_START_TEST(ecore_cxx_coroutine_typed_value)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  got = 0;
  awaiting_a_value(loop);
  loop.begin();
  ck_assert_int_eq(got, 7);
}
EFL_END_TEST

/* A rejection arrives as an exception, because a coroutine body reads as
   straight-line code and that is where a failure belongs. */
static Eina_Error caught = 0;
static bool resumed_normally = false;

static eager
awaiting_a_failure(efl::Loop& loop)
{
   efl::eina::promise<int> p(scheduler_of(loop));
   efl::eina::future<int> f = p.future_get();

   p.reject(EACCES);

   try
     {
        (void) co_await std::move(f);
        resumed_normally = true;
     }
   catch (efl::eina::system_error const& e)
     {
        caught = e.code().value();
     }

   loop.quit(efl::eina::value_view(0));
}

EFL_START_TEST(ecore_cxx_coroutine_failure_throws)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  caught = 0;
  resumed_normally = false;
  awaiting_a_failure(loop);
  loop.begin();
  ck_assert(!resumed_normally);
  ck_assert_int_eq(caught, EACCES);
}
EFL_END_TEST

/* A future that holds nothing is what a C call hands back when it could not
   make one. It is not a success: the coroutine is not suspended and the
   co_await throws, for a typed future and for a void one. */
static Eina_Error empty_caught = 0;
static Eina_Error empty_void_caught = 0;
static bool empty_resumed_normally = false;

static eager
awaiting_an_empty_future()
{
   try
     {
        (void) co_await efl::eina::future<int>{};
        empty_resumed_normally = true;
     }
   catch (efl::eina::system_error const& e)
     {
        empty_caught = e.code().value();
     }

   try
     {
        co_await efl::eina::future<void>{};
        empty_resumed_normally = true;
     }
   catch (efl::eina::system_error const& e)
     {
        empty_void_caught = e.code().value();
     }
}

EFL_START_TEST(ecore_cxx_coroutine_empty_future_throws)
{
  efl::ecore::ecore_init init;

  empty_caught = 0;
  empty_void_caught = 0;
  empty_resumed_normally = false;
  awaiting_an_empty_future();
  ck_assert(!empty_resumed_normally);
  ck_assert_int_eq(empty_caught, EINVAL);
  ck_assert_int_eq(empty_void_caught, EINVAL);
}
EFL_END_TEST

/* What co_await hands back for every kind of future the generator makes.
   Only a T that an Eina_Value holds comes back as a T; any other comes back
   as an owned value, which is where a value_view, an object, a struct or a
   range lands. The point is that every one of them compiles, resumes, and
   gives back what the future resolved to. */
template <typename T>
static eager
awaiting_a_kind(efl::Loop& loop, efl::eina::value resolved,
                efl::eina::value* out, bool* done)
{
   efl::eina::promise<T> p(scheduler_of(loop));
   efl::eina::future<T> f = p.future_get();

   p.resolve(std::move(resolved));

   auto r = co_await std::move(f);
   static_assert(std::is_same<decltype(r), efl::eina::value>::value,
                 "a future of something an Eina_Value cannot hold gives a value");
   *out = std::move(r);
   *done = true;
   loop.quit(efl::eina::value_view(0));
}

template <typename T>
static void
await_kind_resolved_to_an_int(efl::Loop& loop)
{
  efl::eina::value out(nullptr);
  bool done = false;

  awaiting_a_kind<T>(loop, efl::eina::value(7), &out, &done);
  loop.begin();
  ck_assert(done);
  ck_assert(out.native_handle() != nullptr);
  ck_assert_int_eq(efl::eina::get<int>(efl::eina::value_view(out.native_handle())), 7);
}

#define KIND_TEST(name, type) \
EFL_START_TEST(ecore_cxx_coroutine_kind_##name) \
{ \
  efl::ecore::ecore_init init; \
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get()); \
  \
  await_kind_resolved_to_an_int<type>(loop); \
} \
EFL_END_TEST

KIND_TEST(value_view, efl::eina::value_view)
KIND_TEST(range_array_object, efl::eina::range_array<efl::Object>)
KIND_TEST(stat, Eina_Stat)
KIND_TEST(rect, Eina_Rect)
KIND_TEST(file, Eina_File*)
KIND_TEST(strbuf_view, efl::eina::strbuf_view)
KIND_TEST(content, Eina_Content)

/* An object is what a future of an object resolves to, and it comes back as
   the value that holds it. */
template <typename T>
static void
await_kind_resolved_to_an_object(efl::Loop& loop)
{
  efl::eina::value out(nullptr);
  bool done = false;
  efl::io::Buffer object(efl::eo::instantiate);

  awaiting_a_kind<T>(loop, efl::eina::value(::eina_value_object_new(object._eo_ptr())),
                     &out, &done);
  loop.begin();
  ck_assert(done);
  ck_assert(out.native_handle() != nullptr);
  ck_assert_ptr_eq(::eina_value_type_get(out.native_handle()), EINA_VALUE_TYPE_OBJECT);
}

EFL_START_TEST(ecore_cxx_coroutine_kind_object)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  await_kind_resolved_to_an_object<efl::Object>(loop);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_coroutine_kind_gfx_entity)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  await_kind_resolved_to_an_object<efl::gfx::Entity>(loop);
}
EFL_END_TEST

/* The binding's own all() and race(). */
static bool all_done = false;
static unsigned all_count = 0;

static eager
awaiting_all(efl::Loop& loop)
{
   efl::eina::promise<int> a(scheduler_of(loop)), b(scheduler_of(loop));
   auto joined = efl::eina::all(a.future_get(), b.future_get());

   a.resolve(efl::eina::value(1));
   b.resolve(efl::eina::value(2));

   auto r = co_await std::move(joined);
   static_assert(std::is_same<decltype(r), efl::eina::value>::value,
                 "all() gives a value");
   all_count = ::eina_value_array_count(r.native_handle());
   all_done = true;
   loop.quit(efl::eina::value_view(0));
}

EFL_START_TEST(ecore_cxx_coroutine_all)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  all_done = false;
  all_count = 0;
  awaiting_all(loop);
  loop.begin();
  ck_assert(all_done);
  ck_assert_uint_eq(all_count, 2);
}
EFL_END_TEST

static bool race_done = false;
static unsigned race_index = 99;

static eager
awaiting_race(efl::Loop& loop)
{
   efl::eina::promise<int> a(scheduler_of(loop)), b(scheduler_of(loop));
   auto raced = efl::eina::race(a.future_get(), b.future_get());

   b.resolve(efl::eina::value(2));

   auto r = co_await std::move(raced);
   static_assert(std::is_same<decltype(r), efl::eina::value>::value,
                 "race() gives a value");
   race_index = efl::eina::race_result_get(efl::eina::value_view(r.native_handle())).index;
   race_done = true;
   loop.quit(efl::eina::value_view(0));
}

EFL_START_TEST(ecore_cxx_coroutine_race)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  race_done = false;
  race_index = 99;
  awaiting_race(loop);
  loop.begin();
  ck_assert(race_done);
  ck_assert_uint_eq(race_index, 1);
}
EFL_END_TEST

/* A coroutine that is destroyed while suspended must cancel what it waits
   on, and must not be resumed to find out. */
struct owned
{
   struct promise_type
   {
      owned get_return_object()
      { return owned{std::coroutine_handle<promise_type>::from_promise(*this)}; }
      std::suspend_never initial_suspend() const noexcept { return {}; }
      std::suspend_always final_suspend() const noexcept { return {}; }
      void return_void() const noexcept {}
      void unhandled_exception() const noexcept {}
   };

   std::coroutine_handle<promise_type> handle;

   explicit owned(std::coroutine_handle<promise_type> h) : handle(h) {}
   owned(owned&& o) noexcept : handle(o.handle) { o.handle = nullptr; }
   owned(owned const&) = delete;
   ~owned() { if (handle) handle.destroy(); }
};

static bool hook_ran = false;
static bool resumed_after = false;

static owned
waiting_on(efl::eina::future<int> f)
{
   (void) co_await std::move(f);
   resumed_after = true;
}

static owned
waiting_on_void(efl::eina::future<void> f)
{
   co_await std::move(f);
   resumed_after = true;
}

static owned
waiting_on_timer(efl::Loop& loop)
{
   co_await loop.timeout(10.0);
   resumed_after = true;
}

EFL_START_TEST(ecore_cxx_coroutine_destroyed_cancels)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  hook_ran = false;
  resumed_after = false;
  efl::eina::promise<int> p(scheduler_of(loop), [] { hook_ran = true; });
  {
     owned o = waiting_on(p.future_get());
     ck_assert(!hook_ran);
  }
  ck_assert(hook_ran);
  ck_assert(!resumed_after);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_coroutine_destroyed_void_cancels)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  hook_ran = false;
  resumed_after = false;
  efl::eina::promise<int> p(scheduler_of(loop), [] { hook_ran = true; });
  {
     owned o = waiting_on_void(efl::eina::future<void>{p.future_get().release()});
  }
  ck_assert(hook_ran);
  ck_assert(!resumed_after);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_coroutine_destroyed_timer_does_not_resume)
{
  efl::ecore::ecore_init init;
  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());

  resumed_after = false;
  {
     owned o = waiting_on_timer(loop);
  }
  quit_on_next_job(loop);
  loop.begin();
  ck_assert(!resumed_after);
}
EFL_END_TEST

void
ecore_cxx_test_coroutine(TCase* tc)
{
  tcase_add_test(tc, ecore_cxx_coroutine_resumes);
  tcase_add_test(tc, ecore_cxx_coroutine_typed_value);
  tcase_add_test(tc, ecore_cxx_coroutine_failure_throws);
  tcase_add_test(tc, ecore_cxx_coroutine_empty_future_throws);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_value_view);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_object);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_gfx_entity);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_range_array_object);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_stat);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_rect);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_file);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_strbuf_view);
  tcase_add_test(tc, ecore_cxx_coroutine_kind_content);
  tcase_add_test(tc, ecore_cxx_coroutine_all);
  tcase_add_test(tc, ecore_cxx_coroutine_race);
  tcase_add_test(tc, ecore_cxx_coroutine_destroyed_cancels);
  tcase_add_test(tc, ecore_cxx_coroutine_destroyed_void_cancels);
  tcase_add_test(tc, ecore_cxx_coroutine_destroyed_timer_does_not_resume);
}
