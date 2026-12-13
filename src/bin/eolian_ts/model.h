#ifndef EOLIAN_TS_MODEL_H
#define EOLIAN_TS_MODEL_H

#include <Eina.h>
#include <Eolian.h>

// The model of the unified widget API as the TypeScript binding sees it:
// one element per widget class, with the properties and events that map
// onto TypeScript types. Everything the generators emit comes from here.

typedef enum
{
   ET_BOOL,
   ET_NUMBER,
   ET_STRING,
   ET_ENUM,
   ET_SIZE2D,
   ET_POS2D,
   ET_RECT,
   ET_STRUCT,
   ET_OBJECT
} Et_Kind;

typedef enum
{
   ET_CONTAINER_NONE,
   ET_CONTAINER_PACK,
   ET_CONTAINER_CONTENT
} Et_Container;

typedef struct _Et_Type Et_Type;

typedef struct
{
   const char *name;
   Et_Type *type;
} Et_Field;

struct _Et_Type
{
   Et_Kind kind;
   const char *c_type;
   const Eolian_Typedecl *decl; // enum/struct
   Eina_List *fields;     // Et_Field*, ET_STRUCT only
   Eina_List *enum_names; // lowercase field names, ET_ENUM only
};

typedef struct _Et_Event Et_Event;

typedef struct
{
   int id;
   const char *key;
   const char *eo_name;
   const Eolian_Function *func;
   const Eolian_Class *declared_by;
   Eina_List *values; // Et_Type*
   Eina_Bool can_set, can_get;
   Eina_Bool construct_only; // construct-only in at least one class
   const Et_Event *controlled;
} Et_Prop;

struct _Et_Event
{
   int id;
   const char *key;
   const char *eo_name;
   const Eolian_Event *ev;
   const Eolian_Class *declared_by;
   Et_Type *payload; // NULL = void
};

typedef struct
{
   int id;
   const char *tag;
   const Eolian_Class *klass;
   Eina_Hash *props;          // key -> Et_Prop*
   Eina_Hash *events;         // key -> Et_Event*
   Eina_Hash *construct_only; // prop key -> (void*)1, from the constructors of every class in its API
   Et_Container container;
   Eina_Bool text;
   Eina_List *parts; // const char*
} Et_Class;

typedef struct
{
   Eina_List *classes, *props, *events; // sorted by id
   Eina_List *report; // char*, "<Class>.<member>: <reason>"
   char gen_hash[17];
} Et_Model;

// NULL path = no overlay; NULL return = invalid overlay, message via EINA_LOG_ERR
Et_Model *et_model_build(const Eolian_State *state, const char *controlled_path);
const Et_Class *et_model_class_by_tag(const Et_Model *m, const char *tag);
void et_model_free(Et_Model *m);

#endif
