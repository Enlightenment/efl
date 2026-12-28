/* Stable-API consumer gate: Efl_Ui.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it. See the README in this
 * directory.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Ui.h>
#include <string.h>

/* A form field that validates what it accepts, answers Enter, and leaves the
 * context menu to the application: a textbox that takes digits only, at most
 * four of them. Every symbol here has to be visible without
 * EFL_BETA_API_SUPPORT, which is the whole point of the file.
 */
static void
on_committed(void *data EINA_UNUSED, const Efl_Event *ev)
{
   (void) strlen(ev->info);
}

static void
on_context_menu(void *data EINA_UNUSED, const Efl_Event *ev)
{
   efl_event_callback_stop(ev->object);
}

static Eo *
build_a_form(Eo *parent)
{
   Eo *box, *entry;

   box = efl_add(EFL_UI_BOX_CLASS, parent);

   entry = efl_add(EFL_UI_TEXTBOX_CLASS, box,
                   efl_text_interactive_editable_set(efl_added, EINA_TRUE),
                   efl_text_interactive_input_allowed_characters_set(efl_added, "0123456789", NULL),
                   efl_text_interactive_input_length_limit_set(efl_added, 4),
                   efl_event_callback_add(efl_added, EFL_UI_TEXTBOX_EVENT_CONTEXT_OPEN,
                                          on_context_menu, NULL),
                   efl_event_callback_add(efl_added, EFL_UI_TEXTBOX_EVENT_ACTIVATED,
                                          on_committed, NULL),
                   efl_pack_end(box, efl_added));
   efl_input_text_input_content_type_set(entry, EFL_INPUT_TEXT_CONTENT_TYPE_SENSITIVE_DATA);
   efl_ui_busy_set(entry, EINA_TRUE);
   (void) efl_ui_busy_get(entry);
   (void) EFL_UI_TEXTBOX_STYLE_BUSY_SPINNER;
   (void) EFL_UI_TEXTBOX_STYLE_BUSY_BAR;

   return box;
}

/* A small tree built in single expressions: what is set on a widget as it is
 * created, and what it holds, are given to efl_add() instead of being set on
 * the finished object. */
static Eo *
build_a_toolbar(Eo *parent)
{
   Eo *label = efl_add(EFL_UI_LABEL_CLASS, parent,
                       efl_text_set(efl_added, "Volume"));
   Eo *slider = efl_add(EFL_UI_SLIDER_CLASS, parent,
                        efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL),
                        efl_ui_range_limits_set(efl_added, 0.0, 100.0),
                        efl_ui_range_value_set(efl_added, 30.0),
                        efl_ui_range_step_set(efl_added, 5.0),
                        efl_gfx_hint_weight_set(efl_added, 1.0, 0.0));
   Eo *button = efl_add(EFL_UI_BUTTON_CLASS, parent,
                        efl_text_set(efl_added, "Mute"),
                        efl_ui_widget_disabled_set(efl_added, EINA_FALSE));
   Eo *scroller = efl_add(EFL_UI_SCROLLER_CLASS, parent,
                       efl_content_set(efl_added, label));

   return efl_add(EFL_UI_BOX_CLASS, parent,
                  efl_ui_layout_orientation_set(efl_added, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL),
                  efl_pack_end(efl_added, scroller),
                  efl_pack_end(efl_added, slider),
                  efl_pack_end(efl_added, button));
}

/* Where every EFL application starts: a window, made without the beta API. */
static Eo *
open_a_window(void)
{
   return efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                  efl_ui_win_name_set(efl_added, "window"),
                  efl_ui_win_type_set(efl_added, EFL_UI_WIN_TYPE_BASIC),
                  efl_text_set(efl_added, "A window"),
                  efl_ui_win_autodel_set(efl_added, EINA_TRUE),
                  efl_ui_win_autohide_set(efl_added, EINA_TRUE));
}

/* A window for a GL view: hardware rendering with depth and stencil buffers. */
static Eo *
open_a_gl_window(void)
{
   return efl_add(EFL_UI_WIN_CLASS, efl_main_loop_get(),
                  efl_ui_win_name_set(efl_added, "gl"),
                  efl_ui_win_accel_set(efl_added, EFL_UI_WIN_ACCEL_HARDWARE),
                  efl_ui_win_gl_depth_set(efl_added, 24),
                  efl_ui_win_gl_stencil_set(efl_added, 8),
                  efl_ui_win_gl_msaa_set(efl_added, EFL_UI_WIN_GL_MSAA_LOW));
}

/* A shift-click, everything between two items of a list, by object and, on
 * a model, by index; then what that selected. */
static void
select_between(Eo *list, Eo *first, Eo *last, Eo *select_model)
{
   Eina_Iterator *it;

   efl_ui_multi_selectable_select_mode_set(list, EFL_UI_SELECT_MODE_MULTI);
   efl_ui_multi_selectable_range_select(list, first, last);
   efl_ui_multi_selectable_range_unselect(list, first, first);
   efl_ui_multi_selectable_index_range_select(select_model, 10, 2);
   efl_ui_multi_selectable_index_range_unselect(select_model, 2, 3);
   it = efl_ui_multi_selectable_selected_indexes_iterator_new(select_model);
   eina_iterator_free(it);
   it = efl_ui_multi_selectable_unselected_indexes_iterator_new(select_model);
   eina_iterator_free(it);
}

/* A window turned on its side by the application, kept out of the focus
 * chain, and told when the window manager takes it away. */
static void
on_withdrawn(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
}

static void
turn_a_window(Eo *win)
{
   efl_ui_win_rotation_set(win, 90);
   (void) efl_ui_win_rotation_get(win);
   efl_event_callback_add(win, EFL_UI_WIN_EVENT_WITHDRAWN, on_withdrawn, NULL);
   efl_ui_win_focus_skip_set(win, EINA_TRUE);
   efl_gfx_color_set(efl_part(win, "background"), 0, 0, 40, 255);
   efl_gfx_image_smooth_scale_set(efl_part(win, "background"), EINA_TRUE);
   efl_ui_layout_automatic_theme_rotation_set(efl_content_get(win), EINA_TRUE);
   (void) efl_ui_win_focus_skip_get(win);
}

/* an embedded scrollable that wants the wheel for its own purpose */
static void
keep_the_wheel(Eo *scrollable)
{
   efl_ui_scrollable_wheel_enabled_set(scrollable, EINA_FALSE);
   (void) efl_ui_scrollable_wheel_enabled_get(scrollable);
}

static void
page_changed_cb(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Position2D *page = ev->info;

   (void) page->x;
}

/* something carousel-shaped: one page per viewport, snapping horizontally */
static void
page_a_scrollable(Eo *scrollable)
{
   efl_ui_scrollable_page_relative_set(scrollable, 1.0, 0.0);
   efl_ui_scrollable_page_snap_set(scrollable, EINA_TRUE, EINA_FALSE);
   efl_event_callback_add(scrollable, EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED,
                          page_changed_cb, NULL);
   efl_ui_scrollable_page_show(scrollable, EINA_POSITION2D(1, 0), EINA_TRUE);
   (void) efl_ui_scrollable_current_page_get(scrollable);
   (void) efl_ui_scrollable_last_page_get(scrollable);
}

/* A gesture or a drag needs every scroller above it to stop, without knowing
 * what or where they are: a count up the widget tree, not a flag on one object.
 */
static void
hold_the_scrollers(Eo *widget)
{
   efl_ui_widget_scroll_hold_push(widget);
   efl_ui_widget_scroll_hold_pop(widget);

   efl_ui_widget_scroll_freeze_push(widget);
   efl_ui_widget_scroll_freeze_pop(widget);
}

static void
busy_changed_cb(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Bool *busy = ev->info;

   (void) *busy;
}

/* A search running behind a field, a page loading in a window: the widget
 * says so, its theme and screen readers show it. */
static void
say_it_is_busy(Eo *widget)
{
   const void * volatile mixin = (const void *) efl_ui_busy_mixin_get;

   (void) mixin;
   efl_event_callback_add(widget, EFL_UI_BUSY_EVENT_BUSY_CHANGED, busy_changed_cb, NULL);
   efl_ui_busy_set(widget, EINA_TRUE);
   (void) efl_ui_busy_get(widget);
   efl_ui_busy_set(widget, EINA_FALSE);
}

/* An application that wants screen readers to see it. */
static void
serve_screen_readers(void)
{
   Eo *cfg = efl_provider_find(efl_main_loop_get(), EFL_CONFIG_INTERFACE);

   efl_config_accessibility_enabled_set(cfg, EINA_TRUE);
}

int
main(void)
{
   /* Reference a stable symbol: the point is that efl_ui_button_class_get is declared at
    * all in this view of the header. The value is not asserted, the class getters
    * are declared EWAPI (weak) and a weak undefined reference does not keep the
    * library in DT_NEEDED under --as-needed, so it may legitimately be NULL here.
    */
   const void * volatile syms[] = {
      (const void *) efl_ui_button_class_get,
      (const void *) efl_ui_border_class_get,
      (const void *) build_a_toolbar,
      (const void *) open_a_window,
      (const void *) open_a_gl_window,
      (const void *) turn_a_window,
      (const void *) efl_ui_label_class_get,
      (const void *) keep_the_wheel,
      (const void *) page_a_scrollable,
      (const void *) hold_the_scrollers,
      (const void *) serve_screen_readers,
      (const void *) say_it_is_busy,
      (const void *) select_between,
   };

   (void) syms;
   const void * volatile sym = (const void *) efl_ui_button_class_get;
   const void * volatile form = (const void *) build_a_form;

   (void) sym;
   (void) form;

   return 0;
}
