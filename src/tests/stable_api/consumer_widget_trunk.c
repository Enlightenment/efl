/* Public-header consumer gate: the widget trunk, seen without the beta API.
 *
 * This TU builds a Win, a Box, a Button and a Textbox with EFL_BETA_API_SUPPORT
 * undefined. It is where what an application needs from the widget trunk is
 * added as it leaves beta, so that "the stable API is usable" is compiled
 * rather than asserted.
 *
 * The widgets are built in a function that main() never calls, so nothing here
 * needs a display: what is being tested is that the API is declared and links,
 * not what it does at runtime.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Ui.h>

static void
build_a_window(void)
{
   Eo *win, *box, *button, *textbox;
   Eina_Content *clip;
   Eina_Slice slice = { 0 };

   win = efl_add(EFL_UI_WIN_CLASS, NULL);
   box = efl_add(EFL_UI_BOX_CLASS, win);
   efl_content_set(win, box);

   button = efl_add(EFL_UI_BUTTON_CLASS, box);
   efl_text_set(button, "press me");
   efl_pack_end(box, button);

   textbox = efl_add(EFL_UI_TEXTBOX_CLASS, box);
   efl_pack_end(box, textbox);

   /* Efl.Ui.I18n, through Efl.Ui.Widget */
   efl_ui_mirrored_set(box, EINA_TRUE);
   (void) efl_ui_mirrored_get(box);
   efl_ui_language_set(win, "en_GB");

   /* Efl.Ui.L10n */
   efl_ui_l10n_text_set(button, "press me", "my-domain");

   /* Efl.Ui.Widget's own cursor properties */
   efl_ui_widget_cursor_set(button, "hand");
   efl_ui_widget_cursor_style_set(button, "transparent");

   /* Efl.Ui.Selection: put something on the clipboard and ask whether it stuck */
   clip = eina_content_new(slice, "text/plain");
   efl_ui_selection_set(textbox, EFL_UI_CNP_BUFFER_COPY_AND_PASTE, clip, 0);
   (void) efl_ui_selection_has_selection(textbox, EFL_UI_CNP_BUFFER_COPY_AND_PASTE, 0);
   efl_ui_selection_clear(textbox, EFL_UI_CNP_BUFFER_COPY_AND_PASTE, 0);

   /* Efl.Ui.Dnd */
   (void) efl_ui_dnd_drag_start(textbox, clip, "copy", 0);
   efl_ui_dnd_drag_cancel(textbox, 0);
}

static void
build_a_collection(void)
{
   Eo *win, *list, *grid;

   win = efl_add(EFL_UI_WIN_CLASS, NULL);

   list = efl_add(EFL_UI_LIST_VIEW_CLASS, win);
   efl_ui_collection_view_position_manager_set(list,
     efl_add(EFL_UI_POSITION_MANAGER_LIST_CLASS, list));
   efl_content_set(win, list);

   grid = efl_add(EFL_UI_GRID_VIEW_CLASS, win);
   efl_ui_collection_view_position_manager_set(grid,
     efl_add(EFL_UI_POSITION_MANAGER_GRID_CLASS, grid));
   efl_ui_collection_view_item_scroll(grid, 0, EINA_FALSE);
   efl_ui_collection_view_item_scroll_align(list, 0, 0.5, EINA_FALSE);
}

static void
download_changed_cb(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
}

/* The four download events were Efl.Ui.Image_Zoomable's, stable since 1.23, and
 * Efl.Ui.Image declares them now: both spellings have to keep working. */
static void
watch_a_download(Eo *win)
{
   Eo *image = efl_add(EFL_UI_IMAGE_CLASS, win);
   Eo *zoomable = efl_add(EFL_UI_IMAGE_ZOOMABLE_CLASS, win);

   efl_event_callback_add(image, EFL_UI_IMAGE_EVENT_DOWNLOAD_START, download_changed_cb, NULL);
   efl_event_callback_add(image, EFL_UI_IMAGE_EVENT_DOWNLOAD_PROGRESS, download_changed_cb, NULL);
   efl_event_callback_add(image, EFL_UI_IMAGE_EVENT_DOWNLOAD_DONE, download_changed_cb, NULL);
   efl_event_callback_add(image, EFL_UI_IMAGE_EVENT_DOWNLOAD_ERROR, download_changed_cb, NULL);

   efl_event_callback_add(zoomable, EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_START, download_changed_cb, NULL);
   efl_event_callback_add(zoomable, EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_PROGRESS, download_changed_cb, NULL);
   efl_event_callback_add(zoomable, EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_DONE, download_changed_cb, NULL);
   efl_event_callback_add(zoomable, EFL_UI_IMAGE_ZOOMABLE_EVENT_DOWNLOAD_ERROR, download_changed_cb, NULL);
}

int
main(void)
{
   const void * volatile sym = (const void *) build_a_window;
   const void * volatile collection_sym = (const void *) build_a_collection;
   const void * volatile download_sym = (const void *) watch_a_download;

   (void) sym;
   (void) collection_sym;
   (void) download_sym;

   return 0;
}
