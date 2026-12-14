#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#define EFL_NOLEGACY_API_SUPPORT
#include <Efl_Core.h>
#include "efl_app_suite.h"
#include "../efl_check.h"

/* What Efl.Divisor_Interpolator's documentation promises about its curve, at
 * the points where it can be worked out by hand. */
EFL_START_TEST(efl_app_test_divisor_interpolator)
{
   Eo *it;

   it = efl_new(EFL_DIVISOR_INTERPOLATOR_CLASS);
   ck_assert(EINA_DBL_EQ(efl_divisor_interpolator_divisor_get(it), 1.0));
   ck_assert_int_eq(efl_divisor_interpolator_power_get(it), 1);

   /* a divisor of 1 is linear */
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, 0.25), 0.25));
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, 0.5), 0.5));

   /* 0.5 * 2 * (1 - 0.5) + 0.5^2 */
   efl_divisor_interpolator_divisor_set(it, 2.0);
   ck_assert(EINA_DBL_EQ(efl_divisor_interpolator_divisor_get(it), 2.0));
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, 0.5), 0.75));

   /* both ends are fixed */
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, 0.0), 0.0));
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, 1.0), 1.0));

   /* 0.5 * 2 * (1 - 0.5^2) + 0.5^3: a higher power keeps the speed longer */
   efl_divisor_interpolator_power_set(it, 2);
   ck_assert_int_eq(efl_divisor_interpolator_power_get(it), 2);
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, 0.5), 0.875));

   /* no power at all is linear */
   efl_divisor_interpolator_power_set(it, 0);
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, 0.5), 0.5));

   /* out of range goes through untouched */
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, 1.5), 1.5));
   ck_assert(EINA_DBL_EQ(efl_interpolator_interpolate(it, -0.5), -0.5));

   efl_unref(it);
}
EFL_END_TEST

void
efl_app_test_efl_interpolator(TCase *tc)
{
   tcase_add_test(tc, efl_app_test_divisor_interpolator);
}
