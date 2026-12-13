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
#ifndef EOLIAN_CXX_TYPE_FUNCTION_DECLARATION_HH
#define EOLIAN_CXX_TYPE_FUNCTION_DECLARATION_HH

#include "grammar/generator.hpp"
#include "grammar/klass_def.hpp"

#include "grammar/string.hpp"
#include "grammar/indentation.hpp"
#include "grammar/list.hpp"
#include "grammar/alternative.hpp"
#include "grammar/type.hpp"
#include "grammar/parameter.hpp"
#include "grammar/keyword.hpp"
#include "grammar/converting_argument.hpp"
#include "grammar/eps.hpp"

namespace efl { namespace eolian { namespace grammar {

/** This generates the caller struct for function pointers. */
struct type_function_declaration_generator {
   type_function_declaration_generator() {}

   template <typename OutputIterator, typename Context>
   bool generate(OutputIterator sink, attributes::function_def const& f, Context const& ctx) const
   {
      std::string guard = f.c_name + "_defined";

      if (!as_generator("#ifndef " << string << "\n" <<
                        "#define " << string << "\n")
          .generate(sink, std::make_tuple(guard, guard), add_upper_case_context(ctx)))
        return false;

      /* The C typedef this wraps is declared under the beta macro when the
       * callback is beta, so the wrapper cannot be named without it either. */
      if (f.is_beta
          && !as_generator("#ifdef EFL_BETA_API_SUPPORT\n")
               .generate(sink, attributes::unused, ctx))
        return false;

      // efl::eolian::function_wrapper<T, F>
      if (!as_generator("namespace efl { namespace eolian {\n")
          .generate(sink, attributes::unused, add_lower_case_context(ctx)))
      return false;

      if (!as_generator(
             "template <typename F>\n"
             "struct function_wrapper<" << string << ", F, struct " << string << "__function_tag> {\n"
             << scope_tab << "function_wrapper(F cxx_func) : _cxx_func(cxx_func) {}\n"
             ).generate(sink, std::make_tuple(f.c_name, f.c_name), ctx))
        return false;

      if (!as_generator(
             scope_tab << "void *data_to_c() { return static_cast<void *>(this); }\n"
             << scope_tab << string << " func_to_c() const { return &caller; }\n"
             << scope_tab << "Eina_Free_Cb free_to_c() const { return &deleter; }\n"
             << "private:\n"
             << scope_tab << "F _cxx_func;\n"
             << scope_tab << "static void deleter(void *data) {\n"
             << scope_tab << scope_tab << "delete static_cast<function_wrapper<" << string << ", F, ::efl::eolian::" << string << "__function_tag>*>(data);\n"
             << scope_tab << "}\n"
             ).generate(sink, std::make_tuple(f.c_name, f.c_name, f.c_name), ctx))
        return false;

      std::vector<std::string> c_args;
      for (auto itr : f.parameters)
        {
           std::string arg;
           if (!as_generator(grammar::c_type << " " << string).generate(std::back_inserter(arg), std::make_tuple(itr, itr.param_name), ctx))
             return false;
           c_args.push_back(arg);
        }
      if (!as_generator(
             scope_tab << "static " << string << " caller(void *__eolian_cxx_data"
             << *(", " << string) << ") {\n"
             << scope_tab << scope_tab << "auto __eolian_cxx_fw = static_cast<function_wrapper<"
             << string << ", F, ::efl::eolian::" << string << "__function_tag>*>(__eolian_cxx_data);\n"
             ).generate(sink, std::make_tuple(f.return_type.c_type, c_args, f.c_name, f.c_name), ctx))
        return false;

      /* Each C argument reaches the callable converted as a getter result is:
       * an object is a wrapper holding a reference of its own, a string a
       * string. Both are temporaries, so a callable takes them by value or by
       * const reference.
       *
       * A strbuf is not converted: the callable writes to it and the text has
       * to reach C's buffer, so it is wrapped in a named local. An argument
       * with no conversion back to C (out, inout, an owned strbuf) is refused
       * by a static_assert. The locals of the caller carry a prefix no
       * parameter name can take.
       */
      {
         std::string call = "__eolian_cxx_fw->_cxx_func(";
         bool first = true;
         for (auto const& param : f.parameters)
           {
              if ((param.direction == attributes::parameter_direction::out)
                  || (param.direction == attributes::parameter_direction::inout))
                {
                   if (!as_generator(scope_tab << scope_tab
                                     << "static_assert(sizeof(F) == 0,\n"
                                     << scope_tab << scope_tab << scope_tab
                                     << "\"this callback has an out or inout parameter, which the C++ binding does not map; \"\n"
                                     << scope_tab << scope_tab << scope_tab
                                     << "\"it cannot be used from C++\");\n")
                       .generate(sink, attributes::unused, ctx))
                     return false;
                }

              std::string arg;
              if (param.type.c_type == "Eina_Strbuf *")
                {
                   if (param.type.has_own
                       && !as_generator(scope_tab << scope_tab
                                        << "static_assert(sizeof(F) == 0,\n"
                                        << scope_tab << scope_tab << scope_tab
                                        << "\"this callback takes a strbuf it owns, which the C++ binding does not map; \"\n"
                                        << scope_tab << scope_tab << scope_tab
                                        << "\"it cannot be used from C++\");\n")
                            .generate(sink, attributes::unused, ctx))
                     return false;
                   arg = "__strbuf_" + param.param_name;
                   if (!as_generator(scope_tab << scope_tab << "::efl::eina::strbuf_wrapper " << string << "(" << string << ");\n")
                       .generate(sink, std::make_tuple(arg, param.param_name), ctx))
                     return false;
                }
              else if (!as_generator(" ::efl::eolian::convert_to_return< ::efl::eolian::return_traits<"
                                     << type << ">::type>(" << string << ")")
                       .generate(std::back_inserter(arg), std::make_tuple(param.type, param.param_name), ctx))
                return false;
              call += (first ? "" : ", ") + arg;
              first = false;
           }
         call += ");\n";
         if (f.return_type != attributes::void_
             && !as_generator(scope_tab << scope_tab << "auto __return_value =\n")
                  .generate(sink, attributes::unused, ctx))
           return false;
         if (!as_generator(scope_tab << scope_tab << string).generate(sink, call, ctx))
           return false;
      }

      /* convert_to_c<c_type, cxx_type[, own]>, as the argument converter. */
      if (f.return_type != attributes::void_)
        {
           attributes::qualifier_def qualifier
             = f.return_type.original_type.visit(attributes::get_qualifier_visitor{});

           if (!as_generator(scope_tab << scope_tab << "return ::efl::eolian::convert_to_c<"
                             << c_type << ", " << type
                             << ((qualifier & attributes::qualifier_info::is_own) ? ", true" : "")
                             << ">(__return_value);\n")
               .generate(sink, std::make_tuple(f.return_type, f.return_type), ctx))
             return false;
        }

      if (!as_generator(scope_tab << "}\n").generate(sink, attributes::unused, ctx))
        return false;

      /* No callback at all: nullptr gives the C function NULL for the data,
       * the function and the free function. The wrapper carries no state, so
       * the one instance every "new" of it hands out lives in static storage
       * and is never freed: the opening statement that news a wrapper for each
       * callback parameter then costs nothing and cannot leak. */
      if (!as_generator(
             "};\n"
             "template <>\n"
             "struct function_wrapper<" << string << ", std::nullptr_t, struct " << string << "__function_tag> {\n"
             << scope_tab << "function_wrapper(std::nullptr_t) {}\n"
             << scope_tab << "static void *operator new(std::size_t) { alignas(function_wrapper) static unsigned char none[sizeof(function_wrapper)]; return none; }\n"
             << scope_tab << "static void operator delete(void *) {}\n"
             << scope_tab << "void *data_to_c() { return nullptr; }\n"
             << scope_tab << string << " func_to_c() const { return nullptr; }\n"
             << scope_tab << "Eina_Free_Cb free_to_c() const { return nullptr; }\n"
             ).generate(sink, std::make_tuple(f.c_name, f.c_name, f.c_name), ctx))
        return false;

      if (!as_generator("};\n"
                        "} }\n")
          .generate(sink, attributes::unused, ctx))
        return false;

      if (f.is_beta
          && !as_generator("#endif /* EFL_BETA_API_SUPPORT */\n")
               .generate(sink, attributes::unused, ctx))
        return false;

      if (!as_generator("#endif\n\n")
          .generate(sink, attributes::unused, ctx))
        return false;

      return true;
   }
};

template <>
struct is_eager_generator<type_function_declaration_generator> : std::true_type {};
template <>
struct is_generator<type_function_declaration_generator> : std::true_type {};
namespace type_traits {
template <>
struct attributes_needed<type_function_declaration_generator> : std::integral_constant<int, 1> {};
}

struct type_function_declaration_terminal
{
  type_function_declaration_generator operator()() const
  {
    return type_function_declaration_generator{};
  }
} const type_function_declaration = {};

} } }

#endif
