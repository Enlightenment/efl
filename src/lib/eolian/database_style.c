#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>
#include "eolian_database.h"

void
database_style_del(Eolian_Style *style)
{
   if (!style) return;
   eina_stringshare_del(style->base.file);
   eina_stringshare_del(style->base.name);
   database_doc_del(style->doc);
   free(style);
}
