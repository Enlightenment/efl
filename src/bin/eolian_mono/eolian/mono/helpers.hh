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
#ifndef EOLIAN_MONO_HELPERS_HH
#define EOLIAN_MONO_HELPERS_HH

#include <algorithm>
#include <cstdlib>
#include <map>
#include <set>
#include <string>
#include <type_traits>
#include <utility>

#include "grammar/klass_def.hpp"
#include "blacklist.hh"
#include "generation_contexts.hh"
#include "name_helpers.hh"

namespace eolian_mono {

namespace helpers {

/* General helpers, not related directly with generating strings (those go in the name_helpers.hh). */

namespace attributes = efl::eolian::grammar::attributes;

inline bool need_struct_conversion(attributes::regular_type_def const* regular)
{
   return regular && regular->is_struct() && !blacklist::is_struct_blacklisted(*regular);
}

/* Whether this generation run marks nullable values.
 *
 * Not every generator runs under a context carrying options_context -- the
 * part accessors, for one -- so ask whether the tag is there before reaching
 * for it, and answer no when it is not. */
template <typename Context>
inline bool want_nullable_impl(Context const& context, std::true_type)
{
   return efl::eolian::grammar::context_find_tag<options_context>(context).want_nullable;
}

template <typename Context>
inline bool want_nullable_impl(Context const&, std::false_type)
{
   return false;
}

template <typename Context>
inline bool want_nullable(Context const& context)
{
   return want_nullable_impl(context,
     std::integral_constant<bool,
       efl::eolian::grammar::tag_check<options_context, typename std::decay<Context>::type>::value>{});
}

/* Whether this renders as a C# value type.
 *
 * Only reference types take the `?` suffix that @nullable maps to. Putting it
 * on a value type would mean Nullable<T>, which is a different type with a
 * different marshalling: that is what @optional already does.
 *
 * Written as "not a value type" rather than "is a reference type" on purpose.
 * The error directions are not symmetric: a `?` that should not be there makes
 * the API accept a null it will ignore, while a missing one on something that
 * really can be null is a NullReferenceException in the caller. So anything
 * unrecognised is treated as a reference type.
 */
inline bool is_csharp_value_type(attributes::type_def const& type)
{
   static const std::set<std::string> primitives =
     { "byte", "ubyte", "char", "short", "ushort", "int", "uint", "long", "ulong"
     , "llong", "ullong", "int8", "int16", "int32", "int64"
     , "uint8", "uint16", "uint32", "uint64", "float", "double", "bool"
     , "size", "ssize", "ptrdiff", "intptr", "uintptr", "void_ptr", "void"
     , "Eina.Error", "Eina.Rect", "Eina.Size2D", "Eina.Position2D"
     /* An opaque struct in C that the binding maps to the Eina.ValueType
      * enum. */
     , "Eina.Value_Type", "Value_Type"
     /* Eolian builtins that land on C# structs: binbuf and strbuf are
      * classes, so they are not here. */
     , "slice", "rw_slice", "Eina.Slice", "Eina.Rw_Slice" };

   if (auto const* regular = efl::eina::get<attributes::regular_type_def>(&type.original_type))
     {
        // An opaque struct is generated as a C# struct too, a placeholder
        // holding the handle, so it is as much a value type as a full one.
        // Taken for a reference type, @nullable would become Nullable<T>, a
        // non-blittable generic that .NET refuses to marshal.
        if (regular->is_struct() || regular->is_struct_opaque() || regular->is_enum())
          return true;
        /* An alias is generated as a C# struct wrapping the type it aliases,
         * and every alias in the tree aliases a scalar. */
        if (regular->is_alias())
          return true;
        return primitives.find(regular->base_type) != primitives.end();
     }
   if (auto const* complex = efl::eina::get<attributes::complex_type_def>(&type.original_type))
     return primitives.find(complex->outer.base_type) != primitives.end();
   return false;
}

/* The `?` marking a value @nullable in the .eo, or nothing: when the run does
 * not emit nullable annotations, or when the type is a C# value type. */
template <typename Context>
inline std::string nullable_marker(Context const& context, bool is_nullable, attributes::type_def const& type)
{
   return (want_nullable(context) && is_nullable && !is_csharp_value_type(type)) ? "?" : "";
}

inline bool need_struct_conversion(attributes::parameter_def const& param, attributes::regular_type_def const* regular)
{
   if (param.direction == attributes::parameter_direction::in && param.type.has_own)
     return false;

   return need_struct_conversion(regular);
}

inline bool need_struct_conversion_in_return(attributes::type_def const& ret_type, attributes::parameter_direction const& direction)
{
   auto regular = efl::eina::get<attributes::regular_type_def>(&ret_type.original_type);

   if (!regular->is_struct())
     return false;

   if (regular->is_struct() && (direction == attributes::parameter_direction::out || direction == attributes::parameter_direction::unknown))
     return false;

   if (ret_type.has_own)
     return false;

   return true;
}

inline bool need_pointer_conversion(attributes::regular_type_def const* regular)
{
   if (!regular)
     return false;

   if (regular->is_enum()
       || (regular->is_struct() && name_helpers::type_full_eolian_name(*regular) != "Eina.Binbuf")
      )
     return true;

   std::set<std::string> const types {
     "bool", "char"
     , "byte" , "short" , "int" , "long" , "llong" , "int8" , "int16" , "int32" , "int64" , "ssize"
     , "ubyte", "ushort", "uint", "ulong", "ullong", "uint8", "uint16", "uint32", "uint64", "size"
     , "ptrdiff"
     , "float", "double"
   };
   if (types.find(regular->base_type) != types.end())
     return true;

   return false;
}

// While klass_def has immediate_inherits, we need a way to get all interfaces inherited by an interface
// either directly or through another interface.
std::set<attributes::klass_name, attributes::compare_klass_name_by_name> interface_inherits(attributes::klass_def const& cls)
{
   std::set<attributes::klass_name, attributes::compare_klass_name_by_name> inherits;

   std::function<void(attributes::klass_name const&)> inherit_algo =
       [&] (attributes::klass_name const& klass)
       {
          // TODO we could somehow cache klass_def instantiations
          attributes::klass_def c(get_klass(klass, cls.unit), cls.unit);
          for(auto&& inherit : c.immediate_inherits)
            {
               switch(inherit.type)
                 {
                 case attributes::class_type::mixin:
                 case attributes::class_type::interface_:
                   inherits.insert(inherit);
                   inherit_algo(inherit);
                   break;
                 case attributes::class_type::regular:
                 case attributes::class_type::abstract_:
                   inherit_algo(inherit);
                 default:
                   break;
                 }
            }
       };

   inherit_algo(get_klass_name(cls));


   return inherits;
}

// Returns the set of interfaces implemented by this type that haven't been implemented
// by a regular parent class.
template<typename Context>
std::set<attributes::klass_name, attributes::compare_klass_name_by_name> non_implemented_interfaces(attributes::klass_def const& cls, Context const& context)
{
   auto options = efl::eolian::grammar::context_find_tag<options_context>(context);
   std::set<attributes::klass_name, attributes::compare_klass_name_by_name> implemented_interfaces;
   std::set<attributes::klass_name, attributes::compare_klass_name_by_name> interfaces;

   std::function<void(attributes::klass_name const&, bool)> inherit_algo =
       [&] (attributes::klass_name const& klass, bool is_implemented)
       {
          // TODO we could somehow cache klass_def instantiations
          attributes::klass_def c(get_klass(klass, cls.unit), cls.unit);
          for(auto&& inherit : c.immediate_inherits)
            {
               if (inherit.is_beta && !options.want_beta)
                   continue;

               switch(inherit.type)
                 {
                 case attributes::class_type::mixin:
                 case attributes::class_type::interface_:
                   interfaces.insert(inherit);
                   if (is_implemented)
                     implemented_interfaces.insert(inherit);
                   inherit_algo(inherit, is_implemented);
                   break;
                 case attributes::class_type::abstract_:
                 case attributes::class_type::regular:
                   inherit_algo(inherit, true);
                 default:
                   break;
                 }
            }
       };

   inherit_algo(get_klass_name(cls), false);

   for (auto&& inherit : implemented_interfaces)
     interfaces.erase(inherit);


   return interfaces;
}


/*
 * Determines whether this class has any regular ancestor or not
 */
bool has_regular_ancestor(attributes::klass_def const& cls)
{
   auto inherits = cls.inherits;
   std::function<bool(attributes::klass_name const&)> is_regular =
       [&] (attributes::klass_name const& klass)
       {
          return klass.type == attributes::class_type::regular || klass.type == attributes::class_type::abstract_;
       };

   return std::any_of(inherits.begin(), inherits.end(), is_regular);
}

/*
 * Sugar for checking if a given class in in the inheritance tree
 */
bool inherits_from(attributes::klass_def const& cls, std::string const& name)
{
   return std::any_of(cls.inherits.begin(), cls.inherits.end(),
           [&](attributes::klass_name const& inherit)
           {
                return name_helpers::klass_full_concrete_or_interface_name(inherit) == name;
           });
}

/*
 * Gets all methods that this class should implement (i.e. that come from an unimplemented interface/mixin and the class itself)
 */
template<typename Context>
std::vector<attributes::function_def> get_all_implementable_methods(attributes::klass_def const& cls, Context const& context)
{
   bool want_beta = efl::eolian::grammar::context_find_tag<options_context>(context).want_beta;
   std::vector<attributes::function_def> ret;
   auto filter_beta = [&want_beta](attributes::function_def const& func) {
       if (!want_beta)
         return !func.is_beta;
       else
         return true;
   };

   std::copy_if(cls.functions.begin(), cls.functions.end(), std::back_inserter(ret), filter_beta);

   // Non implemented interfaces
   std::set<attributes::klass_name, attributes::compare_klass_name_by_name> implemented_interfaces;
   std::set<attributes::klass_name, attributes::compare_klass_name_by_name> interfaces;
   std::function<void(attributes::klass_name const&, bool)> inherit_algo =
       [&] (attributes::klass_name const &klass, bool is_implemented)
       {
           attributes::klass_def c(get_klass(klass, cls.unit), cls.unit);
           for (auto&& inherit: c.immediate_inherits)
             {
                switch(inherit.type)
                  {
                  case attributes::class_type::mixin:
                  case attributes::class_type::interface_:
                    interfaces.insert(inherit);
                    if (is_implemented)
                      implemented_interfaces.insert(inherit);
                    inherit_algo(inherit, is_implemented);
                    break;
                  case attributes::class_type::abstract_:
                  case attributes::class_type::regular:
                    inherit_algo(inherit, true);
                  default:
                    break;
                  }
             }
       };

   inherit_algo(attributes::get_klass_name(cls), false);

   for (auto&& inherit : implemented_interfaces)
     interfaces.erase(inherit);

    for (auto&& inherit : interfaces)
    {
        attributes::klass_def klass(get_klass(inherit, cls.unit), cls.unit);
        std::copy_if(klass.functions.cbegin(), klass.functions.cend(), std::back_inserter(ret), filter_beta);
    }

  return ret;
}

/*
 * Gets all properties that this class should implement (i.e. that come from an unimplemented interface/mixin and the class itself)
 */
template<typename Context>
std::vector<attributes::property_def> get_all_implementable_properties(attributes::klass_def const& cls, Context const& context)
{
   bool want_beta = efl::eolian::grammar::context_find_tag<options_context>(context).want_beta;
   std::vector<attributes::property_def> ret;
   auto filter_beta = [&want_beta](attributes::property_def const& prop) {
       if (!want_beta)
         return prop.getter && !prop.setter ? !prop.getter->is_beta
           : prop.getter && prop.setter ? !prop.getter->is_beta || !prop.setter->is_beta
           : true
           ;
       else
         return true;
   };

   std::copy_if(cls.properties.begin(), cls.properties.end(), std::back_inserter(ret), filter_beta);

   // Non implemented interfaces
   std::set<attributes::klass_name, attributes::compare_klass_name_by_name> implemented_interfaces;
   std::set<attributes::klass_name, attributes::compare_klass_name_by_name> interfaces;
   std::function<void(attributes::klass_name const&, bool)> inherit_algo =
       [&] (attributes::klass_name const &klass, bool is_implemented)
       {
           attributes::klass_def c(get_klass(klass, cls.unit), cls.unit);
           for (auto&& inherit: c.immediate_inherits)
             {
                switch(inherit.type)
                  {
                  case attributes::class_type::mixin:
                  case attributes::class_type::interface_:
                    interfaces.insert(inherit);
                    if (is_implemented)
                      implemented_interfaces.insert(inherit);
                    inherit_algo(inherit, is_implemented);
                    break;
                  case attributes::class_type::abstract_:
                  case attributes::class_type::regular:
                    inherit_algo(inherit, true);
                  default:
                    break;
                  }
             }
       };

   inherit_algo(attributes::get_klass_name(cls), false);

   for (auto&& inherit : implemented_interfaces)
     interfaces.erase(inherit);

    for (auto&& inherit : interfaces)
    {
        attributes::klass_def klass(get_klass(inherit, cls.unit), cls.unit);
        std::copy_if(klass.properties.cbegin(), klass.properties.cend(), std::back_inserter(ret), filter_beta);
    }

  return ret;
}

template<typename Klass>
inline bool is_managed_interface(Klass const& klass)
{
    return klass.type == attributes::class_type::interface_
           || klass.type == attributes::class_type::mixin;
}


/*
 * The event names that cannot be spelled bare.
 *
 * An event's managed name must be a function of the event's name and nothing
 * else -- Efl.Ui.Combobox and Efl.Ui.Menu both raising `closed` have to call it
 * the same thing, or nobody can predict either from the .eo. So the question is
 * asked once, of the whole API: does this name collide with a member anywhere?
 * If it does, every event of that name takes the suffix; if not, none do.
 *
 * The collision is not always where the event is declared. Efl.Loop_Fd declares
 * a `read` event and has no `read` member, while Efl.Io.File extends it and
 * implements Efl.Io.Reader.read as a method -- naming the event from Loop_Fd
 * alone gives `Read` to both and the method then hides the event, leaving an
 * Efl.Io.File unable to subscribe to it at all. So each class is examined for
 * what it exposes, events and members together, and the answers are unioned.
 *
 * Built once from the whole unit, which eolian_mono parses in full beforehand.
 */
inline std::set<std::string>& colliding_event_names()
{
   static std::set<std::string> names;
   return names;
}

inline void compute_colliding_event_names(Eolian_Unit const* unit)
{
   auto full_name = [] (std::vector<std::string> const& ns, std::string const& name)
     {
        std::string out;
        for (auto&& n : ns)
          {
             out += n + ".";
          }
        return out + name;
     };

   // One klass_def per class, and no more: what a class exposes is its own
   // members plus those of everything it inherits, and rebuilding the closure
   // per class would be quadratic for no reason.
   std::map<std::string, std::set<std::string>> own_members, own_events;
   std::map<std::string, std::vector<std::string>> ancestors;

   Eina_Iterator *it = ::eolian_unit_classes_get(unit);
   Eolian_Class const *raw;

   EINA_ITERATOR_FOREACH(it, raw)
     {
        attributes::klass_def cls(raw, unit);
        std::string const me = full_name(cls.namespaces, cls.eolian_name);

        auto& members = own_members[me];
        for (auto&& f : cls.functions)
          members.insert(name_helpers::managed_method_name(f));
        for (auto&& p : cls.properties)
          members.insert(name_helpers::property_managed_name(p));

        auto& events = own_events[me];
        for (auto&& e : cls.events)
          events.insert(name_helpers::managed_event_name(e.name));

        auto& mine = ancestors[me];
        for (auto&& a : cls.inherits)
          mine.push_back(full_name(a.namespaces, a.eolian_name));
     }
   ::eina_iterator_free(it);

   for (auto&& entry : ancestors)
     {
        std::set<std::string> members = own_members[entry.first];
        std::set<std::string> events  = own_events[entry.first];

        for (auto&& a : entry.second)
          {
             auto m = own_members.find(a);
             if (m != own_members.end())
               {
                  members.insert(m->second.begin(), m->second.end());
               }
             auto e = own_events.find(a);
             if (e != own_events.end())
               {
                  events.insert(e->second.begin(), e->second.end());
               }
          }

        // Anything this class exposes both ways cannot be spelled bare.
        for (auto&& e : events)
          {
             if (members.count(e))
               {
                  colliding_event_names().insert(e);
               }
          }
     }

   // Members of Efl.Eo.EoWrapper, which every generated class derives from and
   // which no .eo file mentions. Efl.Object's `del` event collides with
   // EoWrapper.Del(), the C# counterpart of efl_del.
   static char const* const wrapper_members[] =
     { "Del", "Dispose", "Equals", "FinishInstantiation", "GetHashCode"
     , "GetKeyValue", "IsGeneratedBindingClass", "NativeClass", "NativeHandle"
     , "SetKeyValue", "ToString" };
   for (auto&& n : wrapper_members)
     {
        for (auto&& entry : own_events)
          {
             if (entry.second.count(n))
               {
                  colliding_event_names().insert(n);
                  break;
               }
          }
     }
}

/*
 * The managed name of an event, disambiguated only where it has to be.
 *
 * C# will not let a type declare an event and something else under one name,
 * and EFL classes do it: Efl.Loop has a `quit` event beside a Quit method. The
 * suffix goes only on names that collide somewhere in the API, which keeps an
 * event's name a function of the event rather than of the class that happened
 * to raise it. See colliding_event_names. A bool property that collides yields
 * instead, see name_helpers::compute_event_colliding_bool_properties.
 */
inline std::string managed_event_name(std::string const& event_name)
{
   std::string const bare = name_helpers::managed_event_name(event_name);

   return colliding_event_names().count(bare)
     ? bare + name_helpers::event_disambiguator()
     : bare;
}

inline std::string managed_event_name(attributes::event_def const& evt)
{
   return managed_event_name(evt.name);
}

/*
 * Gets all methods that this class should register (i.e. that comes from it and non-public interface methods
 * that this class is the first one implementing)
 */
template<typename Context>
std::vector<attributes::function_def> get_all_registerable_methods(attributes::klass_def const& cls, Context const& context)
{
   std::vector<attributes::function_def> ret;

   auto implementable_methods = get_all_implementable_methods(cls, context);

   std::copy_if(implementable_methods.cbegin(), implementable_methods.cend(), std::back_inserter(ret)
                , [&cls](attributes::function_def const & func) {

                    if (cls == func.klass)
                      return true;

                    if (is_managed_interface(func.klass) && func.is_static)
                      return true;

                    if (!is_managed_interface(func.klass) || func.scope != attributes::member_scope::scope_public)
                      return true;
                    return false;
               });

   return ret;
}

bool is_function_registerable (attributes::function_def func, attributes::klass_def const& cls)
{
  if (cls == func.klass)
    return true;

  if (is_managed_interface(func.klass) && func.is_static)
    return true;

  if (!is_managed_interface(func.klass) || func.scope != attributes::member_scope::scope_public)
    return true;
  return false;
}

// /*
//  * Gets all methods that this class should register (i.e. that comes from it and non-public interface methods
//  * that this class is the first one implementing)
//  */
// template<typename Context>
// std::vector<attributes::property_def> get_all_registerable_properties(attributes::klass_def const& cls, Context const& context)
// {
//    std::vector<attributes::property_def> ret;

//    auto implementable_properties = get_all_implementable_properties(cls, context);

//    std::copy_if(implementable_properties.cbegin(), implementable_properties.cend(), std::back_inserter(ret)
//                 , [&cls](attributes::property_def const & property) {
//                   auto klass = property.getter ? property.getter->klass
//                     : property.setter->klass;
                  
//                     if (cls == klass)
//                       return true;

//                     if (is_managed_interface(klass) && ((property.getter && property.getter->is_static)
//                                                         || (property.setter && property.setter->is_static)))
//                       return true;

//                     if (!is_managed_interface(klass) || ((property.getter && property.getter->scope != attributes::member_scope::scope_public)
//                                                          || (property.setter && property.setter->scope != attributes::member_scope::scope_public)))
//                       return true;
//                     return false;
//                });

//    return ret;
// }

/*
 * Checks whether the given is unique going up the inheritance tree from leaf_klass
 */
inline bool is_unique_event(attributes::event_def const& evt
                         , attributes::klass_def const& leaf_klass)
{
  auto events = leaf_klass.get_all_events();
  int i = 1;
  return !std::any_of(events.cbegin(), events.cend(),
                         [&evt, &i](const attributes::event_def &other) {
                            return evt.name == other.name && i++ == 2;
                     });
}

// A constructor without @since comes first, as the oldest release. Eolian only
// lets MAJOR.MINOR through, so there is always a point to read the minor after.
inline std::pair<unsigned long, unsigned long> constructor_since_key(attributes::constructor_def const& ctr)
{
  if (ctr.since.empty())
    return {0, 0};
  char* minor = nullptr;
  unsigned long major = std::strtoul(ctr.since.c_str(), &minor, 10);
  return {major, std::strtoul(minor + 1, nullptr, 10)};
}

// The parameters of the generated C# constructors, in order: required ones
// first, then by @since release, and for the same release the class's own
// before the inherited ones. A parameter added later therefore never moves one
// that a program could already pass by position.
inline std::vector<attributes::constructor_def> reorder_constructors(std::vector<attributes::constructor_def> constructors)
{
  auto is_required = [](attributes::constructor_def const& ctr) { return !ctr.is_optional; };
  auto is_older = [](attributes::constructor_def const& lhs, attributes::constructor_def const& rhs)
                  {
                    return constructor_since_key(lhs) < constructor_since_key(rhs);
                  };
  auto is_object_parent = [](attributes::constructor_def const& ctr)
                          {
                            return (ctr.klass.namespaces.size() == 1
                                    && ctr.klass.namespaces[0] == "Efl"
                                    && ctr.klass.eolian_name == "Object"
                                    && ctr.name == "Efl.Object.parent");
                          };
  auto first_optional = std::stable_partition(constructors.begin(), constructors.end(), is_required);
  std::stable_sort(constructors.begin(), first_optional, is_older);
  std::stable_sort(first_optional, constructors.end(), is_older);
  constructors.erase (std::remove_if (constructors.begin(), constructors.end(), is_object_parent), constructors.end());
  return constructors;
}

} // namespace helpers

} // namespace eolian_mono

#endif
