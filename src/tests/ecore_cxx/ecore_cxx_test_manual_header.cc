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
/* Ecore_Manual.hh comes first and alone here: it has to bring in all it
   names (efl::Loop among them) instead of counting on Ecore.hh to have
   included it already. Building this file is the test. */
#include <Ecore_Manual.hh>

Eina_Future_Scheduler* (*ecore_cxx_manual_header_scheduler)(::efl::Loop const&)
  = &efl::ecore::future_scheduler_get;
