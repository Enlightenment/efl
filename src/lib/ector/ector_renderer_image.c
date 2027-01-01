#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Eina.h>
#include <Ector.h>

#include "ector_private.h"

#define MY_CLASS ECTOR_RENDERER_IMAGE_MIXIN


static void
_ector_renderer_image_buffer_set(Eo *obj EINA_UNUSED,
                                 Ector_Renderer_Image_Data *pd,
                                 Ector_Buffer *buffer)
{
   // The renderer may be drawn by another thread once its node released it.
   efl_replace(&pd->buffer, buffer);
}

static void
_ector_renderer_image_efl_object_invalidate(Eo *obj, Ector_Renderer_Image_Data *pd)
{
   efl_replace(&pd->buffer, NULL);
   efl_invalidate(efl_super(obj, MY_CLASS));
}


#include "ector_renderer_image.eo.c"
