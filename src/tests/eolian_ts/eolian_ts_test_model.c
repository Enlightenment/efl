#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#include <Eina.h>
#include <Eolian.h>

#include "eolian_ts_suite.h"
#include "../../bin/eolian_ts/model.h"

static Eolian_State *_state = NULL;
static Et_Model *_model = NULL;

static void
_state_get(void)
{
   if (_state) return;
   _state = eolian_state_new();
   fail_if(!_state);
   fail_if(!eolian_state_directory_add(_state, EO_SRC_DIR));
   fail_if(!eolian_state_all_eot_files_parse(_state));
   fail_if(!eolian_state_all_eo_files_parse(_state));
   fail_if(!eolian_state_check(_state));
}

static const Et_Model *
_model_get(void)
{
   if (_model) return _model;
   _state_get();
   _model = et_model_build(_state, NULL);
   fail_if(!_model);
   return _model;
}

void
eolian_ts_model_cleanup(void)
{
   if (_model) et_model_free(_model);
   _model = NULL;
   if (_state) eolian_state_free(_state);
   _state = NULL;
}

static const Et_Class *
_cls(const char *tag)
{
   const Et_Class *c = et_model_class_by_tag(_model_get(), tag);
   fail_if(!c);
   return c;
}

static const Et_Prop *
_prop(const char *tag, const char *key)
{
   const Et_Prop *p = eina_hash_find(_cls(tag)->props, key);
   fail_if(!p);
   return p;
}

static const Et_Event *
_event(const char *tag, const char *key)
{
   const Et_Event *e = eina_hash_find(_cls(tag)->events, key);
   fail_if(!e);
   return e;
}

EFL_START_TEST(eolian_ts_element_set)
{
   const Et_Model *m = _model_get();
   const Et_Class *c;
   Eina_List *l;
   const char *want[] = { "win", "box", "button", "slider", "textbox", "check", "spin-button" };
   unsigned int i;

   fail_if(eina_list_count(m->classes) < 30);
   for (i = 0; i < sizeof(want) / sizeof(want[0]); i++)
     {
        fail_if(!et_model_class_by_tag(m, want[i]));
     }
   EINA_LIST_FOREACH(m->classes, l, c)
     fail_if(strstr(c->tag, "part") != NULL);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_slider_props)
{
   const Et_Prop *p;
   const Et_Type *t;

   p = _prop("slider", "rangeValue");
   fail_if(eina_list_count(p->values) != 1);
   t = eina_list_data_get(p->values);
   fail_if(t->kind != ET_NUMBER);
   fail_if(!p->can_set);
   ck_assert_str_eq(eolian_class_name_get(p->declared_by), "Efl.Ui.Range_Display");

   p = _prop("slider", "rangeLimits");
   fail_if(eina_list_count(p->values) != 2);
   t = eina_list_data_get(p->values);
   fail_if(t->kind != ET_NUMBER);
   t = eina_list_data_get(eina_list_next(p->values));
   fail_if(t->kind != ET_NUMBER);

   _prop("slider", "rangeStep");
   _prop("slider", "hintWeight");
   _prop("slider", "disabled");

   p = _prop("slider", "size");
   t = eina_list_data_get(p->values);
   fail_if(t->kind != ET_SIZE2D);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_construct_only)
{
   const Et_Class *w = _cls("win");

   fail_if(!eina_hash_find(w->construct_only, "winName"));
   fail_if(eina_hash_find(w->construct_only, "text"));
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_inherited_construct_only)
{
   fail_if(!eina_hash_find(_cls("button")->construct_only, "style"));
   fail_if(!eina_hash_find(_cls("textbox")->construct_only, "theme"));
   fail_if(!eina_hash_find(_cls("win")->construct_only, "winName"));
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_enum)
{
   const Et_Prop *p = _prop("box", "orientation");
   const Et_Type *t = eina_list_data_get(p->values);
   Eina_List *l;
   const char *n;
   Eina_Bool h = EINA_FALSE, v = EINA_FALSE;

   fail_if(t->kind != ET_ENUM);
   EINA_LIST_FOREACH(t->enum_names, l, n)
     {
        if (!strcmp(n, "horizontal")) h = EINA_TRUE;
        if (!strcmp(n, "vertical")) v = EINA_TRUE;
     }
   fail_if(!h || !v);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_events)
{
   const Et_Event *e = _event("button", "onClicked");
   Eina_List *l;
   const Et_Field *f;
   Eina_Bool rep = EINA_FALSE, btn = EINA_FALSE;

   fail_if(!e->payload);
   fail_if(e->payload->kind != ET_STRUCT);
   EINA_LIST_FOREACH(e->payload->fields, l, f)
     {
        if (!strcmp(f->name, "repeated")) rep = EINA_TRUE;
        if (!strcmp(f->name, "button")) btn = EINA_TRUE;
     }
   fail_if(!rep || !btn);

   e = _event("win", "onDeleteRequest");
   fail_if(e->payload != NULL);

   _event("textbox", "onChangedUser");
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_containers_and_text)
{
   Eina_List *l;
   const char *part;
   Eina_Bool shadow = EINA_FALSE, bg = EINA_FALSE;

   fail_if(_cls("box")->container != ET_CONTAINER_PACK);
   fail_if(_cls("win")->container != ET_CONTAINER_CONTENT);
   fail_if(_cls("slider")->container != ET_CONTAINER_NONE);
   fail_if(!_cls("button")->text);
   fail_if(_cls("box")->text);

   EINA_LIST_FOREACH(_cls("button")->parts, l, part)
     {
        if (!strcmp(part, "shadow")) shadow = EINA_TRUE;
        if (!strcmp(part, "background")) bg = EINA_TRUE;
     }
   fail_if(!shadow || !bg);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_no_beta)
{
   fail_if(eina_hash_find(_cls("win")->props, "stackId") != NULL);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_report_format)
{
   const Et_Model *m = _model_get();
   Eina_List *l;
   const char *line, *sep, *dot;

   fail_if(!m->report);
   EINA_LIST_FOREACH(m->report, l, line)
     {
        sep = strstr(line, ": ");
        fail_if(!sep);
        dot = memchr(line, '.', sep - line);
        fail_if(!dot);
     }
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_ids_dense_and_stable)
{
   const Et_Model *m = _model_get();
   Et_Model *m2;
   const Et_Prop *p;
   const Et_Event *e;
   Eina_List *l;
   int n = 0;

   EINA_LIST_FOREACH(m->props, l, p)
     ck_assert_int_eq(p->id, n++);
   n = 0;
   EINA_LIST_FOREACH(m->events, l, e)
     ck_assert_int_eq(e->id, n++);
   n = 0;
   {
      const Et_Class *c;
      EINA_LIST_FOREACH(m->classes, l, c)
        ck_assert_int_eq(c->id, n++);
   }

   ck_assert_int_eq(strlen(m->gen_hash), 16);
   m2 = et_model_build(_state, NULL);
   fail_if(!m2);
   ck_assert_str_eq(m->gen_hash, m2->gen_hash);
   et_model_free(m2);
}
EFL_END_TEST

static Et_Model *
_overlay_build(const char *text)
{
   char path[] = "/tmp/eolian_ts_overlay_XXXXXX";
   int fd = mkstemp(path);
   Et_Model *m;

   fail_if(fd < 0);
   fail_if(write(fd, text, strlen(text)) != (ssize_t)strlen(text));
   close(fd);
   _state_get();
   m = et_model_build(_state, path);
   unlink(path);
   return m;
}

EFL_START_TEST(eolian_ts_controlled_overlay_errors)
{
   Et_Model *m;
   const char *ok = "Efl.Ui.Range_Display.range_value Efl.Ui.Range_Display.changed\n";
   const Et_Prop *p;

   // a class that does not exist
   m = _overlay_build("Efl.Ui.Nope.x Efl.Ui.Range_Display.changed\n");
   fail_if(m != NULL);
   // an existing property the model excludes (beta)
   m = _overlay_build("Efl.Ui.Win.stack_id Efl.Ui.Range_Display.changed\n");
   fail_if(m != NULL);
   // the same property twice
   m = _overlay_build("# header\n\n"
                      "Efl.Ui.Range_Display.range_value Efl.Ui.Range_Display.changed\n"
                      "Efl.Ui.Range_Display.range_value Efl.Ui.Range_Display.changed\n");
   fail_if(m != NULL);

   // non-beta property the model excludes (it has keys): apply-time
   m = _overlay_build("Efl.Access.Action.action_name Efl.Ui.Range_Display.changed\n");
   fail_if(m != NULL);
   // non-beta event the model excludes (payload has an object field)
   m = _overlay_build("Efl.Ui.Range_Display.range_value Efl.Ui.Item_Clickable.item,clicked\n");
   fail_if(m != NULL);
   // both supported, but no element class has both
   m = _overlay_build("Efl.Ui.Range_Display.range_value Efl.Ui.Win.delete,request\n");
   fail_if(m != NULL);

   m = _overlay_build(ok);
   fail_if(!m);
   p = eina_hash_find(et_model_class_by_tag(m, "slider")->props, "rangeValue");
   fail_if(!p || !p->controlled);
   ck_assert_str_eq(p->controlled->eo_name, "changed");
   et_model_free(m);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_controlled)
{
   Et_Model *m;
   const Et_Class *win;
   const Et_Prop *p;

   // the overlay the binding ships
   _state_get();
   m = et_model_build(_state, CONTROLLED_TXT);
   fail_if(!m);

   p = eina_hash_find(et_model_class_by_tag(m, "slider")->props, "rangeValue");
   fail_if(!p || !p->controlled);
   ck_assert_str_eq(p->controlled->eo_name, "changed");
   p = eina_hash_find(et_model_class_by_tag(m, "textbox")->props, "text");
   fail_if(!p || !p->controlled);
   ck_assert_str_eq(p->controlled->eo_name, "changed,user");
   p = eina_hash_find(et_model_class_by_tag(m, "check")->props, "selected");
   fail_if(!p || !p->controlled);
   ck_assert_str_eq(p->controlled->eo_name, "selected,changed");
   p = eina_hash_find(et_model_class_by_tag(m, "radio-box")->props, "selectedValue");
   fail_if(!p || !p->controlled);
   ck_assert_str_eq(p->controlled->eo_name, "value,changed");

   // a class without the text-changed event keeps its text uncontrolled
   win = et_model_class_by_tag(m, "win");
   p = eina_hash_find(win->props, "text");
   fail_if(!p);
   fail_if(p->controlled != NULL);
   // the bogus entries are rejected in eolian_ts_controlled_overlay_errors
   et_model_free(m);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_owned_transfer)
{
   Eolian_State *st = eolian_state_new();
   Et_Model *m;
   const Et_Class *c;
   Eina_List *l;
   const char *line;
   Eina_Bool owned_text = EINA_FALSE, owned_return = EINA_FALSE;

   fail_if(!st);
   fail_if(!eolian_state_directory_add(st, EO_SRC_DIR));
   fail_if(!eolian_state_directory_add(st, TESTS_SRC_DIR "/data"));
   fail_if(!eolian_state_all_eot_files_parse(st));
   fail_if(!eolian_state_all_eo_files_parse(st));
   fail_if(!eolian_state_check(st));
   m = et_model_build(st, NULL);
   fail_if(!m);
   c = et_model_class_by_tag(m, "ts-fixture");
   fail_if(!c);
   fail_if(eina_hash_find(c->props, "ownedText") != NULL);
   fail_if(eina_hash_find(c->props, "ownedReturn") != NULL);
   fail_if(eina_hash_find(c->props, "borrowedText") == NULL);
   EINA_LIST_FOREACH(m->report, l, line)
     {
        if (!strcmp(line, "Efl.Ui.Ts_Fixture.owned_text: owned transfer not supported"))
          owned_text = EINA_TRUE;
        if (!strcmp(line, "Efl.Ui.Ts_Fixture.owned_return: owned transfer not supported"))
          owned_return = EINA_TRUE;
     }
   fail_if(!owned_text || !owned_return);
   et_model_free(m);
   eolian_state_free(st);
}
EFL_END_TEST

EFL_START_TEST(eolian_ts_factory_create_future_array)
{
   const Eolian_Class *k;
   const Eolian_Function *f;
   const Eolian_Type *t;
   int i;
   const char *names[] = { "Efl.Ui.Factory", "Efl.Ui.View_Factory" };

   _state_get();
   for (i = 0; i < 2; i++)
     {
        k = eolian_state_class_by_name_get(_state, names[i]);
        fail_if(!k);
        f = eolian_class_function_by_name_get(k, i ? "create_with_event" : "create", EOLIAN_METHOD);
        fail_if(!f);
        t = eolian_function_return_type_get(f, EOLIAN_METHOD);
        fail_if(!t);
        ck_assert_int_eq(eolian_type_builtin_type_get(t), EOLIAN_TYPE_BUILTIN_FUTURE);
        t = eolian_type_base_type_get(t);
        fail_if(!t);
        ck_assert_int_eq(eolian_type_builtin_type_get(t), EOLIAN_TYPE_BUILTIN_ARRAY);
     }
}
EFL_END_TEST

void
eolian_ts_model_test(TCase *tc)
{
   tcase_add_test(tc, eolian_ts_element_set);
   tcase_add_test(tc, eolian_ts_slider_props);
   tcase_add_test(tc, eolian_ts_construct_only);
   tcase_add_test(tc, eolian_ts_inherited_construct_only);
   tcase_add_test(tc, eolian_ts_enum);
   tcase_add_test(tc, eolian_ts_events);
   tcase_add_test(tc, eolian_ts_containers_and_text);
   tcase_add_test(tc, eolian_ts_no_beta);
   tcase_add_test(tc, eolian_ts_report_format);
   tcase_add_test(tc, eolian_ts_factory_create_future_array);
   tcase_add_test(tc, eolian_ts_ids_dense_and_stable);
   tcase_add_test(tc, eolian_ts_controlled_overlay_errors);
   tcase_add_test(tc, eolian_ts_controlled);
   tcase_add_test(tc, eolian_ts_owned_transfer);
}
