# Migrating from genlist, gengrid and list

`elm_genlist`, `elm_gengrid` and `elm_list` are not going anywhere: they are frozen
legacy and will keep working. But they have no future either, and the unified API's
answer to them is a different shape rather than a renamed one. This is how the patterns
translate.

Two widgets replace the three:

| | Items are | Use it when |
|---|---|---|
| `Efl.Ui.List` / `Efl.Ui.Grid` | widgets you create and pack | the list is built by hand and small enough to hold in memory |
| `Efl.Ui.List_View` / `Efl.Ui.Grid_View` | generated on demand from an `Efl.Model` | the data is large, remote, or changes underneath you |

Both are thin subclasses: `Efl.Ui.Collection` and `Efl.Ui.Collection_View` do the work,
and a position manager decides where items go. List and Grid differ only in which
manager they install, so a third arrangement means writing an
`Efl.Ui.Position_Manager.Entity` rather than a widget.

## The big change: no item classes

Genlist's `Elm_Genlist_Item_Class` is a set of callbacks the widget invokes to ask your
code what an item should contain. The unified API inverts that: items are built by a
factory from properties of a model, and data flows one way.

```c
/* legacy: the widget asks you, every time, per part */
static char *
_text_get(void *data, Evas_Object *obj, const char *part)
{
   My_Item *it = data;
   if (!strcmp(part, "elm.text")) return strdup(it->title);
   return NULL;
}

itc = elm_genlist_item_class_new();
itc->item_style = "default";
itc->func.text_get = _text_get;
elm_genlist_item_append(list, itc, item, NULL, ELM_GENLIST_ITEM_NONE, NULL, NULL);
```

```c
/* unified: say once which model property feeds which part */
factory = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, parent,
                  efl_ui_widget_factory_item_class_set(efl_added,
                                                       EFL_UI_LIST_DEFAULT_ITEM_CLASS),
                  efl_ui_property_bind(efl_added, "text", "title"));

list = efl_add(EFL_UI_LIST_VIEW_CLASS, parent,
               efl_ui_collection_view_factory_set(efl_added, factory),
               efl_ui_view_model_set(efl_added, model));
```

Nothing calls back to ask what to display. Change the model property and the item
follows.

## Pattern by pattern

| Legacy | Unified |
|---|---|
| `Elm_Genlist_Item_Class` with `text_get`/`content_get` | An `Efl.Ui.Factory` - usually `Efl.Ui.Layout_Factory` - plus `Efl.Ui.Property_Bind` to map model properties onto item parts |
| `elm_genlist_item_append` / `prepend` / `insert_before` / `insert_after` | Imperative: `efl_pack_end` / `efl_pack_begin` / `efl_pack_before` / `efl_pack_after` on `Efl.Ui.List`. Model-driven: insert into the `Efl.Model`; the view follows |
| `elm_genlist_item_selected_set`, `elm_genlist_selected_item_get` | `Efl.Ui.Selectable.selected` on the item; the container's `Efl.Ui.Multi_Selectable.select_mode` sets the policy, and `Efl.Ui.Multi_Selectable_Object_Range.selected_iterator_new` (or `..._Index_Range.selected_ndx_iterator_new` for views) reads the selection |
| `"selected"` / `"unselected"` smart callbacks | `Efl.Ui.Selectable.selected,changed` per item, or the container's coalesced `Efl.Ui.Single_Selectable.selection_changed` |
| `"realized"` / `"unrealized"` callbacks, `elm_genlist_realized_items_update` | `Efl.Ui.Collection_View` events `item,realized` and `item,unrealized`, and for the factory's lifecycle `Efl.Ui.Factory.item,constructing`, `item,building`, `item,created`, `item,releasing`. To restyle, change model properties rather than reaching for the item |
| `elm_genlist_homogeneous_set` | Item size estimation is the view's business; see the caveat below |
| `elm_genlist_filter_set` | Compose an `Efl.Filter_Model` under the view's model (still beta) |
| `elm_scroller_policy_set` and friends | `Efl.Ui.Scrollbar.bar_mode` - collections composite the scrollable interfaces, so scrolling API is on the widget itself |
| `elm_genlist_item_bring_in` / `show` | `Efl.Ui.Collection.item_scroll` with an animation flag, or `Efl.Ui.Scrollable.scroll` for a raw region. For a view, `Efl.Ui.Collection_View.item_scroll` takes the index of the row in the model, which needs no item yet, and `item_scroll_align` places it in the viewport (0.0 start, 0.5 middle, 1.0 end) |
| Group items (`ELM_GENLIST_ITEM_GROUP`) | `Efl.Ui.Group_Item`, still beta - see below |
| Tree items (`ELM_GENLIST_ITEM_TREE`) | Not yet - see below |
| `elm_genlist_reorder_mode_set` | Not yet - see below |
| Decorate / edit mode | Not ported by design. Swap the factory, or bind a "mode" property of the model, to change how items present themselves |

## What does not exist yet

Being straight about the gaps, because a migration guide that hides them wastes your
afternoon:

- **Groups** - `Efl.Ui.Group_Item` exists and works for `Efl.Ui.Collection`, but is
  still beta, and `Efl.Ui.Collection_View` has no grouping mechanism at all.
- **Trees** - no expand/collapse equivalent. Genlist's lazily-expanded tree has no
  unified counterpart.
- **Reorder mode** - no drag-to-reorder. For model-driven lists, reordering is a model
  mutation and the view follows; for `Efl.Ui.Collection` there is nothing yet.
- **Item size estimation strategies** - `Efl.Ui.Collection_View` estimates how big
  unbuilt items are so it can size its scroll area. Today that estimate assumes every
  item matches the first one measured. A model that knows its own item sizes can say so
  by providing the `"item.width"` and `"item.height"` properties, and the view will use
  those instead.

## Choosing between the two paths

Use the imperative `Efl.Ui.List` when you would have written a genlist with a handful of
items and no data source - a settings page, a menu of actions. The items are ordinary
widgets; you can reach into them and change them directly.

Use `Efl.Ui.List_View` when the data is the point: it comes from a file, a database, a
socket, or is simply large. Only the items near the viewport exist at any moment, and
the model is the single place the data lives.

The two are not interchangeable. `efl_pack_end` on a view does nothing useful, and a
model on an `Efl.Ui.List` is ignored.
