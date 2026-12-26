#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Elementary.h>
#include "elm_priv.h"

#include "ecore_internal.h"

typedef struct _Efl_Ui_View_Model_Data Efl_Ui_View_Model_Data;
typedef struct _Efl_Ui_View_Model_Bind Efl_Ui_View_Model_Bind;
typedef struct _Efl_Ui_View_Model_Text Efl_Ui_View_Model_Text;
typedef struct _Efl_Ui_View_Model_Logic Efl_Ui_View_Model_Logic;
typedef struct _Efl_Ui_View_Model_Property_Ref Efl_Ui_View_Model_Property_Ref;
typedef struct _Efl_Ui_View_Model_Set Efl_Ui_View_Model_Set;
typedef struct _Efl_Ui_View_Model_Emission Efl_Ui_View_Model_Emission;

struct _Efl_Ui_View_Model_Data
{
   // FIXME: If parent is set, always access parent... recursively?
   Efl_Ui_View_Model_Data *parent;

   Eina_Hash *bound; // Stringhash of Efl_Ui_View_Model_Bind
   Eina_Hash *logics; // Stringhash of Efl_Ui_View_Model_Logic
   Eina_Hash *texts; // Stringhash of Efl_Ui_View_Model_Text

   Eina_Hash *deduplication; // Stringhash of Efl_Ui_View_Model_Property_Ref

   Eina_List *rows; // Rows built by children_bind, not referenced: a row removes itself when destroyed
   Eina_List *sets; // Efl_Ui_View_Model_Set waiting for the future of a logic's set callback

   Efl_Model *source; // The model whose changes we relay, see _efl_ui_view_model_source_changed
   Efl_Ui_View_Model_Emission *emitting; // Innermost event we are emitting ourselves, so that we do not intercept it again
   Eina_Bool announcing_set : 1; // The next change is the announcement of a successful set

   struct {
      Eina_Bool child_added : 1;
      Eina_Bool child_removed : 1;
   } propagating; // Boolean to prevent reentrance event emission on the same object
   Eina_Bool children_bind : 1; // Define if child object should be automatically bound
};

struct _Efl_Ui_View_Model_Text
{
   Eina_Stringshare *name;
   Eina_Stringshare *definition;
   Eina_Stringshare *not_ready;
   Eina_Stringshare *on_error;
   Efl_Model *self;
};

struct _Efl_Ui_View_Model_Bind
{
   Eina_Stringshare *source;
   Eina_List *destinations;
};

struct _Efl_Ui_View_Model_Logic
{
   struct {
      Efl_Ui_View_Model_Property_Get_Func fct;
      Eina_Free_Cb free_cb;
      void *data;
   } get;
   struct {
      Efl_Ui_View_Model_Property_Set_Func fct;
      Eina_Free_Cb free_cb;
      void *data;
   } set;

   Efl_Object *object;
   Eina_List *sources;
   Eina_Stringshare *property;
};

struct _Efl_Ui_View_Model_Property_Ref
{
   EINA_REFCOUNT;
   Eina_Stringshare *property;
};

struct _Efl_Ui_View_Model_Emission
{
   Efl_Model_Property_Event ev; // What listeners are handed, found again by its address
   Efl_Ui_View_Model_Emission *outer; // The emission this one is nested in, from a listener
};

struct _Efl_Ui_View_Model_Set
{
   Eina_Stringshare *property;
   Eina_Bool raised : 1;
};

static void
_ref_free(void *data)
{
   Efl_Ui_View_Model_Property_Ref *r = data;

   eina_stringshare_del(r->property);
   free(r);
}

static void
_ref_add(Efl_Ui_View_Model_Data *pd, Eina_Stringshare *property)
{
   Efl_Ui_View_Model_Property_Ref *r;

   r = eina_hash_find(pd->deduplication, property);
   if (!r)
     {
        r = calloc(1, sizeof (Efl_Ui_View_Model_Property_Ref));
        if (!r) return ;
        r->property = eina_stringshare_ref(property);

        eina_hash_direct_add(pd->deduplication, r->property, r);
     }

   EINA_REFCOUNT_REF(r);
}

static void
_ref_del(Efl_Ui_View_Model_Data *pd, Eina_Stringshare *property)
{
   Efl_Ui_View_Model_Property_Ref *r;

   r = eina_hash_find(pd->deduplication, property);
   if (!r) return ;

   EINA_REFCOUNT_UNREF(r)
     eina_hash_del(pd->deduplication, property, r);
}

static void
_logic_free(void *data)
{
   Efl_Ui_View_Model_Logic *logic = data;
   Eina_Stringshare *source;

   if (logic->get.free_cb) logic->get.free_cb(logic->get.data);
   if (logic->set.free_cb) logic->set.free_cb(logic->set.data);
   EINA_LIST_FREE(logic->sources, source)
     {
        efl_ui_view_model_property_unbind(logic->object, source, logic->property);
        eina_stringshare_del(source);
     }
   eina_stringshare_del(logic->property);
   free(logic);
}

static Eina_Value *
_efl_ui_view_model_property_dummy_get(void *data EINA_UNUSED,
                                   const Efl_Ui_View_Model *view_model EINA_UNUSED,
                                   Eina_Stringshare *property EINA_UNUSED)
{
   return eina_value_error_new(EFL_MODEL_ERROR_NOT_SUPPORTED);
}

static Eina_Future *
_efl_ui_view_model_property_dummy_set(void *data EINA_UNUSED,
                                   Efl_Ui_View_Model *view_model,
                                   Eina_Stringshare *property EINA_UNUSED,
                                   Eina_Value *value)
{
   if (value) eina_value_free(value);
   return efl_loop_future_rejected(view_model, EFL_MODEL_ERROR_READ_ONLY);
}

static Eina_Error
_efl_ui_view_model_property_logic_add(Eo *obj, Efl_Ui_View_Model_Data *pd,
                                   const char *property,
                                   void *get_data, Efl_Ui_View_Model_Property_Get_Func get, Eina_Free_Cb get_free_cb,
                                   void *set_data, Efl_Ui_View_Model_Property_Set_Func set, Eina_Free_Cb set_free_cb,
                                   Eina_Iterator *bound)
{
   Efl_Ui_View_Model_Logic *logic;
   Eina_Stringshare *prop;
   const char *source;

   prop = eina_stringshare_add(property);

   if (eina_hash_find(pd->logics, prop))
     {
        eina_stringshare_del(prop);
        goto refused;
     }

   logic = calloc(1, sizeof (Efl_Ui_View_Model_Logic));
   if (!logic)
     {
        eina_stringshare_del(prop);
        goto no_memory;
     }

   logic->object = obj;
   logic->property = prop;
   logic->get.fct = get ? get : _efl_ui_view_model_property_dummy_get;
   logic->get.free_cb = get_free_cb;
   logic->get.data = get_data;
   logic->set.fct = set ? set : _efl_ui_view_model_property_dummy_set;
   logic->set.free_cb = set_free_cb;
   logic->set.data = set_data;

   eina_hash_direct_add(pd->logics, prop, logic);

   EINA_ITERATOR_FOREACH(bound, source)
     {
        logic->sources = eina_list_append(logic->sources, eina_stringshare_add(source));
        efl_ui_view_model_property_bind(obj, source, property);
     }
   eina_iterator_free(bound);

   return 0;

   /* What was handed over is ours to release when the logic is not kept:
    * the iterator, and the callbacks' data through their free functions. */
 refused:
   eina_iterator_free(bound);
   if (get_free_cb) get_free_cb(get_data);
   if (set_free_cb) set_free_cb(set_data);
   return EFL_MODEL_ERROR_INCORRECT_VALUE;
 no_memory:
   eina_iterator_free(bound);
   if (get_free_cb) get_free_cb(get_data);
   if (set_free_cb) set_free_cb(set_data);
   return ENOMEM;
}

static Eina_Error
_efl_ui_view_model_property_logic_del(Eo *obj EINA_UNUSED, Efl_Ui_View_Model_Data *pd,
                                   const char *property)
{
   Efl_Ui_View_Model_Logic *logic;
   Eina_Stringshare *prop;
   Eina_Error err = EFL_MODEL_ERROR_INCORRECT_VALUE;

   /* the logics are keyed by stringshare */
   prop = eina_stringshare_add(property);
   logic = eina_hash_find(pd->logics, prop);
   if (logic)
     {
        eina_hash_del(pd->logics, prop, logic);
        err = 0;
     }
   eina_stringshare_del(prop);
   return err;
}

static int
_lookup_next_token(const char *definition,
                   Eina_Slstr **text,
                   Eina_Slstr **property)
{
   const char *lookup_text;
   const char *lookup_property;

   if (!definition) return 0;

   *text = NULL;
   *property = NULL;

   lookup_text = strstr(definition, "${");
   if (!lookup_text) goto on_error;
   lookup_text += 2;

   lookup_property = strchr(lookup_text, '}');
   if (!lookup_property) goto on_error;

   *text = eina_slstr_copy_new_length(definition, lookup_text - definition - 2);
   *property = eina_slstr_copy_new_length(lookup_text, lookup_property - lookup_text);

   return lookup_property + 1 - definition;

 on_error:
   if (strlen(definition) == 0) return 0;
   *text = eina_slstr_copy_new(definition);
   return strlen(definition);
}

static Eina_Error
_efl_ui_view_model_property_string_add(Eo *obj, Efl_Ui_View_Model_Data *pd,
                                    const char *name,
                                    const char *definition,
                                    const char *not_ready,
                                    const char *on_error)
{
   Efl_Ui_View_Model_Text *text;
   Eina_Stringshare *sn;
   Eina_Slstr *st = NULL;
   Eina_Slstr *sp = NULL;
   int lookup;
   Eina_Error err = ENOMEM;

   if (!name || !definition) return EFL_MODEL_ERROR_INCORRECT_VALUE;
   if (!strlen(name)) return EFL_MODEL_ERROR_INCORRECT_VALUE;
   if (!strlen(definition)) return EFL_MODEL_ERROR_INCORRECT_VALUE;
   sn = eina_stringshare_add(name);

   // Lookup if there is an existing property defined and undo it first
   text = eina_hash_find(pd->texts, sn);
   if (text) efl_ui_view_model_property_string_del(obj, sn);

   text = calloc(1, sizeof (Efl_Ui_View_Model_Text));
   if (!text) goto on_error;

   err = EFL_MODEL_ERROR_INCORRECT_VALUE;

   text->name = eina_stringshare_add(name);
   text->definition = eina_stringshare_add(definition);
   text->not_ready = not_ready ? eina_stringshare_add(not_ready) : NULL;
   text->on_error = on_error ? eina_stringshare_add(on_error) : NULL;
   text->self = obj;

   for (lookup = _lookup_next_token(definition, &st, &sp);
        lookup;
        definition += lookup, lookup = _lookup_next_token(definition, &st, &sp))
     {
        if (sp) efl_ui_view_model_property_bind(obj, sp, name);
     }

   for (lookup = _lookup_next_token(not_ready, &st, &sp);
        lookup;
        not_ready += lookup, lookup = _lookup_next_token(not_ready, &st, &sp))
     {
        if (sp) efl_ui_view_model_property_bind(obj, sp, name);
     }

   for (lookup = _lookup_next_token(on_error, &st, &sp);
        lookup;
        on_error += lookup, lookup = _lookup_next_token(on_error, &st, &sp))
     {
        if (sp) efl_ui_view_model_property_bind(obj, sp, name);
     }

   eina_hash_direct_add(pd->texts, text->name, text);

   return 0;

 on_error:
   eina_stringshare_del(sn);
   free(text);
   return err;
}

static void
_text_free(void *data)
{
   Efl_Ui_View_Model_Text *text = data;
   Eina_Stringshare *st;
   Eina_Stringshare *sp;
   int lookup;
   const char *tmp;

   tmp = text->definition;
   for (lookup = _lookup_next_token(tmp, &st, &sp);
        lookup;
        tmp += lookup, lookup = _lookup_next_token(tmp, &st, &sp))
     {
        if (sp) efl_ui_view_model_property_unbind(text->self, sp, text->name);
     }

   tmp = text->not_ready;
   for (lookup = _lookup_next_token(tmp, &st, &sp);
        lookup;
        tmp += lookup, lookup = _lookup_next_token(tmp, &st, &sp))
     {
        if (sp) efl_ui_view_model_property_unbind(text->self, sp, text->name);
     }

   tmp = text->on_error;
   for (lookup = _lookup_next_token(tmp, &st, &sp);
        lookup;
        tmp += lookup, lookup = _lookup_next_token(tmp, &st, &sp))
     {
        if (sp) efl_ui_view_model_property_unbind(text->self, sp, text->name);
     }

   eina_stringshare_del(text->name);
   eina_stringshare_del(text->not_ready);
   eina_stringshare_del(text->on_error);
   free(text);
}

static Eina_Error
_efl_ui_view_model_property_string_del(Eo *obj EINA_UNUSED,
                                    Efl_Ui_View_Model_Data *pd,
                                    const char *name)
{
   Efl_Ui_View_Model_Text *text;
   Eina_Stringshare *sn;
   Eina_Error err = EFL_MODEL_ERROR_INCORRECT_VALUE;

   if (!name) return EFL_MODEL_ERROR_INCORRECT_VALUE;

   sn = eina_stringshare_add(name);
   text = eina_hash_find(pd->texts, sn);
   if (!text) goto on_error;
   eina_hash_del(pd->texts, sn, text);
   err = 0;

 on_error:
   eina_stringshare_del(sn);
   return err;
}

static void
_efl_ui_view_model_property_bind(Eo *obj EINA_UNUSED, Efl_Ui_View_Model_Data *pd,
                              const char *source, const char *destination)
{
   Efl_Ui_View_Model_Bind *bind;
   Eina_Stringshare *src;
   Eina_Stringshare *dst;

   if (!source || !destination) return ;

   src = eina_stringshare_add(source);
   bind = eina_hash_find(pd->bound, src);
   if (!bind)
     {
        bind = calloc(1, sizeof (Efl_Ui_View_Model_Bind));
        if (!bind) goto on_error;
        bind->source = eina_stringshare_ref(src);

        eina_hash_direct_add(pd->bound, bind->source, bind);
     }

   dst = eina_stringshare_add(destination);
   bind->destinations = eina_list_append(bind->destinations, dst);
   _ref_add(pd, dst);

 on_error:
   eina_stringshare_del(src);
}

static void
_efl_ui_view_model_property_unbind(Eo *obj EINA_UNUSED, Efl_Ui_View_Model_Data *pd,
                                const char *source, const char *destination)
{
   Efl_Ui_View_Model_Bind *bind;
   Eina_Stringshare *src;
   Eina_Stringshare *dst;
   Eina_Stringshare *cmp;
   Eina_List *l;

   if (!source || !destination) return ;
   src = eina_stringshare_add(source);
   bind = eina_hash_find(pd->bound, src);
   if (!bind) goto on_error;

   dst = eina_stringshare_add(destination);

   EINA_LIST_FOREACH(bind->destinations, l, cmp)
     if (cmp == dst)
       {
          bind->destinations = eina_list_remove_list(bind->destinations, l);
          break;
       }

   if (!bind->destinations)
     eina_hash_del(pd->bound, dst, bind);

   _ref_del(pd, dst);
   eina_stringshare_del(dst);

 on_error:
   eina_stringshare_del(src);
}

static void
_bind_free(void *data)
{
   Efl_Ui_View_Model_Bind *bind = data;
   Eina_Stringshare *dst;

   eina_stringshare_del(bind->source);

   EINA_LIST_FREE(bind->destinations, dst)
     eina_stringshare_del(dst);

   free(bind);
}

static void
_efl_ui_view_model_property_bind_lookup(Eina_Array *changed_properties,
                                     Efl_Ui_View_Model_Data *pd,
                                     Eina_Stringshare *src)
{
   Efl_Ui_View_Model_Bind *bind;

   if (!pd) return ;
   bind = eina_hash_find(pd->bound, src);
   if (bind)
     {
        Eina_Stringshare *dest;
        Eina_List *l;

        EINA_LIST_FOREACH(bind->destinations, l, dest)
          {
             // Check for duplicated entry first to avoid infinite recursion
             Eina_Stringshare *dup = NULL;
             Eina_Array_Iterator iterator;
             unsigned int i;

             EINA_ARRAY_ITER_NEXT(changed_properties, i, dup, iterator)
               if (dup == dest) break;
             if (dup == dest) continue ;

             eina_array_push(changed_properties, dest);
             _efl_ui_view_model_property_bind_lookup(changed_properties, pd, dest);
          }
     }
   _efl_ui_view_model_property_bind_lookup(changed_properties, pd->parent, src);
}

// The children made by children_bind are told what this model itself announces,
// and expand it through their own bindings.
static void
_efl_ui_view_model_rows_changed(Efl_Ui_View_Model_Data *pd, Eina_Array *changed)
{
   Efl_Model_Property_Event ev = { changed };
   Eina_List *rows = NULL;
   Eina_List *l;
   Efl_Object *row;

   EINA_LIST_FOREACH(pd->rows, l, row)
     {
        rows = eina_list_append(rows, efl_ref(row));
     }

   // The events could change the rows, so hold them until all are told.
   EINA_LIST_FREE(rows, row)
     {
        if (!efl_destructed_is(row))
          efl_event_callback_call(row, EFL_MODEL_EVENT_PROPERTIES_CHANGED, &ev);
        efl_unref(row);
     }
}

/* An announcement is either made by this model (origin), or relayed from its
 * source. Only what it makes itself is told to its children: they hear what
 * their own source announces by themselves, even if a property of ours has the
 * same name. A listener can announce again, but not what is already being
 * announced in the current nesting, which bounds the recursion. */
static void
_efl_ui_view_model_changed(Eo *obj, Efl_Ui_View_Model_Data *pd,
                           Eina_Array *changed, Eina_Bool origin)
{
   Efl_Ui_View_Model_Emission em = { { NULL }, pd->emitting };
   Efl_Ui_View_Model_Emission *outer;
   Eina_Array *kept;
   const char *property, *busy;
   Eina_Stringshare *src;
   Eina_Array_Iterator iterator, it2;
   Eina_Bool own_set = pd->announcing_set;
   unsigned int i, j;

   pd->announcing_set = EINA_FALSE;
   // A handler could delete us, the data stays valid until we are done.
   efl_ref(obj);
   kept = eina_array_new(1);
   em.ev.changed_properties = eina_array_new(1);

   EINA_ARRAY_ITER_NEXT(changed, i, property, iterator)
     {
        Eina_Bool again = EINA_FALSE;

        for (outer = em.outer; outer && !again; outer = outer->outer)
          {
             EINA_ARRAY_ITER_NEXT(outer->ev.changed_properties, j, busy, it2)
               {
                  if (eina_streq(busy, property))
                    {
                       again = EINA_TRUE;
                       break;
                    }
               }
          }
        if (again) continue;

        eina_array_push(kept, property);
        eina_array_push(em.ev.changed_properties, property);

        src = eina_stringshare_add(property);
        _efl_ui_view_model_property_bind_lookup(em.ev.changed_properties, pd, src);
        eina_stringshare_del(src);

        // A write that announced itself is not an announcement by someone else.
        if (!own_set)
          {
             Efl_Ui_View_Model_Set *set;
             Eina_List *l;

             EINA_LIST_FOREACH(pd->sets, l, set)
               {
                  if (eina_streq(set->property, property)) set->raised = EINA_TRUE;
               }
          }
     }

   if (eina_array_count(kept))
     {
        pd->emitting = &em;
        efl_event_callback_call(obj, EFL_MODEL_EVENT_PROPERTIES_CHANGED, &em.ev);
        pd->emitting = em.outer;

        if (origin) _efl_ui_view_model_rows_changed(pd, kept);
     }

   eina_array_free(kept);
   eina_array_free(em.ev.changed_properties);
   efl_unref(obj);
}

static void
_efl_ui_view_model_property_changed(void *data, const Efl_Event *event)
{
   Efl_Ui_View_Model_Data *pd = data;
   Efl_Model_Property_Event *ev = event->info;

   // Our own emission, expanded already.
   if (pd->emitting && event->info == &pd->emitting->ev) return ;

   // Our strategy is to rebuild a new Property_Event and cancel the current one.
   efl_event_callback_stop(event->object);

   _efl_ui_view_model_changed(event->object, pd, ev->changed_properties, EINA_TRUE);
}

// The announcements of the source, which the composite would forward as they are.
static void
_efl_ui_view_model_source_changed(void *data, const Efl_Event *event)
{
   Eo *obj = data;
   Efl_Model_Property_Event *ev = event->info;

   _efl_ui_view_model_changed(obj, efl_data_scope_get(obj, EFL_UI_VIEW_MODEL_CLASS),
                              ev->changed_properties, EINA_FALSE);
}

static void
_efl_ui_view_model_efl_ui_view_model_set(Eo *obj, Efl_Ui_View_Model_Data *pd, Efl_Model *model)
{
   efl_ui_view_model_set(efl_super(obj, EFL_UI_VIEW_MODEL_CLASS), model);
   if (!model) return;
   if (pd->source || efl_ui_view_model_get(obj) != model) return;

   efl_event_callback_forwarder_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, obj);
   efl_event_callback_priority_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                                   EFL_CALLBACK_PRIORITY_BEFORE, _efl_ui_view_model_source_changed, obj);
   pd->source = model;
}

static void
_efl_ui_view_model_children_bind_set(Eo *obj EINA_UNUSED, Efl_Ui_View_Model_Data *pd, Eina_Bool enable)
{
   pd->children_bind = enable;
}

static Eina_Bool
_efl_ui_view_model_children_bind_get(const Eo *obj EINA_UNUSED, Efl_Ui_View_Model_Data *pd)
{
   return pd->children_bind;
}

static void
_efl_ui_view_model_parent_data(Efl_Ui_View_Model *child, Efl_Ui_View_Model_Data *ppd)
{
   Efl_Ui_View_Model_Data *cpd;

   cpd = efl_data_scope_get(child, EFL_UI_VIEW_MODEL_CLASS);
   cpd->parent = ppd;
   ppd->rows = eina_list_append(ppd->rows, child);
}

static Efl_Ui_View_Model *
_efl_ui_view_model_child_lookup(Efl_Ui_View_Model_Data *pd, Efl_Object *parent, Efl_Model *view)
{
   EFL_COMPOSITE_LOOKUP_RETURN(co, parent, view, "_efl.ui.view_model");

   co = efl_add(EFL_UI_VIEW_MODEL_CLASS, parent,
                efl_ui_view_model_set(efl_added, view),
                _efl_ui_view_model_parent_data(efl_added, pd));
   if (!co) return NULL;
   /* A remembered child comes back with a reference of its own, so a new one
    * does too: every caller unrefs it once done. */
   efl_ref(co);

   EFL_COMPOSITE_REMEMBER_RETURN(co, view);
}

static void
_efl_ui_view_model_child_added(void *data, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;
   Efl_Model_Children_Event nevt = { 0 };
   Efl_Ui_View_Model_Data *pd = data;
   Efl_Ui_View_Model *co;

   if (pd->propagating.child_added) return ;
   if (!pd->children_bind) return;
   if (!ev->child) return;

   pd->propagating.child_added = EINA_TRUE;

   // Our strategy is to rebuild a new Child_Add and cancel the current one.
   efl_event_callback_stop(event->object);

   co = _efl_ui_view_model_child_lookup(pd, event->object, ev->child);
   if (!co)
     {
        pd->propagating.child_added = EINA_FALSE;
        return;
     }

   nevt.index = ev->index;
   nevt.child = co;

   efl_event_callback_call(event->object, EFL_MODEL_EVENT_CHILD_ADDED, &nevt);
   efl_unref(co);

   pd->propagating.child_added = EINA_FALSE;
}

static void
_efl_ui_view_model_child_removed(void *data, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;
   Efl_Model_Children_Event nevt = { 0 };
   Efl_Ui_View_Model_Data *pd = data;
   Efl_Ui_View_Model *co;

   if (pd->propagating.child_removed) return ;
   if (!pd->children_bind) return;
   if (!ev->child) return;

   pd->propagating.child_removed = EINA_TRUE;

   // Our strategy is to rebuild a new Child_Add and cancel the current one.
   efl_event_callback_stop(event->object);

   co = _efl_ui_view_model_child_lookup(pd, event->object, ev->child);
   if (!co)
     {
        pd->propagating.child_removed = EINA_FALSE;
        return;
     }

   nevt.index = ev->index;
   nevt.child = co;

   efl_event_callback_call(event->object, EFL_MODEL_EVENT_CHILD_REMOVED, &nevt);

   // The object is being destroyed, there is no point in us keeping the ViewModel proxy alive.
   efl_unref(co);
   efl_del(co);

   pd->propagating.child_removed = EINA_FALSE;
}

/* The rows built for children that a batch removes are deleted, as those a
 * child,removed came for are: the composite left them without an index. */
static void
_efl_ui_view_model_children_changed(void *data, const Efl_Event *event)
{
   Efl_Ui_View_Model_Data *pd = data;
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int i, count = EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step);
   Eina_List *gone = NULL;
   Eina_List *l;
   Efl_Object *row;

   for (i = 0; i < count; i++)
     {
        if (step[i].removed && !step[i].moved.len) break;
     }
   if ((i == count) || !pd->children_bind) return;

   EINA_LIST_FOREACH(pd->rows, l, row)
     {
        if ((efl_parent_get(row) == event->object) &&
            (efl_composite_model_index_get(row) == EFL_MODEL_INDEX_GONE))
          gone = eina_list_append(gone, row);
     }
   // (a row that goes takes itself out of the list)
   EINA_LIST_FREE(gone, row)
     efl_del(row);
}

EFL_CALLBACKS_ARRAY_DEFINE(efl_ui_view_model_intercept,
                           { EFL_MODEL_EVENT_PROPERTIES_CHANGED, _efl_ui_view_model_property_changed },
                           { EFL_MODEL_EVENT_CHILD_ADDED, _efl_ui_view_model_child_added },
                           { EFL_MODEL_EVENT_CHILD_REMOVED, _efl_ui_view_model_child_removed })

static Efl_Object *
_efl_ui_view_model_efl_object_constructor(Eo *obj, Efl_Ui_View_Model_Data *pd)
{
   obj = efl_constructor(efl_super(obj, EFL_UI_VIEW_MODEL_CLASS));

   pd->children_bind = EINA_TRUE;
   pd->bound = eina_hash_stringshared_new(_bind_free);
   pd->logics = eina_hash_stringshared_new(_logic_free);
   pd->deduplication = eina_hash_stringshared_new(_ref_free);
   pd->texts = eina_hash_stringshared_new(_text_free);

   // Before anything that forwards our events, which are added at BEFORE: they must only hear them expanded.
   efl_event_callback_array_priority_add(obj, efl_ui_view_model_intercept(), EFL_CALLBACK_PRIORITY_BEFORE - 1, pd);
   // SHRT_MIN: the rows that left are gone before anyone is told
   efl_event_callback_priority_add(obj, EFL_MODEL_EVENT_CHILDREN_CHANGED, SHRT_MIN,
                                   _efl_ui_view_model_children_changed, pd);

   return obj;
}

static void
_efl_ui_view_model_efl_object_invalidate(Eo *obj, Efl_Ui_View_Model_Data *pd)
{
   if (pd->source)
     {
        efl_event_callback_del(pd->source, EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                               _efl_ui_view_model_source_changed, obj);
        pd->source = NULL;
     }

   efl_invalidate(efl_super(obj, EFL_UI_VIEW_MODEL_CLASS));
}

static void
_efl_ui_view_model_efl_object_destructor(Eo *obj, Efl_Ui_View_Model_Data *pd)
{
   Efl_Object *row;

   efl_event_callback_array_del(obj, efl_ui_view_model_intercept(), pd);

   if (pd->parent) pd->parent->rows = eina_list_remove(pd->parent->rows, obj);
   // The rows still alive must not reach a view that is gone.
   EINA_LIST_FREE(pd->rows, row)
     {
        Efl_Ui_View_Model_Data *rpd = efl_data_scope_get(row, EFL_UI_VIEW_MODEL_CLASS);

        rpd->parent = NULL;
     }
   // The requests are owned by their futures, which the object cancels itself.
   pd->sets = eina_list_free(pd->sets);

   eina_hash_free(pd->bound);
   pd->bound = NULL;

   eina_hash_free(pd->logics);
   pd->logics = NULL;

   eina_hash_free(pd->texts);
   pd->texts = NULL;

   eina_hash_free(pd->deduplication);
   pd->deduplication = NULL;

   efl_destructor(efl_super(obj, EFL_UI_VIEW_MODEL_CLASS));
}

static Efl_Ui_View_Model_Logic *
_efl_ui_view_model_property_logic_lookup(Efl_Ui_View_Model_Data *pd, Eina_Stringshare *property)
{
   Efl_Ui_View_Model_Logic *logic;

   if (!pd) return NULL;
   logic = eina_hash_find(pd->logics, property);
   if (!logic) return _efl_ui_view_model_property_logic_lookup(pd->parent, property);
   return logic;
}

static Eina_Value
_efl_ui_view_model_set_then(Eo *o, void *data, const Eina_Value v)
{
   Efl_Ui_View_Model_Set *set = data;

   // A set that went through is a change, unless the callback announced it.
   if (!set->raised)
     {
        Efl_Ui_View_Model_Data *pd = efl_data_scope_get(o, EFL_UI_VIEW_MODEL_CLASS);

        pd->announcing_set = EINA_TRUE;
        efl_model_properties_changed(o, set->property);
        pd->announcing_set = EINA_FALSE;
     }
   return v;
}

static void
_efl_ui_view_model_set_free(Efl_Ui_View_Model_Data *pd, Efl_Ui_View_Model_Set *set)
{
   pd->sets = eina_list_remove(pd->sets, set);
   eina_stringshare_del(set->property);
   free(set);
}

static void
_efl_ui_view_model_set_clean(Eo *o, void *data, const Eina_Future *dead_future EINA_UNUSED)
{
   _efl_ui_view_model_set_free(efl_data_scope_get(o, EFL_UI_VIEW_MODEL_CLASS), data);
}

static Eina_Future *
_efl_ui_view_model_efl_model_property_set(Eo *obj, Efl_Ui_View_Model_Data *pd,
                                       const char *property, Eina_Value *value)
{
   Efl_Ui_View_Model_Logic *logic;
   Eina_Stringshare *prop;
   Eina_Future *f;

   prop = eina_stringshare_add(property);
   logic = _efl_ui_view_model_property_logic_lookup(pd, prop);
   if (logic)
     /* The callback owns the value it is given (@move); the caller of
        property_set keeps its own, so the callback gets a copy. */
     {
        // Watched from before the callback runs, which may announce the change itself.
        Efl_Ui_View_Model_Set *set = calloc(1, sizeof (Efl_Ui_View_Model_Set));

        if (set)
          {
             set->property = eina_stringshare_ref(prop);
             pd->sets = eina_list_append(pd->sets, set);
          }
        f = logic->set.fct(logic->set.data, obj, prop, value ? eina_value_dup(value) : NULL);
        if (set && f)
          f = efl_future_then(obj, f,
                              .success = _efl_ui_view_model_set_then,
                              .free = _efl_ui_view_model_set_clean,
                              .data = set);
        else if (set)
          _efl_ui_view_model_set_free(pd, set);
     }
   else
     {
        if (eina_hash_find(pd->texts, prop))
          f = efl_loop_future_rejected(obj, EFL_MODEL_ERROR_READ_ONLY);
        else
          f = efl_model_property_set(efl_super(obj, EFL_UI_VIEW_MODEL_CLASS), property, value);
     }

   eina_stringshare_del(prop);
   return f;
}

static Eina_Value *
_efl_ui_view_model_text_generate(const Eo *obj,
                              Eina_Strbuf *out,
                              Eina_Stringshare *pattern,
                              Eina_Bool stop_on_error)
{
   Eina_Stringshare *st;
   Eina_Stringshare *sp;
   int lookup;

   for (lookup = _lookup_next_token(pattern, &st, &sp);
        lookup;
        pattern += lookup, lookup = _lookup_next_token(pattern, &st, &sp))
     {
        Eina_Value *request;
        char *sr;

        eina_strbuf_append(out, st);

        if (!sp) continue;

        request = efl_model_property_get(obj, sp);
        if (!request)
          {
             if (stop_on_error)
               return eina_value_error_new(EFL_MODEL_ERROR_NOT_SUPPORTED);
             eina_strbuf_append(out, "Unknown property");
             continue;
          }
        if (eina_value_type_get(request) == EINA_VALUE_TYPE_ERROR && stop_on_error)
          return request;

        sr = eina_value_to_string(request);
        eina_strbuf_append(out, sr);

        free(sr);
        eina_value_free(request);
     }

   return eina_value_string_new(eina_strbuf_string_get(out));
}

static Eina_Value *
_efl_ui_view_model_text_property_get(const Eo *obj, Efl_Ui_View_Model_Data *pd, Eina_Stringshare *prop)
{
   Efl_Ui_View_Model_Text *lookup;
   Eina_Strbuf *buf;
   Eina_Value *r;
   Eina_Error err = 0;

   if (!pd) return NULL;
   lookup = eina_hash_find(pd->texts, prop);
   // Lookup for property definition in the parent, but property value will be fetched on
   // the child object doing the request.
   if (!lookup) return _efl_ui_view_model_text_property_get(obj, pd->parent, prop);

   buf = eina_strbuf_new();

   r = _efl_ui_view_model_text_generate(obj, buf,
                                     lookup->definition,
                                     !!(lookup->on_error || lookup->not_ready));
   if (eina_value_type_get(r) != EINA_VALUE_TYPE_ERROR)
     goto done;
   if (eina_value_error_get(r, &err) && err == EAGAIN && lookup->not_ready)
     {
        eina_strbuf_reset(buf);
        eina_value_free(r);

        r = _efl_ui_view_model_text_generate(obj, buf, lookup->not_ready, !!lookup->on_error);
        if (eina_value_type_get(r) != EINA_VALUE_TYPE_ERROR)
          goto done;
     }
   if (lookup->on_error)
     {
        eina_strbuf_reset(buf);
        eina_value_free(r);

        r = _efl_ui_view_model_text_generate(obj, buf, lookup->on_error, 0);
     }

 done:
   eina_strbuf_free(buf);

   return r;
}

static Eina_Value *
_efl_ui_view_model_efl_model_property_get(const Eo *obj, Efl_Ui_View_Model_Data *pd,
                                       const char *property)
{
   Efl_Ui_View_Model_Logic *logic;
   Eina_Stringshare *prop;
   Eina_Value *r;

   prop = eina_stringshare_add(property);
   logic = _efl_ui_view_model_property_logic_lookup(pd, prop);
   if (logic)
     r = logic->get.fct(logic->get.data, obj, prop);
   else
     {
        r = _efl_ui_view_model_text_property_get(obj, pd, prop);
        if (!r) r = efl_model_property_get(efl_super(obj, EFL_UI_VIEW_MODEL_CLASS), property);
     }

   eina_stringshare_del(prop);
   return r;
}

static Eina_Iterator *
_efl_ui_view_model_efl_model_properties_get(const Eo *obj, Efl_Ui_View_Model_Data *pd)
{
   EFL_COMPOSITE_MODEL_PROPERTIES_SUPER(props, obj, EFL_UI_VIEW_MODEL_CLASS,
                                        eina_hash_iterator_key_new(pd->deduplication));

   return props;
}

typedef struct _Efl_Ui_View_Model_Slice_Request Efl_Ui_View_Model_Slice_Request;
struct _Efl_Ui_View_Model_Slice_Request
{
   Efl_Ui_View_Model_Data *pd;
   unsigned int start;
};

static Eina_Value
_efl_ui_view_model_slice_then(Eo *o, void *data, const Eina_Value v)
{
   Efl_Ui_View_Model_Slice_Request *req = data;
   Eo *target;
   Eina_Value r = EINA_VALUE_EMPTY;
   unsigned int i, len;

   eina_value_array_setup(&r, EINA_VALUE_TYPE_OBJECT, 4);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, target)
     {
        Eo *composite;

        composite = _efl_ui_view_model_child_lookup(req->pd, o, target);
        eina_value_array_append(&r, composite);
        efl_unref(composite);
     }

   return r;
}

static void
_efl_ui_view_model_slice_clean(Eo *o EINA_UNUSED, void *data, const Eina_Future *dead_future EINA_UNUSED)
{
   free(data);
}

static Eina_Future *
_efl_ui_view_model_efl_model_children_slice_get(Eo *obj, Efl_Ui_View_Model_Data *pd,
                                             unsigned int start, unsigned int count)
{
   Efl_Ui_View_Model_Slice_Request *req;
   Eina_Future *f;

   f = efl_model_children_slice_get(efl_super(obj, EFL_UI_VIEW_MODEL_CLASS), start, count);

   req = malloc(sizeof (Efl_Ui_View_Model_Slice_Request));
   if (!req)
     {
        eina_future_cancel(f);
        return efl_loop_future_rejected(obj, ENOMEM);
     }

   req->pd = pd;
   req->start = start;

   return efl_future_then(obj, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                          .success = _efl_ui_view_model_slice_then,
                          .free = _efl_ui_view_model_slice_clean,
                          .data = req);
}

#include "efl_ui_view_model.eo.c"
