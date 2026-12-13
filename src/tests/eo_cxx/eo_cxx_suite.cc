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

#include <Eo.h>

#include "eo_cxx_suite.h"
#include "../efl_check.h"

/* Anything touching an object needs Eo to be running. */
SUITE_INIT(eo_cxx)
{
   ck_assert_int_eq(efl_object_init(), 1);
}

SUITE_SHUTDOWN(eo_cxx)
{
   ck_assert_int_eq(efl_object_shutdown(), 0);
}

static const Efl_Test_Case etc[] = {
   { "Concrete", eo_cxx_test_concrete },
   { NULL, NULL }
};

int
main(int argc, char* argv[])
{
   int failed_count;

   if (!_efl_test_option_disp(argc, argv, etc))
     return 0;

   putenv(const_cast<char*>("EFL_RUN_IN_TREE=1"));

   failed_count = _efl_suite_build_and_run(argc - 1, (const char **)argv + 1,
                                           "Eo C++", etc,
                                           SUITE_INIT_FN(eo_cxx), SUITE_SHUTDOWN_FN(eo_cxx));

   return (failed_count == 0) ? 0 : 255;
}
