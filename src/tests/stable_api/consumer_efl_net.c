/* Stable-API consumer gate: Efl_Net.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it.
 *
 * Every Efl.Net.* class is still beta, so there is no symbol of this header's own
 * library to reference yet: the check is that the header still parses and that
 * nothing outside a beta guard refers to a type that lives inside one.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Net.h>

int
main(void)
{
   return 0;
}
