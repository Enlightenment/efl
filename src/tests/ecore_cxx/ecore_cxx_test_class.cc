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

static int class_errors = 0;

static void
count_errors(const Eina_Log_Domain *, Eina_Log_Level level, const char *, const char *, int,
             const char *, void *, va_list)
{
  if (level <= EINA_LOG_LEVEL_ERR) ++class_errors;
}

/* class_of gives the efl::Class of a wrapper type, which can be copied and
   dropped without a word from Eo. */
EFL_START_TEST(ecore_cxx_class_of)
{
  efl::ecore::ecore_init init;

  eina_log_print_cb_set(count_errors, NULL);
  {
    efl::Class k = efl::eo::class_of<efl::Loop>();
    efl::Class copy = k;
    ck_assert(static_cast<bool>(copy));
    ck_assert(copy._eo_ptr() == reinterpret_cast<Eo const*>(efl::Loop::_eo_class()));
  }
  eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
  ck_assert_int_eq(class_errors, 0);
}
EFL_END_TEST

/* The two ways to wrap a raw handle, said at the call site. */
EFL_START_TEST(ecore_cxx_ownership_tags)
{
  efl::ecore::ecore_init init;

  ::Eo* raw = ::efl_main_loop_get();
  int const before = ::efl_ref_count(raw);

  {
     efl::Loop borrowed(efl::eo::borrow, raw);
     ck_assert_int_eq(::efl_ref_count(raw), before + 1);
  }
  ck_assert_int_eq(::efl_ref_count(raw), before);

  {
     ::efl_ref(raw);                    /* the reference we are handing over */
     efl::Loop adopted(efl::eo::adopt, raw);
     ck_assert_int_eq(::efl_ref_count(raw), before + 1);
  }
  ck_assert_int_eq(::efl_ref_count(raw), before);
}
EFL_END_TEST

/* An object nobody named answers name_get() with NULL, which has to come out
   as an empty view and not as strlen(NULL). */
EFL_START_TEST(ecore_cxx_unnamed_object_name)
{
  efl::ecore::ecore_init init;

  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());
  efl::eina::string_view name = loop.name_get();

  ck_assert(name.empty());
  ck_assert_int_eq(name.size(), 0);
}
EFL_END_TEST

EFL_START_TEST(ecore_cxx_named_object_name)
{
  efl::ecore::ecore_init init;

  efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());
  loop.name_set("ecore_cxx_named_object_name");
  std::string name(loop.name_get());

  ck_assert_str_eq(name.c_str(), "ecore_cxx_named_object_name");
  loop.name_set(nullptr);
  ck_assert(loop.name_get().empty());
}
EFL_END_TEST

void
ecore_cxx_test_class(TCase* tc)
{
  tcase_add_test(tc, ecore_cxx_class_of);
  tcase_add_test(tc, ecore_cxx_ownership_tags);
  tcase_add_test(tc, ecore_cxx_unnamed_object_name);
  tcase_add_test(tc, ecore_cxx_named_object_name);
}
