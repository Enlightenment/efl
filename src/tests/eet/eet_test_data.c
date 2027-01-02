#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#ifndef _WIN32
# include <unistd.h>
#else
# include <evil_private.h>
#endif

#include <Eina.h>
#include <Eet.h>

#include "eet_suite.h"
#include "eet_test_common.h"

typedef struct _Eet_Union_Test    Eet_Union_Test;
typedef struct _Eet_Variant_Test  Eet_Variant_Test;
typedef struct _Eet_Variant_Type  Eet_Variant_Type;
typedef struct _Eet_Inherit_Test1 Eet_Inherit_Test1;
typedef struct _Eet_Inherit_Test2 Eet_Inherit_Test2;
typedef struct _Eet_Inherit_Test3 Eet_Inherit_Test3;
typedef struct _Eet_St1           Eet_St1;
typedef struct _Eet_St2           Eet_St2;
typedef struct _Eet_St3           Eet_St3;
typedef struct _Eet_List          Eet_List;
typedef struct _Eet_Hash          Eet_Hash;

typedef enum _Eet_Union
{
   EET_UNKNOWN,
   EET_ST1,
   EET_ST2,
   EET_ST3
} Eet_Union;

struct
{
   Eet_Union   u;
   const char *name;
} eet_mapping[] = {
   { EET_ST1, "ST1" },
   { EET_ST2, "ST2" },
   { EET_ST3, "ST3" },
   { EET_UNKNOWN, NULL }
};

struct _Eet_St1
{
   double val1;
   int    stuff;
   char  *s1;
};

struct _Eet_St2
{
   Eina_Bool          b1;
   unsigned long long v1;
};

struct _Eet_St3
{
   int boby;
};

struct _Eet_Union_Test
{
   Eet_Union type;

   union {
      Eet_St1 st1;
      Eet_St2 st2;
      Eet_St3 st3;
   } u;
};

struct _Eet_Variant_Type
{
   const char *type;
   Eina_Bool   unknow : 1;
};

struct _Eet_Variant_Test
{
   Eet_Variant_Type t;

   void            *data;
   Eina_List       *data_list;
};

struct _Eet_Inherit_Test1
{
   Eet_Union type;
   Eet_St1   st1;
};
struct _Eet_Inherit_Test2
{
   Eet_Union type;
   Eet_St2   st2;
};
struct _Eet_Inherit_Test3
{
   Eet_Union type;
   Eet_St3   st3;
};

struct _Eet_List
{
   Eina_List *list;
};

struct _Eet_Hash
{
   Eina_Hash *hash;
};

static const char *
_eet_union_type_get(const void *data,
                    Eina_Bool  *unknow)
{
   const Eet_Union *u = data;
   int i;

   if (unknow)
     *unknow = EINA_FALSE;

   for (i = 0; eet_mapping[i].name != NULL; ++i)
     if (*u == eet_mapping[i].u)
       return eet_mapping[i].name;

   if (unknow)
     *unknow = EINA_TRUE;

   return NULL;
} /* _eet_union_type_get */

static Eina_Bool
_eet_union_type_set(const char *type,
                    void       *data,
                    Eina_Bool   unknow)
{
   Eet_Union *u = data;
   int i;

   if (unknow)
     return EINA_FALSE;

   for (i = 0; eet_mapping[i].name != NULL; ++i)
     if (strcmp(eet_mapping[i].name, type) == 0)
       {
          *u = eet_mapping[i].u;
          return EINA_TRUE;
       }

   return EINA_FALSE;
} /* _eet_union_type_set */

static const char *
_eet_variant_type_get(const void *data,
                      Eina_Bool  *unknow)
{
   const Eet_Variant_Type *type = data;
   int i;

   if (unknow)
     *unknow = type->unknow;

   for (i = 0; eet_mapping[i].name != NULL; ++i)
     if (strcmp(type->type, eet_mapping[i].name) == 0)
       return eet_mapping[i].name;

   if (unknow)
     *unknow = EINA_FALSE;

   return type->type;
} /* _eet_variant_type_get */

static Eina_Bool
_eet_variant_type_set(const char *type,
                      void       *data,
                      Eina_Bool   unknow)
{
   Eet_Variant_Type *vt = data;

   vt->type = type;
   vt->unknow = unknow;
   return EINA_TRUE;
} /* _eet_variant_type_set */

static Eet_Data_Descriptor *
_eet_st1_dd(void)
{
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *res;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_St1);
   res = eet_data_descriptor_stream_new(&eddc);
   EET_DATA_DESCRIPTOR_ADD_BASIC(res, Eet_St1, "val1", val1, EET_T_DOUBLE);
   EET_DATA_DESCRIPTOR_ADD_BASIC(res, Eet_St1, "stuff", stuff, EET_T_INT);
   EET_DATA_DESCRIPTOR_ADD_BASIC(res, Eet_St1, "s1", s1, EET_T_STRING);

   return res;
} /* _eet_st1_dd */

static void
_eet_st1_set(Eet_St1 *st1,
             int      i)
{
   st1->val1 = EET_TEST_DOUBLE;
   st1->stuff = EET_TEST_INT + i;
   st1->s1 = EET_TEST_STRING;
} /* _eet_st1_set */

static void
_eet_st1_cmp(Eet_St1 *st1,
             int      i)
{
   double tmp;

   fail_if(!st1);

   tmp = st1->val1 - EET_TEST_DOUBLE;
   if (tmp < 0)
     tmp = -tmp;

   fail_if(tmp > 0.005);
   fail_if(st1->stuff != EET_TEST_INT + i);
   fail_if(strcmp(st1->s1, EET_TEST_STRING));
} /* _eet_st1_cmp */

static Eet_Data_Descriptor *
_eet_st2_dd(void)
{
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *res;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_St2);
   res = eet_data_descriptor_stream_new(&eddc);
   EET_DATA_DESCRIPTOR_ADD_BASIC(res, Eet_St2, "b1", b1, EET_T_UCHAR);
   EET_DATA_DESCRIPTOR_ADD_BASIC(res, Eet_St2, "v1", v1, EET_T_ULONG_LONG);

   return res;
} /* _eet_st2_dd */

static void
_eet_st2_set(Eet_St2 *st2,
             int      i)
{
   st2->b1 = EINA_TRUE;
   st2->v1 = EET_TEST_LONG_LONG + i;
} /* _eet_st2_set */

static void
_eet_st2_cmp(Eet_St2 *st2,
             int      i)
{
   fail_if(!st2->b1);
   fail_if(st2->v1 != EET_TEST_LONG_LONG + i);
} /* _eet_st2_cmp */

static Eet_Data_Descriptor *
_eet_st3_dd(void)
{
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *res;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_St3);
   res = eet_data_descriptor_stream_new(&eddc);
   EET_DATA_DESCRIPTOR_ADD_BASIC(res, Eet_St3, "boby", boby, EET_T_INT);

   return res;
} /* _eet_st3_dd */

static void
_eet_st3_set(Eet_St3 *st3,
             int      i)
{
   st3->boby = EET_TEST_INT + i;
} /* _eet_st3_set */

static void
_eet_st3_cmp(Eet_St3 *st3,
             int      i)
{
   fail_if(st3->boby != EET_TEST_INT + i);
} /* _eet_st3_cmp */

EFL_START_TEST(eet_test_data_basic_type_encoding_decoding)
{
   Eet_Data_Descriptor *edd;
   Eet_Test_Basic_Type *result;
   Eet_Data_Descriptor_Class eddc;
   Eet_Test_Basic_Type etbt;
   void *transfert;
   int size;

   eet_test_basic_set(&etbt, 0);

   eet_test_setup_eddc(&eddc);
   eddc.name = "Eet_Test_Basic_Type";
   eddc.size = sizeof(Eet_Test_Basic_Type);

   edd = eet_data_descriptor_stream_new(&eddc);
   fail_if(!edd);

   eet_build_basic_descriptor(edd);

   transfert = eet_data_descriptor_encode(edd, &etbt, &size);
   fail_if(!transfert || size <= 0);

   result = eet_data_descriptor_decode(edd, transfert, size);
   fail_if(!result);

   eet_test_basic_check(result, 0, EINA_FALSE);

   free(result->str);
   free(result);

   eet_data_descriptor_free(edd);
}
EFL_END_TEST

EFL_START_TEST(eet_test_data_type_encoding_decoding)
{
   Eet_Data_Descriptor *edd;
   Eet_Test_Ex_Type *result;
   void *transfert;
   Eet_Data_Descriptor_Class eddc;
   Eet_Test_Ex_Type etbt;
   int size;
   int test;

   eet_test_ex_set(&etbt, 0);
   etbt.list = eina_list_prepend(etbt.list, eet_test_ex_set(NULL, 1));
   etbt.hash = eina_hash_string_superfast_new(NULL);
   eina_hash_add(etbt.hash, EET_TEST_KEY1, eet_test_ex_set(NULL, 2));
   etbt.ilist = eina_list_prepend(etbt.ilist, &i42);
   etbt.ihash = eina_hash_string_superfast_new(NULL);
   eina_hash_add(etbt.ihash, EET_TEST_KEY1, &i7);
   etbt.slist = eina_list_prepend(NULL, "test");
   etbt.shash = eina_hash_string_superfast_new(NULL);
   eina_hash_add(etbt.shash, EET_TEST_KEY1, "test");
   memset(&etbt.charray, 0, sizeof(etbt.charray));
   etbt.charray[0] = "test";
   etbt.charray[5] = "plouf";

   eet_test_setup_eddc(&eddc);
   eddc.name = "Eet_Test_Ex_Type";
   eddc.size = sizeof(Eet_Test_Ex_Type);

   edd = eet_data_descriptor_file_new(&eddc);
   fail_if(!edd);

   eet_build_ex_descriptor(edd, EINA_FALSE);

   transfert = eet_data_descriptor_encode(edd, &etbt, &size);
   fail_if(!transfert || size <= 0);

   result = eet_data_descriptor_decode(edd, transfert, size);
   fail_if(!result);

   fail_if(eet_test_ex_check(result, 0, EINA_FALSE) != 0);
   fail_if(eet_test_ex_check(eina_list_data_get(result->list), 1, EINA_FALSE) != 0);
   fail_if(eina_list_data_get(result->ilist) == NULL);
   fail_if(*((int *)eina_list_data_get(result->ilist)) != 42);
   fail_if(eina_list_data_get(result->slist) == NULL);
   fail_if(strcmp(eina_list_data_get(result->slist), "test") != 0);
   fail_if(eina_hash_find(result->shash, EET_TEST_KEY1) == NULL);
   fail_if(strcmp(eina_hash_find(result->shash, EET_TEST_KEY1), "test") != 0);
   fail_if(strcmp(result->charray[0], "test") != 0);
   fail_if(strcmp(result->charray[5], "plouf") != 0);

   test = 0;
   if (result->hash)
     eina_hash_foreach(result->hash, func, &test);

   fail_if(test != 0);
   if (result->ihash)
     eina_hash_foreach(result->ihash, func7, &test);

   fail_if(test != 0);
}
EFL_END_TEST

EFL_START_TEST(eet_test_data_type_dump_undump)
{
   Eet_Data_Descriptor *edd;
   Eet_Test_Ex_Type *result;
   Eet_Data_Descriptor_Class eddc;
   Eet_Test_Ex_Type etbt;
   char *transfert1;
   char *transfert2;
   char *string1;
   char *string2;
   int size1;
   int size2;
   int test;

   eet_test_ex_set(&etbt, 0);
   etbt.list = eina_list_prepend(etbt.list, eet_test_ex_set(NULL, 1));
   etbt.list = eina_list_prepend(etbt.list, eet_test_ex_set(NULL, 1));
   etbt.hash = eina_hash_string_superfast_new(NULL);
   eina_hash_add(etbt.hash, EET_TEST_KEY1, eet_test_ex_set(NULL, 2));
   etbt.hash = eina_hash_string_superfast_new(NULL);
   eina_hash_add(etbt.hash, EET_TEST_KEY2, eet_test_ex_set(NULL, 2));
   etbt.ilist = eina_list_prepend(etbt.ilist, &i42);
   etbt.ilist = eina_list_prepend(etbt.ilist, &i42);
   etbt.ihash = eina_hash_string_superfast_new(NULL);
   eina_hash_add(etbt.ihash, EET_TEST_KEY1, &i7);
   etbt.ihash = eina_hash_string_superfast_new(NULL);
   eina_hash_add(etbt.ihash, EET_TEST_KEY2, &i7);
   etbt.slist = eina_list_prepend(NULL, "test");
   etbt.shash = eina_hash_string_superfast_new(NULL);
   eina_hash_add(etbt.shash, EET_TEST_KEY1, "test");
   memset(&etbt.charray, 0, sizeof(etbt.charray));
   etbt.charray[0] = "test";

   eet_test_setup_eddc(&eddc);
   eddc.name = "Eet_Test_Ex_Type";
   eddc.size = sizeof(Eet_Test_Ex_Type);

   edd = eet_data_descriptor_file_new(&eddc);
   fail_if(!edd);

   eet_build_ex_descriptor(edd, EINA_FALSE);

   transfert1 = eet_data_descriptor_encode(edd, &etbt, &size1);
   fail_if(!transfert1 || size1 <= 0);

   string1 = NULL;
   eet_data_text_dump(transfert1, size1, append_string, &string1);
   fail_if(!string1);

   transfert2 = eet_data_text_undump(string1, string1 ? strlen(
                                       string1) : 0, &size2);
   fail_if(!transfert2 && size2 <= 0);

   string2 = NULL;
   eet_data_text_dump(transfert2, size2, append_string, &string2);
   fail_if(!string2);

   fail_if(strlen(string2) != strlen(string1));

   result = eet_data_descriptor_decode(edd, transfert2, size2);
   fail_if(!result);

   fail_if(eet_test_ex_check(result, 0, EINA_TRUE) != 0);
   fail_if(eet_test_ex_check(eina_list_data_get(result->list), 1, EINA_TRUE) != 0);
   fail_if(eina_list_data_get(result->ilist) == NULL);
   fail_if(*((int *)eina_list_data_get(result->ilist)) != 42);
   fail_if(eina_list_data_get(result->slist) == NULL);
   fail_if(strcmp(eina_list_data_get(result->slist), "test") != 0);
   fail_if(eina_hash_find(result->shash, EET_TEST_KEY1) == NULL);
   fail_if(strcmp(eina_hash_find(result->shash, EET_TEST_KEY1), "test") != 0);
   fail_if(strcmp(result->charray[0], "test") != 0);

   test = 0;
   _dump_call = EINA_TRUE;
   if (result->hash)
     eina_hash_foreach(result->hash, func, &test);
   _dump_call = EINA_FALSE;

   fail_if(test != 0);
   if (result->ihash)
     eina_hash_foreach(result->ihash, func7, &test);

   fail_if(test != 0);

}
EFL_END_TEST

EFL_START_TEST(eet_test_data_type_escape_dump_undump)
{
   void *blob;
   int blob_len;
   int ret = 0;
   const char *outputstr;
   Eina_Strbuf *strbuf;
   const char inputstr[] = ""
     "group \"\\\\My\\\"Group\\\\\" struct {\n"
     "    value \"\\\\My\\\\BackSlash\\\\\" string: \"\\\\\";\n"
     "    value \"\\\\My\\\\DoubleQuote\\\\\" string: \"\\\"\";\n"
     "    value \"\\\\My\\\\NewLine\\\\\" string: \"\\n\";\n"
     "}\n";

   blob = eet_data_text_undump(inputstr, strlen(inputstr), &blob_len);
   fail_if(!blob);

   strbuf = eina_strbuf_new();
   ret = eet_data_text_dump(blob, blob_len, append_strbuf_string, strbuf);
   ck_assert_int_eq(ret, 1);

   outputstr = eina_strbuf_string_get(strbuf);
   fail_if(!outputstr);
   ck_assert_str_eq(inputstr, outputstr);

   eina_strbuf_free(strbuf);
   free(blob);

}
EFL_END_TEST

EFL_START_TEST(eet_test_data_fp)
{
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd_5FP;
   Eet_Data_Descriptor *edd_5DBL;
   Eet_5FP origin;
   Eet_5DBL *convert;
   Eet_5FP *build;
   void *blob;
   int size;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_5FP);
   edd_5FP = eet_data_descriptor_stream_new(&eddc);

   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5FP, Eet_5FP, "fp32", fp32, EET_T_F32P32);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5FP, Eet_5FP, "fp16", fp16, EET_T_F16P16);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5FP, Eet_5FP, "fp8", fp8, EET_T_F8P24);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5FP, Eet_5FP, "f1", f1, EET_T_F32P32);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5FP, Eet_5FP, "f0", f0, EET_T_F32P32);

   eet_eina_stream_data_descriptor_class_set(&eddc, sizeof (eddc), "Eet_5FP", sizeof (Eet_5DBL));
   edd_5DBL = eet_data_descriptor_stream_new(&eddc);

   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5DBL, Eet_5DBL, "fp32", fp32, EET_T_DOUBLE);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5DBL, Eet_5DBL, "fp16", fp16, EET_T_DOUBLE);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5DBL, Eet_5DBL, "fp8", fp8, EET_T_FLOAT);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5DBL, Eet_5DBL, "f1", f1, EET_T_DOUBLE);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_5DBL, Eet_5DBL, "f0", f0, EET_T_DOUBLE);

   origin.fp32 = eina_f32p32_double_from(1.125);
   origin.fp16 = eina_f16p16_int_from(2000);
   origin.fp8 = eina_f8p24_int_from(125);
   origin.f1 = eina_f32p32_int_from(1);
   origin.f0 = 0;

   blob = eet_data_descriptor_encode(edd_5FP, &origin, &size);
   fail_if(!blob || size <= 0);

   build = eet_data_descriptor_decode(edd_5FP, blob, size);
   fail_if(!build);

   convert = eet_data_descriptor_decode(edd_5DBL, blob, size);
   fail_if(!convert);

   fail_if(build->fp32 != eina_f32p32_double_from(1.125));
   fail_if(build->fp16 != eina_f16p16_int_from(2000));
   fail_if(build->fp8 != eina_f8p24_int_from(125));
   fail_if(build->f1 != eina_f32p32_int_from(1));
   fail_if(build->f0 != 0);

   fail_if(!EINA_DBL_EQ(convert->fp32, 1.125));
   fail_if(!EINA_DBL_EQ(convert->fp16, 2000));
   fail_if(!EINA_DBL_EQ(convert->fp8, 125));
   fail_if(!EINA_DBL_EQ(convert->f1, 1));
   fail_if(!EINA_DBL_EQ(convert->f0, 0));

}
EFL_END_TEST

/* blob, through a text dump and back, as eet -d and eet -e do. */
static void *
_eet_text_round_trip(const void *blob, int *size)
{
   char *text = NULL;
   void *out;

   fail_if(!eet_data_text_dump(blob, *size, append_string, &text));
   fail_if(!text);
   out = eet_data_text_undump(text, strlen(text), size);
   free(text);
   fail_if(!out || (*size <= 0));
   return out;
}

EFL_START_TEST(eet_test_data_union)
{
   Eet_Union_Test *eut;
   Eet_List *l;
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd;
   Eet_Data_Descriptor *unified;
   Eet_Data_Descriptor *m;
   void *blob;
   int size;
   int i, pass;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Union_Test);
   edd = eet_data_descriptor_stream_new(&eddc);

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Union_Test);
   m = eet_data_descriptor_stream_new(&eddc);

   eddc.version = EET_DATA_DESCRIPTOR_CLASS_VERSION;
   eddc.func.type_get = _eet_union_type_get;
   eddc.func.type_set = _eet_union_type_set;
   unified = eet_data_descriptor_stream_new(&eddc);

   EET_DATA_DESCRIPTOR_ADD_MAPPING(unified, "ST1", _eet_st1_dd());
   EET_DATA_DESCRIPTOR_ADD_MAPPING(unified, "ST2", _eet_st2_dd());
   EET_DATA_DESCRIPTOR_ADD_MAPPING(unified, "ST3", _eet_st3_dd());

   EET_DATA_DESCRIPTOR_ADD_UNION(edd, Eet_Union_Test, "u", u, type, unified);

   EET_DATA_DESCRIPTOR_ADD_LIST(m, Eet_List, "list", list, edd);

   l = calloc(1, sizeof (Eet_List));

#define EUT_NEW(Type_Index)                 \
  eut = calloc(1, sizeof (Eet_Union_Test)); \
  eut->type = EET_ST ## Type_Index;         \
  _eet_st ## Type_Index ## _set(&(eut->u.st ## Type_Index), i);

   for (i = 0; i < 3; ++i)
     {
        EUT_NEW(1);
        l->list = eina_list_append(l->list, eut);

        EUT_NEW(2);
        l->list = eina_list_append(l->list, eut);

        EUT_NEW(3);
        l->list = eina_list_append(l->list, eut);
     }

   blob = eet_data_descriptor_encode(m, l, &size);
   fail_if(!blob || size <= 0);

#define EUT_CMP(Type_Index)                             \
  eut = eina_list_nth(l->list, i * 3 + Type_Index - 1); \
  fail_if(eut->type != EET_ST ## Type_Index);           \
  _eet_st ## Type_Index ## _cmp(&(eut->u.st ## Type_Index), i);

   /* Decoded as encoded, then through its text dump. */
   for (pass = 0; pass < 2; pass++)
     {
        if (pass) blob = _eet_text_round_trip(blob, &size);

        l = eet_data_descriptor_decode(m, blob, size);
        fail_if(!l);

        fail_if(eina_list_count(l->list) != 9);

        for (i = 0; i < 3; ++i)
          {
             EUT_CMP(1);
             EUT_CMP(2);
             EUT_CMP(3);
          }
     }
}
EFL_END_TEST

EFL_START_TEST(eet_test_data_variant)
{
   Eet_Variant_Test *evt;
   Eet_List *l;
   Eet_St1 *st1;
   Eet_St2 *st2;
   Eet_St3 *st3;
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd;
   Eet_Data_Descriptor *unified;
   Eet_Data_Descriptor *m;
   void *blob;
   int size;
   int i, pass;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Variant_Test);
   edd = eet_data_descriptor_stream_new(&eddc);

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Variant_Test);
   m = eet_data_descriptor_stream_new(&eddc);

   eddc.version = EET_DATA_DESCRIPTOR_CLASS_VERSION;
   eddc.func.type_get = _eet_variant_type_get;
   eddc.func.type_set = _eet_variant_type_set;
   unified = eet_data_descriptor_stream_new(&eddc);

   EET_DATA_DESCRIPTOR_ADD_MAPPING(unified, "ST1", _eet_st1_dd());
   EET_DATA_DESCRIPTOR_ADD_MAPPING(unified, "ST2", _eet_st2_dd());
   EET_DATA_DESCRIPTOR_ADD_MAPPING(unified, "ST3", _eet_st3_dd());

   EET_DATA_DESCRIPTOR_ADD_VARIANT(edd,
                                   Eet_Variant_Test,
                                   "data",
                                   data,
                                   t,
                                   unified);

   unified = eet_data_descriptor_stream_new(&eddc);
   eet_data_descriptor_element_add(unified, "ST1",
                                   EET_T_UNKNOW, EET_G_LIST,
                                   0, 0, NULL, _eet_st1_dd());
   eet_data_descriptor_element_add(unified, "ST2",
                                   EET_T_UNKNOW, EET_G_LIST,
                                   0, 0, NULL, _eet_st2_dd());

   EET_DATA_DESCRIPTOR_ADD_VARIANT(edd, Eet_Variant_Test,
                                   "data_list", data_list, t, unified);

   EET_DATA_DESCRIPTOR_ADD_LIST(m, Eet_List, "list", list, edd);

   l = calloc(1, sizeof (Eet_List));

#define EVT_NEW(Type_Index)                                    \
  evt = calloc(1, sizeof (Eet_Variant_Test));                  \
  evt->t.type = eet_mapping[Type_Index - 1].name;              \
  st ## Type_Index = calloc(1, sizeof (Eet_St ## Type_Index)); \
  _eet_st ## Type_Index ## _set(st ## Type_Index, i);          \
  evt->data = st ## Type_Index;

   for (i = 0; i < 3; ++i)
     {
        EVT_NEW(1);
        l->list = eina_list_append(l->list, evt);

        st1 = calloc(1, sizeof (Eet_St1));
        _eet_st1_set(st1, i);
        evt->data_list = eina_list_append(evt->data_list, st1);

        EVT_NEW(2);
        l->list = eina_list_append(l->list, evt);

        EVT_NEW(3);
        l->list = eina_list_append(l->list, evt);
     }

   blob = eet_data_descriptor_encode(m, l, &size);
   fail_if(!blob || size <= 0);

#define EVT_CMP(Type_Index)                                            \
  evt = eina_list_nth(l->list, i * 3 + Type_Index - 1);                \
  fail_if(strcmp(evt->t.type, eet_mapping[Type_Index - 1].name) != 0); \
  _eet_st ## Type_Index ## _cmp(evt->data, i);

   /* Decoded as encoded, then through its text dump. */
   for (pass = 0; pass < 2; pass++)
     {
        if (pass) blob = _eet_text_round_trip(blob, &size);

        l = eet_data_descriptor_decode(m, blob, size);
        fail_if(!l);

        fail_if(eina_list_count(l->list) != 9);

        for (i = 0; i < 3; ++i)
          {
             EVT_CMP(1);

             fail_if(!evt->data_list);
             fail_if(eina_list_count(evt->data_list) != 1);

             st1 = eina_list_data_get(evt->data_list);
             _eet_st1_cmp(st1, i);

             EVT_CMP(2);
             EVT_CMP(3);
          }
     }

} /* EFL_START_TEST */
EFL_END_TEST

EFL_START_TEST(eet_test_data_hash_value)
{
   Eet_Hash *h;
   Eina_Value *val;
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd;
   void *blob;
   int size;
   int i;
   double d;
   char *s;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Hash);
   edd = eet_data_descriptor_stream_new(&eddc);

   EET_DATA_DESCRIPTOR_ADD_HASH_VALUE(edd, Eet_Hash, "hash", hash);

   h = calloc(1, sizeof(Eet_Hash));
   h->hash = eina_hash_string_small_new((Eina_Free_Cb)eina_value_free);

   val = eina_value_new(EINA_VALUE_TYPE_INT);
   eina_value_set(val, EET_TEST_INT);
   eina_hash_direct_add(h->hash, "val/int", val);

   val = eina_value_new(EINA_VALUE_TYPE_DOUBLE);
   eina_value_set(val, EET_TEST_DOUBLE);
   eina_hash_direct_add(h->hash, "val/double", val);

   val = eina_value_new(EINA_VALUE_TYPE_STRING);
   eina_value_set(val, EET_TEST_STRING);
   eina_hash_direct_add(h->hash, "val/string", val);

   blob = eet_data_descriptor_encode(edd, h, &size);
   fail_if((!blob) || (size <= 0));

   h = eet_data_descriptor_decode(edd, blob, size);
   fail_if(!h);

   val = (Eina_Value *)eina_hash_find(h->hash, "val/int");
   eina_value_get(val, &i);
   fail_if((!val) || (i != EET_TEST_INT));

   val = (Eina_Value *)eina_hash_find(h->hash, "val/double");
   eina_value_get(val, &d);
   fail_if((!val) || (!EINA_DBL_EQ(d, EET_TEST_DOUBLE)));

   val = (Eina_Value *)eina_hash_find(h->hash, "val/string");
   eina_value_get(val, &s);
   fail_if((!val) || strcmp(s, EET_TEST_STRING));
} /* EFL_START_TEST */
EFL_END_TEST

#define NUMBER_COUNT 512
#define NUMBER_THREADS 8
#define NUMBER_ROUNDS 200

typedef struct _Eet_Test_Numbers Eet_Test_Numbers;
struct _Eet_Test_Numbers
{
   float       *floats;
   double      *doubles;
   Eina_F32p32 *fps;
   int          floats_count;
   int          doubles_count;
   int          fps_count;
};

typedef struct _Eet_Test_Numbers_Run Eet_Test_Numbers_Run;
struct _Eet_Test_Numbers_Run
{
   Eet_File    *ef;
   Eina_Barrier barrier;
   int          bad;
};

typedef struct _Eet_Test_Numbers_Reader Eet_Test_Numbers_Reader;
struct _Eet_Test_Numbers_Reader
{
   Eet_Test_Numbers_Run *run;
   Eet_Data_Descriptor  *edd;
};

static Eet_Data_Descriptor *
_numbers_descriptor_new(void)
{
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Numbers);
   edd = eet_data_descriptor_stream_new(&eddc);
   ck_assert_ptr_ne(edd, NULL);
   EET_DATA_DESCRIPTOR_ADD_BASIC_VAR_ARRAY(edd, Eet_Test_Numbers, "floats", floats, EET_T_FLOAT);
   EET_DATA_DESCRIPTOR_ADD_BASIC_VAR_ARRAY(edd, Eet_Test_Numbers, "doubles", doubles, EET_T_DOUBLE);
   EET_DATA_DESCRIPTOR_ADD_BASIC_VAR_ARRAY(edd, Eet_Test_Numbers, "fps", fps, EET_T_F32P32);
   return edd;
}

static void *
_numbers_read(void *data, Eina_Thread tid EINA_UNUSED)
{
   Eet_Test_Numbers_Reader *reader = data;
   Eet_Test_Numbers_Run *run = reader->run;
   Eet_Test_Numbers *decoded;
   int i;

   eina_barrier_wait(&run->barrier);
   decoded = eet_data_read(run->ef, reader->edd, "numbers");
   if (!decoded || (decoded->floats_count != NUMBER_COUNT) ||
       (decoded->doubles_count != NUMBER_COUNT) || (decoded->fps_count != NUMBER_COUNT))
     {
        __atomic_add_fetch(&run->bad, 1, __ATOMIC_RELAXED);
        return NULL;
     }
   for (i = 0; i < NUMBER_COUNT; i++)
     {
        if (!EINA_FLT_EQ(decoded->floats[i], i * 1.25f) ||
            !EINA_DBL_EQ(decoded->doubles[i], i * -2.5) ||
            (decoded->fps[i] != eina_f32p32_double_from(i * 0.75)))
          __atomic_add_fetch(&run->bad, 1, __ATOMIC_RELAXED);
     }
   free(decoded->floats);
   free(decoded->doubles);
   free(decoded->fps);
   free(decoded);
   return NULL;
}

/* Several threads decode the numbers of one open file at once, which only
 * holds its dictionary for reading. Each round opens the file anew, so that
 * whatever a first read could leave in the dictionary is raced on. Each thread
 * has its own descriptor, so that only the file is shared. */
EFL_START_TEST(eet_test_data_number_decode_threads)
{
   Eet_Test_Numbers_Reader readers[NUMBER_THREADS];
   Eet_Test_Numbers_Run run;
   Eet_Test_Numbers src;
   Eina_Thread threads[NUMBER_THREADS];
   Eina_Tmpstr *path;
   Eina_File *file;
   float floats[NUMBER_COUNT];
   double doubles[NUMBER_COUNT];
   Eina_F32p32 fps[NUMBER_COUNT];
   void *map;
   int fd, r, i;

   for (i = 0; i < NUMBER_COUNT; i++)
     {
        floats[i] = i * 1.25f;
        doubles[i] = i * -2.5;
        fps[i] = eina_f32p32_double_from(i * 0.75);
     }
   src.floats = floats;
   src.doubles = doubles;
   src.fps = fps;
   src.floats_count = NUMBER_COUNT;
   src.doubles_count = NUMBER_COUNT;
   src.fps_count = NUMBER_COUNT;

   for (i = 0; i < NUMBER_THREADS; i++)
     {
        readers[i].run = &run;
        readers[i].edd = _numbers_descriptor_new();
     }

   fd = eina_file_mkstemp("eet_numbers_XXXXXX", &path);
   ck_assert_int_ne(fd, -1);
   close(fd);
   run.ef = eet_open(path, EET_FILE_MODE_WRITE);
   ck_assert_ptr_ne(run.ef, NULL);
   ck_assert_int_ne(eet_data_write(run.ef, readers[0].edd, "numbers", &src, 0), 0);
   ck_assert_int_eq(eet_close(run.ef), EET_ERROR_NONE);

   file = eina_file_open(path, EINA_FALSE);
   ck_assert_ptr_ne(file, NULL);
   map = eina_file_map_all(file, EINA_FILE_POPULATE);
   ck_assert_ptr_ne(map, NULL);

   run.bad = 0;
   ck_assert(eina_barrier_new(&run.barrier, NUMBER_THREADS));
   for (r = 0; r < NUMBER_ROUNDS; r++)
     {
        run.ef = eet_memopen_read(map, eina_file_size_get(file));
        ck_assert_ptr_ne(run.ef, NULL);
        for (i = 0; i < NUMBER_THREADS; i++)
          {
             ck_assert(eina_thread_create(&threads[i], EINA_THREAD_NORMAL, -1,
                                          _numbers_read, &readers[i]));
          }
        for (i = 0; i < NUMBER_THREADS; i++)
          {
             eina_thread_join(threads[i]);
          }
        eet_close(run.ef);
     }
   ck_assert_int_eq(run.bad, 0);

   eina_barrier_free(&run.barrier);
   eina_file_map_free(file, map);
   eina_file_close(file);
   for (i = 0; i < NUMBER_THREADS; i++)
     {
        eet_data_descriptor_free(readers[i].edd);
     }
   unlink(path);
   eina_tmpstr_del(path);
}
EFL_END_TEST

typedef struct _Eet_Test_Powers Eet_Test_Powers;
struct _Eet_Test_Powers
{
   float  *floats;
   double *doubles;
   int     floats_count;
   int     doubles_count;
};

/* Zero and the small powers of two have short strings in the dictionary,
 * which are converted apart from the others. */
EFL_START_TEST(eet_test_data_number_powers_of_two)
{
   const double values[] = { 0.0, 1.0, 2.0, 512.0, 1024.0, 0.5, 0.25, 0.001953125, -1.0 };
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd;
   Eet_Test_Powers src, *decoded;
   Eet_File *ef;
   Eina_Tmpstr *path;
   float floats[EINA_C_ARRAY_LENGTH(values)];
   double doubles[EINA_C_ARRAY_LENGTH(values)];
   unsigned int i;
   int fd;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(values); i++)
     {
        floats[i] = values[i];
        doubles[i] = values[i];
     }
   src.floats = floats;
   src.doubles = doubles;
   src.floats_count = EINA_C_ARRAY_LENGTH(values);
   src.doubles_count = EINA_C_ARRAY_LENGTH(values);

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Powers);
   edd = eet_data_descriptor_stream_new(&eddc);
   ck_assert_ptr_ne(edd, NULL);
   EET_DATA_DESCRIPTOR_ADD_BASIC_VAR_ARRAY(edd, Eet_Test_Powers, "floats", floats, EET_T_FLOAT);
   EET_DATA_DESCRIPTOR_ADD_BASIC_VAR_ARRAY(edd, Eet_Test_Powers, "doubles", doubles, EET_T_DOUBLE);

   fd = eina_file_mkstemp("eet_powers_XXXXXX", &path);
   ck_assert_int_ne(fd, -1);
   close(fd);
   ef = eet_open(path, EET_FILE_MODE_WRITE);
   ck_assert_ptr_ne(ef, NULL);
   ck_assert_int_ne(eet_data_write(ef, edd, "powers", &src, 0), 0);
   ck_assert_int_eq(eet_close(ef), EET_ERROR_NONE);

   ef = eet_open(path, EET_FILE_MODE_READ);
   ck_assert_ptr_ne(ef, NULL);
   decoded = eet_data_read(ef, edd, "powers");
   ck_assert_ptr_ne(decoded, NULL);
   ck_assert_int_eq(decoded->floats_count, src.floats_count);
   ck_assert_int_eq(decoded->doubles_count, src.doubles_count);
   for (i = 0; i < EINA_C_ARRAY_LENGTH(values); i++)
     {
        ck_assert(EINA_FLT_EQ(decoded->floats[i], floats[i]));
        ck_assert(EINA_DBL_EQ(decoded->doubles[i], doubles[i]));
     }

   free(decoded->floats);
   free(decoded->doubles);
   free(decoded);
   eet_close(ef);
   eet_data_descriptor_free(edd);
   unlink(path);
   eina_tmpstr_del(path);
}
EFL_END_TEST

typedef struct _Eet_Test_Spelled Eet_Test_Spelled;
struct _Eet_Test_Spelled
{
   const char *a;
   const char *b;
   const char *c;
   const char *d;
   const char *e;
};

typedef struct _Eet_Test_Spelled_Floats Eet_Test_Spelled_Floats;
struct _Eet_Test_Spelled_Floats
{
   float  a;
   float  b;
   float  c;
   float  d;
   float  e;
};

typedef struct _Eet_Test_Spelled_Doubles Eet_Test_Spelled_Doubles;
struct _Eet_Test_Spelled_Doubles
{
   double a;
   double b;
   double c;
   double d;
   double e;
};

#define SPELLED_ADD(Edd, Type, Member_Type)                               \
   do                                                                     \
     {                                                                    \
        EET_DATA_DESCRIPTOR_ADD_BASIC(Edd, Type, "a", a, Member_Type);    \
        EET_DATA_DESCRIPTOR_ADD_BASIC(Edd, Type, "b", b, Member_Type);    \
        EET_DATA_DESCRIPTOR_ADD_BASIC(Edd, Type, "c", c, Member_Type);    \
        EET_DATA_DESCRIPTOR_ADD_BASIC(Edd, Type, "d", d, Member_Type);    \
        EET_DATA_DESCRIPTOR_ADD_BASIC(Edd, Type, "e", e, Member_Type);    \
     }                                                                    \
   while (0)

/* A string of the dictionary read as a number need not be spelled the way
 * eina_convert_dtoa() does it: the sign of the exponent is optional. */
EFL_START_TEST(eet_test_data_number_from_strings)
{
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd, *edd_floats, *edd_doubles;
   Eet_Test_Spelled src = { "0x1p5", "0x1p12", "0x1p+9", "0x1p+5", "0x3p-2" };
   Eet_Test_Spelled_Floats *floats;
   Eet_Test_Spelled_Doubles *doubles;
   Eet_File *ef;
   Eina_Tmpstr *path;
   int fd;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Spelled);
   edd = eet_data_descriptor_stream_new(&eddc);
   ck_assert_ptr_ne(edd, NULL);
   SPELLED_ADD(edd, Eet_Test_Spelled, EET_T_STRING);

   /* under one name, for the three to read the same entry */
   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Spelled_Floats);
   eddc.name = "Eet_Test_Spelled";
   edd_floats = eet_data_descriptor_stream_new(&eddc);
   ck_assert_ptr_ne(edd_floats, NULL);
   SPELLED_ADD(edd_floats, Eet_Test_Spelled_Floats, EET_T_FLOAT);

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Spelled_Doubles);
   eddc.name = "Eet_Test_Spelled";
   edd_doubles = eet_data_descriptor_stream_new(&eddc);
   ck_assert_ptr_ne(edd_doubles, NULL);
   SPELLED_ADD(edd_doubles, Eet_Test_Spelled_Doubles, EET_T_DOUBLE);

   fd = eina_file_mkstemp("eet_spelled_XXXXXX", &path);
   ck_assert_int_ne(fd, -1);
   close(fd);
   ef = eet_open(path, EET_FILE_MODE_WRITE);
   ck_assert_ptr_ne(ef, NULL);
   ck_assert_int_ne(eet_data_write(ef, edd, "spelled", &src, 0), 0);
   ck_assert_int_eq(eet_close(ef), EET_ERROR_NONE);

   ef = eet_open(path, EET_FILE_MODE_READ);
   ck_assert_ptr_ne(ef, NULL);

   floats = eet_data_read(ef, edd_floats, "spelled");
   ck_assert_ptr_ne(floats, NULL);
   ck_assert(EINA_FLT_EQ(floats->a, 32.0f));
   ck_assert(EINA_FLT_EQ(floats->b, 4096.0f));
   ck_assert(EINA_FLT_EQ(floats->c, 512.0f));
   ck_assert(EINA_FLT_EQ(floats->d, 32.0f));
   ck_assert(EINA_FLT_EQ(floats->e, 0.75f));

   doubles = eet_data_read(ef, edd_doubles, "spelled");
   ck_assert_ptr_ne(doubles, NULL);
   ck_assert(EINA_DBL_EQ(doubles->a, 32.0));
   ck_assert(EINA_DBL_EQ(doubles->b, 4096.0));
   ck_assert(EINA_DBL_EQ(doubles->c, 512.0));
   ck_assert(EINA_DBL_EQ(doubles->d, 32.0));
   ck_assert(EINA_DBL_EQ(doubles->e, 0.75));

   free(floats);
   free(doubles);
   eet_close(ef);
   eet_data_descriptor_free(edd);
   eet_data_descriptor_free(edd_floats);
   eet_data_descriptor_free(edd_doubles);
   unlink(path);
   eina_tmpstr_del(path);
}
EFL_END_TEST

/* The same without a dictionary, where the strings are in the data. */
EFL_START_TEST(eet_test_data_number_from_strings_no_dictionary)
{
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd, *edd_floats, *edd_doubles;
   Eet_Test_Spelled src = { "0x1p5", "0x1p12", "0x1p+9", "0x1p-2", "0x3p-2" };
   Eet_Test_Spelled_Floats *floats;
   Eet_Test_Spelled_Doubles *doubles;
   void *blob;
   int size;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Spelled);
   edd = eet_data_descriptor_stream_new(&eddc);
   ck_assert_ptr_ne(edd, NULL);
   SPELLED_ADD(edd, Eet_Test_Spelled, EET_T_STRING);

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Spelled_Floats);
   eddc.name = "Eet_Test_Spelled";
   edd_floats = eet_data_descriptor_stream_new(&eddc);
   ck_assert_ptr_ne(edd_floats, NULL);
   SPELLED_ADD(edd_floats, Eet_Test_Spelled_Floats, EET_T_FLOAT);

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Spelled_Doubles);
   eddc.name = "Eet_Test_Spelled";
   edd_doubles = eet_data_descriptor_stream_new(&eddc);
   ck_assert_ptr_ne(edd_doubles, NULL);
   SPELLED_ADD(edd_doubles, Eet_Test_Spelled_Doubles, EET_T_DOUBLE);

   blob = eet_data_descriptor_encode(edd, &src, &size);
   ck_assert_ptr_ne(blob, NULL);

   floats = eet_data_descriptor_decode(edd_floats, blob, size);
   ck_assert_ptr_ne(floats, NULL);
   ck_assert(EINA_FLT_EQ(floats->a, 32.0f));
   ck_assert(EINA_FLT_EQ(floats->b, 4096.0f));
   ck_assert(EINA_FLT_EQ(floats->c, 512.0f));
   ck_assert(EINA_FLT_EQ(floats->d, 0.25f));
   ck_assert(EINA_FLT_EQ(floats->e, 0.75f));

   doubles = eet_data_descriptor_decode(edd_doubles, blob, size);
   ck_assert_ptr_ne(doubles, NULL);
   ck_assert(EINA_DBL_EQ(doubles->a, 32.0));
   ck_assert(EINA_DBL_EQ(doubles->b, 4096.0));
   ck_assert(EINA_DBL_EQ(doubles->c, 512.0));
   ck_assert(EINA_DBL_EQ(doubles->d, 0.25));
   ck_assert(EINA_DBL_EQ(doubles->e, 0.75));

   free(floats);
   free(doubles);
   free(blob);
   eet_data_descriptor_free(edd);
   eet_data_descriptor_free(edd_floats);
   eet_data_descriptor_free(edd_doubles);
}
EFL_END_TEST

#define SHARED_THREADS 4
#define SHARED_STRINGS 12
#define SHARED_DECODE_ROUNDS 5000
#define SHARED_ENCODE_ROUNDS 1000

typedef struct _Eet_Test_Shared Eet_Test_Shared;
struct _Eet_Test_Shared
{
   char *strings[SHARED_STRINGS];
};

typedef struct _Eet_Test_Shared_Run Eet_Test_Shared_Run;
struct _Eet_Test_Shared_Run
{
   Eina_Barrier         barrier;
   Eet_Data_Descriptor *edd;
   Eet_File            *ef;
   void                *blob;
   int                  size;
   int                  bad;
};

static Eet_Data_Descriptor *
_shared_descriptor_new(int count)
{
   static const char *names[SHARED_STRINGS] = {
      "alpha", "beta", "gamma", "delta", "epsilon", "zeta",
      "eta", "theta", "iota", "kappa", "lambda", "mu"
   };
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd;
   int i;

   EET_EINA_FILE_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Shared);
   edd = eet_data_descriptor_file_new(&eddc);
   ck_assert_ptr_ne(edd, NULL);
   for (i = 0; i < count; i++)
     eet_data_descriptor_element_add(edd, names[i], EET_T_STRING, EET_G_UNKNOWN,
                                     i * sizeof(char *), 0, NULL, NULL);
   return edd;
}

static void
_shared_fill(Eet_Test_Shared *shared, char buf[SHARED_STRINGS][32], int round)
{
   int i;

   for (i = 0; i < SHARED_STRINGS; i++)
     {
        snprintf(buf[i], sizeof(buf[i]), "string %d of %d", i, round);
        shared->strings[i] = buf[i];
     }
}

static Eina_Bool
_shared_check(const Eet_Test_Shared *shared, int round)
{
   char buf[SHARED_STRINGS][32];
   Eet_Test_Shared wanted;
   int i;

   if (!shared) return EINA_FALSE;
   _shared_fill(&wanted, buf, round);
   for (i = 0; i < SHARED_STRINGS; i++)
     {
        if (!eina_streq(shared->strings[i], wanted.strings[i])) return EINA_FALSE;
     }
   return EINA_TRUE;
}

static void
_shared_free(Eet_Test_Shared *shared)
{
   int i;

   if (!shared) return;
   for (i = 0; i < SHARED_STRINGS; i++)
     eina_stringshare_del(shared->strings[i]);
   free(shared);
}

static void
_shared_threads_run(Eet_Test_Shared_Run *run, Eina_Thread *threads, Eina_Thread_Cb func)
{
   int i;

   run->bad = 0;
   ck_assert(eina_barrier_new(&run->barrier, SHARED_THREADS + 1));
   for (i = 0; i < SHARED_THREADS; i++)
     ck_assert(eina_thread_create(&threads[i], EINA_THREAD_NORMAL, -1, func, run));
}

static void
_shared_threads_end(Eet_Test_Shared_Run *run, Eina_Thread *threads)
{
   int i;

   for (i = 0; i < SHARED_THREADS; i++)
     eina_thread_join(threads[i]);
   eina_barrier_free(&run->barrier);
}

static void *
_shared_decode(void *data, Eina_Thread tid EINA_UNUSED)
{
   Eet_Test_Shared_Run *run = data;
   Eet_Test_Shared *shared;
   int r;

   for (r = 0; r < SHARED_DECODE_ROUNDS; r++)
     {
        eina_barrier_wait(&run->barrier);
        shared = eet_data_descriptor_decode(run->edd, run->blob, run->size);
        if (!_shared_check(shared, 0))
          __atomic_add_fetch(&run->bad, 1, __ATOMIC_RELAXED);
        _shared_free(shared);
        eina_barrier_wait(&run->barrier);
     }
   return NULL;
}

/* Several threads decode with one descriptor, that is new each round: what a
 * first decode could leave in it is raced on. */
EFL_START_TEST(eet_test_data_descriptor_decode_threads)
{
   char buf[SHARED_STRINGS][32];
   Eina_Thread threads[SHARED_THREADS];
   Eet_Test_Shared_Run run = { 0 };
   Eet_Test_Shared src;
   int r;

   _shared_fill(&src, buf, 0);
   run.edd = _shared_descriptor_new(SHARED_STRINGS);
   run.blob = eet_data_descriptor_encode(run.edd, &src, &run.size);
   ck_assert_ptr_ne(run.blob, NULL);
   eet_data_descriptor_free(run.edd);

   _shared_threads_run(&run, threads, _shared_decode);
   for (r = 0; r < SHARED_DECODE_ROUNDS; r++)
     {
        run.edd = _shared_descriptor_new(SHARED_STRINGS);
        eina_barrier_wait(&run.barrier);
        eina_barrier_wait(&run.barrier);
        eet_data_descriptor_free(run.edd);
     }
   _shared_threads_end(&run, threads);
   ck_assert_int_eq(run.bad, 0);
   free(run.blob);
}
EFL_END_TEST

static void *
_shared_encode(void *data, Eina_Thread tid EINA_UNUSED)
{
   Eet_Test_Shared_Run *run = data;
   char buf[SHARED_STRINGS][32], key[64];
   Eet_Test_Shared src, *shared;
   int r;

   for (r = 1; r <= SHARED_ENCODE_ROUNDS; r++)
     {
        _shared_fill(&src, buf, r);
        snprintf(key, sizeof(key), "%p/%d", (void *)buf, r);
        eina_barrier_wait(&run->barrier);
        if (!eet_data_write(run->ef, run->edd, key, &src, 0))
          __atomic_add_fetch(&run->bad, 1, __ATOMIC_RELAXED);
        shared = eet_data_read(run->ef, run->edd, key);
        if (!_shared_check(shared, r))
          __atomic_add_fetch(&run->bad, 1, __ATOMIC_RELAXED);
        free(shared);
     }
   return NULL;
}

/* Several threads write the same strings in one file, and read them back. The
 * dictionary has each string once, and owns the ones that are read. */
EFL_START_TEST(eet_test_data_dictionary_encode_threads)
{
   char buf[SHARED_STRINGS][32];
   Eina_Thread threads[SHARED_THREADS];
   Eet_Test_Shared_Run run = { 0 };
   Eet_Test_Shared src, *shared;
   Eet_Dictionary *ed;
   Eina_Tmpstr *path;
   int fd, r, count;

   fd = eina_file_mkstemp("eet_shared_XXXXXX", &path);
   ck_assert_int_ne(fd, -1);
   close(fd);
   run.edd = _shared_descriptor_new(SHARED_STRINGS);
   run.ef = eet_open(path, EET_FILE_MODE_WRITE);
   ck_assert_ptr_ne(run.ef, NULL);
   _shared_fill(&src, buf, 0);
   ck_assert_int_ne(eet_data_write(run.ef, run.edd, "first", &src, 0), 0);
   ck_assert_int_eq(eet_close(run.ef), EET_ERROR_NONE);

   run.ef = eet_open(path, EET_FILE_MODE_READ_WRITE);
   ck_assert_ptr_ne(run.ef, NULL);
   ed = eet_dictionary_get(run.ef);
   count = eet_dictionary_count(ed);
   _shared_threads_run(&run, threads, _shared_encode);
   for (r = 0; r < SHARED_ENCODE_ROUNDS; r++)
     {
        eina_barrier_wait(&run.barrier);
        if (!(r % 100)) eet_sync(run.ef);
     }
   _shared_threads_end(&run, threads);
   ck_assert_int_eq(run.bad, 0);
   ck_assert_int_eq(eet_dictionary_count(ed),
                    count + (SHARED_ENCODE_ROUNDS * SHARED_STRINGS));
   ck_assert_int_eq(eet_close(run.ef), EET_ERROR_NONE);

   run.ef = eet_open(path, EET_FILE_MODE_READ);
   ck_assert_ptr_ne(run.ef, NULL);
   shared = eet_data_read(run.ef, run.edd, "first");
   ck_assert(_shared_check(shared, 0));
   free(shared);
   eet_close(run.ef);

   eet_data_descriptor_free(run.edd);
   unlink(path);
   eina_tmpstr_del(path);
}
EFL_END_TEST

/* A descriptor can get more elements after it was used to decode. */
EFL_START_TEST(eet_test_data_descriptor_add_after_decode)
{
   char buf[SHARED_STRINGS][32];
   Eet_Data_Descriptor *edd, *full;
   Eet_Test_Shared src, *shared;
   void *blob;
   int size;

   _shared_fill(&src, buf, 0);
   full = _shared_descriptor_new(SHARED_STRINGS);
   blob = eet_data_descriptor_encode(full, &src, &size);
   ck_assert_ptr_ne(blob, NULL);

   edd = _shared_descriptor_new(1);
   shared = eet_data_descriptor_decode(edd, blob, size);
   ck_assert_ptr_ne(shared, NULL);
   ck_assert_str_eq(shared->strings[0], src.strings[0]);
   ck_assert_ptr_eq(shared->strings[1], NULL);
   _shared_free(shared);

   eet_data_descriptor_element_add(edd, "beta", EET_T_STRING, EET_G_UNKNOWN,
                                   sizeof(char *), 0, NULL, NULL);
   shared = eet_data_descriptor_decode(edd, blob, size);
   ck_assert_ptr_ne(shared, NULL);
   ck_assert_str_eq(shared->strings[0], src.strings[0]);
   ck_assert_str_eq(shared->strings[1], src.strings[1]);
   _shared_free(shared);

   free(blob);
   eet_data_descriptor_free(edd);
   eet_data_descriptor_free(full);
}
EFL_END_TEST

typedef struct _Eet_Test_Pair Eet_Test_Pair;
struct _Eet_Test_Pair
{
   int ab, ac;
};

/* Data without a dictionary has its names in the buffer, where the next data
 * can have others at the same place. These two have the same hash. */
EFL_START_TEST(eet_test_data_descriptor_buffer_reused)
{
   Eet_Data_Descriptor_Class eddc;
   Eet_Data_Descriptor *edd, *edd_ab, *edd_ac;
   Eet_Test_Pair src = { 1, 2 }, *pair;
   void *ab, *ac;
   char buffer[256];
   int ab_size, ac_size;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Eet_Test_Pair);
   edd = eet_data_descriptor_stream_new(&eddc);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd, Eet_Test_Pair, "ab", ab, EET_T_INT);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd, Eet_Test_Pair, "ac", ac, EET_T_INT);
   edd_ab = eet_data_descriptor_stream_new(&eddc);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_ab, Eet_Test_Pair, "ab", ab, EET_T_INT);
   edd_ac = eet_data_descriptor_stream_new(&eddc);
   EET_DATA_DESCRIPTOR_ADD_BASIC(edd_ac, Eet_Test_Pair, "ac", ac, EET_T_INT);

   ab = eet_data_descriptor_encode(edd_ab, &src, &ab_size);
   ac = eet_data_descriptor_encode(edd_ac, &src, &ac_size);
   ck_assert_ptr_ne(ab, NULL);
   ck_assert_ptr_ne(ac, NULL);
   ck_assert_int_le(ab_size, sizeof(buffer));
   ck_assert_int_eq(ab_size, ac_size);

   memcpy(buffer, ab, ab_size);
   pair = eet_data_descriptor_decode(edd, buffer, ab_size);
   ck_assert_ptr_ne(pair, NULL);
   ck_assert_int_eq(pair->ab, 1);
   ck_assert_int_eq(pair->ac, 0);
   free(pair);

   memcpy(buffer, ac, ac_size);
   pair = eet_data_descriptor_decode(edd, buffer, ac_size);
   ck_assert_ptr_ne(pair, NULL);
   ck_assert_int_eq(pair->ab, 0);
   ck_assert_int_eq(pair->ac, 2);
   free(pair);

   free(ab);
   free(ac);
   eet_data_descriptor_free(edd);
   eet_data_descriptor_free(edd_ab);
   eet_data_descriptor_free(edd_ac);
}
EFL_END_TEST

void eet_test_data(TCase *tc)
{
   tcase_add_test(tc, eet_test_data_basic_type_encoding_decoding);
   tcase_add_test(tc, eet_test_data_type_encoding_decoding);
   tcase_add_test(tc, eet_test_data_type_dump_undump);
   tcase_add_test(tc, eet_test_data_type_escape_dump_undump);
   tcase_add_test(tc, eet_test_data_fp);
   tcase_add_test(tc, eet_test_data_union);
   tcase_add_test(tc, eet_test_data_variant);
   tcase_add_test(tc, eet_test_data_hash_value);
   tcase_add_test(tc, eet_test_data_number_decode_threads);
   tcase_add_test(tc, eet_test_data_number_powers_of_two);
   tcase_add_test(tc, eet_test_data_number_from_strings);
   tcase_add_test(tc, eet_test_data_number_from_strings_no_dictionary);
   tcase_add_test(tc, eet_test_data_descriptor_decode_threads);
   tcase_add_test(tc, eet_test_data_dictionary_encode_threads);
   tcase_add_test(tc, eet_test_data_descriptor_add_after_decode);
   tcase_add_test(tc, eet_test_data_descriptor_buffer_reused);
}
