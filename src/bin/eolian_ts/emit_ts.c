#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#include "emit.h"

// Shared helpers

void
et_c_escape(Eina_Strbuf *b, const char *s)
{
   for (; *s; s++)
     {
        if ((*s == '"') || (*s == '\\')) eina_strbuf_append_char(b, '\\');
        eina_strbuf_append_char(b, *s);
     }
}

Eina_Bool
et_file_write(const char *dir, const char *name, const Eina_Strbuf *b)
{
   Eina_Strbuf *path = eina_strbuf_new();
   FILE *f;
   Eina_Bool ok;

   eina_strbuf_append_printf(path, "%s/%s", dir, name);
   f = fopen(eina_strbuf_string_get(path), "wb");
   if (!f)
     {
        fprintf(stderr, "eolian_ts: cannot write %s\n", eina_strbuf_string_get(path));
        eina_strbuf_free(path);
        return EINA_FALSE;
     }
   ok = (fwrite(eina_strbuf_string_get(b), 1, eina_strbuf_length_get(b), f) ==
         eina_strbuf_length_get(b));
   if (fclose(f) != 0) ok = EINA_FALSE;
   if (!ok)
     fprintf(stderr, "eolian_ts: cannot write %s\n", eina_strbuf_string_get(path));
   eina_strbuf_free(path);
   return ok;
}

static int
_str_cmp(const void *a, const void *b)
{
   return strcmp(a, b);
}

Eina_List *
et_hash_keys_sorted(const Eina_Hash *h)
{
   Eina_Iterator *it = eina_hash_iterator_key_new(h);
   Eina_List *l = NULL;
   const char *k;

   EINA_ITERATOR_FOREACH(it, k)
     l = eina_list_append(l, k);
   eina_iterator_free(it);
   return eina_list_sort(l, 0, _str_cmp);
}

static void
_ts_type_append(Eina_Strbuf *b, const Et_Type *t)
{
   const Eina_List *l;
   const Et_Field *f;
   const char *s;

   switch (t->kind)
     {
      case ET_BOOL: eina_strbuf_append(b, "boolean"); break;
      case ET_NUMBER: eina_strbuf_append(b, "number"); break;
      case ET_STRING: eina_strbuf_append(b, "string"); break;
      case ET_SIZE2D:
      case ET_POS2D: eina_strbuf_append(b, "[number, number]"); break;
      case ET_RECT: eina_strbuf_append(b, "[number, number, number, number]"); break;
      case ET_OBJECT: eina_strbuf_append(b, "Handle"); break;
      case ET_ENUM:
        EINA_LIST_FOREACH(t->enum_names, l, s)
          eina_strbuf_append_printf(b, "\"%s\" | ", s);
        eina_strbuf_append(b, "number");
        break;
      case ET_STRUCT:
        eina_strbuf_append(b, "{ ");
        EINA_LIST_FOREACH(t->fields, l, f)
          {
             eina_strbuf_append_printf(b, "%s%s: ", (l == t->fields) ? "" : "; ", f->name);
             _ts_type_append(b, f->type);
          }
        eina_strbuf_append(b, " }");
        break;
     }
}

char *
et_ts_type(const Et_Type *t)
{
   Eina_Strbuf *b = eina_strbuf_new();
   char *r;

   _ts_type_append(b, t);
   r = eina_strbuf_string_steal(b);
   eina_strbuf_free(b);
   return r;
}

char *
et_ts_prop_type(const Et_Prop *p)
{
   Eina_Strbuf *b = eina_strbuf_new();
   const Eina_List *l;
   const Et_Type *t;
   char *r;

   if (eina_list_count(p->values) == 1)
     _ts_type_append(b, eina_list_data_get(p->values));
   else
     {
        eina_strbuf_append(b, "[");
        EINA_LIST_FOREACH(p->values, l, t)
          {
             if (l != p->values) eina_strbuf_append(b, ", ");
             _ts_type_append(b, t);
          }
        eina_strbuf_append(b, "]");
     }
   r = eina_strbuf_string_steal(b);
   eina_strbuf_free(b);
   return r;
}

// meta.ts

static const char *
_container_name(Et_Container c)
{
   switch (c)
     {
      case ET_CONTAINER_PACK: return "pack";
      case ET_CONTAINER_CONTENT: return "content";
      default: return "none";
     }
}

static void
_meta_class(Eina_Strbuf *b, const Et_Class *c)
{
   Eina_List *keys, *l;
   const char *k;

   eina_strbuf_append_printf(b, "  \"%s\": {\n", c->tag);
   eina_strbuf_append_printf(b, "    id: %d,\n    eoName: \"%s\",\n    container: \"%s\",\n"
                                "    text: %s,\n",
                             c->id, eolian_class_name_get(c->klass),
                             _container_name(c->container), c->text ? "true" : "false");
   eina_strbuf_append(b, "    parts: [");
   EINA_LIST_FOREACH(c->parts, l, k)
     eina_strbuf_append_printf(b, "%s\"%s\"", (l == c->parts) ? "" : ", ", k);
   eina_strbuf_append(b, "],\n    props: {\n");
   keys = et_hash_keys_sorted(c->props);
   EINA_LIST_FOREACH(keys, l, k)
     {
        const Et_Prop *p = eina_hash_find(c->props, k);

        eina_strbuf_append_printf(b, "      %s: { id: %d, set: %s, get: %s, constructOnly: %s",
                                  k, p->id, p->can_set ? "true" : "false",
                                  p->can_get ? "true" : "false",
                                  eina_hash_find(c->construct_only, k) ? "true" : "false");
        if (p->controlled)
          eina_strbuf_append_printf(b, ", controlled: \"%s\"", p->controlled->key);
        eina_strbuf_append(b, " },\n");
     }
   eina_list_free(keys);
   eina_strbuf_append(b, "    },\n    events: {\n");
   keys = et_hash_keys_sorted(c->events);
   EINA_LIST_FOREACH(keys, l, k)
     {
        const Et_Event *e = eina_hash_find(c->events, k);

        eina_strbuf_append_printf(b, "      %s: { id: %d, payload: %s },\n",
                                  k, e->id, e->payload ? "true" : "false");
     }
   eina_list_free(keys);
   eina_strbuf_append(b, "    },\n  },\n");
}

static Eina_Strbuf *
_meta_build(const Et_Model *m)
{
   Eina_Strbuf *b = eina_strbuf_new();
   const Eina_List *l;
   const Et_Class *c;

   eina_strbuf_append_printf(b,
     "// Generated by eolian_ts from the Eolian files. Do not edit.\n"
     "\n"
     "export interface PropMeta {\n"
     "  id: number;\n"
     "  set: boolean;\n"
     "  get: boolean;\n"
     "  constructOnly: boolean;\n"
     "  /** The event key that reports a user change of this property. */\n"
     "  controlled?: string;\n"
     "}\n"
     "export interface EventMeta {\n"
     "  id: number;\n"
     "  payload: boolean;\n"
     "}\n"
     "export interface ClassMeta {\n"
     "  id: number;\n"
     "  eoName: string;\n"
     "  container: \"pack\" | \"content\" | \"none\";\n"
     "  text: boolean;\n"
     "  parts: string[];\n"
     "  props: Record<string, PropMeta>;\n"
     "  events: Record<string, EventMeta>;\n"
     "}\n"
     "\n"
     "export const GEN_HASH = \"%s\";\n"
     "\n"
     "export const CLASSES: Record<string, ClassMeta> = {\n", m->gen_hash);
   EINA_LIST_FOREACH(m->classes, l, c)
     _meta_class(b, c);
   eina_strbuf_append(b, "};\n");
   return b;
}

// jsx.d.ts

static void
_pascal(Eina_Strbuf *b, const char *s)
{
   Eina_Bool up = EINA_TRUE;

   for (; *s; s++)
     {
        if ((*s == '-') || (*s == '_'))
          {
             up = EINA_TRUE;
             continue;
          }
        eina_strbuf_append_char(b, up ? toupper((unsigned char)*s) : *s);
        up = EINA_FALSE;
     }
}

static Eina_Bool
_jsx_class(Eina_Strbuf *b, const Et_Class *c)
{
   Eina_List *keys, *l;
   const char *k;
   Eina_Strbuf *name = eina_strbuf_new();
   Eina_Bool ok = EINA_TRUE;

   _pascal(name, c->tag);
   eina_strbuf_append_printf(b, "interface El%s extends Common {\n", eina_strbuf_string_get(name));
   eina_strbuf_free(name);

   keys = et_hash_keys_sorted(c->props);
   EINA_LIST_FOREACH(keys, l, k)
     {
        const Et_Prop *p = eina_hash_find(c->props, k);
        char *ts;

        if (!p->can_set) continue;
        ts = et_ts_prop_type(p);
        eina_strbuf_append_printf(b, "  %s?: %s;\n", k, ts);
        if (p->controlled)
          {
             Eina_Strbuf *cb = eina_strbuf_new();

             eina_strbuf_append(cb, "on");
             eina_strbuf_append_char(cb, toupper((unsigned char)k[0]));
             eina_strbuf_append(cb, k + 1);
             eina_strbuf_append(cb, "Change");
             if (eina_hash_find(c->events, eina_strbuf_string_get(cb)) ||
                 eina_hash_find(c->props, eina_strbuf_string_get(cb)))
               {
                  fprintf(stderr, "eolian_ts: %s: controlled callback %s clashes with a member\n",
                          c->tag, eina_strbuf_string_get(cb));
                  ok = EINA_FALSE;
               }
             eina_strbuf_append_printf(b, "  /** Called with the value the user chose for %s. */\n",
                                       k);
             eina_strbuf_append_printf(b, "  %s?: (value: %s) => void;\n",
                                       eina_strbuf_string_get(cb), ts);
             eina_strbuf_free(cb);
          }
        free(ts);
     }
   eina_list_free(keys);
   keys = et_hash_keys_sorted(c->events);
   EINA_LIST_FOREACH(keys, l, k)
     {
        const Et_Event *e = eina_hash_find(c->events, k);

        if (e->payload)
          {
             char *ts = et_ts_type(e->payload);

             eina_strbuf_append_printf(b, "  %s?: (payload: %s) => void;\n", k, ts);
             free(ts);
          }
        else
          eina_strbuf_append_printf(b, "  %s?: () => void;\n", k);
     }
   eina_list_free(keys);
   eina_strbuf_append(b, "}\n\n");
   return ok;
}

static Eina_Strbuf *
_jsx_build(const Et_Model *m)
{
   Eina_Strbuf *b = eina_strbuf_new();
   const Eina_List *l;
   const Et_Class *c;
   Eina_Bool ok = EINA_TRUE;

   eina_strbuf_append(b,
     "// Generated by eolian_ts from the Eolian files. Do not edit.\n"
     "import type { ENode } from \"../renderer.ts\";\n"
     "import type { Handle } from \"../native.ts\";\n"
     "\n"
     "type Child = string | number | boolean | null | undefined | JSX.Element |"
     " (() => any) | Child[];\n"
     "\n"
     "interface Common {\n"
     "  /** Place this element in a named part (slot) of its parent. */\n"
     "  part?: string;\n"
     "  ref?: ENode | ((el: ENode) => void);\n"
     "  children?: Child;\n"
     "}\n"
     "\n");
   EINA_LIST_FOREACH(m->classes, l, c)
     if (!_jsx_class(b, c)) ok = EINA_FALSE;
   eina_strbuf_append(b,
     "declare global {\n"
     "  namespace JSX {\n"
     "    type Element = any;\n"
     "    interface ElementChildrenAttribute {\n"
     "      children: {};\n"
     "    }\n"
     "    interface IntrinsicElements {\n");
   EINA_LIST_FOREACH(m->classes, l, c)
     {
        Eina_Strbuf *name = eina_strbuf_new();

        _pascal(name, c->tag);
        eina_strbuf_append_printf(b, "      \"%s\": El%s;\n", c->tag, eina_strbuf_string_get(name));
        eina_strbuf_free(name);
     }
   eina_strbuf_append(b,
     "    }\n"
     "  }\n"
     "}\n"
     "\n"
     "export {};\n");
   if (!ok)
     {
        eina_strbuf_free(b);
        return NULL;
     }
   return b;
}

Eina_Bool
et_emit_ts(const Et_Model *m, const char *out_dir)
{
   Eina_Strbuf *b;
   Eina_Bool ok;

   b = _meta_build(m);
   ok = et_file_write(out_dir, "meta.ts", b);
   eina_strbuf_free(b);
   if (!ok) return EINA_FALSE;
   b = _jsx_build(m);
   if (!b) return EINA_FALSE;
   ok = et_file_write(out_dir, "jsx.d.ts", b);
   eina_strbuf_free(b);
   return ok;
}

Eina_Bool
et_emit_report(const Et_Model *m, const char *path)
{
   Eina_Strbuf *b = eina_strbuf_new();
   const Eina_List *l;
   const char *line;
   FILE *f;
   Eina_Bool ok;

   EINA_LIST_FOREACH(m->report, l, line)
     eina_strbuf_append_printf(b, "%s\n", line);
   f = fopen(path, "wb");
   if (!f)
     {
        fprintf(stderr, "eolian_ts: cannot write %s\n", path);
        eina_strbuf_free(b);
        return EINA_FALSE;
     }
   ok = (fwrite(eina_strbuf_string_get(b), 1, eina_strbuf_length_get(b), f) ==
         eina_strbuf_length_get(b));
   if (fclose(f) != 0) ok = EINA_FALSE;
   if (!ok) fprintf(stderr, "eolian_ts: cannot write %s\n", path);
   eina_strbuf_free(b);
   return ok;
}
