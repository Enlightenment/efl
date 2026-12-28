/* Stable-API consumer gate: Efl_Layout.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it. It covers
 * Efl.Canvas.Layout, its part classes and the Efl.Layout.* interfaces.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Layout.h>

/* Not called: a layout with no file loaded has no parts to answer for, and
 * what is being checked is that the API is declared and links.
 */
static void
never_called(Eo *parent)
{
   Eo *layout, *part, *text, *box, *table;

   layout = efl_add(EFL_CANVAS_LAYOUT_CLASS, parent);
   efl_file_simple_load(layout, "theme.edj", "a/group");
   /* calc_force is @protected, which is right: an application signals a
      layout and lets it recalculate, it does not drive the calculation. */
   efl_layout_signal_emit(layout, "a,signal", "an,app");
   efl_layout_signal_process(layout, EINA_FALSE);

   /* A part is a view onto something the layout owns: what it is can be
      asked, where it is drawn is told by what is swallowed in it. */
   part = efl_part(layout, "a_part");
   (void) efl_canvas_layout_part_type_get(part);

   /* A swallow takes content, a box and a table pack it, a text part takes
      text and now answers for how that text is styled. */
   box = efl_part(layout, "a_box");
   (void) efl_content_count(box);

   table = efl_part(layout, "a_table");
   (void) efl_pack_table_columns_get(table);
   (void) efl_pack_table_rows_get(table);

   text = efl_part(layout, "a_text");
   efl_text_set(text, "hello");
   (void) efl_text_get(text);
   (void) efl_text_font_weight_get(text);
   (void) efl_text_underline_type_get(text);
   (void) efl_text_horizontal_align_get(text);
   (void) efl_text_multiline_get(text);

   /* Efl.Playable: a layout plays programs, which have no duration and no
      timeline to seek along. */
   (void) efl_playable_get(layout);
   (void) efl_playable_length_get(layout);
   (void) efl_playable_seekable_get(layout);

   (void) efl_ui_mirrored_automatic_get(layout);
}

int
main(void)
{
   /* Reference a stable symbol: the point is that efl_layout_calc_interface_get is declared at
    * all in this view of the header. The value is not asserted, the class getters
    * are declared EWAPI (weak) and a weak undefined reference does not keep the
    * library in DT_NEEDED under --as-needed, so it may legitimately be NULL here.
    */
   const void * volatile sym = (const void *) efl_layout_calc_interface_get;

   (void) sym;
   (void) never_called;

   return 0;
}
