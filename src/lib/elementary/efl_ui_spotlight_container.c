#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include "elm_priv.h"
#include "efl_ui_spotlight_plain_manager.eo.h"

typedef struct _Efl_Ui_Spotlight_Container_Data
{
   Eina_List *content_list;
   Eo *event;
   struct {
      Eina_Size2D sz;
   } page_spec;
   struct {
      Efl_Ui_Widget *page;
      double pos;
   } curr;
   struct {
     int from;
     int to;
     double last_pos;
     Eina_Bool active : 1;
   } show_request;
   struct {
     Eina_Promise *transition_done;
     Efl_Gfx_Entity *content;
     Eina_Bool delete_content : 1;
     Eina_Bool defer_delete : 1;
   } transition_done;
   Efl_Ui_Spotlight_Manager *transition;
   Efl_Ui_Spotlight_Indicator *indicator;
   Eina_Size2D min, max;
   double position;
   Eina_Bool fill_width: 1;
   Eina_Bool fill_height: 1;
   Eina_Bool prevent_transition_interaction : 1;
   Eina_Bool animation_enabled_internal : 1;
   Eina_Bool animation_enabled : 1;
} Efl_Ui_Spotlight_Container_Data;

#define MY_CLASS EFL_UI_SPOTLIGHT_CONTAINER_CLASS

static void
_fetch_partners(Eina_List *list, Eo *subobj, Eo **next, Eo **prev)
{
   Eina_List *node = eina_list_data_find_list(list, subobj);
   *next = eina_list_data_get(eina_list_next(node));
   *prev = eina_list_data_get(eina_list_prev(node));
}

static void _unpack(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd, Efl_Gfx_Entity *subobj);
static void _unpack_all(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd, Eina_Bool clear);
static void _animated_transition_manager_eval(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd);

static int
clamp_index(Efl_Ui_Spotlight_Container_Data *pd, int index)
{
   if (index < ((int)eina_list_count(pd->content_list)) * -1)
     return -1;
   else if (index > (int)eina_list_count(pd->content_list) - 1)
     return 1;
   return 0;
}

static int
index_rollover(Efl_Ui_Spotlight_Container_Data *pd, int index)
{
   int c = eina_list_count(pd->content_list);
   if (index < c * -1)
     return 0;
   else if (index > c - 1)
     return c - 1;
   else if (index < 0)
     return index + c;
   return index;
}

static Eina_Value
_delete_cb(Eo *obj, void *data EINA_UNUSED, const Eina_Value v)
{
   efl_del(obj);
   return v;
}

/* The popped page has left the container: content is the page, or NULL when it
 * is being deleted. */
static void
_pop_finish(Efl_Ui_Spotlight_Container_Data *pd, Efl_Gfx_Entity *content)
{
   Eina_Promise *p = pd->transition_done.transition_done;
   Eina_Value v = EINA_VALUE_EMPTY;

   pd->transition_done.transition_done = NULL;
   pd->transition_done.content = NULL;

   if (content && pd->transition_done.delete_content)
     {
        // one the caller unpacked is still in their hands until they return
        if (pd->transition_done.defer_delete)
          efl_future_then(content, efl_loop_job(efl_loop_get(content)), .success = _delete_cb);
        else
          efl_del(content);
     }
   else if (content)
     v = eina_value_object_init(content);
   pd->transition_done.defer_delete = EINA_FALSE;

   // NULL when the caller has cancelled the future
   if (p) eina_promise_resolve(p, v);
}

static void
_pop_cancel(void *data, const Eina_Promise *dead_promise EINA_UNUSED)
{
   Efl_Ui_Spotlight_Container_Data *pd = data;

   pd->transition_done.transition_done = NULL;
}

static void
_pop_complete(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd)
{
   if (!pd->transition_done.content) return;

   // the positions told while the popped page leaves are no new transition
   pd->prevent_transition_interaction = EINA_TRUE;
   efl_pack_unpack(obj, pd->transition_done.content);
   pd->prevent_transition_interaction = EINA_FALSE;
}

static void
_transition_end(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd)
{
   Efl_Ui_Spotlight_Transition_Event ev;

   if (pd->prevent_transition_interaction) return;

   _pop_complete(obj, pd);

   ev.from = pd->show_request.from;
   ev.to = pd->show_request.to;
   // over before anyone is told: a handler may switch, pop or change the manager
   pd->show_request.active = EINA_FALSE;
   pd->show_request.from = -1;
   pd->show_request.to = -1;
   efl_event_callback_call(obj, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, &ev);
}

/* Ends the transition that runs, for a caller that goes on to start another or
 * to change what it moves between. One started by a handler of its end is
 * finished, its popped page included, without being told of. */
static void
_transition_settle(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd)
{
   if (pd->prevent_transition_interaction || !pd->show_request.active) return;

   _transition_end(obj, pd);
   _pop_complete(obj, pd);
   pd->show_request.active = EINA_FALSE;
}

static void
_transition_start(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd, int from, int to, double progress)
{
   Efl_Ui_Spotlight_Transition_Event ev;

   if (pd->prevent_transition_interaction) return;

   if (pd->show_request.active)
     _transition_end(obj, pd);

   pd->show_request.active = EINA_TRUE;
   pd->show_request.from = from;
   pd->show_request.to = to;
   pd->show_request.last_pos = progress;
   ev.from = pd->show_request.from;
   ev.to = pd->show_request.to;
   efl_event_callback_call(obj, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START, &ev);
}

static void
_position_set(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd, double progress)
{
   if (progress < -1.0) progress = -1.0;
   if (progress > eina_list_count(pd->content_list)) progress = eina_list_count(pd->content_list);
   if (pd->indicator)
     {
        efl_ui_spotlight_indicator_position_update(pd->indicator, progress);
     }
   pd->position = progress;
}

static void
_transition_event_emission(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd)
{
   if (pd->show_request.active)
     {
        if ((pd->show_request.to != -1 || pd->show_request.from != -1) &&
            fabs(pd->show_request.last_pos - pd->show_request.to) < fabs(pd->position - pd->show_request.to))
          {
             //abort event here, movement is not in the direction we request
             pd->show_request.to = -1;
             _transition_end(obj, pd);
             return;
          }
        if (EINA_DBL_EQ(pd->position, pd->show_request.to))
          {
             //successfully there
             _transition_end(obj, pd);
          }
     }
   else
     {
        //the progress changed without a show_request beeing active. instaciate a new one
        _transition_start(obj, pd, -1, -1, pd->position);
     }
}

static void
_emit_page_size(Efl_Ui_Spotlight_Container *obj, Efl_Ui_Spotlight_Container_Data *pd)
{
   Eina_Size2D sz;

   sz = efl_gfx_entity_size_get(obj);

   if (!pd->fill_width)
     sz.w = MIN(pd->page_spec.sz.w, sz.w);

   if (!pd->fill_height)
     sz.h = MIN(pd->page_spec.sz.h, sz.h);

   if (pd->transition)
     efl_ui_spotlight_manager_size_set(pd->transition, sz);
}

static void
_resize_cb(void *data, const Efl_Event *ev)
{
   _emit_page_size(ev->object, data);
}

static void
_position_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   _emit_page_size(ev->object, data);
}

EFL_CALLBACKS_ARRAY_DEFINE(spotlight_resized,
  {EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, _resize_cb},
  {EFL_GFX_ENTITY_EVENT_POSITION_CHANGED, _position_cb},
)

EOLIAN static Eo *
_efl_ui_spotlight_container_efl_object_constructor(Eo *obj,
                                     Efl_Ui_Spotlight_Container_Data *pd)
{
   ELM_WIDGET_DATA_GET_OR_RETURN(obj, wd, NULL);

   obj = efl_constructor(efl_super(obj, MY_CLASS));

   pd->max = EINA_SIZE2D(INT_MAX, INT_MAX);
   pd->animation_enabled = EINA_TRUE;
   pd->position = -1;
   pd->curr.page = NULL;
   pd->curr.pos = 0.0;

   pd->transition = NULL;
   pd->indicator = NULL;

   pd->fill_width = EINA_TRUE;
   pd->fill_height = EINA_TRUE;

   efl_ui_spotlight_size_set(obj, EINA_SIZE2D(-1, -1));

   elm_widget_can_focus_set(obj, EINA_FALSE);

   efl_event_callback_array_add(obj, spotlight_resized(), pd);
   return obj;
}

EOLIAN static Efl_Object*
_efl_ui_spotlight_container_efl_object_finalize(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd)
{
   Efl_Ui_Spotlight_Manager *manager;

   obj = efl_finalize(efl_super(obj, MY_CLASS));
   pd->animation_enabled_internal = EINA_TRUE;
   manager = efl_ui_spotlight_manager_get(obj);
   //set a view manager in case nothing is here
   if (!manager)
     {
         efl_ui_spotlight_manager_set(obj, efl_new(EFL_UI_SPOTLIGHT_PLAIN_MANAGER_CLASS));
     }
   else
     {

        _animated_transition_manager_eval(obj, pd);
     }

   return obj;
}

EOLIAN static void
_efl_ui_spotlight_container_efl_object_invalidate(Eo *obj,
                                    Efl_Ui_Spotlight_Container_Data *pd)
{
   // the popped page is deleted with the others, there is none to give back
   if (pd->transition_done.transition_done)
     {
        Eina_Promise *p = pd->transition_done.transition_done;

        pd->transition_done.transition_done = NULL;
        eina_promise_reject(p, ECANCELED);
     }
   pd->transition_done.content = NULL;

   _unpack_all(obj, pd, EINA_TRUE);
   efl_invalidate(efl_super(obj, MY_CLASS));
}

EOLIAN static int
_efl_ui_spotlight_container_efl_container_content_count(Eo *obj EINA_UNUSED,
                                          Efl_Ui_Spotlight_Container_Data *pd)
{
   return eina_list_count(pd->content_list);
}

static void
_child_inv(void *data, const Efl_Event *ev)
{
   Efl_Ui_Spotlight_Container_Data *pd = efl_data_scope_get(data, MY_CLASS);
   if (ev->object == pd->transition_done.content)
     _pop_finish(pd, NULL);
   _unpack(data, pd, ev->object);
}

#define ADJUST_PRIVATE_MIN_MAX(obj, subobj, pd) \
  do \
    { \
       min = efl_gfx_hint_size_combined_min_get(subobj); \
       max = efl_gfx_hint_size_combined_max_get(subobj); \
       pd->min.w = MAX(pd->min.w, min.w); \
       pd->min.h = MAX(pd->min.h, min.h); \
       pd->max.w = MIN(pd->max.w, max.w); \
       pd->max.h = MIN(pd->max.h, max.h); \
    } \
  while(0)

#define FLUSH_MIN_MAX(obj, pd) \
  do \
    { \
       efl_gfx_hint_size_restricted_min_set(obj, pd->min); \
       efl_gfx_hint_size_restricted_max_set(obj, pd->max); \
    } \
  while(0)

static void
_hints_changed_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   efl_canvas_group_change(data);
}

EFL_CALLBACKS_ARRAY_DEFINE(children_evt,
  {EFL_EVENT_INVALIDATE, _child_inv},
  {EFL_GFX_ENTITY_EVENT_HINTS_CHANGED, _hints_changed_cb}
)

static void
_animated_transition_manager_eval(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd)
{
   efl_ui_spotlight_manager_animated_transition_set(pd->transition, pd->animation_enabled_internal && pd->animation_enabled);
}

/* A page a running transition moves between, or one it waits to take out, is
 * about to change: what its manager animates would not hold. */
static void
_transition_interrupt(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd)
{
   if (pd->prevent_transition_interaction || !pd->show_request.active) return;

   _transition_settle(obj, pd);
   // a handler of the end may have deleted the container or taken its manager
   if (!efl_alive_get(obj) || !pd->transition) return;

   // turning the animation off is what makes a manager finish at once
   pd->prevent_transition_interaction = EINA_TRUE;
   efl_ui_spotlight_manager_animated_transition_set(pd->transition, EINA_FALSE);
   _animated_transition_manager_eval(obj, pd);
   pd->prevent_transition_interaction = EINA_FALSE;
}

// where an index ends up once one page is added (step 1) or removed (-1) at index
static double
_index_shifted(double value, int index, int step)
{
   if (value >= index + (step < 0)) return value + step;
   // a position between the page removed and the next one goes to the latter
   if ((step < 0) && (value > index)) return index;
   return value;
}

/* A page that the running transition does not move between comes or goes: it
 * goes on, under new indices. */
static Eina_Bool
_transition_shift(Efl_Ui_Spotlight_Container_Data *pd, int index, int step)
{
   if (pd->prevent_transition_interaction || !pd->show_request.active) return EINA_FALSE;

   pd->show_request.from = _index_shifted(pd->show_request.from, index, step);
   pd->show_request.to = _index_shifted(pd->show_request.to, index, step);
   pd->show_request.last_pos = _index_shifted(pd->show_request.last_pos, index, step);

   return EINA_TRUE;
}

static Eina_Bool
_register_child(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd, Efl_Gfx_Entity *subobj)
{
   Eina_Size2D min, max;
   EINA_SAFETY_ON_NULL_RETURN_VAL(subobj, EINA_FALSE);
   if (eina_list_data_find(pd->content_list, subobj))
     {
        ERR("Object %p is already part of this!", subobj);
        return EINA_FALSE;
     }
   // ending a pop is what takes its page out, and indices count without it
   if (pd->transition_done.content)
     {
        _transition_interrupt(obj, pd);
        // a handler of the end may have deleted the container
        if (!efl_alive_get(obj)) return EINA_FALSE;
     }
   if (!efl_ui_widget_sub_object_add(obj, subobj))
     return EINA_FALSE;

   efl_event_callback_array_add(subobj, children_evt(), obj);

   ADJUST_PRIVATE_MIN_MAX(obj, subobj, pd);
   FLUSH_MIN_MAX(obj, pd);

   return EINA_TRUE;
}

static void
_update_internals(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd, Efl_Gfx_Entity *subobj)
{
   int index = eina_list_data_idx(pd->content_list, subobj);
   double position = pd->position;
   Eina_Bool moving = _transition_shift(pd, index, 1);

   pd->prevent_transition_interaction = EINA_TRUE;
   if (pd->transition)
     efl_ui_spotlight_manager_content_add(pd->transition, subobj, index);
   if (pd->indicator)
     efl_ui_spotlight_indicator_content_add(pd->indicator, subobj, index);
   pd->prevent_transition_interaction = EINA_FALSE;
   // a manager may tell of the page it goes to, not of where it is
   if (moving)
     _position_set(obj, pd, _index_shifted(position, index, 1));
   if (eina_list_count(pd->content_list) == 1)
     efl_ui_spotlight_active_element_set(obj, subobj);
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_linear_pack_begin(Eo *obj EINA_UNUSED,
                                         Efl_Ui_Spotlight_Container_Data *pd,
                                         Efl_Gfx_Entity *subobj)
{
   if (!_register_child(obj, pd, subobj)) return EINA_FALSE;
   pd->content_list = eina_list_prepend(pd->content_list, subobj);
   _update_internals(obj, pd, subobj);
   return EINA_TRUE;
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_linear_pack_end(Eo *obj EINA_UNUSED,
                                       Efl_Ui_Spotlight_Container_Data *pd,
                                       Efl_Gfx_Entity *subobj)
{
   if (!_register_child(obj, pd, subobj)) return EINA_FALSE;
   pd->content_list = eina_list_append(pd->content_list, subobj);
   _update_internals(obj, pd, subobj);
   return EINA_TRUE;
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_linear_pack_before(Eo *obj EINA_UNUSED,
                                          Efl_Ui_Spotlight_Container_Data *pd,
                                          Efl_Gfx_Entity *subobj,
                                          const Efl_Gfx_Entity *existing)
{
   if (existing)
     EINA_SAFETY_ON_FALSE_RETURN_VAL(eina_list_data_find(pd->content_list, existing), EINA_FALSE);

   // the popped page is gone once packing ends its transition
   if (existing && (existing == pd->transition_done.content))
     {
        Eo *next, *prev;

        _fetch_partners(pd->content_list, pd->transition_done.content, &next, &prev);
        if (!next) return efl_pack_end(obj, subobj);
        existing = next;
     }

   if (!_register_child(obj, pd, subobj)) return EINA_FALSE;
   pd->content_list = eina_list_prepend_relative(pd->content_list, subobj, existing);
   _update_internals(obj, pd, subobj);
   return EINA_TRUE;
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_linear_pack_after(Eo *obj EINA_UNUSED,
                                         Efl_Ui_Spotlight_Container_Data *pd,
                                         Efl_Gfx_Entity *subobj,
                                         const Efl_Gfx_Entity *existing)
{
   if (existing)
     EINA_SAFETY_ON_FALSE_RETURN_VAL(eina_list_data_find(pd->content_list, existing), EINA_FALSE);

   // the popped page is gone once packing ends its transition
   if (existing && (existing == pd->transition_done.content))
     {
        Eo *next, *prev;

        _fetch_partners(pd->content_list, pd->transition_done.content, &next, &prev);
        if (!prev) return efl_pack_begin(obj, subobj);
        existing = prev;
     }

   if (!_register_child(obj, pd, subobj)) return EINA_FALSE;
   pd->content_list = eina_list_append_relative(pd->content_list, subobj, existing);
   _update_internals(obj, pd, subobj);
   return EINA_TRUE;
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_linear_pack_at(Eo *obj,
                                      Efl_Ui_Spotlight_Container_Data *pd,
                                      Efl_Gfx_Entity *subobj,
                                      int index)
{
   Efl_Gfx_Entity *existing = NULL;

   if (!_register_child(obj, pd, subobj)) return EINA_FALSE;
   int clamp = clamp_index(pd, index);
   if (clamp == 0)
     {
        existing = eina_list_nth(pd->content_list, index_rollover(pd, index));
        pd->content_list = eina_list_prepend_relative(
           pd->content_list, subobj, existing);
     }
   else if (clamp == 1)
     {
        pd->content_list = eina_list_append(pd->content_list, subobj);
     }
   else
     {
        pd->content_list = eina_list_prepend(pd->content_list, subobj);
     }
   _update_internals(obj, pd, subobj);

   return EINA_TRUE;
}

EOLIAN static Efl_Gfx_Entity *
_efl_ui_spotlight_container_efl_pack_linear_pack_content_get(Eo *obj EINA_UNUSED,
                                               Efl_Ui_Spotlight_Container_Data *pd,
                                               int index)
{
   return eina_list_nth(pd->content_list, index_rollover(pd, index));
}

EOLIAN static int
_efl_ui_spotlight_container_efl_pack_linear_pack_index_get(Eo *obj EINA_UNUSED,
                                             Efl_Ui_Spotlight_Container_Data *pd,
                                             const Efl_Gfx_Entity *subobj)
{
   return eina_list_data_idx(pd->content_list, (void *)subobj);
}

static void
_active_element_set(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd, Efl_Ui_Widget *new_page, Efl_Ui_Spotlight_Manager_Switch_Reason reason)
{
   Eina_Bool running = pd->show_request.active;
   Eina_Bool packed = efl_pack_index_get(obj, new_page) != -1;
   int before = -1;
   int index;

   // a transition still running ends before the indices it is told of change
   if (pd->curr.page)
     _transition_settle(obj, pd);

   if (pd->curr.page)
     before = efl_pack_index_get(obj, pd->curr.page);
   index = efl_pack_index_get(obj, new_page);
   // ending a pop took that page out: the manager still has to come to rest
   if (packed && (index == -1) && pd->curr.page)
     {
        new_page = pd->curr.page;
        index = before;
     }

   EINA_SAFETY_ON_FALSE_RETURN(index != -1);

   if (pd->show_request.active && (before == -1) && index)
     {
        //we just edit this here, a user animation will end when the progress is at the goal.
        pd->show_request.last_pos = before;
        pd->show_request.from = before;
        pd->show_request.to = index;
     }
   // the page shown, set again while nothing moves, moves nothing that could end
   // a transition
   else if (running || pd->show_request.active || (new_page != pd->curr.page))
     {
        double start = before;

        // a switch made mid move goes on from where the manager is
        if (fabs(pd->position - index) > fabs(start - index)) start = pd->position;
        _transition_start(obj, pd, before, index, start);
     }

   pd->curr.page = new_page;
   efl_ui_spotlight_manager_switch_to(pd->transition, before, index, reason);

}

EOLIAN static void
_efl_ui_spotlight_container_active_element_set(Eo *obj EINA_UNUSED,
                               Efl_Ui_Spotlight_Container_Data *pd,
                               Efl_Ui_Widget *new_page)
{
   _active_element_set(obj, pd, new_page, EFL_UI_SPOTLIGHT_MANAGER_SWITCH_REASON_JUMP);
}

EOLIAN static Efl_Ui_Widget*
_efl_ui_spotlight_container_active_element_get(const Eo *obj EINA_UNUSED,
                               Efl_Ui_Spotlight_Container_Data *pd)
{
   return pd->curr.page;
}

EOLIAN Eina_Size2D
_efl_ui_spotlight_container_spotlight_size_get(const Eo *obj EINA_UNUSED,
                            Efl_Ui_Spotlight_Container_Data *pd)
{
   return pd->page_spec.sz;
}

EOLIAN static void
_efl_ui_spotlight_container_spotlight_size_set(Eo *obj,
                            Efl_Ui_Spotlight_Container_Data *pd,
                            Eina_Size2D sz)
{
   Eina_Size2D size;
   if (sz.w < -1 || sz.h < -1) return;

   pd->page_spec.sz = sz;
   pd->fill_width = sz.w == -1 ? EINA_TRUE : EINA_FALSE;
   pd->fill_height = sz.h == -1 ? EINA_TRUE : EINA_FALSE;

   size = efl_gfx_entity_size_get(obj);
   if (pd->fill_height)
     pd->page_spec.sz.h = size.h;
   if (pd->fill_width)
     pd->page_spec.sz.w = size.w;

   if (pd->transition)
     efl_ui_spotlight_manager_size_set(pd->transition, pd->page_spec.sz);
}

static void
_unpack_all(Eo *obj EINA_UNUSED,
            Efl_Ui_Spotlight_Container_Data *pd,
            Eina_Bool clear)
{
   // clearing deletes the popped page too, it is not given back
   if (clear && pd->transition_done.content)
     efl_del(pd->transition_done.content);
   if (efl_alive_get(obj))
     _transition_interrupt(obj, pd);
   pd->curr.page = NULL;

   while(pd->content_list)
     {
        Eo *content = eina_list_data_get(pd->content_list);

        if (clear)
          efl_del(content);
        else
          _unpack(obj, pd, content);
     }
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_pack_clear(Eo *obj EINA_UNUSED,
                                  Efl_Ui_Spotlight_Container_Data *pd)
{
   _unpack_all(obj, pd, EINA_TRUE);

   return EINA_TRUE;
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_unpack_all(Eo *obj EINA_UNUSED,
                                  Efl_Ui_Spotlight_Container_Data *pd)
{
   _unpack_all(obj, pd, EINA_FALSE);

   return EINA_TRUE;
}

static void
_unpack(Eo *obj,
        Efl_Ui_Spotlight_Container_Data *pd,
        Efl_Gfx_Entity *subobj)
{
   Eina_Bool deletion_of_active, silent, moving = EINA_FALSE;
   double position;
   Efl_Ui_Widget *next, *prev;
   int early_curr_page, index;

   if (efl_alive_get(obj))
     {
        if (!pd->prevent_transition_interaction && (subobj == pd->transition_done.content))
          pd->transition_done.defer_delete = EINA_TRUE;
        index = eina_list_data_idx(pd->content_list, subobj);
        if (pd->transition_done.content || (subobj == pd->curr.page) ||
            (index == pd->show_request.from) || (index == pd->show_request.to))
          _transition_interrupt(obj, pd);
        // ending the transition is what took the popped page out
        if (!eina_list_data_find(pd->content_list, subobj)) return;
     }

   deletion_of_active = (subobj == pd->curr.page);
   early_curr_page = efl_pack_index_get(obj, pd->curr.page);
   index = eina_list_data_idx(pd->content_list, subobj);

   _fetch_partners(pd->content_list, subobj, &next, &prev);
   pd->content_list = eina_list_remove(pd->content_list, subobj);
   _elm_widget_sub_object_redirect_to_top(obj, subobj);

   if (!efl_alive_get(obj)) return;

   // another page than the one shown leaving is no move to tell of
   silent = !deletion_of_active && !pd->prevent_transition_interaction;
   position = pd->position;
   if (silent)
     {
        moving = _transition_shift(pd, index, -1);
        pd->prevent_transition_interaction = EINA_TRUE;
     }
   if (pd->transition)
     efl_ui_spotlight_manager_content_del(pd->transition, subobj, index);
   if (pd->indicator)
     efl_ui_spotlight_indicator_content_del(pd->indicator, subobj, index);
   if (silent)
     pd->prevent_transition_interaction = EINA_FALSE;
   if (moving)
     _position_set(obj, pd, _index_shifted(position, index, -1));

   //we deleted the current index
   if (deletion_of_active)
     {
        if (eina_list_count(pd->content_list) == 0)
          {
             pd->curr.page = NULL;
          }
        else
          {
             //when we delete the active index and we are not updating the index,
             // then force a update, so the same sort of animation is triggered from the right direction
             if (early_curr_page == efl_pack_index_get(obj, prev))
               pd->curr.page = eina_list_nth(pd->content_list, early_curr_page - 1);

             if (prev)
               efl_ui_spotlight_active_element_set(obj, prev);
             else
               efl_ui_spotlight_active_element_set(obj, next);
          }
     }

   //position has updated
   if (deletion_of_active &&
       pd->indicator && !pd->transition)
     efl_ui_spotlight_indicator_position_update(pd->indicator, efl_pack_index_get(obj, pd->curr.page));

   efl_event_callback_array_del(subobj, children_evt(), obj);
   efl_canvas_group_change(obj);

   if (subobj == pd->transition_done.content)
     _pop_finish(pd, subobj);
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_unpack(Eo *obj,
                              Efl_Ui_Spotlight_Container_Data *pd,
                              Efl_Gfx_Entity *subobj)
{
   if (!subobj) return EINA_FALSE;

   if (!eina_list_data_find(pd->content_list, subobj))
     {
        ERR("Item %p is not part of this container", subobj);
        return EINA_FALSE;
     }

   _unpack(obj, pd, subobj);

   return EINA_TRUE;
}

EOLIAN static Efl_Gfx_Entity *
_efl_ui_spotlight_container_efl_pack_linear_pack_unpack_at(Eo *obj,
                                             Efl_Ui_Spotlight_Container_Data *pd,
                                             int index)
{
   Efl_Gfx_Entity *subobj = eina_list_nth(pd->content_list, index_rollover(pd, index_rollover(pd, index)));

   _unpack(obj, pd, subobj);

   return subobj;
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_efl_pack_pack(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd EINA_UNUSED, Efl_Gfx_Entity *subobj)
{
   return efl_pack_begin(obj, subobj);
}

EOLIAN static Eina_Iterator*
_efl_ui_spotlight_container_efl_container_content_iterate(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd)
{
  return eina_list_iterator_new(pd->content_list);
}

static void
_pos_updated(void *data, const Efl_Event *event)
{
   Efl_Ui_Spotlight_Container_Data *pd = efl_data_scope_get(data, MY_CLASS);
   double progress = *((double*)event->info);
   //ignore this here, this could result in unintendet transition,start / end calls
   // unless it is the end of a move that starts where it goes
   if (EINA_DBL_EQ(progress, pd->position) &&
       !(pd->show_request.active && EINA_DBL_EQ(progress, pd->show_request.to)))
     return;
   _position_set(data, pd, progress);
   _transition_event_emission(data, pd);
}

EOLIAN static void
_efl_ui_spotlight_container_spotlight_manager_set(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd, Efl_Ui_Spotlight_Manager *transition)
{
   Eina_Bool ref_given = EINA_FALSE;

   // everything is checked before the container is touched: a refused manager
   // leaves the one that is there in place
   if (transition)
     {
        EINA_SAFETY_ON_FALSE_RETURN(efl_isa(transition, EFL_UI_SPOTLIGHT_MANAGER_CLASS));
        // The ownership is passed to us, with a ref that is not the parent's. A
        // manager that has only its parent's (efl_add(CLASS, obj)) brings none:
        // it has nothing to let go of, and unreffing it would be one ref too many.
        ref_given = (efl_ref_count(transition) - (efl_parent_get(transition) ? 1 : 0)) > 0;
     }

   // the manager that is there, set again, stays: ending it would end the one
   // that is being set. The ref it came with is let go of, as for any manager.
   if (transition && (transition == pd->transition))
     {
        if (ref_given) efl_unref(transition);
        return;
     }

   // the manager that is there goes first, then the new one (a plain one when
   // none is given) is taken over the same way
   if (pd->transition)
     {
        // nothing is left to end a running transition once its manager is gone
        if (pd->show_request.active)
          {
             _transition_settle(obj, pd);
             _position_set(obj, pd, efl_pack_index_get(obj, pd->curr.page));
          }
        efl_ui_spotlight_manager_bind(pd->transition, NULL);
        efl_del(pd->transition);
        pd->transition = NULL;
     }

   if (!transition)
     {
        transition = efl_new(EFL_UI_SPOTLIGHT_PLAIN_MANAGER_CLASS);
        ref_given = EINA_TRUE;
     }
   pd->transition = transition;

   if (pd->transition)
     {
        efl_parent_set(pd->transition, obj);
        //the api indicates that the caller passes ownership to this function, so we need to unref here
        if (ref_given) efl_unref(pd->transition);
        //disable animation when not finalized yet, this help reducing the overhead of scheduling a animation that will not be displayed
        _animated_transition_manager_eval(obj, pd);
        efl_ui_spotlight_manager_bind(pd->transition, obj);
        _emit_page_size(obj, pd);
        efl_event_callback_add(pd->transition, EFL_UI_SPOTLIGHT_MANAGER_EVENT_POS_UPDATE, _pos_updated, obj);
     }

}

EOLIAN static Efl_Ui_Spotlight_Manager*
_efl_ui_spotlight_container_spotlight_manager_get(const Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd)
{
   if (efl_isa(pd->transition, EFL_UI_SPOTLIGHT_PLAIN_MANAGER_CLASS))
     return NULL;
   else
     return pd->transition;
}

EOLIAN static void
_efl_ui_spotlight_container_indicator_set(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd, Efl_Ui_Spotlight_Indicator *indicator)
{
   Eina_Bool ref_given = EINA_FALSE;

   // checked before the container is touched, as for the manager
   if (indicator)
     {
        EINA_SAFETY_ON_FALSE_RETURN(efl_isa(indicator, EFL_UI_SPOTLIGHT_INDICATOR_CLASS));
        ref_given = (efl_ref_count(indicator) - (efl_parent_get(indicator) ? 1 : 0)) > 0;
     }

   // the indicator that is there, set again, stays
   if (indicator && (indicator == pd->indicator))
     {
        if (ref_given) efl_unref(indicator);
        return;
     }

   if (pd->indicator)
     {
        efl_ui_spotlight_indicator_bind(pd->indicator, NULL);
        efl_del(pd->indicator);
     }
   pd->indicator = indicator;
   if (pd->indicator)
     {
        efl_parent_set(pd->indicator, obj);
        //the api indicates that the caller passes ownership to this function, so we need to unref here
        if (ref_given) efl_unref(pd->indicator);
        efl_ui_spotlight_indicator_bind(pd->indicator, obj);
        if (!EINA_DBL_EQ(pd->position, -1))
          efl_ui_spotlight_indicator_position_update(pd->indicator, pd->position);
     }
}

EOLIAN static Efl_Ui_Spotlight_Indicator*
_efl_ui_spotlight_container_indicator_get(const Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd)
{
   return pd->indicator;
}

EOLIAN static void
_efl_ui_spotlight_container_push(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd EINA_UNUSED, Efl_Gfx_Entity *view)
{
   if (efl_ui_spotlight_active_element_get(obj))
     {
        if (!efl_pack_after(obj, view, efl_ui_spotlight_active_element_get(obj)))
          return;
     }
   else
     {
        if (!efl_pack_end(obj, view))
          return;
     }
   // the first page has taken the spotlight by being packed
   if (efl_ui_spotlight_active_element_get(obj) != view)
     _active_element_set(obj, pd, view, EFL_UI_SPOTLIGHT_MANAGER_SWITCH_REASON_PUSH);
}

EOLIAN static Eina_Future*
_efl_ui_spotlight_container_pop(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd, Eina_Bool del)
{
   Eina_Future *transition_done;
   Eina_Value v;
   int new_index;
   int count;
   Eo *content;

   // a transition still running, an earlier pop's among them, ends first
   _transition_settle(obj, pd);

   count = (int)eina_list_count(pd->content_list);

   if (count == 0) return NULL;

   content = efl_ui_spotlight_active_element_get(obj);
   // told from inside the unpack of the page shown: it is leaving already
   if (!eina_list_data_find(pd->content_list, content))
     return efl_loop_future_rejected(obj, ECANCELED);

   //pop() unpacks content without transition if there is one content.
   if (count == 1)
     {
        efl_pack_unpack(obj, content);
        pd->curr.page = NULL;

        if (del)
          {
             efl_del(content);
             v = EINA_VALUE_EMPTY;
          }
        else
          {
             v = eina_value_object_init(content);
          }
        return efl_loop_future_resolved(obj, v);
     }

   new_index = efl_pack_index_get(obj, efl_ui_spotlight_active_element_get(obj)) - 1;
   if (new_index < 0)
     new_index += 2;

   pd->transition_done.content = content;
   pd->transition_done.delete_content = del;
   pd->transition_done.transition_done =
     eina_promise_new(efl_loop_future_scheduler_get(obj), _pop_cancel, pd);

   transition_done = eina_future_new(pd->transition_done.transition_done);

   _active_element_set(obj, pd, efl_pack_content_get(obj, new_index), EFL_UI_SPOTLIGHT_MANAGER_SWITCH_REASON_POP);

   return transition_done;
}

EOLIAN static void
_efl_ui_spotlight_container_animated_transition_set(Eo *obj, Efl_Ui_Spotlight_Container_Data *pd, Eina_Bool enable)
{
   pd->animation_enabled = enable;
   _animated_transition_manager_eval(obj, pd);
}

EOLIAN static Eina_Bool
_efl_ui_spotlight_container_animated_transition_get(const Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd)
{
   return pd->animation_enabled;
}

EOLIAN static void
_efl_ui_spotlight_container_efl_canvas_group_group_calculate(Eo *obj EINA_UNUSED, Efl_Ui_Spotlight_Container_Data *pd)
{
   Efl_Ui_Widget *content;
   Eina_List *n;

   efl_canvas_group_calculate(efl_super(obj, MY_CLASS));

   pd->min = EINA_SIZE2D(0,0);
   pd->max = EINA_SIZE2D(INT_MAX, INT_MAX);

   EINA_LIST_FOREACH(pd->content_list, n, content)
     {
        Eina_Size2D min, max;

        min = efl_gfx_hint_size_combined_min_get(content);
        max = efl_gfx_hint_size_combined_max_get(content);

        ADJUST_PRIVATE_MIN_MAX(obj, content, pd);
     }
   FLUSH_MIN_MAX(obj, pd);
}


#include "efl_ui_spotlight_container.eo.c"
