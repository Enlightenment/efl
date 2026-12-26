/* EFL - EFL library
 * Copyright (C) 2018 Cedric Bail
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

#include "efl_ui_suite.h"

static const int child_number = 3;
static const int base_ints[] = { 41, 42, 43 };
static const char *_efl_test_view_model_label_format = "Index %i.";
static const char *dependences[] = { "test_p_int" };

static Eina_Value *
_efl_test_view_model_label_get(void *data, const Efl_Ui_View_Model *mv, Eina_Stringshare *property)
{
   Eina_Strbuf *buf;
   Eina_Value *r;
   Eina_Value *p_int;
   int v_int;
   const char *format = data;

   ck_assert(strcmp(property, "label") == 0);

   p_int = efl_model_property_get(mv, "test_p_int");
   ck_assert(eina_value_int_get(p_int, &v_int) == EINA_TRUE);

   buf = eina_strbuf_new();
   eina_strbuf_append_printf(buf, format, v_int);

   r = eina_value_string_new(eina_strbuf_string_get(buf));
   eina_strbuf_free(buf);

   return r;
}

static Eina_Future *
_efl_test_view_model_label_set(void *data EINA_UNUSED, Efl_Ui_View_Model *mv, Eina_Stringshare *property EINA_UNUSED, Eina_Value *value)
{
   eina_value_free(value);
   return efl_loop_future_rejected(mv, EFL_MODEL_ERROR_READ_ONLY);
}

static void
_efl_test_view_model_label_clean(void *data)
{
   ck_assert_ptr_eq(data, _efl_test_view_model_label_format);
}

static Eina_Value *
_efl_test_view_model_color_get(void *data EINA_UNUSED, const Efl_Ui_View_Model *mv, Eina_Stringshare *property)
{
   Eina_Strbuf *buf;
   Eina_Value *r;
   Eina_Value *p_int;
   int v_int;

   ck_assert(strcmp(property, "color") == 0);

   p_int = efl_model_property_get(mv, "test_p_int");
   ck_assert(eina_value_int_get(p_int, &v_int) == EINA_TRUE);

   buf = eina_strbuf_new();
   eina_strbuf_append_printf(buf, "#%02x%02x%02x%02x", v_int, v_int, v_int, v_int);

   r = eina_value_string_new(eina_strbuf_string_get(buf));
   eina_strbuf_free(buf);

   return r;
}

static Eina_Future *
_efl_test_view_model_color_set(void *data EINA_UNUSED, Efl_Ui_View_Model *mv, Eina_Stringshare *property EINA_UNUSED, Eina_Value *value)
{
   eina_value_free(value);
   return efl_loop_future_rejected(mv, EFL_MODEL_ERROR_READ_ONLY);
}

static void
_efl_test_view_model_color_clean(void *data EINA_UNUSED)
{
}

static Eina_Value
_dummy(Eo *obj EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value value)
{
   ck_abort();

   return value;
}

static Eina_Value
_expected_fail(Eo *o EINA_UNUSED, void *data EINA_UNUSED, Eina_Error error)
{
   ck_assert_int_eq(error, EFL_MODEL_ERROR_READ_ONLY);
   return eina_value_int_init(0);
}

static unsigned int counting = 0;

typedef struct _Property_Change_Test Property_Change_Test;
struct _Property_Change_Test
{
   Eina_Bool checked;
   const char *name;
};

static void
_properties_changed(void *data, const Efl_Event *event)
{
   Efl_Model_Property_Event *ev = event->info;
   unsigned int *count = data;
   const char *property;
   Eina_Array_Iterator iterator;
   unsigned int i, j;
   Property_Change_Test tests[] = {
      { EINA_FALSE, "test_p_int" },
      { EINA_FALSE, "color" },
      { EINA_FALSE, "label" },
      { EINA_FALSE, "output" }
   };

   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, iterator)
     {
        for (j = 0; j < EINA_C_ARRAY_LENGTH(tests); j++)
          if (!strcmp(tests[j].name, property))
            {
               fail_if(tests[j].checked);
               tests[j].checked = EINA_TRUE;
               break;
            }
     }

   for (j = 0; j < EINA_C_ARRAY_LENGTH(tests); j++)
     {
        fail_if(!tests[j].checked);
     }

   *count += 1;
}

static Eina_Value
_efl_test_view_model_child_get(Eo *obj EINA_UNUSED,
                               void *data EINA_UNUSED,
                               const Eina_Value v)
{
   Efl_Model *child;
   Eina_Future **all = NULL;
   Eina_Future *r;
   unsigned int i, len;

   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY);

   all = calloc(eina_value_array_count(&v) + 1, sizeof (Eina_Future*));
   if (!all) return eina_value_error_init(ENOMEM);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p_int = NULL;
        Eina_Value *p_color = NULL;
        Eina_Value *p_label = NULL;
        Eina_Value *p_deadend = NULL;
        Eina_Value *p_output = NULL;
        Eina_Value *p_broken = NULL;
        Eina_Value *p_weird = NULL;
        char *s_output;
        char *s_weird;
        char *s_broken;
        char *color;
        char *error;
        Eina_Error err = 0;
        int v_int = 0;
        int vindex = 0;
        int vindex2 = 0;
        int rindex = 0;

        p_int = efl_model_property_get(child, "test_p_int");
        ck_assert(eina_value_int_get(p_int, &v_int));

        p_color = efl_model_property_get(child, "color");
        p_label = efl_model_property_get(child, "label");
        p_deadend = efl_model_property_get(child, "deadend");
        p_output = efl_model_property_get(child, "output");
        p_weird = efl_model_property_get(child, "weird");
        p_broken = efl_model_property_get(child, "broken");

        s_output = eina_value_to_string(p_output);
        s_weird = eina_value_to_string(p_weird);
        s_broken = eina_value_to_string(p_broken);

        sscanf(s_output, "Index %i. has #%ms for index %i", &rindex, &color, &vindex);
        sscanf(s_broken, "%i in error with '%m[A-Za-z ]'", &vindex2, &error);

        ck_assert_ptr_eq(eina_value_type_get(p_output), EINA_VALUE_TYPE_STRING);
        ck_assert_int_eq(rindex, v_int);
        ck_assert_int_eq(vindex2, vindex);
        ck_assert_str_eq(error, "Value not found");

        free(s_output);
        free(s_weird);
        free(s_broken);
        free(color);
        free(error);

        ck_assert_ptr_eq(eina_value_type_get(p_deadend), EINA_VALUE_TYPE_ERROR);
        eina_value_error_get(p_deadend, &err);
        ck_assert_int_eq(err, EFL_MODEL_ERROR_NOT_SUPPORTED);

        efl_event_callback_add(child, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _properties_changed, &counting);

        efl_future_then(child, efl_model_property_set(child, "color", p_label),
                        .success = _dummy, .error = _expected_fail);
        efl_future_then(child, efl_model_property_set(child, "color", p_color),
                        .success = _dummy, .error = _expected_fail);
        efl_future_then(child, efl_model_property_set(child, "deadend", eina_value_int_new(42)),
                        .success = _dummy, .error = _expected_fail);

        all[i] = efl_model_property_set(child, "test_p_int", eina_value_int_new(v_int+100));

        eina_value_free(p_color);
        eina_value_free(p_label);
        eina_value_free(p_deadend);
        eina_value_free(p_output);
     }

   all[i] = EINA_FUTURE_SENTINEL;
   r = eina_future_all_array(all);
   return eina_future_as_value(r);
}

static Eina_Value
_efl_test_view_model_child_fetch(Eo *mv,
                                 void *data EINA_UNUSED,
                                 const Eina_Value v EINA_UNUSED)
{
   Eina_Future *r;

   r = efl_model_children_slice_get(mv, 0, efl_model_children_count_get(mv));
   return eina_future_as_value(r);
}

static Eina_Value
_efl_test_view_model_child_updated_get(Eo *obj EINA_UNUSED,
                                       void *data EINA_UNUSED,
                                       const Eina_Value v)
{
   Efl_Model *child;
   unsigned int i, len;

   fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY);

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        Eina_Value *p_int = NULL;
        Eina_Value *p_color = NULL;
        Eina_Value *p_label = NULL;
        const char *s_color = NULL;
        const char *s_label = NULL;
        int v_int = 0;

        p_int = efl_model_property_get(child, "test_p_int");
        ck_assert(eina_value_int_get(p_int, &v_int));
        ck_assert_int_gt(v_int, 100);

        p_color = efl_model_property_get(child, "color");
        p_label = efl_model_property_get(child, "label");
        eina_value_string_get(p_color, &s_color);
        eina_value_string_get(p_label, &s_label);

        ck_assert_ptr_ne(s_color, NULL);
        ck_assert_ptr_ne(s_label, NULL);
     }

   return eina_value_int_init(0);
}

static Eina_Value
_efl_test_view_model_tests_end(Eo *obj,
                               void *data EINA_UNUSED,
                               const Eina_Value v)
{
   efl_loop_quit(efl_loop_get(obj), v);
   return v;
}

EFL_START_TEST(efl_test_view_model)
{
   Efl_Generic_Model *base_model, *child, *mv;
   Eina_Future *f;
   int i;
   Eina_Value v;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);

   for (i = 0; i < child_number; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        v = eina_value_int_init(base_ints[i]);
        efl_model_property_set(child, "test_p_int", &v);
     }

   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   ck_assert(!!mv);

   efl_ui_view_model_property_logic_add(mv, "label",
                                     (void*) _efl_test_view_model_label_format, _efl_test_view_model_label_get, _efl_test_view_model_label_clean,
                                     (void*) _efl_test_view_model_label_format, _efl_test_view_model_label_set, _efl_test_view_model_label_clean,
                                     EINA_C_ARRAY_ITERATOR_NEW(dependences));

   efl_ui_view_model_property_logic_add(mv, "color",
                                     NULL, _efl_test_view_model_color_get, _efl_test_view_model_color_clean,
                                     NULL, _efl_test_view_model_color_set, _efl_test_view_model_color_clean,
                                     EINA_C_ARRAY_ITERATOR_NEW(dependences));

   efl_ui_view_model_property_logic_add(mv, "deadend",
                                     NULL, NULL, NULL,
                                     NULL, NULL, NULL,
                                     NULL);

   efl_ui_view_model_property_string_add(mv, "output",
                                      "${label} has ${color} for index ${index}",
                                      "${index} not ready",
                                      "${index} in error");

   efl_ui_view_model_property_string_add(mv, "broken",
                                      "${nope} has ${color} for index ${index}",
                                      "${index} not ready",
                                      "${index} in error with '${nope}'");

   efl_ui_view_model_property_string_add(mv, "weird", "${} % { } has ${", NULL, NULL);

   f = efl_model_children_slice_get(mv, 0, efl_model_children_count_get(mv));
   f = efl_future_then(mv, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                       .success = _efl_test_view_model_child_get);
   f = efl_future_then(mv, f, .success = _efl_test_view_model_child_fetch);
   f = efl_future_then(mv, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                       .success = _efl_test_view_model_child_updated_get);
   f = efl_future_then(mv, f, .success_type = EINA_VALUE_TYPE_INT,
                       .success = _efl_test_view_model_tests_end);

   // And run !
   ecore_main_loop_begin();

   // We expect each child to have their property updated
   ck_assert_int_eq(counting, child_number);
}
EFL_END_TEST

static int _logic_freed;

static void
_logic_free_count(void *data EINA_UNUSED)
{
   _logic_freed++;
}

static Eina_Value *
_logic_get_nothing(void *data EINA_UNUSED, const Efl_Ui_View_Model *mv EINA_UNUSED, Eina_Stringshare *property EINA_UNUSED)
{
   return eina_value_error_new(EAGAIN);
}

/* A logic that is refused is not kept, so what was handed over with it --
 * its callbacks' data, its iterator -- is released at once. */
EFL_START_TEST(efl_test_view_model_logic_refused)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   static const char *none[] = { NULL };

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));

   _logic_freed = 0;
   ck_assert_int_eq(efl_ui_view_model_property_logic_add(mv, "twice",
                       NULL, _logic_get_nothing, _logic_free_count,
                       NULL, NULL, NULL,
                       EINA_C_ARRAY_ITERATOR_NEW(none)), 0);
   ck_assert_int_eq(_logic_freed, 0);

   ck_assert_int_ne(efl_ui_view_model_property_logic_add(mv, "twice",
                       NULL, _logic_get_nothing, _logic_free_count,
                       NULL, NULL, _logic_free_count,
                       EINA_C_ARRAY_ITERATOR_NEW(none)), 0);
   ck_assert_int_eq(_logic_freed, 2);

   ck_assert_int_eq(efl_ui_view_model_property_logic_del(mv, "twice"), 0);
   ck_assert_int_eq(_logic_freed, 3);

   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

static int _get_tag, _set_tag;
static void *_set_called_with;

static Eina_Future *
_logic_set_record(void *data, Efl_Ui_View_Model *mv, Eina_Stringshare *property EINA_UNUSED, Eina_Value *value)
{
   _set_called_with = data;
   eina_value_free(value);
   return efl_loop_future_resolved(mv, EINA_VALUE_EMPTY);
}

/* Each callback of a logic is called with its own data: the set callback
 * with what was given as set_data, not with get_data. */
EFL_START_TEST(efl_test_view_model_logic_set_data)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Eina_Value v = eina_value_int_init(1);
   Eina_Future *f;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));

   ck_assert_int_eq(efl_ui_view_model_property_logic_add(mv, "p",
                       &_get_tag, _logic_get_nothing, NULL,
                       &_set_tag, _logic_set_record, NULL,
                       NULL), 0);
   _set_called_with = NULL;
   f = efl_model_property_set(mv, "p", &v);
   ck_assert_ptr_eq(_set_called_with, &_set_tag);
   if (f) eina_future_cancel(f);

   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Value *_set_value_got;

static Eina_Future *
_logic_set_own(void *data EINA_UNUSED, Efl_Ui_View_Model *mv, Eina_Stringshare *property EINA_UNUSED, Eina_Value *value)
{
   int i = 0;

   _set_value_got = value;
   ck_assert(eina_value_get(value, &i));
   ck_assert_int_eq(i, 42);
   /* It is the callback's: @move says so, and freeing it must be safe. */
   eina_value_free(value);
   return efl_loop_future_resolved(mv, EINA_VALUE_EMPTY);
}

/* The value a set callback gets is its own, as @move says: a copy of what
   the caller of property_set passed, which the caller still owns. */
EFL_START_TEST(efl_test_view_model_logic_set_owns_value)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Eina_Value *v = eina_value_new(EINA_VALUE_TYPE_INT);
   Eina_Future *f;
   int i = 0;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   ck_assert_int_eq(efl_ui_view_model_property_logic_add(mv, "p",
                       NULL, _logic_get_nothing, NULL,
                       NULL, _logic_set_own, NULL,
                       NULL), 0);

   eina_value_set(v, 42);
   _set_value_got = NULL;
   f = efl_model_property_set(mv, "p", v);
   ck_assert_ptr_nonnull(_set_value_got);
   ck_assert_ptr_ne(_set_value_got, v);
   ck_assert(eina_value_get(v, &i));
   ck_assert_int_eq(i, 42);
   eina_value_free(v);
   if (f) eina_future_cancel(f);

   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

static Efl_Object *_leak_wref;
static int _leak_rounds;

static Eina_Value
_leak_slice_done(Eo *mv EINA_UNUSED, void *data EINA_UNUSED, const Eina_Value v)
{
   Efl_Model *child;
   unsigned int i, len;

   ck_assert_ptr_eq(eina_value_type_get(&v), EINA_VALUE_TYPE_ARRAY);
   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        ck_assert(!!child);
     }
   _leak_rounds++;

   return v;
}

static Eina_Value
_leak_slice_again(Eo *mv, void *data EINA_UNUSED, const Eina_Value v EINA_UNUSED)
{
   /* The second lookup finds the children the first one remembered. */
   return eina_future_as_value(efl_model_children_slice_get(mv, 0,
                                                            efl_model_children_count_get(mv)));
}

static Eina_Value
_leak_end(Eo *mv, void *data EINA_UNUSED, const Eina_Value v)
{
   efl_loop_quit(efl_loop_get(mv), v);
   return v;
}

/* Every path of the children lookup hands out one reference, so asking for
 * the same children twice must not leave one behind: once the View_Model and
 * its source are gone, the children of the source must be gone too. */
static Eina_Value
_view_rows_keep(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   Eo **rows = data;
   unsigned int i, len;
   Eo *row;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, row)
     {
        rows[i] = efl_ref(row);
     }
   ecore_main_loop_quit();

   return v;
}

/* A row retired by a bare count and then deleted with the rows a batch removes,
 * while still held: it is not the row given out again. */
EFL_START_TEST(efl_test_view_model_deleted_row_not_reused)
{
   Efl_Model_Children_Step step = { .index = 3, .removed = 1 };
   Eina_Slice slice = { sizeof (step), { &step } };
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Eo *rows[4] = { NULL }, *again[1] = { NULL };
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 4; i++)
     {
        efl_model_child_add(base_model);
     }
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   eina_future_then(efl_model_children_slice_get(mv, 0, 4), _view_rows_keep, rows, NULL);
   ecore_main_loop_begin();

   efl_event_callback_call(base_model, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
   efl_event_callback_call(base_model, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);
   ck_assert(efl_invalidated_get(rows[1]));

   eina_future_then(efl_model_children_slice_get(mv, 1, 1), _view_rows_keep, again, NULL);
   ecore_main_loop_begin();
   ck_assert_ptr_ne(again[0], rows[1]);
   ck_assert(efl_alive_get(again[0]));

   efl_unref(again[0]);
   for (i = 0; i < 4; i++)
     {
        efl_unref(rows[i]);
     }
   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

/* A row removed by a source that only says where is retired, as one that
 * child,removed came for is, and those behind it keep their rows. */
EFL_START_TEST(efl_test_view_model_batch_retires_rows)
{
   Efl_Model_Children_Step step = { .index = 1, .removed = 1 };
   Eina_Slice slice = { sizeof (step), { &step } };
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Eo *rows[3] = { NULL };
   unsigned int i;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   for (i = 0; i < 3; i++)
     {
        efl_model_child_add(base_model);
     }
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   eina_future_then(efl_model_children_slice_get(mv, 0, 3), _view_rows_keep, rows, NULL);
   ecore_main_loop_begin();
   ck_assert_ptr_nonnull(rows[2]);

   efl_event_callback_call(base_model, EFL_MODEL_EVENT_CHILDREN_CHANGED, &slice);

   ck_assert_ptr_eq(efl_parent_get(rows[0]), mv);
   ck_assert_ptr_null(efl_parent_get(rows[1]));
   ck_assert_ptr_eq(efl_parent_get(rows[2]), mv);
   ck_assert_uint_eq(efl_composite_model_index_get(rows[2]), 1);

   for (i = 0; i < 3; i++)
     {
        efl_unref(rows[i]);
     }
   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

EFL_START_TEST(efl_test_view_model_children_unref)
{
   Efl_Generic_Model *base_model, *child, *mv;
   Eina_Future *f;
   Eina_Value v;
   int i;

   _leak_wref = NULL;
   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   ck_assert(!!base_model);
   for (i = 0; i < child_number; ++i)
     {
        child = efl_model_child_add(base_model);
        ck_assert(!!child);
        v = eina_value_int_init(base_ints[i]);
        efl_model_property_set(child, "test_p_int", &v);
        if (!i) efl_wref_add(child, &_leak_wref);
     }

   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   ck_assert(!!mv);

   _leak_rounds = 0;
   f = efl_model_children_slice_get(mv, 0, efl_model_children_count_get(mv));
   f = efl_future_then(mv, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                       .success = _leak_slice_done);
   f = efl_future_then(mv, f, .success = _leak_slice_again);
   f = efl_future_then(mv, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                       .success = _leak_slice_done);
   f = efl_future_then(mv, f, .success_type = EINA_VALUE_TYPE_ARRAY,
                       .success = _leak_end);
   ecore_main_loop_begin();
   ck_assert_int_eq(_leak_rounds, 2);
   ck_assert_ptr_nonnull(_leak_wref);

   efl_del(mv);
   efl_del(base_model);
   efl_unref(mv);
   efl_unref(base_model);
   ck_assert_ptr_null(_leak_wref);
}
EFL_END_TEST

static int _added_count, _removed_count;
static Efl_Object *_added_view_child;

static void
_view_child_added(void *data EINA_UNUSED, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;

   _added_count++;
   ck_assert(!!ev->child);
   ck_assert(efl_isa(ev->child, EFL_UI_VIEW_MODEL_CLASS));
   if (_added_count == 1) _added_view_child = ev->child;
}

static void
_view_child_removed(void *data EINA_UNUSED, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;

   _removed_count++;
   ck_assert_ptr_eq(ev->child, _added_view_child);
}

/* The children the View_Model announces when the source gains or loses one go
 * through the same lookup: each comes with a reference that is given back, so
 * a source child that is removed, or that goes with its source, is really
 * destroyed. children_bind is on by default. */
EFL_START_TEST(efl_test_view_model_children_events)
{
   Efl_Generic_Model *base_model, *added, *kept;
   Efl_Ui_View_Model *mv;
   Efl_Object *added_wref = NULL, *kept_wref = NULL, *proxy_wref = NULL;
   Eina_Value v = eina_value_int_init(1);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   ck_assert_int_eq(efl_ui_view_model_children_bind_get(mv), EINA_TRUE);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_CHILD_ADDED, _view_child_added, NULL);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_CHILD_REMOVED, _view_child_removed, NULL);

   _added_count = _removed_count = 0;
   _added_view_child = NULL;

   added = efl_model_child_add(base_model);
   ck_assert(!!added);
   efl_wref_add(added, &added_wref);
   efl_model_property_set(added, "p", &v);
   ck_assert_int_eq(_added_count, 1);
   ck_assert_ptr_nonnull(_added_view_child);
   efl_wref_add(_added_view_child, &proxy_wref);

   kept = efl_model_child_add(base_model);
   efl_wref_add(kept, &kept_wref);
   ck_assert_int_eq(_added_count, 2);

   /* Removed from the source: announced by the View_Model, and gone, both
    * the source child and the View_Model's proxy for it. */
   efl_model_child_del(base_model, added);
   ck_assert_int_eq(_removed_count, 1);
   ck_assert_ptr_null(added_wref);
   ck_assert_ptr_null(proxy_wref);

   /* The one that stays goes with its source and its View_Model. */
   ck_assert_ptr_nonnull(kept_wref);
   efl_del(mv);
   efl_del(base_model);
   efl_unref(mv);
   efl_unref(base_model);
   ck_assert_ptr_null(kept_wref);
}
EFL_END_TEST

typedef struct _Heard
{
   int events;
   int unit, temperature, now, celsius, text;
} Heard;

static int _unit_stored;
static Eina_Bool _unit_set_raises;

static void
_heard_changed(void *data, const Efl_Event *event)
{
   Efl_Model_Property_Event *ev = event->info;
   Heard *heard = data;
   const char *property;
   Eina_Array_Iterator iterator;
   unsigned int i;

   heard->events++;
   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, iterator)
     {
        if (!strcmp(property, "unit")) heard->unit++;
        else if (!strcmp(property, "temperature")) heard->temperature++;
        else if (!strcmp(property, "now")) heard->now++;
        else if (!strcmp(property, "celsius")) heard->celsius++;
        else if (!strcmp(property, "unit_text")) heard->text++;
     }
}

static Eina_Value *
_unit_get(void *data EINA_UNUSED, const Efl_Ui_View_Model *mv EINA_UNUSED, Eina_Stringshare *property EINA_UNUSED)
{
   return eina_value_int_new(_unit_stored);
}

static Eina_Future *
_unit_set(void *data EINA_UNUSED, Efl_Ui_View_Model *mv, Eina_Stringshare *property EINA_UNUSED, Eina_Value *value)
{
   eina_value_int_get(value, &_unit_stored);
   eina_value_free(value);
   if (_unit_set_raises) efl_model_properties_changed(mv, "unit");
   return efl_loop_future_resolved(mv, EINA_VALUE_EMPTY);
}

static Eina_Value *
_temperature_get(void *data EINA_UNUSED, const Efl_Ui_View_Model *mv EINA_UNUSED, Eina_Stringshare *property EINA_UNUSED)
{
   return eina_value_int_new(0);
}

static Eina_Value
_set_done(Eo *obj, void *data EINA_UNUSED, const Eina_Value v)
{
   efl_loop_quit(efl_loop_get(obj), v);
   return v;
}

static Eina_Value
_set_failed(Eo *obj, void *data EINA_UNUSED, const Eina_Error err)
{
   efl_loop_quit(efl_loop_get(obj), EINA_VALUE_EMPTY);
   ck_abort_msg("the write failed: %s", eina_error_msg_get(err));
   return eina_value_error_init(err);
}

static void
_set_and_wait(Efl_Ui_View_Model *mv, const char *property, int value)
{
   Eina_Value v = eina_value_int_init(value);
   Eina_Future *f;

   f = efl_model_property_set(mv, property, &v);
   ck_assert_ptr_nonnull(f);
   efl_future_then(mv, f, .success = _set_done, .error = _set_failed);
   ecore_main_loop_begin();
}

static Efl_Ui_View_Model *rows_view[2][3];
static int rows_count[2];

static void
_row_added(void *data, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;
   int *which = data;

   rows_view[*which][rows_count[*which]++] = ev->child;
}

/* A weather-like setup: two views over the same source, three rows each,
 * the first with a view-level "unit" that derived properties follow. */
static Efl_Generic_Model *
_units_setup(Efl_Ui_View_Model **first, Efl_Ui_View_Model **second, Heard heard_rows[2][3])
{
   static const char *temperature_sources[] = { "celsius", "unit" };
   static const char *now_sources[] = { "now_celsius", "unit" };
   static const char *unit_sources[] = { NULL };
   static int which[2] = { 0, 1 };
   Efl_Generic_Model *base_model;
   int i, v;

   rows_count[0] = rows_count[1] = 0;
   _unit_stored = 0;
   _unit_set_raises = EINA_FALSE;
   memset(heard_rows, 0, sizeof (Heard) * 6);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   *first = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, base_model));
   efl_event_callback_add(*first, EFL_MODEL_EVENT_CHILD_ADDED, _row_added, &which[0]);
   if (second)
     {
        *second = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                              efl_ui_view_model_set(efl_added, base_model));
        efl_event_callback_add(*second, EFL_MODEL_EVENT_CHILD_ADDED, _row_added, &which[1]);
     }

   ck_assert_int_eq(efl_ui_view_model_property_logic_add(*first, "unit",
                       NULL, _unit_get, NULL, NULL, _unit_set, NULL,
                       EINA_C_ARRAY_ITERATOR_NEW(unit_sources)), 0);
   ck_assert_int_eq(efl_ui_view_model_property_logic_add(*first, "temperature",
                       NULL, _temperature_get, NULL, NULL, NULL, NULL,
                       EINA_C_ARRAY_ITERATOR_NEW(temperature_sources)), 0);
   ck_assert_int_eq(efl_ui_view_model_property_logic_add(*first, "now",
                       NULL, _temperature_get, NULL, NULL, NULL, NULL,
                       EINA_C_ARRAY_ITERATOR_NEW(now_sources)), 0);

   for (i = 0; i < 3; ++i)
     {
        Efl_Generic_Model *child = efl_model_child_add(base_model);
        Eina_Value value = eina_value_int_init(10 + i);

        ck_assert(!!child);
        efl_model_property_set(child, "celsius", &value);
     }
   ck_assert_int_eq(rows_count[0], 3);
   if (second) ck_assert_int_eq(rows_count[1], 3);

   for (v = 0; v < (second ? 2 : 1); ++v)
     {
        for (i = 0; i < 3; ++i)
          {
             efl_event_callback_add(rows_view[v][i], EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                                    _heard_changed, &heard_rows[v][i]);
          }
     }

   return base_model;
}

/* A write through a logic is a change: the property is announced, and what
 * is bound to it, once even when the set callback announces it as well. */
static void
_view_model_changed_cb(void *data, const Efl_Event *event)
{
   unsigned int *count = data;
   const Eina_Slice *slice = event->info;
   const Efl_Model_Children_Step *step = slice->mem;

   ck_assert_uint_eq(EINA_SLICE_COUNT(*slice, Efl_Model_Children_Step), 1);
   ck_assert_uint_eq(step->index, *count - step->removed);
   *count += step->added - step->removed;
   ck_assert_uint_eq(efl_model_children_count_get(event->object), *count);
}

/* The batches of the source are heard on the view model. */
EFL_START_TEST(efl_test_view_model_children_changed)
{
   Efl_Generic_Model *base_model, *child;
   Efl_Ui_View_Model *mv;
   unsigned int count = 0;

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   efl_event_callback_add(mv, EFL_MODEL_EVENT_CHILDREN_CHANGED, _view_model_changed_cb, &count);

   efl_model_child_add(base_model);
   child = efl_model_child_add(base_model);
   ck_assert_uint_eq(count, 2);
   efl_model_child_del(base_model, child);
   ck_assert_uint_eq(count, 1);

   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

EFL_START_TEST(efl_test_view_model_logic_set_raises_changed)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Heard heard_rows[2][3], heard_view = { 0 };

   base_model = _units_setup(&mv, NULL, heard_rows);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_view);

   _set_and_wait(mv, "unit", 1);
   ck_assert_int_eq(_unit_stored, 1);
   ck_assert_int_eq(heard_view.events, 1);
   ck_assert_int_eq(heard_view.unit, 1);
   ck_assert_int_eq(heard_view.now, 1);

   _unit_set_raises = EINA_TRUE;
   memset(&heard_view, 0, sizeof (heard_view));
   _set_and_wait(mv, "unit", 2);
   ck_assert_int_eq(heard_view.events, 1);
   ck_assert_int_eq(heard_view.unit, 1);

   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

/* A change of the view's own property reaches every row it built, once,
 * expanded through the bindings; the rows of another view are not told. */
EFL_START_TEST(efl_test_view_model_own_change_reaches_rows)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv, *other;
   Heard heard_rows[2][3];
   int i;

   base_model = _units_setup(&mv, &other, heard_rows);

   _set_and_wait(mv, "unit", 1);
   for (i = 0; i < 3; ++i)
     {
        ck_assert_int_eq(heard_rows[0][i].events, 1);
        ck_assert_int_eq(heard_rows[0][i].unit, 1);
        ck_assert_int_eq(heard_rows[0][i].temperature, 1);
        ck_assert_int_eq(heard_rows[1][i].events, 0);
     }

   efl_unref(other);
   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

/* What the source announces is for the source's own rows to hear, not
 * something the view repeats to its rows. */
EFL_START_TEST(efl_test_view_model_source_change_not_forwarded)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv, *other;
   Heard heard_rows[2][3], heard_view = { 0 }, heard_other = { 0 };
   Eina_Value v = eina_value_int_init(30);
   Efl_Model *child;
   int i;

   /* Two views over the same source: each relays what the source announces
    * to its own listeners, and neither hides it from the other. */
   base_model = _units_setup(&mv, &other, heard_rows);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_view);
   efl_event_callback_add(other, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_other);

   efl_model_properties_changed(base_model, "celsius");
   ck_assert_int_eq(heard_view.celsius, 1);
   ck_assert_int_eq(heard_other.celsius, 1);
   for (i = 0; i < 3; ++i)
     {
        ck_assert_int_eq(heard_rows[0][i].events, 0);
        ck_assert_int_eq(heard_rows[1][i].events, 0);
     }

   /* A row hears the change of its own source child, and only that row. */
   memset(&heard_view, 0, sizeof (heard_view));
   child = efl_ui_view_model_get(rows_view[0][1]);
   ck_assert_ptr_nonnull(child);
   efl_model_property_set(child, "celsius", &v);
   ck_assert_int_eq(heard_rows[0][0].events, 0);
   ck_assert_int_eq(heard_rows[0][1].events, 1);
   ck_assert_int_eq(heard_rows[0][1].celsius, 1);
   ck_assert_int_eq(heard_rows[0][1].temperature, 1);
   ck_assert_int_eq(heard_rows[0][1].unit, 0);
   ck_assert_int_eq(heard_rows[0][2].events, 0);
   ck_assert_int_eq(heard_rows[1][1].events, 1);
   ck_assert_int_eq(heard_view.events, 0);

   efl_unref(other);
   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Promise *_pending_write[2];
static int _pending_writes;

static Eina_Future *
_unit_set_pending(void *data EINA_UNUSED, Efl_Ui_View_Model *mv, Eina_Stringshare *property EINA_UNUSED, Eina_Value *value)
{
   eina_value_free(value);
   _pending_write[_pending_writes] = efl_loop_promise_new(mv);
   return eina_future_new(_pending_write[_pending_writes++]);
}

static void
_iterate(void)
{
   int i;

   for (i = 0; i < 5; ++i) ecore_main_loop_iterate();
}

/* Each write is announced by its own success: the announcement of the first
 * of two overlapping writes does not stand for the second. A view that dies
 * with a write pending releases it. */
EFL_START_TEST(efl_test_view_model_overlapping_writes)
{
   static const char *none[] = { NULL };
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Heard heard = { 0 };
   Eina_Value v = eina_value_int_init(1);

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   ck_assert_int_eq(efl_ui_view_model_property_logic_add(mv, "unit",
                       NULL, _unit_get, NULL, NULL, _unit_set_pending, NULL,
                       EINA_C_ARRAY_ITERATOR_NEW(none)), 0);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard);

   _pending_writes = 0;
   efl_model_property_set(mv, "unit", &v);
   efl_model_property_set(mv, "unit", &v);
   ck_assert_int_eq(_pending_writes, 2);
   eina_promise_resolve(_pending_write[0], EINA_VALUE_EMPTY);
   _iterate();
   ck_assert_int_eq(heard.unit, 1);
   eina_promise_resolve(_pending_write[1], EINA_VALUE_EMPTY);
   _iterate();
   ck_assert_int_eq(heard.unit, 2);

   /* A write still pending when the view goes away. */
   _pending_writes = 0;
   efl_model_property_set(mv, "unit", &v);
   efl_del(mv);
   efl_unref(mv);
   _iterate();
   efl_unref(base_model);
}
EFL_END_TEST

/* A logic that has the name of a source property does not make what the
 * source announces the view's own: each row hears it once, from its source. */
EFL_START_TEST(efl_test_view_model_shadowing_logic)
{
   static const char *none[] = { NULL };
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Heard heard_rows[2][3], heard_view = { 0 };
   Eina_Value v = eina_value_int_init(30);
   Efl_Model *child;
   int i;

   base_model = _units_setup(&mv, NULL, heard_rows);
   ck_assert_int_eq(efl_ui_view_model_property_logic_add(mv, "celsius",
                       NULL, _temperature_get, NULL, NULL, NULL, NULL,
                       EINA_C_ARRAY_ITERATOR_NEW(none)), 0);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_view);

   efl_model_properties_changed(base_model, "celsius");
   ck_assert_int_eq(heard_view.celsius, 1);
   for (i = 0; i < 3; ++i) ck_assert_int_eq(heard_rows[0][i].events, 0);

   child = efl_ui_view_model_get(rows_view[0][1]);
   efl_model_property_set(child, "celsius", &v);
   ck_assert_int_eq(heard_rows[0][0].events, 0);
   ck_assert_int_eq(heard_rows[0][1].events, 1);
   ck_assert_int_eq(heard_rows[0][1].celsius, 1);
   ck_assert_int_eq(heard_rows[0][2].events, 0);

   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

static Efl_Ui_View_Model *_row_victim, *_view_victim;

static void
_sub_added(void *data, const Efl_Event *event)
{
   Efl_Model_Children_Event *ev = event->info;

   *(Efl_Object **) data = ev->child;
}

static void
_delete_victims(void *data EINA_UNUSED, const Efl_Event *event EINA_UNUSED)
{
   if (_row_victim) efl_del(_row_victim);
   if (_view_victim) efl_del(_view_victim);
   _row_victim = _view_victim = NULL;
}

/* Rows of rows, a string property, and a property inherited from the view
 * that made the row are all told once; handlers that delete a row or the view
 * while the rows are being told are safe. */
EFL_START_TEST(efl_test_view_model_row_tree)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Heard heard_rows[2][3], heard_view = { 0 }, heard_sub = { 0 };
   Efl_Ui_View_Model *sub = NULL;
   int i;

   base_model = _units_setup(&mv, NULL, heard_rows);
   ck_assert_int_eq(efl_ui_view_model_property_string_add(mv, "unit_text", "unit ${unit}", NULL, NULL), 0);

   /* A row of a row. */
   efl_event_callback_add(rows_view[0][0], EFL_MODEL_EVENT_CHILD_ADDED, _sub_added, &sub);
   efl_model_child_add(efl_ui_view_model_get(rows_view[0][0]));
   ck_assert_ptr_nonnull(sub);
   efl_event_callback_add(sub, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_sub);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_view);

   _set_and_wait(mv, "unit", 1);
   for (i = 0; i < 3; ++i)
     {
        ck_assert_int_eq(heard_rows[0][i].events, 1);
        ck_assert_int_eq(heard_rows[0][i].text, 1);
        ck_assert_int_eq(heard_rows[0][i].temperature, 1);
     }
   ck_assert_int_eq(heard_view.text, 1);
   ck_assert_int_eq(heard_sub.events, 1);
   ck_assert_int_eq(heard_sub.unit, 1);
   ck_assert_int_eq(heard_sub.temperature, 1);
   ck_assert_int_eq(heard_sub.text, 1);

   /* A handler deletes another row while the rows are told. */
   efl_event_callback_add(rows_view[0][0], EFL_MODEL_EVENT_PROPERTIES_CHANGED, _delete_victims, NULL);
   _row_victim = rows_view[0][2];
   _view_victim = NULL;
   _set_and_wait(mv, "unit", 2);
   ck_assert_ptr_null(_row_victim);
   ck_assert_int_eq(heard_rows[0][1].events, 2);

   /* A handler deletes the view itself while it tells its rows: nothing but
    * the announcement keeps it alive, and it is not used afterwards. */
   _view_victim = mv;
   efl_unref(mv);
   efl_model_properties_changed(mv, "unit");
   ck_assert_ptr_null(_view_victim);
   efl_unref(base_model);
}
EFL_END_TEST

static Eina_Future *
_unit_set_through(void *data EINA_UNUSED, Efl_Ui_View_Model *mv, Eina_Stringshare *property, Eina_Value *value)
{
   efl_model_property_set(efl_ui_view_model_get(mv), property, value);
   eina_value_free(value);
   return efl_loop_future_resolved(mv, EINA_VALUE_EMPTY);
}

static Efl_Object *_chain_child;

static Eina_Value
_chain_got(Eo *o, void *data EINA_UNUSED, const Eina_Value v)
{
   Eo *child = NULL;
   unsigned int len, i;

   EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
     {
        if (i == 0) _chain_child = efl_ref(child);
     }
   efl_loop_quit(efl_loop_get(o), EINA_VALUE_EMPTY);
   return v;
}

static Efl_Object *
_first_child_of(Efl_Object *model)
{
   _chain_child = NULL;
   efl_future_then(model, efl_model_children_slice_get(model, 0, 1),
                   .success_type = EINA_VALUE_TYPE_ARRAY, .success = _chain_got);
   ecore_main_loop_begin();
   ck_assert_ptr_nonnull(_chain_child);
   return _chain_child;
}

/* What forwards the events of a View_Model, a Select_Model or another
 * View_Model over the view or over one of its rows, hears each of them once,
 * and expanded. */
EFL_START_TEST(efl_test_view_model_stacked_models)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv, *over_view, *over_row;
   Efl_Object *select, *select_child;
   Heard heard_rows[2][3], heard_select = { 0 }, heard_child = { 0 },
         heard_over_view = { 0 }, heard_over_row = { 0 };

   base_model = _units_setup(&mv, NULL, heard_rows);
   select = efl_add_ref(EFL_UI_SELECT_MODEL_CLASS, efl_main_loop_get(),
                        efl_ui_view_model_set(efl_added, mv));
   over_view = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                           efl_ui_view_model_set(efl_added, mv));
   over_row = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                          efl_ui_view_model_set(efl_added, rows_view[0][0]));
   select_child = _first_child_of(select);
   efl_event_callback_add(select, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_select);
   efl_event_callback_add(select_child, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_child);
   efl_event_callback_add(over_view, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_over_view);
   efl_event_callback_add(over_row, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_over_row);

   _set_and_wait(mv, "unit", 1);

   ck_assert_int_eq(heard_select.events, 1);
   ck_assert_int_eq(heard_select.unit, 1);
   ck_assert_int_eq(heard_select.now, 1);
   ck_assert_int_eq(heard_over_view.events, 1);
   ck_assert_int_eq(heard_over_view.now, 1);
   ck_assert_int_eq(heard_child.events, 1);
   ck_assert_int_eq(heard_child.temperature, 1);
   ck_assert_int_eq(heard_over_row.events, 1);
   ck_assert_int_eq(heard_over_row.temperature, 1);

   efl_unref(select_child);
   efl_unref(over_row);
   efl_unref(over_view);
   efl_unref(select);
   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

static Efl_Ui_View_Model *_answering;
static int _answers;

static void
_answer(const Efl_Event *event, const char *heard, const char *answer)
{
   Efl_Model_Property_Event *ev = event->info;
   const char *property;
   Eina_Array_Iterator iterator;
   unsigned int i;

   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, iterator)
     if (!strcmp(property, heard))
       {
          _answers++;
          efl_model_properties_changed(_answering, answer);
       }
}

static void
_answer_a(void *data EINA_UNUSED, const Efl_Event *event)
{
   _answer(event, "a", "b");
}

static void
_answer_b(void *data EINA_UNUSED, const Efl_Event *event)
{
   _answer(event, "b", "a");
}

/* Listeners that answer each other do not recurse without end, and the
 * children are told of both. */
EFL_START_TEST(efl_test_view_model_answering_listeners)
{
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Heard heard_rows[2][3];
   int i;

   base_model = _units_setup(&mv, NULL, heard_rows);
   _answering = mv;
   _answers = 0;
   // Answers "b" when "a" is announced, and "a" when "b" is.
   efl_event_callback_add(mv, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _answer_a, NULL);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _answer_b, NULL);

   efl_model_properties_changed(mv, "a");
   ck_assert_int_eq(_answers, 2);
   for (i = 0; i < 3; ++i) ck_assert_int_eq(heard_rows[0][i].events, 2);

   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

/* A set callback that writes the source's property of the same name: the
 * relayed announcement is the one, the success does not make a second. */
EFL_START_TEST(efl_test_view_model_write_through)
{
   static const char *none[] = { NULL };
   Efl_Generic_Model *base_model;
   Efl_Ui_View_Model *mv;
   Heard heard_view = { 0 };

   base_model = efl_add_ref(EFL_GENERIC_MODEL_CLASS, efl_main_loop_get());
   mv = efl_add_ref(EFL_UI_VIEW_MODEL_CLASS, efl_main_loop_get(),
                    efl_ui_view_model_set(efl_added, base_model));
   ck_assert_int_eq(efl_ui_view_model_property_logic_add(mv, "unit",
                       NULL, _unit_get, NULL, NULL, _unit_set_through, NULL,
                       EINA_C_ARRAY_ITERATOR_NEW(none)), 0);
   efl_event_callback_add(mv, EFL_MODEL_EVENT_PROPERTIES_CHANGED, _heard_changed, &heard_view);
   _set_and_wait(mv, "unit", 1);
   ck_assert_int_eq(heard_view.unit, 1);

   efl_unref(mv);
   efl_unref(base_model);
}
EFL_END_TEST

void
efl_ui_test_view_model(TCase *tc)
{
   tcase_add_test(tc, efl_test_view_model_children_unref);
   tcase_add_test(tc, efl_test_view_model_batch_retires_rows);
   tcase_add_test(tc, efl_test_view_model_deleted_row_not_reused);
   tcase_add_test(tc, efl_test_view_model_children_events);
   tcase_add_test(tc, efl_test_view_model_children_changed);
   tcase_add_test(tc, efl_test_view_model_logic_set_owns_value);
   tcase_add_test(tc, efl_test_view_model_logic_set_data);
   tcase_add_test(tc, efl_test_view_model);
   tcase_add_test(tc, efl_test_view_model_logic_refused);
   tcase_add_test(tc, efl_test_view_model_logic_set_raises_changed);
   tcase_add_test(tc, efl_test_view_model_own_change_reaches_rows);
   tcase_add_test(tc, efl_test_view_model_source_change_not_forwarded);
   tcase_add_test(tc, efl_test_view_model_overlapping_writes);
   tcase_add_test(tc, efl_test_view_model_shadowing_logic);
   tcase_add_test(tc, efl_test_view_model_row_tree);
   tcase_add_test(tc, efl_test_view_model_stacked_models);
   tcase_add_test(tc, efl_test_view_model_answering_listeners);
   tcase_add_test(tc, efl_test_view_model_write_through);
}
