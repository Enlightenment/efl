// Compiled without EFL_BETA_API_SUPPORT: every stable Evas class named here
// must be declared by <Evas.h> alone. Taking the addresses is enough: the
// declarations come from the header, and a symbol that the library does not
// export is a null weak reference, which main() reports.

#ifdef EFL_BETA_API_SUPPORT
# error "this test is about the stable API, it must be built without the beta macro"
#endif

#include <stdio.h>
#include <Evas.h>

typedef void (*Stable_Symbol)(void);

#define STABLE(sym) ((Stable_Symbol)(sym))

static const Stable_Symbol _stable[] =
{
   // Classes the stable programs use to build a canvas.
   STABLE(efl_canvas_object_class_get),
   STABLE(efl_canvas_group_class_get),
   STABLE(efl_canvas_textblock_class_get),
   STABLE(efl_canvas_scene_interface_get),
   STABLE(efl_gfx_mapping_mixin_get),
   // Input events.
   STABLE(efl_input_pointer_class_get),
   STABLE(efl_input_key_class_get),
   STABLE(efl_input_hold_class_get),
   STABLE(efl_input_focus_class_get),
   STABLE(efl_input_device_class_get),
   STABLE(efl_input_event_mixin_get),
   STABLE(efl_input_clickable_mixin_get),
   // Animations.
   STABLE(efl_canvas_animation_class_get),
   STABLE(efl_canvas_alpha_animation_class_get),
   STABLE(efl_canvas_group_animation_class_get),
   STABLE(efl_canvas_object_animation_mixin_get),
   STABLE(efl_canvas_object_animation_start),
   STABLE(efl_canvas_object_animation_stop),
   STABLE(efl_canvas_object_animation_pause_set),
};

int
main(void)
{
   unsigned int i;
   int missing = 0;

   // A strong reference keeps libevas linked, as the weak ones do not.
   evas_init();
   for (i = 0; i < sizeof(_stable) / sizeof(_stable[0]); i++)
     {
        if (_stable[i]) continue;
        fprintf(stderr, "stable symbol %u is not exported\n", i);
        missing++;
     }
   evas_shutdown();
   return missing ? 1 : 0;
}
