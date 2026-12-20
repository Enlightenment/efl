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

/* The graphics interfaces an image is used through, and the two classes that
 * take their pixels from elsewhere.
 */
static void
show_images(Eo *scene)
{
   Eo *image, *proxy, *snapshot;

   image = efl_add(EFL_CANVAS_IMAGE_CLASS, scene,
                   efl_file_set(efl_added, "picture.png"));
   efl_file_load(image);
   efl_gfx_image_scale_method_set(image, EFL_GFX_IMAGE_SCALE_METHOD_FIT);
   efl_gfx_image_can_upscale_set(image, EINA_FALSE);
   efl_gfx_fill_auto_set(image, EINA_FALSE);
   efl_gfx_fill_set(image, EINA_RECT(0, 0, 16, 16));
   efl_gfx_filter_program_set(image, "blend {}", "a-filter");
   efl_gfx_blur_radius_set(image, 2.0, 2.0);
   (void) efl_gfx_view_size_get(image);
   (void) efl_gfx_buffer_plane_count_get(image);
   (void) efl_gfx_buffer_size_get(image);

   if (efl_gfx_frame_controller_animated_get(image))
     {
        (void) efl_gfx_frame_controller_frame_count_get(image);
        (void) efl_gfx_frame_controller_loop_type_get(image);
        efl_gfx_frame_controller_frame_set(image, 2);
     }

   proxy = efl_add(EFL_CANVAS_PROXY_CLASS, scene);
   efl_canvas_proxy_source_set(proxy, image);

   snapshot = efl_add(EFL_CANVAS_SNAPSHOT_CLASS, scene);
   efl_gfx_entity_visible_set(snapshot, EINA_TRUE);
}

/* A vector shape, its path, its dashes, and a gradient to fill it with. The
 * classes that implement these interfaces are still beta, so the objects are
 * handed in. */
static void
draw_vector(Eo *shape, Eo *gradient)
{
   static const Efl_Gfx_Path_Command_Type commands[] = {
      EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO,
      EFL_GFX_PATH_COMMAND_TYPE_LINE_TO,
      EFL_GFX_PATH_COMMAND_TYPE_LINE_TO,
      EFL_GFX_PATH_COMMAND_TYPE_CLOSE
   };
   static const double points[] = { 0, 0, 50, 0, 25, 40 };
   static const Efl_Gfx_Dash dashes[] = { { 4.0, 2.0 } };
   static const Efl_Gfx_Gradient_Stop stops[] = {
      { 0.0, 255, 0, 0, 255 },
      { 1.0, 0, 0, 255, 255 }
   };
   Eina_Slice cmds_out, points_out;

   efl_gfx_path_set(shape,
                    EINA_SLICE_C_ARRAY(commands),
                    EINA_SLICE_C_ARRAY(points));
   efl_gfx_path_get(shape, &cmds_out, &points_out);
   (void) efl_gfx_path_command_length(EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO);

   efl_gfx_shape_stroke_width_set(shape, 2.0);
   efl_gfx_shape_stroke_dash_set(shape, EINA_SLICE_C_ARRAY(dashes));
   efl_gfx_shape_fill_rule_set(shape, EFL_GFX_FILL_RULE_ODD_EVEN);

   efl_gfx_gradient_stop_set(gradient, EINA_SLICE_C_ARRAY(stops));
}

/* Color classes: a name a theme gives to a color, overridden by the caller. */
static void
recolor(Eo *obj)
{
   efl_gfx_color_class_set(obj, "/fg/normal/text", EFL_GFX_COLOR_CLASS_LAYER_NORMAL,
                           255, 128, 0, 255);
   efl_gfx_color_class_code_set(obj, "/fg/normal/text", EFL_GFX_COLOR_CLASS_LAYER_NORMAL,
                                "#ff8000ff");
   efl_gfx_color_class_del(obj, "/fg/normal/text");
   efl_gfx_color_class_clear(obj);
}

/* An object given its colour and the hints of the container that places it
 * in the one expression that creates it. */
static Eo *
place_a_rectangle(Eo *scene)
{
   return efl_add(EFL_CANVAS_RECTANGLE_CLASS, scene,
                  efl_gfx_color_set(efl_added, 255, 0, 0, 255),
                  efl_gfx_hint_weight_set(efl_added, 1.0, 0.0),
                  efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(10, 20)),
                  efl_gfx_hint_align_set(efl_added, 0.0, 0.5),
                  efl_gfx_hint_fill_set(efl_added, EINA_TRUE, EINA_FALSE));
}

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
   (void) show_images;
   (void) draw_vector;
   (void) recolor;
   (void) place_a_rectangle;

   return 0;
}
