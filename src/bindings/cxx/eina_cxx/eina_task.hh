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
#ifndef EINA_TASK_HH_
#define EINA_TASK_HH_

#include <Eina.h>

#include "eina_future.hh"
#include "eina_error.hh"

#if defined(__cpp_impl_coroutine) && __cpp_impl_coroutine >= 201902L

#include <coroutine>
#include <cerrno>
#include <exception>
#include <stdexcept>
#include <optional>
#include <type_traits>
#include <utility>

namespace efl { namespace eina {

/**
 * @addtogroup Eina_Cxx_Content_Group
 *
 * @{
 */

template <typename T> class task;

namespace _impl {

/**
 * The part of a task's promise that does not depend on its result type.
 *
 * A task can be destroyed by its owner while its own body is executing (a
 * handler the task triggered cancels the task that is running it). Destroying
 * a frame that is executing is undefined behaviour, so every suspension of the
 * body goes through @c await_transform (and @c final_suspend) which keep
 * @c running up to date: @c running is true from a resume until the body
 * suspends again. A destruction asked for while @c running is true is only
 * recorded, and carried out by the very next suspension.
 */
struct task_promise_base
{
   std::coroutine_handle<> self;
   std::coroutine_handle<> continuation;
   std::exception_ptr      error;
   bool                    started = false;
   bool                    running = false;
   bool                    destroy_requested = false;

   /** Destroy the frame now, or at the next suspension if it is executing. */
   void destroy()
   {
      if (running) destroy_requested = true;
      else self.destroy();
   }

   std::suspend_always initial_suspend() const noexcept { return {}; }

   void unhandled_exception() noexcept { error = std::current_exception(); }

   /** Logs what escaped a task nobody is awaiting; cancellation is silent. */
   void report_escaped() const
   {
      try { std::rethrow_exception(error); }
      catch (system_error const& e)
        {
           if (e.code().value() == ECANCELED) return;
           ::eina_log_print(EINA_LOG_DOMAIN_GLOBAL, EINA_LOG_LEVEL_ERR,
                            __FILE__, __func__, __LINE__,
                            "a task ended with an exception: %s", e.what());
        }
      catch (std::exception const& e)
        {
           ::eina_log_print(EINA_LOG_DOMAIN_GLOBAL, EINA_LOG_LEVEL_ERR,
                            __FILE__, __func__, __LINE__,
                            "a task ended with an exception: %s", e.what());
        }
      catch (...)
        {
           ::eina_log_print(EINA_LOG_DOMAIN_GLOBAL, EINA_LOG_LEVEL_ERR,
                            __FILE__, __func__, __LINE__,
                            "a task ended with an unknown exception");
        }
   }

   struct final_awaiter
   {
      bool await_ready() const noexcept { return false; }

      /* Symmetric transfer to whoever awaits the task. The frame stays
         alive, holding the result, until its owner lets go -- unless the
         owner already did, in which case this is the moment it is carried
         out, and nobody is left to be told. */
      template <typename P>
      std::coroutine_handle<> await_suspend(std::coroutine_handle<P> h) const noexcept
      {
         task_promise_base& p = h.promise();
         p.running = false;
         if (p.destroy_requested)
           {
              h.destroy();
              return std::noop_coroutine();
           }
         if (p.continuation) return p.continuation;
         if (p.error) p.report_escaped();
         return std::noop_coroutine();
      }

      void await_resume() const noexcept {}
   };

   /**
    * Wraps whatever the body awaits so that the suspension is seen.
    *
    * The flag goes down before the inner await_suspend (once that has run the
    * frame may be resumed by anybody) and comes back up in await_resume. A
    * destruction asked for while the body ran is carried out here, before the
    * inner awaiter is started, so the frame is never resumed or transferred
    * from once its owner let go. The inner awaiter, destroyed with the frame,
    * cancels whatever it holds.
    */
   template <typename Aw>
   struct tracked
   {
      Aw                 aw;
      task_promise_base* promise;

      template <typename Make>
      tracked(Make make, task_promise_base* p) : aw(make()), promise(p) {}

      bool await_ready() { return aw.await_ready(); }

      template <typename P>
      auto await_suspend(std::coroutine_handle<P> h)
         -> decltype(aw.await_suspend(h))
      {
         using R = decltype(aw.await_suspend(h));
         task_promise_base* p = promise;

         p->running = false;

         /* Asked for while the body ran, and checked before the inner
            awaiter is touched: it never gets to register, a nested task
            never gets to start, and nothing can resume the frame behind
            our back. Only possible while running was true. */
         if (p->destroy_requested)
           {
              h.destroy();
              if constexpr (std::is_void_v<R>) return;
              else if constexpr (std::is_same_v<R, bool>) return true;
              else return std::coroutine_handle<>(std::noop_coroutine());
           }

         /* An exception from the inner await_suspend resumes the frame at
            once with the exception: the body is running again (and may
            destroy its own task from its handler), so say so first. */
         try
           {
              if constexpr (std::is_void_v<R>)
                aw.await_suspend(h);
              else if constexpr (std::is_same_v<R, bool>)
                {
                   bool suspended = aw.await_suspend(h);
                   if (!suspended) p->running = true;
                   return suspended;
                }
              else
                return aw.await_suspend(h);
           }
         catch (...)
           {
              p->running = true;
              throw;
           }
      }

      decltype(auto) await_resume()
      {
         promise->running = true;
         return aw.await_resume();
      }
   };

   template <typename A>
   static decltype(auto) _awaiter_of(A&& a)
   {
      if constexpr (requires { std::forward<A>(a).operator co_await(); })
        return std::forward<A>(a).operator co_await();
      else if constexpr (requires { operator co_await(std::forward<A>(a)); })
        return operator co_await(std::forward<A>(a));
      else
        return std::forward<A>(a);
   }

   template <typename A>
   auto await_transform(A&& a)
   {
      auto make = [&a]() -> decltype(auto) { return _awaiter_of(std::forward<A>(a)); };
      return tracked<decltype(make())>(make, this);
   }
};

template <typename T>
struct task_promise : task_promise_base
{
   std::optional<T> result;

   task<T> get_return_object();
   task_promise_base::final_awaiter final_suspend() const noexcept { return {}; }

   template <typename U>
   void return_value(U&& v) { result.emplace(std::forward<U>(v)); }
};

template <>
struct task_promise<void> : task_promise_base
{
   task<void> get_return_object();
   task_promise_base::final_awaiter final_suspend() const noexcept { return {}; }
   void return_void() const noexcept {}
};

}

/**
 * @brief A coroutine that can be cancelled by letting go of it.
 *
 * @code
 * efl::eina::task<int> answer(efl::Loop& loop)
 * {
 *    co_await loop.job();
 *    co_return 42;
 * }
 *
 * efl::eina::task<void> ask(efl::Loop& loop)
 * {
 *    int v = co_await answer(loop);   // 42, or what answer() threw
 * }
 * @endcode
 *
 * A task is lazy: the body does not run until @ref start (or @ref latest::run)
 * is called, so an owner can cancel the previous task before the new one gets
 * to touch anything. It is move-only and owns its coroutine frame, and
 * destroying the task destroys the frame: everything in scope is destroyed
 * as it is on any return, and a future the task was waiting on is cancelled
 * (see @c operator @c co_await on @ref future) once the body has awaited it.
 * A future handed to a task that never starts is dropped, not cancelled:
 * @c efl::eina::future has no destructor. Cancelling is nothing more than
 * letting go.
 *
 * Inside another task, @c co_await on a task gives its result, or throws what
 * it threw; the awaited task is started by that. The task is consumed by it,
 * as a future is: it moves into the awaiting task, which owns it from then
 * on, so destroying the awaiting task destroys the awaited one wherever it
 * is suspended, and the awaited one is never left holding the way back to a
 * frame that is gone. Awaiting a task that was already started and has not
 * ended throws @c std::logic_error and leaves it alone: something else owns
 * its run, and could outlive the awaiting task or end it first, so there is
 * no one place to resume when it ends. A task that has ended can be awaited
 * for its outcome. Awaiting an empty task throws @c std::logic_error too.
 *
 * An exception that escapes a task nobody awaits ends the task and is logged
 * with the eina log at ERR level, except @c ECANCELED, which is how a
 * cancellation looks and is not an error.
 *
 * A task may be destroyed while its own body is executing, for instance by a
 * handler that the body triggered. The frame is then destroyed when the body
 * next suspends or ends, never under its own feet.
 *
 * Only declared when the compiler defines @c __cpp_impl_coroutine, that is
 * when the translation unit is built as C++20 or later. EFL itself stays
 * C++11; a consumer opts in per translation unit.
 */
template <typename T = void>
class task
{
public:
   static_assert(!std::is_reference_v<T>, "a task cannot produce a reference");

   using promise_type = _impl::task_promise<T>;

   task() noexcept = default;
   task(task&& o) noexcept : _h(std::exchange(o._h, nullptr)) {}
   task(task const&) = delete;
   task& operator=(task const&) = delete;

   task& operator=(task&& o) noexcept
   {
      if (this != &o)
        {
           _release();
           _h = std::exchange(o._h, nullptr);
        }
      return *this;
   }

   ~task() { _release(); }

   /** @brief Runs the body to its first suspension; nothing if started. */
   void start()
   {
      if (!_h) return;
      auto& p = _h.promise();
      if (p.started) return;
      p.started = true;
      p.running = true;
      _h.resume();
   }

   /** @brief Whether the body has run to its end (or thrown). */
   bool done() const { return _h && _h.done(); }

   /** @brief Whether this holds a task at all. */
   explicit operator bool() const noexcept { return _h != nullptr; }

   /** @brief What @c co_await on a task does: start it, then read its outcome. */
   auto operator co_await() &&
   {
      /* Thrown here, before the task is taken, the error comes out of the
         co_await before the awaiting frame is handed to anybody and the task
         that is running is left to whoever runs it. */
      if (_h && !_h.done() && _h.promise().started)
        throw std::logic_error("co_await on an efl::eina::task that is already running");

      struct awaiter
      {
         /* Owned, not referred to: the awaiter lives in the awaiting frame, and
            a task that outlived that frame would end by resuming it. */
         task t;

         bool await_ready() const
         {
            return !t._h || t._h.done();
         }

         std::coroutine_handle<>
         await_suspend(std::coroutine_handle<> outer) const noexcept
         {
            auto& p = t._h.promise();
            p.continuation = outer;
            p.started = true;
            p.running = true;
            return t._h;
         }

         T await_resume()
         {
            if (!t._h) throw std::logic_error("co_await on an empty efl::eina::task");
            auto& p = t._h.promise();
            if (p.error) std::rethrow_exception(p.error);
            if constexpr (!std::is_void_v<T>) return std::move(*p.result);
         }
      };
      return awaiter{std::move(*this)};
   }

private:
   friend struct _impl::task_promise<T>;

   explicit task(std::coroutine_handle<promise_type> h) noexcept : _h(h) {}

   void _release() noexcept
   {
      if (!_h) return;
      auto h = std::exchange(_h, nullptr);
      h.promise().destroy();
   }

   std::coroutine_handle<promise_type> _h;
};

namespace _impl {

template <typename T>
task<T> task_promise<T>::get_return_object()
{
   auto h = std::coroutine_handle<task_promise<T>>::from_promise(*this);
   self = h;
   return task<T>{h};
}

inline task<void> task_promise<void>::get_return_object()
{
   auto h = std::coroutine_handle<task_promise<void>>::from_promise(*this);
   self = h;
   return task<void>{h};
}

}

/**
 * @brief Runs one task at a time, the newest.
 *
 * @code
 * efl::eina::latest searching;
 *
 * void on_text_changed(std::string city)
 * {
 *    searching.run(search(city));   // whatever was running is cancelled first
 * }
 * @endcode
 *
 * @ref run destroys the task being held before it starts the new one, so the
 * old search is gone, and has undone whatever it had set up in its scope,
 * before the new one touches the screen. There is no flag to check for "is
 * this answer still the current one": a task that is not the latest does not
 * exist.
 *
 * One exception: when @ref run is called from inside the running task itself
 * (a handler the body triggered, say), that task cannot be destroyed under
 * its own feet. Its body keeps running until its next suspension or its end,
 * which is after the new task has started.
 */
class latest
{
public:
   latest() = default;
   latest(latest const&) = delete;
   latest& operator=(latest const&) = delete;
   ~latest() { cancel(); }

   /** @brief Cancels the current task, then starts @p t. */
   void run(task<void> t)
   {
      cancel();
      _current = std::move(t);
      _current.start();
   }

   /** @brief Cancels the current task, if any. */
   void cancel()
   {
      /* Moved out first: destroying the task may run code that looks back
         at this object. */
      task<void> old = std::move(_current);
   }

   /** @brief Whether a task is held and has not finished. */
   bool running() const { return _current && !_current.done(); }

private:
   task<void> _current;
};

/**
 * @}
 */

} }

#endif

#endif
