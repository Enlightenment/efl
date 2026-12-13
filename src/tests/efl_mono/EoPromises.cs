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
using System.Collections.Generic;
using System.Threading.Tasks;
using System.Threading;

namespace TestSuite
{

class TestEoPromises
{
    public static void test_simple_task_run()
    {
        Efl.Loop loop = Efl.App.AppMain;
        Eina.Future future = loop.Idle();

        bool callbackCalled = false;
        int ret_code = 1992;

        future.Then((Eina.Value value) => {
            callbackCalled = true;
            Eina.Value v = new Eina.Value(Eina.ValueType.Int32);
            v.Set(ret_code);
            loop.Quit(v);
            return value;
        });
        Eina.Value ret_value = loop.Begin();

        Test.Assert(callbackCalled, "Future loop callback must have been called.");

        Test.AssertEquals(ret_value.GetValueType(), Eina.ValueType.Int32);

        int ret_from_value;
        Test.Assert(ret_value.Get(out ret_from_value));
        Test.AssertEquals(ret_from_value, ret_code);

    }

    public static void test_object_promise()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Eina.Future future = obj.GetFuture();

        bool callbackCalled = false;
        int receivedValue = -1;
        int sentValue = 1984;
        future.Then((Eina.Value value) => {
            callbackCalled = true;
            Test.AssertEquals(value.GetValueType(), Eina.ValueType.Int32);
            value.Get(out receivedValue);

            return value;
        });

        obj.FulfillPromise(sentValue);

        loop.Iterate();
        Test.Assert(callbackCalled, "Future callback must have been called.");
        Test.AssertEquals(receivedValue, sentValue);
        obj.Dispose();
    }

    public static void test_object_promise_cancel()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Eina.Future future = obj.GetFuture();

        bool callbackCalled = false;
        Eina.Error receivedError = -1;
        Eina.Error sentError = 120;
        future.Then((Eina.Value value) => {
            callbackCalled = true;
            Test.AssertEquals(value.GetValueType(), Eina.ValueType.Error);
            value.Get(out receivedError);

            return value;
        });

        obj.RejectPromise(sentError);

        loop.Iterate();
        Test.Assert(callbackCalled, "Future callback must have been called.");
        Test.AssertEquals(receivedError, sentError);
        obj.Dispose();
    }

}

class LoopConsumer
{
    public static async Task Consume(Efl.Loop loop)
    {
        Task<Eina.Value> task = loop.IdleAsync();
        Eina.Value v = await task.ConfigureAwait(false);
        loop.Quit(v);
    }
}

class TestLoopEoAsyncMethods
{
    public static void test_simple_async()
    {
        Efl.Loop loop = Efl.App.AppMain;
        Task t = LoopConsumer.Consume(loop);

        loop.Begin();
        Test.Assert(t.Wait(1000), "Task should have been completed in time.");
    }
}

/// <summary>The Async method of a future that declares a payload Eina.Value can
/// unwrap resolves to that payload; any other future keeps Eina.Value, as
/// the struct future of TestStructFutureAsyncMethods does.
/// </summary>
class TestTypedAsyncMethods
{
    private static Task<T> Run<T>(Efl.Loop loop, Task<T> task)
    {
        loop.Iterate();
        Test.Assert(task.Wait(1000), "Task should have been completed in time.");
        return task;
    }

    public static void test_int_future_resolves_to_int()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<int> task = obj.GetTypedFutureAsync();
        obj.FulfillPromise(42);

        Test.AssertEquals(42, Run(loop, task).Result);
        obj.Dispose();
    }

    public static void test_uint64_future_resolves_to_ulong()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<ulong> task = obj.GetResolvedUint64Async();

        Test.AssertEquals(7UL, Run(loop, task).Result);
        obj.Dispose();
    }

    public static void test_string_future_resolves_to_string()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<string> task = obj.GetResolvedStringAsync();

        Test.AssertEquals("resolved", Run(loop, task).Result);
        obj.Dispose();
    }

    public static void test_object_future_resolves_to_its_class()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<Dummy.TestObject> task = obj.GetResolvedObjectAsync();

        Test.AssertEquals(obj, Run(loop, task).Result);
        obj.Dispose();
    }

    public static void test_object_array_future_resolves_to_a_list_of_objects()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<IList<Efl.Object>> task = obj.GetResolvedObjectsAsync();
        IList<Efl.Object> objects = Run(loop, task).Result;

        Test.AssertEquals(2, objects.Count);
        Test.AssertEquals(obj, objects[0]);
        Test.AssertEquals(obj, objects[1]);
        obj.Dispose();
    }

    public static void test_untyped_future_keeps_eina_value()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<Eina.Value> task = obj.GetFutureAsync();
        obj.FulfillPromise(7);

        int received = 0;
        Run(loop, task).Result.Get(out received);
        Test.AssertEquals(7, received);
        obj.Dispose();
    }

    public static void test_error_future_faults_its_task()
    {
        // An Eina.Error is how a future is rejected, so there is no payload to
        // type: the task carries the failure instead.
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<Eina.Value> task = obj.GetResolvedErrorAsync();

        loop.Iterate();
        Test.AssertRaises<AggregateException>(() => task.Wait(1000));
        Test.Assert(task.IsFaulted, "The task should fail with the error the future carried.");
        obj.Dispose();
    }
}

/// <summary>Efl.IModel and Efl.Ui.Widget_Factory are stable, and so is what
/// their Async methods return: Efl.IModel is an interface, so retyping a
/// method would also break every class outside the binding that implements
/// it.
/// </summary>
class TestFrozenAsyncSignatures
{
    private static void AssertReturnsValueTask(Type owner, string method)
    {
        var info = owner.GetMethod(method);

        Test.AssertNotNull(info);
        Test.Assert(info.ReturnType == typeof(Task<Eina.Value>),
                    owner.Name + "." + method + " returns " + info.ReturnType);
    }

    public static void test_model_children_slice_keeps_eina_value()
    {
        AssertReturnsValueTask(typeof(Efl.IModel), "GetChildrenSliceAsync");
        AssertReturnsValueTask(typeof(Efl.LoopModel), "GetChildrenSliceAsync");
    }

    public static void test_model_children_index_keeps_eina_value()
    {
        AssertReturnsValueTask(typeof(Efl.IModel), "GetChildrenIndexAsync");
        AssertReturnsValueTask(typeof(Efl.LoopModel), "GetChildrenIndexAsync");
    }

    public static void test_widget_factory_create_keeps_eina_value()
    {
        AssertReturnsValueTask(typeof(Efl.Ui.WidgetFactory), "CreateAsync");
    }
}

class TestNullFutureAsyncMethods
{
    public static void test_a_null_future_faults_the_task()
    {
        var obj = new Dummy.TestObject();

        Task<Eina.Value> task = obj.GetNullFutureAsync();

        Test.Assert(task.IsFaulted, "The task should have failed rather than the call.");
        Test.AssertRaises<AggregateException>(() => task.Wait(1000));
        obj.Dispose();
    }
}

class TestStructFutureAsyncMethods
{
    public static void test_awaiting_a_struct_future_completes()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<Eina.Value> task = obj.GetResolvedRectAsync();

        loop.Iterate();
        Test.Assert(task.Wait(1000), "Task should have been completed in time.");
        Test.AssertNotNull(task.Result);
        obj.Dispose();
    }
}

class TestEoAsyncMethods
{

    public static void test_async_fulfill()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<Eina.Value> task = obj.GetFutureAsync();

        int sentValue = 1337;

        obj.FulfillPromise(sentValue);
        loop.Iterate();

        Eina.Value v = task.Result;
        Test.AssertEquals(v.GetValueType(), Eina.ValueType.Int32);

        int receivedValue;
        v.Get(out receivedValue);
        Test.AssertEquals(receivedValue, sentValue);
        obj.Dispose();
    }

    public static void test_async_cancel()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        CancellationTokenSource cancelSrc = new CancellationTokenSource();
        Task<Eina.Value> task = obj.GetFutureAsync(cancelSrc.Token);

        cancelSrc.Cancel();
        loop.Iterate();

        bool raised = false;
        try
        {
            Eina.Value v = task.Result;
        }
        catch (AggregateException ae)
        {
            raised = true;
            ae.Handle((x) =>
            {
                Test.Assert(x is TaskCanceledException, "AggregateException must have been TaskCanceledException");
                return true;
            });
        }

        Test.Assert(raised, "AggregateException must have been raised.");
        cancelSrc.Dispose();
        obj.Dispose();
    }

    public static void test_async_reject()
    {
        Efl.Loop loop = Efl.App.AppMain;
        var obj = new Dummy.TestObject();

        Task<Eina.Value> task = obj.GetFutureAsync();

        Eina.Error sentError = 1337;
        obj.RejectPromise(sentError);

        loop.Iterate();

        bool raised = false;
        try
        {
            Eina.Value v = task.Result;
        }
        catch (AggregateException ae)
        {
            raised = true;
            ae.Handle((x) =>
            {
                Test.Assert(x is Efl.FutureException, "AggregateException must have been TaskCanceledException");
                Efl.FutureException ex = x as Efl.FutureException;
                Test.AssertEquals(ex.Error, sentError);
                return true;
            });
        }

        Test.Assert(raised, "AggregateException must have been raised.");
        obj.Dispose();
    }
}
}
