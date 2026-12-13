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

/* Built without EFL_BETA_API_SUPPORT: what an application that did not ask for
 * the beta API sees. Every class a header names must exist in that view, and
 * the methods of the stable ones must link, not only compile. */
#include <Efl.hh>
#include <Eina.hh>
#include <Eo.hh>
#include <Ecore.hh>

#ifdef EFL_BETA_API_SUPPORT
# error "this test must be built without EFL_BETA_API_SUPPORT"
#endif

int main()
{
   ecore_init();
   {
      efl::Loop loop(efl_ref(efl_main_loop_get()));

      efl::eina::future<void> pending = loop.timeout(3600.0);

      loop.iterate();
      pending.cancel();
   }
   ecore_shutdown();
   return 0;
}
