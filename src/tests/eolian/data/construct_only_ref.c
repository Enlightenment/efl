
void _construct_only_name_set(Eo *obj, Construct_Only_Data *pd, const char *name);


static Eina_Error
__eolian_construct_only_name_set_reflect(Eo *obj, Eina_Value val)
{
   Eina_Error r = 0;   const char *cval;
   Eina_Value conv = EINA_VALUE_EMPTY;
   if (efl_finalized_get(obj))
      {
         r = EPERM;
         goto end;
      }
   if (!eina_value_string_get(&val, &cval) &&
       (!eina_value_setup(&conv, EINA_VALUE_TYPE_STRING) ||
        !eina_value_convert(&val, &conv) ||
        !eina_value_string_get(&conv, &cval)))
      {
         r = EINA_ERROR_VALUE_FAILED;
         goto end;
      }
   construct_only_name_set(obj, cval);
 end:
   eina_value_flush(&conv);
   eina_value_flush(&val);
   return r;
}

EAPI EAPI_WEAK EFL_VOID_FUNC_BODYV_CONSTRUCT_ONLY(construct_only_name_set, EFL_FUNC_CALL(name), const char *name);

const char *_construct_only_name_get(const Eo *obj, Construct_Only_Data *pd);


static Eina_Value
__eolian_construct_only_name_get_reflect(const Eo *obj)
{
   const char *val = construct_only_name_get(obj);
   return eina_value_string_init(val);
}

EAPI EAPI_WEAK EFL_FUNC_BODY_CONST(construct_only_name_get, const char *, NULL);

Eina_Bool _construct_only_size_set(Eo *obj, Construct_Only_Data *pd, int size);


static Eina_Error
__eolian_construct_only_size_set_reflect(Eo *obj, Eina_Value val)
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
   construct_only_size_set(obj, cval);
 end:
   eina_value_flush(&val);
   return r;
}

EAPI EAPI_WEAK EFL_FUNC_BODYV_CONSTRUCT_ONLY(construct_only_size_set, Eina_Bool, EINA_FALSE /* false */, EFL_FUNC_CALL(size), int size);

int _construct_only_size_get(const Eo *obj, Construct_Only_Data *pd);


static Eina_Value
__eolian_construct_only_size_get_reflect(const Eo *obj)
{
   int val = construct_only_size_get(obj);
   return eina_value_int_init(val);
}

EAPI EAPI_WEAK EFL_FUNC_BODY_CONST(construct_only_size_get, int, 0);

void _construct_only_level_set(Eo *obj, Construct_Only_Data *pd, int level);


static Eina_Error
__eolian_construct_only_level_set_reflect(Eo *obj, Eina_Value val)
{
   Eina_Error r = 0;   int cval;
   if (!eina_value_int_convert(&val, &cval))
      {
         r = EINA_ERROR_VALUE_FAILED;
         goto end;
      }
   construct_only_level_set(obj, cval);
 end:
   eina_value_flush(&val);
   return r;
}

EAPI EAPI_WEAK EFL_VOID_FUNC_BODYV(construct_only_level_set, EFL_FUNC_CALL(level), int level);

int _construct_only_level_get(const Eo *obj, Construct_Only_Data *pd);


static Eina_Value
__eolian_construct_only_level_get_reflect(const Eo *obj)
{
   int val = construct_only_level_get(obj);
   return eina_value_int_init(val);
}

EAPI EAPI_WEAK EFL_FUNC_BODY_CONST(construct_only_level_get, int, 0);

void _construct_only_configure(Eo *obj, Construct_Only_Data *pd, int mode, Eina_List *label);

static void
_construct_only_configure_ownership_fallback(int mode, Eina_List *label)
{
   (void)mode;
   eina_list_free(label);
}

EAPI EAPI_WEAK EFL_VOID_FUNC_BODYV_CONSTRUCT_ONLY_FALLBACK(construct_only_configure, _construct_only_configure_ownership_fallback(mode, label);, EFL_FUNC_CALL(mode, label), int mode, Eina_List *label);

void _construct_only_reset(Eo *obj, Construct_Only_Data *pd);

EAPI EAPI_WEAK EFL_VOID_FUNC_BODY_CONSTRUCT_ONLY(construct_only_reset);

static Eina_Bool
_construct_only_class_initializer(Efl_Class *klass)
{
   const Efl_Object_Ops *opsp = NULL;

   const Efl_Object_Property_Reflection_Ops *ropsp = NULL;

#ifndef CONSTRUCT_ONLY_EXTRA_OPS
#define CONSTRUCT_ONLY_EXTRA_OPS
#endif

   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(construct_only_name_set, _construct_only_name_set),
      EFL_OBJECT_OP_FUNC(construct_only_name_get, _construct_only_name_get),
      EFL_OBJECT_OP_FUNC(construct_only_size_set, _construct_only_size_set),
      EFL_OBJECT_OP_FUNC(construct_only_size_get, _construct_only_size_get),
      EFL_OBJECT_OP_FUNC(construct_only_level_set, _construct_only_level_set),
      EFL_OBJECT_OP_FUNC(construct_only_level_get, _construct_only_level_get),
      EFL_OBJECT_OP_FUNC(construct_only_configure, _construct_only_configure),
      EFL_OBJECT_OP_FUNC(construct_only_reset, _construct_only_reset),
      CONSTRUCT_ONLY_EXTRA_OPS
   );
   opsp = &ops;

   static const Efl_Object_Property_Reflection refl_table[] = {
      {"name", __eolian_construct_only_name_set_reflect, __eolian_construct_only_name_get_reflect},
      {"size", __eolian_construct_only_size_set_reflect, __eolian_construct_only_size_get_reflect},
      {"level", __eolian_construct_only_level_set_reflect, __eolian_construct_only_level_get_reflect},
   };
   static const Efl_Object_Property_Reflection_Ops rops = {
      refl_table, EINA_C_ARRAY_LENGTH(refl_table)
   };
   ropsp = &rops;

   return efl_class_functions_set(klass, opsp, ropsp);
}

static const Efl_Class_Description _construct_only_class_desc = {
   EO_VERSION,
   "Construct_Only",
   EFL_CLASS_TYPE_REGULAR,
   sizeof(Construct_Only_Data),
   _construct_only_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(construct_only_class_get, &_construct_only_class_desc, NULL, NULL);
