#ifndef EFL_CXX_EFL_UI_HH
#define EFL_CXX_EFL_UI_HH
#if defined(ELEMENTARY_H) || defined(ELM_WIDGET_H) || defined(_EFL_UI_H)
#error "Do not include Elm C API headers before including Efl_Ui.hh"
#endif

/* This header does not opt into the beta API on the caller's behalf:
   eolian_cxx guards a beta class whole, so what a caller sees here follows
   what they asked for. Define EFL_BETA_API_SUPPORT before including this
   header to get the beta classes. */
#ifndef ELM_INTERNAL_API_ARGESFSDFEFC
#define ELM_INTERNAL_API_ARGESFSDFEFC
#endif

#include <Efl.hh>
#include <Ecore.hh>
/* Before the C headers below: Evas.hh refuses to follow its own. */
#include <Evas.hh>

extern "C" {
// Some Elm_* classes are built and require the old header.
#include "Elementary.h"
#include "Efl_Ui.h"
}

#include <Edje.hh>
#include "Elementary.eo.hh"

#endif
