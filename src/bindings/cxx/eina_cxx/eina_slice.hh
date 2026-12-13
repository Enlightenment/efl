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
#ifndef EINA_SLICE_HH_
#define EINA_SLICE_HH_

#include <Eina.h>

#include <cstddef>
#include <iterator>
#include <type_traits>

/**
 * @addtogroup Eina_Cxx_Content_Access_Group
 *
 * @{
 */

namespace efl { namespace eina {

/**
 * @defgroup Eina_Cxx_Slice_Group Slice
 * @ingroup Eina_Cxx_Content_Access_Group
 *
 * A view of somebody else's contiguous memory, with the element type kept.
 *
 * @c Eina_Slice is a length in @b bytes and a pointer. Eolian's @c slice<T>
 * and @c rw_slice<T> say what those bytes are, and these two templates carry
 * that through to C++ so that a caller writes @c planes[0].stride rather than
 * casting a @c void*. They own nothing and free nothing: the memory belongs to
 * whoever handed the slice over, for as long as that object says it does.
 *
 * @{
 */

/**
 * @brief A read-only view of contiguous @p T, over an @c Eina_Slice.
 */
template <typename T>
struct slice
{
   typedef T value_type; /**< The type of each element. */
   typedef T const *pointer; /**< Pointer to an element. */
   typedef T const &reference; /**< Reference to an element. */
   typedef T const *const_iterator; /**< Iterator over the elements. */
   typedef const_iterator iterator; /**< Iterator over the elements. */
   typedef std::size_t size_type; /**< Type for sizes and indices. */
   typedef std::ptrdiff_t difference_type; /**< Type for iterator differences. */
   typedef std::reverse_iterator<const_iterator> const_reverse_iterator; /**< Reverse iterator. */
   typedef const_reverse_iterator reverse_iterator; /**< Reverse iterator. */

   /** @brief Creates an empty slice. */
   slice() : _native{0, nullptr} {}

   /** @brief Wraps a native @c Eina_Slice.
    *
    * Not explicit: a slice parameter used to be an @c Eina_Slice, and code
    * that passes one by value keeps compiling.
    */
   slice(Eina_Slice native) : _native(native) {}

   /** @brief Creates a slice over @p count elements starting at @p mem. */
   slice(T const *mem, size_type count)
     : _native{count * sizeof(T), const_cast<void *>(static_cast<void const *>(mem))} {}

   /** @brief Pointer to the first element, or @c nullptr when empty. */
   pointer data() const { return static_cast<pointer>(_native.mem); }

   /** @brief How many elements there are.
    *
    * Note this is a count of elements, where @c Eina_Slice::len is a count of
    * bytes.
    */
   size_type size() const { return _native.mem ? _native.len / sizeof(T) : 0u; }

   /** @brief Whether there are no elements. */
   bool empty() const { return size() == 0u; }

   /** @brief The element at @p i, unchecked. */
   reference operator[](size_type i) const { return data()[i]; }

   /** @brief The first element. */
   reference front() const { return data()[0]; }

   /** @brief The last element. */
   reference back() const { return data()[size() - 1]; }

   const_iterator begin() const { return data(); } /**< @brief First element. */
   const_iterator end() const { return data() + size(); } /**< @brief Past the last element. */
   const_iterator cbegin() const { return begin(); } /**< @brief First element. */
   const_iterator cend() const { return end(); } /**< @brief Past the last element. */

   const_reverse_iterator rbegin() const { return const_reverse_iterator(end()); } /**< @brief Last element. */
   const_reverse_iterator rend() const { return const_reverse_iterator(begin()); } /**< @brief Before the first element. */

   /** @brief The native @c Eina_Slice, to hand back to C. */
   Eina_Slice native_handle() const { return _native; }

   /** @brief Conversion to the native type, so this passes to C directly. */
   operator Eina_Slice() const { return _native; }

private:
   Eina_Slice _native;
};

/**
 * @brief A writable view of contiguous @p T, over an @c Eina_Rw_Slice.
 *
 * The read-write counterpart of @ref slice. Writing through it writes the
 * memory the slice was made from.
 */
template <typename T>
struct rw_slice
{
   typedef T value_type; /**< The type of each element. */
   typedef T *pointer; /**< Pointer to an element. */
   typedef T &reference; /**< Reference to an element. */
   typedef T *iterator; /**< Iterator over the elements. */
   typedef T const *const_iterator; /**< Constant iterator over the elements. */
   typedef std::size_t size_type; /**< Type for sizes and indices. */
   typedef std::ptrdiff_t difference_type; /**< Type for iterator differences. */
   typedef std::reverse_iterator<iterator> reverse_iterator; /**< Reverse iterator. */
   typedef std::reverse_iterator<const_iterator> const_reverse_iterator; /**< Constant reverse iterator. */

   /** @brief Creates an empty slice. */
   rw_slice() : _native{0, nullptr} {}

   /** @brief Wraps a native @c Eina_Rw_Slice.
    *
    * Not explicit, for the same reason as @ref slice.
    */
   rw_slice(Eina_Rw_Slice native) : _native(native) {}

   /** @brief Creates a slice over @p count elements starting at @p mem. */
   rw_slice(T *mem, size_type count)
     : _native{count * sizeof(T), static_cast<void *>(mem)} {}

   /** @brief Pointer to the first element, or @c nullptr when empty. */
   pointer data() const { return static_cast<pointer>(_native.mem); }

   /** @brief How many elements there are, not how many bytes. */
   size_type size() const { return _native.mem ? _native.len / sizeof(T) : 0u; }

   /** @brief Whether there are no elements. */
   bool empty() const { return size() == 0u; }

   /** @brief The element at @p i, unchecked. */
   reference operator[](size_type i) const { return data()[i]; }

   /** @brief The first element. */
   reference front() const { return data()[0]; }

   /** @brief The last element. */
   reference back() const { return data()[size() - 1]; }

   iterator begin() const { return data(); } /**< @brief First element. */
   iterator end() const { return data() + size(); } /**< @brief Past the last element. */
   const_iterator cbegin() const { return data(); } /**< @brief First element. */
   const_iterator cend() const { return data() + size(); } /**< @brief Past the last element. */

   reverse_iterator rbegin() const { return reverse_iterator(end()); } /**< @brief Last element. */
   reverse_iterator rend() const { return reverse_iterator(begin()); } /**< @brief Before the first element. */

   /** @brief A read-only view of the same memory. */
   eina::slice<T> to_slice() const
   {
      return eina::slice<T>(data(), size());
   }

   /** @brief The native @c Eina_Rw_Slice, to hand back to C. */
   Eina_Rw_Slice native_handle() const { return _native; }

   /** @brief Conversion to the native type, so this passes to C directly. */
   operator Eina_Rw_Slice() const { return _native; }

private:
   Eina_Rw_Slice _native;
};

/** @brief Whether two slices view the same elements. */
template <typename T>
bool operator==(slice<T> const &lhs, slice<T> const &rhs)
{
   return lhs.data() == rhs.data() && lhs.size() == rhs.size();
}

/** @brief Whether two slices view different elements. */
template <typename T>
bool operator!=(slice<T> const &lhs, slice<T> const &rhs)
{
   return !(lhs == rhs);
}

/** @brief Whether two slices view the same elements. */
template <typename T>
bool operator==(rw_slice<T> const &lhs, rw_slice<T> const &rhs)
{
   return lhs.data() == rhs.data() && lhs.size() == rhs.size();
}

/** @brief Whether two slices view different elements. */
template <typename T>
bool operator!=(rw_slice<T> const &lhs, rw_slice<T> const &rhs)
{
   return !(lhs == rhs);
}

/**
 * @}
 */

} }

/**
 * @}
 */

#endif
