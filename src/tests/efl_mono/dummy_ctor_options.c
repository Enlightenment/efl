/*
 * Copyright 2026 by its authors. See AUTHORS.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */
#include "libefl_mono_native_test.h"

typedef struct _Dummy_Ctor_Options_Data
{
   Eina_Stringshare *first;
   Eina_Stringshare *second;
   double y;
   int count;
   int x;
} Dummy_Ctor_Options_Data;

EOLIAN static void
_dummy_ctor_options_count_set(Eo *obj EINA_UNUSED, Dummy_Ctor_Options_Data *pd, int value)
{
   pd->count = value;
}

EOLIAN static int
_dummy_ctor_options_count_get(const Eo *obj EINA_UNUSED, Dummy_Ctor_Options_Data *pd)
{
   return pd->count;
}

EOLIAN static void
_dummy_ctor_options_pair_set(Eo *obj EINA_UNUSED, Dummy_Ctor_Options_Data *pd, int x, double y)
{
   pd->x = x;
   pd->y = y;
}

EOLIAN static void
_dummy_ctor_options_pair_get(const Eo *obj EINA_UNUSED, Dummy_Ctor_Options_Data *pd, int *x, double *y)
{
   *x = pd->x;
   *y = pd->y;
}

EOLIAN static void
_dummy_ctor_options_names_set(Eo *obj EINA_UNUSED, Dummy_Ctor_Options_Data *pd, const char *first, const char *second)
{
   eina_stringshare_replace(&pd->first, first);
   eina_stringshare_replace(&pd->second, second);
}

EOLIAN static void
_dummy_ctor_options_names_get(const Eo *obj EINA_UNUSED, Dummy_Ctor_Options_Data *pd, const char **first, const char **second)
{
   *first = pd->first;
   *second = pd->second;
}

EOLIAN static void
_dummy_ctor_options_efl_object_destructor(Eo *obj, Dummy_Ctor_Options_Data *pd)
{
   eina_stringshare_del(pd->first);
   eina_stringshare_del(pd->second);
   efl_destructor(efl_super(obj, DUMMY_CTOR_OPTIONS_CLASS));
}

#include "dummy_ctor_options.eo.c"
