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
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Eina.hh>

#include <algorithm>
#include <numeric>
#include <vector>

#include "eina_cxx_suite.h"

struct cell { int a; short b; };

EFL_START_TEST(eina_cxx_slice_basics)
{
  int data[] = {1, 2, 3, 4, 5};
  efl::eina::slice<int> s(data, 5);

  /* a count of elements, not of bytes -- which is what Eina_Slice::len is */
  ck_assert_int_eq(static_cast<int>(s.size()), 5);
  ck_assert(!s.empty());
  ck_assert_int_eq(s[0], 1);
  ck_assert_int_eq(s[4], 5);
  ck_assert_int_eq(s.front(), 1);
  ck_assert_int_eq(s.back(), 5);
  ck_assert_ptr_eq(s.data(), data);

  /* the native struct still counts bytes */
  ck_assert_int_eq(static_cast<int>(s.native_handle().len), 5 * static_cast<int>(sizeof(int)));

  efl::eina::slice<int> empty;
  ck_assert(empty.empty());
  ck_assert_int_eq(static_cast<int>(empty.size()), 0);
}
EFL_END_TEST

EFL_START_TEST(eina_cxx_slice_is_a_range)
{
  int data[] = {1, 2, 3, 4, 5};
  efl::eina::slice<int> s(data, 5);

  /* the point of keeping the element type: the standard library works */
  ck_assert_int_eq(std::accumulate(s.begin(), s.end(), 0), 15);
  ck_assert(std::find(s.begin(), s.end(), 3) != s.end());
  ck_assert(std::find(s.begin(), s.end(), 99) == s.end());

  std::vector<int> copy(s.begin(), s.end());
  ck_assert_int_eq(static_cast<int>(copy.size()), 5);
  ck_assert_int_eq(copy[2], 3);

  int total = 0;
  for (int v : s) total += v;
  ck_assert_int_eq(total, 15);

  ck_assert_int_eq(*s.rbegin(), 5);
}
EFL_END_TEST

EFL_START_TEST(eina_cxx_rw_slice_writes_through)
{
  int data[] = {1, 2, 3};
  efl::eina::rw_slice<int> s(data, 3);

  /* writing the view writes the memory it was made from */
  s[1] = 42;
  ck_assert_int_eq(data[1], 42);

  std::fill(s.begin(), s.end(), 7);
  ck_assert_int_eq(data[0], 7);
  ck_assert_int_eq(data[2], 7);

  /* and it narrows to a read-only view of the same memory */
  efl::eina::slice<int> ro = s.to_slice();
  ck_assert_ptr_eq(ro.data(), data);
  ck_assert_int_eq(static_cast<int>(ro.size()), 3);
}
EFL_END_TEST

EFL_START_TEST(eina_cxx_slice_native_round_trip)
{
  cell cells[4] = {{1, 1}, {2, 2}, {3, 3}, {4, 4}};

  /* what a binding does: take what C handed over, keep the element type */
  Eina_Rw_Slice native;
  native.mem = cells;
  native.len = sizeof(cells);

  efl::eina::rw_slice<cell> s(native);
  ck_assert_int_eq(static_cast<int>(s.size()), 4);
  ck_assert_int_eq(s[2].a, 3);

  s[2].a = 30;
  ck_assert_int_eq(cells[2].a, 30);

  /* and hand it back unchanged */
  Eina_Rw_Slice back = s;
  ck_assert_ptr_eq(back.mem, native.mem);
  ck_assert_int_eq(static_cast<int>(back.len), static_cast<int>(native.len));
}
EFL_END_TEST

static int
_slice_bytes(efl::eina::slice<unsigned char> s)
{
  return static_cast<int>(s.size());
}

EFL_START_TEST(eina_cxx_slice_native_by_value)
{
  unsigned char bytes[6] = {0};
  Eina_Slice native = {sizeof(bytes), bytes};

  /* a method that took an Eina_Slice by value still accepts one */
  ck_assert_int_eq(_slice_bytes(native), 6);
}
EFL_END_TEST

EFL_START_TEST(eina_cxx_slice_relops)
{
  int data[] = {1, 2, 3};
  efl::eina::slice<int> a(data, 3), b(data, 3), c(data, 2);

  ck_assert(a == b);
  ck_assert(!(a != b));
  ck_assert(a != c);
}
EFL_END_TEST

EFL_START_TEST(eina_cxx_slice_c_macros)
{
  cell cells[3] = {{1, 1}, {2, 2}, {3, 3}};

  /* the C helpers are expressions in C++ too, and feed the typed views */
  efl::eina::slice<cell> s(EINA_SLICE_N(cells, 2));
  ck_assert_int_eq(static_cast<int>(s.size()), 2);
  ck_assert_int_eq(s[1].a, 2);

  efl::eina::rw_slice<cell> rw(EINA_RW_SLICE_N(cells + 1, 2));
  rw[1].a = 30;
  ck_assert_int_eq(cells[2].a, 30);

  Eina_Slice all = EINA_SLICE_C_ARRAY(cells);
  ck_assert_int_eq(static_cast<int>(EINA_SLICE_COUNT(all, cell)), 3);
}
EFL_END_TEST

void
eina_test_slice(TCase* tc)
{
  tcase_add_test(tc, eina_cxx_slice_basics);
  tcase_add_test(tc, eina_cxx_slice_is_a_range);
  tcase_add_test(tc, eina_cxx_rw_slice_writes_through);
  tcase_add_test(tc, eina_cxx_slice_native_round_trip);
  tcase_add_test(tc, eina_cxx_slice_native_by_value);
  tcase_add_test(tc, eina_cxx_slice_relops);
  tcase_add_test(tc, eina_cxx_slice_c_macros);
}
