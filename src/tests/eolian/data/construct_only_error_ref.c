
Eina_Error _construct_only_error_apply(Eo *obj, void *pd);

EAPI EAPI_WEAK EFL_FUNC_BODY_CONSTRUCT_ONLY(construct_only_error_apply, Eina_Error, EPERM);

Construct_Only_Status _construct_only_error_apply_alias(Eo *obj, void *pd);

EAPI EAPI_WEAK EFL_FUNC_BODY_CONSTRUCT_ONLY(construct_only_error_apply_alias, Construct_Only_Status, EPERM);

Eina_Error _construct_only_error_apply_default(Eo *obj, void *pd);

EAPI EAPI_WEAK EFL_FUNC_BODY_CONSTRUCT_ONLY(construct_only_error_apply_default, Eina_Error, 5);

Eina_Error _construct_only_error_level_set(Eo *obj, void *pd, int level);


static Eina_Error
__eolian_construct_only_error_level_set_reflect(Eo *obj, Eina_Value val)
{
   Eina_Error r = 0;   int cval;
   if (efl_finalized_get(obj))
      {
         r = EPERM;
         goto end;
      }
   if (!eina_value_int_convert(&val, &cval))
      {
         r = EINA_ERROR_VALUE_FAILED;
         goto end;
      }
   construct_only_error_level_set(obj, cval);
 end:
   eina_value_flush(&val);
   return r;
}

EAPI EAPI_WEAK EFL_FUNC_BODYV_CONSTRUCT_ONLY(construct_only_error_level_set, Eina_Error, EPERM, EFL_FUNC_CALL(level), int level);

int _construct_only_error_level_get(const Eo *obj, void *pd);


static Eina_Value
__eolian_construct_only_error_level_get_reflect(const Eo *obj)
{
   int val = construct_only_error_level_get(obj);
   return eina_value_int_init(val);
}

EAPI EAPI_WEAK EFL_FUNC_BODY_CONST(construct_only_error_level_get, int, 0);

Eina_Bool _construct_only_error_apply_bool(Eo *obj, void *pd);

EAPI EAPI_WEAK EFL_FUNC_BODY_CONSTRUCT_ONLY(construct_only_error_apply_bool, Eina_Bool, 0);

static Eina_Bool
_construct_only_error_class_initializer(Efl_Class *klass)
{
   const Efl_Object_Ops *opsp = NULL;

   const Efl_Object_Property_Reflection_Ops *ropsp = NULL;

#ifndef CONSTRUCT_ONLY_ERROR_EXTRA_OPS
#define CONSTRUCT_ONLY_ERROR_EXTRA_OPS
#endif

   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(construct_only_error_apply, _construct_only_error_apply),
      EFL_OBJECT_OP_FUNC(construct_only_error_apply_alias, _construct_only_error_apply_alias),
      EFL_OBJECT_OP_FUNC(construct_only_error_apply_default, _construct_only_error_apply_default),
      EFL_OBJECT_OP_FUNC(construct_only_error_level_set, _construct_only_error_level_set),
      EFL_OBJECT_OP_FUNC(construct_only_error_level_get, _construct_only_error_level_get),
      EFL_OBJECT_OP_FUNC(construct_only_error_apply_bool, _construct_only_error_apply_bool),
      CONSTRUCT_ONLY_ERROR_EXTRA_OPS
   );
   opsp = &ops;

   static const Efl_Object_Property_Reflection refl_table[] = {
      {"level", __eolian_construct_only_error_level_set_reflect, __eolian_construct_only_error_level_get_reflect},
   };
   static const Efl_Object_Property_Reflection_Ops rops = {
      refl_table, EINA_C_ARRAY_LENGTH(refl_table)
   };
   ropsp = &rops;

   return efl_class_functions_set(klass, opsp, ropsp);
}

static const Efl_Class_Description _construct_only_error_class_desc = {
   EO_VERSION,
   "Construct_Only_Error",
   EFL_CLASS_TYPE_REGULAR,
   0,
   _construct_only_error_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(construct_only_error_class_get, &_construct_only_error_class_desc, NULL, NULL);
