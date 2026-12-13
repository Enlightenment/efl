/* Fnptr.visit's callback is not @nullable: C calls it without checking, so
 * nullptr must be refused when the call is compiled. */
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <Eo.hh>

#define EOLIANCXXTEST_API
#define EOLIANCXXTEST_API_WEAK

#include <fnptr.eo.hh>
#include <fnptr.eo.impl.hh>

int f(nonamespace::Fnptr obj)
{
  return obj.visit(nullptr);
}
