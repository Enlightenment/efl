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
///
/// @file eo_concrete.hh
///

#ifndef EFL_CXX_EO_CONCRETE_HH
#define EFL_CXX_EO_CONCRETE_HH

#include <cassert>
#include <stdexcept>
#include <cstddef>
#include <eina_optional.hh>

#include <eina_eo_concrete_fwd.hh>

#include "eo_ops.hh"

#ifndef EFL_CXX_THROW
#if defined ( EFL_CXX_NO_EXCEPTIONS )
# define EFL_CXX_THROW(x)    std::abort()
#else
# define EFL_CXX_THROW(x)    throw (x)
#endif
#endif

#if !defined(EFL_DOXYGEN) && !defined(EO_CXX_INHERIT)
# define EO_CXX_INHERIT(name)   ::eo_cxx name
#elif !defined(EO_CXX_INHERIT)
# define EO_CXX_INHERIT(name)   name
#endif

namespace efl { namespace eo {

/// @addtogroup Efl_Cxx_API
/// @{

struct instantiate_t {
#ifdef EFL_CXXPERIMENTAL
   /// @brief A helper to create objects with a different syntax
   ///
   /// @param obj The object to instantiate
   /// @return obj The newly created object
   ///
   /// Consider an object declared by its type T on the stack, like T obj.
   /// Initially it will be empty (_eo_ptr() is nullptr). It can be created
   /// in two ways:
   ///   obj = T(instantiate, obj);
   /// or:
   ///   instantiate(obj);
   ///
   /// Note that if @c obj is already a valid object, it will be unreferenced.
   template<typename T> T& operator()(T& obj) const {
      obj = T(*this);
      return obj;
   }
#endif
};

/// @brief The handle to use to create real EFL objects
///
/// Use @c instantiate as first argument of any object constructor in order
/// to trigger a real EFL object creation. The following syntax is preferred:
///   T obj(instantiate, ...);
instantiate_t const instantiate = {};

#ifdef EFL_CXXPERIMENTAL
instantiate_t const add = {};
#endif

/// @brief Tag for a raw-handle constructor that takes over a reference.
///
/// @c T obj(adopt, eo) takes the reference the caller already holds: the
/// wrapper adds none of its own and drops one when it dies. Use it for a
/// handle you created and are handing over.
struct adopt_t {};

/// @brief Tag for a raw-handle constructor that borrows.
///
/// @c T obj(borrow, eo) references the object on the way in, so the reference
/// the wrapper drops when it dies is its own and the caller's is untouched.
/// Use it for any handle you did not create -- one reached through
/// @c efl_main_loop_get(), through an event, or through a getter that does not
/// transfer ownership.
struct borrow_t {};

/// @brief See @ref adopt_t.
adopt_t const adopt = {};
/// @brief See @ref borrow_t.
borrow_t const borrow = {};
    
/// @brief Creates concrete versions for <em>Eo</em> wrappers.
///
/// This class creates the concrete version of all C++ <em>Eo</em> wrappers.
/// It holds the Eo pointer that is used on all operations and provides some
/// functions for manipulating it.
///
struct concrete
{
   /// @brief Class constructor.
   ///
   /// @param eo The <em>EO Object</em>.
   ///
   /// efl::eo::concrete constructors semantics are that of stealing the
   /// <em>EO Object</em> lifecycle management. Its constructors do not
   /// increment the <em>EO</em> reference counter but the destructors
   /// do decrement.
   ///
   /// @note Prefer the tagged forms, @ref adopt_t and @ref borrow_t, which
   /// name at the call site which of the two you meant. Passing a borrowed
   /// handle here is an over-release that surfaces later and elsewhere.
   ///
   explicit concrete(Eo* eo) : _eo_raw(eo)
   {
   }

   /// @brief Take over a reference to an <em>EO Object</em>.
   ///
   /// @param eo The <em>EO Object</em>.
   ///
   /// Same as the bare pointer constructor, but says so at the call site.
   /// When other wrappers hold @p eo while it is being destroyed, the
   /// reference is given back at once and this wrapper holds it as they do
   /// (see wrapper_adopt in eina_eo_concrete_fwd.hh).
   ///
   concrete(adopt_t, Eo* eo) : _eo_raw(const_cast<Eo*>(detail::wrapper_adopt(eo)))
   {
   }

   /// @brief Borrow an <em>EO Object</em> somebody else owns.
   ///
   /// @param eo The <em>EO Object</em>.
   ///
   /// References @p eo on the way in, so that the reference dropped by the
   /// destructor is the wrapper's own.
   ///
   concrete(borrow_t, Eo* eo) : _eo_raw(eo ? detail::ref(eo) : nullptr)
   {
   }


   /// @brief Default constructor.
   ///
   /// Constructs a NULL initialized efl::eo::concrete object.
   ///
   concrete() : _eo_raw(nullptr)
   {
   }

   /// @brief Class destructor.
   ///
   ~concrete()
   {
      if(_eo_raw)
        detail::unref(_eo_raw);
   }

   concrete(concrete const& other)
     : _eo_raw(nullptr)
   {
     if(other._eo_raw)
       _eo_raw = detail::ref(other._eo_raw);
   }

   concrete(concrete&& other)
   {
     _eo_raw = other._eo_raw;
     other._eo_raw = nullptr;
   }

   /// @brief Assignment operator.
   ///
   concrete& operator=(concrete const& other)
   {
      if(_eo_raw)
        {
           detail::unref(_eo_raw);
           _eo_raw = nullptr;
        }
      if(other._eo_raw)
        _eo_raw = detail::ref(other._eo_raw);
      else
        _eo_raw = nullptr;
      return *this;
   }

   concrete& operator=(concrete&& other)
   {
      concrete tmp(std::move(other));
      swap(tmp);
      return *this;
   }
  
   /// @brief Return a pointer to the <em>EO Object</em> stored in this
   /// instance.
   ///
   /// @return A pointer to the opaque <em>EO Object</em>.
   ///
   Eo* _eo_ptr() const { return _eo_raw; }

   /// @brief Releases the reference from this concrete object and
   /// return the pointer to the <em>EO Object</em> stored in this
   /// instance.
   ///
   /// @return A pointer to the opaque <em>EO Object</em>.
   ///
   Eo* _release()
   {
     Eo* tmp = _eo_raw;
     _eo_raw = nullptr;
     return tmp;
   }

   /// @brief Reset the current pointer to reference a new Eo object.
   ///
   void _reset(Eo* _ptr = nullptr)
   {
      if(_eo_raw)
        detail::unref(_eo_raw);
     _eo_raw = _ptr;
   }

   /// @brief Delete the object and let go of this wrapper's reference.
   ///
   /// An object with a parent is removed from it, which releases the
   /// parent's reference and invalidates the object; this wrapper's own
   /// reference is released as well, so nothing is left holding it. Other
   /// wrappers of the same object keep theirs.
   ///
   void _delete()
   {
      Eo* tmp = _eo_raw;

      _eo_raw = nullptr;
      if (!tmp) return;
      if (::efl_parent_get(tmp)) detail::del(tmp);
      detail::unref(tmp);
   }

   explicit operator bool() const
   {
      return _eo_raw;
   }

   friend void swap(concrete& lhs, concrete& rhs)
   {
      lhs.swap(rhs);
   }
   void swap(concrete& other)
   {
      std::swap(_eo_raw, other._eo_raw);
   }
protected:
   Eo* _eo_raw; ///< The opaque <em>EO Object</em>.
};

template<class CharT, class Traits>
inline std::basic_ostream<CharT, Traits>&
operator<<(std::basic_ostream<CharT, Traits>& os, concrete const& eo)
{
   return os << eo._eo_ptr();
}

inline bool operator==(concrete const& lhs, concrete const& rhs)
{
  return lhs._eo_ptr() == rhs._eo_ptr();
}

inline bool operator!=(concrete const& lhs, concrete const& rhs)
{
  return !(lhs == rhs);
}

/// @brief Downcast @p U to @p T.
///
/// @param T An <em>EO C++ Class</em>.
/// @param U An <em>EO C++ Class</em>.
///
/// @param object The target object.
/// @return This function returns a new instance of @p T if the
/// downcast is successful --- otherwise it raises a @c
/// std::runtime_error.
///
template <typename T, typename U>
T downcast(U object)
{
   Eo *eo = object._eo_ptr();

   if(detail::isa(eo, T::_eo_class()))
     {
        return T(detail::ref(eo));
     }
   else
     {
        EFL_CXX_THROW(std::runtime_error("Invalid cast"));
     }
}

/// @}

} } // namespace efl { namespace eo {

#endif // EFL_CXX_EO_CONCRETE_HH
