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
}

}
