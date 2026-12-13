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
#include <Evas.hh>

#ifdef EFL_BETA_API_SUPPORT
# error "this test must be built without EFL_BETA_API_SUPPORT"
#endif

int main()
{
   Evas *e;
   int ret = 1;

   evas_init();
   e = evas_new();
   {
      efl::canvas::Textblock tb(efl_add_ref(EFL_CANVAS_TEXTBLOCK_CLASS, e));
      Eina_Position2D pos;

      tb.position_set(Eina_Position2D{10, 20});
      pos = tb.position_get();
      if ((pos.x == 10) && (pos.y == 20)) ret = 0;
   }
   evas_free(e);
   evas_shutdown();
   return ret;
}
