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

namespace TestSuite {

/// <summary>Efl.Core.Env and Efl.Exe.</summary>
class TestEflCoreEnv
{
    public static void set_get_unset()
    {
        var env = new Efl.Core.Env(null);

        env.SetEnv("EFL_MONO_TEST_VAR", "value");
        Test.AssertEquals("value", env.GetEnv("EFL_MONO_TEST_VAR"));

        env.Unset("EFL_MONO_TEST_VAR");
        Test.AssertNull(env.GetEnv("EFL_MONO_TEST_VAR"));

        env.Dispose();
    }

    public static void content_lists_names()
    {
        var env = new Efl.Core.Env(null);

        env.SetEnv("EFL_MONO_A", "1");
        env.SetEnv("EFL_MONO_B", "2");

        var names = env.Content.ToList();
        Test.Assert(names.Contains("EFL_MONO_A"));
        Test.Assert(names.Contains("EFL_MONO_B"));

        env.Clear();
        Test.AssertEquals(0, env.Content.ToList().Count);

        env.Dispose();
    }

    /// <summary>A duplicate is a copy, not a view: changing one leaves the
    /// other alone.</summary>
    public static void duplicate_is_independent()
    {
        var env = new Efl.Core.Env(null);
        env.SetEnv("EFL_MONO_TEST_VAR", "original");

        var copy = (Efl.Core.Env)env.Duplicate();
        Test.AssertEquals("original", copy.GetEnv("EFL_MONO_TEST_VAR"));

        copy.SetEnv("EFL_MONO_TEST_VAR", "changed");
        Test.AssertEquals("original", env.GetEnv("EFL_MONO_TEST_VAR"));

        copy.Dispose();
        env.Dispose();
    }
}

class TestEflExe
{
    public static void runs_and_reads_a_child()
    {
        var collected = new System.Text.StringBuilder();
        int exitCode = -1;
        bool exited = false;

        var exe = new Efl.Exe(Efl.App.AppMain);
        exe.SetCommandString("/bin/sh -c 'printf hello'");
        // without this the child inherits our stdout and there is nothing to read
        exe.Flags = Efl.TaskFlags.UseStdout;

        exe.CanReadChanged += (object sender, Efl.Io.ReaderCanReadChangedEventArgs e) => {
            var reader = (Efl.Io.IReader)sender;
            // drain: the exit event waits for the child's stdout to reach its end
            while (reader.CanRead)
            {
                byte[] scratch = new byte[256];
                var pin = System.Runtime.InteropServices.GCHandle.Alloc(
                    scratch, System.Runtime.InteropServices.GCHandleType.Pinned);
                try
                {
                    var into = new Eina.RwSlice(pin.AddrOfPinnedObject(),
                                                (UIntPtr)scratch.Length);
                    if (reader.Read(ref into) != 0) return;
                    collected.Append(System.Text.Encoding.ASCII.GetString(
                        scratch, 0, (int)into.Len));
                }
                finally
                {
                    pin.Free();
                }
            }
        };

        exe.Exit += (object sender, EventArgs e) => {
            // an Efl.Exe deletes itself once it has exited, so the exit code is
            // read here rather than after the loop
            exitCode = ((Efl.Task)sender).ExitCode;
            exited = true;
            Efl.App.AppMain.Quit(new Eina.Value(0));
        };

        exe.Run();
        Efl.App.AppMain.Begin();

        Test.Assert(exited);
        Test.AssertEquals(0, exitCode);
        Test.AssertEquals("hello", collected.ToString());
    }
}

}
