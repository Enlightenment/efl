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
#ifndef EINA_PROMISE_HH_
#define EINA_PROMISE_HH_

#include <Eina.h>

#include <exception>
#include <functional>
#include <utility>

#include "eina_value.hh"
#include "eina_future.hh"

namespace efl { namespace eina {

namespace _impl {

/**
 * Outlives the C++ promise on purpose. Eina keeps the cancel callback's data
 * pointer for as long as the Eina_Promise is alive, and a promise can be
 * cancelled from the other end at any time, so what the callback writes to
 * has to be reachable even if the promise object has gone. It is released by
 * whichever happens: the cancellation, or the promise being finished.
 */
struct promise_state
{
   Eina_Promise* p;
   bool cancelled;
   std::function<void()> on_cancel;

   static void cancel(void* data, Eina_Promise const* dead EINA_UNUSED)
   {
      promise_state* self = static_cast<promise_state*>(data);

      /* Eina frees the promise itself on cancellation; what is left is to
         stop the C++ side from touching it. */
      self->p = nullptr;
      self->cancelled = true;

      /* The hook may destroy the promise, and the state with it, so it runs
         from a local and nothing here looks at self afterwards. */
      std::function<void()> hook(std::move(self->on_cancel));
      /* The hook is called from C: nothing may unwind through it. */
      if (hook)
        {
           try { hook(); }
           catch (std::exception const& e)
             {
                ::eina_log_print(EINA_LOG_DOMAIN_GLOBAL, EINA_LOG_LEVEL_ERR,
                                 __FILE__, __func__, __LINE__,
                                 "a promise cancel hook threw: %s", e.what());
             }
           catch (...)
             {
                ::eina_log_print(EINA_LOG_DOMAIN_GLOBAL, EINA_LOG_LEVEL_ERR,
                                 __FILE__, __func__, __LINE__,
                                 "a promise cancel hook threw an unknown exception");
             }
        }
   }
};

}

/**
 * @addtogroup Eina_Cxx_Content_Group
 *
 * @{
 */

/**
 * @brief The writing end of a @ref future.
 *
 * Make one, hand @ref future_get to whoever is waiting, and call @ref resolve
 * or @ref reject when the answer is known:
 *
 * @code
 * efl::eina::promise<int> p(efl::ecore::future_scheduler_get(loop));
 * efl::eina::future<int> f = p.future_get();
 *
 * f.then([] (value_view v) { std::cout << v << "\n"; });
 * // ... later, when the work is done
 * p.resolve(efl::eina::value(42));
 * @endcode
 *
 * The scheduler says which loop the handlers run on; get one from the loop
 * with @c efl::ecore::future_scheduler_get. It is a constructor argument rather
 * than something this works out for itself, because eina_cxx knows nothing
 * about Eo and should not have to.
 *
 * @par Cancellation and destruction
 *
 * Whoever holds the future can give up on it, which cancels the promise from
 * the other end. After that @ref resolve and @ref reject do nothing and
 * @ref valid is false, so a producer that finishes late does not write into a
 * promise that is gone.
 *
 * @par Stopping the work
 *
 * Code that wraps an asynchronous C API usually has something to free or
 * abort when nobody wants the answer any more. Give the promise a callable
 * and it runs, once, when the future side cancels:
 *
 * @code
 * Ecore_Con_Url* url = ::ecore_con_url_new("https://example.org/");
 * efl::eina::promise<void> p(scheduler, [url] { ::ecore_con_url_free(url); });
 * @endcode
 *
 * It runs whenever eina cancels the promise from the other end: the future
 * is given up on, the loop or scheduler is torn down with the promise still
 * pending, or @c eina_future_new fails. It does not run when the promise is
 * resolved or rejected, nor when the promise is destroyed unanswered: in
 * those cases the producer is the one ending things and already knows. It may
 * destroy the promise, or whatever owns it. It is called from C, so an
 * exception it throws is caught and logged at ERR level with the eina log.
 *
 * Destroying a promise that was never answered rejects it with @c ECANCELED,
 * for the same reason the standard library calls that a broken promise:
 * whoever is waiting should be told, not left waiting.
 */
template <typename T>
struct promise
{
   typedef Eina_Promise* native_handle_type;

   /** @brief Create a promise whose handlers run on @p scheduler. */
   explicit promise(Eina_Future_Scheduler* scheduler)
     : _state(new _impl::promise_state{nullptr, false, nullptr})
   {
      _state->p = ::eina_promise_new(scheduler, &_impl::promise_state::cancel, _state);

      if (!_state->p)
        {
           delete _state;
           _state = nullptr;
        }
   }

   /**
    * @brief Create a promise that calls @p on_cancel, as @c void(), once if
    * the future side cancels it. See "Stopping the work" above.
    */
   template <typename F>
   promise(Eina_Future_Scheduler* scheduler, F on_cancel)
     : _state(new _impl::promise_state{nullptr, false, std::function<void()>(std::move(on_cancel))})
   {
      _state->p = ::eina_promise_new(scheduler, &_impl::promise_state::cancel, _state);

      if (!_state->p)
        {
           delete _state;
           _state = nullptr;
        }
   }

   promise(promise const&) = delete;
   promise& operator=(promise const&) = delete;

   promise(promise&& other) noexcept : _state(other._state)
   {
      other._state = nullptr;
   }

   promise& operator=(promise&& other) noexcept
   {
      _finish();
      _state = other._state;
      other._state = nullptr;
      return *this;
   }

   ~promise()
   {
      _finish();
   }

   /** @brief Whether this still has an answer to give. */
   bool valid() const { return _state && _state->p; }

   explicit operator bool() const { return valid(); }

   /** @brief Whether the other end gave up. */
   bool cancelled() const { return _state && _state->cancelled; }

   /** @brief The native handle, still owned by this object. */
   native_handle_type native_handle() const { return _state ? _state->p : nullptr; }

   /**
    * @brief The reading end.
    *
    * Ask once: a promise has one future, and the second call comes back
    * holding nothing.
    */
   future<T> future_get()
   {
      if (!valid()) return future<T>{};
      return future<T>{ ::eina_future_new(_state->p)};
   }

   /**
    * @brief Answer with @p v.
    *
    * Does nothing to a promise that was already answered or cancelled. The
    * value is handed over: eina takes what it is given.
    */
   void resolve(value v)
   {
      if (!valid()) return;

      Eina_Value out = EINA_VALUE_EMPTY;

      if (v.native_handle() && !::eina_value_copy(v.native_handle(), &out))
        {
           reject(ENOMEM);
           return;
        }

      Eina_Promise* p = _state->p;
      _finish_with([p, &out] { ::eina_promise_resolve(p, out); });
   }

   /** @brief Answer with a failure. Does nothing to a promise already
    *  answered or cancelled. */
   void reject(Eina_Error err)
   {
      if (!valid()) return;

      Eina_Promise* p = _state->p;
      _finish_with([p, err] { ::eina_promise_reject(p, err); });
   }

private:
   /* Resolving and rejecting both hand the promise to eina, which frees it,
      so the state stops tracking it first -- and stops being reachable from
      the cancel callback, which cannot fire on a promise that is gone. */
   void _release()
   {
      delete _state;
      _state = nullptr;
   }

   /* The state outlives the eina call: when eina cannot set the value up it
      cancels the promise, which calls back with the state. The hook is
      dropped first, since the producer is the one ending things. */
   template <typename G>
   void _finish_with(G call)
   {
      _impl::promise_state* st = _state;
      _state = nullptr;
      st->on_cancel = nullptr;
      call();
      delete st;
   }

   void _finish()
   {
      if (valid()) reject(ECANCELED);
      else if (_state) { delete _state; _state = nullptr; }
   }

   _impl::promise_state* _state;
};

/**
 * @}
 */

} }

#endif
