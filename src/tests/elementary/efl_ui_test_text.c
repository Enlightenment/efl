#define EFL_NOLEGACY_API_SUPPORT
#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif
#define EFL_LAYOUT_CALC_PROTECTED
#include <Efl_Ui.h>
#include "efl_ui_suite.h"
#include "Evas_Legacy.h"
#include "efl_ui_internal_text_interactive.eo.h"
#ifdef HAVE_ECORE_IMF
# include <Ecore_IMF.h>
#endif

static void
increment_int_changed(void *data EINA_UNUSED, const Efl_Event *ev EINA_UNUSED)
{
   int *value = data;
   (*value)++;
}

EFL_START_TEST(text_cnp)
{
   Eo *txt;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   int i_copy = 0, i_paste = 0, i_cut = 0;

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                efl_event_callback_add(efl_added, EFL_UI_TEXTBOX_EVENT_SELECTION_COPY, increment_int_changed, &i_copy),
                efl_event_callback_add(efl_added, EFL_UI_TEXTBOX_EVENT_SELECTION_PASTE, increment_int_changed, &i_paste),
                efl_event_callback_add(efl_added, EFL_UI_TEXTBOX_EVENT_SELECTION_CUT, increment_int_changed, &i_cut)
                );

   efl_text_set(txt, "Hello");
   efl_text_interactive_all_select(txt);
   efl_ui_textbox_selection_copy(txt);
   efl_text_interactive_all_unselect(txt);
   efl_text_cursor_object_text_insert(efl_text_interactive_main_cursor_get(txt), "X");
   efl_ui_textbox_selection_paste(txt);
   ecore_main_loop_iterate();
   ck_assert_int_eq(i_copy, 1);
   ck_assert_int_eq(i_paste, 1);
   ck_assert_str_eq(efl_text_get(txt), "HelloXHello");

   i_copy = i_cut = i_paste= 0;
   efl_text_set(txt, "Hello");
   efl_text_interactive_all_select(txt);
   efl_ui_textbox_selection_copy(txt);
   efl_text_interactive_all_select(txt);
   efl_ui_textbox_selection_cut(txt);
   efl_ui_textbox_selection_paste(txt);
   efl_ui_textbox_selection_paste(txt);
   ecore_main_loop_iterate();
   ck_assert_int_eq(i_copy, 1);
   ck_assert_int_eq(i_cut, 1);
   ck_assert_int_eq(i_paste, 2);
   //FIXME
   //fail_if(strcmp(efl_text_get(txt),"HelloHello"));
   efl_del(txt);
}
EFL_END_TEST

/* Copying and cutting take no hold on scrolling, so they must not release
   one: a hold someone else took, such as a drag in progress, has to keep the
   scroller around the text still. */
EFL_START_TEST(text_cnp_keeps_scroll_holds)
{
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *scroller = efl_add(EFL_UI_SCROLLER_CLASS, win);
   Eo *txt = efl_add(EFL_UI_TEXTBOX_CLASS, scroller);

   efl_content_set(scroller, txt);
   efl_ui_widget_scroll_hold_push(txt);
   ck_assert(efl_ui_scrollable_scroll_hold_get(scroller));

   efl_text_set(txt, "Hello");
   efl_text_interactive_all_select(txt);
   efl_ui_textbox_selection_copy(txt);
   ck_assert(efl_ui_scrollable_scroll_hold_get(scroller));
   efl_text_interactive_all_select(txt);
   efl_ui_textbox_selection_cut(txt);
   ck_assert(efl_ui_scrollable_scroll_hold_get(scroller));

   efl_ui_widget_scroll_hold_pop(txt);
   ck_assert(!efl_ui_scrollable_scroll_hold_get(scroller));
}
EFL_END_TEST

static void
_stop_event_soon(void *data EINA_UNUSED, const Efl_Event *ev)
{
   efl_event_callback_stop(ev->object);
}

EFL_START_TEST(text_all_select_all_unselect)
{
   Eo *txt, *txt2;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   int i_have_selection = 0, i_selection = 0;

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                efl_event_callback_add(efl_added, EFL_TEXT_INTERACTIVE_EVENT_HAVE_SELECTION_CHANGED,
                            increment_int_changed, &i_have_selection),
                efl_event_callback_add(efl_added, EFL_TEXT_INTERACTIVE_EVENT_SELECTION_CHANGED,
                            increment_int_changed, &i_selection)
                );
   efl_event_callback_priority_add(txt, EFL_UI_SELECTION_EVENT_WM_SELECTION_CHANGED, EFL_CALLBACK_PRIORITY_BEFORE, _stop_event_soon, NULL);
   efl_text_set(txt, "Hello");
   efl_text_interactive_all_select(txt);
   Efl_Text_Cursor_Object *c1=NULL, *c2 =NULL;
   efl_text_interactive_selection_cursors_get(txt, &c1, &c2);
   ck_assert_ptr_ne(c1, NULL);
   ck_assert_ptr_ne(c2, NULL);
   fail_if(!efl_text_interactive_have_selection_get(txt));
   ck_assert_int_eq(efl_text_cursor_object_position_get(c1), 0);
   ck_assert_int_eq(efl_text_cursor_object_position_get(c2), 5);
   efl_text_interactive_all_unselect(txt);
   fail_if(efl_text_interactive_have_selection_get(txt));
   ecore_main_loop_iterate();
   ck_assert_int_eq(i_have_selection, 2);
   ck_assert_int_eq(i_selection, 1);

   /*Partial select, the select all*/
   Eo *sel1, *sel2;
   i_selection = 0;
   efl_text_interactive_selection_cursors_get(txt, &sel1, &sel2);
   efl_text_cursor_object_position_set(sel1, 1);
   efl_text_cursor_object_position_set(sel2, 2);
   ck_assert_int_eq(i_selection, 2);
   efl_text_interactive_all_select(txt);
   ck_assert_int_eq(i_selection, 3);
   ck_assert_int_eq(efl_text_cursor_object_position_get(sel1), 0);
   ck_assert_int_eq(efl_text_cursor_object_position_get(sel2), 5);

   Eo *cur1 = efl_ui_textbox_cursor_create(txt);
   Eo *cur2 = efl_ui_textbox_cursor_create(txt);
   efl_text_cursor_object_position_set(cur1, 1);
   efl_text_cursor_object_position_set(cur2, 2);
   efl_text_interactive_selection_cursors_set(txt, cur1, cur2);
   ck_assert_int_eq(i_selection, 4);
   efl_text_interactive_selection_cursors_get(txt, &sel1, &sel2);
   ck_assert_int_eq(efl_text_cursor_object_position_get(sel1),1);
   ck_assert_int_eq(efl_text_cursor_object_position_get(sel2),2);


   /*Select part then select all*/
   efl_text_interactive_all_unselect(txt);
   i_have_selection = 0, i_selection = 0;
   efl_text_cursor_object_position_set(cur1, 1);
   efl_text_cursor_object_position_set(cur2, 2);
   efl_text_interactive_selection_cursors_set(txt, cur1, cur2);
   ck_assert_int_eq(i_selection, 1);
   ck_assert_int_eq(i_have_selection, 1);
   efl_text_interactive_all_select(txt);
   ck_assert_int_eq(i_selection, 2);
   ck_assert_int_eq(i_have_selection, 1);
   efl_text_interactive_all_unselect(txt);
   ck_assert_int_eq(i_have_selection, 2);

   //cursor selection change on efl_markup_set
   txt2 = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_text_markup_set(txt2, "<ps>");

   efl_del(txt);
   efl_del(txt2);
   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(text_selection)
{
   Eo *txt;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_event_callback_priority_add(txt, EFL_UI_SELECTION_EVENT_WM_SELECTION_CHANGED, EFL_CALLBACK_PRIORITY_BEFORE, _stop_event_soon, NULL);
   efl_gfx_entity_size_set(txt, EINA_SIZE2D(300, 300));
   efl_text_set(txt, "Hello");
   get_me_to_those_events(txt);
   drag_object(txt, 2, 2, 295, 295, EINA_TRUE);
   ecore_main_loop_iterate();
   Efl_Text_Cursor_Object *c1=NULL, *c2 =NULL;
   efl_text_interactive_selection_cursors_get(txt, &c1, &c2);
   ck_assert_ptr_ne(c1, NULL);
   ck_assert_ptr_ne(c2, NULL);
   fail_if(!efl_text_interactive_have_selection_get(txt));
   ck_assert_int_eq(efl_text_cursor_object_position_get(c1), 0);
   ck_assert_int_eq(efl_text_cursor_object_position_get(c2), 5);
   efl_text_interactive_all_unselect(txt);
   fail_if(efl_text_interactive_have_selection_get(txt));
   efl_text_interactive_selection_allowed_set(txt, EINA_FALSE);
   drag_object(txt, 2, 2, 295, 295, EINA_TRUE);
   ecore_main_loop_iterate();
   fail_if(efl_text_interactive_have_selection_get(txt));
   efl_del(txt);
}
EFL_END_TEST

static void
user_changed(void *data, const Efl_Event *ev)
{
   Efl_Text_Change_Info *info = (Efl_Text_Change_Info *)ev->info;
   Efl_Text_Change_Info *stored = (Efl_Text_Change_Info *)data;
   *stored = *info;
}

static Eo *
_typing_textbox(Eo **win_out, Evas **e_out)
{
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);

   efl_gfx_entity_size_set(txt, EINA_SIZE2D(300, 300));
   efl_text_interactive_editable_set(txt, EINA_TRUE);
   efl_gfx_entity_visible_set(txt, EINA_TRUE);
   efl_ui_focus_util_focus(txt);

   *win_out = win;
   *e_out = evas_object_evas_get(txt);

   return txt;
}

static void
_type(Evas *e, const char *keyname, const char *str)
{
   evas_event_feed_key_down(e, keyname, keyname, str, str, time(NULL), NULL);
   evas_event_feed_key_up(e, keyname, keyname, str, str, time(NULL), NULL);
   ecore_main_loop_iterate();
}

typedef struct
{
   const char *content;
   int length;
   int count;
} User_Typed;

/* Typing builds the string of the change (the input filters return a copy):
 * a listener reads it while the event is raised, so it has to be alive then. */
static void
user_typed(void *data, const Efl_Event *ev)
{
   const Efl_Text_Change_Info *info = ev->info;
   User_Typed *typed = data;

   fail_if(!info->content);
   ck_assert_str_eq(info->content, typed->content);
   ck_assert_int_eq(info->length, typed->length);
   typed->count++;
}

EFL_START_TEST(text_user_change)
{
   Eo *txt;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Efl_Text_Change_Info info = {0};
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                efl_event_callback_add(efl_added, EFL_TEXT_INTERACTIVE_EVENT_CHANGED_USER, user_changed, &info)
                );
   efl_event_callback_priority_add(txt, EFL_UI_SELECTION_EVENT_WM_SELECTION_CHANGED, EFL_CALLBACK_PRIORITY_BEFORE, _stop_event_soon, NULL);
   efl_text_set(txt, "Hello");
   efl_gfx_entity_size_set(txt, EINA_SIZE2D(300, 300));
   efl_text_interactive_all_select(txt);
   efl_ui_textbox_selection_cut(txt);
   ck_assert_int_eq(info.position, 0);
   ck_assert_int_eq(info.length, 5);
   efl_del(txt);
   // In a forked run win_add() gives every call the window of the suite, which must stay.
   if (!is_forked()) efl_del(win);

   {
      User_Typed typed = { "a", 1, 0 };
      Evas *e;

      txt = _typing_textbox(&win, &e);
      efl_event_callback_add(txt, EFL_TEXT_INTERACTIVE_EVENT_CHANGED_USER, user_typed, &typed);
      _type(e, "a", "a");
      ck_assert_int_eq(typed.count, 1);

      /* A composed character: the string the compose sequence builds is the
       * one a listener reads. */
      typed.content = "\xc3\xa1";
      typed.length = 1;
      _type(e, "dead_acute", NULL);
      _type(e, "a", "a");
      ck_assert_int_eq(typed.count, 2);
      efl_del(txt);
      if (!is_forked()) efl_del(win);
   }
}
EFL_END_TEST

EFL_START_TEST(text_scroll_mode)
{
   Eo *txt, *win, *cur;
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_event_callback_priority_add(txt, EFL_UI_SELECTION_EVENT_WM_SELECTION_CHANGED, EFL_CALLBACK_PRIORITY_BEFORE, _stop_event_soon, NULL);
   cur = efl_text_interactive_main_cursor_get(txt);
   efl_text_set(txt, "Hello");
   /*scroll mode is false by default*/
   fail_if(efl_ui_textbox_scrollable_get(txt));
   efl_ui_textbox_scrollable_set(txt, !efl_ui_textbox_scrollable_get(txt));
   efl_text_cursor_object_text_insert(cur, "World");
   fail_if(!efl_ui_textbox_scrollable_get(txt));
   efl_ui_textbox_scrollable_set(txt, !efl_ui_textbox_scrollable_get(txt));
   efl_text_cursor_object_text_insert(cur, "!!!");

   ck_assert_str_eq(efl_text_get(txt),"HelloWorld!!!");
   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(text_change_event)
{
   Eo *txt;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_event_callback_priority_add(txt, EFL_UI_SELECTION_EVENT_WM_SELECTION_CHANGED, EFL_CALLBACK_PRIORITY_BEFORE, _stop_event_soon, NULL);
   efl_gfx_entity_size_set(txt, EINA_SIZE2D(300, 300));
   efl_text_set(txt, "Hello");
   int i_changed = 0;
   efl_event_callback_add(txt, EFL_UI_TEXTBOX_EVENT_CHANGED, increment_int_changed, &i_changed);
   efl_gfx_entity_visible_set(txt, EINA_TRUE);
   Evas *e = evas_object_evas_get(txt);
   efl_ui_focus_util_focus(txt);
   evas_event_feed_key_down(e, "s", "s", "s", "s", time(NULL), NULL);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(txt),"Hellos");
   ck_assert_int_eq(i_changed,1);
   ecore_main_loop_iterate();

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(text_keys_handler)
{
   Eo *txt;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_event_callback_priority_add(txt, EFL_UI_SELECTION_EVENT_WM_SELECTION_CHANGED, EFL_CALLBACK_PRIORITY_BEFORE, _stop_event_soon, NULL);
   efl_gfx_entity_size_set(txt, EINA_SIZE2D(300, 300));
   efl_text_set(txt, "Hello");

   efl_gfx_entity_visible_set(txt, EINA_TRUE);
   Evas *e = evas_object_evas_get(txt);
   efl_ui_focus_util_focus(txt);

   efl_text_cursor_object_move(efl_text_interactive_main_cursor_get(txt), EFL_TEXT_CURSOR_MOVE_TYPE_LAST);
   evas_key_modifier_on(e, "Control");
   evas_event_feed_key_down(e, "BackSpace", "BackSpace", "\b", "\b", time(NULL), NULL);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(txt),"");
   ck_assert_int_eq(efl_text_cursor_object_position_get(efl_text_interactive_main_cursor_get(txt)), 0);
   evas_event_feed_key_up(e, "BackSpace", "BackSpace", "\b", "\b", time(NULL), NULL);
   ecore_main_loop_iterate();

   efl_text_set(txt, "Hello");
   efl_text_cursor_object_position_set(efl_text_interactive_main_cursor_get(txt), 0);
   evas_key_modifier_on(e, "Control");
   evas_event_feed_key_down(e, "Delete", "Delete", "\177", "\177", time(NULL), NULL);
   ecore_main_loop_iterate();
   ck_assert_str_eq(efl_text_get(txt),"");
   ck_assert_int_eq(efl_text_cursor_object_position_get(efl_text_interactive_main_cursor_get(txt)), 0);
   evas_event_feed_key_up(e, "Delete", "Delete", "\177", "\177", time(NULL), NULL);
   ecore_main_loop_iterate();

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(text_editable)
{
   Eo *txt, *win;
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_text_font_size_set(txt, 100);
   efl_text_font_family_set(txt, "Arial");
   efl_text_interactive_editable_set(txt, !efl_text_interactive_editable_get(txt));
   ck_assert_int_eq(efl_text_font_size_get(txt), 100);
   ck_assert_str_eq(efl_text_font_family_get(txt), "Arial");

   efl_ui_widget_disabled_set(txt, EINA_TRUE);
   ck_assert_int_eq(efl_text_font_size_get(txt), 100);
   ck_assert_str_eq(efl_text_font_family_get(txt), "Arial");

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

/* Disabling is counted through the widget tree: a textbox disabled under a
 * disabled parent stays disabled when the parent is enabled again. */
EFL_START_TEST(text_disabled_counts_the_tree)
{
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Eo *box = efl_add(EFL_UI_BOX_CLASS, win);
   Eo *txt = efl_add(EFL_UI_TEXTBOX_CLASS, box);

   efl_content_set(win, box);
   efl_pack_end(box, txt);

   efl_ui_widget_disabled_set(box, EINA_TRUE);
   ck_assert(efl_ui_widget_disabled_get(txt));

   efl_ui_widget_disabled_set(txt, EINA_TRUE);
   efl_ui_widget_disabled_set(box, EINA_FALSE);
   ck_assert(efl_ui_widget_disabled_get(txt));

   efl_ui_widget_disabled_set(txt, EINA_FALSE);
   ck_assert(!efl_ui_widget_disabled_get(txt));
}
EFL_END_TEST

EFL_START_TEST(text_on_startup)
{
   Eo *txt, *win;
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   unsigned char r,g,b,a;
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
               efl_text_color_set(efl_added, 0, 255, 0, 255),
               efl_text_font_size_set(efl_added, 50),
               efl_text_font_family_set(efl_added, "Arial"));

   ck_assert_int_eq(efl_text_font_size_get(txt), 50);
   ck_assert_str_eq(efl_text_font_family_get(txt), "Arial");
   efl_text_color_get(txt, &r, &g, &b, &a);
   ck_assert_int_eq(r, 0);
   ck_assert_int_eq(g, 255);
   ck_assert_int_eq(b, 0);
   ck_assert_int_eq(a, 255);

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(text_multiline_selection)
{
   Eo *txt, *win;
   Eo *cursor1, *cursor2;
   Eina_Rect rc1, rc2;
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_text_markup_set(txt, "p1<ps/>p2<ps/>p3");
   efl_text_multiline_set(txt, EINA_FALSE);
   ecore_main_loop_iterate();
   efl_text_interactive_all_select(txt);
   efl_text_interactive_selection_cursors_get(txt, &cursor1, &cursor2);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor1, EFL_TEXT_CURSOR_TYPE_BEFORE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor2, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_ne(rc1.x, rc2.x);

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(text_singleline_cursor_movement)
{
   Eo *txt, *win;
   Eo *cursor;
   Eina_Rect rc1, rc2;
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_text_markup_set(txt, "p1<ps>p<b>2</b>2<ps>p3");
   efl_text_multiline_set(txt, EINA_FALSE);
   ecore_main_loop_iterate();

   cursor = efl_text_interactive_main_cursor_get(txt);
   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_FIRST);
   ck_assert_int_eq(efl_text_cursor_object_position_get(cursor), 0);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);

   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LAST);
   ck_assert_int_eq(efl_text_cursor_object_position_get(cursor), 9);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_ne(rc1.x, rc2.x);

   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_START);
   ck_assert_int_eq(efl_text_cursor_object_position_get(cursor), 0);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);

   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_LINE_END);
   ck_assert_int_eq(efl_text_cursor_object_position_get(cursor), 9);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_ne(rc1.x, rc2.x);

   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_PARAGRAPH_NEXT);
   ck_assert_int_eq(efl_text_cursor_object_position_get(cursor), 9); //do not move
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);

   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_PARAGRAPH_PREVIOUS);
   ck_assert_int_eq(efl_text_cursor_object_position_get(cursor), 9); //do not move
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_eq(rc1.x, rc2.x);

   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_PARAGRAPH_START);
   ck_assert_int_eq(efl_text_cursor_object_position_get(cursor), 0);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);

   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_PARAGRAPH_END);
   ck_assert_int_eq(efl_text_cursor_object_position_get(cursor), 9);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_ne(rc1.x, rc2.x);

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

EFL_START_TEST(text_multiline_singleline_cursor_pos)
{
   Eo *txt, *win;
   Eo *cursor, *cursor1, *cursor2;
   Eina_Rect rc1, rc2;
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_text_markup_set(txt, "p1<ps>p<b>2</b>2<ps>p3<ps>");
   cursor = efl_text_interactive_main_cursor_get(txt);
   cursor1 = efl_ui_textbox_cursor_create(txt);
   efl_text_cursor_object_position_set(cursor1, 4);
   cursor2 = efl_ui_textbox_cursor_create(txt);
   efl_text_cursor_object_position_set(cursor2, 8);

   efl_text_multiline_set(txt, EINA_FALSE);
   ck_assert_uint_eq(efl_text_cursor_object_content_get(cursor1), '2');
   ck_assert_uint_eq(efl_text_cursor_object_content_get(cursor2), '3');

   efl_text_cursor_object_position_set(cursor, 0);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   efl_text_multiline_set(txt, EINA_TRUE);
   ck_assert_uint_eq(efl_text_cursor_object_content_get(cursor1), '2');
   ck_assert_uint_eq(efl_text_cursor_object_content_get(cursor2), '3');
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_eq(rc1.x, rc2.x);

   efl_text_multiline_set(txt, EINA_FALSE);
   efl_text_cursor_object_position_set(cursor, 2);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   efl_text_multiline_set(txt, EINA_TRUE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_eq(rc1.x, rc2.x);
   efl_text_multiline_set(txt, EINA_FALSE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_eq(rc1.x, rc2.x);

   efl_text_multiline_set(txt, EINA_FALSE);
   efl_text_cursor_object_position_set(cursor, 3);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   efl_text_multiline_set(txt, EINA_TRUE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_ne(rc1.y, rc2.y);
   ck_assert_int_ne(rc1.x, rc2.x);
   efl_text_multiline_set(txt, EINA_FALSE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_eq(rc1.x, rc2.x);

   efl_text_multiline_set(txt, EINA_FALSE);
   efl_text_cursor_object_position_set(cursor, 4);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   efl_text_multiline_set(txt, EINA_TRUE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_ne(rc1.y, rc2.y);
   ck_assert_int_ne(rc1.x, rc2.x);
   efl_text_multiline_set(txt, EINA_FALSE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_eq(rc1.x, rc2.x);

   efl_text_multiline_set(txt, EINA_FALSE);
   efl_text_cursor_object_position_set(cursor, 10);
   rc1 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   efl_text_multiline_set(txt, EINA_TRUE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_ne(rc1.y, rc2.y);
   ck_assert_int_ne(rc1.x, rc2.x);
   efl_text_multiline_set(txt, EINA_FALSE);
   rc2 = efl_text_cursor_object_cursor_geometry_get(cursor, EFL_TEXT_CURSOR_TYPE_BEFORE);
   ck_assert_int_eq(rc1.y, rc2.y);
   ck_assert_int_eq(rc1.x, rc2.x);


   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

/*
EFL_START_TEST(text_keyboard_mouse_cluster_cursor_movement)
{
   Eo *txt;
   Eo *cursor;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   Evas *e;
   Eina_Rect rc, rc2;

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);

   efl_gfx_entity_size_set(win, EINA_SIZE2D(300, 300));
   efl_gfx_entity_size_set(txt, EINA_SIZE2D(300, 300));
   efl_ui_textbox_scrollable_set(txt, EINA_TRUE);
   get_me_to_those_events(txt);

   efl_text_markup_set(txt, "A\u1100\u1161\u11AA");
   cursor = efl_text_interactive_main_cursor_get(txt);
   efl_text_cursor_object_position_set(cursor, 1);

   e = evas_object_evas_get(txt);
   efl_ui_focus_util_focus(txt);
   evas_event_feed_key_down(e, "Right", "Right", "Right", "Right", time(NULL), NULL);

   ck_assert_int_eq(4, efl_text_cursor_object_position_get(cursor));

   efl_text_cursor_object_position_set(cursor, 1);
   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_CHARACTER_NEXT);
   efl_text_cursor_object_move(cursor, EFL_TEXT_CURSOR_MOVE_TYPE_CHARACTER_NEXT);
   rc = efl_text_cursor_object_content_geometry_get(cursor);
   rc2 = efl_ui_scrollable_viewport_geometry_get(txt);

   efl_text_cursor_object_position_set(cursor, 0);
   click_object_at(win, rc2.x + rc.x + (rc.w/2), rc2.y + rc.y + (rc.h/2));

   ck_assert_int_eq(4, efl_text_cursor_object_position_get(cursor));

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST
*/

/* The content type is the field's own: it reads back what was set whether or
 * not there is an input method to tell, and a password layout builds on it. */
EFL_START_TEST(text_input_content_type)
{
   Eo *txt, *win;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);

   efl_input_text_input_content_type_set(txt, EFL_INPUT_TEXT_CONTENT_TYPE_NONE);
   ck_assert_int_eq(efl_input_text_input_content_type_get(txt),
                    EFL_INPUT_TEXT_CONTENT_TYPE_NONE);
   efl_input_text_input_content_type_set(txt, EFL_INPUT_TEXT_CONTENT_TYPE_AUTO_COMPLETE);
   ck_assert_int_eq(efl_input_text_input_content_type_get(txt),
                    EFL_INPUT_TEXT_CONTENT_TYPE_AUTO_COMPLETE);

   efl_input_text_input_panel_layout_set(txt, EFL_INPUT_TEXT_PANEL_LAYOUT_TYPE_PASSWORD);
   ck_assert_int_eq(efl_input_text_input_content_type_get(txt),
                    EFL_INPUT_TEXT_CONTENT_TYPE_SENSITIVE_DATA);

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

static int _stack_errors;

static void
_count_stack_errors(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
                    const char *file EINA_UNUSED, const char *fnc, int line EINA_UNUSED,
                    const char *fmt EINA_UNUSED, void *data EINA_UNUSED,
                    va_list args EINA_UNUSED)
{
   if ((level <= EINA_LOG_LEVEL_ERR) && fnc && strstr(fnc, "stack"))
     _stack_errors++;
}

/* A scrollable textbox keeps its text inside the scroller's pan while the
 * cursor is a member of the layout. The cursor used to be stacked above the
 * text across those two smart parents, which evas refuses and logs, every
 * time such a textbox was built. */
EFL_START_TEST(text_scrollable_cursor_stack)
{
   Eo *win, *txt;

   win = win_add(NULL, "entry", EFL_UI_WIN_TYPE_BASIC);
   _stack_errors = 0;
   eina_log_print_cb_set(_count_stack_errors, NULL);
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_ui_textbox_scrollable_set(efl_added, EINA_TRUE),
                 efl_text_set(efl_added, "scrolling"));
   efl_gfx_entity_size_set(txt, EINA_SIZE2D(200, 40));
   efl_gfx_entity_size_set(win, EINA_SIZE2D(200, 40));
   get_me_to_those_events(txt);
   eina_log_print_cb_set(eina_log_print_cb_stderr, NULL);
   ck_assert_int_eq(_stack_errors, 0);
}
EFL_END_TEST

static void
_editable_signal(void *data, Eo *obj EINA_UNUSED, const char *emission,
                 const char *source EINA_UNUSED)
{
   const char **last = data;

   *last = emission;
}

/* The theme paints a field only while the textbox is editable, and learns
 * which it is from a signal: one sent when the theme is ready, and one on
 * every change. */
EFL_START_TEST(text_editable_signal)
{
   const char *last = NULL;
   Eo *txt;
   Eo *win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);

   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);
   efl_layout_signal_callback_add(txt, "efl,state,editable,*", "efl", &last,
                                  _editable_signal, NULL);
   ck_assert_ptr_eq(last, NULL);

   efl_text_interactive_editable_set(txt, EINA_FALSE);
   efl_layout_signal_process(txt, EINA_FALSE);
   ck_assert_ptr_ne(last, NULL);
   ck_assert_str_eq(last, "efl,state,editable,off");
   efl_text_interactive_editable_set(txt, EINA_TRUE);
   efl_layout_signal_process(txt, EINA_FALSE);
   ck_assert_str_eq(last, "efl,state,editable,on");

   last = NULL;
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_layout_signal_callback_add(efl_added, "efl,state,editable,*", "efl",
                                                &last, _editable_signal, NULL));
   efl_layout_signal_process(txt, EINA_FALSE);
   ck_assert_ptr_ne(last, NULL);
   ck_assert_str_eq(last, "efl,state,editable,on");

   last = NULL;
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win,
                 efl_layout_signal_callback_add(efl_added, "efl,state,editable,*", "efl",
                                                &last, _editable_signal, NULL),
                 efl_text_interactive_editable_set(efl_added, EINA_FALSE));
   efl_layout_signal_process(txt, EINA_FALSE);
   ck_assert_ptr_ne(last, NULL);
   ck_assert_str_eq(last, "efl,state,editable,off");
}
EFL_END_TEST

// The text of a mapped file is loaded, whichever way the mapping was set.
EFL_START_TEST(text_interactive_mmap_load)
{
   Eo *win, *txt;
   Eina_File *file;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   txt = efl_add(EFL_UI_INTERNAL_TEXT_INTERACTIVE_CLASS, win);

   file = eina_file_virtualize("text-interactive-test", "hello", 5, EINA_TRUE);
   ck_assert_ptr_ne(file, NULL);
   ck_assert(efl_file_simple_mmap_load(txt, file, NULL));
   ck_assert_str_eq(efl_file_get(txt), "text-interactive-test");
   ck_assert_str_eq(efl_text_get(txt), "hello");
   eina_file_close(file);

   ck_assert(efl_file_simple_mmap_load(txt, NULL, NULL));
   ck_assert_ptr_eq(efl_file_get(txt), NULL);
   ck_assert_str_eq(efl_text_get(txt), "");
}
EFL_END_TEST

#ifdef HAVE_ECORE_IMF
/* An input method of our own, so that what it commits can be driven from the
 * test. */
static Ecore_IMF_Context *_test_imf_context;
static int _test_imf_deleted;

static void
_test_imf_del(Ecore_IMF_Context *ctx EINA_UNUSED)
{
   _test_imf_deleted++;
}

static const Ecore_IMF_Context_Class _test_imf_class =
{
   NULL, _test_imf_del, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
   NULL,
};

static Ecore_IMF_Context *
_test_imf_create(void)
{
   _test_imf_context = ecore_imf_context_new(&_test_imf_class);

   return _test_imf_context;
}

static const Ecore_IMF_Context_Info _test_imf_info =
{
   "efl_ui_test_imf", "a test input method", "", "evas", 0
};

static Eo *
_imf_textbox(Eo **win_out, Evas **e_out)
{
   Eo *txt;

   ecore_imf_module_register(&_test_imf_info, _test_imf_create, NULL);
   setenv("ECORE_IMF_MODULE", "efl_ui_test_imf", 1);
   _test_imf_context = NULL;
   _test_imf_deleted = 0;
   txt = _typing_textbox(win_out, e_out);
   ck_assert_ptr_ne(_test_imf_context, NULL);

   return txt;
}

static void
_imf_commit(const char *text)
{
   ecore_imf_context_event_callback_call(_test_imf_context, ECORE_IMF_CALLBACK_COMMIT, (void *) text);
}

/* What an input method commits is text: a "<" is a "<", not the start of a
 * tag, and it must not turn up as the markup that stands for it. */
EFL_START_TEST(text_input_method_commit_is_text)
{
   Eo *win, *txt;
   Evas *e;

   txt = _imf_textbox(&win, &e);

   _imf_commit("<");
   ck_assert_str_eq(efl_text_get(txt), "<");

   _imf_commit("b&c");
   ck_assert_str_eq(efl_text_get(txt), "<b&c");
}
EFL_END_TEST

/* A password field wraps what it inserts in format tags of its own. They are
 * formatting, not characters of the field. */
EFL_START_TEST(text_input_method_password_commit)
{
   Eo *win, *txt;
   Evas *e;

   txt = _imf_textbox(&win, &e);
   efl_text_password_set(txt, EINA_TRUE);

   _imf_commit("ab");
   _imf_commit("c");
   ck_assert_str_eq(efl_text_get(txt), "abc");
}
EFL_END_TEST

/* The input method context is the text object's own: it goes with it. */
EFL_START_TEST(text_input_method_context_is_released)
{
   Eo *win, *txt;
   Evas *e;

   txt = _imf_textbox(&win, &e);
   ck_assert_int_eq(_test_imf_deleted, 0);

   efl_del(txt);
   ck_assert_int_eq(_test_imf_deleted, 1);
}
EFL_END_TEST
#endif

static void
_stop_context_open(void *data, const Efl_Event *ev)
{
   int *count = data;

   (*count)++;
   efl_event_callback_stop(ev->object);
}

static void
_count_context_open(void *data, const Efl_Event *ev EINA_UNUSED)
{
   int *count = data;

   (*count)++;
}

static Eo *
_popup_get(Eo *txt)
{
   Eina_Iterator *it = efl_children_iterator_new(txt);
   Eo *child, *popup = NULL;

   EINA_ITERATOR_FOREACH(it, child)
     {
        if (efl_isa(child, EFL_UI_POPUP_CLASS)) popup = child;
     }
   eina_iterator_free(it);

   return popup;
}

/* A long press asks for the context menu. */
EFL_START_TEST(text_context_menu_handler_can_stop_it)
{
   int stopped = 0, seen = 0;
   Eo *win, *txt;
   Evas *e;

   txt = _typing_textbox(&win, &e);

   /* a handler that lets it through is run, and the menu is shown */
   efl_event_callback_add(txt, EFL_UI_TEXTBOX_EVENT_CONTEXT_OPEN, _count_context_open, &seen);
   efl_event_callback_call(txt, EFL_INPUT_EVENT_LONGPRESSED, NULL);
   ck_assert_int_eq(seen, 1);
   ck_assert_ptr_ne(_popup_get(txt), NULL);
   efl_event_callback_call(_popup_get(txt), EFL_UI_POPUP_EVENT_BACKWALL_CLICKED, NULL);

   /* one that stops it owns the request: no built-in menu */
   txt = _typing_textbox(&win, &e);
   efl_event_callback_priority_add(txt, EFL_UI_TEXTBOX_EVENT_CONTEXT_OPEN,
                                   EFL_CALLBACK_PRIORITY_BEFORE, _stop_context_open, &stopped);
   efl_event_callback_call(txt, EFL_INPUT_EVENT_LONGPRESSED, NULL);
   ck_assert_int_eq(stopped, 1);
   ck_assert_ptr_eq(_popup_get(txt), NULL);
}
EFL_END_TEST

/* Puts text on the clipboard of the application and pastes it into txt. */
static void
_paste_text(Eo *txt, const char *text)
{
   Eo *source = efl_add(EFL_UI_TEXTBOX_CLASS, efl_parent_get(txt));

   efl_text_set(source, text);
   efl_text_interactive_all_select(source);
   efl_ui_textbox_selection_copy(source);

   efl_ui_textbox_selection_paste(txt);
   ecore_main_loop_iterate();
   efl_del(source);
}

EFL_START_TEST(text_cnp_dnd_mode)
{
   Eo *win, *txt;
   Evas *e;

   txt = _typing_textbox(&win, &e);

   /* what can be pasted is text and markup, unless the application says
    * otherwise */
   ck_assert_int_eq(efl_ui_textbox_cnp_dnd_mode_get(txt), EFL_UI_TEXTBOX_CNP_CONTENT_MARKUP);
   _paste_text(txt, "abc");
   ck_assert_str_eq(efl_text_get(txt), "abc");

   efl_ui_textbox_cnp_dnd_mode_set(txt, EFL_UI_TEXTBOX_CNP_CONTENT_TEXT);
   ck_assert_int_eq(efl_ui_textbox_cnp_dnd_mode_get(txt), EFL_UI_TEXTBOX_CNP_CONTENT_TEXT);

   efl_ui_textbox_cnp_dnd_mode_set(txt, EFL_UI_TEXTBOX_CNP_CONTENT_NOTHING);
   ck_assert_int_eq(efl_ui_textbox_cnp_dnd_mode_get(txt), EFL_UI_TEXTBOX_CNP_CONTENT_NOTHING);
   _paste_text(txt, "def");
   ck_assert_str_eq(efl_text_get(txt), "abc");
}
EFL_END_TEST

EFL_START_TEST(text_markup_util)
{
   char *out;

   out = efl_text_markup_util_text_to_markup("a < b & c\nd");
   ck_assert_str_eq(out, "a &lt; b &amp; c<br/>d");
   free(out);

   out = efl_text_markup_util_markup_to_text("<b>bold</b> &lt;x&gt;<br/>y");
   ck_assert_str_eq(out, "bold <x>\ny");
   free(out);

   /* what goes through markup comes back as it was */
   out = efl_text_markup_util_text_to_markup("1 < 2 && <tag>");
   {
      char *back = efl_text_markup_util_markup_to_text(out);

      ck_assert_str_eq(back, "1 < 2 && <tag>");
      free(back);
   }
   free(out);
}
EFL_END_TEST

/* Prediction hints are kept by the field: they read back without an input
 * method, and a NULL value removes one. */
EFL_START_TEST(text_prediction_hints)
{
   Eo *txt, *win;

   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
   txt = efl_add(EFL_UI_TEXTBOX_CLASS, win);

   efl_input_text_prediction_hint_set(txt, "city names");
   ck_assert_str_eq(efl_input_text_prediction_hint_get(txt), "city names");

   ck_assert(efl_input_text_prediction_hint_hash_set(txt, "context", "travel"));
   ck_assert_str_eq(efl_input_text_prediction_hint_hash_get(txt, "context"), "travel");
   ck_assert(efl_input_text_prediction_hint_hash_set(txt, "context", "work"));
   ck_assert_str_eq(efl_input_text_prediction_hint_hash_get(txt, "context"), "work");
   ck_assert(efl_input_text_prediction_hint_hash_set(txt, "context", NULL));
   ck_assert_ptr_eq(efl_input_text_prediction_hint_hash_get(txt, "context"), NULL);

   efl_del(txt);
   efl_del(win);
}
EFL_END_TEST

static const char *_drop_text;
static const char *_drop_type;

static Eina_Future *
_fake_drop_data_get(Eo *obj EINA_UNUSED, void *pd EINA_UNUSED, unsigned int seat EINA_UNUSED, Eina_Iterator *types)
{
   Eina_Content *content;
   Eina_Value value;

   eina_iterator_free(types);
   content = eina_content_new((Eina_Slice)EINA_SLICE_STR_FULL(_drop_text), _drop_type);
   value = eina_value_content_init(content);
   eina_content_free(content);
   return eina_future_resolved(efl_loop_future_scheduler_get(efl_main_loop_get()), value);
}

/* A real drop needs a drag session, which a test cannot start. This raises
 * the drop event the way the drop layer does and answers the request for the
 * dropped data itself. The answer is an override of the textbox, which goes
 * with it: a filter may have deleted it by the time the drop is handled. */
static void
_drop(Eo *txt, const char *type, const char *text)
{
   EFL_OPS_DEFINE(ops, EFL_OBJECT_OP_FUNC(efl_ui_dnd_drop_data_get, _fake_drop_data_get));
   Efl_Ui_Drop_Dropped_Event ev = { 0 };
   Eina_Array *types = eina_array_new(1);

   _drop_text = text;
   _drop_type = type;
   ck_assert(efl_object_override(txt, &ops));
   eina_array_push(types, type);
   ev.dnd.available_types = eina_array_accessor_new(types);
   ev.action = "copy";
   efl_event_callback_call(txt, EFL_UI_DND_EVENT_DROP_DROPPED, &ev);
   ecore_main_loop_iterate();
   eina_accessor_free(ev.dnd.available_types);
   eina_array_free(types);
}

/* What is dropped is taken when its type is one the field asked for, and
 * only then. */
EFL_START_TEST(text_drop_accepts_the_types_it_asked_for)
{
   int inserted = 0;
   Eo *win, *txt;
   Evas *e;

   txt = _typing_textbox(&win, &e);
   efl_event_callback_add(txt, EFL_TEXT_INTERACTIVE_EVENT_CHANGED_USER, increment_int_changed, &inserted);

   _drop(txt, "text/plain;charset=utf-8", "ab");
   ck_assert_str_eq(efl_text_get(txt), "ab");
   ck_assert_int_eq(inserted, 1);

   /* images are not asked for by default */
   _drop(txt, "image/png", "file:///nonexistent.png");
   ck_assert_int_eq(inserted, 1);

   efl_ui_textbox_cnp_dnd_mode_set(txt, EFL_UI_TEXTBOX_CNP_CONTENT_IMAGE);
   _drop(txt, "text/plain;charset=utf-8", "cd");
   ck_assert_str_eq(efl_text_get(txt), "ab");
   _drop(txt, "image/png", "file:///nonexistent.png");
   ck_assert_int_eq(inserted, 2);

   efl_ui_textbox_cnp_dnd_mode_set(txt, EFL_UI_TEXTBOX_CNP_CONTENT_IMAGE | EFL_UI_TEXTBOX_CNP_CONTENT_TEXT);
   _drop(txt, "application/x-unknown", "zzz");
   ck_assert_str_eq(efl_text_get(txt), "ab");
   ck_assert_int_eq(inserted, 2);
   _drop(txt, "text/plain;charset=utf-8", "cd");
   ck_assert_str_eq(efl_text_get(txt), "abcd");
   ck_assert_int_eq(inserted, 3);
}
EFL_END_TEST

void efl_ui_test_text(TCase *tc)
{
   tcase_add_test(tc, text_scrollable_cursor_stack);
   tcase_add_test(tc, text_cnp);
   tcase_add_test(tc, text_interactive_mmap_load);
   tcase_add_test(tc, text_cnp_keeps_scroll_holds);
   tcase_add_test(tc, text_all_select_all_unselect);
   tcase_add_test(tc, text_selection);
   tcase_add_test(tc, text_user_change);
   tcase_add_test(tc, text_scroll_mode);
   tcase_add_test(tc, text_change_event);
   tcase_add_test(tc, text_keys_handler);
   tcase_add_test(tc, text_editable);
   tcase_add_test(tc, text_disabled_counts_the_tree);
   tcase_add_test(tc, text_editable_signal);
   tcase_add_test(tc, text_multiline_selection);
   tcase_add_test(tc, text_singleline_cursor_movement);
   tcase_add_test(tc, text_multiline_singleline_cursor_pos);
   tcase_add_test(tc, text_on_startup);
   tcase_add_test(tc, text_input_content_type);
#ifdef HAVE_ECORE_IMF
   tcase_add_test(tc, text_input_method_commit_is_text);
   tcase_add_test(tc, text_input_method_password_commit);
   tcase_add_test(tc, text_input_method_context_is_released);
#endif
   tcase_add_test(tc, text_context_menu_handler_can_stop_it);
   tcase_add_test(tc, text_drop_accepts_the_types_it_asked_for);
   tcase_add_test(tc, text_cnp_dnd_mode);
   tcase_add_test(tc, text_markup_util);
   tcase_add_test(tc, text_prediction_hints);
// works on some systemd and not others - is suepct font or harfbuzz system
// dependency issue... for now - disable.
//   tcase_add_test(tc, text_keyboard_mouse_cluster_cursor_movement);
}
