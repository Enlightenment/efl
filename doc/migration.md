# Moving to the unified API

Elementary's `elm_*` widgets are frozen: they keep their exact signatures and behaviour,
and they are not going away. The unified `Efl.Ui.*` API is where the work happens now.
This guide collects what changes on the way across, and what changed inside the unified
API itself before it froze.

## Changes inside the unified API, 1.30

Only relevant if you already write `Efl.Ui` code. Nothing here is a legacy break, except
the window content change below; these are shapes that were finalized before they froze.

**A widget can be used, and subclassed, without `EFL_BETA_API_SUPPORT`.**
`Efl.Ui.Widget` implemented mirroring and translation (`Efl.Ui.I18n`, `Efl.Ui.L10n`),
the clipboard and drag and drop (`Efl.Ui.Selection`, `Efl.Ui.Dnd`) and the accessibility
interfaces (`Efl.Access.Object`, `Efl.Access.Component`, `Efl.Access.Widget.Action`), and
all of them were beta: an application that did not opt in to the beta API got widgets it
could not do much with, and could not name what its own widgets implemented. They are
stable now, along with `Efl.Config`, `Efl.Config_Global`, `Efl.Ui.Theme`,
`Efl.Ui.Item_Clickable`, `Efl.Playable` and the focus manager classes a widget composes
(`Efl.Ui.Focus.Manager_Calc`, `Manager_Sub`, `Composition` and `Layer`). The events of
`Efl.Access.Object`, `Efl.Access.Text` and `Efl.Access.Window` stay beta: they are only
reported to the accessibility bridge, and cannot be listened to as Eo events yet. No
stable member of the C API is removed. In C#, the stable classes gain the interfaces they
always implemented.

A class that extends `Efl.Ui.Widget` no longer has to implement `Efl.Ui.I18n.language` and
`Efl.Ui.L10n.l10n_text` to build: `Efl.Ui.Widget` has no text and no language of its own,
and says so.

**Accessible actions are counted, not listed.** `Efl.Access.Action.actions` returned an
`Eina_List` of names, which no binding implements idiomatically, so it is replaced by
`action_count`; the names are `action_name` over `0` to `action_count - 1`, which is what
the list held. A class that mixes in `Efl.Access.Action` can now be written from any
binding.

**Turning screen reader support on has a name.** `Efl.Config_Global.accessibility_enabled`
is the typed spelling of `efl_config_bool_set(cfg, "atspi_mode", EINA_TRUE)`. The string
key still works and is the same setting.

**A widget written outside EFL can tell a screen reader what changed.** The only way to
reach assistive technologies was `Efl.Access.Object.event_emit`, a beta static method taking
an event descriptor and an untyped pointer, which no binding could call. `Efl.Access.Object`
now has protected, typed notifications: `state_notify`, `property_notify`, `bounds_notify`,
`children_notify`, `active_descendant_notify`, `selection_notify`, `visible_data_notify`,
`added_notify` and `removed_notify`, and for text objects `text_caret_moved_notify`,
`text_changed_notify` and `text_selection_notify`. The `efl_access_*_signal_emit` macros of
`efl_access_object.h` are shorthands for them. Under the beta API they needed `EFL_BETA_API_SUPPORT`; they are
stable now, and as the methods are protected they need `EFL_ACCESS_OBJECT_PROTECTED`
defined before the EFL headers instead. They are expressions now, not statements carrying
their own `;`, so the `;` after a call is the caller's. The property to announce is an
`Efl.Access.Property` (`name`, `description`, `role`, `parent`, `value`). `event_emit`,
`event_handler_add` and `event_handler_del` stay beta and leave Eo: they are plain C
functions under the same names, declared with the beta API only.

**A container says which accessible children it has with an iterator.**
`Efl.Access.Object.access_children` returned an `Eina_List`, which stable API cannot carry,
so it stayed beta and a container built outside EFL could not override it. It now returns an
`iterator<Efl.Access.Object>` and is stable: the caller frees the iterator, which owns its
storage, and the objects it yields are borrowed. Code that overrides it, or reads it, has to
move from `Eina_List` to `Eina_Iterator`, as every override in EFL did.

**An image reports a download with Eo events.** `Efl.Ui.Image` loads an `http://`,
`https://` or `ftp://` file and, until now, said how it went only through smart callbacks.
It declares `download,start`, `download,progress`, `download,done` and `download,error`
events now, so a unified-API program, and a C++, C# or TypeScript one, can tell that a
remote image arrived or will not. `Efl.Ui.Image_Zoomable` has declared these four events
since 1.23 and inherits them from `Efl.Ui.Image` now, because `eolian` does not let a
subclass own a name its parent declares. Its `EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_*`
names keep working, and a program built against the old ones keeps getting the events.
In TypeScript the properties of `ElImageZoomable` are the same. In C++ the binding does
not repeat the events of a parent class in its children, so the `download_*_event`
members leave `Image_Zoomable` and are used through `efl::ui::Image`, which it converts
to. In C# `ImageZoomable` keeps
`DownloadStart`, `DownloadProgress`, `DownloadDone` and `DownloadError` and the
`Elm.Photocam.Progress` and `Elm.Photocam.Error` payloads, but the event argument classes
are `ImageDownloadProgressEventArgs` and `ImageDownloadErrorEventArgs` instead of
`ImageZoomableDownload...EventArgs`: a handler typed with the old class has to be
retyped. The `download,*` smart callbacks are called as before.

**Some beta members left `Efl.Ui.Widget` and `Efl.Ui.Image`.** `access_info` and the
`access,changed` event belong to the legacy `elm_access` module, not to the accessibility
a screen reader sees (that is `Efl.Access.Object.i18n_name` and `description`), so they
left Eo; `elm_object_access_info_set()` and the `"access,changed"` smart callback work as
before. `Efl.Ui.Image`'s `drop` event is `Efl.Ui.Dnd`'s `drop,dropped`; the legacy
`"drop"` smart callback keeps its name and its payload.

**A window deletes the content it replaces.** A window follows `Efl.Content` like every
other container. `content_unset` on `Efl.Ui.Win` (and `elm_object_content_unset()` on a
window) gives the content back alive, as `Efl.Ui.Layout` does: it comes with no extra
reference to drop, it is no longer a child of the window, and its parent is the canvas, so
deleting it frees it. The background part does the same. Setting a content over another
one removes the old one first and deletes it: a page swapped out of a long-lived window no
longer piles up hidden until the window ends. An application that means to keep the old
content, to show it again later, must `content_unset` it before it sets the new one.
Setting nothing (`NULL`) deletes the content too; only `content_unset` hands it back
alive. A new content that is packed inside the current one is taken out of it first and
survives, also when it is packed in a legacy `elm_box`, `elm_table` or `elm_grid`; the
rest of the old content is deleted. This also applies to `elm_object_content_set()` on a
window.

**A layout part keeps a content that was packed in the one it replaces.** Setting the
content of a part of an `Efl.Ui.Layout` (also `elm_layout_content_set()` and
`elm_object_part_content_set()`) deletes the content it replaces, as before. When the new
content is packed inside the old one (held by any Eo container, at any depth, or by a
legacy `elm_box`, `elm_table` or `elm_grid`), it used to be deleted together with the old
content: the call still returned true, logged errors, and left the part holding a deleted
object. It is now taken out of the old content first and becomes the content of the part;
the rest of the old content is deleted.

**A widget can say it is busy.** `Efl.Ui.Busy` is a mixin with one property, `busy`, and
its event `busy,changed`, for a search running behind a field, rows loading in a list, an
image being fetched. A busy widget reports the busy state to screen readers, and tells its
theme with the signals `efl,state,busy,on` and `efl,state,busy,off` when it has a theme
object: a `Layout`, a `Button`, a `Textbox`, a `Collection_View` and the items of the list
and grid views, and an `Image` that shows an edje file. A `Win`, an `Image` that shows any
other file and an `Image_Zoomable` have no theme to tell: they only have the state and the
event. `busy` is what the application says, and does not follow a widget's own loading. It
is a hint: a busy widget keeps working and taking input, and busy is independent of
`disabled`. `Efl.Ui.Button`, `Collection_View` (so `List_View` and `Grid_View`),
`Default_Item` (so the list and grid items), `Image` (so `Image_Zoomable`), `Layout`,
`Textbox` and `Win` have it now. Nothing is removed; in C#, C++ and TypeScript these
classes gain the property and the event.

**A canvas object can be given its hints, and a rectangle its colour, when it is created.**
`hint_weight`, `hint_size_min`, `hint_align` and `hint_fill` of `Efl.Gfx.Hint`, and the
`color` of `Efl.Canvas.Rectangle`, are constructor options now, and every widget inherits
the hints. In C nothing changes: they could always be set from the arguments of
`efl_add()`. In C# they are optional constructor parameters (`hintWeightX`,
`hintWeightY`, `hintSizeMin`, `hintAlignX`, `hintAlignY`, `hintFillX`, `hintFillY` and
`colorR`, `colorG`, `colorB`, `colorA`) placed after the ones 1.29 shipped, so a call
that passes a style by position compiles as before, and the classes that
could be created without a parent still can. The values of one option come together:
giving `hintWeightX` without `hintWeightY` throws an `ArgumentException`. The C++ and
TypeScript bindings are unchanged.

**A directory is a stable model, and filters while it is read.** `Efl.Io.Model` is
stable, together with `Efl.Io.Entry_Type`, `Efl.Io.Listing_Content` and
`Efl.Io.Filter_Func`. Which entries become children is decided while the directory is read,
before anything is built or stat()ed for them, and is said when the model is made (`path`,
which is required, `filter_patterns`, `filter_content`, `hidden_files_visible` and
`children_filter_set`, which are construction only and refused afterwards): several globs
stand for one choice, as in "Images (`*.png` `*.jpg`)", and a directory is not refused by
them, so the model can still be navigated. `children_filter_set` takes a path, a name and an
entry type and may run on a worker thread, so it must not touch Eo or the main loop. It
replaces the beta filter that was handed an `Eina_File_Direct_Info`, which no binding could
express: a program that set the old one has to be rewritten. A file that appears while the
directory is watched is told from a directory, so `directories_only` keeps a new folder and
`files_only` refuses it. A model that was listing when its owner went away no longer reads
what was freed. In C#, `Eio` is bound, and `Efl.Io.Model` takes these options as
constructor arguments.

**The eio memory burst limit has a default.** `eio_memory_burst_limit_get()` returns four
megabytes until `eio_memory_burst_limit_set()` says otherwise, where it returned no limit. A
thread listing a directory waits for the main loop once it holds that much, so the memory
of a big listing stays flat instead of growing with the directory, and a listing is no
slower for it. A program that wants the old behaviour calls `eio_memory_burst_limit_set(0)`.

**A stable class does not inherit anything beta.** If you write `.eo` files, `eolian` now
checks that a stable class does not implement, composite or require a beta interface,
mixin or class, as it already refused a stable class with a beta parent. EFL's own build
fails on it; for your `.eo` files it is a warning in this release, and will be an error in
a later one. Mark the class `@beta` as well, or stabilize what it depends on.

**What a widget needs right after it is created can be given to the call that creates
it.** The text of a button, label, check, textbox and list item; the orientation of a box,
slider and spin button; the limits, value and step of a range; `selected` of a check;
`state_value` of a radio; the file and key of an image, background, layout and vector
animation, and the icon of an image; the model, factory and selection mode of a
collection view and a collection; `disabled` of any widget; the content of a scroller,
popup, button, check, list or grid item; and the children of a box and a table are
constructor options now. In C nothing changes: all of these could always be set from the
arguments of `efl_add()`, and still are, but a factory now gives the style and theme it
was told to inside `efl_add()` too, where a unified widget accepts them. A scroller whose
content was given before it was finalized used to keep it outside its pan: it is inside
now. In C# the options are optional constructor parameters, placed after the ones 1.29
shipped (the style, after the orientation of a separator or the name of a window;
`themeKlass`, `themeGroup` and `themeStyle` come after it), so a call that passes a
style by position compiles as before; pass the new ones by name. The
C++ and TypeScript bindings are unchanged.

**A window can be opened, and given its type, title and acceleration, without the beta
API.** `Efl.Ui.Win_Type`, `win_type` and `autohide` are stable. `win_type`, `autodel`,
`autohide`, the title (`Efl.Text.text`) and the acceleration below are constructor options
of `Efl.Ui.Win`: in C they could always be set from the arguments of `efl_add()`, and in C#
they are optional parameters after the name and the style, which keep their place. The
beta property `accel_preference`, a string in the syntax of the configuration
(`"opengl:depth24:stencil8:msaa_mid"`), left Eo for four properties that only exist at
construction:

| `accel_preference` | now |
|---|---|
| `"gl"`, `"opengl"`, `"3d"`, `"hw"`, `"hardware"`, `"accel"` | `accel: Efl.Ui.Win_Accel.hardware` |
| `"none"` | `accel: Efl.Ui.Win_Accel.software` |
| `:depth16`, `:depth24` | `gl_depth: 16`, `gl_depth: 24` (bits) |
| `:stencil1`, `:stencil8` | `gl_stencil: 1`, `gl_stencil: 8` (bits) |
| `:msaa_low`, `:msaa_mid`, `:msaa_high` | `gl_msaa: Efl.Ui.Win_Gl_Msaa.low`, `mid`, `high` |
| `:depth` | `gl_depth: 24` |
| `:stencil` | `gl_stencil: 8` |
| `:msaa` | `gl_msaa: Efl.Ui.Win_Gl_Msaa.low` |

Without `accel` the window follows the configuration, as before. `ELM_ACCEL` and the
`accel_preference_override` option still win over what a window asks for, and
`elm_win_accel_preference_get()` still answers the string. A C# program that passed
`accelPreference:` passes `accel:`, `glDepth:`, `glStencil:` and `glMsaa:` instead.

**A model tells of its children in batches.** This matters if you implement `Efl.Model` or
listen to one. `children,changed` says which indices came, left or moved, in one event for
one logical change; `efl_model_children_steps_index_follow()` and
`efl_model_children_steps_apply()` move what you keep by index through it. The beta events
`child,added` and `child,removed` are gone. The batch carries no child objects: ask for
them with `children_slice_get`. A sort is a reorder step, so a `children,count,changed`
with the same count no longer means that only the order changed.

A model you implement raises `children,changed`, its getters already answering the new
state, and then `children,count,changed` if the count changed. One that raises
`children,count,changed` alone still works: listeners take it that the children changed in
an unknown way and start over, so raise it for every change, a change that keeps the count
included. One that only raised the per-child events has to be changed: `Efl.Filter_Model`
and `Efl.Sorted_Model` over it never show the children it adds.

In C#, `Efl.IModel` gains `ChildrenChanged`, and a class that implements the interface
itself no longer compiles until it declares the event. `Efl.GenericModel<T>` reports every
change to `INotifyCollectionChanged` as a `Reset`, as the batch names no item.

The `item_added` and `item_removed` methods of `Efl.Ui.Position_Manager.Entity`, beta in
1.29, are now `items_changed`, which takes the steps of a batch.

**A layout and its parts no longer need the beta API.** `Efl.Canvas.Layout` and the
`Efl.Canvas.Layout_Part` classes are stable. Where a part sits, how big it is and whether
it shows are the theme's to say, so a part is no longer an `Efl.Gfx.Entity` as it was in
the 1.29 beta: it has no geometry, position, size, visibility or scale. To follow where a
part is drawn, swallow an object in it and track that object. `Efl.Ui.Widget_Part` keeps
its `geometry` property, relative to the layout. A table part refuses to have its columns
and rows set, and `efl_pack()` on it; use `efl_pack_table()`. How text looks can be set on
TEXTBLOCK parts, and is applied again when the layout loads a group or file where that
part is still a TEXTBLOCK; a TEXT part refuses it with an error. A vertical alignment set
that way now stays when the layout is recalculated, instead of going back to the theme's.
The beta event `part,invalid` of `Efl.Canvas.Layout` is gone; an unknown part name still
logs a warning. Asking `Efl.Ui.Layout` for the `geometry` of a part its theme does not have
logs an Eo missing-method error instead, and returns a zero rectangle.

**Iterators over indexes are named for what they return.**
`efl_ui_multi_selectable_selected_ndx_iterator_new()` and
`unselected_ndx_iterator_new()` are now `selected_indexes_iterator_new()` and
`unselected_indexes_iterator_new()`. The old C functions still work and are marked
deprecated. A class that implements `Efl.Ui.Multi_Selectable_Index_Range` itself has to
implement the new names. The C++ and C# bindings have the new names only.
`efl_boolean_model_boolean_iterator_get()`, which was beta in 1.29, is now
`efl_boolean_model_indexes_iterator_new()`; the old name is gone.

**A range of items can be selected without the beta API.**
`efl_ui_multi_selectable_range_select()` and `range_unselect()`, by item, are stable.
The by-index pair, `ndx_range_select` and `ndx_range_unselect` under the beta API, is
stable as `index_range_select()` and `index_range_unselect()`; the beta names are gone.
A C# class that implements `Efl.Ui.IMultiSelectableObjectRange` or
`IMultiSelectableIndexRange` itself has to add the range methods.

## Writing something the toolkit does not have

*Subclass.* From C, inherit the closest `Efl.Ui.*` class and override what you need;
`src/tests/stable_api/consumer_widget_subclass.c` is a widget subclass that builds
without the beta API and shows how many protected guards that takes. It returns its own
focus manager from `focus_manager_create` and implements `Efl.Access.Action` directly.
