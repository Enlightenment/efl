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

/* The D-Bus model tree from C#.
 *
 * The seven model classes are generated for this binding. Everything below
 * the object is reached as a child rather than constructed, and says what it
 * is by name, since the C handles are of no use from here.
 *
 * Like the low-level eldbus tests next door, this talks to the session bus.
 */
#if !WIN32

using System;
using System.Collections.Generic;
using System.Threading.Tasks;

using static EldbusTestUtil;

namespace TestSuite
{

class TestEldbusModel
{
    private static Eldbus.ObjectModel FreedesktopObject(Efl.Loop loop)
    {
        /* The bus is said by description and the object by name and path. A
           session bus has no address, so that one is left null; and the
           beta 'connection' that hands over an already-open Eldbus_Connection
           is optional, so the model opens its own. */
        return new Eldbus.ObjectModel(loop,
                                      bus: DBusBus,
                                      path: DBusPath,
                                      connectType: Eldbus.ConnectionType.Session,
                                      connectAddress: null,
                                      connectPriv: false);
    }

    public static void object_model_named_by_string()
    {
        var root = FreedesktopObject(Efl.App.AppMain);

        Test.AssertNotNull(root);
        Test.AssertEquals(DBusBus, root.Bus);
        Test.AssertEquals(DBusPath, root.Path);
        Test.AssertEquals(Eldbus.ConnectionType.Session, root.ModelType);
        Test.AssertEquals(false, root.Private);

        root.Dispose();
    }

    /* A model that has to go and ask -- introspect an object, list an
       interface -- reports no children at all until the answer arrives, and
       says so by emitting children,count,changed. Asking for the slice before
       that gets an empty one, which is what the C test waits on too. */
    private static async Task<Eina.Value> ChildrenAsync(Efl.IModel model)
    {
        if (model.ChildrenCount == 0)
        {
            var counted = new TaskCompletionSource<bool>();
            EventHandler handler = null;

            handler = (object sender, EventArgs e) =>
            {
                model.ChildrenCountChanged -= handler;
                counted.TrySetResult(true);
            };
            model.ChildrenCountChanged += handler;

            await counted.Task.ConfigureAwait(false);
        }

        return await model.GetChildrenSliceAsync(0, model.ChildrenCount).ConfigureAwait(false);
    }

    private static async Task WalkTheTreeAsync(Efl.Loop loop)
    {
        Eina.Value interfaces = null;
        Eina.Value members = null;

        try
        {
            var root = FreedesktopObject(loop);

            /* the children of an object are the interfaces it implements; they
               live as long as the value that carries them */
            interfaces = await ChildrenAsync(root).ConfigureAwait(false);

            Eldbus.ProxyModel named = null;
            for (int i = 0; i < interfaces.Count(); i++)
            {
                var proxy = interfaces[i] as Eldbus.ProxyModel;

                Test.AssertNotNull(proxy);
                Test.AssertNotNull(proxy.InterfaceName);
                if (proxy.InterfaceName == DBusInterface)
                {
                    named = proxy;
                }
            }
            Test.AssertNotNull(named, "the bus does not implement " + DBusInterface);

            /* and one level further down the children are methods and signals,
               each of which names the interface member it stands for */
            members = await ChildrenAsync(named).ConfigureAwait(false);

            Eldbus.MethodModel getId = null;
            for (int i = 0; i < members.Count(); i++)
            {
                var member = members[i] as Eldbus.ArgumentsModel;

                Test.AssertNotNull(member);
                Test.AssertNotNull(member.MemberName);
                /* every bus has this one, and it is a method rather than a signal */
                if (member.MemberName == "GetId")
                {
                    getId = member as Eldbus.MethodModel;
                }
            }
            Test.AssertNotNull(getId, "no GetId method below " + DBusInterface);

            /* Calling it. call returns a future, so C# gets an awaitable that
               carries the outcome, a failed call included. GetId takes
               nothing and answers with the bus's id. */
            using (Eina.Value reply = await getId.CallAsync().ConfigureAwait(false))
            {
                Test.AssertNotNull(reply);
                Test.AssertEquals(Eina.ValueType.Array, reply.GetValueType());
                Test.AssertEquals(1, reply.Count());
            }

            root.Dispose();
        }
        finally
        {
            if (members != null)
            {
                members.Dispose();
            }
            if (interfaces != null)
            {
                interfaces.Dispose();
            }
            loop.End();
        }
    }

    public static void walk_the_tree_by_name()
    {
        Efl.Loop loop = Efl.App.AppMain;
        Task task = WalkTheTreeAsync(loop);

        /* the loop is only worth entering if the walk is still going: a
           failure before the first await has already called loop.End(), and
           Begin() would then sit there until the suite times out */
        if (!task.IsCompleted)
        {
            loop.Begin();
        }

        task.Wait();
    }
}

}

#endif
