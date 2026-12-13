#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include <Eolian.h>

#include "emit.h"

// efl_gen.h and efl_gen.c: one conversion helper per type, one thunk per
// property accessor, tables for classes and events. The helpers share a
// scheme: _from_<t>(env, js, key, &storage) converts a JS value into the
// storage type of <t> and throws a TypeError naming key on a mismatch;
// _to_<t>(env, value) converts back.

typedef struct
{
   Eina_Strbuf *helpers; // enum and struct helpers, nested ones first
   Eina_Hash *done;      // helper name -> (void *)1
} Et_Gen;

static void
_ln(Eina_Strbuf *b, const char *fmt, ...) EINA_PRINTF(2, 3);

static void
_ln(Eina_Strbuf *b, const char *fmt, ...)
{
   va_list ap;

   va_start(ap, fmt);
   eina_strbuf_append_vprintf(b, fmt, ap);
   va_end(ap);
}

// A C identifier made from a C type name.
static char *
_ident(const char *c_type)
{
   char *d = strdup(c_type), *p;

   for (p = d; *p; p++)
     {
        if (!isalnum((unsigned char)*p)) *p = '_';
     }
   return d;
}

static char *
_helper_name(const Et_Type *t)
{
   char *id = _ident(t->c_type);
   Eina_Strbuf *b = eina_strbuf_new();
   char *r;

   eina_strbuf_append_printf(b, "%s_%s", (t->kind == ET_ENUM) ? "e" : "s", id);
   free(id);
   r = eina_strbuf_string_steal(b);
   eina_strbuf_free(b);
   return r;
}

// The type a converted value is held in before it is cast to the C type.
static const char *
_storage(const Et_Type *t)
{
   switch (t->kind)
     {
      case ET_BOOL: return "Eina_Bool";
      case ET_NUMBER: return "double";
      case ET_STRING: return "char *";
      case ET_ENUM: return "int";
      case ET_SIZE2D: return "Eina_Size2D";
      case ET_POS2D: return "Eina_Position2D";
      case ET_RECT: return "Eina_Rect";
      default: return t->c_type;
     }
}

// The name of the _from_/_to_ helper pair, written to buf.
static const char *
_hname(const Et_Type *t, char *buf, size_t len)
{
   switch (t->kind)
     {
      case ET_BOOL: return "bool";
      case ET_NUMBER: return "num";
      case ET_STRING: return "str";
      case ET_SIZE2D: return "size2d";
      case ET_POS2D: return "pos2d";
      case ET_RECT: return "rect";
      case ET_OBJECT: return "obj";
      default:
        {
           char *n = _helper_name(t);

           snprintf(buf, len, "%s", n);
           free(n);
           return buf;
        }
     }
}

// The expression turning storage value s into the C type.
static void
_cast(Eina_Strbuf *b, const Et_Type *t, const char *s)
{
   switch (t->kind)
     {
      case ET_BOOL:
      case ET_NUMBER:
      case ET_STRING:
      case ET_ENUM:
        eina_strbuf_append_printf(b, "(%s)%s", t->c_type, s);
        break;
      default:
        eina_strbuf_append(b, s);
        break;
     }
}

// The call converting the lvalue-or-rvalue expr of the C type to a napi_value.
static void
_to_call(Eina_Strbuf *b, const Et_Type *t, const char *expr)
{
   char hn[160];
   const char *h = _hname(t, hn, sizeof(hn));

   switch (t->kind)
     {
      case ET_BOOL: _ln(b, "_to_bool(env, (%s))", expr); break;
      case ET_NUMBER: _ln(b, "_to_num(env, (double)(%s))", expr); break;
      case ET_STRING: _ln(b, "_to_str(env, (const char *)(%s))", expr); break;
      case ET_ENUM: _ln(b, "_to_%s(env, (int)(%s))", h, expr); break;
      case ET_STRUCT: _ln(b, "_to_%s(env, &(%s))", h, expr); break;
      case ET_OBJECT: _ln(b, "_to_obj(env, (Eo *)(%s))", expr); break;
      default: _ln(b, "_to_%s(env, %s)", h, expr); break;
     }
}

// The arguments of _range() for the C type of a number: the mode (0 double,
// 1 float, 2 signed integer, 3 unsigned integer) and the width in bits.
static void
_range_args(Eina_Strbuf *b, const Et_Type *t)
{
   if (!strcmp(t->c_type, "double")) eina_strbuf_append(b, "0, 0");
   else if (!strcmp(t->c_type, "float")) eina_strbuf_append(b, "1, 32");
   else
     eina_strbuf_append_printf(b, "(((%s)-1 > (%s)0) ? 3 : 2), (unsigned int)(sizeof(%s) * 8)",
                               t->c_type, t->c_type, t->c_type);
}

// After a number was read into storage s, checks it fits the C type.
static void
_range_check(Eina_Strbuf *b, const Et_Type *t, const char *key, const char *s,
             const char *ind, const char *fail)
{
   Eina_Strbuf *a;

   if (t->kind != ET_NUMBER) return;
   a = eina_strbuf_new();
   _range_args(a, t);
   _ln(b, "%sif (!_range(env, %s, %s, %s)) %s\n", ind, key, s, eina_strbuf_string_get(a), fail);
   eina_strbuf_free(a);
}

static Eina_Bool
_has_string(const Et_Type *t)
{
   const Eina_List *l;
   const Et_Field *f;

   if (t->kind == ET_STRING) return EINA_TRUE;
   if (t->kind != ET_STRUCT) return EINA_FALSE;
   EINA_LIST_FOREACH(t->fields, l, f)
     if (_has_string(f->type)) return EINA_TRUE;
   return EINA_FALSE;
}

// Setting needs an owned copy of every string, which the nested helpers do
// not keep, so a struct with a string can be read but not set.
static Eina_Bool
_settable(const Et_Prop *p)
{
   const Eina_List *l;
   const Et_Type *t;

   EINA_LIST_FOREACH(p->values, l, t)
     if ((t->kind == ET_STRUCT) && _has_string(t)) return EINA_FALSE;
   return EINA_TRUE;
}

// Enum and struct helpers

static void _helpers_for(Et_Gen *g, const Et_Type *t);

static void
_enum_helpers(Et_Gen *g, const Et_Type *t, const char *name)
{
   Eina_Strbuf *b = g->helpers;
   Eina_Iterator *it = eolian_typedecl_enum_fields_get(t->decl);
   const Eolian_Enum_Type_Field *fl;
   const Eina_List *l;
   const char *s;
   char *ts = et_ts_type(t);
   Eina_Strbuf *esc = eina_strbuf_new();
   Eina_Strbuf *valid = eina_strbuf_new();
   int n = 0;

   et_c_escape(esc, ts);
   free(ts);
   EINA_LIST_FOREACH(t->enum_names, l, s)
     eina_strbuf_append_printf(valid, "%s%s", (l == t->enum_names) ? "" : ", ", s);

   _ln(b, "static const char *const _names_%s[] =\n{\n", name);
   EINA_LIST_FOREACH(t->enum_names, l, s)
     _ln(b, "   \"%s\",\n", s);
   _ln(b, "};\n\nstatic const int _values_%s[] =\n{\n", name);
   EINA_ITERATOR_FOREACH(it, fl)
     {
        Eina_Stringshare *cn = eolian_typedecl_enum_field_c_constant_get(fl);

        _ln(b, "   (int)%s,\n", cn);
        eina_stringshare_del(cn);
        n++;
     }
   eina_iterator_free(it);
   _ln(b,
       "};\n\nstatic Eina_Bool\n"
       "_from_%s(napi_env env, napi_value v, const char *key, int *out)\n{\n"
       "   napi_valuetype vt = napi_undefined;\n"
       "   unsigned int i;\n\n"
       "   if (napi_typeof(env, v, &vt) != napi_ok) return EINA_FALSE;\n"
       "   if (vt == napi_number)\n"
       "     {\n"
       "        double d;\n\n"
       "        if (napi_get_value_double(env, v, &d) != napi_ok) return EINA_FALSE;\n"
       "        if (!_range(env, key, d, 2, 32)) return EINA_FALSE;\n"
       "        *out = (int)d;\n"
       "        return EINA_TRUE;\n"
       "     }\n"
       "   if (vt == napi_string)\n"
       "     {\n"
       "        char nm[128];\n"
       "        size_t len = 0;\n\n"
       "        if (napi_get_value_string_utf8(env, v, nm, sizeof(nm), &len) != napi_ok)\n"
       "          return EINA_FALSE;\n"
       "        for (i = 0; i < %d; i++)\n"
       "          if (!strcmp(nm, _names_%s[i]))\n"
       "            {\n"
       "               *out = _values_%s[i];\n"
       "               return EINA_TRUE;\n"
       "            }\n"
       "        _throw(env, \"%%s: unknown name '%%s', valid names are: %s\", key, nm);\n"
       "        return EINA_FALSE;\n"
       "     }\n"
       "   _throw(env, \"%%s: expected %s\", key);\n"
       "   return EINA_FALSE;\n"
       "}\n\n",
       name, n, name, name, eina_strbuf_string_get(valid), eina_strbuf_string_get(esc));
   _ln(b,
       "static napi_value\n"
       "_to_%s(napi_env env, int v)\n{\n"
       "   unsigned int i;\n\n"
       "   for (i = 0; i < %d; i++)\n"
       "     if (_values_%s[i] == v) return _to_str(env, _names_%s[i]);\n"
       "   return _to_num(env, (double)v);\n"
       "}\n\n",
       name, n, name, name);
   eina_strbuf_free(esc);
   eina_strbuf_free(valid);
}

static void
_struct_helpers(Et_Gen *g, const Et_Type *t, const char *name)
{
   Eina_Strbuf *b = g->helpers;
   const Eina_List *l;
   const Et_Field *f;
   char *ts = et_ts_type(t);
   Eina_Strbuf *esc = eina_strbuf_new();
   Eina_Bool from = !_has_string(t);

   et_c_escape(esc, ts);
   free(ts);
   if (from)
     {
        _ln(b,
            "static Eina_Bool\n"
            "_from_%s(napi_env env, napi_value v, const char *key, %s *out)\n{\n"
            "   napi_valuetype vt = napi_undefined;\n"
            "   napi_value fv;\n"
            "   char k[160];\n\n"
            "   if ((napi_typeof(env, v, &vt) != napi_ok) || (vt != napi_object))\n"
            "     {\n"
            "        _throw(env, \"%%s: expected %s\", key);\n"
            "        return EINA_FALSE;\n"
            "     }\n"
            "   memset(out, 0, sizeof(*out));\n",
            name, t->c_type, eina_strbuf_string_get(esc));
        EINA_LIST_FOREACH(t->fields, l, f)
          {
             char hn[160];
             const char *h = _hname(f->type, hn, sizeof(hn));
             Eina_Strbuf *cs = eina_strbuf_new();
             char dst[200];

             snprintf(dst, sizeof(dst), "out->%s", f->name);
             _ln(b,
                 "   snprintf(k, sizeof(k), \"%%s.%%s\", key, \"%s\");\n"
                 "   if (napi_get_named_property(env, v, \"%s\", &fv) != napi_ok)\n"
                 "     return EINA_FALSE;\n"
                 "   {\n"
                 "      %s s;\n\n"
                 "      memset(&s, 0, sizeof(s));\n"
                 "      if (!_from_%s(env, fv, k, &s)) return EINA_FALSE;\n",
                 f->name, f->name, _storage(f->type), h);
             _range_check(b, f->type, "k", "s", "      ", "return EINA_FALSE;");
             _ln(b, "      %s = ", dst);
             _cast(cs, f->type, "s");
             _ln(b, "%s;\n   }\n", eina_strbuf_string_get(cs));
             eina_strbuf_free(cs);
          }
        _ln(b, "   return EINA_TRUE;\n}\n\n");
     }
   _ln(b,
       "static napi_value\n"
       "_to_%s(napi_env env, const %s *in)\n{\n"
       "   napi_value o, fv;\n\n"
       "   if (napi_create_object(env, &o) != napi_ok) return NULL;\n",
       name, t->c_type);
   EINA_LIST_FOREACH(t->fields, l, f)
     {
        Eina_Strbuf *e = eina_strbuf_new();

        _ln(e, "in->%s", f->name);
        _ln(b, "   fv = ");
        _to_call(b, f->type, eina_strbuf_string_get(e));
        _ln(b, ";\n   if (!fv || (napi_set_named_property(env, o, \"%s\", fv) != napi_ok))\n"
               "     return NULL;\n",
            f->name);
        eina_strbuf_free(e);
     }
   _ln(b, "   return o;\n}\n\n");
   eina_strbuf_free(esc);
}

static void
_helpers_for(Et_Gen *g, const Et_Type *t)
{
   char *name;

   if (t->kind == ET_STRUCT)
     {
        const Eina_List *l;
        const Et_Field *f;

        EINA_LIST_FOREACH(t->fields, l, f)
          _helpers_for(g, f->type);
     }
   if ((t->kind != ET_ENUM) && (t->kind != ET_STRUCT)) return;
   name = _helper_name(t);
   if (eina_hash_find(g->done, name))
     {
        free(name);
        return;
     }
   eina_hash_add(g->done, name, (void *)1);
   if (t->kind == ET_ENUM) _enum_helpers(g, t, name);
   else _struct_helpers(g, t, name);
   free(name);
}

// Thunks

static const char *
_fn(Eina_Stringshare *s)
{
   static char buf[256];

   snprintf(buf, sizeof(buf), "%s", s);
   eina_stringshare_del(s);
   return buf;
}

static void
_guard(Eina_Strbuf *b, const Et_Prop *p, const char *fail)
{
   Eina_Stringshare *gf = eolian_class_c_get_function_name_get(p->declared_by);

   _ln(b, "   if (!efl_isa(obj, %s()))\n     {\n"
          "        _noprop(env, obj, \"%s\");\n        %s\n     }\n",
       _fn(gf), p->key, fail);
}

static void
_set_thunk(Et_Gen *g, Eina_Strbuf *b, const Et_Prop *p)
{
   Eina_Stringshare *cn = eolian_function_full_c_name_get(p->func, EOLIAN_PROP_SET);
   unsigned int n = eina_list_count(p->values), i = 0;
   const Eina_List *l;
   const Et_Type *t;
   char *ts = et_ts_prop_type(p);
   Eina_Strbuf *esc = eina_strbuf_new();

   et_c_escape(esc, ts);
   free(ts);
   _ln(b, "static int\n_set_%d(napi_env env, Eo *obj, napi_value v)\n{\n   int ret = -1;\n", p->id);
   EINA_LIST_FOREACH(p->values, l, t)
     {
        _helpers_for(g, t);
        _ln(b, "   %s s%u;\n", _storage(t), i);
        if (n > 1) _ln(b, "   napi_value e%u;\n", i);
        i++;
     }
   _ln(b, "\n");
   i = 0;
   EINA_LIST_FOREACH(p->values, l, t)
     {
        if (t->kind == ET_STRING) _ln(b, "   s%u = NULL;\n", i);
        else _ln(b, "   memset(&s%u, 0, sizeof(s%u));\n", i, i);
        i++;
     }
   _guard(b, p, "return -1;");
   if (p->construct_only)
     _ln(b, "   if (efl_finalized_get(obj))\n     {\n"
            "        _throw_coded(env, \"EFL_CONSTRUCT_ONLY\", \"%s can only be set at creation\");\n"
            "        return -1;\n     }\n", p->key);
   if (n > 1)
     _ln(b, "   if (!_tuple_check(env, v, \"%s\", %u, \"%s\")) return -1;\n", p->key, n,
         eina_strbuf_string_get(esc));
   i = 0;
   EINA_LIST_FOREACH(p->values, l, t)
     {
        char hn[160];
        const char *h = _hname(t, hn, sizeof(hn));

        if (n > 1)
          {
             _ln(b, "   if (napi_get_element(env, v, %u, &e%u) != napi_ok) goto end;\n", i, i);
             char sv[16];

             snprintf(sv, sizeof(sv), "s%u", i);
             _ln(b, "   {\n      char k[160];\n\n"
                    "      snprintf(k, sizeof(k), \"%%s[%u]\", \"%s\");\n"
                    "      if (!_from_%s(env, e%u, k, &s%u)) goto end;\n", i, p->key, h, i, i);
             _range_check(b, t, "k", sv, "      ", "goto end;");
             _ln(b, "   }\n");
          }
        else
          {
             char sv[16], kv[200];

             snprintf(sv, sizeof(sv), "s%u", i);
             snprintf(kv, sizeof(kv), "\"%s\"", p->key);
             _ln(b, "   if (!_from_%s(env, v, \"%s\", &s%u)) goto end;\n", h, p->key, i);
             _range_check(b, t, kv, sv, "   ", "goto end;");
          }
        i++;
     }
   _ln(b, "   %s(obj", _fn(cn));
   i = 0;
   EINA_LIST_FOREACH(p->values, l, t)
     {
        Eina_Strbuf *c = eina_strbuf_new();
        char s[16];

        snprintf(s, sizeof(s), "s%u", i++);
        _cast(c, t, s);
        _ln(b, ", %s", eina_strbuf_string_get(c));
        eina_strbuf_free(c);
     }
   _ln(b, ");\n   ret = 1;\n\nend:\n");
   i = 0;
   EINA_LIST_FOREACH(p->values, l, t)
     {
        if (t->kind == ET_STRING) _ln(b, "   free(s%u);\n", i);
        i++;
     }
   _ln(b, "   return ret;\n}\n\n");
   eina_strbuf_free(esc);
}

static void
_get_thunk(Et_Gen *g, Eina_Strbuf *b, const Et_Prop *p)
{
   Eina_Stringshare *cn = eolian_function_full_c_name_get(p->func, EOLIAN_PROP_GET);
   unsigned int n = eina_list_count(p->values), i = 0;
   Eina_Bool direct = (n == 1) && !eolian_function_return_type_get(p->func, EOLIAN_PROP_GET);
   const Eina_List *l;
   const Et_Type *t;

   _ln(b, "static napi_value\n_get_%d(napi_env env, Eo *obj)\n{\n", p->id);
   EINA_LIST_FOREACH(p->values, l, t)
     {
        _helpers_for(g, t);
        _ln(b, "   %s r%u = { 0 };\n", t->c_type, i++);
     }
   if (n > 1) _ln(b, "   napi_value arr, ev;\n");
   _ln(b, "\n");
   _guard(b, p, "return NULL;");
   if (direct)
     {
        Eina_Strbuf *e = eina_strbuf_new();

        _ln(b, "   r0 = %s(obj);\n   return ", _fn(cn));
        _ln(e, "r0");
        _to_call(b, eina_list_data_get(p->values), eina_strbuf_string_get(e));
        eina_strbuf_free(e);
        _ln(b, ";\n}\n\n");
        return;
     }
   _ln(b, "   (void)%s(obj", _fn(cn));
   for (i = 0; i < n; i++)
     {
        _ln(b, ", &r%u", i);
     }
   _ln(b, ");\n");
   if (n == 1)
     {
        _ln(b, "   return ");
        _to_call(b, eina_list_data_get(p->values), "r0");
        _ln(b, ";\n}\n\n");
        return;
     }
   _ln(b, "   if (napi_create_array_with_length(env, %u, &arr) != napi_ok) return NULL;\n", n);
   i = 0;
   EINA_LIST_FOREACH(p->values, l, t)
     {
        char r[16];

        snprintf(r, sizeof(r), "r%u", i);
        _ln(b, "   ev = ");
        _to_call(b, t, r);
        _ln(b, ";\n   if (!ev || (napi_set_element(env, arr, %u, ev) != napi_ok))\n"
               "     return NULL;\n", i);
        i++;
     }
   _ln(b, "   return arr;\n}\n\n");
}

// Output

static const char *_prelude =
"/* Eo class name of the object being converted, set by efl_gen_set and\n"
" * efl_gen_get so that every TypeError reads Class.key: expected type. */\n"
"static const char *_cls = NULL;\n"
"\n"
"static void\n"
"_throw(napi_env env, const char *fmt, ...) EINA_PRINTF(2, 3);\n"
"\n"
"static void\n"
"_throw(napi_env env, const char *fmt, ...)\n"
"{\n"
"   char msg[512];\n"
"   int n = 0;\n"
"   va_list ap;\n"
"\n"
"   if (_cls) n = snprintf(msg, sizeof(msg), \"%s.\", _cls);\n"
"   if ((n < 0) || ((size_t)n >= sizeof(msg))) n = 0;\n"
"   va_start(ap, fmt);\n"
"   vsnprintf(msg + n, sizeof(msg) - n, fmt, ap);\n"
"   va_end(ap);\n"
"   napi_throw_type_error(env, NULL, msg);\n"
"}\n"
"\n"
"static void\n"
"_throw_coded(napi_env env, const char *code, const char *what)\n"
"{\n"
"   char msg[512];\n"
"\n"
"   snprintf(msg, sizeof(msg), \"%s.%s\", _cls ? _cls : \"\", what);\n"
"   napi_throw_error(env, code, msg);\n"
"}\n"
"\n"
"static void\n"
"_noprop(napi_env env, const Eo *obj, const char *key)\n"
"{\n"
"   char msg[512];\n"
"\n"
"   snprintf(msg, sizeof(msg), \"%s has no property %s\",\n"
"            efl_class_name_get(efl_class_get(obj)), key);\n"
"   napi_throw_type_error(env, NULL, msg);\n"
"}\n"
"\n"
"static Eina_Bool\n"
"_kind(napi_env env, napi_value v, napi_valuetype want, const char *key, const char *ts)\n"
"{\n"
"   napi_valuetype vt = napi_undefined;\n"
"\n"
"   if ((napi_typeof(env, v, &vt) != napi_ok) || (vt != want))\n"
"     {\n"
"        if (vt != want) _throw(env, \"%s: expected %s\", key, ts);\n"
"        return EINA_FALSE;\n"
"     }\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"static Eina_Bool\n"
"_from_bool(napi_env env, napi_value v, const char *key, Eina_Bool *out)\n"
"{\n"
"   bool b = false;\n"
"\n"
"   if (!_kind(env, v, napi_boolean, key, \"boolean\")) return EINA_FALSE;\n"
"   if (napi_get_value_bool(env, v, &b) != napi_ok) return EINA_FALSE;\n"
"   *out = b ? EINA_TRUE : EINA_FALSE;\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"static napi_value\n"
"_to_bool(napi_env env, Eina_Bool v)\n"
"{\n"
"   napi_value r;\n"
"\n"
"   if (napi_get_boolean(env, v, &r) != napi_ok) return NULL;\n"
"   return r;\n"
"}\n"
"\n"
"static Eina_Bool\n"
"_from_num(napi_env env, napi_value v, const char *key, double *out)\n"
"{\n"
"   if (!_kind(env, v, napi_number, key, \"number\")) return EINA_FALSE;\n"
"   return napi_get_value_double(env, v, out) == napi_ok;\n"
"}\n"
"\n"
"static napi_value\n"
"_to_num(napi_env env, double v)\n"
"{\n"
"   napi_value r;\n"
"\n"
"   if (napi_create_double(env, v, &r) != napi_ok) return NULL;\n"
"   return r;\n"
"}\n"
"\n"
"/* The result is allocated; the caller frees it. */\n"
"static Eina_Bool\n"
"_from_str(napi_env env, napi_value v, const char *key, char **out)\n"
"{\n"
"   size_t len = 0;\n"
"   char *s;\n"
"\n"
"   if (!_kind(env, v, napi_string, key, \"string\")) return EINA_FALSE;\n"
"   if (napi_get_value_string_utf8(env, v, NULL, 0, &len) != napi_ok) return EINA_FALSE;\n"
"   s = malloc(len + 1);\n"
"   if (!s) return EINA_FALSE;\n"
"   if (napi_get_value_string_utf8(env, v, s, len + 1, &len) != napi_ok)\n"
"     {\n"
"        free(s);\n"
"        return EINA_FALSE;\n"
"     }\n"
"   free(*out);\n"
"   *out = s;\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"static napi_value\n"
"_to_str(napi_env env, const char *v)\n"
"{\n"
"   napi_value r;\n"
"\n"
"   if (napi_create_string_utf8(env, v ? v : \"\", NAPI_AUTO_LENGTH, &r) != napi_ok) return NULL;\n"
"   return r;\n"
"}\n"
"\n"
"static napi_value\n"
"_to_obj(napi_env env, Eo *v)\n"
"{\n"
"   napi_value r;\n"
"\n"
"   if (!v)\n"
"     {\n"
"        if (napi_get_null(env, &r) != napi_ok) return NULL;\n"
"        return r;\n"
"     }\n"
"   return efl_native_wrap(env, v);\n"
"}\n"
"\n"
"/* An array of exactly n elements, which the caller then reads. */\n"
"static Eina_Bool\n"
"_tuple_check(napi_env env, napi_value v, const char *key, unsigned int n, const char *ts)\n"
"{\n"
"   bool is = false;\n"
"   uint32_t len = 0;\n"
"\n"
"   if ((napi_is_array(env, v, &is) != napi_ok) || !is ||\n"
"       (napi_get_array_length(env, v, &len) != napi_ok) || (len != n))\n"
"     {\n"
"        _throw(env, \"%s: expected %s\", key, ts);\n"
"        return EINA_FALSE;\n"
"     }\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"/* mode: 0 double, 1 float, 2 signed integer, 3 unsigned integer. A number\n"
" * that does not fit the C type is refused, never converted. */\n"
"static Eina_Bool\n"
"_range(napi_env env, const char *key, double d, int mode, unsigned int bits)\n"
"{\n"
"   double lo = 0.0, hi = 1.0;\n"
"   unsigned int i;\n"
"   Eina_Bool ok;\n"
"\n"
"   if (mode == 0) return EINA_TRUE;\n"
"   if (mode == 1)\n"
"     {\n"
"        if (!isfinite(d) || ((d <= FLT_MAX) && (d >= -FLT_MAX))) return EINA_TRUE;\n"
"        _throw(env, \"%s: expected number (a value a float can hold)\", key);\n"
"        return EINA_FALSE;\n"
"     }\n"
"   for (i = 0; i < ((mode == 2) ? bits - 1 : bits); i++) hi *= 2.0;\n"
"   if (mode == 2) lo = -hi;\n"
"   ok = isfinite(d) && (d >= lo) && (d < hi);\n"
"   if (ok && (d < 9007199254740992.0) && (d > -9007199254740992.0) &&\n"
"       (d != (double)(long long)d))\n"
"     ok = EINA_FALSE;\n"
"   if (!ok)\n"
"     {\n"
"        _throw(env, \"%s: expected number (an integer that fits %u bits, %s)\", key, bits,\n"
"               (mode == 2) ? \"signed\" : \"unsigned\");\n"
"        return EINA_FALSE;\n"
"     }\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"static Eina_Bool\n"
"_from_nums(napi_env env, napi_value v, const char *key, const char *ts, double *out,\n"
"           unsigned int n)\n"
"{\n"
"   unsigned int i;\n"
"\n"
"   if (!_tuple_check(env, v, key, n, ts)) return EINA_FALSE;\n"
"   for (i = 0; i < n; i++)\n"
"     {\n"
"        napi_value e;\n"
"        char k[160];\n"
"\n"
"        if (napi_get_element(env, v, i, &e) != napi_ok) return EINA_FALSE;\n"
"        snprintf(k, sizeof(k), \"%s[%u]\", key, i);\n"
"        if (!_from_num(env, e, k, &out[i])) return EINA_FALSE;\n"
"        if (!_range(env, k, out[i], 2, 32)) return EINA_FALSE;\n"
"     }\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"static napi_value\n"
"_to_nums(napi_env env, const double *in, unsigned int n)\n"
"{\n"
"   napi_value arr, e;\n"
"   unsigned int i;\n"
"\n"
"   if (napi_create_array_with_length(env, n, &arr) != napi_ok) return NULL;\n"
"   for (i = 0; i < n; i++)\n"
"     {\n"
"        e = _to_num(env, in[i]);\n"
"        if (!e || (napi_set_element(env, arr, i, e) != napi_ok)) return NULL;\n"
"     }\n"
"   return arr;\n"
"}\n"
"\n"
"static Eina_Bool\n"
"_from_size2d(napi_env env, napi_value v, const char *key, Eina_Size2D *out)\n"
"{\n"
"   double d[2];\n"
"\n"
"   if (!_from_nums(env, v, key, \"[number, number]\", d, 2)) return EINA_FALSE;\n"
"   out->w = (int)d[0];\n"
"   out->h = (int)d[1];\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"static napi_value\n"
"_to_size2d(napi_env env, Eina_Size2D v)\n"
"{\n"
"   const double d[2] = { v.w, v.h };\n"
"\n"
"   return _to_nums(env, d, 2);\n"
"}\n"
"\n"
"static Eina_Bool\n"
"_from_pos2d(napi_env env, napi_value v, const char *key, Eina_Position2D *out)\n"
"{\n"
"   double d[2];\n"
"\n"
"   if (!_from_nums(env, v, key, \"[number, number]\", d, 2)) return EINA_FALSE;\n"
"   out->x = (int)d[0];\n"
"   out->y = (int)d[1];\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"static napi_value\n"
"_to_pos2d(napi_env env, Eina_Position2D v)\n"
"{\n"
"   const double d[2] = { v.x, v.y };\n"
"\n"
"   return _to_nums(env, d, 2);\n"
"}\n"
"\n"
"static Eina_Bool\n"
"_from_rect(napi_env env, napi_value v, const char *key, Eina_Rect *out)\n"
"{\n"
"   double d[4];\n"
"\n"
"   if (!_from_nums(env, v, key, \"[number, number, number, number]\", d, 4)) return EINA_FALSE;\n"
"   out->x = (int)d[0];\n"
"   out->y = (int)d[1];\n"
"   out->w = (int)d[2];\n"
"   out->h = (int)d[3];\n"
"   return EINA_TRUE;\n"
"}\n"
"\n"
"static napi_value\n"
"_to_rect(napi_env env, Eina_Rect v)\n"
"{\n"
"   const double d[4] = { v.x, v.y, v.w, v.h };\n"
"\n"
"   return _to_nums(env, d, 4);\n"
"}\n"
"\n";

static Eina_Bool
_emit_header(const Et_Model *m, const char *dir)
{
   Eina_Strbuf *b = eina_strbuf_new();
   Eina_Bool ok;

   _ln(b,
       "/* Generated by eolian_ts from the Eolian files. Do not edit. */\n"
       "#ifndef EFL_GEN_H\n"
       "#define EFL_GEN_H\n"
       "\n"
       "#include <Efl_Ui.h>\n"
       "#include <node_api.h>\n"
       "\n"
       "#define EFL_GEN_HASH \"%s\"\n"
       "\n"
       "/* Provided by the addon. */\n"
       "napi_value efl_native_wrap(napi_env env, Eo *eo);\n"
       "\n"
       "int efl_gen_class_count(void);\n"
       "/* NULL if class_id is out of range. */\n"
       "const Efl_Class *efl_gen_class(int class_id);\n"
       "/* 1 on success, -1 with an exception pending. */\n"
       "int efl_gen_set(napi_env env, Eo *obj, int prop_id, napi_value v);\n"
       "/* NULL with an exception pending on error. */\n"
       "napi_value efl_gen_get(napi_env env, Eo *obj, int prop_id);\n"
       "const Efl_Event_Description *efl_gen_event(int event_id);\n"
       "/* undefined for an event without payload. */\n"
       "napi_value efl_gen_event_payload(napi_env env, int event_id, void *event_info);\n"
       "/* Test helper: emits the event with a zeroed payload. */\n"
       "void efl_gen_event_emit(Eo *obj, int event_id);\n"
       "\n"
       "#endif\n", m->gen_hash);
   ok = et_file_write(dir, "efl_gen.h", b);
   eina_strbuf_free(b);
   return ok;
}

// The event payload as it arrives: values that are pointers (strings and
// objects) come as event_info itself, everything else behind it.
static Eina_Bool
_payload_direct(const Et_Type *t)
{
   return (t->kind == ET_STRING) || (t->kind == ET_OBJECT);
}

static void
_tables(Et_Gen *g, const Et_Model *m, Eina_Strbuf *b)
{
   const Eina_List *l;
   const Et_Class *c;
   const Et_Prop *p;
   const Et_Event *e;

   _ln(b, "int\nefl_gen_class_count(void)\n{\n   return %u;\n}\n\n", eina_list_count(m->classes));
   _ln(b, "const Efl_Class *\nefl_gen_class(int class_id)\n{\n   switch (class_id)\n     {\n");
   EINA_LIST_FOREACH(m->classes, l, c)
     {
        Eina_Stringshare *gf = eolian_class_c_get_function_name_get(c->klass);

        _ln(b, "      case %d: return %s();\n", c->id, _fn(gf));
     }
   _ln(b, "      default: return NULL;\n     }\n}\n\n");

   _ln(b, "int\nefl_gen_set(napi_env env, Eo *obj, int prop_id, napi_value v)\n{\n"
          "   const char *prev = _cls; // a handler may call back in\n"
          "   int r = -1;\n\n"
          "   _cls = efl_class_name_get(efl_class_get(obj));\n"
          "   switch (prop_id)\n     {\n");
   EINA_LIST_FOREACH(m->props, l, p)
     if (p->can_set && _settable(p))
       _ln(b, "      case %d: r = _set_%d(env, obj, v); break;\n", p->id, p->id);
   _ln(b, "      default:\n"
          "        _throw(env, \"property %%d cannot be set\", prop_id);\n"
          "        break;\n     }\n"
          "   _cls = prev;\n   return r;\n}\n\n");

   _ln(b, "napi_value\nefl_gen_get(napi_env env, Eo *obj, int prop_id)\n{\n"
          "   const char *prev = _cls; // a handler may call back in\n"
          "   napi_value r = NULL;\n\n"
          "   _cls = efl_class_name_get(efl_class_get(obj));\n"
          "   switch (prop_id)\n     {\n");
   EINA_LIST_FOREACH(m->props, l, p)
     if (p->can_get)
       _ln(b, "      case %d: r = _get_%d(env, obj); break;\n", p->id, p->id);
   _ln(b, "      default:\n"
          "        _throw(env, \"property %%d cannot be read\", prop_id);\n"
          "        break;\n     }\n"
          "   _cls = prev;\n   return r;\n}\n\n");

   _ln(b, "const Efl_Event_Description *\nefl_gen_event(int event_id)\n{\n"
          "   switch (event_id)\n     {\n");
   EINA_LIST_FOREACH(m->events, l, e)
     {
        Eina_Stringshare *mac = eolian_event_c_macro_get(e->ev);

        _ln(b, "      case %d: return %s;\n", e->id, _fn(mac));
     }
   _ln(b, "      default: return NULL;\n     }\n}\n\n");

   _ln(b, "napi_value\nefl_gen_event_payload(napi_env env, int event_id, void *event_info)\n{\n"
          "   napi_value undef;\n\n"
          "   if (napi_get_undefined(env, &undef) != napi_ok) return NULL;\n"
          "   switch (event_id)\n     {\n");
   EINA_LIST_FOREACH(m->events, l, e)
     {
        Eina_Strbuf *x;

        if (!e->payload) continue;
        x = eina_strbuf_new();
        _helpers_for(g, e->payload);
        if (_payload_direct(e->payload))
          _ln(x, "(%s)event_info", e->payload->c_type);
        else
          _ln(x, "*(%s *)event_info", e->payload->c_type);
        _ln(b, "      case %d:\n", e->id);
        if (!_payload_direct(e->payload))
          _ln(b, "        if (!event_info) return undef;\n");
        _ln(b, "        return ");
        _to_call(b, e->payload, eina_strbuf_string_get(x));
        _ln(b, ";\n");
        eina_strbuf_free(x);
     }
   _ln(b, "      default: return undef;\n     }\n}\n\n");

   _ln(b, "void\nefl_gen_event_emit(Eo *obj, int event_id)\n{\n"
          "   const Efl_Event_Description *d = efl_gen_event(event_id);\n\n"
          "   if (!d) return;\n   switch (event_id)\n     {\n");
   EINA_LIST_FOREACH(m->events, l, e)
     {
        if (!e->payload || _payload_direct(e->payload)) continue;
        _ln(b, "      case %d:\n        {\n           %s v;\n\n"
               "           memset(&v, 0, sizeof(v));\n"
               "           efl_event_callback_call(obj, d, &v);\n"
               "           return;\n        }\n", e->id, e->payload->c_type);
     }
   _ln(b, "      default: efl_event_callback_call(obj, d, NULL);\n     }\n}\n");
}

// The umbrella headers declare the classes that sit at the top of a library
// directory. A class in a subdirectory (src/lib/evas/canvas/x.eo) can be
// reachable only through a header that is itself behind EFL_BETA_API_SUPPORT,
// so its own header is included by <subdir/x.eo.h>, when the compiler can
// find it.
static void
_class_include(Eina_Strbuf *out, Eina_Hash *seen, const Eolian_Class *cl)
{
   const Eolian_Unit *u = eolian_object_unit_get(EOLIAN_OBJECT(cl));
   const char *path = u ? eolian_unit_file_path_get(u) : NULL;
   const char *rel, *slash;
   Eina_Strbuf *inc;

   if (!path) return;
   rel = strstr(path, "/src/lib/");
   if (!rel) return;
   rel += strlen("/src/lib/");
   slash = strchr(rel, '/');       // end of the library directory
   if (!slash || !strchr(slash + 1, '/')) return;
   inc = eina_strbuf_new();
   eina_strbuf_append(inc, slash + 1);
   eina_strbuf_append(inc, ".h");
   if (!eina_hash_find(seen, eina_strbuf_string_get(inc)))
     {
        eina_hash_add(seen, eina_strbuf_string_get(inc), (void *)1);
        _ln(out, "#if defined(__has_include)\n# if __has_include(<%s>)\n"
                 "#  include <%s>\n# endif\n#endif\n",
            eina_strbuf_string_get(inc), eina_strbuf_string_get(inc));
     }
   eina_strbuf_free(inc);
}

static Eina_Bool
_emit_source(const Et_Model *m, const char *dir)
{
   Et_Gen g;
   Eina_Strbuf *thunks = eina_strbuf_new(), *tabs = eina_strbuf_new(), *out;
   const Eina_List *l;
   const Et_Prop *p;
   Eina_Bool ok;

   g.helpers = eina_strbuf_new();
   g.done = eina_hash_string_superfast_new(NULL);
   EINA_LIST_FOREACH(m->props, l, p)
     {
        if (p->can_set && _settable(p)) _set_thunk(&g, thunks, p);
        if (p->can_get) _get_thunk(&g, thunks, p);
     }
   _tables(&g, m, tabs);

   out = eina_strbuf_new();
   _ln(out,
       "/* Generated by eolian_ts from the Eolian files. Do not edit. */\n"
       "#ifdef HAVE_CONFIG_H\n"
       "# include \"config.h\"\n"
       "#endif\n"
       "\n"
       "#include <stdarg.h>\n"
       "#include <stdbool.h>\n"
       "#include <float.h>\n"
       "#include <math.h>\n"
       "#include <stdint.h>\n"
       "#include <stdio.h>\n"
       "#include <stdlib.h>\n"
       "#include <string.h>\n"
       "\n"
       "#include \"efl_gen.h\"\n"
       "\n"
       "/* Helpers are emitted for every type kind, used or not. */\n"
       "#pragma GCC diagnostic ignored \"-Wunused-function\"\n"
       "\n");
   {
      Eina_Hash *seen = eina_hash_string_superfast_new(NULL);
      const Eina_List *il;
      const Et_Event *ie;

      EINA_LIST_FOREACH(m->props, il, p)
        _class_include(out, seen, p->declared_by);
      EINA_LIST_FOREACH(m->events, il, ie)
        _class_include(out, seen, ie->declared_by);
      eina_hash_free(seen);
   }
   _ln(out, "\n");
   eina_strbuf_append(out, _prelude);
   eina_strbuf_append_buffer(out, g.helpers);
   eina_strbuf_append_buffer(out, thunks);
   eina_strbuf_append_buffer(out, tabs);
   ok = et_file_write(dir, "efl_gen.c", out);

   eina_strbuf_free(out);
   eina_strbuf_free(thunks);
   eina_strbuf_free(tabs);
   eina_strbuf_free(g.helpers);
   eina_hash_free(g.done);
   return ok;
}

Eina_Bool
et_emit_c(const Et_Model *m, const char *out_dir)
{
   return _emit_header(m, out_dir) && _emit_source(m, out_dir);
}
