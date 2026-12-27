#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <stdint.h>
#include <libgen.h>
#include <fnmatch.h>

#include <Efl.h>
#include <Eina.h>
#include <Ecore.h>
#include <Ecore_File.h>
#include <Eo.h>
#include <Efreet_Mime.h>

#include "Eio.h"

#include "ecore_internal.h"
#include "eio_private.h"
#include "Efl_Internal.h"
#include "efl_io_model_private.h"

#define MY_CLASS EFL_IO_MODEL_CLASS
#define MY_CLASS_NAME "Efl_Io_Model"

static Eina_Bool _efl_io_model_filter_accept(Efl_Io_Model_Filter *filter, const char *path,
                                             const char *name, Efl_Io_Entry_Type type);
static Efl_Io_Entry_Type _efl_io_model_entry_type(Eina_File_Type type);

static void _efl_io_model_info_free(Efl_Io_Model_Info *info, Eina_Bool model);
static void _efl_io_model_efl_model_monitor_add(const Eo *obj, Efl_Io_Model_Data *priv);

EINA_VALUE_STRUCT_DESC_DEFINE(_eina_file_direct_info_desc,
                              NULL,
                              sizeof (Efl_Io_Model_Info),
                              EINA_VALUE_STRUCT_MEMBER(EINA_VALUE_TYPE_ULONG, Efl_Io_Model_Info, path_length),
                              EINA_VALUE_STRUCT_MEMBER(EINA_VALUE_TYPE_ULONG, Efl_Io_Model_Info, name_length),
                              EINA_VALUE_STRUCT_MEMBER(EINA_VALUE_TYPE_ULONG, Efl_Io_Model_Info, name_start),
                              EINA_VALUE_STRUCT_MEMBER(EINA_VALUE_TYPE_UINT, Efl_Io_Model_Info, type),
                              EINA_VALUE_STRUCT_MEMBER(EINA_VALUE_TYPE_STRINGSHARE, Efl_Io_Model_Info, path));
/* Everyone reading a filter holds a reference to it: the model it was set
   on, each of that model's children, and each listing in flight. The last
   one out frees it, which is also when the caller's own data is handed back
   to the caller -- never while a worker might still be inside its
   callback. */
static Efl_Io_Model_Filter *
_efl_io_model_filter_new(void)
{
   Efl_Io_Model_Filter *filter = calloc(1, sizeof (Efl_Io_Model_Filter));

   if (!filter) return NULL;

   filter->ref = 1;
   /* Listing everything is the default; the filters narrow it. */
   filter->hidden_visible = EINA_TRUE;
   filter->content = EFL_IO_LISTING_CONTENT_ALL;

   return filter;
}

static Efl_Io_Model_Filter *
_efl_io_model_filter_ref(Efl_Io_Model_Filter *filter)
{
   if (filter) filter->ref++;
   return filter;
}

/* A model has a filter once something says what it lists. A child is given
   its parent's before anyone else can see it, so it never makes one. */
static Efl_Io_Model_Filter *
_efl_io_model_filter_writable(Efl_Io_Model_Data *pd)
{
   if (!pd->filter) pd->filter = _efl_io_model_filter_new();
   return pd->filter;
}

/* Shaped as an Eina_Free_Cb so that it can be the thread-local free callback
   of a listing: ecore calls it from the loop once the worker is out. */
static void
_efl_io_model_filter_unref(void *data)
{
   Efl_Io_Model_Filter *filter = data;

   if (!filter) return;
   if (--filter->ref > 0) return;

   if (filter->patterns)
     {
        Eina_Stringshare *pattern;

        while (eina_array_count(filter->patterns))
          {
             pattern = eina_array_pop(filter->patterns);
             eina_stringshare_del(pattern);
          }
        eina_array_free(filter->patterns);
     }

   if (filter->free) filter->free(filter->data);

   free(filter);
}

/**
 *  Callbacks
 *  Property
 */
static void
_eio_move_done_cb(void *data, Eio_File *handler)
{
   Efl_Io_Model_Data *pd = ecore_thread_local_data_find(handler->thread, ".pd");
   Eina_Promise *p = data;

   // FIXME: generate events

   eina_promise_resolve(p, eina_value_string_init(pd->path));
   pd->request.move = NULL;
}

static void
_eio_file_error_cb(void *data, Eio_File *handler, int error)
{
   Efl_Io_Model_Data *pd = ecore_thread_local_data_find(handler->thread, ".pd");
   Eina_Promise *p = data;

   eina_promise_reject(p, error);
   pd->request.move = NULL;
}


static void
_efl_io_model_count_announce(Eo *obj, Efl_Io_Model_Data *pd)
{
   pd->count_announced = EINA_TRUE;
   efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED, NULL);
}

/* Whether an entry is one the listing already has.
 *
 * Asked once per entry read from the directory, because the monitor is
 * turned on before the walk finishes and the two can report the same file.
 * Walking the list to answer it costs a string comparison against everything
 * gathered so far, which over a whole directory is quadratic: fifty thousand
 * files came to more than a billion comparisons, and took half a minute of
 * the time spent reading the directory.
 *
 * The same paths, in a hash beside the list. The list stays the order, which
 * is what everything else here works on.
 *
 * Only while the listing is being built, which is the only time the question
 * is asked often enough to matter. Afterwards the index is dropped -- it is a
 * hundred bytes an entry, five megabytes of the twenty-one a fifty-thousand
 * entry listing costs -- and the question is only asked again when the
 * monitor reports a new file, one at a time. That is answered by the walk
 * over the children in _model_child_new, which is there
 * regardless and is the check that actually decides; this one is an early
 * out.
 *
 * Keyed on the stringshare's pointer, so what is passed in has to be one. */
static Eina_Bool
_already_added(Efl_Io_Model_Data *pd, const char *path)
{
   if (!pd->by_path) return EINA_FALSE;
   return !!eina_hash_find(pd->by_path, path);
}

static void
_added_index_drop(Efl_Io_Model_Data *pd)
{
   if (!pd->by_path) return;
   eina_hash_free(pd->by_path);
   pd->by_path = NULL;
}

static void
_added_remember(Efl_Io_Model_Data *pd, Efl_Io_Model_Info *mi)
{
   if (!pd->by_path)
     {
        pd->by_path = eina_hash_stringshared_new(NULL);
        if (!pd->by_path) return;
     }
   eina_hash_add(pd->by_path, mi->path, mi);
}

static void
_added_forget(Efl_Io_Model_Data *pd, Efl_Io_Model_Info *mi)
{
   if (!pd->by_path) return;
   eina_hash_del(pd->by_path, mi->path, mi);
}

static void
_efl_io_model_monitored_free(Efl_Io_Model_Monitored *monitored)
{
   eina_stringshare_del(monitored->path);
   free(monitored);
}

static void
_efl_io_model_monitored_clear(Efl_Io_Model_Data *pd)
{
   Efl_Io_Model_Monitored *monitored;

   eina_hash_free(pd->monitored_added);
   pd->monitored_added = NULL;
   EINA_LIST_FREE(pd->monitored, monitored)
     {
        _efl_io_model_monitored_free(monitored);
     }
}

static void _efl_io_model_monitored_apply(Eo *obj, Efl_Io_Model_Data *pd);
static Eina_List *_efl_io_model_entries_add(Efl_Io_Model_Data *pd, Eina_List *added);
static void _efl_io_model_sort_later(Eo *obj, Efl_Io_Model_Data *pd);

static Eina_Value
_efl_io_model_monitored_job(Eo *obj, void *data EINA_UNUSED, const Eina_Value v)
{
   _efl_io_model_monitored_apply(obj, efl_data_scope_get(obj, EFL_IO_MODEL_CLASS));
   return v;
}

/* The monitor reports one file per event: what it reports in one iteration of
 * the main loop is applied together, to be told of as one batch. */
static void
_efl_io_model_monitored_queue(Eo *obj, Efl_Io_Model_Data *pd, const char *path,
                              Eina_File_Type type, Eina_Bool removed)
{
   Efl_Io_Model_Monitored *monitored;
   Eina_List *pending = NULL;

   monitored = calloc(1, sizeof (Efl_Io_Model_Monitored));
   if (!monitored) return;

   monitored->path = eina_stringshare_add(path);
   monitored->type = type;
   monitored->removed = removed;

   if (pd->monitored_added)
     pending = eina_hash_find(pd->monitored_added, monitored->path);
   // Reported twice before being applied
   if (pending && !removed)
     {
        _efl_io_model_monitored_free(monitored);
        return;
     }

   if (!pd->monitored)
     efl_future_then(obj, efl_loop_job(efl_loop_get(obj)),
                     .success = _efl_io_model_monitored_job);

   if (!pd->monitored_added) pd->monitored_added = eina_hash_stringshared_new(NULL);

   /* Gone before anybody heard of it: the creation is forgotten. The removal
      stays, as the listing may have found the entry on its own. */
   if (pending)
     {
        eina_hash_del_by_key(pd->monitored_added, monitored->path);
        _efl_io_model_monitored_free(eina_list_data_get(pending));
        pd->monitored = eina_list_remove_list(pd->monitored, pending);
     }

   pd->monitored = eina_list_append(pd->monitored, monitored);
   if (!removed)
     eina_hash_set(pd->monitored_added, monitored->path, eina_list_last(pd->monitored));
}

/**
 *  Callbacks
 *  Ecore Events
 */
static Eina_Bool
_efl_model_evt_added_ecore_cb(void *data, int type, void *event)
{
   Eio_Monitor_Event *ev = event;
   Efl_Io_Model *obj = data;
   Efl_Io_Model_Data *pd;
   char *path;

   pd = efl_data_scope_get(obj, EFL_IO_MODEL_CLASS);
   EINA_SAFETY_ON_NULL_RETURN_VAL(pd, EINA_TRUE);

   if (type != EIO_MONITOR_DIRECTORY_CREATED && type != EIO_MONITOR_FILE_CREATED)
     return EINA_TRUE;

   if (ev->monitor != pd->monitor) return EINA_TRUE;

   path = ecore_file_dir_get(ev->filename);
   if (eina_streq(pd->path, path))
     /* The event already says which of the two it is -- that is the
        difference between the two monitor types this function accepts -- so
        there is no need to guess, and no stat() to avoid guessing with. */
     _efl_io_model_monitored_queue(obj, pd, ev->filename,
                                   (type == EIO_MONITOR_DIRECTORY_CREATED) ?
                                   EINA_FILE_DIR : EINA_FILE_REG,
                                   EINA_FALSE);
   free(path);

   return EINA_TRUE;
}

// The entry for what the monitor saw appear, unless it is not one to list
static Efl_Io_Model_Info *
_model_child_new(Efl_Io_Model_Data *pd, Eina_Stringshare *path, Eina_File_Type type)
{
   Efl_Io_Model_Info *mi;
   Eina_List *l;

   if (_already_added(pd, path)) return NULL;

   EINA_LIST_FOREACH(pd->files, l, mi)
     {
        if (mi->path == path) return NULL;
     }

   mi = calloc(1, sizeof (Efl_Io_Model_Info));
   if (!mi) return NULL;

   mi->path_length = eina_stringshare_strlen(path);
   mi->path = eina_stringshare_ref(path);
   mi->name_start = eina_stringshare_strlen(pd->path) + 1;
   mi->name_length = mi->path_length - mi->name_start;
   mi->type = type;
   mi->parent_ref = EINA_FALSE;
   mi->child_ref = EINA_TRUE;

   /* Something that appeared after the listing goes through the same
      decision, on the main loop rather than in the worker thread. Knowing the
      type here is what makes a newly created directory behave like one: kept
      by directories_only, exempt from the glob, refused by files_only. */
   if (!_efl_io_model_filter_accept(pd->filter, mi->path, mi->path + mi->name_start,
                                    _efl_io_model_entry_type(mi->type)))
     {
        eina_stringshare_replace(&mi->path, NULL);
        free(mi);
        return NULL;
     }

   return mi;
}

/* The child model for one entry of the listing, made if it has not been asked
 * for before.
 *
 * The entry points weakly at the child so that asking again hands out the same
 * one, and so that the entry stops pointing at it when it goes. The weak
 * reference is added here with the object rather than on every slice: the
 * extra ones a repeated slice would add are not taken away when the child is
 * invalidated, and each of them writes into the entry long after it has been
 * freed.
 *
 * The reference that comes back belongs to the caller. */
static Eo *
_efl_io_model_child_build(Eo *obj, Efl_Io_Model_Data *pd, Eina_List *ls)
{
   Efl_Io_Model_Info *info = eina_list_data_get(ls);
   Efl_Io_Model_Data *child_data = NULL;

   info->parent_ref = EINA_TRUE;

   if (info->object) return efl_ref(info->object);

   // Little trick here, setting internal data before finalize
   info->object = efl_add_ref(EFL_IO_MODEL_CLASS, obj,
                              efl_loop_model_volatile_make(efl_added),
                              child_data = efl_data_scope_get(efl_added, EFL_IO_MODEL_CLASS),
                              child_data->info = info,
                              child_data->path = eina_stringshare_ref(info->path),
                              child_data->parent = ls,
                              /* The same filter, not a copy of it: a child
                                 lists its directory the way its parent
                                 listed the one above, and shares the
                                 patterns rather than allocating an array
                                 and a set of stringshare refs per entry. */
                              child_data->filter = _efl_io_model_filter_ref(pd->filter));

   efl_wref_add(info->object, &info->object);

   return info->object;
}

static void
_model_child_remove(Efl_Io_Model *obj, Efl_Io_Model_Data *pd, Eina_Stringshare *path)
{
   Efl_Io_Model_Info *mi;
   Eina_List *l;
   Efl_Model_Children_Event cevt = { 0 };
   unsigned int i = 0;

   // FIXME: Linear search is pretty slow
   EINA_LIST_FOREACH(pd->files, l, mi)
     {
        if (mi->path == path)
          break ;
        ++i;
     }

   if (i >= eina_list_count(pd->files))
     return;

   cevt.index = i;
   /* The child goes with the event, made now if nothing had asked for it yet.
      The index cannot stand in for it: by the time anybody is told, the entry
      is out of the list and that index is somebody else's. This is the last
      moment the removed child can be handed to anyone, so hand it over. */
   cevt.child = _efl_io_model_child_build(obj, pd, l);

   /* Out of the list before anybody is told about it.
    *
    * Being told is when a view asks for a slice -- a collection view flushes
    * its pending batch from inside the callback -- and a slice served off a
    * list that still holds the entry, against a count that no longer does,
    * walks past the end of it. Announcing a removal that has already happened
    * is the only order in which the model is consistent while it speaks. */
   pd->files = eina_list_remove_list(pd->files, l);
   _added_forget(pd, mi);

   _efl_model_children_changes_splice(&pd->changes, cevt.index, 1, 0);
   efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILD_REMOVED, &cevt);

   efl_unref(cevt.child);

   // This will only trigger the data destruction if no object is referencing them.
   _efl_io_model_info_free(mi, EINA_FALSE);
}

// Tells of the changes made to the listing since it had that many entries
static void
_efl_io_model_changes_announce(Eo *obj, Efl_Io_Model_Data *pd, unsigned int before)
{
   _efl_model_children_changes_raise(&pd->changes, obj);
   if (eina_list_count(pd->files) != before)
     _efl_io_model_count_announce(obj, pd);
}

static void
_efl_io_model_monitored_apply(Eo *obj, Efl_Io_Model_Data *pd)
{
   Efl_Io_Model_Monitored *monitored;
   Efl_Io_Model_Info *mi;
   Eina_List *queued = pd->monitored, *added = NULL;
   unsigned int before = eina_list_count(pd->files);

   // What is reported from now on goes in the next batch
   pd->monitored = NULL;
   eina_hash_free(pd->monitored_added);
   pd->monitored_added = NULL;

   efl_ref(obj);
   // A sort asked for by a listener comes once all is in
   pd->applying = EINA_TRUE;
   EINA_LIST_FREE(queued, monitored)
     {
        if (efl_invalidated_get(obj) || efl_invalidating_get(obj))
          {
             // nothing left to keep up to date
          }
        else if (monitored->removed)
          {
             _model_child_remove(obj, pd, monitored->path);
          }
        else
          {
             mi = _model_child_new(pd, monitored->path, monitored->type);
             if (mi) added = eina_list_append(added, mi);
          }
        _efl_io_model_monitored_free(monitored);
     }

   added = _efl_io_model_entries_add(pd, added);
   EINA_LIST_FREE(added, mi)
     {
        Efl_Model_Children_Event cevt = { .index = mi->position };

        if (efl_invalidated_get(obj) || efl_invalidating_get(obj)) continue;
        efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILD_ADDED, &cevt);
     }
   pd->applying = EINA_FALSE;

   _efl_io_model_changes_announce(obj, pd, before);
   // Appended out of order: the reorder follows
   if (pd->sort_dirty) _efl_io_model_sort_later(obj, pd);
   efl_unref(obj);
}

static Eina_Bool
_efl_model_evt_deleted_ecore_cb(void *data, int type, void *event)
{
   Eio_Monitor_Event *ev = event;
   Efl_Io_Model *obj = data;
   Efl_Io_Model_Data *pd;

   pd = efl_data_scope_get(obj, EFL_IO_MODEL_CLASS);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(pd, EINA_TRUE);

   if (type != EIO_MONITOR_DIRECTORY_DELETED && type != EIO_MONITOR_FILE_DELETED)
     return EINA_TRUE;

   if (ev->monitor != pd->monitor) return EINA_TRUE;

   _efl_io_model_monitored_queue(obj, pd, ev->filename, EINA_FILE_UNKNOWN, EINA_TRUE);

   return EINA_TRUE;
}

/**
 *  Callbacks
 *  Child Del
 */
static void
_eio_del_cleanup(Efl_Io_Model *obj)
{
   Efl_Io_Model_Data *pd = efl_data_scope_get(obj, EFL_IO_MODEL_CLASS);

   pd->request.del = NULL;
   efl_unref(obj);
}

static void
_eio_done_unlink_cb(void *data, Eio_File *handler EINA_UNUSED)
{
   Efl_Io_Model *child = data, *parent;
   Efl_Io_Model_Data *child_pd, *pd;
   unsigned int before;

   parent = efl_parent_get(child);
   EINA_SAFETY_ON_NULL_RETURN(parent);
   child_pd = efl_data_scope_get(child, MY_CLASS);
   EINA_SAFETY_ON_NULL_RETURN(child_pd);
   pd = efl_data_scope_get(parent, MY_CLASS);
   EINA_SAFETY_ON_NULL_RETURN(parent);

   before = eina_list_count(pd->files);
   _model_child_remove(parent, pd, child_pd->path);
   _efl_io_model_changes_announce(parent, pd, before);
   _eio_del_cleanup(child);
}

static void
_eio_error_unlink_cb(void *data, Eio_File *handler EINA_UNUSED, int error)
{
   Efl_Io_Model *child = data;

   ERR("%d: %s.", error, strerror(error));

   _eio_del_cleanup(child);
}

static void
_efl_io_model_info_free(Efl_Io_Model_Info *info, Eina_Bool model)
{
   if (!info) return ;

   if (!model)
     {
        info->child_ref = EINA_FALSE;
     }
   else
     {
        info->parent_ref = EINA_FALSE;
     }

   if (info->child_ref ||
       info->parent_ref)
     return ;

   eina_stringshare_replace(&info->path, NULL);
   free(info->st);
   free(info);
}

static Efl_Io_Entry_Type
_efl_io_model_entry_type(Eina_File_Type type)
{
   switch (type)
     {
      case EINA_FILE_REG: return EFL_IO_ENTRY_TYPE_FILE;
      case EINA_FILE_DIR: return EFL_IO_ENTRY_TYPE_DIRECTORY;
      case EINA_FILE_LNK: return EFL_IO_ENTRY_TYPE_LINK;
      case EINA_FILE_UNKNOWN: return EFL_IO_ENTRY_TYPE_UNKNOWN;
      default: return EFL_IO_ENTRY_TYPE_OTHER;
     }
}

/* The one place that decides whether an entry becomes a child.
 *
 * Cheapest first: the declarative criteria are three comparisons on data the
 * listing already has, and only what survives them is worth handing to a
 * callback. Everything here reads plain data and construction-time state,
 * which is what lets it run in the listing thread as well as on the main loop
 * when the monitor reports a new file.
 *
 * The pattern deliberately does not apply to directories: a model being used
 * to walk a tree still needs somewhere to walk to. */
static Eina_Bool
_efl_io_model_filter_accept(Efl_Io_Model_Filter *filter,
                            const char *path, const char *name,
                            Efl_Io_Entry_Type type)
{
   if (!filter) return EINA_TRUE;

   if (!filter->hidden_visible && name && name[0] == '.')
     return EINA_FALSE;

   switch (filter->content)
     {
      case EFL_IO_LISTING_CONTENT_FILES_ONLY:
         if (type == EFL_IO_ENTRY_TYPE_DIRECTORY) return EINA_FALSE;
         break;
      case EFL_IO_LISTING_CONTENT_DIRECTORIES_ONLY:
         if (type != EFL_IO_ENTRY_TYPE_DIRECTORY) return EINA_FALSE;
         break;
      default:
         break;
     }

   if (filter->patterns && (type != EFL_IO_ENTRY_TYPE_DIRECTORY))
     {
        Eina_Array_Iterator it;
        const char *pattern;
        Eina_Bool matched = EINA_FALSE;
        unsigned int i;

        if (!name) return EINA_FALSE;

        EINA_ARRAY_ITER_NEXT(filter->patterns, i, pattern, it)
          if (fnmatch(pattern, name, 0) == 0)
            {
               matched = EINA_TRUE;
               break;
            }

        if (!matched) return EINA_FALSE;
     }

   if (filter->cb)
     return filter->cb(filter->data, path, name, type);

   return EINA_TRUE;
}

/* Handed to Efl.Io.Manager.direct_ls, so this one runs in the listing
 * thread. It only unpacks the entry into plain data and asks the decision
 * above. */
static Eina_Bool
_efl_io_model_listing_filter(void *data, Eina_File_Direct_Info *info)
{
   Efl_Io_Model_Filter *filter = data;

   return _efl_io_model_filter_accept(filter, info->path,
                                      info->path + info->name_start,
                                      _efl_io_model_entry_type(info->type));
}

static Eina_File_Type
_efl_io_model_info_type_get(const Eina_File_Direct_Info *info, const Eina_Stat *st)
{
   if (info && info->type != EINA_FILE_UNKNOWN)
     return info->type;
   if (st)
     {
        if (S_ISREG(st->mode))
          return EINA_FILE_REG;
        else if (S_ISDIR(st->mode))
          return EINA_FILE_DIR;
        else if (S_ISCHR(st->mode))
          return EINA_FILE_CHR;
        else if (S_ISBLK(st->mode))
          return EINA_FILE_BLK;
        else if (S_ISFIFO(st->mode))
          return EINA_FILE_FIFO;
#ifndef _WIN32
        else if (S_ISLNK(st->mode))
          return EINA_FILE_LNK;
#endif
#ifdef S_ISSOCK
        else if (S_ISSOCK(st->mode))
          return EINA_FILE_SOCK;
#endif
     }
   return EINA_FILE_UNKNOWN;
}

static void
_efl_io_model_info_build(const Efl_Io_Model *model, Efl_Io_Model_Data *pd)
{
   char *path;

   if (pd->info) goto end;

   pd->info = calloc(1, sizeof (Efl_Io_Model_Info));
   if (!pd->info) return ;

   pd->info->path_length = eina_stringshare_strlen(pd->path);
   pd->info->path = eina_stringshare_ref(pd->path);

   path = strdup(pd->path);
   pd->info->name_start = basename(path) - path;
   pd->info->name_length = pd->info->path_length - pd->info->name_start;
   free(path);

   pd->info->type = _efl_io_model_info_type_get(NULL, pd->st);

   efl_model_properties_changed(model, "direct_info");

 end:
   pd->info->parent_ref = EINA_TRUE;
}

static void
_eio_build_st_done(void *data, Eio_File *handler EINA_UNUSED, const Eina_Stat *stat)
{
   Efl_Io_Model *model = data;
   Efl_Io_Model_Data *pd = efl_data_scope_get(model, EFL_IO_MODEL_CLASS);

   if (!pd) return ;
   pd->request.stat = NULL;

   /* The answer to a question nobody is around to hear any more. Going on
      from here would watch the directory and list it, and the handlers that
      takes would outlive the object: invalidate has already taken the ones
      it knew about away. */
   if (efl_invalidated_get(model) || efl_invalidating_get(model))
     {
        efl_unref(model);
        return;
     }

   pd->st = malloc(sizeof (Eina_Stat));
   if (!pd->st) return ;

   memcpy(pd->st, stat, sizeof (Eina_Stat));

   if (!pd->info) _efl_io_model_info_build(model, pd);
   if (pd->info->type == EINA_FILE_UNKNOWN)
     pd->info->type = _efl_io_model_info_type_get(NULL, stat);

   efl_model_properties_changed(model, "mtime", "atime", "ctime", "is_dir", "is_lnk", "size", "stat");

   if (eio_file_is_dir(pd->st))
     {
        // Now that we know we are a directory, we should whatch it
        _efl_io_model_efl_model_monitor_add(model, pd);

        // And start listing its child
        efl_model_children_count_get(model);
     }

   efl_unref(model);
}

static void
_eio_build_st_done_clobber(void *data, Eio_File *handler, const Eina_Stat *stat)
{
   Efl_Io_Model *model = data;
   Efl_Io_Model *parent;

   efl_ref(model); // For st_done
   _eio_build_st_done(data, handler, stat);
   parent = efl_parent_get(model);
   efl_model_child_del(parent, model);
   efl_unref(model); // From the async thread early ref
}

static void
_eio_build_st_error(void *data, Eio_File *handler EINA_UNUSED, int error)
{
   Efl_Io_Model *model = data;
   Efl_Io_Model_Data *pd = efl_data_scope_get(model, EFL_IO_MODEL_CLASS);

   pd->request.stat = NULL;
   pd->error = error;

   efl_model_properties_changed(model, "direct_info", "mtime", "atime", "ctime", "is_dir", "is_lnk", "size", "stat");

   efl_unref(model);
}

static void
_eio_build_st_error_clobber(void *data, Eio_File *handler, int error)
{
   Efl_Io_Model *model = data;

   efl_ref(model); // For st_error unref
   _eio_build_st_error(data, handler, error);
   efl_unref(model); // From the async thread early ref
}

static void
_eio_build_st(const Efl_Io_Model *model, Efl_Io_Model_Data *pd)
{
   if (pd->st) return ;
   if (pd->request.stat) return ;
   if (pd->error) return ;

   pd->request.stat = eio_file_direct_stat(pd->path,
                                           _eio_build_st_done,
                                           _eio_build_st_error,
                                           efl_ref(model));
}

static void
_eio_build_st_then_clobber(const Efl_Io_Model *model, Efl_Io_Model_Data *pd)
{
   if (pd->st) return ;
   if (pd->request.stat) return ;
   if (pd->error) return ;

   pd->request.stat = eio_file_direct_stat(pd->path,
                                           _eio_build_st_done_clobber,
                                           _eio_build_st_error_clobber,
                                           efl_ref(model));
}

static Eina_List *delayed_queue = NULL;
static Eina_Bool delayed_one = EINA_FALSE;

static void
_delayed_flush(void *data EINA_UNUSED, const Efl_Event *ev)
{
   Eina_Promise *p;
   Eina_List *tmp = delayed_queue;

   efl_event_callback_del(ev->object, EFL_LOOP_EVENT_IDLE, _delayed_flush, NULL);

   delayed_one = EINA_FALSE;
   delayed_queue = NULL;
   EINA_LIST_FREE(tmp, p)
     eina_promise_resolve(p, EINA_VALUE_EMPTY);
}

static Eina_Value
_cancel_request(Eo *model EINA_UNUSED, void *data, Eina_Error error)
{
   delayed_queue = eina_list_remove_list(delayed_queue, data);

   return eina_value_error_init(error);
}

static Eina_Future *
_build_delay(Efl_Io_Model *model)
{
   Eina_Promise *p;

   p = efl_loop_promise_new(model);

   if (!delayed_queue)
     {
        // Remove callback, just in case it is still there.
        efl_event_callback_del(efl_loop_get(model), EFL_LOOP_EVENT_IDLE, _delayed_flush, NULL);
        efl_event_callback_add(efl_loop_get(model), EFL_LOOP_EVENT_IDLE, _delayed_flush, NULL);
        // FIXME: It would be nice to be able to build a future directly to be triggered on one event
     }

   delayed_queue = eina_list_append(delayed_queue, p);

   return efl_future_then(model, eina_future_new(p),
                          .error = _cancel_request,
                          .data = eina_list_last(delayed_queue));
}

static Eina_Value
_eio_build_mime_now(Eo *model, void *data, const Eina_Value v)
{
   Efl_Io_Model_Data *pd = data;

   // Make sure that we are not over consuming time in the main loop
   if (!delayed_one &&
       (delayed_queue || ecore_time_get() - ecore_loop_time_get() > 0.004))
     {
        Eina_Future *f = efl_future_then(model, _build_delay(model),
                                         .success = _eio_build_mime_now,
                                         .data = pd);
        return eina_future_as_value(efl_future_then(model, f));
     }

   pd->mime_type = eina_stringshare_add(efreet_mime_type_get(pd->path));

   efl_model_properties_changed(model, "mime_type");
   delayed_one = EINA_TRUE;

   return v;
}

static void
_eio_build_mime(const Efl_Object *model, Efl_Io_Model_Data *pd)
{
   if (pd->mime_type) return ;
   if (pd->request.mime) return ;

   pd->request.mime = efl_future_then(model, efl_loop_job(efl_loop_get(model)),
                                      .success = _eio_build_mime_now,
                                      .data = pd);
}

static Eina_Value *
_property_filename_cb(const Eo *obj, Efl_Io_Model_Data *pd)
{
   _efl_io_model_info_build(obj, pd);
   if (pd->info)
     return eina_value_string_new(pd->info->path + pd->info->name_start);
   return eina_value_error_new(EAGAIN);
}

/* What is after the last dot in the name, or "" when there is none.
 *
 * A leading dot makes a hidden file rather than an extension: ".bashrc" has
 * none, it is called that. Answered from the entry the listing already read,
 * so ordering a directory by kind costs no I/O and builds nothing. */
static Eina_Value *
_property_extension_cb(const Eo *obj, Efl_Io_Model_Data *pd)
{
   const char *name, *dot;

   _efl_io_model_info_build(obj, pd);
   if (!pd->info) return eina_value_error_new(EAGAIN);

   name = pd->info->path + pd->info->name_start;
   dot = strrchr(name + (name[0] == '.' ? 1 : 0), '.');

   return eina_value_string_new(dot ? dot + 1 : "");
}

static Eina_Value *
_property_direct_info_cb(const Eo *obj, Efl_Io_Model_Data *pd)
{
   _efl_io_model_info_build(obj, pd);

   if (pd->info)
     {
        Eina_Value *r;

        r = eina_value_struct_new(_eina_file_direct_info_desc());
        if (!r) return NULL;
        if (!eina_value_pset(r, pd->info))
          {
             eina_value_free(r);
             return NULL;
          }

        return r;
     }
   if (pd->error)
     return eina_value_error_new(pd->error);
   return eina_value_error_new(EAGAIN);
}

#define TIMECB(Prop)                                                    \
  static Eina_Value *                                                   \
  _property_##Prop##_cb(const Eo *obj, Efl_Io_Model_Data *pd)              \
  {                                                                     \
     if (pd->st)                                                        \
       return eina_value_time_new(pd->st->Prop);                        \
     if (pd->error)                                                     \
       return eina_value_error_new(pd->error);                          \
                                                                        \
     _eio_build_st(obj, pd);                                            \
     return eina_value_error_new(EAGAIN);                               \
  }

TIMECB(mtime);
TIMECB(atime);
TIMECB(ctime);

static Eina_Value *
_property_is_dir_cb(const Eo *obj, Efl_Io_Model_Data *pd)
{
   if (pd->st)
     return eina_value_bool_new(eio_file_is_dir(pd->st));
   if (pd->error)
     return eina_value_error_new(pd->error);

   _eio_build_st(obj, pd);
   return eina_value_error_new(EAGAIN);
}

static Eina_Value *
_property_is_lnk_cb(const Eo *obj, Efl_Io_Model_Data *pd)
{
   if (pd->st)
     return eina_value_bool_new(eio_file_is_lnk(pd->st));
   if (pd->error)
     return eina_value_error_new(pd->error);

   _eio_build_st(obj, pd);
   return eina_value_error_new(EAGAIN);
}

static Eina_Value *
_property_size_cb(const Eo *obj, Efl_Io_Model_Data *pd)
{
   if (pd->st)
     return eina_value_ulong_new(pd->st->size);
   if (pd->error)
     return eina_value_error_new(pd->error);

   _eio_build_st(obj, pd);
   return eina_value_error_new(EAGAIN);
}

static Eina_Value *
_property_stat_cb(const Eo *obj, Efl_Io_Model_Data *pd)
{
   if (pd->st)
     {
        Eina_Value *r;

        r = eina_value_struct_new(_eina_stat_desc());
        if (!r) return NULL;
        if (!eina_value_pset(r, pd->info))
          {
             eina_value_free(r);
             return NULL;
          }

        return r;
     }
   if (pd->error)
     return eina_value_error_new(pd->error);

   _eio_build_st(obj, pd);
   return eina_value_error_new(EAGAIN);
}

static Eina_Value *
_property_mime_type_cb(const Eo *obj, Efl_Io_Model_Data *pd)
{
   if (pd->mime_type)
     return eina_value_string_new(pd->mime_type);
   if (pd->error) return eina_value_error_new(pd->error);

   _eio_build_mime(obj, pd);
   return eina_value_error_new(EAGAIN);
}

#define PP(Name)                     \
  { #Name, _property_##Name##_cb }

static struct {
   const char *name;
   Eina_Value *(*cb)(const Eo *obj, Efl_Io_Model_Data *pd);
} properties[] = {
  PP(filename),
  PP(direct_info),
  PP(mtime), PP(atime), PP(ctime), PP(is_dir), PP(is_lnk), PP(size),
  PP(stat),
  PP(mime_type),
  PP(extension)
};

typedef struct _Efl_Io_Model_Iterator Efl_Io_Model_Iterator;
struct _Efl_Io_Model_Iterator
{
   Eina_Iterator iterator;
   unsigned int i;
   unsigned int end;
};

static Eina_Bool
_efl_io_model_iterator_next(Efl_Io_Model_Iterator *it, void **data)
{
   const char **name = (const char **)data;

   if (it->i >= it->end)
     return EINA_FALSE;

   *name = properties[it->i].name;
   it->i++;

   return EINA_TRUE;
}

static void*
_efl_io_model_iterator_get_container(Efl_Io_Model_Iterator *it EINA_UNUSED)
{
   return &properties;
}

static void
_efl_io_model_iterator_free(Efl_Io_Model_Iterator *it)
{
   free(it);
}

Eina_Iterator *
_efl_io_model_properties_iterator_new(void)
{
   Efl_Io_Model_Iterator *it;

   it = calloc(1, sizeof (Efl_Io_Model_Iterator));
   if (!it) return NULL;

   EINA_MAGIC_SET(&it->iterator, EINA_MAGIC_ITERATOR);

   it->i = 0;
   it->end = EINA_C_ARRAY_LENGTH(properties);

   it->iterator.version = EINA_ITERATOR_VERSION;
   it->iterator.next = FUNC_ITERATOR_NEXT(_efl_io_model_iterator_next);
   it->iterator.get_container = FUNC_ITERATOR_GET_CONTAINER(
      _efl_io_model_iterator_get_container);
   it->iterator.free = FUNC_ITERATOR_FREE(_efl_io_model_iterator_free);

   return &it->iterator;
}

/**
 * Interfaces impl.
 */
static Eina_Iterator *
_efl_io_model_efl_model_properties_get(const Eo *obj EINA_UNUSED,
                                       Efl_Io_Model_Data *pd EINA_UNUSED)
{
   return _efl_io_model_properties_iterator_new();
}

static Eina_Value *
_efl_io_model_efl_model_property_get(const Eo *obj, Efl_Io_Model_Data *pd, const char *property)
{
   unsigned int i;

   if (!property) return NULL;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(properties); ++i)
     if (property == properties[i].name ||
         eina_streq(property, properties[i].name))
       return properties[i].cb(obj, pd);

   return efl_model_property_get(efl_super(obj, EFL_IO_MODEL_CLASS), property);
}

static Eina_Future *
_efl_io_model_efl_model_property_set(Eo *obj,
                                     Efl_Io_Model_Data *pd,
                                     const char *property, Eina_Value *value)
{
   const char *path;
   Eina_Future *f;
   Eina_Value s = EINA_VALUE_EMPTY;
   Eina_Error err = EFL_MODEL_ERROR_NOT_FOUND;
   Eina_Bool finalized = !!pd->path;

   if (!property) goto on_error;

   err = EFL_MODEL_ERROR_NOT_SUPPORTED;
   if (!eina_streq(property, "path")) goto on_error;

   if (finalized && pd->request.move) goto on_error;

   err = EFL_MODEL_ERROR_UNKNOWN;
   if (!eina_value_setup(&s, EINA_VALUE_TYPE_STRING)) goto on_error;
   if (!eina_value_convert(value, &s)) goto on_error;
   if (!eina_value_string_get(&s, &path)) goto on_error;

   if (finalized)
     {
        Eina_Promise *p = efl_loop_promise_new(obj);
        f = eina_future_new(p);

        pd->request.move = eio_file_move(pd->path, path,
                                         NULL, /* FIXME: have a move progress property */
                                         _eio_move_done_cb, _eio_file_error_cb, p);

        ecore_thread_local_data_add(pd->request.move->thread, ".pd", pd, NULL, EINA_TRUE);

        f = _efl_io_manager_future(obj, f, pd->request.move);

        // FIXME: turn on monitor in the finalize stage or after move
        eina_stringshare_replace(&pd->path, path);
     }
   else
     {
        eina_stringshare_replace(&pd->path, path);
        f = efl_loop_future_resolved(obj, eina_value_stringshare_init(pd->path));
     }

   eina_value_flush(&s);
   return f;

 on_error:
   eina_value_flush(&s);
   return efl_loop_future_rejected(obj, err);
}

static Eina_Bool
_monitor_has_context(Efl_Io_Model_Data *pd, const char *path)
{
   return eio_monitor_has_context(pd->monitor, path);
}

static void _efl_io_model_sort_apply(Eo *obj, Efl_Io_Model_Data *pd);

static void
_efl_io_model_children_list(void *data, Eina_Array *entries)
{
   Eina_File_Direct_Info *info;
   Efl_Model *obj = data;
   Efl_Io_Model_Data *pd;
   Efl_Model_Children_Event cevt = { 0 };
   Eina_Array_Iterator iterator;
   unsigned int i, before;

   pd = efl_data_scope_get(obj, EFL_IO_MODEL_CLASS);
   if (!pd) return ;
   before = eina_list_count(pd->files);

   EINA_ARRAY_ITER_NEXT(entries, i, info, iterator)
     {
        Efl_Io_Model_Info *mi;
        Eina_Stringshare *path;

        if (!_monitor_has_context(pd, info->path)) continue;

        path = eina_stringshare_add(info->path);
        if (_already_added(pd, path))
          {
             eina_stringshare_del(path);
             continue;
          }

        /* Already decided in the listing thread by
           _efl_io_model_listing_filter; nothing refused there ever reaches
           here. */

        mi = calloc(1, sizeof (Efl_Io_Model_Info));
        if (!mi)
          {
             eina_stringshare_del(path);
             continue;
          }

        mi->path_length = info->path_length;
        mi->path = path;

        mi->name_start = info->name_start;
        mi->name_length = info->name_length;
        mi->type = _efl_io_model_info_type_get(info, NULL);
        mi->parent_ref = EINA_FALSE;
        mi->child_ref = EINA_TRUE;

        cevt.index = eina_list_count(pd->files);
        cevt.child = NULL;

        pd->files = eina_list_append(pd->files, mi);
        _added_remember(pd, mi);

        _efl_model_children_changes_splice(&pd->changes, cevt.index, 0, 1);
        efl_event_callback_call(obj, EFL_MODEL_EVENT_CHILD_ADDED, &cevt);
     }

   /* What was ordered a moment ago is out of date as soon as this batch
      lands, but nothing is looking at it yet. */
   if (pd->sort_keys && eina_array_count(pd->sort_keys))
     pd->sort_dirty = EINA_TRUE;

   _efl_model_children_changes_raise(&pd->changes, obj);
   /* A count event that no batch came before means the children changed in an
      unknown way: all that was listed may already be here from the monitor. */
   if ((eina_list_count(pd->files) != before) || !pd->count_announced)
     _efl_io_model_count_announce(obj, pd);
}

static void _efl_io_model_sort_flush(Eo *obj, Efl_Io_Model_Data *pd);

static void
_efl_io_model_children_list_cleanup(Eo *o, void *data, const Eina_Future *dead_future EINA_UNUSED)
{
   Efl_Io_Model_Data *pd = data;

   pd->request.listing = NULL;
   pd->listed = EINA_TRUE;

   /* Nothing more will be read in bulk, so the index that made reading it in
      bulk cheap is not worth its memory. See _already_added. */
   _added_index_drop(pd);

   /* The last batch is in, so this is the order the directory actually has.
      Worth saying so even if nobody has asked for a slice yet: a view that
      showed a partial listing is looking at a stale one. */
   if (!efl_invalidating_get(o) && !efl_invalidated_get(o))
     _efl_io_model_sort_flush(o, pd);
}

/* Ordering the listing without building it.
 *
 * This is the whole reason Efl.Sortable_Model is an interface rather than
 * something only Efl.Sorted_Model does. Every entry read from the directory
 * is an Efl_Io_Model_Info -- a path, where the name starts in it, and what
 * kind of thing it is -- and none of them is an Eo object until somebody asks
 * for that slice. Sorting from outside has to ask for all of them first,
 * which for a directory of a hundred thousand entries means a hundred
 * thousand objects built to be compared and then thrown away. Sorting here
 * reorders a list of structs.
 *
 * The keys that can be answered from an entry are answered from it.
 * Everything else -- a size, a time -- lives behind a stat, and those are
 * read by one walk over the listing rather than by building a child per
 * entry to ask it a question.
 *
 * Nothing in the comparison allocates. A sort of a hundred thousand entries
 * asks about two million pairs, and a pair of Eina_Values built and thrown
 * away for each of them costs more than the sort itself.
 */
typedef enum
{
   EFL_IO_MODEL_SORT_FIELD_UNKNOWN,
   EFL_IO_MODEL_SORT_FIELD_FILENAME,
   EFL_IO_MODEL_SORT_FIELD_PATH,
   EFL_IO_MODEL_SORT_FIELD_EXTENSION,
   EFL_IO_MODEL_SORT_FIELD_IS_DIR,
   EFL_IO_MODEL_SORT_FIELD_IS_LNK,
   EFL_IO_MODEL_SORT_FIELD_SIZE,
   EFL_IO_MODEL_SORT_FIELD_MTIME,
   EFL_IO_MODEL_SORT_FIELD_ATIME,
   EFL_IO_MODEL_SORT_FIELD_CTIME
} Efl_Io_Model_Sort_Field;

typedef struct _Efl_Io_Model_Sort_Field_Key Efl_Io_Model_Sort_Field_Key;
struct _Efl_Io_Model_Sort_Field_Key
{
   Efl_Io_Model_Sort_Field field;
   Eina_Bool descending : 1;
   Eina_Bool natural : 1;
};

static Efl_Io_Model_Sort_Field
_sort_field_of(const char *property)
{
   if (eina_streq(property, "filename")) return EFL_IO_MODEL_SORT_FIELD_FILENAME;
   if (eina_streq(property, "path")) return EFL_IO_MODEL_SORT_FIELD_PATH;
   if (eina_streq(property, "extension")) return EFL_IO_MODEL_SORT_FIELD_EXTENSION;
   if (eina_streq(property, "is_dir")) return EFL_IO_MODEL_SORT_FIELD_IS_DIR;
   if (eina_streq(property, "is_lnk")) return EFL_IO_MODEL_SORT_FIELD_IS_LNK;
   if (eina_streq(property, "size")) return EFL_IO_MODEL_SORT_FIELD_SIZE;
   if (eina_streq(property, "mtime")) return EFL_IO_MODEL_SORT_FIELD_MTIME;
   if (eina_streq(property, "atime")) return EFL_IO_MODEL_SORT_FIELD_ATIME;
   if (eina_streq(property, "ctime")) return EFL_IO_MODEL_SORT_FIELD_CTIME;

   /* A key an entry knows nothing about. It leaves the order to the keys
      after it rather than scrambling it, which is what a missing value does
      everywhere else. */
   return EFL_IO_MODEL_SORT_FIELD_UNKNOWN;
}

/* The text a key reads, pointing into the entry: no copy, no allocation. */
static const char *
_info_text(const Efl_Io_Model_Info *info, Efl_Io_Model_Sort_Field field)
{
   const char *name = info->path + info->name_start;
   const char *dot;

   switch (field)
     {
      case EFL_IO_MODEL_SORT_FIELD_FILENAME:
         return name;
      case EFL_IO_MODEL_SORT_FIELD_PATH:
         return info->path;
      case EFL_IO_MODEL_SORT_FIELD_EXTENSION:
         /* A name that starts with a dot is hidden, not an extension. */
         dot = strrchr(name + (name[0] == '.' ? 1 : 0), '.');
         return dot ? dot + 1 : "";
      default:
         return NULL;
     }
}

/* The number a key reads. FALSE when the entry cannot say -- which for a size
 * or a time means the walk has not reached it yet. */
static Eina_Bool
_info_number(const Efl_Io_Model_Info *info, Efl_Io_Model_Sort_Field field,
             long long *out)
{
   switch (field)
     {
      case EFL_IO_MODEL_SORT_FIELD_IS_DIR:
         if (info->type != EINA_FILE_UNKNOWN)
           *out = (info->type == EINA_FILE_DIR);
         else if (info->st)
           *out = !!eio_file_is_dir(info->st);
         else return EINA_FALSE;
         return EINA_TRUE;
      case EFL_IO_MODEL_SORT_FIELD_IS_LNK:
         if (info->type != EINA_FILE_UNKNOWN)
           *out = (info->type == EINA_FILE_LNK);
         else if (info->st)
           *out = !!eio_file_is_lnk(info->st);
         else return EINA_FALSE;
         return EINA_TRUE;
      case EFL_IO_MODEL_SORT_FIELD_SIZE:
         if (!info->st) return EINA_FALSE;
         *out = (long long) info->st->size;
         return EINA_TRUE;
      case EFL_IO_MODEL_SORT_FIELD_MTIME:
         if (!info->st) return EINA_FALSE;
         *out = (long long) info->st->mtime;
         return EINA_TRUE;
      case EFL_IO_MODEL_SORT_FIELD_ATIME:
         if (!info->st) return EINA_FALSE;
         *out = (long long) info->st->atime;
         return EINA_TRUE;
      case EFL_IO_MODEL_SORT_FIELD_CTIME:
         if (!info->st) return EINA_FALSE;
         *out = (long long) info->st->ctime;
         return EINA_TRUE;
      default:
         return EINA_FALSE;
     }
}

/* Whether a key has to wait on a stat, given what the listing already said.
 * On a filesystem that reports a type from readdir -- which is most of them --
 * asking for folders first costs nothing. */
static Eina_Bool
_sort_field_needs_stat(Efl_Io_Model_Sort_Field field)
{
   switch (field)
     {
      case EFL_IO_MODEL_SORT_FIELD_SIZE:
      case EFL_IO_MODEL_SORT_FIELD_MTIME:
      case EFL_IO_MODEL_SORT_FIELD_ATIME:
      case EFL_IO_MODEL_SORT_FIELD_CTIME:
         return EINA_TRUE;
      default:
         return EINA_FALSE;
     }
}

static Efl_Io_Model_Sort_Field_Key *_sorting_keys;
static unsigned int _sorting_key_count;

/* qsort_r is not portable enough to lean on, and eina_list_sort takes no
 * context either, so the resolved keys travel in a file-scope pointer around
 * a call that cannot yield. */
static int
_efl_io_model_sort_cb(const void *a, const void *b)
{
   const Efl_Io_Model_Info *ia = a;
   const Efl_Io_Model_Info *ib = b;
   unsigned int i;

   for (i = 0; i < _sorting_key_count; i++)
     {
        const Efl_Io_Model_Sort_Field_Key *key = &_sorting_keys[i];
        const char *sa;
        int r;

        sa = _info_text(ia, key->field);
        if (sa)
          {
             const char *sb = _info_text(ib, key->field);

             r = key->natural ? eina_str_natural_cmp(sa, sb) : strcmp(sa, sb);
          }
        else
          {
             long long na = 0, nb = 0;
             Eina_Bool ha = _info_number(ia, key->field, &na);
             Eina_Bool hb = _info_number(ib, key->field, &nb);

             /* An entry that cannot answer sorts after one that can, whichever
                way round the key reads: the rule a missing value follows in
                Efl.Sorted_Model (efl_model_sort_values_compare in Ecore), so
                the two orders agree. */
             if (!ha || !hb)
               {
                  if (ha == hb) continue;
                  return ha ? -1 : 1;
               }

             r = (na < nb) ? -1 : (na > nb) ? 1 : 0;
          }

        if (r) return key->descending ? -r : r;
     }

   return 0;
}

/* The keys as the comparison wants them: looked up once per sort rather than
 * once per comparison. */
static Eina_Bool
_efl_io_model_sort_keys_resolve(Efl_Io_Model_Data *pd)
{
   unsigned int i, count = eina_array_count(pd->sort_keys);

   free(_sorting_keys);
   _sorting_keys = NULL;
   _sorting_key_count = 0;

   if (!count) return EINA_FALSE;

   _sorting_keys = calloc(count, sizeof (Efl_Io_Model_Sort_Field_Key));
   if (!_sorting_keys) return EINA_FALSE;

   for (i = 0; i < count; i++)
     {
        Efl_Model_Sort_Key *key = eina_array_data_get(pd->sort_keys, i);

        _sorting_keys[i].field = _sort_field_of(key->property);
        _sorting_keys[i].descending = key->descending;
        _sorting_keys[i].natural = key->natural;
     }
   _sorting_key_count = count;

   return EINA_TRUE;
}

static void _efl_io_model_stat_walk_start(Eo *obj, Efl_Io_Model_Data *pd);

/* Reading what readdir did not say.
 *
 * One thread walks the whole listing and stats every entry it has not been
 * asked about yet, rather than a request per file: a directory of a hundred
 * thousand files is a hundred thousand stat calls either way, but only one
 * thread and one round trip through the loop.
 *
 * The thread reads nothing the main loop can change. It is handed its own
 * array of paths -- stringshares it holds a reference on -- and writes only
 * into that array. Entries can be added and removed while it runs, which is
 * why the results go back by path and not by position.
 */
typedef struct _Efl_Io_Model_Stat_Entry Efl_Io_Model_Stat_Entry;
struct _Efl_Io_Model_Stat_Entry
{
   Eina_Stringshare *path;
   Eina_Stat st;
   Eina_Bool found;
};

typedef struct _Efl_Io_Model_Stat_Walk Efl_Io_Model_Stat_Walk;
struct _Efl_Io_Model_Stat_Walk
{
   Eo *model;
   Efl_Io_Model_Stat_Entry *entries;
   unsigned int count;
};

static void
_efl_io_model_stat_walk_free(Efl_Io_Model_Stat_Walk *walk)
{
   unsigned int i;

   for (i = 0; i < walk->count; i++)
     eina_stringshare_del(walk->entries[i].path);
   free(walk->entries);
   if (walk->model) efl_unref(walk->model);
   free(walk);
}

static void
_efl_io_model_stat_walk_thread(void *data, Ecore_Thread *thread)
{
   Efl_Io_Model_Stat_Walk *walk = data;
   unsigned int i;

   for (i = 0; i < walk->count; i++)
     {
        _eio_stat_t buf;

        if (ecore_thread_check(thread)) return;
        /* A link is looked at, not followed: the same entry is a link when
           the listing says what it is, and the walk must not disagree. */
        if (_eio_lstat(walk->entries[i].path, &buf) != 0) continue;

        _eio_file_struct_2_eina(&walk->entries[i].st, &buf);
        walk->entries[i].found = EINA_TRUE;
     }
}

static void
_efl_io_model_stat_walk_end(void *data, Ecore_Thread *thread EINA_UNUSED)
{
   Efl_Io_Model_Stat_Walk *walk = data;
   Efl_Io_Model_Data *pd;
   Efl_Io_Model_Info *info;
   Eina_Hash *by_path;
   Eina_List *l;
   unsigned int i;

   pd = efl_data_scope_get(walk->model, EFL_IO_MODEL_CLASS);
   if (!pd) goto done;
   pd->request.stat_walk = NULL;

   by_path = eina_hash_pointer_new(NULL);
   for (i = 0; i < walk->count; i++)
     eina_hash_add(by_path, &walk->entries[i].path, &walk->entries[i]);

   EINA_LIST_FOREACH(pd->files, l, info)
     {
        Efl_Io_Model_Stat_Entry *entry;

        if (info->st) continue;

        entry = eina_hash_find(by_path, &info->path);
        if (!entry) continue;

        /* Asked about, answer or not: an entry that could not be read is not
           asked about again, or every sort would start another walk for it. */
        info->stat_tried = EINA_TRUE;
        if (!entry->found) continue;

        info->st = malloc(sizeof (Eina_Stat));
        if (info->st) memcpy(info->st, &entry->st, sizeof (Eina_Stat));
     }
   eina_hash_free(by_path);

   _efl_io_model_sort_apply(walk->model, pd);

 done:
   _efl_io_model_stat_walk_free(walk);
}

static void
_efl_io_model_stat_walk_cancel(void *data, Ecore_Thread *thread EINA_UNUSED)
{
   Efl_Io_Model_Stat_Walk *walk = data;
   Efl_Io_Model_Data *pd = efl_data_scope_get(walk->model, EFL_IO_MODEL_CLASS);

   if (pd) pd->request.stat_walk = NULL;
   _efl_io_model_stat_walk_free(walk);
}

static void
_efl_io_model_stat_walk_start(Eo *obj, Efl_Io_Model_Data *pd)
{
   Efl_Io_Model_Stat_Walk *walk;
   Efl_Io_Model_Info *info;
   Eina_List *l;
   unsigned int count = 0, i = 0;

   /* One at a time. Whatever the running one does not cover is picked up by
      the walk the next batch of the listing starts. */
   if (pd->request.stat_walk) return;

   EINA_LIST_FOREACH(pd->files, l, info)
     if (!info->st && !info->stat_tried) count++;
   if (!count) return;

   walk = calloc(1, sizeof (Efl_Io_Model_Stat_Walk));
   if (!walk) return;
   walk->entries = calloc(count, sizeof (Efl_Io_Model_Stat_Entry));
   if (!walk->entries)
     {
        free(walk);
        return;
     }
   walk->count = count;
   walk->model = efl_ref(obj);

   EINA_LIST_FOREACH(pd->files, l, info)
     {
        if (info->st || info->stat_tried) continue;
        if (i == count) break;
        walk->entries[i++].path = eina_stringshare_ref(info->path);
     }

   /* ecore_thread_run calls the cancel callback itself when it cannot start,
      so the walk is already gone by the time this returns NULL. */
   pd->request.stat_walk = ecore_thread_run(_efl_io_model_stat_walk_thread,
                                            _efl_io_model_stat_walk_end,
                                            _efl_io_model_stat_walk_cancel,
                                            walk);
}


/* Whether the order asked for needs more than the listing found out, and
 * there is at least one entry still to find it out for. Reads the keys the
 * comparison will use, so it must run after they are resolved. */
static Eina_Bool
_efl_io_model_sort_wants_stat(Efl_Io_Model_Data *pd)
{
   Efl_Io_Model_Info *info;
   Eina_List *l;
   unsigned int i;
   Eina_Bool needs = EINA_FALSE;

   for (i = 0; i < _sorting_key_count && !needs; i++)
     {
        Efl_Io_Model_Sort_Field field = _sorting_keys[i].field;

        if (_sort_field_needs_stat(field))
          needs = EINA_TRUE;
        else if ((field == EFL_IO_MODEL_SORT_FIELD_IS_DIR) ||
                 (field == EFL_IO_MODEL_SORT_FIELD_IS_LNK))
          {
             /* Only worth a stat where readdir would not say. */
             EINA_LIST_FOREACH(pd->files, l, info)
               if (info->type == EINA_FILE_UNKNOWN)
                 {
                    needs = EINA_TRUE;
                    break;
                 }
          }
     }
   if (!needs) return EINA_FALSE;

   EINA_LIST_FOREACH(pd->files, l, info)
     if (!info->st && !info->stat_tried) return EINA_TRUE;

   return EINA_FALSE;
}

/* Whether new entries can be put where the order has them right away: the
 * list is in order, and all the keys read is known of a new one. */
static Eina_Bool
_efl_io_model_order_keeps(Efl_Io_Model_Data *pd)
{
   unsigned int i;

   if (!pd->sort_keys || pd->sort_dirty || !_efl_io_model_sort_keys_resolve(pd))
     return EINA_FALSE;

   for (i = 0; i < _sorting_key_count; i++)
     {
        if (_sort_field_needs_stat(_sorting_keys[i].field)) return EINA_FALSE;
     }

   return !_efl_io_model_sort_wants_stat(pd);
}

/* Adds entries to the listing, merging them into their places where the order
 * allows it and appending them otherwise, which leaves the order stale. Each
 * one remembers the index it got, and the list comes back in ascending
 * indices. */
static Eina_List *
_efl_io_model_entries_add(Efl_Io_Model_Data *pd, Eina_List *added)
{
   Efl_Io_Model_Info *mi;
   Eina_List *l, *at = pd->files;
   unsigned int index = 0;

   if (!added) return NULL;

   if (_efl_io_model_order_keeps(pd))
     {
        added = eina_list_sort(added, 0, _efl_io_model_sort_cb);
     }
   else
     {
        if (pd->sort_keys && eina_array_count(pd->sort_keys))
          pd->sort_dirty = EINA_TRUE;
        at = NULL;
        index = eina_list_count(pd->files);
     }

   EINA_LIST_FOREACH(added, l, mi)
     {
        while (at && (_efl_io_model_sort_cb(eina_list_data_get(at), mi) <= 0))
          {
             at = eina_list_next(at);
             index++;
          }
        if (at) pd->files = eina_list_prepend_relative_list(pd->files, mi, at);
        else pd->files = eina_list_append(pd->files, mi);
        _added_remember(pd, mi);
        mi->position = index;
        _efl_model_children_changes_splice(&pd->changes, index, 0, 1);
        index++;
     }

   free(_sorting_keys);
   _sorting_keys = NULL;
   _sorting_key_count = 0;

   return added;
}

/* Where each entry is, to tell where a sort takes it. */
static void
_efl_io_model_positions_record(Efl_Io_Model_Data *pd)
{
   Efl_Io_Model_Info *info;
   Eina_List *l;
   unsigned int i = 0;

   EINA_LIST_FOREACH(pd->files, l, info)
     {
        info->position = i++;
     }
}

/* Appends the reorder that brought the entries from the recorded positions to
 * the ones they have now. */
static void
_efl_io_model_reorder_append(Efl_Io_Model_Data *pd)
{
   Efl_Io_Model_Info *info;
   Eina_List *l;
   unsigned int *moved;
   unsigned int i = 0;

   moved = malloc(eina_list_count(pd->files) * sizeof (unsigned int));
   if (!moved) return;

   EINA_LIST_FOREACH(pd->files, l, info)
     {
        moved[info->position] = i++;
     }

   _efl_model_children_changes_reorder(&pd->changes, 0, moved, i);
   free(moved);
}

static void
_efl_io_model_sort_later(Eo *obj, Efl_Io_Model_Data *pd);

/* Sorted in place.
 *
 * eina_list_sort rearranges the nodes and every node keeps the entry it was
 * holding, which matters: a child model remembers the node its entry lives in
 * and would be left pointing at freed memory if this rebuilt the list
 * instead. */
static void
_efl_io_model_sort_apply(Eo *obj, Efl_Io_Model_Data *pd)
{
   // A batch being told of keeps its order: the sort comes after it
   if (pd->changes.raising || pd->applying)
     {
        pd->sort_dirty = EINA_TRUE;
        _efl_io_model_sort_later(obj, pd);
        return;
     }

   pd->sort_dirty = EINA_FALSE;

   if (!pd->sort_keys || !_efl_io_model_sort_keys_resolve(pd)) return;

   /* Started before the sort rather than after it, so the reading overlaps
      with the ordering of what is already known. The order arrived at here
      stands in the meantime: the keys that need nothing are still applied,
      and this is the order a view would have shown anyway. */
   if (_efl_io_model_sort_wants_stat(pd))
     _efl_io_model_stat_walk_start(obj, pd);

   if (eina_list_count(pd->files) >= 2)
     {
        _efl_io_model_positions_record(pd);
        pd->files = eina_list_sort(pd->files, 0, _efl_io_model_sort_cb);
        _efl_io_model_reorder_append(pd);
     }

   free(_sorting_keys);
   _sorting_keys = NULL;
   _sorting_key_count = 0;

   _efl_model_children_changes_raise(&pd->changes, obj);
}

/* A listing arrives in pieces, and ordering each piece as it lands means
 * sorting the whole directory once per batch -- for a big one, most of the
 * time spent reading it. The order is put off instead until something wants
 * to look at it, which is a slice, and once more when the listing ends. The
 * sort tells where each entry went as one reorder. */
static void
_efl_io_model_sort_flush(Eo *obj, Efl_Io_Model_Data *pd)
{
   if (!pd->sort_dirty) return;
   _efl_io_model_sort_apply(obj, pd);
}

static Eina_Value
_efl_io_model_sort_job(Eo *obj, void *data EINA_UNUSED, const Eina_Value v)
{
   _efl_io_model_sort_flush(obj, efl_data_scope_get(obj, EFL_IO_MODEL_CLASS));
   return v;
}

static void
_efl_io_model_sort_later(Eo *obj, Efl_Io_Model_Data *pd EINA_UNUSED)
{
   efl_future_then(obj, efl_loop_job(efl_loop_get(obj)),
                   .success = _efl_io_model_sort_job);
}

static void
_efl_io_model_efl_sortable_model_sort_key_append(Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd,
                                                 const char *property,
                                                 Eina_Bool descending, Eina_Bool natural)
{
   if (!pd->sort_keys_described) pd->sort_keys_described = _efl_model_sort_keys_new();
   _efl_model_sort_keys_append(pd->sort_keys_described, property, descending, natural);
}

static void
_efl_io_model_efl_sortable_model_sort_keys_clear(Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd)
{
   _efl_model_sort_keys_clear(pd->sort_keys_described);
}

static void
_efl_io_model_efl_sortable_model_sort_update(Eo *obj, Efl_Io_Model_Data *pd)
{
   /* The keys are only described until now, so that a listing arriving in
      the meantime is not ordered by half of a description. */
   _efl_model_sort_keys_free(pd->sort_keys);
   pd->sort_keys = _efl_model_sort_keys_copy(pd->sort_keys_described);

   _efl_io_model_sort_apply(obj, pd);
}

/**
 * Children Count Get
 */
static unsigned int
_efl_io_model_efl_model_children_count_get(const Eo *obj, Efl_Io_Model_Data *pd)
{
   // If we have no information on the object, let's build it.
   if (efl_invalidated_get(obj) ||
       efl_invalidating_get(obj))
     {
        return 0;
     }
   else if (!pd->info)
     {
        _eio_build_st(obj, pd);
     }
   else if (!pd->listed &&
            !pd->request.listing &&
            pd->info->type == EINA_FILE_DIR)
     {
        Efl_Io_Manager *iom;
        Eina_Future *f;

        iom = efl_provider_find(obj, EFL_IO_MANAGER_CLASS);
        if (!iom)
          {
             ERR("Could not find an Efl.Io.Manager on %p.", obj);
             return 0;
          }

        /* The filter goes down with the listing, so it runs in the worker
           thread and refuses entries before they are ever gathered. It is
           handed a reference rather than the model's private data: the model
           can be told to go while the worker is still reading. The reference
           is released by ecore once the thread is out. */
        f = efl_io_manager_direct_ls(iom, pd->path, EINA_FALSE,
                                     (void*) obj, _efl_io_model_children_list, NULL,
                                     _efl_io_model_filter_ref(pd->filter),
                                     _efl_io_model_listing_filter,
                                     _efl_io_model_filter_unref);

        //start monitoring before listing is done
        //we will filter later on if we already published a file or not
        _efl_io_model_efl_model_monitor_add(obj, pd);
        pd->request.listing = efl_future_then(obj, f,
                                              .free = _efl_io_model_children_list_cleanup,
                                              .data = pd);
     }

   return eina_list_count(pd->files);
}

static void
_efl_io_model_efl_model_monitor_add(const Eo *obj, Efl_Io_Model_Data *priv)
{
   if (!priv->monitor)
     {
        int i = 0;

        priv->monitor = eio_monitor_add(priv->path);

        for (i = 0; priv->mon.mon_event_child_add[i] != EIO_MONITOR_ERROR ; ++i)
          priv->mon.ecore_child_add_handler[i] =
            ecore_event_handler_add(priv->mon.mon_event_child_add[i], _efl_model_evt_added_ecore_cb, obj);

        for (i = 0; priv->mon.mon_event_child_del[i] != EIO_MONITOR_ERROR ; ++i)
          priv->mon.ecore_child_del_handler[i] =
            ecore_event_handler_add(priv->mon.mon_event_child_del[i], _efl_model_evt_deleted_ecore_cb, obj);
     }
}

static void
_efl_io_model_efl_model_monitor_del(Efl_Io_Model_Data *priv)
{
   if (priv->monitor)
     {
        int i = 0;
        for (i = 0; priv->mon.mon_event_child_add[i] != EIO_MONITOR_ERROR ; ++i)
           ecore_event_handler_del(priv->mon.ecore_child_add_handler[i]);

        for (i = 0; priv->mon.mon_event_child_del[i] != EIO_MONITOR_ERROR ; ++i)
           ecore_event_handler_del(priv->mon.ecore_child_del_handler[i]);

        eio_monitor_del(priv->monitor);
        priv->monitor = NULL;
     }
   _efl_io_model_monitored_clear(priv);
}

/*
 *  Callbacks
 *  Children Load
 */
static void
_efl_io_model_children_filter_set(Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd,
                                  void *filter_data, Efl_Io_Filter_Func filter, Eina_Free_Cb filter_free_cb)
{
   Efl_Io_Model_Filter *model_filter;

   model_filter = _efl_io_model_filter_writable(pd);
   EINA_SAFETY_ON_NULL_RETURN(model_filter);

   /* Nothing reads the filter until the model is finalized, so what an
      earlier call handed over can be given back at once. */
   if (model_filter->free) model_filter->free(model_filter->data);

   model_filter->data = filter_data;
   model_filter->cb = filter;
   model_filter->free = filter_free_cb;
}

EOLIAN static void
_efl_io_model_filter_patterns_set(Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd, const Eina_Array *patterns)
{
   Efl_Io_Model_Filter *filter;
   Eina_Array_Iterator it;
   const char *pattern;
   unsigned int i;

   filter = _efl_io_model_filter_writable(pd);
   EINA_SAFETY_ON_NULL_RETURN(filter);

   if (filter->patterns)
     {
        Eina_Stringshare *old;

        while (eina_array_count(filter->patterns))
          {
             old = eina_array_pop(filter->patterns);
             eina_stringshare_del(old);
          }
        eina_array_free(filter->patterns);
        filter->patterns = NULL;
     }
   if (!patterns || !eina_array_count(patterns)) return;

   /* Copied rather than referenced: the listing thread reads these, and the
      caller's array is the caller's to free the moment this returns. */
   filter->patterns = eina_array_new(eina_array_count(patterns));
   EINA_ARRAY_ITER_NEXT((Eina_Array *) patterns, i, pattern, it)
     if (pattern) eina_array_push(filter->patterns, eina_stringshare_add(pattern));
}

EOLIAN static const Eina_Array *
_efl_io_model_filter_patterns_get(const Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd)
{
   return pd->filter ? pd->filter->patterns : NULL;
}

EOLIAN static void
_efl_io_model_filter_content_set(Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd, Efl_Io_Listing_Content content)
{
   Efl_Io_Model_Filter *filter;

   filter = _efl_io_model_filter_writable(pd);
   EINA_SAFETY_ON_NULL_RETURN(filter);

   filter->content = content;
}

EOLIAN static Efl_Io_Listing_Content
_efl_io_model_filter_content_get(const Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd)
{
   return pd->filter ? pd->filter->content : EFL_IO_LISTING_CONTENT_ALL;
}

EOLIAN static void
_efl_io_model_hidden_files_visible_set(Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd, Eina_Bool visible)
{
   Efl_Io_Model_Filter *filter;

   filter = _efl_io_model_filter_writable(pd);
   EINA_SAFETY_ON_NULL_RETURN(filter);

   filter->hidden_visible = !!visible;
}

EOLIAN static Eina_Bool
_efl_io_model_hidden_files_visible_get(const Eo *obj EINA_UNUSED, Efl_Io_Model_Data *pd)
{
   return pd->filter ? pd->filter->hidden_visible : EINA_TRUE;
}

/**
 * Child Add
 */
static Eo *
_efl_io_model_efl_model_child_add(Eo *obj EINA_UNUSED, Efl_Io_Model_Data *priv EINA_UNUSED)
{
   return NULL;
}

/**
 * Child Remove
 */
static void
_efl_io_model_efl_model_child_del(Eo *obj EINA_UNUSED,
                                  Efl_Io_Model_Data *priv EINA_UNUSED,
                                  Eo *child)
{
   Efl_Io_Model_Data *child_pd;
   Eina_File_Type type;

   child_pd = efl_data_scope_get(child, MY_CLASS);
   if (!child_pd->info) return;
   if (child_pd->error) return;

   type = child_pd->info->type;

   if (type == EINA_FILE_UNKNOWN)
     {
        _eio_build_st_then_clobber(child, child_pd);
        return ;
     }

   // Already in progress
   if (child_pd->request.del) return;

   efl_ref(child);
   if (type == EINA_FILE_DIR)
     {
        child_pd->request.del = eio_dir_unlink(child_pd->path,
                                               NULL,
                                               NULL,
                                               _eio_done_unlink_cb,
                                               _eio_error_unlink_cb,
                                               child);
     }
   else
     {
        child_pd->request.del = eio_file_unlink(child_pd->path,
                                                _eio_done_unlink_cb,
                                                _eio_error_unlink_cb,
                                                child);
     }
}

/**
 * Children Slice Get
 */
// The rows asked for are resolved once the order they were seen in is told of
static Eina_Value
_efl_io_model_slice_sorted(Eo *obj, void *data, const Eina_Value v EINA_UNUSED)
{
   Eina_Value *array = data;
   Eina_Value r = *array;

   _efl_io_model_sort_flush(obj, efl_data_scope_get(obj, EFL_IO_MODEL_CLASS));
   *array = EINA_VALUE_EMPTY;

   return r;
}

static void
_efl_io_model_slice_free(Eo *obj EINA_UNUSED, void *data, const Eina_Future *dead EINA_UNUSED)
{
   Eina_Value *array = data;

   eina_value_flush(array);
   free(array);
}

static Eina_Future *
_efl_io_model_efl_model_children_slice_get(Eo *obj, Efl_Io_Model_Data *pd,
                                           unsigned int start, unsigned int count)
{
   Eina_Future_Scheduler *scheduler = NULL;
   Eina_Value array = EINA_VALUE_EMPTY;
   Eina_Value *held;
   Eina_List *ls = NULL;

   // If called on an invalidated model, we won't have a scheduler
   scheduler = efl_loop_future_scheduler_get(obj);
   if (!scheduler) return NULL;

   if (count == 0)
     {
        count = eina_list_count(pd->files);
        start = 0;
     }

   // Children must have been listed first
   if (count == 0 || (start + count > eina_list_count(pd->files)))
     return eina_future_rejected(scheduler, EFL_MODEL_ERROR_INCORRECT_VALUE);

   eina_value_array_setup(&array, EINA_VALUE_TYPE_OBJECT, count % 8);

   ls = eina_list_nth_list(pd->files, start);

   while (count > 0)
     {
        Eo *child = _efl_io_model_child_build(obj, pd, ls);

        eina_value_array_append(&array, child);

        efl_unref(child);

        count--;
        ls = eina_list_next(ls);
     }

   if (!pd->sort_dirty) return eina_future_resolved(scheduler, array);

   /* Somebody is about to look at the order, so this is where it has to be
      right: the sort put off while the listing arrived is run from a job, as
      telling of it from here would change the model inside its getter. The
      rows asked for are the ones at these indices now, wherever it takes
      them. */
   held = malloc(sizeof (Eina_Value));
   if (!held)
     {
        eina_value_flush(&array);
        return eina_future_rejected(scheduler, ENOMEM);
     }
   *held = array;

   return efl_future_then(obj, efl_loop_job(efl_loop_get(obj)),
                          .success = _efl_io_model_slice_sorted,
                          .free = _efl_io_model_slice_free,
                          .data = held);
}


/**
 * Class definitions
 */
static Efl_Object *
_efl_io_model_efl_object_finalize(Eo *obj, Efl_Io_Model_Data *pd)
{
   if (!pd->path)
     {
        ERR("Efl.Io.Model needs a path to list, say it when creating the model.");
        return NULL;
     }
   if (!efl_provider_find(obj, EFL_LOOP_CLASS))
     {
        ERR("Eio.Model require a parent that provide access to the main loop.");
        return NULL;
     }

   // If we have no info at all, let's check this path first
   if (!pd->info) _eio_build_st(obj, pd);

   // Setup monitor
   pd->mon.mon_event_child_add[0] = EIO_MONITOR_DIRECTORY_CREATED;
   pd->mon.mon_event_child_add[1] = EIO_MONITOR_FILE_CREATED;
   pd->mon.mon_event_child_add[2] = EIO_MONITOR_ERROR;
   pd->mon.mon_event_child_del[0] = EIO_MONITOR_DIRECTORY_DELETED;
   pd->mon.mon_event_child_del[1] = EIO_MONITOR_FILE_DELETED;
   pd->mon.mon_event_child_del[2] = EIO_MONITOR_ERROR;

   return obj;
}

static void
_efl_io_model_path_set(Eo *obj EINA_UNUSED, Efl_Io_Model_Data *priv, const char *path)
{
   char *sanitized;

   if (!path)
     {
        eina_stringshare_replace(&priv->path, NULL);
        return;
     }

   sanitized = eina_file_path_sanitize(path);
   eina_stringshare_replace(&priv->path, sanitized);
   free(sanitized);
}

static const char *
_efl_io_model_path_get(const Eo *obj EINA_UNUSED, Efl_Io_Model_Data *priv)
{
   return priv->path;
}

EOLIAN static void
_efl_io_model_efl_object_destructor(Eo *obj , Efl_Io_Model_Data *priv)
{
   Efl_Io_Model_Info *info;

   /* Let go of it; whoever still holds one -- a child, a listing in
      flight -- keeps it alive, and the caller's data goes back to the caller
      when the last of them is done with it. */
   _efl_io_model_filter_unref(priv->filter);
   priv->filter = NULL;

   _efl_model_sort_keys_free(priv->sort_keys);
   priv->sort_keys = NULL;
   _efl_model_sort_keys_free(priv->sort_keys_described);
   priv->sort_keys_described = NULL;

   free(priv->st);
   priv->st = NULL;

   _efl_io_model_info_free(priv->info, EINA_TRUE);
   priv->info = NULL;

   _added_index_drop(priv);
   _efl_model_children_changes_clear(&priv->changes);

   EINA_LIST_FREE(priv->files, info)
     _efl_io_model_info_free(info, EINA_FALSE);

   eina_stringshare_replace(&priv->path, NULL);
   eina_stringshare_replace(&priv->mime_type, NULL);

   efl_destructor(efl_super(obj, MY_CLASS));
}

static void
_efl_io_model_efl_object_invalidate(Eo *obj , Efl_Io_Model_Data *priv)
{
   // This has to be done first, to make sure that the automatic
   // del is not done anymore. Or it would lead to too much
   // unref when stopping async thread (During invalidate, we
   // are already in the process of doing an implicit del).
   efl_invalidate(efl_super(obj, EFL_IO_MODEL_CLASS));

   /* Before the monitor rather than after it: waiting on a request runs the
      loop, so anything that comes back does so while the model is still in
      one piece. */
   if (priv->request.stat)
     {
        if (!ecore_thread_wait(priv->request.stat->thread, 0.1))
          {
             ecore_thread_cancel(priv->request.stat->thread);
             ecore_thread_wait(priv->request.stat->thread, 0.1);
          }
     }
   if (priv->request.stat_walk)
     {
        Ecore_Thread *walk = priv->request.stat_walk;

        if (!ecore_thread_wait(walk, 0.1))
          {
             ecore_thread_cancel(walk);
             ecore_thread_wait(walk, 0.1);
          }
     }

   _efl_io_model_efl_model_monitor_del(priv);

   // Unlink the object from the parent
   if (priv->info && priv->info->object)
     {
        efl_wref_del(priv->info->object, &priv->info->object);
        priv->info->object = NULL;
     }
   if (priv->request.del)
     {
        if (!ecore_thread_wait(priv->request.del->thread, 0.1))
          {
             ecore_thread_cancel(priv->request.del->thread);
             ecore_thread_wait(priv->request.del->thread, 0.1);
          }
     }
   if (priv->request.move)
     {
        if (!ecore_thread_wait(priv->request.move->thread, 0.1))
          {
             ecore_thread_cancel(priv->request.move->thread);
             ecore_thread_wait(priv->request.move->thread, 0.1);
          }
     }
}

#include "efl_io_model.eo.c"
