#include <assert.h>

#include "evas_common_private.h" /* Includes evas_bidi_utils stuff. */
#include "evas_private.h"

#define MY_CLASS EFL_CANVAS_TEXTGRID_CLASS

#define MY_CLASS_NAME "Efl_Canvas_Textgrid"

/* private magic number for textgrid objects */
static const char o_type[] = "textgrid";

/* private struct for line object internal data */
typedef struct _Evas_Textgrid_Data         Evas_Textgrid_Data;
/* Alias used by the Eolian-generated .eo.c code */
typedef struct _Evas_Textgrid_Data         Efl_Canvas_Textgrid_Data;
typedef struct _Evas_Object_Textgrid_Cell  Evas_Object_Textgrid_Cell;
typedef struct _Evas_Object_Textgrid_Color Evas_Object_Textgrid_Color;

typedef struct _Evas_Object_Textgrid_Row   Evas_Object_Textgrid_Row;
typedef struct _Evas_Object_Textgrid_Rect  Evas_Object_Textgrid_Rect;
typedef struct _Evas_Object_Textgrid_Text  Evas_Object_Textgrid_Text;
typedef struct _Evas_Object_Textgrid_Line  Evas_Object_Textgrid_Line;

/* Key for the per-(font_instance, codepoint run) text_props cache */
typedef struct _Evas_Textgrid_Cache_Key Evas_Textgrid_Cache_Key;
struct _Evas_Textgrid_Cache_Key
{
   Evas_Font_Instance *fi;
   unsigned int        len;
   Eina_Unicode        cp[1]; /* len entries */
};

#define TEXTGRID_CACHE_KEY_SIZE(len_) \
   ((int)(sizeof(Evas_Textgrid_Cache_Key) + \
          (((unsigned int)(len_) - 1) * sizeof(Eina_Unicode))))

/* Bound on cached entries, checked when storing a run.  Only pathological
 * content reaches it, so a wholesale flush is enough; no LRU. */
#define TEXTGRID_CACHE_MAX 4096

/* Longest run offered to the shaper, to bound the cache key size. */
#define TEXTGRID_LIGA_RUN_MAX 32

/* Cached in place of the props of a run that would break the grid. */
static Evas_Text_Props _textgrid_run_rejected;
#define TEXTGRID_RUN_REJECTED (&_textgrid_run_rejected)

/* Script and font instance of a single codepoint in a style, so that a
 * cell does not walk the font set and the script tables every time it is
 * drawn.  Direct mapped.  An entry is valid while its generation is the
 * grid's: the generation moves on when the font sets change (see
 * _textgrid_cache_invalidate()), which drops every entry at once.  The
 * font set itself is not kept: its address can be reused by another set. */
#define TEXTGRID_RUN_MEMO_SIZE 256

typedef struct _Evas_Textgrid_Run_Memo Evas_Textgrid_Run_Memo;
struct _Evas_Textgrid_Run_Memo
{
   Evas_Font_Instance *fi;
   Eina_Unicode        cp;
   Evas_Script_Type    script;
   unsigned int        generation; /* 0: unused */
   unsigned char       style; /* bold | italic << 1 */
};

/* Ligature state, allocated only while ligatures are enabled */
typedef struct _Evas_Textgrid_Liga Evas_Textgrid_Liga;
struct _Evas_Textgrid_Liga
{
   /* Codepoints of the normal font that can take part in a substitution */
   Evas_Font_Liga_Triggers  triggers;
   /* Scratch for one run and its cache key, sized for a full row */
   Eina_Unicode            *run;
   Evas_Textgrid_Cache_Key *key;
   int                      scratch_w;
   Eina_Bool                avail;
};

struct _Evas_Object_Textgrid_Color
{
   unsigned char r, g, b, a;
};

struct _Evas_Textgrid_Data
{
   struct {
      int                         w, h;
      int                         char_width;
      int                         char_height;
      Evas_Object_Textgrid_Row   *rows;
      Evas_Textgrid_Cell         *cells;
      Evas_Textgrid_Truecolor    *truecolors;

      const char                 *font_source;
      const char                 *font_name;
      Evas_Font_Size              font_size;
      Evas_Font_Description      *font_description_normal;

      Efl_Text_Font_Bitmap_Scalable bitmap_scalable;
   } cur, prev;

   int                            ascent;
   int                            line_thickness;

   Evas_Font_Set                 *font_normal;
   Evas_Font_Set                 *font_bold;
   Evas_Font_Set                 *font_italic;
   Evas_Font_Set                 *font_bolditalic;

   Evas_Font_Props                font_props;

   /* Cache: (fi, codepoint) -> heap-allocated Evas_Text_Props.
    * Each cached entry holds one content ref.  On cache hit the row's copy
    * takes its own independent ref via evas_common_text_props_content_copy_and_ref. */
   Eina_Hash                     *text_props_cache;

   Evas_Textgrid_Run_Memo        *run_memo; /* TEXTGRID_RUN_MEMO_SIZE, lazy */
   unsigned int                   run_memo_generation; /* never 0 */

   Evas_Textgrid_Liga            *liga; /* NULL when ligatures are off */

   /* Cell backgrounds: one premultiplied ARGB pixel per cell, drawn as a
    * single image scaled up to the grid with nearest filtering.  The
    * pixels outlive the engine image, which wraps them without a copy
    * and is recreated from them when the engine drops it.  Where the
    * image cannot do the job (see _textgrid_bg_rects_wanted()) the
    * backgrounds are drawn as rects instead, one per run of cells of
    * the same color. */
   struct {
      DATA32                     *pixels;
      void                       *image;
      Eina_Bool                   rects;
      Eina_Bool                   image_failed;
      int                         runs; /* sum of the rows' bg_runs */
   } bg;

   unsigned int                   changed : 1;
   unsigned int                   core_change : 1;
   unsigned int                   row_change : 1;
   unsigned int                   pal_change : 1;
   unsigned int                   truecolor_enabled : 1;

   /* Flat palettes, at the end so that the hot fields above keep their
    * offsets: no per-color mallocs and no Eina_Array indirection in the
    * render loop, just a bounds check and an indexed load.  The counts
    * are separate so that entries above them (holes) are zeroed, like
    * the calloc'ed filler entries of the old array of pointers. */
   Evas_Object_Textgrid_Color palette_standard[256];
   Evas_Object_Textgrid_Color palette_extended[256];
   unsigned short             palette_standard_count;
   unsigned short             palette_extended_count;
};

struct _Evas_Object_Textgrid_Row
{
   int ch1, ch2; // change region, -1 == none
   int bg_runs; // runs of same-colored backgrounds, what rects would take
   int rects_num, texts_num, lines_num;
   int rects_alloc, texts_alloc, lines_alloc;
   Evas_Object_Textgrid_Rect *rects; // only filled when bg is drawn as rects
   Evas_Object_Textgrid_Text *texts; // text
   Evas_Object_Textgrid_Line *lines; // underlines, strikethroughs, overlines
};

struct _Evas_Object_Textgrid_Rect
{
   unsigned char r, g, b, a;
   int x, w;
};

struct _Evas_Object_Textgrid_Text
{
   Evas_Text_Props text_props;
   unsigned char r, g, b, a;
   int           x      : 30;
   unsigned char bold   :  1;
   unsigned char italic :  1;
};

struct _Evas_Object_Textgrid_Line
{
   unsigned char r, g, b, a;
   int x, w, y, th;
};

/* Resolve a palette index to its color.  All 256 entries of both
 * palettes are always valid: entries that were never set are zeroed
 * (alpha 0), so the render loop needs no bounds check - alpha 0
 * already means "no color".  The counts are only used by the public
 * palette_get(), to keep its "entry not set" semantics. */
static inline const Evas_Object_Textgrid_Color *
_textgrid_palette_color_get(const Evas_Textgrid_Data *o,
                            Eina_Bool extended, unsigned char idx)
{
   const Evas_Object_Textgrid_Color *pal = extended ? o->palette_extended
                                                    : o->palette_standard;

   return &(pal[idx]);
}

/* private methods for textgrid objects */
static void evas_object_textgrid_init(Evas_Object *eo_obj);
static void evas_object_textgrid_render(Evas_Object *eo_obj,
                                        Evas_Object_Protected_Data *obj,
                                        void *type_private_data,
                                        void *engine, void *output, void *context, void *surface,
                                        int x, int y, Eina_Bool do_async);
static void evas_object_textgrid_render_pre(Evas_Object *eo_obj,
					    Evas_Object_Protected_Data *obj,
					    void *type_private_data);
static void evas_object_textgrid_render_post(Evas_Object *eo_obj,
					     Evas_Object_Protected_Data *obj,
					     void *type_private_data);

static void *evas_object_textgrid_engine_data_get(Evas_Object *eo_obj);

static int evas_object_textgrid_is_opaque(Evas_Object *eo_obj,
					  Evas_Object_Protected_Data *obj,
					  void *type_private_data);
static int evas_object_textgrid_was_opaque(Evas_Object *eo_obj,
					   Evas_Object_Protected_Data *obj,
					   void *type_private_data);

static const Evas_Object_Func object_func =
{
   /* methods (compulsory) */
   NULL,
   evas_object_textgrid_render,
   evas_object_textgrid_render_pre,
   evas_object_textgrid_render_post,
   evas_object_textgrid_engine_data_get,
   /* these are optional. NULL = nothing */
   NULL,
   NULL,
   evas_object_textgrid_is_opaque,
   evas_object_textgrid_was_opaque,
   NULL,
   NULL,
   NULL,
   NULL,
   NULL,
   NULL,
   NULL // render_prepare
};

/* --- text_props cache helpers --- */

static int
_textgrid_cache_key_length(const Evas_Textgrid_Cache_Key *key)
{
   return TEXTGRID_CACHE_KEY_SIZE(key->len);
}

static int
_textgrid_cache_key_cmp(const Evas_Textgrid_Cache_Key *a,
                        int                            a_len EINA_UNUSED,
                        const Evas_Textgrid_Cache_Key *b,
                        int                            b_len EINA_UNUSED)
{
   unsigned int i;

   /* Not memcmp: eina_hash copies the key verbatim, padding included. */
   if (a->fi != b->fi)
     return (a->fi < b->fi) ? -1 : 1;
   if (a->len != b->len)
     return (a->len < b->len) ? -1 : 1;
   for (i = 0; i < a->len; i++)
     {
        if (a->cp[i] != b->cp[i])
          return (a->cp[i] < b->cp[i]) ? -1 : 1;
     }
   return 0;
}

/* MurmurHash3 64-bit finalizer */
static inline uint64_t
_textgrid_fmix64(uint64_t k)
{
   k ^= k >> 33;
   k *= UINT64_C(0xff51afd7ed558ccd);
   k ^= k >> 33;
   k *= UINT64_C(0xc4ceb9fe1a85ec53);
   k ^= k >> 33;
   return k;
}

static int
_textgrid_cache_key_hash(const Evas_Textgrid_Cache_Key *key,
                         int                            key_len EINA_UNUSED)
{
   /* Mix the whole pointer before truncating to int, so font instances
    * differing only in their upper 32 bits do not collide. */
   uint64_t h = _textgrid_fmix64((uint64_t)(uintptr_t)key->fi);
   unsigned int i;

   for (i = 0; i < key->len; i++)
     h = _textgrid_fmix64(h ^ key->cp[i]);
   return (int)(unsigned int)h;
}

static void
_textgrid_cache_entry_free(void *data)
{
   Evas_Text_Props *props = data;

   if (props == TEXTGRID_RUN_REJECTED) return;
   evas_common_text_props_content_unref(props);
   free(props);
}

static Eina_Hash *
_textgrid_cache_new(void)
{
   return eina_hash_new(EINA_KEY_LENGTH(_textgrid_cache_key_length),
                        EINA_KEY_CMP(_textgrid_cache_key_cmp),
                        EINA_KEY_HASH(_textgrid_cache_key_hash),
                        _textgrid_cache_entry_free,
                        5);
}

static void
_textgrid_cache_invalidate(Evas_Textgrid_Data *o)
{
   if (o->text_props_cache)
     eina_hash_free_buckets(o->text_props_cache);
   if (++o->run_memo_generation == 0)
     {
        /* wrapped: entries of an old generation could look valid again */
        if (o->run_memo)
          memset(o->run_memo, 0,
                 TEXTGRID_RUN_MEMO_SIZE * sizeof(Evas_Textgrid_Run_Memo));
        o->run_memo_generation = 1;
     }
}

static Eina_Bool
_textgrid_cache_run_collect(const Eina_Hash *hash EINA_UNUSED,
                            const void *key, void *data EINA_UNUSED,
                            void *fdata)
{
   const Evas_Textgrid_Cache_Key *k = key;

   if (k->len > 1) eina_array_push(fdata, (void *)key);
   return EINA_TRUE;
}

/* Drop the run entries, keeping the single cells. */
static void
_textgrid_cache_runs_drop(Evas_Textgrid_Data *o)
{
   Eina_Array *keys;
   unsigned int i;

   if (!o->text_props_cache) return;
   keys = eina_array_new(16);
   if (!keys)
     {
        _textgrid_cache_invalidate(o);
        return;
     }
   /* eina_hash cannot delete while iterating: collect first. */
   eina_hash_foreach(o->text_props_cache, _textgrid_cache_run_collect, keys);
   for (i = 0; i < eina_array_count(keys); i++)
     eina_hash_del_by_key(o->text_props_cache, eina_array_data_get(keys, i));
   eina_array_free(keys);
}

static void
_textgrid_liga_scratch_free(Evas_Textgrid_Liga *liga)
{
   free(liga->run);
   liga->run = NULL;
   free(liga->key);
   liga->key = NULL;
   liga->scratch_w = 0;
}

/* Grow the run scratch to @p w cells. */
static Eina_Bool
_textgrid_liga_scratch_resize(Evas_Textgrid_Liga *liga, int w)
{
   Eina_Unicode *run;
   Evas_Textgrid_Cache_Key *key;

   if (w < 1) w = 1;
   if (liga->scratch_w >= w) return EINA_TRUE;

   run = realloc(liga->run, w * sizeof(Eina_Unicode));
   if (!run) goto err;
   liga->run = run;

   key = realloc(liga->key, TEXTGRID_CACHE_KEY_SIZE(w));
   if (!key) goto err;
   /* Zero the padding after len: eina_hash copies the key verbatim. */
   memset(key, 0, TEXTGRID_CACHE_KEY_SIZE(w));
   liga->key = key;

   liga->scratch_w = w;
   return EINA_TRUE;

err:
   /* scratch_w must never overstate the scratch size. */
   _textgrid_liga_scratch_free(liga);
   return EINA_FALSE;
}

static void
_textgrid_liga_free(Evas_Textgrid_Data *o)
{
   if (!o->liga) return;
   evas_common_font_ot_ligature_triggers_clear(&(o->liga->triggers));
   _textgrid_liga_scratch_free(o->liga);
   free(o->liga);
   o->liga = NULL;
}

/* Walks the cmap: call on font load or when ligatures get enabled only. */
static void
_textgrid_liga_triggers_load(Evas_Object_Protected_Data *obj,
                             Evas_Textgrid_Data *o)
{
   Eina_Unicode W[2] = { 'O', 0 };
   Evas_Font_Instance *script_fi = NULL;
   Evas_Font_Instance *cur_fi = NULL;

   evas_common_font_ot_ligature_triggers_clear(&(o->liga->triggers));
   o->liga->avail = EINA_FALSE;
   if (!o->font_normal) return;
   ENFN->font_run_end_get(ENC, o->font_normal, &script_fi, &cur_fi,
                          evas_common_language_script_type_get(W, 1), W, 1);
   if (cur_fi)
     o->liga->avail =
        evas_common_font_ot_ligature_triggers_get((RGBA_Font_Int *)cur_fi,
                                                  &(o->liga->triggers));
}

/* --- end text_props cache helpers --- */

/* all nice and private */
static void
evas_object_textgrid_init(Evas_Object *eo_obj)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   /* set up methods (compulsory) */
   obj->func = &object_func;
   obj->private_data = efl_data_ref(eo_obj, MY_CLASS);
   obj->type = o_type;

   Efl_Canvas_Textgrid_Data *o = obj->private_data;
   o->prev.bitmap_scalable = o->cur.bitmap_scalable = EFL_TEXT_FONT_BITMAP_SCALABLE_COLOR;
   o->prev = o->cur;
   /* Unset palette entries stay zeroed (alpha 0 = no color) for the
    * whole life of the object, so the render loop can index the
    * palettes without a bounds check. */
   memset(o->palette_standard, 0, sizeof(o->palette_standard));
   memset(o->palette_extended, 0, sizeof(o->palette_extended));
   o->text_props_cache = _textgrid_cache_new();
   o->run_memo_generation = 1;
   o->bg.rects = EINA_TRUE;
}

/* Reset a row for reuse without freeing its backing arrays.
 * This is the hot path: called every dirty-row per frame.
 * Arrays survive with their current alloc; only _num counters are zeroed.
 * text_props content refs are released because new render will re-create them. */
static void
evas_object_textgrid_row_reset(Evas_Textgrid_Data *o EINA_UNUSED,
                               Evas_Object_Textgrid_Row *r)
{
   int i;

   if (r->texts)
     {
        for (i = 0; i < r->texts_num; i++)
          evas_common_text_props_content_unref(&(r->texts[i].text_props));
     }
   r->texts_num = 0;
   r->rects_num = 0;
   r->lines_num = 0;
}

/* Fully free a row's arrays and reset all counters/alloc fields.
 * This is the teardown path: called on grid resize and object destruction. */
static void
evas_object_textgrid_row_clear(Efl_Canvas_Textgrid_Data *o EINA_UNUSED,
                               Evas_Object_Textgrid_Row *r)
{
   int i;

   if (r->rects)
     {
        free(r->rects);
        r->rects = NULL;
        r->rects_num = 0;
        r->rects_alloc = 0;
     }
   if (r->texts)
     {
        for (i = 0; i < r->texts_num; i++)
          evas_common_text_props_content_unref(&(r->texts[i].text_props));
        free(r->texts);
        r->texts = NULL;
        r->texts_num = 0;
        r->texts_alloc = 0;
     }
   if (r->lines)
     {
        free(r->lines);
        r->lines = NULL;
        r->lines_num = 0;
        r->lines_alloc = 0;
     }
}

static void
evas_object_textgrid_rows_clear(Evas_Object *eo_obj)
{
   int i;

   Efl_Canvas_Textgrid_Data *o = efl_data_scope_get(eo_obj, MY_CLASS);
   if (!o->cur.rows) return;
   for (i = 0; i < o->cur.h; i++)
     {
        evas_object_textgrid_row_clear(o, &(o->cur.rows[i]));
        o->cur.rows[i].ch1 = 0;
        o->cur.rows[i].ch2 = o->cur.w - 1;
     }
}

/* Mark all rows dirty without freeing their backing arrays.
 * Use this on font/palette changes where rows survive intact but must be
 * fully re-rendered: backing arrays keep their pre-sized capacity, so the
 * next render's row_text_append never needs to realloc on a steady-state grid.
 * Use rows_clear (full teardown) only when the row array itself is being freed. */
static void
evas_object_textgrid_rows_reset(Evas_Object *eo_obj)
{
   int i;

   Evas_Textgrid_Data *o = efl_data_scope_get(eo_obj, MY_CLASS);
   if (!o->cur.rows) return;
   for (i = 0; i < o->cur.h; i++)
     {
        evas_object_textgrid_row_reset(o, &(o->cur.rows[i]));
        o->cur.rows[i].ch1 = 0;
        o->cur.rows[i].ch2 = o->cur.w - 1;
     }
}

static void
_textgrid_bg_image_free(Evas_Object_Protected_Data *obj, Evas_Textgrid_Data *o)
{
   o->bg.image_failed = EINA_FALSE;
   if (!o->bg.image) return;
   if ((obj->layer) && (obj->layer->evas) && (ENC))
     ENFN->image_free(ENC, o->bg.image);
   o->bg.image = NULL;
}

/* Called when the engine is about to drop its images: the pixels are
 * kept, the next render wraps them in a new image.  What the engine
 * drew from the old one is gone with its surface, so redraw it all. */
void
evas_object_textgrid_engine_image_unset(Evas_Object *eo_obj)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   Evas_Textgrid_Data *o = efl_data_scope_get(eo_obj, MY_CLASS);

   _textgrid_bg_image_free(obj, o);
   o->changed = 1;
   o->pal_change = 1;
   evas_object_change(eo_obj, obj);
}

static void
evas_object_textgrid_free(Evas_Object *eo_obj, Evas_Object_Protected_Data *obj)
{
   Efl_Canvas_Textgrid_Data *o = efl_data_scope_get(eo_obj, MY_CLASS);

   /* free obj */
   _textgrid_bg_image_free(obj, o);
   free(o->bg.pixels);
   o->bg.pixels = NULL;
   evas_object_textgrid_rows_clear(eo_obj);
   if (o->cur.rows) free(o->cur.rows);
   if (o->cur.font_name) eina_stringshare_del(o->cur.font_name);
   if (o->cur.font_source) eina_stringshare_del(o->cur.font_source);

   if (o->cur.font_description_normal)
     evas_font_desc_unref(o->cur.font_description_normal);
   evas_font_props_clear(&o->font_props);
   if (o->font_normal) evas_font_free(o->font_normal);
   if (o->font_bold) evas_font_free(o->font_bold);
   if (o->font_italic) evas_font_free(o->font_italic);
   if (o->font_bolditalic) evas_font_free(o->font_bolditalic);

   if (o->cur.cells) free(o->cur.cells);
   if (o->cur.truecolors) free(o->cur.truecolors);

   if (o->text_props_cache)
     {
        eina_hash_free(o->text_props_cache);
        o->text_props_cache = NULL;
     }
   free(o->run_memo);
   o->run_memo = NULL;
   _textgrid_liga_free(o);
}

EOLIAN static void
_efl_canvas_textgrid_efl_object_destructor(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o EINA_UNUSED)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   evas_object_textgrid_free(eo_obj, obj);
   efl_data_unref(eo_obj, obj->private_data);
   efl_destructor(efl_super(eo_obj, MY_CLASS));
}

static void
evas_object_textgrid_row_rect_append(Evas_Object_Textgrid_Row *row,
                                     int x, int w,
                                     int r, int g, int b, int a)
{
   row->rects_num++;
   if (row->rects_num > row->rects_alloc)
     {
        Evas_Object_Textgrid_Rect *t;

        row->rects_alloc += 8; // dont expect many rects per line
        t = realloc(row->rects, sizeof(Evas_Object_Textgrid_Rect) * row->rects_alloc);
        if (!t)
          {
             row->rects_num--;
             return;
          }
        row->rects = t;
     }
   row->rects[row->rects_num - 1].x = x;
   row->rects[row->rects_num - 1].w = w;
   row->rects[row->rects_num - 1].r = r;
   row->rects[row->rects_num - 1].g = g;
   row->rects[row->rects_num - 1].b = b;
   row->rects[row->rects_num - 1].a = a;
}

static Evas_Font_Set *
_textgrid_font_get(Efl_Canvas_Textgrid_Data *o,
                   Eina_Bool is_bold,
                   Eina_Bool is_italic)
{
   if ((!is_bold) && (!is_italic))
     return o->font_normal;
   /* bold */
   else if ((is_bold) && (!is_italic))
     {
        if (o->font_bold)
          return o->font_bold;
        else
          return o->font_normal;
     }
   /* italic */
   else if ((!is_bold) && (is_italic))
     {
        if (o->font_italic)
          return o->font_italic;
        else
          return o->font_normal;
     }
   /* bolditalic */
   else
     {
        if (o->font_bolditalic)
          return o->font_bolditalic;
        else if (o->font_italic)
          return o->font_italic;
        else if (o->font_bold)
          return o->font_bold;
        else
          return o->font_normal;
     }
}

/* Fill the scratch key for a run.  NULL when the run cannot be cached. */
static Evas_Textgrid_Cache_Key *
_textgrid_liga_key_build(Evas_Textgrid_Liga *liga, Evas_Font_Instance *fi,
                         const Eina_Unicode *cps, int len)
{
   Evas_Textgrid_Cache_Key *key;

   if ((!liga) || (!liga->key) || (len > liga->scratch_w)) return NULL;
   key = liga->key;
   key->fi = fi;
   key->len = (unsigned int)len;
   memcpy(key->cp, cps, len * sizeof(Eina_Unicode));
   return key;
}

/* Append one entry for the head of @p cps and return how many cells it
 * covers (>= 1).  A single cell is shaped without GSUB, as before.  A longer
 * run goes through the real shaper and is kept only if it advances exactly
 * one cell per source cell; otherwise it is cached as rejected. */
static int
evas_object_textgrid_row_text_append(Evas_Object_Textgrid_Row *row,
                                     Evas_Object_Protected_Data *obj,
                                     Efl_Canvas_Textgrid_Data *o,
                                     int x,
                                     const Eina_Unicode *cps,
                                     int len,
                                     int r, int g, int b, int a,
                                     Eina_Bool is_bold,
                                     Eina_Bool is_italic,
                                     Eina_Bool *shape_ok)
{
   Evas_Script_Type script;
   Evas_Font_Instance *script_fi = NULL;
   Evas_Font_Instance *cur_fi = NULL;
   Evas_Object_Textgrid_Text *text;
   Evas_Font_Set *font;
   int n, run_end;

   row->texts_num++;
   if (row->texts_num > row->texts_alloc)
     {
        Evas_Object_Textgrid_Text *t;

        row->texts_alloc += 32; // expect more text per line
        t = realloc(row->texts, sizeof(Evas_Object_Textgrid_Text) * row->texts_alloc);
        if (!t)
          {
             row->texts_num--;
             return len;
          }
        row->texts = t;
     }

   text = &row->texts[row->texts_num - 1];
   text->bold = is_bold;
   text->italic = is_italic;
   font = _textgrid_font_get(o, is_bold, is_italic);
   if (len == 1)
     {
        Evas_Textgrid_Run_Memo *memo = NULL;
        unsigned char style = (is_bold ? 1 : 0) | (is_italic ? 2 : 0);

        if (!o->run_memo)
          o->run_memo = calloc(TEXTGRID_RUN_MEMO_SIZE,
                               sizeof(Evas_Textgrid_Run_Memo));
        if (o->run_memo)
          memo = &o->run_memo[(((cps[0] * 0x9E3779B1u) >> 24) +
                               (style * 85)) % TEXTGRID_RUN_MEMO_SIZE];
        if ((memo) && (memo->generation == o->run_memo_generation) &&
            (memo->cp == cps[0]) && (memo->style == style))
          {
             script = memo->script;
             cur_fi = memo->fi;
          }
        else
          {
             script = evas_common_language_script_type_get(cps, 1);
             ENFN->font_run_end_get(ENC, font, &script_fi, &cur_fi,
                                    script, cps, 1);
             if ((memo) && (cur_fi))
               {
                  memo->generation = o->run_memo_generation;
                  memo->style = style;
                  memo->cp = cps[0];
                  memo->script = script;
                  memo->fi = cur_fi;
               }
          }
     }
   else
     {
        script = evas_common_language_script_type_get(cps, len);
        run_end = ENFN->font_run_end_get(ENC, font, &script_fi, &cur_fi,
                                         script, cps, len);
        /* Never shape across a font-instance boundary. */
        if ((run_end > 0) && (run_end < len)) len = run_end;
     }
   n = len;

   /* At most two passes: a rejected run retries as a single cell. */
   for (;;)
     {
        /* Designated initializer zeroes all padding bytes so the full struct
         * is deterministic for eina_hash_add. */
        Evas_Textgrid_Cache_Key key1 = { .fi = cur_fi, .len = 1,
                                         .cp = { cps[0] } };
        Evas_Textgrid_Cache_Key *key = NULL;
        Evas_Text_Props *cached = NULL;

        if ((o->text_props_cache) && (cur_fi))
          {
             if (n == 1) key = &key1;
             else key = _textgrid_liga_key_build(o->liga, cur_fi, cps, n);
          }
        if (key) cached = eina_hash_find(o->text_props_cache, key);

        if (cached == TEXTGRID_RUN_REJECTED)
          {
             if (n > 1)
               {
                  if (shape_ok) *shape_ok = EINA_FALSE;
                  n = 1;
                  continue;
               }
             cached = NULL;
          }
        if (cached)
          {
             /* Cache hit: copy the cached props and take an independent ref.
              * The glyph array is shared too, so a cell costs no allocation
              * until its glyphs change. */
             evas_common_font_draw_prepare(cached);
             evas_common_text_props_content_copy_and_ref(&(text->text_props),
                                                         cached);
             if (cached->glyphs)
               {
                  text->text_props.glyphs = cached->glyphs;
                  evas_common_font_glyphs_ref(cached->glyphs);
               }
             break;
          }

        /* Cache miss.  Runs need the real shaper: the fallback one applies
         * no GSUB. */
        memset(&(text->text_props), 0, sizeof(Evas_Text_Props));
        evas_common_text_props_script_set(&(text->text_props), script);
        ENFN->font_text_props_info_create(ENC, cur_fi, cps,
                                          &(text->text_props), NULL, 0, n,
                                          (n > 1) ? EVAS_TEXT_PROPS_MODE_SHAPE
                                                  : EVAS_TEXT_PROPS_MODE_NONE,
                                          o->cur.font_description_normal->lang);

        if ((n > 1) &&
            (ENFN->font_h_advance_get(ENC, font, &(text->text_props)) !=
             (n * o->cur.char_width)))
          {
             /* Off the grid: remember it and retry as a single cell. */
             evas_common_text_props_content_unref(&(text->text_props));
             if (key)
               eina_hash_add(o->text_props_cache, key, TEXTGRID_RUN_REJECTED);
             /* Stop the caller offering the rest of the run, or every
              * suffix would cost a shaping call. */
             if (shape_ok) *shape_ok = EINA_FALSE;
             n = 1;
             continue;
          }

        if (key && text->text_props.info)
          {
             Evas_Text_Props *store;

             if ((n > 1) &&
                 (eina_hash_population(o->text_props_cache) >= TEXTGRID_CACHE_MAX))
               eina_hash_free_buckets(o->text_props_cache);

             store = malloc(sizeof(Evas_Text_Props));
             if (store)
               {
                  /* The cache entry gets its own independent ref */
                  evas_common_text_props_content_copy_and_ref(store,
                                                              &(text->text_props));
                  if (!eina_hash_add(o->text_props_cache, key, store))
                    {
                       evas_common_text_props_content_unref(store);
                       free(store);
                    }
               }
          }
        break;
     }

   text->x = x;
   text->r = r;
   text->g = g;
   text->b = b;
   text->a = a;

   return n;
}

/* One pending ligature run: cells sit in o->liga->run. */
typedef struct _Evas_Textgrid_Liga_Run Evas_Textgrid_Liga_Run;
struct _Evas_Textgrid_Liga_Run
{
   int       x;   /* pixel x of the first cell */
   int       len; /* cells pending in o->liga->run */
   int       r, g, b, a;
   Eina_Bool bold, italic;
};

static void
_textgrid_liga_run_flush(Evas_Object_Textgrid_Row *row,
                         Evas_Object_Protected_Data *obj,
                         Evas_Textgrid_Data *o,
                         Evas_Textgrid_Liga_Run *run)
{
   Eina_Bool shape_ok = EINA_TRUE;
   int i = 0;

   while (i < run->len)
     {
        int used;

        used = evas_object_textgrid_row_text_append(row, obj, o,
                                                    run->x + (i * o->cur.char_width),
                                                    o->liga->run + i,
                                                    shape_ok ? (run->len - i) : 1,
                                                    run->r, run->g, run->b, run->a,
                                                    run->bold, run->italic,
                                                    &shape_ok);
        if (used < 1) break;
        i += used;
     }
   run->len = 0;
}

static void
evas_object_textgrid_row_line_append(Evas_Object_Textgrid_Row *row, int x, int w, int y, int th, int r, int g, int b, int a)
{
   row->lines_num++;
   if (row->lines_num > row->lines_alloc)
     {
        Evas_Object_Textgrid_Line *t;

        row->lines_alloc += 8; // dont expect many lines per line
        t = realloc(row->lines, sizeof(Evas_Object_Textgrid_Line) * row->lines_alloc);
        if (!t)
          {
             row->lines_num--;
             return;
          }
        row->lines = t;
     }
   row->lines[row->lines_num - 1].x = x;
   row->lines[row->lines_num - 1].w = w;
   row->lines[row->lines_num - 1].y = y;
   row->lines[row->lines_num - 1].th = th;
   row->lines[row->lines_num - 1].r = r;
   row->lines[row->lines_num - 1].g = g;
   row->lines[row->lines_num - 1].b = b;
   row->lines[row->lines_num - 1].a = a;
}

static Eina_Bool
_drop_glyphs_ref(const void *container EINA_UNUSED, void *data, void *fdata)
{
   Evas_Font_Array_Data *fad = data;
   Evas_Public_Data     *pd = fdata;

   if (!fad->glyphs) return EINA_TRUE;
   evas_common_font_glyphs_unref(fad->glyphs);
   eina_array_pop(&pd->glyph_unref_queue);

   return EINA_TRUE;
}

/* Premultiplied ARGB of a cell background; alpha 0 means no color. */
static inline DATA32
_textgrid_bg_pixel(const Evas_Object_Textgrid_Color *c)
{
   if (c->a == 0) return 0;
   return ((DATA32)c->a << 24) | ((DATA32)c->r << 16) |
          ((DATA32)c->g << 8) | c->b;
}

/* A scaled image costs per pixel of the area redrawn, rects cost per rect:
 * a grid whose rows hold few runs of background color is cheaper as rects,
 * a grid whose rows hold many is cheaper as the image.  The grid changes
 * form when the average number of runs per row goes below the first limit
 * (to rects) or above the second (to the image).  Between the two it keeps
 * its form, so that a grid hovering around one limit does not switch, and
 * regenerate every row, each frame. */
#define TEXTGRID_BG_RECTS_BELOW_RUNS_PER_ROW 3
#define TEXTGRID_BG_IMAGE_ABOVE_RUNS_PER_ROW 6

/* The image cannot be used when the engine cannot make one, and with a
 * render op other than BLEND, where a pixel of alpha 0 would be copied
 * (or subtracted) instead of leaving the canvas alone. */
static inline Eina_Bool
_textgrid_bg_rects_wanted(Evas_Textgrid_Data *o,
                          Evas_Object_Protected_Data *obj)
{
   if ((o->bg.image_failed) || (obj->cur->render_op != EVAS_RENDER_BLEND))
     return EINA_TRUE;
   if (o->bg.rects)
     return o->bg.runs <= (TEXTGRID_BG_IMAGE_ABOVE_RUNS_PER_ROW * o->cur.h);
   return o->bg.runs < (TEXTGRID_BG_RECTS_BELOW_RUNS_PER_ROW * o->cur.h);
}

/* Append the resolved background color of one cell to the run of
 * same-colored rectangles being built for the row.  The run state is
 * passed by pointer and kept by the caller across cells. */
static inline void
_textgrid_render_cell_bg(Evas_Object_Textgrid_Row *row,
                         int *run, Evas_Object_Textgrid_Color *rc,
                         int *rx, int *rw,
                         const Evas_Object_Textgrid_Color *c,
                         int xp, int w)
{
   if (c->a > 0)
     {
        if (!*run)
          {
             *run = 1;
             *rc = *c;
             *rx = xp;
             *rw = w;
          }
        else if (memcmp(rc, c, sizeof(*rc)) != 0)
          {
             evas_object_textgrid_row_rect_append(row, *rx, *rw,
                                                  rc->r, rc->g, rc->b, rc->a);
             *rc = *c;
             *rx = xp;
             *rw = w;
          }
        else *rw += w;
     }
   else if (*run)
     {
        *run = 0;
        evas_object_textgrid_row_rect_append(row, *rx, *rw,
                                             rc->r, rc->g, rc->b, rc->a);
     }
}

/* Ligature runs, glyph text and under/strikethrough/overlines of one
 * cell, given its resolved foreground color (NULL for none).  Appends
 * to the pending ligature run in `lrun`. */
static inline void
_textgrid_render_cell_text(Evas_Object_Textgrid_Row *row,
                           Evas_Object_Protected_Data *obj,
                           Evas_Textgrid_Data *o,
                           Evas_Textgrid_Liga_Run *lrun,
                           const Evas_Textgrid_Cell *cells,
                           const Evas_Object_Textgrid_Color *c,
                           int xp, int w,
                           Eina_Bool liga_on,
                           int underline_y, int strikethrough_y, int line_th)
{
   Eina_Bool trig;

   /* Most cells (letters, digits, spaces) fail this bit test and take
    * the single-cell path. */
   trig = ((liga_on) && (c) && (cells->codepoint > 0) &&
           evas_common_font_liga_trigger_check(&(o->liga->triggers),
                                               cells->codepoint));

   /* A run is drawn with one colour and style, so the cursor and
    * selection edges split ligatures. */
   if ((lrun->len) &&
       ((!trig) || (lrun->len >= TEXTGRID_LIGA_RUN_MAX) ||
        (lrun->r != c->r) || (lrun->g != c->g) ||
        (lrun->b != c->b) || (lrun->a != c->a) ||
        (lrun->bold != (Eina_Bool)cells->bold) ||
        (lrun->italic != (Eina_Bool)cells->italic)))
     _textgrid_liga_run_flush(row, obj, o, lrun);

   if (trig)
     {
        if (!lrun->len)
          {
             lrun->x = xp;
             lrun->r = c->r;
             lrun->g = c->g;
             lrun->b = c->b;
             lrun->a = c->a;
             lrun->bold = cells->bold;
             lrun->italic = cells->italic;
          }
        o->liga->run[lrun->len++] = cells->codepoint;
     }
   else if ((c) && (cells->codepoint > 0))
     {
        Eina_Unicode cp = cells->codepoint;

        evas_object_textgrid_row_text_append(row, obj, o, xp, &cp, 1,
                                             c->r, c->g, c->b, c->a,
                                             cells->bold, cells->italic,
                                             NULL);
     }

   if (c)
     {
        /* XXX: underlines, strikethroughs and overlines don't get merged
         * into horizontal runs */
        if (cells->underline)
          evas_object_textgrid_row_line_append(row, xp, w,
                                               underline_y, line_th,
                                               c->r, c->g, c->b, c->a);
        if (cells->strikethrough)
          evas_object_textgrid_row_line_append(row, xp, w,
                                               strikethrough_y, line_th,
                                               c->r, c->g, c->b, c->a);
        if (cells->overline)
          evas_object_textgrid_row_line_append(row, xp, w, 0, line_th,
                                               c->r, c->g, c->b, c->a);
     }
}

static void
evas_object_textgrid_render(Evas_Object *eo_obj,
                            Evas_Object_Protected_Data *obj,
                            void *type_private_data,
                            void *engine, void *output, void *context, void *surface,
                            int x, int y, Eina_Bool do_async)
{
   Evas_Textgrid_Cell *cells;
   const Evas_Textgrid_Truecolor *tc;
   const Evas_Object_Textgrid_Color *c;
   Evas_Object_Textgrid_Color rc;
   DATA32 *px = NULL;
   int xx, yy, xp, yp, w, h, ww, hh;
   int rx = 0, rw = 0, run, nruns;
   DATA32 prev;
   int bg_x1 = INT_MAX, bg_x2 = -1, bg_y1 = INT_MAX, bg_y2 = -1;
   int line_th, underline_y, strikethrough_y;
   Evas_Textgrid_Liga_Run lrun;
   Eina_Bool liga_on, rects_wanted, multi_font;
   Evas_Font_Array sync_texts = { NULL, 0 };

   /* render object to surface with context, and offset by x,y */
   Efl_Canvas_Textgrid_Data *o = type_private_data;
   ENFN->context_multiplier_unset(engine, context);
   ENFN->context_render_op_set(engine, context, obj->cur->render_op);

   if (!(o->font_normal) || (!o->cur.cells)) return;

   rects_wanted = _textgrid_bg_rects_wanted(o, obj);
   if (!rects_wanted)
     {
        if (!o->bg.pixels)
          o->bg.pixels = calloc(o->cur.w * o->cur.h, sizeof(DATA32));
        if ((o->bg.pixels) && (!o->bg.image))
          {
             o->bg.image = ENFN->image_new_from_data(engine, o->cur.w,
                                                     o->cur.h, o->bg.pixels,
                                                     EINA_TRUE,
                                                     EVAS_COLORSPACE_ARGB8888);
             /* Dirty from the start, so that the cache never clones the
              * pixels into a copy that later writes would not reach. */
             if (o->bg.image)
               o->bg.image = ENFN->image_dirty_region(engine, o->bg.image,
                                                      0, 0, o->cur.w,
                                                      o->cur.h);
          }
        if ((!o->bg.pixels) || (!o->bg.image))
          {
             ERR("No image for the textgrid backgrounds, using rects.");
             o->bg.image_failed = EINA_TRUE;
             rects_wanted = EINA_TRUE;
          }
     }
   if (rects_wanted != o->bg.rects)
     {
        /* Rows only hold the backgrounds of the form used when they
         * were generated */
        o->bg.rects = rects_wanted;
        evas_object_textgrid_rows_reset(eo_obj);
     }

   w = o->cur.char_width;
   h = o->cur.char_height;
   ww = obj->cur->geometry.w;
   hh = obj->cur->geometry.h;

   liga_on = ((o->liga) && (o->liga->avail) &&
              (o->liga->run) && (o->liga->scratch_w >= o->cur.w));
   memset(&lrun, 0, sizeof(lrun));

   // the font is loaded at the scaled size, so its metrics already follow
   // both the font size and the object scale
   line_th = o->line_thickness;
   if (line_th < 1) line_th = 1;
   if (line_th > h) line_th = h;
   underline_y = o->ascent + 1;
   if (underline_y + line_th > h) underline_y = h - line_th;
   strikethrough_y = (3 * o->ascent) / 4;
   if (strikethrough_y + line_th > h) strikethrough_y = h - line_th;

   // generate row data from cells (and only deal with rows that updated)
   for (yy = 0, cells = o->cur.cells, tc = o->cur.truecolors; yy < o->cur.h; yy++)
     {
        Evas_Object_Textgrid_Row *row = &(o->cur.rows[yy]);

        if (row->ch1 >= 0)
          {
             if (row->ch1 < bg_x1) bg_x1 = row->ch1;
             if (row->ch2 > bg_x2) bg_x2 = row->ch2;
             if (yy < bg_y1) bg_y1 = yy;
             bg_y2 = yy;
             row->ch1 = -1;
             row->ch2 = 0;
             lrun.len = 0;
             xp = 0;
             run = 0;
             nruns = 0;
             prev = 0;
             rc.r = rc.g = rc.b = rc.a = 0;
             if (!rects_wanted) px = o->bg.pixels + (yy * o->cur.w);
             if (tc)
               {
                  const Evas_Textgrid_Truecolor *t = tc;

                  for (xx = 0; xx < o->cur.w; xx++, cells++, t++)
                    {
                       if (cells->bg_truecolor)
                         c = (const Evas_Object_Textgrid_Color *)&(t->bg);
                       else
                         c = _textgrid_palette_color_get(o, cells->bg_extended,
                                                         cells->bg);
                       if (px)
                         {
                            DATA32 pix = _textgrid_bg_pixel(c);

                            if ((pix) && (pix != prev)) nruns++;
                            prev = pix;
                            *px++ = pix;
                         }
                       else _textgrid_render_cell_bg(row, &run, &rc, &rx, &rw,
                                                     c, xp, w);
                       c = NULL;
                       if ((cells->codepoint > 0) || (cells->underline) ||
                           (cells->strikethrough) || (cells->overline))
                         {
                            if (cells->fg_truecolor)
                              c = (const Evas_Object_Textgrid_Color *)&(t->fg);
                            else
                              c = _textgrid_palette_color_get(o,
                                                              cells->fg_extended,
                                                              cells->fg);
                            if (c->a == 0) c = NULL;
                         }
                       _textgrid_render_cell_text(row, obj, o, &lrun, cells,
                                                  c, xp, w, liga_on,
                                                  underline_y,
                                                  strikethrough_y, line_th);
                       xp += w;
                    }
               }
             else
               {
                  for (xx = 0; xx < o->cur.w; xx++, cells++)
                    {
                       c = _textgrid_palette_color_get(o, cells->bg_extended,
                                                       cells->bg);
                       if (px)
                         {
                            DATA32 pix = _textgrid_bg_pixel(c);

                            if ((pix) && (pix != prev)) nruns++;
                            prev = pix;
                            *px++ = pix;
                         }
                       else _textgrid_render_cell_bg(row, &run, &rc, &rx, &rw,
                                                     c, xp, w);
                       c = NULL;
                       if ((cells->codepoint > 0) || (cells->underline) ||
                           (cells->strikethrough) || (cells->overline))
                         {
                            c = _textgrid_palette_color_get(o,
                                                            cells->fg_extended,
                                                            cells->fg);
                            if (c->a == 0) c = NULL;
                         }
                       _textgrid_render_cell_text(row, obj, o, &lrun, cells,
                                                  c, xp, w, liga_on,
                                                  underline_y,
                                                  strikethrough_y, line_th);
                       xp += w;
                    }
               }
             if (lrun.len) _textgrid_liga_run_flush(row, obj, o, &lrun);
             if (run)
               {
                  run = 0;
                  evas_object_textgrid_row_rect_append(row, rx, rw,
                                                       rc.r, rc.g, rc.b, rc.a);
               }
             if (rects_wanted) nruns = row->rects_num;
             o->bg.runs += nruns - row->bg_runs;
             row->bg_runs = nruns;
          }
        else cells += o->cur.w; /* skipped row: cells move as a block */
        if (tc) tc += o->cur.w;
     }

   if ((!rects_wanted) && (bg_y2 >= 0))
     o->bg.image = ENFN->image_dirty_region(engine, o->bg.image,
                                            bg_x1, bg_y1,
                                            bg_x2 - bg_x1 + 1,
                                            bg_y2 - bg_y1 + 1);

   yp = obj->cur->geometry.y + y;
   if (!rects_wanted)
     {
        Eina_Bool async_unref;

        xp = obj->cur->geometry.x + x;
        ENFN->context_cutout_target(engine, context, xp, yp,
                                    o->cur.w * w, o->cur.h * h);
        /* One pixel per cell: GL dither would add a level to flat colors. */
        ENFN->context_no_dither_set(engine, context, EINA_TRUE);
        async_unref = ENFN->image_draw(engine, output, context, surface,
                                       o->bg.image,
                                       0, 0, o->cur.w, o->cur.h,
                                       xp, yp, o->cur.w * w, o->cur.h * h,
                                       EINA_FALSE, do_async);
        ENFN->context_no_dither_set(engine, context, EINA_FALSE);
        if ((do_async) && (async_unref))
          {
             evas_cache_image_ref((Image_Entry *)o->bg.image);
             evas_unref_queue_image_put(obj->layer->evas, o->bg.image);
          }
     }
   multi_font = !!ENFN->multi_font_draw;
   if ((multi_font) && (!do_async))
     {
        sync_texts.array = eina_inarray_new(sizeof(Evas_Font_Array_Data), 64);
        multi_font = !!sync_texts.array;
     }
   // draw the row data that is generated from the cell array
   for (yy = 0, cells = o->cur.cells; yy < o->cur.h; yy++)
     {
        Evas_Object_Textgrid_Row *row = &(o->cur.rows[yy]);
        Evas_Font_Array          *texts;

        xp = obj->cur->geometry.x + x;
        for (xx = 0; xx < row->rects_num; xx++)
          {
             ENFN->context_color_set(engine, context,
                                     row->rects[xx].r, row->rects[xx].g,
                                     row->rects[xx].b, row->rects[xx].a);
             ENFN->context_cutout_target(engine, context,
                                         xp + row->rects[xx].x, yp,
                                         row->rects[xx].w, h);
             ENFN->rectangle_draw(engine, output, context, surface,
                                  xp + row->rects[xx].x, yp,
                                  row->rects[xx].w, h,
                                  do_async);
          }

        if (row->texts_num)
          {
             if (multi_font)
               {
                  Evas_Font_Set *font, *current_font;
                  Eina_Bool async_unref;
                  Evas_Object_Textgrid_Text *text;

                  xx = 0;
                  do
                    {
                       if (do_async)
                         {
                            texts = malloc(sizeof(*texts));
                            if (!texts)
                              {
                                 ERR("Failed to allocate Evas_Font_Array.");
                                 goto done;
                              }
                            /* One allocation for a typical run, bounded
                             * for a row that alternates fonts. */
                            texts->array = eina_inarray_new(sizeof(Evas_Font_Array_Data),
                                                            MIN(row->texts_num - xx, 32));
                            if (!texts->array)
                              {
                                 ERR("Failed to allocate Evas_Font_Array_Data array.");
                                 free(texts);
                                 goto done;
                              }
                            texts->refcount = 1;
                         }
                       else
                         {
                            texts = &sync_texts;
                            eina_inarray_resize(texts->array, 0);
                         }

                       text = &row->texts[xx];
                       font = _textgrid_font_get(o, text->bold, text->italic);

                       do
                         {
                            Evas_Font_Array_Data *fad;
                            Evas_Text_Props *props;

                            current_font = font;

                            props = &text->text_props;
                            evas_common_font_draw_prepare(props);

                            fad = eina_inarray_grow(texts->array, 1);
                            if (!fad)
                              {
                                 ERR("Failed to allocate Evas_Font_Array_Data.");
                                 if (do_async)
                                   {
                                      eina_inarray_foreach(texts->array,
                                                           _drop_glyphs_ref,
                                                           obj->layer->evas);
                                      eina_inarray_free(texts->array);
                                      free(texts);
                                   }
                                 goto done;
                              }
                            fad->color.r = text->r;
                            fad->color.g = text->g;
                            fad->color.b = text->b;
                            fad->color.a = text->a;
                            fad->x = text->x;
                            fad->glyphs = props->glyphs;
                            if ((do_async) && (props->glyphs))
                              {
                                 evas_common_font_glyphs_ref(props->glyphs);
                                 evas_unref_queue_glyph_put(obj->layer->evas,
                                                            props->glyphs);
                              }

                            xx++;
                            if (xx >= row->texts_num)
                              break;
                            text = &row->texts[xx];
                            font = _textgrid_font_get(o, text->bold,
                                                      text->italic);
                         }
                       while (font == current_font);

                       ENFN->context_cutout_target(engine, context,
                                                   xp - w, yp + o->ascent - h,
                                                   (o->cur.w + 2) * w, h * 3);
                       async_unref =
                         ENFN->multi_font_draw(engine, output, context, surface,
                                               current_font,
                                               xp,
                                               yp + o->ascent,
                                               ww, hh, ww, hh, texts, do_async);
                       if (!do_async) continue;
                       if (async_unref)
                         evas_unref_queue_texts_put(obj->layer->evas, texts);
                       else
                         {
                            eina_inarray_foreach(texts->array, _drop_glyphs_ref,
                                                 obj->layer->evas);
                            eina_inarray_free(texts->array);
                            free(texts);
                         }
                    }
                  while (xx < row->texts_num);
               }
             else
               {
                  for (xx = 0; xx < row->texts_num; xx++)
                    {
                       Evas_Text_Props *props;
                       unsigned int     r, g, b, a;
                       Evas_Object_Textgrid_Text *text = &row->texts[xx];
                       int              tx = xp + text->x;
                       int              ty = yp + o->ascent;
                       Evas_Font_Set *font;

                       props = &text->text_props;

                       r = text->r;
                       g = text->g;
                       b = text->b;
                       a = text->a;

                       ENFN->context_color_set(engine, context,
                                               r, g, b, a);
                       font = _textgrid_font_get(o, text->bold, text->italic);
                       ENFN->context_cutout_target(engine, context,
                                                   tx - w, ty - h,
                                                   w * 3, h * 3);
                       evas_font_draw_async_check(obj, engine, output, context, surface,
                                                  font, tx, ty, ww, hh,
                                                  ww, hh, props, do_async);
                    }
               }
          }

        for (xx = 0; xx < row->lines_num; xx++)
          {
             ENFN->context_color_set(engine, context,
                                     row->lines[xx].r, row->lines[xx].g,
                                     row->lines[xx].b, row->lines[xx].a);
             ENFN->context_cutout_target(engine, context,
                                         xp + row->lines[xx].x, yp + row->lines[xx].y,
                                         row->lines[xx].w, row->lines[xx].th);
             ENFN->rectangle_draw(engine, output, context, surface,
                                  xp + row->lines[xx].x, yp + row->lines[xx].y,
                                  row->lines[xx].w, row->lines[xx].th,
                                  do_async);
          }
        yp += h;
     }
done:
   if (sync_texts.array) eina_inarray_free(sync_texts.array);
}

static void
evas_object_textgrid_render_pre(Evas_Object *eo_obj,
				Evas_Object_Protected_Data *obj,
				void *type_private_data)
{
   int is_v, was_v;
   Efl_Canvas_Textgrid_Data *o = type_private_data;

   /* don't pre-render the obj twice! */
   if (obj->pre_render_done) return;
   obj->pre_render_done = EINA_TRUE;
   /* pre-render phase.  This does anything an object needs to do just before */
   /* rendering.  That could mean loading the image data, retrieving it from */
   /* elsewhere, decoding video, etc. */
   /* When this is done the object needs to figure if it changed and */
   /* if so what and where and add the appropriate redraw rectangles */

   /* if someone is clipping this obj - go calculate the clipper */
   if (obj->cur->clipper)
     {
	if (obj->cur->cache.clip.dirty)
	  evas_object_clip_recalc(obj->cur->clipper);
	obj->cur->clipper->func->render_pre(obj->cur->clipper->object,
					    obj->cur->clipper,
					    obj->cur->clipper->private_data);
     }
   /* now figure what changed and add draw rects */
   /* if it just became visible or invisible */
   is_v = evas_object_is_visible(obj);
   was_v = evas_object_was_visible(obj);
   if (is_v != was_v)
     {
	evas_object_render_pre_visible_change(&obj->layer->evas->clip_changes, eo_obj, is_v, was_v);
	goto done;
     }
   if (obj->changed_map || obj->changed_src_visible)
     {
        evas_object_render_pre_prev_cur_add(&obj->layer->evas->clip_changes,
                                            eo_obj, obj);
        goto done;
     }
   /* its not visible - we accounted for it appearing or not so just abort */
   if (!is_v) goto done;
   /* clipper changed this is in addition to anything else for obj */
   evas_object_render_pre_clipper_change(&obj->layer->evas->clip_changes, eo_obj);
   /* if we restacked (layer or just within a layer) and don't clip anyone */
   if (obj->restack)
     {
	evas_object_render_pre_prev_cur_add(&obj->layer->evas->clip_changes, eo_obj, obj);
	goto done;
     }
   /* if it changed color */
   if ((obj->cur->color.r != obj->prev->color.r) ||
       (obj->cur->color.g != obj->prev->color.g) ||
       (obj->cur->color.b != obj->prev->color.b) ||
       (obj->cur->color.a != obj->prev->color.a))
     {
	evas_object_render_pre_prev_cur_add(&obj->layer->evas->clip_changes, eo_obj, obj);
	goto done;
     }
   /* if it changed geometry - and obviously not visibility or color */
   /* calculate differences since we have a constant color fill */
   /* we really only need to update the differences */
   if ((obj->cur->geometry.x != obj->prev->geometry.x) ||
       (obj->cur->geometry.y != obj->prev->geometry.y) ||
       (obj->cur->geometry.w != obj->prev->geometry.w) ||
       (obj->cur->geometry.h != obj->prev->geometry.h))
     {
	evas_object_render_pre_prev_cur_add(&obj->layer->evas->clip_changes, eo_obj, obj);
	goto done;
     }
   if (obj->cur->render_op != obj->prev->render_op)
     {
	evas_object_render_pre_prev_cur_add(&obj->layer->evas->clip_changes, eo_obj, obj);
	goto done;
     }
   if (!EINA_DBL_EQ(obj->cur->scale, obj->prev->scale))
     {
	evas_object_render_pre_prev_cur_add(&obj->layer->evas->clip_changes, eo_obj, obj);
	goto done;
     }

   if (o->changed)
     {
        if (o->core_change)
          {
             if ((o->cur.h != o->prev.h) ||
                 (o->cur.w != o->prev.w) ||
                 (o->cur.font_size != o->prev.font_size) ||
                 ((o->cur.font_name) && (o->prev.font_name) &&
                     (strcmp(o->cur.font_name, o->prev.font_name))) ||
                 ((o->cur.font_name) && (!o->prev.font_name)) ||
                 ((!o->cur.font_name) && (o->prev.font_name)))
               {
                  evas_object_render_pre_prev_cur_add(&obj->layer->evas->clip_changes,
                                                      eo_obj, obj);
                  goto done;
               }
          }
        if (o->pal_change)
          {
             evas_object_render_pre_prev_cur_add(&obj->layer->evas->clip_changes, eo_obj, obj);
             goto done;
          }
        if (o->row_change)
          {
             int i;

             for (i = 0; i < o->cur.h; i++)
               {
                  Evas_Object_Textgrid_Row *r = &(o->cur.rows[i]);
                  if (r->ch1 >= 0)
                    {
                       Evas_Coord chx, chy, chw, chh;

                       chx = r->ch1 * o->cur.char_width;
                       chy = i * o->cur.char_height;
                       chw = (r->ch2 - r->ch1 + 1) * o->cur.char_width;
                       chh = o->cur.char_height;

                       chx -= o->cur.char_width;
                       chy -= o->cur.char_height;
                       chw += o->cur.char_width * 2;
                       chh += o->cur.char_height * 2;

                       chx += obj->cur->geometry.x;
                       chy += obj->cur->geometry.y;
                       RECTS_CLIP_TO_RECT(chx, chy, chw, chh,
                                          obj->cur->cache.clip.x,
                                          obj->cur->cache.clip.y,
                                          obj->cur->cache.clip.w,
                                          obj->cur->cache.clip.h);
                       evas_add_rect(&obj->layer->evas->clip_changes,
                                     chx, chy, chw, chh);
                    }
               }
          }
     }

   done:
   o->core_change = 0;
   o->row_change = 0;
   o->pal_change = 0;
   evas_object_render_pre_effect_updates(&obj->layer->evas->clip_changes, eo_obj, is_v, was_v);
}

static void
evas_object_textgrid_render_post(Evas_Object *eo_obj EINA_UNUSED,
                                 Evas_Object_Protected_Data *obj,
                                 void *type_private_data)
{
   /* this moves the current data to the previous state parts of the object */
   /* in whatever way is safest for the object. also if we don't need object */
   /* data anymore we can free it if the object deems this is a good idea */
   Efl_Canvas_Textgrid_Data *o = type_private_data;
   /* remove those pesky changes */
   evas_object_clip_changes_clean(obj);
   /* move cur to prev safely for object data */
   evas_object_cur_prev(obj);
   o->prev = o->cur;
}

static void *
evas_object_textgrid_engine_data_get(Evas_Object *eo_obj)
{
   Efl_Canvas_Textgrid_Data *o = efl_data_scope_get(eo_obj, MY_CLASS);
   if (!o) return NULL;
   return o->font_normal; /* TODO: why ? */
}

static int
evas_object_textgrid_is_opaque(Evas_Object *eo_obj EINA_UNUSED,
			       Evas_Object_Protected_Data *obj EINA_UNUSED,
			       void *type_private_data EINA_UNUSED)
{
   /* this returns 1 if the internal object data implies that the object is
    currently fully opaque over the entire gradient it occupies */
   return 0;
}

static int
evas_object_textgrid_was_opaque(Evas_Object *eo_obj EINA_UNUSED,
				Evas_Object_Protected_Data *obj EINA_UNUSED,
				void *type_private_data EINA_UNUSED)
{
   /* this returns 1 if the internal object data implies that the object was
    currently fully opaque over the entire gradient it occupies */
   return 0;
}

EOLIAN static void
_efl_canvas_textgrid_efl_gfx_entity_scale_set(Evas_Object *eo_obj, Efl_Canvas_Textgrid_Data *o,
                                     double scale)
{
   int font_size;
   const char *font_name;

   if (EINA_DBL_EQ(efl_gfx_entity_scale_get(eo_obj), scale)) return;
   efl_gfx_entity_scale_set(efl_super(eo_obj, MY_CLASS), scale);

   font_name = eina_stringshare_add(o->cur.font_name);
   font_size = o->cur.font_size;
   if (o->cur.font_name) eina_stringshare_del(o->cur.font_name);
   o->cur.font_name = NULL;
   o->prev.font_name = NULL;
   o->cur.font_size = 0;
   o->prev.font_size = 0;
   evas_object_textgrid_font_set(eo_obj, font_name, font_size);
   eina_stringshare_del(font_name);
}

/*********************  LOCAL *********************/

/*********************  API *********************/

EVAS_API Evas_Object *
evas_object_textgrid_add(Evas *e)
{
   e = evas_find(e);
   EINA_SAFETY_ON_FALSE_RETURN_VAL(efl_isa(e, EVAS_CANVAS_CLASS), NULL);
   return efl_add(EFL_CANVAS_TEXTGRID_CLASS, e, efl_canvas_object_legacy_ctor(efl_added));
}

EOLIAN static Eo *
_efl_canvas_textgrid_efl_object_constructor(Eo *eo_obj, Efl_Canvas_Textgrid_Data *class_data EINA_UNUSED)
{
   eo_obj = efl_constructor(efl_super(eo_obj, MY_CLASS));

   evas_object_textgrid_init(eo_obj);

   return eo_obj;
}

/* Efl_Canvas_Textgrid_Cell is what bindings see; Evas_Textgrid_Cell is the
 * bitfield view the legacy API hands out. The row slice and the cell property
 * pass the same memory through both, so their layouts have to agree. Bitfield
 * allocation is fixed per platform by the C psABI, so this is checkable rather
 * than hopeful -- and checked here so a mismatch is a build error, not a
 * corrupted terminal.
 */
#if defined(EFL_BYTE_ORDER_BIG_ENDIAN) || (defined(__BYTE_ORDER__) && (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__))
# error "textgrid cell attribute bits are allocated the other way round on big-endian; a converting row accessor is needed before this builds there"
#endif

static_assert(sizeof(Efl_Canvas_Textgrid_Cell) == sizeof(Evas_Textgrid_Cell),
              "textgrid cell views must be the same size");
static_assert(sizeof(Efl_Canvas_Textgrid_Cell) == 8,
              "textgrid cell must stay eight bytes");
static_assert(offsetof(Efl_Canvas_Textgrid_Cell, codepoint) == offsetof(Evas_Textgrid_Cell, codepoint),
              "textgrid cell codepoint must line up");
static_assert(offsetof(Efl_Canvas_Textgrid_Cell, fg) == offsetof(Evas_Textgrid_Cell, fg),
              "textgrid cell fg must line up");
static_assert(offsetof(Efl_Canvas_Textgrid_Cell, bg) == offsetof(Evas_Textgrid_Cell, bg),
              "textgrid cell bg must line up");

EOLIAN static void
_efl_canvas_textgrid_grid_size_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, Eina_Size2D size)
{
   int w = size.w, h = size.h;
   int i;
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);

   if ((h <= 0) || (w <= 0)) return;

   if ((o->cur.w == w) && (o->cur.h == h)) return;

   evas_object_async_block(obj);
   evas_object_textgrid_rows_clear(eo_obj);
   _textgrid_bg_image_free(obj, o);
   free(o->bg.pixels);
   o->bg.pixels = NULL;
   /* Start from a run count that keeps the current form: the rows are
    * regenerated anyway, and counted again, by the next render. */
   o->bg.runs = o->bg.rects ? 0 :
     TEXTGRID_BG_RECTS_BELOW_RUNS_PER_ROW * h;
   if (o->cur.rows)
     {
        free(o->cur.rows);
        o->cur.rows = NULL;
     }
   if (o->cur.cells)
     {
        free(o->cur.cells);
        o->cur.cells = NULL;
     }
   if (o->cur.truecolors)
     {
        free(o->cur.truecolors);
        o->cur.truecolors = NULL;
     }
   o->cur.cells = calloc(w * h, sizeof(Evas_Textgrid_Cell));
   if (!o->cur.cells) return;
   if (o->liga) _textgrid_liga_scratch_resize(o->liga, w);
   o->cur.rows = calloc(h, sizeof(Evas_Object_Textgrid_Row));
   if (!o->cur.rows)
     {
        free(o->cur.cells);
        o->cur.cells = NULL;
        return;
     }
   for (i = 0; i < h; i++)
     {
        Evas_Object_Textgrid_Row *r = &o->cur.rows[i];

        r->ch1 = 0;
        r->ch2 = w - 1;

        /* Pre-allocate backing arrays sized for the full row width so the hot
         * render path never needs to realloc on a steady-state grid. */
        r->texts = calloc(w, sizeof(Evas_Object_Textgrid_Text));
        if (!r->texts)
          {
             /* OOM: free all rows allocated so far then the row array itself */
             int j;
             for (j = 0; j < i; j++)
               {
                  free(o->cur.rows[j].texts);
                  free(o->cur.rows[j].lines);
               }
             free(o->cur.rows);
             o->cur.rows = NULL;
             free(o->cur.cells);
             o->cur.cells = NULL;
             return;
          }
        r->texts_alloc = w;

        r->lines = calloc(8, sizeof(Evas_Object_Textgrid_Line));
        if (!r->lines)
          {
             int j;
             free(r->texts);
             r->texts = NULL;
             r->texts_alloc = 0;
             for (j = 0; j < i; j++)
               {
                  free(o->cur.rows[j].texts);
                  free(o->cur.rows[j].lines);
               }
             free(o->cur.rows);
             o->cur.rows = NULL;
             free(o->cur.cells);
             o->cur.cells = NULL;
             return;
          }
        r->lines_alloc = 8;
     }
   if (o->truecolor_enabled)
     o->cur.truecolors = calloc(w * h, sizeof(Evas_Textgrid_Truecolor));
   o->cur.w = w;
   o->cur.h = h;
   o->changed = 1;
   o->core_change = 1;
   evas_object_change(eo_obj, obj);
}

EOLIAN static Eina_Size2D
_efl_canvas_textgrid_grid_size_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   return EINA_SIZE2D(o->cur.w, o->cur.h);
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_source_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, const char *font_source)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);

   if ((!font_source) || (!*font_source))
     return;

   if ((o->cur.font_source) && (font_source) &&
       (!strcmp(o->cur.font_source, font_source))) return;

   evas_object_async_block(obj);
   eina_stringshare_replace(&o->cur.font_source, font_source);
   o->changed = 1;
   o->core_change = 1;
   evas_object_change(eo_obj, obj);
}

EOLIAN static const char*
_efl_canvas_textgrid_efl_text_font_properties_font_source_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   return o->cur.font_source;
}

static int
_alternate_font_weight_slant(Evas_Object_Protected_Data *obj,
                             Efl_Canvas_Textgrid_Data *o,
                             Evas_Font_Set **fontp,
                             Evas_Font_Description *fdesc,
                             const char *kind)
{
   int ret = -1;
   Evas_Font_Set *font;

   font = evas_font_load(obj->layer->evas->font_path,
                         obj->layer->evas->hinting,
                         fdesc,
                         o->cur.font_source,
                         NULL,
                         (int)(((double) o->cur.font_size) *
                         obj->cur->scale),
                         o->cur.bitmap_scalable);
   if (font)
     {
        Eina_Unicode W[2] = { 'O', 0 };
        Evas_Font_Instance *script_fi = NULL;
        Evas_Font_Instance *cur_fi = NULL;
        Evas_Text_Props text_props;
        Evas_Script_Type script;
        int advance, vadvance, ascent;

        script = evas_common_language_script_type_get(W, 1);
        ENFN->font_run_end_get(ENC, font, &script_fi, &cur_fi,
                               script, W, 1);
        memset(&text_props, 0, sizeof(Evas_Text_Props));
        evas_common_text_props_script_set(&text_props, script);
        ENFN->font_text_props_info_create(ENC, cur_fi, W, &text_props,
                                          NULL, 0, 1,
                                          EVAS_TEXT_PROPS_MODE_NONE,
                                          fdesc->lang);
        advance = ENFN->font_h_advance_get(ENC, font, &text_props);
        vadvance = ENFN->font_v_advance_get(ENC, font, &text_props);
        ascent = ENFN->font_ascent_get(ENC, font);
        DBG("on font '%s', with alternate weight/slant %s, "
            "width: %d vs %d, height: %d vs %d, ascent: %d vs %d",
             fdesc->name, kind,
             o->cur.char_width, advance,
             o->cur.char_height, vadvance,
             o->ascent, ascent);
        if ((o->cur.char_width != advance) ||
            (o->cur.char_height != vadvance) ||
            (o->ascent != ascent))
          {
             evas_font_free(font);
          }
        else
          {
             *fontp = font;
             ret = 0;
          }
        evas_common_text_props_content_unref(&text_props);
     }
   else
     {
         DBG("cannot load font '%s' with alternate weight/slant %s",
             fdesc->name, kind);
     }
   return ret;
}

static void
_evas_textgrid_font_reload(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   Eina_Bool pass = EINA_FALSE, freeze = EINA_FALSE;
   Eina_Bool source_invisible = EINA_FALSE;
   Evas_Font_Description *fdesc;
   Eina_List *was = NULL;

   fdesc = o->cur.font_description_normal;

   if (!(obj->layer->evas->is_frozen))
     {
        pass = evas_event_passes_through(eo_obj, obj);
        freeze = evas_event_freezes_through(eo_obj, obj);
        source_invisible = evas_object_is_source_invisible(eo_obj, obj);
        if ((!pass) && (!freeze) && (!source_invisible))
          was = _evas_pointer_list_in_rect_get(obj->layer->evas, eo_obj, obj,
                                               1, 1);
     }

   if (o->font_normal)
     {
        evas_font_free(o->font_normal);
        o->font_normal = NULL;
     }

   o->font_normal = evas_font_load(obj->layer->evas->font_path,
                                   obj->layer->evas->hinting,
                                   o->cur.font_description_normal,
                                   o->cur.font_source,
                                   NULL,
                                   (int)(((double) o->cur.font_size) *
                                   obj->cur->scale),
                                   o->cur.bitmap_scalable);
   if (o->font_normal)
     {
        Eina_Unicode W[2] = { 'O', 0 };
        Evas_Font_Instance *script_fi = NULL;
        Evas_Font_Instance *cur_fi = NULL;
        Evas_Text_Props text_props;
        Evas_Script_Type script;
        int advance, vadvance;

        script = evas_common_language_script_type_get(W, 1);
        ENFN->font_run_end_get(ENC, o->font_normal, &script_fi, &cur_fi,
                               script, W, 1);
        memset(&text_props, 0, sizeof(Evas_Text_Props));
        evas_common_text_props_script_set(&text_props, script);
        ENFN->font_text_props_info_create(ENC, cur_fi, W, &text_props,
                                          NULL, 0, 1,
                                          EVAS_TEXT_PROPS_MODE_NONE,
                                          fdesc->lang);
        advance = ENFN->font_h_advance_get(ENC, o->font_normal, &text_props);
        vadvance = ENFN->font_v_advance_get(ENC, o->font_normal, &text_props);
        o->cur.char_width = advance;
        o->cur.char_height = vadvance;
        o->ascent = ENFN->font_ascent_get(ENC, o->font_normal);
        o->line_thickness =
           evas_common_font_instance_underline_thickness_get(text_props.font_instance);
        evas_common_text_props_content_unref(&text_props);
     }
   else
     {
        EINA_COW_STATE_WRITE_BEGIN(obj, state_write, cur)
          {
             state_write->geometry.w = 0;
             state_write->geometry.h = 0;
          }
        EINA_COW_STATE_WRITE_END(obj, state_write, cur);

        o->ascent = 0;
        o->line_thickness = 1;
     }
   if (o->liga) _textgrid_liga_triggers_load(obj, o);

   DBG("font: '%s' weight: %d, slant: %d",
       fdesc->name, fdesc->weight, fdesc->slant);

   /* Bold */
   if (o->font_bold)
     {
        evas_font_free(o->font_bold);
        o->font_bold = NULL;
     }
   if ((fdesc->weight == EVAS_FONT_WEIGHT_NORMAL) ||
       (fdesc->weight == EVAS_FONT_WEIGHT_BOOK))
     {
        Evas_Font_Description *bold_desc = evas_font_desc_dup(fdesc);

        eina_stringshare_del(bold_desc->style);
        bold_desc->style = NULL;

        bold_desc->weight = EVAS_FONT_WEIGHT_BOLD;
        _alternate_font_weight_slant(obj, o, &o->font_bold, bold_desc,
                                     "bold");
        evas_font_desc_unref(bold_desc);
     }

   /* Italic */
   if (o->font_italic)
     {
        evas_font_free(o->font_italic);
        o->font_italic = NULL;
     }
   if (fdesc->slant == EVAS_FONT_SLANT_NORMAL)
     {
        Evas_Font_Description *italic_desc = evas_font_desc_dup(fdesc);
        int ret;

        eina_stringshare_del(italic_desc->style);
        italic_desc->style = NULL;

        italic_desc->slant = EVAS_FONT_SLANT_ITALIC;
        ret = _alternate_font_weight_slant(obj, o, &o->font_italic,
                                           italic_desc, "italic");
        if (ret != 0)
          {
             italic_desc->slant = EVAS_FONT_SLANT_OBLIQUE;
             _alternate_font_weight_slant(obj, o, &o->font_italic,
                                          italic_desc,
                                          "oblique");
          }
        evas_font_desc_unref(italic_desc);
     }

   /* BoldItalic */
   if (o->font_bolditalic)
     {
        evas_font_free(o->font_bolditalic);
        o->font_bolditalic = NULL;
     }
   if (fdesc->slant == EVAS_FONT_SLANT_NORMAL &&
       ((fdesc->weight == EVAS_FONT_WEIGHT_NORMAL) ||
        (fdesc->weight == EVAS_FONT_WEIGHT_BOOK)))
     {
        Evas_Font_Description *bolditalic_desc = evas_font_desc_dup(fdesc);
        int ret;

        eina_stringshare_del(bolditalic_desc->style);
        bolditalic_desc->style = NULL;

        bolditalic_desc->slant = EVAS_FONT_SLANT_ITALIC;
        bolditalic_desc->weight = EVAS_FONT_WEIGHT_BOLD;
        ret = _alternate_font_weight_slant(obj, o, &o->font_bolditalic,
                                           bolditalic_desc,
                                           "bolditalic");
        if (ret != 0)
          {
             bolditalic_desc->slant = EVAS_FONT_SLANT_OBLIQUE;
             _alternate_font_weight_slant(obj, o, &o->font_bolditalic,
                                          bolditalic_desc,
                                          "boldoblique");
          }
        evas_font_desc_unref(bolditalic_desc);
     }

   o->changed = 1;
   evas_object_change(eo_obj, obj);
   evas_object_clip_dirty(eo_obj, obj);
   evas_object_coords_recalc(eo_obj, obj);
   if (!obj->layer->evas->is_frozen && !pass && !freeze && obj->cur->visible)
     _evas_canvas_event_pointer_in_list_mouse_move_feed(obj->layer->evas, was, eo_obj, obj, 1, 1, EINA_TRUE, NULL);
   eina_list_free(was);
   evas_object_inform_call_resize(eo_obj, obj);
   o->changed = 1;
   o->core_change = 1;
   /* Font instances changed: cached text_props are now invalid */
   _textgrid_cache_invalidate(o);
   evas_object_textgrid_rows_reset(eo_obj);
   evas_object_change(eo_obj, obj);
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_family_set(Eo *eo_obj,
                                            Efl_Canvas_Textgrid_Data *o,
                                            const char *font_name)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   Evas_Font_Description *fdesc;

   EINA_SAFETY_ON_TRUE_RETURN((!font_name) || (!*font_name));

   evas_object_async_block(obj);
   fdesc = evas_font_desc_new();
   /* Set default language according to locale. */
   eina_stringshare_replace(&(fdesc->lang),
                            evas_font_lang_normalize("auto"));
   evas_font_name_parse(fdesc, font_name);
   evas_font_props_apply(&o->font_props, fdesc);
   if (o->cur.font_description_normal &&
       !evas_font_desc_cmp(fdesc, o->cur.font_description_normal))
     {
        evas_font_desc_unref(fdesc);
        return;
     }

   if (o->cur.font_description_normal)
     evas_font_desc_unref(o->cur.font_description_normal);
   o->cur.font_description_normal = fdesc;

   eina_stringshare_replace(&o->cur.font_name, font_name);
   o->prev.font_name = NULL;

   _evas_textgrid_font_reload(eo_obj, o);
}

EOLIAN static const char *
_efl_canvas_textgrid_efl_text_font_properties_font_family_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   return o->cur.font_name;
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_size_set(Eo *eo_obj,
                                            Efl_Canvas_Textgrid_Data *o,
                                            Evas_Font_Size font_size)
{
   EINA_SAFETY_ON_TRUE_RETURN(font_size <= 0);

   if (font_size == o->cur.font_size) return;

   o->cur.font_size = font_size;

   _evas_textgrid_font_reload(eo_obj, o);
}

EOLIAN static Evas_Font_Size
_efl_canvas_textgrid_efl_text_font_properties_font_size_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   return o->cur.font_size;
}

EOLIAN static Eina_Size2D
_efl_canvas_textgrid_cell_size_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   return EINA_SIZE2D(o->cur.char_width, o->cur.char_height);
}

EOLIAN static void
_efl_canvas_textgrid_palette_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, Efl_Canvas_Textgrid_Palette palette_sel, int index, int r, int g, int b, int a)
{

   Evas_Object_Textgrid_Color *palette;
   Evas_Object_Textgrid_Color *color;
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   unsigned short *count;

   if ((index < 0) || (index > 255)) return;

   if (a > 255) a = 255;
   if (a < 0) a = 0;
   if (r > 255) r = 255;
   if (r < 0) r = 0;
   if (g > 255) g = 255;
   if (g < 0) g = 0;
   if (b > 255) b = 255;
   if (b < 0) b = 0;
   if (r > a)
     {
        r = a;
        ERR("Evas only handles pre multiplied colors!");
     }
   if (g > a)
     {
        g = a;
        ERR("Evas only handles pre multiplied colors!");
     }
   if (b > a)
     {
        b = a;
        ERR("Evas only handles pre multiplied colors!");
     }

   evas_object_async_block(obj);
   switch (palette_sel)
     {
     case EFL_CANVAS_TEXTGRID_PALETTE_STANDARD:
       palette = o->palette_standard;
       count = &(o->palette_standard_count);
       break;
     case EFL_CANVAS_TEXTGRID_PALETTE_EXTENDED:
       palette = o->palette_extended;
       count = &(o->palette_extended_count);
       break;
     default:
       return;
     }

   if (index < *count)
     {
        color = &(palette[index]);
        if (color->a == a &&
            color->r == r &&
            color->g == g &&
            color->b == b)
          return;
     }
   else
     {
        /* Entries between the old count and index are already zeroed
         * (alpha 0) since init, and stay that way. */
        *count = index + 1;
        color = &(palette[index]);
     }

   color->a = a;
   color->r = r;
   color->g = g;
   color->b = b;

   o->changed = 1;
   o->pal_change = 1;
   evas_object_textgrid_rows_reset(eo_obj);
   evas_object_change(eo_obj, obj);
}

EOLIAN static void
_efl_canvas_textgrid_palette_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o, Efl_Canvas_Textgrid_Palette palette_sel, int index, int *r, int *g, int *b, int *a)
{
   Evas_Object_Textgrid_Color *color;
   Evas_Object_Textgrid_Color *palette;
   unsigned short count;

   if (index < 0) return;

   switch (palette_sel)
     {
      case EFL_CANVAS_TEXTGRID_PALETTE_STANDARD:
        palette = o->palette_standard;
        count = o->palette_standard_count;
        break;
      case EFL_CANVAS_TEXTGRID_PALETTE_EXTENDED:
        palette = o->palette_extended;
        count = o->palette_extended_count;
        break;
      default:
        return;
     }

   if (index >= (int)count) return;
   color = &(palette[index]);

   if (a) *a = color->a;
   if (r) *r = color->r;
   if (g) *g = color->g;
   if (b) *b = color->b;
}

EOLIAN static Eina_Rw_Slice
_efl_canvas_textgrid_cell_row_get(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, int row)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   Eina_Rw_Slice slice = { 0 };

   evas_object_async_block(obj);
   if ((row < 0) || (row >= o->cur.h)) return slice;

   /* the grid's own storage, so writing through it writes the grid */
   slice.mem = o->cur.cells + ((size_t) row * o->cur.w);
   slice.len = (size_t) o->cur.w * sizeof(Evas_Textgrid_Cell);

   return slice;
}

static_assert(sizeof(Efl_Canvas_Textgrid_Truecolor) == sizeof(Evas_Textgrid_Truecolor),
              "textgrid true colour views must be the same size");
static_assert(offsetof(Efl_Canvas_Textgrid_Truecolor, bg) == offsetof(Evas_Textgrid_Truecolor, bg),
              "textgrid true colour background must line up");
static_assert(offsetof(Efl_Canvas_Textgrid_Color, a) == offsetof(Evas_Textgrid_Truecolor, fg.a),
              "textgrid true colour alpha must line up");
static_assert((int) EFL_CANVAS_TEXTGRID_ATTRIBUTE_FG_TRUECOLOR == 256,
              "fg_truecolor is bit 8 of the legacy bitfield");

EOLIAN static void
_efl_canvas_textgrid_truecolor_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o EINA_UNUSED, Eina_Bool enabled)
{
   evas_object_textgrid_truecolor_set(eo_obj, enabled);
}

EOLIAN static Eina_Bool
_efl_canvas_textgrid_truecolor_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   return o->truecolor_enabled != 0;
}

EOLIAN static Eina_Rw_Slice
_efl_canvas_textgrid_truecolor_row_get(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, int row)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   Eina_Rw_Slice slice = { 0 };

   evas_object_async_block(obj);
   if ((!o->truecolor_enabled) || (!o->cur.truecolors)) return slice;
   if ((row < 0) || (row >= o->cur.h)) return slice;

   /* the grid's own storage, so writing through it writes the grid */
   slice.mem = o->cur.truecolors + ((size_t) row * o->cur.w);
   slice.len = (size_t) o->cur.w * sizeof(Evas_Textgrid_Truecolor);

   return slice;
}

EOLIAN static void
_efl_canvas_textgrid_cell_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, int x, int y, Efl_Canvas_Textgrid_Cell cell)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);

   if ((x < 0) || (x >= o->cur.w) || (y < 0) || (y >= o->cur.h)) return;

   evas_object_async_block(obj);
   memcpy(o->cur.cells + ((size_t) y * o->cur.w) + x, &cell, sizeof(cell));

   /* unlike a row, a single cell marks itself */
   efl_canvas_textgrid_cells_update(eo_obj, x, y, 1, 1);
}

EOLIAN static Efl_Canvas_Textgrid_Cell
_efl_canvas_textgrid_cell_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o, int x, int y)
{
   Efl_Canvas_Textgrid_Cell cell = { 0, 0, 0, 0 };

   if ((x < 0) || (x >= o->cur.w) || (y < 0) || (y >= o->cur.h)) return cell;

   memcpy(&cell, o->cur.cells + ((size_t) y * o->cur.w) + x, sizeof(cell));

   return cell;
}

EOLIAN static void
_efl_canvas_textgrid_cells_update(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, int x, int y, int w, int h)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   int i, x2;

   RECTS_CLIP_TO_RECT(x, y, w, h, 0, 0, o->cur.w, o->cur.h);
   if ((w <= 0) || (h <= 0)) return;

   evas_object_async_block(obj);
   x2 = x + w - 1;
   for (i = 0; i < h; i++)
     {
        Evas_Object_Textgrid_Row *r = &(o->cur.rows[y + i]);
        int rx1 = x, rx2 = x2;

        /* A cell's glyph depends on its run: widen the damage to the run
         * boundaries, or a partial redraw leaves half a stale ligature. */
        if ((o->liga) && (o->liga->avail) && (o->cur.cells))
          {
             Evas_Textgrid_Cell *cl = o->cur.cells + ((y + i) * o->cur.w);

             while ((rx1 > 0) &&
                    evas_common_font_liga_trigger_check(&(o->liga->triggers),
                                                        cl[rx1 - 1].codepoint))
               rx1--;
             while ((rx2 < (o->cur.w - 1)) &&
                    evas_common_font_liga_trigger_check(&(o->liga->triggers),
                                                        cl[rx2 + 1].codepoint))
               rx2++;
          }

        if (r->ch1 < 0)
          {
             evas_object_textgrid_row_reset(o, r);
             r->ch1 = rx1;
             r->ch2 = rx2;
          }
        else
          {
             if (rx1 < r->ch1) r->ch1 = rx1;
             if (rx2 > r->ch2) r->ch2 = rx2;
          }
     }
   o->row_change = 1;
   o->changed = 1;
   evas_object_change(eo_obj, obj);
}

EOLIAN static void
_efl_canvas_textgrid_efl_object_dbg_info_get(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o EINA_UNUSED, Efl_Dbg_Info *root)
{
   efl_dbg_info_get(efl_super(eo_obj, MY_CLASS), root);
   Efl_Dbg_Info *group = EFL_DBG_INFO_LIST_APPEND(root, MY_CLASS_NAME);
   Efl_Dbg_Info *node;

   const char *text;
   int size;
   text = efl_text_font_family_get(eo_obj);
   size = efl_text_font_size_get(eo_obj);
   EFL_DBG_INFO_APPEND(group, "Font", EINA_VALUE_TYPE_STRING, text);
   EFL_DBG_INFO_APPEND(group, "Text size", EINA_VALUE_TYPE_INT, size);

   text = efl_text_font_source_get(eo_obj);
   EFL_DBG_INFO_APPEND(group, "Font source", EINA_VALUE_TYPE_STRING, text);

     {
        Eina_Size2D gsz = efl_canvas_textgrid_grid_size_get(eo_obj);

        node = EFL_DBG_INFO_LIST_APPEND(group, "Grid size");
        EFL_DBG_INFO_APPEND(node, "w", EINA_VALUE_TYPE_INT, gsz.w);
        EFL_DBG_INFO_APPEND(node, "h", EINA_VALUE_TYPE_INT, gsz.h);
     }
}

EVAS_API void
evas_object_textgrid_font_source_set(Eo *obj, const char *font_source)
{
   efl_text_font_source_set((Eo *) obj, font_source);
}

EVAS_API const char *
evas_object_textgrid_font_source_get(const Eo *obj)
{
   const char *font_source = NULL;
   font_source = efl_text_font_source_get((Eo *) obj);
   return font_source;
}

EVAS_API void
evas_object_textgrid_font_set(Eo *obj, const char *font_name, Evas_Font_Size font_size)
{
   efl_text_font_family_set((Eo *) obj, font_name);
   efl_text_font_size_set((Eo *) obj, font_size);
}

EVAS_API void
evas_object_textgrid_font_get(const Eo *obj, const char **font_name, Evas_Font_Size *font_size)
{
   if (font_name) *font_name = efl_text_font_family_get((Eo *) obj);
   if (font_size) *font_size = efl_text_font_size_get((Eo *) obj);
}

EVAS_API void
evas_object_textgrid_ligatures_set(Eo *eo_obj, Eina_Bool enabled)
{
   Evas_Object_Protected_Data *obj;
   Evas_Textgrid_Data *o;

   o = efl_data_scope_safe_get(eo_obj, MY_CLASS);
   if (!o) return;
   if ((!!enabled) == (o->liga != NULL)) return;

   obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   evas_object_async_block(obj);
   if (enabled)
     {
        o->liga = calloc(1, sizeof(Evas_Textgrid_Liga));
        if (!o->liga) return;
        if (o->cur.w > 0) _textgrid_liga_scratch_resize(o->liga, o->cur.w);
        _textgrid_liga_triggers_load(obj, o);
     }
   else
     {
        _textgrid_liga_free(o);
        _textgrid_cache_runs_drop(o);
     }
   evas_object_textgrid_rows_reset(eo_obj);
   o->changed = 1;
   o->row_change = 1;
   evas_object_change(eo_obj, obj);
}

EVAS_API Eina_Bool
evas_object_textgrid_ligatures_get(const Eo *eo_obj)
{
   Evas_Textgrid_Data *o = efl_data_scope_safe_get((Eo *)eo_obj, MY_CLASS);

   if (!o) return EINA_FALSE;
   return o->liga != NULL;
}

EVAS_API void
evas_object_textgrid_truecolor_set(Eo *eo_obj, Eina_Bool enabled)
{
   Evas_Object_Protected_Data *obj;
   Evas_Textgrid_Data *o;

   o = efl_data_scope_safe_get(eo_obj, MY_CLASS);
   if (!o) return;
   if ((!!enabled) == (!!o->truecolor_enabled)) return;

   obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   evas_object_async_block(obj);
   if (enabled)
     {
        o->truecolor_enabled = 1;
        if ((o->cur.w > 0) && (o->cur.h > 0))
          o->cur.truecolors = calloc(o->cur.w * o->cur.h,
                                     sizeof(Evas_Textgrid_Truecolor));
        /* On OOM the buffer stays NULL: rendering degrades to the palette
         * path until the next resize reallocates it. */
     }
   else
     {
        o->truecolor_enabled = 0;
        if (o->cur.truecolors)
          {
             free(o->cur.truecolors);
             o->cur.truecolors = NULL;
          }
     }
   /* On enable, cells may carry stale true color flags from a previous
    * enable period (or bits written before enabling); on disable, cells
    * that used true color fall back to the palette.  Re-render all rows. */
   evas_object_textgrid_rows_reset(eo_obj);
   o->changed = 1;
   o->row_change = 1;
   evas_object_change(eo_obj, obj);
}

EVAS_API Eina_Bool
evas_object_textgrid_truecolor_get(const Eo *eo_obj)
{
   Evas_Textgrid_Data *o = efl_data_scope_safe_get((Eo *)eo_obj, MY_CLASS);

   if (!o) return EINA_FALSE;
   return o->truecolor_enabled != 0;
}

EVAS_API Evas_Textgrid_Truecolor *
evas_object_textgrid_truecolor_cellrow_get(const Eo *eo_obj, int y)
{
   Evas_Textgrid_Data *o = efl_data_scope_safe_get((Eo *)eo_obj, MY_CLASS);

   if (!o) return NULL;
   if (!o->truecolor_enabled) return NULL;
   if (!o->cur.truecolors) return NULL;
   if ((y < 0) || (y >= o->cur.h)) return NULL;

   return o->cur.truecolors + (y * o->cur.w);
}

EVAS_API void
evas_object_textgrid_truecolor_cellrow_set(Eo *eo_obj, int y,
                                           const Evas_Textgrid_Truecolor *row)
{
   Evas_Object_Protected_Data *obj;
   Evas_Textgrid_Data *o = efl_data_scope_safe_get(eo_obj, MY_CLASS);

   if (!o) return;
   if (!row) return;
   if (!o->truecolor_enabled) return;
   if (!o->cur.truecolors) return;
   if ((y < 0) || (y >= o->cur.h)) return;

   obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   evas_object_async_block(obj);
   memcpy(o->cur.truecolors + (y * o->cur.w), row,
          o->cur.w * sizeof(Evas_Textgrid_Truecolor));
   _efl_canvas_textgrid_cells_update(eo_obj, o, 0, y, o->cur.w, 1);
}

/* The rest of Efl.Text_Font_Properties.
 *
 * Each is kept in font_props, so that it holds whichever order the properties
 * and the family are set in and survives a change of family, and applied to
 * the description, which is then reloaded: the path font_family takes. The
 * enums line up one-to-one with the Evas ones by construction; the casts are
 * checked by the static_asserts below.
 */
static_assert((int) EFL_TEXT_FONT_WEIGHT_NORMAL == (int) EVAS_FONT_WEIGHT_NORMAL,
              "font weight enums must agree");
static_assert((int) EFL_TEXT_FONT_WEIGHT_EXTRABLACK == (int) EVAS_FONT_WEIGHT_EXTRABLACK,
              "font weight enums must agree");
static_assert((int) EFL_TEXT_FONT_SLANT_NORMAL == (int) EVAS_FONT_SLANT_NORMAL,
              "font slant enums must agree");
static_assert((int) EFL_TEXT_FONT_SLANT_ITALIC == (int) EVAS_FONT_SLANT_ITALIC,
              "font slant enums must agree");
static_assert((int) EFL_TEXT_FONT_WIDTH_NORMAL == (int) EVAS_FONT_WIDTH_NORMAL,
              "font width enums must agree");
static_assert((int) EFL_TEXT_FONT_WIDTH_ULTRAEXPANDED == (int) EVAS_FONT_WIDTH_ULTRAEXPANDED,
              "font width enums must agree");

static void
_textgrid_font_props_changed(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o)
{
   Evas_Object_Protected_Data *obj = efl_data_scope_get(eo_obj, EFL_CANVAS_OBJECT_CLASS);
   Evas_Font_Description *fdesc;

   evas_object_async_block(obj);
   if (!o->cur.font_description_normal) return;

   fdesc = evas_font_desc_dup(o->cur.font_description_normal);
   evas_font_props_apply(&o->font_props, fdesc);
   if (!evas_font_desc_cmp(fdesc, o->cur.font_description_normal))
     {
        evas_font_desc_unref(fdesc);
        return;
     }

   evas_font_desc_unref(o->cur.font_description_normal);
   o->cur.font_description_normal = fdesc;
   _evas_textgrid_font_reload(eo_obj, o);
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_weight_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, Efl_Text_Font_Weight font_weight)
{
   o->font_props.weight = font_weight;
   o->font_props.set |= EVAS_FONT_PROP_WEIGHT;
   _textgrid_font_props_changed(eo_obj, o);
}

EOLIAN static Efl_Text_Font_Weight
_efl_canvas_textgrid_efl_text_font_properties_font_weight_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   if (!o->cur.font_description_normal)
     return (Efl_Text_Font_Weight) o->font_props.weight;

   return (Efl_Text_Font_Weight) o->cur.font_description_normal->weight;
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_slant_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, Efl_Text_Font_Slant font_slant)
{
   o->font_props.slant = font_slant;
   o->font_props.set |= EVAS_FONT_PROP_SLANT;
   _textgrid_font_props_changed(eo_obj, o);
}

EOLIAN static Efl_Text_Font_Slant
_efl_canvas_textgrid_efl_text_font_properties_font_slant_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   if (!o->cur.font_description_normal)
     return (Efl_Text_Font_Slant) o->font_props.slant;

   return (Efl_Text_Font_Slant) o->cur.font_description_normal->slant;
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_width_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, Efl_Text_Font_Width font_width)
{
   o->font_props.width = font_width;
   o->font_props.set |= EVAS_FONT_PROP_WIDTH;
   _textgrid_font_props_changed(eo_obj, o);
}

EOLIAN static Efl_Text_Font_Width
_efl_canvas_textgrid_efl_text_font_properties_font_width_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   if (!o->cur.font_description_normal)
     return (Efl_Text_Font_Width) o->font_props.width;

   return (Efl_Text_Font_Width) o->cur.font_description_normal->width;
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_lang_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, const char *font_lang)
{
   eina_stringshare_replace(&o->font_props.lang,
                            evas_font_lang_normalize(font_lang ? font_lang : "auto"));
   o->font_props.set |= EVAS_FONT_PROP_LANG;
   _textgrid_font_props_changed(eo_obj, o);
}

EOLIAN static const char *
_efl_canvas_textgrid_efl_text_font_properties_font_lang_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   if (!o->cur.font_description_normal) return o->font_props.lang;

   return o->cur.font_description_normal->lang;
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_fallbacks_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, const char *font_fallbacks)
{
   eina_stringshare_replace(&o->font_props.fallbacks, font_fallbacks);
   o->font_props.set |= EVAS_FONT_PROP_FALLBACKS;
   _textgrid_font_props_changed(eo_obj, o);
}

EOLIAN static const char *
_efl_canvas_textgrid_efl_text_font_properties_font_fallbacks_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   if (!o->cur.font_description_normal) return o->font_props.fallbacks;

   return o->cur.font_description_normal->fallbacks;
}

EOLIAN static void
_efl_canvas_textgrid_efl_text_font_properties_font_bitmap_scalable_set(Eo *eo_obj, Efl_Canvas_Textgrid_Data *o, Efl_Text_Font_Bitmap_Scalable bitmap_scalable)
{
   if (o->cur.bitmap_scalable == bitmap_scalable) return;
   o->prev.bitmap_scalable = o->cur.bitmap_scalable;
   o->cur.bitmap_scalable = bitmap_scalable;
   _evas_textgrid_font_reload(eo_obj, o);
}

EOLIAN static Efl_Text_Font_Bitmap_Scalable
_efl_canvas_textgrid_efl_text_font_properties_font_bitmap_scalable_get(const Eo *eo_obj EINA_UNUSED, Efl_Canvas_Textgrid_Data *o)
{
   return o->cur.bitmap_scalable;
}

#define EFL_CANVAS_TEXTGRID_EXTRA_OPS \
   EFL_OBJECT_OP_FUNC(efl_dbg_info_get, _efl_canvas_textgrid_efl_object_dbg_info_get)

#include "efl_canvas_textgrid.eo.c"
#include "efl_canvas_textgrid_eo.legacy.c"
