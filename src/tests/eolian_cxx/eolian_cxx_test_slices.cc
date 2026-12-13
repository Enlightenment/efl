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

#include <Eo.hh>

#define EOLIANCXXTEST_API
#define EOLIANCXXTEST_API_WEAK

#include <slices.eo.hh>
#include <slices.eo.impl.hh>

#include <algorithm>

#include "eolian_cxx_suite.h"

/* A slice goes in as a view of the caller's elements and nothing is copied. */
EFL_START_TEST(eolian_cxx_test_slices_in)
{
  efl::eo::eo_init init;

  nonamespace::Slices obj(efl::eo::instantiate);
  unsigned char bytes[] = {1, 2, 3, 250};

  ck_assert_uint_eq(obj.sum(efl::eina::slice<unsigned char>(bytes, 4)), 256);
  ck_assert_uint_eq(obj.sum(efl::eina::slice<unsigned char>()), 0);
}
EFL_END_TEST

/* What C does to an inout slice is visible to the caller: the pointer and
 * the length that come back are the ones C left. */
EFL_START_TEST(eolian_cxx_test_slices_inout_write_back)
{
  efl::eo::eo_init init;

  nonamespace::Slices obj(efl::eo::instantiate);
  unsigned char bytes[] = {7, 8, 9};
  efl::eina::slice<unsigned char> data(bytes, 3);

  ck_assert_uint_eq(obj.take(data), 7);
  ck_assert_uint_eq(data.size(), 2);
  ck_assert_ptr_eq(data.data(), bytes + 1);
  ck_assert_uint_eq(obj.take(data), 8);
  ck_assert_uint_eq(obj.take(data), 9);
  ck_assert(data.empty());
}
EFL_END_TEST

/* The length of an inout rw_slice counts elements and comes back as the
 * number of elements written. */
EFL_START_TEST(eolian_cxx_test_slices_rw_inout_write_back)
{
  efl::eo::eo_init init;

  nonamespace::Slices obj(efl::eo::instantiate);
  unsigned char buffer[5] = {0, 0, 0, 0, 0};
  efl::eina::rw_slice<unsigned char> buf(buffer, 5);

  obj.fill(buf);
  ck_assert_uint_eq(buf.size(), 3);
  ck_assert_uint_eq(buffer[0], 1);
  ck_assert_uint_eq(buffer[2], 3);
  ck_assert_uint_eq(buffer[3], 0);

  efl::eina::rw_slice<unsigned char> small(buffer, 2);
  obj.fill(small);
  ck_assert_uint_eq(small.size(), 2);
}
EFL_END_TEST

/* const(slice<ubyte>) is a const templated type: it is generated as
 * "const slice<unsigned char>" and not as "slice<unsigned char> const<..>". */
EFL_START_TEST(eolian_cxx_test_slices_const_property)
{
  efl::eo::eo_init init;

  nonamespace::Slices obj(efl::eo::instantiate);
  const unsigned char bytes[] = {4, 5, 6};

  obj.bytes_set(efl::eina::slice<unsigned char>(bytes, 3));

  efl::eina::slice<unsigned char> back = obj.bytes_get();

  ck_assert_uint_eq(back.size(), 3);
  ck_assert_ptr_eq(back.data(), bytes);
  ck_assert(std::equal(back.begin(), back.end(), bytes));
}
EFL_END_TEST

void
eolian_cxx_test_slices(TCase* tc)
{
  tcase_add_test(tc, eolian_cxx_test_slices_in);
  tcase_add_test(tc, eolian_cxx_test_slices_inout_write_back);
  tcase_add_test(tc, eolian_cxx_test_slices_rw_inout_write_back);
  tcase_add_test(tc, eolian_cxx_test_slices_const_property);
}
