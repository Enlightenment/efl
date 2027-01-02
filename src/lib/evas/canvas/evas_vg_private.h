#ifndef EVAS_VG_PRIVATE_H_
# define EVAS_VG_PRIVATE_H_

#include <Ector.h>

typedef struct _Efl_Canvas_Vg_Node_Data             Efl_Canvas_Vg_Node_Data;
typedef struct _Efl_Canvas_Vg_Container_Data        Efl_Canvas_Vg_Container_Data;
typedef struct _Efl_Canvas_Vg_Gradient_Data         Efl_Canvas_Vg_Gradient_Data;
typedef struct _Efl_Canvas_Vg_Interpolation         Efl_Canvas_Vg_Interpolation;
typedef struct _Efl_Canvas_Vg_Object_Data           Efl_Canvas_Vg_Object_Data;

typedef struct _Vg_Cache
{
   Eina_Hash             *vfd_hash;
   Eina_Hash             *vg_entry_hash;
   Eina_List             *vg_surface_keys;
   int                    ref;
} Vg_Cache;

typedef struct _Vg_Cache_Entry
{
   Evas                 *evas;
   char                 *hash_key;
   const Eina_File      *file;
   Eina_Stringshare     *key;
   int                   w;
   int                   h;
   Efl_VG               *root;
   int                   ref;
   Vg_File_Data         *vfd;
} Vg_Cache_Entry;

// holds the vg tree info set by the user
typedef struct _Vg_User_Entry
{
   int                   w; // current surface width
   int                   h; // current surface height
   Eina_Rect             path_bounds;
   Efl_VG               *root;
   Eina_Bool             stretched_image : 1; // drawn over all of path_bounds
} Vg_User_Entry;

struct _Efl_Canvas_Vg_Object_Data
{
   Efl_VG                    *root;
   Vg_Cache_Entry            *vg_entry;
   Vg_User_Entry             *user_entry; //holds the user set vg tree
   Evas_Object_Protected_Data *obj;
   Eina_Rect                  fill;
   Eina_Rect                  viewbox;
   Eina_Rect                  render_area; //Part of the vg tree being drawn
   unsigned int               width, height;
   Eina_Array                 cleanup;
   double                     align_x, align_y;
   Efl_Canvas_Vg_Fill_Mode    fill_mode;
   int                        frame_idx;
   void                      *ckeys[2];  //cache keys for first, last frames if animation
   unsigned int               mask_serial; //Last mask buffer the renderers were prepared for
   void                      *keep; //What the engine kept of the last drawing of the tree
   Efl_VG                    *kept_root; //The tree keep is for, only to compare

   Eina_Bool                  changed : 1;
   Eina_Bool                  sync_render : 1;
   Eina_Bool                  async_render : 1; //The render thread may be using the ector surface
};

/* What a tree draws, as far as it decides how it can be drawn. */
typedef struct _Vg_Paints
{
   unsigned int count;                 // visible fills, strokes and images
   Eina_Bool    translucent_group : 1; // one container at least is not opaque
   Eina_Bool    masked : 1;
   Eina_Bool    stretched_image : 1;   // an image covers all that is drawn
} Vg_Paints;

struct _Efl_Canvas_Vg_Node_Data
{
   Eina_Matrix3 *m;
   Efl_Canvas_Vg_Interpolation *intp;

   Ector_Renderer *renderer;

   Eina_List *users; //shapes filled or stroked with this gradient

   Efl_VG *vg_obj;
   Efl_Canvas_Vg_Object_Data *vd;

   void (*render_pre)(Evas_Object_Protected_Data *vg_pd, Efl_VG *node,
         Efl_Canvas_Vg_Node_Data *nd,
         void *engine, void *output, void *contenxt, Ector_Surface *surface,
         Eina_Matrix3 *ptransform, int opacity, Ector_Buffer *comp, Efl_Gfx_Vg_Composite_Method comp_method, void *data);
   void *data;

   double x, y;
   int r, g, b, a;
   Efl_Gfx_Change_Flag flags;

   Vg_Paints paints; //Of the tree drawn from this node

   Eina_Bool visibility : 1;
   Eina_Bool changed : 1;
   Eina_Bool paints_valid : 1; //paints is what the tree draws
   Eina_Bool paints_counted : 1; //A change here may change the paints of a tree
};

typedef struct _Vg_Composite
{
   Evas *canvas;                           //Canvas of gl_surface, a weak reference
   Ector_Buffer *buffer;                   //Composite Ector Buffer
   void *pixels;                           //Composite pixel buffer (actual data)
   unsigned int length;                    //pixel buffer data size
   unsigned int stride;                    //pixel buffer stride
   void *gl_surface;                       //Mask FBO (Evas_GL_Image* on GL, NULL on SW)
   Eina_Size2D size;                       //Composite boundary
   Eina_Position2D pos;                    //Where the pixel buffer lies in the vg tree
   Eina_Size2D gl_failed;                  //Object size without a mask surface
   Eina_Matrix3 transform;                 //Passed down by the parents of what was
   Eina_List *src;                         //Composite Sources
   unsigned int generation;                //Counts the builds of gl_surface
   unsigned int mask_generation;           //Build of the mask last seen
   Efl_Gfx_Vg_Composite_Method method;     //Composite Method
   int opacity;                            //Passed down like transform
   unsigned int serial;                    //Order in which buffers were built
} Vg_Comp;

struct _Efl_Canvas_Vg_Container_Data
{
   Eina_List *children;
   Eina_Hash *names;

   //Composite feature.
   Efl_Canvas_Vg_Node *comp_target; //Composite target
   Vg_Comp comp;                    //Composite target data

   /* Layer transparency feature.
      This buffer is only valid when the layer has transparency. */
   struct {
        Ector_Buffer *buffer;
        void *pixels;
        unsigned int length;                //blend buffer data size
        unsigned int stride;                //blend buffer stride
   } blend;

   unsigned int mask_walk;          //Last walk through the masks to come here
};

struct _Efl_Canvas_Vg_Gradient_Data
{
   // FIXME: Later on we should deduplicate it somehow (Using Ector ?).
   Efl_Gfx_Gradient_Stop *colors;
   unsigned int colors_count;

   Efl_Gfx_Gradient_Spread spread;
};

struct _Efl_Canvas_Vg_Interpolation
{
   Eina_Quaternion rotation;
   Eina_Quaternion perspective;
   Eina_Point_3D translation;
   Eina_Point_3D scale;
   Eina_Point_3D skew;
};

void                        evas_cache_vg_init(void);
void                        evas_cache_vg_shutdown(void);
Vg_Cache_Entry*             evas_cache_vg_entry_resize(Vg_Cache_Entry *entry, int w, int h);
Vg_Cache_Entry*             evas_cache_vg_entry_create(Evas *evas, const Eina_File *file, const char *key, int w, int h, Eina_List *vp_list);
Efl_VG*                     evas_cache_vg_tree_get(Vg_Cache_Entry *vg_entry, unsigned int frame_num);
void                        evas_cache_vg_entry_value_provider_update(Vg_Cache_Entry *vg_entry, Eina_List *vp_list);
void                        evas_cache_vg_entry_del(Vg_Cache_Entry *vg_entry);
Vg_File_Data *              evas_cache_vg_file_open(const Eina_File *file, const char *key, Evas *e, Eina_Bool shareable);
Eina_Bool                   evas_cache_vg_file_save(Efl_VG *root, int w, int h, const char *file, const char *key, const Efl_File_Save_Info *info);
Eina_Bool                   evas_cache_vg_entry_file_save(Vg_Cache_Entry *vg_entry, const char *file, const char *key, const Efl_File_Save_Info *info);
double                      evas_cache_vg_anim_duration_get(const Vg_Cache_Entry *vg_entry);
Eina_Bool                   evas_cache_vg_anim_sector_set(const Vg_Cache_Entry* vg_entry, const char *name, int startframe, int endframe);
Eina_Bool                   evas_cache_vg_anim_sector_get(const Vg_Cache_Entry* vg_entry, const char *name, int* startframe, int* endframe);
unsigned int                evas_cache_vg_anim_frame_count_get(const Vg_Cache_Entry *vg_entry);
Eina_Size2D                 evas_cache_vg_entry_default_size_get(const Vg_Cache_Entry *vg_entry);
void *                      evas_cache_vg_surface_key_get(Efl_Canvas_Vg_Node *root, int w, int h, int frame_idx);
// Forward declaration for the ector software surface GL composite accessor.
// The implementation lives in src/lib/ector/software/ector_software_surface.c.
// This allows canvas code (which cannot include ector_software_private.h) to
// set the GL FBO mask surface of the shapes drawn next on the shared ector
// surface.  It has to be called before each shape.  Without a surface, the
// method is how the shape combines with what is drawn before it; the last
// such call of a pass tells what the pass starts from.
ECTOR_API void ector_software_surface_gl_comp_set(Ector_Surface *obj, void *gl_surface,
                                                  int comp_method);

/* The method the mask of cd applies to its content with.  ADD and DIFFERENCE
 * combine a mask with the ones stacked under it: a container which is not a
 * mask itself starts from none, where both amount to a matte. */
static inline Efl_Gfx_Vg_Composite_Method
_evas_vg_mask_method_get(const Efl_Canvas_Vg_Container_Data *cd)
{
   if ((!cd->comp.src) &&
       ((cd->comp.method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD) ||
        (cd->comp.method == EFL_GFX_VG_COMPOSITE_METHOD_MASK_DIFFERENCE)))
     return EFL_GFX_VG_COMPOSITE_METHOD_MATTE_ALPHA;
   return cd->comp.method;
}

/* A mask which is added to, subtracted from, intersected with or xored with
 * the masks under it, which are stacked as its comp_target chain. */
static inline Eina_Bool
_evas_vg_mask_is_stack(const Efl_Canvas_Vg_Container_Data *pd)
{
   return (pd->comp.src &&
           (pd->comp.method >= EFL_GFX_VG_COMPOSITE_METHOD_MASK_ADD));
}

/* The group whose GL composite mask applies to the content of cd: cd itself
 * if it has one, else the one inherited from above, which may be NULL. */
static inline Efl_Canvas_Vg_Container_Data *
_evas_vg_masked_get(Efl_Canvas_Vg_Container_Data *cd, Efl_Canvas_Vg_Container_Data *masked)
{
   Efl_Canvas_Vg_Container_Data *cpd;
   Efl_Gfx_Vg_Composite_Method method = _evas_vg_mask_method_get(cd);

   // A mask stack is drawn in the surface of its first mask: a surface found
   // under one of its masks was made while it was not a mask, and is stale.
   if (!cd->comp_target || (method == EFL_GFX_VG_COMPOSITE_METHOD_NONE) ||
       _evas_vg_mask_is_stack(cd))
     return masked;
   cpd = efl_data_scope_get(cd->comp_target, EFL_CANVAS_VG_CONTAINER_CLASS);
   if ((!cpd) || (!cpd->comp.gl_surface)) return masked;
   return cd;
}

static inline void
_evas_vg_gl_mask_set(Ector_Surface *ector, Efl_Canvas_Vg_Container_Data *masked)
{
   Efl_Canvas_Vg_Container_Data *cpd;

   if (!masked)
     {
        ector_software_surface_gl_comp_set(ector, NULL, 0);
        return;
     }
   cpd = efl_data_scope_get(masked->comp_target, EFL_CANVAS_VG_CONTAINER_CLASS);
   ector_software_surface_gl_comp_set(ector, cpd->comp.gl_surface,
                                      _evas_vg_mask_method_get(masked));
}

void                        efl_canvas_vg_node_vg_obj_set(Efl_VG *node, Efl_VG *vg_obj, Efl_Canvas_Vg_Object_Data *vd);
void                        efl_canvas_vg_node_change(Efl_VG *node);
void                        efl_canvas_vg_container_vg_obj_update(Efl_VG *obj, Efl_Canvas_Vg_Node_Data *nd);
void                        efl_canvas_vg_bounds_transform(const Eina_Matrix3 *m, Eina_Rect *bounds);
void                        efl_canvas_vg_container_blend_buffer_clear(Efl_VG *obj, Efl_Canvas_Vg_Container_Data *cd);
Eina_Bool                   efl_canvas_vg_container_masks_stale(Efl_VG *node, unsigned int serial);

static inline void
efl_canvas_vg_object_change(Efl_Canvas_Vg_Object_Data *vd)
{
   if (!vd || (vd->changed && vd->obj->changed)) return;
   vd->changed = EINA_TRUE;
   evas_object_change(vd->obj->object, vd->obj);
}

static inline Efl_Canvas_Vg_Node_Data *
_evas_vg_render_pre(Evas_Object_Protected_Data *vg_pd, Efl_VG *child,
                    void *engine, void *output, void *context,
                    Ector_Surface *surface,
                    Eina_Matrix3 *transform,
                    int opacity,
                    Ector_Buffer *comp, Efl_Gfx_Vg_Composite_Method comp_method)
{
   if (!child) return NULL;
   Efl_Canvas_Vg_Node_Data *nd = efl_data_scope_get(child, EFL_CANVAS_VG_NODE_CLASS);
   if (nd) nd->render_pre(vg_pd, child, nd,
                          engine, output, context, surface,
                          transform, opacity, comp, comp_method, nd->data);
   return nd;
}

#define EFL_CANVAS_VG_COMPUTE_MATRIX(Current, Parent, Nd)                      \
  Eina_Matrix3 *Current = Nd->m;                                        \
  Eina_Matrix3 _matrix_tmp;                                             \
                                                                        \
  if (Parent)                                                           \
    {                                                                   \
       if (Current)                                                     \
         {                                                              \
            eina_matrix3_compose(Parent, Current, &_matrix_tmp);        \
            Current = &_matrix_tmp;                                     \
         }                                                              \
       else                                                             \
         {                                                              \
            eina_matrix3_identity(&_matrix_tmp);                        \
            eina_matrix3_translate(&_matrix_tmp, -(Nd->x), -(Nd->y));   \
            eina_matrix3_compose(Parent, &_matrix_tmp, &_matrix_tmp);   \
            eina_matrix3_translate(&_matrix_tmp, (Nd->x), (Nd->y));     \
            Current = &_matrix_tmp;                                     \
         }                                                              \
    }

#define EFL_CANVAS_VG_COMPUTE_ALPHA(Current_r, Current_g, Current_b, Current_a, Parent_Opacity, Nd)   \
  int Current_r = Nd->r;                                                \
  int Current_g = Nd->g;                                                \
  int Current_b = Nd->b;                                                \
  int Current_a = Nd->a;                                                \
                                                                        \
  if (Parent_Opacity < 255)                                             \
    {                                                                   \
       double pa = (double)Parent_Opacity / 255.0;                      \
       Current_r = (double)Current_r * pa;                              \
       Current_g = (double)Current_g * pa;                              \
       Current_b = (double)Current_b * pa;                              \
       Current_a = (double)Current_a * pa;                              \
    }

#endif
