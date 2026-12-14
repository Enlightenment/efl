/* Stable-API consumer gate: Efl.h
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the header is seen the way an
 * application that never opted into the beta API sees it. See the README in this
 * directory.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl.h>

/* Not called. The only implementors of Efl.Gfx.Text_Class, Efl.Gfx.Size_Class
 * and Efl.Ui.Drag are Efl.Canvas.Layout and Efl.Canvas.Layout_Part, so what
 * can be checked here is that the interfaces are declared and link. That they
 * work is checked where the implementor is.
 */
static void
never_called(Eo *o)
{
   const char *font;
   Efl_Font_Size size;
   int minw, minh, maxw, maxh;
   double dx, dy;

   efl_gfx_text_class_set(o, "title", "Sans", 12);
   efl_gfx_text_class_get(o, "title", &font, &size);
   efl_gfx_text_class_del(o, "title");

   efl_gfx_size_class_set(o, "button", 10, 10, 100, 100);
   efl_gfx_size_class_get(o, "button", &minw, &minh, &maxw, &maxh);
   efl_gfx_size_class_del(o, "button");

   efl_ui_drag_value_set(o, 0.5, 0.5);
   efl_ui_drag_value_get(o, &dx, &dy);
   efl_ui_drag_size_set(o, 0.1, 0.1);
   (void) efl_ui_drag_dir_get(o);
   efl_ui_drag_step_move(o, 1.0, 0.0);
   efl_ui_drag_page_move(o, 1.0, 0.0);
}

/* Not called either: Efl.Gfx.Arrangement.content_padding. */
static void
pad(Eo *container)
{
   unsigned int horiz, vert;

   efl_gfx_arrangement_content_padding_set(container, 4, 4);
   efl_gfx_arrangement_content_padding_get(container, &horiz, &vert);
}

/* Efl.Cached.Item is an interface an application's own item class implements,
 * to tell a caching factory what it holds, so the check is that such a class
 * can be written with the beta API off. */
static unsigned int
_item_memory_size_get(const Eo *obj, void *pd)
{
   (void) obj;
   (void) pd;
   return 4096;
}

static Eina_Bool
_item_class_initializer(Efl_Class *klass)
{
   EFL_OPS_DEFINE(ops,
                  EFL_OBJECT_OP_FUNC(efl_cached_item_memory_size_get, _item_memory_size_get));

   return efl_class_functions_set(klass, &ops, NULL);
}

static const Efl_Class_Description _item_class_desc = {
   EO_VERSION,
   "Consumer_Cached_Item",
   EFL_CLASS_TYPE_REGULAR,
   0,
   _item_class_initializer,
   NULL,
   NULL
};

EFL_DEFINE_CLASS(consumer_cached_item_class_get, &_item_class_desc,
                 EFL_OBJECT_CLASS, EFL_CACHED_ITEM_INTERFACE, NULL);

int
main(void)
{
   /* Reference a stable symbol: the point is that efl_gfx_entity_interface_get is declared at
    * all in this view of the header. The value is not asserted, the class getters
    * are declared EWAPI (weak) and a weak undefined reference does not keep the
    * library in DT_NEEDED under --as-needed, so it may legitimately be NULL here.
    */
   const void * volatile sym = (const void *) efl_gfx_entity_interface_get;

   const void * volatile item = (const void *) consumer_cached_item_class_get;

   (void) sym;
   (void) item;
   (void) never_called;
   (void) pad;

   return 0;
}
