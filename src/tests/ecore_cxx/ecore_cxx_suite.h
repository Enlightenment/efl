#ifndef _ECORE_CXX_SUITE_H
#define _ECORE_CXX_SUITE_H

#include <cassert>
#include <algorithm>

#include <check.h>
#include "../efl_check.h"
void ecore_cxx_test_safe_call(TCase* tc);
void ecore_cxx_test_io_slice(TCase* tc);
void ecore_cxx_test_class(TCase* tc);
void ecore_cxx_test_scheduler(TCase* tc);
void ecore_cxx_test_future(TCase* tc);
void ecore_cxx_test_coroutine(TCase* tc);
void ecore_cxx_test_task(TCase* tc);

#endif /* _ECORE_CXX_SUITE_H */
