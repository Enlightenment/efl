#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include "edje_private.h"
#include "edje_vg_tree.h"

/* The nodes of tree i are in the "edje/vector_trees/<i>" key.  The paths of
 * its shapes are in "edje/vector_paths/<i>", as raw little endian arrays: the
 * commands of every shape in depth first order, then their points.  They
 * are copied to the shapes as they are, where an Eet array would be decoded
 * element by element and every double parsed from a string. */

typedef struct _Edje_Vg_Paths Edje_Vg_Paths;
struct _Edje_Vg_Paths
{
   unsigned char *commands;
   unsigned char *points;
   size_t         commands_size;
   size_t         points_size;
};

static void
_paths_size(const Edje_Vg_Node *n, Edje_Vg_Paths *paths)
{
   unsigned int i;

   if (n->type == EDJE_VG_NODE_SHAPE)
     {
        paths->commands_size += n->shape.commands_count * sizeof(uint32_t);
        paths->points_size += n->shape.points_count * sizeof(uint64_t);
     }
   else if (n->type == EDJE_VG_NODE_CONTAINER)
     {
        for (i = 0; i < n->container.children_count; i++)
          {
             _paths_size(&n->container.children[i], paths);
          }
     }
}

#ifdef WORDS_BIGENDIAN
static void
_paths_swap(Efl_Gfx_Path_Command *commands, unsigned int commands_count,
            double *points, unsigned int points_count)
{
   unsigned int i;

   for (i = 0; i < commands_count; i++)
     {
        commands[i] = eina_swap32(commands[i]);
     }
   for (i = 0; i < points_count; i++)
     {
        uint64_t p;

        memcpy(&p, &points[i], sizeof(p));
        p = eina_swap64(p);
        memcpy(&points[i], &p, sizeof(p));
     }
}
#endif

static void
_paths_put(const Edje_Vg_Node *n, Edje_Vg_Paths *paths)
{
   unsigned int i;

   if (n->type == EDJE_VG_NODE_SHAPE)
     {
        size_t commands_size = n->shape.commands_count * sizeof(uint32_t);
        size_t points_size = n->shape.points_count * sizeof(uint64_t);

        if (commands_size) memcpy(paths->commands, n->shape.commands, commands_size);
        if (points_size) memcpy(paths->points, n->shape.points, points_size);
#ifdef WORDS_BIGENDIAN
        _paths_swap((Efl_Gfx_Path_Command *)paths->commands,
                    n->shape.commands_count,
                    (double *)paths->points, n->shape.points_count);
#endif
        paths->commands += commands_size;
        paths->points += points_size;
     }
   else if (n->type == EDJE_VG_NODE_CONTAINER)
     {
        for (i = 0; i < n->container.children_count; i++)
          {
             _paths_put(&n->container.children[i], paths);
          }
     }
}

static Eina_Bool
_paths_get(Edje_Vg_Node *n, Edje_Vg_Paths *paths)
{
   unsigned int i;

   if (n->type == EDJE_VG_NODE_SHAPE)
     {
        size_t commands_size = n->shape.commands_count * sizeof(uint32_t);
        size_t points_size = n->shape.points_count * sizeof(uint64_t);

        if ((commands_size > paths->commands_size) ||
            (points_size > paths->points_size))
          return EINA_FALSE;
        if (commands_size)
          {
             n->shape.commands = malloc(commands_size);
             if (!n->shape.commands) return EINA_FALSE;
             memcpy(n->shape.commands, paths->commands, commands_size);
          }
        if (points_size)
          {
             n->shape.points = malloc(points_size);
             if (!n->shape.points) return EINA_FALSE;
             memcpy(n->shape.points, paths->points, points_size);
          }
#ifdef WORDS_BIGENDIAN
        _paths_swap(n->shape.commands, n->shape.commands_count,
                    n->shape.points, n->shape.points_count);
#endif
        paths->commands += commands_size;
        paths->commands_size -= commands_size;
        paths->points += points_size;
        paths->points_size -= points_size;
     }
   else if (n->type == EDJE_VG_NODE_CONTAINER)
     {
        for (i = 0; i < n->container.children_count; i++)
          {
             if (!_paths_get(&n->container.children[i], paths))
               return EINA_FALSE;
          }
     }
   return EINA_TRUE;
}

Eina_Bool
_edje_vg_tree_write(Eet_File *ef, unsigned int idx, const Edje_Vg_Tree *t,
                    int compress)
{
   Edje_Vg_Paths paths = { 0 };
   unsigned char *data;
   char key[64];
   size_t size;
   int written;

   snprintf(key, sizeof(key), "edje/vector_trees/%u", idx);
   if (eet_data_write(ef, _edje_edd_edje_vg_tree, key, t, compress) <= 0)
     return EINA_FALSE;

   snprintf(key, sizeof(key), "edje/vector_paths/%u", idx);
   if (t->root) _paths_size(t->root, &paths);
   size = paths.commands_size + paths.points_size;
   if (!size)
     {
        eet_delete(ef, key);
        return EINA_TRUE;
     }

   data = malloc(size);
   if (!data) return EINA_FALSE;
   paths.commands = data;
   paths.points = data + paths.commands_size;
   _paths_put(t->root, &paths);
   written = eet_write(ef, key, data, size, compress);
   free(data);
   return (written > 0);
}

Edje_Vg_Tree *
_edje_vg_tree_read(Eet_File *ef, unsigned int idx, Eina_Bool free_strings)
{
   Edje_Vg_Paths paths = { 0 };
   Edje_Vg_Tree *t;
   void *data = NULL;
   char key[64];
   int size = 0;

   snprintf(key, sizeof(key), "edje/vector_trees/%u", idx);
   t = eet_data_read(ef, _edje_edd_edje_vg_tree, key);
   if (!t) return NULL;
   if (!t->root) return t;

   _paths_size(t->root, &paths);
   if (!(paths.commands_size + paths.points_size)) return t;

   snprintf(key, sizeof(key), "edje/vector_paths/%u", idx);
   data = eet_read(ef, key, &size);
   if ((!data) ||
       ((size_t)size != (paths.commands_size + paths.points_size)))
     goto on_error;

   paths.commands = data;
   paths.points = paths.commands + paths.commands_size;
   if (!_paths_get(t->root, &paths)) goto on_error;
   free(data);
   return t;

on_error:
   free(data);
   _edje_vg_tree_free_fields(t, free_strings);
   free(t);
   return NULL;
}

static void
_stringshare_free(const char **str, Eina_Bool free_strings)
{
   if (!free_strings || !*str) return;
   eina_stringshare_del(*str);
   *str = NULL;
}

static void
_stops_free(Edje_Vg_Stop *stops, unsigned int stops_count,
            Eina_Bool free_strings)
{
   unsigned int i;

   for (i = 0; i < stops_count; i++)
     {
        _stringshare_free(&stops[i].color.color_class, free_strings);
     }
   free(stops);
}

void
_edje_vg_node_free_fields(Edje_Vg_Node *n, Eina_Bool free_strings)
{
   Edje_Vg_Node *orphan;
   unsigned int i;

   if (!n) return;

   _stringshare_free(&n->name, free_strings);
   _stringshare_free(&n->color.color_class, free_strings);

   switch (n->type)
     {
      case EDJE_VG_NODE_SHAPE:
        /* The arrays are heap allocated whichever model the strings follow. */
        free(n->shape.commands);
        n->shape.commands = NULL;
        n->shape.commands_count = 0;
        free(n->shape.points);
        n->shape.points = NULL;
        n->shape.points_count = 0;
        _stringshare_free(&n->shape.fill.color_class, free_strings);
        _stringshare_free(&n->shape.stroke_color.color_class, free_strings);
        _stringshare_free(&n->shape.gradient_ref, free_strings);
        free(n->shape.stroke_dash);
        n->shape.stroke_dash = NULL;
        n->shape.stroke_dash_count = 0;
        break;
      case EDJE_VG_NODE_CONTAINER:
        /* A tree the parser gave up on is not flattened. */
        EINA_LIST_FREE(n->container.children_pending, orphan)
          _edje_vg_node_free(orphan, free_strings);
        if (!n->container.children) break;
        for (i = 0; i < n->container.children_count; i++)
          {
             _edje_vg_node_free_fields(&n->container.children[i], free_strings);
          }
        free(n->container.children);
        n->container.children = NULL;
        n->container.children_count = 0;
        break;
      case EDJE_VG_NODE_GRADIENT_LINEAR:
      case EDJE_VG_NODE_GRADIENT_RADIAL:
        if (!n->gradient.stops) break;
        _stops_free(n->gradient.stops, n->gradient.stops_count, free_strings);
        n->gradient.stops = NULL;
        n->gradient.stops_count = 0;
        break;
      default:
        break;
     }
}

void
_edje_vg_node_free(Edje_Vg_Node *n, Eina_Bool free_strings)
{
   if (!n) return;
   _edje_vg_node_free_fields(n, free_strings);
   free(n);
}

void
_edje_vg_tree_free_fields(Edje_Vg_Tree *t, Eina_Bool free_strings)
{
   if (!t) return;
   _stringshare_free(&t->name, free_strings);
   _edje_vg_node_free(t->root, free_strings);
   t->root = NULL;
}

void
_edje_vg_tree_free(Edje_Vg_Tree *t)
{
   if (!t) return;
   _edje_vg_tree_free_fields(t, EINA_TRUE);
   free(t);
}

Edje_Vg_Tree *
_edje_vg_tree_new(void)
{
   Edje_Vg_Tree *t;

   t = calloc(1, sizeof(Edje_Vg_Tree));
   if (!t) return NULL;
   t->root = _edje_vg_node_new(EDJE_VG_NODE_CONTAINER);
   if (!t->root)
     {
        free(t);
        return NULL;
     }
   return t;
}

Edje_Vg_Node *
_edje_vg_node_new(Edje_Vg_Node_Type type)
{
   Edje_Vg_Node *n;

   n = calloc(1, sizeof(Edje_Vg_Node));
   if (!n) return NULL;
   n->type = type;
   n->visible = 1;
   n->color.r = n->color.g = n->color.b = n->color.a = 255;
   n->xform.sx = n->xform.sy = 1.0;
   if (type == EDJE_VG_NODE_SHAPE)
     {
        n->shape.fill.r = n->shape.fill.g = n->shape.fill.b = n->shape.fill.a = 255;
        n->shape.stroke_color.r = n->shape.stroke_color.g = 255;
        n->shape.stroke_color.b = n->shape.stroke_color.a = 255;
        n->shape.stroke_width = 0.0;
        n->shape.stroke_cap = EFL_GFX_CAP_BUTT;
        n->shape.stroke_join = EFL_GFX_JOIN_MITER;
        n->shape.fill_rule = EFL_GFX_FILL_RULE_WINDING;
     }
   else if (type == EDJE_VG_NODE_GRADIENT_RADIAL)
     {
        n->gradient.is_radial = 1;
     }
   return n;
}

void
_edje_vg_container_append(Edje_Vg_Node *parent, Edje_Vg_Node *child)
{
   if ((!parent) || (parent->type != EDJE_VG_NODE_CONTAINER) || (!child)) return;
   parent->container.children_pending =
      eina_list_append(parent->container.children_pending, child);
}

/* Move the pending children of n and of its descendants, after the
 * children n already has.  Each pending node is copied into the array,
 * which takes over what it holds, then freed. */
static Eina_Bool
_node_flatten(Edje_Vg_Node *n)
{
   Edje_Vg_Node *children, *child;
   unsigned int count, i;

   if (n->type != EDJE_VG_NODE_CONTAINER) return EINA_TRUE;

   if (n->container.children_pending)
     {
        count = n->container.children_count +
           eina_list_count(n->container.children_pending);
        children = realloc(n->container.children, count * sizeof(Edje_Vg_Node));
        if (!children)
          {
             EINA_LIST_FREE(n->container.children_pending, child)
               _edje_vg_node_free(child, EINA_TRUE);
             ERR("OOM flattening container children");
             return EINA_FALSE;
          }

        i = n->container.children_count;
        EINA_LIST_FREE(n->container.children_pending, child)
          {
             children[i++] = *child;
             free(child);
          }
        n->container.children = children;
        n->container.children_count = count;
     }

   for (i = 0; i < n->container.children_count; i++)
     {
        if (!_node_flatten(&n->container.children[i]))
          return EINA_FALSE;
     }
   return EINA_TRUE;
}

Eina_Bool
_edje_vg_tree_flatten(Edje_Vg_Tree *t)
{
   if ((!t) || (!t->root)) return EINA_TRUE;
   return _node_flatten(t->root);
}

static Edje_Vg_Node *
_node_by_name(Edje_Vg_Node *n, const char *name)
{
   Edje_Vg_Node *found;
   unsigned int i;

   if (n->name && !strcmp(n->name, name)) return n;
   if (n->type != EDJE_VG_NODE_CONTAINER) return NULL;
   for (i = 0; i < n->container.children_count; i++)
     {
        found = _node_by_name(&n->container.children[i], name);
        if (found) return found;
     }
   return NULL;
}

Edje_Vg_Node *
_edje_vg_tree_node_by_name(const Edje_Vg_Tree *t, const char *name)
{
   if ((!t) || (!t->root) || (!name)) return NULL;
   return _node_by_name(t->root, name);
}

static Eina_Bool
_node_names_unique(Edje_Vg_Node *n, Eina_Hash *seen, const char **dup_out)
{
   unsigned int i;

   if (n->name)
     {
        if (eina_hash_find(seen, n->name))
          {
             if (dup_out) *dup_out = n->name;
             return EINA_FALSE;
          }
        eina_hash_add(seen, n->name, n);
     }
   if (n->type != EDJE_VG_NODE_CONTAINER) return EINA_TRUE;
   for (i = 0; i < n->container.children_count; i++)
     {
        if (!_node_names_unique(&n->container.children[i], seen, dup_out))
          return EINA_FALSE;
     }
   return EINA_TRUE;
}

Eina_Bool
_edje_vg_tree_validate_unique_names(const Edje_Vg_Tree *t,
                                    const char **dup_out)
{
   Eina_Hash *seen;
   Eina_Bool unique;

   if ((!t) || (!t->root)) return EINA_TRUE;
   seen = eina_hash_string_superfast_new(NULL);
   if (!seen) return EINA_TRUE;
   unique = _node_names_unique(t->root, seen, dup_out);
   eina_hash_free(seen);
   return unique;
}

/* A malloc'ed copy of size bytes of src, or NULL when src is NULL, size is
 * 0 or on OOM. */
static void *
_memdup(const void *src, size_t size)
{
   void *dst;

   if ((!src) || (!size)) return NULL;
   dst = malloc(size);
   if (dst) memcpy(dst, src, size);
   return dst;
}

/* eina_stringshare_add(), not _ref(): str may live in an Eet dictionary. */
static const char *
_stringshare_dup(const char *str)
{
   return str ? eina_stringshare_add(str) : NULL;
}

static void
_color_binding_dup(Edje_Vg_Color_Binding *dst,
                   const Edje_Vg_Color_Binding *src)
{
   dst->r = src->r;
   dst->g = src->g;
   dst->b = src->b;
   dst->a = src->a;
   dst->color_class = _stringshare_dup(src->color_class);
}

static Edje_Vg_Stop *
_stops_dup(const Edje_Vg_Stop *src, unsigned int stops_count)
{
   Edje_Vg_Stop *stops;
   unsigned int i;

   stops = _memdup(src, stops_count * sizeof(Edje_Vg_Stop));
   if (!stops) return NULL;
   for (i = 0; i < stops_count; i++)
     {
        stops[i].color.color_class = _stringshare_dup(stops[i].color.color_class);
     }
   return stops;
}

/* Replace the path of dst with a copy of the one of src. */
static void
_shape_path_copy(Edje_Vg_Node *dst, const Edje_Vg_Node *src)
{
   free(dst->shape.commands);
   dst->shape.commands = _memdup(src->shape.commands,
                                 src->shape.commands_count *
                                 sizeof(Efl_Gfx_Path_Command));
   dst->shape.commands_count = dst->shape.commands ? src->shape.commands_count : 0;
   free(dst->shape.points);
   dst->shape.points = _memdup(src->shape.points,
                               src->shape.points_count * sizeof(double));
   dst->shape.points_count = dst->shape.points ? src->shape.points_count : 0;
}

static void
_shape_dash_copy(Edje_Vg_Node *dst, const Edje_Vg_Node *src)
{
   free(dst->shape.stroke_dash);
   dst->shape.stroke_dash = _memdup(src->shape.stroke_dash,
                                    src->shape.stroke_dash_count * sizeof(double));
   dst->shape.stroke_dash_count =
      dst->shape.stroke_dash ? src->shape.stroke_dash_count : 0;
}

/* Replace the stops of dst, owned as stringshares, with a copy of the ones
 * of src. */
static void
_gradient_stops_copy(Edje_Vg_Node *dst, const Edje_Vg_Node *src)
{
   if (dst->gradient.stops)
     _stops_free(dst->gradient.stops, dst->gradient.stops_count, EINA_TRUE);
   dst->gradient.stops = _stops_dup(src->gradient.stops, src->gradient.stops_count);
   dst->gradient.stops_count = dst->gradient.stops ? src->gradient.stops_count : 0;
}

static void
_gradient_geometry_copy(Edje_Vg_Node *dst, const Edje_Vg_Node *src)
{
   dst->gradient.x0 = src->gradient.x0;
   dst->gradient.y0 = src->gradient.y0;
   dst->gradient.x1 = src->gradient.x1;
   dst->gradient.y1 = src->gradient.y1;
   dst->gradient.radius = src->gradient.radius;
}

static void
_node_dup_into(Edje_Vg_Node *dst, const Edje_Vg_Node *src)
{
   unsigned int i;

   dst->type = src->type;
   dst->visible = src->visible;
   dst->name = _stringshare_dup(src->name);
   _color_binding_dup(&dst->color, &src->color);
   dst->xform = src->xform;

   switch (src->type)
     {
      case EDJE_VG_NODE_SHAPE:
        _shape_path_copy(dst, src);
        _color_binding_dup(&dst->shape.fill, &src->shape.fill);
        _color_binding_dup(&dst->shape.stroke_color, &src->shape.stroke_color);
        dst->shape.stroke_width = src->shape.stroke_width;
        dst->shape.stroke_cap = src->shape.stroke_cap;
        dst->shape.stroke_join = src->shape.stroke_join;
        dst->shape.fill_rule = src->shape.fill_rule;
        dst->shape.gradient_ref = _stringshare_dup(src->shape.gradient_ref);
        _shape_dash_copy(dst, src);
        break;
      case EDJE_VG_NODE_CONTAINER:
        if ((!src->container.children_count) || (!src->container.children)) break;
        dst->container.children = calloc(src->container.children_count,
                                         sizeof(Edje_Vg_Node));
        if (!dst->container.children) break;
        for (i = 0; i < src->container.children_count; i++)
          {
             _node_dup_into(&dst->container.children[i],
                            &src->container.children[i]);
          }
        dst->container.children_count = src->container.children_count;
        break;
      case EDJE_VG_NODE_GRADIENT_LINEAR:
      case EDJE_VG_NODE_GRADIENT_RADIAL:
        dst->gradient.spread = src->gradient.spread;
        _gradient_geometry_copy(dst, src);
        dst->gradient.is_radial = src->gradient.is_radial;
        _gradient_stops_copy(dst, src);
        break;
      default:
        break;
     }
}

Edje_Vg_Tree *
_edje_vg_tree_dup(const Edje_Vg_Tree *t)
{
   Edje_Vg_Tree *dst;

   if (!t) return NULL;

   dst = calloc(1, sizeof(Edje_Vg_Tree));
   if (!dst) return NULL;

   dst->name = _stringshare_dup(t->name);
   dst->vbx = t->vbx;
   dst->vby = t->vby;
   dst->vbw = t->vbw;
   dst->vbh = t->vbh;
   if (t->root)
     {
        dst->root = calloc(1, sizeof(Edje_Vg_Node));
        if (dst->root) _node_dup_into(dst->root, t->root);
     }
   return dst;
}

static void
_color_binding_raw_copy(Edje_Vg_Color_Binding *dst,
                        const Edje_Vg_Color_Binding *src)
{
   dst->r = src->r;
   dst->g = src->g;
   dst->b = src->b;
   dst->a = src->a;
}

void
_edje_vg_tree_apply_override(Edje_Vg_Tree *working,
                             const Edje_Vg_Override *ovr)
{
   const Edje_Vg_Node *src;
   Edje_Vg_Node *node;
   uint64_t m;

   if ((!working) || (!ovr) || (!ovr->target_name)) return;

   node = _edje_vg_tree_node_by_name(working, ovr->target_name);
   if ((!node) || (node->type != ovr->expected_type)) return;

   src = &ovr->payload;
   m = ovr->field_mask;
   if (m & EDJE_VG_OVR_VISIBLE)
     node->visible = src->visible;
   if (m & EDJE_VG_OVR_COLOR_RAW)
     _color_binding_raw_copy(&node->color, &src->color);
   if (m & EDJE_VG_OVR_COLOR_CLASS)
     eina_stringshare_replace(&node->color.color_class, src->color.color_class);
   if (m & EDJE_VG_OVR_TRANSFORM)
     node->xform = src->xform;
   if (m & EDJE_VG_OVR_PATH)
     _shape_path_copy(node, src);
   if (m & EDJE_VG_OVR_FILL_RAW)
     _color_binding_raw_copy(&node->shape.fill, &src->shape.fill);
   if (m & EDJE_VG_OVR_FILL_CLASS)
     eina_stringshare_replace(&node->shape.fill.color_class,
                              src->shape.fill.color_class);
   if (m & EDJE_VG_OVR_FILL_GRADIENT)
     eina_stringshare_replace(&node->shape.gradient_ref, src->shape.gradient_ref);
   if (m & EDJE_VG_OVR_STROKE_RAW)
     _color_binding_raw_copy(&node->shape.stroke_color, &src->shape.stroke_color);
   if (m & EDJE_VG_OVR_STROKE_CLASS)
     eina_stringshare_replace(&node->shape.stroke_color.color_class,
                              src->shape.stroke_color.color_class);
   if (m & EDJE_VG_OVR_STROKE_WIDTH)
     node->shape.stroke_width = src->shape.stroke_width;
   if (m & EDJE_VG_OVR_STROKE_DASH)
     _shape_dash_copy(node, src);
   if (m & EDJE_VG_OVR_STROKE_CAP)
     node->shape.stroke_cap = src->shape.stroke_cap;
   if (m & EDJE_VG_OVR_STROKE_JOIN)
     node->shape.stroke_join = src->shape.stroke_join;
   if (m & EDJE_VG_OVR_FILL_RULE)
     node->shape.fill_rule = src->shape.fill_rule;
   if (m & EDJE_VG_OVR_GRAD_GEOM)
     _gradient_geometry_copy(node, src);
   if (m & EDJE_VG_OVR_GRAD_SPREAD)
     node->gradient.spread = src->gradient.spread;
   if (m & EDJE_VG_OVR_GRAD_STOPS)
     _gradient_stops_copy(node, src);
}

Edje_Vg_Override *
_edje_vg_override_dup(const Edje_Vg_Override *src)
{
   const Edje_Vg_Node *sp;
   Edje_Vg_Override *dup;
   Edje_Vg_Node *dp;
   uint64_t m;

   if (!src) return NULL;

   dup = calloc(1, sizeof(Edje_Vg_Override));
   if (!dup) return NULL;

   dup->target_name = _stringshare_dup(src->target_name);
   dup->expected_type = src->expected_type;
   dup->field_mask = src->field_mask;

   sp = &src->payload;
   dp = &dup->payload;
   m = src->field_mask;
   if (m & EDJE_VG_OVR_VISIBLE)
     dp->visible = sp->visible;
   if (m & EDJE_VG_OVR_COLOR_RAW)
     _color_binding_raw_copy(&dp->color, &sp->color);
   if (m & EDJE_VG_OVR_COLOR_CLASS)
     dp->color.color_class = _stringshare_dup(sp->color.color_class);
   if (m & EDJE_VG_OVR_TRANSFORM)
     dp->xform = sp->xform;

   if (src->expected_type == EDJE_VG_NODE_SHAPE)
     {
        if (m & EDJE_VG_OVR_PATH)
          _shape_path_copy(dp, sp);
        if (m & EDJE_VG_OVR_FILL_RAW)
          _color_binding_raw_copy(&dp->shape.fill, &sp->shape.fill);
        if (m & EDJE_VG_OVR_FILL_GRADIENT)
          dp->shape.gradient_ref = _stringshare_dup(sp->shape.gradient_ref);
        if (m & EDJE_VG_OVR_FILL_CLASS)
          dp->shape.fill.color_class = _stringshare_dup(sp->shape.fill.color_class);
        if (m & EDJE_VG_OVR_STROKE_RAW)
          _color_binding_raw_copy(&dp->shape.stroke_color, &sp->shape.stroke_color);
        if (m & EDJE_VG_OVR_STROKE_CLASS)
          dp->shape.stroke_color.color_class =
             _stringshare_dup(sp->shape.stroke_color.color_class);
        if (m & EDJE_VG_OVR_STROKE_WIDTH)
          dp->shape.stroke_width = sp->shape.stroke_width;
        if (m & EDJE_VG_OVR_STROKE_DASH)
          _shape_dash_copy(dp, sp);
        if (m & EDJE_VG_OVR_STROKE_CAP)
          dp->shape.stroke_cap = sp->shape.stroke_cap;
        if (m & EDJE_VG_OVR_STROKE_JOIN)
          dp->shape.stroke_join = sp->shape.stroke_join;
        if (m & EDJE_VG_OVR_FILL_RULE)
          dp->shape.fill_rule = sp->shape.fill_rule;
     }
   else if ((src->expected_type == EDJE_VG_NODE_GRADIENT_LINEAR) ||
            (src->expected_type == EDJE_VG_NODE_GRADIENT_RADIAL))
     {
        if (m & EDJE_VG_OVR_GRAD_GEOM)
          _gradient_geometry_copy(dp, sp);
        if (m & EDJE_VG_OVR_GRAD_SPREAD)
          dp->gradient.spread = sp->gradient.spread;
        if (m & EDJE_VG_OVR_GRAD_STOPS)
          _gradient_stops_copy(dp, sp);
     }

   return dup;
}

void
_edje_vg_override_free(Edje_Vg_Override *ovr, Eina_Bool free_strings)
{
   Edje_Vg_Node *p;

   if (!ovr) return;

   p = &ovr->payload;
   _stringshare_free(&ovr->target_name, free_strings);
   _stringshare_free(&p->color.color_class, free_strings);

   if (ovr->expected_type == EDJE_VG_NODE_SHAPE)
     {
        free(p->shape.commands);
        free(p->shape.points);
        _stringshare_free(&p->shape.fill.color_class, free_strings);
        _stringshare_free(&p->shape.gradient_ref, free_strings);
        _stringshare_free(&p->shape.stroke_color.color_class, free_strings);
        free(p->shape.stroke_dash);
     }
   else if ((ovr->expected_type == EDJE_VG_NODE_GRADIENT_LINEAR) ||
            (ovr->expected_type == EDJE_VG_NODE_GRADIENT_RADIAL))
     {
        if (p->gradient.stops)
          _stops_free(p->gradient.stops, p->gradient.stops_count, free_strings);
     }

   free(ovr);
}

static void
_binding_class_emit(const Edje_Vg_Color_Binding *b, Edje_Vg_Class_Cb cb,
                    void *data)
{
   if (b->color_class) cb(b->color_class, data);
}

static void
_node_for_each_class(const Edje_Vg_Node *n, Edje_Vg_Class_Cb cb, void *data)
{
   unsigned int i;

   if (!n) return;
   _binding_class_emit(&n->color, cb, data);
   switch (n->type)
     {
      case EDJE_VG_NODE_SHAPE:
        _binding_class_emit(&n->shape.fill, cb, data);
        _binding_class_emit(&n->shape.stroke_color, cb, data);
        break;
      case EDJE_VG_NODE_CONTAINER:
        for (i = 0; i < n->container.children_count; i++)
          {
             _node_for_each_class(&n->container.children[i], cb, data);
          }
        break;
      case EDJE_VG_NODE_GRADIENT_LINEAR:
      case EDJE_VG_NODE_GRADIENT_RADIAL:
        for (i = 0; i < n->gradient.stops_count; i++)
          {
             _binding_class_emit(&n->gradient.stops[i].color, cb, data);
          }
        break;
     }
}

void
_edje_vg_tree_for_each_class_name(const Edje_Vg_Tree *t,
                                  Edje_Vg_Class_Cb cb,
                                  void *data)
{
   if ((!t) || (!cb)) return;
   _node_for_each_class(t->root, cb, data);
}

void
_edje_vg_overrides_for_each_class_name(const Eina_List *overrides,
                                       Edje_Vg_Class_Cb cb,
                                       void *data)
{
   const Edje_Vg_Override *ovr;
   const Eina_List *l;
   unsigned int i;

   if ((!overrides) || (!cb)) return;

   EINA_LIST_FOREACH(overrides, l, ovr)
     {
        if (ovr->field_mask & EDJE_VG_OVR_COLOR_CLASS)
          _binding_class_emit(&ovr->payload.color, cb, data);
        if (ovr->expected_type == EDJE_VG_NODE_SHAPE)
          {
             if (ovr->field_mask & EDJE_VG_OVR_FILL_CLASS)
               _binding_class_emit(&ovr->payload.shape.fill, cb, data);
             if (ovr->field_mask & EDJE_VG_OVR_STROKE_CLASS)
               _binding_class_emit(&ovr->payload.shape.stroke_color, cb, data);
          }
        if (((ovr->expected_type == EDJE_VG_NODE_GRADIENT_LINEAR) ||
             (ovr->expected_type == EDJE_VG_NODE_GRADIENT_RADIAL)) &&
            (ovr->field_mask & EDJE_VG_OVR_GRAD_STOPS))
          {
             for (i = 0; i < ovr->payload.gradient.stops_count; i++)
               {
                  _binding_class_emit(&ovr->payload.gradient.stops[i].color,
                                      cb, data);
               }
          }
     }
}

#define PATH_COMMANDS "MmLlHhVvCcSsQqTtAaZz"
#define PATH_NUMBER_CHARS "0123456789.+-eE"

static const char *
_path_separators_skip(const char *p)
{
   while ((*p == ' ') || (*p == '\t') || (*p == '\n') || (*p == '\r') ||
          (*p == ','))
     p++;
   return p;
}

Eina_Bool
_edje_vg_path_is_valid(const char *path)
{
   const char *p = path;

   if (!p) return EINA_FALSE;

   while (*p)
     {
        p = _path_separators_skip(p);
        if (!*p) break;
        if (!strchr(PATH_COMMANDS, *p)) return EINA_FALSE;
        p++;

        while (*p)
          {
             p = _path_separators_skip(p);
             if ((!*p) || strchr(PATH_COMMANDS, *p)) break;
             if (!strchr(PATH_NUMBER_CHARS, *p)) return EINA_FALSE;
             p++;
          }
     }
   return EINA_TRUE;
}
