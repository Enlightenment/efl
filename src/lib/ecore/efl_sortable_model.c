#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Efl_Core.h>

#include "ecore_internal.h"

/* An interface has no implementation of its own, but its generated code has
 * to be compiled by somebody: the class it describes is defined there, and
 * the API functions are weak symbols that resolve to nothing without it --
 * which is a null call through the vtable rather than a link error. */
#include "efl_sortable_model.eo.c"
