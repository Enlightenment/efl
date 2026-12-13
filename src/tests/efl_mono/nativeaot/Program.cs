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

// What survives NativeAOT.
//
// The rest of the C# suite runs on CoreCLR, where reflection and run-time code
// generation are always available. This one is published with PublishAot, so
// there is no JIT and the trimmer has already removed whatever nothing named.
// It touches one thing per marshalling path rather than testing behaviour:
// behaviour is the other suite's job, and every line here is here because it
// went through a marshaller or a callback that AOT could have refused.
//
// Keep it small enough to read, and add a case whenever a new marshalling
// shape appears in the generator.

using System;

public static class AotProbe
{
    private static int failures;

    private static void Step(string what, Action a)
    {
        try
        {
            a();
            Console.WriteLine($"  ok    {what}");
        }
        catch (Exception e)
        {
            failures++;
            Console.WriteLine($"  FAIL  {what}: {e}");
        }
    }

    public static int Main()
    {
        // Ui rather than the default: the window below needs elementary up,
        // and without it the first widget constructed takes the process down.
        Eina.Config.Init();
        Efl.All.Init(Efl.Csharp.Components.Ui);

        Efl.Canvas.Animation obj = null;

        Step("construct an Eo object (MarshalEoNoMove, in)",
             () => { obj = new Efl.Canvas.Animation(null); });

        Step("set a string property (StringKeepOwnershipMarshaler, in)",
             () => { obj.Name = "aot-probe"; });

        Step("get a string property (StringKeepOwnershipMarshaler, return)",
             () =>
             {
                 var n = obj.Name;
                 if (n != "aot-probe")
                 {
                     throw new Exception($"expected 'aot-probe', got '{n}'");
                 }
             });

        Step("get an Eo-typed property (MarshalEoNoMove, return)",
             () => { var p = obj.Parent; });

        // The one that used to fail. The main loop is wrapped from a native
        // handle, so its managed type is found by name, and with the type
        // trimmed away the binding handed back Efl.ObjectRealized and this cast
        // yielded null. ILLink.Descriptors.xml is what keeps the type.
        Step("resolve a wrapper type by name (ClassRegister)",
             () =>
             {
                 var raw = (object)Efl.App.AppMain;
                 // Efl.ObjectRealized is internal to the binding, so ask by name.
                 if (raw == null || raw.GetType().Name == "ObjectRealized")
                 {
                     throw new Exception($"Efl.App.AppMain wrapped as {raw?.GetType().FullName ?? "null"},"
                                         + " which means the type was not found by name");
                 }
             });

        Step("receive an event from C (reverse P/Invoke)",
             () =>
             {
                 Efl.Loop loop = Efl.App.AppMain;
                 bool ticked = false;
                 var timer = new Efl.LoopTimer(loop, 0.01);
                 timer.TimerTickEvent += (s, e) => { ticked = true; loop.End(); };
                 loop.Begin();
                 timer.Dispose();
                 if (!ticked)
                 {
                     throw new Exception("the timer's event never reached managed code");
                 }
             });

        Step("round-trip an Eina.Value (ValueMarshaler)",
             () =>
             {
                 using (var v = new Eina.Value(Eina.ValueType.String))
                 {
                     v.Set("hello");
                     v.Get(out string s);
                     if (s != "hello")
                     {
                         throw new Exception($"expected 'hello', got '{s}'");
                     }
                 }
             });

        Step("walk a string container (iterator, generic instantiation)",
             () =>
             {
                 var arr = new Eina.Array<string>();
                 arr.Push("a");
                 arr.Push("b");
                 int n = 0;
                 foreach (var s in arr)
                 {
                     n++;
                 }

                 if (n != 2)
                 {
                     throw new Exception($"expected 2 elements, walked {n}");
                 }
             });

        Step("unwrap a container Eina.Value (closed-set List<T>)",
             () =>
             {
                 using (var v = new Eina.Value(Eina.ValueType.Array, Eina.ValueType.Int32))
                 {
                     v.Append(11);
                     v.Append(22);
                     var l = v.Unwrap() as System.Collections.Generic.List<int>;
                     if (l == null || l.Count != 2 || l[0] != 11)
                     {
                         throw new Exception("Unwrap did not answer a List<int> of the right shape");
                     }
                 }
             });

        // The trimming trade-off, pinned rather than assumed.
        //
        // A window's children are made by C, and their classes are ones no
        // application names -- Efl.Ui.Focus.ManagerCalc is there in the
        // simplest program there is. By default every wrapper type is a root
        // and the child arrives as itself. Built with
        // -Dmono-trim-wrapper-types=true it arrives as Efl.ObjectRealized:
        // still a working Efl.Object, which is what this asserts, but less
        // than it was. The line printed below says which happened, so the
        // check holds either way and the build says what it chose.
        Step("a C-made child of an unnamed class is still a usable Efl.Object",
             () =>
             {
#if EFL_BETA
                 var win = new Efl.Ui.Win(null, winName: "aot-probe", winType: Efl.Ui.WinType.Basic);
#else
                 var win = new Efl.Ui.Win(null, "aot-probe");
#endif
                 win.Visible = false;

                 int seen = 0;
                 foreach (var child in win.NewChildrenIterator())
                 {
                     seen++;
                     child.Name = "reachable";
                     if (child.Name != "reachable")
                     {
                         throw new Exception($"{child.GetType().FullName} did not behave as an Efl.Object");
                     }

                     Console.WriteLine($"        child wrapped as {child.GetType().FullName}");
                     break;
                 }

                 if (seen == 0)
                 {
                     throw new Exception("the window reported no children, so nothing was tested");
                 }

                 win.Dispose();
             });

        obj?.Dispose();

        Console.WriteLine(failures == 0
                          ? "ALL OK"
                          : $"{failures} FAILURE(S)");
        return failures == 0 ? 0 : 1;
    }
}
