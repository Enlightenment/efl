#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif


#include <Efl_Ui.h>
#include "elm_priv.h"

#include "efl_ui_tab_pager_private.h"
#include "efl_ui_tab_page_private.h"

#define MY_CLASS EFL_UI_TAB_PAGER_CLASS

static void
_efl_ui_tab_pager_spotlight_manager_set(Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd, Efl_Ui_Spotlight_Manager *manager)
{
   efl_ui_spotlight_manager_set(pd->spotlight, manager);
}


#define ITEM(s) efl_ui_tab_page_tab_bar_item_get(s)

/* Selects the tab of a page that has come to be shown. One that was deselected
 * stays so as long as its page is the shown one. */
static void
_selection_sync(Efl_Ui_Tab_Pager_Data *pd)
{
   Eo *page = efl_ui_spotlight_active_element_get(pd->spotlight);
   Eo *tab = efl_ui_selectable_last_selected_get(pd->tab_bar);

   // the page leaving is still the active one while the next takes over
   if (!page || (page == pd->shown) || (efl_pack_index_get(pd->spotlight, page) < 0))
     return;
   // the selected page is being removed, what replaces it is not decided yet
   if (tab && (efl_pack_index_get(pd->spotlight, efl_parent_get(tab)) < 0))
     return;

   pd->shown = page;
   efl_ui_selectable_selected_set(page, EINA_TRUE);
}

/* page has left the pager, its tab already out of the bar. */
static void
_page_removed(Eo *obj, Efl_Ui_Tab_Pager_Data *pd, Eo *page, Eina_Bool was_selected)
{
   Eo *fallback;

   if (pd->shown == page)
     pd->shown = NULL;
   if (!was_selected)
     {
        _selection_sync(pd);
        return;
     }

   fallback = efl_ui_selectable_fallback_selection_get(pd->tab_bar);
   if (fallback && (efl_pack_index_get(pd->spotlight, efl_parent_get(fallback)) >= 0))
     {
        efl_ui_selectable_selected_set(fallback, EINA_TRUE);
     }
   else
     {
        pd->shown = NULL;
        _selection_sync(pd);
     }

   // the bar tells of a new selection, not of one that left with its tab
   if (!efl_ui_selectable_last_selected_get(pd->tab_bar))
     efl_event_callback_call(obj, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED, NULL);
}

// a page deleted without having been unpacked
static void
_page_invalidate_cb(void *data, const Efl_Event *ev)
{
   Efl_Ui_Tab_Pager_Data *pd = efl_data_scope_get(data, MY_CLASS);
   Eo *tab = ITEM(ev->object);
   Eina_Bool was_selected;

   // the pages of a pager that is going away just go
   if (!efl_alive_get(data)) return;

   was_selected = (efl_ui_selectable_last_selected_get(pd->tab_bar) == tab);
   efl_pack_unpack(pd->tab_bar, tab);
   efl_ui_selectable_selected_set(tab, EINA_FALSE);
   _page_removed(data, pd, ev->object, was_selected);
}

static Eina_Bool
_page_added(Eo *obj, Efl_Ui_Tab_Pager_Data *pd, Eo *page, Eina_Bool packed)
{
   if (!packed) return EINA_FALSE;

   // after the spotlight has let go of it
   efl_event_callback_priority_add(page, EFL_EVENT_INVALIDATE, EFL_CALLBACK_PRIORITY_AFTER,
                                   _page_invalidate_cb, obj);
   if (efl_ui_selectable_last_selected_get(pd->tab_bar) == ITEM(page))
     {
        pd->shown = page;
        efl_ui_spotlight_active_element_set(pd->spotlight, page);
     }
   else
     _selection_sync(pd);

   return EINA_TRUE;
}

/* Stops watching the pages, before all of them are removed. */
static void
_pages_forget(Eo *obj, Efl_Ui_Tab_Pager_Data *pd)
{
   for (int i = 0; i < efl_content_count(pd->spotlight); i++)
     {
        efl_event_callback_del(efl_pack_content_get(pd->spotlight, i), EFL_EVENT_INVALIDATE,
                               _page_invalidate_cb, obj);
     }
}

// the page changed by other means than its tab: dragged, or one left
static void
_transition_end_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Tab_Pager_Data *pd = efl_data_scope_get(data, MY_CLASS);

   if (!pd->selecting)
     _selection_sync(pd);
}

static void
_tab_select_cb(void *data, const Efl_Event *event)
{
   Efl_Ui_Tab_Bar_Default_Item *selected;
   Efl_Ui_Tab_Page *page;
   Efl_Ui_Tab_Pager_Data *pd;

   pd = efl_data_scope_get(data, MY_CLASS);
   EINA_SAFETY_ON_NULL_RETURN(pd);
   selected = efl_ui_selectable_last_selected_get(event->object);
   page = efl_parent_get(selected);
   // a tab packed as selected: its page is shown once it is in the spotlight
   if (efl_pack_index_get(pd->spotlight, page) < 0) return;
   pd->shown = page;
   if (efl_ui_spotlight_active_element_get(pd->spotlight) &&
       efl_ui_spotlight_active_element_get(pd->spotlight) != page)
     {
        // a transition ended by this one is not to select its page again
        pd->selecting = EINA_TRUE;
        efl_ui_spotlight_active_element_set(pd->spotlight, page);
        pd->selecting = EINA_FALSE;
     }
}

EOLIAN static Efl_Canvas_Object *
_efl_ui_tab_pager_tab_bar_get(const Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *sd)
{
   return sd->tab_bar;
}

EOLIAN static void
_efl_ui_tab_pager_efl_object_destructor(Eo *obj, Efl_Ui_Tab_Pager_Data *sd)
{
   if (sd->tab_bar != NULL)
     {
        efl_event_callback_del(sd->tab_bar, EFL_UI_EVENT_ITEM_SELECTED, _tab_select_cb, obj);
        efl_event_callback_forwarder_del(sd->tab_bar, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED, obj);
     }

   efl_destructor(efl_super(obj, MY_CLASS));
}

EOLIAN static Efl_Object *
_efl_ui_tab_pager_efl_object_constructor(Eo *obj, Efl_Ui_Tab_Pager_Data *sd)
{
   if (!elm_widget_theme_klass_get(obj))
     elm_widget_theme_klass_set(obj, "tab_pager");

   obj = efl_constructor(efl_super(obj, MY_CLASS));

   efl_ui_widget_focus_allow_set(obj, EINA_TRUE);

   sd->tab_bar = efl_add(EFL_UI_TAB_BAR_CLASS, obj);
   efl_event_callback_add(sd->tab_bar, EFL_UI_EVENT_ITEM_SELECTED, _tab_select_cb, obj);
   efl_event_callback_forwarder_add(sd->tab_bar, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED, obj);

   sd->spotlight = efl_add(EFL_UI_SPOTLIGHT_CONTAINER_CLASS, obj);
   efl_event_callback_add(sd->spotlight, EFL_UI_SPOTLIGHT_EVENT_TRANSITION_END,
                          _transition_end_cb, obj);

   return obj;
}

EOLIAN static Eina_Error
_efl_ui_tab_pager_efl_ui_widget_theme_apply(Eo *obj, Efl_Ui_Tab_Pager_Data *pd)
{
   Eina_Error err;

   err = efl_ui_widget_theme_apply(efl_super(obj, MY_CLASS));

   efl_content_set(efl_part(obj, "efl.tab_root"), pd->tab_bar);
   efl_content_set(efl_part(obj, "efl.page_root"), pd->spotlight);

   return err;
}

EOLIAN static Efl_Object*
_efl_ui_tab_pager_efl_object_finalize(Eo *obj, Efl_Ui_Tab_Pager_Data *pd)
{
   obj = efl_finalize(efl_super(obj, MY_CLASS));

   efl_content_set(efl_part(obj, "efl.tab_root"), pd->tab_bar);

   return obj;
}

EOLIAN static int
_efl_ui_tab_pager_efl_container_content_count(Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd)
{
   return efl_content_count(pd->spotlight);
}

EOLIAN static Eina_Iterator*
_efl_ui_tab_pager_efl_container_content_iterate(Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd)
{
   return efl_content_iterate(pd->spotlight);
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_pack(Eo *obj, Efl_Ui_Tab_Pager_Data *pd EINA_UNUSED, Efl_Gfx_Entity *subobj)
{
   return efl_pack_begin(obj, subobj);
}

EOLIAN static Efl_Gfx_Entity*
_efl_ui_tab_pager_efl_pack_linear_pack_content_get(Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd, int index)
{
   return efl_pack_content_get(pd->spotlight, index);
}

EOLIAN static int
_efl_ui_tab_pager_efl_pack_linear_pack_index_get(Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd, const Efl_Gfx_Entity *subobj)
{
   return efl_pack_index_get(pd->spotlight, subobj);
}

static Eina_Bool
_pages_remove_all(Eo *obj, Efl_Ui_Tab_Pager_Data *sd, Eina_Bool clear)
{
   Eo *selected = efl_ui_selectable_last_selected_get(sd->tab_bar);
   Eina_Bool ret;

   _pages_forget(obj, sd);
   if (!(clear ? efl_pack_clear(sd->tab_bar) : efl_pack_unpack_all(sd->tab_bar)))
     return EINA_FALSE;
   // a tab that has left the bar is no longer the selected one
   if (selected && !clear)
     efl_ui_selectable_selected_set(selected, EINA_FALSE);

   sd->selecting = EINA_TRUE;
   ret = clear ? efl_pack_clear(sd->spotlight) : efl_pack_unpack_all(sd->spotlight);
   sd->selecting = EINA_FALSE;
   sd->shown = NULL;
   if (selected)
     efl_event_callback_call(obj, EFL_UI_SELECTABLE_EVENT_SELECTION_CHANGED, NULL);

   return ret;
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_pack_clear(Eo *obj, Efl_Ui_Tab_Pager_Data *sd)
{
   return _pages_remove_all(obj, sd, EINA_TRUE);
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_unpack_all(Eo *obj, Efl_Ui_Tab_Pager_Data *sd)
{
   return _pages_remove_all(obj, sd, EINA_FALSE);
}

/* Takes page, whose tab has left the bar, out of the spotlight. */
static Eina_Bool
_page_unpack(Eo *obj, Efl_Ui_Tab_Pager_Data *sd, Eo *page, Eina_Bool was_selected)
{
   Eina_Bool ret;

   efl_ui_selectable_selected_set(ITEM(page), EINA_FALSE);
   efl_event_callback_del(page, EFL_EVENT_INVALIDATE, _page_invalidate_cb, obj);

   sd->selecting = EINA_TRUE;
   ret = efl_pack_unpack(sd->spotlight, page);
   sd->selecting = EINA_FALSE;
   if (ret)
     _page_removed(obj, sd, page, was_selected);

   return ret;
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_unpack(Eo *obj, Efl_Ui_Tab_Pager_Data *sd, Efl_Gfx_Entity *subobj)
{
   Eina_Bool was_selected = (efl_ui_selectable_last_selected_get(sd->tab_bar) == ITEM(subobj));

   if (!efl_pack_unpack(sd->tab_bar, ITEM(subobj)))
     return EINA_FALSE;
   return _page_unpack(obj, sd, subobj, was_selected);
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_linear_pack_begin(Eo *obj,
                                             Efl_Ui_Tab_Pager_Data *sd,
                                             Efl_Gfx_Entity *subobj)
{
   if (!efl_pack_begin(sd->tab_bar, ITEM(subobj)))
     return EINA_FALSE;
   return _page_added(obj, sd, subobj,
                     efl_pack_begin(sd->spotlight, subobj));
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_linear_pack_end(Eo *obj,
                                           Efl_Ui_Tab_Pager_Data *sd,
                                           Efl_Gfx_Entity *subobj)
{
   if (!efl_pack_end(sd->tab_bar, ITEM(subobj)))
     return EINA_FALSE;
   return _page_added(obj, sd, subobj,
                     efl_pack_end(sd->spotlight, subobj));
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_linear_pack_before(Eo *obj,
                                              Efl_Ui_Tab_Pager_Data *sd,
                                              Efl_Gfx_Entity *subobj,
                                              const Efl_Gfx_Entity *existing)
{
   if (!efl_pack_before(sd->tab_bar, ITEM(subobj), ITEM(existing)))
     return EINA_FALSE;
   return _page_added(obj, sd, subobj,
                     efl_pack_before(sd->spotlight, subobj, existing));
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_linear_pack_after(Eo *obj,
                                             Efl_Ui_Tab_Pager_Data *sd,
                                             Efl_Gfx_Entity *subobj,
                                             const Efl_Gfx_Entity *existing)
{
   if (!efl_pack_after(sd->tab_bar, ITEM(subobj), ITEM(existing)))
     return EINA_FALSE;
   return _page_added(obj, sd, subobj,
                     efl_pack_after(sd->spotlight, subobj, existing));
}

EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_pack_linear_pack_at(Eo *obj,
                                          Efl_Ui_Tab_Pager_Data *sd,
                                          Efl_Gfx_Entity *subobj,
                                          int index)
{
   if (!efl_pack_at(sd->tab_bar, ITEM(subobj), index))
     return EINA_FALSE;
   return _page_added(obj, sd, subobj,
                     efl_pack_at(sd->spotlight, subobj, index));
}

EOLIAN static Efl_Gfx_Entity *
_efl_ui_tab_pager_efl_pack_linear_pack_unpack_at(Eo *obj, Efl_Ui_Tab_Pager_Data *sd, int index)
{
   Efl_Gfx_Entity *item, *page;
   Eo *selected = efl_ui_selectable_last_selected_get(sd->tab_bar);

   item = efl_pack_unpack_at(sd->tab_bar, index);
   if (!item)
     return NULL;
   page = efl_parent_get(item);
   _page_unpack(obj, sd, page, selected == item);
   return page;
}

EOLIAN static Efl_Ui_Selectable*
_efl_ui_tab_pager_efl_ui_single_selectable_last_selected_get(const Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd)
{
   Efl_Ui_Tab_Bar_Default_Item *item = efl_ui_selectable_last_selected_get(pd->tab_bar);

   return efl_parent_get(item);
}

EOLIAN static void
_efl_ui_tab_pager_efl_ui_single_selectable_fallback_selection_set(Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd, Efl_Ui_Selectable *fallback)
{
   efl_ui_selectable_fallback_selection_set(pd->tab_bar, efl_ui_tab_page_tab_bar_item_get(fallback));
}

EOLIAN static Efl_Ui_Selectable*
_efl_ui_tab_pager_efl_ui_single_selectable_fallback_selection_get(const Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd)
{
   Efl_Ui_Tab_Bar_Default_Item *item = efl_ui_selectable_fallback_selection_get(pd->tab_bar);

   return efl_parent_get(item);
}

EOLIAN static void
_efl_ui_tab_pager_efl_ui_single_selectable_allow_manual_deselection_set(Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd, Eina_Bool allow_manual_deselection)
{
   efl_ui_selectable_allow_manual_deselection_set(pd->tab_bar, allow_manual_deselection);
}


EOLIAN static Eina_Bool
_efl_ui_tab_pager_efl_ui_single_selectable_allow_manual_deselection_get(const Eo *obj EINA_UNUSED, Efl_Ui_Tab_Pager_Data *pd)
{
   return efl_ui_selectable_allow_manual_deselection_get(pd->tab_bar);
}


#include "efl_ui_tab_pager.eo.c"
