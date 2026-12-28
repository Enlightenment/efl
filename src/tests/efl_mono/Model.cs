#define CODE_ANALYSIS

using System;
using System.Threading.Tasks;
using System.Diagnostics.CodeAnalysis;
using Efl.Ui;

#if EFL_BETA

namespace TestSuite {

[SuppressMessage("Gendarme.Rules.Portability", "DoNotHardcodePathsRule")]
public static class TestModel {

    private class VeggieViewModel
    {
        public string Name { get; set; }
        public string Type { get; set; }
        public string Image { get; set; }
    }

    private static Efl.UserModel<VeggieViewModel> CreateModel(Efl.Loop loop)
    {
        Efl.UserModel<VeggieViewModel> veggies = new Efl.UserModel<VeggieViewModel>(loop);
        veggies.Add (new VeggieViewModel{ Name="Tomato", Type="Fruit", Image="tomato.png"});
        veggies.Add (new VeggieViewModel{ Name="Romaine Lettuce", Type="Vegetable", Image="lettuce.png"});
        veggies.Add (new VeggieViewModel{ Name="Zucchini", Type="Vegetable", Image="zucchini.png"});

        return veggies;
    }

    public static void reflection_test ()
    {
        Efl.Loop loop = Efl.App.AppMain;

        var model = CreateModel(loop);
        model.Dispose();
    }

    internal static async Task EasyModelExtractionAsync (Efl.Loop loop)
    {
        var veggies = CreateModel(loop);

        var model = new Efl.GenericModel<VeggieViewModel>(veggies, loop);
        Test.AssertEquals(3, (int)model.ChildrenCount);

        VeggieViewModel r2 = await model.GetAtAsync(1).ConfigureAwait(false);
        Test.AssertEquals(r2.Name, "Romaine Lettuce");

        VeggieViewModel r = await model.GetAtAsync(0).ConfigureAwait(false);
        Test.AssertEquals(r.Name, "Tomato");

        loop.End();
        model.Dispose();
        veggies.Dispose();
    }

    public static void easy_model_extraction ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        Task task = EasyModelExtractionAsync(loop);

        loop.Begin();

        task.Wait();
    }

    internal static async Task ModelChildIsALeafAsync (Efl.Loop loop)
    {
        var veggies = CreateModel(loop);

        try
        {
            using (Eina.Value rows = await veggies.GetChildrenSliceAsync(0, 1).ConfigureAwait(false))
            {
                var child = (Efl.IModel)rows[0];
                Test.AssertEquals(0, (int)child.ChildrenCount);

                using (Eina.Value children = await child.GetChildrenSliceAsync(0, 1).ConfigureAwait(false))
                {
                    Test.AssertEquals(Eina.ValueType.Array, children.GetValueType());
                    Test.AssertEquals(0, children.Count());
                }
            }
        }
        finally
        {
            loop.End();
            veggies.Dispose();
        }
    }

    public static void model_child_is_a_leaf ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        Task task = ModelChildIsALeafAsync(loop);

        loop.Begin();

        task.Wait();
    }

    // await foreach over a model, which is the shape .NET reaches for when
    // results arrive over time.
    internal static async Task AsyncEnumerableAsync (Efl.Loop loop)
    {
        var veggies = CreateModel(loop);
        var model = new Efl.GenericModel<VeggieViewModel>(veggies, loop);

        var names = new System.Collections.Generic.List<string>();
        await foreach (var veggie in model.GetChildrenAsync().ConfigureAwait(false))
        {
            names.Add(veggie.Name);
        }

        Test.AssertEquals(3, names.Count);
        Test.AssertEquals("Tomato", names[0]);
        Test.AssertEquals("Romaine Lettuce", names[1]);
        Test.AssertEquals("Zucchini", names[2]);

        loop.End();
        model.Dispose();
        veggies.Dispose();
    }

    public static void async_enumerable ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        Task task = AsyncEnumerableAsync(loop);

        loop.Begin();

        task.Wait();
    }

    // A property set on the wrapped model reaches INotifyPropertyChanged
    // handlers, one notification per property, until the last handler leaves.
    internal static async Task PropertyChangedAsync (Efl.Loop loop)
    {
        var inner = new Efl.GenericModel(loop);
        var model = new Efl.GenericModel<VeggieViewModel>(inner, loop);

        var changed = new System.Collections.Generic.List<string>();
        System.ComponentModel.PropertyChangedEventHandler handler = (sender, e) => changed.Add(e.PropertyName);
        model.PropertyChanged += handler;

        using (Eina.Value name = new Eina.Value("Cherry Tomato"))
        {
            await inner.SetPropertyAsync("Name", name).ConfigureAwait(false);
        }

        Test.AssertEquals(1, changed.Count);
        Test.AssertEquals("Name", changed[0]);

        model.PropertyChanged -= handler;

        using (Eina.Value name = new Eina.Value("Beefsteak Tomato"))
        {
            await inner.SetPropertyAsync("Name", name).ConfigureAwait(false);
        }

        Test.AssertEquals(1, changed.Count);

        loop.End();
        model.Dispose();
        inner.Dispose();
    }

    public static void property_changed ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        Task task = PropertyChangedAsync(loop);

        loop.Begin();

        task.Wait();
    }

    private class EmptyViewModel
    {
    }

    // A child added to the wrapped model reaches INotifyCollectionChanged
    // handlers as a Reset, until the last handler leaves.
    public static void collection_changed ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var inner = new Efl.GenericModel(loop);
        var model = new Efl.GenericModel<EmptyViewModel>(inner, loop);

        var actions = new System.Collections.Generic.List<System.Collections.Specialized.NotifyCollectionChangedAction>();
        System.Collections.Specialized.NotifyCollectionChangedEventHandler handler = (sender, e) => actions.Add(e.Action);
        model.CollectionChanged += handler;
        inner.AddChild();
        model.CollectionChanged -= handler;
        inner.AddChild();

        Test.AssertEquals(1, actions.Count);
        Test.AssertEquals(System.Collections.Specialized.NotifyCollectionChangedAction.Reset, actions[0]);

        model.Dispose();
        inner.Dispose();
    }

    // A removal is told once.
    public static void collection_changed_removal ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var inner = new Efl.GenericModel(loop);
        var model = new Efl.GenericModel<EmptyViewModel>(inner, loop);
        var child = inner.AddChild();

        var actions = new System.Collections.Generic.List<System.Collections.Specialized.NotifyCollectionChangedAction>();
        model.CollectionChanged += (sender, e) => actions.Add(e.Action);
        inner.DelChild(child);

        Test.AssertEquals(1, actions.Count);
        Test.AssertEquals(System.Collections.Specialized.NotifyCollectionChangedAction.Reset, actions[0]);

        model.Dispose();
        inner.Dispose();
    }

    // A sorted model tells where its children went without any count event:
    // INotifyCollectionChanged handlers hear a Reset.
    public static void collection_changed_reorder ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var inner = new Efl.GenericModel(loop);
        foreach (var name in new[] { "b", "a" })
        {
            var child = (Efl.IModel)inner.AddChild();
            child.SetProperty("Name", new Eina.Value(name));
        }
        var sorted = new Efl.SortedModel(loop, inner);
        var model = new Efl.GenericModel<EmptyViewModel>(sorted, loop);

        var actions = new System.Collections.Generic.List<System.Collections.Specialized.NotifyCollectionChangedAction>();
        model.CollectionChanged += (sender, e) => actions.Add(e.Action);
        // An order nobody has seen has nothing to move
        sorted.GetChildrenSlice(0, 2);
        sorted.AppendSortKey("Name", false, false);
        sorted.UpdateSort();
        for (int i = 0; i < 100 && actions.Count == 0; ++i)
        {
            loop.Iterate();
        }

        Test.AssertEquals(1, actions.Count);
        Test.AssertEquals(System.Collections.Specialized.NotifyCollectionChangedAction.Reset, actions[0]);

        model.Dispose();
        sorted.Dispose();
        inner.Dispose();
    }

    private class Announcer : Efl.GenericModel
    {
        public Announcer(Efl.Object parent) : base(parent) {}

        // As many children come as leave: no count changes with this batch.
        public void Replace()
        {
            var step = new Efl.ModelChildrenStep(removed: 1, added: 1);
            int size = System.Runtime.InteropServices.Marshal.SizeOf<Efl.ModelChildrenStep>();
            IntPtr mem = System.Runtime.InteropServices.Marshal.AllocHGlobal(size);

            System.Runtime.InteropServices.Marshal.StructureToPtr(step, mem, false);
            OnChildrenChanged(new Efl.ModelChildrenChangedEventArgs
                              { Arg = new Eina.Slice(mem, (UIntPtr)size) });
            System.Runtime.InteropServices.Marshal.FreeHGlobal(mem);
        }

        public void CountOnly() => OnChildrenCountChanged();
    }

    public static void collection_changed_count_after_replace ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var inner = new Announcer(loop);
        inner.AddChild();
        var model = new Efl.GenericModel<EmptyViewModel>(inner, loop);

        var actions = new System.Collections.Generic.List<System.Collections.Specialized.NotifyCollectionChangedAction>();
        model.CollectionChanged += (sender, e) => actions.Add(e.Action);
        inner.Replace();
        inner.CountOnly();

        Test.AssertEquals(2, actions.Count);
        Test.AssertEquals(System.Collections.Specialized.NotifyCollectionChangedAction.Reset, actions[1]);

        model.Dispose();
        inner.Dispose();
    }

    // The batch is a slice of Efl.ModelChildrenStep, its length in bytes.
    public static void children_changed ()
    {
        var model = new Efl.UserModel<EmptyViewModel>(Efl.App.AppMain);
        Efl.ModelChildrenStep step = default;
        int events = 0, length = 0;

        model.ChildrenChanged += (sender, e) => {
            step = System.Runtime.InteropServices.Marshal.PtrToStructure<Efl.ModelChildrenStep>(e.Arg.Mem);
            length = e.Arg.Length;
            events++;
        };
        model.Add(new EmptyViewModel());
        model.Add(new EmptyViewModel());

        Test.AssertEquals(2, events);
        Test.AssertEquals(System.Runtime.InteropServices.Marshal.SizeOf<Efl.ModelChildrenStep>(), length);
        Test.AssertEquals(1U, step.Index);
        Test.AssertEquals(0U, step.Removed);
        Test.AssertEquals(1U, step.Added);
        model.Dispose();
    }

    private class IndexedModel : Efl.GenericModel
    {
        public bool Refused;

        public IndexedModel(Efl.Loop parent) : base(parent) { }

        public override Eina.Future GetChildrenIndex(System.Collections.Generic.IEnumerable<uint> indices)
        {
            try
            {
                foreach (var index in indices) { }
            }
            catch (NotSupportedException)
            {
                Refused = true;
            }

            return base.GetChildrenIndex(new uint[0]);
        }
    }

    [System.Runtime.InteropServices.DllImport("eina")]
    private static extern IntPtr eina_carray_length_iterator_new(IntPtr array, uint step, uint length);

    [System.Runtime.InteropServices.DllImport("efl")]
    private static extern IntPtr efl_model_children_index_get(IntPtr model, IntPtr indices);

    // C reads the indices of this method as the values themselves, which
    // the binding cannot pass: it says so rather than pass addresses.
    public static void children_index_from_csharp_is_refused ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var model = new Efl.GenericModel(loop);
        model.AddChild();

        Test.AssertRaises<NotSupportedException>(() => model.GetChildrenIndex(new uint[] { 0 }));
        model.Dispose();
    }

    // Given by C, the values are not read as addresses.
    public static void children_index_from_c_is_refused ()
    {
        var model = new IndexedModel(Efl.App.AppMain);
        var values = new IntPtr[] { new IntPtr(2), new IntPtr(1) };
        var pinned = System.Runtime.InteropServices.GCHandle.Alloc(values, System.Runtime.InteropServices.GCHandleType.Pinned);

        efl_model_children_index_get(model.NativeHandle,
                                     eina_carray_length_iterator_new(pinned.AddrOfPinnedObject(), (uint)IntPtr.Size, 2));
        pinned.Free();

        Test.Assert(model.Refused);
        model.Dispose();
    }

    // The indices are unsigned ints in C: read as anything wider, the
    // values are not the ones stored.
    public static void boolean_model_indexes ()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var inner = new Efl.GenericModel(loop);
        for (int i = 0; i < 3; i++)
            inner.AddChild();
        var model = new Efl.BooleanModel(loop, inner);
        model.AddBoolean("marked", true);

        var indexes = new System.Collections.Generic.List<string>();
        foreach (var index in model.NewIndexesIterator("marked", true))
            indexes.Add(index.ToString());

        Test.AssertEquals("0,1,2", String.Join(",", indexes));

        model.Dispose();
        inner.Dispose();
    }

    public static void factory_test ()
    {
        string propertyBound = null;
        bool callbackCalled = false;
        var parent = new Efl.Ui.Win(null, winName: "");
        parent.Visible = false;
        var factory = new Efl.Ui.ItemFactory<Efl.Ui.Button>(parent);
        factory.PropertyBound += (object sender, Efl.Ui.PropertyBindPropertyBoundEventArgs args) => {
            propertyBound = args.Arg;
            callbackCalled = true;
        };

        factory.Style().Bind("first name");

        Test.Assert(callbackCalled, "Property bound callback must have been called.");
        Test.AssertEquals(propertyBound, "style");
        factory.Dispose();
        parent.Dispose();
    }
}

}

#endif
