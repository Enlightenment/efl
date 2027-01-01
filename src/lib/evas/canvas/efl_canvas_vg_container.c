#include "evas_common_private.h"
#include "evas_private.h"

#include "evas_vg_private.h"

#define MY_CLASS EFL_CANVAS_VG_CONTAINER_CLASS

// Return EINA_TRUE if the composite method requires a mask texture
// (i.e., it belongs to the matte/mask family handled by the GL span path).
static inline Eina_Bool
_comp_method_needs_mask(Efl_Gfx_Vg_Composite_Method m)
{
   return ((m == EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA) ||
           (m == EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE) ||
           (m == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT) ||
           (m == EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT));
}

// Orders the mask buffers as they are built, by any vector object.
static unsigned int _mask_serial = 0;

static void
_invalidate_cb(void *data EINA_UNUSED, const Efl_Event *event)
{
   Efl_Canvas_Vg_Container_Data *pd;
   Eina_List *l;
   Efl_VG* child;

   pd = efl_data_scope_get(event->object, MY_CLASS);

   /* Clean up all the references by copying.
      If the container is copied, it copies its children as well.
      Since evas_vg_node is duplicated using efl_add_ref(),
      we definitely call efl_unref() after that. */
   EINA_LIST_FOREACH(pd->children, l, child)
      efl_unref(child);
}

/* In a GL mask surface, the shapes of a stacked mask are combined by the
 * engine with what is drawn before them, according to @p combine.  @p masked
 * is the group whose mask applies to them, if any. */
static void
_draw_comp(Evas_Object_Protected_Data *obj, Efl_VG *node,
           Ector_Surface *ector, void *engine, void *output,
           void *context, Efl_Canvas_Vg_Container_Data *masked,
           Efl_Gfx_Vg_Composite_Method combine)
{
   if (!efl_gfx_entity_visible_get(node)) return;

   if (efl_isa(node, EFL_CANVAS_VG_CONTAINER_CLASS))
     {
        Efl_Canvas_Vg_Container_Data *cd =
           efl_data_scope_get(node, EFL_CANVAS_VG_CONTAINER_CLASS);

        Eina_Bool stack = _evas_vg_mask_is_stack(cd);

        masked = _evas_vg_masked_get(cd, masked);

        //Draw Composite Image.
        Efl_VG *child;
        Eina_List *l;
        EINA_LIST_FOREACH(cd->children, l, child)
          _draw_comp(obj, child, ector, engine, output, context, masked,
                     (stack && (child == cd->comp_target)) ? cd->comp.method : combine);
     }
   else
     {
        Efl_Canvas_Vg_Node_Data *nd = efl_data_scope_get(node, EFL_CANVAS_VG_NODE_CLASS);

        // A quad takes a mask or a combination: adding is what it does anyway.
        if (combine &&
            !(masked && (combine == EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD)))
          ector_software_surface_gl_comp_set(ector, NULL, combine);
        else _evas_vg_gl_mask_set(ector, masked);
        ENFN->ector_renderer_draw(engine, output, context, nd->renderer, NULL, EINA_FALSE);
     }
}

/* The masks stacked under a mask, from the nearest one.  A stack which comes
 * back to one of its masks ends there. */
static Eina_List *
_mask_stack_get(Efl_VG *mask)
{
   Efl_Canvas_Vg_Container_Data *pd = efl_data_scope_get(mask, MY_CLASS);
   Eina_List *stack = NULL;
   Efl_VG *stacked;

   if (pd->comp.method < EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD) return NULL;

   for (stacked = pd->comp_target; stacked; stacked = pd->comp_target)
     {
        if ((stacked == mask) || eina_list_data_find(stack, stacked)) break;
        stack = eina_list_append(stack, stacked);
        pd = efl_data_scope_get(stacked, MY_CLASS);
     }
   return stack;
}

// The shapes of the masks stacked under a mask are drawn into its buffer: they
// have to be prepared again for the one being built.
static void
_mask_stack_flag(Efl_VG *mask)
{
   Eina_List *stack = _mask_stack_get(mask);
   Efl_VG *stacked;

   EINA_LIST_FREE(stack, stacked)
     {
        Efl_Canvas_Vg_Node_Data *nd =
           efl_data_scope_get(stacked, EFL_CANVAS_VG_NODE_CLASS);

        nd->flags = EFL_GFX_CHANGE_FLAG_ALL;
     }
}

/* A matte, or a method applied to content as one. */
static inline Eina_Bool
_method_is_matte(Efl_Gfx_Vg_Composite_Method method)
{
   return ((method == EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA) ||
           (method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT));
}

/* A mask may be shared, be masked by what it masks, or contain it: a walk
 * through the masks has a number, and enters a container once. */
static unsigned int _mask_walk = 0;

static inline Eina_Bool
_mask_walk_enter(Efl_Canvas_Vg_Container_Data *pd, unsigned int walk)
{
   if (pd->mask_walk == walk) return EINA_FALSE;
   pd->mask_walk = walk;
   return EINA_TRUE;
}

// Whether a mask which applies under @p node was built again, by another object
// sharing it, since the buffers up to @p serial were: the renderers then point
// to a buffer which is gone or holds what that object needed.
static Eina_Bool
_masks_stale(Efl_VG *node, unsigned int serial, unsigned int walk)
{
   Efl_Canvas_Vg_Container_Data *cd, *mask_cd;
   Eina_List *l;
   Efl_VG *child;

   if (!efl_isa(node, MY_CLASS)) return EINA_FALSE;
   cd = efl_data_scope_get(node, MY_CLASS);
   if (!_mask_walk_enter(cd, walk)) return EINA_FALSE;
   if (cd->comp_target)
     {
        mask_cd = efl_data_scope_get(cd->comp_target, MY_CLASS);
        if (mask_cd->comp.buffer && (mask_cd->comp.serial > serial))
          return EINA_TRUE;
        if (_masks_stale(cd->comp_target, serial, walk)) return EINA_TRUE;
     }
   EINA_LIST_FOREACH(cd->children, l, child)
     {
        if (_masks_stale(child, serial, walk)) return EINA_TRUE;
     }
   return EINA_FALSE;
}

Eina_Bool
efl_canvas_vg_container_masks_stale(Efl_VG *node, unsigned int serial)
{
   return _masks_stale(node, serial, ++_mask_walk);
}

/* The group whose GL mask also applies to what @p user takes from its mask pd,
 * which a matte of its own would otherwise replace.  What applies to a mask is
 * what applies to what it masks, wherever it is in the tree.  A mask shared by
 * several groups has one surface for all of them, and none. */
static Efl_Canvas_Vg_Container_Data *
_outer_masked_get(const Efl_Canvas_Vg_Container_Data *pd, Efl_VG *user)
{
   const unsigned int walk = ++_mask_walk;
   Efl_VG *node = user;

   if (eina_list_count(pd->comp.src) != 1) return NULL;
   while (node && efl_isa(node, MY_CLASS))
     {
        Efl_Canvas_Vg_Container_Data *cd = efl_data_scope_get(node, MY_CLASS);

        if (!_mask_walk_enter(cd, walk)) return NULL;
        if (cd->comp.src)
          {
             if (eina_list_count(cd->comp.src) != 1) return NULL;
             node = eina_list_data_get(cd->comp.src);
             cd = efl_data_scope_get(node, MY_CLASS);
             if (!_method_is_matte(_evas_vg_mask_method_get(cd))) return NULL;
             continue;
          }
        node = efl_parent_get(node);
        if ((!node) || (!efl_isa(node, MY_CLASS))) break;
        cd = efl_data_scope_get(node, MY_CLASS);
        if (_evas_vg_masked_get(cd, NULL)) return cd;
     }
   return NULL;
}

static Eina_Bool _nested_masks_flag(Efl_Canvas_Vg_Container_Data *pd,
                                    Eina_Bool notify, unsigned int walk);

/* The masks of pd and of what is inside of it carry the masks around them:
 * flag them to be built again, along with the way down to them.  With
 * @p notify, outside of a render, their users and parents are told too. */
static Eina_Bool
_masks_flag(Efl_VG *node, Eina_Bool notify, unsigned int walk)
{
   Efl_Canvas_Vg_Container_Data *cd = efl_data_scope_get(node, MY_CLASS);
   Efl_Canvas_Vg_Node_Data *nd;
   Eina_Bool found;

   found = _nested_masks_flag(cd, notify, walk);
   if (cd->comp_target && (cd->comp.method != EFL_GFX_VG_COMPOSITE_METHOD_NONE))
     {
        nd = efl_data_scope_get(cd->comp_target, EFL_CANVAS_VG_NODE_CLASS);
        _nested_masks_flag(efl_data_scope_get(cd->comp_target, MY_CLASS),
                           notify, walk);
        if (notify) efl_canvas_vg_node_change(cd->comp_target);
        else nd->flags = EFL_GFX_CHANGE_FLAG_ALL;
        found = EINA_TRUE;
     }
   if (found && (!notify))
     {
        nd = efl_data_scope_get(node, EFL_CANVAS_VG_NODE_CLASS);
        nd->flags = EFL_GFX_CHANGE_FLAG_ALL;
     }
   return found;
}

static Eina_Bool
_nested_masks_flag(Efl_Canvas_Vg_Container_Data *pd, Eina_Bool notify,
                   unsigned int walk)
{
   Eina_Bool found = EINA_FALSE;
   Efl_VG *child;
   Eina_List *l;

   if (!_mask_walk_enter(pd, walk)) return EINA_FALSE;
   EINA_LIST_FOREACH(pd->children, l, child)
     {
        Efl_Canvas_Vg_Container_Data *cd;

        if (!efl_isa(child, MY_CLASS)) continue;
        cd = efl_data_scope_get(child, MY_CLASS);
        if (cd->comp.src) continue;
        if (_masks_flag(child, notify, walk)) found = EINA_TRUE;
     }
   return found;
}

static Ector_Buffer *
_prepare_comp(Evas_Object_Protected_Data *obj,     //vector object
              Efl_Canvas_Vg_Node* comp_target,
              void *engine, void *output, void *context,
              Ector_Surface *surface,
              Eina_Matrix3 *ptransform,
              Eina_Matrix3 *ctransform,
              int p_opacity,
              int c_opacity,
              Ector_Buffer *comp,
              Efl_Gfx_Vg_Composite_Method comp_method)
{
   Efl_Canvas_Vg_Container_Data *pd = efl_data_scope_get(comp_target, MY_CLASS);
   Efl_Canvas_Vg_Node_Data *nd =
         efl_data_scope_get(comp_target, EFL_CANVAS_VG_NODE_CLASS);
   Efl_Canvas_Vg_Object_Data *od =
         efl_data_scope_get(obj->object, EFL_CANVAS_VG_OBJECT_CLASS);
   const Eina_Rect area = od->render_area;
   const Eina_Matrix3 *passed = ptransform;
   int passed_opacity = p_opacity;
   Efl_Canvas_Vg_Container_Data *outer = NULL;
   Eina_Matrix3 transform;
   Eina_List *stack;
   Efl_VG *stacked;

   // Stacked masks are drawn with what the masked group itself passes down,
   // and a GL surface keeps them until something here changes.
   if (ENFN->gl_surface_read_pixels &&
       (pd->comp.method >= EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD))
     {
        passed = ctransform;
        passed_opacity = c_opacity;
     }

   if (passed) eina_matrix3_copy(&transform, passed);
   else eina_matrix3_identity(&transform);

   // A mask is drawn with what the parents of what it masks pass down to it.
   // A change of those does not flag it.
   if ((pd->comp.buffer || pd->comp.gl_surface) &&
       ((pd->comp.opacity != passed_opacity) ||
        (!eina_matrix3_equal(&pd->comp.transform, &transform))))
     nd->flags = EFL_GFX_CHANGE_FLAG_ALL;

   // The CPU mask buffer shares the pixel coordinates of the buffer being drawn,
   // so it has to be built again when that one moves or changes size.
   if (pd->comp.buffer &&
       ((pd->comp.pos.x != area.x) || (pd->comp.pos.y != area.y) ||
        (pd->comp.size.w != area.w) || (pd->comp.size.h != area.h)))
     nd->flags = EFL_GFX_CHANGE_FLAG_ALL;

   // A GL engine which could not make a mask surface tries again at another
   // size.  Some never can: not trying at every frame keeps a mask as it is.
   if (ENFN->gl_surface_read_pixels &&
       pd->comp.buffer && (!pd->comp.gl_surface) &&
       ((pd->comp.gl_failed.w != obj->cur->geometry.w) ||
        (pd->comp.gl_failed.h != obj->cur->geometry.h)))
     nd->flags = EFL_GFX_CHANGE_FLAG_ALL;

   // The GL mask surface covers the object.
   if (pd->comp.gl_surface &&
       ((pd->comp.size.w != obj->cur->geometry.w) ||
        (pd->comp.size.h != obj->cur->geometry.h)))
     nd->flags = EFL_GFX_CHANGE_FLAG_ALL;

   if (nd->flags == EFL_GFX_CHANGE_FLAG_NONE)
     {
        if (od->mask_serial < pd->comp.serial)
          od->mask_serial = pd->comp.serial;
        return pd->comp.buffer;
     }
   _mask_stack_flag(comp_target);
   eina_matrix3_copy(&pd->comp.transform, &transform);
   pd->comp.opacity = passed_opacity;
   uint32_t init_buffer = 0x0;

   //1. Composite Size
   Eina_Size2D size;
   size.w = obj->cur->geometry.w;
   size.h = obj->cur->geometry.h;

   //FIXME: If composite method is SUBSTRACT or INTERSECT, buffer fills in white color(Full alpha color).
   if (pd->comp.method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT ||
       pd->comp.method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT)
     init_buffer = 0xFFFFFFFF;

   // GL span-buffer path: render the mask shapes into a dedicated FBO surface
   // through the same span-buffer pipeline.  This runs during render_pre,
   // which is BEFORE the main VG object's eng_ector_begin(), so the shared
   // ector surface is free and the nested begin/end does not conflict with
   // any outer begin/end for the main VG render.
   //
   // The mask FBO surface is kept alive on pd->comp.gl_surface across frames
   // and reused when the size matches.  The draw phase of the main VG object
   // hands it to each shape it masks.
   if (ENFN->gl_surface_read_pixels)  // GL engine only - SW engine sets this to NULL
     {
        int err = 0;
        void *mask_surface = pd->comp.gl_surface;

        // Create or resize mask FBO.
        if (mask_surface)
          {
             int mw = 0, mh = 0;
             ENFN->image_size_get(ENC, mask_surface, &mw, &mh);
             if ((mw != size.w) || (mh != size.h))
               {
                  ENFN->ector_surface_destroy(ENC, mask_surface);
                  // Making its replacement may fail.
                  pd->comp.gl_surface = mask_surface = NULL;
               }
          }
        if (!mask_surface)
          {
             // Use ector_mask_surface_create when available so the mask FBO
             // gets a dedicated GL texture that cannot be atlas-shared with the
             // main VG FBO, preventing a read/write feedback loop in the shader.
             if (ENFN->ector_mask_surface_create)
               mask_surface = ENFN->ector_mask_surface_create(ENC, size.w, size.h, &err);
             else
               mask_surface = ENFN->ector_surface_create(ENC, size.w, size.h, &err);
             if (err || (!mask_surface)) goto gl_mask_fallback;
          }
        pd->comp.gl_surface = mask_surface;
        pd->comp.size.w = size.w;
        pd->comp.size.h = size.h;
        if (pd->comp.canvas != obj->layer->evas->evas)
          {
             if (pd->comp.canvas)
               efl_wref_del(pd->comp.canvas, &pd->comp.canvas);
             efl_wref_add(obj->layer->evas->evas, &pd->comp.canvas);
          }

        // Prepare mask shapes via render_pre.
        // The nested composite chain (MASK_ADD) is handled first, exactly as
        // in the CPU path below, but using NULL as the comp buffer since the
        // GL path does not create a CPU comp buffer here.
        stack = _mask_stack_get(comp_target);
        EINA_LIST_FREE(stack, stacked)
          {
             Efl_Canvas_Vg_Container_Data *target_pd, *src_pd;

             target_pd = efl_data_scope_get(stacked, MY_CLASS);
             src_pd = efl_data_scope_get(eina_list_data_get(target_pd->comp.src), MY_CLASS);
             _evas_vg_render_pre(obj, stacked,
                                 engine, output, context, surface,
                                 ctransform, c_opacity, NULL, src_pd->comp.method);
          }

        _evas_vg_render_pre(obj, comp_target,
                            engine, output, context, surface,
                            ptransform, p_opacity, NULL, comp_method);

        // Render mask shapes into the FBO via span-buffer pipeline.
        // eng_ector_begin installs span collectors on the shared ector surface;
        // _draw_comp drives ector_renderer_draw to populate them;
        // eng_ector_end uploads and draws them to mask_surface's FBO.
        RGBA_Draw_Context *dc = evas_common_draw_context_new();
        evas_common_draw_context_set_render_op(dc, _EVAS_RENDER_COPY);
        evas_common_draw_context_set_color(dc, 255, 255, 255, 255);

        if (_method_is_matte(comp_method))
          outer = _outer_masked_get(pd, eina_list_data_get(pd->comp.src));

        Evas_Ector_Target target = {
           .area = { 0, 0, size.w, size.h }, .clear = EINA_TRUE
        };

        if (ENFN->ector_begin(ENC, mask_surface, dc, surface, &target, EINA_FALSE))
          {
             _draw_comp(obj, comp_target, surface, engine, mask_surface, context,
                        outer, EFL_GFX_VG_COMPOSITE_METHOD_NONE);
             pd->comp.generation++;
             // Without a surface, the method tells what the stack starts from.
             // Only a stacked mask among the children is drawn: without one,
             // there is nothing to take away from a full mask.
             ector_software_surface_gl_comp_set
               (surface, NULL,
                (pd->comp_target && (efl_parent_get(pd->comp_target) == comp_target)) ?
                pd->comp.method : EFL_GFX_VG_COMPOSITE_METHOD_NONE);
             ENFN->image_dirty_region(ENC, mask_surface, 0, 0, size.w, size.h);
             ENFN->ector_end(ENC, mask_surface, dc, surface, EINA_FALSE);
          }

        evas_common_draw_context_free(dc);

        // Signal to the caller that there is no CPU comp buffer.
        // The mask FBO reference lives on pd->comp.gl_surface, where
        // _evas_vg_gl_mask_set() picks it up.
        return NULL;
     }

gl_mask_fallback:
   // Fallback: original CPU pixel buffer path (software backend or GL surface
   // creation failure).
   if (ENFN->gl_surface_read_pixels) pd->comp.gl_failed = size;
   size = area.size;

   // The mask is drawn from here with the ector surface that the render thread
   // uses for the previous objects, one of which may also read this mask.
   if (od->async_render) evas_thread_queue_wait();

   //2. Reusable ector buffer?
   if (pd->comp.buffer &&
       ((pd->comp.size.w != size.w) ||
       (pd->comp.size.h != size.h)))

     {
        if (pd->comp.pixels)
          ector_buffer_unmap(pd->comp.buffer, pd->comp.pixels, pd->comp.length);
        efl_unref(pd->comp.buffer);
        pd->comp.buffer = NULL;
     }

   if (!pd->comp.buffer)
     {
        pd->comp.buffer = ENFN->ector_buffer_new(ENC, obj->layer->evas->evas,
                                                 size.w, size.h,
                                                 EFL_GFX_COLORSPACE_ARGB8888,
                                                 ECTOR_BUFFER_FLAG_DRAWABLE |
                                                 ECTOR_BUFFER_FLAG_CPU_READABLE |
                                                 ECTOR_BUFFER_FLAG_CPU_WRITABLE);
        pd->comp.size.w = size.w;
        pd->comp.size.h = size.h;

        //Map
        pd->comp.pixels = ector_buffer_map(pd->comp.buffer, &pd->comp.length,
                                           (ECTOR_BUFFER_FLAG_DRAWABLE |
                                            ECTOR_BUFFER_FLAG_CPU_READABLE |
                                            ECTOR_BUFFER_FLAG_CPU_WRITABLE),
                                           0, 0, size.w, size.h,
                                           EFL_GFX_COLORSPACE_ARGB8888,
                                           &pd->comp.stride);
        if (!pd->comp.pixels) ERR("Failed to map VG composite buffer");

        //If composite method is SUBSTRACT or INTERSECT, Buffer needs initialize.
        if (pd->comp.pixels &&
            (pd->comp.method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT ||
             pd->comp.method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT))
          memset(pd->comp.pixels, init_buffer, pd->comp.length);
     }
   else
     {
        if (pd->comp.pixels)
          memset(pd->comp.pixels, init_buffer, pd->comp.length);
     }

   if (!pd->comp.buffer) ERR("Composite Buffer is invalid");
   pd->comp.pos = area.pos;

   //FIXME: This code means that there is another composite container.
   if (pd->comp.method >= EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD)
     {
        comp = pd->comp.buffer;
        stack = _mask_stack_get(comp_target);
        EINA_LIST_FREE(stack, stacked)
          {
             Efl_Canvas_Vg_Container_Data *target_pd, *src_pd;

             target_pd = efl_data_scope_get(stacked, MY_CLASS);
             src_pd = efl_data_scope_get(eina_list_data_get(target_pd->comp.src), MY_CLASS);
             _evas_vg_render_pre(obj, stacked,
                                 engine, output, context, surface,
                                 ctransform, c_opacity, comp, src_pd->comp.method);
          }
     }

   //3. Prepare Drawing shapes.
   _evas_vg_render_pre(obj, comp_target,
                       engine, output, context,
                       surface,
                       ptransform, p_opacity, comp, comp_method);

   //4. Generating Composite Image.
   ector_buffer_pixels_set(surface, pd->comp.pixels, size.w, size.h, pd->comp.stride,
                           EFL_GFX_COLORSPACE_ARGB8888, EINA_TRUE);
   ector_surface_reference_point_set(surface, area.x, area.y);
   if (ENFN->gl_surface_read_pixels)
     _draw_comp(obj, comp_target, surface, engine, output, context, NULL,
                EFL_GFX_VG_COMPOSITE_METHOD_NONE);
   else
     {
        // Neither the clips nor the colors of the canvas apply to a mask.
        RGBA_Draw_Context *dc = evas_common_draw_context_new();

        evas_common_draw_context_set_clip(dc, 0, 0, size.w, size.h);
        _draw_comp(obj, comp_target, surface, engine, NULL, dc, NULL,
                   EFL_GFX_VG_COMPOSITE_METHOD_NONE);
        evas_common_draw_context_free(dc);
     }

   pd->comp.serial = od->mask_serial = ++_mask_serial;
   return pd->comp.buffer;
}

static void
_efl_canvas_vg_container_render_pre(Evas_Object_Protected_Data *vg_pd,
                                    Efl_VG *obj EINA_UNUSED,
                                    Efl_Canvas_Vg_Node_Data *nd,
                                    void *engine, void *output, void *context,
                                    Ector_Surface *surface,
                                    Eina_Matrix3 *ptransform,
                                    int p_opacity,
                                    Ector_Buffer *comp,
                                    Efl_Gfx_Vg_Composite_Method comp_method,
                                    void *data)
{
   Efl_Canvas_Vg_Container_Data *pd = data;
   Eina_List *l;
   Efl_VG *child;
   Efl_Gfx_Change_Flag flag;
   Efl_Gfx_Vg_Composite_Method method;

   if (nd->flags == EFL_GFX_CHANGE_FLAG_NONE) return;

   flag = nd->flags;
   nd->flags = EFL_GFX_CHANGE_FLAG_NONE;

   // The children keep their flags, and are prepared once it is shown.
   if (!nd->visibility) return;

   EFL_CANVAS_VG_COMPUTE_MATRIX(ctransform, ptransform, nd);
   EFL_CANVAS_VG_COMPUTE_ALPHA(c_r, c_g, c_b, c_a, p_opacity, nd);

   //Container may have composite target.
   //FIXME : _prepare_comp() should only work in cases with matte or masking.
   // This condition is valid because the masking use same type as matte.
   method = _evas_vg_mask_method_get(pd);

   // GL draws a whole mask stack in the surface of its first mask: the masks
   // of the stack have none of their own.
   Eina_Bool gl_stack = (!comp) && _evas_vg_mask_is_stack(pd) &&
      vg_pd->layer->evas->engine.func->gl_surface_read_pixels;

   if (pd->comp_target && (!gl_stack) && _comp_method_needs_mask(method))
     {
        comp_method = method;
        comp = _prepare_comp(vg_pd, pd->comp_target,
                             engine, output, context, surface,
                             ptransform, ctransform, p_opacity, c_a, comp, comp_method);

        // From here on comp_method is handed to this container's own children,
        // i.e. to the *source* shapes, for which the mask is already built and
        // only has to be applied.  MASK_INTERSECT and MASK_SUBSTRACT describe
        // how a mask is combined while it is being built, and the software
        // rasterizer maps them onto _comp_mask_ins()/_comp_mask_sub(), which
        // only ever mutate the mask buffer and never write the raster buffer.
        // Letting the source shapes reach those would draw nothing at all.
        // Applying an intersect mask is exactly MATTE_ALPHA, and applying a
        // subtract mask is exactly MATTE_ALPHA_INVERSE, which is also what the
        // GL span shader does for these two methods.  Note that _prepare_comp()
        // above still gets the original method, since the mask-building pass
        // does need the combining behaviour.
        if (comp_method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_INTERSECT)
          comp_method = EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA;
        else if (comp_method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_SUBSTRACT)
          comp_method = EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA_INVERSE;
     }

   //If the container has transparency, it internally alpha blends with ector buffer.
   //So ector buffer must be created synchronously.
   if (c_a < 255 && vg_pd && vg_pd->object)
     {
        Efl_Canvas_Vg_Object_Data *od = efl_data_scope_get(vg_pd->object, EFL_CANVAS_VG_OBJECT_CLASS);
        od->sync_render = EINA_TRUE;
     }

   // The masks inside of a masked group are drawn under its mask.
   if (pd->comp_target)
     {
        Efl_Canvas_Vg_Container_Data *mask_pd =
           efl_data_scope_get(pd->comp_target, MY_CLASS);

        if (pd->comp.mask_generation != mask_pd->comp.generation)
          {
             pd->comp.mask_generation = mask_pd->comp.generation;
             _nested_masks_flag(pd, EINA_FALSE, ++_mask_walk);
          }
     }

   EINA_LIST_FOREACH(pd->children, l, child)
     {
        //Don't need to update composite nodes.
        if (efl_isa(child, MY_CLASS))
          {
             Efl_Canvas_Vg_Container_Data *child_cd =
                efl_data_scope_get(child, MY_CLASS);
             if (child_cd->comp.src) continue;
          }

        //Skip Gradients. they will be updated by Shape.
        if (efl_isa(child, EFL_CANVAS_VG_GRADIENT_CLASS))
          continue;

        Efl_Canvas_Vg_Node_Data *child_nd =
           efl_data_scope_get(child, EFL_CANVAS_VG_NODE_CLASS);

        if (flag & EFL_GFX_CHANGE_FLAG_MATRIX)
          child_nd->flags |= EFL_GFX_CHANGE_FLAG_MATRIX;

        // Note: If Vg.Container has transparency, this is calculated by _evas_vg_render in Efl.Canvas.Vg.Object.
        //       Therefore, there is no need to propagate the transparency of the container to the child.
        //       However, if there is a composition target, the child must refer to the parent's opacity.
        //       Because _evas_vg_render does not support opacity calculation for containers that need to be composited.
        //       These things need to be refactored in a better way later.
        // If there is a composite (CPU buffer or GL FBO mask), children must
        // inherit the container's opacity.  In the GL span-buffer path,
        // comp is NULL even when a mask FBO was prepared, so also check for
        // gl_surface on the comp_target's pd.
        Eina_Bool has_comp = (comp != NULL) || (gl_stack && pd->comp_target);
        if ((!has_comp) && pd->comp_target)
          {
             Efl_Canvas_Vg_Container_Data *cpd =
                efl_data_scope_get(pd->comp_target, MY_CLASS);
             if (cpd && cpd->comp.gl_surface) has_comp = EINA_TRUE;
          }
        c_a = !has_comp ? 255 : c_a;

        _evas_vg_render_pre(vg_pd, child,
                            engine, output, context, surface,
                            ctransform, c_a, comp, comp_method);
     }
}

static Eo *
_efl_canvas_vg_container_efl_object_constructor(Eo *obj,
                                      Efl_Canvas_Vg_Container_Data *pd)
{
   Efl_Canvas_Vg_Node_Data *nd;

   pd->names = eina_hash_stringshared_new(NULL);

   obj = efl_constructor(efl_super(obj, MY_CLASS));

   nd = efl_data_scope_get(obj, EFL_CANVAS_VG_NODE_CLASS);
   nd->render_pre = _efl_canvas_vg_container_render_pre;
   nd->data = pd;
   nd->flags = EFL_GFX_CHANGE_FLAG_ALL;

   efl_gfx_color_set(obj, 255, 255, 255, 255);

   return obj;
}

static void
_mask_user_del(Efl_VG *mask, Efl_VG *user)
{
   Efl_Canvas_Vg_Container_Data *mask_pd = efl_data_scope_get(mask, MY_CLASS);
   Eo *parent = efl_parent_get(mask);

   mask_pd->comp.src = eina_list_remove(mask_pd->comp.src, user);
   efl_canvas_vg_node_change(mask);
   /* Without a user to draw it the mask may have stayed flagged, and would
    * then not flag the parent that now has to draw it. */
   if (parent && efl_isa(parent, EFL_CANVAS_VG_NODE_CLASS))
     efl_canvas_vg_node_change(parent);
}

static void
_efl_canvas_vg_container_efl_object_destructor(Eo *obj,
                                               Efl_Canvas_Vg_Container_Data *pd)
{
   efl_canvas_vg_container_blend_buffer_clear(obj, pd);

   //Destroy comp surface
   if (pd->comp.buffer)
     {
        if (pd->comp.pixels)
          ector_buffer_unmap(pd->comp.buffer, pd->comp.pixels, pd->comp.length);
        efl_unref(pd->comp.buffer);
     }

   // The mask may outlive the vector objects which built it and their canvas.
   // Without the canvas, the surface is leaked: its engine is gone.
   if (pd->comp.canvas)
     {
        Evas_Public_Data *evas =
           efl_data_scope_get(pd->comp.canvas, EVAS_CANVAS_CLASS);

        if (pd->comp.gl_surface)
          evas->engine.func->ector_surface_destroy(_evas_engine_context(evas),
                                                   pd->comp.gl_surface);
        efl_wref_del(pd->comp.canvas, &pd->comp.canvas);
     }

   if (pd->comp_target) _mask_user_del(pd->comp_target, obj);
   efl_unref(pd->comp_target);
   eina_list_free(pd->comp.src);
   eina_hash_free(pd->names);

   efl_destructor(efl_super(obj, MY_CLASS));
}

static void
_efl_canvas_vg_container_efl_gfx_path_bounds_get(const Eo *obj EINA_UNUSED,
                                                 Efl_Canvas_Vg_Container_Data *pd,
                                                 Eina_Rect *r)
{
   Eina_Rect s;
   Eina_Bool first = EINA_TRUE;
   Eina_List *l;
   Eo *child;

   EINA_RECT_SET(s, -1, -1, 0, 0);
   *r = EINA_RECT_EMPTY();

   EINA_LIST_FOREACH(pd->children, l, child)
     {
        Eina_Position2D pos = efl_gfx_entity_position_get(child);
        const Eina_Matrix3 *child_matrix = efl_canvas_vg_node_transformation_get(child);
        double miterlimit = 0.0, stroke_gap = 0.0;
        int stroke_gap_int;

        if (efl_isa(child, EFL_CANVAS_VG_SHAPE_CLASS))
          {
             miterlimit = efl_gfx_shape_stroke_miterlimit_get(child);
             stroke_gap = efl_gfx_shape_stroke_width_get(child) * (miterlimit <= 0 ? 1 : miterlimit);
          }
        // convert stroke_gap to an int and round it up to the 
        stroke_gap_int = 2 * ((stroke_gap + 1.0000) / 2);
        if (first)
          {
             efl_gfx_path_bounds_get(child, r);
             if (stroke_gap_int > 0)
               {
                  r->pos.x -= stroke_gap_int / 2;
                  r->pos.y -= stroke_gap_int / 2;
                  r->size.w += stroke_gap_int;
                  r->size.h += stroke_gap_int;
               }
             efl_canvas_vg_bounds_transform(child_matrix, r);
             r->pos.x += pos.x;
             r->pos.y += pos.y;
             first = EINA_FALSE;
          }
        else
          {
             efl_gfx_path_bounds_get(child, &s);
             if (stroke_gap_int > 0)
               {
                  s.pos.x -= stroke_gap_int / 2;
                  s.pos.y -= stroke_gap_int / 2;
                  s.size.w += stroke_gap_int;
                  s.size.h += stroke_gap_int;
               }
             efl_canvas_vg_bounds_transform(child_matrix, &s);
             s.pos.x += pos.x;
             s.pos.y += pos.y;
             eina_rectangle_union(&r->rect, &s.rect);
          }
     }
}

static Efl_VG *
_efl_canvas_vg_container_child_get(Eo *obj EINA_UNUSED, Efl_Canvas_Vg_Container_Data *pd, const char *name)
{
   const char *tmp = eina_stringshare_add(name);
   Efl_VG *r;

   r = eina_hash_find(pd->names, tmp);
   eina_stringshare_del(tmp);

   return r;
}

static Eina_Iterator *
_efl_canvas_vg_container_children_get(Eo *obj EINA_UNUSED, Efl_Canvas_Vg_Container_Data *pd)
{
   return eina_list_iterator_new(pd->children);
}

static const Eina_List *
_efl_canvas_vg_container_children_direct_get(Eo *obj EINA_UNUSED, Efl_Canvas_Vg_Container_Data *pd)
{
   return pd->children;
}

static Eina_Bool
_efl_canvas_vg_container_efl_gfx_path_interpolate(Eo *obj, Efl_Canvas_Vg_Container_Data *pd, const Efl_VG *from, const Efl_VG *to, double pos_map)
{
   Eina_Iterator *from_it, *to_it;
   Eina_List *l;
   Eina_Bool r, res = EINA_TRUE;
   Eo *from_child, *to_child, *child;

   //Check if both objects have same type
   if (!(efl_isa(from, MY_CLASS) && efl_isa(to, MY_CLASS)))
     return EINA_FALSE;

   //Interpolates this nodes
   r = efl_gfx_path_interpolate(efl_super(obj, MY_CLASS), from, to, pos_map);
   if (!r) return EINA_FALSE;

   from_it = efl_canvas_vg_container_children_get((Efl_VG *)from);
   to_it = efl_canvas_vg_container_children_get((Efl_VG *)to);

   //Interpolates children
   EINA_LIST_FOREACH (pd->children, l, child)
     {
        res &= eina_iterator_next(from_it, (void **)&from_child);
        res &= eina_iterator_next(to_it, (void **)&to_child);
        if (!res && (efl_class_get(from_child) != efl_class_get(to_child) ||
            (efl_class_get(child) != efl_class_get(from_child))))
          {
             r = EINA_FALSE;
             break;
          }
        r = efl_gfx_path_interpolate(child, from_child, to_child, pos_map);
        if (!r) break;
     }

   //Interpolates Composite
   Efl_Canvas_Vg_Container_Data *fromd = efl_data_scope_get(from, MY_CLASS);
   Efl_Canvas_Vg_Container_Data *tod = efl_data_scope_get(to, MY_CLASS);

   if (fromd->comp_target && tod->comp_target && pd->comp_target)
     {
        if (!efl_gfx_path_interpolate(pd->comp_target,
                                      fromd->comp_target, tod->comp_target, pos_map))
          return EINA_FALSE;
     }

   eina_iterator_free(from_it);
   eina_iterator_free(to_it);

   return r;
}

static void
_efl_canvas_vg_container_efl_canvas_vg_node_comp_method_set(Eo *obj,
                                                            Efl_Canvas_Vg_Container_Data *pd,
                                                            Efl_Canvas_Vg_Node *target,
                                                            Efl_Gfx_Vg_Composite_Method method)
{
   // The method is also how this container combines the masks stacked under it
   // when it is one itself: without a mask of its own, it has none.
   if (!target) method = EFL_GFX_VG_COMPOSITE_METHOD_NONE;
   if ((pd->comp_target == target) && (pd->comp.method == method)) return;

   EINA_SAFETY_ON_FALSE_RETURN(!target || efl_isa(target, MY_CLASS));

   if (pd->comp_target != target)
     {
        if (pd->comp_target) _mask_user_del(pd->comp_target, obj);

        if (target)
          {
             Efl_Canvas_Vg_Container_Data *pd2 =
                efl_data_scope_get(target, MY_CLASS);
             pd2->comp.src = eina_list_append(pd2->comp.src, obj);
          }
        efl_replace(&pd->comp_target, target);
     }

   pd->comp.method = method;
   efl_canvas_vg_node_change(obj);
   /* A mask that was drawn before is only built again when flagged. */
   efl_canvas_vg_node_change(target);
   _masks_flag(obj, EINA_TRUE, ++_mask_walk);
}

static void
_efl_canvas_vg_container_efl_object_parent_set(Eo *obj,
                                               Efl_Canvas_Vg_Container_Data *cd EINA_UNUSED,
                                               Eo *parent)
{
   efl_parent_set(efl_super(obj, MY_CLASS), parent);

   Efl_Canvas_Vg_Node_Data *nd = efl_data_scope_get(obj, EFL_CANVAS_VG_NODE_CLASS);
   efl_canvas_vg_container_vg_obj_update(obj, nd);
   /* Moved into or out of a masked group. */
   if (parent && efl_isa(parent, MY_CLASS))
     _masks_flag(obj, EINA_TRUE, ++_mask_walk);
}

EOLIAN static Efl_VG *
_efl_canvas_vg_container_efl_duplicate_duplicate(const Eo *obj,
                                                 Efl_Canvas_Vg_Container_Data *pd)
{
   Eina_List *l;
   Efl_VG *child;
   Efl_VG *container;
   Efl_VG *comp_target = NULL;

   container = efl_duplicate(efl_super(obj, MY_CLASS));
   efl_event_callback_add(container, EFL_EVENT_INVALIDATE, _invalidate_cb, NULL);

   //Copy Composite
   if (pd->comp_target)
     {
        /* OPTIMIZE: How to skip copying the target
           if this target is linked to multiple sources?? */
        comp_target = efl_duplicate(pd->comp_target);

        // A mask among the children takes its place below: the shapes of
        // stacked masks are combined in the order of the children.
        //FIXME: comp_target parent should be its own parent(duplicated obj this case)
        if (efl_parent_get(pd->comp_target) != obj)
          efl_parent_set(comp_target, container);
     }

   //Copy Children
   EINA_LIST_FOREACH(pd->children, l, child)
     {
        if (child == pd->comp_target)
          {
             efl_parent_set(comp_target, container);
             continue;
          }
        //Skip, a mask is copied with what it masks.
        if (efl_isa(child, MY_CLASS))
          {
             Efl_Canvas_Vg_Container_Data *pd2 =
                efl_data_scope_get(child, MY_CLASS);
             if (pd2->comp.src) continue;
          }

        Efl_VG *eo = efl_duplicate(child);
        efl_parent_set(eo, container);
     }

   if (comp_target)
     efl_canvas_vg_node_comp_method_set(container, comp_target, pd->comp.method);

   return container;
}

void
efl_canvas_vg_container_vg_obj_update(Efl_VG *obj, Efl_Canvas_Vg_Node_Data *nd)
{
   if (!obj) return;

   Efl_Canvas_Vg_Container_Data *cd = efl_data_scope_get(obj, MY_CLASS);
   if (!cd) return;

   Eina_List *l;
   Efl_VG* child;

   EINA_LIST_FOREACH(cd->children, l, child)
     {
        Efl_Canvas_Vg_Node_Data *child_nd =
           efl_data_scope_get(child, EFL_CANVAS_VG_NODE_CLASS);

        if (child_nd->vg_obj == nd->vg_obj) continue;

        child_nd->vg_obj = nd->vg_obj;
        child_nd->vd = nd->vd;

        if (efl_isa(child, MY_CLASS))
          efl_canvas_vg_container_vg_obj_update(child, child_nd);
     }
}

void
efl_canvas_vg_container_blend_buffer_clear(Efl_VG *obj EINA_UNUSED, Efl_Canvas_Vg_Container_Data *cd)
{
   if (!cd->blend.buffer) return;

   if (cd->blend.pixels)
     {
        ector_buffer_unmap(cd->blend.buffer, cd->blend.pixels, cd->blend.length);
        cd->blend.pixels = NULL;
     }
   if (cd->blend.buffer) efl_unref(cd->blend.buffer);
   cd->blend.buffer = NULL;
}

EVAS_API Evas_Vg_Container *
evas_vg_container_add(Evas_Object *parent)
{
   /* Warn it because the usage has been changed.
      We can remove this message after v1.21. */
   if (!parent)
     {
        ERR("Efl_VG Container doesn't allow null parent!");
        return NULL;
     }
   return efl_add(MY_CLASS, parent);
}

#include "efl_canvas_vg_container.eo.c"
#include "efl_canvas_vg_container_eo.legacy.c"
