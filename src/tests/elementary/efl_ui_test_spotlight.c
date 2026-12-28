#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Evas.h>
#include "efl_ui_suite.h"
#include "eo_internal.h"

EFL_CLASS_SIMPLE_CLASS(efl_ui_spotlight_manager, "Efl.Ui.Spotlight.Manager", EFL_UI_SPOTLIGHT_MANAGER_CLASS);
EFL_CLASS_SIMPLE_CLASS(efl_ui_spotlight_indicator, "Efl.Ui.Spotlight.Indicator", EFL_UI_SPOTLIGHT_INDICATOR_CLASS);

static Efl_Ui_Win *win;
static Efl_Ui_Spotlight_Container *container;

typedef struct {
  struct {
    int called;
    double position;
  } position_update;
  struct {
    int called;
    Efl_Gfx_Entity *subobj;
    int index;
    Efl_Ui_Widget *current_page_at_call;
  } content_del;
  struct {
    int called;
    Efl_Gfx_Entity *subobj;
    int index;
    Efl_Ui_Widget *current_page_at_call;
  } content_add;
  struct {
    int called;
    Efl_Ui_Spotlight_Container *spotlight;
  } spotlight;
} Indicator_Calls;

Indicator_Calls indicator_calls = { 0 };

static void
_indicator_content_del(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, Efl_Gfx_Entity *subobj, int index EINA_UNUSED)
{
   indicator_calls.content_del.called ++;
   indicator_calls.content_del.subobj = subobj;
   indicator_calls.content_del.index = index;
   indicator_calls.content_del.current_page_at_call = efl_ui_spotlight_active_element_get(container);
}

static void
_indicator_content_add(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, Efl_Gfx_Entity *subobj, int index EINA_UNUSED)
{
   indicator_calls.content_add.called ++;
   indicator_calls.content_add.subobj = subobj;
   indicator_calls.content_add.index = index;
   indicator_calls.content_add.current_page_at_call = efl_ui_spotlight_active_element_get(container);
}

static void
_indicator_position_update(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, double position)
{
   indicator_calls.position_update.called ++;
   indicator_calls.position_update.position = position;
}

static void
_indicator_bind(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, Efl_Ui_Spotlight_Container *spotlight)
{
   indicator_calls.spotlight.called++;
   indicator_calls.spotlight.spotlight = spotlight;
}

EFL_OPS_DEFINE(indicator_tracker,
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_indicator_content_add, _indicator_content_add),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_indicator_content_del, _indicator_content_del),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_indicator_position_update, _indicator_position_update),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_indicator_bind, _indicator_bind),
);

static Efl_Ui_Spotlight_Manager*
_create_indicator(void)
{
   Eo *obj;

   obj = efl_new(efl_ui_spotlight_indicator_realized_class_get());
   efl_object_override(obj, &indicator_tracker);

   return obj;
}

typedef struct {
  struct {
    int called;
    Efl_Gfx_Entity *subobj;
    int index;
    Efl_Ui_Widget *current_page_at_call;
  } content_del;
  struct {
    int called;
    Efl_Gfx_Entity *subobj;
    int index;
    Efl_Ui_Widget *current_page_at_call;
  } content_add;
  struct {
    int called;
    int from;
    int to;
  } request_switch;
  struct {
    int called;
    Eina_Size2D size;
  } page_size;
  struct {
    int called;
    Efl_Ui_Spotlight_Container *spotlight;
    Efl_Canvas_Group *group;
  } spotlight;
  struct {
    int called;
    Eina_Bool value;
  } animation;
  double last_position;
} Transition_Calls;

Transition_Calls transition_calls = { 0 };

static void
_emit_pos(Eo *obj, double d)
{
   printf("EMITTING %f %f\n", d, transition_calls.last_position);
   if (EINA_DBL_EQ(d, transition_calls.last_position)) return;

   efl_event_callback_call(obj, EFL_UI_SPOTLIGHT_MANAGER_EVENT_POS_UPDATE, &d);
   transition_calls.last_position = d;
}

static void
_transition_content_add(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, Efl_Gfx_Entity *subobj, int index EINA_UNUSED)
{
   transition_calls.content_add.called ++;
   transition_calls.content_add.subobj = subobj;
   transition_calls.content_add.index = index;
   transition_calls.content_add.current_page_at_call = efl_ui_spotlight_active_element_get(container);

   int i = efl_pack_index_get(container, efl_ui_spotlight_active_element_get(container));
   if (i != -1)
     _emit_pos(obj, i);
}

static void
_transition_content_del(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, Efl_Gfx_Entity *subobj, int index EINA_UNUSED)
{
   transition_calls.content_del.called ++;
   transition_calls.content_del.subobj = subobj;
   transition_calls.content_del.index = index;
   transition_calls.content_del.current_page_at_call = efl_ui_spotlight_active_element_get(container);

   int i = efl_pack_index_get(container, efl_ui_spotlight_active_element_get(container));
   if (i != -1)
     _emit_pos(obj, i);
}

static void
_transition_request_switch(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, int from, int to)
{
   transition_calls.request_switch.called++;
   transition_calls.request_switch.from = from;
   transition_calls.request_switch.to = to;

   _emit_pos(obj, to);
}

static void
_transition_page_size_set(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, Eina_Size2D size)
{
   transition_calls.page_size.called++;
   transition_calls.page_size.size = size;
}

static void
_transition_bind(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, Efl_Ui_Spotlight_Container *spotlight, Efl_Canvas_Group *group)
{
   transition_calls.spotlight.called++;
   transition_calls.spotlight.spotlight = spotlight;
   transition_calls.spotlight.group = group;
}

static void
_transition_animation_set(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, Eina_Bool animation)
{
   transition_calls.animation.called++;
   transition_calls.animation.value = animation;
}

static Eina_Bool
_transition_animation_get(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED)
{
   return EINA_TRUE;
}

EFL_OPS_DEFINE(transition_tracker,
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_manager_animated_transition_set, _transition_animation_set),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_manager_animated_transition_get, _transition_animation_get),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_manager_content_add, _transition_content_add),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_manager_content_del, _transition_content_del),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_manager_switch_to, _transition_request_switch),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_manager_size_set, _transition_page_size_set),
  EFL_OBJECT_OP_FUNC(efl_ui_spotlight_manager_bind, _transition_bind),
);

static Efl_Ui_Spotlight_Manager*
_create_transition(void)
{
   Eo *obj;

   obj = efl_new(efl_ui_spotlight_manager_realized_class_get());
   efl_object_override(obj, &transition_tracker);

   return obj;
}

EFL_START_TEST (efl_ui_spotlight_init)
{
   ck_assert_ptr_ne(container, NULL);
   ck_assert_ptr_ne(win, NULL);
   ck_assert_ptr_eq(efl_ui_spotlight_indicator_get(container), NULL);
   ck_assert_ptr_eq(efl_ui_spotlight_manager_get(container), NULL);
   Eina_Size2D s = efl_ui_spotlight_size_get(container);
   ck_assert_int_eq(s.w, 0); //FIXME
   ck_assert_int_eq(s.h, 0); //FIXME
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), NULL);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_active_index)
{
   Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
   efl_pack(container, w);

   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), w);
   EXPECT_ERROR_START;
   efl_ui_spotlight_active_element_set(container, 0x0);
   EXPECT_ERROR_END;
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), w);
   EXPECT_ERROR_START;
   efl_ui_spotlight_active_element_set(container, (void*)0xAFFE);
   EXPECT_ERROR_END;
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), w);
   EXPECT_ERROR_START;
   efl_ui_spotlight_active_element_set(container, efl_main_loop_get());
   EXPECT_ERROR_END;
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), w);

   efl_del(w);
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), NULL);
}
EFL_END_TEST

static void
_verify_transition_calls(int number_of_animation_calls, Eina_Bool animation_value)
{
   Efl_Ui_Widget *w, *w1, *w2;

   w = efl_add(WIDGET_CLASS, win);
   w1 = efl_add(WIDGET_CLASS, win);
   w2 = efl_add(WIDGET_CLASS, win);

   transition_calls.last_position = -2.0;
   ck_assert_int_eq(transition_calls.animation.called, number_of_animation_calls);
   ck_assert_int_eq(transition_calls.animation.value, animation_value);
   ck_assert_int_eq(transition_calls.spotlight.called, 1);
   ck_assert_ptr_eq(transition_calls.spotlight.spotlight, container);
   //We cannot verify group
   ck_assert_int_eq(transition_calls.page_size.called, 1);
   ck_assert_int_eq(transition_calls.page_size.size.w, 0); //FIXME
   ck_assert_int_eq(transition_calls.page_size.size.h, 0); //FIXME
   ck_assert_int_eq(transition_calls.request_switch.called, 0);
   ck_assert_int_eq(transition_calls.content_add.called, 0);
   ck_assert_int_eq(transition_calls.content_del.called, 0);
   transition_calls.spotlight.called = 0;
   transition_calls.page_size.called = 0;

   //must update content, and request a switch from -1 to 1
   efl_pack(container, w);
   ck_assert_int_eq(transition_calls.spotlight.called, 0);
   ck_assert_int_eq(transition_calls.page_size.called, 0);
   ck_assert_int_eq(transition_calls.request_switch.called, 1);
   ck_assert_int_eq(transition_calls.request_switch.from, -1);
   ck_assert_int_eq(transition_calls.request_switch.to, 0);
   ck_assert_int_eq(transition_calls.content_add.called, 1);
   ck_assert_int_eq(transition_calls.content_add.index, 0);
   ck_assert_ptr_eq(transition_calls.content_add.subobj, w);
   ck_assert_ptr_eq(transition_calls.content_add.current_page_at_call, NULL);
   ck_assert_int_eq(transition_calls.content_del.called, 0);
   transition_calls.content_add.called = 0;
   transition_calls.request_switch.called = 0;

   //this must update content and a updated current page, but no other call
   efl_pack_begin(container, w1);
   ck_assert_int_eq(transition_calls.spotlight.called, 0);
   ck_assert_int_eq(transition_calls.page_size.called, 0);
   ck_assert_int_eq(transition_calls.request_switch.called, 0);
   ck_assert_int_eq(transition_calls.content_add.called, 1);
   ck_assert_int_eq(transition_calls.content_add.index, 0);
   ck_assert_ptr_eq(transition_calls.content_add.subobj, w1);
   ck_assert_ptr_eq(transition_calls.content_add.current_page_at_call, w);
   ck_assert_int_eq(transition_calls.content_del.called, 0);
   transition_calls.content_add.called = 0;
   transition_calls.request_switch.called = 0;
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), w);

   //new object, must update the content and a not update current page
   efl_pack_end(container, w2);
   ck_assert_int_eq(transition_calls.spotlight.called, 0);
   ck_assert_int_eq(transition_calls.page_size.called, 0);
   ck_assert_int_eq(transition_calls.request_switch.called, 0);
   ck_assert_int_eq(transition_calls.content_add.called, 1);
   ck_assert_int_eq(transition_calls.content_add.index, 2);
   ck_assert_ptr_eq(transition_calls.content_add.subobj, w2);
   ck_assert_ptr_eq(transition_calls.content_add.current_page_at_call, w);
   ck_assert_int_eq(transition_calls.content_del.called, 0);
   transition_calls.content_add.called = 0;
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), w);

   //page change must result in a call to request a switch
   efl_ui_spotlight_active_element_set(container, w2);
   ck_assert_int_eq(transition_calls.spotlight.called, 0);
   ck_assert_int_eq(transition_calls.page_size.called, 0);
   ck_assert_int_eq(transition_calls.request_switch.called, 1);
   ck_assert_int_eq(transition_calls.request_switch.from, 1);
   ck_assert_int_eq(transition_calls.request_switch.to, 2);
   ck_assert_int_eq(transition_calls.content_add.called, 0);
   ck_assert_int_eq(transition_calls.content_del.called, 0);
   transition_calls.request_switch.called = 0;

   //deletion of object must result in a content update
   efl_del(w);
   ck_assert_int_eq(transition_calls.spotlight.called, 0);
   ck_assert_int_eq(transition_calls.page_size.called, 0);
   ck_assert_int_eq(transition_calls.request_switch.called, 0);
   ck_assert_int_eq(transition_calls.content_add.called, 0);
   ck_assert_int_eq(transition_calls.content_del.called, 1);
   ck_assert_int_eq(transition_calls.content_del.index, 1);
   ck_assert_ptr_eq(transition_calls.content_del.subobj, w);
   ck_assert_ptr_eq(transition_calls.content_del.current_page_at_call, w2);
   transition_calls.content_del.called = 0;
}

EFL_START_TEST (efl_ui_smart_transition_calls)
{
   Efl_Ui_Spotlight_Manager*t = _create_transition();
   efl_ui_spotlight_manager_set(container, t);

   _verify_transition_calls(1, EINA_TRUE);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_smart_transition_calls_no_animation)
{
   Efl_Ui_Spotlight_Manager*t = _create_transition();
   efl_ui_spotlight_manager_set(container, t);
   efl_ui_spotlight_animated_transition_set(container, EINA_FALSE);

   _verify_transition_calls(2, EINA_FALSE);
}
EFL_END_TEST


EFL_START_TEST (efl_ui_smart_transition_lifetime)
{
   Efl_Ui_Spotlight_Manager*t, *t1;

   t = _create_transition();
   efl_wref_add(t, &t);
   t1 = _create_transition();

   efl_ui_spotlight_manager_set(container, t);
   efl_ui_spotlight_manager_set(container, t1);
   ck_assert_ptr_eq(t, NULL);
   ck_assert_ptr_ne(t1, NULL);
}
EFL_END_TEST

static void
_verify_indicator_calls(void)
{
   Efl_Ui_Widget *w, *w1, *w2;

   w = efl_add(WIDGET_CLASS, win);
   w1 = efl_add(WIDGET_CLASS, win);
   w2 = efl_add(WIDGET_CLASS, win);

   ck_assert_int_eq(indicator_calls.spotlight.called, 1);
   ck_assert_ptr_eq(indicator_calls.spotlight.spotlight, container);
   ck_assert_int_eq(indicator_calls.content_add.called, 0);
   ck_assert_int_eq(indicator_calls.content_del.called, 0);
   ck_assert_int_eq(indicator_calls.position_update.called, 0);
   indicator_calls.spotlight.called = 0;

   efl_pack(container, w);
   ck_assert_int_eq(indicator_calls.spotlight.called, 0);
   ck_assert_int_eq(indicator_calls.content_add.called, 1);
   ck_assert_int_eq(indicator_calls.content_add.index, 0);
   ck_assert_ptr_eq(indicator_calls.content_add.subobj, w);
   ck_assert_int_eq(indicator_calls.content_del.called, 0);
   ck_assert_int_eq(indicator_calls.position_update.called, 1);
   ck_assert(EINA_DBL_EQ(indicator_calls.position_update.position, 0.0));
   indicator_calls.content_add.called = 0;
   indicator_calls.position_update.called = 0;

   efl_pack_begin(container, w1);
   ck_assert_int_eq(indicator_calls.spotlight.called, 0);
   ck_assert_int_eq(indicator_calls.content_add.called, 1);
   ck_assert_int_eq(indicator_calls.content_add.index, 0);
   ck_assert_ptr_eq(indicator_calls.content_add.subobj, w1);
   ck_assert_int_eq(indicator_calls.content_del.called, 0);
   ck_assert_int_eq(indicator_calls.position_update.called, 1);
   ck_assert(EINA_DBL_EQ(indicator_calls.position_update.position, 1.0));
   indicator_calls.content_add.called = 0;
   indicator_calls.position_update.called = 0;

   efl_pack_end(container, w2);
   ck_assert_int_eq(indicator_calls.spotlight.called, 0);
   ck_assert_int_eq(indicator_calls.content_add.called, 1);
   ck_assert_int_eq(indicator_calls.content_add.index, 2);
   ck_assert_ptr_eq(indicator_calls.content_add.subobj, w2);
   ck_assert_int_eq(indicator_calls.content_del.called, 0);
   ck_assert_int_eq(indicator_calls.position_update.called, 0);
   indicator_calls.content_add.called = 0;
   indicator_calls.position_update.called = 0;

   efl_del(w1);
   ck_assert_int_eq(indicator_calls.spotlight.called, 0);
   ck_assert_int_eq(indicator_calls.content_add.called, 0);
   ck_assert_int_eq(indicator_calls.content_del.called, 1);
   ck_assert_int_eq(indicator_calls.content_del.index, 0);
   ck_assert_ptr_eq(indicator_calls.content_del.subobj, w1);
   ck_assert_int_eq(indicator_calls.position_update.called, 1);
   ck_assert(EINA_DBL_EQ(indicator_calls.position_update.position, 0.0));
   indicator_calls.content_del.called = 0;
   indicator_calls.position_update.called = 0;
}

EFL_START_TEST (efl_ui_smart_indicator_calls)
{
   Efl_Ui_Spotlight_Manager*i = _create_indicator();
   efl_ui_spotlight_indicator_set(container, i);
   _verify_indicator_calls();
   ck_assert_ptr_ne(i, NULL);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_smart_indicator_transition_calls)
{
   Efl_Ui_Spotlight_Manager *i = _create_indicator();
   Efl_Ui_Spotlight_Manager *t = _create_transition();

   transition_calls.last_position = -2.0;
   efl_ui_spotlight_indicator_set(container, i);
   efl_ui_spotlight_manager_set(container, t);
   _verify_indicator_calls();
   ck_assert_ptr_ne(i, NULL);
   ck_assert_ptr_ne(t, NULL);
}
EFL_END_TEST

Efl_Ui_Spotlight_Transition_Event start;
Efl_Ui_Spotlight_Transition_Event end;

static void
_start(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Efl_Ui_Spotlight_Transition_Event *e = ev->info;

   memcpy(&start, e, sizeof(Efl_Ui_Spotlight_Transition_Event));
}

static void
_end(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Efl_Ui_Spotlight_Transition_Event *e = ev->info;

   memcpy(&end, e, sizeof(Efl_Ui_Spotlight_Transition_Event));
}

#define EV_RESET \
   start.from = -8; \
   start.to = -8; \
   end.from = -8; \
   end.to = -8;

static void
_verify_transition_start_end_events(void)
{
   Efl_Ui_Widget *w, *w1, *w2;

   w = efl_add(WIDGET_CLASS, win);
   w1 = efl_add(WIDGET_CLASS, win);
   w2 = efl_add(WIDGET_CLASS, win);

   efl_event_callback_add(container, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START, _start, NULL);
   efl_event_callback_add(container, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _end, NULL);

   EV_RESET
   efl_pack_end(container, w);
   ck_assert_int_eq(start.to, 0);
   ck_assert_int_eq(end.to, 0);
   ck_assert_int_eq(start.from, -1);
   ck_assert_int_eq(end.from, -1);

   EV_RESET
   efl_pack_begin(container, w1);
   efl_pack_end(container, w2);
   ck_assert_int_eq(start.to, -8);
   ck_assert_int_eq(end.to, -8);
   ck_assert_int_eq(start.from, -8);
   ck_assert_int_eq(end.from, -8);

   EV_RESET
   efl_ui_spotlight_active_element_set(container, w2);
   ck_assert_int_eq(start.to, 2);
   ck_assert_int_eq(end.to, 2);
   ck_assert_int_eq(start.from, 1);
   ck_assert_int_eq(end.from, 1);
}

EFL_START_TEST (efl_ui_spotlight_manager_start_end)
{
   transition_calls.last_position = -2.0;

   _verify_transition_start_end_events();
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_test_push1)
{
   for (int i = 0; i < 5; ++i)
     {
        Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
        efl_pack_end(container, w);
     }
    Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
    efl_ui_spotlight_push(container, w);
    ck_assert_int_eq(efl_pack_index_get(container, w), 1);
    ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), efl_pack_content_get(container, 1));
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_test_push2)
{
   for (int i = 0; i < 5; ++i)
     {
        Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
        efl_pack_end(container, w);
        if (i == 3)
          efl_ui_spotlight_active_element_set(container, w);
     }
    Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
    efl_ui_spotlight_push(container, w);
    ck_assert_int_eq(efl_pack_index_get(container, w), 4);
    ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), w);
}
EFL_END_TEST

static Eina_Value
_then_cb(void *data, const Eina_Value v, const Eina_Future *dead_future EINA_UNUSED)
{
   Eo **value = data;

   *value = eina_value_object_get(&v);

   return EINA_VALUE_EMPTY;
}

EFL_START_TEST (efl_ui_spotlight_test_pop1)
{
   Eo *called;
   for (int i = 0; i < 5; ++i)
     {
        Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
        efl_pack_end(container, w);
     }
    Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
    efl_ui_spotlight_push(container, w);
    Eina_Future *f = efl_ui_spotlight_pop(container, EINA_FALSE);
    eina_future_then(f, _then_cb, &called);
    for (int i = 0; i < 10; ++i)
      {
         efl_loop_iterate(efl_provider_find(container, EFL_LOOP_CLASS));
      }
    ck_assert_ptr_eq(efl_ui_widget_parent_get(w), win);
    ck_assert_int_eq(efl_content_count(container), 5);
    ck_assert_ptr_eq(called, w);
    ck_assert_ptr_ne(f, NULL);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_test_pop2)
{
   for (int i = 0; i < 5; ++i)
     {
        Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
        efl_pack_end(container, w);
     }
    Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
    efl_ui_spotlight_push(container, w);
    Eina_Future *f = efl_ui_spotlight_pop(container, EINA_TRUE);
    for (int i = 0; i < 10; ++i)
      {
         efl_loop_iterate(efl_provider_find(container, EFL_LOOP_CLASS));
      }
    ck_assert_int_eq(efl_ref_count(w), 0);
    ck_assert_int_eq(efl_content_count(container), 5);
    ck_assert_ptr_ne(f, NULL);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_test_pop3)
{
   for (int i = 0; i < 5; ++i)
     {
        Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
        efl_pack_end(container, w);
        if (i == 3)
          efl_ui_spotlight_active_element_set(container, w);
     }
    Efl_Ui_Widget *w = efl_add(WIDGET_CLASS, win);
    efl_ui_spotlight_push(container, w);
    Eina_Future *f = efl_ui_spotlight_pop(container, EINA_TRUE);
    for (int i = 0; i < 10; ++i)
      {
         efl_loop_iterate(efl_provider_find(container, EFL_LOOP_CLASS));
      }
    ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), efl_pack_content_get(container, 3));
    ck_assert_int_eq(efl_ref_count(w), 0);
    ck_assert_int_eq(efl_content_count(container), 5);
    ck_assert_ptr_ne(f, NULL);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_animated_transition)
{
   //this checks animation handing with the plain manager, there is no animation that will be played, but the flag should be preserved
   ck_assert_int_eq(efl_ui_spotlight_animated_transition_get(container), EINA_TRUE);
   efl_ui_spotlight_animated_transition_set(container, EINA_FALSE);
   ck_assert_int_eq(efl_ui_spotlight_manager_animated_transition_get(efl_ui_spotlight_manager_get(container)), EINA_FALSE);

   //now check with a real spotlight manager
   efl_ui_spotlight_manager_set(container, efl_new(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS));
   efl_ui_spotlight_animated_transition_set(container, EINA_TRUE);
   ck_assert_int_eq(efl_ui_spotlight_animated_transition_get(container), EINA_TRUE);
   ck_assert_int_eq(efl_ui_spotlight_manager_animated_transition_get(efl_ui_spotlight_manager_get(container)), EINA_TRUE);

   efl_ui_spotlight_animated_transition_set(container, EINA_FALSE);
   ck_assert_int_eq(efl_ui_spotlight_animated_transition_get(container), EINA_FALSE);
   ck_assert_int_eq(efl_ui_spotlight_manager_animated_transition_get(efl_ui_spotlight_manager_get(container)), EINA_FALSE);

   Eo *manager2 = efl_new(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS);
   Eina_Bool animated_transition_manager;
   efl_add(EFL_UI_SPOTLIGHT_CONTAINER_CLASS, win,
    efl_ui_spotlight_manager_set(efl_added, manager2),
    efl_ui_spotlight_animated_transition_set(efl_added, EINA_TRUE),
    animated_transition_manager = efl_ui_spotlight_manager_animated_transition_get(manager2));
   ck_assert_int_eq(animated_transition_manager, EINA_FALSE);
   ck_assert_int_eq(efl_ui_spotlight_manager_animated_transition_get(manager2), EINA_TRUE);
}
EFL_END_TEST

static void
_manager_del(void *data, const Efl_Event *ev EINA_UNUSED)
{
   *(Eina_Bool *)data = EINA_TRUE;
}

// Setting no manager ends the one that was set, and a plain one stands in.
EFL_START_TEST (efl_ui_spotlight_manager_unset)
{
   Eina_Bool gone = EINA_FALSE;
   Eo *manager = efl_new(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS);

   efl_event_callback_add(manager, EFL_EVENT_DEL, _manager_del, &gone);
   efl_ui_spotlight_manager_set(container, manager);
   ck_assert_ptr_eq(efl_ui_spotlight_manager_get(container), manager);
   ck_assert_int_eq(efl_ref_count(manager), 1);

   efl_ui_spotlight_manager_set(container, NULL);
   ck_assert(gone);
   ck_assert_ptr_eq(efl_ui_spotlight_manager_get(container), NULL);
   // (a manager stands in: the container still works)
   efl_ui_spotlight_animated_transition_set(container, EINA_FALSE);
   ck_assert_int_eq(efl_ui_spotlight_animated_transition_get(container), EINA_FALSE);
}
EFL_END_TEST

// A manager set again stays: it is not the one that is replaced, and not ended.
EFL_START_TEST (efl_ui_spotlight_manager_twice)
{
   Eina_Bool gone = EINA_FALSE;
   Eo *manager = efl_new(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS);

   efl_event_callback_add(manager, EFL_EVENT_DEL, _manager_del, &gone);
   efl_ui_spotlight_manager_set(container, manager);
   efl_ref(manager); // (a caller that gives it again, with the ref it takes to do so)
   efl_ui_spotlight_manager_set(container, manager);
   ck_assert(!gone);
   ck_assert_ptr_eq(efl_ui_spotlight_manager_get(container), manager);
   ck_assert_int_eq(efl_ref_count(manager), 1);
   // and it is the one in use: set to none, it is ended
   efl_ui_spotlight_manager_set(container, NULL);
   ck_assert(gone);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_min_max_sizing)
{
   Efl_Ui_Button *btn0, *btn1;
   Eina_Size2D min, size;

   btn0 = efl_add(WIDGET_CLASS, container);
   efl_gfx_hint_size_min_set(btn0, EINA_SIZE2D(20, 200));

   btn1 = efl_add(WIDGET_CLASS, container);
   efl_gfx_hint_size_min_set(btn1, EINA_SIZE2D(200, 20));

   efl_pack_end(container, btn0);
   efl_pack_end(container, btn1);
   min = efl_gfx_hint_size_restricted_min_get(container);
   ck_assert_int_eq(min.w, 200);
   ck_assert_int_eq(min.h, 200);

   efl_gfx_hint_size_min_set(btn0, EINA_SIZE2D(20, 300));
   efl_canvas_group_calculate(container);

   min = efl_gfx_hint_size_restricted_min_get(container);
   ck_assert_int_eq(min.w, 200);
   ck_assert_int_eq(min.h, 300);

   efl_gfx_hint_size_min_set(btn0, EINA_SIZE2D(20, 20));
   efl_canvas_group_calculate(container);

   min = efl_gfx_hint_size_restricted_min_get(container);
   ck_assert_int_eq(min.w, 200);
   ck_assert_int_eq(min.h, 20);

   efl_ui_spotlight_size_set(container, EINA_SIZE2D(2000, 2000));

   efl_gfx_entity_size_set(container, EINA_SIZE2D(200, 200));
   size = efl_gfx_entity_size_get(btn0);
   ck_assert_int_eq(size.w, 200);
   ck_assert_int_eq(size.h, 200);

}
EFL_END_TEST

static void
spotlight_setup()
{
   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC));

   container = efl_add(EFL_UI_SPOTLIGHT_CONTAINER_CLASS, win,
                       efl_content_set(win, efl_added));

   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
}

static void
spotlight_teardown()
{
   memset(&transition_calls, 0, sizeof(transition_calls));
   memset(&indicator_calls, 0, sizeof(indicator_calls));
}

// The manager and the indicator may be handed over in three ways: with a ref
// of their own (efl_new, efl_add_ref), or with only their parent's
// (efl_add(CLASS, container)). Each ends bound, held by the container and ended
// with it, without an error logged (the fixture fails on one).
static Eo *
_tracked_manager(int how, Eo *c)
{
   Eo *m;

   memset(&transition_calls, 0, sizeof(transition_calls));
   if (how == 0)
     m = efl_add(efl_ui_spotlight_manager_realized_class_get(), c,
                 efl_object_override(efl_added, &transition_tracker));
   else if (how == 1)
     m = efl_new(efl_ui_spotlight_manager_realized_class_get(),
                 efl_object_override(efl_added, &transition_tracker));
   else
     m = efl_add_ref(efl_ui_spotlight_manager_realized_class_get(), NULL,
                     efl_object_override(efl_added, &transition_tracker));
   return m;
}

EFL_START_TEST (efl_ui_spotlight_manager_ownership)
{
   int how;

   for (how = 0; how < 3; how++)
     {
        Eina_Bool gone = EINA_FALSE;
        Eo *c = efl_add(EFL_UI_SPOTLIGHT_CONTAINER_CLASS, win);
        Eo *m = _tracked_manager(how, c);

        efl_event_callback_add(m, EFL_EVENT_DEL, _manager_del, &gone);
        efl_ui_spotlight_manager_set(c, m);

        ck_assert(!gone);
        ck_assert_ptr_eq(efl_ui_spotlight_manager_get(c), m);
        ck_assert_ptr_eq(efl_parent_get(m), c);
        ck_assert_int_eq(efl_ref_count(m), 1);
        ck_assert_int_eq(transition_calls.spotlight.called, 1);
        ck_assert_ptr_eq(transition_calls.spotlight.spotlight, c);
        ck_assert_int_eq(efl_event_callback_count(m, EFL_UI_SPOTLIGHT_MANAGER_EVENT_POS_UPDATE), 1);

        efl_del(c);
        ck_assert(gone);
     }
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_indicator_ownership)
{
   int how;

   for (how = 0; how < 3; how++)
     {
        Eina_Bool gone = EINA_FALSE;
        Eo *c = efl_add(EFL_UI_SPOTLIGHT_CONTAINER_CLASS, win);
        Eo *i;

        memset(&indicator_calls, 0, sizeof(indicator_calls));
        if (how == 0)
          i = efl_add(efl_ui_spotlight_indicator_realized_class_get(), c,
                      efl_object_override(efl_added, &indicator_tracker));
        else if (how == 1)
          i = _create_indicator();
        else
          i = efl_add_ref(efl_ui_spotlight_indicator_realized_class_get(), NULL,
                          efl_object_override(efl_added, &indicator_tracker));
        efl_event_callback_add(i, EFL_EVENT_DEL, _manager_del, &gone);
        efl_ui_spotlight_indicator_set(c, i);

        ck_assert(!gone);
        ck_assert_ptr_eq(efl_ui_spotlight_indicator_get(c), i);
        ck_assert_ptr_eq(efl_parent_get(i), c);
        ck_assert_int_eq(efl_ref_count(i), 1);
        ck_assert_int_eq(indicator_calls.spotlight.called, 1);
        ck_assert_ptr_eq(indicator_calls.spotlight.spotlight, c);

        efl_del(c);
        ck_assert(gone);
     }
}
EFL_END_TEST

// Classes made of static methods only have no instance to be: efl_add() refuses
// to make one rather than hand back an object that crashes when it is used.
EFL_START_TEST(efl_ui_spotlight_util_is_abstract)
{
   EXPECT_ERROR_START;
   ck_assert_ptr_eq(efl_add(EFL_UI_SPOTLIGHT_UTIL_CLASS, win), NULL);
   ck_assert_ptr_eq(efl_add(EFL_UI_FOCUS_UTIL_CLASS, win), NULL);
   ck_assert_ptr_eq(efl_add(EFL_UI_ACTION_CONNECTOR_CLASS, win), NULL);
   ck_assert_ptr_eq(efl_add(EFL_UI_VIEW_FACTORY_CLASS, win), NULL);
   ck_assert_ptr_eq(efl_add(EFL_TEXT_MARKUP_UTIL_CLASS, win), NULL);
   EXPECT_ERROR_END;
}
EFL_END_TEST

static void
_count_transition(void *data, const Efl_Event *ev EINA_UNUSED)
{
   (*(int *)data)++;
}

// The first page pushed gets one transition, not one that is never ended.
EFL_START_TEST (efl_ui_spotlight_push_first)
{
   int starts = 0, ends = 0;
   Eo *a = efl_add(WIDGET_CLASS, win);

   efl_event_callback_add(container, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START,
                          _count_transition, &starts);
   efl_event_callback_add(container, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END,
                          _count_transition, &ends);
   efl_ui_spotlight_push(container, a);

   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(container), a);
   ck_assert_int_eq(starts, 1);
   ck_assert_int_eq(ends, 1);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_set_shown_again)
{
   int starts = 0, ends = 0;
   Eo *a = efl_add(WIDGET_CLASS, win);

   efl_ui_spotlight_push(container, a);
   efl_event_callback_add(container, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START,
                          _count_transition, &starts);
   efl_event_callback_add(container, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END,
                          _count_transition, &ends);
   efl_ui_spotlight_active_element_set(container, a);

   ck_assert_int_eq(starts, ends);
}
EFL_END_TEST

#define CK_ADDED_AT(w) \
   ck_assert_int_eq(transition_calls.content_add.index, efl_pack_index_get(container, w))

// Managers and indicators are told where a page really is.
EFL_START_TEST (efl_ui_spotlight_content_indexes)
{
   Eo *w[5];
   int i;

   efl_ui_spotlight_manager_set(container, _create_transition());
   for (i = 0; i < 5; i++)
     w[i] = efl_add(WIDGET_CLASS, win);

   efl_pack_at(container, w[0], 0);
   CK_ADDED_AT(w[0]);
   efl_pack_at(container, w[1], 0);
   CK_ADDED_AT(w[1]);
   efl_pack_at(container, w[2], 99);
   CK_ADDED_AT(w[2]);
   efl_pack_after(container, w[3], NULL);
   CK_ADDED_AT(w[3]);
   efl_pack_before(container, w[4], NULL);
   CK_ADDED_AT(w[4]);

   ck_assert_ptr_eq(efl_pack_unpack_at(container, -1), w[3]);
   ck_assert_int_eq(transition_calls.content_del.index, 4);
}
EFL_END_TEST

// A manager that takes over knows which page is shown.
EFL_START_TEST (efl_ui_spotlight_position_after_manager_replaced)
{
   efl_pack_end(container, efl_add(WIDGET_CLASS, win));
   efl_pack_end(container, efl_add(WIDGET_CLASS, win));
   efl_ui_spotlight_indicator_set(container, _create_indicator());
   efl_ui_spotlight_manager_set(container, efl_new(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS));
   efl_pack_end(container, efl_add(WIDGET_CLASS, win));

   ck_assert(EINA_DBL_EQ(indicator_calls.position_update.position, 0.0));
}
EFL_END_TEST

// A manager set after animated_transition was turned off is not animated.
EFL_START_TEST (efl_ui_spotlight_manager_set_not_animated)
{
   Eo *manager = efl_new(EFL_UI_SPOTLIGHT_SCROLL_MANAGER_CLASS);

   efl_ui_spotlight_animated_transition_set(container, EINA_FALSE);
   efl_ui_spotlight_manager_set(container, manager);

   ck_assert(!efl_ui_spotlight_animated_transition_get(container));
   ck_assert(!efl_ui_spotlight_manager_animated_transition_get(manager));
}
EFL_END_TEST

typedef struct {
   Eina_Bool done;
   Eina_Error error;
   Eo *page;
} Pop_Result;

static Eina_Value
_pop_cb(void *data, const Eina_Value v, const Eina_Future *dead_future EINA_UNUSED)
{
   Pop_Result *r = data;

   r->done = EINA_TRUE;
   if (v.type == EINA_VALUE_TYPE_ERROR)
     eina_value_get(&v, &r->error);
   else if (v.type == EINA_VALUE_TYPE_OBJECT)
     r->page = eina_value_object_get(&v);
   return EINA_VALUE_EMPTY;
}

static Eina_Future *
_pop(Eo *c, Eina_Bool del, Pop_Result *r)
{
   return eina_future_then(efl_ui_spotlight_pop(c, del), _pop_cb, r, NULL);
}

// An animated spotlight showing the last of the pages, once they are there.
static Eo *
_animated_spotlight(const Efl_Class *klass, Eo **pages, int count)
{
   Eo *stack = efl_add(klass, win);
   int i;

   efl_content_set(win, stack);
   for (i = 0; i < count; i++)
     {
        pages[i] = efl_add(WIDGET_CLASS, win);
        efl_ui_spotlight_push(stack, pages[i]);
        suite_main_loop_begin_for(0.8);
     }
   return stack;
}

static Eo *
_animated_stack(Eo **pages, int count)
{
   return _animated_spotlight(EFL_UI_STACK_CLASS, pages, count);
}

// A second pop finishes the one still in transition.
EFL_START_TEST (efl_ui_spotlight_pop_twice)
{
   Pop_Result first = { 0 }, second = { 0 };
   Eo *p[3];
   Eo *stack = _animated_stack(p, 3);

   _pop(stack, EINA_FALSE, &first);
   _pop(stack, EINA_FALSE, &second);
   suite_main_loop_begin_for(1.5);

   ck_assert(first.done);
   ck_assert_ptr_eq(first.page, p[2]);
   ck_assert(second.done);
   ck_assert_ptr_eq(second.page, p[1]);
   ck_assert_int_eq(efl_content_count(stack), 1);
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(stack), p[0]);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_pop_manager_replaced)
{
   Pop_Result res = { 0 };
   Eo *p[2];
   Eo *stack = _animated_stack(p, 2);

   _pop(stack, EINA_FALSE, &res);
   efl_ui_spotlight_manager_set(stack, NULL);
   suite_main_loop_begin_for(1.0);

   ck_assert(res.done);
   ck_assert_ptr_eq(res.page, p[1]);
   ck_assert_int_eq(efl_content_count(stack), 1);
}
EFL_END_TEST

// The pages go with the stack, so the pop cannot give one back.
EFL_START_TEST (efl_ui_spotlight_pop_stack_deleted)
{
   Pop_Result res = { 0 };
   Eo *p[2];
   Eo *stack = _animated_stack(p, 2);

   _pop(stack, EINA_FALSE, &res);
   efl_del(stack);
   suite_main_loop_begin_for(0.5);

   ck_assert(res.done);
   ck_assert_int_eq(res.error, ECANCELED);
}
EFL_END_TEST

// A future the caller gave up on does not stop the pop.
EFL_START_TEST (efl_ui_spotlight_pop_cancelled)
{
   Eina_Bool gone = EINA_FALSE;
   Pop_Result res = { 0 };
   Eo *p[2];
   Eo *stack = _animated_stack(p, 2);

   efl_event_callback_add(p[1], EFL_EVENT_DEL, _manager_del, &gone);
   eina_future_cancel(_pop(stack, EINA_TRUE, &res));
   suite_main_loop_begin_for(1.5);

   ck_assert_int_eq(res.error, ECANCELED);
   ck_assert(gone);
   ck_assert_int_eq(efl_content_count(stack), 1);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_pop_page_deleted)
{
   Pop_Result res = { 0 };
   Eo *p[2];
   Eo *stack = _animated_stack(p, 2);

   _pop(stack, EINA_FALSE, &res);
   efl_del(p[1]);
   suite_main_loop_begin_for(1.0);

   ck_assert(res.done);
   ck_assert_int_eq(res.error, 0);
   ck_assert_ptr_eq(res.page, NULL);
   ck_assert_int_eq(efl_content_count(stack), 1);
}
EFL_END_TEST

// The page a pop goes back to is deleted: the popped one is not its successor.
EFL_START_TEST (efl_ui_spotlight_pop_target_deleted)
{
   Pop_Result res = { 0 };
   Eo *p[2];
   Eo *stack = _animated_stack(p, 2);

   _pop(stack, EINA_FALSE, &res);
   efl_del(p[0]);
   suite_main_loop_begin_for(1.0);

   ck_assert(res.done);
   ck_assert_ptr_eq(res.page, p[1]);
   ck_assert_int_eq(efl_content_count(stack), 0);
   ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(stack), NULL);
}
EFL_END_TEST

static void
_replace_animating_manager(const Efl_Class *klass)
{
   Eo *p[2];
   int i;

   efl_ui_spotlight_manager_set(container, efl_new(klass));
   for (i = 0; i < 2; i++)
     {
        p[i] = efl_add(WIDGET_CLASS, win);
        efl_ui_spotlight_push(container, p[i]);
     }
   // the transition is running: it was only just asked for
   efl_ui_spotlight_manager_set(container, NULL);
   suite_main_loop_begin_for(0.8);

   ck_assert(efl_gfx_entity_visible_get(p[1]));
   ck_assert(!efl_gfx_entity_visible_get(p[0]));
}

// A manager replaced during a transition leaves nothing of its own running.
EFL_START_TEST (efl_ui_spotlight_scroll_manager_replaced)
{
   _replace_animating_manager(EFL_UI_SPOTLIGHT_SCROLL_MANAGER_CLASS);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_fade_manager_replaced)
{
   _replace_animating_manager(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS);
}
EFL_END_TEST

// The page popped off a Stack is not left on screen.
EFL_START_TEST (efl_ui_spotlight_popped_page_hidden)
{
   Eo *stack = efl_add(EFL_UI_STACK_CLASS, win);
   Eo *p[2];
   int i;

   efl_content_set(win, stack);
   for (i = 0; i < 2; i++)
     {
        p[i] = efl_add(WIDGET_CLASS, win);
        efl_ui_spotlight_push(stack, p[i]);
        suite_main_loop_begin_for(0.8);
     }
   efl_ui_spotlight_pop(stack, EINA_FALSE);
   suite_main_loop_begin_for(1.0);

   ck_assert_int_eq(efl_content_count(stack), 1);
   ck_assert(!efl_gfx_entity_visible_get(p[1]));
}
EFL_END_TEST

static void
_record_backward_frame(void *data, const Efl_Event *ev)
{
   double *frame = data, pos = *(double *)ev->info;

   // the scroll goes from the second page down to the first
   if (pos > frame[0]) frame[1] += 1;
   frame[0] = pos;
}

// No frame of a scroll goes back from the one before it.
EFL_START_TEST (efl_ui_spotlight_scroll_manager_frames)
{
   double frame[2] = { 1.0, 0.0 };
   int ends = 0;
   double start;
   Eo *a = efl_add(WIDGET_CLASS, win);
   int i;

   efl_ui_spotlight_push(container, a);
   efl_ui_spotlight_push(container, efl_add(WIDGET_CLASS, win));
   efl_ui_spotlight_manager_set(container, efl_new(EFL_UI_SPOTLIGHT_SCROLL_MANAGER_CLASS));
   efl_event_callback_add(container, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END,
                          _count_transition, &ends);
   efl_event_callback_add(efl_ui_spotlight_manager_get(container),
                          EFL_UI_SPOTLIGHT_MANAGER_EVENT_POS_UPDATE,
                          _record_backward_frame, frame);

   // in the past, so that the frames to come are not in the future
   start = ecore_time_get() - 1.0;
   ecore_loop_time_set(start);
   efl_ui_spotlight_active_element_set(container, a);
   // the 500 ms of the move but the last one, 25 microseconds at a time
   for (i = 1; i < 19960; i++)
     {
        ecore_loop_time_set(start + (i * 25e-6));
        efl_event_callback_call(container, EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK, NULL);
     }

   ck_assert_int_eq((int)frame[1], 0);
   ck_assert_int_eq(ends, 0);
}
EFL_END_TEST

#define FOR_ANIMATED_SPOTLIGHTS(k) \
   const Efl_Class *classes[] = { EFL_UI_STACK_CLASS, EFL_UI_PAGER_CLASS }; \
   for (int k = 0; k < 2; k++)

typedef struct {
   Pop_Result pops[4];
   int calls;
   int popped;
} Handler;

static void
_page_destructed(void *data, const Efl_Event *ev EINA_UNUSED)
{
   *(Eina_Bool *)data = EINA_TRUE;
}

static void
_manager_drop_cb(void *data, const Efl_Event *ev)
{
   Handler *h = data;

   h->calls++;
   efl_ui_spotlight_manager_set(ev->object, NULL);
}

static void
_pop_on_end_cb(void *data, const Efl_Event *ev)
{
   Handler *h = data;

   h->calls++;
   if (efl_content_count(ev->object) > 1)
     _pop(ev->object, EINA_FALSE, &h->pops[h->popped++]);
}

static void
_pop_once_on_end_cb(void *data, const Efl_Event *ev)
{
   Handler *h = data;

   if (h->popped) return;
   _pop(ev->object, EINA_FALSE, &h->pops[h->popped++]);
}

// The transition is over when its end is told: a handler can do what it likes.
EFL_START_TEST (efl_ui_spotlight_end_handler_replaces_manager)
{
   FOR_ANIMATED_SPOTLIGHTS(k)
     {
        Handler h = { 0 };
        Eo *p[3];
        Eo *c = _animated_spotlight(classes[k], p, 3);

        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _manager_drop_cb, &h);
        efl_ui_spotlight_active_element_set(c, p[0]);
        suite_main_loop_begin_for(1.5);

        ck_assert_int_ge(h.calls, 1);
        ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(c), p[0]);
        efl_del(c);
     }
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_end_handler_pops_all)
{
   FOR_ANIMATED_SPOTLIGHTS(k)
     {
        Handler h = { 0 };
        Pop_Result res = { 0 };
        Eo *p[3];
        Eo *c = _animated_spotlight(classes[k], p, 3);

        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _pop_on_end_cb, &h);
        _pop(c, EINA_FALSE, &res);
        suite_main_loop_begin_for(2.5);

        ck_assert_int_eq(efl_content_count(c), 1);
        ck_assert_int_eq(h.popped, 1);
        ck_assert(res.done);
        ck_assert_ptr_eq(res.page, p[2]);
        ck_assert(h.pops[0].done);
        ck_assert_ptr_eq(h.pops[0].page, p[1]);
        efl_del(c);
     }
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_end_handler_pops_once)
{
   FOR_ANIMATED_SPOTLIGHTS(k)
     {
        Handler h = { 0 };
        Eo *p[3];
        Eo *c = _animated_spotlight(classes[k], p, 3);

        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _pop_once_on_end_cb, &h);
        efl_ui_spotlight_active_element_set(c, p[1]);
        suite_main_loop_begin_for(2.5);

        ck_assert_int_eq(efl_content_count(c), 2);
        ck_assert(h.pops[0].done);
        ck_assert_ptr_eq(h.pops[0].page, p[1]);
        efl_del(c);
     }
}
EFL_END_TEST

// A handler popping when a caller's pop ends the transition loses neither.
EFL_START_TEST (efl_ui_spotlight_end_handler_pops_on_interruption)
{
   FOR_ANIMATED_SPOTLIGHTS(k)
     {
        Handler h = { 0 };
        Pop_Result res = { 0 };
        Eo *p[3];
        Eo *c = _animated_spotlight(classes[k], p, 3);

        efl_ui_spotlight_active_element_set(c, p[1]);
        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _pop_once_on_end_cb, &h);
        _pop(c, EINA_FALSE, &res);
        suite_main_loop_begin_for(2.5);

        ck_assert(h.pops[0].done);
        ck_assert(res.done);
        ck_assert_int_eq(efl_content_count(c), 1);
        efl_del(c);
     }
}
EFL_END_TEST

// Changing the pages ends the pop that runs, its indices would not hold.
EFL_START_TEST (efl_ui_spotlight_pop_pages_changed)
{
   FOR_ANIMATED_SPOTLIGHTS(k)
     for (int change = 0; change < 3; change++)
       {
          Pop_Result res = { 0 };
          Eo *p[3];
          Eo *c = _animated_spotlight(classes[k], p, 3);

          _pop(c, EINA_FALSE, &res);
          suite_main_loop_begin_for(0.1);
          if (change == 0) efl_pack_unpack(c, p[0]);
          else if (change == 1) efl_del(p[0]);
          else efl_pack_begin(c, efl_add(WIDGET_CLASS, win));
          suite_main_loop_begin_for(1.0);

          ck_assert(res.done);
          ck_assert_ptr_eq(res.page, p[2]);
          ck_assert_int_eq(efl_content_count(c), (change == 2) ? 3 : 1);
          ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(c), p[1]);
          efl_del(c);
       }
}
EFL_END_TEST

// The page popped with deletion outlives the call that takes it out.
EFL_START_TEST (efl_ui_spotlight_pop_delete_unpacked)
{
   for (int by_index = 0; by_index < 2; by_index++)
     {
        Pop_Result res = { 0 };
        Eina_Bool gone = EINA_FALSE;
        Eo *p[3];
        Eo *c = _animated_stack(p, 3);

        efl_event_callback_add(p[2], EFL_EVENT_DESTRUCT, _page_destructed, &gone);
        _pop(c, EINA_TRUE, &res);
        suite_main_loop_begin_for(0.1);
        if (by_index)
          ck_assert_ptr_eq(efl_pack_unpack_at(c, 2), p[2]);
        else
          ck_assert(efl_pack_unpack(c, p[2]));
        ck_assert(!gone);
        suite_main_loop_begin_for(0.5);

        ck_assert(gone);
        ck_assert(res.done);
        ck_assert_ptr_eq(res.page, NULL);
        ck_assert_int_eq(efl_content_count(c), 2);
        efl_del(c);
     }
}
EFL_END_TEST

typedef struct {
   int ends;
   int from, to;
} Ends;

static void
_record_end(void *data, const Efl_Event *ev)
{
   Efl_Ui_Spotlight_Transition_Event *te = ev->info;
   Ends *e = data;

   e->ends++;
   e->from = te->from;
   e->to = te->to;
}

// A page added behind the ones a switch moves between leaves it running.
EFL_START_TEST (efl_ui_spotlight_pack_during_switch)
{
   const double delays[] = { 0.0, 0.15 };

   FOR_ANIMATED_SPOTLIGHTS(k)
     {
        for (int d = 0; d < 2; d++)
          {
             Ends e = { 0 };
             Eo *p[3];
             Eo *c = _animated_spotlight(classes[k], p, 3);

             efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _record_end, &e);
             efl_ui_spotlight_active_element_set(c, p[0]);
             suite_main_loop_begin_for(delays[d]);
             efl_pack_end(c, efl_add(WIDGET_CLASS, win));
             suite_main_loop_begin_for(0.1);
             ck_assert_int_eq(e.ends, 0);

             suite_main_loop_begin_for(1.5);
             ck_assert_int_eq(e.ends, 1);
             ck_assert_int_eq(e.from, 2);
             ck_assert_int_eq(e.to, 0);
             efl_del(c);
          }
     }
}
EFL_END_TEST

// Pages coming and going before the ones a switch moves between move its
// indices, not where it goes.
EFL_START_TEST (efl_ui_spotlight_indices_during_switch)
{
   FOR_ANIMATED_SPOTLIGHTS(k)
     {
        for (int removal = 0; removal < 2; removal++)
          {
             Ends e = { 0 };
             Eo *p[3];
             Eo *c = _animated_spotlight(classes[k], p, 3);

             efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _record_end, &e);
             efl_ui_spotlight_active_element_set(c, p[1]);
             suite_main_loop_begin_for(0.1);
             if (removal)
               {
                  efl_pack_unpack(c, p[0]);
                  efl_del(p[0]);
               }
             else
               efl_pack_begin(c, efl_add(WIDGET_CLASS, win));
             suite_main_loop_begin_for(0.1);
             ck_assert_int_eq(e.ends, 0);

             suite_main_loop_begin_for(1.5);
             ck_assert_int_eq(e.ends, 1);
             ck_assert_int_eq(e.from, removal ? 1 : 3);
             ck_assert_int_eq(e.to, removal ? 0 : 2);
             ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(c), p[1]);
             ck_assert(efl_gfx_entity_visible_get(p[1]));
             efl_del(c);
          }
     }
}
EFL_END_TEST

// A pop that another one ends early leaves its page hidden too.
EFL_START_TEST (efl_ui_spotlight_popped_early_page_hidden)
{
   Pop_Result first = { 0 }, second = { 0 };
   Eo *p[3];
   Eo *stack = _animated_stack(p, 3);

   _pop(stack, EINA_FALSE, &first);
   suite_main_loop_begin_for(0.1);
   _pop(stack, EINA_FALSE, &second);

   ck_assert(!efl_gfx_entity_visible_get(p[2]));
   suite_main_loop_begin_for(1.5);
   ck_assert_ptr_eq(first.page, p[2]);
   ck_assert(!efl_gfx_entity_visible_get(p[1]));
   ck_assert(efl_gfx_entity_visible_get(p[0]));
}
EFL_END_TEST

static void
_delete_on_end_cb(void *data, const Efl_Event *ev)
{
   Handler *h = data;

   h->calls++;
   efl_del(ev->object);
}

EFL_START_TEST (efl_ui_spotlight_end_handler_deletes_on_pack)
{
   FOR_ANIMATED_SPOTLIGHTS(k)
     {
        Handler h = { 0 };
        Pop_Result res = { 0 };
        Eo *p[2];
        Eo *c = _animated_spotlight(classes[k], p, 2);
        Eo *extra = efl_add(WIDGET_CLASS, win);

        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _delete_on_end_cb, &h);
        _pop(c, EINA_FALSE, &res);

        ck_assert(!efl_pack_end(c, extra));
        ck_assert_int_eq(h.calls, 1);
        suite_main_loop_begin_for(0.5);
        ck_assert(res.done);
        ck_assert_ptr_eq(res.page, p[1]);
        efl_del(extra);
     }
}
EFL_END_TEST

// An animated spotlight of a known size, for a pointer to drag.
static Eo *
_sized_spotlight(const Efl_Class *klass, Eo **pages, int count)
{
   Eo *c = _animated_spotlight(klass, pages, count);

   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 200));
   suite_main_loop_begin_for(0.1);
   return c;
}

static int
_offset(Eo *c, Eo *page)
{
   return efl_gfx_entity_position_get(page).x - efl_gfx_entity_position_get(c).x;
}

// A drag follows the pointer whatever is packed while it lasts.
EFL_START_TEST (efl_ui_spotlight_pack_during_drag)
{
   for (int moved_first = 0; moved_first < 2; moved_first++)
     {
        Eo *p[3];
        Eo *c = _sized_spotlight(EFL_UI_PAGER_CLASS, p, 3);
        Evas *e = evas_object_evas_get(win);

        evas_event_feed_mouse_move(e, 100, 100, 1, NULL);
        evas_event_feed_mouse_down(e, 1, 0, 2, NULL);
        if (moved_first)
          {
             evas_event_feed_mouse_move(e, 160, 100, 3, NULL);
             ck_assert_int_le(abs(_offset(c, p[2]) - 60), 1);
          }
        efl_pack_end(c, efl_add(WIDGET_CLASS, win));
        evas_event_feed_mouse_move(e, 161, 100, 4, NULL);
        ck_assert_int_le(abs(_offset(c, p[2]) - 61), 1);
        evas_event_feed_mouse_up(e, 1, 0, 5, NULL);
        efl_del(c);
     }
}
EFL_END_TEST

// An indicator stays where the move is when a page comes, not where it ends.
EFL_START_TEST (efl_ui_spotlight_indicator_position_during_switch)
{
   Eo *p[3];
   Eo *c = _animated_stack(p, 3);
   double before;

   // the tracking indicator asks this one for its page
   container = c;
   efl_ui_spotlight_indicator_set(c, _create_indicator());
   efl_ui_spotlight_active_element_set(c, p[0]);
   suite_main_loop_begin_for(0.1);
   before = indicator_calls.position_update.position;
   ck_assert(before > 0.0);

   efl_pack_begin(c, efl_add(WIDGET_CLASS, win));
   ck_assert(EINA_DBL_EQ(indicator_calls.position_update.position, before + 1));
}
EFL_END_TEST

// A tap while the pages scroll settles on the page they go to.
EFL_START_TEST (efl_ui_spotlight_tap_during_scroll)
{
   Ends e = { 0 };
   int starts = 0;
   Eo *p[3];
   Eo *c = _sized_spotlight(EFL_UI_PAGER_CLASS, p, 3);
   Evas *evas = evas_object_evas_get(win);

   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START, _count_transition, &starts);
   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _record_end, &e);
   efl_ui_spotlight_active_element_set(c, p[1]);
   suite_main_loop_begin_for(0.15);
   evas_event_feed_mouse_move(evas, 100, 100, 1, NULL);
   evas_event_feed_mouse_down(evas, 1, 0, 2, NULL);
   evas_event_feed_mouse_up(evas, 1, 0, 3, NULL);
   suite_main_loop_begin_for(1.5);

   ck_assert_int_eq(starts, e.ends);
   ck_assert_int_eq(e.from, 1);
   ck_assert_int_eq(e.to, 1);
}
EFL_END_TEST

typedef struct {
   Efl_Ui_Spotlight_Transition_Event starts[4], ends[4];
   int started, ended;
} Moves;

static void
_record_move(void *data, const Efl_Event *ev)
{
   Moves *m = data;
   Efl_Ui_Spotlight_Transition_Event *te = ev->info;

   if (ev->desc == EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START)
     {
        ck_assert_int_lt(m->started, 4);
        m->starts[m->started++] = *te;
     }
   else
     {
        ck_assert_int_lt(m->ended, 4);
        m->ends[m->ended++] = *te;
     }
}

static void
_ck_move(const Efl_Ui_Spotlight_Transition_Event *ev, int from, int to)
{
   ck_assert_int_eq(ev->from, from);
   ck_assert_int_eq(ev->to, to);
}

// A switch made while the pages scroll goes on from where they are.
EFL_START_TEST (efl_ui_spotlight_switch_during_scroll)
{
   // the page shown first, then the two switched to, one during the other
   const int ways[][3] = { { 0, 1, 2 }, { 2, 0, 1 }, { 0, 1, 0 } };

   for (int w = 0; w < 3; w++)
     {
        Moves m = { 0 };
        Eo *p[3];
        Eo *c = _animated_spotlight(EFL_UI_PAGER_CLASS, p, 3);

        efl_ui_spotlight_active_element_set(c, p[ways[w][0]]);
        suite_main_loop_begin_for(0.8);
        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START, _record_move, &m);
        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _record_move, &m);
        efl_ui_spotlight_active_element_set(c, p[ways[w][1]]);
        suite_main_loop_begin_for(0.25);
        efl_ui_spotlight_active_element_set(c, p[ways[w][2]]);
        suite_main_loop_begin_for(0.05);
        ck_assert_int_eq(m.ended, 1);
        suite_main_loop_begin_for(1.5);

        ck_assert_int_eq(m.started, 2);
        ck_assert_int_eq(m.ended, 2);
        _ck_move(&m.starts[1], ways[w][1], ways[w][2]);
        _ck_move(&m.ends[1], ways[w][1], ways[w][2]);
        efl_del(c);
     }
}
EFL_END_TEST

// The page a cut short scroll was leaving can go.
EFL_START_TEST (efl_ui_spotlight_unpack_behind_switch_during_scroll)
{
   Moves m = { 0 };
   Eo *p[3];
   Eo *c = _animated_spotlight(EFL_UI_PAGER_CLASS, p, 3);

   efl_ui_spotlight_active_element_set(c, p[0]);
   suite_main_loop_begin_for(0.8);
   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START, _record_move, &m);
   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _record_move, &m);
   efl_ui_spotlight_active_element_set(c, p[1]);
   suite_main_loop_begin_for(0.25);
   efl_ui_spotlight_active_element_set(c, p[2]);
   efl_pack_unpack(c, p[0]);
   efl_del(p[0]);
   suite_main_loop_begin_for(0.05);
   ck_assert_int_eq(m.ended, 1);
   suite_main_loop_begin_for(1.5);

   ck_assert_int_eq(m.started, 2);
   ck_assert_int_eq(m.ended, 2);
   _ck_move(&m.ends[1], 0, 1);
}
EFL_END_TEST

// A page popped while the pages scroll stays until they are there.
EFL_START_TEST (efl_ui_spotlight_pop_during_scroll)
{
   Moves m = { 0 };
   Pop_Result res = { 0 };
   Eo *p[3];
   Eo *c = _animated_spotlight(EFL_UI_PAGER_CLASS, p, 3);

   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START, _record_move, &m);
   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _record_move, &m);
   efl_ui_spotlight_active_element_set(c, p[1]);
   suite_main_loop_begin_for(0.25);
   _pop(c, EINA_FALSE, &res);
   suite_main_loop_begin_for(0.05);
   ck_assert_int_eq(efl_content_count(c), 3);
   ck_assert(!res.done);
   suite_main_loop_begin_for(1.5);

   ck_assert(res.done);
   ck_assert_ptr_eq(res.page, p[1]);
   ck_assert_int_eq(efl_content_count(c), 2);
   ck_assert_int_eq(m.started, 2);
   ck_assert_int_eq(m.ended, 2);
   _ck_move(&m.ends[1], 1, 0);
}
EFL_END_TEST

typedef struct {
   int starts, ends;
} Count;

static void
_count_move(void *data, const Efl_Event *ev)
{
   Count *n = data;

   if (ev->desc == EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START) n->starts++;
   else n->ends++;
}

static void
_watch_moves(Eo *c, Count *n)
{
   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START, _count_move, n);
   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _count_move, n);
}

// A scroll that already is where it has to go ends its move.
EFL_START_TEST (efl_ui_spotlight_push_and_pop_at_once)
{
   Count n = { 0 };
   Pop_Result res = { 0 };
   Eo *p[2];
   Eo *c = _animated_spotlight(EFL_UI_PAGER_CLASS, p, 2);

   _watch_moves(c, &n);
   efl_ui_spotlight_push(c, efl_add(WIDGET_CLASS, win));
   _pop(c, EINA_FALSE, &res);
   suite_main_loop_begin_for(1.5);

   ck_assert(res.done);
   ck_assert_int_eq(efl_content_count(c), 2);
   ck_assert_int_eq(n.starts, n.ends);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_switch_and_back_at_once)
{
   Count n = { 0 };
   Eo *p[3];
   Eo *c = _animated_spotlight(EFL_UI_PAGER_CLASS, p, 3);

   _watch_moves(c, &n);
   efl_ui_spotlight_active_element_set(c, p[1]);
   efl_ui_spotlight_active_element_set(c, p[2]);
   suite_main_loop_begin_for(1.5);

   ck_assert_int_eq(n.starts, 2);
   ck_assert_int_eq(n.ends, 2);
}
EFL_END_TEST

// Drags the last page back to the one before it, or away and back again.
EFL_START_TEST (efl_ui_spotlight_drag_released_on_a_page)
{
   enum { FULL_WIDTH, FULL_WIDTH_POP, AWAY_AND_BACK };

   for (int way = FULL_WIDTH; way <= AWAY_AND_BACK; way++)
     {
        Count n = { 0 };
        Pop_Result res = { 0 };
        Eo *p[3];
        Eo *c = _sized_spotlight(EFL_UI_PAGER_CLASS, p, 3);
        Evas *e = evas_object_evas_get(win);
        int w = efl_gfx_entity_size_get(c).w;

        _watch_moves(c, &n);
        evas_event_feed_mouse_move(e, 20, 100, 1, NULL);
        evas_event_feed_mouse_down(e, 1, 0, 2, NULL);
        evas_event_feed_mouse_move(e, 80, 100, 3, NULL);
        suite_main_loop_begin_for(0.1);
        evas_event_feed_mouse_move(e, (way == AWAY_AND_BACK) ? 20 : 20 + w, 100, 4, NULL);
        suite_main_loop_begin_for(0.1);
        if (way == FULL_WIDTH_POP) _pop(c, EINA_FALSE, &res);
        evas_event_feed_mouse_up(e, 1, 0, 5, NULL);
        suite_main_loop_begin_for(1.5);

        ck_assert_int_eq(n.starts, n.ends);
        if (way == FULL_WIDTH_POP)
          {
             ck_assert(res.done);
             ck_assert_int_eq(efl_content_count(c), 2);
          }
        efl_del(c);
     }
}
EFL_END_TEST

// A page an earlier switch was leaving tells nothing about the next one.
EFL_START_TEST (efl_ui_spotlight_quick_switches)
{
   const double gaps[] = { 0.09, 0.18 };

   for (int g = 0; g < 2; g++)
     {
        Count n = { 0 };
        Eo *p[3];
        Eo *c = _animated_stack(p, 3);

        _watch_moves(c, &n);
        efl_ui_spotlight_active_element_set(c, p[0]);
        suite_main_loop_begin_for(gaps[g]);
        efl_ui_spotlight_active_element_set(c, p[1]);
        suite_main_loop_begin_for(gaps[g]);
        efl_ui_spotlight_active_element_set(c, p[0]);
        suite_main_loop_begin_for(1.5);

        ck_assert_int_eq(n.starts, 3);
        ck_assert_int_eq(n.ends, 3);
        efl_del(c);
     }
}
EFL_END_TEST

static void
_watch_ends(Eo *c, int *starts, Ends *e)
{
   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START, _count_transition, starts);
   efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END, _record_end, e);
}

// A drag released on the page a pop is taking out comes to rest.
EFL_START_TEST (efl_ui_spotlight_drag_to_popped_page)
{
   Pop_Result res = { 0 };
   Ends e = { 0 };
   int starts = 0;
   Eo *p[3];
   Eo *c = _sized_spotlight(EFL_UI_PAGER_CLASS, p, 3);
   Evas *evas = evas_object_evas_get(win);
   int w = efl_gfx_entity_size_get(c).w;

   _watch_ends(c, &starts, &e);
   _pop(c, EINA_FALSE, &res);
   suite_main_loop_begin_for(0.1);
   evas_event_feed_mouse_move(evas, 190, 100, 1, NULL);
   evas_event_feed_mouse_down(evas, 1, 0, 2, NULL);
   evas_event_feed_mouse_move(evas, 100, 100, 3, NULL);
   evas_event_feed_mouse_move(evas, 190 - ((w * 7) / 10), 100, 4, NULL);
   evas_event_feed_mouse_up(evas, 1, 0, 5, NULL);
   suite_main_loop_begin_for(1.0);

   ck_assert(res.done);
   ck_assert_int_eq(efl_content_count(c), 2);
   ck_assert_int_eq(starts, e.ends);
   ck_assert_int_le(abs(_offset(c, p[1])), 1);
   // no button is held
   evas_event_feed_mouse_move(evas, 60, 100, 6, NULL);
   ck_assert_int_le(abs(_offset(c, p[1])), 1);
}
EFL_END_TEST

// Setting the page a pop is taking out leaves the pop's page shown.
EFL_START_TEST (efl_ui_spotlight_set_popped_page)
{
   FOR_ANIMATED_SPOTLIGHTS(k)
     {
        Pop_Result res = { 0 };
        Ends e = { 0 };
        int starts = 0;
        Eo *p[3];
        Eo *c = _animated_spotlight(classes[k], p, 3);

        _watch_ends(c, &starts, &e);
        _pop(c, EINA_FALSE, &res);
        suite_main_loop_begin_for(0.1);
        efl_ui_spotlight_active_element_set(c, p[2]);
        suite_main_loop_begin_for(0.8);

        ck_assert(res.done);
        ck_assert_int_eq(efl_content_count(c), 2);
        ck_assert_ptr_eq(efl_ui_spotlight_active_element_get(c), p[1]);
        ck_assert_int_eq(starts, e.ends);
        efl_del(c);
     }
}
EFL_END_TEST

// Setting the page a pop goes to, mid way, ends the new transition too.
EFL_START_TEST (efl_ui_spotlight_set_pop_destination)
{
   Pop_Result res = { 0 };
   Ends e = { 0 };
   int starts = 0;
   Eo *p[3];
   Eo *c = _animated_stack(p, 3);

   _watch_ends(c, &starts, &e);
   _pop(c, EINA_FALSE, &res);
   suite_main_loop_begin_for(0.1);
   efl_ui_spotlight_active_element_set(c, p[1]);
   suite_main_loop_begin_for(0.8);

   ck_assert(res.done);
   ck_assert_int_eq(starts, e.ends);
}
EFL_END_TEST

// What a manager tells while a pop takes its page out is not lost on it.
EFL_START_TEST (efl_ui_spotlight_set_shown_after_plain_pop)
{
   Pop_Result res = { 0 };
   Ends e = { 0 };
   int starts = 0;
   Eo *c = efl_add(EFL_UI_SPOTLIGHT_CONTAINER_CLASS, win);
   Eo *p[2];

   efl_content_set(win, c);
   for (int i = 0; i < 2; i++)
     {
        p[i] = efl_add(WIDGET_CLASS, win);
        efl_pack_end(c, p[i]);
     }
   suite_main_loop_begin_for(0.05);
   _watch_ends(c, &starts, &e);
   _pop(c, EINA_FALSE, &res);
   suite_main_loop_begin_for(0.1);
   efl_ui_spotlight_active_element_set(c, p[1]);
   suite_main_loop_begin_for(0.1);

   ck_assert(res.done);
   ck_assert_int_eq(starts, e.ends);
}
EFL_END_TEST

static void
_pop_twice_on_end_cb(void *data, const Efl_Event *ev)
{
   Handler *h = data;

   if (h->popped < 2)
     _pop(ev->object, EINA_FALSE, &h->pops[h->popped++]);
}

// An animated spotlight of four pages showing one of them, without the wait.
static Eo *
_four_page_spotlight(const Efl_Class *klass, Eo **pages, int shown)
{
   Eo *c = efl_add(klass, win);
   int i;

   efl_content_set(win, c);
   efl_ui_spotlight_animated_transition_set(c, EINA_FALSE);
   for (i = 0; i < 4; i++)
     {
        pages[i] = efl_add(WIDGET_CLASS, win);
        efl_pack_end(c, pages[i]);
     }
   efl_ui_spotlight_active_element_set(c, pages[shown]);
   suite_main_loop_begin_for(0.05);
   efl_ui_spotlight_animated_transition_set(c, EINA_TRUE);
   suite_main_loop_begin_for(0.05);
   return c;
}

// A scroll goes on from where a page that left has moved it to.
EFL_START_TEST (efl_ui_spotlight_push_after_unpack_between)
{
   const double delays[] = { 0.15, 0.25, 0.4 };

   for (int d = 0; d < 3; d++)
     {
        Ends e = { 0 };
        int starts = 0;
        Eo *p[4];
        Eo *c = _four_page_spotlight(EFL_UI_PAGER_CLASS, p, 0);

        _watch_ends(c, &starts, &e);
        efl_ui_spotlight_active_element_set(c, p[2]);
        suite_main_loop_begin_for(delays[d]);
        efl_pack_unpack(c, p[1]);
        efl_ui_spotlight_push(c, efl_add(WIDGET_CLASS, win));
        suite_main_loop_begin_for(1.0);

        ck_assert_int_eq(starts, e.ends);
        efl_del(c);
        efl_del(p[1]);
     }
}
EFL_END_TEST

// A scroll goes on from where a page that came has moved it to.
EFL_START_TEST (efl_ui_spotlight_pop_after_pack_between)
{
   const double delays[] = { 0.15, 0.25, 0.4 };

   for (int d = 0; d < 3; d++)
     {
        Pop_Result res = { 0 };
        Ends e = { 0 };
        int starts = 0;
        Eo *p[4];
        Eo *c = _four_page_spotlight(EFL_UI_PAGER_CLASS, p, 3);

        _watch_ends(c, &starts, &e);
        efl_ui_spotlight_active_element_set(c, p[1]);
        suite_main_loop_begin_for(delays[d]);
        efl_pack_at(c, efl_add(WIDGET_CLASS, win), 2);
        _pop(c, EINA_FALSE, &res);
        suite_main_loop_begin_for(0.05);
        ck_assert(!res.done);
        suite_main_loop_begin_for(1.0);

        ck_assert(res.done);
        ck_assert_int_eq(starts, e.ends);
        efl_del(c);
     }
}
EFL_END_TEST

// Two pops asked for while the page shown is being unpacked both settle.
EFL_START_TEST (efl_ui_spotlight_end_handler_pops_during_unpack)
{
   for (int shown = 0; shown < 4; shown++)
     {
        Handler h = { 0 };
        Eo *p[4];
        Eo *c = _four_page_spotlight(EFL_UI_SPOTLIGHT_CONTAINER_CLASS, p, shown);

        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END,
                               _pop_twice_on_end_cb, &h);
        efl_pack_unpack(c, p[shown]);
        suite_main_loop_begin_for(0.3);

        ck_assert_int_eq(h.popped, 2);
        ck_assert(h.pops[0].done);
        ck_assert(h.pops[1].done);
        efl_del(c);
        efl_del(p[shown]);
     }
}
EFL_END_TEST

// Such a pop has no page to take out, and says so.
EFL_START_TEST (efl_ui_spotlight_pop_during_unpack_rejected)
{
   for (int shown = 0; shown < 3; shown++)
     {
        Handler h = { 0 };
        Eo *p[4];
        Eo *c = _four_page_spotlight(EFL_UI_PAGER_CLASS, p, shown);

        efl_event_callback_add(c, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END,
                               _pop_once_on_end_cb, &h);
        efl_pack_unpack(c, p[shown]);
        suite_main_loop_begin_for(1.0);

        ck_assert(h.pops[0].done);
        ck_assert_int_eq(h.pops[0].error, ECANCELED);
        efl_del(c);
        efl_del(p[shown]);
     }
}
EFL_END_TEST

// Clearing deletes the page being popped as it does the others.
EFL_START_TEST (efl_ui_spotlight_pop_cleared)
{
   Pop_Result res = { 0 };
   Eina_Bool gone = EINA_FALSE;
   Eo *p[3];
   Eo *c = _animated_stack(p, 3);

   efl_event_callback_add(p[2], EFL_EVENT_DESTRUCT, _page_destructed, &gone);
   _pop(c, EINA_FALSE, &res);
   suite_main_loop_begin_for(0.1);
   efl_pack_clear(c);
   suite_main_loop_begin_for(0.5);

   ck_assert(gone);
   ck_assert(res.done);
   ck_assert_ptr_eq(res.page, NULL);
}
EFL_END_TEST

// Without animation the pages left are hidden and the transitions end.
EFL_START_TEST (efl_ui_spotlight_stack_not_animated)
{
   Pop_Result res = { 0 };
   int starts = 0, ends = 0;
   Eo *p[3];
   int i;
   Eo *stack = efl_add(EFL_UI_STACK_CLASS, win);

   efl_content_set(win, stack);
   efl_ui_spotlight_animated_transition_set(stack, EINA_FALSE);
   efl_event_callback_add(stack, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_START,
                          _count_transition, &starts);
   efl_event_callback_add(stack, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END,
                          _count_transition, &ends);
   for (i = 0; i < 3; i++)
     {
        p[i] = efl_add(WIDGET_CLASS, win);
        efl_ui_spotlight_push(stack, p[i]);
     }
   ck_assert(!efl_gfx_entity_visible_get(p[0]));
   ck_assert(!efl_gfx_entity_visible_get(p[1]));
   ck_assert(efl_gfx_entity_visible_get(p[2]));
   ck_assert_int_eq(starts, ends);

   _pop(stack, EINA_FALSE, &res);
   suite_main_loop_begin_for(0.2);
   ck_assert(res.done);
   ck_assert_ptr_eq(res.page, p[2]);
   ck_assert_int_eq(efl_content_count(stack), 2);
   ck_assert(efl_gfx_entity_visible_get(p[1]));
   ck_assert_int_eq(starts, ends);
}
EFL_END_TEST

// Turning the animation off ends the transition that is running.
EFL_START_TEST (efl_ui_spotlight_animation_turned_off)
{
   static const Efl_Class *klasses[2];
   int k;

   klasses[0] = EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS;
   klasses[1] = EFL_UI_SPOTLIGHT_SCROLL_MANAGER_CLASS;
   for (k = 0; k < 2; k++)
     {
        Pop_Result res = { 0 };
        Eo *p[2];
        Eo *stack = _animated_stack(p, 2);

        efl_ui_spotlight_manager_set(stack, efl_new(klasses[k]));
        _pop(stack, EINA_FALSE, &res);
        efl_ui_spotlight_animated_transition_set(stack, EINA_FALSE);
        // far sooner than the animation would end
        suite_main_loop_begin_for(0.01);

        ck_assert(res.done);
        ck_assert_int_eq(efl_content_count(stack), 1);
        ck_assert(efl_gfx_entity_visible_get(p[0]));
        efl_del(stack);
     }
}
EFL_END_TEST

// An Animation_Manager with no animation set switches at once.
EFL_START_TEST (efl_ui_spotlight_animation_manager_without_animation)
{
   Pop_Result res = { 0 };
   Eo *p[2];
   int i;
   Eo *manager = efl_new(EFL_UI_SPOTLIGHT_ANIMATION_MANAGER_CLASS);

   ck_assert_ptr_ne(manager, NULL);
   efl_ui_spotlight_manager_animation_jump_setup_set(manager, NULL, NULL);
   efl_ui_spotlight_manager_animation_push_setup_set(manager, NULL, NULL);
   efl_ui_spotlight_manager_animation_pop_setup_set(manager, NULL, NULL);
   efl_ui_spotlight_manager_set(container, manager);
   for (i = 0; i < 2; i++)
     {
        p[i] = efl_add(WIDGET_CLASS, win);
        efl_ui_spotlight_push(container, p[i]);
     }
   ck_assert(!efl_gfx_entity_visible_get(p[0]));
   ck_assert(efl_gfx_entity_visible_get(p[1]));
   _pop(container, EINA_FALSE, &res);
   suite_main_loop_begin_for(0.2);
   ck_assert(res.done);
   ck_assert_ptr_eq(res.page, p[1]);
}
EFL_END_TEST

// Both are told, with no container, that the container lets go of them.
EFL_START_TEST (efl_ui_spotlight_unbind)
{
   efl_ui_spotlight_manager_set(container, _create_transition());
   efl_ui_spotlight_indicator_set(container, _create_indicator());
   transition_calls.spotlight.called = 0;
   indicator_calls.spotlight.called = 0;

   efl_ui_spotlight_manager_set(container, NULL);
   ck_assert_int_eq(transition_calls.spotlight.called, 1);
   ck_assert_ptr_eq(transition_calls.spotlight.spotlight, NULL);

   efl_ui_spotlight_indicator_set(container, NULL);
   ck_assert_int_eq(indicator_calls.spotlight.called, 1);
   ck_assert_ptr_eq(indicator_calls.spotlight.spotlight, NULL);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_icon_indicator_container_deleted)
{
   Eo *c = efl_add(EFL_UI_SPOTLIGHT_CONTAINER_CLASS, win);

   efl_ui_spotlight_indicator_set(c, efl_new(EFL_UI_SPOTLIGHT_ICON_INDICATOR_CLASS));
   efl_pack_end(c, efl_add(WIDGET_CLASS, win));
   efl_del(c);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_spotlight_icon_indicator_replaced)
{
   int before = efl_event_callback_count(container, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED);

   efl_ui_spotlight_indicator_set(container, efl_new(EFL_UI_SPOTLIGHT_ICON_INDICATOR_CLASS));
   efl_pack_end(container, efl_add(WIDGET_CLASS, win));
   efl_ui_spotlight_indicator_set(container, NULL);
   // it no longer listens to the container it has left
   ck_assert_int_eq(efl_event_callback_count(container, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED), before);
}
EFL_END_TEST

static void
_destructed(void *data, const Efl_Event *ev EINA_UNUSED)
{
   *(Eina_Bool *)data = EINA_TRUE;
}

// The animations a manager holds go when it does.
EFL_START_TEST (efl_ui_spotlight_animation_manager_releases)
{
   Eina_Bool gone = EINA_FALSE;
   Eo *manager = efl_new(EFL_UI_SPOTLIGHT_FADE_MANAGER_CLASS);
   Eina_Iterator *it = efl_children_iterator_new(manager);
   Eo *animation = NULL;

   ck_assert(eina_iterator_next(it, (void **)&animation));
   eina_iterator_free(it);
   efl_event_callback_add(animation, EFL_EVENT_DESTRUCT, _destructed, &gone);

   efl_ui_spotlight_manager_set(container, manager);
   efl_ui_spotlight_manager_set(container, NULL);
   ck_assert(gone);
}
EFL_END_TEST

void efl_ui_test_spotlight(TCase *tc)
{
   tcase_add_checked_fixture(tc, fail_on_errors_setup, fail_on_errors_teardown);
   tcase_add_checked_fixture(tc, spotlight_setup, spotlight_teardown);
   tcase_add_test(tc, efl_ui_spotlight_init);
   tcase_add_test(tc, efl_ui_spotlight_active_index);
   tcase_add_test(tc, efl_ui_smart_transition_calls);
   tcase_add_test(tc, efl_ui_smart_transition_calls_no_animation);
   tcase_add_test(tc, efl_ui_smart_transition_lifetime);
   tcase_add_test(tc, efl_ui_smart_indicator_calls);
   tcase_add_test(tc, efl_ui_smart_indicator_transition_calls);
   tcase_add_test(tc, efl_ui_spotlight_manager_start_end);
   tcase_add_test(tc, efl_ui_spotlight_test_push1);
   tcase_add_test(tc, efl_ui_spotlight_test_push2);
   tcase_add_test(tc, efl_ui_spotlight_test_pop1);
   tcase_add_test(tc, efl_ui_spotlight_test_pop2);
   tcase_add_test(tc, efl_ui_spotlight_test_pop3);
   tcase_add_test(tc, efl_ui_spotlight_animated_transition);
   tcase_add_test(tc, efl_ui_spotlight_manager_unset);
   tcase_add_test(tc, efl_ui_spotlight_manager_twice);
   tcase_add_test(tc, efl_ui_spotlight_min_max_sizing);
   tcase_add_test(tc, efl_ui_spotlight_manager_ownership);
   tcase_add_test(tc, efl_ui_spotlight_indicator_ownership);
   tcase_add_test(tc, efl_ui_spotlight_util_is_abstract);
   tcase_add_test(tc, efl_ui_spotlight_push_first);
   tcase_add_test(tc, efl_ui_spotlight_content_indexes);
   tcase_add_test(tc, efl_ui_spotlight_position_after_manager_replaced);
   tcase_add_test(tc, efl_ui_spotlight_manager_set_not_animated);
   tcase_add_test(tc, efl_ui_spotlight_set_shown_again);
   tcase_add_test(tc, efl_ui_spotlight_pop_twice);
   tcase_add_test(tc, efl_ui_spotlight_pop_manager_replaced);
   tcase_add_test(tc, efl_ui_spotlight_pop_stack_deleted);
   tcase_add_test(tc, efl_ui_spotlight_pop_cancelled);
   tcase_add_test(tc, efl_ui_spotlight_pop_page_deleted);
   tcase_add_test(tc, efl_ui_spotlight_pop_target_deleted);
   tcase_add_test(tc, efl_ui_spotlight_scroll_manager_replaced);
   tcase_add_test(tc, efl_ui_spotlight_fade_manager_replaced);
   tcase_add_test(tc, efl_ui_spotlight_popped_page_hidden);
   tcase_add_test(tc, efl_ui_spotlight_scroll_manager_frames);
   tcase_add_test(tc, efl_ui_spotlight_pop_pages_changed);
   tcase_add_test(tc, efl_ui_spotlight_pack_during_switch);
   tcase_add_test(tc, efl_ui_spotlight_indices_during_switch);
   tcase_add_test(tc, efl_ui_spotlight_switch_during_scroll);
   tcase_add_test(tc, efl_ui_spotlight_drag_to_popped_page);
   tcase_add_test(tc, efl_ui_spotlight_set_popped_page);
   tcase_add_test(tc, efl_ui_spotlight_set_pop_destination);
   tcase_add_test(tc, efl_ui_spotlight_set_shown_after_plain_pop);
   tcase_add_test(tc, efl_ui_spotlight_pop_cleared);
   tcase_add_test(tc, efl_ui_spotlight_stack_not_animated);
   tcase_add_test(tc, efl_ui_spotlight_animation_turned_off);
   tcase_add_test(tc, efl_ui_spotlight_animation_manager_without_animation);
   tcase_add_test(tc, efl_ui_spotlight_unbind);
   tcase_add_test(tc, efl_ui_spotlight_icon_indicator_container_deleted);
   tcase_add_test(tc, efl_ui_spotlight_icon_indicator_replaced);
   tcase_add_test(tc, efl_ui_spotlight_animation_manager_releases);
}

void efl_ui_test_spotlight_moves(TCase *tc)
{
   tcase_add_checked_fixture(tc, fail_on_errors_setup, fail_on_errors_teardown);
   tcase_add_checked_fixture(tc, spotlight_setup, spotlight_teardown);
   tcase_add_test(tc, efl_ui_spotlight_end_handler_replaces_manager);
   tcase_add_test(tc, efl_ui_spotlight_end_handler_pops_all);
   tcase_add_test(tc, efl_ui_spotlight_end_handler_pops_once);
   tcase_add_test(tc, efl_ui_spotlight_end_handler_pops_on_interruption);
   tcase_add_test(tc, efl_ui_spotlight_pop_delete_unpacked);
   tcase_add_test(tc, efl_ui_spotlight_popped_early_page_hidden);
   tcase_add_test(tc, efl_ui_spotlight_end_handler_deletes_on_pack);
   tcase_add_test(tc, efl_ui_spotlight_pack_during_drag);
   tcase_add_test(tc, efl_ui_spotlight_indicator_position_during_switch);
   tcase_add_test(tc, efl_ui_spotlight_tap_during_scroll);
   tcase_add_test(tc, efl_ui_spotlight_unpack_behind_switch_during_scroll);
   tcase_add_test(tc, efl_ui_spotlight_pop_during_scroll);
   tcase_add_test(tc, efl_ui_spotlight_push_and_pop_at_once);
   tcase_add_test(tc, efl_ui_spotlight_switch_and_back_at_once);
   tcase_add_test(tc, efl_ui_spotlight_drag_released_on_a_page);
   tcase_add_test(tc, efl_ui_spotlight_quick_switches);
   tcase_add_test(tc, efl_ui_spotlight_push_after_unpack_between);
   tcase_add_test(tc, efl_ui_spotlight_pop_after_pack_between);
   tcase_add_test(tc, efl_ui_spotlight_end_handler_pops_during_unpack);
   tcase_add_test(tc, efl_ui_spotlight_pop_during_unpack_rejected);
}
