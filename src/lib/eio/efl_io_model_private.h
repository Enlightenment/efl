#ifndef _EFL_IO_MODEL_PRIVATE_H
#define _EFL_IO_MODEL_PRIVATE_H

#define PROP_LIST_SIZE 8

typedef struct _Efl_Io_Model_Data                 Efl_Io_Model_Data;
typedef struct _Efl_Io_Model_Filter                Efl_Io_Model_Filter;

/* What decides whether an entry is listed.
 *
 * Read from two places the model does not control: the eio worker running the
 * listing, which refuses entries before they are ever gathered, and every
 * child model, which lists its own directory the way its parent did. Either
 * can still be reading when the model goes, so everyone reading it holds a
 * reference. Counted without a lock because both ends are the main loop: a
 * worker's thread-local data is freed by _ecore_thread_handler, which ecore
 * hands to the loop once the thread is out.
 */
struct _Efl_Io_Model_Filter
{
   /* Code tier: arbitrary logic, run in the listing thread. */
   Efl_Io_Filter_Func cb;
   Eina_Free_Cb free;
   void *data;

   /* Data tier: the same decision expressed as criteria, which is what a
      binding that cannot run code off the main loop can still use. */
   Eina_Array *patterns; /* Eina_Stringshare */
   Efl_Io_Listing_Content content;
   int ref;
   Eina_Bool hidden_visible : 1;
};
typedef struct _Efl_Io_Model_Info                 Efl_Io_Model_Info;
typedef struct _Efl_Io_Model_Monitored            Efl_Io_Model_Monitored;

// What the monitor reported, waiting to be applied with what came with it
struct _Efl_Io_Model_Monitored
{
   Eina_Stringshare *path;
   Eina_File_Type type;
   Eina_Bool removed : 1;
};

typedef struct _Efl_Io_Model_Monitor_Data         Efl_Io_Model_Monitor_Data;
struct _Efl_Io_Model_Monitor_Data
{
   Ecore_Event_Handler *ecore_child_add_handler[3];
   Ecore_Event_Handler *ecore_child_del_handler[3];
   int mon_event_child_add[3]; /**< plus EIO_MONITOR_ERROR */
   int mon_event_child_del[3]; /**< plus EIO_MONITOR_ERROR */
};

// FIXME: Would be more efficient to introduce an Eina_Path that assemble
// an array of stringshare instead of using one mega stringshare directly.

struct _Efl_Io_Model_Info
{
   Eina_Stringshare *path;
   Eo *object;

   size_t path_length;
   size_t name_length;
   size_t name_start;

   Eina_File_Type type;

   /* Where the entry was before the sort going on moved it, or where a new
      one went. */
   unsigned int position;

   /* What readdir could not say, filled in by the stat walk a sort starts
      when one of its keys needs it. NULL until then, and still NULL after
      it if the entry went away or could not be read -- which is what
      stat_tried is for, so the walk is not run again for it. */
   Eina_Stat *st;

   Eina_Bool parent_ref : 1;
   Eina_Bool child_ref : 1;
   Eina_Bool stat_tried : 1;
};

struct _Efl_Io_Model_Data
{
   Eina_Stringshare *path;

   Efl_Io_Model_Info *info;
   Eina_Array *sort_keys;   /* Efl_Model_Sort_Key *, most significant first: the order in use */
   Eina_Array *sort_keys_described; /* what sort_key_append said, in use after sort_update */
   Eina_Stat *st;
   Eina_Stringshare *mime_type;

   struct {
      Eio_File *stat; // Move to use efl.io.manager.stat
      Eina_Future *listing; // Move to use efl.io.manager.direct_ls
      Eio_File *move;
      Eio_File *del;
      Eina_Future *mime;
      Ecore_Thread *stat_walk;
   } request;

   /* Shared, not copied: a child model reads the same filter its parent
      does, and so does the worker thread doing the listing. See
      Efl_Io_Model_Filter. */
   Efl_Io_Model_Filter *filter;

   Efl_Io_Model_Monitor_Data mon;

   Eio_Monitor *monitor; // Notification stuff
   Eina_List *monitored; // Efl_Io_Model_Monitored, in the order reported
   Eina_Hash *monitored_added; // path -> the node of its creation in monitored
   // FIXME: would be interesting to figure a more efficient structure for holding files
   Eina_List *parent;
   Eina_List *files; // Efl_Io_Model_Info
   Eina_Hash *by_path; // the same entries, to answer "have I got this one already"
   Efl_Model_Children_Changes changes; // of files, not told of yet

   Eina_Error error;

   Eina_Bool listed : 1;
   Eina_Bool sort_dirty : 1; /**< entries arrived since the last ordering */
   Eina_Bool count_announced : 1; /**< a count event was raised for the children */
   Eina_Bool applying : 1; /**< what the monitor reported is being applied */
};

#endif
