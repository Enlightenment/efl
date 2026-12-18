/*
 * Copyright 2019 by its authors. See AUTHORS.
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

#ifdef HAVE_CONFIG_H
# include "config.h"
# include "elementary_config.h"
#endif

#include <Efl_Ui.hh>
/* Efl.Filter_Model comes through Ecore, not the Efl_Ui umbrella. */
#include <Ecore.hh>

#include <iostream>

/* Efl_Ui.hh alone carries what converting a widget to a canvas object needs. */
efl::canvas::Object
widget_as_canvas_object(efl::ui::Button const& button)
{
   return button;
}

/* A callback that answers with a future: the filter of Efl.Filter_Model.
 *
 * The generated function_wrapper lives in a class template, so nothing
 * compiles its caller until somebody takes func_to_c(), which is what a call
 * to filter_set does. Taking it here keeps the conversion from
 * eina::future<T> to the Eina_Future* the C side wants, which releases the
 * handle, from going missing unnoticed.
 */
namespace {

__attribute__((unused)) void future_callback_wrapper_instantiates()
{
   auto filter = [] ( ::efl::Filter_Model, ::efl::Model)
     { return ::efl::eina::future<bool>{}; };
   ::efl::eolian::function_wrapper< ::Efl_Filter_Model_Filter_Func, decltype(filter),
     struct ::efl::eolian::Efl_Filter_Model_Filter_Func__function_tag> filter_wrapper(filter);
   (void) filter_wrapper.func_to_c();
}

} // namespace

/* A filter returns the text to insert, or nothing to reject it. Efl.Text_Filter_Cb
 * is the first callback of the text widget that gives a string back: it is only
 * compiled once something is added with it.
 */
__attribute__((unused)) void text_filter_compiles(efl::ui::Textbox const& textbox)
{
   textbox.input_filter_add([] (efl::Text_Interactive, efl::eina::string_view text)
                            { return text; });
}
