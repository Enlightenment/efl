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
#include <Efl_Ui.hh>
#include <Edje.hh>
#include <Eio.hh>

#ifdef EFL_BETA_API_SUPPORT
# error "this test must be built without EFL_BETA_API_SUPPORT"
#endif

/* Reaching a widget needs a window and so a display. Taking the address of
 * a function is enough to make the linker resolve what it calls. */
static void
_layout_signal_emit(efl::ui::Layout &layout)
{
   layout.signal_emit("a", "b");
}

static void
_button_loop_iterate(efl::ui::Button &button)
{
   efl::Loop loop = button.loop_get();

   loop.iterate();
}

/* The download events of Efl.Ui.Image_Zoomable are stable since 1.23. They are
 * declared by Efl.Ui.Image now, and the C++ binding does not repeat the events
 * of a parent class in the child: they are reached through Efl.Ui.Image. */
static void
_image_zoomable_download(efl::ui::Image_Zoomable &zoomable)
{
   efl::ui::Image &image = zoomable;

   image.download_start_event_cb_add([] {});
   image.download_done_event_cb_add([] {});
   image.download_progress_event_cb_add(std::bind([] (Elm_Photocam_Progress) {}, std::placeholders::_2));
   image.download_error_event_cb_add(std::bind([] (Elm_Photocam_Error) {}, std::placeholders::_2));
   (void)efl::ui::Image::download_start_event::description();
}

int main()
{
   void (*volatile link_signal)(efl::ui::Layout &) = &_layout_signal_emit;
   void (*volatile link_loop)(efl::ui::Button &) = &_button_loop_iterate;
   void (*volatile link_download)(efl::ui::Image_Zoomable &) = &_image_zoomable_download;
   efl::ui::Button button;
   efl::ui::Win win;
   efl::canvas::Object object = button;

   (void)link_signal;
   (void)link_loop;
   (void)link_download;
   (void)win;
   (void)object;
   return 0;
}
