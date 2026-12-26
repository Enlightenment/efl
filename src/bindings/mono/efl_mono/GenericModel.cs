using System;
using System.Runtime.InteropServices;
using System.Collections.Generic;
using System.Linq;
using System.ComponentModel;
using System.Collections.Specialized;
using System.Runtime.CompilerServices;
using System.Threading;
using Eina;

#if EFL_BETA

namespace Efl {

/// <summary>
/// Generic <see cref="Efl.IModel" /> helper class to ease manual implementation of C# models.
///
/// <para>It provides an expanded API like async helpers to get children.</para>
///
/// <para>For MVVM-based models, <see cref="Efl.UserModel&lt;T&gt;" /> provides a simpler API.</para>
/// </summary>
/// <typeparam name="T">The type of the child model. It is the type used when adding/removing/getting items to this
/// model.</typeparam>
public class GenericModel<[System.Diagnostics.CodeAnalysis.DynamicallyAccessedMembers(System.Diagnostics.CodeAnalysis.DynamicallyAccessedMemberTypes.PublicParameterlessConstructor | System.Diagnostics.CodeAnalysis.DynamicallyAccessedMemberTypes.PublicProperties)] T> : Efl.Object, Efl.IModel, INotifyPropertyChanged, INotifyCollectionChanged
{
   private Efl.IModel model;
   private readonly object subscriptionLock = new object();
   private PropertyChangedEventHandler? propertyChanged;
   private NotifyCollectionChangedEventHandler? collectionChanged;
   // The child,added or child,removed waiting for its batch, and whether a
   // batch was heard since the last count.
   private NotifyCollectionChangedEventArgs? namedChange;
   private bool batched;

   /// <summary>Creates a new model wrapping <c>model</c>.</summary>
   /// <param name="model">The model to be wrapped.</param>
   /// <param name="parent">The parent of the model.</param>
   public GenericModel (Efl.IModel model, Efl.Object parent = null) : base(parent)
   {
       this.model = model;
   }

   // The handlers below run inside native callbacks, where an exception that
   // got out would cross back into C, so a handler that throws is logged.

   private void OnModelPropertiesChanged(object sender, Efl.ModelPropertiesChangedEventArgs e)
   {
      var handler = propertyChanged;
      if (handler == null)
      {
          return;
      }

      // One notification per name: PropertyChangedEventArgs carries a single
      // property, and a null name would mean all of them.
      try
      {
          foreach (var name in e.Arg.ChangedProperties)
          {
              handler(this, new PropertyChangedEventArgs(name));
          }
      }
      catch (Exception ex)
      {
          Eina.Log.Error($"Exception from a PropertyChanged handler: {ex}");
      }
   }

   private void OnModelChildAdded(object sender, Efl.ModelChildAddedEventArgs e)
   {
      namedChange = CollectionChangedArgs(NotifyCollectionChangedAction.Add, e.Arg);
   }

   private void OnModelChildRemoved(object sender, Efl.ModelChildRemovedEventArgs e)
   {
      namedChange = CollectionChangedArgs(NotifyCollectionChangedAction.Remove, e.Arg);
   }

   // The batch says where the children went but carries no item: only the one
   // child that child,added or child,removed just showed can be named.
   private void OnModelChildrenChanged(object sender, Efl.ModelChildrenChangedEventArgs e)
   {
      var named = namedChange;
      namedChange = null;
      batched = CountChanged(e.Arg);

      if (named == null || !Describes(e.Arg, named))
      {
          named = new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Reset);
      }
      RaiseCollectionChanged(named);
   }

   // A count that no batch came before: the source cannot say what changed.
   // (a batch that brings as many children as it removes has no count event)
   private void OnModelChildrenCountChanged(object sender, EventArgs e)
   {
      if (!batched)
      {
          namedChange = null;
          RaiseCollectionChanged(new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Reset));
      }
      batched = false;
   }

   private static bool CountChanged(Eina.Slice batch)
   {
      int size = Marshal.SizeOf<Efl.ModelChildrenStep>();
      long grown = 0;

      for (int offset = 0; offset < batch.Length; offset += size)
      {
          var step = Marshal.PtrToStructure<Efl.ModelChildrenStep>(batch.Mem + offset);
          grown += (long)step.Added - step.Removed;
      }

      return grown != 0;
   }

   // Whether the batch is the one change the args tell of.
   private static bool Describes(Eina.Slice batch, NotifyCollectionChangedEventArgs args)
   {
      if (batch.Length != Marshal.SizeOf<Efl.ModelChildrenStep>())
      {
          return false;
      }

      var step = Marshal.PtrToStructure<Efl.ModelChildrenStep>(batch.Mem);
      switch (args.Action)
      {
          case NotifyCollectionChangedAction.Add:
              return step.Removed == 0 && step.Added == 1 && step.Index == args.NewStartingIndex;
          case NotifyCollectionChangedAction.Remove:
              return step.Removed == 1 && step.Added == 0 && step.Index == args.OldStartingIndex;
          default:
              return false;
      }
   }

   private void RaiseCollectionChanged(NotifyCollectionChangedEventArgs args)
   {
      var handler = collectionChanged;
      if (handler == null)
      {
          return;
      }

      try
      {
          handler(this, args);
      }
      catch (Exception ex)
      {
          Eina.Log.Error($"Exception from a CollectionChanged handler: {ex}");
      }
   }

   // NotifyCollectionChangedEventArgs will not take a null item. The child is
   // only there when one was built for this index and the parent still tracks
   // it, and it may not have all its properties yet. Without a usable child all
   // that can be said is that the collection moved.
   private static NotifyCollectionChangedEventArgs CollectionChangedArgs(NotifyCollectionChangedAction action,
                                                                         Efl.ModelChildrenEvent arg)
   {
      if (arg.Child is Efl.IModel child)
      {
          try
          {
              return new NotifyCollectionChangedEventArgs(action, CreateItem(child), (int)arg.Index);
          }
          catch (InvalidOperationException)
          {
              // A property the child does not have yet: reported as a Reset.
          }
      }

      return new NotifyCollectionChangedEventArgs(NotifyCollectionChangedAction.Reset);
   }

   private static T CreateItem(Efl.IModel child)
   {
       T obj = (T)Activator.CreateInstance(typeof(T), Array.Empty<object>());
       ModelHelper.GetProperties(obj, child);
       return obj;
   }

   /// <summary>Raised when a property of the wrapped model changed.
   ///
   /// <para>This is the <see cref="INotifyPropertyChanged"/> half of
   /// <see cref="PropertiesChanged"/>, so a view-model written against the BCL
   /// or against an MVVM toolkit can bind to this model without knowing
   /// anything about EFL.</para>
   /// </summary>
   public event PropertyChangedEventHandler? PropertyChanged
   {
      add {
          lock (subscriptionLock)
          {
              if (propertyChanged == null)
              {
                  model.PropertiesChanged += OnModelPropertiesChanged;
              }
              propertyChanged += value;
          }
      }
      remove {
          lock (subscriptionLock)
          {
              propertyChanged -= value;
              if (propertyChanged == null)
              {
                  model.PropertiesChanged -= OnModelPropertiesChanged;
              }
          }
      }
   }

   /// <summary>Raised when the children of the wrapped model change.
   ///
   /// <para>The <see cref="INotifyCollectionChanged"/> half of
   /// <see cref="ChildrenChanged"/>. A single child added or removed that the
   /// model also showed is reported with its item, a <typeparamref name="T"/>
   /// as <see cref="GetChildrenAsync"/> yields; any other change, such as a
   /// reorder or a batch of rows, is a Reset. The listing is asynchronous, so a
   /// child arrives when the model says so and not when it was asked for.</para>
   /// </summary>
   public event NotifyCollectionChangedEventHandler? CollectionChanged
   {
      add {
          lock (subscriptionLock)
          {
              if (collectionChanged == null)
              {
                  namedChange = null;
                  batched = false;
                  model.ChildAdded += OnModelChildAdded;
                  model.ChildRemoved += OnModelChildRemoved;
                  model.ChildrenChanged += OnModelChildrenChanged;
                  model.ChildrenCountChanged += OnModelChildrenCountChanged;
              }
              collectionChanged += value;
          }
      }
      remove {
          lock (subscriptionLock)
          {
              collectionChanged -= value;
              if (collectionChanged == null)
              {
                  model.ChildAdded -= OnModelChildAdded;
                  model.ChildRemoved -= OnModelChildRemoved;
                  model.ChildrenChanged -= OnModelChildrenChanged;
                  model.ChildrenCountChanged -= OnModelChildrenCountChanged;
              }
          }
      }
   }

   /// <summary>The children of this model, as they arrive.
   ///
   /// <para><c>await foreach</c> over a model, which is the shape .NET reaches
   /// for when results come in over time:</para>
   ///
   /// <code>
   /// await foreach (var person in model.GetChildrenAsync())
   /// {
   ///     Console.WriteLine(person.Name);
   /// }
   /// </code>
   ///
   /// <para>Fetched a slice at a time rather than one child per round trip,
   /// because each one crosses into an asynchronous EFL call.</para>
   /// </summary>
   /// <param name="token">Cancels the enumeration between slices.</param>
   public async IAsyncEnumerable<T> GetChildrenAsync(
       [EnumeratorCancellation] CancellationToken token = default)
   {
      const uint slice = 32;

      uint total = ChildrenCount;
      for (uint start = 0; start < total; start += slice)
      {
          token.ThrowIfCancellationRequested();

          uint count = Math.Min(slice, total - start);
          using (Eina.Value children = await GetChildrenSliceAsync(start, count, token).ConfigureAwait(false))
          {
              if (!children.GetValueType().IsContainer())
              {
                  yield break;
              }

              for (int i = 0; i < children.Count(); i++)
              {
                  yield return CreateItem((Efl.IModel)children[i]);
              }
          }
      }
   }

   /// <summary>The list of properties available in the wrapped model.</summary>
   public IEnumerable<System.String> Properties
   {
      get { return model.Properties; }
   }

   /// <summary>The number of children in the wrapped model.</summary>
   public  uint ChildrenCount
   {
      get { return model.ChildrenCount; }
   }

   /// <summary>Gets the value of the given property in the wrapped model.</summary>
   /// <param name="property">The property of the model.</param>
   /// <returns>The value of the property.</returns>
   public Eina.Value GetProperty(  System.String property)
   {
       return model.GetProperty(property);
   }

   /// <summary>Sets the value of the given property in the given model.</summary>
   /// <param name="property">The property of the model.</param>
   /// <param name="value">The value of the property.</param>
   /// <returns>An <see cref="Eina.Future" /> that resolves when the property has
   /// been set or reports an error if it could not be set.</returns>
   public Eina.Future SetProperty(  System.String property,   Eina.Value value)
   {
       return model.SetProperty(property, value);
   }

   /// <summary>Returns an <see cref="Eina.Future" /> that will resolve when the property is ready to be read.</summary>
   /// <param name="property">The property of the model.</param>
   /// <returns>An <see cref="Eina.Future" /> that resolves when the property is ready.</returns>
   public Eina.Future GetPropertyReady(  System.String property)
   {
       return model.GetPropertyReady(property);
   }

   /// <summary>Gets a number of children from the wrapped model.</summary>
   /// <param name="start">The start of the range.</param>
   /// <param name="count">The size of the range.</param>
   /// <returns>An <see cref="Eina.Future" />  that resolves to an
   /// <see cref="Eina.Array&lt;T&gt;" /> of children models.</returns>
   public Eina.Future GetChildrenSlice(  uint start,   uint count)
   {
       return model.GetChildrenSlice(start, count);
   }

   /// <summary>Adds a new object to the wrapper model.</summary>
   /// <param name="o">The object to get the properties from.</param>
   public void Add(T o)
   {
      Efl.IModel child = (Efl.IModel)this.AddChild();
      ModelHelper.SetProperties(o, child);
   }

   /// <summary>Adds a new child to the model and returns it.</summary>
   /// <returns>The object to be wrapped.</returns>
   public Efl.Object AddChild()
   {
       return model.AddChild();
   }

   /// <summary>Deletes the given <c>child</c> from the wrapped model.</summary>
   /// <param name="child">The child to be deleted.</param>
   public void DelChild( Efl.Object child)
   {
       model.DelChild(child);
   }

   /// <summary>Gets the element at the specified <c>index</c>.</summary>
   /// <param name="index">The position of the element.</param>
   /// <returns>Token to notify the async operation of external request to cancel.</returns>
   async public System.Threading.Tasks.Task<T> GetAtAsync(uint index)
   {
       using (Eina.Value v = await GetChildrenSliceAsync(index, 1).ConfigureAwait(false))
       {
           if (v.GetValueType().IsContainer())
           {
               var child = (Efl.IModel)v[0];
               T obj = (T)Activator.CreateInstance(typeof(T), Array.Empty<object>());
               ModelHelper.GetProperties(obj, child);
               return obj;
           }
           else
           {
               throw new System.InvalidOperationException("GetChildrenSlice must have returned a container");
           }
       }
   }

   /// <summary>Async wrapper around <see cref="SetProperty(System.String, Eina.Value)" />.</summary>
   /// <param name="property">The property to be added.</param>
   /// <param name="value">The value of the property.</param>
   /// <param name="token">The token for the task's cancellation.</param>
   /// <returns>Task that resolves when the property has been set or could not
   /// be set.</returns>
   public System.Threading.Tasks.Task<Eina.Value> SetPropertyAsync(  System.String property,  Eina.Value value, System.Threading.CancellationToken token=default(System.Threading.CancellationToken))
   {
       return model.SetPropertyAsync(property, value, token);
   }

   /// <summary>Async wrapper around <see cref="GetPropertyReady(System.String)" />.</summary>
   /// <param name="property">The property of the model.</param>
   /// <param name="token">The token for the task's cancellation.</param>
   /// <returns>Task that resolves when the given property is ready to be
   /// read.</returns>
   public System.Threading.Tasks.Task<Eina.Value> GetPropertyReadyAsync(  System.String property, System.Threading.CancellationToken token=default(System.Threading.CancellationToken))
   {
       return model.GetPropertyReadyAsync(property, token);
   }

   /// <summary>Async wrapper around <see cref="GetChildrenSlice(uint, uint)" />.</summary>
   /// <param name="start">The start of the range.</param>
   /// <param name="count">The size of the range.</param>
   /// <param name="token">Token to notify the async operation of external request to cancel.</param>
   /// <returns>Task that resolves when the desired <see cref="Eina.Array&lt;T&gt;" /> of
   /// children models is ready.</returns>
   public System.Threading.Tasks.Task<Eina.Value> GetChildrenSliceAsync(  uint start,  uint count, System.Threading.CancellationToken token=default(System.Threading.CancellationToken))
   {
       return model.GetChildrenSliceAsync(start, count, token);
   }

   /// <summary>Get children as specified by iterator.
   /// 
   /// Provided index have to be between 0 and <see cref="Efl.IModel.ChildrenCount"/>.
   /// 
   /// This function might rely on <see cref="Efl.IModel.GetChildrenSlice"/> as a fallback.<br/>Since EFL 1.23.</summary>
   /// <param  name="indices">Indices of the requested children.</param>
   /// <returns>Array of children</returns>
   public Eina.Future GetChildrenIndex(IEnumerable<uint> indices)
   {
       return model.GetChildrenIndex(indices);
   }

   /// <summary>Async wrapper for <see cref="GetChildrenIndex" />.
   /// </summary>
   /// <param name="indices">Indices of the requested children.</param>
   /// <param name="token">Token to notify the async operation of external request to cancel.</param>
   /// <returns>An async task wrapping the result of the operation.</returns>
   public System.Threading.Tasks.Task<Eina.Value> GetChildrenIndexAsync(IEnumerable<uint> indices, System.Threading.CancellationToken token = default(System.Threading.CancellationToken))
   {
       return model.GetChildrenIndexAsync(indices, token);
   }

   /// <summary>Event triggered when properties on the wrapped model changes.</summary>
   public event EventHandler<Efl.ModelPropertiesChangedEventArgs> PropertiesChanged
   {
      add {
          model.PropertiesChanged += value;
      }
      remove {
          model.PropertiesChanged -= value;
      }
   }

   /// <summary>Event triggered when a child is added from the wrapped model.</summary>
   public event EventHandler<Efl.ModelChildAddedEventArgs> ChildAdded
   {
      add {
          model.ChildAdded += value;
      }
      remove {
          model.ChildAdded -= value;
      }
   }

   /// <summary>Event triggered when a child is removed from the wrapped model.</summary>
   public event EventHandler<Efl.ModelChildRemovedEventArgs> ChildRemoved
   {
      add {
          model.ChildRemoved += value;
      }
      remove {
          model.ChildRemoved -= value;
      }
   }

   /// <summary>Event triggered with the batch of changes to the children of the wrapped model.</summary>
   public event EventHandler<Efl.ModelChildrenChangedEventArgs> ChildrenChanged
   {
      add {
          model.ChildrenChanged += value;
      }
      remove {
          model.ChildrenChanged -= value;
      }
   }

   /// <summary>Event triggered when the number of children changes.</summary>
   public event EventHandler ChildrenCountChanged
   {
      add {
          model.ChildrenCountChanged += value;
      }
      remove {
          model.ChildrenCountChanged -= value;
      }
   }
}

}

#endif
