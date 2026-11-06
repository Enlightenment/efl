#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>
#include "eolian_database.h"

void
database_event_del(Eolian_Event *event)
{
   if (!event) return;
   eina_stringshare_del(event->base.file);
   eina_stringshare_del(event->base.name);
   {
      Eina_Stringshare *name;
      EINA_LIST_FREE(event->notify_names, name) eina_stringshare_del(name);
      eina_list_free(event->notified);
   }
   database_type_del(event->type);
   database_doc_del(event->doc);
   free(event);
}
