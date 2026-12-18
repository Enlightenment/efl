# The Eolian language

Eolian is the interface definition language EFL classes are written in. A `.eo` or
`.eot` file declares types, classes, their methods and properties, and the eolian
generator turns that into C headers, C dispatch code, and the database that binding
generators read.

This is a reference for the language itself. It is hand-written and describes every
keyword the lexer accepts (`src/lib/eolian/eo_lexer.h`); `scripts/check-grammar-doc.py`
fails the build if a keyword exists that this file does not mention.

For the rules that apply specifically to *stable* API — which types are allowed, what
`@since` means, what a binding is entitled to assume — see the conventions document that
governs the API, and `doc/eolian-c-conventions.md` for the C the generator produces.

## 1. Files

Two extensions, and the difference matters:

| | |
|---|---|
| `.eo` | declares exactly one class, and may declare types alongside it |
| `.eot` | declares types only, no class |

A file is named after what it declares, lowercased with dots turned into underscores:
`Efl.Gfx.Buffer` lives in `efl_gfx_buffer.eo`.

### Pulling in other files

```eo
import efl_gfx_types;      // record a dependency, and use its declarations
parse  efl_ui_types;       // use its declarations without recording a dependency
```

`import` is what you almost always want. `parse` reads the file so its names resolve but
does not record the dependency, which matters only to tooling that walks the dependency
graph.

### Unit header

A file may open with a header block, before anything else:

```eo
#version 1;
```

`#version` selects the language version the file is written against. It is the only
header keyword, and it is a syntax error anywhere but the header.

## 2. Documentation

Documentation is written in `[[double square brackets]]` and attaches to whatever
precedes it, or to the enclosing block when it is the first thing inside it.

```eo
@property size {
   [[The size of the thing.

     A blank line starts the description; everything after the first
     paragraph is detail rather than summary.

     @since 1.30
   ]]
}
```

Inside a doc block:

| Syntax | Meaning |
|---|---|
| `@Efl.Ui.Button` | a reference to another declaration; `@.method` refers within the current class |
| `$name` | a parameter, value or literal, rendered as code |
| `$true`, `$false`, `$NULL` | the usual literals, rendered as code |
| `@since 1.30` | the version this entity became stable |

Two rules the parser enforces and that cost time when forgotten:

- **`@since` must be the last thing in the block.** Anything after it is reported as
  "mangled documentation".
- **Doc references do not work in `.eot` files** parsed through
  `eolian_state_all_eot_files_parse()`. Write the name without the `@`.

## 3. Types

### Builtin scalar types

Integers, in the spellings eolian accepts:

```
byte ubyte  short ushort  int uint  long ulong  llong ullong
int8 uint8  int16 uint16  int32 uint32  int64 uint64  int128 uint128
size ssize  intptr uintptr  ptrdiff
```

And the rest:

```
float double   bool   char   time   void
```

`time` is a calendar time, `void` is the absence of a value (a method with no return, an
event with no payload).

### Builtin string and buffer types

| Type | C | Notes |
|---|---|---|
| `string` | `const char *` | borrowed, NUL-terminated |
| `mstring` | `char *` | mutable; usually `@move` |
| `stringshare` | `Eina_Stringshare *` | refcounted interned string |
| `strbuf` | `Eina_Strbuf *` | growable string buffer |
| `binbuf` | `Eina_Binbuf *` | growable byte buffer |
| `slice<T>` | `Eina_Slice` | a borrowed, read-only run of `T` |
| `rw_slice<T>` | `Eina_Rw_Slice` | the writable counterpart |

A slice's `len` is in **bytes**, not elements — `EINA_SLICE_ARRAY()` computes it for you.

### Builtin container types

| Type | C | |
|---|---|---|
| `array<T>` | `Eina_Array *` | |
| `iterator<T>` | `Eina_Iterator *` | forward-only, single pass |
| `accessor<T>` | `Eina_Accessor *` | random access by index |
| `future<T>` | `Eina_Future *` | a value that will arrive later |
| `list<T>` | `Eina_List *` | **banned in stable API** |
| `hash<K, V>` | `Eina_Hash *` | **banned in stable API** |

### Other builtins

| Type | Meaning |
|---|---|
| `any_value` | an `Eina_Value` by value |
| `any_value_ref` | an `Eina_Value *` |
| `event` | an event handle |
| `function` | a callback; expands to `(data, cb, free_cb)` in C |
| `ptr(T)` | a pointer to `T` |
| `void_ptr` | `void *`; **banned in stable API** |
| `__undefined_type` | a placeholder for something not expressible; **banned in stable API** |

A builtin is more than a spelling convenience: it is the marker that says *every binding
implements this natively*. Reaching for an `@extern` struct where a builtin exists tells
every generator it is on its own.

### Type aliases

```eo
type Efl.Ui.Something: int;               // a named alias
type @extern Eina.Rectangle: __undefined_type;   // declared elsewhere in C
type @free(free_it) Handle: ptr(void);    // with a free function
```

### Structs

```eo
struct Efl.Gfx.Buffer_Plane {
   [[One plane of a buffer. @since 1.30]]
   pixels: slice<ubyte>;   [[This plane's memory.]]
   stride: int;            [[Length in bytes of one row.]]
   size: Eina.Size2D;      [[This plane's dimensions.]]
}

struct @extern Eina.Rect;              // declared in C, opaque here
struct @free(thing_free) Thing { ... }  // with a free function
```

Struct fields take `@by_ref`, `@move` and `@nullable` (see §7).

### Enums

```eo
enum Efl.Gfx.Buffer_Access_Mode {
   [[Graphics buffer access mode. @since 1.30]]
   none = 0x0,  [[No access.]]
   read = 0x1,  [[Read access.]]
   write = 0x2, [[Write access.]]
}

enum Something {
   legacy: ELM_SOMETHING;   // prefix for the generated legacy names
   first,
   second,
}
```

Values may be given explicitly or left to run from 0. `legacy:` sets the C prefix for
generated legacy constants.

### Constants

```eo
const Efl.Version_Major: int = 1;
```

### Errors

```eo
error Efl.Model_Error_Not_Supported ("Operation not supported");
error @beta @c_name(EFL_MODEL_ERROR_X) Efl.Model_Error_X ("...");
```

An error declaration produces an `Eina_Error` value. It takes `@extern`, `@beta` and
`@c_name`.

## 4. Classes

Four kinds:

| Keyword | What it is |
|---|---|
| `class` | a concrete, instantiable class |
| `abstract` | a class that cannot be instantiated on its own |
| `mixin` | adds behaviour and may carry data, mixed into a class |
| `interface` | a contract with no data of its own |

```eo
class Efl.Ui.Button extends Efl.Ui.Layout_Base implements Efl.Ui.Clickable,
                                                          Efl.Text
{
   [[A button. @since 1.30]]
   c_prefix: efl_ui_button;
   event_c_prefix: efl_ui_button;
   data: Efl_Ui_Button_Data;
   implements { ... }
   constructors { ... }
   methods { ... }
   events { ... }
   parts { ... }
   styles { ... }
}
```

### Inheritance keywords

| Keyword | Meaning |
|---|---|
| `extends` | the single parent class |
| `implements` | interfaces and mixins this class provides |
| `composites` | interfaces provided by an object this one holds, not by itself |
| `requires` | interfaces a class using this mixin must already provide |

### Class body keywords

| Keyword | Meaning |
|---|---|
| `c_prefix` | prefix for generated C function names |
| `event_c_prefix` | prefix for generated event constant names |
| `data` | the C type of the class's private data, or `null` for none |
| `implements` | the block listing which inherited members this class defines |
| `constructors` | which parent constructors must be called |
| `constructor` | declares a constructing method |
| `destructor` | declares the destructor |
| `methods` | the block of methods and properties |
| `events` | the block of events |
| `parts` | the block of named sub-objects |
| `styles` | the block of theme styles the class accepts |

`data: null` says the class carries no private data. It is required, not optional — a
class that stores nothing must say so.

Each entry of a `constructors` block names a function and may carry qualifiers, in any
order:

```eo
constructors {
   .win_name @construct_only;
   .win_type @optional @construct_only;
}
```

`@optional` lets `efl_add` callers omit the call. `@construct_only` makes the function
legal only during construction, inside `efl_add` and before the object is finalized: the
generated C function logs an error and does nothing when called on a finalized object.
An object is only marked finalized once every `finalize` implementation, the class's own
and its parents', and the `efl_add` construction block have run, so all of those may
call construct-only functions. The restriction applies to a property's setter (the getter
is always callable) or a method, and only to a function the class declares itself.
Each qualifier may be given once.

`@since(1.30)` records the release in which the entry first reached the
constructors of a released class, as `MAJOR.MINOR` and nothing else (`1`,
`1.30f` and `1.30.1` are errors). It changes nothing in the generated C. A
binding that turns the constructors into positional parameters, as the C# one
does, can use it to keep the parameters of earlier releases where they were.

```eo
constructors {
   .win_name @construct_only;
   .win_type @optional @construct_only;
   .accel @optional @construct_only @since(1.30);
}
```

The C# binding orders the parameters of a generated constructor by the `@since` of
their entries, an entry without one counting as the oldest, and for entries of the
same release the class's own before those of the classes it inherits from. The
required parameters stay first. The setters the constructor calls run in the same
order, so an option added later is applied after the older ones. A parameter added
by a later release therefore never moves one that a program could already pass by
position.

What an entry has to carry is the release in which it first reaches the *stable*
signature of a released class, which is not always the release that wrote it:

* an entry added to the constructors block of a class that has been released;
* an entry whose function was `@beta` and is made stable: beta functions are not
  part of the stable signature, so the entry reaches it when the `@beta` goes, whatever
  the age of the function (`Efl.Ui.Win.accel_preference`, as a constructor option of a
  window, takes `@since` of the release that drops its `@beta`);
* the entries of a class with a constructors block inserted into the hierarchy of
  released classes, which reach every class below it. Mixins cannot have constructors,
  so only classes and abstract classes do this.

An entry without `@since` counts as the oldest: on a released class it takes the place of
the shipped entries, and the parameters after it move. The entries of a class that is itself
new in the release, and that no released class inherits from, need none.

The `eolian-mono-ctor-signatures` test catches an entry that should have carried one: it
keeps the constructor parameters of the stable classes as the last release shipped them
(`src/tests/efl_mono/constructor_signatures.txt`), and fails when a class does not start
with the recorded ones any more. The list is rewritten for a release with
`ninja -C build update-mono-ctor-signatures`.

A refused call returns the default declared in the `.eo` file (`return: bool (false)`),
exactly as a call that cannot be resolved does, so give a construct-only function a
default that reads as failure. A function returning `Eina.Error` (or an alias of it)
that declares no default returns `EPERM` instead of 0, both when the call is refused
and when it cannot be resolved, as neither is a success; an explicit default always
wins. Setting the property through reflection returns `EPERM` too.

## 5. Methods and properties

### Methods

```eo
methods {
   do_something @protected @const {
      [[Does something.]]
      params {
         @in name: string;              [[What to do it to.]]
         @out result: int;              [[Filled in on success.]]
         @inout budget: int;            [[Reduced by what was spent.]]
      }
      return: bool; [[$true on success.]]
   }
}
```

Parameter directions are `@in` (the default), `@out` and `@inout`.

### Properties

A property is declared once and generates up to two C functions. The six lists:

```eo
@property size {
   [[Doc for the property as a whole.]]
   get {
      [[Doc for the getter only.]]
      return: bool; [[Getter-specific return.]]
   }
   set {
      [[Doc for the setter only.]]
      return: bool; [[Setter-specific return.]]
   }
   keys {
      part: string;   [[Which part. A key is an input to both halves.]]
   }
   values {
      sz: Eina.Size2D; [[The value itself.]]
   }
}
```

- `keys` are inputs to both getter and setter — the index of an indexed property.
- `values` are the property's value: outputs of the getter, inputs of the setter.
- Declaring only `get { }` makes it read-only; only `set { }` makes it write-only.
- A getter with exactly one value **returns** it rather than filling an out-parameter.
  This is a convention every binding generator must implement.

### The implements block

```eo
implements {
   Efl.Object.constructor;
   Efl.Gfx.Entity.size { get; set; }
   Efl.Gfx.Entity.position { set @auto; }
   Efl.Ui.Widget.theme_apply;
   class.destructor;
}
```

`@auto` generates a trivial accessor that reads or writes the private data field
directly. `@empty` generates an implementation that does nothing. Both attach to a
property half, or to the whole implement to apply to both. Eolian's grammar cannot split
them across the two halves of one property in a single statement.

## 6. Events

```eo
events {
   clicked: void;                         [[Nothing to pass.]]
   changed: Efl.Gfx.Entity @nullable;     [[The new value, or $NULL.]]
   pressed @hot @protected: Efl.Input.Key; [[Cannot be frozen.]]
   restarted @restart: void;
   value_changed @notify(value): void;                    [[The `value` property may have changed.]]
   resized @notify(Efl.Gfx.Entity.size) @deferred: void;
}
```

| Qualifier | Meaning |
|---|---|
| `@beta` | not stable API |
| `@hot` | cannot be frozen by event freezing |
| `@restart` | restarts event propagation |
| `@notify(name, ...)` | the event is emitted when the value of one of these properties may have changed, whatever the cause; a consumer re-reads the getter and compares. Not every change is guaranteed to raise the event (`changed,user` only fires for user edits, for example). Each name is a property of the class or of a class it inherits or extends, or a qualified `Class.Name.prop`. Each must have a public getter and no keys, be non-beta when the event is stable, and appear once. Since 1.30 |
| `@deferred` | the change is confirmed asynchronously, after the setter may have returned. Only valid together with `@notify`. Since 1.30 |
| `@private`, `@protected` | scope |
| `@nullable` | the payload may be `NULL` — goes *after* the type, since it describes the payload |

## 7. Annotations

Every `@` keyword, and what it means.

### On classes, types and declarations

| Annotation | Applies to | Meaning |
|---|---|---|
| `@beta` | classes, types, methods, properties, events, struct fields | not stable API; hidden unless `EFL_BETA_API_SUPPORT` is defined |
| `@extern` | types, structs, errors | declared in C elsewhere; eolian generates no definition |
| `@c_name(NAME)` | types, structs, enums, errors, classes | override the generated C name |
| `@free(func)` | types, structs | the function that releases a value of this type |

### On methods and properties

| Annotation | Meaning |
|---|---|
| `@protected` | callable by subclasses, not by applications |
| `@private` | internal |
| `@deprecated` | one of two members kept side by side for compatibility, because a stable member cannot be renamed, and this one is the one to stop using. The generated C declaration carries `EINA_DEPRECATED`, so C callers are warned and keep working, and `eolian_function_is_deprecated` reports it; what a binding does with such a member is the binding's choice. Once per method or property, in any order with the other qualifiers. Not the same as `@beta` |
| `@const` | does not modify the object |
| `@static` | no object receiver; a package-level function |
| `@pure_virtual` | declared here, implemented by whoever inherits |
| `@property` | introduces a property rather than a method |
| `@auto` | in an `implements` block: generate a trivial accessor |
| `@empty` | in an `implements` block: generate a do-nothing implementation |
| `@get`, `@set` | select a property half |

### On parameters, returns, values and struct fields

| Annotation | Meaning |
|---|---|
| `@in`, `@out`, `@inout` | parameter direction |
| `@by_ref` | passed by reference rather than by value |
| `@move` | ownership passes to the receiver, who must free it |
| `@optional` | may be omitted; trailing parameters only |
| `@nullable` | `NULL` is a meaningful value here |
| `@no_unused` | the caller must not discard the return value |
| `@const` | the pointed-to value is not modified |

`@nullable` says nothing about representation: a nullable `Efl.Object` return is still
`Efl_Object *`, so an existing signature can gain the annotation without any consumer
noticing. It requires a type that can actually be `NULL` — a string, a class handle, or a
value type taken `@by_ref`. Annotating a by-value `int` is an error, because there is no
`NULL` for it to be.

## 8. Parts

```eo
parts {
   icon: Efl.Ui.Button_Part_Icon; [[The icon shown beside the label.]]
}
```

A part is a named sub-object reachable through `efl_part(obj, "icon")`. Declaring it
tells bindings the name exists and what class comes back.

### Styles

```eo
styles {
   busy_bar; [[A bar sliding along the bottom edge while busy.]]
   busy_spinner @beta; [[A spinner. Not stable yet.]]
}
```

A style is a theme variant, a name the theme has a group for, that the class accepts as
its `style` property. Each entry is a name, an optional `@beta`, a `;` and its
documentation. A name appears once in a class: a second declaration is an error, as it
would be the one variant described twice. `eolian_class_styles_get` lists them, and the
C header gets a constant named after the class and the style
(`EFL_UI_TEXTBOX_STYLE_BUSY_BAR`, `"busy_bar"`); the constant of a `@beta` style is
wrapped in `#ifdef EFL_BETA_API_SUPPORT`. The documentation of a style may carry its
own `@since`, which in a stable style must be a valid EFL version (1.22 or higher in the
tree); without one the style takes the `@since` of its class. The block, like every
other, appears once in a class.

## 9. Literals

`true`, `false`, `null`, integers, floats, characters and strings, plus `.` and `:` for
qualified names.

## 10. Reserved words

`class`, `const`, `enum`, `return`, `struct` and the keywords above fill the token's
keyword field but remain usable as identifiers — eolian resolves by position, not by
reserving the word.
