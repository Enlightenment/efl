#ifndef _ELPUT_SUITE_H
# define _ELPUT_SUITE_H

# include <check.h>
#include "../efl_check.h"

/* No device is on this seat: libinput starts without opening any */
#define TEST_SEAT "seat-elput-test"

void elput_test_elput(TCase *tc);
void elput_test_async_open(TCase *tc);
void elput_test_input(TCase *tc);
void elput_test_logind(TCase *tc);

/* How many devices libinput finds on a seat, and has no use for */
void elput_test_input_probes_set(int probes);

#endif
