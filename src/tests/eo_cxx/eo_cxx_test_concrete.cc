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

#include <Eo.h>
/* eo_concrete.hh directly rather than Eo.hh: the umbrella header pulls in the
 * event machinery, which needs Ecore, and none of that is under test here. */
#include <eo_cxx/eo_concrete.hh>

#include "eo_cxx_suite.h"

/* Whether an object is usable.
 *
 * EFL constructors refuse to finalize rather than build something broken --
 * a canvas object with no canvas, a part with no widget -- and efl_add()
 * then returns NULL. On the C++ side that NULL lands in a concrete, and
 * every method call on it would pass nullptr into C. concrete::operator bool
 * is what tells the two apart, so it is worth pinning down: it is the only
 * thing standing between a refused construction and a null dereference.
 */

/* A class that can actually be instantiated. Efl.Object itself is abstract,
 * which is what the refusal case below relies on. EFL_DEFINE_CLASS makes it
 * again after the suite has shut Eo down and brought it back for the next
 * test, which a class cached by hand would not survive. */
static const Efl_Class_Description _plain_class_desc = {
     EO_VERSION, "Eo_Cxx_Plain", EFL_CLASS_TYPE_REGULAR, 0, NULL, NULL, NULL
};

EFL_DEFINE_CLASS(plain_class, &_plain_class_desc, EO_CLASS, NULL)

EFL_START_TEST(eo_cxx_concrete_validity)
{
  efl::eo::concrete none;
  ck_assert(!static_cast<bool>(none));

  /* A real refusal: Efl.Object is abstract, so efl_add hands back NULL, and
   * do_eo_add stores exactly that. This is the state a C++ caller is left
   * holding after a constructor declines. */
  Eo *declined = efl_add_ref(EFL_OBJECT_CLASS, NULL);
  ck_assert_ptr_eq(declined, NULL);

  efl::eo::concrete refused(declined);
  ck_assert(!static_cast<bool>(refused));

  Eo *raw = efl_add_ref(plain_class(), NULL);
  ck_assert_ptr_ne(raw, NULL);

  efl::eo::concrete built(raw);
  ck_assert(static_cast<bool>(built));
  ck_assert_ptr_eq(built._eo_ptr(), raw);
}
EFL_END_TEST

static void
_count_del(void *data, const Efl_Event *ev EINA_UNUSED)
{
  ++*static_cast<int *>(data);
}

/* _delete deletes the object, whatever owns it besides the wrapper: the
 * parent's reference and the wrapper's own both go. */
EFL_START_TEST(eo_cxx_concrete_validity_after_delete)
{
  Eo *parent = efl_add_ref(plain_class(), NULL);
  Eo *raw = efl_add(plain_class(), parent);
  int deleted = 0;
  ck_assert_ptr_ne(raw, NULL);
  efl_event_callback_add(raw, EFL_EVENT_DEL, _count_del, &deleted);

  efl::eo::concrete obj(efl::eo::borrow, raw);
  ck_assert(static_cast<bool>(obj));

  obj._delete();
  ck_assert(!static_cast<bool>(obj));
  ck_assert_int_eq(deleted, 1);

  efl_unref(parent);
}
EFL_END_TEST

/* The same object created by a wrapper with a parent, as instantiate does:
 * the wrapper holds a reference of its own besides the parent's. */
EFL_START_TEST(eo_cxx_concrete_delete_releases_own_reference)
{
  Eo *parent = efl_add_ref(plain_class(), NULL);
  Eo *raw = efl_add_ref(plain_class(), parent);
  int deleted = 0;
  efl_event_callback_add(raw, EFL_EVENT_DEL, _count_del, &deleted);

  efl::eo::concrete obj(efl::eo::adopt, raw);
  obj._delete();
  ck_assert_int_eq(deleted, 1);

  /* Without a parent there is only the wrapper's reference to let go. */
  raw = efl_add_ref(plain_class(), NULL);
  deleted = 0;
  efl_event_callback_add(raw, EFL_EVENT_DEL, _count_del, &deleted);
  efl::eo::concrete alone(efl::eo::adopt, raw);
  alone._delete();
  ck_assert_int_eq(deleted, 1);

  efl_unref(parent);
}
EFL_END_TEST

static int class_ref_errors = 0;

static void
count_errors(const Eina_Log_Domain *, Eina_Log_Level level, const char *, const char *, int,
             const char *, void *, va_list)
{
   if (level <= EINA_LOG_LEVEL_ERR) ++class_ref_errors;
}

/* A class is an Eo id too, and what a method taking an Efl.Class receives.
 * Holding one must not take a reference the way an object does: efl_ref on
 * a class is an error, and a wrapper copied around a few times logs it at
 * every copy and every destruction. */
EFL_START_TEST(eo_cxx_concrete_holds_a_class)
{
  eina_log_print_cb_set(count_errors, NULL);
  {
     efl::eo::concrete borrowed(efl::eo::borrow, const_cast<Eo*>(static_cast<const Eo*>(plain_class())));
     efl::eo::concrete copy(borrowed);
     efl::eo::concrete moved(std::move(copy));
     ck_assert(static_cast<bool>(moved));
  }
  eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
  ck_assert_int_eq(class_ref_errors, 0);
}
EFL_END_TEST

void
eo_cxx_test_concrete(TCase *tc)
{
   tcase_add_test(tc, eo_cxx_concrete_holds_a_class);
   tcase_add_test(tc, eo_cxx_concrete_validity);
   tcase_add_test(tc, eo_cxx_concrete_validity_after_delete);
   tcase_add_test(tc, eo_cxx_concrete_delete_releases_own_reference);
}
