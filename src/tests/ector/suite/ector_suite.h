#ifndef ECTOR_SUITE_H
#define ECTOR_SUITE_H

#include <check.h>
#include "../efl_check.h"
void ector_test_init(TCase *tc);
void ector_test_span_collector(TCase *tc);
void ector_test_grad_atlas(TCase *tc);
void ector_test_span_slots(TCase *tc);
void ector_test_software_clip(TCase *tc);
void ector_test_software_mask(TCase *tc);

#endif
