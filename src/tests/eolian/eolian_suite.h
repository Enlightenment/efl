#ifndef _EOLIAN_SUITE_H
#define _EOLIAN_SUITE_H

#include <check.h>
#include "../efl_check.h"
void eolian_parsing_test(TCase *tc);
void eolian_aux_test(TCase *tc);
void eolian_static_test(TCase *tc);
void eolian_generation_test(TCase *tc);
void eolian_generated_reflect_test(TCase *tc);
void eolian_generated_impl_test(TCase *tc);

#endif /* _EOLIAN_SUITE_H */

