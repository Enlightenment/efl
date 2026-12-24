#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define ELM_LAYOUT_PROTECTED
#define EFL_UI_LAYOUT_PART_BOX_PROTECTED
#define EFL_UI_LAYOUT_PART_TABLE_PROTECTED
#define EFL_PART_PROTECTED

#include <Elementary.h>

#include "elm_priv.h"
#include "elm_widget_layout.h"
#include "elm_part_helper.h"

#include "../evas/canvas/evas_box_eo.h"
#include "../evas/canvas/evas_table_eo.h"

/* layout internals for box & table */
Eina_Bool    _efl_ui_layout_box_append(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Evas_Object *child);
Eina_Bool    _efl_ui_layout_box_prepend(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Evas_Object *child);
Eina_Bool    _efl_ui_layout_box_insert_before(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Evas_Object *child, const Evas_Object *reference);
Eina_Bool    _efl_ui_layout_box_insert_at(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Evas_Object *child, unsigned int pos);
Evas_Object *_efl_ui_layout_box_remove(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Evas_Object *child);
Eina_Bool    _efl_ui_layout_box_remove_all(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Eina_Bool clear);
Eina_Bool    _efl_ui_layout_table_pack(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Evas_Object *child, unsigned short col, unsigned short row, unsigned short colspan, unsigned short rowspan);
void         _efl_ui_layout_table_cell_clamp(int *pos, int *span);
Evas_Object *_efl_ui_layout_table_unpack(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Evas_Object *child);
Eina_Bool    _efl_ui_layout_table_clear(Eo *obj, Efl_Ui_Layout_Data *sd, const char *part, Eina_Bool clear);

#define BOX_CLASS   EFL_UI_LAYOUT_PART_BOX_CLASS
#define TABLE_CLASS EFL_UI_LAYOUT_PART_TABLE_CLASS

typedef struct _Layout_Part_Data   Efl_Ui_Layout_Box_Data;
typedef struct _Layout_Part_Data   Efl_Ui_Layout_Table_Data;

struct _Layout_Part_Data
{
   Efl_Ui_Layout         *obj; // no ref
   Efl_Ui_Layout_Data    *sd;  // data xref
   Eina_Stringshare      *part;
   unsigned char          temp;
};

static void
_efl_ui_layout_part_set_real_part(Eo *obj, struct _Layout_Part_Data *pd, Eo *layout, const char *part)
{
   pd->obj = layout;
   pd->sd = efl_data_xref(pd->obj, EFL_UI_LAYOUT_BASE_CLASS, obj);
   eina_stringshare_replace(&pd->part, part);
   pd->temp = 1;
}

Eo *
_efl_ui_layout_pack_proxy_get(Efl_Ui_Layout *obj, Edje_Part_Type type, const char *part)
{
   if (type == EDJE_PART_TYPE_BOX)
     return efl_add(BOX_CLASS, obj,
                   _efl_ui_layout_part_set_real_part(efl_added, efl_data_scope_get(efl_added, BOX_CLASS), obj, part));
   else if (type == EDJE_PART_TYPE_TABLE)
     return efl_add(TABLE_CLASS, obj,
                   _efl_ui_layout_part_set_real_part(efl_added, efl_data_scope_get(efl_added, TABLE_CLASS), obj, part));
   else
     return NULL;
}

// The evas box or table behind a part. The layout widget is not the edje: the
// edje is its resize object, and asking the widget gives nothing.
static Eo *
_pack_real(Efl_Ui_Layout_Box_Data *pd)
{
   Eo *pack;

   ELM_WIDGET_DATA_GET_OR_RETURN(pd->obj, wd, NULL);
   edje_object_freeze(wd->resize_obj);
   pack = (Eo *) edje_object_part_object_get(wd->resize_obj, pd->part);
   edje_object_thaw(wd->resize_obj);
   return pack;
}

// The evas box does not implement Efl.Pack.Linear, so the position of a
// child and the child at a position come from its option list.
static Efl_Gfx_Entity *
_box_nth(Eo *pack, int index)
{
   Evas_Object_Box_Option *opt;
   Evas_Object_Box_Data *priv;
   int count;

   if (!pack) return NULL;
   priv = efl_data_scope_get(pack, EVAS_BOX_CLASS);
   count = eina_list_count(priv->children);
   if (!count) return NULL;
   // As Efl.Pack.Linear says and Efl.Ui.Box does: -1 is the last, and an
   // index out of range gives the first or the last.
   if (index <= -count) index = 0;
   else if (index >= count) index = count - 1;
   else if (index < 0) index += count;
   opt = eina_list_nth(priv->children, index);
   if (!opt) return NULL;
   return opt->obj;
}

static int
_box_index(Eo *pack, const Efl_Gfx_Entity *subobj)
{
   Evas_Object_Box_Option *opt;
   Evas_Object_Box_Data *priv;
   Eina_List *l;
   int i = 0;

   if (!pack) return -1;
   priv = efl_data_scope_get(pack, EVAS_BOX_CLASS);
   EINA_LIST_FOREACH(priv->children, l, opt)
     {
        if (opt->obj == subobj) return i;
        i++;
     }
   return -1;
}

EOLIAN static void
_efl_ui_layout_part_box_efl_object_destructor(Eo *obj, Efl_Ui_Layout_Table_Data *pd)
{
   ELM_PART_HOOK;
   efl_data_xunref(pd->obj, pd->sd, obj);
   eina_stringshare_del(pd->part);
   efl_destructor(efl_super(obj, BOX_CLASS));
}

EOLIAN static Eina_Iterator *
_efl_ui_layout_part_box_efl_container_content_iterate(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd)
{
   Eina_Iterator *it;

   Eo *pack = _pack_real(pd);
   it = evas_object_box_iterator_new(pack);
   // The iterator follows the evas box: the part proxy is temporary and is
   // gone when the call returns.
   return efl_canvas_iterator_create(pack, it, NULL);
}

EOLIAN static int
_efl_ui_layout_part_box_efl_container_content_count(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd)
{
   Eo *pack = _pack_real(pd);
   return evas_obj_box_count(pack);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_pack_clear(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd)
{
   return _efl_ui_layout_box_remove_all(pd->obj, pd->sd, pd->part, EINA_TRUE);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_unpack_all(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd)
{
   return _efl_ui_layout_box_remove_all(pd->obj, pd->sd, pd->part, EINA_FALSE);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_unpack(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd, Efl_Gfx_Entity *subobj)
{
   return _efl_ui_layout_box_remove(pd->obj, pd->sd, pd->part, subobj) != NULL;
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_pack(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd, Efl_Gfx_Entity *subobj)
{
   return _efl_ui_layout_box_append(pd->obj, pd->sd, pd->part, subobj);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_linear_pack_begin(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd, Efl_Gfx_Entity *subobj)
{
   return _efl_ui_layout_box_prepend(pd->obj, pd->sd, pd->part, subobj);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_linear_pack_end(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd, Efl_Gfx_Entity *subobj)
{
   return _efl_ui_layout_box_append(pd->obj, pd->sd, pd->part, subobj);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_linear_pack_before(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd, Efl_Gfx_Entity *subobj, const Efl_Gfx_Entity *existing)
{
   return _efl_ui_layout_box_insert_before(pd->obj, pd->sd, pd->part, subobj, existing);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_linear_pack_after(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd, Efl_Gfx_Entity *subobj, const Efl_Gfx_Entity *existing)
{
   const Efl_Gfx_Entity *other;
   int index;

   Eo *pack = _pack_real(pd);
   index = _box_index(pack, existing);
   if (index < 0) return EINA_FALSE;

   // _box_nth clamps, so the last one has to be told apart first.
   other = ((index + 1) < evas_obj_box_count(pack)) ? _box_nth(pack, index + 1) : NULL;
   if (other)
     return _efl_ui_layout_box_insert_before(pd->obj, pd->sd, pd->part, subobj, other);

   return efl_pack_end(obj, subobj);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_box_efl_pack_linear_pack_at(Eo *obj, Efl_Ui_Layout_Box_Data *pd, Efl_Gfx_Entity *subobj, int index)
{
   int count = evas_obj_box_count(_pack_real(pd));

   // Before -count it is a pack_begin, from count on a pack_end.
   if (index < -count) return efl_pack_begin(obj, subobj);
   if (index >= count) return efl_pack_end(obj, subobj);
   if (index < 0) index += count;
   return _efl_ui_layout_box_insert_at(pd->obj, pd->sd, pd->part, subobj, index);
}

EOLIAN static Efl_Gfx_Entity *
_efl_ui_layout_part_box_efl_pack_linear_pack_content_get(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd, int index)
{
   return _box_nth(_pack_real(pd), index);
}

EOLIAN static Efl_Gfx_Entity *
_efl_ui_layout_part_box_efl_pack_linear_pack_unpack_at(Eo *obj, Efl_Ui_Layout_Box_Data *pd, int index)
{
   Efl_Gfx_Entity *subobj;

   Eo *pack = _pack_real(pd);

   subobj = _box_nth(pack, index);
   if (!subobj) return NULL;
   if (efl_pack_unpack(obj, subobj))
     return subobj;

   ERR("failed to remove %p from %p (item %d)", subobj, pd->obj, index);
   return NULL;
}

EOLIAN static int
_efl_ui_layout_part_box_efl_pack_linear_pack_index_get(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd, const Efl_Gfx_Entity *subobj)
{
   Eo *pack = _pack_real(pd);
   return _box_index(pack, subobj);
}

EOLIAN static Efl_Ui_Layout_Orientation
_efl_ui_layout_part_box_efl_ui_layout_orientable_orientation_get(const Eo *obj EINA_UNUSED, Efl_Ui_Layout_Box_Data *pd)
{
   // obj is the part proxy; the widget holding the edje is pd->obj.
   ELM_WIDGET_DATA_GET_OR_RETURN(pd->obj, wd, EFL_UI_LAYOUT_ORIENTATION_DEFAULT);

   return efl_ui_layout_orientation_get(efl_part(wd->resize_obj, pd->part));
}


/* Table proxy implementation */

EOLIAN static void
_efl_ui_layout_part_table_efl_object_destructor(Eo *obj, Efl_Ui_Layout_Table_Data *pd)
{
   ELM_PART_HOOK;
   efl_data_xunref(pd->obj, pd->sd, obj);
   eina_stringshare_del(pd->part);
   efl_destructor(efl_super(obj, TABLE_CLASS));
}

EOLIAN static Eina_Iterator *
_efl_ui_layout_part_table_efl_container_content_iterate(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd)
{
   Eina_Iterator *it;

   Eo *pack = _pack_real(pd);

   it = evas_object_table_iterator_new(pack);

   // As for the box part, the proxy is temporary, so follow the evas table.
   return efl_canvas_iterator_create(pack, it, NULL);
}

EOLIAN static int
_efl_ui_layout_part_table_efl_container_content_count(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd)
{
   Eo *pack = _pack_real(pd);
   return evas_obj_table_count(pack);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_table_efl_pack_pack_clear(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd)
{
   return _efl_ui_layout_table_clear(pd->obj, pd->sd, pd->part, EINA_TRUE);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_table_efl_pack_unpack_all(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd)
{
   return _efl_ui_layout_table_clear(pd->obj, pd->sd, pd->part, EINA_FALSE);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_table_efl_pack_unpack(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, Efl_Gfx_Entity *subobj)
{
   if (!subobj) return EINA_FALSE;
   return _efl_ui_layout_table_unpack(pd->obj, pd->sd, pd->part, subobj) == subobj;
}


EOLIAN static Eina_Bool
_efl_ui_layout_part_table_efl_pack_pack(Eo *obj, Efl_Ui_Layout_Table_Data *pd, Efl_Gfx_Entity *subobj)
{
   int last_col = -1, last_row = -1;
   int hcol = -1, hrow = -1, hcolspan = 1, hrowspan = 1;
   Eina_Iterator *iter;
   Eo *pack, *element;

   efl_gfx_hint_cell_get(subobj, &hcol, &hrow, &hcolspan, &hrowspan);
   if ((hcol >= 0) && (hrow >= 0))
     return efl_pack_table(obj, subobj, hcol, hrow, hcolspan, hrowspan);

   // As Efl.Ui.Table does, with no column limit: after the last cell covered
   // in the last row covered, an empty table starts at 0,0.
   pack = _pack_real(pd);
   iter = evas_object_table_iterator_new(pack);
   EINA_ITERATOR_FOREACH(iter, element)
     {
        unsigned short item_col, item_row, item_colspan, item_rowspan;
        int end_col, end_row;

        evas_object_table_pack_get(pack, element, &item_col, &item_row,
                                   &item_colspan, &item_rowspan);
        end_col = item_col + item_colspan - 1;
        end_row = item_row + item_rowspan - 1;
        if ((end_row > last_row) ||
            ((end_row == last_row) && (end_col > last_col)))
          {
             last_col = end_col;
             last_row = end_row;
          }
     }
   eina_iterator_free(iter);

   last_col++;
   if (last_row < 0) last_row = 0;

   return _efl_ui_layout_table_pack(pd->obj, pd->sd, pd->part, subobj, last_col, last_row, 1, 1);
}


EOLIAN static Eina_Bool
_efl_ui_layout_part_table_efl_pack_table_pack_table(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, Efl_Gfx_Entity *subobj, int col, int row, int colspan, int rowspan)
{
   _efl_ui_layout_table_cell_clamp(&col, &colspan);
   _efl_ui_layout_table_cell_clamp(&row, &rowspan);
   if (!_efl_ui_layout_table_pack(pd->obj, pd->sd, pd->part, subobj, col, row, colspan, rowspan))
     return EINA_FALSE;

   efl_gfx_hint_cell_set(subobj, col, row, colspan, rowspan);
   return EINA_TRUE;
}

EOLIAN static Efl_Gfx_Entity *
_efl_ui_layout_part_table_efl_pack_table_table_content_get(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, int col, int row)
{
   Eo *pack = _pack_real(pd);
   return evas_object_table_child_get(pack, col, row);
}

EOLIAN static Eina_Iterator *
_efl_ui_layout_part_table_efl_pack_table_table_contents_get(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, int col, int row, Eina_Bool below)
{
   // contents at col,row - see also Efl.Ui.Table or edje_containers.c
   // not reusing edje's iterator because the container would be wrong

   Eina_List *list, *l = NULL;
   Evas_Object *sobj;
   unsigned short c, r, cs, rs;

   Eo *pack = _pack_real(pd);

   list = evas_object_table_children_get(pack);
   EINA_LIST_FREE(list, sobj)
     {
        evas_object_table_pack_get(pack, sobj, &c, &r, &cs, &rs);

        if (((int) c == col) && ((int) r == row))
          list = eina_list_append(list, sobj);
        else if (below)
          {
             if (((int) c <= col) && ((int) (c + cs) >= col) &&
                 ((int) r <= row) && ((int) (r + rs) >= row))
               list = eina_list_append(list, sobj);
          }
     }

   return efl_canvas_iterator_create(pd->obj, eina_list_iterator_new(l), l);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_table_efl_pack_table_table_cell_column_get(const Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, Efl_Gfx_Entity * subobj, int *col, int *colspan)
{
   unsigned short c, cs;
   Eina_Bool ret;

   Eo *pack = _pack_real(pd);

   ret = evas_object_table_pack_get(pack, subobj, &c, NULL, &cs, NULL);
   if (col) *col = c;
   if (colspan) *colspan = cs;

   return ret;
}

static Eina_Bool
_table_child_is_mine(Eo *pack, Efl_Gfx_Entity *subobj)
{
   return pack && subobj && (evas_object_smart_parent_get(subobj) == pack);
}

EOLIAN static void
_efl_ui_layout_part_table_efl_pack_table_table_cell_column_set(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, Efl_Gfx_Entity * subobj, int col, int colspan)
{
   unsigned short r, rs;

   Eo *pack = _pack_real(pd);

   if (!_table_child_is_mine(pack, subobj)) return;
   if (!evas_object_table_pack_get(pack, subobj, NULL, &r, NULL, &rs)) return;
   _efl_ui_layout_table_cell_clamp(&col, &colspan);
   if (!evas_object_table_pack(pack, subobj, col, r, colspan, rs)) return;
   efl_gfx_hint_cell_set(subobj, col, r, colspan, rs);
}

EOLIAN static Eina_Bool
_efl_ui_layout_part_table_efl_pack_table_table_cell_row_get(const Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, Efl_Gfx_Entity * subobj, int *row, int *rowspan)
{
   unsigned short r, rs;
   Eina_Bool ret;

   Eo *pack = _pack_real(pd);

   ret = evas_object_table_pack_get(pack, subobj, NULL, &r, NULL, &rs);
   if (row) *row = r;
   if (rowspan) *rowspan = rs;

   return ret;
}

EOLIAN static void
_efl_ui_layout_part_table_efl_pack_table_table_cell_row_set(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, Efl_Gfx_Entity * subobj, int row, int rowspan)
{
   unsigned short c, cs;

   Eo *pack = _pack_real(pd);

   if (!_table_child_is_mine(pack, subobj)) return;
   if (!evas_object_table_pack_get(pack, subobj, &c, NULL, &cs, NULL)) return;
   _efl_ui_layout_table_cell_clamp(&row, &rowspan);
   if (!evas_object_table_pack(pack, subobj, c, row, cs, rowspan)) return;
   efl_gfx_hint_cell_set(subobj, c, row, cs, rowspan);
}

EOLIAN static void
_efl_ui_layout_part_table_efl_pack_table_table_size_get(const Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd, int *cols, int *rows)
{
   Eo *pack = _pack_real(pd);
   evas_object_table_col_row_size_get(pack, cols, rows);
}

EOLIAN static int
_efl_ui_layout_part_table_efl_pack_table_table_columns_get(const Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd)
{
   int cols, rows;

   Eo *pack = _pack_real(pd);
   evas_object_table_col_row_size_get(pack, &cols, &rows);
   return cols;
}

EOLIAN static int
_efl_ui_layout_part_table_efl_pack_table_table_rows_get(const Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd)
{
   int cols, rows;

   Eo *pack = _pack_real(pd);
   evas_object_table_col_row_size_get(pack, &cols, &rows);
   return rows;
}

EOLIAN static void
_efl_ui_layout_part_table_efl_pack_table_table_rows_set(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd EINA_UNUSED, int rows EINA_UNUSED)
{
   ERR("This API is currently not supported on table parts");
}

EOLIAN static void
_efl_ui_layout_part_table_efl_pack_table_table_columns_set(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd EINA_UNUSED, int cols EINA_UNUSED)
{
   ERR("This API is currently not supported on table parts");
}

EOLIAN static void
_efl_ui_layout_part_table_efl_pack_table_table_size_set(Eo *obj EINA_UNUSED, Efl_Ui_Layout_Table_Data *pd EINA_UNUSED, int cols EINA_UNUSED, int rows EINA_UNUSED)
{
   ERR("This API is currently not supported on table parts");
}

#include "efl_ui_layout_part_box.eo.c"
#include "efl_ui_layout_part_table.eo.c"
