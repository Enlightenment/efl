/*
 * Copyright 2019 by its authors. See AUTHORS.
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
#ifndef EINA_FUTURE_HH_
#define EINA_FUTURE_HH_

#include <Eina.h>

#include <cerrno>
#include <utility>
#include <memory>
#include <type_traits>

#include "eina_value.hh"
#include "eina_error.hh"

#if defined(__cpp_impl_coroutine) && __cpp_impl_coroutine >= 201902L
# include <coroutine>
#endif

namespace efl { namespace eina {

namespace _impl {

/**
 * The error a future is rejected with when a C++ handler throws. Letting an
 * exception cross back into C is undefined, so it becomes a rejection with a
 * name somebody can grep for.
 */
inline Eina_Error future_exception_error()
{
   static Eina_Error err = ::eina_error_msg_register
     ("efl::eina::future handler threw an exception");
   return err;
}

/** Passes the value through: a handler that returns nothing does not change
 * what the rest of the chain sees. */
template <typename F>
Eina_Value call_handler(F& f, Eina_Value const v, std::true_type)
{
   f(value_view(v));
   return v;
}

/** A handler that returns a value replaces what the rest of the chain sees.
 * Copied rather than moved: the chain takes ownership of what comes back and
 * the eina::value the handler built owns what it holds. */
template <typename F>
Eina_Value call_handler(F& f, Eina_Value const v, std::false_type)
{
   value out = f(value_view(v));
   Eina_Value copy = EINA_VALUE_EMPTY;

   if (!out.native_handle()) return v;
   if (!::eina_value_copy(out.native_handle(), &copy))
     return ::eina_value_error_init(ENOMEM);

   return copy;
}

template <typename F>
Eina_Value guarded_call(F& f, Eina_Value const v)
{
   typedef typename std::is_void<decltype(f(std::declval<value_view>()))>::type returns_nothing;

#ifdef EFL_CXX_NO_EXCEPTIONS
   return call_handler(f, v, returns_nothing{});
#else
   try
     {
        return call_handler(f, v, returns_nothing{});
     }
   catch (...)
     {
        return ::eina_value_error_init(future_exception_error());
     }
#endif
}

/**
 * Holds the callable a future was given until the future resolves, and hands
 * the resolved value to it. Eina calls the callback exactly once and expects
 * the data freed there, which is what makes deleting itself safe.
 */
template <typename F>
struct future_handler
{
   F f;

   static Eina_Value call(void* data, Eina_Value const v,
                          Eina_Future const* dead_future EINA_UNUSED)
   {
      future_handler* self = static_cast<future_handler*>(data);
      Eina_Value ret = guarded_call(self->f, v);

      delete self;
      return ret;
    }
};

/** Builds the description eina wants for one handler, with the handler
 * itself on the heap where the trampoline can find it. */
template <typename F>
Eina_Future_Desc make_desc(F f)
{
   Eina_Future_Desc desc = {};

   desc.cb = &future_handler<F>::call;
   desc.data = new future_handler<F>{std::move(f)};
   desc.storage = nullptr;

   return desc;
}

/** Whether @p F can be called with an argument of type @p Arg. */
template <typename F, typename Arg>
struct callable_with
{
   template <typename U>
   static auto test(int) -> decltype(std::declval<U&>()(std::declval<Arg>()),
                                     std::true_type{});
   template <typename U>
   static std::false_type test(...);

   typedef decltype(test<F>(0)) type;
   static const bool value = type::value;
};

/** Nothing is callable with void, and declval<void>() would not compile. */
template <typename F>
struct callable_with<F, void> : std::false_type {};

/** Whether @p T is a type an Eina_Value can be asked to hold. */
template <typename T>
struct maps_to_value_type
{
   static const bool value = _eina_value_traits<T>::is_specialized::value;
};
template <>
struct maps_to_value_type<void> : std::false_type {};

/** As call_handler, for a handler that takes the resolved @c T itself. The
 * value's type was already checked by eina against success_type, so the get
 * cannot be asked for something that is not there. */
template <typename T, typename S>
Eina_Value call_typed_handler(S& f, Eina_Value const v, std::true_type)
{
   f(::efl::eina::get<T>(value_view(v)));
   return v;
}

template <typename T, typename S>
Eina_Value call_typed_handler(S& f, Eina_Value const v, std::false_type)
{
   value out = f(::efl::eina::get<T>(value_view(v)));
   Eina_Value copy = EINA_VALUE_EMPTY;

   if (!out.native_handle()) return v;
   if (!::eina_value_copy(out.native_handle(), &copy))
     return ::eina_value_error_init(ENOMEM);

   return copy;
}

/**
 * The two-callback form with a typed success arm. Identical to
 * future_easy_handler except that the success handler is handed a @c T.
 */
template <typename T, typename S, typename E>
struct future_typed_handler
{
   S on_success;
   E on_error;

   static Eina_Value success(void* data, Eina_Value const v)
   {
      future_typed_handler* self = static_cast<future_typed_handler*>(data);
      typedef typename std::is_void
        <decltype(std::declval<S&>()(std::declval<T>()))>::type returns_nothing;

#ifdef EFL_CXX_NO_EXCEPTIONS
      return call_typed_handler<T>(self->on_success, v, returns_nothing{});
#else
      try
        {
           return call_typed_handler<T>(self->on_success, v, returns_nothing{});
        }
      catch (...)
        {
           return ::eina_value_error_init(future_exception_error());
        }
#endif
   }

   static Eina_Value error(void* data, Eina_Error const err)
   {
      future_typed_handler* self = static_cast<future_typed_handler*>(data);

#ifdef EFL_CXX_NO_EXCEPTIONS
      self->on_error(err);
#else
      try
        {
           self->on_error(err);
        }
      catch (...)
        {
           return ::eina_value_error_init(future_exception_error());
        }
#endif
      return ::eina_value_error_init(err);
   }

   static void free(void* data, Eina_Future const* dead_future EINA_UNUSED)
   {
      delete static_cast<future_typed_handler*>(data);
   }
};

/**
 * The same for the two-callback form. eina_future_cb_easy calls at most one
 * of success and error but always calls free, so free is where this dies.
 */
template <typename S, typename E>
struct future_easy_handler
{
   S on_success;
   E on_error;

   static Eina_Value success(void* data, Eina_Value const v)
   {
      future_easy_handler* self = static_cast<future_easy_handler*>(data);
      return guarded_call(self->on_success, v);
   }

   static Eina_Value error(void* data, Eina_Error const err)
   {
      future_easy_handler* self = static_cast<future_easy_handler*>(data);

#ifdef EFL_CXX_NO_EXCEPTIONS
      self->on_error(err);
#else
      try
        {
           self->on_error(err);
        }
      catch (...)
        {
           return ::eina_value_error_init(future_exception_error());
        }
#endif
      /* Rebuilt rather than swallowed: an error handler that says nothing
         leaves the rest of the chain looking at the same failure. */
      return ::eina_value_error_init(err);
   }

   static void free(void* data, Eina_Future const* dead_future EINA_UNUSED)
   {
      delete static_cast<future_easy_handler*>(data);
   }
};

}

/**
 * @addtogroup Eina_Cxx_Content_Group
 *
 * @{
 */

/**
 * @brief The result of an operation that has not finished yet.
 *
 * This wraps an @c Eina_Future. Attach handlers with @ref then; each is called
 * once, and @ref then hands back the next future in the chain so more can
 * follow.
 *
 * @code
 * method.call().then
 *   ([] (value_view reply) { use(reply); },
 *    [] (Eina_Error err) { std::cerr << ::eina_error_msg_get(err) << "\n"; });
 * @endcode
 *
 * @par The template parameter
 *
 * @c T says what the operation means to resolve to -- it is what the .eo file
 * declared. A two-argument @ref then whose success handler takes a @c T gets
 * a @c T, checked by eina before the handler runs; anything else is given a
 * @ref value_view.
 * That is not a shortcut: an @c Eina_Future resolves to an @c Eina_Value whose
 * type is decided at run time, and an operation that fails resolves to an
 * error whatever @c T says, so a handler typed @c T would have nowhere to put
 * it. The two-argument @ref then above is the usual way round that: it
 * separates the two, and its success handler is only called when there is a
 * value. The one-argument form sees both and has to ask:
 *
 * @code
 * f.then([] (value_view v)
 *   {
 *      if (v.type_info() == EINA_VALUE_TYPE_ERROR) { ... }
 *   });
 * @endcode
 *
 * @par Ownership
 *
 * A future is one-shot: @c eina_future_then consumes it, so this type moves
 * and does not copy. Letting one go out of scope without attaching anything
 * leaves it to the loop, which resolves it and drops the answer -- the same
 * thing that happens in C when a caller ignores the return value. Use
 * @ref cancel to say so deliberately.
 *
 * @see all
 */
template <typename T>
struct future
{
   typedef Eina_Future* native_handle_type;

   /** @brief Create a future that holds nothing. */
   future() : _future(nullptr) {}

   /** @brief Take over a native @c Eina_Future. */
   explicit future(Eina_Future* native) : _future(native) {}

   future(future const&) = delete;
   future& operator=(future const&) = delete;

   future(future&& other) noexcept : _future(other._future)
   {
      other._future = nullptr;
   }

   future& operator=(future&& other) noexcept
   {
      _future = other._future;
      other._future = nullptr;
      return *this;
   }

   /** @brief Whether this holds a future at all. */
   bool valid() const { return _future != nullptr; }

   explicit operator bool() const { return valid(); }

   /** @brief The native handle, still owned by this object. */
   native_handle_type native_handle() const { return _future; }

   /**
    * @brief Give up the native handle to the caller.
    *
    * For reaching the C API -- @c eina_future_all and friends have no C++
    * form yet. The caller owns what comes back.
    */
   native_handle_type release()
   {
      native_handle_type f = _future;
      _future = nullptr;
      return f;
   }

   /**
    * @brief Call @p f when the operation finishes, however it finished.
    *
    * @p f is called once, with the resolved value, which may be an error --
    * use the two-argument @ref then to have those separated. Normally it is
    * called later, on the loop the future belongs to, but a future that is
    * cancelled or that cannot be chained calls it before @ref then returns.
    *
    * @p f may return nothing, in which case the value carries on down the
    * chain unchanged, or an @ref value, which replaces it.
    *
    * This consumes the future and hands back the next one in the chain, so
    * handlers can be attached in sequence:
    *
    * @code
    * model.property_set("size", v)
    *   .then([] (value_view result) { std::cout << result << "\n"; })
    *   .then([] (value_view) { std::cout << "and again\n"; });
    * @endcode
    *
    * An exception thrown by @p f is turned into a rejection rather than
    * being let out into C, where it would be undefined.
    */
   template <typename F>
   future<T> then(F f)
   {
      if (!_future) return future<T>{};

      Eina_Future_Desc desc = {};
      desc.cb = &_impl::future_handler<F>::call;
      desc.data = new _impl::future_handler<F>{std::move(f)};
      desc.storage = nullptr;

      return future<T>{ ::eina_future_then_from_desc(release(), desc)};
   }

   /**
    * @brief Call @p on_success or @p on_error, whichever the operation earns.
    *
    * @p on_success is given the value and is called only when there is one;
    * @p on_error is given the @c Eina_Error and is called only when the
    * operation failed, including when it was cancelled (@c ECANCELED). One of
    * the two is called, never both.
    *
    * @code
    * method.call().then
    *   ([] (value_view reply) { use(reply); },
    *    [] (Eina_Error err) { std::cerr << ::eina_error_msg_get(err) << "\n"; });
    * @endcode
    *
    * The failure is passed on to the rest of the chain after @p on_error has
    * seen it, so a later handler still learns the operation failed.
    */
   template <typename S, typename E>
   auto then(S on_success, E on_error)
      -> typename std::enable_if
         <_impl::callable_with<S, value_view>::value, future<T>>::type
   {
      if (!_future) return future<T>{};

      typedef _impl::future_easy_handler<S, E> handler_type;

      Eina_Future_Cb_Easy_Desc easy = {};
      easy.success = &handler_type::success;
      easy.error = &handler_type::error;
      easy.free = &handler_type::free;
      easy.success_type = nullptr;
      easy.data = new handler_type{std::move(on_success), std::move(on_error)};

      return future<T>{ ::eina_future_then_from_desc
                        (release(), ::eina_future_cb_easy_from_desc(easy))};
   }

   /**
    * @brief The same, with @p on_success taking the resolved @c T itself.
    *
    * Selected when @p on_success takes a @c T rather than a @ref value_view,
    * and only when @c T is a type an @c Eina_Value can hold:
    *
    * @code
    * efl::eina::promise<int> p(scheduler);
    * p.future_get().then([] (int n) { std::cout << n << "\n"; },
    *                     [] (Eina_Error e) { report(e); });
    * @endcode
    *
    * The type check is eina's own: @c success_type is set from @c T, so a
    * future that resolves to something else is routed to @p on_error with
    * @c EINVAL rather than reaching @p on_success at all. That is also what
    * makes the conversion inside safe -- by the time the success handler runs,
    * the value is known to hold a @c T.
    *
    * A failure still reaches @p on_error whatever @c T says, and is passed on
    * to the rest of the chain afterwards, exactly as in the untyped form.
    */
   template <typename S, typename E>
   auto then(S on_success, E on_error)
      -> typename std::enable_if
         <!_impl::callable_with<S, value_view>::value
          && _impl::maps_to_value_type<T>::value
          && _impl::callable_with<S, T>::value, future<T>>::type
   {
      if (!_future) return future<T>{};

      typedef _impl::future_typed_handler<T, S, E> handler_type;

      Eina_Future_Cb_Easy_Desc easy = {};
      easy.success = &handler_type::success;
      easy.error = &handler_type::error;
      easy.free = &handler_type::free;
      easy.success_type = _eina_value_traits<T>::value_type();
      easy.data = new handler_type{std::move(on_success), std::move(on_error)};

      return future<T>{ ::eina_future_then_from_desc
                        (release(), ::eina_future_cb_easy_from_desc(easy))};
   }

   /**
    * @brief Attach several handlers at once, each feeding the next.
    *
    * The same thing as calling @ref then repeatedly, said in one place and
    * built in one call:
    *
    * @code
    * f.chain([] (value_view v) { return first(v); },
    *         [] (value_view v) { return second(v); },
    *         [] (value_view v) { finally(v); });
    * @endcode
    *
    * If any of them is cancelled the whole chain is, with @c ECANCELED.
    */
   template <typename... Fs>
   future<T> chain(Fs... fs)
   {
      if (!_future) return future<T>{};

      /* eina reads descriptions until it meets one with no callback. */
      Eina_Future_Desc descs[] = { _impl::make_desc(std::move(fs))..., Eina_Future_Desc{} };

      return future<T>{ ::eina_future_chain_array(release(), descs)};
   }

   /**
    * @brief Give up on the operation.
    *
    * Any handler already attached is called with @c ECANCELED, from here
    * rather than later. This consumes the future.
    */
   void cancel()
   {
      if (!_future) return;
      ::eina_future_cancel(release());
   }

private:
   Eina_Future* _future;
};

/**
 * @brief What a race resolved to, and which of the futures got there first.
 *
 * @see race
 * @see race_result_get
 */
struct race_result
{
   /** What the winner resolved to. Owned: the struct it was read out of
    *  belongs to the future and is gone by the time a caller looks. */
   ::efl::eina::value value;
   unsigned int index; /**< its position in the argument list */
};

/**
 * @brief One future that finishes when all of @p futures have.
 *
 * It resolves to an array holding what each of them resolved to, in the order
 * they were given, and rejects if any of them does. The arguments are
 * consumed.
 *
 * @code
 * all(model.property_set("a", one), model.property_set("b", two))
 *   .then([] (value_view results) { ... });
 * @endcode
 */
template <typename... Args>
future<eina::value> all(Args&&... futures)
{
   /* eina_future_all_array wants a sentinel-terminated array of handles, and
      takes ownership of every one of them. */
   Eina_Future* handles[] = { futures.release()..., static_cast<Eina_Future*>(EINA_FUTURE_SENTINEL) };

   return future<eina::value>{ ::eina_future_all_array(handles)};
}

/**
 * @brief One future that finishes as soon as any of @p futures does.
 *
 * It resolves to a @ref race_result -- the winner's value and which one it
 * was -- and the rest are cancelled. The arguments are consumed. Unpack what
 * arrives with @ref race_result_get.
 *
 * @code
 * race(loop.timeout(5.0), fetch_the_thing())
 *   .then([] (value_view v)
 *     {
 *        race_result r = race_result_get(v);
 *        if (r.index == 0) give_up(); else use(r.value);
 *     });
 * @endcode
 */
template <typename... Args>
future<race_result> race(Args&&... futures)
{
   Eina_Future* handles[] = { futures.release()..., static_cast<Eina_Future*>(EINA_FUTURE_SENTINEL) };

   return future<race_result>{ ::eina_future_race_array(handles)};
}

/**
 * @brief Unpack what @ref race resolved to.
 *
 * The value is a struct with a @c value and an @c index; this reads both out.
 * A value that is not one -- an error, most likely -- comes back holding
 * nothing, with an index of zero, so check the value before trusting the
 * index. The value is also empty when the winner resolved to nothing, which
 * @c Efl.Loop.job and its kin do; the index is still right in that case.
 */
inline race_result race_result_get(value_view v)
{
   race_result result = { ::efl::eina::value{nullptr}, 0 };
   Eina_Value winner = EINA_VALUE_EMPTY;

   if (!v.native_handle()) return result;
   if (v.type_info() != EINA_VALUE_TYPE_STRUCT) return result;

   ::eina_value_struct_get(v.native_handle(), "index", &result.index);

   /* The member is an EINA_VALUE_TYPE_VALUE wrapping whatever the winner
      resolved to; reading it hands over a copy of what is inside, which this
      owns. Guarded because a future can resolve to nothing at all --
      Efl.Loop.job does -- and eina's safety checks object to flushing a value
      with no type. */
   if (::eina_value_struct_get(v.native_handle(), "value", &winner)
       && ::eina_value_type_get(&winner))
     {
        /* Deliberately const: eina::value adopts a non-const Eina_Value* and
           copies a const one, and what is being copied here lives on this
           stack frame. Handing over the non-const pointer makes the value
           point at a local and, later, free it. */
        Eina_Value const* copied = &winner;

        result.value = ::efl::eina::value{copied};
        ::eina_value_flush(&winner);
     }

   return result;
}

/**
 * @}
 */

#if defined(__cpp_impl_coroutine) && __cpp_impl_coroutine >= 201902L

/**
 * @addtogroup Eina_Cxx_Content_Group
 *
 * @{
 */

namespace _impl {

/**
 * What a suspended coroutine and a resolved future have to agree on.
 *
 * On the heap, and shared, because the two ends do not die together. The
 * awaiter lives in the coroutine frame; if that frame is destroyed while the
 * future is still pending -- the caller gave up, or an enclosing coroutine was
 * cancelled -- the handler must still be able to run and find out that there
 * is nobody left to resume. Resuming a destroyed handle is not detectable
 * afterwards, so it is prevented here instead.
 *
 * The awaiter also cancels the future it is waiting on when it is destroyed
 * while still suspended, so whatever is behind the future (a request, a timer)
 * is told nobody wants the answer. @c pending is the handle to cancel; both
 * handlers clear it first, because once either runs the future is gone.
 */
struct await_state
{
   value       result;
   Eina_Error  error = 0;
   bool        failed = false;
   bool        abandoned = false;
   Eina_Future* pending = nullptr;

   /**
    * A future that holds nothing was never made: the C call that was meant
    * to give one returned NULL. It is rejected rather than resumed as if it
    * had succeeded, which is what the empty handle would otherwise look like.
    * The cause is not known here, so it is EINVAL.
    */
   explicit await_state(Eina_Future const* awaited)
   {
      if (!awaited)
        {
           failed = true;
           error = EINVAL;
        }
   }

   /** The awaiter is going away: stop resuming, and cancel what is pending. */
   void abandon()
   {
      abandoned = true;
      if (Eina_Future* p = pending)
        {
           pending = nullptr;
           ::eina_future_cancel(p);
        }
   }
};

}

/**
 * @brief Waits for a future inside a coroutine.
 *
 * @code
 * co_await loop.job();                 // a future<void>: nothing to hand back
 * int n = co_await std::move(counted); // a future<int>: the int
 * efl::eina::value v = co_await std::move(found); // any other future<T>
 * @endcode
 *
 * What comes back is the @c T of a future whose @c T an @c Eina_Value can
 * hold (numbers, strings, ...), nothing for @c future<void>, and for every
 * other @c T -- an object, a struct, a range, a view, what @ref all and
 * @ref race resolve to -- an owned @ref value holding what the future
 * resolved to, which the caller reads with @ref get or @ref value_view.
 *
 * The future is consumed, as it is by @ref future::then -- this takes an
 * rvalue for that reason, so `co_await std::move(f)` is the spelling for a
 * future held in a variable.
 *
 * A failure is thrown rather than returned, because a coroutine body reads as
 * straight-line code and that is where an exception belongs. The type is
 * @c eina::system_error carrying the @c Eina_Error, so a cancelled future
 * arrives as @c ECANCELED. A future that holds nothing, which is what a C
 * call returns when it could not make one, throws @c EINVAL.
 *
 * Only declared when the compiler is building as C++20 or later, that is
 * when it defines @c __cpp_impl_coroutine. The rest of this header, and EFL
 * itself, is C++11; a consumer opts in per translation unit by compiling it
 * with coroutines enabled, and nothing changes for one that does not.
 */
template <typename T>
auto operator co_await(future<T>&& f)
{
   struct awaiter
   {
      future<T> fut;
      std::shared_ptr<_impl::await_state> state;

      explicit awaiter(future<T>&& f)
        : fut(std::move(f))
        , state(std::make_shared<_impl::await_state>(fut.native_handle()))
      {}

      ~awaiter() { if (state) state->abandon(); }

      awaiter(awaiter const&) = delete;
      awaiter& operator=(awaiter const&) = delete;

      bool await_ready() const noexcept { return !fut.native_handle(); }

      void await_suspend(std::coroutine_handle<> handle)
      {
         auto shared = state;

         shared->pending = std::move(fut).then
           ([shared, handle] (value_view v)
             {
                shared->pending = nullptr;
                /* Copied rather than viewed: the view is only good for the
                   duration of the handler, and the coroutine may look at it
                   after that. */
                Eina_Value const* held = v.native_handle();
                if (held && ::eina_value_type_get(held)) shared->result = value{held};
                if (!shared->abandoned) handle.resume();
             },
            [shared, handle] (Eina_Error err)
             {
                shared->pending = nullptr;
                shared->error = err;
                shared->failed = true;
                if (!shared->abandoned) handle.resume();
             }).native_handle();
      }

      typedef typename std::conditional
        <_impl::maps_to_value_type<T>::value, T, value>::type result_type;

      result_type await_resume()
      {
         if (state->failed)
           EFL_CXX_THROW(system_error(state->error, get_generic_category()));

         /* Only one of the two is compiled for a given T: get<T> is not
            there for a T an Eina_Value cannot hold. */
         if constexpr (_impl::maps_to_value_type<T>::value)
           return get<T>(value_view(state->result.native_handle()));
         else
           return std::move(state->result);
      }
   };

   return awaiter{std::move(f)};
}

/** @brief The @c void case: nothing to hand back, but a failure still throws. */
inline auto operator co_await(future<void>&& f)
{
   struct awaiter
   {
      future<void> fut;
      std::shared_ptr<_impl::await_state> state;

      explicit awaiter(future<void>&& f)
        : fut(std::move(f))
        , state(std::make_shared<_impl::await_state>(fut.native_handle()))
      {}

      ~awaiter() { if (state) state->abandon(); }

      awaiter(awaiter const&) = delete;
      awaiter& operator=(awaiter const&) = delete;

      bool await_ready() const noexcept { return !fut.native_handle(); }

      void await_suspend(std::coroutine_handle<> handle)
      {
         auto shared = state;

         shared->pending = std::move(fut).then
           ([shared, handle] (value_view)
             {
                shared->pending = nullptr;
                if (!shared->abandoned) handle.resume();
             },
            [shared, handle] (Eina_Error err)
             {
                shared->pending = nullptr;
                shared->error = err;
                shared->failed = true;
                if (!shared->abandoned) handle.resume();
             }).native_handle();
      }

      void await_resume()
      {
         if (state->failed)
           EFL_CXX_THROW(system_error(state->error, get_generic_category()));
      }
   };

   return awaiter{std::move(f)};
}

/**
 * @}
 */

#endif

} }

#endif
