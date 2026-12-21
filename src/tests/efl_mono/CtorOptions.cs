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
using System;
using System.Linq;

// A class that does not name its constructor calls the one of its base
// class with no argument.
class CtorOptionsWithImplicitBase : Dummy.CtorOptions
{
    public CtorOptionsWithImplicitBase()
    {
    }

    private CtorOptionsWithImplicitBase(ConstructingHandle ch) : base(ch)
    {
    }
}

namespace TestSuite {

/// <summary>The generated constructors of a class whose options are all optional.
/// </summary>
class TestCtorOptions
{
    public static void a_class_with_only_optional_options_needs_no_parent()
    {
        var obj = new Dummy.CtorOptions();
        Test.AssertEquals(0, obj.Count);
        obj.Dispose();
    }

    public static void a_subclass_can_use_the_implicit_base()
    {
        var obj = new CtorOptionsWithImplicitBase();
        Test.AssertEquals(0, obj.Count);
        obj.Dispose();
    }

    public static void an_option_can_be_given_after_the_parent()
    {
        var parent = new Dummy.CtorOptions();
        var obj = new Dummy.CtorOptions(parent, count: 3);
        Test.AssertEquals(3, obj.Count);
        Test.AssertEquals(parent.NativeHandle, obj.Parent.NativeHandle);
        parent.Dispose();
    }

    public static void the_values_of_an_option_are_given_together()
    {
        var obj = new Dummy.CtorOptions(null, pairX: 3, pairY: 0.5);
        var (x, y) = obj.Pair;
        Test.AssertEquals(3, x);
        Test.AssertEquals(0.5, y);
        obj.Dispose();
    }

    public static void a_partial_option_is_refused()
    {
        Test.AssertRaises<ArgumentException>(() => new Dummy.CtorOptions(null, pairX: 3));
        Test.AssertRaises<ArgumentException>(() => new Dummy.CtorOptions(null, pairY: 0.5));
    }

    public static void the_refusal_names_the_option_and_its_values()
    {
        string message = null;
        try
        {
            new Dummy.CtorOptions(null, pairX: 3);
        }
        catch (ArgumentException e)
        {
            message = e.Message;
        }
        Test.AssertNotNull(message);
        Test.Assert(message.Contains("pair", StringComparison.Ordinal), message);
        Test.Assert(message.Contains("pairX", StringComparison.Ordinal), message);
        Test.Assert(message.Contains("pairY", StringComparison.Ordinal), message);
        Test.Assert(message.Contains("together", StringComparison.Ordinal), message);
    }

    public static void a_refused_option_leaves_no_child_in_the_parent()
    {
        var parent = new Dummy.CtorOptions();
        int before = parent.NewChildrenIterator().Count();

        for (int i = 0; i < 20; i++)
        {
            Test.AssertRaises<ArgumentException>(() => new Dummy.CtorOptions(parent, count: 1, pairX: 3));
        }
        Test.AssertEquals(before, parent.NewChildrenIterator().Count());

        var obj = new Dummy.CtorOptions(parent, pairX: 3, pairY: 0.5);
        Test.AssertEquals(before + 1, parent.NewChildrenIterator().Count());
        obj.Dispose();
        parent.Dispose();
    }

    public static void a_whole_option_goes_with_the_others()
    {
        var obj = new Dummy.CtorOptions(null, count: 4, pairX: 1, pairY: 2.0);
        Test.AssertEquals(4, obj.Count);
        obj.Dispose();
    }

    public static void a_missing_reference_value_is_null()
    {
        // only the values that cannot be null have to come together
        var obj = new Dummy.CtorOptions(null, namesSecond: "b");
        var (first, second) = obj.Names;
        Test.AssertNull(first);
        Test.AssertEquals("b", second);
        obj.Dispose();
    }
}

}
