/* Public-header consumer gate: subclassing a widget from plain C.
 *
 * Overriding an @protected method means defining the owning class's PROTECTED
 * macro before including the header, which is by design. What is not by design
 * is needing macros for classes you do not touch: an unguarded declaration must
 * never reference a type that only exists inside somebody else's guard, or the
 * consumer has to switch on unrelated classes just to reach the header.
 *
 * This TU therefore defines exactly the two guards that match the two classes it
 * overrides methods of, and nothing else. If that stops being enough, a
 * protected-type leak has appeared. See the README in this directory.
 */
#define EFL_BETA_API_SUPPORT 1
#define EFL_UI_WIDGET_PROTECTED 1
#define EFL_UI_FOCUS_OBJECT_PROTECTED 1

#include <Efl_Ui.h>

typedef struct
{
   int dummy;
} Consumer_Widget_Data;

static const Efl_Class *consumer_widget_class_get(void);

#define CONSUMER_WIDGET_CLASS consumer_widget_class_get()

/* Efl.Ui.Widget.theme_apply: @protected, needs EFL_UI_WIDGET_PROTECTED */
static Eina_Error
_consumer_widget_theme_apply(Eo *obj, Consumer_Widget_Data *pd EINA_UNUSED)
{
   return efl_ui_widget_theme_apply(efl_super(obj, CONSUMER_WIDGET_CLASS));
}

/* Efl.Ui.Widget.widget_sub_object_add: @protected */
static Eina_Bool
_consumer_widget_sub_object_add(Eo *obj, Consumer_Widget_Data *pd EINA_UNUSED, Efl_Canvas_Object *sub)
{
   return efl_ui_widget_sub_object_add(efl_super(obj, CONSUMER_WIDGET_CLASS), sub);
}

/* Efl.Ui.Focus.Object.on_focus_update: @protected, needs
 * EFL_UI_FOCUS_OBJECT_PROTECTED
 */
static Eina_Bool
_consumer_widget_on_focus_update(Eo *obj, Consumer_Widget_Data *pd EINA_UNUSED)
{
   return efl_ui_focus_object_on_focus_update(efl_super(obj, CONSUMER_WIDGET_CLASS));
}

static Eina_Bool
_consumer_widget_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(efl_ui_widget_theme_apply, _consumer_widget_theme_apply),
      EFL_OBJECT_OP_FUNC(efl_ui_widget_sub_object_add, _consumer_widget_sub_object_add),
      EFL_OBJECT_OP_FUNC(efl_ui_focus_object_on_focus_update, _consumer_widget_on_focus_update),
   );

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description consumer_widget_class_desc = {
   EO_VERSION,
   "Consumer_Widget",
   EFL_CLASS_TYPE_REGULAR,
   sizeof(Consumer_Widget_Data),
   _consumer_widget_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(consumer_widget_class_get, &consumer_widget_class_desc,
                 EFL_UI_WIDGET_CLASS, NULL);

int
main(void)
{
   const void * volatile sym = (const void *) consumer_widget_class_get;

   (void) sym;

   return 0;
}
