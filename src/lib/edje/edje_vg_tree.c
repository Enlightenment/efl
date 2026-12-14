#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <math.h>
#include "edje_private.h"
#include "edje_vg_tree.h"

static Eina_Bool
_streq(const char *a, const char *b)
{
   if (a == b) return EINA_TRUE;
   if ((!a) || (!b)) return EINA_FALSE;
   return !strcmp(a, b);
}

static double
_mix(double a, double b, double pos)
{
   return ((1.0 - pos) * a) + (pos * b);
}

static Eina_Bool
_transform_equal(const Edje_Vg_Transform *a, const Edje_Vg_Transform *b)
{
   int i;

   if ((a->tx != b->tx) || (a->ty != b->ty)) return EINA_FALSE;
   if (a->angle != b->angle) return EINA_FALSE;
   if ((a->sx != b->sx) || (a->sy != b->sy)) return EINA_FALSE;
   if (a->has_matrix != b->has_matrix) return EINA_FALSE;
   if (!a->has_matrix) return EINA_TRUE;
   for (i = 0; i < 9; i++)
     {
        if (a->m[i] != b->m[i]) return EINA_FALSE;
     }
   return EINA_TRUE;
}

/* The row-major matrix of translate(tx, ty) rotate(angle) scale(sx, sy). */
static void
_decomposed_to_matrix(const Edje_Vg_Transform *t, double m[9])
{
   double rad = (t->angle * M_PI) / 180.0;
   double c = cos(rad);
   double s = sin(rad);

   m[0] = t->sx * c;
   m[1] = -t->sy * s;
   m[2] = t->tx;
   m[3] = t->sx * s;
   m[4] = t->sy * c;
   m[5] = t->ty;
   m[6] = 0.0;
   m[7] = 0.0;
   m[8] = 1.0;
}

/* When either side is a matrix, the matrices are interpolated element by
 * element.  Otherwise each component is, the angle along the shortest arc. */
static void
_xform_lerp(Edje_Vg_Transform *out, const Edje_Vg_Transform *a,
            const Edje_Vg_Transform *b, double pos)
{
   double a_mat[9], b_mat[9];
   const double *am = a->m;
   const double *bm = b->m;
   double delta;
   int i;

   if (a->has_matrix || b->has_matrix)
     {
        if (!a->has_matrix)
          {
             _decomposed_to_matrix(a, a_mat);
             am = a_mat;
          }
        if (!b->has_matrix)
          {
             _decomposed_to_matrix(b, b_mat);
             bm = b_mat;
          }
        out->has_matrix = 1;
        for (i = 0; i < 9; i++)
          {
             out->m[i] = _mix(am[i], bm[i], pos);
          }
        return;
     }

   out->has_matrix = 0;
   out->tx = _mix(a->tx, b->tx, pos);
   out->ty = _mix(a->ty, b->ty, pos);
   out->sx = _mix(a->sx, b->sx, pos);
   out->sy = _mix(a->sy, b->sy, pos);
   delta = b->angle - a->angle;
   while (delta > 180.0)
     delta -= 360.0;
   while (delta < -180.0)
     delta += 360.0;
   out->angle = a->angle + (pos * delta);
}

/* A slot lists the nodes of its working tree in pre-order and keeps the
 * colors of their bindings with color classes applied: per node its own
 * color, then fill and stroke for a shape, or one color per stop for a
 * gradient.  The slot on screen builds one Efl_VG object per node once,
 * then only writes the properties that change.  During a transition the
 * target slot is on screen and each of its nodes is paired by name with
 * the node of the source slot it is interpolated from; nodes without a
 * counterpart keep the target values.  What can not be blended (caps,
 * joins, fill rules, gradient fills, dashes and stops of different
 * counts, paths of different commands) switches at the half-way point,
 * and a node shown by either side stays visible until the end. */

enum
{
   EDJE_VG_WRITE_VISIBLE   = (1 << 0),
   EDJE_VG_WRITE_XFORM     = (1 << 1),
   EDJE_VG_WRITE_COLORS    = (1 << 2),
   EDJE_VG_WRITE_STROKE    = (1 << 3),
   EDJE_VG_WRITE_DASH      = (1 << 4),
   EDJE_VG_WRITE_PATH      = (1 << 5),
   EDJE_VG_WRITE_GRAD_GEOM = (1 << 6),
   EDJE_VG_WRITE_STOPS     = (1 << 7),
   /* Properties that never change once the node is built. */
   EDJE_VG_WRITE_FIXED     = (1 << 8),
   /* Properties that can not be blended and differ from the peer. */
   EDJE_VG_WRITE_STEP      = (1 << 9),
   EDJE_VG_WRITE_ALL       = 0x3ff
};

static unsigned int
_node_colors_count(const Edje_Vg_Node *n)
{
   switch (n->type)
     {
      case EDJE_VG_NODE_SHAPE:
        return 3;
      case EDJE_VG_NODE_GRADIENT_LINEAR:
      case EDJE_VG_NODE_GRADIENT_RADIAL:
        return 1 + n->gradient.stops_count;
      default:
        return 1;
     }
}

static const Edje_Vg_Color_Binding *
_node_binding(const Edje_Vg_Node *n, unsigned int i)
{
   if (!i) return &n->color;
   if (n->type == EDJE_VG_NODE_SHAPE)
     return (i == 1) ? &n->shape.fill : &n->shape.stroke_color;
   return &n->gradient.stops[i - 1].color;
}

static Eina_Bool
_binding_classed(const Edje_Vg_Color_Binding *cb)
{
   return cb->color_class && cb->color_class[0];
}

/* Store the binding's color, multiplied by its color class when ed has
 * one, in out.  Returns whether out changed. */
static Eina_Bool
_binding_resolve(Edje_Color *out, const Edje_Vg_Color_Binding *cb,
                 const Edje *ed)
{
   Edje_Color c = { cb->r, cb->g, cb->b, cb->a };
   Eina_Bool changed;

   if (ed && _binding_classed(cb))
     {
        Edje_Color_Class *cc;

        cc = _edje_color_class_recursive_find(ed, cb->color_class);
        if (cc)
          {
             c.r = (cb->r * cc->r) / 255;
             c.g = (cb->g * cc->g) / 255;
             c.b = (cb->b * cc->b) / 255;
             c.a = (cb->a * cc->a) / 255;
          }
     }
   changed = !!memcmp(out, &c, sizeof(c));
   *out = c;
   return changed;
}

static void
_color_mix(Edje_Color *out, const Edje_Color *a, const Edje_Color *b,
           double pos)
{
   double q = 1.0 - pos;

   out->r = (unsigned char)((q * a->r) + (pos * b->r) + 0.5);
   out->g = (unsigned char)((q * a->g) + (pos * b->g) + 0.5);
   out->b = (unsigned char)((q * a->b) + (pos * b->b) + 0.5);
   out->a = (unsigned char)((q * a->a) + (pos * b->a) + 0.5);
}

/* EFL VG colors are premultiplied. */
static void
_premul(const Edje_Color *c, int *r, int *g, int *b)
{
   *r = c->r;
   *g = c->g;
   *b = c->b;
   if (c->a < 255)
     {
        *r = (*r * c->a) / 255;
        *g = (*g * c->a) / 255;
        *b = (*b * c->a) / 255;
     }
}

static void
_vg_color_set(Efl_VG *vg, const Edje_Color *c)
{
   int r, g, b;

   _premul(c, &r, &g, &b);
   efl_gfx_color_set(vg, r, g, b, c->a);
}

static void
_vg_transform_set(Efl_VG *vg, const Edje_Vg_Transform *xf)
{
   Eina_Matrix3 m;

   if (xf->has_matrix)
     {
        /* m[] is row-major, as Eina_Matrix3 is. */
        eina_matrix3_values_set(&m,
                                xf->m[0], xf->m[1], xf->m[2],
                                xf->m[3], xf->m[4], xf->m[5],
                                xf->m[6], xf->m[7], xf->m[8]);
        efl_canvas_vg_node_transformation_set(vg, &m);
        return;
     }

   if ((xf->tx == 0.0) && (xf->ty == 0.0) && (xf->angle == 0.0) &&
       (xf->sx == 1.0) && (xf->sy == 1.0))
     {
        efl_canvas_vg_node_transformation_set(vg, NULL);
        return;
     }

   eina_matrix3_identity(&m);
   if ((xf->tx != 0.0) || (xf->ty != 0.0))
     eina_matrix3_translate(&m, xf->tx, xf->ty);
   if (xf->angle != 0.0)
     eina_matrix3_rotate(&m, xf->angle * M_PI / 180.0);
   if ((xf->sx != 1.0) || (xf->sy != 1.0))
     eina_matrix3_scale(&m, xf->sx, xf->sy);
   efl_canvas_vg_node_transformation_set(vg, &m);
}

static Eina_Bool
_has_gradient(const Edje_Vg_Node *n)
{
   return n->shape.gradient_ref && n->shape.gradient_ref[0];
}

static Eina_Bool
_path_lerpable(const Edje_Vg_Node *a, const Edje_Vg_Node *b)
{
   if (!a->shape.commands_count || !a->shape.points) return EINA_FALSE;
   if (a->shape.commands_count != b->shape.commands_count) return EINA_FALSE;
   if (a->shape.points_count != b->shape.points_count) return EINA_FALSE;
   return !memcmp(a->shape.commands, b->shape.commands,
                  a->shape.commands_count * sizeof(Efl_Gfx_Path_Command));
}

/* a is the node the shape of ln is interpolated from at pos, or NULL to
 * write its own values; ca and cb are their resolved colors.  step is the
 * side whose values are shown for what can not be blended. */
static void
_shape_write(const Edje_Vg_Live_Node *ln, const Edje_Color *cb,
             const Edje_Vg_Node *a, const Edje_Color *ca,
             const Edje_Vg_Node *step, double pos, unsigned int what,
             void *scratch)
{
   const Edje_Vg_Node *n = ln->node;
   const Edje_Vg_Node *dash_a, *dash_src, *path_src;
   Efl_VG *vg = ln->vg;
   Edje_Color c[3];
   unsigned int pairs, i;
   double w;
   int r, g, b;

   if (!(what & (EDJE_VG_WRITE_COLORS | EDJE_VG_WRITE_STROKE |
                 EDJE_VG_WRITE_DASH | EDJE_VG_WRITE_PATH |
                 EDJE_VG_WRITE_FIXED | EDJE_VG_WRITE_STEP)))
     return;

   for (i = 0; i < 3; i++)
     {
        if (a)
          _color_mix(&c[i], &ca[i], &cb[i], pos);
        else
          c[i] = cb[i];
     }
   w = a ? _mix(a->shape.stroke_width, n->shape.stroke_width, pos) :
           n->shape.stroke_width;

   if (what & (EDJE_VG_WRITE_FIXED | EDJE_VG_WRITE_STEP))
     efl_canvas_vg_shape_fill_set(vg, (step == n) ? ln->fill : ln->peer_fill);

   if (what & (EDJE_VG_WRITE_COLORS | EDJE_VG_WRITE_STEP))
     {
        if (_has_gradient(step))
          {
             _vg_color_set(vg, &c[0]);
          }
        else
          {
             Edje_Color fill;

             /* The node color multiplies the flat fill. */
             fill.r = (c[0].r * c[1].r) / 255;
             fill.g = (c[0].g * c[1].g) / 255;
             fill.b = (c[0].b * c[1].b) / 255;
             fill.a = (c[0].a * c[1].a) / 255;
             _vg_color_set(vg, &fill);
          }
     }

   if (what & (EDJE_VG_WRITE_COLORS | EDJE_VG_WRITE_STROKE | EDJE_VG_WRITE_STEP))
     {
        if (w > 0.0)
          {
             _premul(&c[2], &r, &g, &b);
             efl_gfx_shape_stroke_color_set(vg, r, g, b, c[2].a);
             efl_gfx_shape_stroke_width_set(vg, w);
             efl_gfx_shape_stroke_cap_set(vg, step->shape.stroke_cap);
             efl_gfx_shape_stroke_join_set(vg, step->shape.stroke_join);
          }
        else
          {
             efl_gfx_shape_stroke_color_set(vg, 0, 0, 0, 0);
             efl_gfx_shape_stroke_width_set(vg, 0.0);
          }
     }

   /* Dashes of the same count are blended, others switch with step. */
   dash_a = (a && (a->shape.stroke_dash_count == n->shape.stroke_dash_count)) ? a : NULL;
   dash_src = dash_a ? n : step;
   pairs = dash_src->shape.stroke_dash_count / 2;
   if ((what & (EDJE_VG_WRITE_STROKE | EDJE_VG_WRITE_DASH | EDJE_VG_WRITE_STEP)) &&
       (w > 0.0) && (pairs || (what & EDJE_VG_WRITE_STEP)))
     {
        Efl_Gfx_Dash *dash = scratch;

        for (i = 0; i < pairs; i++)
          {
             dash[i].length = dash_src->shape.stroke_dash[2 * i];
             dash[i].gap = dash_src->shape.stroke_dash[(2 * i) + 1];
             if (!dash_a) continue;
             dash[i].length = _mix(dash_a->shape.stroke_dash[2 * i],
                                   dash[i].length, pos);
             dash[i].gap = _mix(dash_a->shape.stroke_dash[(2 * i) + 1],
                                dash[i].gap, pos);
          }
        efl_gfx_shape_stroke_dash_set(vg,
                                      (Eina_Slice){ .len = pairs * sizeof (Efl_Gfx_Dash),
                                                    .mem = pairs ? dash : NULL });
     }

   /* Paths of the same commands are blended, others switch with step. */
   if (what & (EDJE_VG_WRITE_PATH | EDJE_VG_WRITE_STEP))
     {
        if (a && _path_lerpable(a, n))
          {
             double *points = scratch;

             for (i = 0; i < n->shape.points_count; i++)
               {
                  points[i] = _mix(a->shape.points[i], n->shape.points[i], pos);
               }
             efl_gfx_path_set(vg,
                              (Eina_Slice){ .len = n->shape.commands_count * sizeof (Efl_Gfx_Path_Command),
                                            .mem = n->shape.commands },
                              (Eina_Slice){ .len = n->shape.points_count * sizeof (double),
                                            .mem = points });
          }
        else
          {
             path_src = (step->shape.commands_count && step->shape.commands) ? step : n;
             if (path_src->shape.commands_count && path_src->shape.commands)
               efl_gfx_path_set(vg,
                                (Eina_Slice){ .len = path_src->shape.commands_count * sizeof (Efl_Gfx_Path_Command),
                                              .mem = path_src->shape.commands },
                                (Eina_Slice){ .len = path_src->shape.points_count * sizeof (double),
                                              .mem = path_src->shape.points });
          }
     }

   if (what & (EDJE_VG_WRITE_FIXED | EDJE_VG_WRITE_STEP))
     efl_gfx_shape_fill_rule_set(vg, step->shape.fill_rule);

   /* Stroke and path setters do not flag the shape as changed. */
   efl_gfx_path_commit(vg);
}

static void
_gradient_write(Efl_VG *vg, const Edje_Vg_Node *n, const Edje_Color *cb,
                const Edje_Vg_Node *a, const Edje_Color *ca,
                const Edje_Vg_Node *step, double pos, unsigned int what,
                void *scratch)
{
   unsigned int i;

   if (what & EDJE_VG_WRITE_GRAD_GEOM)
     {
        double x0 = n->gradient.x0, y0 = n->gradient.y0;
        double x1 = n->gradient.x1, y1 = n->gradient.y1;
        double radius = n->gradient.radius;

        if (a)
          {
             x0 = _mix(a->gradient.x0, x0, pos);
             y0 = _mix(a->gradient.y0, y0, pos);
             x1 = _mix(a->gradient.x1, x1, pos);
             y1 = _mix(a->gradient.y1, y1, pos);
             radius = _mix(a->gradient.radius, radius, pos);
          }
        if (n->type == EDJE_VG_NODE_GRADIENT_RADIAL)
          {
             efl_gfx_gradient_radial_center_set(vg, x0, y0);
             efl_gfx_gradient_radial_focal_set(vg, x1, y1);
             efl_gfx_gradient_radial_radius_set(vg, radius);
          }
        else
          {
             efl_gfx_gradient_linear_start_set(vg, x0, y0);
             efl_gfx_gradient_linear_end_set(vg, x1, y1);
          }
     }

   if (what & EDJE_VG_WRITE_COLORS)
     {
        Edje_Color c = cb[0];

        if (a) _color_mix(&c, &ca[0], &cb[0], pos);
        _vg_color_set(vg, &c);
     }

   /* Stops of the same count are blended, others switch with step. */
   if (what & (EDJE_VG_WRITE_COLORS | EDJE_VG_WRITE_STOPS | EDJE_VG_WRITE_STEP))
     {
        const Edje_Vg_Node *src = n;
        const Edje_Color *src_colors = cb;
        Efl_Gfx_Gradient_Stop *stops = scratch;
        Eina_Bool mixed;

        mixed = a && (a->gradient.stops_count == n->gradient.stops_count);
        if (!mixed && (step != n))
          {
             src = step;
             src_colors = ca;
          }
        for (i = 0; i < src->gradient.stops_count; i++)
          {
             Edje_Color c = src_colors[i + 1];

             stops[i].offset = src->gradient.stops[i].offset;
             if (mixed)
               {
                  stops[i].offset = _mix(a->gradient.stops[i].offset,
                                         stops[i].offset, pos);
                  _color_mix(&c, &ca[i + 1], &cb[i + 1], pos);
               }
             _premul(&c, &stops[i].r, &stops[i].g, &stops[i].b);
             stops[i].a = c.a;
          }
        if (src->gradient.stops_count || (what & EDJE_VG_WRITE_STEP))
          efl_gfx_gradient_stop_set(vg,
                                    (Eina_Slice){ .len = src->gradient.stops_count * sizeof (Efl_Gfx_Gradient_Stop),
                                                  .mem = stops });
     }

   if (what & (EDJE_VG_WRITE_FIXED | EDJE_VG_WRITE_STEP))
     efl_gfx_gradient_spread_set(vg, step->gradient.spread);
}

/* Write the properties in what of ln's live object: interpolated from pn
 * at pos when pn is not NULL, else ln's own values. */
static void
_live_node_write(const Edje_Vg_Live_Node *ln, const Edje_Color *colors,
                 const Edje_Vg_Live_Node *pn, const Edje_Color *peer_colors,
                 double pos, unsigned int what, void *scratch)
{
   const Edje_Vg_Node *n = ln->node;
   const Edje_Vg_Node *a = pn ? pn->node : NULL;
   const Edje_Vg_Node *step = (a && (pos < 0.5)) ? a : n;
   const Edje_Color *cb = colors + ln->colors;
   const Edje_Color *ca = pn ? peer_colors + pn->colors : NULL;

   if (what & EDJE_VG_WRITE_VISIBLE)
     efl_gfx_entity_visible_set(ln->vg, (a && (pos < 1.0)) ?
                                        (a->visible || n->visible) : n->visible);
   if (what & EDJE_VG_WRITE_XFORM)
     {
        Edje_Vg_Transform xf;

        if (a)
          _xform_lerp(&xf, &a->xform, &n->xform, pos);
        else
          xf = n->xform;
        _vg_transform_set(ln->vg, &xf);
     }

   switch (n->type)
     {
      case EDJE_VG_NODE_SHAPE:
        _shape_write(ln, cb, a, ca, step, pos, what, scratch);
        break;
      case EDJE_VG_NODE_GRADIENT_LINEAR:
      case EDJE_VG_NODE_GRADIENT_RADIAL:
        _gradient_write(ln->vg, n, cb, a, ca, step, pos, what, scratch);
        break;
      case EDJE_VG_NODE_CONTAINER:
        if (what & EDJE_VG_WRITE_COLORS)
          {
             Edje_Color c = cb[0];

             if (a) _color_mix(&c, &ca[0], &cb[0], pos);
             _vg_color_set(ln->vg, &c);
          }
        break;
     }
}

static unsigned int
_node_count(const Edje_Vg_Node *n)
{
   unsigned int i, count = 1;

   if (n->type != EDJE_VG_NODE_CONTAINER) return count;
   for (i = 0; i < n->container.children_count; i++)
     {
        count += _node_count(&n->container.children[i]);
     }
   return count;
}

static void
_slot_nodes_fill(Edje_Vg_Cache_Slot *slot, const Edje_Vg_Node *n,
                 unsigned int *idx, unsigned int *color)
{
   Edje_Vg_Live_Node *ln = &slot->nodes[(*idx)++];
   unsigned int i;

   ln->node = n;
   ln->colors = *color;
   *color += _node_colors_count(n);
   if (n->type != EDJE_VG_NODE_CONTAINER) return;
   for (i = 0; i < n->container.children_count; i++)
     {
        _slot_nodes_fill(slot, &n->container.children[i], idx, color);
     }
}

/* List t's nodes and resolve their colors against ed (raw colors when ed
 * is NULL).  t is borrowed. */
static Eina_Bool
_slot_index(Edje_Vg_Cache_Slot *slot, const Edje_Vg_Tree *t, const Edje *ed)
{
   unsigned int idx = 0, color = 0, i, j;

   slot->nodes_count = _node_count(t->root);
   slot->nodes = calloc(slot->nodes_count, sizeof(Edje_Vg_Live_Node));
   if (!slot->nodes) return EINA_FALSE;
   _slot_nodes_fill(slot, t->root, &idx, &color);

   slot->colors_count = color;
   slot->colors = calloc(color, sizeof(Edje_Color));
   if (!slot->colors)
     {
        free(slot->nodes);
        slot->nodes = NULL;
        return EINA_FALSE;
     }

   for (i = 0; i < slot->nodes_count; i++)
     {
        const Edje_Vg_Live_Node *ln = &slot->nodes[i];

        for (j = 0; j < _node_colors_count(ln->node); j++)
          {
             const Edje_Vg_Color_Binding *cb = _node_binding(ln->node, j);

             _binding_resolve(&slot->colors[ln->colors + j], cb, ed);
             if (_binding_classed(cb)) slot->has_classes = EINA_TRUE;
          }
     }
   return EINA_TRUE;
}

static size_t
_slot_scratch_size(const Edje_Vg_Cache_Slot *slot)
{
   size_t size = sizeof(double), need;
   unsigned int i;

   for (i = 0; i < slot->nodes_count; i++)
     {
        const Edje_Vg_Node *n = slot->nodes[i].node;

        switch (n->type)
          {
           case EDJE_VG_NODE_SHAPE:
             need = n->shape.points_count * sizeof(double);
             if (need < ((n->shape.stroke_dash_count / 2) * sizeof(Efl_Gfx_Dash)))
               need = (n->shape.stroke_dash_count / 2) * sizeof(Efl_Gfx_Dash);
             break;
           case EDJE_VG_NODE_GRADIENT_LINEAR:
           case EDJE_VG_NODE_GRADIENT_RADIAL:
             need = n->gradient.stops_count * sizeof(Efl_Gfx_Gradient_Stop);
             break;
           default:
             need = 0;
             break;
          }
        if (need > size) size = need;
     }
   return size;
}

static Efl_VG *
_slot_gradient_find(const Edje_Vg_Cache_Slot *slot, const char *name)
{
   unsigned int i;

   for (i = 0; i < slot->nodes_count; i++)
     {
        const Edje_Vg_Node *n = slot->nodes[i].node;

        if (((n->type == EDJE_VG_NODE_GRADIENT_LINEAR) ||
             (n->type == EDJE_VG_NODE_GRADIENT_RADIAL)) &&
            _streq(n->name, name))
          return slot->nodes[i].vg;
     }
   return NULL;
}

static Eina_Bool
_live_build(Edje_Vg_Cache_Slot *slot, unsigned int *idx, Efl_VG *parent,
            void *scratch)
{
   Edje_Vg_Live_Node *ln = &slot->nodes[(*idx)++];
   const Edje_Vg_Node *n = ln->node;
   unsigned int i;

   switch (n->type)
     {
      case EDJE_VG_NODE_CONTAINER:
        if (parent)
          ln->vg = efl_add(EFL_CANVAS_VG_CONTAINER_CLASS, parent);
        else
          ln->vg = efl_add_ref(EFL_CANVAS_VG_CONTAINER_CLASS, NULL);
        if (!ln->vg) return EINA_FALSE;
        break;
      case EDJE_VG_NODE_SHAPE:
        ln->vg = efl_add(EFL_CANVAS_VG_SHAPE_CLASS, parent);
        if (!ln->vg) return EINA_FALSE;
        break;
      case EDJE_VG_NODE_GRADIENT_LINEAR:
      case EDJE_VG_NODE_GRADIENT_RADIAL:
        /* Built up front by _slot_materialize so that a shape placed
         * before its gradient can use it; the parent takes it over. */
        if (!ln->vg) return EINA_FALSE;
        efl_parent_set(ln->vg, parent);
        efl_unref(ln->vg);
        break;
     }

   if (n->name) efl_name_set(ln->vg, n->name);
   ln->fill = NULL;
   ln->peer_fill = NULL;
   if ((n->type == EDJE_VG_NODE_SHAPE) && _has_gradient(n))
     {
        ln->fill = _slot_gradient_find(slot, n->shape.gradient_ref);
        if (!ln->fill)
          WRN("gradient_ref '%s' not found in tree, fill left unset",
              n->shape.gradient_ref);
     }
   _live_node_write(ln, slot->colors, NULL, NULL, 0.0, EDJE_VG_WRITE_ALL,
                    scratch);

   if (n->type != EDJE_VG_NODE_CONTAINER) return EINA_TRUE;
   for (i = 0; i < n->container.children_count; i++)
     {
        if (!_live_build(slot, idx, ln->vg, scratch)) return EINA_FALSE;
     }
   return EINA_TRUE;
}

/* Build the slot's live tree.  scratch must hold _slot_scratch_size().
 * Returns the root with a reference owned by the caller. */
static Efl_VG *
_slot_materialize(Edje_Vg_Cache_Slot *slot, void *scratch)
{
   unsigned int i, idx = 0;

   for (i = 0; i < slot->nodes_count; i++)
     {
        Edje_Vg_Live_Node *ln = &slot->nodes[i];

        ln->colors_dirty = EINA_FALSE;
        ln->vg = NULL;
        if (ln->node->type == EDJE_VG_NODE_GRADIENT_RADIAL)
          ln->vg = efl_add_ref(EFL_CANVAS_VG_GRADIENT_RADIAL_CLASS, NULL);
        else if (ln->node->type == EDJE_VG_NODE_GRADIENT_LINEAR)
          ln->vg = efl_add_ref(EFL_CANVAS_VG_GRADIENT_LINEAR_CLASS, NULL);
     }
   slot->colors_dirty = EINA_FALSE;
   slot->lerped = EINA_FALSE;

   if (_live_build(slot, &idx, NULL, scratch))
     return slot->nodes[0].vg;

   for (i = idx; i < slot->nodes_count; i++)
     {
        const Edje_Vg_Node *n = slot->nodes[i].node;

        if (((n->type == EDJE_VG_NODE_GRADIENT_LINEAR) ||
             (n->type == EDJE_VG_NODE_GRADIENT_RADIAL)) && slot->nodes[i].vg)
          efl_unref(slot->nodes[i].vg);
     }
   if (slot->nodes[0].vg) efl_unref(slot->nodes[0].vg);
   for (i = 0; i < slot->nodes_count; i++)
     {
        slot->nodes[i].vg = NULL;
     }
   return NULL;
}

static void
_slot_live_release(Edje_Vg_Cache_Slot *slot)
{
   unsigned int i;

   if (!slot->root) return;
   efl_unref(slot->root);
   slot->root = NULL;
   for (i = 0; i < slot->nodes_count; i++)
     {
        slot->nodes[i].vg = NULL;
        slot->nodes[i].fill = NULL;
        slot->nodes[i].peer_fill = NULL;
     }
}

static void
_slot_clear(Edje_Vg_Cache_Slot *slot)
{
   _slot_live_release(slot);
   _edje_vg_tree_free(slot->working_tree);
   free(slot->nodes);
   free(slot->colors);
   memset(slot, 0, sizeof(*slot));
}

/* The properties of b that differ from a, ignoring colors: they depend on
 * color classes and are compared at every frame. */
static unsigned short
_node_lerp_mask(const Edje_Vg_Node *a, const Edje_Vg_Node *b)
{
   unsigned short mask = 0;
   unsigned int i;

   if (a->visible != b->visible) mask |= EDJE_VG_WRITE_VISIBLE;
   if (!_transform_equal(&a->xform, &b->xform)) mask |= EDJE_VG_WRITE_XFORM;

   switch (b->type)
     {
      case EDJE_VG_NODE_SHAPE:
        if (a->shape.stroke_width != b->shape.stroke_width)
          mask |= EDJE_VG_WRITE_STROKE;
        if ((a->shape.stroke_dash_count == b->shape.stroke_dash_count) &&
            b->shape.stroke_dash_count &&
            memcmp(a->shape.stroke_dash, b->shape.stroke_dash,
                   b->shape.stroke_dash_count * sizeof(double)))
          mask |= EDJE_VG_WRITE_DASH;
        if (_path_lerpable(a, b) &&
            memcmp(a->shape.points, b->shape.points,
                   b->shape.points_count * sizeof(double)))
          mask |= EDJE_VG_WRITE_PATH;
        if ((a->shape.stroke_cap != b->shape.stroke_cap) ||
            (a->shape.stroke_join != b->shape.stroke_join) ||
            (a->shape.fill_rule != b->shape.fill_rule) ||
            (a->shape.stroke_dash_count != b->shape.stroke_dash_count) ||
            (_has_gradient(a) != _has_gradient(b)) ||
            (_has_gradient(a) && strcmp(a->shape.gradient_ref, b->shape.gradient_ref)) ||
            ((a->shape.commands_count || b->shape.commands_count) &&
             !_path_lerpable(a, b)))
          mask |= EDJE_VG_WRITE_STEP;
        break;
      case EDJE_VG_NODE_GRADIENT_LINEAR:
      case EDJE_VG_NODE_GRADIENT_RADIAL:
        if ((a->gradient.x0 != b->gradient.x0) ||
            (a->gradient.y0 != b->gradient.y0) ||
            (a->gradient.x1 != b->gradient.x1) ||
            (a->gradient.y1 != b->gradient.y1) ||
            (a->gradient.radius != b->gradient.radius))
          mask |= EDJE_VG_WRITE_GRAD_GEOM;
        if (a->gradient.spread != b->gradient.spread)
          mask |= EDJE_VG_WRITE_STEP;
        if (a->gradient.stops_count != b->gradient.stops_count)
          {
             mask |= EDJE_VG_WRITE_STEP;
             break;
          }
        for (i = 0; i < b->gradient.stops_count; i++)
          {
             if (a->gradient.stops[i].offset != b->gradient.stops[i].offset)
               mask |= EDJE_VG_WRITE_STOPS;
          }
        break;
      case EDJE_VG_NODE_CONTAINER:
        break;
     }
   return mask;
}

/* Pair every named node of slot with the node of peer of the same name and
 * type.  Names are unique in a tree (VEC001). */
static void
_slot_peer_set(Edje_Vg_Cache_Slot *slot, const Edje_Vg_Cache_Slot *peer)
{
   Eina_Hash *names;
   unsigned int i;

   names = eina_hash_stringshared_new(NULL);
   for (i = 0; i < peer->nodes_count; i++)
     {
        if (peer->nodes[i].node->name)
          eina_hash_add(names, peer->nodes[i].node->name,
                        (void *)(uintptr_t)(i + 1));
     }

   for (i = 0; i < slot->nodes_count; i++)
     {
        Edje_Vg_Live_Node *ln = &slot->nodes[i];
        const Edje_Vg_Node *a;
        unsigned int k = 0;

        ln->peer = 0;
        ln->lerp = 0;
        ln->peer_fill = NULL;
        if (ln->node->name)
          k = (uintptr_t)eina_hash_find(names, ln->node->name);
        if (!k) continue;
        a = peer->nodes[k - 1].node;
        if (a->type != ln->node->type) continue;
        ln->peer = k;
        ln->lerp = _node_lerp_mask(a, ln->node);
        /* The gradient the peer fills with, as this slot shows it. */
        ln->peer_fill = NULL;
        if ((a->type == EDJE_VG_NODE_SHAPE) && _has_gradient(a))
          ln->peer_fill = _slot_gradient_find(slot, a->shape.gradient_ref);
     }

   eina_hash_free(names);
   slot->peer = peer;
}

static Eina_Bool
_live_colors_differ(const Edje_Vg_Cache_Slot *slot,
                    const Edje_Vg_Live_Node *ln,
                    const Edje_Vg_Cache_Slot *peer,
                    const Edje_Vg_Live_Node *pn)
{
   unsigned int count = _node_colors_count(ln->node);

   if (count != _node_colors_count(pn->node)) return EINA_TRUE;
   return !!memcmp(slot->colors + ln->colors, peer->colors + pn->colors,
                   count * sizeof(Edje_Color));
}

/* Show slot, interpolated from its peer at pos. */
static void
_slot_lerp(Edje_Vg_Cache_Slot *slot, Edje_Vg_Cache_Slot *peer, double pos,
           void *scratch)
{
   unsigned int i, what;

   for (i = 0; i < slot->nodes_count; i++)
     {
        Edje_Vg_Live_Node *ln = &slot->nodes[i];
        Edje_Vg_Live_Node *pn = NULL;

        what = 0;
        if (ln->peer)
          {
             pn = &peer->nodes[ln->peer - 1];
             what = ln->lerp;
             if (pn->colors_dirty ||
                 _live_colors_differ(slot, ln, peer, pn))
               what |= EDJE_VG_WRITE_COLORS;
          }
        if (ln->colors_dirty) what |= EDJE_VG_WRITE_COLORS;
        ln->colors_dirty = EINA_FALSE;
        if (what)
          _live_node_write(ln, slot->colors, pn, peer->colors, pos, what,
                           scratch);
     }

   if (peer->colors_dirty)
     {
        for (i = 0; i < peer->nodes_count; i++)
          {
             peer->nodes[i].colors_dirty = EINA_FALSE;
          }
        peer->colors_dirty = EINA_FALSE;
     }
   slot->colors_dirty = EINA_FALSE;
   slot->lerped = EINA_TRUE;
}

/* Show slot's own values: restore what a transition interpolated and push
 * the colors that changed.  Does nothing when neither happened. */
static void
_slot_static(Edje_Vg_Cache_Slot *slot, void *scratch)
{
   unsigned int i, what;

   if (!slot->lerped && !slot->colors_dirty) return;

   for (i = 0; i < slot->nodes_count; i++)
     {
        Edje_Vg_Live_Node *ln = &slot->nodes[i];

        what = 0;
        if (slot->lerped && ln->peer)
          what = ln->lerp | EDJE_VG_WRITE_COLORS;
        if (ln->colors_dirty) what |= EDJE_VG_WRITE_COLORS;
        ln->colors_dirty = EINA_FALSE;
        if (what)
          _live_node_write(ln, slot->colors, NULL, NULL, 0.0, what, scratch);
     }
   slot->lerped = EINA_FALSE;
   slot->colors_dirty = EINA_FALSE;
}

static Edje_Vg_Cache_Slot *
_part_slot_other(Edje_Real_Part_Vector *rpv, const Edje_Vg_Cache_Slot *slot)
{
   return (slot == &rpv->slots[0]) ? &rpv->slots[1] : &rpv->slots[0];
}

/* The slot for desc, built when missing.  The slot rebuilt is never keep,
 * and preferably not the one on screen. */
static Edje_Vg_Cache_Slot *
_part_slot_get(Edje_Real_Part_Vector *rpv, const Edje *ed,
               const Edje_Part_Description_Vector *desc,
               const Edje_Vg_Tree *base, const Edje_Vg_Cache_Slot *keep)
{
   Edje_Vg_Cache_Slot *slot, *other;
   const Edje_Vg_Override *ovr;
   const Eina_List *l;
   unsigned int i;

   for (i = 0; i < 2; i++)
     {
        if ((rpv->slots[i].desc_key == desc) && (rpv->slots[i].base == base))
          return &rpv->slots[i];
     }

   if (keep)
     slot = _part_slot_other(rpv, keep);
   else if ((!rpv->slots[1].desc_key) ||
            (rpv->slots[0].desc_key && rpv->slots[0].root))
     slot = &rpv->slots[1];
   else
     slot = &rpv->slots[0];

   /* A slot interpolated from the one rebuilt can still restore its own
    * values: that only needs its lerp masks. */
   other = _part_slot_other(rpv, slot);
   if (other->peer == slot) other->peer = NULL;
   _slot_clear(slot);

   slot->working_tree = _edje_vg_tree_dup(base);
   if (!slot->working_tree) return NULL;
   EINA_LIST_FOREACH(desc->vg.overrides, l, ovr)
     _edje_vg_tree_apply_override(slot->working_tree, ovr);
   if (!_slot_index(slot, slot->working_tree, ed))
     {
        _slot_clear(slot);
        return NULL;
     }
   slot->desc_key = desc;
   slot->base = base;
   return slot;
}

static Eina_Bool
_part_scratch_reserve(Edje_Real_Part_Vector *rpv, size_t size)
{
   void *scratch;

   if (size <= rpv->scratch_size) return EINA_TRUE;
   scratch = realloc(rpv->scratch, size);
   if (!scratch) return EINA_FALSE;
   rpv->scratch = scratch;
   rpv->scratch_size = size;
   return EINA_TRUE;
}

/* Map the viewbox onto the part as an SVG file is by default
 * (preserveAspectRatio "xMidYMid meet").  The viewbox of a vg object does
 * not apply to a root node set on it: that root is drawn through its own
 * transformation only. */
static void
_root_viewport_set(Efl_VG *root, const Evas_Object *obj,
                   double vbx, double vby, double vbw, double vbh)
{
   const Eina_Matrix3 *current;
   Eina_Matrix3 m;
   Evas_Coord w, h;
   double scale;

   evas_object_geometry_get(obj, NULL, NULL, &w, &h);
   eina_matrix3_identity(&m);
   if ((vbw > 0.0) && (vbh > 0.0))
     {
        scale = w / vbw;
        if ((h / vbh) < scale) scale = h / vbh;
        eina_matrix3_translate(&m, (w - (vbw * scale)) / 2.0,
                               (h - (vbh * scale)) / 2.0);
        eina_matrix3_scale(&m, scale, scale);
        eina_matrix3_translate(&m, -vbx, -vby);
     }
   current = efl_canvas_vg_node_transformation_get(root);
   if (current && eina_matrix3_equal(current, &m)) return;
   efl_canvas_vg_node_transformation_set(root, &m);
}

Eina_Bool
_edje_vg_part_apply(const Edje *ed, Edje_Real_Part *ep,
                    const Edje_Part_Description_Vector *desc_a,
                    const Edje_Part_Description_Vector *desc_b,
                    double pos)
{
   Edje_Real_Part_Vector *rpv = ep->typedata.vector;
   const Edje_Vg_Directory *vd = ed->file->vector_dir;
   const Edje_Vg_Tree *base_a, *base_b = NULL, *ta, *tb;
   Edje_Vg_Cache_Slot *sa, *sb = NULL, *shown, *other;
   Eina_Rect viewbox, current;
   double x, y, w, h;

   base_a = _edje_vg_desc_tree_get(vd, desc_a);
   if (!base_a) return EINA_FALSE;
   if (desc_b) base_b = _edje_vg_desc_tree_get(vd, desc_b);

   sa = _part_slot_get(rpv, ed, desc_a, base_a, NULL);
   if (!sa) return EINA_FALSE;
   if (base_b) sb = _part_slot_get(rpv, ed, desc_b, base_b, sa);
   shown = sb ? sb : sa;

   if (!shown->root)
     {
        other = _part_slot_other(rpv, shown);
        _slot_live_release(other);
        if (!_part_scratch_reserve(rpv, _slot_scratch_size(shown)))
          return EINA_FALSE;
        shown->root = _slot_materialize(shown, rpv->scratch);
        if (!shown->root) return EINA_FALSE;
        shown->peer = NULL;
     }
   if (efl_canvas_vg_object_root_node_get(ep->object) != shown->root)
     efl_canvas_vg_object_root_node_set(ep->object, shown->root);

   ta = sa->working_tree;
   if (sb)
     {
        /* What can not be blended is written from either side. */
        if (!_part_scratch_reserve(rpv, _slot_scratch_size(sa)))
          return EINA_FALSE;
        tb = sb->working_tree;
        if (sb->peer != sa)
          {
             _slot_static(sb, rpv->scratch);
             _slot_peer_set(sb, sa);
          }
        _slot_lerp(sb, sa, pos, rpv->scratch);
        x = _mix(ta->vbx, tb->vbx, pos);
        y = _mix(ta->vby, tb->vby, pos);
        w = _mix(ta->vbw, tb->vbw, pos);
        h = _mix(ta->vbh, tb->vbh, pos);
     }
   else
     {
        _slot_static(sa, rpv->scratch);
        x = ta->vbx;
        y = ta->vby;
        w = ta->vbw;
        h = ta->vbh;
     }

   _root_viewport_set(shown->root, ep->object, x, y, w, h);
   viewbox = EINA_RECT(x, y, w, h);
   current = efl_canvas_vg_object_viewbox_get(ep->object);
   if (!eina_rectangle_equal(&current.rect, &viewbox.rect))
     efl_canvas_vg_object_viewbox_set(ep->object, viewbox);
   return EINA_TRUE;
}

static void
_part_color_class_changed(const Edje *ed, Edje_Real_Part_Vector *rpv,
                          const char *color_class)
{
   unsigned int i, j, k;

   for (i = 0; i < 2; i++)
     {
        Edje_Vg_Cache_Slot *slot = &rpv->slots[i];

        if (!slot->has_classes) continue;
        for (j = 0; j < slot->nodes_count; j++)
          {
             Edje_Vg_Live_Node *ln = &slot->nodes[j];

             for (k = 0; k < _node_colors_count(ln->node); k++)
               {
                  const Edje_Vg_Color_Binding *cb = _node_binding(ln->node, k);

                  if (!_binding_classed(cb)) continue;
                  if (color_class && strcmp(cb->color_class, color_class))
                    continue;
                  if (!_binding_resolve(&slot->colors[ln->colors + k], cb, ed))
                    continue;
                  ln->colors_dirty = EINA_TRUE;
                  slot->colors_dirty = EINA_TRUE;
               }
          }
     }
}

void
_edje_vg_color_class_changed(const Edje *ed, const char *color_class)
{
   unsigned int i;

   for (i = 0; i < ed->table_parts_size; i++)
     {
        Edje_Real_Part *rp = ed->table_parts[i];

        if (rp && rp->part && (rp->part->type == EDJE_PART_TYPE_VECTOR) &&
            rp->typedata.vector)
          _part_color_class_changed(ed, rp->typedata.vector, color_class);
     }
}

void
_edje_vg_parts_invalidate(const Edje *ed)
{
   unsigned int i;

   for (i = 0; i < ed->table_parts_size; i++)
     {
        Edje_Real_Part *rp = ed->table_parts[i];

        if (!rp || !rp->part || (rp->part->type != EDJE_PART_TYPE_VECTOR) ||
            !rp->typedata.vector)
          continue;
        _slot_clear(&rp->typedata.vector->slots[0]);
        _slot_clear(&rp->typedata.vector->slots[1]);
     }
}

void
_edje_vg_part_free(Edje_Real_Part_Vector *rpv)
{
   _slot_clear(&rpv->slots[0]);
   _slot_clear(&rpv->slots[1]);
   free(rpv->scratch);
   rpv->scratch = NULL;
   rpv->scratch_size = 0;
}

static Eina_Bool
_file_tree_load(Edje_File *edf, unsigned int idx)
{
   Edje_Vg_Directory *vd = edf->vector_dir;

   if (!vd->trees)
     {
        vd->trees = calloc(vd->trees_count, sizeof(Edje_Vg_Tree *));
        if (!vd->trees) return EINA_FALSE;
     }
   if (vd->trees[idx]) return EINA_TRUE;

   vd->trees[idx] = _edje_vg_tree_read(edf->ef, idx, edf->free_strings);
   if (vd->trees[idx]) return EINA_TRUE;

   ERR("Can not decode vector tree %u of \"%s\"", idx, edf->path);
   return EINA_FALSE;
}

static void
_desc_tree_load(Edje_File *edf, const Edje_Part_Description_Common *desc)
{
   const Edje_Part_Description_Vector *vdesc;

   vdesc = (const Edje_Part_Description_Vector *)desc;
   if ((!vdesc->vg.tree_ref) ||
       (vdesc->vg.tree_ref > edf->vector_dir->trees_count))
     return;
   _file_tree_load(edf, vdesc->vg.tree_ref - 1);
}

void
_edje_vg_collection_trees_load(Edje_File *edf,
                               const Edje_Part_Collection *edc)
{
   unsigned int i, j;

   if ((!edf->vector_dir) || (!edf->vector_dir->trees_count)) return;

   for (i = 0; i < edc->parts_count; i++)
     {
        const Edje_Part *ep = edc->parts[i];

        if (ep->type != EDJE_PART_TYPE_VECTOR) continue;
        if (ep->default_desc) _desc_tree_load(edf, ep->default_desc);
        for (j = 0; j < ep->other.desc_count; j++)
          _desc_tree_load(edf, ep->other.desc[j]);
     }
}

Eina_Bool
_edje_vg_file_trees_load(Edje_File *edf)
{
   unsigned int i;

   if (!edf->vector_dir) return EINA_TRUE;

   for (i = 0; i < edf->vector_dir->trees_count; i++)
     if (!_file_tree_load(edf, i)) return EINA_FALSE;
   return EINA_TRUE;
}

void
_edje_vg_file_trees_free(Edje_File *edf)
{
   Edje_Vg_Directory *vd = edf->vector_dir;
   unsigned int i;

   if (!vd) return;

   if (vd->trees)
     {
        for (i = 0; i < vd->trees_count; i++)
          {
             _edje_vg_tree_free_fields(vd->trees[i], edf->free_strings);
             free(vd->trees[i]);
          }
        free(vd->trees);
     }
   free(vd);
   edf->vector_dir = NULL;
}
