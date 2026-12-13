#ifndef EFL_EFL_HH
#define EFL_EFL_HH

#define EFL_PART_PROTECTED

/* Efl.h is needed by the wrappers below. */
extern "C" {
#include "Efl.h"
}

#include "cxx/efl_part_impl.hh"

#include <Eo.hh>
#include <Efl.eo.hh>

namespace efl { namespace eo {

/* The efl::Class of a generated wrapper type, for the methods that take a
 * class: factory.item_class_set(efl::eo::class_of<efl::ui::Button>()).
 * A class is not an object and is not reference counted; the wrapper of one
 * holds the class itself. */
template <typename T>
::efl::Class class_of()
{
   return ::efl::Class(::efl::eo::borrow,
                       const_cast< ::Eo*>(reinterpret_cast< ::Eo const*>(T::_eo_class())));
}

} }

#endif
