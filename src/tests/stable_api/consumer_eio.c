/* Stable-API consumer gate: Efl.Io.Model, a directory as an Efl.Model.
 *
 * Compiled with EFL_BETA_API_SUPPORT undefined, so the headers are seen the way
 * an application that never opted into the beta API sees them. See the README
 * in this directory.
 *
 * Efl.Io.Model decides which entries become children while the directory is
 * read. What an application writes to say so is here, so that one of the
 * pieces going back to beta fails to build.
 */
#ifdef EFL_BETA_API_SUPPORT
# error "this consumer must be built with -UEFL_BETA_API_SUPPORT"
#endif

#include <Efl_Core.h>
#include <Eio.h>

/* The class getters are declared EWAPI, that is, weak, so their addresses are
 * collected rather than asserted -- see the README. What is being tested is
 * that each name is declared at all in this view of the headers.
 */
static const void * volatile classes[] = {
   (const void *) efl_io_model_class_get,
};

/* May run on a worker thread: it reads its arguments and nothing else. */
static Eina_Bool
keep_pictures(void *data EINA_UNUSED, const char *path EINA_UNUSED,
              const char *name, Efl_Io_Entry_Type type)
{
   return (type == EFL_IO_ENTRY_TYPE_DIRECTORY) || (name[0] != '_');
}

/* What is listed is said at construction, and only then. */
static Efl_Model *
list_pictures(Eo *parent, const char *path)
{
   Eina_Array *patterns = eina_array_new(2);
   Efl_Model *model;

   eina_array_push(patterns, "*.png");
   eina_array_push(patterns, "*.jpg");

   model = efl_add(EFL_IO_MODEL_CLASS, parent,
                   efl_io_model_path_set(efl_added, path),
                   efl_io_model_filter_patterns_set(efl_added, patterns),
                   efl_io_model_filter_content_set(efl_added, EFL_IO_LISTING_CONTENT_ALL),
                   efl_io_model_hidden_files_visible_set(efl_added, EINA_FALSE),
                   efl_io_model_children_filter_set(efl_added, NULL, keep_pictures, NULL));
   eina_array_free(patterns);

   return model;
}

static void
what_was_asked_for(Efl_Io_Model *model)
{
   const Eina_Array *patterns = efl_io_model_filter_patterns_get(model);
   Efl_Io_Listing_Content content = efl_io_model_filter_content_get(model);
   Eina_Bool hidden = efl_io_model_hidden_files_visible_get(model);
   const char *path = efl_io_model_path_get(model);

   (void) patterns;
   (void) content;
   (void) hidden;
   (void) path;
}

int
main(void)
{
   (void) classes;
   (void) list_pictures;
   (void) what_was_asked_for;

   return 0;
}
