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

namespace TestSuite
{

/// <summary>An event keeps its bare name unless something else of the same
/// name takes it, and then only one of the two is renamed.</summary>
class TestEventNames
{
    public static void test_event_beside_a_bool_property_keeps_its_name()
    {
        Type lockable = typeof(Dummy.ILockable);

        Test.AssertNotNull(lockable.GetEvent("Locked"));
        Test.AssertNotNull(lockable.GetProperty("IsLocked"));
        Test.AssertNull(lockable.GetProperty("Locked"));
        Test.AssertNull(lockable.GetEvent("LockedEvent"));
    }

    public static void test_closer_event_and_property()
    {
        Type closer = typeof(Efl.Io.ICloser);

        Test.AssertNotNull(closer.GetEvent("Closed"));
        Test.AssertNotNull(closer.GetProperty("IsClosed"));
        Test.AssertNull(closer.GetEvent("ClosedEvent"));
    }

    public static void test_event_beside_a_method_takes_the_suffix()
    {
        Type lockable = typeof(Dummy.ILockable);

        Test.AssertNotNull(lockable.GetMethod("Release"));
        Test.AssertNotNull(lockable.GetEvent("ReleaseEvent"));
        Test.AssertNull(lockable.GetEvent("Release"));
    }

    public static void test_a_name_that_collides_anywhere_takes_the_suffix_everywhere()
    {
        Test.AssertNotNull(typeof(Dummy.IReleaser).GetEvent("ReleaseEvent"));
        Test.AssertNull(typeof(Dummy.IReleaser).GetEvent("Release"));
    }

    public static void test_event_without_a_collision_has_no_suffix()
    {
        Test.AssertNotNull(typeof(Dummy.ILockable).GetEvent("Acquired"));
    }

    public static void test_property_and_event_that_never_share_a_class_keep_their_names()
    {
        Test.AssertNotNull(typeof(Dummy.IEngager).GetProperty("Engaged"));
        Test.AssertNotNull(typeof(Dummy.IEngagement).GetEvent("Engaged"));
    }
}

}
