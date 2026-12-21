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
   int count;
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

#include "dummy_ctor_options.eo.c"
