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

   win = efl_add(EFL_UI_WIN_CLASS, NULL);
   box = efl_add(EFL_UI_BOX_CLASS, win);
   efl_content_set(win, box);

   button = efl_add(EFL_UI_BUTTON_CLASS, box);
   efl_text_set(button, "press me");
   efl_pack_end(box, button);

   textbox = efl_add(EFL_UI_TEXTBOX_CLASS, box);
   efl_pack_end(box, textbox);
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

int
main(void)
{
   const void * volatile sym = (const void *) build_a_window;
   const void * volatile collection_sym = (const void *) build_a_collection;

   (void) sym;
   (void) collection_sym;

   return 0;
}
