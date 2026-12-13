/* Stable-API consumer gate: Efl_MVVM_Common.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_MVVM_Common.h>

int
main(void)
{
   /* Reference a stable symbol: the point is that efl_model_interface_get is declared at
    * all in this view of the header. The value is not asserted, the class getters
    * are declared EWAPI (weak) and a weak undefined reference does not keep the
    * library in DT_NEEDED under --as-needed, so it may legitimately be NULL here.
    */
   const void * volatile sym = (const void *) efl_model_interface_get;

   (void) sym;

   return 0;
}
