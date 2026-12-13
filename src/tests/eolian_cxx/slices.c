#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdlib.h>

#include <Eo.h>
#include <Ecore.h>

#define EOLIANCXXTEST_API
#define EOLIANCXXTEST_API_WEAK

#include "slices.eo.h"

#define MY_CLASS SLICES_CLASS

typedef struct
{
   Eina_Slice bytes;
} Slices_Data;

static Eo *
_slices_efl_object_constructor(Eo *obj, Slices_Data *pd EINA_UNUSED)
{
   return efl_constructor(efl_super(obj, MY_CLASS));
}

static unsigned int
_slices_sum(Eo *obj EINA_UNUSED, Slices_Data *pd EINA_UNUSED, Eina_Slice data)
{
   const unsigned char *p = data.mem;
   unsigned int total = 0;
   size_t i;

   for (i = 0; i < data.len; i++) total += p[i];
   return total;
}

static unsigned char
_slices_take(Eo *obj EINA_UNUSED, Slices_Data *pd EINA_UNUSED, Eina_Slice *data)
{
   const unsigned char *p = data->mem;

   if (!data->len) return 0;
   data->mem = p + 1;
   data->len--;
   return p[0];
}

static void
_slices_fill(Eo *obj EINA_UNUSED, Slices_Data *pd EINA_UNUSED, Eina_Rw_Slice *buf)
{
   unsigned char *p = buf->mem;
   size_t i;

   if (buf->len > 3) buf->len = 3;
   for (i = 0; i < buf->len; i++) p[i] = i + 1;
}

static void
_slices_bytes_set(Eo *obj EINA_UNUSED, Slices_Data *pd, const Eina_Slice bytes)
{
   pd->bytes = bytes;
}

static const Eina_Slice
_slices_bytes_get(const Eo *obj EINA_UNUSED, Slices_Data *pd)
{
   return pd->bytes;
}

#include "slices.eo.c"
