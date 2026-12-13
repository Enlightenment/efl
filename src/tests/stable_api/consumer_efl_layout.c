/* Stable-API consumer gate: Efl_Layout.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it.
 *
 * @Efl.Canvas.Layout itself is still beta; the three Efl.Layout.* interfaces are
 * the only stable entities this header exposes today.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Layout.h>

int
main(void)
{
   /* Reference a stable symbol: the point is that efl_layout_calc_interface_get is declared at
    * all in this view of the header. The value is not asserted, the class getters
    * are declared EWAPI (weak) and a weak undefined reference does not keep the
    * library in DT_NEEDED under --as-needed, so it may legitimately be NULL here.
    */
   const void * volatile sym = (const void *) efl_layout_calc_interface_get;

   (void) sym;

   return 0;
}
