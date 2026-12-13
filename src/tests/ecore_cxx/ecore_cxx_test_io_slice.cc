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

#include <cerrno>
#include <cstring>

#include <Eina.hh>
#include <Ecore.hh>

#include "ecore_cxx_suite.h"

/* Efl.Io.Writer.write and Efl.Io.Reader.read take their slice by inout: the
 * length that comes back is what was written or read, not what was asked. */
EFL_START_TEST(ecore_cxx_io_slice_read_length_comes_back)
{
  efl::ecore::ecore_init init;

  efl::io::Buffer buffer(efl::eo::instantiate);
  unsigned char const text[] = "hello world";
  efl::eina::slice<unsigned char> in(text, 11);

  ck_assert_int_eq(buffer.write(in, nullptr), 0);
  ck_assert_uint_eq(in.size(), 11);

  unsigned char first[16];
  efl::eina::rw_slice<unsigned char> five(first, 5);

  ck_assert_int_eq(buffer.read(five), 0);
  ck_assert_uint_eq(five.size(), 5);
  ck_assert(!std::memcmp(first, "hello", 5));

  unsigned char second[16];
  efl::eina::rw_slice<unsigned char> room(second, 16);

  ck_assert_int_eq(buffer.read(room), 0);
  ck_assert_uint_eq(room.size(), 6);
  ck_assert(!std::memcmp(second, " world", 6));

  efl::eina::rw_slice<unsigned char> none(second, 16);

  ck_assert_int_eq(buffer.read(none), EAGAIN);
  ck_assert_uint_eq(none.size(), 0);
}
EFL_END_TEST

void
ecore_cxx_test_io_slice(TCase* tc)
{
  tcase_add_test(tc, ecore_cxx_io_slice_read_length_comes_back);
}
