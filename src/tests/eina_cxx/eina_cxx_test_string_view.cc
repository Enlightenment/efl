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
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <sstream>

#include <Eina.hh>

#include "eina_cxx_suite.h"

EFL_START_TEST(eina_cxx_string_view_stream_text)
{
  std::ostringstream os;

  os << "[" << efl::eina::string_view("text") << "]" << "after";

  ck_assert(os.good());
  ck_assert_str_eq(os.str().c_str(), "[text]after");
}
EFL_END_TEST

/* A view without text prints nothing and leaves the stream usable. */
EFL_START_TEST(eina_cxx_string_view_stream_null)
{
  std::ostringstream os;

  os << "[" << efl::eina::string_view(nullptr) << "]" << "after";

  ck_assert(os.good());
  ck_assert_str_eq(os.str().c_str(), "[]after");
}
EFL_END_TEST

void
eina_test_string_view(TCase *tc)
{
  tcase_add_test(tc, eina_cxx_string_view_stream_text);
  tcase_add_test(tc, eina_cxx_string_view_stream_null);
}
