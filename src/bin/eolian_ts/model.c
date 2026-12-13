#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <inttypes.h>

#include "model.h"

// Everything the model hands out is owned by it: strings are stringshares,
// types are freed with the member that uses them.

typedef struct
{
   const Eolian_Function *func;
   const Eolian_Event *ev;
   int line;
} Et_Overlay;

typedef struct
{
   const Eolian_State *state;
   Et_Model *m;
   Eina_Hash *by_func; // Eolian_Function * -> Et_Prop *
   Eina_Hash *by_ev;   // Eolian_Event * -> Et_Event *
} Et_Ctx;

static void
_report(Et_Ctx *ctx, const char *cname, const char *member, const char *reason)
{
   Eina_Strbuf *b = eina_strbuf_new();

   eina_strbuf_append_printf(b, "%s.%s: %s", cname, member, reason);
   ctx->m->report = eina_list_append(ctx->m->report,
                                     strdup(eina_strbuf_string_get(b)));
   eina_strbuf_free(b);
}

// Types

static void
_type_free(Et_Type *t)
{
   Et_Field *f;
   const char *s;

   if (!t) return;
   EINA_LIST_FREE(t->fields, f)
     {
        eina_stringshare_del(f->name);
        _type_free(f->type);
        free(f);
     }
   EINA_LIST_FREE(t->enum_names, s)
     eina_stringshare_del(s);
   eina_stringshare_del(t->c_type);
   free(t);
}

static Et_Type *
_type_new(Et_Kind kind, const Eolian_Type *t)
{
   Et_Type *et = calloc(1, sizeof(Et_Type));

   et->kind = kind;
   et->c_type = eolian_type_c_type_get(t);
   return et;
}

static Eina_Stringshare *
_lower(const char *s)
{
   char *d = strdup(s), *p;
   Eina_Stringshare *r;

   for (p = d; *p; p++)
     {
        *p = tolower((unsigned char)*p);
     }
   r = eina_stringshare_add(d);
   free(d);
   return r;
}

static Et_Type *_type_map(const Eolian_Type *t, Eina_Strbuf *why);

static Et_Type *
_struct_map(const Eolian_Type *t, const Eolian_Typedecl *decl, Eina_Strbuf *why)
{
   const char *full = eolian_object_name_get(EOLIAN_OBJECT(decl));
   Eina_Iterator *it;
   const Eolian_Struct_Type_Field *fl;
   Et_Type *et;

   if (!strcmp(full, "Eina.Size2D")) et = _type_new(ET_SIZE2D, t);
   else if (!strcmp(full, "Eina.Position2D")) et = _type_new(ET_POS2D, t);
   else if (!strcmp(full, "Eina.Rect")) et = _type_new(ET_RECT, t);
   else
     {
        et = _type_new(ET_STRUCT, t);
        et->decl = decl;
        it = eolian_typedecl_struct_fields_get(decl);
        EINA_ITERATOR_FOREACH(it, fl)
          {
             const char *fname = eolian_typedecl_struct_field_name_get(fl);
             Et_Type *ft;
             Et_Field *f;

             if (eolian_typedecl_struct_field_is_by_ref(fl))
               {
                  eina_strbuf_append_printf(why, "struct %s: field %s is by reference",
                                            full, fname);
                  goto fail;
               }
             ft = _type_map(eolian_typedecl_struct_field_type_get(fl), why);
             if (!ft) goto fail;
             if (ft->kind == ET_OBJECT)
               {
                  _type_free(ft);
                  eina_strbuf_append_printf(why, "struct %s: field %s is an object", full, fname);
                  goto fail;
               }
             f = calloc(1, sizeof(Et_Field));
             f->name = eina_stringshare_add(fname);
             f->type = ft;
             et->fields = eina_list_append(et->fields, f);
          }
        eina_iterator_free(it);
        if (!et->fields)
          {
             eina_strbuf_append_printf(why, "struct %s has no fields", full);
             goto fail_nofree;
          }
        return et;
fail:
        eina_iterator_free(it);
fail_nofree:
        _type_free(et);
        return NULL;
     }
   et->decl = decl;
   return et;
}

static Et_Type *
_enum_map(const Eolian_Type *t, const Eolian_Typedecl *decl)
{
   Et_Type *et = _type_new(ET_ENUM, t);
   Eina_Iterator *it = eolian_typedecl_enum_fields_get(decl);
   const Eolian_Enum_Type_Field *fl;

   et->decl = decl;
   EINA_ITERATOR_FOREACH(it, fl)
     et->enum_names = eina_list_append(et->enum_names,
                                       _lower(eolian_typedecl_enum_field_name_get(fl)));
   eina_iterator_free(it);
   return et;
}

static Et_Type *
_type_map(const Eolian_Type *t, Eina_Strbuf *why)
{
   const Eolian_Type *b;
   const Eolian_Typedecl *decl;
   Eolian_Type_Builtin_Type bt;
   Eina_Stringshare *cn;

   if (!t)
     {
        eina_strbuf_append(why, "no type");
        return NULL;
     }
   b = eolian_type_aliased_base_get(t);
   if (!b || eolian_type_is_ptr(t) || eolian_type_is_ptr(b))
     {
        cn = eolian_type_c_type_get(t);
        eina_strbuf_append_printf(why, "unsupported pointer type %s", cn);
        eina_stringshare_del(cn);
        return NULL;
     }
   switch (eolian_type_type_get(b))
     {
      case EOLIAN_TYPE_CLASS:
        return _type_new(ET_OBJECT, t);
      case EOLIAN_TYPE_REGULAR:
        break;
      default:
        cn = eolian_type_c_type_get(t);
        eina_strbuf_append_printf(why, "unsupported type %s", cn);
        eina_stringshare_del(cn);
        return NULL;
     }

   bt = eolian_type_builtin_type_get(b);
   switch (bt)
     {
      case EOLIAN_TYPE_BUILTIN_INVALID:
        break;
      case EOLIAN_TYPE_BUILTIN_BOOL:
        return _type_new(ET_BOOL, t);
      case EOLIAN_TYPE_BUILTIN_BYTE:
      case EOLIAN_TYPE_BUILTIN_UBYTE:
      case EOLIAN_TYPE_BUILTIN_CHAR:
      case EOLIAN_TYPE_BUILTIN_SHORT:
      case EOLIAN_TYPE_BUILTIN_USHORT:
      case EOLIAN_TYPE_BUILTIN_INT:
      case EOLIAN_TYPE_BUILTIN_UINT:
      case EOLIAN_TYPE_BUILTIN_LONG:
      case EOLIAN_TYPE_BUILTIN_ULONG:
      case EOLIAN_TYPE_BUILTIN_LLONG:
      case EOLIAN_TYPE_BUILTIN_ULLONG:
      case EOLIAN_TYPE_BUILTIN_INT8:
      case EOLIAN_TYPE_BUILTIN_UINT8:
      case EOLIAN_TYPE_BUILTIN_INT16:
      case EOLIAN_TYPE_BUILTIN_UINT16:
      case EOLIAN_TYPE_BUILTIN_INT32:
      case EOLIAN_TYPE_BUILTIN_UINT32:
      case EOLIAN_TYPE_BUILTIN_INT64:
      case EOLIAN_TYPE_BUILTIN_UINT64:
      case EOLIAN_TYPE_BUILTIN_SIZE:
      case EOLIAN_TYPE_BUILTIN_SSIZE:
      case EOLIAN_TYPE_BUILTIN_INTPTR:
      case EOLIAN_TYPE_BUILTIN_UINTPTR:
      case EOLIAN_TYPE_BUILTIN_PTRDIFF:
      case EOLIAN_TYPE_BUILTIN_FLOAT:
      case EOLIAN_TYPE_BUILTIN_DOUBLE:
        return _type_new(ET_NUMBER, t);
      case EOLIAN_TYPE_BUILTIN_STRING:
      case EOLIAN_TYPE_BUILTIN_STRINGSHARE:
      case EOLIAN_TYPE_BUILTIN_MSTRING:
        return _type_new(ET_STRING, t);
      default:
        cn = eolian_type_c_type_get(t);
        eina_strbuf_append_printf(why, "unsupported builtin type %s", cn);
        eina_stringshare_del(cn);
        return NULL;
     }

   decl = eolian_type_typedecl_get(b);
   if (decl)
     {
        switch (eolian_typedecl_type_get(decl))
          {
           case EOLIAN_TYPEDECL_ENUM:
             return _enum_map(t, decl);
           case EOLIAN_TYPEDECL_STRUCT:
             return _struct_map(t, decl, why);
           default:
             break;
          }
     }
   cn = eolian_type_c_type_get(t);
   eina_strbuf_append_printf(why, "unsupported type %s", cn);
   eina_stringshare_del(cn);
   return NULL;
}

// Names

// Joins the segments of name (split on ',' and '_') with the first letter of
// each upper-cased; the first segment keeps its case unless first_up.
static Eina_Stringshare *
_camel(const char *prefix, const char *name, Eina_Bool first_up)
{
   Eina_Strbuf *b = eina_strbuf_new();
   Eina_Bool up = first_up;
   Eina_Stringshare *r;
   const char *p;

   eina_strbuf_append(b, prefix);
   for (p = name; *p; p++)
     {
        if ((*p == ',') || (*p == '_'))
          {
             up = EINA_TRUE;
             continue;
          }
        eina_strbuf_append_char(b, up ? toupper((unsigned char)*p) : *p);
        up = EINA_FALSE;
     }
   r = eina_stringshare_add(eina_strbuf_string_get(b));
   eina_strbuf_free(b);
   return r;
}

static Eina_Stringshare *
_tag_get(const char *cname)
{
   Eina_Stringshare *r;
   char *d = strdup(cname + strlen("Efl.Ui."));
   char *p;

   for (p = d; *p; p++)
     {
        if ((*p == '_') || (*p == '.')) *p = '-';
        else *p = tolower((unsigned char)*p);
     }
   r = eina_stringshare_add(d);
   free(d);
   return r;
}

// Class API

static void
_api_collect(const Eolian_Class *cl, Eina_List **out)
{
   Eina_Iterator *it;
   const Eolian_Class *ext;

   if (!cl || eina_list_data_find(*out, cl)) return;
   *out = eina_list_append(*out, cl);
   _api_collect(eolian_class_parent_get(cl), out);
   it = eolian_class_extensions_get(cl);
   if (!it) return;
   EINA_ITERATOR_FOREACH(it, ext)
     _api_collect(ext, out);
   eina_iterator_free(it);
}

static Eina_Bool
_api_has(const Eina_List *api, const char *name)
{
   const Eina_List *l;
   const Eolian_Class *cl;

   EINA_LIST_FOREACH(api, l, cl)
     if (!strcmp(eolian_class_name_get(cl), name)) return EINA_TRUE;
   return EINA_FALSE;
}

static int
_class_cmp(const void *a, const void *b)
{
   return strcmp(eolian_class_name_get(a), eolian_class_name_get(b));
}

// Properties and events

static Eina_Bool
_has_keys(const Eolian_Function *f)
{
   Eolian_Function_Type t[2] = { EOLIAN_PROP_GET, EOLIAN_PROP_SET };
   int i;

   for (i = 0; i < 2; i++)
     {
        Eina_Iterator *it = eolian_property_keys_get(f, t[i]);

        if (!it) continue;
        eina_iterator_free(it);
        return EINA_TRUE;
     }
   return EINA_FALSE;
}

// The C signatures of the setter and the getter agree only when both are
// given the same values; a getter with values of its own is not the
// counterpart of the setter.
static Eina_Bool
_values_agree(const Eolian_Function *f)
{
   Eina_Iterator *gi = eolian_property_values_get(f, EOLIAN_PROP_GET);
   Eina_Iterator *si = eolian_property_values_get(f, EOLIAN_PROP_SET);
   const Eolian_Function_Parameter *gp, *sp;
   Eina_Bool agree = EINA_TRUE;

   for (;;)
     {
        Eina_Bool g = gi && eina_iterator_next(gi, (void **)&gp);
        Eina_Bool s = si && eina_iterator_next(si, (void **)&sp);

        if (!g && !s) break;
        if (g != s)
          {
             agree = EINA_FALSE;
             break;
          }
        if (eolian_parameter_type_get(gp) != eolian_parameter_type_get(sp))
          {
             Eina_Stringshare *a = eolian_type_c_type_get(eolian_parameter_type_get(gp));
             Eina_Stringshare *b = eolian_type_c_type_get(eolian_parameter_type_get(sp));

             agree = (a == b);
             eina_stringshare_del(a);
             eina_stringshare_del(b);
             if (!agree) break;
          }
     }
   if (gi) eina_iterator_free(gi);
   if (si) eina_iterator_free(si);
   return agree;
}

// A return that hands the caller something to free: @move, or a mutable
// string. The generated getters ignore a return value, so they would leak it.
static Eina_Bool
_return_owned(const Eolian_Function *f, Eolian_Function_Type ft)
{
   const Eolian_Type *rt = eolian_function_return_type_get(f, ft);
   const Eolian_Type *b;

   if (!rt) return EINA_FALSE;
   if (eolian_function_return_is_move(f, ft)) return EINA_TRUE;
   b = eolian_type_aliased_base_get(rt);
   return b && (eolian_type_type_get(b) == EOLIAN_TYPE_REGULAR) &&
     (eolian_type_builtin_type_get(b) == EOLIAN_TYPE_BUILTIN_MSTRING);
}

static Eina_Bool
_values_moved(const Eolian_Function *f, Eolian_Function_Type ft)
{
   Eina_Iterator *it = eolian_property_values_get(f, ft);
   const Eolian_Function_Parameter *par;
   Eina_Bool moved = EINA_FALSE;

   if (!it) return EINA_FALSE;
   EINA_ITERATOR_FOREACH(it, par)
     if (eolian_parameter_is_move(par)) moved = EINA_TRUE;
   eina_iterator_free(it);
   return moved;
}

static void
_prop_free(Et_Prop *p)
{
   Et_Type *t;

   EINA_LIST_FREE(p->values, t)
     _type_free(t);
   eina_stringshare_del(p->key);
   eina_stringshare_del(p->eo_name);
   free(p);
}

static void
_prop_analyze(Et_Ctx *ctx, const Eolian_Class *cl, const Eolian_Function *f)
{
   const char *cname = eolian_class_name_get(cl);
   const char *fname = eolian_function_name_get(f);
   Eolian_Function_Type ft = eolian_function_type_get(f);
   Eina_Bool set, get, object = EINA_FALSE;
   Eina_Strbuf *why;
   Eina_Iterator *it;
   const Eolian_Function_Parameter *par;
   Et_Prop *p;
   Et_Type *t;

   if (eolian_function_is_beta(f))
     {
        _report(ctx, cname, fname, "beta");
        return;
     }
   if (_has_keys(f))
     {
        _report(ctx, cname, fname, "property with keys");
        return;
     }
   if (eolian_function_is_static(f))
     {
        _report(ctx, cname, fname, "static property");
        return;
     }
   set = ((ft == EOLIAN_PROPERTY) || (ft == EOLIAN_PROP_SET)) &&
     (eolian_function_scope_get(f, EOLIAN_PROP_SET) == EOLIAN_SCOPE_PUBLIC);
   get = ((ft == EOLIAN_PROPERTY) || (ft == EOLIAN_PROP_GET)) &&
     (eolian_function_scope_get(f, EOLIAN_PROP_GET) == EOLIAN_SCOPE_PUBLIC);
   if (!set && !get)
     {
        _report(ctx, cname, fname, "no public accessor");
        return;
     }

   if ((set && (_return_owned(f, EOLIAN_PROP_SET) || _values_moved(f, EOLIAN_PROP_SET))) ||
       (get && (_return_owned(f, EOLIAN_PROP_GET) || _values_moved(f, EOLIAN_PROP_GET))))
     {
        _report(ctx, cname, fname, "owned transfer not supported");
        return;
     }
   if (set && get && !_values_agree(f))
     {
        _report(ctx, cname, fname, "get and set take different values");
        return;
     }

   p = calloc(1, sizeof(Et_Prop));
   why = eina_strbuf_new();
   it = eolian_property_values_get(f, get ? EOLIAN_PROP_GET : EOLIAN_PROP_SET);
   if (!it) eina_strbuf_append(why, "no values");
   else
     {
        EINA_ITERATOR_FOREACH(it, par)
          {
             t = _type_map(eolian_parameter_type_get(par), why);
             if (!t) break;
             if (t->kind == ET_OBJECT) object = EINA_TRUE;
             p->values = eina_list_append(p->values, t);
          }
        eina_iterator_free(it);
     }
   if ((eina_strbuf_length_get(why) == 0) && object && !get)
     eina_strbuf_append(why, "object value without a getter");
   if (eina_strbuf_length_get(why) > 0)
     {
        _report(ctx, cname, fname, eina_strbuf_string_get(why));
        eina_strbuf_free(why);
        _prop_free(p);
        return;
     }
   eina_strbuf_free(why);

   if (object && set)
     {
        _report(ctx, cname, fname, "setter excluded: object value");
        set = EINA_FALSE;
     }
   p->key = _camel("", fname, EINA_FALSE);
   p->eo_name = eina_stringshare_add(fname);
   p->func = f;
   p->declared_by = cl;
   p->can_set = set;
   p->can_get = get;
   ctx->m->props = eina_list_append(ctx->m->props, p);
   eina_hash_add(ctx->by_func, &f, p);
}

static void
_event_free(Et_Event *e)
{
   _type_free(e->payload);
   eina_stringshare_del(e->key);
   eina_stringshare_del(e->eo_name);
   free(e);
}

static void
_event_analyze(Et_Ctx *ctx, const Eolian_Class *cl, const Eolian_Event *ev)
{
   const char *cname = eolian_class_name_get(cl);
   const char *ename = eolian_event_name_get(ev);
   const Eolian_Type *t = eolian_event_type_get(ev);
   Eina_Strbuf *why;
   Et_Event *e;

   if (eolian_event_is_beta(ev))
     {
        _report(ctx, cname, ename, "beta");
        return;
     }
   if (eolian_event_scope_get(ev) != EOLIAN_SCOPE_PUBLIC)
     {
        _report(ctx, cname, ename, "not public");
        return;
     }
   // The grammar gives an event payload no @move, but an alias can carry it.
   if (t && eolian_type_is_move(t))
     {
        _report(ctx, cname, ename, "owned transfer not supported");
        return;
     }
   e = calloc(1, sizeof(Et_Event));
   if (t && (eolian_type_type_get(t) != EOLIAN_TYPE_VOID))
     {
        why = eina_strbuf_new();
        e->payload = _type_map(t, why);
        if (!e->payload)
          {
             _report(ctx, cname, ename, eina_strbuf_string_get(why));
             eina_strbuf_free(why);
             free(e);
             return;
          }
        eina_strbuf_free(why);
     }
   e->key = _camel("on", ename, EINA_TRUE);
   e->eo_name = eina_stringshare_add(ename);
   e->ev = ev;
   e->declared_by = cl;
   ctx->m->events = eina_list_append(ctx->m->events, e);
   eina_hash_add(ctx->by_ev, &ev, e);
}

static int
_prop_cmp(const void *a, const void *b)
{
   const Et_Prop *pa = a, *pb = b;
   int r = strcmp(eolian_class_name_get(pa->declared_by),
                  eolian_class_name_get(pb->declared_by));

   return r ? r : strcmp(pa->eo_name, pb->eo_name);
}

static int
_event_cmp(const void *a, const void *b)
{
   const Et_Event *ea = a, *eb = b;
   int r = strcmp(eolian_class_name_get(ea->declared_by),
                  eolian_class_name_get(eb->declared_by));

   return r ? r : strcmp(ea->eo_name, eb->eo_name);
}

static uint64_t
_fnv(uint64_t h, const char *s)
{
   for (; *s; s++)
     {
        h ^= (unsigned char)*s;
        h *= 0x100000001b3ULL;
     }
   return h;
}

static void
_hash_compute(Et_Model *m)
{
   uint64_t h = 0xcbf29ce484222325ULL;
   const Eina_List *l;
   const Et_Prop *p;
   const Et_Event *e;
   char line[1024];

   EINA_LIST_FOREACH(m->props, l, p)
     {
        snprintf(line, sizeof(line), "%d %s.%s\n", p->id,
                 eolian_class_name_get(p->declared_by), p->eo_name);
        h = _fnv(h, line);
     }
   EINA_LIST_FOREACH(m->events, l, e)
     {
        snprintf(line, sizeof(line), "%d %s.%s\n", e->id,
                 eolian_class_name_get(e->declared_by), e->eo_name);
        h = _fnv(h, line);
     }
   snprintf(m->gen_hash, sizeof(m->gen_hash), "%016" PRIx64, h);
}

// Classes

static void
_class_prop_free(void *data)
{
   Et_Prop *p = data;

   // Only a copy made for a controlled prop is owned by the class.
   if (p->controlled) free(p);
}

static Et_Class *
_class_build(Et_Ctx *ctx, const Eolian_Class *cl, int id)
{
   Et_Model *m = ctx->m;
   const char *cname = eolian_class_name_get(cl);
   Et_Class *c = calloc(1, sizeof(Et_Class));
   Eina_List *api = NULL, *l, *ll;
   const Eolian_Class *ac;
   Eina_Iterator *it;
   const Eolian_Part *part;
   const Eolian_Constructor *ctor;
   Et_Prop *p, *other;
   Et_Event *e, *oe;
   Eina_Strbuf *b;

   c->id = id;
   c->klass = cl;
   c->tag = _tag_get(cname);
   c->props = eina_hash_string_superfast_new(_class_prop_free);
   c->events = eina_hash_string_superfast_new(NULL);
   c->construct_only = eina_hash_string_superfast_new(NULL);
   _api_collect(cl, &api);

   if (_api_has(api, "Efl.Pack")) c->container = ET_CONTAINER_PACK;
   else if (_api_has(api, "Efl.Content")) c->container = ET_CONTAINER_CONTENT;
   else c->container = ET_CONTAINER_NONE;
   c->text = _api_has(api, "Efl.Text");

   EINA_LIST_FOREACH(api, l, ac)
     {
        it = eolian_class_parts_get(ac);
        if (it)
          {
             EINA_ITERATOR_FOREACH(it, part)
               {
                  const char *pn = eolian_part_name_get(part);
                  Eina_Bool dup = EINA_FALSE;
                  const char *s;

                  if (eolian_part_is_beta(part)) continue;
                  EINA_LIST_FOREACH(c->parts, ll, s)
                    if (!strcmp(s, pn)) dup = EINA_TRUE;
                  if (!dup) c->parts = eina_list_append(c->parts, eina_stringshare_add(pn));
               }
             eina_iterator_free(it);
          }

        // The api list is ordered most-derived first, so the first member
        // to claim a key wins.
        EINA_LIST_FOREACH(m->props, ll, p)
          {
             if (p->declared_by != ac) continue;
             other = eina_hash_find(c->props, p->key);
             if (other)
               {
                  b = eina_strbuf_new();
                  eina_strbuf_append_printf(b, "key %s clashes with %s.%s",
                                            p->key, eolian_class_name_get(other->declared_by),
                                            other->eo_name);
                  _report(ctx, eolian_class_name_get(ac), p->eo_name, eina_strbuf_string_get(b));
                  eina_strbuf_free(b);
                  continue;
               }
             eina_hash_add(c->props, p->key, p);
          }
        EINA_LIST_FOREACH(m->events, ll, e)
          {
             if (e->declared_by != ac) continue;
             oe = eina_hash_find(c->events, e->key);
             if (oe)
               {
                  b = eina_strbuf_new();
                  eina_strbuf_append_printf(b, "key %s clashes with %s.%s",
                                            e->key, eolian_class_name_get(oe->declared_by),
                                            oe->eo_name);
                  _report(ctx, eolian_class_name_get(ac), e->eo_name, eina_strbuf_string_get(b));
                  eina_strbuf_free(b);
                  continue;
               }
             eina_hash_add(c->events, e->key, e);
          }
     }

   // A constructors block of any class in the API makes its properties
   // construct-only for this class, wherever they are declared.
   EINA_LIST_FOREACH(api, l, ac)
     {
        it = eolian_class_constructors_get(ac);
        if (!it) continue;
        EINA_ITERATOR_FOREACH(it, ctor)
          {
             const Eolian_Function *f = eolian_constructor_function_get(ctor);

             if (!eolian_constructor_is_construct_only(ctor)) continue;
             p = eina_hash_find(ctx->by_func, &f);
             if (!p || (eina_hash_find(c->props, p->key) != p)) continue;
             eina_hash_set(c->construct_only, p->key, (void *)1);
             p->construct_only = EINA_TRUE;
          }
        eina_iterator_free(it);
     }
   eina_list_free(api);
   return c;
}

static void
_class_free(Et_Class *c)
{
   const char *s;

   eina_hash_free(c->props);
   eina_hash_free(c->events);
   eina_hash_free(c->construct_only);
   EINA_LIST_FREE(c->parts, s)
     eina_stringshare_del(s);
   eina_stringshare_del(c->tag);
   free(c);
}

// Overlay

static Eina_Bool
_overlay_member(const Eolian_State *state, const char *file, int line,
                const char *tok, const Eolian_Class **cl, char **member)
{
   char *dot = strrchr(tok, '.');
   char *cname;

   if (!dot || (dot == tok) || !dot[1])
     {
        EINA_LOG_ERR("%s:%d: '%s' is not <Class>.<member>", file, line, tok);
        return EINA_FALSE;
     }
   cname = strndup(tok, dot - tok);
   *cl = eolian_state_class_by_name_get(state, cname);
   if (!*cl)
     {
        EINA_LOG_ERR("%s:%d: class '%s' does not exist", file, line, cname);
        free(cname);
        return EINA_FALSE;
     }
   free(cname);
   *member = dot + 1;
   return EINA_TRUE;
}

// One entry per line, "<Class>.<property> <Class>.<event>"; '#' starts a
// comment. Returns NULL with *ok false on error.
static Eina_List *
_overlay_load(const Eolian_State *state, const char *path, Eina_Bool *ok)
{
   Eina_List *out = NULL, *l;
   FILE *f = fopen(path, "r");
   char buf[1024];
   int line = 0;

   *ok = EINA_FALSE;
   if (!f)
     {
        EINA_LOG_ERR("cannot open overlay %s", path);
        return NULL;
     }
   while (fgets(buf, sizeof(buf), f))
     {
        char *s = buf, *a, *b, *rest, *hash, *pm, *em;
        const Eolian_Class *pc, *ec;
        const Eolian_Function *func;
        const Eolian_Event *ev;
        Et_Overlay *o;

        line++;
        if (!strchr(buf, '\n') && !feof(f))
          {
             EINA_LOG_ERR("%s:%d: line too long", path, line);
             goto fail;
          }
        hash = strchr(buf, '#');
        if (hash) *hash = '\0';
        while (isspace((unsigned char)*s)) s++;
        if (!*s) continue;
        a = s;
        while (*s && !isspace((unsigned char)*s)) s++;
        if (*s) *s++ = '\0';
        while (isspace((unsigned char)*s)) s++;
        b = s;
        while (*s && !isspace((unsigned char)*s)) s++;
        if (*s) *s++ = '\0';
        rest = s;
        while (isspace((unsigned char)*rest)) rest++;
        if (!*b || *rest)
          {
             EINA_LOG_ERR("%s:%d: expected '<Class>.<property> <Class>.<event>'", path, line);
             goto fail;
          }
        if (!_overlay_member(state, path, line, a, &pc, &pm)) goto fail;
        if (!_overlay_member(state, path, line, b, &ec, &em)) goto fail;
        // A property with only a getter or only a setter is typed as such.
        func = eolian_class_function_by_name_get(pc, pm, EOLIAN_PROPERTY);
        if (!func) func = eolian_class_function_by_name_get(pc, pm, EOLIAN_PROP_GET);
        if (!func) func = eolian_class_function_by_name_get(pc, pm, EOLIAN_PROP_SET);
        if (!func || eolian_function_is_beta(func))
          {
             EINA_LOG_ERR("%s:%d: property '%s' does not exist or is beta", path, line, a);
             goto fail;
          }
        ev = eolian_class_event_by_name_get(ec, em);
        if (!ev || eolian_event_is_beta(ev))
          {
             EINA_LOG_ERR("%s:%d: event '%s' does not exist or is beta", path, line, b);
             goto fail;
          }
        EINA_LIST_FOREACH(out, l, o)
          if (o->func == func)
            {
               EINA_LOG_ERR("%s:%d: property '%s' is already listed on line %d",
                            path, line, a, o->line);
               goto fail;
            }
        o = calloc(1, sizeof(Et_Overlay));
        o->func = func;
        o->ev = ev;
        o->line = line;
        out = eina_list_append(out, o);
     }
   fclose(f);
   *ok = EINA_TRUE;
   return out;

fail:
   fclose(f);
   {
      Et_Overlay *o;

      EINA_LIST_FREE(out, o)
        free(o);
   }
   return NULL;
}

static Eina_Bool
_overlay_apply(Et_Ctx *ctx, Eina_List *overlay, const char *path)
{
   const Eina_List *l, *lc;
   const Et_Overlay *o;
   const Et_Class *c;

   EINA_LIST_FOREACH(overlay, l, o)
     {
        Et_Prop *p = eina_hash_find(ctx->by_func, &o->func);
        Et_Event *e = eina_hash_find(ctx->by_ev, &o->ev);
        Eina_Bool used = EINA_FALSE;

        if (!p)
          {
             EINA_LOG_ERR("%s:%d: property is not part of the model (excluded or not in an "
                          "element class)",
                          path, o->line);
             return EINA_FALSE;
          }
        if (!e)
          {
             EINA_LOG_ERR("%s:%d: event is not part of the model (excluded or not in an "
                          "element class)",
                          path, o->line);
             return EINA_FALSE;
          }
        EINA_LIST_FOREACH(ctx->m->classes, lc, c)
          {
             Et_Prop *clone;

             // Only where the class has both and they won their keys.
             if (eina_hash_find(c->props, p->key) != p) continue;
             if (eina_hash_find(c->events, e->key) != e) continue;
             clone = malloc(sizeof(Et_Prop));
             memcpy(clone, p, sizeof(Et_Prop));
             clone->controlled = e;
             eina_hash_set(c->props, p->key, clone);
             used = EINA_TRUE;
          }
        if (!used)
          {
             EINA_LOG_ERR("%s:%d: no element class has both the property and the event",
                          path, o->line);
             return EINA_FALSE;
          }
     }
   return EINA_TRUE;
}

// Model

static int
_str_cmp(const void *a, const void *b)
{
   return strcmp(a, b);
}

Et_Model *
et_model_build(const Eolian_State *state, const char *controlled_path)
{
   Et_Model *m = calloc(1, sizeof(Et_Model));
   Et_Ctx ctx = { state, m, NULL, NULL };
   Eina_List *elements = NULL, *decl = NULL, *overlay = NULL, *l;
   Eina_Iterator *it, *fit;
   const Eolian_Class *cl;
   const Eolian_Function *f;
   const Eolian_Event *ev;
   Et_Prop *p;
   Et_Event *e;
   Eina_Bool ok = EINA_TRUE;
   Eina_List *uniq = NULL;
   char *prev = NULL, *s;
   int id;

   ctx.by_func = eina_hash_pointer_new(NULL);
   ctx.by_ev = eina_hash_pointer_new(NULL);

   if (controlled_path)
     {
        overlay = _overlay_load(state, controlled_path, &ok);
        if (!ok)
          {
             eina_hash_free(ctx.by_func);
             eina_hash_free(ctx.by_ev);
             free(m);
             return NULL;
          }
     }

   // The element set, and the union of the classes their API comes from.
   it = eolian_state_classes_get(state);
   EINA_ITERATOR_FOREACH(it, cl)
     {
        const char *name = eolian_class_name_get(cl);
        Eina_List *api = NULL;

        if (eolian_class_type_get(cl) != EOLIAN_CLASS_REGULAR) continue;
        if (eolian_object_is_beta(EOLIAN_OBJECT(cl))) continue;
        if (strncmp(name, "Efl.Ui.", strlen("Efl.Ui."))) continue;
        if (strstr(name, "_Part")) continue;
        _api_collect(cl, &api);
        if (_api_has(api, "Efl.Ui.Widget"))
          {
             Eina_List *ll;
             const Eolian_Class *ac;

             elements = eina_list_append(elements, cl);
             EINA_LIST_FOREACH(api, ll, ac)
               if (!eina_list_data_find(decl, ac))
                 decl = eina_list_append(decl, ac);
          }
        eina_list_free(api);
     }
   eina_iterator_free(it);
   elements = eina_list_sort(elements, 0, _class_cmp);
   decl = eina_list_sort(decl, 0, _class_cmp);

   EINA_LIST_FOREACH(decl, l, cl)
     {
        // A beta interface or mixin is declared only under EFL_BETA_API_SUPPORT,
        // so what it declares is left out even when its members are not beta.
        if (eolian_object_is_beta(EOLIAN_OBJECT(cl))) continue;
        fit = eolian_class_functions_get(cl, EOLIAN_PROPERTY);
        if (fit)
          {
             EINA_ITERATOR_FOREACH(fit, f)
               _prop_analyze(&ctx, cl, f);
             eina_iterator_free(fit);
          }
        fit = eolian_class_events_get(cl);
        if (fit)
          {
             EINA_ITERATOR_FOREACH(fit, ev)
               _event_analyze(&ctx, cl, ev);
             eina_iterator_free(fit);
          }
     }
   eina_list_free(decl);

   m->props = eina_list_sort(m->props, 0, _prop_cmp);
   m->events = eina_list_sort(m->events, 0, _event_cmp);
   id = 0;
   EINA_LIST_FOREACH(m->props, l, p)
     p->id = id++;
   id = 0;
   EINA_LIST_FOREACH(m->events, l, e)
     e->id = id++;

   id = 0;
   EINA_LIST_FOREACH(elements, l, cl)
     m->classes = eina_list_append(m->classes, _class_build(&ctx, cl, id++));
   eina_list_free(elements);

   if (overlay)
     {
        Et_Overlay *o;

        ok = _overlay_apply(&ctx, overlay, controlled_path);
        EINA_LIST_FREE(overlay, o)
          free(o);
        if (!ok)
          {
             eina_hash_free(ctx.by_func);
             eina_hash_free(ctx.by_ev);
             et_model_free(m);
             return NULL;
          }
     }

   // Sorted and without repeats: a member is reported once however many
   // classes inherit it.
   m->report = eina_list_sort(m->report, 0, _str_cmp);
   EINA_LIST_FREE(m->report, s)
     {
        if (prev && !strcmp(prev, s)) free(s);
        else
          {
             uniq = eina_list_append(uniq, s);
             prev = s;
          }
     }
   m->report = uniq;

   _hash_compute(m);
   eina_hash_free(ctx.by_func);
   eina_hash_free(ctx.by_ev);
   return m;
}

const Et_Class *
et_model_class_by_tag(const Et_Model *m, const char *tag)
{
   const Eina_List *l;
   const Et_Class *c;

   EINA_LIST_FOREACH(m->classes, l, c)
     if (!strcmp(c->tag, tag)) return c;
   return NULL;
}

void
et_model_free(Et_Model *m)
{
   Et_Class *c;
   Et_Prop *p;
   Et_Event *e;
   char *s;

   if (!m) return;
   EINA_LIST_FREE(m->classes, c)
     _class_free(c);
   EINA_LIST_FREE(m->props, p)
     _prop_free(p);
   EINA_LIST_FREE(m->events, e)
     _event_free(e);
   EINA_LIST_FREE(m->report, s)
     free(s);
   free(m);
}
