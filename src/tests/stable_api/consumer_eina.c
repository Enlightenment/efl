/* Stable-API consumer gate: Eina.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it. See the README in this
 * directory.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Eina.h>

int
main(void)
{
   /* Reference a stable symbol so the link step is exercised as well. */
   const void * volatile sym = (const void *) eina_init;
   const void * volatile natural = (const void *) eina_str_natural_cmp;

   (void) sym;
   (void) natural;

   return 0;
}
