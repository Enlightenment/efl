//Compile with:
// gcc -o emodel_test_file emodel_test_file.c `pkg-config --cflags --libs emodel`
#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#ifdef _WIN32
# include <evil_private.h> /* rename */
#endif

#include <Eo.h>
#include <Eio.h>
#include <Ecore.h>
#include <Efl.h>
#include <stdio.h>
#include <unistd.h>
#include <fcntl.h>
#include <Ecore_File.h>
#include <Efreet.h>

#include "eio_suite.h"
#define EFL_MODEL_TEST_FILENAME_PATH "/tmp"
#define EFL_MODEL_MAX_TEST_CHILDS 16

struct reqs_t {
   /* property change */
   int changed_is_dir;
   int changed_is_lnk;
   int changed_size;
   int changed_mtime;

   /* properties list */
   int proplist_filename;
   int proplist_path;
   int proplist_mtime;
   int proplist_is_dir;
   int proplist_is_lnk;
   int proplist_size;

   /* misc tests for data or propeties */
   int properties;
   int children;
   int child_add;
   int child_del;

   /* load status */
  int properties_loaded;
};

static struct reqs_t reqs;
static Ecore_Event_Handler *handler;

static Eina_Bool
exit_func(void *data EINA_UNUSED, int ev_type EINA_UNUSED, void *ev)
{
   Ecore_Event_Signal_Exit *e;

   e = (Ecore_Event_Signal_Exit *)ev;
   if (e->interrupt)      fprintf(stdout, "Exit: interrupt\n");
   else if (e->quit)      fprintf(stdout, "Exit: quit\n");
   else if (e->terminate) fprintf(stdout, "Exit: terminate\n");
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

static Eina_Value
promise_then_accessor(void *data EINA_UNUSED,
                      const Eina_Value v,
                      const Eina_Future *dead_future EINA_UNUSED)
{
  Eo *child = NULL;
  unsigned int i, len;

  fail_if(eina_value_type_get(&v) != EINA_VALUE_TYPE_ARRAY);

  EINA_VALUE_ARRAY_FOREACH(&v, len, i, child)
    ;

  ecore_main_loop_quit();

  return EINA_VALUE_EMPTY;
}

static Eina_Value
listing(void *data,
        const Eina_Value v EINA_UNUSED,
        const Eina_Future *dead_future EINA_UNUSED)
{
   Eina_Future *future;
   Efl_Model *filemodel = data;
   static unsigned int it = 0;

   if (it++ >= 3)
     {
        fprintf(stderr, "Failed to list any files after 3 attemps.\n");
        ecore_main_loop_quit();
        return eina_value_error_init(ECANCELED);
     }

   if (efl_model_children_count_get(filemodel) == 0)
     {
        future = efl_loop_job(efl_provider_find(filemodel, EFL_LOOP_CLASS));
        future = eina_future_then(future, listing, filemodel, NULL);
     }
   else
     {
        future = efl_model_children_slice_get(filemodel, 0, efl_model_children_count_get(filemodel));
        future = eina_future_then(future, &promise_then_accessor, NULL, NULL);
     }

   return eina_future_as_value(future);
}

static Eina_Future *listingf = NULL;

static Eina_Value
clearup(void *data EINA_UNUSED,
        const Eina_Value v,
        const Eina_Future *dead_future EINA_UNUSED)
{
   listingf = NULL;

   return v;
}

static void
setup_waiter(Efl_Model *model)
{
   Efl_Loop *loop = efl_provider_find(model, EFL_LOOP_CLASS);

   if (listingf) return ;
   listingf = efl_loop_job(loop);
   listingf = eina_future_then(listingf, listing, model, NULL);
   listingf = eina_future_then(listingf, clearup, NULL, NULL);
}

static void
_property_changed(void *data EINA_UNUSED, const Efl_Event *event)
{
   // Wait and check is_dir
   Efl_Model_Property_Event *ev = event->info;
   Efl_Model *filemodel = event->object;
   const char *property;
   Eina_Array_Iterator iterator;
   unsigned int i;

   EINA_ARRAY_ITER_NEXT(ev->changed_properties, i, property, iterator)
     if (!strcmp(property, "is_dir"))
       {
          if (efl_model_children_count_get(filemodel) > 0)
            setup_waiter(filemodel);
       }
}

static void
_children_changed(void *data EINA_UNUSED, const Efl_Event *event)
{
   // Wait for a child being added to setup a job to list the directory
   Efl_Model *filemodel = event->object;

   if (efl_model_children_count_get(filemodel) > 0)
     setup_waiter(filemodel);
}

EFL_CALLBACKS_ARRAY_DEFINE(model,
                           { EFL_MODEL_EVENT_PROPERTIES_CHANGED, _property_changed },
                           { EFL_MODEL_EVENT_CHILDREN_CHANGED, _children_changed })

EFL_START_TEST(efl_io_model_test_test_file)
{
   Eo *filemodel = NULL;
   Eina_Value *result;
   char *str;

   memset(&reqs, 0, sizeof(struct reqs_t));

   filemodel = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                       efl_io_model_path_set(efl_added, EFL_MODEL_TEST_FILENAME_PATH));
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-extra-args"
   fail_if(!filemodel, "ERROR: Cannot init model!\n");
#pragma GCC diagnostic pop

   handler = ecore_event_handler_add(ECORE_EVENT_SIGNAL_EXIT, exit_func, NULL);

   result = efl_model_property_get(filemodel, "filename");
   fail_if(!result);
   str = eina_value_to_string(result);
   fail_if(!str);
   free(str);
   eina_value_free(result);

   result = efl_model_property_get(filemodel, "size");
   fail_if(!result);
   eina_value_free(result);

   result = efl_model_property_get(filemodel, "mtime");
   fail_if(!result);
   eina_value_free(result);

   efl_event_callback_array_add(filemodel, model(), NULL);

   ecore_main_loop_begin();

   efl_del(filemodel);
}
EFL_END_TEST

EFL_START_TEST(efl_io_model_test_del)
{
   Eo *model;
   int i;

   DISABLE_ABORT_ON_CRITICAL_START;
   for (i = 0; i < 10; i++)
     {
        model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                        efl_io_model_path_set(efl_added, EFL_MODEL_TEST_FILENAME_PATH));
        efl_del(model);
     }
   DISABLE_ABORT_ON_CRITICAL_END;
}
EFL_END_TEST

static Eina_Value
_model_moved_cb(void *data, const Eina_Value v, const Eina_Future *dead EINA_UNUSED)
{
   char **moved_to = data;
   const char *path;

   if ((eina_value_type_get(&v) == EINA_VALUE_TYPE_STRING) &&
       eina_value_string_get(&v, &path))
     *moved_to = strdup(path);
   ecore_main_loop_quit();
   return v;
}

/* Setting "path" on a model of an existing file moves the file there. */
EFL_START_TEST(efl_io_model_test_path_set_moves)
{
   Eina_Tmpstr *dir;
   Eina_Value *value;
   char *moved_to = NULL;
   char src[PATH_MAX], dst[PATH_MAX];
   Eo *model;
   int fd;

   fail_if(!eina_file_mkdtemp("eio_model_move_XXXXXX", &dir));
   snprintf(src, sizeof(src), "%s/src", dir);
   snprintf(dst, sizeof(dst), "%s/dst", dir);
   fd = open(src, O_CREAT | O_WRONLY, 0600);
   fail_if(fd < 0);
   close(fd);

   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, src));
   value = eina_value_string_new(dst);
   eina_future_then(efl_model_property_set(model, "path", value),
                    _model_moved_cb, &moved_to);
   eina_value_free(value);
   ecore_main_loop_begin();

   ck_assert_str_eq(moved_to, dst);
   ck_assert(ecore_file_exists(dst));
   ck_assert(!ecore_file_exists(src));

   free(moved_to);
   efl_del(model);
   unlink(src);
   unlink(dst);
   rmdir(dir);
   eina_tmpstr_del(dir);
}
EFL_END_TEST

/* efreet_private.h is not reachable from here; this is what efreet calls when
 * efreetd says the mime cache changed */
EAPI extern void (*_efreet_mime_update_func) (void);

#define MIME_REMAP_TYPE "application/x-eio-remap"

/* A mime cache in efreet's format that maps the "txt" extension to
 * MIME_REMAP_TYPE, followed by pad zero bytes. */
static void
_mime_cache_write(const char *path, size_t pad)
{
   static const char strings[] = MIME_REMAP_TYPE "\0" "txt";
   unsigned int str_start = 16 + (6 * sizeof(unsigned int));
   unsigned int header[6] = {
      1, str_start,
      1, str_start + sizeof(MIME_REMAP_TYPE), str_start,
      0
   };
   char tmp[PATH_MAX + 8];
   FILE *f;
   size_t i;

   snprintf(tmp, sizeof(tmp), "%s.new", path);
   f = fopen(tmp, "wb");
   ck_assert_ptr_ne(f, NULL);
   ck_assert_int_eq(fwrite("EfrEeT-MiMeS-001", 16, 1, f), 1);
   ck_assert_int_eq(fwrite(header, sizeof(header), 1, f), 1);
   ck_assert_int_eq(fwrite(strings, sizeof(strings), 1, f), 1);
   for (i = 0; i < pad; i++)
     fputc(0, f);
   fclose(f);
   ck_assert_int_eq(rename(tmp, path), 0);
}

static void
_mime_type_changed(void *data, const Efl_Event *event)
{
   Efl_Model_Property_Event *ev = event->info;
   Eina_Bool *changed = data;
   Eina_Iterator *it;
   const char *property;

   it = eina_array_iterator_new(ev->changed_properties);
   EINA_ITERATOR_FOREACH(it, property)
     {
        if (!strcmp(property, "mime_type"))
          {
             *changed = EINA_TRUE;
             ecore_main_loop_quit();
          }
     }
   eina_iterator_free(it);
}

static Eina_Bool
_mime_type_timeout(void *data EINA_UNUSED)
{
   ecore_main_loop_quit();
   return ECORE_CALLBACK_CANCEL;
}

/* The model keeps the type it reported: a new cache from efreetd remaps the
 * file, and the type must not point into the old map. The cache is written
 * in a private XDG_CACHE_HOME, away from the one of the user and of the
 * tests running meanwhile. */
EFL_START_TEST(efl_io_model_test_mime_remap)
{
   Eina_Bool changed = EINA_FALSE;
   Eina_Tmpstr *cache_home;
   Eina_Tmpstr *file_path;
   char *saved_cache_home;
   char cache[PATH_MAX];
   Ecore_Timer *timer;
   Eina_Value *result;
   Eo *model;
   char *type;
   int fd;

   fail_if(!eina_file_mkdtemp("eio_model_cache_XXXXXX", &cache_home));
   saved_cache_home = getenv("XDG_CACHE_HOME");
   if (saved_cache_home) saved_cache_home = strdup(saved_cache_home);
   ck_assert_int_eq(eio_shutdown(), 0);
   setenv("XDG_CACHE_HOME", cache_home, 1);
   ck_assert_int_eq(eio_init(), 1);

   snprintf(cache, sizeof(cache), "%s/efreet", efreet_cache_home_get());
   ck_assert(ecore_file_mkpath(cache));
   snprintf(cache, sizeof(cache), "%s/efreet/mime_cache_%s.%s.dat",
            efreet_cache_home_get(), efreet_hostname_get(),
#ifdef WORDS_BIGENDIAN
            "be"
#else
            "le"
#endif
           );
   _mime_cache_write(cache, 0);
   _efreet_mime_update_func();

   fd = eina_file_mkstemp("eio_model_mime_XXXXXX.txt", &file_path);
   fail_if(fd < 0);
   close(fd);
   model = efl_add(EFL_IO_MODEL_CLASS, efl_main_loop_get(),
                   efl_io_model_path_set(efl_added, file_path));
   efl_event_callback_add(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _mime_type_changed, &changed);
   result = efl_model_property_get(model, "mime_type");
   eina_value_free(result);
   timer = ecore_timer_add(10.0, _mime_type_timeout, NULL);
   ecore_main_loop_begin();
   ecore_timer_del(timer);
   ck_assert(changed);
   efl_event_callback_del(model, EFL_MODEL_EVENT_PROPERTIES_CHANGED,
                          _mime_type_changed, &changed);

   /* padded, so that the new map cannot land where the old one was */
   _mime_cache_write(cache, 1 << 20);
   _efreet_mime_update_func();

   result = efl_model_property_get(model, "mime_type");
   type = eina_value_to_string(result);
   ck_assert_str_eq(type, MIME_REMAP_TYPE);
   free(type);
   eina_value_free(result);

   efl_del(model);
   unlink(file_path);
   eina_tmpstr_del(file_path);

   ck_assert_int_eq(eio_shutdown(), 0);
   if (saved_cache_home) setenv("XDG_CACHE_HOME", saved_cache_home, 1);
   else unsetenv("XDG_CACHE_HOME");
   free(saved_cache_home);
   ck_assert_int_eq(eio_init(), 1);
   ck_assert(ecore_file_recursive_rm(cache_home));
   eina_tmpstr_del(cache_home);
}
EFL_END_TEST

void
efl_io_model_test_file(TCase *tc)
{
    tcase_add_test(tc, efl_io_model_test_test_file);
    tcase_add_test(tc, efl_io_model_test_del);
    tcase_add_test(tc, efl_io_model_test_path_set_moves);
    tcase_add_test(tc, efl_io_model_test_mime_remap);
}
