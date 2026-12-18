/* Stable-API consumer gate: the accessibility API, through Elementary.h.
 *
 * Built with -UEFL_BETA_API_SUPPORT. Elementary.h pulls the same wrapper
 * headers as Efl_Ui.h, and legacy applications include it alone: what is
 * beta must stay hidden from them as well.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Elementary.h>

#include "access_beta_names.h"

static const void * volatile classes[] = {
   (const void *) efl_access_object_mixin_get,
   (const void *) efl_access_text_interface_get,
};

int
main(void)
{
   (void) classes;

   return 0;
}
