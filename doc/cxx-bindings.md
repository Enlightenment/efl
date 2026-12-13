# The C++ Binding: Futures, Ownership and Lifetime

The C++ binding is generated from the same Eolian database as every other binding, so
most of what it exposes needs no separate description: a class is a class, a property
is a getter and a setter, an event is an event. This document is about the places
where C++ needs more than that: what an asynchronous call hands back and how to wait
for it or give up on it, who owns what at the boundary with C, and how long an event
connection lives.

## The beta API

`Ecore.hh`, `Efl_Ui.hh`, `Evas.hh`, `Edje.hh` and `Eio.hh` do not define
`EFL_BETA_API_SUPPORT` on your behalf. A class marked `@beta` in its `.eo` file exists
in C++ only when the macro is defined before the first EFL include, as the C headers
already ask, and without it you get the stable classes, whose methods all link. The
examples below compile as they stand with or without the macro, with one exception that
says so: the one that uses `Efl.Filter_Model`. `Efl_Ui.hh` includes `Ecore.hh`, so
`efl::Loop` and its `job` and `timeout` are available through either header.

## Futures, coroutines and cancellation

An asynchronous EFL call hands back an `Eina_Future`, and the C++ binding has a type
for it: `efl::eina::future<T>`. It is a move-only handle, because an `Eina_Future` is
one-shot and attaching a handler consumes it. Everything that returns or takes a
future is generated like any other method, so the asynchronous half of `Efl.Model`
(`property_set`, `property_ready_get`, `children_slice_get`) is there, and so are the
`Efl.Loop` calls such as `timeout` and `job`.

### Typed `then`

`then` takes either one handler, which sees the result whatever it is, or two, which
separates success from failure. The two-handler form is the one to reach for:

```c++
#include <Ecore.hh>
#include <iostream>

void report(efl::eina::future<int> status)
{
   status.then
     ([] (int code) { std::cout << "answered " << code << "\n"; },
      [] (Eina_Error err) { std::cerr << ::eina_error_msg_get(err) << "\n"; });
}

void tick(efl::Loop const& loop)
{
   // A future<void>, like this one, has no T to hand over: ask for the value_view.
   loop.timeout(0.5).then
     ([] (efl::eina::value_view) { std::cout << "half a second\n"; },
      [] (Eina_Error err) { std::cerr << ::eina_error_msg_get(err) << "\n"; });
}
```

The success handler takes the `T` the `.eo` file declared, and Eina checks that the
value really is one before calling it; a handler that takes `efl::eina::value_view`
instead gets whatever arrived, which is what a `future<void>` needs. The error handler
is called for a failure and for a cancellation, which arrives as `ECANCELED`, and also
for a value of the wrong type, which arrives as `EINVAL`. One of the two runs, never
both.

### Callbacks that answer with a future

Two callbacks EFL calls into return a future: `Efl.Filter_Model.filter` and
`Efl.Ui.View_Model.property_logic_add`. A lambda that returns a future is accepted for
both. `Efl.Filter_Model` is still `@beta`, so define `EFL_BETA_API_SUPPORT` before
including its header. `efl::eina::value(bool)` makes a real `bool` value, which is what
the filter model wants its answer to hold:

```c++
// Needs EFL_BETA_API_SUPPORT defined before this include: Efl.Filter_Model is @beta.
#include <Ecore.hh>

void keep_everything(efl::Filter_Model filter, Eina_Future_Scheduler* scheduler)
{
   filter.filter_set([scheduler] (efl::Filter_Model, efl::Model)
     {
        efl::eina::promise<bool> p(scheduler);
        efl::eina::future<bool> answer = p.future_get();
        p.resolve(efl::eina::value(true));
        return answer;
     });
}
```

Here the answer is known at once; a filter that has to wait for something keeps the
promise somewhere and resolves it later.

### Making your own future, and what happens when nobody wants it

`efl::eina::promise<T>` is the writing end. It needs to know which loop runs the
handlers of its future, and `efl::ecore::future_scheduler_get(loop)` says so, without
a raw `Eo*` in sight. What the binding adds to a plain promise is a cancel hook: a
callable that runs, once, when whoever holds the future gives up on it. That is where
a request gets freed or a timer stopped, because the producer is the only one who
knows how.

```c++
#include <Ecore.hh>

struct request
{
   explicit request(efl::Loop const& loop)
     : answer(efl::ecore::future_scheduler_get(loop), [this] { abort(); })
   {}
   request(request const&) = delete;       // the hook holds `this`: it must not move
   request& operator=(request const&) = delete;

   void abort();                           // free the connection: nobody wants it
   void finished(int status)               // the producer's side
   { answer.resolve(efl::eina::value(status)); }

   efl::eina::promise<int> answer;         // hand out answer.future_get() once
};
```

The hook runs whenever Eina cancels the promise from the other end: the future is
given up on, the loop is torn down with the promise still pending, or the future could
not be made. It does not run when the producer resolves or rejects the promise, nor
when the promise is destroyed unanswered: in those cases the producer is the one ending
things and already knows. A promise destroyed unanswered rejects its future with
`ECANCELED`, so a waiter is never left waiting. The hook is called from C, so an
exception it throws is caught and logged at error level, not propagated.

### `co_await`, for C++20 consumers

EFL is built as C++11 and stays that way. Coroutines need C++20, and they are opt-in
per translation unit: the headers declare `co_await` on a future, and
`efl::eina::task` and `efl::eina::latest` below, only when the compiler defines
`__cpp_impl_coroutine`, so a translation unit built as C++11 sees none of it and is
unaffected, and another in the same program may use it. The failure of a future is
thrown, as `efl::eina::system_error` carrying the `Eina_Error`, because a coroutine
reads as straight-line code and an exception is where an error belongs in one.

What `co_await` hands back depends on the future. A `future<void>` hands back nothing.
A `future<T>` whose `T` an `Eina_Value` can hold (numbers, strings) hands back the `T`.
Any other `T` (an object, a struct, a range, a `value_view`, and what
`efl::eina::all` and `efl::eina::race` resolve to) hands back an owned
`efl::eina::value` holding what the future resolved to, to be read with
`efl::eina::get<U>` or wrapped in a `value_view`. A future that holds nothing, which is
what a C call returns when it could not make one, is not a success: `co_await` on it
throws `EINVAL`.

```c++
#include <Ecore.hh>
#include <Efl_Ui.hh>

efl::eina::task<void> blink(efl::Loop loop, efl::ui::Textbox text)
{
   try
     {
        co_await loop.timeout(0.5);
        text.text_set("done");
     }
   catch (efl::eina::system_error const& e)
     {
        text.text_set(e.what());
     }
}
```

`efl::eina::task<T>` is the coroutine type for this. It is lazy (the body does not run
until `task::start()` is called, or an outer task awaits it), it is move-only, and it
owns its frame, so the caller must keep the task alive for as long as it should run:
`blink(loop, text);` on its own destroys the task at once and nothing ever runs.
Keep it in a member (or in an `efl::eina::latest`, below) and start it:

```c++
struct blinker
{
   efl::eina::task<void> running;

   void go(efl::Loop loop, efl::ui::Textbox text)
   {
      running = blink(loop, text);
      running.start();
   }
};
```

Awaiting a task inside another gives its result, or throws what it threw. The task is
consumed by that, as a future is: `co_await std::move(t)` moves `t` into the awaiting
task, which owns it from then on, so destroying the awaiting task destroys the awaited
one, wherever it is suspended. Awaiting one that is already running throws
`std::logic_error` and leaves it alone: whatever started it owns it, and may end it, or
outlive the awaiting task. A task that has ended can be awaited for its outcome.
Awaiting an empty task throws `std::logic_error` too.

### Cancelling is letting go

The reason to use a task rather than a bare coroutine is that cancelling one is not a
thing you call, it is a thing you stop holding. Destroying a task destroys its frame,
which runs the destructors of everything in scope as on any return, and destroys the
awaiter of the future it was suspended on, which cancels that future, which runs the
promise's cancel hook, which frees the request. (A future handed to a task that never
started is not cancelled, only dropped: the cancelling happens once the body awaits
it.) The chain needs no help from the
application, and it leaves no flag to check for "is this answer still the one I
asked for": a task that was replaced does not exist, so it cannot resume.

`efl::eina::latest` holds one task at a time and applies exactly that. `run` destroys
the old task before it starts the new one, so the old search has been undone before the
new one touches anything, with one exception: when `run` is called from inside the
running task itself, that task cannot be destroyed under its own feet, and its body
goes on until its next suspension or its end, which is after the new task has started.
`finder` below is a type of three members and the whole of a search box:

```c++
#include <Ecore.hh>
#include <Efl_Ui.hh>
#include <string>

struct finder
{
   efl::Loop loop;
   efl::ui::Textbox status;
   efl::eina::latest searching;     // last: destroyed first, cancelling the search

   efl::eina::task<void> search(std::string city)
   {
      co_await loop.timeout(0.4);              // wait for a pause in the typing
      status.text_set("Looking up " + city);
      // co_await the request here: a new search destroys this one, and
      // the request it waits on goes with it.
   }

   void typed(std::string text) { searching.run(search(text)); }
};
```

Keep the `latest` as the last member of the object that owns the widgets the tasks
touch: members are destroyed in reverse order, so the search is cancelled while
everything it uses is still alive.

### Shutting down with tasks suspended

Cancelling by letting go is what ends a task in normal use, but the libraries can end
first. When the loop is torn down, which happens inside `ecore_shutdown()` once the
references the application holds on it are gone, Eina
cancels every future still pending on its scheduler, and a task suspended on one is
resumed with `ECANCELED` right there: its `catch` blocks and the destructors of what it
holds run inside `ecore_shutdown()`, so user code can run during teardown, and must
not count on the rest of the application being intact. The cancellation is not
reported as an error. The converse is what to avoid: destroying a task after
`eina_shutdown()` calls `eina_future_cancel` on a future Eina no longer holds, when
nothing resumed the task before. Destroy tasks, and the `latest` that holds them,
before the libraries are shut down.

## Ownership at the boundary

`efl::eo::concrete` and everything generated from it hold an `Eo*` with value
semantics, and those semantics are right in every direction but one:

| operation | what happens to the refcount |
|---|---|
| copy construct, copy assign | takes a reference |
| move construct, move assign | transfers, source becomes null |
| destruct | drops a reference |
| `T(efl::eo::borrow, eo)` | takes a reference, drops it later |
| `T(efl::eo::adopt, eo)` | takes nothing, drops one later: the caller's reference is handed over |
| **`T(eo)`, the bare raw `Eo*` constructor** | **takes nothing, drops one later** |

The last row is the trap, and it is the same as the one above it with the name taken
off. `explicit concrete(Eo* eo)` *steals*: it does not reference the object it is
handed, but the destructor unreferences it anyway. So wrapping an object you created
is correct, and wrapping an object you merely borrowed is an over-release that
surfaces later, somewhere else, with nothing at the call site to warn you.

The two tagged forms exist so that the call site says which of the two it means.
Borrowing is the one to get right, and `efl::eo::borrow` does it:

```c++
#include <Ecore.hh>

// The main loop belongs to the loop, not to us. Borrowing takes a reference of our
// own, so the one the wrapper drops when it dies is ours.
efl::Loop loop(efl::eo::borrow, ::efl_main_loop_get());
```

The rule to carry: **say which one you mean.** An object you were handed a reference to
(it came out of `efl_add`, say, or out of a getter that transfers ownership) is
`adopt`; an object you only reached (the main loop, the object of an event, the result
of a getter that does not transfer) is `borrow`. A wrapper that came out of another
wrapper by value is already yours and needs neither. Leave the bare `Eo*` constructor
to generated code.

Two more places where the binding has to be told about ownership:

`efl::eo::class_of<T>()` is the `efl::Class` of a generated wrapper type, for the
methods that take a class, such as an item class for a factory. A class is not an
object and is not reference counted, so there is nothing to borrow and no raw
`Eo_Class*` to reach for:

```c++
#include <Efl_Ui.hh>

efl::Class button_class = efl::eo::class_of<efl::ui::Button>();
```

`efl::eo::concrete::_delete()` deletes the object through its wrapper, giving up the
wrapper's reference as it does. Letting go of a wrapper is not the same thing: an
Elementary window lives until it is deleted, so a window held by a wrapper that is
simply destroyed is still there, and a window that is deleted while some other wrapper
still holds a reference is a zombie. An object that owns its window therefore deletes
it with `_delete()`, once, and does not hand out copies that outlive it. Event handlers
are connected with the four-argument `efl::eolian::event_add(event, object, context, fn)`
and held as `efl::eolian::scoped_signal_connection`, so that the connection is cut when
the context is invalidated or the handle goes, whichever comes first, and the order of
the members is the order of the teardown.

`window_owner` below shows the order of the teardown:

```c++
#include <Efl_Ui.hh>
#include <vector>

struct window_owner
{
   efl::ui::Win win;
   std::vector<efl::eolian::scoped_signal_connection> handlers;

   window_owner() : win(efl::eo::instantiate)
   {
      handlers.push_back(efl::eolian::event_add
        (efl::ui::Win::delete_request_event, win, win,
         [] (efl::ui::Win) { /* ask the loop to quit */ }));
   }
   ~window_owner()
   {
      handlers.clear();             // cut the handlers before the window goes
      win._delete();
   }
};
```

### Event connections and their lifetime

`efl::eolian::event_add(event, object, fn)`, and every generated `*_event_cb_add`
that calls it, connects `fn` for as long as `object` is valid. When the emitter is
invalidated (it loses its parent, or its last reference is gone) the callback is
removed and the closure is freed, so a lambda that captured a `std::shared_ptr` (or
anything with a destructor) gives it back without anyone disconnecting, and a lambda
that captured its own emitter does not keep it alive. The closure is freed after the
user handlers of `invalidate` (they run first). A connection to `del` or `destruct` is
freed at `destruct`, after those handlers, which still run once. A handler may
disconnect itself or delete its emitter while it runs: the closure is kept for that
call and freed after it.

What is given up: once an object is invalidated, handlers connected this way are no
longer called for the events it emits afterwards, except `del` and `destruct`.

An object that is already invalidating (the call comes from its own `invalidate`
handler) or invalidated but still referenced takes no new connection but to `del` and
`destruct`: nothing is connected, the returned handle is already cut and the closure is
freed at once.

Two rules follow. An object with no parent whose handler captures it by value is a
cycle (the closure holds a reference, so the object is never invalidated): capture an
`efl::eo::wref` instead, or use the object the handler is given as its argument. And a
`del` or `destruct` handler must use its argument, not a captured wrapper of the
emitter, which would be released while the emitter is being destroyed.

The `signal_connection` it returns is optional and holds no reference on the
emitter: forgetting it neither leaks nor keeps the object alive. Keep it to cut the
connection earlier. Copies of it, and any number of `scoped_signal_connection` made
from it, may all disconnect: the first one wins and the others, and a disconnect after
the emitter is gone, do nothing.

The four-argument form adds a context and is cut by whichever comes first: the
context being invalidated, the emitter being invalidated, or a handle disconnecting. In
every case the closure is freed and the registration on the context removed.

Migration, for code outside this tree: closures used to outlive their emitter (they
were freed only by an explicit `disconnect()`), and a kept `signal_connection` held a
strong reference on the emitter. Neither is true any more. Code that relied on a
connection keeping its object alive must hold the object itself; code that disconnected
by hand needs no change, and doing it twice, or from several copies, is now safe.
A closure is never called after its emitter is gone.

## Checking that construction succeeded

EFL constructors refuse to finalize rather than build an object that cannot work, and
`efl_add` returns `NULL` when they do. On the C++ side that lands in the wrapper, and
the wrapper is falsy:

```cpp
efl::ui::Win win(efl::eo::instantiate);
if (!win)
  return;                       // the construction was refused
```

`efl::eo::concrete` has an `explicit operator bool` for exactly this. There is no
exception and no assertion: a refused construction is a value you can test, in
keeping with the rest of the binding being value-semantic.
