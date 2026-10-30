
void _construct_only_child_own_size_set(Eo *obj, Construct_Only_Child_Data *pd, int size);


static Eina_Error
__eolian_construct_only_child_own_size_set_reflect(Eo *obj, Eina_Value val)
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
   construct_only_child_own_size_set(obj, cval);
 end:
   eina_value_flush(&val);
   return r;
}

EAPI EAPI_WEAK EFL_VOID_FUNC_BODYV_CONSTRUCT_ONLY(construct_only_child_own_size_set, EFL_FUNC_CALL(size), int size);

int _construct_only_child_own_size_get(const Eo *obj, Construct_Only_Child_Data *pd);


static Eina_Value
__eolian_construct_only_child_own_size_get_reflect(const Eo *obj)
{
   int val = construct_only_child_own_size_get(obj);
   return eina_value_int_init(val);
}

EAPI EAPI_WEAK EFL_FUNC_BODY_CONST(construct_only_child_own_size_get, int, 0);

static Eina_Bool
_construct_only_child_class_initializer(Efl_Class *klass)
{
   const Efl_Object_Ops *opsp = NULL;

   const Efl_Object_Property_Reflection_Ops *ropsp = NULL;

#ifndef CONSTRUCT_ONLY_CHILD_EXTRA_OPS
#define CONSTRUCT_ONLY_CHILD_EXTRA_OPS
#endif

   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(construct_only_child_own_size_set, _construct_only_child_own_size_set),
      EFL_OBJECT_OP_FUNC(construct_only_child_own_size_get, _construct_only_child_own_size_get),
      CONSTRUCT_ONLY_CHILD_EXTRA_OPS
   );
   opsp = &ops;

   static const Efl_Object_Property_Reflection refl_table[] = {
      {"own_size", __eolian_construct_only_child_own_size_set_reflect, __eolian_construct_only_child_own_size_get_reflect},
   };
   static const Efl_Object_Property_Reflection_Ops rops = {
      refl_table, EINA_C_ARRAY_LENGTH(refl_table)
   };
   ropsp = &rops;

   return efl_class_functions_set(klass, opsp, ropsp);
}

static const Efl_Class_Description _construct_only_child_class_desc = {
   EO_VERSION,
   "Construct_Only_Child",
   EFL_CLASS_TYPE_REGULAR,
   sizeof(Construct_Only_Child_Data),
   _construct_only_child_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(construct_only_child_class_get, &_construct_only_child_class_desc, CONSTRUCT_ONLY_CLASS, NULL);
