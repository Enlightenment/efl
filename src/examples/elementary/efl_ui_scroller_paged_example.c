//Compile with:
//gcc -g efl_ui_scroller_paged_example.c -o efl_ui_scroller_paged_example `pkg-config --cflags --libs elementary`

/* A paged scroller, using only the stable API -- note the absence of
 * EFL_BETA_API_SUPPORT above, which the build of this example cancels too.
 * Flicking settles on whole pages, and the page number is reported as it
 * changes.
 */

#include <Efl_Ui.h>

static void
_win_delete_request_cb(void *data EINA_UNUSED, const Efl_Event *ev)
{
   efl_loop_quit(efl_loop_get(ev->object), eina_value_int_init(0));
}

static void
_page_changed_cb(void *data, const Efl_Event *ev)
{
   Eina_Position2D *page = ev->info;
   Eo *label = data;
   char buf[64];

   snprintf(buf, sizeof(buf), "page %d of %d", page->y + 1,
            efl_ui_scrollable_last_page_get(ev->object).y + 1);
   efl_text_set(label, buf);
}

/* A page is as high as the viewport, and so is what it holds. */
static void
_scroller_resized_cb(void *data, const Efl_Event *ev)
{
   Eo *content = data;
   Eina_Size2D size = efl_gfx_entity_size_get(ev->object);
   Eina_Iterator *it = efl_content_iterate(content);
   Eo *page;

   EINA_ITERATOR_FOREACH(it, page)
     efl_gfx_hint_size_min_set(page, size);
   eina_iterator_free(it);
}

EAPI_MAIN void
efl_main(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   Eo *win, *box, *scroller, *content, *label;
   int i;

   win = efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                 efl_text_set(efl_added, "Paged scroller"),
                 efl_event_callback_add(efl_added, EFL_UI_WIN_EVENT_DELETE_REQUEST,
                                        _win_delete_request_cb, NULL));
   efl_gfx_entity_size_set(win, EINA_SIZE2D(300, 400));

   box = efl_add(EFL_UI_BOX_CLASS, win,
                 efl_ui_layout_orientation_set(efl_added,
                                               EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_content_set(win, box);

   /* a text box that is only there to be read */
   label = efl_add(EFL_UI_TEXTBOX_CLASS, box,
                   efl_text_set(efl_added, "page 1"),
                   efl_text_interactive_editable_set(efl_added, EINA_FALSE),
                   efl_gfx_hint_weight_set(efl_added, 1.0, 0.0),
                   efl_pack_end(box, efl_added));

   scroller = efl_add(EFL_UI_SCROLLER_CLASS, box,
                      efl_gfx_hint_weight_set(efl_added, 1.0, 1.0),
                      efl_pack_end(box, efl_added));

   content = efl_add(EFL_UI_BOX_CLASS, scroller,
                     efl_ui_layout_orientation_set(efl_added,
                                                   EFL_UI_LAYOUT_ORIENTATION_VERTICAL));
   efl_content_set(scroller, content);

   for (i = 0; i < 8; i++)
     {
        char buf[32];

        snprintf(buf, sizeof(buf), "page %d", i + 1);
        efl_add(EFL_UI_BUTTON_CLASS, content,
                efl_text_set(efl_added, buf),
                efl_pack_end(content, efl_added));
     }

   /* one page per viewport, snapping vertically: the carousel arrangement */
   efl_ui_scrollable_page_relative_set(scroller, 0.0, 1.0);
   efl_ui_scrollable_page_snap_set(scroller, EINA_FALSE, EINA_TRUE);
   efl_event_callback_add(scroller, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED,
                          _scroller_resized_cb, content);
   efl_event_callback_add(scroller, EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED,
                          _page_changed_cb, label);

   /* open on the third page: asked before there is anything to measure, the
    * scroller waits for the layout to show it */
   efl_ui_scrollable_page_show(scroller, EINA_POSITION2D(0, 2), EINA_FALSE);
}
EFL_MAIN()
