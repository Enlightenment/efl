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

#include <cstring>

#ifdef EFL_BETA_API_SUPPORT
# error "this test must be built without EFL_BETA_API_SUPPORT"
#endif

/* The Efl.Io family is stable: a buffer written then read back, and a copier
 * made on a loop and given a source and a destination. */
static int
io_round_trip(efl::Loop const &loop)
{
   static const unsigned char text[] = "stable io";
   unsigned char back[sizeof(text)] = { 0 };
   efl::io::Buffer buffer(efl::eo::instantiate);
   efl::io::Buffer sink(efl::eo::instantiate);
   efl::io::Copier copier(efl::eo::instantiate, loop);
   efl::eina::slice<unsigned char> to_write(text, sizeof(text));
   efl::eina::rw_slice<unsigned char> to_read(back, sizeof(back));
   Eina_Slice remaining = { 0, NULL };

   if (buffer.write(to_write, &remaining)) return 1;
   if (remaining.len) return 1;
   if (to_write.size() != sizeof(text)) return 1;

   if (buffer.read(to_read)) return 1;
   if (to_read.size() != sizeof(text)) return 1;
   if (memcmp(back, text, sizeof(text))) return 1;

   copier.source_set(buffer);
   copier.destination_set(sink);
   return 0;
}

int main()
{
   int failed;

   ecore_init();
   {
      efl::Loop loop(efl_ref(efl_main_loop_get()));

      efl::eina::future<void> pending = loop.timeout(3600.0);

      loop.iterate();
      pending.cancel();

      failed = io_round_trip(loop);
   }
   ecore_shutdown();
   return failed;
}
