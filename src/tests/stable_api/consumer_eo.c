/* Stable-API consumer gate: Eo.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it. See the README in this
 * directory.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Eo.h>

/* Not called: an object that lends another its functions, and a child found
 * by name, with the beta API off. */
static void
compose(Eo *obj, Eo *helper)
{
   if (efl_composite_attach(obj, helper))
     {
        (void) efl_composite_part_is(helper);
        efl_composite_detach(obj, helper);
     }
   (void) efl_name_find(obj, "child");
}

/* Not called either: overriding one object's function with
 * efl_object_override(), and calling the function it replaced through
 * Efl.Object_Override. */
static Eina_Stringshare *
_my_name_get(const Eo *obj, void *pd)
{
   (void) pd;
   return efl_name_get(efl_super(obj, EFL_OBJECT_OVERRIDE_CLASS));
}

static void
override(Eo *obj)
{
   EFL_OPS_DEFINE(ops, EFL_OBJECT_OP_FUNC(efl_name_get, _my_name_get));

   if (efl_object_override(obj, &ops))
     efl_object_override(obj, NULL);
}

int
main(void)
{
   const void * volatile fns[] = { (const void *) compose, (const void *) override };

   /* Reference a stable symbol: the point is that efl_object_class_get is declared at
    * all in this view of the header. The value is not asserted, the class getters
    * are declared EWAPI (weak) and a weak undefined reference does not keep the
    * library in DT_NEEDED under --as-needed, so it may legitimately be NULL here.
    */
   const void * volatile sym = (const void *) efl_object_class_get;

   (void) sym;
   (void) fns;

   return 0;
}
