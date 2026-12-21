#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "elm_widget.h"
#include "elm_widget_layout.h"
#include "efl_ui_suite.h"

EFL_START_TEST(efl_ui_test_caching_factory_del_before_pause)
{
   Eo *win, *factory, *app = efl_app_main_get();
   unsigned int before;

   win = win_add(NULL, "factory", EFL_UI_WIN_TYPE_BASIC);
   before = efl_event_callback_count(app, EFL_APP_EVENT_PAUSE);

   /* A factory empties its cache when the application is paused, so it
      listens to the application -- which outlives it. Going away without
      letting go left the application calling into a freed factory the next
      time it paused, which closing the last window does. */
   factory = efl_add(EFL_UI_CACHING_FACTORY_CLASS, win,
                     efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS));
   ck_assert_int_eq(efl_event_callback_count(app, EFL_APP_EVENT_PAUSE), before + 1);

   efl_del(factory);
   ck_assert_int_eq(efl_event_callback_count(app, EFL_APP_EVENT_PAUSE), before);
}
EFL_END_TEST

static Eina_Value
_made_cb(Eo *o EINA_UNUSED, void *data, const Eina_Value v)
{
   Eo **made = data;

   eina_value_array_get(&v, 0, made);
   efl_ref(*made);
   return v;
}

/* Asks a factory for one item of a model and turns the loop until it is
   there. */
static Eo *
_factory_item_make(Eo *factory, Efl_Model *model)
{
   Eo *made = NULL;
   Eina_Array arr;
   int i;

   eina_array_step_set(&arr, sizeof(arr), 1);
   eina_array_push(&arr, model);
   efl_future_then(factory,
                   efl_ui_view_factory_create_with_event(factory, eina_array_iterator_new(&arr)),
                   .success = _made_cb,
                   .success_type = EINA_VALUE_TYPE_ARRAY, .data = &made);
   eina_array_flush(&arr);
   for (i = 0; !made && (i < 100); i++)
     ecore_main_loop_iterate();
   ck_assert_ptr_ne(made, NULL);
   return made;
}

static void
_building_count(void *data, const Efl_Event *ev EINA_UNUSED)
{
   unsigned int *count = data;

   (*count)++;
}

/* Every item the factory hands out is announced as building, the ones it had
   kept as much as the ones it made. */
EFL_START_TEST(efl_ui_test_caching_factory_building_on_reuse)
{
   Eo *win, *factory, *model, *item, *again;
   Eina_Array arr;
   unsigned int building = 0;

   win = win_add(NULL, "factory", EFL_UI_WIN_TYPE_BASIC);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   factory = efl_add(EFL_UI_CACHING_FACTORY_CLASS, win,
                     efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_LIST_DEFAULT_ITEM_CLASS),
                     efl_event_callback_add(efl_added, EFL_UI_FACTORY_EVENT_ITEM_BUILDING,
                                            _building_count, &building));

   item = _factory_item_make(factory, efl_model_child_add(model));
   ck_assert_uint_eq(building, 1);

   eina_array_step_set(&arr, sizeof(arr), 1);
   eina_array_push(&arr, item);
   efl_ui_factory_release(factory, eina_array_iterator_new(&arr));
   eina_array_flush(&arr);
   efl_unref(item);

   again = _factory_item_make(factory, efl_model_child_add(model));
   ck_assert_ptr_eq(again, item);
   ck_assert_uint_eq(building, 2);
   efl_unref(again);
}
EFL_END_TEST

/* A layout factory binds each item again every time it hands one out, a
 * reused one too. Binding a part to the same property again must leave one
 * binding, or every trip through the cache would make the item update one
 * more time for each change of the model. */
EFL_START_TEST(efl_ui_test_layout_factory_reuse_binds_once)
{
   Eo *win, *factory, *model, *child, *item, *again;
   Efl_Ui_Layout_Data *pd;
   Eina_Iterator *it;
   Eina_Hash_Tuple *tuple;
   Eina_Array arr;
   unsigned int bound = 0;
   int i;

   win = win_add(NULL, "factory", EFL_UI_WIN_TYPE_BASIC);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);
   child = efl_model_child_add(model);
   efl_model_property_set(child, "title", eina_value_string_new("first"));

   factory = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                     efl_ui_property_bind(efl_added, "efl.text", "title"));

   item = _factory_item_make(factory, child);
   for (i = 0; i < 6; i++)
     {
        eina_array_step_set(&arr, sizeof(arr), 1);
        eina_array_push(&arr, item);
        efl_ui_factory_release(factory, eina_array_iterator_new(&arr));
        eina_array_flush(&arr);
        efl_unref(item);

        again = _factory_item_make(factory, child);
        ck_assert_ptr_eq(again, item);
        item = again;
     }

   // One binding of the part to the property, however many times it came back
   pd = efl_data_scope_get(item, EFL_UI_LAYOUT_BASE_CLASS);
   it = eina_hash_iterator_tuple_new(pd->connect.properties);
   EINA_ITERATOR_FOREACH(it, tuple)
     {
        if (!strcmp(tuple->key, "title") && !strcmp(tuple->data, "efl.text")) bound++;
     }
   eina_iterator_free(it);
   ck_assert_uint_eq(bound, 1);
   ck_assert_int_eq(eina_hash_population(pd->connect.properties), 1);

   efl_unref(item);
}
EFL_END_TEST

/* An item that says how much memory it holds on top of its object, the way
 * an application's own item would when it keeps a picture or a buffer. */
#define BIG_ITEM_SIZE (1u << 20)

static unsigned int
_big_item_memory_size_get(const Eo *obj EINA_UNUSED, void *pd EINA_UNUSED)
{
   return BIG_ITEM_SIZE;
}

static Eina_Bool
_big_item_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
                  EFL_OBJECT_OP_FUNC(efl_cached_item_memory_size_get, _big_item_memory_size_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class *
_big_item_class_get(void)
{
   static const Efl_Class_Description desc = {
      EO_VERSION,
      "Test_Big_Item",
      EFL_CLASS_TYPE_REGULAR,
      0,
      _big_item_class_initializer,
      NULL,
      NULL
   };
   static const Efl_Class *klass = NULL;

   if (!klass)
     klass = efl_class_new(&desc, EFL_UI_LIST_DEFAULT_ITEM_CLASS, EFL_CACHED_ITEM_INTERFACE, NULL);
   return klass;
}

/* Releases count items of klass into a factory holding three big items'
 * worth, and returns how many it kept once it had trimmed itself. */
static unsigned int
_kept_after_release(Eo *win, const Efl_Class *klass, unsigned int count)
{
   Eo *factory, *items[8];
   Eina_Array arr;
   unsigned int i, kept = 0;

   ck_assert_int_le(count, EINA_C_ARRAY_LENGTH(items));
   factory = efl_add(EFL_UI_CACHING_FACTORY_CLASS, win,
                     efl_ui_widget_factory_item_class_set(efl_added, klass),
                     efl_ui_caching_factory_memory_limit_set(efl_added, 3 * BIG_ITEM_SIZE + BIG_ITEM_SIZE / 2));

   eina_array_step_set(&arr, sizeof(arr), 8);
   for (i = 0; i < count; i++)
     {
        items[i] = efl_add(klass, win);
        efl_wref_add(items[i], &items[i]);
        eina_array_push(&arr, items[i]);
     }
   efl_ui_factory_release(factory, eina_array_iterator_new(&arr));
   eina_array_flush(&arr);

   /* the cache trims itself on the next turn of the loop */
   get_me_to_those_events(win);

   /* the references live on this stack, which is about to go */
   for (i = 0; i < count; i++)
     {
        if (items[i])
          {
             kept++;
             efl_wref_del(items[i], &items[i]);
          }
     }

   efl_del(factory);
   return kept;
}

EFL_START_TEST(efl_ui_test_caching_factory_cached_item)
{
   Eo *win;

   win = win_add(NULL, "factory", EFL_UI_WIN_TYPE_BASIC);

   /* Items that do not say what they hold cost the factory only their object,
      so all six fit; items that do are counted for it, and only three do. */
   ck_assert_int_eq(_kept_after_release(win, EFL_UI_LIST_DEFAULT_ITEM_CLASS, 6), 6);
   ck_assert_int_eq(_kept_after_release(win, _big_item_class_get(), 6), 3);
}
EFL_END_TEST

static Efl_Model *
_styled_child_add(Efl_Model *model, const char *style)
{
   Efl_Model *child = efl_model_child_add(model);
   Eina_Value v = eina_value_string_init(style);

   efl_model_property_set(child, "the_style", &v);
   eina_value_flush(&v);
   return child;
}

static void
_created_collect(void *data, const Efl_Event *ev)
{
   Eo **created = data;

   *created = ev->info;
}

/* A factory that waits for the model to say the style still resolves with
   the items themselves, as create is declared to: created is announced with
   each of them, whether the item is new or comes out of the cache. */
EFL_START_TEST(efl_ui_test_factory_style_resolves_items)
{
   const Efl_Class *factories[2];
   Eo *win, *model;
   unsigned int i;

   factories[0] = EFL_UI_WIDGET_FACTORY_CLASS;
   factories[1] = EFL_UI_CACHING_FACTORY_CLASS;

   win = win_add(NULL, "factory", EFL_UI_WIN_TYPE_BASIC);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);

   for (i = 0; i < EINA_C_ARRAY_LENGTH(factories); i++)
     {
        Eo *factory, *item, *again, *created = NULL;
        Eina_Array arr;
        char *style;

        factory = efl_add(factories[i], win,
                          efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_BUTTON_CLASS),
                          efl_ui_property_bind(efl_added, "style", "the_style"));
        efl_event_callback_add(factory, EFL_UI_FACTORY_EVENT_ITEM_CREATED, _created_collect, &created);

        item = _factory_item_make(factory, _styled_child_add(model, "anchor"));
        ck_assert_ptr_eq(created, item);
        ck_assert(efl_isa(item, EFL_UI_BUTTON_CLASS));
        /* Its parent's reference and this test's: the future kept none. */
        ck_assert_int_eq(efl_ref_count(item), 2);

        /* Released items may be gone: read what is needed first. */
        style = strdup(efl_ui_widget_style_get(item));
        eina_array_step_set(&arr, sizeof(arr), 1);
        eina_array_push(&arr, item);
        efl_ui_factory_release(factory, eina_array_iterator_new(&arr));
        eina_array_flush(&arr);
        efl_unref(item);

        /* The cache is looked into by style: ask for the one the item has. */
        created = NULL;
        again = _factory_item_make(factory, _styled_child_add(model, style));
        free(style);
        ck_assert_ptr_eq(created, again);
        ck_assert(efl_isa(again, EFL_UI_BUTTON_CLASS));
        ck_assert_int_eq(efl_ref_count(again), 2);
        if (factories[i] == EFL_UI_CACHING_FACTORY_CLASS)
          ck_assert_ptr_eq(again, item);
        efl_unref(again);

        efl_del(factory);
     }
}
EFL_END_TEST

/* The theme a layout factory is given has to land on the layouts it makes.
   It used to be set once they were built, which is too late for a layout:
   only its construction takes a theme. */
EFL_START_TEST(efl_ui_test_layout_factory_theme)
{
   Eo *win, *factory, *model, *item;
   const char *klass, *group, *style;

   win = win_add(NULL, "factory", EFL_UI_WIN_TYPE_BASIC);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);

   factory = efl_add(EFL_UI_LAYOUT_FACTORY_CLASS, win,
                     efl_ui_layout_factory_theme_config(efl_added, "button", "base", "anchor"));
   item = _factory_item_make(factory, efl_model_child_add(model));

   efl_ui_layout_theme_get(item, &klass, &group, &style);
   ck_assert_str_eq(klass, "button");
   ck_assert_str_eq(style, "anchor");
   ck_assert_str_eq(efl_ui_widget_style_get(item), "anchor");
   efl_unref(item);
}
EFL_END_TEST

/* The same for the style a widget factory reads out of the model. */
EFL_START_TEST(efl_ui_test_widget_factory_style)
{
   Eo *win, *factory, *model, *item;

   win = win_add(NULL, "factory", EFL_UI_WIN_TYPE_BASIC);
   model = efl_add(EFL_GENERIC_MODEL_CLASS, win);

   factory = efl_add(EFL_UI_WIDGET_FACTORY_CLASS, win,
                     efl_ui_widget_factory_item_class_set(efl_added, EFL_UI_BUTTON_CLASS),
                     efl_ui_property_bind(efl_added, "style", "the_style"));
   item = _factory_item_make(factory, _styled_child_add(model, "anchor"));

   ck_assert_str_eq(efl_ui_widget_style_get(item), "anchor");
   efl_unref(item);
}
EFL_END_TEST

void efl_ui_test_caching_factory(TCase *tc)
{
   tcase_add_test(tc, efl_ui_test_caching_factory_del_before_pause);
   tcase_add_test(tc, efl_ui_test_caching_factory_building_on_reuse);
   tcase_add_test(tc, efl_ui_test_layout_factory_reuse_binds_once);
   tcase_add_test(tc, efl_ui_test_caching_factory_cached_item);
   tcase_add_test(tc, efl_ui_test_factory_style_resolves_items);
   tcase_add_test(tc, efl_ui_test_layout_factory_theme);
   tcase_add_test(tc, efl_ui_test_widget_factory_style);
}
