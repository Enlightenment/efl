/* Public-header consumer gate: subclassing a widget from plain C.
 *
 * Overriding an @protected method means defining the owning class's PROTECTED
 * macro before including the header, which is by design. What is not by design
 * is needing macros for classes you do not touch: an unguarded declaration must
 * never reference a type that only exists inside somebody else's guard, or the
 * consumer has to switch on unrelated classes just to reach the header.
 *
 * This TU therefore defines exactly the guards that match the classes it overrides
 * methods of, and nothing else. If that stops being enough, a protected-type leak
 * has appeared. See the README in this directory.
 *
 * It is also built with the beta API off: a widget can be subclassed, and given
 * a focus manager of its own and accessible actions, with stable API only. That
 * it compiles here is the property worth keeping.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#define EFL_UI_WIDGET_PROTECTED 1
#define EFL_UI_FOCUS_OBJECT_PROTECTED 1
#define EFL_UI_WIDGET_FOCUS_MANAGER_PROTECTED 1
#define EFL_ACCESS_ACTION_PROTECTED 1
#define EFL_ACCESS_OBJECT_PROTECTED 1

#include <Efl_Ui.h>

typedef struct
{
   Eina_Bool checked;
   /* NULL terminated, so eina_carray_iterator_new() can walk it. */
   Efl_Access_Object *exposed[2];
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

/* Efl.Ui.Widget_Focus_Manager.focus_manager_create: @protected @pure_virtual.
 * A widget that manages focus for its children has to return a manager here, and
 * until the focus implementations were stable there was none it could name.
 */
static Efl_Ui_Focus_Manager *
_consumer_widget_focus_manager_create(Eo *obj, Consumer_Widget_Data *pd EINA_UNUSED,
                                      Efl_Ui_Focus_Object *root)
{
   return efl_add(EFL_UI_FOCUS_MANAGER_CALC_CLASS, obj,
                  efl_ui_focus_manager_root_set(efl_added, root));
}

/* Efl.Access.Action, implemented directly rather than through
 * Efl.Access.Widget.Action's static C table. This is the path an application
 * assembling its own widget has to take, and it is the reason the contract is
 * int and string only: a binding can implement every one of these.
 */
static int
_consumer_widget_action_count_get(const Eo *obj EINA_UNUSED, Consumer_Widget_Data *pd EINA_UNUSED)
{
   return 1;
}

static const char *
_consumer_widget_action_name_get(const Eo *obj EINA_UNUSED, Consumer_Widget_Data *pd EINA_UNUSED,
                                 int id)
{
   return (id == 0) ? "activate" : NULL;
}

static const char *
_consumer_widget_action_description_get(const Eo *obj EINA_UNUSED, Consumer_Widget_Data *pd EINA_UNUSED,
                                        int id)
{
   return (id == 0) ? "Activate this thing" : NULL;
}

static Eina_Bool
_consumer_widget_action_description_set(Eo *obj EINA_UNUSED, Consumer_Widget_Data *pd EINA_UNUSED,
                                        int id EINA_UNUSED, const char *description EINA_UNUSED)
{
   return EINA_FALSE;
}

/* Efl.Access.Object.state_set: @protected, needs EFL_ACCESS_OBJECT_PROTECTED.
 * A toggle reports whether it is checked, and says so when it changes. */
static Efl_Access_State_Set
_consumer_widget_state_set_get(const Eo *obj, Consumer_Widget_Data *pd)
{
   Efl_Access_State_Set states = efl_access_object_state_set_get(efl_super(obj, CONSUMER_WIDGET_CLASS));

   /* A state set is a bit set indexed by Efl_Access_State_Type; the STATE_TYPE_*
    * helpers that spell this are beta. */
   if (pd->checked) states |= (1ULL << EFL_ACCESS_STATE_TYPE_CHECKED);
   return states;
}

/* Efl.Access.Object.access_children: @protected. A container that exposes
 * something that is not one of its widget children to assistive technologies
 * hands back an iterator. The iterator owns nothing here, so the caller just
 * frees it; the objects it yields are borrowed. */
static Eina_Iterator *
_consumer_widget_access_children_get(const Eo *obj EINA_UNUSED, Consumer_Widget_Data *pd)
{
   if (!pd->exposed[0]) return NULL;
   return eina_carray_iterator_new((void **)pd->exposed);
}

static Eina_Bool
_consumer_widget_action_do(Eo *obj, Consumer_Widget_Data *pd, int id)
{
   if (id != 0) return EINA_FALSE;
   pd->checked = !pd->checked;
   efl_access_state_changed_signal_emit(obj, EFL_ACCESS_STATE_TYPE_CHECKED, pd->checked);
   efl_access_object_property_notify(obj, EFL_ACCESS_PROPERTY_NAME);
   return EINA_TRUE;
}

static char *
_consumer_widget_action_keybinding_get(Eo *obj EINA_UNUSED, Consumer_Widget_Data *pd EINA_UNUSED,
                                       int id EINA_UNUSED)
{
   return NULL;
}

static Eina_Bool
_consumer_widget_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
      EFL_OBJECT_OP_FUNC(efl_ui_widget_theme_apply, _consumer_widget_theme_apply),
      EFL_OBJECT_OP_FUNC(efl_ui_widget_sub_object_add, _consumer_widget_sub_object_add),
      EFL_OBJECT_OP_FUNC(efl_ui_focus_object_on_focus_update, _consumer_widget_on_focus_update),
      EFL_OBJECT_OP_FUNC(efl_ui_widget_focus_manager_create, _consumer_widget_focus_manager_create),
      EFL_OBJECT_OP_FUNC(efl_access_action_count_get, _consumer_widget_action_count_get),
      EFL_OBJECT_OP_FUNC(efl_access_action_name_get, _consumer_widget_action_name_get),
      EFL_OBJECT_OP_FUNC(efl_access_action_description_get, _consumer_widget_action_description_get),
      EFL_OBJECT_OP_FUNC(efl_access_action_description_set, _consumer_widget_action_description_set),
      EFL_OBJECT_OP_FUNC(efl_access_action_do, _consumer_widget_action_do),
      EFL_OBJECT_OP_FUNC(efl_access_action_keybinding_get, _consumer_widget_action_keybinding_get),
      EFL_OBJECT_OP_FUNC(efl_access_object_state_set_get, _consumer_widget_state_set_get),
      EFL_OBJECT_OP_FUNC(efl_access_object_access_children_get, _consumer_widget_access_children_get),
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
                 EFL_UI_WIDGET_CLASS, EFL_ACCESS_ACTION_MIXIN, NULL);

int
main(void)
{
   const void * volatile sym = (const void *) consumer_widget_class_get;

   (void) sym;

   return 0;
}
