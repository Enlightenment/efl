#ifndef _EOLIAN_TS_SUITE_H
#define _EOLIAN_TS_SUITE_H

#include <check.h>
#include "../efl_check.h"

void eolian_ts_model_test(TCase *tc);
void eolian_ts_emit_test(TCase *tc);
void eolian_ts_emit_cleanup(void);
void eolian_ts_model_cleanup(void);

#endif // _EOLIAN_TS_SUITE_H
