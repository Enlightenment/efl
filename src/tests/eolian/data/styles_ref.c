#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"


void _styles_old_way(Eo *obj, Styles_Data *pd);

EAPI EAPI_WEAK EFL_VOID_FUNC_BODY(styles_old_way);

void _styles_new_way(Eo *obj, Styles_Data *pd);

EAPI EAPI_WEAK EFL_VOID_FUNC_BODY(styles_new_way);

int _styles_old_prop_get(const Eo *obj, Styles_Data *pd);


static Eina_Value
__eolian_styles_old_prop_get_reflect(const Eo *obj)
{
   int val = styles_old_prop_get(obj);
   return eina_value_int_init(val);
}

EAPI EAPI_WEAK EFL_FUNC_BODY_CONST(styles_old_prop_get, int, 0);

static Eina_Bool
_styles_class_initializer(Efl_Class *klass)
{
   const Efl_Object_Ops *opsp = NULL;

   const Efl_Object_Property_Reflection_Ops *ropsp = NULL;

#ifndef STYLES_EXTRA_OPS
#define STYLES_EXTRA_OPS
#endif

   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(styles_old_way, _styles_old_way),
      EFL_OBJECT_OP_FUNC(styles_new_way, _styles_new_way),
      EFL_OBJECT_OP_FUNC(styles_old_prop_get, _styles_old_prop_get),
      STYLES_EXTRA_OPS
   );
   opsp = &ops;

   static const Efl_Object_Property_Reflection refl_table[] = {
      {"old_prop", NULL, __eolian_styles_old_prop_get_reflect},
   };
   static const Efl_Object_Property_Reflection_Ops rops = {
      refl_table, EINA_C_ARRAY_LENGTH(refl_table)
   };
   ropsp = &rops;

   return efl_class_functions_set(klass, opsp, ropsp);
}

static const Efl_Class_Description _styles_class_desc = {
   EO_VERSION,
   "Styles",
   EFL_CLASS_TYPE_REGULAR,
   sizeof(Styles_Data),
   _styles_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(styles_class_get, &_styles_class_desc, NULL, NULL);

#pragma GCC diagnostic pop
