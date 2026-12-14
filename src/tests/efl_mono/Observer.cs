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

namespace TestSuite {

/// <summary>Efl.Observable and Efl.Observer.
///
/// Update carries an Eina.Value, so a C# class can implement Efl.IObserver and
/// be told of the changes to the keys it registered for.
/// </summary>
class TestObserver
{
    internal class Watcher : Efl.Object, Efl.IObserver
    {
        public int Updates { get; private set; }
        public string LastKey { get; private set; }
        public string LastPayload { get; private set; }

        public Watcher(Efl.Object parent = null) : base(parent) { }

        public void Update(Efl.Observable obs, string key, Eina.Value data)
        {
            Updates++;
            LastKey = key;
            LastPayload = null;

            if (data != null && data.GetValueType() == Eina.ValueType.String)
            {
                string s;
                data.Get(out s);
                LastPayload = s;
            }
        }
    }

    /// <summary>An update reaches every observer of that key and no other.</summary>
    public static void update_reaches_the_key_group()
    {
        var observable = new Efl.Observable(null);
        var one = new Watcher();
        var two = new Watcher();

        observable.AddObserver("theme", one);
        observable.AddObserver("theme", two);
        observable.AddObserver("locale", one);

        using (var payload = new Eina.Value(Eina.ValueType.String))
        {
            payload.Set("changed");
            observable.UpdateObservers("theme", payload);
        }

        Test.AssertEquals(1, one.Updates);
        Test.AssertEquals(1, two.Updates);
        Test.AssertEquals("theme", one.LastKey);
        Test.AssertEquals("changed", one.LastPayload);

        one.Dispose();
        two.Dispose();
        observable.Dispose();
    }

    /// <summary>A key nobody registered for reaches nobody, and removing takes
    /// an observer out of one group and leaves the others.</summary>
    public static void groups_are_independent()
    {
        var observable = new Efl.Observable(null);
        var one = new Watcher();
        var two = new Watcher();

        observable.AddObserver("theme", one);
        observable.AddObserver("theme", two);
        observable.AddObserver("locale", one);

        using (var payload = new Eina.Value(Eina.ValueType.String))
        {
            payload.Set("x");

            observable.UpdateObservers("nothing", payload);
            Test.AssertEquals(0, one.Updates);
            Test.AssertEquals(0, two.Updates);

            observable.UpdateObservers("locale", payload);
            Test.AssertEquals(1, one.Updates);
            Test.AssertEquals(0, two.Updates);

            observable.DelObserver("theme", one);
            observable.UpdateObservers("theme", payload);
            Test.AssertEquals(1, one.Updates);
            Test.AssertEquals(1, two.Updates);
        }

        one.Dispose();
        two.Dispose();
        observable.Dispose();
    }

    /// <summary>Keys lists the names that currently have observers.</summary>
    public static void keys_lists_the_groups()
    {
        var observable = new Efl.Observable(null);
        var one = new Watcher();

        observable.AddObserver("theme", one);
        observable.AddObserver("locale", one);

        var keys = new System.Collections.Generic.List<string>(observable.Keys);
        Test.AssertEquals(2, keys.Count);
        Test.Assert(keys.Contains("theme"));
        Test.Assert(keys.Contains("locale"));

        one.Dispose();
        observable.Dispose();
    }
}

}
