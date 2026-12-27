#ifndef _EFL_INTERNAL_H
#define _EFL_INTERNAL_H

/* The interfaces the efl library builds for the rest of EFL and does not
 * install: see priv_eo_files in interfaces/meson.build. Only code inside the
 * tree can include this. */

#include <Efl.h>

#if defined ( __cplusplus )
extern "C" {
#endif

/* Efl.h leaves EAPI empty on its way out, and the first declaration of a
 * function is what decides whether it is exported. */
#ifdef EAPI
# undef EAPI
#endif
#ifdef EWAPI
# undef EWAPI
#endif
#ifdef EOAPI
# undef EOAPI
#endif

#ifdef _WIN32
# ifdef EFL_BUILD
#  ifdef DLL_EXPORT
#   define EAPI __declspec(dllexport)
#  else
#   define EAPI
#  endif
# else
#  define EAPI __declspec(dllimport)
# endif
# define EAPI_WEAK
#else
# ifdef __GNUC__
#  if __GNUC__ >= 4
#   define EAPI __attribute__ ((visibility("default")))
#   define EAPI_WEAK __attribute__ ((weak))
#  else
#   define EAPI
#   define EAPI_WEAK
#  endif
# else
#  define EAPI
#  define EAPI_WEAK
# endif
#endif

#define EWAPI EAPI EAPI_WEAK
#define EOAPI EAPI EAPI_WEAK

#include "interfaces/efl_control.eo.h"
#include "interfaces/efl_ui_container_selectable.eo.h"

/* How a model builds its EFL_MODEL_EVENT_CHILDREN_CHANGED events, exported
 * for the models of the other EFL libraries. A zeroed structure is ready to
 * use: append each change as it is made, then raise them as one batch. */
typedef struct _Efl_Model_Children_Changes Efl_Model_Children_Changes;
struct _Efl_Model_Children_Changes
{
   Eina_Inarray *steps;          /* Efl_Model_Children_Step, not raised yet */
   unsigned int  run_start;      /* the first step after the last reorder */
   unsigned int  count;          /* the children the raised steps describe */
   /* Set while an event is raised, and by a model that has more to tell of
    * the same change around it. A model that can be asked to change checks
    * it and puts the request off until it is clear again. */
   Eina_Bool     dispatching : 1;
   Eina_Bool     raising : 1;    /* _efl_model_children_changes_raise is running */
   /* Set by a model whose count is the one of its events: raising them also
    * raises EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED when they change it. */
   Eina_Bool     owns_count : 1;
   Eina_Bool     count_known : 1; /* a count event was raised for this model */
};

/* `removed` children left at `index` and `added` took their place, index
 * being in the children as they are after what was appended before. The
 * steps are kept canonical whatever the order they are appended in. */
EAPI Eina_Bool _efl_model_children_changes_splice(Efl_Model_Children_Changes *changes,
                                                  unsigned int index,
                                                  unsigned int removed,
                                                  unsigned int added);
/* The `count` children from `index` on changed order: the one that was at
 * index + i is now at moved[i]. EINA_FALSE if `moved` is not a permutation of
 * those indices. The step appended leaves out those that stay at either end,
 * and there is none if they all do. */
EAPI Eina_Bool _efl_model_children_changes_reorder(Efl_Model_Children_Changes *changes,
                                                   unsigned int index,
                                                   const unsigned int *moved,
                                                   unsigned int count);
/* Appends every step of a batch another model raised: what a model showing the
 * same children at the same indices tells its own listeners. */
EAPI void _efl_model_children_changes_append(Efl_Model_Children_Changes *changes,
                                             const Eina_Slice *steps);
/* The children there are once what was appended is raised. */
EAPI unsigned int _efl_model_children_changes_count(const Efl_Model_Children_Changes *changes);
/* Raises what was appended, if anything, on `model`. Splices that undo each
 * other are still a batch, with no step: what was told with child,added and
 * child,removed for them is then accounted for. Called from a listener of
 * that event, it leaves what was appended for the call going on, which raises
 * it as the next event once every listener has had this one. EINA_TRUE if the
 * listeners are told of a batch, by this call or by the one going on. */
EAPI Eina_Bool _efl_model_children_changes_raise(Efl_Model_Children_Changes *changes,
                                                 Eo *model);
/* Forgets what was appended. */
EAPI void _efl_model_children_changes_clear(Efl_Model_Children_Changes *changes);

/* EINA_TRUE if a count event follows this batch: there is none where as many
 * children came as left, and what a later one means is then not told by it. */
static inline Eina_Bool
_efl_model_children_steps_count_changed(const Eina_Slice *steps)
{
   const Efl_Model_Children_Step *step = (const Efl_Model_Children_Step *) steps->mem;
   unsigned int i, removed = 0, added = 0;

   for (i = 0; i < EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step); i++)
     {
        removed += step[i].removed;
        added += step[i].added;
     }

   return removed != added;
}

#if defined ( __cplusplus )
}
#endif

#undef EAPI
#define EAPI

#endif
