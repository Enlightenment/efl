#ifdef HAVE_CONFIG_H
# include <config.h>
#endif

#include <limits.h>
#include <Elementary.h>
#include "elm_priv.h"

// This class store the size information in a compressed array and unpack it
// when necessary. It does maintain a cache of up to 3 uncompressed slot.
// That cache could get dropped when the application is entering the 'pause'
// state.

#define EFL_UI_EXACT_MODEL_CONTENT 1024
#define EFL_UI_EXACT_MODEL_CONTENT_LENGTH (EFL_UI_EXACT_MODEL_CONTENT * sizeof (unsigned int))

// For now only vertical logic is implemented. Horizontal list and grid are not supported.

typedef struct _Efl_Ui_Exact_Model_Data Efl_Ui_Exact_Model_Data;
struct _Efl_Ui_Exact_Model_Data
{
   Efl_Ui_Exact_Model_Data *parent;

   struct {
      Eina_List *width;
      Eina_List *height;
   } compressed;

   struct {
      unsigned int width;
      unsigned int height;
   } total_size;
   // How many times the sizes were all forgotten
   unsigned int forgotten;

   struct {
      unsigned int *width;
      unsigned int *height;
      unsigned int start_offset;
      unsigned short usage;
      Eina_Bool defined : 1;
      struct {
         Eina_Bool width : 1;
         Eina_Bool height : 1;
      } decompressed;
      // Written to since it was expanded: what the compressed list has is older
      struct {
         Eina_Bool width : 1;
         Eina_Bool height : 1;
      } dirty;
   } slot[3];

   // A batch changed the count, and the count event that follows it is due
   Eina_Bool count_due : 1;
};

static void _efl_ui_exact_model_children_changed(void *data, const Efl_Event *event);
static void _efl_ui_exact_model_count_changed(void *data, const Efl_Event *event);

// Before anything that is told of the change (the view, the position manager),
// the sizes have to be where the rows now are.
//
// The callbacks of an object are called in the order of their priority value,
// the lowest first, and a priority is a short: the lowest value there is runs
// before any other, including the ones of EFL_CALLBACK_PRIORITY_BEFORE that the
// composite model and others use.
#define EFL_UI_EXACT_MODEL_FIRST SHRT_MIN

EFL_CALLBACKS_ARRAY_DEFINE(exact_model_callbacks,
                           { EFL_MODEL_EVENT_CHILDREN_CHANGED,
                             _efl_ui_exact_model_children_changed },
                           { EFL_MODEL_EVENT_CHILDREN_COUNT_CHANGED,
                             _efl_ui_exact_model_count_changed });

static Efl_Object *
_efl_ui_exact_model_efl_object_constructor(Eo *obj, Efl_Ui_Exact_Model_Data *pd)
{
   Eo *parent = efl_parent_get(obj);

   if (parent && efl_isa(parent, EFL_UI_EXACT_MODEL_CLASS))
     pd->parent = efl_data_scope_get(efl_parent_get(obj), EFL_UI_EXACT_MODEL_CLASS);

   obj = efl_constructor(efl_super(obj, EFL_UI_EXACT_MODEL_CLASS));
   // (only the root keeps sizes)
   if (obj && !pd->parent)
     {
        efl_event_callback_array_priority_add(obj, exact_model_callbacks(),
                                              EFL_UI_EXACT_MODEL_FIRST, pd);
     }
   return obj;
}

// The compressed block of zeros that fills the gaps is shared by every model,
// and is let go of with the last list that holds it. The count of the lists
// holding it is not atomic and not locked: it is only ever touched from the
// main loop, as the models themselves are.
static Eina_Binbuf *_zero_block = NULL;
static unsigned int _zero_block_users = 0;

static void
_efl_ui_exact_model_zero_unref(void)
{
   if (--_zero_block_users) return;
   eina_binbuf_free(_zero_block);
   _zero_block = NULL;
}

// For the tests: what the compression gives when it cannot is not otherwise to be had.
// While EFL_UI_EXACT_MODEL_STORE_FAIL is set (to anything), the stores fail, but only
// when EFL_RUN_IN_TREE is set as well (the marker of a run from the build tree, which
// an installed program has no reason to have): it is not a switch for a release. It is read
// where a block is stored (which is once per batch and block, or for a slot that is given
// up, and not per size, and next to a compression that costs far more than the lookup), and
// not once, so that a test can set it around the one call that has to fail.
static Eina_Bool
_efl_ui_exact_model_store_failed(void)
{
   return getenv("EFL_RUN_IN_TREE") && getenv("EFL_UI_EXACT_MODEL_STORE_FAIL");
}

// The list as it is when it could not be stored: the old list.
static Eina_List *
_efl_ui_exact_model_slot_compress(unsigned int list_index, Eina_List *compressed, unsigned int *buffer)
{
   Eina_Binbuf *z;
   Eina_Binbuf *cbuf;
   Eina_Binbuf *tbuf;
   Eina_List *l = NULL;

   if (_efl_ui_exact_model_store_failed()) return compressed;

   z = _zero_block;
   l = eina_list_nth_list(compressed, list_index);

   tbuf = eina_binbuf_manage_new((unsigned char *) buffer, EFL_UI_EXACT_MODEL_CONTENT_LENGTH, EINA_TRUE);
   if (!tbuf) return compressed;

   cbuf = emile_compress(tbuf, EMILE_LZ4, EMILE_COMPRESSOR_FAST);
   eina_binbuf_free(tbuf);
   if (!cbuf) return compressed;

   if (l)
     {
        // Replace older buffer by newer buffer
        tbuf = eina_list_data_get(l);
        eina_list_data_set(l, cbuf);
        if (tbuf != z) eina_binbuf_free(tbuf);
        else _efl_ui_exact_model_zero_unref();
        return compressed;
     }

   // Make sure the list has all the buffer up to the needed one filled with valid data
   if (eina_list_count(compressed) < list_index)
     {
        // Create the compressed zero buffer once.
        if (!z)
          {
             unsigned char *zmem;

             zmem = calloc(EFL_UI_EXACT_MODEL_CONTENT, sizeof (unsigned int));
             if (!zmem)
               {
                  eina_binbuf_free(cbuf);
                  return compressed;
               }

             tbuf = eina_binbuf_manage_new(zmem, EFL_UI_EXACT_MODEL_CONTENT_LENGTH, EINA_TRUE);
             if (!tbuf)
               {
                  eina_binbuf_free(cbuf);
                  free(zmem);
                  return compressed;
               }

             z = _zero_block = emile_compress(tbuf, EMILE_LZ4, EMILE_COMPRESSOR_FAST);

             eina_binbuf_free(tbuf);
             free(zmem);
             if (!z)
               {
                  eina_binbuf_free(cbuf);
                  return compressed;
               }
          }

        // Fill the list all the way to the needed index with buffer full of zero
        while (eina_list_count(compressed) < list_index)
          {
             compressed = eina_list_append(compressed, z);
             _zero_block_users++;
          }
     }

   return eina_list_append(compressed, cbuf);
}

static void
_efl_ui_exact_model_compressed_free(Eina_List *list)
{
   Eina_Binbuf *b;

   EINA_LIST_FREE(list, b)
     {
        if (b == _zero_block) _efl_ui_exact_model_zero_unref();
        else eina_binbuf_free(b);
     }
}

static void
_efl_ui_exact_model_efl_object_destructor(Eo *obj, Efl_Ui_Exact_Model_Data *pd)
{
   unsigned int i;

   // (only the root keeps sizes, its rows have none)
   _efl_ui_exact_model_compressed_free(pd->compressed.width);
   _efl_ui_exact_model_compressed_free(pd->compressed.height);
   pd->compressed.width = NULL;
   pd->compressed.height = NULL;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(pd->slot); i++)
     {
        free(pd->slot[i].width);
        free(pd->slot[i].height);
        pd->slot[i].width = NULL;
        pd->slot[i].height = NULL;
     }

   efl_destructor(efl_super(obj, EFL_UI_EXACT_MODEL_CLASS));
}

static unsigned int *
_efl_ui_exact_model_buffer_expand(unsigned int list_index, unsigned int *buffer, Eina_List *list)
{
   Eina_Binbuf *tmp;
   Eina_List *l = NULL;

   if (!buffer) buffer = malloc(EFL_UI_EXACT_MODEL_CONTENT_LENGTH);

   l = eina_list_nth_list(list, list_index);

   // Check if the data is in the list
   if (!l)
     {
        // Not found -> everything is assumed to be zero
        memset(buffer, 0, EFL_UI_EXACT_MODEL_CONTENT_LENGTH);
        return buffer;
     }

   // Found -> expand in buffer
   tmp = eina_binbuf_manage_new((unsigned char*) buffer, EFL_UI_EXACT_MODEL_CONTENT_LENGTH, EINA_TRUE);
   emile_expand(eina_list_data_get(l), tmp, EMILE_LZ4);
   eina_binbuf_free(tmp);

   return buffer;
}

static Eina_Bool _efl_ui_exact_model_block_store(Eina_List **compressed, Eina_List *l,
                                                 unsigned int block, unsigned int *buffer);
static void _efl_ui_exact_model_forget(Efl_Ui_Exact_Model_Data *root);

// Writes the slot back under the block it holds (not the one that evicts it),
// when it was written to, and leaves it holding nothing. False if it could not
// be stored: what the slot held is then lost, and the sizes are all forgotten.
static Eina_Bool
_efl_ui_exact_model_slot_commit(Efl_Ui_Exact_Model_Data *root, unsigned char found)
{
   unsigned int block = root->slot[found].start_offset;
   Eina_Bool ok = EINA_TRUE;

   if (!root->slot[found].defined) return EINA_TRUE;

   // (a slot that was only read has nothing to commit)
   if (root->slot[found].width &&
       root->slot[found].decompressed.width &&
       root->slot[found].dirty.width)
     ok = _efl_ui_exact_model_block_store(&root->compressed.width,
                                          eina_list_nth_list(root->compressed.width, block),
                                          block, root->slot[found].width);
   if (ok &&
       root->slot[found].height &&
       root->slot[found].decompressed.height &&
       root->slot[found].dirty.height)
     ok = _efl_ui_exact_model_block_store(&root->compressed.height,
                                          eina_list_nth_list(root->compressed.height, block),
                                          block, root->slot[found].height);
   root->slot[found].decompressed.width = EINA_FALSE;
   root->slot[found].decompressed.height = EINA_FALSE;
   root->slot[found].dirty.width = EINA_FALSE;
   root->slot[found].dirty.height = EINA_FALSE;
   if (!ok)
     {
        ERR("Could not store the sizes of the rows: they are all forgotten.");
        _efl_ui_exact_model_forget(root);
     }
   return ok;
}

static unsigned char
_efl_ui_exact_model_slot_find(Efl_Ui_Exact_Model_Data *root, unsigned int index,
                              Eina_Bool width_get, Eina_Bool height_get)
{
   unsigned char lookup;
   unsigned char found = EINA_C_ARRAY_LENGTH(root->slot);

   for (lookup = 0; lookup < EINA_C_ARRAY_LENGTH(root->slot); lookup++)
     {
        // Check if the slot has valid content
        if (!root->slot[lookup].defined)
          continue;
        // (start_offset is a block number, not a row index)
        if (root->slot[lookup].start_offset == index / EFL_UI_EXACT_MODEL_CONTENT)
          found = lookup;
        // Reduce usage to find unused slot.
        if (root->slot[lookup].usage > 0)
          root->slot[lookup].usage--;
     }

   // Do we need to find a new slot?
   if (found == EINA_C_ARRAY_LENGTH(root->slot))
     {
        found = 0;
        for (lookup = 0; lookup < EINA_C_ARRAY_LENGTH(root->slot); lookup++)
          {
             if (!root->slot[lookup].defined)
               {
                  // Found an empty slot, let's use that.
                  found = lookup;
                  break;
               }
             if (root->slot[lookup].usage < root->slot[found].usage)
               found = lookup;
          }

        // (a failed commit forgets everything, which leaves this slot empty too)
        _efl_ui_exact_model_slot_commit(root, found);

        root->slot[found].defined = EINA_TRUE;
        root->slot[found].decompressed.width = EINA_FALSE;
        root->slot[found].decompressed.height = EINA_FALSE;
        root->slot[found].dirty.width = EINA_FALSE;
        root->slot[found].dirty.height = EINA_FALSE;
        root->slot[found].start_offset = index / EFL_UI_EXACT_MODEL_CONTENT;
     }

   // Increase usage of the returned slot for now
   root->slot[found].usage++;

   // Unpack the data if requested
   if (width_get && !root->slot[found].decompressed.width)
     {
        root->slot[found].width = _efl_ui_exact_model_buffer_expand(root->slot[found].start_offset,
                                                                    root->slot[found].width,
                                                                    root->compressed.width);
        root->slot[found].decompressed.width = EINA_TRUE;
     }
   if (height_get && !root->slot[found].decompressed.height)
     {
        root->slot[found].height = _efl_ui_exact_model_buffer_expand(root->slot[found].start_offset,
                                                                     root->slot[found].height,
                                                                     root->compressed.height);
        root->slot[found].decompressed.height = EINA_TRUE;
     }

   return found;
}

// Stores the content of a block in the list node that holds it, or at the end
// of the list when it is the one after the last. False if it could not be
// compressed, and what was in the list is then what it was.
static Eina_Bool
_efl_ui_exact_model_block_store(Eina_List **compressed, Eina_List *l,
                                unsigned int block, unsigned int *buffer)
{
   Eina_Binbuf *old;
   Eina_Binbuf *tbuf;
   Eina_Binbuf *cbuf;

   if (!l)
     {
        unsigned int count = eina_list_count(*compressed);

        *compressed = _efl_ui_exact_model_slot_compress(block, *compressed, buffer);
        return eina_list_count(*compressed) > count;
     }

   if (_efl_ui_exact_model_store_failed()) return EINA_FALSE;
   tbuf = eina_binbuf_manage_new((unsigned char *) buffer,
                                 EFL_UI_EXACT_MODEL_CONTENT_LENGTH, EINA_TRUE);
   if (!tbuf) return EINA_FALSE;
   cbuf = emile_compress(tbuf, EMILE_LZ4, EMILE_COMPRESSOR_FAST);
   eina_binbuf_free(tbuf);
   if (!cbuf) return EINA_FALSE;

   old = eina_list_data_get(l);
   eina_list_data_set(l, cbuf);
   if (old != _zero_block)
     {
        eina_binbuf_free(old);
     }
   else
     {
        _efl_ui_exact_model_zero_unref();
     }
   return EINA_TRUE;
}

static void
_efl_ui_exact_model_block_load(Eina_List *l, unsigned int *buffer)
{
   Eina_Binbuf *tmp;

   if (!l)
     {
        memset(buffer, 0, EFL_UI_EXACT_MODEL_CONTENT_LENGTH);
        return;
     }
   tmp = eina_binbuf_manage_new((unsigned char *) buffer,
                                EFL_UI_EXACT_MODEL_CONTENT_LENGTH, EINA_TRUE);
   if (!tmp)
     {
        memset(buffer, 0, EFL_UI_EXACT_MODEL_CONTENT_LENGTH);
        return;
     }
   emile_expand(eina_list_data_get(l), tmp, EMILE_LZ4);
   eina_binbuf_free(tmp);
}

// The widest row of what the list holds (the total width is that of one row,
// as it is a vertical list that is kept). It is no wider than "known", so as
// soon as a row is that wide there is no need to look further: when the
// rows that are left are alike, nothing but the first block is expanded.
static unsigned int
_efl_ui_exact_model_width_max(Eina_List *compressed, unsigned int known)
{
   unsigned int buffer[EFL_UI_EXACT_MODEL_CONTENT];
   unsigned int max = 0, i;
   Eina_List *l;

   for (l = compressed; l; l = eina_list_next(l))
     {
        if (eina_list_data_get(l) == _zero_block) continue;
        _efl_ui_exact_model_block_load(l, buffer);
        for (i = 0; i < EFL_UI_EXACT_MODEL_CONTENT; i++)
          {
             if (!(buffer[i] & EFL_UI_EXACT_MODEL_MEASURED)) continue;
             max = MAX(max, buffer[i] & ~EFL_UI_EXACT_MODEL_MEASURED);
             if (max >= known) return max;
          }
     }
   return max;
}

// A block could not be compressed, or nothing says where the rows went: the
// lists are not in step with the rows. The sizes that are kept are of no use then
// and a size that is the one of another row is worse than none: they are all
// forgotten, and every row is one that nobody measured, as it was when the
// model was made. What the views do for those, they do again.
static void
_efl_ui_exact_model_forget(Efl_Ui_Exact_Model_Data *root)
{
   unsigned char i;

   _efl_ui_exact_model_compressed_free(root->compressed.width);
   _efl_ui_exact_model_compressed_free(root->compressed.height);
   root->compressed.width = NULL;
   root->compressed.height = NULL;
   root->total_size.width = 0;
   root->total_size.height = 0;
   root->forgotten++;
   // What the slots hold is not what the rows were told any more either
   for (i = 0; i < EINA_C_ARRAY_LENGTH(root->slot); i++)
     {
        root->slot[i].defined = EINA_FALSE;
        root->slot[i].usage = 0;
        root->slot[i].decompressed.width = EINA_FALSE;
        root->slot[i].decompressed.height = EINA_FALSE;
        root->slot[i].dirty.width = EINA_FALSE;
        root->slot[i].dirty.height = EINA_FALSE;
     }
}

static Eina_Bool
_efl_ui_exact_model_block_zero(const unsigned int *buffer)
{
   return !buffer[0] &&
     !memcmp(buffer, buffer + 1,
             (EFL_UI_EXACT_MODEL_CONTENT - 1) * sizeof (unsigned int));
}

/* Moves the sizes of one list through a batch. The rows below the block of the
   first one the batch touches stay where they are, so only the blocks from
   that one on are expanded, moved in one pass and stored again. What the
   removed rows had been told is added to "sum" and "measured", and "widest"
   is the biggest of them. False if the list could not be moved: it is then not
   in step with the rows and is not to be used. */
static Eina_Bool
_efl_ui_exact_model_list_follow(Eina_List **compressed, const Eina_Slice *steps,
                                unsigned long long *sum, unsigned int *measured,
                                unsigned int *widest)
{
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned int count = EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step);
   unsigned int blocks = eina_list_count(*compressed);
   unsigned int stored = blocks * EFL_UI_EXACT_MODEL_CONTENT;
   unsigned int lowest = UINT_MAX, rows, base, end, block, i, j, k;
   unsigned int *sizes;
   long long grown = 0, need = 0;
   Eina_List *l;

   for (i = 0; i < count; i++)
     {
        if (step[i].index < lowest) lowest = step[i].index;
        if (((long long) step[i].index + step[i].removed - grown) > need)
          need = (long long) step[i].index + step[i].removed - grown;
        grown += (long long) step[i].added - step[i].removed;
     }
   // Nothing but zeros is there, and zeros are what moves
   if (lowest >= stored) return EINA_TRUE;

   rows = MAX(stored, (unsigned int) need);
   base = lowest / EFL_UI_EXACT_MODEL_CONTENT;
   sizes = calloc(rows, sizeof (unsigned int));
   if (!sizes) return EINA_FALSE;
   for (l = eina_list_nth_list(*compressed, base), block = base; l; l = eina_list_next(l), block++)
     _efl_ui_exact_model_block_load(l, sizes + (block * EFL_UI_EXACT_MODEL_CONTENT));

   // One run of splices or one reorder at a time, to see what goes before it does
   for (i = 0; i < count; i = end)
     {
        Eina_Slice run;
        long long moved = 0;

        end = i + 1;
        while (!step[i].moved.len && (end < count) && !step[end].moved.len &&
               (step[end].index >= (step[end - 1].index + step[end - 1].added)))
          end++;
        for (j = i; (j < end) && !step[j].moved.len; j++)
          {
             // (where the rows the step removes are before the run is applied)
             unsigned int at = step[j].index - moved;

             for (k = at; (k < at + step[j].removed) && (k < rows); k++)
               {
                  unsigned int size = sizes[k] & ~EFL_UI_EXACT_MODEL_MEASURED;

                  if (!(sizes[k] & EFL_UI_EXACT_MODEL_MEASURED)) continue;
                  *sum += size;
                  *measured += 1;
                  *widest = MAX(*widest, size);
               }
             moved += (long long) step[j].added - step[j].removed;
          }
        run.len = (end - i) * sizeof (Efl_Model_Children_Step);
        run.mem = step + i;
        if (!efl_model_children_steps_apply(&run, (void **) &sizes, sizeof (unsigned int),
                                            &rows, NULL))
          goto on_error;
     }

   blocks = (rows + EFL_UI_EXACT_MODEL_CONTENT - 1) / EFL_UI_EXACT_MODEL_CONTENT;
   if (rows % EFL_UI_EXACT_MODEL_CONTENT)
     {
        unsigned int *grown_sizes;

        grown_sizes = realloc(sizes, blocks * EFL_UI_EXACT_MODEL_CONTENT_LENGTH);
        if (!grown_sizes) goto on_error;
        sizes = grown_sizes;
        memset(sizes + rows, 0,
               ((blocks * EFL_UI_EXACT_MODEL_CONTENT) - rows) * sizeof (unsigned int));
     }
   // (no block for what only holds zeros at the end)
   while ((blocks > base) &&
          _efl_ui_exact_model_block_zero(sizes + ((blocks - 1) * EFL_UI_EXACT_MODEL_CONTENT)))
     blocks--;

   for (block = base; block < blocks; block++)
     {
        unsigned int *buffer = sizes + (block * EFL_UI_EXACT_MODEL_CONTENT);

        l = eina_list_nth_list(*compressed, block);
        if (l && (eina_list_data_get(l) == _zero_block) &&
            _efl_ui_exact_model_block_zero(buffer))
          continue;
        if (!_efl_ui_exact_model_block_store(compressed, l, block, buffer))
          goto on_error;
     }
   while (eina_list_count(*compressed) > blocks)
     {
        l = eina_list_last(*compressed);
        if (eina_list_data_get(l) == _zero_block) _efl_ui_exact_model_zero_unref();
        else eina_binbuf_free(eina_list_data_get(l));
        *compressed = eina_list_remove_list(*compressed, l);
     }

   free(sizes);
   return EINA_TRUE;

 on_error:
   free(sizes);
   return EINA_FALSE;
}

// The first row from which on nothing is kept for any row, stored or expanded
static unsigned int
_efl_ui_exact_model_kept_end(const Efl_Ui_Exact_Model_Data *root)
{
   unsigned int blocks = MAX(eina_list_count(root->compressed.width),
                             eina_list_count(root->compressed.height));
   unsigned char i;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(root->slot); i++)
     if (root->slot[i].defined)
       blocks = MAX(blocks, root->slot[i].start_offset + 1);
   return blocks * EFL_UI_EXACT_MODEL_CONTENT;
}

// The sizes are kept by index: they follow their rows through the batch
static void
_efl_ui_exact_model_children_changed(void *data, const Efl_Event *event)
{
   Efl_Ui_Exact_Model_Data *root = data;
   const Eina_Slice *steps = event->info;
   const Efl_Model_Children_Step *step = steps->mem;
   unsigned long long height = 0, width = 0;
   unsigned int measured = 0, unused = 0, tallest = 0, widest = 0;
   unsigned int count = EINA_SLICE_COUNT(*steps, Efl_Model_Children_Step);
   unsigned int lowest = UINT_MAX, i;
   long long grown = 0;

   for (i = 0; i < count; i++)
     {
        grown += (long long) step[i].added - step[i].removed;
        lowest = MIN(lowest, step[i].index);
     }
   if (grown) root->count_due = EINA_TRUE;

   // Nothing is kept for the rows the batch moves, or for those after them
   if (lowest >= _efl_ui_exact_model_kept_end(root)) goto tell_average;

   // What is kept expanded in the slots has to be in the list to be moved
   for (i = 0; i < EINA_C_ARRAY_LENGTH(root->slot); i++)
     {
        // (a slot that could not be written is lost, and so is everything else)
        if (!_efl_ui_exact_model_slot_commit(root, i)) goto forgotten;
        root->slot[i].defined = EINA_FALSE;
        root->slot[i].usage = 0;
     }

   if (!_efl_ui_exact_model_list_follow(&root->compressed.width, steps,
                                        &width, &unused, &widest) ||
       !_efl_ui_exact_model_list_follow(&root->compressed.height, steps,
                                        &height, &measured, &tallest))
     {
        ERR("Could not store the sizes of the rows while moving them: they are all forgotten.");
        _efl_ui_exact_model_forget(root);
        goto forgotten;
     }

   root->total_size.height -= height;
   // The total width is the widest row: only when it left is it to be looked for again
   if (widest && (widest >= root->total_size.width))
     root->total_size.width = _efl_ui_exact_model_width_max(root->compressed.width,
                                                            root->total_size.width);

 tell_average:
   if (efl_isa(event->object, EFL_UI_AVERAGE_MODEL_CLASS))
     _efl_ui_average_model_children_changed(event->object, steps, height, measured);
   return;

   // (what was measured is gone: the average is told to start over)
 forgotten:
   height = 0;
   measured = 0;
   goto tell_average;
}

/* A count event that no batch came before: nothing says which row went where,
   and a size under the wrong row is worse than none. */
static void
_efl_ui_exact_model_count_changed(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Exact_Model_Data *root = data;
   unsigned char i;
   Eina_Bool kept;

   if (root->count_due)
     {
        root->count_due = EINA_FALSE;
        return;
     }

   kept = root->compressed.width || root->compressed.height;
   for (i = 0; i < EINA_C_ARRAY_LENGTH(root->slot); i++)
     kept |= root->slot[i].defined;
   if (kept) _efl_ui_exact_model_forget(root);
}

static Eina_Future *
_efl_ui_exact_model_efl_model_property_set(Eo *obj, Efl_Ui_Exact_Model_Data *pd,
                                           const char *property, Eina_Value *value)
{
   if (pd->parent)
    {
       if (eina_streq(property, _efl_model_property_selfw))
         {
            unsigned int index, size, old_value;
            unsigned char found;

            index = efl_composite_model_index_get(obj);
            // (no index: the row left while a slice held it, and has no slot)
            if (index == EFL_MODEL_INDEX_GONE)
              return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);
            found = _efl_ui_exact_model_slot_find(pd->parent, index, EINA_TRUE, EINA_FALSE);
            if (!eina_value_uint_convert(value, &size) || (size & EFL_UI_EXACT_MODEL_MEASURED))
              return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);
            old_value = pd->parent->slot[found].width[index % EFL_UI_EXACT_MODEL_CONTENT];
            pd->parent->slot[found].width[index % EFL_UI_EXACT_MODEL_CONTENT] =
              size | EFL_UI_EXACT_MODEL_MEASURED;
            pd->parent->slot[found].dirty.width = EINA_TRUE;
            // We succeeded so let's update the max total size width (As we only handle vertical list case at the moment)
            if (pd->parent->total_size.width < size)
              pd->parent->total_size.width = size;
            // The widest row that gets narrower: the total is looked for again, as when it leaves
            // (the sizes are in the blocks for that, and it is only done for that row)
            else if ((old_value & EFL_UI_EXACT_MODEL_MEASURED) &&
                     ((old_value & ~EFL_UI_EXACT_MODEL_MEASURED) >= pd->parent->total_size.width) &&
                     (size < pd->parent->total_size.width))
              {
                 unsigned char i;
                 Eina_Bool ok = EINA_TRUE;

                 // Every slot that was written to is stored first, as _shift does: the widths
                 // that are only in a slot are not in the blocks that are scanned
                 // (a slot that could not be stored forgets everything, the total with it)
                 for (i = 0; ok && (i < EINA_C_ARRAY_LENGTH(pd->parent->slot)); i++)
                   {
                      ok = _efl_ui_exact_model_slot_commit(pd->parent, i);
                   }
                 if (ok)
                   {
                      pd->parent->total_size.width =
                        _efl_ui_exact_model_width_max(pd->parent->compressed.width,
                                                      pd->parent->total_size.width);
                   }
              }
            return efl_loop_future_resolved(obj, eina_value_uint_init(size));
         }
       if (eina_streq(property, _efl_model_property_selfh))
         {
            unsigned int old_value;
            unsigned int index, size;
            unsigned char found;
            unsigned int *cell;

            index = efl_composite_model_index_get(obj);
            if (index == EFL_MODEL_INDEX_GONE)
              return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);
            found = _efl_ui_exact_model_slot_find(pd->parent, index, EINA_FALSE, EINA_TRUE);
            cell = &pd->parent->slot[found].height[index % EFL_UI_EXACT_MODEL_CONTENT];
            old_value = *cell & ~EFL_UI_EXACT_MODEL_MEASURED;
            if (!eina_value_uint_convert(value, &size) || (size & EFL_UI_EXACT_MODEL_MEASURED))
              return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_INCORRECT_VALUE);
            *cell = size | EFL_UI_EXACT_MODEL_MEASURED;
            pd->parent->slot[found].dirty.height = EINA_TRUE;
            // We succeeded so let's update the total size
            pd->parent->total_size.height += size - old_value;
            return efl_loop_future_resolved(obj, eina_value_uint_init(size));
         }
       // The following property are calculated by the model and so READ_ONLY
       if (eina_streq(property, _efl_model_property_totalh))
         {
            return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_READ_ONLY);
         }
       if (eina_streq(property, _efl_model_property_totalw))
         {
            return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_READ_ONLY);
         }
    }

   if (eina_streq(property, _efl_model_property_itemw))
     {
        // The exact model can not guess a general item size if asked
        // and should refuse to remember anything like that.
        return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_READ_ONLY);
     }
   if (eina_streq(property, _efl_model_property_itemh))
     {
        // The exact model can not guess a general item size if asked
        // and should refuse to remember anything like that.
        return efl_loop_future_rejected(obj, EFL_MODEL_ERROR_READ_ONLY);
     }

   return efl_model_property_set(efl_super(obj, EFL_UI_EXACT_MODEL_CLASS), property, value);
}

static Eina_Value *
_efl_ui_exact_model_efl_model_property_get(const Eo *obj, Efl_Ui_Exact_Model_Data *pd,
                                           const char *property)
{
   if (pd->parent)
     {
        if (eina_streq(property, _efl_model_property_selfw))
          {
             unsigned int index, size;
             unsigned char found;

             index = efl_composite_model_index_get(obj);
             // (no index: the row left while a slice held it, and has no size)
             if (index == EFL_MODEL_INDEX_GONE) return eina_value_error_new(EAGAIN);
             found = _efl_ui_exact_model_slot_find(pd->parent, index, EINA_TRUE, EINA_FALSE);
             size = pd->parent->slot[found].width[index % EFL_UI_EXACT_MODEL_CONTENT];
             // Not measured yet: not ready, as for a Homogeneous_Model, and not a size of 0.
             if (!(size & EFL_UI_EXACT_MODEL_MEASURED)) return eina_value_error_new(EAGAIN);
             return eina_value_uint_new(size & ~EFL_UI_EXACT_MODEL_MEASURED);
          }
        if (eina_streq(property, _efl_model_property_selfh))
          {
             unsigned int index, size;
             unsigned char found;

             index = efl_composite_model_index_get(obj);
             if (index == EFL_MODEL_INDEX_GONE) return eina_value_error_new(EAGAIN);
             found = _efl_ui_exact_model_slot_find(pd->parent, index, EINA_FALSE, EINA_TRUE);
             size = pd->parent->slot[found].height[index % EFL_UI_EXACT_MODEL_CONTENT];
             if (!(size & EFL_UI_EXACT_MODEL_MEASURED)) return eina_value_error_new(EAGAIN);
             return eina_value_uint_new(size & ~EFL_UI_EXACT_MODEL_MEASURED);
          }
     }
   if (eina_streq(property, _efl_model_property_totalh))
     {
        return eina_value_uint_new(pd->total_size.height);
     }
   if (eina_streq(property, _efl_model_property_totalw))
     {
        return eina_value_uint_new(pd->total_size.width);
     }
   if (eina_streq(property, _efl_model_property_itemw))
     {
        // The exact model can not guess a general item size if asked.
        return eina_value_error_new(EAGAIN);
     }
   if (eina_streq(property, _efl_model_property_itemh))
     {
        // The exact model can not guess a general item size if asked.
        return eina_value_error_new(EAGAIN);
     }
   return efl_model_property_get(efl_super(obj, EFL_UI_EXACT_MODEL_CLASS), property);
}

/* The Exact_Model under the models the view wraps its own around, or NULL.

   Only wrappers that keep the index of a row are walked through: a Boolean_Model
   (the Select_Model) and a Size_Model (the Homogeneous_Model and the
   Average_Model). Any other model (a Filter_Model, say) may
   number a row differently than the Exact_Model under it does, and the
   sizes are kept under the index of the Exact_Model. */
Efl_Model *
_efl_ui_exact_model_find(Efl_Model *model)
{
   while (model && !efl_isa(model, EFL_UI_EXACT_MODEL_CLASS))
     {
        if (!efl_isa(model, EFL_BOOLEAN_MODEL_CLASS) &&
            !efl_isa(model, EFL_UI_SIZE_MODEL_CLASS))
          return NULL;
        model = efl_ui_view_model_get(model);
     }
   return model;
}

/* How many times every size was given up (when they could not be moved), for
   a model that keeps what it was told by itself to do the same. */
unsigned int
_efl_ui_exact_model_forgotten_get(const Efl_Model *exact)
{
   Efl_Ui_Exact_Model_Data *root = efl_data_scope_get(exact, EFL_UI_EXACT_MODEL_CLASS);

   return (root && !root->parent) ? root->forgotten : 0;
}

/* The size of a row as it was told to the model, without the row itself:
   the view asks for rows it has let go of and cannot wait for them. */
Eina_Bool
_efl_ui_exact_model_row_size_get(Efl_Model *exact, unsigned int index, Eina_Size2D *size)
{
   Efl_Ui_Exact_Model_Data *root = efl_data_scope_get(exact, EFL_UI_EXACT_MODEL_CLASS);
   unsigned int w, h;
   unsigned char found;

   if (!root || root->parent) return EINA_FALSE;

   found = _efl_ui_exact_model_slot_find(root, index, EINA_TRUE, EINA_TRUE);
   w = root->slot[found].width[index % EFL_UI_EXACT_MODEL_CONTENT];
   h = root->slot[found].height[index % EFL_UI_EXACT_MODEL_CONTENT];
   if (!(w & EFL_UI_EXACT_MODEL_MEASURED) || !(h & EFL_UI_EXACT_MODEL_MEASURED))
     return EINA_FALSE;
   size->w = w & ~EFL_UI_EXACT_MODEL_MEASURED;
   size->h = h & ~EFL_UI_EXACT_MODEL_MEASURED;
   return EINA_TRUE;
}

#include "efl_ui_exact_model.eo.c"
