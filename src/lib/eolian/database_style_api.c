#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>
#include "eolian_database.h"

EOLIAN_API const Eolian_Documentation *
eolian_style_documentation_get(const Eolian_Style *style)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(style, NULL);
   return style->doc;
}
