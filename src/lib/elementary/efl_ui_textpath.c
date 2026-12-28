#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define ELM_LAYOUT_PROTECTED
#define EFL_PART_PROTECTED

#include <Elementary.h>
#include "elm_priv.h"

#include "elm_widget_layout.h"
#include "efl_ui_textpath_part.eo.h"
#include "elm_part_helper.h"


#define MY_CLASS EFL_UI_TEXTPATH_CLASS
#define MY_CLASS_NAME "Efl.Ui.Textpath"
#define LEGACY_TEXT_PART_NAME "elm.text"
#define EFL_UI_TEXT_PART_NAME "efl.text"

#define SLICE_DEFAULT_NO 99
#define SLICE_MAX_NO 10000 /* every slice is a quad of the map */
typedef struct _Efl_Ui_Textpath_Point Efl_Ui_Textpath_Point;
typedef struct _Efl_Ui_Textpath_Line Efl_Ui_Textpath_Line;
typedef struct _Efl_Ui_Textpath_Segment Efl_Ui_Textpath_Segment;
typedef struct _Efl_Ui_Textpath_Data Efl_Ui_Textpath_Data;

struct _Efl_Ui_Textpath_Point
{
   double x;
   double y;
};

struct _Efl_Ui_Textpath_Line
{
   Efl_Ui_Textpath_Point start;
   Efl_Ui_Textpath_Point end;
};

struct _Efl_Ui_Textpath_Segment
{
   EINA_INLIST;
   int length;
   Efl_Gfx_Path_Command_Type type;
   union
     {
        Eina_Bezier bezier;
        Efl_Ui_Textpath_Line line;
     };
   Eina_Bool joined : 1; /* a curve carrying on from the curve before it */
};

/* If you need to draw slices using Evas Line,
 * define the following debug flag manually. */
//#define EFL_UI_TEXTPATH_LINE_DEBUG

struct _Efl_Ui_Textpath_Data
{
   Evas_Object *text_obj;
   char *text;
   Eina_Strbuf *user_style;
   Efl_Gfx_Path *path;
   Eina_Binbuf *circle_path; /* the circle as this widget laid it */
   struct {
        double x, y;
        double radius;
        double start_angle;
   } circle;
   Efl_Ui_Textpath_Direction direction;
   int slice_no;
   Eina_Bool ellipsis;

   Eina_Inlist *segments;
   int total_length;
#ifdef EFL_UI_TEXTPATH_LINE_DEBUG
   Eina_List *lines;
#endif
   Eina_Bool need_redraw : 1;
   Eina_Bool circular : 1;   //TODO: Remove this flag when elm_textpath_circle_set() is removed.
};

#define EFL_UI_TEXTPATH_DATA_GET(o, sd) \
   Efl_Ui_Textpath_Data *sd = efl_data_scope_get(o, EFL_UI_TEXTPATH_CLASS)

static inline double
_rad_to_deg(double rad)
{
   return 180 * rad / M_PI;
}

static void
_segment_draw(Efl_Ui_Textpath_Data *pd, int slice_no, double dt, double dist,
              int w1, int cmp, Evas_Map *map, Eina_Bezier bezier, Eina_Bool joined,
              int *last_x1, int *last_y1, int *last_x2, int *last_y2)
{
   int i;
   double u0, u1, v0, v1;
   double t;
   double px, py, px2, py2;
   Eina_Rect r;
   Eina_Vector2 vec, nvec, vec0, vec1, vec2, vec3;
   Eina_Matrix2 mat;
#ifdef EFL_UI_TEXTPATH_LINE_DEBUG
   static Eina_Bool yello_color_flag = EINA_FALSE;
   yello_color_flag = !yello_color_flag;
#endif

   r = efl_gfx_entity_geometry_get(pd->text_obj);
   eina_matrix2_values_set(&mat, 0.0, -1.0, 1.0, 0.0);

   eina_bezier_values_get(&bezier, NULL, NULL, NULL, NULL, NULL, NULL, &px2, &py2);
   t = 0;
   eina_bezier_point_at(&bezier, t, &px, &py);
   eina_bezier_point_at(&bezier, t + dt, &px2, &py2);

   vec.x = (px2 - px);
   vec.y = (py2 - py);
   eina_vector2_normalize(&nvec, &vec);

   eina_vector2_transform(&vec, &mat, &nvec);
   eina_vector2_normalize(&nvec, &vec);
   eina_vector2_scale(&vec, &nvec, ((double) r.h) * 0.5);

   vec1.x = (vec.x + px);
   vec1.y = (vec.y + py);
   vec2.x = (-vec.x + px);
   vec2.y = (-vec.y + py);

   if (!joined)
     {
        *last_x1 = (int) round(vec1.x + r.x);
        *last_y1 = (int) round(vec1.y + r.y);
        *last_x2 = (int) round(vec2.x + r.x);
        *last_y2 = (int) round(vec2.y + r.y);
     }

   //add points to map
   for (i = 0; i < slice_no; i++)
     {
        int mp0_x, mp0_y;
        int mp1_x, mp1_y;
        int mp2_x, mp2_y;
        int mp3_x, mp3_y;
        double next_dt = dt;

        //v0, v3
        vec0.x = vec1.x;
        vec0.y = vec1.y;
        vec3.x = vec2.x;
        vec3.y = vec2.y;

        //UV
        u0 = w1 + i * dist;
        u1 = u0 + dist;
        if (u1 > r.w)
          u1 = r.w;
        v0 = (double) 0;
        v1 = (double) r.h;

        /* If u1 is modified not to exceed its end,
         * modify next_dt according to changes of dist. */
        if (u1 < u0 + dist)
          next_dt = dt * (u1 - u0) / dist;

        //v1, v2
        t = (double) (i * dt) + next_dt;
        eina_bezier_point_at(&bezier, t, &px, &py);
        eina_bezier_point_at(&bezier, t + next_dt, &px2, &py2);

        vec.x = (px2 - px);
        vec.y = (py2 - py);
        eina_vector2_normalize(&nvec, &vec);
        eina_vector2_transform(&vec, &mat, &nvec);
        eina_vector2_normalize(&nvec, &vec);
        eina_vector2_scale(&vec, &nvec, ((double) r.h) * 0.5);

        vec1.x = (vec.x + px);
        vec1.y = (vec.y + py);
        vec2.x = (-vec.x + px);
        vec2.y = (-vec.y + py);

        /* Set mp1, mp2 position according to difference between
         * previous points and next points.
         * It improves smoothness of curve's slope changing.
         * But, it can cause huge differeces from actual positions. */
        mp0_x = *last_x1;
        mp0_y = *last_y1;
        mp1_x = *last_x1 + (int) round(vec1.x - vec0.x);
        mp1_y = *last_y1 + (int) round(vec1.y - vec0.y);
        mp2_x = *last_x2 + (int) round(vec2.x - vec3.x);
        mp2_y = *last_y2 + (int) round(vec2.y - vec3.y);
        mp3_x = *last_x2;
        mp3_y = *last_y2;

        /* It reduces differences between actual position and modified position. */
        mp1_x += (int)round(((double)vec1.x - mp1_x) / 2);
        mp1_y += (int)round(((double)vec1.y - mp1_y) / 2);
        mp2_x += (int)round(((double)vec2.x - mp2_x) / 2);
        mp2_y += (int)round(((double)vec2.y - mp2_y) / 2);

        evas_map_point_coord_set(map, cmp + i * 4, mp0_x, mp0_y, 0);
        evas_map_point_coord_set(map, cmp + i * 4 + 1, mp1_x, mp1_y, 0);
        evas_map_point_coord_set(map, cmp + i * 4 + 2, mp2_x, mp2_y, 0);
        evas_map_point_coord_set(map, cmp + i * 4 + 3, mp3_x, mp3_y, 0);

        evas_map_point_image_uv_set(map, cmp + i * 4, u0, v0);
        evas_map_point_image_uv_set(map, cmp + i * 4 + 1, u1, v0);
        evas_map_point_image_uv_set(map, cmp + i * 4 + 2, u1, v1);
        evas_map_point_image_uv_set(map, cmp + i * 4 + 3, u0, v1);

        *last_x1 = mp1_x;
        *last_y1 = mp1_y;
        *last_x2 = mp2_x;
        *last_y2 = mp2_y;

#ifdef EFL_UI_TEXTPATH_LINE_DEBUG
        Evas_Object *line = evas_object_line_add(evas_object_evas_get(pd->text_obj));
        pd->lines = eina_list_append(pd->lines, line);
        if (yello_color_flag)
          evas_object_color_set(line, 255, 255, 0, 255);
        else
          evas_object_color_set(line, 255, 0, 0, 255);
        evas_object_line_xy_set(line,
                                mp0_x, mp0_y,
                                mp1_x, mp1_y);
        evas_object_show(line);

        line = evas_object_line_add(evas_object_evas_get(pd->text_obj));
        pd->lines = eina_list_append(pd->lines, line);
        if (yello_color_flag)
          evas_object_color_set(line, 255, 255, 0, 255);
        else
          evas_object_color_set(line, 255, 0, 0, 255);
        evas_object_line_xy_set(line,
                                mp1_x, mp1_y,
                                mp2_x, mp2_y);
        evas_object_show(line);

        line = evas_object_line_add(evas_object_evas_get(pd->text_obj));
        pd->lines = eina_list_append(pd->lines, line);
        if (yello_color_flag)
          evas_object_color_set(line, 255, 255, 0, 255);
        else
          evas_object_color_set(line, 255, 0, 0, 255);
        evas_object_line_xy_set(line,
                                mp2_x, mp2_y,
                                mp3_x, mp3_y);
        evas_object_show(line);

        line = evas_object_line_add(evas_object_evas_get(pd->text_obj));
        pd->lines = eina_list_append(pd->lines, line);
        if (yello_color_flag)
          evas_object_color_set(line, 255, 255, 0, 255);
        else
          evas_object_color_set(line, 255, 0, 0, 255);
        evas_object_line_xy_set(line,
                                mp3_x, mp3_y,
                                mp0_x, mp0_y);
        evas_object_show(line);
#endif

        if (u1 >= r.w) break;
     }
}

static void
_text_on_line_draw(Efl_Ui_Textpath_Data *pd, int w1, int w2, int cmp, Evas_Map *map,
                   Efl_Ui_Textpath_Line line, Eina_Bool whole)
{
   double x1, x2, y1, y2;
   double line_len_2, line_len, len, sina, cosa;
   Eina_Rect r;

   x1 = line.start.x;
   y1 = line.start.y;
   x2 = line.end.x;
   y2 = line.end.y;

   line_len_2 = (x2 - x1)*(x2 - x1) + (y2 - y1)*(y2 - y1);
   len = w2 - w1;
   if (!whole && (line_len_2 > (len * len)))
     {
        line_len = sqrt(line_len_2);
        x2 = x1 + len * (x2 - x1) / line_len;
        y2 = y1 + len * (y2 - y1) / line_len;
        line_len_2 = (x2 - x1)*(x2 - x1) + (y2 - y1)*(y2 - y1);
     }

   len = sqrt(line_len_2);
   sina = (y2 - y1) / len;
   cosa = (x2 - x1) / len;

   r = efl_gfx_entity_geometry_get(pd->text_obj);
   r.h /= 2;
   evas_map_point_coord_set(map, cmp + 3, x1 - r.h * sina, y1 + r.h * cosa, 0);
   evas_map_point_coord_set(map, cmp + 2, x2 - r.h * sina, y2 + r.h * cosa, 0);
   evas_map_point_coord_set(map, cmp + 1, x2 + r.h * sina, y2 - r.h * cosa, 0);
   evas_map_point_coord_set(map, cmp + 0, x1 + r.h * sina, y1 - r.h * cosa, 0);

   r.h *= 2;
   evas_map_point_image_uv_set(map, cmp + 0, w1, 0);
   evas_map_point_image_uv_set(map, cmp + 1, w2, 0);
   evas_map_point_image_uv_set(map, cmp + 2, w2, r.h);
   evas_map_point_image_uv_set(map, cmp + 3, w1, r.h);
}

static int
_map_point_calc(Efl_Ui_Textpath_Data *pd)
{
   int map_no = 0;
   Efl_Ui_Textpath_Segment *seg;

   EINA_INLIST_FOREACH(pd->segments, seg)
     {
        if (seg->type == EFL_GFX_PATH_COMMAND_TYPE_LINE_TO)
          {
             map_no++;
          }
        else if (seg->type == EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO)
          {
             int no = (int)ceil(pd->slice_no * seg->length / (double)pd->total_length);
             if (no == 0) no = 1;
             map_no += no;
          }
     }
   map_no *= 4;

   return map_no;
}

static void
_text_draw(Efl_Ui_Textpath_Data *pd)
{
   Efl_Ui_Textpath_Segment *seg;
   Evas_Map *map;
   int w1, w2;
   int remained_w;
   int cur_map_point = 0, map_point_no;
   Eina_Size2D sz;
   int last_x1, last_y1, last_x2, last_y2;

   last_x1 = last_y1 = last_x2 = last_y2 = 0;

   sz = efl_gfx_entity_size_get(pd->text_obj);
   remained_w = sz.w;

   map_point_no = _map_point_calc(pd);
   if (map_point_no == 0)
     {
        evas_object_map_enable_set(pd->text_obj, EINA_FALSE);
        return;
     }
   map = evas_map_new(map_point_no);

#ifdef EFL_UI_TEXTPATH_LINE_DEBUG
   Evas_Object *line;
   EINA_LIST_FREE(pd->lines, line)
      evas_object_del(line);
#endif

   w1 = w2 = 0;
   EINA_INLIST_FOREACH(pd->segments, seg)
     {
        int len = seg->length;
        if (remained_w <= 0)
          break;
        w2 = w1 + len;
        if (w2 > sz.w)
          w2 = sz.w;
        if (seg->type == EFL_GFX_PATH_COMMAND_TYPE_LINE_TO)
          {
             /* Only the end of the text or of the path stops a line short:
              * its length in whole pixels leaves a gap before the next one. */
             Eina_Bool whole = (w2 < sz.w) && EINA_INLIST_GET(seg)->next;

             _text_on_line_draw(pd, w1, w2, cur_map_point, map, seg->line, whole);
             cur_map_point += 4;
          }
        else
          {
             double slice_value, dt, dist;
             int slice_no;

             slice_value = pd->slice_no * seg->length / (double)pd->total_length;
             dt = (double)pd->total_length / (pd->slice_no * seg->length);
             dist = (double)pd->total_length / (double)pd->slice_no;

             slice_no = (int)ceil(slice_value);
             dt = (double)slice_value * dt / (double)slice_no;
             dist = (double)slice_value * dist / (double)slice_no;

             _segment_draw(pd, slice_no, dt, dist,
                           w1, cur_map_point, map, seg->bezier, seg->joined,
                           &last_x1, &last_y1, &last_x2, &last_y2);
             cur_map_point += slice_no * 4;
          }
        w1 = w2;
        remained_w -= seg->length;
     }
   evas_object_map_enable_set(pd->text_obj, EINA_TRUE);
   evas_object_anti_alias_set(pd->text_obj, EINA_TRUE);
   evas_object_map_set(pd->text_obj, map);
   evas_map_free(map);

   pd->need_redraw = EINA_FALSE;
}

static void
_render_pre_cb(void *data, Evas *e EINA_UNUSED, void *ev EINA_UNUSED)
{
   _text_draw(data);
}

static Eina_Bool
_radius_check(double radius)
{
   if (radius > 0) return EINA_TRUE;

   ERR("A textpath circle needs a radius above 0, not %g", radius);
   return EINA_FALSE;
}

/* Returns whether the line is long enough to be one of the segments. run is the
 * length of the lines it follows, for the fractions of pixels to add up. */
static Eina_Bool
_path_line_add(Efl_Ui_Textpath_Data *pd, double x0, double y0, double x1, double y1, double *run)
{
   Efl_Ui_Textpath_Segment *seg;
   double length = sqrt((x1 - x0)*(x1 - x0) + (y1 - y0)*(y1 - y0));

   /* lengths are in whole pixels, and a line of none has no direction */
   if (length < 1) return EINA_FALSE;

   seg = malloc(sizeof(Efl_Ui_Textpath_Segment));
   if (!seg)
     {
        ERR("Failed to allocate segment");
        return EINA_FALSE;
     }
   seg->type = EFL_GFX_PATH_COMMAND_TYPE_LINE_TO;
   seg->joined = EINA_FALSE;
   seg->line.start.x = x0;
   seg->line.start.y = y0;
   seg->line.end.x = x1;
   seg->line.end.y = y1;
   seg->length = (int)(*run + length) - (int)*run;
   *run += length;
   pd->segments = eina_inlist_append(pd->segments, EINA_INLIST_GET(seg));
   pd->total_length += seg->length;
   return EINA_TRUE;
}

static void
_path_data_get(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   const Efl_Gfx_Path_Command_Type *cmd;
   const double *points;
   Efl_Ui_Textpath_Segment *seg;
   Eina_Position2D obj_pos;

   EINA_INLIST_FREE(pd->segments, seg)
     {
        pd->segments = eina_inlist_remove(pd->segments, EINA_INLIST_GET(seg));
        free(seg);
     }

   obj_pos = efl_gfx_entity_position_get(obj);

   /* elm_textpath has always moved whatever path it reads after
    * circular_set() by half the text's height, to keep the text inside */
   if (pd->circular && elm_widget_is_legacy(obj))
     {
        Eina_Size2D text_size = efl_gfx_entity_size_get(pd->text_obj);
        obj_pos.x += (text_size.h / 2);
        obj_pos.y += (text_size.h / 2);
     }

   pd->total_length = 0;
   {
      Eina_Slice cmd_slice = { 0 }, pts_slice = { 0 };

      efl_gfx_path_get(obj, &cmd_slice, &pts_slice);
      cmd = cmd_slice.mem;
      points = pts_slice.mem;
   }
   if (cmd)
     {
        int pos = -1;
        double px0 = 0.0, py0 = 0.0, ctrl_x0, ctrl_y0, ctrl_x1, ctrl_y1, px1, py1;
        double start_x = 0.0, start_y = 0.0, run = 0.0;
        Eina_Rect rect = EINA_RECT_ZERO();
        Eina_Bool after_curve = EINA_FALSE;

        while (*cmd != EFL_GFX_PATH_COMMAND_TYPE_END)
          {
             if (*cmd == EFL_GFX_PATH_COMMAND_TYPE_MOVE_TO)
               {
                  pos++;
                  px0 = points[pos] + obj_pos.x;
                  pos++;
                  py0 = points[pos] + obj_pos.y;
                  start_x = px0;
                  start_y = py0;
               }
             else if (*cmd == EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO)
               {
                  Eina_Bezier bz;
                  double bx, by, bw, bh, length;
                  Eina_Rect brect;

                  pos++;
                  ctrl_x0 = points[pos] + obj_pos.x;
                  pos++;
                  ctrl_y0 = points[pos] + obj_pos.y;
                  pos++;
                  ctrl_x1 = points[pos] + obj_pos.x;
                  pos++;
                  ctrl_y1 = points[pos] + obj_pos.y;
                  pos++;
                  px1 = points[pos] + obj_pos.x;
                  pos++;
                  py1 = points[pos] + obj_pos.y;

                  eina_bezier_values_set(&bz, px0, py0, ctrl_x0, ctrl_y0, ctrl_x1, ctrl_y1, px1, py1);

                  /* lengths are in whole pixels, and a curve of none has no
                   * direction: the next one starts where this one did */
                  length = eina_bezier_length_get(&bz);
                  if (length < 1)
                    {
                       /* elm_textpath has always drawn the next one from its
                        * own start, and its circles are cut in such pieces */
                       if (elm_widget_is_legacy(obj))
                         {
                            px0 = px1;
                            py0 = py1;
                         }
                       cmd++;
                       continue;
                    }

                  seg = malloc(sizeof(Efl_Ui_Textpath_Segment));
                  if (!seg)
                    {
                       ERR("Failed to allocate segment");
                       px0 = px1;
                       py0 = py1;
                       continue;
                    }
                  seg->length = length;
                  seg->bezier = bz;
                  seg->type = EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO;
                  seg->joined = after_curve;
                  pd->segments = eina_inlist_append(pd->segments, EINA_INLIST_GET(seg));
                  pd->total_length += seg->length;

                  //move points
                  px0 = px1;
                  py0 = py1;

                  eina_bezier_bounds_get(&bz, &bx, &by, &bw, &bh);
                  brect = EINA_RECT(bx, by, bw, bh);
                  eina_rectangle_union(&rect.rect, &brect.rect);
               }
             else if (*cmd == EFL_GFX_PATH_COMMAND_TYPE_LINE_TO)
               {
                  Eina_Rect lrect;

                  pos++;
                  px1 = points[pos] + obj_pos.x;
                  pos++;
                  py1 = points[pos] + obj_pos.y;

                  lrect = EINA_RECT(px0, py0, px1 - px0, py1 - py0);
                  eina_rectangle_union(&rect.rect, &lrect.rect);

                  /* a line under a pixel is carried on into the next one */
                  if (_path_line_add(pd, px0, py0, px1, py1, &run))
                    {
                       px0 = px1;
                       py0 = py1;
                    }
               }
             else if (*cmd == EFL_GFX_PATH_COMMAND_TYPE_CLOSE)
               {
                  _path_line_add(pd, px0, py0, start_x, start_y, &run);
                  px0 = start_x;
                  py0 = start_y;
               }
             if ((*cmd != EFL_GFX_PATH_COMMAND_TYPE_LINE_TO) &&
                 (*cmd != EFL_GFX_PATH_COMMAND_TYPE_CLOSE))
               run = 0.0;
             after_curve = (*cmd == EFL_GFX_PATH_COMMAND_TYPE_CUBIC_TO);
             cmd++;
          }
     }
}

static void
_sizing_eval(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   pd->need_redraw = EINA_TRUE;

   /* The map is set in _render_pre_cb(), and a canvas renders only once one of
    * its objects changed, which a new path is not. */
   efl_canvas_group_change(obj);
}

static void
_textpath_ellipsis_set(Eo *obj, Efl_Ui_Textpath_Data *pd, Eina_Bool enabled)
{
   char *text_part;
   if (elm_widget_is_legacy(obj))
     text_part = LEGACY_TEXT_PART_NAME;
   else
     text_part = EFL_UI_TEXT_PART_NAME;

   edje_object_part_text_style_user_pop(pd->text_obj, text_part);

   if (enabled)
     {
        if (pd->user_style)
          {
             eina_strbuf_replace_first(pd->user_style, "DEFAULT='ellipsis=1.0 ", "DEFAULT='");
             eina_strbuf_replace_first(pd->user_style, "DEFAULT='", "DEFAULT='ellipsis=1.0 ");
             edje_object_part_text_style_user_push(pd->text_obj, text_part,
                                                   eina_strbuf_string_get(pd->user_style));
          }
        else
          {
             edje_object_part_text_style_user_push(pd->text_obj, text_part,
                                                   "DEFAULT='ellipsis=1.0 '");
             return;
          }
     }
   else
     {
        if (pd->user_style)
          {
             eina_strbuf_replace_first(pd->user_style, "DEFAULT='ellipsis=1.0 ", "DEFAULT='");
             edje_object_part_text_style_user_push(pd->text_obj, text_part,
                                                   eina_strbuf_string_get(pd->user_style));
          }
     }
}

static void
_ellipsis_set(Efl_Ui_Textpath_Data *pd, Eo *obj)
{
   if (!pd->text_obj) return;

   Evas_Coord w = 0, h = 0;
   Eina_Bool is_ellipsis = EINA_FALSE;
   const Evas_Object *tb;

   if (elm_widget_is_legacy(obj))
     tb = edje_object_part_object_get(pd->text_obj, "elm.text");
   else
     tb = edje_object_part_object_get(pd->text_obj, "efl.text");

   evas_object_textblock_size_native_get(tb, &w, &h);
   efl_gfx_hint_size_restricted_min_set(pd->text_obj, EINA_SIZE2D(w, h));
   /* with no path yet there is nothing to cut the text to */
   if (pd->ellipsis && (pd->total_length > 0))
     {
        if (w > pd->total_length)
          {
             is_ellipsis = EINA_TRUE;
             w = pd->total_length;
          }
     }
   efl_gfx_entity_size_set(pd->text_obj, EINA_SIZE2D(w,  h));
   _textpath_ellipsis_set(obj, pd, is_ellipsis);
}

static void _textpath_layout(Eo *obj, Efl_Ui_Textpath_Data *pd);
static void _textpath_path_layout(Eo *obj, Efl_Ui_Textpath_Data *pd);

/* The commands and points of the path as it is now. */
static Eina_Binbuf *
_path_snapshot_new(const Eo *obj)
{
   Eina_Slice commands = { 0 }, points = { 0 };
   Eina_Binbuf *snapshot = eina_binbuf_new();

   efl_gfx_path_get(obj, &commands, &points);
   if (commands.len)
     eina_binbuf_append_slice(snapshot, commands);
   if (points.len)
     eina_binbuf_append_slice(snapshot, points);

   return snapshot;
}

/* _path_data_get() for a path that is one of the widget's own circles. */
static void
_circle_path_data_get(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   if (pd->circle_path) eina_binbuf_free(pd->circle_path);
   pd->circle_path = _path_snapshot_new(obj);
   _path_data_get(obj, pd);
}

static Eina_Bool
_path_is_circle(const Eo *obj, const Efl_Ui_Textpath_Data *pd)
{
   Eina_Binbuf *current;
   Eina_Bool same;
   size_t len;

   if (!pd->circle_path) return EINA_FALSE;

   current = _path_snapshot_new(obj);
   len = eina_binbuf_length_get(current);
   same = (len == eina_binbuf_length_get(pd->circle_path)) &&
          !memcmp(eina_binbuf_string_get(current),
                  eina_binbuf_string_get(pd->circle_path), len);
   eina_binbuf_free(current);

   return same;
}

static void
_circle_forget(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   if (!pd->circular && (pd->circle.radius <= 0)) return;

   pd->circle.radius = 0;
   pd->circular = EINA_FALSE;
   efl_gfx_hint_size_restricted_min_set(obj, EINA_SIZE2D(0, 0));
}

static void
_efl_ui_textpath_efl_gfx_path_commit(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   /* A commit with another path than the circle is for one the application
    * laid, which takes over from the circle. */
   if (!elm_widget_is_legacy(obj) && !_path_is_circle(obj, pd))
     _circle_forget(obj, pd);
   _path_data_get(obj, pd);
   /* only an ellipsis depends on the path's length */
   if (pd->ellipsis)
     _ellipsis_set(pd, obj);
   if (elm_widget_is_legacy(obj))
     _sizing_eval(obj, pd);
   else
     _textpath_path_layout(obj, pd);
}

/* A circle elm_textpath_circle_set() placed keeps the center it was given. */
static Eina_Bool
_circle_follows_widget(const Eo *obj, const Efl_Ui_Textpath_Data *pd)
{
   return pd->circular && (pd->circle.radius > 0) && !elm_widget_is_legacy(obj);
}

/* An arc of the current circle. That of circular_set() is moved in by half the
 * height of the text, for the text to stay within the widget. */
static void
_circle_arc_append(Eo *obj, Efl_Ui_Textpath_Data *pd, double start_angle, double sweep)
{
   double radius = pd->circle.radius;
   int inset = 0;

   /* elm_textpath adds it in _path_data_get() */
   if (pd->circular && !elm_widget_is_legacy(obj))
     inset = efl_gfx_entity_size_get(pd->text_obj).h / 2;

   efl_gfx_path_append_arc(obj,
                           pd->circle.x + inset - radius,
                           pd->circle.y + inset - radius,
                           radius * 2,
                           radius * 2, start_angle, sweep);
}

/* The circle of circular_set(), about the center of the widget as it is now
 * and inset by half the height of its text. */
static void
_circle_path_build(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   Eina_Size2D obj_size, text_size;
   double radius = pd->circle.radius;
   double sweep_length;

   obj_size = efl_gfx_entity_size_get(obj);
   text_size = efl_gfx_entity_size_get(pd->text_obj);

   pd->circle.x = radius + ((obj_size.w - text_size.h - (2 * radius)) * 0.5);
   pd->circle.y = radius + ((obj_size.h - text_size.h - (2 * radius)) * 0.5);

   /* append_arc() sweeps counter-clockwise for a positive angle */
   if (pd->direction == EFL_UI_TEXTPATH_DIRECTION_CW ||
       pd->direction == EFL_UI_TEXTPATH_DIRECTION_CW_CENTER)
     sweep_length = -360;
   else
     sweep_length = 360;

   /* elm_textpath_circular_set() has always had them the other way round */
   if (elm_widget_is_legacy(obj))
     sweep_length = -sweep_length;

   efl_gfx_path_reset(obj);
   _circle_arc_append(obj, pd, pd->circle.start_angle, sweep_length);
   _circle_path_data_get(obj, pd);

   efl_gfx_hint_size_restricted_min_set(obj, EINA_SIZE2D((radius * 2) + text_size.h,
                                                         (radius * 2) + text_size.h));
}

/* Starts the circle half the text's angle before the start angle, for the
 * middle of the text to sit there. */
static void
_path_centered_arc_set(Eo *obj, Efl_Ui_Textpath_Data *pd, double offset_angle)
{
   efl_gfx_path_reset(obj);

   if (pd->direction == EFL_UI_TEXTPATH_DIRECTION_CW_CENTER)
     _circle_arc_append(obj, pd, pd->circle.start_angle + offset_angle, -360);
   else
     _circle_arc_append(obj, pd, pd->circle.start_angle - offset_angle, 360);
   _circle_path_data_get(obj, pd);
}

static void
_segment_point_at(const Efl_Ui_Textpath_Segment *seg, double t, Eina_Vector2 *point)
{
   if (seg->type != EFL_GFX_PATH_COMMAND_TYPE_LINE_TO)
     {
        eina_bezier_point_at(&seg->bezier, t, &point->x, &point->y);
        return;
     }

   point->x = seg->line.start.x + (t * (seg->line.end.x - seg->line.start.x));
   point->y = seg->line.start.y + (t * (seg->line.end.y - seg->line.start.y));
}

static void
_path_start_angle_adjust(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   Eina_Rect r;
   Efl_Ui_Textpath_Segment *seg;
   Eina_Vector2 first = { 0, 0 };
   Eina_Vector2 last = { 0, 0 };
   int remained_w, len;
   double rad, t, offset_angle;

   if (pd->direction != EFL_UI_TEXTPATH_DIRECTION_CW_CENTER  &&
       pd->direction != EFL_UI_TEXTPATH_DIRECTION_CCW_CENTER)
     return;

   r = efl_gfx_entity_geometry_get(pd->text_obj);
   remained_w = r.w;

   /* The center below is wrong for a circle following the widget, which is
    * moved in by half the text's height and lies where the widget is. */
   if (_circle_follows_widget(obj, pd))
     {
        if (!pd->total_length) return;
        offset_angle = (MIN(r.w, pd->total_length) * 180.0) / pd->total_length;
        _path_centered_arc_set(obj, pd, offset_angle);
        return;
     }

   EINA_INLIST_FOREACH(pd->segments, seg)
     {
        if (remained_w <= 0)
          break;

        len = seg->length;
        if (remained_w < len)
          {
             t = remained_w / (double)len;
             _segment_point_at(seg, t, &last);
          }

        if (remained_w == r.w)
          _segment_point_at(seg, 0, &first);

        remained_w -= len;
     }

   first.x -= (pd->circle.x + r.x);
   first.y -= (pd->circle.y + r.y);
   last.x -= (pd->circle.x + r.x);
   last.y -= (pd->circle.y + r.y);

   eina_vector2_normalize(&first, &first);
   eina_vector2_normalize(&last, &last);
   rad = acos(eina_vector2_dot_product(&first, &last));
   /* also NaN: an end on the center has no direction, and rounding takes the
    * product of two equal ones past 1 */
   if (!(rad > 0)) return;

   offset_angle = _rad_to_deg(rad);
   if (r.w > pd->total_length / 2)
     offset_angle = 360 - offset_angle;
   offset_angle /= 2.0;

   _path_centered_arc_set(obj, pd, offset_angle);
}

/* What follows from the path alone: a circle laid about the widget and where
 * a centered text starts. */
static void
_textpath_path_layout(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   /* a path the application is still building stays until its commit() */
   if (elm_widget_is_legacy(obj) || (pd->circle.radius <= 0) || _path_is_circle(obj, pd))
     {
        if (_circle_follows_widget(obj, pd))
          _circle_path_build(obj, pd);
        if (pd->circle.radius > 0)
          _path_start_angle_adjust(obj, pd);
     }
   _sizing_eval(obj, pd);
}

/* Everything that follows from the text and the path. */
static void
_textpath_layout(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   _ellipsis_set(pd, obj);
   _textpath_path_layout(obj, pd);
}

/* For what changes the text's size or shape without changing the text. */
static void
_textpath_refresh(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   /* elm_textpath lays itself out anew only when its text changes */
   if (elm_widget_is_legacy(obj))
     {
        _ellipsis_set(pd, obj);
        _sizing_eval(obj, pd);
     }
   else
     _textpath_layout(obj, pd);
}

static Eina_Bool
_textpath_text_set_internal(Eo *obj, Efl_Ui_Textpath_Data *pd, const char *part, const char *text)
{
   ELM_WIDGET_DATA_GET_OR_RETURN(obj, wd, EINA_FALSE);
   Eina_Bool ret = EINA_TRUE;

   if (!text) text = "";
   ret = edje_object_part_text_set(pd->text_obj, part, text);
   _textpath_layout(obj, pd);

   return ret;
}

EOLIAN static void
_efl_ui_textpath_efl_canvas_group_group_calculate(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   efl_canvas_group_need_recalculate_set(obj, EINA_FALSE);
   /* not _sizing_eval(), which asks for another calculation */
   pd->need_redraw = EINA_TRUE;
}

EOLIAN static void
_efl_ui_textpath_efl_canvas_group_group_add(Eo *obj, Efl_Ui_Textpath_Data *priv)
{
   ELM_WIDGET_DATA_GET_OR_RETURN(obj, wd);

   efl_canvas_group_add(efl_super(obj, MY_CLASS));

   priv->text_obj = edje_object_add(evas_object_evas_get(obj));
   elm_widget_theme_object_set(obj, priv->text_obj, "textpath", "base",
                               elm_widget_style_get(obj));
   efl_gfx_hint_weight_set(priv->text_obj, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
   efl_gfx_hint_align_set(priv->text_obj, EVAS_HINT_FILL, EVAS_HINT_FILL);
   efl_gfx_entity_visible_set(priv->text_obj, EINA_TRUE);

   evas_object_smart_member_add(priv->text_obj, obj);
   elm_widget_sub_object_add(obj, priv->text_obj);
}

EOLIAN static Efl_Object *
_efl_ui_textpath_efl_object_constructor(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   obj = efl_constructor(efl_super(obj, MY_CLASS));
   efl_access_object_role_set(obj, EFL_ACCESS_ROLE_LABEL);
   pd->slice_no = SLICE_DEFAULT_NO;
   pd->direction = EFL_UI_TEXTPATH_DIRECTION_CW;

   evas_event_callback_add(evas_object_evas_get(obj), EVAS_CALLBACK_RENDER_PRE, _render_pre_cb, pd);

   return obj;
}

EOLIAN static void
_efl_ui_textpath_efl_object_destructor(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   evas_event_callback_del_full(evas_object_evas_get(obj), EVAS_CALLBACK_RENDER_PRE, _render_pre_cb, pd);

   Efl_Ui_Textpath_Segment *seg;

   if (pd->text) free(pd->text);
   if (pd->text_obj) evas_object_del(pd->text_obj);
   if (pd->user_style) eina_strbuf_free(pd->user_style);
   if (pd->circle_path) eina_binbuf_free(pd->circle_path);
   EINA_INLIST_FREE(pd->segments, seg)
     {
        pd->segments = eina_inlist_remove(pd->segments, EINA_INLIST_GET(seg));
        free(seg);
     }

#ifdef EFL_UI_TEXTPATH_LINE_DEBUG
   Evas_Object *line;
   EINA_LIST_FREE(pd->lines, line)
      evas_object_del(line);
#endif

   efl_gfx_path_reset(obj);

   efl_destructor(efl_super(obj, MY_CLASS));
}

/* Efl.Text is literal, but elm_textpath has always read its text as markup. */
static Eina_Bool
_textpath_literal_text_set(Eo *obj, Efl_Ui_Textpath_Data *pd, const char *part, const char *text)
{
   Eina_Bool ret;
   char *markup;

   if (!text || elm_widget_is_legacy(obj))
     return _textpath_text_set_internal(obj, pd, part, text);

   markup = efl_text_markup_util_text_to_markup(text);
   ret = _textpath_text_set_internal(obj, pd, part, markup);
   free(markup);

   return ret;
}

static const char *
_textpath_literal_text_get(const Eo *obj, Efl_Ui_Textpath_Data *pd, const char *part)
{
   const char *markup = edje_object_part_text_get(pd->text_obj, part);

   if (!markup || elm_widget_is_legacy(obj)) return markup;

   free(pd->text);
   pd->text = efl_text_markup_util_markup_to_text(markup);
   return pd->text;
}

EOLIAN static Eina_Bool
_efl_ui_textpath_text_set(Eo *obj, Efl_Ui_Textpath_Data *pd, const char *part, const char *text)
{
   return _textpath_literal_text_set(obj, pd, part, text);
}

EOLIAN static const char *
_efl_ui_textpath_text_get(Eo *obj, Efl_Ui_Textpath_Data *pd, const char *part)
{
   return _textpath_literal_text_get(obj, pd, part);
}

static void
_efl_ui_textpath_text_markup_set(Eo *obj, Efl_Ui_Textpath_Data *pd, const char *part, const char *markup)
{
   _textpath_text_set_internal(obj, pd, part, markup);
}

static const char *
_efl_ui_textpath_text_markup_get(const Eo *obj EINA_UNUSED, Efl_Ui_Textpath_Data *pd, const char *part)
{
   return edje_object_part_text_get(pd->text_obj, part);
}

EOLIAN static void
_efl_ui_textpath_efl_text_text_set(Eo *obj, Efl_Ui_Textpath_Data *pd, const char *text)
{
   _textpath_literal_text_set(obj, pd, "efl.text", text);
}

EOLIAN static const char *
_efl_ui_textpath_efl_text_text_get(const Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   return _textpath_literal_text_get(obj, pd, "efl.text");
}

EOLIAN static Eina_Error
_efl_ui_textpath_efl_ui_widget_theme_apply(Eo *obj, Efl_Ui_Textpath_Data *pd)
{
   Eina_Error ret = EFL_UI_THEME_APPLY_ERROR_GENERIC;

   ret = efl_ui_widget_theme_apply(efl_super(obj, MY_CLASS));
   if (ret == EFL_UI_THEME_APPLY_ERROR_GENERIC) return EFL_UI_THEME_APPLY_ERROR_GENERIC;

   elm_widget_theme_object_set(obj, pd->text_obj, "textpath", "base",
                               elm_widget_style_get(obj));
   /* elm_textpath has no more than its ellipsis redone here */
   if (elm_widget_is_legacy(obj))
     _ellipsis_set(pd, obj);
   else
     _textpath_layout(obj, pd);

   return ret;
}

EOLIAN static void
_efl_ui_textpath_efl_gfx_entity_position_set(Eo *obj, Efl_Ui_Textpath_Data *pd, Eina_Position2D pos)
{
   Eina_Position2D ppos, diff;
   Efl_Ui_Textpath_Segment *seg;
   double sx, sy, csx, csy, cex, cey, ex, ey;

   ppos = efl_gfx_entity_position_get(obj);
   efl_gfx_entity_position_set(efl_super(obj, MY_CLASS), pos);

   if (ppos.x == pos.x && ppos.y == pos.y) return;

   diff.x = pos.x - ppos.x;
   diff.y = pos.y - ppos.y;

   EINA_INLIST_FOREACH(pd->segments, seg)
     {
        eina_bezier_values_get(&seg->bezier, &sx, &sy, &csx, &csy,
                               &cex, &cey, &ex, &ey);
        sx += diff.x;
        sy += diff.y;
        csx += diff.x;
        csy += diff.y;
        cex += diff.x;
        cey += diff.y;
        ex += diff.x;
        ey += diff.y;

        eina_bezier_values_set(&seg->bezier, sx, sy, csx, csy,
                               cex, cey, ex, ey);
     }

   _sizing_eval(obj, pd);
}

EOLIAN static void
_efl_ui_textpath_efl_gfx_entity_size_set(Eo *obj, Efl_Ui_Textpath_Data *pd, Eina_Size2D size)
{
   Eina_Size2D psize, diff;
   Efl_Ui_Textpath_Segment *seg;
   double sx, sy, csx, csy, cex, cey, ex, ey;

   psize = efl_gfx_entity_size_get(obj);
   efl_gfx_entity_size_set(efl_super(obj, MY_CLASS), size);

   if (psize.w == size.w && psize.h == size.h) return;

   if (!elm_widget_is_legacy(obj))
     {
        /* A path is given in the widget's coordinates, which a new size does
         * not move; only a circle of circular_set() is laid anew. */
        if (_circle_follows_widget(obj, pd))
          _textpath_layout(obj, pd);
        return;
     }

   //TODO: Remove this condition if circle_set() is removed
   if (pd->circle.radius > 0 && !pd->circular) return;

   diff.w = (size.w - psize.w) * 0.5;
   diff.h = (size.h - psize.h) * 0.5;

   EINA_INLIST_FOREACH(pd->segments, seg)
     {
        eina_bezier_values_get(&seg->bezier, &sx, &sy, &csx, &csy,
                               &cex, &cey, &ex, &ey);
        sx += diff.w;
        sy += diff.h;
        csx += diff.w;
        csy += diff.h;
        cex += diff.w;
        cey += diff.h;
        ex += diff.w;
        ey += diff.h;

        eina_bezier_values_set(&seg->bezier, sx, sy, csx, csy,
                               cex, cey, ex, ey);
     }

   _sizing_eval(obj, pd);
}

EOLIAN static void
_efl_ui_textpath_circular_set(Eo *obj, Efl_Ui_Textpath_Data *pd, double radius, double start_angle, Efl_Ui_Textpath_Direction direction)
{
   if (!_radius_check(radius)) return;
   if (EINA_DBL_EQ(pd->circle.radius, radius) &&
       EINA_DBL_EQ(pd->circle.start_angle, start_angle) &&
       pd->direction == direction &&
       _map_point_calc(pd) > 0)
        return;

   pd->circle.radius = radius;
   pd->circle.start_angle = start_angle;
   pd->direction = direction;
   pd->circular = EINA_TRUE;

   _circle_path_build(obj, pd);
   /* the new circle may hold more or less of the text */
   if (pd->ellipsis)
     _ellipsis_set(pd, obj);
   _path_start_angle_adjust(obj, pd);
   _sizing_eval(obj, pd);
}

EOLIAN static int
_efl_ui_textpath_slice_number_get(const Eo *obj EINA_UNUSED, Efl_Ui_Textpath_Data *pd)
{
   return pd->slice_no;
}

EOLIAN static void
_efl_ui_textpath_slice_number_set(Eo *obj, Efl_Ui_Textpath_Data *pd, int slice_no)
{
   /* no slice leaves no text, as does a map too large to allocate */
   if ((slice_no < 1) || (slice_no > SLICE_MAX_NO))
     {
        ERR("A textpath is drawn in 1 to %d slices, not %d", SLICE_MAX_NO, slice_no);
        return;
     }
   if (pd->slice_no == slice_no) return;
   pd->slice_no = slice_no;
   _sizing_eval(obj, pd);
}

EOLIAN static void
_efl_ui_textpath_ellipsis_set(Eo *obj, Efl_Ui_Textpath_Data *pd, Eina_Bool ellipsis)
{
   if (pd->ellipsis == ellipsis) return;
   pd->ellipsis = ellipsis;

   _textpath_refresh(obj, pd);
}

EOLIAN static Eina_Bool
_efl_ui_textpath_ellipsis_get(const Eo *obj EINA_UNUSED, Efl_Ui_Textpath_Data *pd)
{
   return pd->ellipsis;
}

/* Efl.Part begin */

static Eina_Bool
_part_is_efl_ui_textpath_part(const Eo *obj, const char *part)
{
   /* elm_textpath passes any name on to its theme */
   if (elm_widget_is_legacy(obj))
     return !eina_streq(part, "background") && !eina_streq(part, "shadow");

   return eina_streq(part, "text") || eina_streq(part, EFL_UI_TEXT_PART_NAME);
}

EOLIAN static Efl_Object *
_efl_ui_textpath_efl_part_part_get(const Eo *obj, Efl_Ui_Textpath_Data *pd EINA_UNUSED, const char *part)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(part, NULL);
   if (!_part_is_efl_ui_textpath_part(obj, part))
     return efl_part_get(efl_super(obj, MY_CLASS), part);

   /* "text" is the theme's "efl.text", also for what the widget keeps by part
    * name, such as the text to translate */
   if (!elm_widget_is_legacy(obj) && eina_streq(part, "text"))
     part = EFL_UI_TEXT_PART_NAME;

   return ELM_PART_IMPLEMENT(EFL_UI_TEXTPATH_PART_CLASS, obj, part);
}

ELM_PART_OVERRIDE_TEXT_SET(efl_ui_textpath, EFL_UI_TEXTPATH, Efl_Ui_Textpath_Data)
ELM_PART_OVERRIDE_TEXT_GET(efl_ui_textpath, EFL_UI_TEXTPATH, Efl_Ui_Textpath_Data)
ELM_PART_OVERRIDE_MARKUP_SET(efl_ui_textpath, EFL_UI_TEXTPATH, Efl_Ui_Textpath_Data)
ELM_PART_OVERRIDE_MARKUP_GET(efl_ui_textpath, EFL_UI_TEXTPATH, Efl_Ui_Textpath_Data)
#include "efl_ui_textpath_part.eo.c"
/* Efl.Part end */

#define EFL_UI_TEXTPATH_EXTRA_OPS \
      EFL_CANVAS_GROUP_ADD_OPS(efl_ui_textpath)

#include "efl_ui_textpath.eo.c"
#include "efl_ui_textpath_eo.legacy.c"

#include "efl_ui_textpath_legacy_eo.h"

#define MY_CLASS_NAME_LEGACY "elm_textpath"
/* Legacy APIs */

static void
_efl_ui_textpath_legacy_class_constructor(Efl_Class *klass)
{
   evas_smart_legacy_type_register(MY_CLASS_NAME_LEGACY, klass);
}

EOLIAN static Eo *
_efl_ui_textpath_legacy_efl_object_constructor(Eo *obj, void *_pd EINA_UNUSED)
{
   obj = efl_constructor(efl_super(obj, EFL_UI_TEXTPATH_LEGACY_CLASS));
   efl_canvas_object_type_set(obj, MY_CLASS_NAME_LEGACY);
   return obj;
}

EAPI Evas_Object *
elm_textpath_add(Evas_Object *parent)
{
   EINA_SAFETY_ON_NULL_RETURN_VAL(parent, NULL);
   return elm_legacy_add(EFL_UI_TEXTPATH_LEGACY_CLASS, parent);
}

EAPI void
elm_textpath_circle_set(Eo *obj, double x, double y, double radius, double start_angle, Efl_Ui_Textpath_Direction direction)
{
   double sweep_length;

   EFL_UI_TEXTPATH_DATA_GET(obj, pd);
   if (!pd) return;
   if (!_radius_check(radius)) return;

   if (EINA_DBL_EQ(pd->circle.x, x) && EINA_DBL_EQ(pd->circle.y, y) &&
       EINA_DBL_EQ(pd->circle.radius, radius) &&
       EINA_DBL_EQ(pd->circle.start_angle, start_angle) &&
       pd->direction == direction &&
       _map_point_calc(pd) > 0)
        return;

   pd->circle.x = x;
   pd->circle.y = y;
   pd->circle.radius = radius;
   pd->circle.start_angle = start_angle;
   pd->direction = direction;
   pd->circular = EINA_FALSE;

   efl_gfx_path_reset(obj);

   if (direction == EFL_UI_TEXTPATH_DIRECTION_CW ||
       direction == EFL_UI_TEXTPATH_DIRECTION_CW_CENTER)
     sweep_length = - 360;
   else
     sweep_length = 360;

   efl_gfx_path_append_arc(obj, x - radius, y - radius, radius * 2,
                           radius * 2,  start_angle, sweep_length);

   _circle_path_data_get(obj, pd);
   if (pd->ellipsis)
     _ellipsis_set(pd, obj);
   _path_start_angle_adjust(obj, pd);
   _sizing_eval(obj, pd);

   efl_gfx_hint_size_restricted_min_set(obj, EINA_SIZE2D(x * 2, y * 2));
}

EAPI void
elm_textpath_text_user_style_set(Eo *obj, const char *style)
{
   EFL_UI_TEXTPATH_DATA_GET(obj, pd);
   if (!pd) return;

   char *text_part;
   if (elm_widget_is_legacy(obj))
     text_part = LEGACY_TEXT_PART_NAME;
   else
     text_part = EFL_UI_TEXT_PART_NAME;

   if (pd->user_style)
     {
        edje_object_part_text_style_user_pop(pd->text_obj, text_part);
        eina_strbuf_free(pd->user_style);
        pd->user_style = NULL;
     }

   if (style)
     {
        pd->user_style = eina_strbuf_new();
        eina_strbuf_append(pd->user_style, style);

        edje_object_part_text_style_user_pop(pd->text_obj, text_part);
        edje_object_part_text_style_user_push(pd->text_obj, text_part, eina_strbuf_string_get(pd->user_style));
     }

   _textpath_refresh(obj, pd);
}

#include "efl_ui_textpath_legacy_eo.c"

