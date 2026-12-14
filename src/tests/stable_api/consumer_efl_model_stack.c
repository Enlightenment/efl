/* Stable-API consumer gate: the models an application composes to feed a view.
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined. Efl.Model, the factories and the
 * views were stable already; this one holds the models in between, which were
 * beta: the boolean, filter, select and state models, the size models,
 * the model provider, the image factory and the computed properties of a view
 * model.
 *
 * Nothing here runs. Naming a whole chain, from a source to what a view binds
 * to, is the point.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Ui.h>

static const void * volatile classes[] = {
   (const void *) efl_boolean_model_class_get,
   (const void *) efl_filter_model_class_get,
   (const void *) efl_model_provider_class_get,
   (const void *) efl_ui_select_model_class_get,
   (const void *) efl_ui_state_model_class_get,
   (const void *) efl_ui_size_model_class_get,
   (const void *) efl_ui_exact_model_class_get,
   (const void *) efl_ui_average_model_class_get,
   (const void *) efl_ui_homogeneous_model_class_get,
   (const void *) efl_ui_image_factory_class_get,
};

static Eina_Future *
keep_everything(void *data EINA_UNUSED, Efl_Filter_Model *parent, Efl_Model *child EINA_UNUSED)
{
   return efl_loop_future_resolved(parent, eina_value_bool_init(EINA_TRUE));
}

/* A property computed for the view, from the model's own. */
static Eina_Value *
full_name_get(void *data EINA_UNUSED, const Efl_Ui_View_Model *mv EINA_UNUSED,
              Eina_Stringshare *property EINA_UNUSED)
{
   return eina_value_error_new(EAGAIN);
}

static void
add_a_computed_property(Efl_Ui_View_Model *mv)
{
   static const char *from[] = { "first", "last", NULL };

   efl_ui_view_model_property_logic_add(mv, "full_name",
                                        NULL, full_name_get, NULL,
                                        NULL, NULL, NULL,
                                        EINA_C_ARRAY_ITERATOR_NEW(from));
   efl_ui_view_model_property_logic_del(mv, "full_name");
}

/* A source, kept to what passes a test, with selection and states stored
 * beside it, and the sizes the view will ask for. */
static Eo *
stack_a_model(Eo *parent, Eo *source)
{
   Eo *model, *states, *selection;

   model = efl_add(EFL_FILTER_MODEL_CLASS, parent,
                   efl_ui_view_model_set(efl_added, source),
                   efl_filter_model_filter_set(efl_added, NULL, keep_everything, NULL));
   states = efl_add(EFL_UI_STATE_MODEL_CLASS, parent,
                    efl_ui_view_model_set(efl_added, model));
   selection = efl_add(EFL_UI_SELECT_MODEL_CLASS, parent,
                       efl_ui_view_model_set(efl_added, states));
   efl_ui_multi_selectable_select_mode_set(selection, EFL_UI_SELECT_MODE_SINGLE);
   efl_ui_selectable_allow_manual_deselection_set(selection, EINA_FALSE);

   return efl_add(EFL_UI_HOMOGENEOUS_MODEL_CLASS, parent,
                  efl_ui_view_model_set(efl_added, selection));
}

/* What an item of the view reads and writes about itself. */
static void
mark_a_child(Efl_Model *child)
{
   Eina_Value yes = eina_value_bool_init(EINA_TRUE);

   efl_model_property_set(child, "disabled", &yes);
   efl_model_property_set(child, "marked", &yes);
   eina_value_flush(&yes);
}

static void
give_every_view_the_model(Eo *window, Efl_Model *model)
{
   Eo *provider = efl_add(EFL_MODEL_PROVIDER_CLASS, window,
                          efl_ui_view_model_set(efl_added, model));
   Eo *images = efl_add(EFL_UI_IMAGE_FACTORY_CLASS, window);

   efl_provider_register(window, EFL_MODEL_INTERFACE, provider);
   efl_ui_property_bind(images, "icon", "icon");
   efl_ui_property_bind(images, "icon", NULL);
}

int
main(void)
{
   (void) classes;
   (void) add_a_computed_property;
   (void) stack_a_model;
   (void) mark_a_child;
   (void) give_every_view_the_model;

   return 0;
}
