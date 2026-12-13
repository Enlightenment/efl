// Object wrappers, listeners and the object functions of the addon. Values
// are converted by the code eolian_ts generated (efl_gen.c); this file only
// owns the handle lifetime and the container operations.
#include "internal.h"

#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(call) \
   do { if ((call) != napi_ok) { _throw_last(env, #call); return NULL; } } while (0)

static void
_throw_last(napi_env env, const char *what)
{
   const napi_extended_error_info *info = NULL;
   bool pending = false;

   napi_is_exception_pending(env, &pending);
   if (pending) return;
   napi_get_last_error_info(env, &info);
   napi_throw_error(env, NULL, (info && info->error_message) ?
                    info->error_message : what);
}

static napi_value
_throw(napi_env env, const char *msg)
{
   napi_throw_error(env, NULL, msg);
   return NULL;
}

static napi_value
_throw_type(napi_env env, const char *msg)
{
   napi_throw_type_error(env, NULL, msg);
   return NULL;
}

typedef struct _Listener Listener;

// One JS handle per Eo object. The handle is strongly referenced while
// the Eo object lives (so the canonical handle can always be found again)
// and becomes weak when EFL destroys the object; the struct is freed when
// both sides are gone.
typedef struct
{
   Eo        *eo;          // NULL once EFL destroyed the object
   napi_ref   self;        // strong while eo lives, weak after
   Listener  *listeners;
   Eina_Bool  js_gone : 1; // JS handle collected
} Obj;

struct _Listener
{
   Listener  *next;
   Obj       *owner;
   int        event_id;
   const Efl_Event_Description *desc;
   napi_ref   fn;
   unsigned   id;
};

static Eina_Hash *_objs = NULL; // Eo* -> Obj*
static unsigned long _n_created = 0, _n_deleted = 0;
static unsigned _next_listener = 1;

static void _obj_free_listeners(Obj *o);
static void _listener_cb(void *data, const Efl_Event *ev);

static void
_obj_maybe_free(Obj *o)
{
   if (!o->eo && o->js_gone) free(o);
}

// Marks the object as destroyed; the caller removed it from _objs.
static void
_obj_dead(napi_env env, Obj *o)
{
   uint32_t rc;

   o->eo = NULL;
   _n_deleted++;
   _obj_free_listeners(o);
   if (o->self && env) napi_reference_unref(env, o->self, &rc);
   _obj_maybe_free(o);
}

static void
_on_del(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Obj *o = data;
   Listener *li;

   // Eo emits DEL before the destructor removes the callbacks: detach ours
   // now, or a late event would reach a freed listener.
   for (li = o->listeners; li; li = li->next)
     {
        efl_event_callback_del(o->eo, li->desc, _listener_cb, li);
     }
   eina_hash_del_by_key(_objs, &o->eo);
   _obj_dead(efl_native_env, o);
}

static void
_finalize(napi_env env, void *data, void *hint EINA_UNUSED)
{
   Obj *o = data;

   if (o->self) napi_delete_reference(env, o->self);
   o->self = NULL;
   o->js_gone = EINA_TRUE;
   _obj_maybe_free(o);
}

napi_value
efl_native_wrap(napi_env env, Eo *eo)
{
   Obj *o = eina_hash_find(_objs, &eo);
   napi_value handle;

   if (o)
     {
        napi_get_reference_value(env, o->self, &handle);
        return handle;
     }
   o = calloc(1, sizeof(Obj));
   o->eo = eo;
   eina_hash_add(_objs, &o->eo, o);
   efl_event_callback_add(eo, EFL_EVENT_DEL, _on_del, o);
   CHECK(napi_create_object(env, &handle));
   CHECK(napi_wrap(env, handle, o, _finalize, NULL, NULL));
   CHECK(napi_create_reference(env, handle, 1, &o->self));
   return handle;
}

void
objects_init(void)
{
   _objs = eina_hash_pointer_new(NULL);
}

// Before elm_shutdown(), while every Eo pointer is valid: detaches our
// callbacks from the objects still registered and marks their handles dead,
// so an object that outlives the shutdown can never call into freed memory
// or be wrapped twice by a later init().
void
objects_shutdown(napi_env env)
{
   Eina_Iterator *it;
   Eina_List *l = NULL;
   Obj *o;

   if (!_objs) return;
   it = eina_hash_iterator_data_new(_objs);
   EINA_ITERATOR_FOREACH(it, o) l = eina_list_append(l, o);
   eina_iterator_free(it);
   eina_hash_free(_objs);
   _objs = NULL;
   EINA_LIST_FREE(l, o)
     {
        Listener *li;

        for (li = o->listeners; li; li = li->next)
          {
             efl_event_callback_del(o->eo, li->desc, _listener_cb, li);
          }
        efl_event_callback_del(o->eo, EFL_EVENT_DEL, _on_del, o);
        _obj_dead(env, o);
     }
}

void
objects_stats(unsigned long *created, unsigned long *deleted,
              unsigned long *live)
{
   *created = _n_created;
   *deleted = _n_deleted;
   *live = _objs ? eina_hash_population(_objs) : 0;
}

static Obj *
_unwrap(napi_env env, napi_value v, Eina_Bool must_live)
{
   Obj *o = NULL;
   napi_valuetype t;

   napi_typeof(env, v, &t);
   if ((t != napi_object) || (napi_unwrap(env, v, (void **)&o) != napi_ok) || !o)
     {
        napi_throw_type_error(env, NULL, "expected an EFL object handle");
        return NULL;
     }
   if (must_live && !o->eo)
     {
        efl_native_throw(env, "EFL_DEAD", "EFL object was already destroyed");
        return NULL;
     }
   return o;
}

static Eina_Bool
_get_int(napi_env env, napi_value v, int *out, const char *what)
{
   double d;

   if ((napi_get_value_double(env, v, &d) != napi_ok) ||
       !((d >= INT_MIN) && (d <= INT_MAX)) || (d != (double)(int)d))
     {
        napi_throw_type_error(env, NULL, what);
        return EINA_FALSE;
     }
   *out = (int)d;
   return EINA_TRUE;
}

static char *
_dup_string(napi_env env, napi_value v)
{
   size_t len = 0;
   char *s;

   if (napi_get_value_string_utf8(env, v, NULL, 0, &len) != napi_ok) return NULL;
   s = malloc(len + 1);
   napi_get_value_string_utf8(env, v, s, len + 1, &len);
   return s;
}

// create(classId, parent|null, [[propId, value], ...]) -> handle
// The pairs are applied inside efl_add(), i.e. before finalize, which is
// where construct-only properties must go.
static napi_value
_impl_create(napi_env env, napi_callback_info info)
{
   size_t argc = 3;
   napi_value argv[3];
   napi_valuetype t;
   const Efl_Class *klass;
   Eo *parent = NULL, *eo;
   uint32_t n = 0, i;
   int class_id;
   Eina_Bool failed = EINA_FALSE;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (argc < 2) return _throw_type(env, "create(classId, parent, ctor) expected");
   if (!_get_int(env, argv[0], &class_id, "class id: integer expected")) return NULL;
   klass = efl_gen_class(class_id);
   if (!klass) return _throw_type(env, "unknown class id");
   if (argc > 2)
     {
        bool is_array = false;

        napi_is_array(env, argv[2], &is_array);
        if (is_array) CHECK(napi_get_array_length(env, argv[2], &n));
        else
          {
             napi_typeof(env, argv[2], &t);
             if ((t != napi_undefined) && (t != napi_null))
               return _throw_type(env, "constructor properties: array of [id, value] expected");
          }
     }

   napi_typeof(env, argv[1], &t);
   if (t == napi_object)
     {
        Obj *p = _unwrap(env, argv[1], EINA_TRUE);
        if (!p) return NULL;
        parent = p->eo;
     }
   else if (klass == EFL_UI_WIN_CLASS) parent = efl_main_loop_get();
   if (!parent || ((klass != EFL_UI_WIN_CLASS) &&
                   !efl_isa(parent, EFL_CANVAS_OBJECT_CLASS)))
     return _throw_type(env, "a parent with a canvas is required");

   eo = efl_add(klass, parent,
                ({
                   if (klass == EFL_UI_WIN_CLASS)
                     efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC);
                   for (i = 0; !failed && (i < n); i++)
                     {
                        napi_value pair, pid, val;
                        int prop_id;

                        if ((napi_get_element(env, argv[2], i, &pair) != napi_ok) ||
                            (napi_get_element(env, pair, 0, &pid) != napi_ok) ||
                            (napi_get_element(env, pair, 1, &val) != napi_ok) ||
                            !_get_int(env, pid, &prop_id, "property id: integer expected") ||
                            (efl_gen_set(env, efl_added, prop_id, val) < 0))
                          failed = EINA_TRUE;
                     }
                   if (klass == EFL_UI_WIN_CLASS)
                     efl_ui_win_autodel_set(efl_added, EINA_FALSE);
                }));
   {
      bool pending = false;

      napi_is_exception_pending(env, &pending);
      if (pending || failed)
        {
           if (!pending) napi_throw_error(env, NULL, "invalid constructor properties");
           if (eo) efl_del(eo);
           return NULL;
        }
   }
   if (!eo) return _throw(env, "efl_add failed");
   _n_created++;
   return efl_native_wrap(env, eo);
}

static napi_value
_impl_set(napi_env env, napi_callback_info info)
{
   size_t argc = 3;
   napi_value argv[3];
   int prop_id;
   Obj *o;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (argc < 3) return _throw_type(env, "set(handle, propId, value) expected");
   if (!(o = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   if (!_get_int(env, argv[1], &prop_id, "property id: integer expected")) return NULL;
   efl_gen_set(env, o->eo, prop_id, argv[2]);
   return NULL;
}

static napi_value
_impl_get(napi_env env, napi_callback_info info)
{
   size_t argc = 2;
   napi_value argv[2];
   int prop_id;
   Obj *o;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (argc < 2) return _throw_type(env, "get(handle, propId) expected");
   if (!(o = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   if (!_get_int(env, argv[1], &prop_id, "property id: integer expected")) return NULL;
   return efl_gen_get(env, o->eo, prop_id);
}

static void
_listener_cb(void *data, const Efl_Event *ev)
{
   Listener *l = data;
   napi_env env = efl_native_env;
   napi_value fn, recv, result, payload;
   napi_handle_scope scope;
   bool pending = false;

   if (!env || !l->fn) return;
   napi_open_handle_scope(env, &scope);
   napi_get_reference_value(env, l->fn, &fn);
   napi_get_undefined(env, &recv);
   payload = efl_gen_event_payload(env, l->event_id, ev->info);
   if (!payload) napi_get_undefined(env, &payload);
   napi_is_exception_pending(env, &pending);
   if (!pending && fn &&
       (napi_call_function(env, recv, fn, 1, &payload, &result) != napi_ok))
     napi_is_exception_pending(env, &pending);
   if (pending)
     {
        napi_value exc;
        // Report it like an uncaught exception instead of letting it
        // unwind through an ecore iteration.
        napi_get_and_clear_last_exception(env, &exc);
        napi_fatal_exception(env, exc);
     }
   napi_close_handle_scope(env, scope);
}

static void
_obj_free_listeners(Obj *o)
{
   while (o->listeners)
     {
        Listener *l = o->listeners;
        o->listeners = l->next;
        if (l->fn && efl_native_env) napi_delete_reference(efl_native_env, l->fn);
        free(l);
     }
}

// listen(handle, eventId, fn) -> id
static napi_value
_impl_listen(napi_env env, napi_callback_info info)
{
   size_t argc = 3;
   napi_value argv[3], r;
   napi_valuetype t;
   const Efl_Event_Description *desc;
   Listener *l;
   int event_id;
   Obj *o;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (argc < 3) return _throw_type(env, "listen(handle, eventId, fn) expected");
   if (!(o = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   if (!_get_int(env, argv[1], &event_id, "event id: integer expected")) return NULL;
   if (!(desc = efl_gen_event(event_id))) return _throw_type(env, "unknown event id");
   napi_typeof(env, argv[2], &t);
   if (t != napi_function) return _throw_type(env, "listener: function expected");
   l = calloc(1, sizeof(Listener));
   l->owner = o;
   l->desc = desc;
   l->event_id = event_id;
   l->id = _next_listener++;
   if (napi_create_reference(env, argv[2], 1, &l->fn) != napi_ok)
     {
        free(l);
        return _throw(env, "cannot reference the listener");
     }
   l->next = o->listeners;
   o->listeners = l;
   efl_event_callback_add(o->eo, desc, _listener_cb, l);
   napi_create_uint32(env, l->id, &r);
   return r;
}

static napi_value
_impl_unlisten(napi_env env, napi_callback_info info)
{
   size_t argc = 2;
   napi_value argv[2];
   uint32_t id;
   Listener **pl;
   Obj *o;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (!(o = _unwrap(env, argv[0], EINA_FALSE))) return NULL;
   CHECK(napi_get_value_uint32(env, argv[1], &id));
   for (pl = &o->listeners; *pl; pl = &(*pl)->next)
     {
        Listener *l = *pl;
        if (l->id != id) continue;
        if (o->eo) efl_event_callback_del(o->eo, l->desc, _listener_cb, l);
        *pl = l->next;
        napi_delete_reference(env, l->fn);
        free(l);
        break;
     }
   return NULL;
}

// pack(container, child, anchor|null): insert child before anchor, or at
// the end. An already packed child is moved.
static napi_value
_impl_pack(napi_env env, napi_callback_info info)
{
   size_t argc = 3;
   napi_value argv[3];
   napi_valuetype t;
   Obj *c, *ch, *a = NULL;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (argc < 3) return _throw_type(env, "pack(container, child, anchor) expected");
   if (!(c = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   if (!(ch = _unwrap(env, argv[1], EINA_TRUE))) return NULL;
   napi_typeof(env, argv[2], &t);
   if ((t == napi_object) && !(a = _unwrap(env, argv[2], EINA_TRUE))) return NULL;
   if (!efl_isa(c->eo, EFL_PACK_LINEAR_INTERFACE))
     return _throw_type(env, "container does not support packing");
   if (efl_pack_index_get(c->eo, ch->eo) >= 0) efl_pack_unpack(c->eo, ch->eo);
   if (!(a ? efl_pack_before(c->eo, ch->eo, a->eo) : efl_pack_end(c->eo, ch->eo)))
     return _throw(env, "pack failed");
   return NULL;
}

static napi_value
_impl_unpack(napi_env env, napi_callback_info info)
{
   size_t argc = 2;
   napi_value argv[2];
   Obj *c, *ch;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (!(c = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   if (!(ch = _unwrap(env, argv[1], EINA_TRUE))) return NULL;
   if (!efl_isa(c->eo, EFL_PACK_INTERFACE))
     return _throw_type(env, "container does not support packing");
   efl_pack_unpack(c->eo, ch->eo);
   return NULL;
}

// content(container, child|null, part|null): set (or clear) a content
// slot, the default one or a named part.
static napi_value
_impl_content(napi_env env, napi_callback_info info)
{
   size_t argc = 3;
   napi_value argv[3];
   napi_valuetype t;
   Obj *c, *ch = NULL;
   Eo *target;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (argc < 3) return _throw_type(env, "content(container, child, part) expected");
   if (!(c = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   napi_typeof(env, argv[1], &t);
   if ((t == napi_object) && !(ch = _unwrap(env, argv[1], EINA_TRUE))) return NULL;
   napi_typeof(env, argv[2], &t);
   target = c->eo;
   if (t == napi_string)
     {
        char *part = _dup_string(env, argv[2]);

        if (!part) return _throw_type(env, "part: string expected");
        target = efl_part(c->eo, part);
        free(part);
     }
   if (!target || !efl_isa(target, EFL_CONTENT_INTERFACE))
     return _throw_type(env, "container has no such content slot");
   if (ch) efl_content_set(target, ch->eo);
   else efl_content_unset(target);
   return NULL;
}

// children(container) -> handles in native order
static napi_value
_impl_children(napi_env env, napi_callback_info info)
{
   size_t argc = 1;
   napi_value argv[1], r;
   Eina_Iterator *it;
   Eo *child;
   uint32_t i = 0;
   Obj *c;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (!(c = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   CHECK(napi_create_array(env, &r));
   if (!efl_isa(c->eo, EFL_CONTAINER_INTERFACE)) return r;
   it = efl_content_iterate(c->eo);
   EINA_ITERATOR_FOREACH(it, child)
     {
        napi_value h = efl_native_wrap(env, child);

        if (!h) break;
        napi_set_element(env, r, i++, h);
     }
   eina_iterator_free(it);
   return r;
}

napi_value
js_class_name(napi_env env, napi_callback_info info)
{
   size_t argc = 1;
   napi_value argv[1], r;
   Obj *o;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (!(o = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   CHECK(napi_create_string_utf8(env, efl_class_name_get(efl_class_get(o->eo)),
                                 NAPI_AUTO_LENGTH, &r));
   return r;
}

static napi_value
_impl_del(napi_env env, napi_callback_info info)
{
   size_t argc = 1;
   napi_value argv[1];
   Obj *o;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (!(o = _unwrap(env, argv[0], EINA_FALSE))) return NULL;
   if (o->eo) efl_del(o->eo); // idempotent: dead handles are a no-op
   return NULL;
}

napi_value
js_alive(napi_env env, napi_callback_info info)
{
   size_t argc = 1;
   napi_value argv[1], r;
   Obj *o;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (!(o = _unwrap(env, argv[0], EINA_FALSE))) return NULL;
   napi_get_boolean(env, o->eo != NULL, &r);
   return r;
}

// emit(handle, eventId): call the event as if EFL raised it (simulates a
// click or a user drag). The payload is zeroed.
static napi_value
_impl_emit(napi_env env, napi_callback_info info)
{
   size_t argc = 2;
   napi_value argv[2];
   int event_id;
   Obj *o;

   if (!efl_native_need_started(env)) return NULL;
   CHECK(napi_get_cb_info(env, info, &argc, argv, NULL, NULL));
   if (argc < 2) return _throw_type(env, "emit(handle, eventId) expected");
   if (!(o = _unwrap(env, argv[0], EINA_TRUE))) return NULL;
   if (!_get_int(env, argv[1], &event_id, "event id: integer expected")) return NULL;
   if (!efl_gen_event(event_id)) return _throw_type(env, "unknown event id");
   efl_gen_event_emit(o->eo, event_id);
   return NULL;
}

// Public entry points that can change what ecore waits for or run EFL code:
// they wake the loop (a snapshot the helper sleeps on may be stale now) and
// turn a refused nested ecore loop into EFL_NESTED_LOOP.
#define MUTATING(name) \
napi_value \
js_##name(napi_env env, napi_callback_info info) \
{ \
   unsigned long refused = loop_nested_refused(); \
   napi_value r; \
   bool pending = false; \
   efl_native_enter(); \
   r = _impl_##name(env, info); \
   loop_touched(); \
   napi_is_exception_pending(env, &pending); \
   if (!pending && loop_nested_report(refused)) \
     r = efl_native_throw(env, "EFL_NESTED_LOOP", \
                          "nested ecore main loops are refused"); \
   efl_native_leave(); \
   return r; \
}

// Read-only entry points still run EFL code (a getter can recalculate and
// raise events), so a stop() underneath them is deferred the same way.
#define GUARDED(name) \
napi_value \
js_##name(napi_env env, napi_callback_info info) \
{ \
   napi_value r; \
   efl_native_enter(); \
   r = _impl_##name(env, info); \
   efl_native_leave(); \
   return r; \
}

MUTATING(create)
MUTATING(set)
MUTATING(listen)
MUTATING(unlisten)
MUTATING(pack)
MUTATING(unpack)
MUTATING(content)
MUTATING(del)
MUTATING(emit)
GUARDED(get)
GUARDED(children)
