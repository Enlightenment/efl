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
#include <Ecore.hh>

#include "ecore_cxx_suite.h"

/* A promise built on a loop's scheduler resolves, and the handler of its
   future runs on that loop, from the loop and not from resolve(). */
EFL_START_TEST(ecore_cxx_future_scheduler)
{
  efl::ecore::ecore_init init;
  efl::Loop loop = efl::App::app_main_get();

  efl::eina::promise<int> p(efl::ecore::future_scheduler_get(loop));
  int seen = 0;
  bool inside = false;

  p.future_get().then([&] (efl::eina::value_view v)
                      {
                        seen = efl::eina::get<int>(v);
                        loop.quit(efl::eina::value_view(0));
                      });
  p.resolve(efl::eina::value(42));
  inside = seen != 0;
  loop.begin();

  ck_assert(!inside);
  ck_assert_int_eq(seen, 42);
}
EFL_END_TEST

void
ecore_cxx_test_scheduler(TCase* tc)
{
  tcase_add_test(tc, ecore_cxx_future_scheduler);
}
