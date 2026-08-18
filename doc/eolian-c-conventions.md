# The C API Eolian Generates

This document specifies the mapping from an `.eo` declaration to the C function a
caller must invoke. It exists because that mapping is a convention rather than a
one-to-one translation: several `.eo` constructs expand into a different number of C
parameters than they appear to declare, and a reader who assumes a literal translation
will predict the wrong prototype.

That is not hypothetical. Two independent binding generators, the in-tree C# one and
the out-of-tree ego Go binding, each accumulated hand-maintained blocklists of
functions they believed had a wrong parameter count in the Eolian database. Checked
against the tree, none of them did: every entry was one of the conventions below,
usually the implicit receiver or the callback triplet. `scripts/check-eo-c-fidelity.py`
verifies this over the whole tree and is the executable version of this document.

The authority for all of it is the generator itself, `src/bin/eolian/headers.c` and
`src/bin/eolian/sources.c`. Every prototype quoted below is copied from generated
output in a build of this tree.

---

## 1. Classes

Each class gets one function returning its `Efl_Class`, plus an uppercase macro:

```c
#define EFL_UI_BUTTON_CLASS efl_ui_button_class_get()
EAPI EAPI_WEAK const Efl_Class *efl_ui_button_class_get(void) EINA_CONST;
```

Interfaces use `_interface_get`, mixins `_mixin_get`. The class name is lowercased with
`.` replaced by `_`.

The class type itself is an alias of `Eo`, emitted in an include guard so any header
may declare it:

```c
typedef Eo Efl_Ui_Spotlight_Manager;
```

These getters are declared `EWAPI`, that is `EAPI EAPI_WEAK`: **weak**. A weak
undefined reference does not keep a library in `DT_NEEDED` under `--as-needed`, so
taking the address of one without otherwise using the library may resolve to NULL at
run time.

## 2. The receiver is implicit

An `.eo` method never declares its own object. Every non-static function takes it as
the first C parameter:

```
   theme_apply @protected { return: Eina.Error; }
```
```c
EAPI EAPI_WEAK Eina_Error efl_ui_widget_theme_apply(Eo *obj);
```

The receiver is `const Eo *obj` for property getters and for methods marked
`@const`, and `Eo *obj` otherwise.

**This is the single most common source of "wrong argument count" reports.** A
declaration with N parameters produces a C function with N+1.

## 3. `@static` removes the receiver

A `@static` function belongs to the class, not to an instance, and takes no receiver:

```
   @property app_main @static { get { values { exe: Efl.App; } } }
```
```c
EAPI EAPI_WEAK Efl_App *efl_app_main_get(void);
```

There is no way to tell this from the C prototype alone — `efl_app_main_get()` looks
like a getter whose receiver was forgotten. Generators must consult
`eolian_function_is_static()`. Treating a static function as an instance one produces
a call with a spurious first argument.

## 4. Properties

A property generates up to two functions, suffixed `_get` and `_set`. Both are named
after the property, not the class member:

```
   @property text { set { values { text: string; } } get { values { text: string; } } }
```
```c
EAPI EAPI_WEAK void efl_ui_button_text_set(Eo *obj, const char *text);
EAPI EAPI_WEAK const char *efl_ui_button_text_get(const Eo *obj);
```

Parameter order is: receiver, then `keys` in declaration order, then `values`.

### 4.1 A getter with exactly one value returns it

This is the rule with the widest reach — 684 functions in this tree. A getter whose
`values` block holds exactly one entry, and which declares no `return`, returns that
value rather than taking an out-parameter:

```c
EAPI EAPI_WEAK const char *efl_ui_button_text_get(const Eo *obj);   /* not (Eo *, char **) */
```

### 4.2 A getter that declares a return turns its values into out-parameters

When the getter has its own `return`, or more than one value, every value becomes a
pointer parameter:

```
   @property pointer_position { get { keys { seat: Efl.Input.Device; }
                                     values { pos: Eina.Position2D; } return: bool; } }
```
```c
EVAS_API Eina_Bool efl_canvas_scene_pointer_position_get(const Eo *obj,
                                                        Efl_Input_Device *seat,
                                                        Eina_Position2D *pos);
```

## 5. `function`-typed parameters expand to three C parameters

A parameter whose type is a declared `function` is not one pointer. It becomes a
**triplet** in this order: user data, the function pointer, and a free callback for
the data.

```
   @property format_func { set { values { func: Efl.Ui.Format_Func; } } }
```
```c
typedef Eina_Bool (*Efl_Ui_Format_Func)(void *data, Eina_Strbuf *str, const Eina_Value value);

EAPI EAPI_WEAK void efl_ui_format_func_set(Eo *obj,
                                           void *func_data,
                                           Efl_Ui_Format_Func func,
                                           Eina_Free_Cb func_free_cb);
```

One declared parameter, three C parameters: **+2 each**. The names are the parameter
name with `_data` and `_free_cb` appended.

Nine functions in this tree take function-typed parameters; two of them take two, and
so expand by four. `scripts/check-eo-c-fidelity.py` lists them.

## 6. `@out` and `@inout` are pointers

An `@out` parameter is passed as a pointer to storage the callee fills:

```
   filter_state_prepare @protected { params { @out state: Efl.Canvas.Filter.State;
                                              @in data: void_ptr; } }
```
```c
EVAS_API void evas_filter_state_prepare(Eo *obj, Efl_Canvas_Filter_State *state, void *data);
```

The parameter count does not change; only the level of indirection does.

## 7. Ownership: `@move`

`@move` transfers ownership to the caller (on a return or out-parameter) or to the
callee (on an in-parameter). It is visible in C as an annotation, not a type change:

```
   @property properties { get { values { properties: iterator<string> @move; } } }
```
```c
EAPI EAPI_WEAK Eina_Iterator *efl_model_properties_get(const Eo *obj)
    EFL_TRANSFER_OWNERSHIP EINA_WARN_UNUSED_RESULT;
```

Without `@move` the callee keeps ownership and the caller must not free.

## 8. Events

Each event becomes an `Efl_Event_Description` object plus a macro taking its address:

```c
EAPI EAPI_WEAK extern const Efl_Event_Description _EFL_UI_EVENT_ITEM_CLICKED;
#define EFL_UI_EVENT_ITEM_CLICKED (&(_EFL_UI_EVENT_ITEM_CLICKED))
```

The event name is uppercased with `,` and `.` replaced by `_`, prefixed by the class's
`event_c_prefix` when it declares one. The payload type is whatever the event declares;
`ev->info` points at it.

## 9. Visibility gating

Two independent guards wrap generated declarations, and both must be satisfied before
a declaration exists at all:

- **`@beta`** entities are emitted inside `#ifdef EFL_BETA_API_SUPPORT`. A consumer
  that does not define it sees only stable API.
- **`@protected`** members are emitted inside `#ifdef EFL_<CLASS>_PROTECTED`, one macro
  per owning class, e.g. `EFL_UI_WIDGET_PROTECTED`. Define it only for the classes
  whose protected methods you actually override; needing more than that is a bug in
  the headers, not something a consumer should work around.

A declaration that is "missing" is almost always one of these two guards rather than a
gap in the database.

---

## Checking

`scripts/check-eo-c-fidelity.py` walks every class in `src/lib`, computes the expected
argument count from the Eolian database using the rules above, compares it with the
prototype in the generated header, and fails on any difference it cannot attribute to
§4.1 or §5. Run it after any change to `.eo` files or to the generator.
