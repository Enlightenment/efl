#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdlib.h>
#include <stdio.h>
#include <limits.h>
#include <locale.h>

#ifdef _WIN32
# include <evil_private.h> /* setenv unsetenv */
#endif

#include <Eina.h>
#include <Eolian.h>

#include "eolian_suite.h"

EFL_START_TEST(eolian_namespaces)
{
   const Eolian_Class *class11, *class112, *class21, *class_no, *impl_class,
                      *iclass;
   const Eolian_Function *fid;
   Eina_Iterator *iter;
   Eolian_Function_Type func_type;
   const char *val1, *val2;
   const Eolian_Implement *impl;
   const Eolian_Unit *unit;
   void *dummy;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "nmsp1_class1.eo")));

   /* Classes existence  */
   fail_if(!(class11 = eolian_unit_class_by_name_get(unit, "nmsp1.class1")));
   fail_if(!(class112 = eolian_unit_class_by_name_get(unit, "nmsp1.nmsp11.class2")));
   fail_if(!(class21 = eolian_unit_class_by_name_get(unit, "nmsp2.class1")));
   fail_if(!(class_no = eolian_unit_class_by_name_get(unit, "no_nmsp")));

   /* Check names and namespaces*/
   fail_if(strcmp(eolian_class_short_name_get(class11), "class1"));
   fail_if(!(iter = eolian_class_namespaces_get(class11)));
   fail_if(!(eina_iterator_next(iter, (void**)&val1)));
   fail_if(eina_iterator_next(iter, &dummy));
   fail_if(strcmp(val1, "nmsp1"));
   eina_iterator_free(iter);

   fail_if(strcmp(eolian_class_short_name_get(class112), "class2"));
   fail_if(!(iter = eolian_class_namespaces_get(class112)));
   fail_if(!(eina_iterator_next(iter, (void**)&val1)));
   fail_if(!(eina_iterator_next(iter, (void**)&val2)));
   fail_if(eina_iterator_next(iter, &dummy));
   fail_if(strcmp(val1, "nmsp1"));
   fail_if(strcmp(val2, "nmsp11"));
   eina_iterator_free(iter);

   fail_if(strcmp(eolian_class_short_name_get(class21), "class1"));
   fail_if(!(iter = eolian_class_namespaces_get(class21)));
   fail_if(!(eina_iterator_next(iter, (void**)&val1)));
   fail_if(eina_iterator_next(iter, &dummy));
   fail_if(strcmp(val1, "nmsp2"));
   eina_iterator_free(iter);

   fail_if(strcmp(eolian_class_short_name_get(class_no), "no_nmsp"));
   fail_if(eolian_class_namespaces_get(class_no));

   /* Inherits */
   fail_if(eolian_class_parent_get(class11) != class112);
   fail_if(!(iter = eolian_class_extensions_get(class11)));
   fail_if(!(eina_iterator_next(iter, (void**)&iclass)));
   fail_if(iclass != class21);
   fail_if(!(eina_iterator_next(iter, (void**)&iclass)));
   fail_if(iclass != class_no);
   fail_if(eina_iterator_next(iter, &dummy));
   eina_iterator_free(iter);

   /* Implements */
   fail_if(!(iter = eolian_class_implements_get(class11)));
   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(!(impl_class = eolian_implement_class_get(impl)));
   fail_if(!(fid = eolian_implement_function_get(impl, &func_type)));
   fail_if(impl_class != class112);
   fail_if(strcmp(eolian_function_name_get(fid), "a"));
   fail_if(func_type != EOLIAN_PROP_SET);

   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(!(impl_class = eolian_implement_class_get(impl)));
   fail_if(!(fid = eolian_implement_function_get(impl, &func_type)));
   fail_if(impl_class != class_no);
   fail_if(strcmp(eolian_function_name_get(fid), "foo"));
   fail_if(func_type != EOLIAN_METHOD);
   fail_if(eina_iterator_next(iter, &dummy));
   eina_iterator_free(iter);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_events)
{
   const Eolian_Class *class;
   Eina_Iterator *iter;
   const char *name, *type_name;
   const Eolian_Type *type;
   const Eolian_Event *ev;
   const Eolian_Unit *unit;
   void *dummy;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "events.eo")));

   /* Class */
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Events")));
   fail_if(strcmp(eolian_class_event_c_prefix_get(class), "totally_not_events"));

   /* Events */
   fail_if(!(iter = eolian_class_events_get(class)));
   /* Clicked */
   fail_if(!(eina_iterator_next(iter, (void**)&ev)));
   fail_if(!(name = eolian_event_name_get(ev)));
   fail_if(eolian_event_type_get(ev));
   fail_if(strcmp(name, "clicked"));
   fail_if(!eolian_event_is_beta(ev));
   fail_if(eolian_event_is_hot(ev));
   fail_if(eolian_event_is_restart(ev));
   /* Clicked,double */
   fail_if(!(eina_iterator_next(iter, (void**)&ev)));
   fail_if(!(name = eolian_event_name_get(ev)));
   fail_if(!(type = eolian_event_type_get(ev)));
   fail_if(strcmp(name, "clicked,double"));
   type_name = eolian_type_short_name_get(type);
   fail_if(strcmp(type_name, "Evas_Event_Clicked_Double_Info"));
   fail_if(eolian_event_is_beta(ev));
   fail_if(eolian_event_is_hot(ev));
   fail_if(eolian_event_is_restart(ev));
   /* Hot */
   fail_if(!(eina_iterator_next(iter, (void**)&ev)));
   fail_if(!(name = eolian_event_name_get(ev)));
   fail_if(eolian_event_type_get(ev));
   fail_if(strcmp(name, "hot"));
   fail_if(eolian_event_is_beta(ev));
   fail_if(!eolian_event_is_hot(ev));
   fail_if(eolian_event_is_restart(ev));
   /* Restart */
   fail_if(!(eina_iterator_next(iter, (void**)&ev)));
   fail_if(!(name = eolian_event_name_get(ev)));
   fail_if(eolian_event_type_get(ev));
   fail_if(strcmp(name, "restart"));
   fail_if(eolian_event_is_beta(ev));
   fail_if(eolian_event_is_hot(ev));
   fail_if(!eolian_event_is_restart(ev));
   /* Hot Restart */
   fail_if(!(eina_iterator_next(iter, (void**)&ev)));
   fail_if(!(name = eolian_event_name_get(ev)));
   fail_if(eolian_event_type_get(ev));
   fail_if(strcmp(name, "hot_restart"));
   fail_if(eolian_event_is_beta(ev));
   fail_if(!eolian_event_is_hot(ev));
   fail_if(!eolian_event_is_restart(ev));

   fail_if(eina_iterator_next(iter, &dummy));
   eina_iterator_free(iter);
   /* Check eolian_class_event_by_name_get */
   fail_if(!eolian_class_event_by_name_get(class, "clicked,double"));
   fail_if(eolian_class_event_by_name_get(class, "clicked,triple"));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_override)
{
   Eina_Iterator *iter;
   const Eolian_Class *impl_class = NULL;
   const Eolian_Function *impl_func = NULL;
   const Eolian_Class *class, *base;
   const Eolian_Implement *impl;
   const Eolian_Unit *unit;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "override.eo")));

   /* Class */
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Override")));
   fail_if(!(base = eolian_unit_class_by_name_get(unit, "Base")));

   /* Implements */
   fail_if(!(iter = eolian_class_implements_get(class)));
   fail_if(!(eina_iterator_next(iter, (void**)&impl))); /* skip a */

   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(!eolian_implement_is_auto(impl, EOLIAN_PROP_SET));
   fail_if(eolian_implement_is_empty(impl, EOLIAN_PROP_SET));
   fail_if(eolian_implement_is_pure_virtual(impl, EOLIAN_PROP_SET));
   fail_if(!(impl_class = eolian_implement_class_get(impl)));
   fail_if(!(impl_func = eolian_implement_function_get(impl, NULL)));
   fail_if(impl_class != class);
   fail_if(eolian_implement_implementing_class_get(impl) != class);
   fail_if(strcmp(eolian_function_name_get(impl_func), "b"));

   fail_if(!(eina_iterator_next(iter, (void**)&impl))); /* skip c */
   fail_if(!(eina_iterator_next(iter, (void**)&impl))); /* skip foo */

   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(eolian_implement_is_auto(impl, EOLIAN_METHOD));
   fail_if(!eolian_implement_is_empty(impl, EOLIAN_METHOD));
   fail_if(eolian_implement_is_pure_virtual(impl, EOLIAN_METHOD));
   fail_if(!(impl_class = eolian_implement_class_get(impl)));
   fail_if(!(impl_func = eolian_implement_function_get(impl, NULL)));
   fail_if(impl_class != class);
   fail_if(eolian_implement_implementing_class_get(impl) != class);
   fail_if(strcmp(eolian_function_name_get(impl_func), "bar"));

   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(eolian_implement_is_auto(impl, EOLIAN_METHOD));
   fail_if(eolian_implement_is_empty(impl, EOLIAN_METHOD));
   fail_if(eolian_implement_is_pure_virtual(impl, EOLIAN_METHOD));
   fail_if(!(impl_class = eolian_implement_class_get(impl)));
   fail_if(!(impl_func = eolian_implement_function_get(impl, NULL)));
   fail_if(impl_class != base);
   fail_if(eolian_implement_implementing_class_get(impl) != class);
   fail_if(strcmp(eolian_function_name_get(impl_func), "constructor"));

   eina_iterator_free(iter);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_consts)
{
   const Eolian_Function *fid = NULL;
   const Eolian_Class *class;
   const Eolian_Unit *unit;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "consts.eo")));
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Consts")));

   /* Method */
   fail_if(!(fid = eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD)));
   fail_if(EINA_FALSE == eolian_function_object_is_const(fid));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_ctor_dtor)
{
   Eina_Iterator *iter;
   const Eolian_Class *impl_class = NULL;
   const Eolian_Function *impl_func = NULL;
   const Eolian_Class *class, *base;
   const Eolian_Implement *impl;
   const Eolian_Constructor *ctor;
   const Eolian_Unit *unit;
   void *dummy;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "ctor_dtor.eo")));
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Ctor_Dtor")));
   fail_if(!(base = eolian_unit_class_by_name_get(unit, "Base")));

   /* Class ctor/dtor */
   fail_if(!eolian_class_ctor_enable_get(class));
   fail_if(!eolian_class_dtor_enable_get(class));

   /* Base ctor/dtor */
   fail_if(!(iter = eolian_class_implements_get(class)));
   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(!(impl_class = eolian_implement_class_get(impl)));
   fail_if(!(impl_func = eolian_implement_function_get(impl, NULL)));
   fail_if(impl_class != base);
   fail_if(strcmp(eolian_function_name_get(impl_func), "constructor"));
   fail_if(!eolian_function_is_constructor(impl_func, base));
   fail_if(!eolian_function_is_constructor(impl_func, class));
   fail_if(!(eina_iterator_next(iter, (void**)&impl)));
   fail_if(!(impl_class = eolian_implement_class_get(impl)));
   fail_if(!(impl_func = eolian_implement_function_get(impl, NULL)));
   fail_if(impl_class != base);
   fail_if(strcmp(eolian_function_name_get(impl_func), "destructor"));
   fail_if(eolian_function_is_constructor(impl_func, base));
   fail_if(eolian_function_is_constructor(impl_func, class));
   eina_iterator_free(iter);

   /* Custom ctors/dtors */
   fail_if(!eolian_class_function_by_name_get(base, "destructor", EOLIAN_METHOD));
   fail_if(!(iter = eolian_class_constructors_get(class)));
   fail_if(!(eina_iterator_next(iter, (void**)&ctor)));
   fail_if(eolian_constructor_is_optional(ctor));
   fail_if(!(impl_class = eolian_constructor_class_get(ctor)));
   fail_if(!(impl_func = eolian_constructor_function_get(ctor)));
   fail_if(impl_class != class);
   fail_if(strcmp(eolian_function_name_get(impl_func), "custom_constructor_1"));
   fail_if(!eolian_function_is_constructor(impl_func, class));
   fail_if(eolian_function_is_constructor(impl_func, base));
   fail_if(!(eina_iterator_next(iter, (void**)&ctor)));
   fail_if(!eolian_constructor_is_optional(ctor));
   fail_if(!(impl_class = eolian_constructor_class_get(ctor)));
   fail_if(!(impl_func = eolian_constructor_function_get(ctor)));
   fail_if(impl_class != class);
   fail_if(strcmp(eolian_function_name_get(impl_func), "custom_constructor_2"));
   fail_if(!eolian_function_is_constructor(impl_func, class));
   fail_if(eolian_function_is_constructor(impl_func, base));
   fail_if(eina_iterator_next(iter, &dummy));
   eina_iterator_free(iter);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_typedef)
{
   const Eolian_Type *type = NULL;
   const Eolian_Typedecl *tdl = NULL;
   const char *type_name = NULL;
   Eina_Iterator *iter = NULL;
   const Eolian_Class *class;
   const Eolian_Unit *unit;
   const char *file;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "typedef.eo")));

   /* Check that the class Dummy is still readable */
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Typedef")));
   fail_if(!eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD));

   /* Basic type */
   fail_if(!(tdl = eolian_unit_alias_by_name_get(unit, "Evas.Coord")));
   fail_if(eolian_typedecl_type_get(tdl) != EOLIAN_TYPEDECL_ALIAS);
   fail_if(!(type_name = eolian_typedecl_short_name_get(tdl)));
   fail_if(strcmp(type_name, "Coord"));
   fail_if(!(type_name = eolian_typedecl_c_type_get(tdl)));
   fail_if(strcmp(type_name, "typedef int Evas_Coord"));
   eina_stringshare_del(type_name);
   fail_if(!(type = eolian_typedecl_base_type_get(tdl)));
   fail_if(!(type_name = eolian_type_short_name_get(type)));
   fail_if(eolian_type_is_const(type));
   fail_if(eolian_type_base_type_get(type));
   fail_if(strcmp(type_name, "int"));

   /* File */
   fail_if(!(file = eolian_object_file_get((const Eolian_Object *)tdl)));
   fail_if(strcmp(file, "typedef.eo"));

   /* Lowest alias base */
   fail_if(!(tdl = eolian_unit_alias_by_name_get(unit, "Evas.Coord3")));
   fail_if(!(type = eolian_typedecl_aliased_base_get(tdl)));
   fail_if(strcmp(eolian_type_short_name_get(type), "int"));

   /* Complex type */
   fail_if(!(tdl = eolian_unit_alias_by_name_get(unit, "List_Objects")));
   fail_if(!(type_name = eolian_typedecl_short_name_get(tdl)));
   fail_if(strcmp(type_name, "List_Objects"));
   fail_if(!(type = eolian_typedecl_base_type_get(tdl)));
   fail_if(!(type_name = eolian_type_c_type_get(type)));
   fail_if(strcmp(type_name, "Eina_Iterator *"));
   eina_stringshare_del(type_name);
   fail_if(!(type = eolian_type_base_type_get(type)));
   fail_if(!!eolian_type_next_type_get(type));
   fail_if(!(type_name = eolian_type_c_type_get(type)));
   fail_if(strcmp(type_name, "Typedef *"));
   eina_stringshare_del(type_name);

   /* List */
   fail_if(!(iter = eolian_state_aliases_by_file_get(eos, "typedef.eo")));
   fail_if(!eina_iterator_next(iter, (void**)&tdl));
   fail_if(!(type_name = eolian_typedecl_short_name_get(tdl)));
   fail_if(strcmp(type_name, "Coord"));
   fail_if(!eina_iterator_next(iter, (void**)&tdl));
   fail_if(!(type_name = eolian_typedecl_short_name_get(tdl)));
   fail_if(strcmp(type_name, "List_Objects"));
   /* coord2 and coord3, skip */
   fail_if(!eina_iterator_next(iter, (void**)&tdl));
   fail_if(!eina_iterator_next(iter, (void**)&tdl));
   /* not generated extern, skip */
   fail_if(!eina_iterator_next(iter, (void**)&tdl));
   /* not generated undefined type, skip */
   fail_if(!eina_iterator_next(iter, (void**)&tdl));
   fail_if(eina_iterator_next(iter, (void**)&tdl));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_complex_type)
{
   const Eolian_Function *fid = NULL;
   const Eolian_Function_Parameter *param = NULL;
   const Eolian_Type *type = NULL;
   const char *type_name = NULL;
   Eina_Iterator *iter = NULL;
   const Eolian_Class *class;
   const Eolian_Unit *unit;
   void *dummy;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "complex_type.eo")));
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Complex_Type")));

   /* Properties return type */
   fail_if(!(fid = eolian_class_function_by_name_get(class, "a", EOLIAN_PROPERTY)));
   fail_if(!(type = eolian_function_return_type_get(fid, EOLIAN_PROP_SET)));
   fail_if(!(type_name = eolian_function_return_c_type_get(fid, EOLIAN_PROP_SET)));
   fail_if(!eolian_function_return_is_move(fid, EOLIAN_PROP_SET));
   fail_if(eolian_type_builtin_type_get(type) != EOLIAN_TYPE_BUILTIN_LIST);
   fail_if(strcmp(type_name, "Eina_List *"));
   eina_stringshare_del(type_name);
   fail_if(!(type = eolian_type_base_type_get(type)));
   fail_if(!!eolian_type_next_type_get(type));
   fail_if(!(type_name = eolian_type_c_type_get(type)));
   fail_if(eolian_type_is_move(type));
   fail_if(eolian_type_builtin_type_get(type) != EOLIAN_TYPE_BUILTIN_ARRAY);
   fail_if(strcmp(type_name, "Eina_Array *"));
   eina_stringshare_del(type_name);
   fail_if(!(type = eolian_type_base_type_get(type)));
   fail_if(!!eolian_type_next_type_get(type));
   fail_if(!(type_name = eolian_type_c_type_get(type)));
   fail_if(!eolian_type_is_move(type));
   fail_if(strcmp(type_name, "Eina_Strbuf *"));
   eina_stringshare_del(type_name);
   /* Properties parameter type */
   fail_if(!(iter = eolian_property_values_get(fid, EOLIAN_PROP_GET)));
   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(eina_iterator_next(iter, &dummy));
   eina_iterator_free(iter);
   fail_if(strcmp(eolian_parameter_name_get(param), "value"));
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(!(type_name = eolian_parameter_c_type_get(param, EINA_FALSE)));
   fail_if(!eolian_parameter_is_move(param));
   fail_if(strcmp(type_name, "Eina_List *"));
   eina_stringshare_del(type_name);
   fail_if(!(type = eolian_type_base_type_get(type)));
   fail_if(!!eolian_type_next_type_get(type));
   fail_if(!(type_name = eolian_type_c_type_get(type)));
   fail_if(eolian_type_is_move(type));
   fail_if(strcmp(type_name, "const char *"));
   eina_stringshare_del(type_name);

   /* Methods return type */
   fail_if(!(fid = eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD)));
   fail_if(!(type = eolian_function_return_type_get(fid, EOLIAN_METHOD)));
   fail_if(!(type_name = eolian_function_return_c_type_get(fid, EOLIAN_METHOD)));
   fail_if(!eolian_function_return_is_move(fid, EOLIAN_METHOD));
   fail_if(strcmp(type_name, "Eina_List *"));
   eina_stringshare_del(type_name);
   fail_if(!(type = eolian_type_base_type_get(type)));
   fail_if(!!eolian_type_next_type_get(type));
   fail_if(!(type_name = eolian_type_c_type_get(type)));
   fail_if(eolian_type_is_move(type));
   fail_if(eolian_type_builtin_type_get(type) != EOLIAN_TYPE_BUILTIN_STRINGSHARE);
   fail_if(strcmp(type_name, "Eina_Stringshare *"));
   eina_stringshare_del(type_name);
   /* Methods parameter types */
   fail_if(!(iter = eolian_function_parameters_get(fid)));

   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "buf"));
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(!(type_name = eolian_parameter_c_type_get(param, EINA_FALSE)));
   fail_if(!eolian_parameter_is_move(param));
   fail_if(eolian_type_builtin_type_get(type) != EOLIAN_TYPE_BUILTIN_MSTRING);
   fail_if(strcmp(type_name, "char *"));
   eina_stringshare_del(type_name);

   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "sl"));
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(!(type_name = eolian_parameter_c_type_get(param, EINA_FALSE)));
   fail_if(eolian_parameter_is_move(param));
   fail_if(eolian_type_builtin_type_get(type) != EOLIAN_TYPE_BUILTIN_SLICE);
   fail_if(strcmp(type_name, "Eina_Slice"));
   eina_stringshare_del(type_name);

   fail_if(eina_iterator_next(iter, &dummy));
   eina_iterator_free(iter);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_scope)
{
   const Eolian_Function *fid = NULL;
   const Eolian_Class *class;
   const Eolian_Unit *unit;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "scope.eo")));
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Scope")));

   /* Property scope */
   fail_if(eolian_class_function_by_name_get(class, "a", EOLIAN_PROPERTY));
   fail_if(!(fid = eolian_class_function_by_name_get(class, "a", EOLIAN_PROP_GET)));
   fail_if(eolian_function_scope_get(fid, EOLIAN_PROP_GET) != EOLIAN_SCOPE_PROTECTED);
   fail_if(!(fid = eolian_class_function_by_name_get(class, "b", EOLIAN_PROP_GET)));
   fail_if(eolian_function_scope_get(fid, EOLIAN_PROP_GET) != EOLIAN_SCOPE_PUBLIC);
   fail_if(!(fid = eolian_class_function_by_name_get(class, "c", EOLIAN_PROPERTY)));
   fail_if(eolian_function_scope_get(fid, EOLIAN_PROP_GET) != EOLIAN_SCOPE_PUBLIC);
   fail_if(eolian_function_scope_get(fid, EOLIAN_PROP_SET) != EOLIAN_SCOPE_PROTECTED);

   /* Method scope */
   fail_if(!(fid = eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD)));
   fail_if(eolian_function_scope_get(fid, EOLIAN_METHOD) != EOLIAN_SCOPE_PUBLIC);
   fail_if(!(fid = eolian_class_function_by_name_get(class, "bar", EOLIAN_METHOD)));
   fail_if(eolian_function_scope_get(fid, EOLIAN_METHOD) != EOLIAN_SCOPE_PROTECTED);
   fail_if(!(fid = eolian_class_function_by_name_get(class, "foobar", EOLIAN_METHOD)));
   fail_if(eolian_function_scope_get(fid, EOLIAN_METHOD) != EOLIAN_SCOPE_PUBLIC);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_simple_parsing)
{
   const Eolian_Function *fid = NULL;
   const char *string = NULL, *ptype = NULL;
   const Eolian_Function_Parameter *param = NULL;
   const Eolian_Expression *expr = NULL;
   const Eolian_Class *class;
   const Eolian_Type *tp;
   const Eolian_Unit *unit;
   Eina_Iterator *iter;
   Eolian_Value v, vv;
   void *dummy;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "class_simple.eo")));
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Class_Simple")));
   fail_if(eolian_state_class_by_file_get(eos, "class_simple.eo") != class);
   fail_if(strcmp(eolian_object_file_get((const Eolian_Object *)class), "class_simple.eo"));

   /* Class */
   fail_if(eolian_class_type_get(class) != EOLIAN_CLASS_REGULAR);
   fail_if(eolian_class_parent_get(class) != NULL);
   fail_if(eolian_class_extensions_get(class) != NULL);
   fail_if(strcmp(eolian_class_c_prefix_get(class), "efl_canvas_object_simple"));
   fail_if(strcmp(eolian_class_data_type_get(class), "Evas_Simple_Data"));
   Eina_Stringshare *dt = eolian_class_c_data_type_get(class);
   fail_if(strcmp(dt, "Evas_Simple_Data"));
   eina_stringshare_del(dt);

   /* c get func */
   fail_if(!(string = eolian_class_c_get_function_name_get(class)));
   fail_if(strcmp(string, "class_simple_class_get"));
   eina_stringshare_del(string);

   /* c name */
   fail_if(!(string = eolian_class_c_macro_get(class)));
   fail_if(strcmp(string, "CLASS_SIMPLE_CLASS"));
   eina_stringshare_del(string);
   fail_if(strcmp(eolian_class_c_name_get(class), "Class_Simple"));

   /* Property */
   fail_if(!(fid = eolian_class_function_by_name_get(class, "a", EOLIAN_PROPERTY)));
   fail_if(strcmp(eolian_function_name_get(fid), "a"));
   fail_if(!eolian_function_is_beta(fid));
   fail_if(eolian_function_class_get(fid) != class);
   /* Set return */
   tp = eolian_function_return_type_get(fid, EOLIAN_PROP_SET);
   fail_if(!tp);
   fail_if(eolian_type_builtin_type_get(tp) != EOLIAN_TYPE_BUILTIN_BOOL);
   fail_if(strcmp(eolian_type_short_name_get(tp), "bool"));
   expr = eolian_function_return_default_value_get(fid, EOLIAN_PROP_SET);
   fail_if(!expr);
   v = eolian_expression_eval(expr, EOLIAN_MASK_BOOL);
   fail_if(!eolian_expression_eval_fill(expr, EOLIAN_MASK_BOOL, &vv));
   fail_if(v.type != EOLIAN_EXPR_BOOL);
   fail_if(vv.type != EOLIAN_EXPR_BOOL);
   /* Get return */
   tp = eolian_function_return_type_get(fid, EOLIAN_PROP_GET);
   fail_if(tp);

   /* Function parameters */
   fail_if(eolian_property_keys_get(fid, EOLIAN_PROP_GET) != NULL);
   fail_if(!(iter = eolian_property_values_get(fid, EOLIAN_PROP_GET)));
   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(eina_iterator_next(iter, &dummy));
   eina_iterator_free(iter);
   fail_if(strcmp(eolian_type_short_name_get(eolian_parameter_type_get(param)), "int"));
   fail_if(strcmp(eolian_parameter_name_get(param), "value"));
   expr = eolian_parameter_default_value_get(param);
   fail_if(!expr);
   v = eolian_expression_eval(expr, EOLIAN_MASK_INT);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != 100);

   /* Method */
   fail_if(!(fid = eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD)));
   fail_if(!eolian_function_is_beta(fid));
   /* Function return */
   tp = eolian_function_return_type_get(fid, EOLIAN_METHOD);
   fail_if(!tp);
   string = eolian_function_return_c_type_get(fid, EOLIAN_METHOD);
   fail_if(!string);
   fail_if(strcmp(string, "char *"));
   eina_stringshare_del(string);
   expr = eolian_function_return_default_value_get(fid, EOLIAN_METHOD);
   fail_if(!expr);
   v = eolian_expression_eval(expr, EOLIAN_MASK_NULL);
   fail_if(v.type != EOLIAN_EXPR_NULL);

   /* Function parameters */
   fail_if(!(iter = eolian_function_parameters_get(fid)));
   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_IN);
   fail_if(strcmp(eolian_type_short_name_get(eolian_parameter_type_get(param)), "int"));
   fail_if(strcmp(eolian_parameter_name_get(param), "a"));
   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_INOUT);
   ptype = eolian_type_short_name_get(eolian_parameter_type_get(param));
   fail_if(strcmp(ptype, "char"));
   fail_if(strcmp(eolian_parameter_name_get(param), "b"));
   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_OUT);
   fail_if(eolian_type_builtin_type_get(eolian_parameter_type_get(param)) != EOLIAN_TYPE_BUILTIN_DOUBLE);
   fail_if(strcmp(eolian_type_short_name_get(eolian_parameter_type_get(param)), "double"));
   fail_if(strcmp(eolian_parameter_name_get(param), "c"));
   expr = eolian_parameter_default_value_get(param);
   fail_if(!expr);
   v = eolian_expression_eval(expr, EOLIAN_MASK_FLOAT);
   fail_if(v.type != EOLIAN_EXPR_DOUBLE);
   fail_if(!EINA_DBL_EQ(v.value.d, 1337.6));
   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_IN);
   fail_if(strcmp(eolian_type_short_name_get(eolian_parameter_type_get(param)), "int"));
   fail_if(!eolian_parameter_is_by_ref(param));
   fail_if(strcmp(eolian_parameter_name_get(param), "d"));
   fail_if(eina_iterator_next(iter, &dummy));
   eina_iterator_free(iter);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_struct)
{
   const Eolian_Struct_Type_Field *field = NULL;
   const Eolian_Type *type = NULL, *ftype = NULL;
   const Eolian_Typedecl *tdl = NULL;
   const Eolian_Class *class;
   const Eolian_Function *func;
   const Eolian_Unit *unit;
   const char *type_name;
   const char *file;
   Eina_Iterator *structs;

   Eolian_State *eos = eolian_state_new();

   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "struct.eo")));

   /* Check that the class Dummy is still readable */
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Struct")));
   fail_if(!eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD));

   fail_if(!(structs = eolian_state_structs_by_file_get(eos, "struct.eo")));
   eina_iterator_free(structs);

   /* named struct */
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Named")));
   fail_if(!(type_name = eolian_typedecl_short_name_get(tdl)));
   fail_if(!(file = eolian_object_file_get((const Eolian_Object *)tdl)));
   fail_if(eolian_typedecl_type_get(tdl) != EOLIAN_TYPEDECL_STRUCT);
   fail_if(strcmp(type_name, "Named"));
   fail_if(strcmp(file, "struct.eo"));
   fail_if(!(field = eolian_typedecl_struct_field_get(tdl, "field")));
   fail_if(!(ftype = eolian_typedecl_struct_field_type_get(field)));
   fail_if(!eolian_typedecl_struct_field_is_by_ref(field));
   fail_if(!(type_name = eolian_type_short_name_get(ftype)));
   fail_if(strcmp(type_name, "int"));
   fail_if(!(field = eolian_typedecl_struct_field_get(tdl, "something")));
   fail_if(!(ftype = eolian_typedecl_struct_field_type_get(field)));
   fail_if(eolian_typedecl_struct_field_is_by_ref(field));
   fail_if(!(type_name = eolian_typedecl_struct_field_c_type_get(field)));
   fail_if(strcmp(type_name, "const char *"));
   eina_stringshare_del(type_name);

   /* referencing */
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Another")));
   fail_if(!(type_name = eolian_typedecl_short_name_get(tdl)));
   fail_if(!(file = eolian_object_file_get((const Eolian_Object *)tdl)));
   fail_if(eolian_typedecl_type_get(tdl) != EOLIAN_TYPEDECL_STRUCT);
   fail_if(strcmp(type_name, "Another"));
   fail_if(strcmp(file, "struct.eo"));
   fail_if(!(field = eolian_typedecl_struct_field_get(tdl, "field")));
   fail_if(!(ftype = eolian_typedecl_struct_field_type_get(field)));
   fail_if(!(type_name = eolian_type_short_name_get(ftype)));
   fail_if(strcmp(type_name, "Named"));
   fail_if(eolian_type_type_get(ftype) != EOLIAN_TYPE_REGULAR);
   fail_if(eolian_typedecl_type_get(eolian_type_typedecl_get(ftype))
       != EOLIAN_TYPEDECL_STRUCT);

   /* opaque struct */
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Opaque")));
   fail_if(eolian_typedecl_type_get(tdl) != EOLIAN_TYPEDECL_STRUCT_OPAQUE);

   /* use in function */
   fail_if(!(func = eolian_class_function_by_name_get(class, "bar", EOLIAN_METHOD)));
   fail_if(!(type = eolian_function_return_type_get(func, EOLIAN_METHOD)));
   fail_if(eolian_type_type_get(type) != EOLIAN_TYPE_REGULAR);
   fail_if(!eolian_function_return_is_by_ref(func, EOLIAN_METHOD));
   fail_if(!(tdl = eolian_type_typedecl_get(type)));
   fail_if(eolian_typedecl_type_get(tdl) != EOLIAN_TYPEDECL_STRUCT);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_extern)
{
   const Eolian_Typedecl *tdl = NULL;
   const Eolian_Class *class;
   const Eolian_Unit *unit;

   Eolian_State *eos = eolian_state_new();

   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "extern.eo")));

   /* Check that the class Dummy is still readable */
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Extern")));
   fail_if(!eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD));

   /* regular type */
   fail_if(!(tdl = eolian_unit_alias_by_name_get(unit, "Foo")));
   fail_if(eolian_typedecl_is_extern(tdl));

   /* extern type */
   fail_if(!(tdl = eolian_unit_alias_by_name_get(unit, "Evas.Coord")));
   fail_if(!eolian_typedecl_is_extern(tdl));

   /* regular struct */
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "X")));
   fail_if(eolian_typedecl_is_extern(tdl));

   /* extern struct */
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Y")));
   fail_if(!eolian_typedecl_is_extern(tdl));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_var)
{
   const Eolian_Constant *var = NULL;
   const Eolian_Expression *exp = NULL;
   const Eolian_Type *type = NULL;
   const Eolian_Class *class;
   const Eolian_Unit *unit;
   Eolian_Value v;
   const char *name;

   Eolian_State *eos = eolian_state_new();

   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "var.eo")));

   /* Check that the class Dummy is still readable */
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Var")));
   fail_if(!eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD));

   /* regular constant */
   fail_if(!(var = eolian_unit_constant_by_name_get(unit, "Foo")));
   fail_if(eolian_constant_is_extern(var));
   fail_if(!(type = eolian_constant_type_get(var)));
   fail_if(!(name = eolian_type_short_name_get(type)));
   fail_if(strcmp(name, "int"));
   fail_if(!(exp = eolian_constant_value_get(var)));
   v = eolian_expression_eval(exp, EOLIAN_MASK_ALL);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != 5);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_error)
{
   const Eolian_Unit *unit;
   const Eolian_Class *class;
   const Eolian_Function *f1, *f2;
   const Eolian_Type *rtp1, *rtp2;
   const Eolian_Error *err1, *err2;
   Eina_Stringshare *str;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "error.eo")));

   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Error")));
   fail_if(!(f1 = eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD)));
   fail_if(!(f2 = eolian_class_function_by_name_get(class, "bar", EOLIAN_METHOD)));

   fail_if(!(rtp1 = eolian_function_return_type_get(f1, EOLIAN_METHOD)));
   fail_if(!(rtp2 = eolian_function_return_type_get(f2, EOLIAN_METHOD)));

   /* single error */
   fail_if(eolian_type_type_get(rtp1) != EOLIAN_TYPE_ERROR);
   fail_if(eolian_type_next_type_get(rtp1) != NULL);
   fail_if(strcmp(eolian_type_name_get(rtp1), "Foo"));
   fail_if(!(str = eolian_type_c_type_get(rtp1)));
   fail_if(strcmp(str, "Eina_Error"));
   eina_stringshare_del(str);
   fail_if(!(err1 = eolian_type_error_get(rtp1)));
   fail_if(strcmp(eolian_error_message_get(err1), "something bad happened"));

   /* error range */
   fail_if(eolian_type_type_get(rtp2) != EOLIAN_TYPE_ERROR);
   fail_if(!(rtp1 = eolian_type_next_type_get(rtp2)));
   fail_if(strcmp(eolian_type_name_get(rtp2), "Foo"));
   fail_if(strcmp(eolian_type_name_get(rtp1), "Bar"));
   /* it's the same Foo here */
   fail_if(eolian_type_error_get(rtp2) != err1);
   fail_if(!(err2 = eolian_type_error_get(rtp1)));
   fail_if(strcmp(eolian_error_message_get(err1), "something bad happened"));
   fail_if(strcmp(eolian_error_message_get(err2), "another bad thing happened"));

   fail_if(!eolian_error_documentation_get(err1));
   fail_if(!eolian_error_documentation_get(err2));
   fail_if(eolian_error_is_beta(err1));
   fail_if(!eolian_error_is_beta(err2));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_enum)
{
   const Eolian_Enum_Type_Field *field = NULL;
   const Eolian_Constant *var = NULL;
   const Eolian_Typedecl *tdl = NULL;
   const Eolian_Type *type = NULL;
   const Eolian_Class *class;
   const Eolian_Expression *exp;
   const Eolian_Unit *unit;
   Eina_Stringshare *cname;
   const char *name;
   Eolian_Value v;

   Eolian_State *eos = eolian_state_new();

   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "enum.eo")));

   /* Check that the class Dummy is still readable */
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Enum")));
   fail_if(!eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD));

   fail_if(!(tdl = eolian_unit_enum_by_name_get(unit, "Foo")));

   fail_if(!(field = eolian_typedecl_enum_field_get(tdl, "first")));
   fail_if(!(exp = eolian_typedecl_enum_field_value_get(field, EINA_FALSE)));
   v = eolian_expression_eval(exp, EOLIAN_MASK_ALL);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != 0);

   fail_if(!(field = eolian_typedecl_enum_field_get(tdl, "bar")));
   fail_if(eolian_typedecl_enum_field_value_get(field, EINA_FALSE));

   fail_if(!(field = eolian_typedecl_enum_field_get(tdl, "baz")));
   fail_if(!(exp = eolian_typedecl_enum_field_value_get(field, EINA_FALSE)));
   v = eolian_expression_eval(exp, EOLIAN_MASK_ALL);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != 15);

   fail_if(!(tdl = eolian_unit_enum_by_name_get(unit, "Baz")));

   fail_if(!(field = eolian_typedecl_enum_field_get(tdl, "flag1")));
   fail_if(!(exp = eolian_typedecl_enum_field_value_get(field, EINA_FALSE)));
   v = eolian_expression_eval(exp, EOLIAN_MASK_ALL);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != (1 << 0));

   fail_if(!(field = eolian_typedecl_enum_field_get(tdl, "flag2")));
   fail_if(!(exp = eolian_typedecl_enum_field_value_get(field, EINA_FALSE)));
   v = eolian_expression_eval(exp, EOLIAN_MASK_ALL);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != (1 << 1));

   fail_if(!(field = eolian_typedecl_enum_field_get(tdl, "flag3")));
   fail_if(!(exp = eolian_typedecl_enum_field_value_get(field, EINA_FALSE)));
   v = eolian_expression_eval(exp, EOLIAN_MASK_ALL);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != (1 << 2));

   // Serialized operators match the source
   fail_if(!(field = eolian_typedecl_enum_field_get(tdl, "flag2")));
   fail_if(!(exp = eolian_typedecl_enum_field_value_get(field, EINA_FALSE)));
   name = eolian_expression_serialize(exp);
   ck_assert_str_eq(name, "1 << 1");
   eina_stringshare_del(name);

   fail_if(!(var = eolian_unit_constant_by_name_get(unit, "Inverted")));
   fail_if(!(exp = eolian_constant_value_get(var)));
   name = eolian_expression_serialize(exp);
   ck_assert_str_eq(name, "~1");
   eina_stringshare_del(name);

   fail_if(!(tdl = eolian_unit_enum_by_name_get(unit, "Name.Spaced")));
   fail_if(!(field = eolian_typedecl_enum_field_get(tdl, "pants")));

   cname = eolian_typedecl_enum_field_c_constant_get(field);
   fail_if(strcmp(cname, "NAME_SPACED_PANTS"));
   eina_stringshare_del(cname);

   fail_if(!(var = eolian_unit_constant_by_name_get(unit, "Bah")));
   fail_if(!(type = eolian_constant_type_get(var)));
   fail_if(!(name = eolian_type_short_name_get(type)));
   fail_if(strcmp(name, "Baz"));
   fail_if(!(exp = eolian_constant_value_get(var)));
   v = eolian_expression_eval(exp, EOLIAN_MASK_ALL);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != (1 << 0));

   fail_if(!(var = eolian_unit_constant_by_name_get(unit, "Pants")));
   fail_if(!(exp = eolian_constant_value_get(var)));
   v = eolian_expression_eval(exp, EOLIAN_MASK_ALL);
   fail_if(v.type != EOLIAN_EXPR_INT);
   fail_if(v.value.i != 5);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_class_funcs)
{
   const Eolian_Function *fid = NULL;
   const Eolian_Class *class;
   const Eolian_Unit *unit;

   Eolian_State *eos = eolian_state_new();
   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "class_funcs.eo")));
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Class_Funcs")));

   /* Class properties */
   fail_if(eolian_class_function_by_name_get(class, "a", EOLIAN_PROPERTY));
   fail_if(!(fid = eolian_class_function_by_name_get(class, "a", EOLIAN_PROP_GET)));
   fail_if(!eolian_function_is_static(fid));
   fail_if(!(fid = eolian_class_function_by_name_get(class, "b", EOLIAN_PROP_GET)));
   fail_if(eolian_function_is_static(fid));

   /* Class methods */
   fail_if(!(fid = eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD)));
   fail_if(!eolian_function_is_static(fid));
   fail_if(eolian_function_scope_get(fid, EOLIAN_METHOD) != EOLIAN_SCOPE_PUBLIC);
   fail_if(!(fid = eolian_class_function_by_name_get(class, "bar", EOLIAN_METHOD)));
   fail_if(eolian_function_is_static(fid));
   fail_if(eolian_function_scope_get(fid, EOLIAN_METHOD) != EOLIAN_SCOPE_PUBLIC);
   fail_if(!(fid = eolian_class_function_by_name_get(class, "baz", EOLIAN_METHOD)));
   fail_if(!eolian_function_is_static(fid));
   fail_if(eolian_function_scope_get(fid, EOLIAN_METHOD) != EOLIAN_SCOPE_PROTECTED);
   fail_if(!(fid = eolian_class_function_by_name_get(class, "bah", EOLIAN_METHOD)));
   fail_if(eolian_function_is_static(fid));
   fail_if(eolian_function_scope_get(fid, EOLIAN_METHOD) != EOLIAN_SCOPE_PROTECTED);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_free_func)
{
   const Eolian_Class *class;
   const Eolian_Typedecl *tdl;
   const Eolian_Unit *unit;

   Eolian_State *eos = eolian_state_new();

   /* Parsing */
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "free_func.eo")));

   /* Check that the class Dummy is still readable */
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Free_Func")));
   fail_if(!eolian_class_function_by_name_get(class, "foo", EOLIAN_METHOD));

   /* regular struct */
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Named1")));
   fail_if(eolian_typedecl_free_func_get(tdl));
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Named2")));
   fail_if(strcmp(eolian_typedecl_free_func_get(tdl), "test_free"));

   /* opaque struct */
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Opaque1")));
   fail_if(eolian_typedecl_free_func_get(tdl));
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Opaque2")));
   fail_if(strcmp(eolian_typedecl_free_func_get(tdl), "opaque_free"));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_import)
{
   const Eolian_Class *class;
   const Eolian_Typedecl *tdl;
   const Eolian_Unit *unit;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   fail_if(!(unit = eolian_state_file_parse(eos, "import.eo")));
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Import")));

   fail_if(!(tdl = eolian_unit_alias_by_name_get(unit, "Imported")));
   fail_if(strcmp(eolian_object_file_get((const Eolian_Object *)tdl), "import_types.eot"));

   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Imported_Struct")));
   fail_if(strcmp(eolian_object_file_get((const Eolian_Object *)tdl), "import_types.eot"));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_docs)
{
   const Eolian_Typedecl *tdl;
   const Eolian_Class *class;
   const Eolian_Event *event;
   const Eolian_Constant *var;
   const Eolian_Function *fid;
   const Eolian_Documentation *doc;
   const Eolian_Function_Parameter *par;
   const Eolian_Struct_Type_Field *sfl;
   const Eolian_Enum_Type_Field *efl;
   const Eolian_Unit *unit;
   Eina_Iterator *itr;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   fail_if(!(unit = eolian_state_file_parse(eos, "eo_docs.eo")));

   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Foo")));
   fail_if(!(doc = eolian_typedecl_documentation_get(tdl)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "This is struct Foo. It does stuff."));
   fail_if(strcmp(eolian_documentation_description_get(doc),
                  "Note: This is a note.\n\n"
                  "This is a longer description for struct Foo.\n\n"
                  "Warning: This is a warning. You can only use Warning: "
                  "and Note: at the beginning of a paragraph.\n\n"
                  "This is another paragraph."));
   fail_if(strcmp(eolian_documentation_since_get(doc),
                  "1.66"));

   const char *sdesc = eolian_documentation_description_get(doc);
   Eina_List *sdoc = eolian_documentation_string_split(sdesc);

   char *dpar = eina_list_data_get(sdoc);
   fail_if(strcmp(dpar, "Note: This is a note."));
   sdoc = eina_list_remove_list(sdoc, sdoc);
   dpar = eina_list_data_get(sdoc);
   fail_if(strcmp(dpar, "This is a longer description for struct Foo."));
   EINA_LIST_FREE(sdoc, dpar)
     free(dpar);

   const char *tdoc = "Note: This is $something, see @pants, "
                      "@Eo_Docs.meth, \\@ref foo and @[Things.Stuffs.foo,bar].";

   Eolian_Doc_Token tok;
   eolian_doc_token_init(&tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_UNKNOWN);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_MARK_NOTE);
   char *txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, "Note: "));
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_TEXT);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, "This is "));
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_MARKUP_MONOSPACE);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, "something"));
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_TEXT);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, ", see "));
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_REF);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, "pants"));
   fail_if(eolian_doc_token_ref_resolve(&tok, eos, NULL, NULL) != EOLIAN_OBJECT_CONSTANT);
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_TEXT);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, ", "));
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_REF);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, "Eo_Docs.meth"));
   fail_if(eolian_doc_token_ref_resolve(&tok, eos, NULL, NULL) != EOLIAN_OBJECT_FUNCTION);
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_TEXT);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, ", @ref foo and "));
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_REF);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, "[Things.Stuffs.foo,bar]"));
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(tdoc[0] != '\0');
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_TEXT);
   txt = eolian_doc_token_text_get(&tok);
   fail_if(strcmp(txt, "."));
   free(txt);
   tdoc = eolian_documentation_tokenize(tdoc, &tok);
   fail_if(tdoc != NULL);
   fail_if(eolian_doc_token_type_get(&tok) != EOLIAN_DOC_TOKEN_UNKNOWN);

   fail_if(!(sfl = eolian_typedecl_struct_field_get(tdl, "field1")));
   fail_if(!(doc = eolian_typedecl_struct_field_documentation_get(sfl)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Field documentation."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(sfl = eolian_typedecl_struct_field_get(tdl, "field2")));
   fail_if(eolian_typedecl_struct_field_documentation_get(sfl));

   fail_if(!(sfl = eolian_typedecl_struct_field_get(tdl, "field3")));
   fail_if(!(doc = eolian_typedecl_struct_field_documentation_get(sfl)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Another field documentation."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(tdl = eolian_unit_enum_by_name_get(unit, "Bar")));
   fail_if(!(doc = eolian_typedecl_documentation_get(tdl)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Docs for enum Bar."));
   fail_if(eolian_documentation_description_get(doc));
   fail_if(strcmp(eolian_documentation_since_get(doc),
                  "1.55"));

   fail_if(!(efl = eolian_typedecl_enum_field_get(tdl, "blah")));
   fail_if(eolian_typedecl_enum_field_documentation_get(efl));

   fail_if(!(efl = eolian_typedecl_enum_field_get(tdl, "foo")));
   fail_if(!(doc = eolian_typedecl_enum_field_documentation_get(efl)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Docs for foo."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(efl = eolian_typedecl_enum_field_get(tdl, "bar")));
   fail_if(!(doc = eolian_typedecl_enum_field_documentation_get(efl)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Docs for bar."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(tdl = eolian_unit_alias_by_name_get(unit, "Alias")));
   fail_if(!(doc = eolian_typedecl_documentation_get(tdl)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Docs for typedef."));
   fail_if(strcmp(eolian_documentation_description_get(doc),
                  "More docs for typedef. See @Bar."));
   fail_if(strcmp(eolian_documentation_since_get(doc),
                  "1.1337"));

   fail_if(!(var = eolian_unit_constant_by_name_get(unit, "pants")));
   fail_if(!(doc = eolian_constant_documentation_get(var)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Docs for var."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Opaque")));
   fail_if(!(doc = eolian_typedecl_documentation_get(tdl)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Opaque struct docs. See @Foo for another struct."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Eo_Docs")));
   fail_if(!(doc = eolian_class_documentation_get(class)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Docs for class."));
   fail_if(strcmp(eolian_documentation_description_get(doc),
                  "More docs for class. Testing references now. "
                  "@Foo @Bar @Alias @pants @Eo_Docs.meth @Eo_Docs.prop "
                  "@Eo_Docs.prop.get @Eo_Docs.prop.set @Foo.field1 @Bar.foo @Eo_Docs"));

   fail_if(!(fid = eolian_class_function_by_name_get(class, "meth", EOLIAN_METHOD)));
   const Eolian_Implement *fimp = eolian_function_implement_get(fid);
   fail_if(!(doc = eolian_implement_documentation_get(fimp, EOLIAN_METHOD)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Method documentation."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(itr = eolian_function_parameters_get(fid)));

   fail_if(!eina_iterator_next(itr, (void**)&par));
   fail_if(!(doc = eolian_parameter_documentation_get(par)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Param documentation."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!eina_iterator_next(itr, (void**)&par));
   fail_if(eolian_parameter_documentation_get(par));

   fail_if(!eina_iterator_next(itr, (void**)&par));
   fail_if(!(doc = eolian_parameter_documentation_get(par)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Another param documentation."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(eina_iterator_next(itr, (void**)&par));
   eina_iterator_free(itr);

   fail_if(!(doc = eolian_function_return_documentation_get(fid, EOLIAN_METHOD)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Return documentation."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(fid = eolian_class_function_by_name_get(class, "prop", EOLIAN_PROPERTY)));
   fimp = eolian_function_implement_get(fid);
   fail_if(!(doc = eolian_implement_documentation_get(fimp, EOLIAN_PROPERTY)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Property common documentation."));
   fail_if(eolian_documentation_description_get(doc));
   fail_if(strcmp(eolian_documentation_since_get(doc),
                  "1.66"));
   fail_if(!(doc = eolian_implement_documentation_get(fimp, EOLIAN_PROP_GET)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Get documentation."));
   fail_if(eolian_documentation_description_get(doc));
   fail_if(!(doc = eolian_implement_documentation_get(fimp, EOLIAN_PROP_SET)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Set documentation."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(itr = eolian_property_values_get(fid, EOLIAN_PROP_GET)));

   fail_if(!eina_iterator_next(itr, (void**)&par));
   fail_if(!(doc = eolian_parameter_documentation_get(par)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Value documentation."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(eina_iterator_next(itr, (void**)&par));
   eina_iterator_free(itr);

   fail_if(!(event = eolian_class_event_by_name_get(class, "clicked")));
   fail_if(!(doc = eolian_event_documentation_get(event)));
   fail_if(strcmp(eolian_documentation_summary_get(doc),
                  "Event docs."));
   fail_if(eolian_documentation_description_get(doc));

   fail_if(!(fid = eolian_class_function_by_name_get(class, "no_doc_meth", EOLIAN_METHOD)));
   fail_if(!(fimp = eolian_function_implement_get(fid)));
   fail_if((doc = eolian_implement_documentation_get(fimp, EOLIAN_METHOD)));

   fail_if(!(fid = eolian_class_function_by_name_get(class, "doc_with_empty_doc", EOLIAN_METHOD)));
   fail_if(!(fimp = eolian_function_implement_get(fid)));
   fail_if(!(doc = eolian_implement_documentation_get(fimp, EOLIAN_METHOD)));
   fail_if(eolian_documentation_summary_get(doc));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_function_types)
{
   const Eolian_Typedecl *decl = NULL;
   const Eolian_Typedecl *arg_decl = NULL;
   const Eolian_Type *type = NULL;
   const Eolian_Function *fid = NULL;
   const Eolian_Function_Parameter *param = NULL;
   const Eolian_Unit *unit = NULL;
   Eina_Iterator *iter = NULL;
   const char* type_name = NULL;
   void *dummy;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   /* Parsing */
   fail_if(!(unit = eolian_state_file_parse(eos, "function_types.eot")));

   /* void func(void); */
   fail_if(!(decl = eolian_unit_alias_by_name_get(unit, "VoidFunc")));
   fail_if(eolian_typedecl_type_get(decl) != EOLIAN_TYPEDECL_FUNCTION_POINTER);

   fail_if(!(fid = eolian_typedecl_function_pointer_get(decl)));
   fail_if(eolian_function_type_get(fid) != EOLIAN_FUNCTION_POINTER);

   fail_if((eolian_function_return_type_get(fid, EOLIAN_FUNCTION_POINTER))); // void is null_return_type?
   fail_if((eolian_function_parameters_get(fid)));

   /* Function pointer with return and parameters */
   fail_if(!(decl = eolian_unit_alias_by_name_get(unit, "SimpleFunc")));
   fail_if(eolian_typedecl_type_get(decl) != EOLIAN_TYPEDECL_FUNCTION_POINTER);

   fail_if(!(fid = eolian_typedecl_function_pointer_get(decl)));
   fail_if(eolian_function_type_get(fid) != EOLIAN_FUNCTION_POINTER);
   fail_if(strcmp(eolian_function_name_get(fid), "SimpleFunc"));

   fail_if(!(type = eolian_function_return_type_get(fid, EOLIAN_FUNCTION_POINTER))); // void is null_return_type?
   fail_if(!(type_name = eolian_function_return_c_type_get(fid, EOLIAN_FUNCTION_POINTER)));
   fail_if(strcmp(type_name, "const char *"));
   fail_if(!(iter = (eolian_function_parameters_get(fid))));

   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "a"));
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(!(type_name = eolian_parameter_c_type_get(param, EINA_FALSE)));
   fail_if(strcmp(type_name, "int"));

   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "b"));
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(!(type_name = eolian_parameter_c_type_get(param, EINA_FALSE)));
   fail_if(strcmp(type_name, "double"));

   fail_if(eina_iterator_next(iter, &dummy));

   /* Function pointer with parameter attributes (in/out) */
   fail_if(!(decl = eolian_unit_alias_by_name_get(unit, "ComplexFunc")));
   fail_if(eolian_typedecl_type_get(decl) != EOLIAN_TYPEDECL_FUNCTION_POINTER);

   fail_if(!(fid = eolian_typedecl_function_pointer_get(decl)));
   fail_if(eolian_function_type_get(fid) != EOLIAN_FUNCTION_POINTER);

   fail_if(!(type = eolian_function_return_type_get(fid, EOLIAN_FUNCTION_POINTER)));
   fail_if(!(type_name = eolian_function_return_c_type_get(fid, EOLIAN_FUNCTION_POINTER)));
   fail_if(strcmp(type_name, "double"));
   fail_if(!(iter = (eolian_function_parameters_get(fid))));

   /* in string */
   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "c"));
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_IN);
   fail_if(eolian_parameter_is_move(param));
   fail_if(!(type_name = eolian_parameter_c_type_get(param, EINA_FALSE)));
   fail_if(strcmp(type_name, "const char *"));

   /*out own string */
   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "d"));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_OUT);
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(!eolian_parameter_is_move(param));
   fail_if(!(type_name = eolian_parameter_c_type_get(param, EINA_FALSE)));
   fail_if(strcmp(type_name, "char *"));

   fail_if(eina_iterator_next(iter, &dummy));

   /* Function pointer whose return carries qualifiers */
   fail_if(!(decl = eolian_unit_alias_by_name_get(unit, "OwnedFunc")));
   fail_if(!(fid = eolian_typedecl_function_pointer_get(decl)));
   fail_if(!(type_name = eolian_function_return_c_type_get(fid, EOLIAN_FUNCTION_POINTER)));
   fail_if(strcmp(type_name, "char *"));
   fail_if(!eolian_function_return_is_move(fid, EOLIAN_FUNCTION_POINTER));
   fail_if(eolian_function_return_allow_unused(fid, EOLIAN_FUNCTION_POINTER));

   /* Function pointer receiving another function pointer */
   fail_if(!(decl = eolian_unit_alias_by_name_get(unit, "FuncAsArgFunc")));
   fail_if(eolian_typedecl_type_get(decl) != EOLIAN_TYPEDECL_FUNCTION_POINTER);

   fail_if(!(fid = eolian_typedecl_function_pointer_get(decl)));
   fail_if(eolian_function_type_get(fid) != EOLIAN_FUNCTION_POINTER);

   fail_if(eolian_function_return_type_get(fid, EOLIAN_FUNCTION_POINTER));

   fail_if(!(iter = (eolian_function_parameters_get(fid))));

   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "cb"));
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_IN);
   fail_if(eolian_parameter_is_move(param));
   fail_if(!(type_name = eolian_type_short_name_get(type)));
   fail_if(strcmp(type_name, "VoidFunc"));
   fail_if(!(arg_decl = eolian_type_typedecl_get(type)));
   fail_if(eolian_typedecl_type_get(arg_decl) != EOLIAN_TYPEDECL_FUNCTION_POINTER);

   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "another_cb"));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_IN);
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(eolian_parameter_is_move(param));
   fail_if(eolian_type_type_get(type) != EOLIAN_TYPE_REGULAR);
   fail_if(!(type_name = eolian_type_short_name_get(type)));
   fail_if(strcmp(type_name, "SimpleFunc"));
   fail_if(!(arg_decl = eolian_type_typedecl_get(type)));
   fail_if(eolian_typedecl_type_get(arg_decl) != EOLIAN_TYPEDECL_FUNCTION_POINTER);

   fail_if(eina_iterator_next(iter, &dummy));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_function_as_arguments)
{
   const Eolian_Class *cls = NULL;
   const Eolian_Function *fid = NULL;
   const Eolian_Type *type = NULL;
   const Eolian_Typedecl *arg_decl = NULL;
   const Eolian_Function_Parameter *param = NULL;
   const Eolian_Unit *unit = NULL;
   Eina_Iterator *iter = NULL;
   const char *type_name = NULL;
   void *dummy;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   fail_if(!(unit = eolian_state_file_parse(eos, "function_as_argument.eo")));

   fail_if(!(cls = eolian_unit_class_by_name_get(unit, "Function_As_Argument")));

   fail_if(!(fid = eolian_class_function_by_name_get(cls, "set_cb", EOLIAN_METHOD)));

   fail_if(!(iter = (eolian_function_parameters_get(fid))));

   fail_if(!(eina_iterator_next(iter, (void**)&param)));
   fail_if(strcmp(eolian_parameter_name_get(param), "cb"));
   fail_if(!(type = eolian_parameter_type_get(param)));
   fail_if(eolian_parameter_direction_get(param) != EOLIAN_PARAMETER_IN);
   fail_if(eolian_parameter_is_move(param));
   fail_if(!(type_name = eolian_type_short_name_get(type)));
   fail_if(strcmp(type_name, "SimpleFunc"));
   fail_if(!(arg_decl = eolian_type_typedecl_get(type)));
   fail_if(eolian_typedecl_type_get(arg_decl) != EOLIAN_TYPEDECL_FUNCTION_POINTER);

   fail_if(eina_iterator_next(iter, &dummy));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_parts)
{
   const Eolian_Unit *unit;
   const Eolian_Class *cls;
   Eina_Iterator *iter;
   Eolian_Part *part;
   int i = 0;

   static const char *part_classes[] = {
      "Override", "Parts"
   };

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   fail_if(!(unit = eolian_state_file_parse(eos, "parts.eo")));

   fail_if(!(cls = eolian_unit_class_by_name_get(unit, "Parts")));

   fail_if(!(iter = eolian_class_parts_get(cls)));

   EINA_ITERATOR_FOREACH(iter, part)
     {
        const Eolian_Documentation *doc;
        const Eolian_Class *klass;
        char pattern[24];

        sprintf(pattern, "part%d", i + 1);
        ck_assert_str_eq(pattern, eolian_part_name_get(part));

        sprintf(pattern, "Part %d", i + 1);
        fail_if(!(doc = eolian_part_documentation_get(part)));
        ck_assert_str_eq(pattern, eolian_documentation_summary_get(doc));

        fail_if(!(klass = eolian_part_class_get(part)));
        ck_assert_str_eq(part_classes[i], eolian_class_short_name_get(klass));

        fail_if(eolian_part_is_beta(part) && (i == 0));

        i++;
     }
   eina_iterator_free(iter);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_styles)
{
   const Eolian_Unit *unit;
   const Eolian_Class *cls;
   Eina_Iterator *iter;
   Eolian_Style *style;
   int i = 0;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "styles.eo")));
   fail_if(!(cls = eolian_unit_class_by_name_get(unit, "Styles")));

   fail_if(!(iter = eolian_class_styles_get(cls)));
   EINA_ITERATOR_FOREACH(iter, style)
     {
        const Eolian_Documentation *doc;
        char pattern[24];

        sprintf(pattern, "style%d", i + 1);
        ck_assert_str_eq(pattern, eolian_style_name_get(style));
        ck_assert_int_eq(eolian_object_type_get(EOLIAN_OBJECT(style)), EOLIAN_OBJECT_STYLE);

        sprintf(pattern, "Style %d", i + 1);
        fail_if(!(doc = eolian_style_documentation_get(style)));
        ck_assert_str_eq(pattern, eolian_documentation_summary_get(doc));

        ck_assert_int_eq(eolian_style_is_beta(style), i == 1);
        i++;
     }
   eina_iterator_free(iter);
   ck_assert_int_eq(i, 2);

   /* the same style twice is refused */
   fail_if(eolian_state_file_parse(eos, "styles_dup.eo"));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_deprecated)
{
   const Eolian_Unit *unit;
   const Eolian_Class *cls;
   const Eolian_Function *fid;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "styles.eo")));
   fail_if(!(cls = eolian_unit_class_by_name_get(unit, "Styles")));

   fail_if(!(fid = eolian_class_function_by_name_get(cls, "old_way", EOLIAN_METHOD)));
   fail_if(!eolian_function_is_deprecated(fid));
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "new_way", EOLIAN_METHOD)));
   fail_if(eolian_function_is_deprecated(fid));
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "old_prop", EOLIAN_PROP_GET)));
   fail_if(!eolian_function_is_deprecated(fid));

   eolian_state_free(eos);
}
EFL_END_TEST

/* @construct_only is a constructor qualifier, in any order next to
   @optional. The function is restricted for the class declaring it and the
   classes inheriting from it, but only the setter of a property. */
EFL_START_TEST(eolian_construct_only)
{
   const Eolian_Unit *unit;
   const Eolian_Class *cls, *child;
   const Eolian_Constructor *ctor;
   const Eolian_Function *fid;
   Eina_Iterator *iter;
   Eina_Bool expected_opt[] = { EINA_FALSE, EINA_TRUE, EINA_TRUE, EINA_TRUE, EINA_TRUE };
   Eina_Bool expected_co[] = { EINA_TRUE, EINA_TRUE, EINA_TRUE, EINA_TRUE, EINA_FALSE };
   int i = 0;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "construct_only_child.eo")));
   fail_if(!(cls = eolian_unit_class_by_name_get(unit, "Construct_Only")));
   fail_if(!(child = eolian_unit_class_by_name_get(unit, "Construct_Only_Child")));

   /* both qualifier orders, and the full name form without the qualifier */
   fail_if(!(iter = eolian_class_constructors_get(cls)));
   EINA_ITERATOR_FOREACH(iter, ctor)
     {
        ck_assert_int_lt(i, 5);
        ck_assert_int_eq(eolian_constructor_is_optional(ctor), expected_opt[i]);
        ck_assert_int_eq(eolian_constructor_is_construct_only(ctor), expected_co[i]);
        i++;
     }
   eina_iterator_free(iter);
   ck_assert_int_eq(i, 5);

   /* a property is restricted through its setter only */
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "name", EOLIAN_PROP_SET)));
   fail_if(!eolian_function_is_construct_only(fid, EOLIAN_PROP_SET));
   fail_if(!eolian_function_is_construct_only(fid, EOLIAN_PROPERTY));
   fail_if(eolian_function_is_construct_only(fid, EOLIAN_PROP_GET));
   fail_if(eolian_function_is_construct_only(fid, EOLIAN_UNRESOLVED));
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "size", EOLIAN_PROPERTY)));
   fail_if(!eolian_function_is_construct_only(fid, EOLIAN_PROP_SET));
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "configure", EOLIAN_METHOD)));
   fail_if(!eolian_function_is_construct_only(fid, EOLIAN_METHOD));
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "reset", EOLIAN_METHOD)));
   fail_if(!eolian_function_is_construct_only(fid, EOLIAN_METHOD));
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "level", EOLIAN_PROPERTY)));
   fail_if(eolian_function_is_construct_only(fid, EOLIAN_PROP_SET));
   fail_if(eolian_function_is_construct_only(fid, EOLIAN_PROPERTY));

   /* a property of the function: it is the same one the child inherits,
      and the child's own is marked by the child */
   fail_if(!(fid = eolian_class_function_by_name_get(child, "own_size", EOLIAN_PROP_SET)));
   fail_if(!eolian_function_is_construct_only(fid, EOLIAN_PROP_SET));
   fail_if(eolian_function_is_construct_only(fid, EOLIAN_PROP_GET));

   /* the child lists an inherited function without the qualifier, which
      does not lift the restriction its parent declared */
   fail_if(!(iter = eolian_class_constructors_get(child)));
   fail_if(!eina_iterator_next(iter, (void **)&ctor));
   fail_if(eolian_constructor_is_construct_only(ctor));
   fail_if(!eina_iterator_next(iter, (void **)&ctor));
   fail_if(!eolian_constructor_is_construct_only(ctor));
   eina_iterator_free(iter);

   /* NULL inputs */
   fail_if(eolian_function_is_construct_only(NULL, EOLIAN_PROP_SET));
   fail_if(eolian_constructor_is_construct_only(NULL));

   eolian_state_free(eos);
}
EFL_END_TEST

static void
_construct_only_error_cb(const Eolian_Object *obj EINA_UNUSED, const char *msg, void *data)
{
   Eina_Strbuf *sb = data;
   eina_strbuf_append(sb, msg);
   eina_strbuf_append_char(sb, '\n');
}

/* Each file is valid but for its @construct_only, and is refused for that
   reason only: the message is checked. */
EFL_START_TEST(eolian_construct_only_invalid)
{
   static const struct { const char *file, *msg; } bad[] = {
      { "construct_only_foreign.eo", "is declared by 'Construct_Only', not by 'Construct_Only_Foreign'" },
      { "construct_only_noset.eo", "it has no setter" },
      { "construct_only_static.eo", "it is static or const" },
      { "construct_only_const.eo", "it is static or const" },
      { "construct_only_double.eo", "double construct_only qualifier" },
      { "construct_only_double_opt.eo", "double optional qualifier" },
   };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(bad); i++)
     {
        Eina_Strbuf *sb = eina_strbuf_new();
        Eolian_State *eos = eolian_state_new();

        eolian_state_error_cb_set(eos, _construct_only_error_cb);
        eolian_state_error_data_set(eos, sb);
        fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
        fail_if(eolian_state_file_parse(eos, bad[i].file));
        ck_assert_msg(!!strstr(eina_strbuf_string_get(sb), bad[i].msg),
                      "%s: unexpected error '%s'", bad[i].file, eina_strbuf_string_get(sb));

        eolian_state_free(eos);
        eina_strbuf_free(sb);
     }
}
EFL_END_TEST

/* @since(MAJOR.MINOR) is a constructor qualifier, in any order next to
   @optional and @construct_only, kept as written: 1.100 is not 1.10. */
EFL_START_TEST(eolian_constructor_since)
{
   static const char *expected[] = { NULL, "1.30", "1.100" };
   const Eolian_Unit *unit;
   const Eolian_Class *cls;
   const Eolian_Constructor *ctor;
   Eina_Iterator *iter;
   unsigned int i = 0;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "constructor_since.eo")));
   fail_if(!(cls = eolian_unit_class_by_name_get(unit, "Constructor_Since")));
   fail_if(!(iter = eolian_class_constructors_get(cls)));
   EINA_ITERATOR_FOREACH(iter, ctor)
     {
        ck_assert_int_lt(i, EINA_C_ARRAY_LENGTH(expected));
        if (expected[i])
          ck_assert_str_eq(eolian_constructor_since_get(ctor), expected[i]);
        else
          fail_if(eolian_constructor_since_get(ctor));
        ck_assert_int_eq(eolian_constructor_is_optional(ctor), EINA_TRUE);
        ck_assert_int_eq(eolian_constructor_is_construct_only(ctor), (i == 2));
        i++;
     }
   eina_iterator_free(iter);
   ck_assert_int_eq(i, EINA_C_ARRAY_LENGTH(expected));

   fail_if(eolian_constructor_since_get(NULL));

   eolian_state_free(eos);
}
EFL_END_TEST

#ifndef _WIN32
/* The lexer rewrites the digits of a float to the decimal point of the
   locale, so under a comma locale 1.30 reaches the parser as 1,30. The locale
   is compiled with localedef when the system has none installed. */
EFL_START_TEST(eolian_constructor_since_comma_locale)
{
   static const char *expected[] = { NULL, "1.30", "1.100" };
   const Eolian_Unit *unit;
   const Eolian_Class *cls;
   const Eolian_Constructor *ctor;
   Eina_Iterator *iter;
   Eolian_State *eos;
   char locpath[PATH_MAX], cmd[PATH_MAX + 128];
   Eina_Bool built = EINA_FALSE;
   unsigned int i = 0;

   if (!setlocale(LC_NUMERIC, "de_DE.UTF-8"))
     {
        snprintf(locpath, sizeof(locpath), "%s/eolian_locale_XXXXXX", eina_environment_tmp_get());
        fail_if(!mkdtemp(locpath));
        built = EINA_TRUE;
        snprintf(cmd, sizeof(cmd), "localedef -i de_DE -f UTF-8 '%s/de_DE.UTF-8' >/dev/null 2>&1", locpath);
        setenv("LOCPATH", locpath, 1);
        if (system(cmd) || !setlocale(LC_NUMERIC, "de_DE.UTF-8"))
          {
             fprintf(stderr, "no comma locale available, skipping\n");
             goto cleanup;
          }
     }
   ck_assert_int_eq(localeconv()->decimal_point[0], ',');

   eos = eolian_state_new();
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "constructor_since.eo")));
   fail_if(!(cls = eolian_unit_class_by_name_get(unit, "Constructor_Since")));
   fail_if(!(iter = eolian_class_constructors_get(cls)));
   EINA_ITERATOR_FOREACH(iter, ctor)
     {
        ck_assert_int_lt(i, EINA_C_ARRAY_LENGTH(expected));
        if (expected[i])
          ck_assert_str_eq(eolian_constructor_since_get(ctor), expected[i]);
        else
          fail_if(eolian_constructor_since_get(ctor));
        i++;
     }
   eina_iterator_free(iter);
   ck_assert_int_eq(i, EINA_C_ARRAY_LENGTH(expected));
   eolian_state_free(eos);

cleanup:
   setlocale(LC_NUMERIC, "C");
   if (built)
     {
        unsetenv("LOCPATH");
        snprintf(cmd, sizeof(cmd), "rm -rf '%s'", locpath);
        fail_if(system(cmd));
     }
}
EFL_END_TEST
#endif

EFL_START_TEST(eolian_constructor_since_invalid)
{
   static const struct { const char *file, *msg; } bad[] = {
      { "constructor_since_double.eo", "double since qualifier" },
      { "constructor_since_major_only.eo", "expected MAJOR.MINOR" },
      { "constructor_since_float.eo", "expected MAJOR.MINOR" },
      { "constructor_since_patch.eo", "malformed number" },
      { "constructor_since_word.eo", "<number>' expected" },
      { "constructor_since_open.eo", "'(' expected" },
   };
   unsigned int i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(bad); i++)
     {
        Eina_Strbuf *sb = eina_strbuf_new();
        Eolian_State *eos = eolian_state_new();

        eolian_state_error_cb_set(eos, _construct_only_error_cb);
        eolian_state_error_data_set(eos, sb);
        fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
        fail_if(eolian_state_file_parse(eos, bad[i].file));
        ck_assert_msg(!!strstr(eina_strbuf_string_get(sb), bad[i].msg),
                      "%s: unexpected error '%s'", bad[i].file, eina_strbuf_string_get(sb));

        eolian_state_free(eos);
        eina_strbuf_free(sb);
     }
}
EFL_END_TEST

EFL_START_TEST(eolian_event_notify)
{
   static const struct
   {
      const char *file, *msg;
   } bad[] = {
      { "notify_no_getter.eo", "has no getter" },
      { "notify_method.eo", "is a method" },
      { "notify_unknown.eo", "no property 'nothing_here'" },
      { "notify_beta.eo", "is beta" },
      { "notify_protected_getter.eo", "getter is not public" },
      { "notify_dup.eo", "twice" },
      { "notify_double.eo", "double notify qualifier" },
      { "notify_double_deferred.eo", "double deferred qualifier" },
      { "notify_empty.eo", "" },
      { "notify_bad_class.eo", "no property 'Nope.value'" },
      { "notify_keys.eo", "property 'keyed' has keys" },
      { "notify_deferred_alone.eo", "@deferred requires @notify" },
   };
   const Eolian_Class *class;
   const Eolian_Event *ev;
   const Eolian_Function *fn;
   const Eolian_Unit *unit;
   Eina_Iterator *iter, *props;
   unsigned int i;

   Eolian_State *eos = eolian_state_new();
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "notify.eo")));
   fail_if(!(class = eolian_unit_class_by_name_get(unit, "Notify")));
   fail_if(!(iter = eolian_class_events_get(class)));

   // changed @notify(value)
   fail_if(!eina_iterator_next(iter, (void**)&ev));
   fail_if(strcmp(eolian_event_name_get(ev), "changed"));
   fail_if(!(props = eolian_event_notified_properties_get(ev)));
   fail_if(!eina_iterator_next(props, (void**)&fn));
   fail_if(strcmp(eolian_function_name_get(fn), "value"));
   fail_if(eolian_function_type_get(fn) != EOLIAN_PROPERTY);
   fail_if(eina_iterator_next(props, (void**)&fn));
   eina_iterator_free(props);
   fail_if(eolian_event_notify_is_deferred(ev));

   // both @notify(value, other) @deferred
   fail_if(!eina_iterator_next(iter, (void**)&ev));
   fail_if(strcmp(eolian_event_name_get(ev), "both"));
   fail_if(!(props = eolian_event_notified_properties_get(ev)));
   fail_if(!eina_iterator_next(props, (void**)&fn));
   fail_if(strcmp(eolian_function_name_get(fn), "value"));
   fail_if(!eina_iterator_next(props, (void**)&fn));
   fail_if(strcmp(eolian_function_name_get(fn), "other"));
   fail_if(eina_iterator_next(props, (void**)&fn));
   eina_iterator_free(props);
   fail_if(!eolian_event_notify_is_deferred(ev));

   // qualified @notify(Notify_Base.inherited_prop)
   fail_if(!eina_iterator_next(iter, (void**)&ev));
   fail_if(strcmp(eolian_event_name_get(ev), "qualified"));
   fail_if(!(props = eolian_event_notified_properties_get(ev)));
   fail_if(!eina_iterator_next(props, (void**)&fn));
   fail_if(strcmp(eolian_function_name_get(fn), "inherited_prop"));
   fail_if(strcmp(eolian_class_name_get(eolian_function_class_get(fn)), "Notify_Base"));
   fail_if(eina_iterator_next(props, (void**)&fn));
   eina_iterator_free(props);
   fail_if(eolian_event_notify_is_deferred(ev));

   // inherited @notify(inherited_prop), found by the unqualified name
   fail_if(!eina_iterator_next(iter, (void**)&ev));
   fail_if(strcmp(eolian_event_name_get(ev), "inherited"));
   fail_if(!(props = eolian_event_notified_properties_get(ev)));
   fail_if(!eina_iterator_next(props, (void**)&fn));
   fail_if(strcmp(eolian_class_name_get(eolian_function_class_get(fn)), "Notify_Base"));
   eina_iterator_free(props);

   // qualifiers in any order, mixed with the older ones
   fail_if(!eina_iterator_next(iter, (void**)&ev));
   fail_if(strcmp(eolian_event_name_get(ev), "reversed"));
   fail_if(!eolian_event_is_hot(ev));
   fail_if(!eolian_event_is_restart(ev));
   fail_if(!eolian_event_notify_is_deferred(ev));
   fail_if(!(props = eolian_event_notified_properties_get(ev)));
   fail_if(!eina_iterator_next(props, (void**)&fn));
   fail_if(strcmp(eolian_function_name_get(fn), "other"));
   eina_iterator_free(props);

   // plain: nothing notified, not deferred
   fail_if(!eina_iterator_next(iter, (void**)&ev));
   fail_if(strcmp(eolian_event_name_get(ev), "plain"));
   fail_if(!(props = eolian_event_notified_properties_get(ev)));
   fail_if(eina_iterator_next(props, (void**)&fn));
   eina_iterator_free(props);
   fail_if(eolian_event_notified_properties_get(NULL));
   fail_if(eolian_event_notify_is_deferred(ev));
   fail_if(eina_iterator_next(iter, (void**)&ev));
   eina_iterator_free(iter);
   eolian_state_free(eos);

   // a beta event may name a beta property
   eos = eolian_state_new();
   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!eolian_state_file_parse(eos, "notify_ok_beta.eo"));
   eolian_state_free(eos);

   // each invalid file is refused for the reason in its message
   for (i = 0; i < EINA_C_ARRAY_LENGTH(bad); i++)
     {
        Eina_Strbuf *sb = eina_strbuf_new();

        eos = eolian_state_new();
        eolian_state_error_cb_set(eos, _construct_only_error_cb);
        eolian_state_error_data_set(eos, sb);
        fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
        fail_if(eolian_state_file_parse(eos, bad[i].file));
        ck_assert_msg(!!strstr(eina_strbuf_string_get(sb), bad[i].msg),
                      "%s: unexpected error '%s'", bad[i].file, eina_strbuf_string_get(sb));
        eolian_state_free(eos);
        eina_strbuf_free(sb);
     }
}
EFL_END_TEST

EFL_START_TEST(eolian_mixins_require)
{
   const Eolian_Unit *unit;
   const Eolian_Class *cl;
   const Eolian_Class *base;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   fail_if(!(unit = eolian_state_file_parse(eos, "mixins_require.eo")));

   fail_if (!(cl = eolian_state_class_by_name_get(eos, "Mixins.Require")));
   fail_if (!(base = eolian_state_class_by_name_get(eos, "Base")));

   ck_assert_ptr_eq(eolian_class_parent_get(cl), NULL);

   //Check that implements is empty
   {
      Eolian_Class *extc;
      Eina_Iterator *ext = eolian_class_extensions_get (cl);

      EINA_ITERATOR_FOREACH(ext, extc)
        {
           ck_abort_msg("Iterator should be empty");
        }
      eina_iterator_free(ext);
   }
   //check that implements contains this one class
   {
      Eolian_Implement *impl;
      Eina_Iterator *i = eolian_class_implements_get(cl);
      Eina_Array *tmp = eina_array_new(1);

      EINA_ITERATOR_FOREACH(i, impl)
        {
           if (eolian_implement_class_get(impl) != cl)
             {
                eina_array_push(tmp, eolian_implement_class_get(impl));
                ck_assert_ptr_eq(eolian_implement_class_get(impl), base);
             }
        }
      ck_assert_int_eq(eina_array_count(tmp), 1);
      eina_array_free(tmp);
      eina_iterator_free(i);
   }
   //check that the mixins has the right require
   {
      Eina_Iterator *iter = eolian_class_requires_get(cl);
      Eina_Array *tmp = eina_array_new(1);

      EINA_ITERATOR_FOREACH(iter, cl)
        {
           eina_array_push(tmp, cl);
        }
      ck_assert_int_eq(eina_array_count(tmp), 1);
      ck_assert_ptr_eq(eina_array_data_get(tmp, 0), base);
      eina_array_free(tmp);
      eina_iterator_free(iter);
   }
   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_class_requires_classes)
{
   const Eolian_Unit *unit;
   const Eolian_Class *cl;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   fail_if(!(unit = eolian_state_file_parse(eos, "class_requires.eo")));

   fail_if (!(cl = eolian_state_class_by_name_get(eos, "Class.Requires")));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_class_unimpl)
{
   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   setenv("EOLIAN_CLASS_UNIMPLEMENTED_WARN", "1", 1);
   const Eolian_Unit *unit = eolian_state_file_parse(eos, "unimpl.eo");
   unsetenv("EOLIAN_CLASS_UNIMPLEMENTED_WARN");
   fail_if(!unit);

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_class_unimpl_inherited_composite)
{
   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   /* the interface the parent composites extends another one: what is
    * declared there comes from the composite object, in the subclass too */
   fail_if(!eolian_state_file_parse(eos, "unimpl_child.eo"));

   eolian_state_free(eos);
}
EFL_END_TEST

static const char *beta_inherit_stable_files[] =
{
   "beta_inherit_stable.eo",
   "beta_inherit_composite.eo",
   "beta_inherit_requires.eo",
};

static void
_beta_inherit_warning_count_cb(const Eolian_Object *obj EINA_UNUSED, const char *msg, void *data)
{
   unsigned int *count = data;

   if (strstr(msg, "warning: non-beta class"))
     (*count)++;
}

EFL_START_TEST(eolian_class_beta_inherit)
{
   unsigned int i;

   /* a stable class may not inherit anything beta, as nothing it inherits
    * would be reachable without EFL_BETA_API_SUPPORT, while its own header
    * claims to be stable; where EFL builds itself that fails the build
    */
   setenv("EOLIAN_CLASS_BETA_INHERIT_ERROR", "1", 1);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(beta_inherit_stable_files); i++)
     {
        Eolian_State *eos = eolian_state_new();

        fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
        fail_if(!!eolian_state_file_parse(eos, beta_inherit_stable_files[i]));
        eolian_state_free(eos);
     }

   /* a beta class may implement a beta interface */
   {
      Eolian_State *eos = eolian_state_new();

      fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
      fail_if(!eolian_state_file_parse(eos, "beta_inherit_beta.eo"));
      eolian_state_free(eos);
   }

   /* everybody else gets a warning instead, for one release */
   unsetenv("EOLIAN_CLASS_BETA_INHERIT_ERROR");
   for (i = 0; i < EINA_C_ARRAY_LENGTH(beta_inherit_stable_files); i++)
     {
        Eolian_State *eos = eolian_state_new();
        unsigned int warnings = 0;

        eolian_state_error_cb_set(eos, _beta_inherit_warning_count_cb);
        eolian_state_error_data_set(eos, &warnings);
        fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
        fail_if(!eolian_state_file_parse(eos, beta_inherit_stable_files[i]));
        ck_assert_uint_eq(warnings, 1);
        eolian_state_free(eos);
     }
}
EFL_END_TEST

EFL_START_TEST(eolian_future_opaque)
{
   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   /* an opaque struct inside a future is fine in a stable class: the value is
    * handed over through an Eina_Value, never by C value
    */
   fail_if(!eolian_state_file_parse(eos, "future_opaque.eo"));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_nullable)
{
   const Eolian_Function *fid;
   const Eolian_Class *cls;
   const Eolian_Struct_Type_Field *field;
   const Eolian_Typedecl *tdl;
   const Eolian_Unit *unit;
   const Eolian_Event *ev;
   Eina_Iterator *iter;
   Eolian_Function_Parameter *param;

   Eolian_State *eos = eolian_state_new();

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));
   fail_if(!(unit = eolian_state_file_parse(eos, "nullable.eo")));
   fail_if(!(cls = eolian_unit_class_by_name_get(unit, "Nullable")));

   /* find(): first param and the return are nullable, the second param is not */
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "find", EOLIAN_METHOD)));
   fail_if(!eolian_function_return_is_nullable(fid, EOLIAN_METHOD));

   iter = eolian_function_parameters_get(fid);
   fail_if(!eina_iterator_next(iter, (void**)&param));
   fail_if(!eolian_parameter_is_nullable(param));
   fail_if(!eina_iterator_next(iter, (void**)&param));
   fail_if(eolian_parameter_is_nullable(param));
   eina_iterator_free(iter);

   /* a value type may be nullable when it is taken by reference */
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "by_ref_ok", EOLIAN_METHOD)));
   iter = eolian_function_parameters_get(fid);
   fail_if(!eina_iterator_next(iter, (void**)&param));
   fail_if(!eolian_parameter_is_nullable(param));
   fail_if(!eolian_parameter_is_by_ref(param));
   eina_iterator_free(iter);

   /* exact(): nothing is nullable */
   fail_if(!(fid = eolian_class_function_by_name_get(cls, "exact", EOLIAN_METHOD)));
   fail_if(eolian_function_return_is_nullable(fid, EOLIAN_METHOD));

   iter = eolian_function_parameters_get(fid);
   fail_if(!eina_iterator_next(iter, (void**)&param));
   fail_if(eolian_parameter_is_nullable(param));
   eina_iterator_free(iter);

   /* a struct field may be nullable, and its neighbour is not */
   fail_if(!(tdl = eolian_unit_struct_by_name_get(unit, "Nullable_Named")));
   fail_if(!(field = eolian_typedecl_struct_field_get(tdl, "name")));
   fail_if(!eolian_typedecl_struct_field_is_nullable(field));
   fail_if(!(field = eolian_typedecl_struct_field_get(tdl, "kind")));
   fail_if(eolian_typedecl_struct_field_is_nullable(field));

   /* so may an event payload */
   fail_if(!(ev = eolian_class_event_by_name_get(cls, "maybe,found")));
   fail_if(!eolian_event_is_nullable(ev));
   fail_if(!(ev = eolian_class_event_by_name_get(cls, "always,found")));
   fail_if(eolian_event_is_nullable(ev));

   eolian_state_free(eos);
}
EFL_END_TEST

EFL_START_TEST(eolian_version)
{
   Eolian_State *eos = eolian_state_new();
   const Eolian_Unit *u1, *u2;

   fail_if(!eolian_state_directory_add(eos, TESTS_SRC_DIR"/data"));

   fail_if(!(u1 = eolian_state_file_parse(eos, "class_simple.eo")));
   fail_if(!(u2 = eolian_state_file_parse(eos, "base.eo")));
   fail_if(eolian_unit_version_get(u1) != 1);
   fail_if(eolian_unit_version_get(u2) != 1);

   eolian_state_free(eos);
}
EFL_END_TEST

void eolian_parsing_test(TCase *tc)
{
   tcase_add_test(tc, eolian_simple_parsing);
   tcase_add_test(tc, eolian_ctor_dtor);
   tcase_add_test(tc, eolian_scope);
   tcase_add_test(tc, eolian_complex_type);
   tcase_add_test(tc, eolian_typedef);
   tcase_add_test(tc, eolian_consts);
   tcase_add_test(tc, eolian_override);
   tcase_add_test(tc, eolian_events);
   tcase_add_test(tc, eolian_event_notify);
   tcase_add_test(tc, eolian_namespaces);
   tcase_add_test(tc, eolian_struct);
   tcase_add_test(tc, eolian_extern);
   tcase_add_test(tc, eolian_var);
   tcase_add_test(tc, eolian_error);
   tcase_add_test(tc, eolian_enum);
   tcase_add_test(tc, eolian_class_funcs);
   tcase_add_test(tc, eolian_free_func);
   tcase_add_test(tc, eolian_import);
   tcase_add_test(tc, eolian_docs);
   tcase_add_test(tc, eolian_function_types);
   tcase_add_test(tc, eolian_function_as_arguments);
   tcase_add_test(tc, eolian_parts);
   tcase_add_test(tc, eolian_styles);
   tcase_add_test(tc, eolian_deprecated);
   tcase_add_test(tc, eolian_construct_only);
   tcase_add_test(tc, eolian_construct_only_invalid);
   tcase_add_test(tc, eolian_constructor_since);
#ifndef _WIN32
   tcase_add_test(tc, eolian_constructor_since_comma_locale);
#endif
   tcase_add_test(tc, eolian_constructor_since_invalid);
   tcase_add_test(tc, eolian_mixins_require);
   tcase_add_test(tc, eolian_class_requires_classes);
   tcase_add_test(tc, eolian_class_unimpl);
   tcase_add_test(tc, eolian_class_unimpl_inherited_composite);
   tcase_add_test(tc, eolian_class_beta_inherit);
   tcase_add_test(tc, eolian_future_opaque);
   tcase_add_test(tc, eolian_nullable);
   tcase_add_test(tc, eolian_version);
}
