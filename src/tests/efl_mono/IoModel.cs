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
using System.Collections.Generic;

namespace TestSuite {

class TestIoModel
{
    /// <summary>Filtering an Efl.Io.Model from C#.
    ///
    /// This is the first thing in the tree to hand a managed delegate to code
    /// that calls it from an eio worker thread rather than from the main loop.
    /// The reverse P/Invoke path has no thread check -- the runtime attaches
    /// the foreign thread -- and it is safe here for the reason the callback
    /// was shaped this way: its arguments are a string, a string and an enum,
    /// with no Eo object to marshal.
    ///
    /// The directory is deliberately not tiny, so the listing really is
    /// batched across threads rather than finishing before anyone looks.
    /// </summary>
    private static string MakeTree(int files)
    {
        string dir = System.IO.Path.Combine(System.IO.Path.GetTempPath(),
                                            "EflMonoIoModel" + System.Diagnostics.Process.GetCurrentProcess().Id);
        System.IO.Directory.CreateDirectory(dir);

        for (int i = 0; i < files; ++i)
        {
            System.IO.File.WriteAllText(System.IO.Path.Combine(dir, "f" + i + (i % 2 == 0 ? ".txt" : ".md")), "");
        }

        System.IO.Directory.CreateDirectory(System.IO.Path.Combine(dir, "sub"));
        return dir;
    }

    private static uint CountChildren(Efl.Io.Model model, uint expected)
    {
        // A listing arrives in batches and the count changes once for each, so
        // the first change counts part of a directory. The test knows how many
        // children it expects: nothing is waited for until the count gets
        // there, and then for the changes to stop, so that a model that goes
        // on past it is caught. Every change restarts a timer, and it is the
        // timer that ends the wait. A count that never gets there ends with
        // the limit below, and comes back as it is for the test to report.
        Efl.LoopTimer settle = null;

        EventHandler countChanged = (object sender, EventArgs e) =>
        {
            if (model.ChildrenCount < expected) return;

            if (settle != null)
            {
                settle.ResetTimer();
                return;
            }

            settle = new Efl.LoopTimer(Efl.App.AppMain, 0.2);
            settle.TimerTick += (object tickSender, EventArgs tickArgs) =>
            {
                Efl.App.AppMain.Quit(new Eina.Value(0));
            };
        };
        model.ChildrenCountChanged += countChanged;

        // Asking is what starts the listing. A model that keeps nothing never
        // reports a change, so there is a limit to the wait as well.
        _ = model.ChildrenCount;

        var bail = new Efl.LoopTimer(Efl.App.AppMain, 5.0);
        bail.TimerTick += (object sender, EventArgs e) =>
        {
            Efl.App.AppMain.Quit(new Eina.Value(0));
        };

        Efl.App.AppMain.Begin();
        bail.Dispose();
        if (settle != null) settle.Dispose();
        model.ChildrenCountChanged -= countChanged;

        return model.ChildrenCount;
    }

    public static void io_model_declarative_filter()
    {
        string dir = MakeTree(200);

        try
        {
            // Every filter is a constructor argument, because that is the
            // only moment they may be set.
            // An entry matching any one of the globs is kept, which is what a
            // chooser's "Images (*.png *.jpg)" row needs.
            var model = new Efl.Io.Model(Efl.App.AppMain, path: dir,
                                         filterPatterns: new List<string> { "*.txt", "*.md" },
                                         filterContent: Efl.Io.ListingContent.FilesOnly);

            Test.AssertEquals(2, model.FilterPatterns.Count);
            Test.AssertEquals(Efl.Io.ListingContent.FilesOnly, model.FilterContent);

            // Half the files are .txt and half .md, so both globs together
            // keep all of them; the directory is excluded by content.
            Test.AssertEquals((uint)200, CountChildren(model, 200));

            model.Dispose();
        }
        finally
        {
            System.IO.Directory.Delete(dir, true);
        }
    }

    public static void io_model_managed_filter_off_thread()
    {
        string dir = MakeTree(200);

        try
        {
            int calls = 0;

            var model = new Efl.Io.Model(Efl.App.AppMain, path: dir,
                                         childrenFilterSet: (string path, string name, Efl.Io.EntryType type) =>
            {
                // Runs on an eio worker thread. Nothing here touches Eo or the
                // loop, which is the contract on Efl.Io.FilterFunc.
                System.Threading.Interlocked.Increment(ref calls);
                return name != null && name.EndsWith(".md");
            });

            Test.AssertEquals((uint)100, CountChildren(model, 100));

            // Every entry was offered: 200 files plus the directory.
            Test.AssertEquals(201, calls);

            model.Dispose();
        }
        finally
        {
            System.IO.Directory.Delete(dir, true);
        }
    }

    /// <summary>The model is an Efl.ISortableModel and orders its own listing:
    /// the keys only describe the order, and UpdateSort applies it and says
    /// where the children went.</summary>
    public static void io_model_sorts_itself()
    {
        string dir = MakeTree(50);

        try
        {
            var model = new Efl.Io.Model(Efl.App.AppMain, path: dir);

            Test.Assert(model is Efl.ISortableModel);
            Test.AssertEquals((uint)51, CountChildren(model, 51));

            var changed = 0;
            model.ChildrenChanged += (object sender, Efl.ModelChildrenChangedEventArgs e) => { changed++; };

            model.AppendSortKey("filename", false, true);
            Test.AssertEquals(0, changed);

            model.UpdateSort();
            Test.AssertEquals(1, changed);
            Test.AssertEquals((uint)51, model.ChildrenCount);

            // With no key left the order stays, and there is nothing to tell
            model.ClearSortKeys();
            model.UpdateSort();
            Test.AssertEquals(1, changed);

            model.Dispose();
        }
        finally
        {
            System.IO.Directory.Delete(dir, true);
        }
    }
}

}
