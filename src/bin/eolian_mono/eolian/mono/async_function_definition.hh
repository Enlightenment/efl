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
#ifndef EOLIAN_MONO_ASYNC_FUNCTION_DEFINITION_HH
#define EOLIAN_MONO_ASYNC_FUNCTION_DEFINITION_HH

#include <set>
#include <string>

#include <Eina.hh>

#include "grammar/generator.hpp"
#include "grammar/klass_def.hpp"

#include "grammar/indentation.hpp"
#include "grammar/list.hpp"
#include "grammar/alternative.hpp"
#include "grammar/attribute_reorder.hpp"
#include "logging.hh"
#include "type.hh"
#include "name_helpers.hh"
#include "helpers.hh"
#include "function_helpers.hh"
#include "marshall_type.hh"
#include "parameter.hh"
#include "documentation.hh"
#include "using_decl.hh"
#include "generation_contexts.hh"
#include "blacklist.hh"
#include "documentation.hh"

namespace eolian_mono {

struct is_future
{
  typedef is_future visitor_type;
  typedef bool result_type;

  bool operator()(grammar::attributes::complex_type_def const& c) const
  {
     return c.outer.base_type == "future";
  }

  template<typename T>
  bool operator()(T const&) const
  {
     return false;
  }
};

/* Whether Eina.Value.Unwrap() turns a future's payload into the managed type
 * the signature would promise: a number, a string, an object, or an array or
 * list of objects.
 *
 * Anything else -- a struct such as Eina.Rect or Eina.Content, an Eina.Error,
 * a bool, an array of numbers, an untyped value -- has no unwrapped form that
 * matches its declared type, so awaiting it would throw. Those futures keep
 * Task<Eina.Value>.
 */
inline bool async_payload_unwraps(attributes::type_def const& payload)
{
   static const std::set<std::string> scalars =
     { "byte", "ubyte", "short", "ushort", "int", "uint", "long", "ulong"
     , "llong", "ullong", "int8", "int16", "int32", "int64"
     , "uint8", "uint16", "uint32", "uint64", "float", "double", "string" };

   if (auto const* regular = efl::eina::get<attributes::regular_type_def>(&payload.original_type))
     return !regular->is_alias() && (scalars.find(regular->base_type) != scalars.end());

   if (efl::eina::get<attributes::klass_name>(&payload.original_type))
     return true;

   if (auto const* list = efl::eina::get<attributes::complex_type_def>(&payload.original_type))
     return ((list->outer.base_type == "array") || (list->outer.base_type == "list"))
            && (list->subtypes.size() == 1)
            && efl::eina::get<attributes::klass_name>(&list->subtypes.front().original_type);

   return false;
}

/* The payload type of a future<T> return, rendered for C#, or an empty string
 * when the Async method keeps Task<Eina.Value>: an untyped payload, one that
 * cannot be unwrapped, or a method on the frozen list. */
template <typename Context>
inline std::string async_payload_type(attributes::function_def const& f, Context const& context)
{
   if (blacklist::is_async_untyped_frozen(f.c_name))
     return {};

   auto const* complex = efl::eina::get<attributes::complex_type_def>(&f.return_type.original_type);
   if (!complex || complex->outer.base_type != "future" || complex->subtypes.size() != 1)
     return {};

   attributes::type_def const& payload = complex->subtypes.front();
   if (!async_payload_unwraps(payload))
     return {};

   std::string rendered;
   if (!as_generator(eolian_mono::type(true)).generate(std::back_inserter(rendered), payload, context))
     return {};

   return rendered;
}

/* Task<T> when the payload type is known, Task<Eina.Value> otherwise. */
template <typename Context>
inline std::string async_payload_or_value(attributes::function_def const& f, Context const& context)
{
   std::string payload = async_payload_type(f, context);
   return payload.empty() ? std::string("Eina.Value") : payload;
}

/* The Efl.Eo.Globals helper that turns the future into the task, with its
 * template argument.
 *
 * An array or list of objects unwraps to a List<Efl.Object> whatever class
 * the .eo names, and that is not the IList<Efl.IModel> the signature promises:
 * those go through WrapObjectListAsync, which casts each element. */
template <typename Context>
inline std::string async_wrap_call(attributes::function_def const& f, Context const& context)
{
   std::string payload = async_payload_type(f, context);
   if (payload.empty())
     return "WrapAsync";

   auto const* complex = efl::eina::get<attributes::complex_type_def>(&f.return_type.original_type);
   attributes::type_def const& container = complex->subtypes.front();
   auto const* list = efl::eina::get<attributes::complex_type_def>(&container.original_type);
   if (list)
     {
        std::string element;
        if (!as_generator(eolian_mono::type(true)).generate(std::back_inserter(element),
                                                             list->subtypes.front(), context))
          return {};
        return "WrapObjectListAsync<" + element + ">";
     }

   return "WrapAsync<" + payload + ">";
}

struct async_function_declaration_generator
{
  template<typename OutputIterator, typename Context>
  bool generate(OutputIterator sink, attributes::function_def const& f, Context const& context) const
  {
    if (f.is_static)
      return true;
    if (blacklist::is_function_blacklisted(f, context))
      return true;
    if (!f.return_type.original_type.visit(is_future{}))
      return true;
    // C# interfaces can't have non-public members
    if(f.scope != attributes::member_scope::scope_public)
      return true;

    auto ref = documentation_generator::function_conversion (f, context);

    if (!as_generator(
            scope_tab(2) << "/// <summary>Async wrapper for <see cref=\"" << ref << "\" />.\n"
        ).generate(sink, attributes::unused, context))
      return false;

    if (!f.documentation.since.empty())
      if (!as_generator
          (scope_tab(2) << "/// <para>Since EFL " + f.documentation.since + ".</para>\n")
          .generate (sink, attributes::unused, context))
      return false;

    if (!as_generator(
            scope_tab(2) << "/// </summary>\n"
        ).generate(sink, attributes::unused, context))
      return false;

    // generate_parameter is not a proper as_generator-compatible generator, so we had to do an old fashioned loop
    for (auto&& param : f.parameters)
      if (!documentation(2).generate_parameter(sink, param, context))
        return false;

    if (!as_generator(
            scope_tab(2) << "/// <param name=\"token\">Token to notify the async operation of external request to cancel.</param>\n"
            << scope_tab(2) << "/// <returns>An async task wrapping the result of the operation.</returns>\n"
            << scope_tab(2) << "System.Threading.Tasks.Task<" << string << "> " << name_helpers::managed_async_method_name(f) << "(" << *(parameter << ", ") <<
                                    " System.Threading.CancellationToken token = default(System.Threading.CancellationToken));\n\n"
        ).generate(sink, std::make_tuple(async_payload_or_value(f, context), f.parameters), context))
      return false;

    return true;
  }
} const async_function_declaration {};

struct async_function_definition_generator
{
  async_function_definition_generator(bool do_super = false)
      : do_super(do_super)
  {}

  template <typename OutputIterator, typename Context>
  bool generate(OutputIterator sink, attributes::function_def const& f, Context const& context) const
  {
    EINA_CXX_DOM_LOG_DBG(eolian_mono::domain) << "async_function_definition_generator: " << f.c_name;

    if(do_super && f.is_static) // Static methods goes only on Concrete classes.
      return true;
    if(blacklist::is_function_blacklisted(f, context))
      return true;
    if(!f.return_type.original_type.visit(is_future{}))
      return true;

    auto parameter_forwarding = [](attributes::parameter_def const& param) {
        return direction_modifier(param) + " " + name_helpers::escape_keyword(param.param_name);
    };
    std::vector<std::string> param_forwarding;

    std::transform(f.parameters.begin(), f.parameters.end(), std::back_inserter(param_forwarding), parameter_forwarding);

    if (!as_generator(
            scope_tab(2) << "/// <summary>Async wrapper for <see cref=\"" << name_helpers::managed_method_name(f) << "\" />.\n"
        ).generate(sink, attributes::unused, context))
      return false;

    if (!f.documentation.since.empty())
      if (!as_generator
          (scope_tab(2) << "/// <para>Since EFL " + f.documentation.since + ".</para>\n")
          .generate (sink, attributes::unused, context))
      return false;

    if (!as_generator(
            scope_tab(2) << "/// </summary>\n"
        ).generate(sink, attributes::unused, context))
      return false;

    // generate_parameter is not a proper as_generator-compatible generator, so we had to do an old fashioned loop
    for (auto&& param : f.parameters)
      if (!documentation(1).generate_parameter(sink, param, context))
        return false;

    if(!as_generator(
            scope_tab(2) << "/// <param name=\"token\">Token to notify the async operation of external request to cancel.</param>\n"
            << scope_tab(2) << "/// <returns>An async task wrapping the result of the operation.</returns>\n"
            << scope_tab(2) << "public System.Threading.Tasks.Task<" << string << "> " << name_helpers::managed_async_method_name(f) << "(" << *(parameter << ", ") << " System.Threading.CancellationToken token = default(System.Threading.CancellationToken))\n"
            << scope_tab(2) << "{\n"
            << scope_tab(2) << scope_tab << "Eina.Future future = " << name_helpers::managed_method_name(f) << "(" << (string % ", ") << ");\n"
            << scope_tab(2) << scope_tab << "return Efl.Eo.Globals." << string << "(future, token);\n"
            << scope_tab(2) << "}\n\n"
        ).generate(sink, std::make_tuple(async_payload_or_value(f, context), f.parameters, param_forwarding,
                                         async_wrap_call(f, context)), context))
      return false;
    return true;
  }

  bool do_super;
};

struct async_function_definition_parameterized
{
  async_function_definition_generator operator()(bool do_super=false) const
  {
    return {do_super};
  }
} const async_function_definition;
async_function_definition_generator as_generator(async_function_definition_parameterized)
{
  return {};
}

}

namespace efl { namespace eolian { namespace grammar {

template <>
struct is_eager_generator< ::eolian_mono::async_function_declaration_generator> : std::true_type {};
template <>
struct is_generator< ::eolian_mono::async_function_declaration_generator> : std::true_type {};

template <>
struct is_eager_generator< ::eolian_mono::async_function_definition_generator> : std::true_type {};
template <>
struct is_generator< ::eolian_mono::async_function_definition_generator> : std::true_type {};
template <>
struct is_generator< ::eolian_mono::async_function_definition_parameterized> : std::true_type {};

namespace type_traits {
template <>
struct attributes_needed< ::eolian_mono::async_function_declaration_generator> : std::integral_constant<int, 1> {};

template <>
struct attributes_needed< ::eolian_mono::async_function_definition_generator> : std::integral_constant<int, 1> {};
template <>
struct attributes_needed< ::eolian_mono::async_function_definition_parameterized> : std::integral_constant<int, 1> {};
}

} } }

#endif
