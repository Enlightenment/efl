#include "ecore_wl2_suite.h"

EFL_START_TEST(ecore_wl2_simple)
{
}
EFL_END_TEST

EFL_START_TEST(ecore_wl2_reinit)
{
   ck_assert_int_eq(ecore_wl2_shutdown(), 0);
   ck_assert_int_eq(ecore_wl2_init(), 1);
}
EFL_END_TEST

EFL_START_TEST(wl2_session_recovery_disable)
{
   //FIXME: Need some discussion about how to validate this API in TC.
   ecore_wl2_session_recovery_disable();
}
EFL_END_TEST

void
ecore_wl2_test_init(TCase *tc)
{
   tcase_add_test(tc, ecore_wl2_simple);
   tcase_add_test(tc, ecore_wl2_reinit);
   if (getenv("WAYLAND_DISPLAY") && (getenv("E_START")))
     {
        tcase_add_test(tc, wl2_session_recovery_disable);
     }
}
