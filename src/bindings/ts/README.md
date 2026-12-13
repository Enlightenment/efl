# EFL TypeScript binding

Reactive TypeScript/TSX bindings for the unified EFL API (`Efl.Ui.*`), for
Bun and Node. An application is a [Solid](https://www.solidjs.com/)
component tree whose elements are EFL widgets:

```tsx
import { createSignal } from "solid-js";
import { mount, stop } from "@enlightenment/efl";

const [target, setTarget] = createSignal(21);

const app = mount(() => (
  <win
    text="Thermostat"
    size={[360, 200]}
    onDeleteRequest={() => {
      app.dispose(); // destroy the windows,
      setImmediate(stop); // then release EFL after one more ecore pass
    }}
  >
    <box>
      <textbox editable={false}>Target: {target().toFixed(1)} C</textbox>
      <slider
        rangeLimits={[16, 28]}
        rangeStep={0.5}
        rangeValue={target()}
        onRangeValueChange={setTarget}
      />
      <button onClicked={() => setTarget(21)}>Reset</button>
    </box>
  </win>
));
```

A component body runs once. Each reactive expression updates exactly the
native property it feeds, and nothing else is touched.

**Status: the API of this binding is beta in EFL 1.30.** Element names,
property keys and the controlled-input rules may still change before it is
declared stable.

The binding is a Node-API addon (`efl_native.node`) that hosts the ecore main
loop inside the JavaScript runtime, plus a Solid universal renderer. The
addon glue, the element metadata and the JSX types are generated at build time
from the Eolian files by `eolian_ts` (`src/bin/eolian_ts`), so the binding
follows the EFL API without hand-written tables.

## Using it

### Install

Build EFL with the binding enabled and install it:

```sh
meson setup build -Dbindings=cxx,ts
ninja -C build
meson install -C build
```

The Node.js headers (`node_api.h`) are needed at build time. They are looked
up in `/usr/include/node`; use `-Dts-node-api-include=<dir>` for another
location. Bun is optional for building the package, but see "Running": Node
needs it to bundle the application.

This installs the npm package to `<libdir>/efl-ts-1/` (for example
`/usr/lib/x86_64-linux-gnu/efl-ts-1/`) and an `efl-ts.pc` file. Pack it and add
the tarball to a project, together with Solid, which the application depends
on itself (`solid-js` and `babel-preset-solid` are peer dependencies of the
package, so the project has exactly one Solid runtime):

```sh
(cd $(pkg-config --variable=package_dir efl-ts) && bun pm pack --destination "$OLDPWD")
bun add file:enlightenment-efl-<version>.tgz solid-js babel-preset-solid
```

With npm (checked with Node 20):

```sh
npm pack $(pkg-config --variable=package_dir efl-ts)
npm install enlightenment-efl-<version>.tgz solid-js babel-preset-solid
```

Use the tarball, not `bun add file:<package dir>`: Bun then symlinks the
installed files, resolves the package's imports from their real path, where
the project's `solid-js` is not visible, and loads a second Solid runtime.
Signals then silently never update (see the known limits).

The installed addon has no `RUNPATH`: if EFL is installed outside the
loader's search path, set `LD_LIBRARY_PATH` to its libdir. The package ships
the TypeScript sources, so the project needs no build step of its own beyond
the Solid compiler described below.

### Running

TSX has to be compiled by `babel-preset-solid` in universal mode, with
`@enlightenment/efl` as the module name. The package provides this as a Bun
plugin.

```sh
bun --conditions=browser --preload @enlightenment/efl/preload app.tsx
```

`--conditions=browser` is required on both runtimes. Without it Solid loads
its server build and signals silently never update.

- **Bun** runs the `.ts` and `.tsx` sources directly, through the preload
  above.
- **Node** cannot run TypeScript or TSX: bundle the program first, with the
  same plugin, then run the bundle with the same condition. The bundling
  step uses `Bun.build`, so **Bun must be installed at build time** even if
  the program then runs on Node only. This is what
  `src/tests/efl_ts/run.sh` does with `tests/bundle.ts`:

  ```ts
  import { solidUniversal } from "@enlightenment/efl/solid-plugin";
  await Bun.build({
    entrypoints: ["app.tsx"],
    outdir: "dist",
    target: "node",
    conditions: ["browser"],
    plugins: [solidUniversal],
  });
  ```

  ```sh
  node --conditions=browser dist/app.js
  ```

Set `ELM_ENGINE=buffer` to run without a display (tests, CI).

### API

- `mount(() => <win>...</win>)` starts the EFL loop (once) and mounts a tree.
  It returns `{ root, dispose() }`; `dispose()` destroys the windows.
- `stop()` shuts EFL down. Call `app.dispose()` first, then let one ecore
  pass run (`setImmediate(stop)`), as `examples/thermostat.tsx` does.
  `stop()` is safe anywhere, also from inside a handler (`onDeleteRequest`,
  a Quit button), whether ecore is dispatching or the handler runs inside
  another call into EFL: the calls that follow already throw
  `EFL_NOT_STARTED`, and the actual shutdown runs as soon as the EFL code
  underneath has returned. Starting again in that window (`mount` or
  `init()` from the same callback) throws `EFL_SHUTDOWN_PENDING`; start
  again from a later turn instead.
- Handles returned by native getters become dead when their object is
  destroyed. Using one throws an error whose `code` is `EFL_DEAD`. Calling
  into EFL before `mount` or after `stop` throws `EFL_NOT_STARTED`.
- `@enlightenment/efl/testing` has hooks for tests (`emit`, `prop`, `poke`).
  It is not part of the application API.

### Elements

Every regular, non-beta class of `Efl.Ui.*` that is an `Efl.Ui.Widget`
(65 today) is an element. Types for all of them are in
`generated/jsx.d.ts`, so an editor completes element names, properties and
event handlers.

| Eolian | JSX |
|---|---|
| class `Efl.Ui.Spin_Button` | `<spin-button>` (name minus `Efl.Ui.`, lowercased, `_` and `.` become `-`) |
| property `range_value` | prop `rangeValue` (camelCase) |
| event `selected,changed` | prop `onSelectedChanged` (`on` + PascalCase of the name split on `,` and `_`) |
| controlled property `range_value` | prop `onRangeValueChange` (`on` + prop key + `Change`) |

Property values are mapped as follows.

| Eolian | TypeScript |
|---|---|
| `bool` | `boolean` |
| integers, `float`, `double` | `number` |
| `string`, `stringshare`, `mstring` | `string` (a NULL getter result reads as `""`) |
| enum | union of lowercase field names (or `number`); an unknown name throws a `TypeError` listing the valid ones |
| `Eina.Size2D`, `Eina.Position2D` | `[number, number]` |
| `Eina.Rect` | `[number, number, number, number]` |
| struct of the above | `{ field: T, ... }` |
| multi-value property | tuple of the value types, e.g. `rangeLimits: [number, number]` |
| class | `Handle`, in getters and event payloads only |

A value of the wrong type, an unknown enum name or a tuple of the wrong length
throws a `TypeError` that names the class, the property and the expected type,
before any native call is made.

Text children (`<button>Reset</button>`) become the `text` of text-capable
classes. Text inside a container is an error, as in React Native.

Event handlers receive the event payload as their argument, converted with the
same mapping. While the renderer writes a property (initial values, updates
from signals, the write-back of a controlled value), events raised
synchronously by that write are not delivered to handlers: they are echoes of
our own change, not user input.

### Controlled inputs

A few properties change by themselves when the user acts on the widget: a
slider's value, a text field's text, a selection. These are controlled, as
inputs are in React. While an element sets such a property, the widget always
shows the value the element was given. When the user changes it, the binding
calls the `on<Prop>Change` handler with the user's value, and then writes the
element's value back if the application did not accept it. Our own writes
are not reported back.

In the example above, dragging the slider past what the application accepts
snaps it back, also when the application state does not change.

The controlled set is `src/bindings/ts/controlled.txt` (`range_value`, `text`,
`selected`, and a radio group's `selected_value`).

### Parents, children and parts

Children of a `pack` container (`box`, ...) are packed in order. A container
with a single content (`win`, `frame`, `panel`, ...) takes one child. The
`part` prop on a child names the part (slot) of its parent it goes into; it is
required for a container that has neither packing nor a single content
(`<button part="name">` inside it), and optional for the others. It is typed
in `generated/jsx.d.ts` as `part?: string` on every element.

`ref={(el) => ...}` gives the element node. Removing a node from the tree
destroys its native object (children go with their parent); moving one, for
example by reordering a keyed `<For>`, creates and destroys nothing.

### What the adapter absorbs

- A canvas object needs a parent that has a canvas when it is created, but
  Solid builds trees bottom-up. The renderer keeps a mirror of the tree and
  creates native objects when a subtree reaches a live parent, with every
  initial property already known.
- Only construct-only properties can be given to `efl_add()`; everything else
  is set right after creation. The generator takes the list from Eolian.
- Native objects are never read back to learn a value. Reactivity needs no
  per-property change notification: the exception is user input, handled by
  the controlled inputs above.

## Loop hosting

The binding runs the ecore main loop inside the JavaScript runtime without a
change to EFL. The public `ecore_main_loop_select_func_set()` hook receives
everything ecore would block on: its epoll fd, the fds epoll cannot watch and
the next timeout. The hook records them and never blocks. A helper thread
blocks on the recorded set and wakes the JavaScript thread through a
`napi_threadsafe_function`, which runs ecore until it would sleep again.
Writes from JavaScript touch no fd, so each burst of writes requests one
coalesced flush. The calls that can change what ecore waits for (creating,
setting, listening, packing, deleting, emitting) also ask for one dispatch, so
the helper does not sleep on a stale set; plain reads do not.

## Ordering contract

Native events are delivered from inside one ecore dispatch. A dispatch runs
every ecore handler that is ready (timers, fds, events), calls the JavaScript
handlers they trigger, and returns to the JavaScript runtime.

- Handlers run inside the dispatch: all handlers of one dispatch run back to
  back.
- Promise microtasks and `process.nextTick` callbacks queued by a handler run
  after the dispatch returns, not between handlers of the same dispatch.
- A handler that throws is reported as an uncaught exception of the runtime
  (`process.on("uncaughtException")`); the other handlers of the dispatch and
  later events are still delivered.
- Nested ecore main loops are refused. A call that makes ecore enter a
  nested main loop (`ecore_main_loop_begin()` from JavaScript, or from inside
  a handler) is cut short by the loop hook, which asks that loop to quit; the
  inner loop still runs one iteration before it returns. The addon then throws
  an error whose `code` is `EFL_NESTED_LOOP` from the call that caused it.
  The JavaScript loop owns the thread and keeps working afterwards.

## Known limits

- **Signals.** ecore installs process-wide handlers for `SIGCHLD`, `SIGINT`,
  `SIGTERM` and others. The addon saves the runtime's handlers before EFL is
  initialised and restores them afterwards. This is a stopgap, so `ecore_exe`
  child-process events do not work inside a JavaScript runtime: use the
  runtime's `child_process` instead.
- **Nested main loops** are refused (see the ordering contract above). A
  refused `ecore_main_loop_begin()` still runs one inner iteration. Calls that
  trigger one throw `EFL_NESTED_LOOP`, so a modal flow has to be written with
  Promises.
- **Excluded members.** Properties and events the generator cannot map are not
  in the JSX types. They are listed with the reason (property with keys,
  ownership transfer, unsupported type, beta, ...) in `eolian_ts-report.txt`,
  which the build writes next to `meta.ts` (in the build tree,
  `build/src/bindings/ts/`). Beta classes, functions and events are not
  bound at all.
- **`<collection>`** cannot be created bare: `Efl.Ui.Collection` needs a
  position manager before it can be finalized.
- **Controlled values on an empty group.** A `<radio-box>`'s controlled
  `selectedValue` written before the group has radios logs one elementary ERR
  line, then is re-applied once the radios arrive.
- **One Solid runtime.** Signals only update if the renderer and the
  application share one `solid-js`. Install the package from a tarball (or
  from a registry), not with `bun add file:<dir>`, which links the files and
  makes the package load its own copy; a copy that differs in version or
  location has the same effect.
- **Startup.** Babel compiles the TSX when the process starts, which costs
  about a second. Bundling ahead of time (as for Node) removes it.
- **Runtimes.** Tested on Bun 1.3 and Node 20 or later. Other runtimes are not
  supported.
- **Status.** The API is beta in EFL 1.30.

## Developing

Enable the binding and build:

```sh
meson configure build -Dbindings=cxx,ts
ninja -C build
```

This builds the generator (`eolian_ts`), runs it over the Eolian files of the
tree, builds the addon and stages the package in
`build/src/bindings/ts/package/`. The package sources are in
`src/bindings/ts/efl/`, the addon in `src/bindings/ts/native/`.

The tests that use npm packages (Solid, Babel) skip until those are installed
into the staged package. This needs Bun and network access once:

```sh
ninja -C build efl-ts-deps
```

Run the tests:

```sh
meson test -C build eolian_ts            # generator, Check suite
meson test -C build --suite efl-ts       # runtime tests, Bun and Node
meson test -C build efl-ts-controlled-bun  # one test
```

Runtime tests run headless (`ELM_ENGINE=buffer`, `EFL_RUN_IN_TREE=1`) through
`src/tests/efl_ts/run.sh`. A runtime that is not installed has its tests left
out at configure time. `VALGRIND=1` runs the Node variant under valgrind.

`efl-ts-installed` installs EFL into a temporary `DESTDIR` and runs the
thermostat from the installed package, outside the tree. It is skipped unless
`EFL_TS_INSTALLED_CHECK=1`:

```sh
EFL_TS_INSTALLED_CHECK=1 meson test -C build -v efl-ts-installed
```

Do not set `EFL_RUN_IN_TREE` for it: it tests the installed tree. Elementary
finds its engines and themes from the location of the libraries it loaded.

Typecheck the staged package (after `efl-ts-deps`):

```sh
cd build/src/bindings/ts/package && ./node_modules/.bin/tsc --noEmit
```

The example is in `src/examples/efl_ts/`; see the README there.

