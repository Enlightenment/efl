#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_GFX_HINT_PROTECTED
#define EFL_UI_FOCUS_OBJECT_PROTECTED
#define EFL_PART_PROTECTED

#include <Elementary.h>
#include "elm_priv.h"
#include "efl_ui_container_layout.h"

#include "efl_ui_border_part.eo.h"
#include "elm_part_helper.h"

#define MY_CLASS EFL_UI_BORDER_CLASS
#define MY_CLASS_NAME "Efl.Ui.Border"

/* The areas, in the order a focus chain goes through them. */
typedef enum
{
   BORDER_TOP,
   BORDER_START,
   BORDER_CENTER,
   BORDER_END,
   BORDER_BOTTOM,
   BORDER_AREAS
} Border_Area;

typedef struct _Efl_Ui_Border_Data Efl_Ui_Border_Data;

struct _Efl_Ui_Border_Data
{
   Eo *clipper;
   Eo *area[BORDER_AREAS];
   Eina_List *children; /* what is in the areas, in focus order */
};

typedef struct
{
   Eo *obj;
   Efl_Ui_Container_Item_Hints hints[2]; /* 0 is x-axis, 1 is y-axis */
} Border_Calc;

static void
_border_request(Eo *obj)
{
   efl_canvas_group_need_recalculate_set(obj, EINA_TRUE);
}

static void
_children_refresh(Efl_Ui_Border_Data *pd)
{
   int i;

   pd->children = eina_list_free(pd->children);
   for (i = 0; i < BORDER_AREAS; i++)
     if (pd->area[i]) pd->children = eina_list_append(pd->children, pd->area[i]);
}

static void
_on_child_hints_changed(void *data, const Efl_Event *event EINA_UNUSED)
{
   _border_request(data);
}

static void _on_child_invalidate(void *data, const Efl_Event *event);

EFL_CALLBACKS_ARRAY_DEFINE(efl_ui_border_callbacks,
  { EFL_GFX_ENTITY_EVENT_HINTS_CHANGED, _on_child_hints_changed },
  { EFL_EVENT_INVALIDATE, _on_child_invalidate }
);

/* The child is going away, or was taken by another container: its area is
   empty, there is no pointer left to it, and what remains is laid out again.
   Both the invalidation of the child and the widget parent losing it end
   here, whichever comes first. A child that stays alive is also let go of
   the way a box lets go of its own: not a member of the border, not clipped
   by it, not marked as the border's. The other container may have claimed
   it already, so only what is still the border's is undone. */
static void
_child_forget(Eo *obj, Efl_Ui_Border_Data *pd, int area)
{
   Eo *child = pd->area[area];

   efl_event_callback_array_del(child, efl_ui_border_callbacks(), obj);
   pd->area[area] = NULL;
   _children_refresh(pd);

   if (!efl_invalidating_get(child) && !efl_invalidated_get(child))
     {
        if (efl_canvas_object_render_parent_get(child) == obj)
          efl_canvas_group_member_remove(obj, child);
        if (efl_canvas_object_clipper_get(child) == pd->clipper)
          efl_canvas_object_clipper_set(child, NULL);
        if (efl_key_data_get(child, "_elm_leaveme") == obj)
          efl_key_data_set(child, "_elm_leaveme", NULL);
     }

   if (efl_invalidating_get(obj) || efl_invalidated_get(obj)) return;

   _border_request(obj);
   efl_event_callback_call(obj, EFL_CONTAINER_EVENT_CONTENT_REMOVED, child);
   if (area == BORDER_CENTER)
     efl_event_callback_call(obj, EFL_CONTENT_EVENT_CONTENT_CHANGED, NULL);
}

static int
_area_find(Efl_Ui_Border_Data *pd, const Eo *child)
{
   int i;

   for (i = 0; i < BORDER_AREAS; i++)
     if (pd->area[i] == child) return i;
   return -1;
}

static void
_on_child_invalidate(void *data, const Efl_Event *event)
{
   Eo *obj = data;
   Efl_Ui_Border_Data *pd = efl_data_scope_get(obj, MY_CLASS);
   int area = _area_find(pd, event->object);

   if (area >= 0) _child_forget(obj, pd, area);
}

static int
_part_area(const char *part)
{
   if (!part) return BORDER_CENTER;
   if (!strcmp(part, "top")) return BORDER_TOP;
   if (!strcmp(part, "bottom")) return BORDER_BOTTOM;
   if (!strcmp(part, "start")) return BORDER_START;
   if (!strcmp(part, "end")) return BORDER_END;
   return -1;
}

static Eina_Bool
_child_register(Eo *obj, Efl_Ui_Border_Data *pd, int area, Efl_Gfx_Entity *child)
{
   if (!efl_ui_widget_internal_get(obj))
     {
        if (!efl_ui_widget_sub_object_add(obj, child))
          return EINA_FALSE;
     }

   efl_key_data_set(child, "_elm_leaveme", obj);
   efl_canvas_group_member_add(obj, child);
   efl_canvas_object_clipper_set(child, pd->clipper);
   efl_event_callback_array_add(child, efl_ui_border_callbacks(), obj);

   pd->area[area] = child;
   _children_refresh(pd);
   _border_request(obj);
   efl_event_callback_call(obj, EFL_CONTAINER_EVENT_CONTENT_ADDED, child);
   return EINA_TRUE;
}

/* Takes the child out of its area and leaves it alive. */
static void
_child_unregister(Eo *obj, Efl_Ui_Border_Data *pd, int area)
{
   Eo *child = pd->area[area];

   efl_event_callback_array_del(child, efl_ui_border_callbacks(), obj);
   pd->area[area] = NULL;
   _children_refresh(pd);

   if (!efl_ui_widget_internal_get(obj))
     _elm_widget_sub_object_redirect_to_top(obj, child);
   efl_canvas_group_member_remove(obj, child);
   efl_canvas_object_clipper_set(child, NULL);
   efl_key_data_set(child, "_elm_leaveme", NULL);
   _border_request(obj);
   efl_event_callback_call(obj, EFL_CONTAINER_EVENT_CONTENT_REMOVED, child);
}

static Eina_Bool
_border_content_set(Eo *obj, Efl_Ui_Border_Data *pd, const char *part, Efl_Gfx_Entity *content)
{
   int area = _part_area(part);
   int other = -1;
   Eo *former;
   Eina_Bool ok = EINA_TRUE;

   EINA_SAFETY_ON_TRUE_RETURN_VAL(area < 0, EINA_FALSE);

   if (pd->area[area] == content) return EINA_TRUE;

   if (content) other = _area_find(pd, content);

   /* A widget lives in one area only: setting it here takes it out of the
      one it was in. It stays a child of this border all along, so only the
      pointer moves. */
   if (other >= 0)
     {
        former = pd->area[area];
        pd->area[other] = NULL;
        if (former)
          {
             _child_unregister(obj, pd, area);
             efl_del(former);
          }
        pd->area[area] = content;
        _children_refresh(pd);
        _border_request(obj);
        if ((area == BORDER_CENTER) || (other == BORDER_CENTER))
          efl_event_callback_call(obj, EFL_CONTENT_EVENT_CONTENT_CHANGED,
                                  pd->area[BORDER_CENTER]);
        return EINA_TRUE;
     }

   former = pd->area[area];
   if (former)
     {
        _child_unregister(obj, pd, area);
        efl_del(former);
     }

   if (content) ok = _child_register(obj, pd, area, content);

   if (area == BORDER_CENTER)
     efl_event_callback_call(obj, EFL_CONTENT_EVENT_CONTENT_CHANGED,
                             ok ? content : NULL);
   return ok;
}

static Efl_Gfx_Entity *
_border_content_get(Eo *obj EINA_UNUSED, Efl_Ui_Border_Data *pd, const char *part)
{
   int area = _part_area(part);

   EINA_SAFETY_ON_TRUE_RETURN_VAL(area < 0, NULL);
   return pd->area[area];
}

static Efl_Gfx_Entity *
_border_content_unset(Eo *obj, Efl_Ui_Border_Data *pd, const char *part)
{
   int area = _part_area(part);
   Efl_Gfx_Entity *child;

   EINA_SAFETY_ON_TRUE_RETURN_VAL(area < 0, NULL);
   child = pd->area[area];
   if (!child) return NULL;

   _child_unregister(obj, pd, area);
   if (area == BORDER_CENTER)
     efl_event_callback_call(obj, EFL_CONTENT_EVENT_CONTENT_CHANGED, NULL);
   return child;
}

/* Puts a child in its area the way it asks to be: it fills the area unless
   it says otherwise, aligned by its align hint, held to its max and min.
   Its weight plays no part. */
static void
_place(const Border_Calc *c, Eina_Rect area)
{
   const Efl_Ui_Container_Item_Hints *hints = c->hints;
   int sw, sh, size[2], pos[2];

   if (!c->obj) return;

   sw = area.w - (hints[0].margin[0] + hints[0].margin[1]);
   sh = area.h - (hints[1].margin[0] + hints[1].margin[1]);
   if (sw < 0) sw = 0;
   if (sh < 0) sh = 0;

   size[0] = hints[0].fill ? sw : 0;
   size[1] = hints[1].fill ? sh : 0;
   _efl_ui_container_layout_min_max_calc((Efl_Ui_Container_Item_Hints *)hints,
                                         &size[0], &size[1],
                                         (hints[0].aspect > 0) && (hints[1].aspect > 0));

   pos[0] = area.x + hints[0].margin[0] + ((sw - size[0]) * hints[0].align);
   pos[1] = area.y + hints[1].margin[0] + ((sh - size[1]) * hints[1].align);

   efl_gfx_entity_geometry_set(c->obj, EINA_RECT(pos[0], pos[1], size[0], size[1]));
}

#define SPACE(_c, _axis) ((_c).obj ? (int)(_c).hints[_axis].space : 0)
#define MAXI(_a, _b) (((_a) > (_b)) ? (_a) : (_b))

EOLIAN static void
_efl_ui_border_efl_canvas_group_group_calculate(Eo *obj, Efl_Ui_Border_Data *pd)
{
   Border_Calc c[BORDER_AREAS], *left, *right;
   Eina_Rect g;
   int ml, mr, mt, mb, x, y, w, h, i;
   int th, bh, lw, rw, sw, ew, mid_h, cw;
   Eina_Bool mirror;

   efl_canvas_group_need_recalculate_set(obj, EINA_FALSE);

   for (i = 0; i < BORDER_AREAS; i++)
     {
        c[i].obj = pd->area[i];
        if (c[i].obj) _efl_ui_container_layout_item_init(c[i].obj, c[i].hints);
     }

   mirror = efl_ui_mirrored_get(obj);
   left = mirror ? &c[BORDER_END] : &c[BORDER_START];
   right = mirror ? &c[BORDER_START] : &c[BORDER_END];

   efl_gfx_hint_margin_get(obj, &ml, &mr, &mt, &mb);

   th = SPACE(c[BORDER_TOP], 1);
   bh = SPACE(c[BORDER_BOTTOM], 1);
   lw = SPACE(*left, 0);
   rw = SPACE(*right, 0);
   sw = SPACE(c[BORDER_START], 0);
   ew = SPACE(c[BORDER_END], 0);

   w = MAXI(SPACE(c[BORDER_TOP], 0), SPACE(c[BORDER_BOTTOM], 0));
   w = MAXI(w, lw + SPACE(c[BORDER_CENTER], 0) + rw);
   h = MAXI(SPACE(*left, 1), SPACE(c[BORDER_CENTER], 1));
   h = th + MAXI(h, SPACE(*right, 1)) + bh;
   efl_gfx_hint_size_restricted_min_set(obj, EINA_SIZE2D(w + ml + mr, h + mt + mb));

   g = efl_gfx_entity_geometry_get(obj);
   x = g.x + ml;
   y = g.y + mt;
   w = g.w - ml - mr;
   h = g.h - mt - mb;
   if (w < 0) w = 0;
   if (h < 0) h = 0;

   if (th > h) th = h;
   if (bh > h - th) bh = h - th;
   mid_h = h - th - bh;
   /* Too small for everything: the top wins over the bottom, the start
      over the end, whichever side they are on. The center gets what is
      left, which may be nothing. */
   if (sw > w) sw = w;
   if (ew > w - sw) ew = w - sw;
   lw = mirror ? ew : sw;
   rw = mirror ? sw : ew;
   cw = w - sw - ew;

   _place(&c[BORDER_TOP], EINA_RECT(x, y, w, th));
   _place(&c[BORDER_BOTTOM], EINA_RECT(x, y + h - bh, w, bh));
   _place(left, EINA_RECT(x, y + th, lw, mid_h));
   _place(right, EINA_RECT(x + w - rw, y + th, rw, mid_h));
   _place(&c[BORDER_CENTER], EINA_RECT(x + lw, y + th, cw, mid_h));
}

EOLIAN static void
_efl_ui_border_efl_gfx_entity_size_set(Eo *obj, Efl_Ui_Border_Data *pd EINA_UNUSED, Eina_Size2D sz)
{
   efl_gfx_entity_size_set(efl_super(obj, MY_CLASS), sz);
   _border_request(obj);
}

EOLIAN static void
_efl_ui_border_efl_gfx_entity_position_set(Eo *obj, Efl_Ui_Border_Data *pd EINA_UNUSED, Eina_Position2D pos)
{
   efl_gfx_entity_position_set(efl_super(obj, MY_CLASS), pos);
   efl_canvas_group_change(obj);
}

/* A change of the mirrored mode comes here: start and end swap sides. */
EOLIAN static Eina_Error
_efl_ui_border_efl_ui_widget_theme_apply(Eo *obj, Efl_Ui_Border_Data *pd EINA_UNUSED)
{
   Eina_Error ret = efl_ui_widget_theme_apply(efl_super(obj, MY_CLASS));

   if (ret == EFL_UI_THEME_APPLY_ERROR_GENERIC) return ret;
   _border_request(obj);
   return ret;
}

static void
_border_size_hints_changed_cb(void *data EINA_UNUSED, const Efl_Event *ev)
{
   _border_request(ev->object);
}

EOLIAN static void
_efl_ui_border_efl_canvas_group_group_add(Eo *obj, Efl_Ui_Border_Data *pd)
{
   pd->clipper = efl_add(EFL_CANVAS_RECTANGLE_CLASS, obj);
   evas_object_static_clip_set(pd->clipper, EINA_TRUE);
   efl_gfx_entity_geometry_set(pd->clipper, EINA_RECT(-49999, -49999, 99999, 99999));
   efl_canvas_group_member_add(obj, pd->clipper);
   efl_ui_widget_sub_object_add(obj, pd->clipper);

   efl_canvas_group_add(efl_super(obj, MY_CLASS));

   efl_ui_widget_focus_allow_set(obj, EINA_FALSE);
   elm_widget_highlight_ignore_set(obj, EINA_TRUE);

   efl_event_callback_add(obj, EFL_GFX_ENTITY_EVENT_HINTS_CHANGED,
                          _border_size_hints_changed_cb, NULL);
}

EOLIAN static void
_efl_ui_border_efl_canvas_group_group_del(Eo *obj, Efl_Ui_Border_Data *pd EINA_UNUSED)
{
   efl_event_callback_del(obj, EFL_GFX_ENTITY_EVENT_HINTS_CHANGED,
                          _border_size_hints_changed_cb, NULL);

   efl_canvas_group_del(efl_super(obj, MY_CLASS));
}

EOLIAN static Eo *
_efl_ui_border_efl_object_constructor(Eo *obj, Efl_Ui_Border_Data *pd EINA_UNUSED)
{
   obj = efl_constructor(efl_super(obj, MY_CLASS));
   efl_canvas_object_type_set(obj, MY_CLASS_NAME);
   efl_access_object_access_type_set(obj, EFL_ACCESS_TYPE_SKIPPED);
   efl_access_object_role_set(obj, EFL_ACCESS_ROLE_FILLER);

   return obj;
}

EOLIAN static void
_efl_ui_border_efl_object_invalidate(Eo *obj, Efl_Ui_Border_Data *pd)
{
   int i;

   /* Let go of the children before the parent class deletes them, so they
      are not announced as removed while the border is being destroyed. */
   for (i = 0; i < BORDER_AREAS; i++)
     {
        if (pd->area[i])
          efl_event_callback_array_del(pd->area[i], efl_ui_border_callbacks(), obj);
        pd->area[i] = NULL;
     }
   pd->children = eina_list_free(pd->children);

   efl_invalidate(efl_super(obj, MY_CLASS));
}

EOLIAN static int
_efl_ui_border_efl_container_content_count(Eo *obj EINA_UNUSED, Efl_Ui_Border_Data *pd)
{
   return eina_list_count(pd->children);
}

EOLIAN static Eina_Iterator *
_efl_ui_border_efl_container_content_iterate(Eo *obj EINA_UNUSED, Efl_Ui_Border_Data *pd)
{
   return eina_list_iterator_new(pd->children);
}

/* A child that another container takes is no longer ours, whatever it
   was told. */
EOLIAN static Eina_Bool
_efl_ui_border_efl_ui_widget_widget_sub_object_del(Eo *obj, Efl_Ui_Border_Data *pd, Efl_Gfx_Entity *sobj)
{
   int area = _area_find(pd, sobj);

   if (area >= 0) _child_forget(obj, pd, area);
   return efl_ui_widget_sub_object_del(efl_super(obj, MY_CLASS), sobj);
}

/* Tab goes through the areas as they are read: top, start, center, end,
   bottom. */
EOLIAN static void
_efl_ui_border_efl_ui_focus_object_setup_order_non_recursive(Eo *obj, Efl_Ui_Border_Data *pd)
{
   Efl_Ui_Focus_Manager *manager = efl_ui_focus_object_focus_manager_get(obj);

   if (manager && pd->children)
     efl_ui_focus_manager_calc_update_order(manager, obj, eina_list_clone(pd->children));
   efl_ui_focus_object_setup_order_non_recursive(efl_super(obj, MY_CLASS));
}

EOLIAN static Eina_Bool
_efl_ui_border_efl_content_content_set(Eo *obj, Efl_Ui_Border_Data *pd, Efl_Gfx_Entity *content)
{
   return _border_content_set(obj, pd, NULL, content);
}

EOLIAN static Efl_Gfx_Entity *
_efl_ui_border_efl_content_content_get(const Eo *obj, Efl_Ui_Border_Data *pd)
{
   return _border_content_get((Eo *)obj, pd, NULL);
}

EOLIAN static Efl_Gfx_Entity *
_efl_ui_border_efl_content_content_unset(Eo *obj, Efl_Ui_Border_Data *pd)
{
   return _border_content_unset(obj, pd, NULL);
}

/* Efl.Part begin */

static Eina_Bool
_part_is_efl_ui_border_part(const Eo *obj EINA_UNUSED, const char *part)
{
   return (_part_area(part) >= 0) && part;
}

ELM_PART_OVERRIDE_PARTIAL(efl_ui_border, EFL_UI_BORDER, Efl_Ui_Border_Data, _part_is_efl_ui_border_part)
ELM_PART_OVERRIDE_CONTENT_SET_FULL(efl_ui_border_part, border, ELM_PART_OVERRIDE_INTERNALS_FETCH(EFL_UI_BORDER, Efl_Ui_Border_Data))
ELM_PART_OVERRIDE_CONTENT_GET_FULL(efl_ui_border_part, border, ELM_PART_OVERRIDE_INTERNALS_FETCH(EFL_UI_BORDER, Efl_Ui_Border_Data))
ELM_PART_OVERRIDE_CONTENT_UNSET_FULL(efl_ui_border_part, border, ELM_PART_OVERRIDE_INTERNALS_FETCH(EFL_UI_BORDER, Efl_Ui_Border_Data))
#include "efl_ui_border_part.eo.c"

/* Efl.Part end */

#define EFL_UI_BORDER_EXTRA_OPS \
   EFL_CANVAS_GROUP_ADD_DEL_OPS(efl_ui_border)

#include "efl_ui_border.eo.c"
