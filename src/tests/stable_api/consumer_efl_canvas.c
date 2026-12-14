/* Stable-API consumer gate: Efl_Canvas.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it. See the README in this
 * directory.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Canvas.h>

int
main(void)
{
   /* Reference a stable symbol: the point is that efl_canvas_object_class_get is declared at
    * all in this view of the header. The value is not asserted, the class getters
    * are declared EWAPI (weak) and a weak undefined reference does not keep the
    * library in DT_NEEDED under --as-needed, so it may legitimately be NULL here.
    */
   const void * volatile sym = (const void *) efl_canvas_object_class_get;

   /* Efl.Gfx.Buffer is renderer/integration API, not beta API: a decoder handing
    * over planes must be able to name the plane structs, the access mode and the
    * calls without opting into the beta headers. */
   Efl_Gfx_Buffer_Plane plane = { 0 };
   Efl_Gfx_Buffer_Rw_Plane rw_plane = { 0 };
   Efl_Gfx_Buffer_Access_Mode volatile mode = EFL_GFX_BUFFER_ACCESS_MODE_READ |
                                              EFL_GFX_BUFFER_ACCESS_MODE_WRITE;
   const void * volatile calls[] = {
      (const void *) efl_gfx_buffer_map,
      (const void *) efl_gfx_buffer_unmap,
      (const void *) efl_gfx_buffer_plane_count_get,
      (const void *) efl_gfx_buffer_managed_set,
      (const void *) efl_gfx_buffer_managed_get,
      (const void *) efl_gfx_buffer_copy_set,
   };

   (void) sym;
   (void) plane;
   (void) rw_plane;
   (void) mode;
   (void) calls;

   return 0;
}
