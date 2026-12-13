#ifndef EVAS_HH
#define EVAS_HH

#if defined(_EVAS_H)
#error "Do not include Evas C API headers before including Evas.hh"
#endif

/* This header does not opt into the beta API on the caller's behalf:
   eolian_cxx guards a beta class whole, so what a caller sees here follows
   what they asked for. Define EFL_BETA_API_SUPPORT before including this
   header to get the beta classes. */

#include <Efl.hh>

extern "C" {
#include "Evas.h"
/* Evas.h reaches the Eo-level canvas API only under the beta macro; the stable
   half of it lives here. The generated wrappers below name those types
   whether or not beta is on, so this is where they have to come from. */
#include "Efl_Canvas.h"
}

#include "Evas.eo.hh"

#endif
