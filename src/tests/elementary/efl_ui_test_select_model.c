/* EFL - EFL library
 * Copyright (C) 2013 Cedric Bail
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation; either
 * version 2.1 of the License, or (at your option) any later version.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library;
 * if not, see <http://www.gnu.org/licenses/>.
 */

#ifdef HAVE_CONFIG_H
# include "config.h"
#endif

#include <Ecore.h>
#include <Eio.h>
#include <unistd.h>

#include "efl_ui_suite.h"

static const int child_number = 3;
static const int base_ints[] = { 41, 42, 43 };
static const Eina_Bool base_selections[] = { EINA_FALSE, EINA_FALSE, EINA_TRUE };

static Eina_Value
_selection_children_slice_get_then(void *data EINA_UNUSED,
                                   const Eina_Value v,
                                   const Eina_Future *dead_future EINA_UNUSED)
{
   unsigned int i, len;
   Efl_Model *child = NULL;

   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p_int = NULL;
        Eina_Value *p_bool = NULL;
        Eina_Value *p_index = NULL;
        int v_int = 0;
        unsigned int index = 0;
        Eina_Bool v_bool = EINA_FALSE;

        p_bool = efl_model_property_get(child, "selected");
        p_int = efl_model_property_get(child, "test_p_int");
        p_index = efl_model_property_get(child, "child.index");

        eina_value_get(p_bool, &v_bool);
        eina_value_get(p_int, &v_int);
        fail_if(!eina_value_uint_convert(p_index, &index));

        fail_if(v_bool != base_selections[i]);
        fail_if(v_int != base_ints[i]);
        ck_assert_int_eq(i, index);

        eina_value_free(p_bool);
        eina_value_free(p_int);
        eina_value_free(p_index);
     }

   ecore_main_loop_quit();

   return v;
}

static Eina_Value
_wait_propagate(void *data EINA_UNUSED,
                const Eina_Value v,
                const Eina_Future *dead_future EINA_UNUSED)
{
   ecore_main_loop_quit();
   return v;
}

EFL_START_TEST(efl_test_select_model)
{
   Efl_Generic_Model *base_model, *child;
   int i;
   Eina_Value v = { 0 };
   Efl_Ui_Select_Model *model;
   Eina_Future *future;
   Eina_Iterator *it;
   unsigned int *index;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);

   for (i = 0; i < child_number; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        ck_assert(eina_value_set(&v, base_ints[i]));
        efl_model_property_set(child, "test_p_int", &v);
     }

   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                   efl_ui_view_model_set(efl_added, base_model));
   ck_assert(!!model);

   future = efl_model_property_ready_get(model, "child.selected");
   eina_future_then(future, _wait_propagate, NULL, NULL);

   efl_model_property_set(model, "child.selected", eina_value_int_new(2));
   ecore_main_loop_begin();

   future = efl_model_children_slice_get(model, 0, efl_model_children_count_get(model));
   eina_future_then(future, _selection_children_slice_get_then, NULL, NULL);

   ecore_main_loop_begin();

   it = efl_ui_multi_selectable_selected_indexes_iterator_new(model);
   EINA_ITERATOR_FOREACH(it, index)
     fail_if(*index != 2);
   eina_iterator_free(it);

   it = efl_ui_multi_selectable_unselected_indexes_iterator_new(model);
   EINA_ITERATOR_FOREACH(it, index)
     fail_if(*index == 2);
   eina_iterator_free(it);

   efl_model_property_set(model, "child.selected", eina_value_int_new(1));

   // both were made with efl_add_ref: the refs are the test's to give back
   efl_unref(model);
   efl_unref(base_model);
   eina_value_flush(&v);
}
EFL_END_TEST

/* The first child, selected and then asked about.
 *
 * Selection is a bit per child in @Efl.Boolean_Model and reading it back is
 * that model's iterator, which walked from one rather than from zero: a
 * selection that included the first child came back one short and every
 * other answer was right, so nothing noticed. Which child is picked first is
 * not an unusual thing for a person to do.
 *
 * All three are selected here rather than only the first, so that a count
 * one short is a failure and not an empty answer that could be anything. */
EFL_START_TEST(efl_test_select_model_selects_the_first)
{
   Efl_Model *base_model, *model, *child;
   Eina_Value v = EINA_VALUE_EMPTY;
   Eina_Iterator *it;
   unsigned int *index, seen = 0, i;
   Eina_Bool got[3] = { EINA_FALSE, EINA_FALSE, EINA_FALSE };

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);

   for (i = 0; i < 3; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        ck_assert(eina_value_set(&v, (int) i));
        efl_model_property_set(child, "test_p_int", &v);
     }

   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   ck_assert(!!model);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);

   efl_ui_multi_selectable_index_range_select(model, 0, 2);
   /* One future per child, so more than one turn of the loop. */
   for (i = 0; i < 8; i++) ecore_main_loop_iterate();

   it = efl_ui_multi_selectable_selected_indexes_iterator_new(model);
   ck_assert_ptr_ne(it, NULL);
   EINA_ITERATOR_FOREACH(it, index)
     {
        ck_assert_int_lt(*index, 3);
        got[*index] = EINA_TRUE;
        seen++;
     }
   eina_iterator_free(it);

   ck_assert_int_eq(seen, 3);
   for (i = 0; i < 3; i++) ck_assert_int_eq(got[i], EINA_TRUE);

   /* And the other way round: with everything selected, nothing is not. */
   it = efl_ui_multi_selectable_unselected_indexes_iterator_new(model);
   ck_assert_ptr_ne(it, NULL);
   seen = 0;
   EINA_ITERATOR_FOREACH(it, index) seen++;
   eina_iterator_free(it);
   ck_assert_int_eq(seen, 0);

   eina_value_flush(&v);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

/* The indices an iterator gives, one bit each. */
static unsigned int
_index_mask(Eina_Iterator *it)
{
   unsigned int *index, mask = 0;

   ck_assert_ptr_ne(it, NULL);
   EINA_ITERATOR_FOREACH(it, index)
     {
        ck_assert_int_lt(*index, 32);
        mask |= 1 << *index;
     }
   eina_iterator_free(it);
   return mask;
}

/* The names used before 1.30 answer as the ones that replace them. */
EFL_START_TEST(efl_test_select_model_deprecated_names)
{
   Efl_Model *base_model, *model;
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 5; ++i)
     ck_assert(!!efl_model_child_add(base_model));

   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   efl_ui_multi_selectable_index_range_select(model, 1, 2);
   for (i = 0; i < 8; i++) ecore_main_loop_iterate();

   ck_assert_int_eq(_index_mask(efl_ui_multi_selectable_selected_indexes_iterator_new(model)),
                    0x06);
   ck_assert_int_eq(_index_mask(efl_ui_multi_selectable_unselected_indexes_iterator_new(model)),
                    0x19);
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
   ck_assert_int_eq(_index_mask(efl_ui_multi_selectable_selected_ndx_iterator_new(model)),
                    0x06);
   ck_assert_int_eq(_index_mask(efl_ui_multi_selectable_unselected_ndx_iterator_new(model)),
                    0x19);
#pragma GCC diagnostic pop

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

/* A range given high end first is the same range, and unselecting
 * everything in an empty model is nothing to do. */
EFL_START_TEST(efl_test_select_model_reversed_range)
{
   Efl_Model *base_model, *model, *empty_base, *empty;
   Eina_Iterator *it;
   unsigned int *index, seen = 0, i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; ++i)
     ck_assert(!!efl_model_child_add(base_model));

   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);

   efl_ui_multi_selectable_index_range_select(model, 2, 0);
   for (i = 0; i < 8; i++) ecore_main_loop_iterate();

   it = efl_ui_multi_selectable_selected_indexes_iterator_new(model);
   EINA_ITERATOR_FOREACH(it, index) seen++;
   eina_iterator_free(it);
   ck_assert_int_eq(seen, 3);

   empty_base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   empty = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, empty_base));
   efl_ui_multi_selectable_all_unselect(empty);
   for (i = 0; i < 8; i++) ecore_main_loop_iterate();

   efl_unref(empty);
   efl_unref(empty_base);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

/* In single mode, allow_manual_deselection decides whether the model may end
 * up with nothing selected. It defaults to allowing it, the same as
 * Efl.Ui.Collection does; turning it off makes the last selection stick.
 *
 * This is checked on the model directly rather than through a view: the
 * property is documented in terms of clicking, but a model has no clicks, and
 * a model driven from code has to behave the same way. */
EFL_START_TEST(efl_test_select_model_manual_deselection)
{
   Efl_Model *base_model, *model, *child;
   Eina_Value v = EINA_VALUE_EMPTY;
   Eina_Value *readback;
   Eina_Bool selected = EINA_FALSE;
   int i;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);

   for (i = 0; i < 3; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        ck_assert(eina_value_set(&v, i));
        efl_model_property_set(child, "test_p_int", &v);
     }

   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   ck_assert(!!model);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);

   /* Allowed by default, as Efl.Ui.Collection has it. */
   ck_assert_int_eq(efl_ui_selectable_allow_manual_deselection_get(model), EINA_TRUE);

   efl_ui_selectable_allow_manual_deselection_set(model, EINA_FALSE);
   ck_assert_int_eq(efl_ui_selectable_allow_manual_deselection_get(model), EINA_FALSE);

   /* Select one, then try to give it back. */
   v = eina_value_int_init(1);
   efl_model_property_set(model, "child.selected", &v);
   ecore_main_loop_iterate();

   {
      Eina_Value keep = eina_value_bool_init(EINA_FALSE);
      Efl_Model *sel = efl_ui_selectable_last_selected_get(model);

      ck_assert_ptr_ne(sel, NULL);
      efl_model_property_set(sel, "self.selected", &keep);
      eina_value_flush(&keep);
      ecore_main_loop_iterate();
      ecore_main_loop_iterate();

      readback = efl_model_property_get(sel, "selected");
      ck_assert_ptr_ne(readback, NULL);
      eina_value_bool_get(readback, &selected);
      eina_value_free(readback);

      /* Refused: something is still selected. */
      ck_assert_int_eq(selected, EINA_TRUE);
      ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), sel);
   }

   eina_value_flush(&v);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Bool
_state_get(Eo *child, const char *name)
{
   Eina_Value *r = efl_model_property_get(child, name);
   Eina_Bool b = EINA_FALSE;

   ck_assert(!!r);
   ck_assert(eina_value_type_get(r) == EINA_VALUE_TYPE_BOOL);
   eina_value_bool_get(r, &b);
   eina_value_free(r);
   return b;
}

static Eina_Value
_state_ignore(void *data EINA_UNUSED, const Eina_Value v,
              const Eina_Future *dead_future EINA_UNUSED)
{
   return v;
}

// Leaving multiple selection for single keeps the row that was selected last, as
// Efl.Ui.Collection does (it keeps the last of its selected items), and unselects the
// others. Going to none unselects everything, in both.
static unsigned int
_selected_count(Efl_Ui_Select_Model *model, unsigned int *first)
{
   Eina_Iterator *it = efl_ui_multi_selectable_selected_indexes_iterator_new(model);
   unsigned int *index, n = 0;

   if (first) *first = (unsigned int) -1;
   EINA_ITERATOR_FOREACH(it, index)
     {
        if (!n && first) *first = *index;
        n++;
     }
   eina_iterator_free(it);
   return n;
}

EFL_START_TEST(efl_test_select_model_multi_to_single_keeps_last)
{
   Efl_Model *base_model, *model, *child;
   Eina_Value v = EINA_VALUE_EMPTY;
   unsigned int i, first = 99;

   eina_value_setup(&v, EINA_VALUE_TYPE_INT);
   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);
   for (i = 0; i < 6; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        ck_assert(eina_value_set(&v, (int) i));
        efl_model_property_set(child, "test_p_int", &v);
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   ck_assert(!!model);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);

   // (one at a time, the last one is the one selected last)
   efl_ui_multi_selectable_index_range_select(model, 1, 1);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_index_range_select(model, 4, 4);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_index_range_select(model, 2, 2);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 3);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 2);

   // none: everything goes
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 0);

   eina_value_flush(&v);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// In single mode, selecting by index replaces the selection, as selecting the row does.
EFL_START_TEST(efl_test_select_model_single_index_select_replaces)
{
   Efl_Model *base_model, *model;
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);

   efl_ui_multi_selectable_index_range_select(model, 2, 2);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 2);

   efl_ui_multi_selectable_index_range_select(model, 4, 4);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 4);
   ck_assert_int_eq(efl_composite_model_index_get(efl_ui_selectable_last_selected_get(model)), 4);

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// The row selected last was unselected before leaving multiple selection: the lowest
// still selected is kept, and it is the selected one from then on, so a single selection
// that follows replaces it rather than joining it.
EFL_START_TEST(efl_test_select_model_multi_to_single_keeps_one_without_last)
{
   Efl_Model *base_model, *model;
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);

   efl_ui_multi_selectable_index_range_select(model, 1, 1);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_index_range_select(model, 4, 4);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_index_range_unselect(model, 4, 4);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), NULL);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);
   ck_assert_ptr_ne(efl_ui_selectable_last_selected_get(model), NULL);
   ck_assert_int_eq(efl_composite_model_index_get(efl_ui_selectable_last_selected_get(model)), 1);

   efl_ui_multi_selectable_index_range_select(model, 3, 3);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 3);

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// Leaving multiple selection, then selecting another row before the kept one is known:
// the later selection is the one that stays.
EFL_START_TEST(efl_test_select_model_multi_to_single_select_at_once)
{
   Efl_Model *base_model, *model;
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);

   efl_ui_multi_selectable_index_range_select(model, 1, 1);
   efl_ui_multi_selectable_index_range_select(model, 4, 4);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_index_range_unselect(model, 4, 4);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_multi_selectable_index_range_select(model, 3, 3);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 3);

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// Single mode holds one row even when several selections are asked for in one turn,
// before any of them committed: the last one asked for is the one.
EFL_START_TEST(efl_test_select_model_single_selects_in_one_turn)
{
   Efl_Model *base_model, *model;
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 8; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);

   efl_ui_multi_selectable_index_range_select(model, 1, 3);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 3);

   efl_ui_multi_selectable_index_range_select(model, 5, 5);
   efl_ui_multi_selectable_index_range_select(model, 0, 0);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 0);
   ck_assert_int_eq(efl_composite_model_index_get(efl_ui_selectable_last_selected_get(model)), 0);

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// Going to none unselects every row, whatever mode it comes from: a row selected but not
// known as the last one (kept on leaving multiple selection, before it is fetched) does not
// come back on the next switch to multiple selection.
EFL_START_TEST(efl_test_select_model_single_to_none_unselects_all)
{
   Efl_Model *base_model, *model;
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   efl_ui_multi_selectable_index_range_select(model, 1, 1);
   efl_ui_multi_selectable_index_range_select(model, 4, 4);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_index_range_unselect(model, 4, 4);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 1);

   // single keeps row 1, then none at once, before row 1 is known as the last one
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 0);

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// A row that left while the slice holding it was pending has no index: selecting it
// selects nothing and does not make it the selected one.
static Eina_Value
_gone_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **kids = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        if (i < 2) kids[i] = efl_ref(c);
     }
   return v;
}

EFL_START_TEST(efl_test_select_model_gone_row_is_not_selected)
{
   Efl_Model *base_model, *model, *rows[3];
   Eo *kids[2] = { NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; ++i)
     {
        rows[i] = efl_model_child_add(base_model);
        ck_assert(!!rows[i]);
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);

   eina_future_then(efl_model_children_slice_get(model, 0, 2), _gone_then, kids, NULL);
   efl_model_child_del(base_model, rows[0]);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_ptr_ne(kids[0], NULL);
   ck_assert_int_eq(efl_composite_model_index_get(kids[0]), 0xFFFFFFFF);

   eina_future_cancel(efl_model_property_set(kids[0], "self.selected", &select));
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), NULL);
   ck_assert_int_eq(_selected_count(model, NULL), 0);

   // and the row that is there now is still selectable
   eina_future_cancel(efl_model_property_set(kids[1], "self.selected", &select));
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 1);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), kids[1]);

   efl_unref(kids[0]);
   efl_unref(kids[1]);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// Single mode: a row selected directly (a click) after a selection by index was asked for,
// before that one fetched its row, is the later one and wins.
EFL_START_TEST(efl_test_select_model_single_later_direct_select_wins)
{
   Efl_Model *base_model, *model;
   Eo *kids[2] = { NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 10; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_multi_selectable_index_range_select(model, 2, 2);
   eina_future_then(efl_model_children_slice_get(model, 8, 1), _gone_then, kids, NULL);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!kids[0]);
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 2);

   efl_ui_multi_selectable_index_range_select(model, 5, 5);
   eina_future_then(efl_model_property_set(kids[0], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 8);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), kids[0]);

   efl_unref(kids[0]);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// Single mode: selecting a row that is the selected one already changes nothing, and
// so does not cancel a selection by index that was asked for and is on its way.
EFL_START_TEST(efl_test_select_model_noop_select_keeps_index_select)
{
   Efl_Model *base_model, *model;
   Eo *kids[2] = { NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 10; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   eina_future_then(efl_model_children_slice_get(model, 2, 1), _gone_then, kids, NULL);
   for (i = 0; (i < 12) && !kids[0]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!kids[0]);
   eina_future_then(efl_model_property_set(kids[0], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 2);

   efl_ui_multi_selectable_index_range_select(model, 5, 5);
   eina_future_then(efl_model_property_set(kids[0], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 5);

   efl_unref(kids[0]);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// Leaving multiple selection, then picking one of the rows that were selected, in the same
// turn: the unselects of the others, which arrive later, must not take the pick away.
EFL_START_TEST(efl_test_select_model_multi_to_single_pick_a_selected_row)
{
   Efl_Model *base_model, *model;
   Eo *kids[2] = { NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   eina_future_then(efl_model_children_slice_get(model, 0, 2), _gone_then, kids, NULL);
   for (i = 0; (i < 12) && !kids[1]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!kids[1]);

   efl_ui_multi_selectable_index_range_select(model, 1, 1);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_index_range_select(model, 4, 4);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   efl_ui_multi_selectable_index_range_select(model, 2, 2);
   for (i = 0; i < 8; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 3);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   eina_future_then(efl_model_property_set(kids[1], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);
   ck_assert_ptr_ne(efl_ui_selectable_last_selected_get(model), NULL);
   ck_assert_int_eq(efl_composite_model_index_get(efl_ui_selectable_last_selected_get(model)), 1);

   efl_unref(kids[0]);
   efl_unref(kids[1]);
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Value
_four_rows_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **rows = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        rows[i] = efl_ref(c);
     }
   return v;
}

// The fallback takes over when the selected row is unselected directly.
EFL_START_TEST(efl_test_select_model_fallback_after_direct_unselect)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   Eina_Value unselect = eina_value_bool_init(EINA_FALSE);
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   eina_future_then(efl_model_children_slice_get(model, 0, 4), _four_rows_then, rows, NULL);
   for (i = 0; (i < 12) && !rows[3]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!rows[3]);

   efl_ui_selectable_fallback_selection_set(model, rows[0]);
   efl_ui_multi_selectable_index_range_select(model, 3, 3);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 3);

   eina_future_then(efl_model_property_set(rows[3], "self.selected", &unselect),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 0);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), rows[0]);

   for (i = 0; i < 4; i++)
     {
        efl_unref(rows[i]);
     }
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// Going to none unselects every row, whatever allow_manual_deselection says: that is not a
// person giving up the selection but the mode taking it away. Back in single mode nothing
// is selected, whether the mode came back at once or after the unselects ran.
EFL_START_TEST(efl_test_select_model_none_clears_without_manual_deselection)
{
   Efl_Model *base_model, *model;
   unsigned int i, round, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_selectable_allow_manual_deselection_set(model, EINA_FALSE);

   for (round = 0; round < 2; round++)
     {
        efl_ui_multi_selectable_index_range_select(model, 1, 1);
        for (i = 0; i < 12; i++)
          {
             ecore_main_loop_iterate();
          }
        ck_assert_int_eq(_selected_count(model, &first), 1);
        ck_assert_int_eq(first, 1);

        efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
        // (round 0: back to single in the same turn, round 1: once the unselects ran)
        if (round) for (i = 0; i < 12; i++) ecore_main_loop_iterate();
        efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
        for (i = 0; i < 12; i++)
          {
             ecore_main_loop_iterate();
          }
        ck_assert_int_eq(_selected_count(model, NULL), 0);
        ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), NULL);
     }

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// A row selected before a clear, picked again once the mode is back, in the same turn: the
// pick is the later one, and the queued clear must leave it.
static void
_repick_after_clear(Efl_Ui_Select_Mode mode)
{
   Efl_Model *base_model, *model;
   Eo *kids[2] = { NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, mode);
   eina_future_then(efl_model_children_slice_get(model, 0, 2), _gone_then, kids, NULL);
   for (i = 0; (i < 12) && !kids[1]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!kids[1]);

   eina_future_then(efl_model_property_set(kids[1], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, mode);
   eina_future_then(efl_model_property_set(kids[1], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);

   efl_unref(kids[0]);
   efl_unref(kids[1]);
   efl_unref(model);
   efl_unref(base_model);
}

EFL_START_TEST(efl_test_select_model_multi_repick_after_clear)
{
   _repick_after_clear(EFL_UI_SELECT_MODE_MULTI);
}
EFL_END_TEST

EFL_START_TEST(efl_test_select_model_single_repick_after_clear)
{
   _repick_after_clear(EFL_UI_SELECT_MODE_SINGLE);
}
EFL_END_TEST

// The same with nothing holding the row once it is picked: the object of a row that nobody
// refs goes away, and the clear, whose slice resolves on a later pass, builds a new one for
// the same index, which must still be known as picked after the clear.
EFL_START_TEST(efl_test_select_model_repick_after_clear_rows_not_held)
{
   Efl_Model *base_model, *model;
   Eo *kids[2] = { NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   eina_future_then(efl_model_children_slice_get(model, 0, 2), _gone_then, kids, NULL);
   for (i = 0; (i < 12) && !kids[1]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!kids[1]);

   eina_future_then(efl_model_property_set(kids[1], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   eina_future_then(efl_model_property_set(kids[1], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   // nothing holds the rows any more when the slice of the clear resolves
   efl_unref(kids[0]);
   efl_unref(kids[1]);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Value
_three_rows_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **rows = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        if (i < 3) rows[i] = efl_ref(c);
     }
   return v;
}

// The pick of a row follows the row when one before it leaves: it is the pick of the row at
// its new index, not of whatever comes to the old one.
EFL_START_TEST(efl_test_select_model_pick_follows_removed_row)
{
   Efl_Model *base_model, *model, *rows[6];
   Eo *kids[3] = { NULL, NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i, first = 99;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        rows[i] = efl_model_child_add(base_model);
        ck_assert(!!rows[i]);
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   eina_future_then(efl_model_children_slice_get(model, 0, 3), _three_rows_then, kids, NULL);
   for (i = 0; (i < 12) && !kids[2]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!kids[2]);

   eina_future_then(efl_model_property_set(kids[2], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 2);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   eina_future_then(efl_model_property_set(kids[2], "self.selected", &select),
                    _state_ignore, NULL, NULL);
   efl_model_child_del(base_model, rows[0]);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);

   for (i = 0; i < 3; i++)
     {
        efl_unref(kids[i]);
     }
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

// A select that is cancelled while it waits for the unselect of the row before is rolled back:
// the new row is not selected, so it is not the last selected one either, and the row before
// is the selected one still.
EFL_START_TEST(efl_test_select_model_failed_unselect_rolls_back_last)
{
   Efl_Model *base_model, *model;
   Eo *rows[3] = { NULL, NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   eina_future_then(efl_model_children_slice_get(model, 0, 3), _four_rows_then, rows, NULL);
   for (i = 0; (i < 12) && !rows[2]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!rows[2]);

   efl_ui_multi_selectable_index_range_select(model, 2, 2);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), rows[2]);

   eina_future_cancel(efl_model_property_set(rows[0], "self.selected", &select));
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }

   // The new row was taken back: it is not selected, so it is not the last selected one
   ck_assert_int_eq(_state_get(rows[0], "selected"), EINA_FALSE);
   // and the row whose unselect failed is still the selected one
   ck_assert_int_eq(_state_get(rows[2], "selected"), EINA_TRUE);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), rows[2]);
   ck_assert_int_eq(_selected_count(model, &i), 1);
   ck_assert_int_eq(i, 2);

   for (i = 0; i < 3; i++)
     {
        efl_unref(rows[i]);
     }
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Future *
_refuse_unselect(Eo *obj, void *pd EINA_UNUSED, const char *property, Eina_Value *value)
{
   Eina_Bool flag = EINA_TRUE;

   if (eina_streq(property, "selected") &&
       (eina_value_type_get(value) == EINA_VALUE_TYPE_BOOL) &&
       eina_value_bool_get(value, &flag) && !flag)
     return efl_loop_future_rejected(obj, EINVAL);
   return efl_model_property_set(efl_super(obj, EFL_OBJECT_OVERRIDE_CLASS), property, value);
}

// Single mode: a select whose unselect of the row selected before fails is rolled back, as
// one cancelled while it waits for that unselect is. The unselect runs next to the commit of
// the new row, and its failure used to be dropped with its result: both rows stayed selected.
EFL_START_TEST(efl_test_select_model_refused_unselect_rolls_back)
{
   EFL_OPS_DEFINE(refuse, EFL_OBJECT_OP_FUNC(efl_model_property_set, _refuse_unselect));
   Efl_Model *base_model, *model;
   Eo *rows[3] = { NULL, NULL, NULL };
   Eina_Value select = eina_value_bool_init(EINA_TRUE);
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; ++i)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   eina_future_then(efl_model_children_slice_get(model, 0, 3), _four_rows_then, rows, NULL);
   for (i = 0; (i < 12) && !rows[2]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!rows[2]);

   efl_ui_multi_selectable_index_range_select(model, 2, 2);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), rows[2]);

   ck_assert(efl_object_override(rows[2], &refuse));
   efl_model_property_set(rows[0], "self.selected", &select);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }

   ck_assert_int_eq(_state_get(rows[0], "selected"), EINA_FALSE);
   ck_assert_int_eq(_state_get(rows[2], "selected"), EINA_TRUE);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), rows[2]);
   ck_assert_int_eq(_selected_count(model, &i), 1);
   ck_assert_int_eq(i, 2);

   ck_assert(efl_object_override(rows[2], NULL));
   for (i = 0; i < 3; i++)
     {
        efl_unref(rows[i]);
     }
   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Value
_rows_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **rows = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        if (i < 4) rows[i] = efl_ref(c);
     }
   return v;
}

static Efl_Model *
_rows_model_new(Efl_Model **base, Eo **rows, Efl_Ui_Select_Mode mode)
{
   Efl_Model *model;
   unsigned int i;

   *base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 6; ++i)
     {
        ck_assert(!!efl_model_child_add(*base));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, *base));
   efl_ui_multi_selectable_select_mode_set(model, mode);
   eina_future_then(efl_model_children_slice_get(model, 0, 4), _rows_then, rows, NULL);
   for (i = 0; (i < 12) && !rows[3]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!rows[3]);
   return model;
}

static void
_row_select(Eo *row)
{
   Eina_Value select = eina_value_bool_init(EINA_TRUE);

   eina_future_then(efl_model_property_set(row, "self.selected", &select),
                    _state_ignore, NULL, NULL);
   eina_value_flush(&select);
}

static void
_rows_free(Efl_Model *model, Efl_Model *base, Eo **rows)
{
   unsigned int i;

   for (i = 0; i < 4; i++)
     {
        efl_unref(rows[i]);
     }
   efl_unref(model);
   efl_unref(base);
}

// A fallback whose row leaves the model is no fallback any more.
/* The changes a model that can name them raises: a batch of steps. */
static void
_select_batch_raise(Efl_Model *model, unsigned int index, unsigned int removed,
                    unsigned int added, const unsigned int *moved)
{
   Efl_Model_Children_Step step = { .index = index, .removed = removed, .added = added };
   Eina_Slice slice = { sizeof (step), { &step } };

   if (moved)
     {
        step.moved.len = removed * sizeof (unsigned int);
        step.moved.mem = moved;
     }
   efl_event_callback_call(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
}

static unsigned int
_child_selected_get(Efl_Model *model)
{
   Eina_Value *value = efl_model_property_get(model, "child.selected");
   unsigned long index = EFL_MODEL_INDEX_GONE;

   if (eina_value_type_get(value) != EINA_VALUE_TYPE_ERROR)
     ck_assert(eina_value_ulong_convert(value, &index));
   eina_value_free(value);

   return index;
}

/* The selected row and the fallback leave with a batch that says nothing but
 * where: neither is kept. */
EFL_START_TEST(efl_test_select_model_batch_removes_selected_and_fallback)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_selectable_fallback_selection_set(model, rows[1]);
   _row_select(rows[2]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(_child_selected_get(model), 2);

   // A row in front of the selected one, then the fallback goes
   _select_batch_raise(base_model, 0, 0, 1, NULL);
   ck_assert_uint_eq(_child_selected_get(model), 3);
   _select_batch_raise(base_model, 2, 1, 0, NULL);
   ck_assert_ptr_null(efl_ui_selectable_fallback_selection_get(model));
   ck_assert_uint_eq(_child_selected_get(model), 2);

   // And the selected one
   _select_batch_raise(base_model, 2, 1, 0, NULL);
   ck_assert_uint_eq(_child_selected_get(model), EFL_MODEL_INDEX_GONE);
   ck_assert_ptr_null(efl_ui_selectable_last_selected_get(model));

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// A pick waiting for a clear goes with its row through a reorder
EFL_START_TEST(efl_test_select_model_pick_follows_reorder)
{
   const unsigned int moved[] = { 2, 1, 0 };
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i, first = 99;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[2]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[2]);
   _select_batch_raise(base_model, 0, 3, 3, moved);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 0);
   ck_assert_uint_eq(efl_composite_model_index_get(rows[2]), 0);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// A source that only says its count changed may have replaced every row
EFL_START_TEST(efl_test_select_model_bare_count_clears)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_selectable_fallback_selection_set(model, rows[1]);
   _row_select(rows[2]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_uint_eq(_child_selected_get(model), 2);

   efl_event_callback_call(base_model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   ck_assert_uint_eq(_child_selected_get(model), EFL_MODEL_INDEX_GONE);
   ck_assert_ptr_null(efl_ui_selectable_fallback_selection_get(model));
   ck_assert_int_eq(_selected_count(model, NULL), 0);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// The picks are dropped by a count after a batch that changed no count
EFL_START_TEST(efl_test_select_model_bare_count_after_reorder)
{
   unsigned int moved[2] = { 1, 0 };
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_SINGLE);
   _row_select(rows[0]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }

   _select_batch_raise(base_model, 0, 2, 2, moved);
   ck_assert_uint_eq(_child_selected_get(model), 1);
   efl_event_callback_call(base_model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   ck_assert_uint_eq(_child_selected_get(model), EFL_MODEL_INDEX_GONE);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

EFL_START_TEST(efl_test_select_model_removed_fallback)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   Eina_Value unselect = eina_value_bool_init(EINA_FALSE);
   Eina_Value *value;
   Eina_Error err = 0;
   unsigned int i, first = 99;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_selectable_allow_manual_deselection_set(model, EINA_FALSE);
   efl_ui_selectable_fallback_selection_set(model, rows[3]);
   efl_model_child_del(base_model, efl_ui_view_model_get(rows[3]));
   ck_assert_ptr_eq(efl_ui_selectable_fallback_selection_get(model), NULL);

   // Nothing is selected, and there is no row to say is
   value = efl_model_property_get(model, "child.selected");
   ck_assert_ptr_eq(eina_value_type_get(value), EINA_VALUE_TYPE_ERROR);
   ck_assert(eina_value_error_get(value, &err));
   ck_assert_int_eq(err, EAGAIN);
   eina_value_free(value);

   // With nothing to take its place, the selected row cannot be unselected
   _row_select(rows[1]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   eina_future_then(efl_model_property_set(rows[1], "self.selected", &unselect),
                    _state_ignore, NULL, NULL);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// Single mode, A selected: picking B and then A again in the same turn leaves the last
// pick, A, selected, and only it. The unselect B asks for must not take A back.
EFL_START_TEST(efl_test_select_model_single_pick_a_b_a_same_turn)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i, first = 99;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_SINGLE);
   _row_select(rows[1]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);

   _row_select(rows[2]);
   _row_select(rows[1]);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 1);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), rows[1]);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// Going to none and then back to single, in one turn, and picking a row: the unselects that
// going to none asked for arrive after the pick, and must not take it.
EFL_START_TEST(efl_test_select_model_none_single_pick_same_turn)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i, first = 99;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_SINGLE);
   _row_select(rows[1]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_SINGLE);
   _row_select(rows[3]);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 3);
   ck_assert_ptr_eq(efl_ui_selectable_last_selected_get(model), rows[3]);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// The same going back to multiple: the picks stay, what was selected before goes.
EFL_START_TEST(efl_test_select_model_none_multi_pick_same_turn)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i, first = 99;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[1]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[2]);
   _row_select(rows[3]);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 2);
   ck_assert_int_eq(first, 2);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// A row added before a picked row moves its pick with it: a clear asked for before the pick
// still leaves the row, whatever came to its old index.
EFL_START_TEST(efl_test_select_model_pick_follows_added_row)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i, first = 99;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[2]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[2]);
   // a row comes in at the front, before the picked one (the generic model appends, and
   // says so; then the row is said to be at the front)
   ck_assert_ptr_ne(efl_model_child_add(base_model), NULL);
   {
      Efl_Model_Children_Step step = { .added = 1 };
      Eina_Slice slice = { sizeof (step), { &step } };

      efl_event_callback_call(base_model, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
   }
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 3);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

#define SORTED_ROWS 8

static Eina_Value
_sorted_rows_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **rows = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        if (i < SORTED_ROWS) rows[i] = efl_ref(c);
     }
   return v;
}

static void
_sorted_rows_fetch(Efl_Model *model, unsigned int count, Eo **rows)
{
   unsigned int i;

   for (i = 0; i < SORTED_ROWS; i++)
     {
        efl_unref(rows[i]);
        rows[i] = NULL;
     }
   eina_future_then(efl_model_children_slice_get(model, 0, count), _sorted_rows_then, rows, NULL);
   for (i = 0; (i < 16) && !rows[count - 1]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!rows[count - 1]);
}

static void
_sorted_settle(void)
{
   unsigned int i;

   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
}

static Eo *
_sorted_row_new(Efl_Model *base, int k)
{
   Eina_Value v = eina_value_int_init(k);
   Eo *row = efl_model_child_add(base);

   ck_assert(!!row);
   efl_model_property_set(row, "k", &v);
   eina_value_flush(&v);
   return row;
}

static int
_sorted_row_k(Eo *row)
{
   Eina_Value *v = efl_model_property_get(row, "k");
   int k = -1;

   ck_assert(eina_value_get(v, &k));
   eina_value_free(v);
   return k;
}

// The select model on a sorted one on a generic one with the rows 20, 30, 40, 50 and 60.
static Efl_Model *
_sorted_select_new(Efl_Model **base, Efl_Model **sorted, Eo **base_rows)
{
   Efl_Model *model;
   unsigned int i;

   *base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 5; i++)
     {
        base_rows[i] = _sorted_row_new(*base, 20 + (int) (i * 10));
     }
   *sorted = efl_add_ref(EFL_SORTED_MODEL_CLASS, efl_main_loop_get(),
                         efl_ui_view_model_set(efl_added, *base),
                         efl_sortable_model_sort_key_append(efl_added, "k",
                                                            EINA_FALSE, EINA_FALSE));
   efl_sortable_model_sort_update(*sorted);
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, *sorted));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   return model;
}

// The row that was picked is the only one selected, at the index where the model now has
// it, and it is the object that was handed out for it: the selection did not stay on the
// slot while another row came to it.
static void
_sorted_pick_check(Efl_Model *model, Eo *picked, unsigned int count, unsigned int at,
                   Eo **rows)
{
   Eina_Value *selected;
   Eina_Bool value = EINA_FALSE;
   unsigned int first = 99;

   _sorted_rows_fetch(model, count, rows);
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, at);
   ck_assert_ptr_eq(rows[at], picked);
   ck_assert_int_eq(efl_composite_model_index_get(picked), at);
   selected = efl_model_property_get(picked, "selected");
   ck_assert(eina_value_bool_get(selected, &value));
   ck_assert(value);
   eina_value_free(selected);
}

static void
_sorted_rows_free(Eo **rows, Efl_Model *model, Efl_Model *sorted, Efl_Model *base)
{
   unsigned int i;

   for (i = 0; i < SORTED_ROWS; i++)
     {
        efl_unref(rows[i]);
     }
   efl_unref(model);
   efl_unref(sorted);
   efl_unref(base);
}

// A row that sorts in front of the picked one, one that sorts behind it and one that
// leaves from in front of it each move the picked row, and the pick goes with the row:
// a sorted model announces each at the index its row is shown at, which is the index the
// selection shifts its slots by.
EFL_START_TEST(efl_test_select_model_follows_row_in_sorted_model)
{
   Efl_Model *base, *sorted, *model;
   Eo *rows[SORTED_ROWS] = { NULL }, *base_rows[5], *picked;

   model = _sorted_select_new(&base, &sorted, base_rows);

   // 20, 30, 40, 50 and 60, and 40 is picked
   _sorted_rows_fetch(model, 5, rows);
   picked = efl_ref(rows[2]);
   ck_assert_int_eq(_sorted_row_k(picked), 40);
   _row_select(picked);
   _sorted_settle();
   _sorted_pick_check(model, picked, 5, 2, rows);

   // 35 comes in front of it: 20, 30, 35, 40, 50 and 60
   _sorted_row_new(base, 35);
   _sorted_settle();
   _sorted_pick_check(model, picked, 6, 3, rows);

   // 55 comes behind it: 20, 30, 35, 40, 50, 55 and 60
   _sorted_row_new(base, 55);
   _sorted_settle();
   _sorted_pick_check(model, picked, 7, 3, rows);

   // 20 leaves: 30, 35, 40, 50, 55 and 60
   efl_model_child_del(base, base_rows[0]);
   _sorted_settle();
   _sorted_pick_check(model, picked, 6, 2, rows);

   efl_unref(picked);
   _sorted_rows_free(rows, model, sorted, base);
}
EFL_END_TEST

// The same changes in one turn of the main loop, which is what a model fed by a network
// or a file system does: nothing is fetched between them, and the second change has to
// be announced against the rows as the first left them.
EFL_START_TEST(efl_test_select_model_follows_row_in_sorted_model_burst)
{
   Efl_Model *base, *sorted, *model;
   Eo *rows[SORTED_ROWS] = { NULL }, *base_rows[5], *picked;

   model = _sorted_select_new(&base, &sorted, base_rows);

   _sorted_rows_fetch(model, 5, rows);
   picked = efl_ref(rows[2]);
   _row_select(picked);
   _sorted_settle();
   _sorted_pick_check(model, picked, 5, 2, rows);

   // 35 and 25 in front of it, 55 behind it, and 20 and 30 gone from in front of it:
   // 25, 35, 40, 50, 55 and 60
   _sorted_row_new(base, 35);
   _sorted_row_new(base, 25);
   _sorted_row_new(base, 55);
   efl_model_child_del(base, base_rows[0]);
   efl_model_child_del(base, base_rows[1]);
   _sorted_settle();
   _sorted_pick_check(model, picked, 6, 2, rows);

   efl_unref(picked);
   _sorted_rows_free(rows, model, sorted, base);
}
EFL_END_TEST

// A key that changed is not looked at before sort_update says so: the row that comes goes
// where the order the model told of puts it, and the pick stays on its row at the index
// that row was shown at.
EFL_START_TEST(efl_test_select_model_sorted_key_changed_until_update)
{
   Efl_Model *base, *sorted, *model;
   Eo *rows[SORTED_ROWS] = { NULL }, *base_rows[5], *picked;
   Eina_Value v = eina_value_int_init(10);

   model = _sorted_select_new(&base, &sorted, base_rows);

   _sorted_rows_fetch(model, 5, rows);
   picked = efl_ref(rows[2]);
   ck_assert_int_eq(_sorted_row_k(picked), 40);
   _row_select(picked);
   _sorted_settle();
   _sorted_pick_check(model, picked, 5, 2, rows);

   // 40 becomes 10 without anyone saying so, and 100 comes: 20, 30, 40, 50, 60 and 100
   efl_model_property_set(base_rows[2], "k", &v);
   eina_value_flush(&v);
   _sorted_row_new(base, 100);
   _sorted_settle();
   _sorted_pick_check(model, picked, 6, 2, rows);

   efl_unref(picked);
   _sorted_rows_free(rows, model, sorted, base);
}
EFL_END_TEST

typedef struct _Sorted_Listener Sorted_Listener;
struct _Sorted_Listener
{
   Efl_Model   *base;
   unsigned int heard;
};

static void
_sorted_listener_adds(void *data, const Efl_Event *ev EINA_UNUSED)
{
   Sorted_Listener *listener = data;

   if (listener->heard++) return;
   _sorted_row_new(listener->base, 45);
}

// A listener that adds a row from a batch is told of it in its turn, and the pick stays
// on its row for both.
EFL_START_TEST(efl_test_select_model_follows_row_added_from_batch)
{
   Efl_Model *base, *sorted, *model;
   Eo *rows[SORTED_ROWS] = { NULL }, *base_rows[5], *picked;
   Sorted_Listener listener = { NULL, 0 };

   model = _sorted_select_new(&base, &sorted, base_rows);

   _sorted_rows_fetch(model, 5, rows);
   picked = efl_ref(rows[2]);
   _row_select(picked);
   _sorted_settle();
   _sorted_pick_check(model, picked, 5, 2, rows);

   // 35 comes, and from its batch 45: 20, 30, 35, 40, 45, 50 and 60
   listener.base = base;
   efl_event_callback_add(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _sorted_listener_adds, &listener);
   _sorted_row_new(base, 35);
   _sorted_settle();
   ck_assert_uint_eq(listener.heard, 2);
   _sorted_pick_check(model, picked, 7, 3, rows);
   efl_event_callback_del(sorted, EFL_MODEL_EVENT_CHILDREN_CHANGED, _sorted_listener_adds, &listener);

   efl_unref(picked);
   _sorted_rows_free(rows, model, sorted, base);
}
EFL_END_TEST

// A row that comes in the turn the order is applied again is not lost: the pick stays on its
// row, as if the turn had been waited for.
EFL_START_TEST(efl_test_select_model_follows_row_added_then_updated)
{
   Efl_Model *base, *sorted, *model;
   Eo *rows[SORTED_ROWS] = { NULL }, *base_rows[5], *picked;

   model = _sorted_select_new(&base, &sorted, base_rows);

   _sorted_rows_fetch(model, 5, rows);
   picked = efl_ref(rows[2]);
   _row_select(picked);
   _sorted_settle();
   _sorted_pick_check(model, picked, 5, 2, rows);

   // 35 comes, and the same order is asked for again before anything is fetched: the
   // model says where its rows are, and the pick stays on its row, now behind the 35
   _sorted_row_new(base, 35);
   efl_sortable_model_sort_update(sorted);
   _sorted_settle();
   _sorted_pick_check(model, picked, 6, 3, rows);

   efl_unref(picked);
   _sorted_rows_free(rows, model, sorted, base);
}
EFL_END_TEST

// The picked row itself leaves: its pick goes with it, and is not the pick of the row that
// comes to its index. That row was selected before the clear and is not protected.
EFL_START_TEST(efl_test_select_model_pick_of_removed_row)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   Eo *base_rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[1]);
   _row_select(rows[2]);
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 2);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[1]);
   eina_future_then(efl_model_children_slice_get(base_model, 0, 4), _rows_then, base_rows, NULL);
   for (i = 0; (i < 12) && !base_rows[3]; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert(!!base_rows[3]);
   efl_model_child_del(base_model, base_rows[1]);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 0);

   for (i = 0; i < 4; i++)
     {
        efl_unref(base_rows[i]);
     }
   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// Going to none lets go of the picks, and what is picked after it still survives the clear
// asked for by it, though the rows were all picked before.
EFL_START_TEST(efl_test_select_model_none_drops_the_picks)
{
   Efl_Model *base_model, *model;
   Eo *rows[4] = { NULL, NULL, NULL, NULL };
   unsigned int i, first = 99;

   model = _rows_model_new(&base_model, rows, EFL_UI_SELECT_MODE_MULTI);
   for (i = 0; i < 4; i++)
     {
        _row_select(rows[i]);
     }
   for (i = 0; i < 12; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 4);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 0);

   // None, back to multiple and a pick in one turn: the pick is newer than the clear
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[3]);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   _row_select(rows[2]);
   for (i = 0; i < 16; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_int_eq(first, 2);

   _rows_free(model, base_model, rows);
}
EFL_END_TEST

// The time it takes to put rows at the front of a list of the same count, one after
// the other.
// A clear that is pending is what makes the picks worth keeping, and the selection after
// it is only what was picked after it.
EFL_START_TEST(efl_test_select_model_clear_after_all_select)
{
   Efl_Model *base_model, *model;
   unsigned int i, rows = 200;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < rows; i++)
     {
        ck_assert(!!efl_model_child_add(base_model));
     }
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base_model));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   efl_ui_multi_selectable_all_select(model);
   for (i = 0; i < 100; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), rows);

   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_NONE);
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   efl_ui_multi_selectable_index_range_select(model, 3, 5);
   for (i = 0; i < 100; i++)
     {
        ecore_main_loop_iterate();
     }
   ck_assert_int_eq(_selected_count(model, NULL), 3);

   efl_unref(model);
   efl_unref(base_model);
}
EFL_END_TEST

/* Efl.Ui.State_Model: visible, disabled and marked, three plain booleans per
 * child. Children are fetched with a slice, which is asynchronous. */
typedef struct
{
   Eo *kids[8];
   unsigned int count;
} State_Kids;

static Eina_Value
_state_kids_then(void *data, const Eina_Value v,
                 const Eina_Future *dead_future EINA_UNUSED)
{
   State_Kids *k = data;
   unsigned int i, len;
   Eo *c;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, c)
     {
        ck_assert_int_lt(i, 8);
        // Volatile children go once nobody holds them
        k->kids[i] = efl_ref(c);
     }
   k->count = len;
   ecore_main_loop_quit();
   return v;
}

static void
_state_kids_unref(State_Kids *k)
{
   unsigned int i;

   for (i = 0; i < k->count; i++) efl_unref(k->kids[i]);
   k->count = 0;
}

static void
_state_kids_get(Eo *model, unsigned int n, State_Kids *k)
{
   memset(k, 0, sizeof(*k));
   eina_future_then(efl_model_children_slice_get(model, 0, n),
                    _state_kids_then, k, NULL);
   ecore_main_loop_begin();
   ck_assert_int_eq(k->count, n);
}

static Eina_Future *
_state_set(Eo *child, const char *name, Eina_Value v)
{
   Eina_Future *f = efl_model_property_set(child, name, &v);

   eina_value_flush(&v);
   return f;
}

static Eo *
_state_base_new(unsigned int n)
{
   Eo *base = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   unsigned int i;

   for (i = 0; i < n; i++)
     {
        ck_assert(!!efl_model_child_add(base));
     }
   return base;
}

// 1 once the future resolved, 2 once it was rejected
static Eina_Value
_state_outcome(void *data, const Eina_Value v,
               const Eina_Future *dead_future EINA_UNUSED)
{
   int *outcome = data;

   *outcome = (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR) ? 2 : 1;
   return v;
}

static int
_state_set_outcome(Eo *child, const char *name, Eina_Value v)
{
   int outcome = 0, n;

   eina_future_then(_state_set(child, name, v), _state_outcome, &outcome, NULL);
   for (n = 0; n < 4 && !outcome; n++) ecore_main_loop_iterate();
   return outcome;
}

static void
_state_changed_count(void *data, const Efl_Event *ev)
{
   Efl_Model_Property_Event *pe = ev->info;
   unsigned int *counts = data; // visible, disabled, marked, names, events
   static const char *names[] = { "visible", "disabled", "marked" };
   unsigned int i, j;
   Eina_Stringshare *s;
   Eina_Array_Iterator it;

   counts[4]++; // events
   counts[3] += eina_array_count(pe->changed_properties); // names carried
   EINA_ARRAY_ITER_NEXT(pe->changed_properties, j, s, it)
     {
        for (i = 0; i < 3; i++)
          {
             if (!strcmp(s, names[i])) counts[i]++;
          }
     }
}

EFL_START_TEST(efl_test_state_model_defaults)
{
   Eo *base = _state_base_new(3), *model;
   State_Kids k;
   unsigned int i;

   model = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   ck_assert(!!model);
   _state_kids_get(model, 3, &k);
   for (i = 0; i < 3; i++)
     {
        ck_assert(_state_get(k.kids[i], "visible"));
        ck_assert(!_state_get(k.kids[i], "disabled"));
        ck_assert(!_state_get(k.kids[i], "marked"));
     }
   _state_kids_unref(&k);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

EFL_START_TEST(efl_test_state_model_lists_properties)
{
   Eo *base = _state_base_new(1), *model;
   State_Kids k;
   Eina_Iterator *it;
   const char *name;
   unsigned int seen = 0;

   model = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   _state_kids_get(model, 1, &k);
   it = efl_model_properties_get(k.kids[0]);
   EINA_ITERATOR_FOREACH(it, name)
     {
        if (!strcmp(name, "visible")) seen |= 1;
        else if (!strcmp(name, "disabled")) seen |= 2;
        else if (!strcmp(name, "marked")) seen |= 4;
     }
   eina_iterator_free(it);
   ck_assert_uint_eq(seen, 7);

   _state_kids_unref(&k);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

EFL_START_TEST(efl_test_state_model_set_and_changed)
{
   Eo *base = _state_base_new(3), *model;
   State_Kids k;
   unsigned int counts[5] = { 0, 0, 0, 0, 0 };
   static const char *names[] = { "visible", "disabled", "marked" };
   static const Eina_Bool initial[] = { EINA_TRUE, EINA_FALSE, EINA_FALSE };
   unsigned int i;

   model = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   _state_kids_get(model, 3, &k);
   efl_event_callback_add(k.kids[1], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _state_changed_count, counts);

   for (i = 0; i < 3; i++)
     {
        Eina_Bool flipped = !initial[i];

        // An equal value resolves, is not rejected, and raises nothing
        ck_assert_int_eq(_state_set_outcome(k.kids[1], names[i],
                                            eina_value_bool_init(initial[i])), 1);
        ck_assert_uint_eq(counts[i], 0);
        // A real change raises once and reads back
        eina_future_then(_state_set(k.kids[1], names[i], eina_value_bool_init(flipped)),
                         _state_ignore, NULL, NULL);
        ck_assert_uint_eq(counts[i], 1);
        ck_assert(_state_get(k.kids[1], names[i]) == flipped);
        // Same again: nothing more
        eina_future_then(_state_set(k.kids[1], names[i], eina_value_bool_init(flipped)),
                         _state_ignore, NULL, NULL);
        ck_assert_uint_eq(counts[i], 1);
     }
   // One event per change, each carrying the one property that changed
   ck_assert_uint_eq(counts[4], 3);
   ck_assert_uint_eq(counts[3], 3);
   // The siblings were not touched
   for (i = 0; i < 3; i++)
     {
        ck_assert(_state_get(k.kids[0], names[i]) == initial[i]);
        ck_assert(_state_get(k.kids[2], names[i]) == initial[i]);
     }

   efl_event_callback_del(k.kids[1], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _state_changed_count, counts);
   _state_kids_unref(&k);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

static Eina_Value
_state_expect_error(void *data, const Eina_Value v,
                    const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Error *err = data;

   ck_assert(eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR);
   eina_value_error_get(&v, err);
   return v;
}

// Records the error of a future, 0 when it resolved
static Eina_Value
_state_error_or_zero(void *data, const Eina_Value v,
                     const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Error *err = data;

   *err = EINA_ERROR_NO_ERROR;
   if (eina_value_type_get(&v) == EINA_VALUE_TYPE_ERROR)
     eina_value_error_get(&v, err);
   return v;
}

EFL_START_TEST(efl_test_state_model_refuses_unconvertible)
{
   Eo *base = _state_base_new(2), *model;
   State_Kids k;
   static const char *names[] = { "visible", "disabled", "marked" };
   unsigned int i;

   model = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   _state_kids_get(model, 2, &k);

   for (i = 0; i < 3; i++)
     {
        Eina_Bool before = _state_get(k.kids[0], names[i]);
        Eina_Error err = 0;
        unsigned int n;
        // Nothing converts an array to a boolean
        Eina_Value *bad = eina_value_array_new(EINA_VALUE_TYPE_INT, 0);

        eina_future_then(efl_model_property_set(k.kids[0], names[i], bad),
                         _state_expect_error, &err, NULL);
        for (n = 0; n < 4 && !err; n++) ecore_main_loop_iterate();
        ck_assert_int_eq(err, EFL_MODEL_ERROR_INCORRECT_VALUE);
        ck_assert(_state_get(k.kids[0], names[i]) == before);
        eina_value_free(bad);
     }
   _state_kids_unref(&k);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* Values are accepted the way Select_Model's self.selected accepts them: what
 * converts to a boolean is a boolean. */
EFL_START_TEST(efl_test_state_model_converts_values)
{
   Eo *base = _state_base_new(1), *model;
   State_Kids k;
   Eina_Error err = 0;
   int n;

   model = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   _state_kids_get(model, 1, &k);

   eina_future_then(_state_set(k.kids[0], "disabled", eina_value_int_init(3)),
                    _state_error_or_zero, &err, NULL);
   for (n = 0; n < 4; n++) ecore_main_loop_iterate();
   ck_assert_int_eq(err, 0);
   ck_assert(_state_get(k.kids[0], "disabled"));
   eina_future_then(_state_set(k.kids[0], "disabled", eina_value_int_init(0)),
                    _state_error_or_zero, &err, NULL);
   for (n = 0; n < 4; n++) ecore_main_loop_iterate();
   ck_assert_int_eq(err, 0);
   ck_assert(!_state_get(k.kids[0], "disabled"));

   _state_kids_unref(&k);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* The root answers for the model it wraps: only a child of a State_Model has
 * these three states, so a root-level "disabled" is the wrapped model's own. */
EFL_START_TEST(efl_test_state_model_root_passes_through)
{
   Eo *base = _state_base_new(2), *model;
   Eina_Value *r;
   Eina_Error err = 0;
   int i = 0, n;

   eina_future_then(_state_set(base, "disabled", eina_value_int_init(5)),
                    _state_ignore, NULL, NULL);
   model = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));

   // Not a boolean, and not refused: it is not this model's property
   eina_future_then(_state_set(model, "disabled", eina_value_int_init(7)),
                    _state_error_or_zero, &err, NULL);
   for (n = 0; n < 4; n++) ecore_main_loop_iterate();
   ck_assert_int_eq(err, 0);
   r = efl_model_property_get(model, "disabled");
   ck_assert(!!r);
   ck_assert(eina_value_type_get(r) == EINA_VALUE_TYPE_INT);
   eina_value_get(r, &i);
   eina_value_free(r);
   ck_assert_int_eq(i, 7);
   r = efl_model_property_get(base, "disabled");
   eina_value_get(r, &i);
   eina_value_free(r);
   ck_assert_int_eq(i, 7);

   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* Efl.Generic_Model only appends, so the child is really added, at the end,
 * and the one that moves things is a real removal above the marked rows. Both
 * change the count and the indexes together. */
EFL_START_TEST(efl_test_state_model_add_remove_keeps_states)
{
   Eo *base = _state_base_new(5), *model, *row, *added;
   State_Kids k, all;

   model = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, base));
   _state_kids_get(model, 5, &k);
   eina_future_then(_state_set(k.kids[2], "disabled", eina_value_bool_init(EINA_TRUE)),
                    _state_ignore, NULL, NULL);
   eina_future_then(_state_set(k.kids[2], "marked", eina_value_bool_init(EINA_TRUE)),
                    _state_ignore, NULL, NULL);

   row = efl_model_child_add(base);
   ck_assert_ptr_ne(row, NULL);
   _state_kids_get(model, 6, &all);
   added = all.kids[5];
   ck_assert_ptr_eq(efl_ui_view_model_get(added), row);
   ck_assert_uint_eq(efl_model_children_count_get(base), 6);
   ck_assert_uint_eq(efl_model_children_count_get(model), 6);
   ck_assert_int_eq(efl_composite_model_index_get(added), 5);

   // The new row has the defaults, the others are as they were
   ck_assert(_state_get(added, "visible"));
   ck_assert(!_state_get(added, "disabled"));
   ck_assert(!_state_get(added, "marked"));
   ck_assert(_state_get(k.kids[2], "disabled"));
   ck_assert(_state_get(k.kids[2], "marked"));

   // A row above goes: the marked one is one index closer and keeps its states
   efl_model_child_del(base, efl_ui_view_model_get(k.kids[1]));
   ck_assert_uint_eq(efl_model_children_count_get(model), 5);
   ck_assert_int_eq(efl_composite_model_index_get(k.kids[2]), 1);
   ck_assert(_state_get(k.kids[2], "disabled"));
   ck_assert(_state_get(k.kids[2], "marked"));
   ck_assert(!_state_get(k.kids[3], "disabled"));
   ck_assert(!_state_get(k.kids[3], "marked"));
   ck_assert(!_state_get(added, "marked"));

   _state_kids_unref(&all);
   _state_kids_unref(&k);
   efl_unref(model);
   efl_unref(base);
}
EFL_END_TEST

/* marked is a plain state: it does not shadow, nor is it shadowed by, the
 * selected of a Select_Model, whichever one is on top. */
EFL_START_TEST(efl_test_state_model_stacks_with_select_model)
{
   Eo *base = _state_base_new(3), *sel, *state, *state2, *sel2;
   State_Kids ks, kt;

   // State over Select
   sel = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                     efl_ui_view_model_set(efl_added, base));
   efl_ui_multi_selectable_select_mode_set(sel, EFL_UI_SELECT_MODE_MULTI);
   state = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, sel));
   _state_kids_get(state, 3, &kt);
   eina_future_then(_state_set(kt.kids[1], "marked", eina_value_bool_init(EINA_TRUE)),
                    _state_ignore, NULL, NULL);
   eina_future_then(_state_set(kt.kids[1], "self.selected", eina_value_bool_init(EINA_TRUE)),
                    _state_ignore, NULL, NULL);
   eina_future_then(_state_set(kt.kids[2], "self.selected", eina_value_bool_init(EINA_TRUE)),
                    _state_ignore, NULL, NULL);
   ck_assert(_state_get(kt.kids[1], "marked"));
   ck_assert(_state_get(kt.kids[1], "selected"));
   ck_assert(_state_get(kt.kids[1], "self.selected"));
   ck_assert(!_state_get(kt.kids[2], "marked"));
   ck_assert(_state_get(kt.kids[2], "self.selected"));
   ck_assert(!_state_get(kt.kids[0], "marked"));
   ck_assert(!_state_get(kt.kids[0], "self.selected"));
   // Unmarking leaves the selection alone
   eina_future_then(_state_set(kt.kids[1], "marked", eina_value_bool_init(EINA_FALSE)),
                    _state_ignore, NULL, NULL);
   ck_assert(_state_get(kt.kids[1], "self.selected"));

   // Select over State
   state2 = efl_add_ref(EFL_UI_STATE_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base));
   sel2 = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                      efl_ui_view_model_set(efl_added, state2));
   efl_ui_multi_selectable_select_mode_set(sel2, EFL_UI_SELECT_MODE_MULTI);
   _state_kids_get(sel2, 3, &ks);
   eina_future_then(_state_set(ks.kids[0], "marked", eina_value_bool_init(EINA_TRUE)),
                    _state_ignore, NULL, NULL);
   eina_future_then(_state_set(ks.kids[2], "self.selected", eina_value_bool_init(EINA_TRUE)),
                    _state_ignore, NULL, NULL);
   ck_assert(_state_get(ks.kids[0], "marked"));
   ck_assert(!_state_get(ks.kids[0], "self.selected"));
   ck_assert(_state_get(ks.kids[2], "self.selected"));
   ck_assert(!_state_get(ks.kids[2], "marked"));
   ck_assert(_state_get(ks.kids[2], "visible"));

   _state_kids_unref(&ks);
   _state_kids_unref(&kt);
   efl_unref(sel2);
   efl_unref(state2);
   efl_unref(state);
   efl_unref(sel);
   efl_unref(base);
}
EFL_END_TEST

#define IO_FILES 600

static Ecore_Timer *_io_quiet_timer;

static Eina_Bool
_io_quiet(void *data EINA_UNUSED)
{
   _io_quiet_timer = NULL;
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static void
_io_changed(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   if (_io_quiet_timer) ecore_timer_del(_io_quiet_timer);
   _io_quiet_timer = ecore_timer_add(0.3, _io_quiet, NULL);
}

// Runs the loop until the model has said nothing for a moment
static void
_io_wait_quiet(Eo *model)
{
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _io_changed, NULL);
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _io_changed, NULL);
   _io_changed(NULL, NULL);
   ecore_main_loop_begin();
   efl_event_callback_del(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _io_changed, NULL);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _io_changed, NULL);
}

typedef struct _Io_Pick Io_Pick;
struct _Io_Pick
{
   Eo *picked;
   char name[32];
   Eina_Bool asked;
};

static void
_io_name_get(Eo *row, char *name, size_t size)
{
   Eina_Value *filename = efl_model_property_get(row, "filename");
   char *str = eina_value_to_string(filename);

   ck_assert_ptr_ne(str, NULL);
   snprintf(name, size, "%s", str);
   free(str);
   eina_value_free(filename);
}

static Eina_Value
_io_pick_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Io_Pick *pick = data;
   Eo *row = NULL;

   ck_assert(eina_value_array_get(&v, 3, &row));
   pick->picked = efl_ref(row);
   _io_name_get(row, pick->name, sizeof (pick->name));
   _row_select(row);
   return v;
}

// A view shows the first rows as soon as some are listed, and one is picked
static void
_io_first_batch(void *data, const Efl_Event *event)
{
   Io_Pick *pick = data;

   if (pick->asked || (efl_model_children_count_get(event->object) < 5)) return;
   pick->asked = EINA_TRUE;
   eina_future_then(efl_model_children_slice_get(event->object, 0, 5),
                    _io_pick_then, pick, NULL);
}

static Eina_Value
_io_row_then(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **row = data;
   Eo *child = NULL;

   ck_assert(eina_value_array_get(&v, 0, &child));
   *row = efl_ref(child);
   ecore_main_loop_quit();
   return v;
}

// The one selected row is the file that was picked, at the index it now has
static void
_io_pick_check(Eo *model, const Io_Pick *pick)
{
   unsigned int first = 0;
   Eina_Value *selected;
   Eina_Bool value = EINA_FALSE;
   Eo *row = NULL;
   char name[32];

   ck_assert_int_eq(_selected_count(model, &first), 1);
   ck_assert_uint_eq(efl_composite_model_index_get(pick->picked), first);
   eina_future_then(efl_model_children_slice_get(model, first, 1), _io_row_then, &row, NULL);
   ecore_main_loop_begin();
   _io_name_get(row, name, sizeof (name));
   ck_assert_str_eq(name, pick->name);
   selected = efl_model_property_get(row, "selected");
   ck_assert(eina_value_bool_get(selected, &value));
   ck_assert(value);
   eina_value_free(selected);
   efl_unref(row);
}

// Named by the parent process, which removes it even if the test failed
static char _io_dir[PATH_MAX];

static void
_io_dir_name(void)
{
   snprintf(_io_dir, sizeof (_io_dir), "%s/efl_select_io_%d",
            eina_environment_tmp_get(), (int) getpid());
}

static void
_io_dir_remove(void)
{
   char path[PATH_MAX];
   unsigned int i;

   for (i = 0; i < IO_FILES; i++)
     {
        snprintf(path, sizeof (path), "%s/f%u", _io_dir, i);
        unlink(path);
     }
   rmdir(_io_dir);
}

/* A file picked while a sorted listing arrives stays picked when the listing is
 * put in order, and when it is sorted by size. */
EFL_START_TEST(efl_test_select_model_follows_io_sort)
{
   Io_Pick pick = { 0 };
   char path[PATH_MAX];
   Eo *io, *model;
   unsigned int i, at;

   ck_assert_int_eq(mkdir(_io_dir, 0700), 0);
   for (i = 0; i < IO_FILES; i++)
     {
        FILE *f;

        snprintf(path, sizeof (path), "%s/f%u", _io_dir, i);
        f = fopen(path, "wb");
        ck_assert_ptr_ne(f, NULL);
        // Sizes that follow neither the names nor the order of the listing
        for (at = 0; at < ((i * 37) % 101); at++)
          {
             fputc('x', f);
          }
        fclose(f);
     }

   io = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                efl_io_model_path_set(efl_added, _io_dir));
   efl_sortable_model_sort_key_append(io, "filename", EINA_FALSE, EINA_TRUE);
   efl_sortable_model_sort_update(io);
   model = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                       efl_ui_view_model_set(efl_added, io));
   efl_ui_multi_selectable_select_mode_set(model, EFL_UI_SELECT_MODE_MULTI);
   efl_event_callback_add(model, EFL_MODEL_EVENT_CHILDREN_CHANGED, _io_first_batch, &pick);
   efl_model_children_count_get(model);

   _io_wait_quiet(model);
   ck_assert_ptr_ne(pick.picked, NULL);
   ck_assert_uint_eq(efl_model_children_count_get(model), IO_FILES);
   _io_pick_check(model, &pick);

   efl_sortable_model_sort_keys_clear(io);
   efl_sortable_model_sort_key_append(io, "size", EINA_TRUE, EINA_FALSE);
   efl_sortable_model_sort_key_append(io, "filename", EINA_FALSE, EINA_TRUE);
   efl_sortable_model_sort_update(io);
   _io_wait_quiet(model);
   _io_pick_check(model, &pick);

   efl_unref(pick.picked);
   efl_unref(model);
   efl_del(io);
}
EFL_END_TEST

void
efl_ui_test_select_model(TCase *tc)
{
   tcase_add_unchecked_fixture(tc, _io_dir_name, _io_dir_remove);
   tcase_add_test(tc, efl_test_select_model_clear_after_all_select);
   tcase_add_test(tc, efl_test_select_model);
   tcase_add_test(tc, efl_test_select_model_selects_the_first);
   tcase_add_test(tc, efl_test_select_model_reversed_range);
   tcase_add_test(tc, efl_test_select_model_deprecated_names);
   tcase_add_test(tc, efl_test_select_model_manual_deselection);
   tcase_add_test(tc, efl_test_select_model_multi_to_single_keeps_last);
   tcase_add_test(tc, efl_test_select_model_single_index_select_replaces);
   tcase_add_test(tc, efl_test_select_model_multi_to_single_keeps_one_without_last);
   tcase_add_test(tc, efl_test_select_model_multi_to_single_select_at_once);
   tcase_add_test(tc, efl_test_select_model_multi_to_single_pick_a_selected_row);
   tcase_add_test(tc, efl_test_select_model_single_pick_a_b_a_same_turn);
   tcase_add_test(tc, efl_test_select_model_none_single_pick_same_turn);
   tcase_add_test(tc, efl_test_select_model_none_multi_pick_same_turn);
   tcase_add_test(tc, efl_test_select_model_fallback_after_direct_unselect);
   tcase_add_test(tc, efl_test_select_model_removed_fallback);
   tcase_add_test(tc, efl_test_select_model_batch_removes_selected_and_fallback);
   tcase_add_test(tc, efl_test_select_model_pick_follows_reorder);
   tcase_add_test(tc, efl_test_select_model_bare_count_clears);
   tcase_add_test(tc, efl_test_select_model_bare_count_after_reorder);
   tcase_add_test(tc, efl_test_select_model_none_clears_without_manual_deselection);
   tcase_add_test(tc, efl_test_select_model_multi_repick_after_clear);
   tcase_add_test(tc, efl_test_select_model_single_repick_after_clear);
   tcase_add_test(tc, efl_test_select_model_repick_after_clear_rows_not_held);
   tcase_add_test(tc, efl_test_select_model_pick_follows_removed_row);
   tcase_add_test(tc, efl_test_select_model_failed_unselect_rolls_back_last);
   tcase_add_test(tc, efl_test_select_model_refused_unselect_rolls_back);
   tcase_add_test(tc, efl_test_select_model_gone_row_is_not_selected);
   tcase_add_test(tc, efl_test_select_model_single_selects_in_one_turn);
   tcase_add_test(tc, efl_test_select_model_single_to_none_unselects_all);
   tcase_add_test(tc, efl_test_select_model_single_later_direct_select_wins);
   tcase_add_test(tc, efl_test_select_model_noop_select_keeps_index_select);
   tcase_add_test(tc, efl_test_select_model_pick_follows_added_row);
   tcase_add_test(tc, efl_test_select_model_follows_row_in_sorted_model);
   tcase_add_test(tc, efl_test_select_model_follows_row_in_sorted_model_burst);
   tcase_add_test(tc, efl_test_select_model_sorted_key_changed_until_update);
   tcase_add_test(tc, efl_test_select_model_follows_row_added_from_batch);
   tcase_add_test(tc, efl_test_select_model_follows_row_added_then_updated);
   tcase_add_test(tc, efl_test_select_model_follows_io_sort);
   tcase_add_test(tc, efl_test_select_model_pick_of_removed_row);
   tcase_add_test(tc, efl_test_select_model_none_drops_the_picks);
   tcase_add_test(tc, efl_test_state_model_defaults);
   tcase_add_test(tc, efl_test_state_model_lists_properties);
   tcase_add_test(tc, efl_test_state_model_set_and_changed);
   tcase_add_test(tc, efl_test_state_model_refuses_unconvertible);
   tcase_add_test(tc, efl_test_state_model_root_passes_through);
   tcase_add_test(tc, efl_test_state_model_converts_values);
   tcase_add_test(tc, efl_test_state_model_add_remove_keeps_states);
   tcase_add_test(tc, efl_test_state_model_stacks_with_select_model);
}
