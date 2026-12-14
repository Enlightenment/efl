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
using System;
using System.Reflection;

namespace TestSuite
{

/// <summary>What a .eo marks @nullable is what the generated C# says can be
/// null.</summary>
class TestNullable
{
    private static readonly NullabilityInfoContext Context = new NullabilityInfoContext();

    private static MethodInfo Method(string name)
    {
        return typeof(Dummy.INullableIface).GetMethod(name);
    }

    private static PropertyInfo Property(string name)
    {
        return typeof(Dummy.INullableIface).GetProperty(name);
    }

    public static void test_nullable_parameters_and_returns()
    {
        MethodInfo lookup = Method("Lookup");
        ParameterInfo[] parameters = lookup.GetParameters();

        Test.AssertEquals(NullabilityState.Nullable, Context.Create(parameters[0]).WriteState);
        Test.AssertEquals(NullabilityState.NotNull, Context.Create(parameters[1]).WriteState);
        Test.AssertEquals(NullabilityState.Nullable, Context.Create(lookup.ReturnParameter).ReadState);
    }

    public static void test_nullable_object_parameter()
    {
        ParameterInfo[] parameters = Method("TakeObject").GetParameters();

        Test.AssertEquals(NullabilityState.Nullable, Context.Create(parameters[0]).WriteState);
        Test.AssertEquals(NullabilityState.NotNull, Context.Create(parameters[1]).WriteState);
    }

    public static void test_nullable_struct_passed_by_reference_is_left_alone()
    {
        // A nullable struct would be Nullable<T>, which is not what a pointer
        // to a struct marshals as: the parameter stays the struct itself.
        ParameterInfo position = Method("TakeStruct").GetParameters()[0];

        Test.AssertEquals(typeof(Eina.Position2D).MakeByRefType(), position.ParameterType);
    }

#if EFL_BETA
    public static void test_nullable_opaque_struct_is_not_a_nullable_value()
    {
        // The pointer really can be null, and Nullable<T> of a struct is a
        // generic that .NET refuses to marshal, so the parameter stays the
        // placeholder struct the generator makes for the handle.
        ParameterInfo handle = Method("TakeOpaque").GetParameters()[0];

        Test.AssertEquals(typeof(Dummy.OpaqueHandle), handle.ParameterType);
    }
#endif

    public static void test_properties_follow_their_accessors()
    {
        NullabilityInfo plain = Context.Create(Property("Plain"));
        Test.AssertEquals(NullabilityState.NotNull, plain.ReadState);
        Test.AssertEquals(NullabilityState.NotNull, plain.WriteState);

        NullabilityInfo both = Context.Create(Property("BothNullable"));
        Test.AssertEquals(NullabilityState.Nullable, both.ReadState);
        Test.AssertEquals(NullabilityState.Nullable, both.WriteState);
    }

    public static void test_property_whose_getter_alone_is_nullable()
    {
        NullabilityInfo info = Context.Create(Property("NullableGetter"));

        Test.AssertEquals(NullabilityState.Nullable, info.ReadState);
        Test.AssertEquals(NullabilityState.NotNull, info.WriteState);
    }

    public static void test_property_whose_setter_alone_is_nullable()
    {
        NullabilityInfo info = Context.Create(Property("NullableSetter"));

        Test.AssertEquals(NullabilityState.NotNull, info.ReadState);
        Test.AssertEquals(NullabilityState.Nullable, info.WriteState);
    }

    public static void test_event_payload_is_nullable_when_the_event_says_so()
    {
        PropertyInfo maybe = typeof(Dummy.NullableIfaceMaybeChangedEventArgs).GetProperty("Arg");
        PropertyInfo sure = typeof(Dummy.NullableIfaceChangedEventArgs).GetProperty("Arg");

        Test.AssertEquals(NullabilityState.Nullable, Context.Create(maybe).ReadState);
        Test.AssertEquals(NullabilityState.NotNull, Context.Create(sure).ReadState);
    }

    public static void test_constructor_parent_is_nullable()
    {
        ConstructorInfo ctor = typeof(Dummy.TestObject).GetConstructor(new Type[] { typeof(Efl.Object) });
        ParameterInfo parent = ctor.GetParameters()[0];

        Test.AssertEquals(NullabilityState.Nullable, Context.Create(parent).WriteState);
    }
}

}
