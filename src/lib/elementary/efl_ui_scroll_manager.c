#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#define EFL_UI_SCROLL_MANAGER_PROTECTED
#define EFL_UI_SCROLLBAR_PROTECTED

#include <Elementary.h>
#include "elm_priv.h"
#include "efl_ui_widget_scroll_manager.h"

#define MY_CLASS EFL_UI_SCROLL_MANAGER_CLASS
#define MY_CLASS_NAME "Efl.Ui.Scroll.Manager"

#define ELM_ANIMATOR_CONNECT(Obj, Bool, Callback, Data)                 \
  efl_event_callback_del(Obj, EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK, Callback, Data); \
  efl_event_callback_add(Obj, EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK, Callback, Data); \
  Bool = 1;

#define ELM_ANIMATOR_DISCONNECT(Obj, Bool, Callback, Data)              \
  efl_event_callback_del(Obj, EFL_CANVAS_OBJECT_EVENT_ANIMATOR_TICK, Callback, Data); \
  Bool = 0;


static double
_scroll_manager_linear_interp(void *data EINA_UNUSED, double progress)
{
   return progress;
}
static double
_scroll_manager_accel_interp(void *data EINA_UNUSED, double progress)
{
   return progress * progress;
}
static double
_scroll_manager_decel_interp(void *data EINA_UNUSED, double progress)
{
   return (1.0 - (1.0 - progress) * (1.0 - progress));
}

static Interpolator
_scroll_manager_interp_get(InterpType interp)
{
   if (interp == INTERP_ACCEL)
     return _scroll_manager_accel_interp;
   else if (interp == INTERP_DECEL)
     return _scroll_manager_decel_interp;
   return _scroll_manager_linear_interp;
}

// Prototypes --- //

// ANIMATORS - tick function
static void _efl_ui_scroll_manager_hold_animator(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_on_hold_animator(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_scroll_to_y_animator(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_scroll_to_x_animator(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_bounce_y_animator(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_bounce_x_animator(void *data, const Efl_Event *event);

// ANIMATORS - manipulate function
static void _scroll_manager_hold_animator_add(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord x, Evas_Coord y);
static Eina_Bool _scroll_manager_hold_animator_del(Efl_Ui_Scroll_Manager_Data *sd);

static void _scroll_manager_on_hold_animator_add(Efl_Ui_Scroll_Manager_Data *sd, double vx, double vy);
static Eina_Bool _scroll_manager_on_hold_animator_del(Efl_Ui_Scroll_Manager_Data *sd);

/// Constant scrolling
static void _scroll_manager_scrollto_animator_add(Efl_Ui_Scroll_Manager_Data *sd,  Evas_Coord cx, Evas_Coord cy, Evas_Coord x, Evas_Coord y, double tx, double ty, InterpType interp);
static Eina_Bool _scroll_manager_scrollto_animator_del(Efl_Ui_Scroll_Manager_Data *sd);
static void _scroll_manager_scrollto_x_animator_add(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord cx, Evas_Coord x, double t, InterpType interp);
static Eina_Bool _scroll_manager_scrollto_x_animator_del(Efl_Ui_Scroll_Manager_Data *sd);
static void _scroll_manager_scrollto_y_animator_add(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord cy, Evas_Coord y, double t, InterpType interp);
static Eina_Bool _scroll_manager_scrollto_y_animator_del(Efl_Ui_Scroll_Manager_Data *sd);

/// Flicking
static void _scroll_manager_momentum_animator_add(Efl_Ui_Scroll_Manager_Data *sd, double vx, double vy);

// Bounce
static void _scroll_manager_bounce_x_animator_add(Efl_Ui_Scroll_Manager_Data *sd, double vx);
static Eina_Bool _scroll_manager_bounce_x_animator_del(Efl_Ui_Scroll_Manager_Data *sd);
static void _scroll_manager_bounce_y_animator_add(Efl_Ui_Scroll_Manager_Data *sd, double vy);
static Eina_Bool _scroll_manager_bounce_y_animator_del(Efl_Ui_Scroll_Manager_Data *sd);

// Util
static void _scroll_manager_scrollto(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord x, Evas_Coord y);
static Eina_Bool _scroll_manager_animators_drop(Evas_Object *obj);

// ETC
static void _efl_ui_scroll_manager_wanted_coordinates_update(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord x,Evas_Coord y);
static Eina_Bool _page_report(Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D from);
static Eina_Bool _page_settle(Efl_Ui_Scroll_Manager_Data *sd);
static Eina_Bool _efl_ui_scroll_manager_rest(Efl_Ui_Scroll_Manager_Data *sd);
static Eina_Bool _scroll_region(Efl_Ui_Scroll_Manager_Data *sd, Eina_Rect rect,
                                Eina_Bool animation);
// --- Prototypes //

static inline double
_round(double value, int pos)
{
   double temp;

   temp = value * pow( 10, pos );
   temp = floor( temp + 0.5 );
   temp *= pow( 10, -pos );

   return temp;
}

#define EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(o, ptr)     \
  Efl_Ui_Scroll_Manager_Data *ptr =            \
    (!efl_isa(o, MY_CLASS) ? NULL :       \
     efl_data_scope_safe_get(o, MY_CLASS));    \
  if (!ptr)                                             \
    {                                                   \
       CRI("No interface data for object %p (%s)", \
                o, evas_object_type_get(o));            \
       return;                                          \
    }

#define EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN_VAL(o, ptr, val) \
  Efl_Ui_Scroll_Manager_Data *ptr =                 \
    (!efl_isa(o, MY_CLASS) ? NULL :            \
     efl_data_scope_safe_get(o, MY_CLASS));         \
  if (!ptr)                                                  \
    {                                                        \
       CRI("No interface data for object %p (%s)",      \
                o, evas_object_type_get(o));                 \
       return val;                                           \
    }

static void _efl_ui_scroll_manager_wanted_region_set(Evas_Object *obj);

#define LEFT               0
#define RIGHT              1
#define UP                 2
#define DOWN               3
//#define SCROLLDBG 1
/* smoothness debug calls - for debugging how much smooth your app is */

static inline Eina_Bool
_scroll_manager_thumb_scrollable_get(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (!sd) return EINA_FALSE;
   if ((sd->block & EFL_UI_LAYOUT_ORIENTATION_VERTICAL) &&
       (sd->block & EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL))
     return EINA_FALSE;

   if (!_elm_config->thumbscroll_enable) return EINA_FALSE;

   return EINA_TRUE;
}

static inline Eina_Bool
_scroll_manager_animating_get(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (!sd) return EINA_FALSE;
   return ((sd->bounce.x.animator) || (sd->bounce.y.animator) ||
           (sd->scrollto.x.animator) || (sd->scrollto.y.animator));
}

static void
_efl_ui_scroll_manager_scroll_start(Efl_Ui_Scroll_Manager_Data *sd)
{
   sd->scrolling = EINA_TRUE;
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_STARTED, NULL);
}

/* The scroll came to rest: that is where a resize that had to wait for it is
 * applied, and the page it is on is reported. A handler may delete the
 * scroller, and the manager and its data go with it: EINA_FALSE says so, and
 * nothing of them may be touched after that.
 */
static Eina_Bool
_efl_ui_scroll_manager_scroll_stop(Efl_Ui_Scroll_Manager_Data *sd)
{
   Eo *manager = sd->obj;
   Eina_Bool alive;

   sd->scrolling = EINA_FALSE;
   efl_weak_ref(&manager);
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_FINISHED, NULL);
   alive = manager && _page_settle(sd);
   efl_weak_unref(&manager);

   return alive;
}

/* One axis of the paging arithmetic, measured once. Pages are counted from the
 * first one in reading direction, so on a mirrored horizontal axis page 0 is
 * the one at the right end of the content.
 */
typedef struct _Page_Axis Page_Axis;

struct _Page_Axis
{
   int       size;    /* pixels in a page, zero where the axis does not page */
   int       min;     /* pan position of the start of the content */
   int       max;     /* furthest the content goes from min */
   int       content; /* size of the content, which a loop repeats */
   Eina_Bool mirrored : 1;
   Eina_Bool loop : 1;
};

/* A page's size in pixels. page_relative wins where it is set, because "one
 * viewport" has to keep meaning that when the viewport resizes.
 */
static int
_page_axis_size_eval(int viewport, int absolute, double relative)
{
   double size;

   if (relative <= 0.0) return (absolute > 0) ? absolute : 0;

   size = viewport * relative;
   return (size < INT_MAX) ? (int) size : INT_MAX;
}

static Page_Axis
_page_axis_get(Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool horiz)
{
   Eina_Rect vp = efl_ui_scrollable_viewport_geometry_get(sd->obj);
   Eina_Position2D min = efl_ui_pan_position_min_get(sd->pan_obj);
   Eina_Position2D max = efl_ui_pan_position_max_get(sd->pan_obj);
   Eina_Size2D content = efl_ui_pan_content_size_get(sd->pan_obj);
   Page_Axis axis;

   axis.size = horiz ? _page_axis_size_eval(vp.w, sd->page.x, sd->pagerel_x)
                     : _page_axis_size_eval(vp.h, sd->page.y, sd->pagerel_y);
   axis.min = horiz ? min.x : min.y;
   axis.max = horiz ? max.x : max.y;
   axis.content = horiz ? content.w : content.h;
   axis.mirrored = horiz && sd->is_mirrored;
   axis.loop = horiz ? sd->loop_h : sd->loop_v;

   if (axis.max < 0) axis.max = 0;

   return axis;
}

/* A loop has no edge for a scroll to come to rest against. */
static Eina_Bool
_page_axis_snaps(Efl_Ui_Scroll_Manager_Data *sd, const Page_Axis *axis, Eina_Bool horiz)
{
   return (horiz ? sd->page_snap_x : sd->page_snap_y) && (axis->size > 0) && !axis->loop;
}

/* The distance of a position from the start of the first page. */
static int
_page_axis_rel(const Page_Axis *axis, int pos)
{
   int rel = pos - axis->min;

   return axis->mirrored ? axis->max - rel : rel;
}

static int
_page_axis_pos(const Page_Axis *axis, int rel)
{
   return axis->min + (axis->mirrored ? axis->max - rel : rel);
}

/* Where a page starts. The content ends before a partial last page could, so
 * that page starts where the content's end lets it. */
static int
_page_axis_rel_origin(const Page_Axis *axis, int index)
{
   int64_t rel = (int64_t) index * axis->size;

   if (!axis->loop && (rel > axis->max)) rel = axis->max;

   return (int) rel;
}

/* The last page is the first one that starts at the end of the content. */
static int
_page_axis_last(const Page_Axis *axis)
{
   if (axis->size <= 0) return 0;

   if (axis->loop)
     return (axis->content > 0) ? ((axis->content - 1) / axis->size) : 0;

   return (axis->max > 0) ? (((axis->max - 1) / axis->size) + 1) : 0;
}

static int
_page_axis_origin(const Page_Axis *axis, int index)
{
   int last = _page_axis_last(axis);

   if (index > last) index = last;
   if (index < 0) index = 0;

   return _page_axis_pos(axis, _page_axis_rel_origin(axis, index));
}

/* The page a position sits on: the nearest one, so a position a hair past a
 * boundary does not read as the previous page.
 */
static int
_page_axis_at(const Page_Axis *axis, int pos)
{
   int rel = _page_axis_rel(axis, pos);
   int last = _page_axis_last(axis);
   int index, before, after;

   if ((axis->size <= 0) || (rel <= 0)) return 0;

   index = rel / axis->size;
   if (index >= last) return last;

   before = _page_axis_rel_origin(axis, index);
   after = _page_axis_rel_origin(axis, index + 1);

   return ((rel - before) < (after - rel)) ? index : index + 1;
}

/* The next page start from a position in a direction, in pan coordinates: the
 * one ahead when the position is between two, the neighbour when on one.
 */
static int
_page_axis_step(const Page_Axis *axis, int pos, int dir)
{
   Eina_Bool forward = axis->mirrored ? (dir < 0) : (dir > 0);
   int rel = _page_axis_rel(axis, pos);
   int last = _page_axis_last(axis);
   int index;

   if (rel < 0) rel = 0;
   if (forward) index = (rel / axis->size) + 1;
   else index = (rel > 0) ? ((rel - 1) / axis->size) : 0;
   if (index > last) index = last;

   return _page_axis_pos(axis, _page_axis_rel_origin(axis, index));
}

/* Where a flick let go at pos, which would have coasted to dest, comes to
 * rest: on the page nearest to dest, and at least on the next page in the
 * direction of the flick, so that a flick too short to cross half a page still
 * turns it. dir is in pan coordinates and zero when the flick does not move
 * along this axis, which then settles where it is.
 */
static int
_page_axis_flick(const Page_Axis *axis, int pos, int dest, int dir)
{
   int target, next;

   if (!dir) return _page_axis_origin(axis, _page_axis_at(axis, pos));

   target = _page_axis_origin(axis, _page_axis_at(axis, dest));
   next = _page_axis_step(axis, pos, dir);
   if (((dir > 0) && (target < next)) || ((dir < 0) && (target > next)))
     target = next;

   return target;
}

static Eina_Bool
_page_enabled(Efl_Ui_Scroll_Manager_Data *sd)
{
   return (sd->page.x > 0) || (sd->page.y > 0) ||
          (sd->pagerel_x > 0.0) || (sd->pagerel_y > 0.0);
}

static Eina_Position2D
_page_at(Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D pos)
{
   Page_Axis x = _page_axis_get(sd, EINA_TRUE);
   Page_Axis y = _page_axis_get(sd, EINA_FALSE);

   return EINA_POSITION2D(_page_axis_at(&x, pos.x), _page_axis_at(&y, pos.y));
}

static Eina_Position2D
_last_page_get(Efl_Ui_Scroll_Manager_Data *sd)
{
   Page_Axis x, y;

   if (!sd->pan_obj) return EINA_POSITION2D(0, 0);

   x = _page_axis_get(sd, EINA_TRUE);
   y = _page_axis_get(sd, EINA_FALSE);

   return EINA_POSITION2D(_page_axis_last(&x), _page_axis_last(&y));
}

/* Where a page starts, clamped to pages that exist. An axis that does not page
 * stays where it is. */
static Eina_Position2D
_page_origin(Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D page_idx)
{
   Eina_Position2D pos = efl_ui_pan_position_get(sd->pan_obj);
   Page_Axis x = _page_axis_get(sd, EINA_TRUE);
   Page_Axis y = _page_axis_get(sd, EINA_FALSE);

   if (x.size > 0) pos.x = _page_axis_origin(&x, page_idx.x);
   if (y.size > 0) pos.y = _page_axis_origin(&y, page_idx.y);

   return pos;
}

/* Where a scroll that would end at pos comes to rest: on the nearest page on
 * each axis that snaps, where it is on the others.
 */
static Eina_Position2D
_page_snap(Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D pos)
{
   Page_Axis x, y;

   if (!sd->pan_obj) return pos;

   x = _page_axis_get(sd, EINA_TRUE);
   y = _page_axis_get(sd, EINA_FALSE);

   if (_page_axis_snaps(sd, &x, EINA_TRUE))
     pos.x = _page_axis_origin(&x, _page_axis_at(&x, pos.x));
   if (_page_axis_snaps(sd, &y, EINA_FALSE))
     pos.y = _page_axis_origin(&y, _page_axis_at(&y, pos.y));

   return pos;
}

/* Where a wheel notch of d takes a scroll that is at pos on one axis: a step,
 * or to the next page start where that axis snaps. A step smaller than half a
 * page would only be undone by the snap, leaving the wheel dead. On an axis
 * that snaps a notch is one page, however fast the wheel is turned: d says
 * which way, and the acceleration that makes a step longer does not apply.
 */
static Evas_Coord
_wheel_advance(Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool horiz, Evas_Coord pos, int d)
{
   Evas_Coord step = d * (horiz ? sd->step.x : sd->step.y);
   Page_Axis axis;

   if (!(horiz ? sd->page_snap_x : sd->page_snap_y)) return pos + step;

   axis = _page_axis_get(sd, horiz);
   if (!_page_axis_snaps(sd, &axis, horiz)) return pos + step;
   if (!d) return pos;

   return _page_axis_step(&axis, pos, d);
}

/* What the position says the page is, kept without telling anyone: placing the
 * content directly is not a scroll coming to rest. A resize that has yet to be
 * applied is about to move the content to the page that is kept, which the
 * position does not say any more.
 */
static void
_page_sync(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (!sd->pan_obj || sd->page_resize_pending) return;

   sd->page_heading_set = EINA_FALSE;
   sd->current_page = _page_enabled(sd) ?
     _page_at(sd, efl_ui_pan_position_get(sd->pan_obj)) : EINA_POSITION2D(0, 0);
}

/* The page the content is on, reported if it is not the one it was on at from.
 * Only for a scroll that has come to rest. EINA_FALSE says that a handler
 * deleted the scroller, and nothing of the manager may be touched after that.
 */
static Eina_Bool
_page_report(Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D from)
{
   Eo *manager = sd->obj;
   Eina_Position2D at;
   Eina_Bool alive;

   if (!sd->pan_obj || !_page_enabled(sd)) return EINA_TRUE;

   at = _page_at(sd, efl_ui_pan_position_get(sd->pan_obj));
   sd->current_page = at;
   if ((at.x == from.x) && (at.y == from.y)) return EINA_TRUE;

   efl_weak_ref(&manager);
   efl_event_callback_call(sd->parent, EFL_UI_SCROLLABLE_EVENT_PAGE_CHANGED, &at);
   alive = !!manager;
   efl_weak_unref(&manager);

   return alive;
}

/* Pages are measured against the viewport and the content, which a scroller
 * does not have before its first layout. */
static Eina_Bool
_page_layout_known(Efl_Ui_Scroll_Manager_Data *sd)
{
   Eina_Rect vp = efl_ui_scrollable_viewport_geometry_get(sd->obj);
   Eina_Size2D content = efl_ui_pan_content_size_get(sd->pan_obj);

   return (vp.w > 0) && (vp.h > 0) && (content.w > 0) && (content.h > 0);
}

/* Shows a page. Without animation it is wanted from then on, until a scroll of
 * another kind says otherwise, as the region of scroll() is: content that is
 * still being laid out does not have the page yet, and one that is resized has
 * to keep showing it. EINA_FALSE says that a handler of what the scroll reports
 * deleted the scroller, and nothing of the manager may be touched after that.
 */
static Eina_Bool
_page_show(Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D page_idx, Eina_Bool animation)
{
   Eina_Position2D target;
   Eina_Rect vp;

   if (!sd->pan_obj) return EINA_TRUE;

   if (!_page_layout_known(sd))
     {
        sd->page_wanted = page_idx;
        sd->page_wanted_set = EINA_TRUE;
        return EINA_TRUE;
     }

   target = _page_origin(sd, page_idx);
   vp = efl_ui_scrollable_viewport_geometry_get(sd->obj);

   if (!_scroll_region(sd, EINA_RECT(target.x, target.y, vp.w, vp.h), animation))
     return EINA_FALSE;

   if (!animation)
     {
        sd->page_wanted = page_idx;
        sd->page_wanted_set = EINA_TRUE;
     }

   return EINA_TRUE;
}

/* Whether a resize moves this axis to keep its page: where it snaps, and, when
 * it is the viewport that changed, where a page is a share of the viewport. */
static Eina_Bool
_page_axis_keeps(Efl_Ui_Scroll_Manager_Data *sd, const Page_Axis *axis,
                 Eina_Bool horiz, Eina_Bool viewport)
{
   if ((axis->size <= 0) || axis->loop) return EINA_FALSE;
   if (horiz ? sd->page_snap_x : sd->page_snap_y) return EINA_TRUE;

   return viewport && (horiz ? (sd->pagerel_x > 0.0) : (sd->pagerel_y > 0.0));
}

/* Moves the axes that keep their page to the start of page, or of the last
 * one when that is gone, which is then reported. EINA_FALSE says that a
 * handler of what that reports deleted the scroller, and nothing of the
 * manager may be touched after that.
 */
static Eina_Bool
_page_keep(Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D page, Eina_Bool viewport)
{
   Eina_Position2D cur, target;
   Page_Axis x, y;
   Eina_Bool keep_x, keep_y;
   Eina_Rect vp;

   x = _page_axis_get(sd, EINA_TRUE);
   y = _page_axis_get(sd, EINA_FALSE);
   keep_x = _page_axis_keeps(sd, &x, EINA_TRUE, viewport);
   keep_y = _page_axis_keeps(sd, &y, EINA_FALSE, viewport);
   if (!keep_x && !keep_y) return EINA_TRUE;

   cur = target = efl_ui_pan_position_get(sd->pan_obj);
   if (keep_x) target.x = _page_axis_origin(&x, page.x);
   if (keep_y) target.y = _page_axis_origin(&y, page.y);
   if ((target.x == cur.x) && (target.y == cur.y))
     return _page_report(sd, sd->current_page);

   vp = efl_ui_scrollable_viewport_geometry_get(sd->obj);
   return _scroll_region(sd, EINA_RECT(target.x, target.y, vp.w, vp.h), EINA_FALSE);
}

/* A resize of the viewport or of the content keeps the page, not the pixels:
 * where the scroller pages by the viewport or snaps, it moves to the start of
 * the page it was on, or to the last page when that one is gone, which is then
 * reported. A page that was shown without animation is the one that is kept,
 * wherever the content has been put since. A resize that comes while a scroll
 * is under way or a finger is down waits for the end of it, and keeps the page
 * that scroll was heading for. EINA_FALSE says that a handler deleted the
 * scroller, and nothing of the manager may be touched after that.
 */
static Eina_Bool
_page_resize_apply(Efl_Ui_Scroll_Manager_Data *sd)
{
   Eina_Position2D kept, cur, target;
   Eina_Bool viewport = sd->page_resize_viewport;

   if (!sd->pan_obj || !_page_layout_known(sd))
     {
        sd->page_resize_pending = EINA_FALSE;
        sd->page_resize_viewport = EINA_FALSE;
        return EINA_TRUE;
     }

   if (sd->page_wanted_set)
     {
        sd->page_resize_pending = EINA_FALSE;
        sd->page_resize_viewport = EINA_FALSE;
        cur = efl_ui_pan_position_get(sd->pan_obj);
        target = _page_origin(sd, sd->page_wanted);
        if ((target.x == cur.x) && (target.y == cur.y)) return EINA_TRUE;

        return _page_show(sd, sd->page_wanted, EINA_FALSE);
     }

   if (sd->scrolling || sd->down.now) return EINA_TRUE;

   kept = sd->page_heading_set ? sd->page_heading : sd->current_page;
   sd->page_resize_pending = EINA_FALSE;
   sd->page_resize_viewport = EINA_FALSE;
   sd->page_heading_set = EINA_FALSE;

   return _page_keep(sd, kept, viewport);
}

/* The end of a scroll, or of a press: a resize that waited for it is applied,
 * and the page the content is on is reported, whichever way it got there.
 * EINA_FALSE says that a handler deleted the scroller, and nothing of the
 * manager may be touched after that.
 */
static Eina_Bool
_page_settle(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (sd->page_resize_pending) return _page_resize_apply(sd);

   sd->page_heading_set = EINA_FALSE;
   return _page_report(sd, sd->current_page);
}

static Eina_Value
_page_resize_job(Eo *obj EINA_UNUSED, void *data, const Eina_Value v)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;

   sd->page_job = EINA_FALSE;
   if (sd->page_resize_pending) _page_resize_apply(sd);

   return v;
}

/* The callbacks of the pan only note that the viewport or the content changed
 * size: they run from inside the layout of the widgets, and the handlers of
 * the events that moving the content causes, which may delete the scroller, do
 * not belong there. The page is kept from the main loop.
 */
static void
_page_resize_request(Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool viewport)
{
   if (!sd->pan_obj || !_page_enabled(sd)) return;

   sd->page_resize_pending = EINA_TRUE;
   if (viewport) sd->page_resize_viewport = EINA_TRUE;
   if (sd->page_job) return;

   sd->page_job = EINA_TRUE;
   efl_future_then(sd->obj, efl_loop_job(efl_main_loop_get()),
                   .success = _page_resize_job, .data = sd);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_paged_page_size_set(Eo *obj EINA_UNUSED,
                                                             Efl_Ui_Scroll_Manager_Data *sd,
                                                             Eina_Size2D size)
{
   sd->page.x = (size.w > 0) ? size.w : 0;
   sd->page.y = (size.h > 0) ? size.h : 0;
   _page_sync(sd);
}

EOLIAN static Eina_Size2D
_efl_ui_scroll_manager_efl_ui_scrollable_paged_page_size_get(const Eo *obj EINA_UNUSED,
                                                             Efl_Ui_Scroll_Manager_Data *sd)
{
   return EINA_SIZE2D(sd->page.x, sd->page.y);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_paged_page_relative_set(Eo *obj EINA_UNUSED,
                                                                 Efl_Ui_Scroll_Manager_Data *sd,
                                                                 double x, double y)
{
   sd->pagerel_x = (x > 0.0) ? x : 0.0;
   sd->pagerel_y = (y > 0.0) ? y : 0.0;
   _page_sync(sd);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_paged_page_relative_get(const Eo *obj EINA_UNUSED,
                                                                 Efl_Ui_Scroll_Manager_Data *sd,
                                                                 double *x, double *y)
{
   if (x) *x = sd->pagerel_x;
   if (y) *y = sd->pagerel_y;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_paged_page_snap_set(Eo *obj EINA_UNUSED,
                                                             Efl_Ui_Scroll_Manager_Data *sd,
                                                             Eina_Bool horiz, Eina_Bool vert)
{
   sd->page_snap_x = !!horiz;
   sd->page_snap_y = !!vert;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_paged_page_snap_get(const Eo *obj EINA_UNUSED,
                                                             Efl_Ui_Scroll_Manager_Data *sd,
                                                             Eina_Bool *horiz, Eina_Bool *vert)
{
   if (horiz) *horiz = sd->page_snap_x;
   if (vert) *vert = sd->page_snap_y;
}

EOLIAN static Eina_Position2D
_efl_ui_scroll_manager_efl_ui_scrollable_paged_current_page_get(const Eo *obj EINA_UNUSED,
                                                                Efl_Ui_Scroll_Manager_Data *sd)
{
   if (!sd->pan_obj) return EINA_POSITION2D(0, 0);
   /* the pixels are measured against pages that a resize has just replaced:
    * until it is applied, the page is the one it will keep */
   if (sd->page_resize_pending && !sd->page_wanted_set &&
       (sd->page_heading_set || !sd->scrolling))
     return sd->page_heading_set ? sd->page_heading : sd->current_page;

   return _page_at(sd, efl_ui_pan_position_get(sd->pan_obj));
}

EOLIAN static Eina_Position2D
_efl_ui_scroll_manager_efl_ui_scrollable_paged_last_page_get(const Eo *obj EINA_UNUSED,
                                                             Efl_Ui_Scroll_Manager_Data *sd)
{
   return _last_page_get(sd);
}

/* Turns pages from the one the animation under way rests on, or from the one
 * shown when there is none, so that a key that repeats goes on a page at a
 * time instead of asking again for the page the first press already did.
 */
void
_efl_ui_scroll_manager_page_turn(Eo *obj, int dx, int dy)
{
   Eina_Position2D page;

   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(obj, sd);

   if (!sd->pan_obj) return;

   page = sd->page_heading_set ? sd->page_heading
                               : _page_at(sd, efl_ui_pan_position_get(sd->pan_obj));
   _page_show(sd, EINA_POSITION2D(page.x + dx, page.y + dy), EINA_TRUE);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_paged_page_show(Eo *obj EINA_UNUSED,
                                                         Efl_Ui_Scroll_Manager_Data *sd,
                                                         Eina_Position2D page_idx,
                                                         Eina_Bool animation)
{
   _page_show(sd, page_idx, animation);
}

static void
_efl_ui_scroll_manager_drag_start(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_DRAG_STARTED, NULL);
   if (!sd->scrolling)
     _efl_ui_scroll_manager_scroll_start(sd);
}

/* EINA_FALSE says that a handler deleted the scroller. */
static Eina_Bool
_efl_ui_scroll_manager_drag_stop(Efl_Ui_Scroll_Manager_Data *sd)
{
   Eo *manager = sd->obj;
   Eina_Bool alive;

   efl_weak_ref(&manager);
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_DRAG_FINISHED, NULL);
   alive = !!manager;
   efl_weak_unref(&manager);

   return alive;
}

static void
_efl_ui_scroll_manager_anim_start(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_ANIM_STARTED, NULL);
   if (!sd->scrolling)
     _efl_ui_scroll_manager_scroll_start(sd);
}

/* A handler of scroll,anim,finished may delete the scroller, and the manager
 * and its data go with it: EINA_FALSE says so, and nothing of them may be
 * touched after that.
 */
static Eina_Bool
_efl_ui_scroll_manager_anim_finished(Efl_Ui_Scroll_Manager_Data *sd)
{
   Eo *manager = sd->obj;
   Eina_Bool alive;

   efl_weak_ref(&manager);
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_ANIM_FINISHED, NULL);
   alive = !!manager;
   efl_weak_unref(&manager);

   return alive;
}

/* An animation that ran its course: the scroll is over with it. */
static void
_efl_ui_scroll_manager_anim_stop(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (_efl_ui_scroll_manager_anim_finished(sd) && sd->scrolling)
     _efl_ui_scroll_manager_scroll_stop(sd);
}

static void
_efl_ui_scroll_manager_scroll(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_CHANGED, NULL);
}

static void
_efl_ui_scroll_manager_scroll_up(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_UP, NULL);
}

static void
_efl_ui_scroll_manager_scroll_down(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_DOWN, NULL);
}

static void
_efl_ui_scroll_manager_scroll_left(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_LEFT, NULL);
}

static void
_efl_ui_scroll_manager_scroll_right(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_SCROLL_RIGHT, NULL);
}

static void
_efl_ui_scroll_manager_edge_up(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_EDGE_UP, NULL);
}

static void
_efl_ui_scroll_manager_edge_down(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_EDGE_DOWN, NULL);
}

static void
_efl_ui_scroll_manager_edge_left(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_EDGE_LEFT, NULL);
}

static void
_efl_ui_scroll_manager_edge_right(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_EVENT_EDGE_RIGHT, NULL);
}

EOLIAN static Eina_Size2D
_efl_ui_scroll_manager_efl_ui_scrollable_content_size_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd)
{
   return efl_ui_pan_content_size_get(sd->pan_obj);
}

EOLIAN static Eina_Rect
_efl_ui_scroll_manager_efl_ui_scrollable_viewport_geometry_get(const Eo *obj EINA_UNUSED,
                                                                       Efl_Ui_Scroll_Manager_Data *sd)
{
   if (!sd->pan_obj) return EINA_RECT(0, 0, 0, 0);

   return efl_gfx_entity_geometry_get(sd->pan_obj);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_match_content_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool w, Eina_Bool h)
{
   sd->match_content_w = !!w;
   sd->match_content_h = !!h;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_step_size_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D step)
{
   sd->step.x = step.x * elm_config_scale_get();
   sd->step.y = step.y * elm_config_scale_get();
}

EOLIAN static Eina_Position2D
_efl_ui_scroll_manager_efl_ui_scrollable_step_size_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd)
{
   return EINA_POSITION2D(sd->step.x, sd->step.y);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_wheel_enabled_set(Eo *obj EINA_UNUSED,
                                                          Efl_Ui_Scroll_Manager_Data *sd,
                                                          Eina_Bool wheel)
{
   sd->wheel_enabled = !!wheel;
}

EOLIAN static Eina_Bool
_efl_ui_scroll_manager_efl_ui_scrollable_wheel_enabled_get(const Eo *obj EINA_UNUSED,
                                                          Efl_Ui_Scroll_Manager_Data *sd)
{
   return sd->wheel_enabled;
}

static Evas_Coord
_efl_ui_scroll_manager_x_mirrored_get(const Evas_Object *obj,
                           Evas_Coord x)
{
   Evas_Coord ret;
   Eina_Position2D min = {0, 0}, max = {0, 0};

   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN_VAL(obj, sd, x);

   if (!sd->pan_obj) return 0;

   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);
   ret = max.x - (x - min.x);

   return (ret >= min.x) ? ret : min.x;
}

/* Update the wanted coordinates according to the x, y passed
 * widget directionality, content size and etc. */
static void
_efl_ui_scroll_manager_wanted_coordinates_update(Efl_Ui_Scroll_Manager_Data *sd,
                                      Evas_Coord x,
                                      Evas_Coord y)
{
   Eina_Position2D min = {0, 0}, max = {0, 0};

   sd->page_wanted_set = EINA_FALSE;
   if (!sd->pan_obj) return;

   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);

   /* Update wx/y/w/h - and if the requested positions aren't legal
    * adjust a bit. */
   Eina_Rect r = efl_ui_scrollable_viewport_geometry_get(sd->obj);
   sd->ww = r.w;
   sd->wh = r.h;

   if (x < min.x && !sd->is_mirrored)
     {
        if (!sd->loop_h) sd->wx = min.x;
        else sd->wx = max.x;
     }
   else if (sd->is_mirrored)
     sd->wx = _efl_ui_scroll_manager_x_mirrored_get(sd->obj, x);
   else if (!sd->loop_h && (x > max.x)) sd->wx = max.x;
   else if (sd->loop_h && x >= (sd->ww + max.x)) sd->wx = min.x;
   else sd->wx = x;

   if (y < min.y)
     {
        if (!sd->loop_v) sd->wy = min.y;
        else sd->wy = max.y;
     }
   else if (!sd->loop_v && (y > max.y)) sd->wy = max.y;
   else if (sd->loop_v && y >= (sd->wh + max.y)) sd->wy = min.y;
   else sd->wy = y;
}

static void
_scroll_manager_animator_velocity_get(Efl_Ui_Scroll_Manager_Data *sd, double *velx, double *vely)
{
   Evas_Coord dx = 0, dy = 0;
   double vx = 0.0, vy = 0.0;
   double t = ecore_loop_time_get();
   Eina_Position2D cur = efl_ui_pan_position_get(sd->pan_obj);

   if (t < sd->scrollto.x.start_t + sd->scrollto.x.dur)
     {
        dx = sd->scrollto.x.end - cur.x;
        vx = (double)(dx /((sd->scrollto.x.start_t + sd->scrollto.x.dur) - t));

     if (sd->scrollto.x.interp)
         vx = sd->scrollto.x.interp(NULL, t/(sd->scrollto.x.start_t + sd->scrollto.x.dur)) * vx;
     }
   if (t < sd->scrollto.y.start_t + sd->scrollto.y.dur)
     {
        dy = sd->scrollto.y.end - cur.y;
        vy = (double)(dy /((sd->scrollto.y.start_t + sd->scrollto.y.dur) - t));

        if (sd->scrollto.y.interp)
         vy = sd->scrollto.y.interp(NULL, t/(sd->scrollto.y.start_t + sd->scrollto.y.dur)) * vy;
     }

   if (velx) *velx = vx;
   if (vely) *vely = vy;
}

static void
_efl_ui_scroll_manager_bounce_eval(Efl_Ui_Scroll_Manager_Data *sd)
{
   double vx = 0.0, vy = 0.0;
   if (!sd->pan_obj) return;

   if (sd->freeze) return;
   if ((!sd->bouncemex) && (!sd->bouncemey)) return;
   if (sd->down.now) return;  // down bounce while still held down

   _scroll_manager_on_hold_animator_del(sd);
   _scroll_manager_hold_animator_del(sd);

   _scroll_manager_animator_velocity_get(sd, &vx, &vy);
   if (!sd->bounce.x.animator)
     {
        if (sd->bouncemex)
          {
             _scroll_manager_scrollto_x_animator_del(sd);
             _scroll_manager_bounce_x_animator_add(sd,vx);
          }
     }
   if (!sd->bounce.y.animator)
     {
        if (sd->bouncemey)
          {
             _scroll_manager_scrollto_y_animator_del(sd);
             _scroll_manager_bounce_y_animator_add(sd,vy);
          }
     }
}

EOLIAN static Eina_Position2D
_efl_ui_scroll_manager_efl_ui_scrollable_content_pos_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd)
{
   if (!sd->pan_obj) return EINA_POSITION2D(0, 0);

   return efl_ui_pan_position_get(sd->pan_obj);
}

/* Places the content, which is what the paging code itself does to follow a
 * page: it must not drop the resize it is about to apply. */
static void
_content_pos_apply(Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D pos)
{
   Evas_Coord x = pos.x, y = pos.y;
   Eina_Position2D min = {0, 0}, max = {0, 0}, cur = {0, 0};
   Eina_Size2D content = {0, 0};

   if (!sd->pan_obj) return;

   // FIXME: allow for bounce outsde of range
   max = efl_ui_pan_position_max_get(sd->pan_obj);
   min = efl_ui_pan_position_min_get(sd->pan_obj);
   content = efl_ui_pan_content_size_get(sd->pan_obj);
   cur = efl_ui_pan_position_get(sd->pan_obj);

   if (sd->loop_h && content.w > 0)
     {
        if (x < 0) x = content.w + (x % content.w);
        else if (x >= content.w) x = (x % content.w);
     }
   if (sd->loop_v && content.h > 0)
     {
        if (y < 0) y = content.h + (y % content.h);
        else if (y >= content.h) y = (y % content.h);
     }

   if (!_elm_config->thumbscroll_bounce_enable)
     {

        if (x < min.x) x = min.x;
        if (!sd->loop_h && (x - min.x) > max.x) x = max.x + min.x;
        if (y < min.y) y = min.y;
        if (!sd->loop_v && (y - min.y) > max.y) y = max.y + min.y;
     }

   if (!sd->bounce_horiz)
     {
        if (x < min.x) x = min.x;
        if (!sd->loop_h && (x - min.x) > max.x) x = max.x + min.x;
     }
   if (!sd->bounce_vert)
     {
        if (y < min.y) y = min.y;
        if (!sd->loop_v && (y - min.y) > max.y) y = max.y + min.y;
     }

   efl_ui_pan_position_set(sd->pan_obj, EINA_POSITION2D(x, y));
   if (!sd->scrolling) _page_sync(sd);

   if (!sd->loop_h && !sd->bounce.x.animator)
     {
        if ((x < min.x) ||(x > max.x + min.x))
          {
             sd->bouncemex = EINA_TRUE;
             _efl_ui_scroll_manager_bounce_eval(sd);
          }
        else
          sd->bouncemex = EINA_FALSE;
     }
   if (!sd->loop_v && !sd->bounce.y.animator)
     {
        if ((y < min.y) ||(y > max.y + min.y))
          {
             sd->bouncemey = EINA_TRUE;
             _efl_ui_scroll_manager_bounce_eval(sd);
          }
        else
          sd->bouncemey = EINA_FALSE;
     }

     {
        if ((x != cur.x) || (y != cur.y))
          {
             _efl_ui_scroll_manager_scroll(sd);
             if (x < cur.x)
               {
                  _efl_ui_scroll_manager_scroll_left(sd);
               }
             if (x > cur.x)
               {
                  _efl_ui_scroll_manager_scroll_right(sd);
               }
             if (y < cur.y)
               {
                  _efl_ui_scroll_manager_scroll_up(sd);
               }
             if (y > cur.y)
               {
                  _efl_ui_scroll_manager_scroll_down(sd);
               }
          }
        if (x != cur.x)
          {
             if (x == min.x)
               {
                  _efl_ui_scroll_manager_edge_left(sd);
               }
             if (x == (max.x + min.x))
               {
                  _efl_ui_scroll_manager_edge_right(sd);
               }
          }
        if (y != cur.y)
          {
             if (y == min.y)
               {
                  _efl_ui_scroll_manager_edge_up(sd);
               }
             if (y == max.y + min.y)
               {
                  _efl_ui_scroll_manager_edge_down(sd);
               }
          }
     }
}

/* The content put where the caller wants it, and the page it is on from then
 * on: a resize that waited for the job of the main loop has nothing left to
 * keep. While a scroll runs or a finger is down, it is the end of that which
 * decides.
 */
EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_content_pos_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Position2D pos)
{
   if (!sd->scrolling && !sd->down.now)
     {
        sd->page_resize_pending = EINA_FALSE;
        sd->page_resize_viewport = EINA_FALSE;
     }
   _content_pos_apply(sd, pos);
}

EOLIAN static void
_efl_ui_scroll_manager_mirrored_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool mirrored)
{
   Evas_Coord wx;

   mirrored = !!mirrored;

   if (sd->is_mirrored == mirrored)
     return;

   sd->is_mirrored = mirrored;

   if (sd->is_mirrored)
     wx = _efl_ui_scroll_manager_x_mirrored_get(sd->obj, sd->wx);
   else
     wx = sd->wx;

   /* the same place, seen the other way round: it is not a position that
    * the caller chose, and a resize that waited is still to be applied */
   _content_pos_apply(sd, EINA_POSITION2D(wx, sd->wy));
}

EOLIAN static Eina_Bool
_efl_ui_scroll_manager_mirrored_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd)
{
   return sd->is_mirrored;
}

/* Stops what moves the content by itself. That is not the end of the scroll:
 * whoever interrupts goes on to move the content somewhere else, or lets it
 * rest where it is, and only then is the scroll over and its page reported.
 * EINA_FALSE says that a handler deleted the scroller, and nothing of the
 * manager may be touched after that.
 */
static Eina_Bool
_scroll_manager_animators_drop(Evas_Object *obj)
{
   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN_VAL(obj, sd, EINA_FALSE);
   if ((sd->bounce.x.animator) || (sd->bounce.y.animator) ||
       (sd->scrollto.x.animator) || (sd->scrollto.y.animator))
     {
        if (_scroll_manager_scrollto_x_animator_del(sd))
          {
          }
        if (_scroll_manager_scrollto_y_animator_del(sd))
          {
          }
        if (_scroll_manager_bounce_x_animator_del(sd))
          {
             sd->bouncemex = EINA_FALSE;
             if (sd->content_info.resized)
               _efl_ui_scroll_manager_wanted_region_set(sd->obj);
          }
        if (_scroll_manager_bounce_y_animator_del(sd))
         {
            sd->bouncemey = EINA_FALSE;
            if (sd->content_info.resized)
              _efl_ui_scroll_manager_wanted_region_set(sd->obj);
         }
        if (!_efl_ui_scroll_manager_anim_finished(sd)) return EINA_FALSE;
    }
  if (_scroll_manager_hold_animator_del(sd))
    {
        if (!_efl_ui_scroll_manager_drag_stop(sd)) return EINA_FALSE;
        if (sd->content_info.resized)
          _efl_ui_scroll_manager_wanted_region_set(sd->obj);
    }
  return EINA_TRUE;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollbar_bar_mode_set(Eo *obj EINA_UNUSED,
                                                     Efl_Ui_Scroll_Manager_Data *sd,
                                                     Efl_Ui_Scrollbar_Mode hmode,
                                                     Efl_Ui_Scrollbar_Mode vmode)
{
   sd->hbar_mode = hmode;
   sd->vbar_mode = vmode;

   if (sd->hbar_timer &&
       hmode == EFL_UI_SCROLLBAR_MODE_ON)
     ELM_SAFE_FREE(sd->hbar_timer, ecore_timer_del);
   if (sd->vbar_timer &&
       vmode == EFL_UI_SCROLLBAR_MODE_ON)
     ELM_SAFE_FREE(sd->vbar_timer, ecore_timer_del);

   efl_ui_scroll_manager_bar_visibility_update(sd->obj);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollbar_bar_mode_get(const Eo *obj EINA_UNUSED,
                                                     Efl_Ui_Scroll_Manager_Data *sd,
                                                     Efl_Ui_Scrollbar_Mode *hmode,
                                                     Efl_Ui_Scrollbar_Mode *vmode)
{
    if (hmode) *hmode = sd->hbar_mode;
    if (vmode) *vmode = sd->vbar_mode;
}

/* returns TRUE when we need to move the scroller, FALSE otherwise.
 * Updates w and h either way, so save them if you need them. */
static Eina_Bool
_efl_ui_scroll_manager_content_region_show_internal(Evas_Object *obj,
                                                    Evas_Coord *_x,
                                                    Evas_Coord *_y,
                                                    Evas_Coord w,
                                                    Evas_Coord h)
{
   Evas_Coord  nx, ny, x = *_x, y = *_y;
   Eina_Position2D min = {0, 0}, max = {0, 0}, cur = {0, 0};
   Eina_Size2D  pan = {0, 0};

   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN_VAL(obj, sd, EINA_FALSE);

   if (!sd->pan_obj) return EINA_FALSE;

   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);
   cur = efl_ui_pan_position_get(sd->pan_obj);
   pan = efl_gfx_entity_size_get(sd->pan_obj);

   nx = x;
   if ((x > cur.x) && (w < pan.w))
     {
        if ((cur.x + pan.w) < (x + w)) nx = x - pan.w + w;
        else nx = cur.x;
     }
   ny = y;
   if ((y > cur.y) && (h < pan.h))
     {
        if ((cur.y + pan.h) < (y + h)) ny = y - pan.h + h;
        else ny = cur.y;
     }

   x = nx;
   y = ny;

   if (!sd->loop_h)
     {
        if (x > max.x) x = max.x;
        if (x < min.x) x = min.x;
     }
   if (!sd->loop_v)
     {
        if (y > max.y) y = max.y;
        if (y < min.y) y = min.y;
     }

   if ((x == cur.x) && (y == cur.y)) return EINA_FALSE;
   *_x = x;
   *_y = y;
   return EINA_TRUE;
}

static void
_efl_ui_scroll_manager_content_region_set(Eo *obj, Evas_Coord x, Evas_Coord y, Evas_Coord w, Evas_Coord h)
{
   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(obj, sd);

   if (!_scroll_manager_animators_drop(obj)) return;
   if (_efl_ui_scroll_manager_content_region_show_internal(obj, &x, &y, w, h))
     {
        _content_pos_apply(sd, EINA_POSITION2D(x, y));
        sd->down.sx = x;
        sd->down.sy = y;
        sd->down.x = sd->down.history[0].x;
        sd->down.y = sd->down.history[0].y;
     }
}

static void
_efl_ui_scroll_manager_wanted_region_set(Evas_Object *obj)
{
   Evas_Coord ww, wh, wx;
   Eina_Position2D max = {0, 0};

   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(obj, sd);

   wx = sd->wx;

   if (_scroll_manager_animating_get(sd) || sd->down.now ||
       sd->down.hold_animator || sd->down.onhold_animator) return;

   sd->content_info.resized = EINA_FALSE;

   /* Flip to RTL cords only if init in RTL mode */
   if (sd->is_mirrored)
     wx = _efl_ui_scroll_manager_x_mirrored_get(obj, sd->wx);

   if (sd->ww == -1)
     {
        Eina_Rect r = efl_ui_scrollable_viewport_geometry_get(sd->obj);
        ww = r.w;
        wh = r.h;
     }
   else
     {
        ww = sd->ww;
        wh = sd->wh;
     }

   max = efl_ui_pan_position_max_get(sd->pan_obj);

   wx += (max.x - sd->prev_cw) * sd->gravity_x;
   sd->wy += (max.y - sd->prev_ch) * sd->gravity_y;

   sd->prev_cw = max.x;
   sd->prev_ch = max.y;

   _efl_ui_scroll_manager_content_region_set(obj, wx, sd->wy, ww, wh);
}

static Eina_Value
_scroll_wheel_post_event_job(void *data, const Eina_Value v,
                             const Eina_Future *ev EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Eina_Position2D before = sd->current_page;

   // Animations are disabled if we are here
   efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(sd->wx, sd->wy));
   _page_report(sd, before);

   return v;
}

/* EINA_FALSE says that a handler of the end of the scroll the notch
 * interrupted deleted the scroller, and nothing of the manager may be touched
 * after that.
 */
static inline Eina_Bool
_scroll_wheel_post_event_go(Efl_Ui_Scroll_Manager_Data *sd, int x, int y)
{
   Eina_Position2D cur;

   if (sd->hold || sd->freeze)
     {
        /* nothing takes over from the animation the notch interrupted */
        if (sd->scrolling && !sd->down.now) return _efl_ui_scroll_manager_rest(sd);
        return EINA_TRUE;
     }
   _efl_ui_scroll_manager_wanted_coordinates_update(sd, x, y);
   if (_elm_config->scroll_animation_disable)
     {
        Eina_Future *f;

        f = eina_future_then(efl_loop_job(efl_loop_get(sd->obj)),
                             _scroll_wheel_post_event_job, sd, NULL);
        efl_future_then(sd->obj, f);
     }
   else
     {
        cur =  efl_ui_pan_position_get(sd->pan_obj);
        _scroll_manager_scrollto_animator_add(sd, cur.x, cur.y, x, y,
          _elm_config->bring_in_scroll_friction,
          _elm_config->bring_in_scroll_friction, INTERP_DECEL);
     }

   return EINA_TRUE;
}

static Eina_Bool
_scroll_wheel_post_event_cb(void *data, Evas *e EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Evas_Event_Mouse_Wheel *ev = sd->event_info;

   Eina_Position2D min = {0, 0}, max = {0, 0}, cur = {0, 0};
   Eina_Size2D content = {0, 0};
   Evas_Coord x = 0, y = 0, vw = 0, vh = 0;
   Eina_Bool hold = EINA_FALSE;
   Evas_Coord pwx, pwy;
   double t;
   int direction;

   EINA_SAFETY_ON_NULL_RETURN_VAL(ev, EINA_TRUE);

   sd->event_info = NULL;
   direction = ev->direction;

   pwx = sd->wx;
   pwy = sd->wy;

   if (ev->event_flags & EVAS_EVENT_FLAG_ON_HOLD) return EINA_FALSE;
   if (evas_key_modifier_is_set(ev->modifiers, "Shift"))
     direction = !direction;

   cur = efl_ui_pan_position_get(sd->pan_obj);
   x = cur.x;
   y = cur.y;
   if (sd->scrollto.x.animator)
     {
        if (((ev->z > 0) && (sd->scrollto.x.end > x)) || ((ev->z < 0) && (sd->scrollto.x.end < x)))
          x = sd->scrollto.x.end;
     }
   if (sd->scrollto.y.animator)
     {
        if (((ev->z > 0) && (sd->scrollto.y.end > y)) || ((ev->z < 0) && (sd->scrollto.y.end < y)))
          y = sd->scrollto.y.end;
     }
   max = efl_ui_pan_position_max_get(sd->pan_obj);
   min = efl_ui_pan_position_min_get(sd->pan_obj);
   if (x < min.x) x = min.x;
   if (x > max.x) x = max.x;
   if (y < min.y) y = min.y;
   if (y > max.y) y = max.y;

   t = ecore_loop_time_get();

   if (!_scroll_manager_animators_drop(sd->obj)) return EINA_TRUE;

   Eina_Rect r = efl_ui_scrollable_viewport_geometry_get(sd->obj);
   vw = r.w;
   vh = r.h;

   if (sd->pan_obj)
     content = efl_ui_pan_content_size_get(sd->pan_obj);

   int d = ev->z;
   double delta_t = (double)(ev->timestamp - sd->last_wheel) / 1000.0;
   double mul;

   if (delta_t > 0.2) sd->last_wheel_mul = 0.0;
   if (delta_t > 0.2) delta_t = 0.2;
   mul = 1.0 + (_elm_config->scroll_accel_factor * ((0.2 - delta_t) / 0.2));
   mul = mul * (1.0 + (0.15 * sd->last_wheel_mul));
   if (d > 10) d = 10;
   else if (d < -10) d = -10;
   if (mul > 1000.0) mul = 1000.0;
   d *= mul;
   sd->last_wheel = ev->timestamp;
   sd->last_wheel_mul = mul;

   if (!direction)
     {
        if ((content.h > vh) || (content.w <= vw))
          y = _wheel_advance(sd, EINA_FALSE, y, d);
        else
          {
             x = _wheel_advance(sd, EINA_TRUE, x, d);
             direction = 1;
          }
     }
   else
     {
        if ((content.w > vw) || (content.h <= vh))
          x = _wheel_advance(sd, EINA_TRUE, x, d);
        else
          {
             y = _wheel_advance(sd, EINA_FALSE, y, d);
             direction = 0;
          }
     }
   if (!_scroll_wheel_post_event_go(sd, x, y)) return EINA_TRUE;

   if (direction)
     {
        if ((sd->bounce_horiz) ||
            (pwx != sd->wx) ||
            (((t - sd->down.last_time_x_wheel) < 0.5) &&
             (sd->down.last_hold_x_wheel)))
          {
             sd->down.last_hold_x_wheel = EINA_TRUE;
             hold = EINA_TRUE;
          }
        else sd->down.last_hold_x_wheel = EINA_FALSE;
        sd->down.last_time_x_wheel = t;
     }
   else
     {
        if ((sd->bounce_vert) ||
            (pwy != sd->wy) ||
            (((t - sd->down.last_time_y_wheel) < 0.5) &&
             (sd->down.last_hold_y_wheel)))
          {
             sd->down.last_hold_y_wheel = EINA_TRUE;
             hold = EINA_TRUE;
          }
        else sd->down.last_hold_y_wheel = EINA_FALSE;
        sd->down.last_time_y_wheel = t;
     }
   return !hold;
}

static void
_efl_ui_scroll_manager_wheel_event_cb(void *data,
                           Evas *e,
                           Evas_Object *obj EINA_UNUSED,
                           void *event_info)
{
   Efl_Ui_Scroll_Manager_Data *sd;
   Evas_Event_Mouse_Wheel *ev;
   int direction;

   sd = data;
   ev = event_info;
   sd->event_info = event_info;
   direction = ev->direction;

   if (!sd->wheel_enabled) return;

   if (ev->event_flags & EVAS_EVENT_FLAG_ON_HOLD) return;
   if ((evas_key_modifier_is_set(ev->modifiers, "Control")) ||
       (evas_key_modifier_is_set(ev->modifiers, "Alt")) ||
       (evas_key_modifier_is_set(ev->modifiers, "Meta")) ||
       (evas_key_modifier_is_set(ev->modifiers, "Hyper")) ||
       (evas_key_modifier_is_set(ev->modifiers, "Super")))
     return;
   if (direction)
     {
        if (sd->block & EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL) return;
     }
   else
     {
        if (sd->block & EFL_UI_LAYOUT_ORIENTATION_VERTICAL) return;
     }

   evas_post_event_callback_push(e, _scroll_wheel_post_event_cb, sd);
}

static void
_efl_ui_scroll_manager_scroll_to_x_animator(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Eina_Position2D min = {0, 0}, max = {0, 0};
   Evas_Coord nx = 0;
   double t = 0.0, dt = 0.0, progx = 0.0, rx = 0.0;
   Interpolator interp = NULL;
   Eina_Bool no_bounce_x_end = EINA_FALSE;

   t = ecore_loop_time_get();
   dt = t - sd->scrollto.x.start_t;

   if ( dt > sd->scrollto.x.dur) progx = 1.0;
   else progx = dt / sd->scrollto.x.dur;

   if (sd->scrollto.x.interp) interp = sd->scrollto.x.interp;
   else interp = _scroll_manager_interp_get(INTERP_LINEAR);

   rx = interp(NULL, progx);
   nx = sd->scrollto.x.start + (sd->scrollto.x.end - sd->scrollto.x.start) * rx;

   Eina_Position2D cur = efl_ui_scrollable_content_pos_get(sd->obj);
   efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(nx, cur.y));
   _efl_ui_scroll_manager_wanted_coordinates_update(sd, nx, cur.y);

   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);

   if (!_elm_config->thumbscroll_bounce_enable || !sd->bounce_horiz)
     {
        if (nx < min.x) no_bounce_x_end = EINA_TRUE;
        if (!sd->loop_h && (nx - min.x) > max.x) no_bounce_x_end = EINA_TRUE;
     }
   if (dt >= sd->scrollto.x.dur || no_bounce_x_end)
   {
      ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->scrollto.x.animator, _efl_ui_scroll_manager_scroll_to_x_animator, sd);
      if ((!sd->scrollto.y.animator) &&
          (!sd->bounce.y.animator))
        _efl_ui_scroll_manager_anim_stop(sd);
   }
}

static void
_efl_ui_scroll_manager_scroll_to_y_animator(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Eina_Position2D min = {0, 0}, max = {0, 0};
   Evas_Coord ny = 0;
   double t = 0.0, dt = 0.0, progy = 0.0, ry = 0.0;
   Interpolator interp = NULL;
   Eina_Bool no_bounce_y_end = EINA_FALSE;

   t = ecore_loop_time_get();
   dt = t - sd->scrollto.y.start_t;

   if ( dt > sd->scrollto.y.dur) progy = 1.0;
   else progy = dt / sd->scrollto.y.dur;

   if (sd->scrollto.y.interp) interp = sd->scrollto.y.interp;
   else interp = _scroll_manager_interp_get(INTERP_LINEAR);

   ry = interp(NULL, progy);
   ny = sd->scrollto.y.start + (sd->scrollto.y.end - sd->scrollto.y.start) * ry;

   Eina_Position2D cur = efl_ui_scrollable_content_pos_get(sd->obj);
   efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(cur.x, ny));
   _efl_ui_scroll_manager_wanted_coordinates_update(sd, cur.x, ny);

   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);

   if (!_elm_config->thumbscroll_bounce_enable || !sd->bounce_vert)
     {
        if (ny < min.y) no_bounce_y_end = EINA_TRUE;
        if (!sd->loop_v && (ny - min.y) > max.y) no_bounce_y_end = EINA_TRUE;
     }
   if (dt >= sd->scrollto.y.dur || no_bounce_y_end)
   {
      ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->scrollto.y.animator, _efl_ui_scroll_manager_scroll_to_y_animator, sd);
      if ((!sd->scrollto.x.animator) &&
          (!sd->bounce.x.animator))
          _efl_ui_scroll_manager_anim_stop(sd);
   }
}

static void
_efl_ui_scroll_manager_mouse_up_event_smooth(Efl_Ui_Scroll_Manager_Data *sd, double t, Evas_Coord *ox, Evas_Coord *oy, double *ot)
{
   static const unsigned int HISTORY_MAX = 60;
   unsigned int i = 0;
   double dt = 0, at = 0;
   Evas_Coord ax = 0, ay = 0;

   for (i = 0; i < HISTORY_MAX; i++)
     {
        dt = t - sd->down.history[i].timestamp;
        if (dt > 0.2) break;
#ifdef SCROLLDBG
        DBG("H: %i %i @ %1.3f\n",
        sd->down.history[i].x,
        sd->down.history[i].y, dt);
#endif
        ax = sd->down.history[i].x;
        ay = sd->down.history[i].y;
        at = sd->down.history[i].timestamp;
     }
   if (ox) *ox = ax;
   if (oy) *oy = ay;
   if (ot) *ot = t - at;
}

/* What takes over from a scroll that input stopped, a drag let go that is not
 * a flick, a tap, a notch of the wheel: it comes to rest where it is, or on
 * the nearest page where it snaps, in one animation. A bounce is already on
 * its way to an edge, which is where a page starts. While the scroller is held
 * or frozen no input settles it, as on the legacy scrollers: it ends where it
 * is. This runs from the release, never from an animator, so that animation is
 * not started from under the one that is ending. EINA_FALSE says that a
 * handler of the end of the scroll deleted the scroller, and nothing of the
 * manager may be touched after that.
 */
static Eina_Bool
_efl_ui_scroll_manager_rest(Efl_Ui_Scroll_Manager_Data *sd)
{
   Eina_Position2D cur, target;

   if (sd->bouncemex || sd->bouncemey) return EINA_TRUE;

   if (!sd->hold && !sd->freeze)
     {
        cur = efl_ui_pan_position_get(sd->pan_obj);
        target = _page_snap(sd, cur);
        if (_page_enabled(sd))
          {
             sd->page_heading = _page_at(sd, target);
             sd->page_heading_set = EINA_TRUE;
          }
        if ((target.x != cur.x) || (target.y != cur.y))
          {
             _scroll_manager_scrollto(sd, target.x, target.y);
             if (_scroll_manager_animating_get(sd)) return EINA_TRUE;
          }
     }

   return _efl_ui_scroll_manager_scroll_stop(sd);
}

static void
_efl_ui_scroll_manager_mouse_up_event_momentum_eval(Efl_Ui_Scroll_Manager_Data *sd, Evas_Event_Mouse_Up *ev)
{
   double t, at;
   Evas_Coord dx, dy, ax, ay, vel;
   signed char sdx, sdy;

   t = ev->timestamp / 1000.0;

   ev->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
   ax = ev->canvas.x;
   ay = ev->canvas.y;
   at = 0.0;
#ifdef SCROLLDBG
   DBG("------ %i %i\n", ev->canvas.x, ev->canvas.y);
#endif
   _efl_ui_scroll_manager_mouse_up_event_smooth(sd, t, &ax, &ay, &at);
   dx = ev->canvas.x - ax;
   dy = ev->canvas.y - ay;

   sdx = (dx > 0) - (dx < 0);
   sdy = (dy > 0) - (dy < 0);

   dx = abs(dx);
   dy = abs(dy);
   if (at > 0)
     {
        vel = (Evas_Coord)(sqrt((dx * dx) + (dy * dy)) / at);
        if ((_elm_config->thumbscroll_friction > 0.0) &&
            (vel > _elm_config->thumbscroll_momentum_threshold))
          {
             _scroll_manager_momentum_animator_add(sd, -sdx*dx/at, -sdy*dy/at);
             return;
          }
     }

   _efl_ui_scroll_manager_rest(sd);
}

static void
_efl_ui_scroll_manager_mouse_up_event_cb(void *data,
                              Evas *e,
                              Evas_Object *obj EINA_UNUSED,
                              void *event_info)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Evas_Event_Mouse_Up *ev;

   if (!sd->pan_obj) return;
   if (!_scroll_manager_thumb_scrollable_get(sd)) return;

   ev = event_info;

   if (ev->button == 1)
     {
        /* the scroller may be deleted by a handler of what the release reports */
        Eo *parent = sd->parent;

        efl_weak_ref(&parent);
        _scroll_manager_on_hold_animator_del(sd);

        if (sd->down.dragged)
          {
             _efl_ui_scroll_manager_drag_stop(sd);
             if (parent && (!sd->hold) && (!sd->freeze))
               {
                  _efl_ui_scroll_manager_mouse_up_event_momentum_eval(sd, ev);
               }
             else if (parent)
               {
                  /* nothing settles a drag let go while held: it is over */
                  sd->scrolling = EINA_FALSE;
               }
             if (!parent) return;
             evas_event_feed_hold(e, 0, ev->timestamp, ev->data);
          }
        else if (sd->scrolling && !_scroll_manager_animating_get(sd))
          {
             /* a tap that stopped a scroll in motion is its end, and on a
              * page where it snaps: the finger found it between two */
             _efl_ui_scroll_manager_rest(sd);
             if (!parent) return;
          }

        _scroll_manager_hold_animator_del(sd);

        if (sd->down.scroll)
          {
             ev->event_flags |= EVAS_EVENT_FLAG_ON_SCROLL;
             sd->down.scroll = EINA_FALSE;
          }
        if (sd->down.hold)
          {
             ev->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
             sd->down.hold = EINA_FALSE;
          }

        sd->down.dragged_began = EINA_FALSE;
        sd->down.dir_x = EINA_FALSE;
        sd->down.dir_y = EINA_FALSE;
        sd->down.dragged = EINA_FALSE;
        sd->down.now = EINA_FALSE;

        if (!sd->scrolling && sd->page_resize_pending)
          {
             /* a resize that the finger kept from keeping the page */
             _page_settle(sd);
             if (!parent) return;
          }

        Eina_Position2D cur = efl_ui_scrollable_content_pos_get(sd->obj);
        efl_ui_scrollable_content_pos_set(sd->obj, cur);
        _efl_ui_scroll_manager_wanted_coordinates_update(sd, cur.x, cur.y);

        if (sd->content_info.resized)
          _efl_ui_scroll_manager_wanted_region_set(sd->obj);
        efl_weak_unref(&parent);
     }
}

static void
_efl_ui_scroll_manager_mouse_down_event_cb(void *data,
                                Evas *e EINA_UNUSED,
                                Evas_Object *obj EINA_UNUSED,
                                void *event_info)
{
   Efl_Ui_Scroll_Manager_Data *sd;
   Evas_Event_Mouse_Down *ev;
   Eina_Position2D cur = {0, 0};

   sd = data;
   ev = event_info;

   if (!_scroll_manager_thumb_scrollable_get(sd)) return;

   sd->down.hold = EINA_FALSE;
   sd->page_heading_set = EINA_FALSE;
   if (_scroll_manager_animating_get(sd))
     {
        ev->event_flags |= EVAS_EVENT_FLAG_ON_SCROLL |
          EVAS_EVENT_FLAG_ON_HOLD;
        sd->down.scroll = EINA_TRUE;
        sd->down.hold = EINA_TRUE;

        if (!_scroll_manager_animators_drop(sd->obj)) return;
     }

   if (ev->button == 1)
     {
        sd->down.est_timestamp_diff =
          ecore_loop_time_get() - ((double)ev->timestamp / 1000.0);
        sd->down.now = EINA_TRUE;
        sd->down.dragged = EINA_FALSE;
        sd->down.dir_x = EINA_FALSE;
        sd->down.dir_y = EINA_FALSE;
        sd->down.x = ev->canvas.x;
        sd->down.y = ev->canvas.y;
        cur = efl_ui_scrollable_content_pos_get(sd->obj);
        sd->down.sx = cur.x;
        sd->down.sy = cur.y;
        memset(&(sd->down.history[0]), 0,
               sizeof(sd->down.history[0]) * 60);
        sd->down.history[0].timestamp = ev->timestamp / 1000.0;
        sd->down.dragged_began_timestamp = sd->down.history[0].timestamp;
        sd->down.history[0].x = ev->canvas.x;
        sd->down.history[0].y = ev->canvas.y;
     }
   sd->down.dragged_began = EINA_FALSE;
   if (sd->hold || sd->freeze)
     sd->down.want_reset = EINA_TRUE;
   else
     sd->down.want_reset = EINA_FALSE;
}

static Eina_Bool
_efl_ui_scroll_manager_can_scroll(Efl_Ui_Scroll_Manager_Data *sd,
                       int dir)
{
   Eina_Position2D min = {0, 0}, max = {0, 0}, cur = {0, 0};

   if (!sd->pan_obj) return EINA_FALSE;

   max = efl_ui_pan_position_max_get(sd->pan_obj);
   min = efl_ui_pan_position_min_get(sd->pan_obj);
   cur = efl_ui_pan_position_get(sd->pan_obj);
   switch (dir)
     {
      case LEFT:
        if (cur.x > min.x) return EINA_TRUE;
        break;

      case RIGHT:
        if ((cur.x - min.x) < max.x) return EINA_TRUE;
        break;

      case UP:
        if (cur.y > min.y) return EINA_TRUE;
        break;

      case DOWN:
        if ((cur.y - min.y) < max.y) return EINA_TRUE;
        break;

      default:
        break;
     }
   return EINA_FALSE;
}

static void
_efl_ui_scroll_manager_bounce_weight_apply(Efl_Ui_Scroll_Manager_Data *sd,
                                           Evas_Coord *x,
                                           Evas_Coord *y)
{
   Eina_Position2D min = {0, 0}, max = {0, 0};
   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);

   if (!sd->loop_h && *x < min.x)
     *x += (min.x - *x) * _elm_config->thumbscroll_border_friction;
   else if (!sd->loop_h && max.x <= 0)
     *x += (sd->down.sx - *x) * _elm_config->thumbscroll_border_friction;
   else if (!sd->loop_h && (max.x + min.x) < *x)
     *x += (max.x + min.x - *x) *
       _elm_config->thumbscroll_border_friction;

   if (!sd->loop_v && *y < min.y)
     *y += (min.y - *y) * _elm_config->thumbscroll_border_friction;
   else if (!sd->loop_v && max.y <= 0)
     *y += (sd->down.sy - *y) * _elm_config->thumbscroll_border_friction;
   else if (!sd->loop_v && (max.y + min.y) < *y)
     *y += (max.y + min.y - *y) *
       _elm_config->thumbscroll_border_friction;
}

static inline double
_scroll_manager_animation_duration_get(Evas_Coord dx, Evas_Coord dy)
{
  double dist = 0.0, vel = 0.0, dur = 0.0;
  uint64_t x = abs(dx), y = abs(dy);
  dist = sqrt(x * x + y * y);
  vel = _elm_config->thumbscroll_friction_standard / _elm_config->thumbscroll_friction;
  dur = dist / vel;
  dur = (dur > _elm_config->thumbscroll_friction) ? _elm_config->thumbscroll_friction : dur;
  return dur;
}

static Eina_Bool
_scroll_manager_on_hold_animator_del(Efl_Ui_Scroll_Manager_Data *sd)
{
  if (sd->down.onhold_animator)
    {
      ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->down.onhold_animator, _efl_ui_scroll_manager_on_hold_animator, sd);
      if (sd->content_info.resized)
        _efl_ui_scroll_manager_wanted_region_set(sd->obj);
      return EINA_TRUE;
    }
  return EINA_FALSE;
}

static void
_scroll_manager_on_hold_animator_add(Efl_Ui_Scroll_Manager_Data *sd, double vx, double vy)
{
  sd->down.onhold_vx = vx;
  sd->down.onhold_vy = vy;
  if (!sd->down.onhold_animator)
    {
      sd->down.onhold_vxe = 0.0;
      sd->down.onhold_vye = 0.0;
      sd->down.onhold_tlast = 0.0;

      ELM_ANIMATOR_CONNECT(sd->event_rect, sd->down.onhold_animator, _efl_ui_scroll_manager_on_hold_animator, sd);
    }
}

static void
_scroll_manager_hold_animator_add(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord x, Evas_Coord y)
{
   sd->down.hold_x = x;
   sd->down.hold_y = y;
   ELM_ANIMATOR_CONNECT(sd->event_rect, sd->down.hold_animator, _efl_ui_scroll_manager_hold_animator, sd);
}

static Eina_Bool
_scroll_manager_hold_animator_del(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (sd->down.hold_animator || sd->down.hold_enterer)
     {
        ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->down.hold_animator, _efl_ui_scroll_manager_hold_animator, sd);
        ELM_SAFE_FREE(sd->down.hold_enterer, ecore_idle_enterer_del);
        return EINA_TRUE;
     }
   return EINA_FALSE;
}

static void
_scroll_manager_momentum_animator_add(Efl_Ui_Scroll_Manager_Data *sd, double vx, double vy)
{
#define FRICTION 5000
#define INVERSE_MASS 1
#define ACCEL (FRICTION * INVERSE_MASS)
   double dur = 0.0, durx = 0.0, dury = 0.0;
   signed char sdx = 0, sdy = 0;
   Evas_Coord dstx = 0, dsty = 0;

/*
   if (_scroll_manager_scrollto_animator_del(sd))
     {
        restore current veolocity
        add to vx/vy
     }
*/
   Eina_Position2D cur =  efl_ui_pan_position_get(sd->pan_obj);

   sdx = (vx > 0) - (vx < 0);
   sdy = (vy > 0) - (vy < 0);

   dstx = cur.x + ((sdx * vx * vx) / (double)(2 * ACCEL));
   dsty = cur.y + ((sdy * vy * vy) / (double)(2 * ACCEL));

   dur = sqrt((vx * vx) + (vy * vy)) / (double)ACCEL;
   durx = dur;
   dury = dur;

   if (_page_enabled(sd))
     {
        Page_Axis x = _page_axis_get(sd, EINA_TRUE);
        Page_Axis y = _page_axis_get(sd, EINA_FALSE);

        /* a flick lands on a page in the one animation, at the speed of any
         * other scroll to a place */
        if (_page_axis_snaps(sd, &x, EINA_TRUE))
          {
             dstx = _page_axis_flick(&x, cur.x, dstx, sdx);
             durx = _scroll_manager_animation_duration_get(dstx - cur.x, 0);
          }
        if (_page_axis_snaps(sd, &y, EINA_FALSE))
          {
             dsty = _page_axis_flick(&y, cur.y, dsty, sdy);
             dury = _scroll_manager_animation_duration_get(0, dsty - cur.y);
          }
     }

   _scroll_manager_scrollto_animator_add(sd, cur.x, cur.y, dstx, dsty,
                                         durx, dury, INTERP_DECEL);
}

static void
_efl_ui_scroll_manager_bounce_y_animator(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Evas_Coord ny = 0;
   Eina_Position2D cur = {0, 0};
   double t = 0.0, dt = 0.0, r = 0.0;

   t = ecore_loop_time_get();
   if (sd->bounce.y.start_t + sd->bounce.y.t01 >= t)
     {
        dt = sd->bounce.y.start_t + sd->bounce.y.t01 - t;
        r = 1.0 - (dt / sd->bounce.y.t01);
        r = _scroll_manager_decel_interp(NULL, r);
        ny = sd->bounce.y.p0 + (sd->bounce.y.p1 - sd->bounce.y.p0) * r;

        cur = efl_ui_scrollable_content_pos_get(sd->obj);
        efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(cur.x, ny));
     }
   else if (sd->bounce.y.start_t + sd->bounce.y.t01 + sd->bounce.y.t12 >= t)
     {
        dt = sd->bounce.y.start_t + sd->bounce.y.t01  + sd->bounce.y.t12 - t;
        r = 1.0 - (dt / sd->bounce.y.t12);
        r = _scroll_manager_decel_interp(NULL, r);
        ny = sd->bounce.y.p1 + (sd->bounce.y.p2 - sd->bounce.y.p1) * r;

        cur = efl_ui_scrollable_content_pos_get(sd->obj);
        efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(cur.x, ny));
     }
   else
     {
        cur = efl_ui_scrollable_content_pos_get(sd->obj);
        efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(cur.x, sd->bounce.y.p2));
        _scroll_manager_bounce_y_animator_del(sd);
        if ((!sd->scrollto.x.animator) &&
            (!sd->bounce.x.animator))
          _efl_ui_scroll_manager_anim_stop(sd);
     }
}

static void
_efl_ui_scroll_manager_bounce_x_animator(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Evas_Coord nx;
   Eina_Position2D cur = {0, 0};
   double t = 0.0, dt = 0.0, r = 0.0;

   t = ecore_loop_time_get();

   if (sd->bounce.x.start_t + sd->bounce.x.t01 >= t)
     {
        dt = sd->bounce.x.start_t + sd->bounce.x.t01 - t;
        r = 1.0 - (dt / sd->bounce.x.t01);
        r = _scroll_manager_decel_interp(NULL, r);
        nx = sd->bounce.x.p0 + (sd->bounce.x.p1 - sd->bounce.x.p0) * r;

        cur = efl_ui_scrollable_content_pos_get(sd->obj);
        efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(nx, cur.y));
     }
   else if (sd->bounce.x.start_t + sd->bounce.x.t01 + sd->bounce.x.t12 >= t)
     {
        dt = sd->bounce.x.start_t + sd->bounce.x.t01  + sd->bounce.x.t12 - t;
        r = 1.0 - (dt / sd->bounce.x.t12);
        r = _scroll_manager_decel_interp(NULL, r);
        nx = sd->bounce.x.p1 + (sd->bounce.x.p2 - sd->bounce.x.p1) * r;

        cur = efl_ui_scrollable_content_pos_get(sd->obj);
        efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(nx, cur.y));
     }
   else
     {
        cur = efl_ui_scrollable_content_pos_get(sd->obj);
        efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(sd->bounce.x.p2, cur.y));
        _scroll_manager_bounce_x_animator_del(sd);
        if ((!sd->scrollto.y.animator) &&
            (!sd->bounce.y.animator))
          _efl_ui_scroll_manager_anim_stop(sd);
     }
}

static void _scroll_manager_bounce_x_animator_add(Efl_Ui_Scroll_Manager_Data *sd, double vx)
{
   static const double spring_k = 1000;
   static const double mass = 1;
   char sign = (vx > 0) - (vx < 0);
   Eina_Position2D min = {0, 0}, max = {0, 0}, cur = {0, 0};

   _scroll_manager_bounce_x_animator_del(sd);

   cur = efl_ui_pan_position_get(sd->pan_obj);
   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);

   double max_x = sqrt((mass * vx * vx) / spring_k);
   sd->bounce.x.start_t = ecore_loop_time_get();
   sd->bounce.x.vel = vx;
   sd->bounce.x.p0 = cur.x;
   if (fabs(vx) > 0.0)
    sd->bounce.x.t01 = 0.2;
   else
    sd->bounce.x.t01 = 0.0;
   sd->bounce.x.p1 = cur.x + sign * max_x;;
   sd->bounce.x.t12 = 0.2;
   if ( cur.x < min.x )
   {
      sd->bounce.x.p2 = min.x;
   }
   else if ( cur.x > max.x)
   {
      sd->bounce.x.p2 = max.x;
   }

   if ((!sd->bounce.y.animator) &&
       (!sd->scrollto.y.animator))
     _efl_ui_scroll_manager_anim_start(sd);
   ELM_ANIMATOR_CONNECT(sd->event_rect, sd->bounce.x.animator, _efl_ui_scroll_manager_bounce_x_animator, sd);
}

static Eina_Bool _scroll_manager_bounce_x_animator_del(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (sd->bounce.x.animator)
     {
        ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->bounce.x.animator, _efl_ui_scroll_manager_bounce_x_animator, sd);
        return EINA_TRUE;
     }
   return EINA_FALSE;
}

static void _scroll_manager_bounce_y_animator_add(Efl_Ui_Scroll_Manager_Data *sd, double vy)
{
   static const double spring_k = 1000;
   static const double mass = 1;
   char sign = (vy > 0) - (vy < 0);
   Eina_Position2D min = {0, 0}, max = {0, 0}, cur = {0, 0};

   _scroll_manager_bounce_y_animator_del(sd);

   cur = efl_ui_pan_position_get(sd->pan_obj);
   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);

   double max_y = sqrt((mass * vy * vy) / spring_k);
   sd->bounce.y.start_t = ecore_loop_time_get();
   sd->bounce.y.vel = vy;
   sd->bounce.y.p0 = cur.y;
   if (fabs(vy) > 0.0)
    sd->bounce.y.t01 = 0.2;
   else
    sd->bounce.y.t01 = 0.0;

   sd->bounce.y.p1 = cur.y + sign * max_y;
   sd->bounce.y.t12 = 0.2;
   if ( cur.y < min.y )
   {
      sd->bounce.y.p2 = min.y;
   }
   else if ( cur.y > max.y)
   {
      sd->bounce.y.p2 = max.y;
   }

   if ((!sd->bounce.x.animator) &&
       (!sd->scrollto.x.animator))
     _efl_ui_scroll_manager_anim_start(sd);
   ELM_ANIMATOR_CONNECT(sd->event_rect, sd->bounce.y.animator, _efl_ui_scroll_manager_bounce_y_animator, sd);
}

static Eina_Bool _scroll_manager_bounce_y_animator_del(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (sd->bounce.y.animator)
     {
        ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->bounce.y.animator, _efl_ui_scroll_manager_bounce_y_animator, sd);
        return EINA_TRUE;
     }
   return EINA_FALSE;
}

static void
_scroll_manager_scrollto_x_animator_add(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord sx, Evas_Coord ex, double t, InterpType interp)
{
   sd->scrollto.x.start_t = ecore_loop_time_get();
   sd->scrollto.x.dur = t;

   sd->scrollto.x.start = sx;
   sd->scrollto.x.end = ex;

   sd->scrollto.x.interp = _scroll_manager_interp_get(interp);
    if (!sd->scrollto.x.animator)
      {
         ELM_ANIMATOR_CONNECT(sd->event_rect, sd->scrollto.x.animator, _efl_ui_scroll_manager_scroll_to_x_animator, sd);
         if (!sd->scrollto.y.animator) _efl_ui_scroll_manager_anim_start(sd);
      }
}

static Eina_Bool
_scroll_manager_scrollto_x_animator_del(Efl_Ui_Scroll_Manager_Data *sd)
{
 if (sd->scrollto.x.animator)
     {
        ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->scrollto.x.animator, _efl_ui_scroll_manager_scroll_to_x_animator, sd);
        return EINA_TRUE;
     }
     return EINA_FALSE;
}

static void
_scroll_manager_scrollto_y_animator_add(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord sy, Evas_Coord ey, double t, InterpType interp)
{
   sd->scrollto.y.start_t = ecore_loop_time_get();
   sd->scrollto.y.dur = t;

   sd->scrollto.y.start = sy;
   sd->scrollto.y.end = ey;

   sd->scrollto.y.interp = _scroll_manager_interp_get(interp);
    if (!sd->scrollto.y.animator)
      {
         ELM_ANIMATOR_CONNECT(sd->event_rect, sd->scrollto.y.animator, _efl_ui_scroll_manager_scroll_to_y_animator, sd);
         if (!sd->scrollto.x.animator) _efl_ui_scroll_manager_anim_start(sd);
      }
}

static Eina_Bool
_scroll_manager_scrollto_y_animator_del(Efl_Ui_Scroll_Manager_Data *sd)
{
 if (sd->scrollto.y.animator)
     {
        ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->scrollto.y.animator, _efl_ui_scroll_manager_scroll_to_y_animator, sd);
        return EINA_TRUE;
     }
     return EINA_FALSE;
}

static void
_scroll_manager_scrollto_animator_add(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord sx, Evas_Coord sy, Evas_Coord x, Evas_Coord y, double tx, double ty, InterpType interp)
{
   if (!sd->pan_obj || sd->freeze)
     {
        _scroll_manager_scrollto_animator_del(sd);
        return;
     }
   if (_page_enabled(sd))
     {
        sd->page_heading = _page_at(sd, EINA_POSITION2D(x, y));
        sd->page_heading_set = EINA_TRUE;
     }
   _scroll_manager_scrollto_x_animator_add(sd, sx, x, tx, interp);
   _scroll_manager_scrollto_y_animator_add(sd, sy, y, ty, interp);
}

static Eina_Bool
_scroll_manager_scrollto_animator_del(Efl_Ui_Scroll_Manager_Data *sd)
{
 if ((sd->scrollto.x.animator) || (sd->scrollto.y.animator))
     {
        ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->scrollto.x.animator, _efl_ui_scroll_manager_scroll_to_x_animator, sd);
        ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->scrollto.y.animator, _efl_ui_scroll_manager_scroll_to_y_animator, sd);
        return EINA_TRUE;
     }
     return EINA_FALSE;
}

static void
_scroll_manager_scrollto(Efl_Ui_Scroll_Manager_Data *sd, Evas_Coord x, Evas_Coord y)
{
   double dur = 0.0;
   Eina_Position2D cur = efl_ui_scrollable_content_pos_get(sd->obj);
   dur = _scroll_manager_animation_duration_get(x - cur.x, y - cur.y);
   _scroll_manager_scrollto_animator_add(sd, cur.x, cur.y, x, y, dur, dur, INTERP_LINEAR);
}

static void
_efl_ui_scroll_manager_post_event_move_on_hold_eval(Efl_Ui_Scroll_Manager_Data *sd, Evas_Event_Mouse_Move *ev)
{
   Evas_Coord x = 0, y = 0;
   double vx = 0.0, vy = 0.0;
   char sx = 0, sy = 0;

   Eina_Rect r = efl_ui_scrollable_viewport_geometry_get(sd->obj);

   x = (r.x - ev->cur.canvas.x) > 0 ? (r.x - ev->cur.canvas.x) : 0;
   y = (r.y - ev->cur.canvas.y) > 0 ? (r.y - ev->cur.canvas.y) : 0;
   x = (ev->cur.canvas.x - (r.x + r.w)) > 0 ? (ev->cur.canvas.x - (r.x + r.w)) : x;
   y = (ev->cur.canvas.y - (r.y + r.h)) > 0 ? (ev->cur.canvas.y - (r.y + r.h)) : y;
   sx = r.x - ev->cur.canvas.x > 0 ? -1 : 1;
   sy = r.y - ev->cur.canvas.y > 0 ? -1 : 1;

   if (x > _elm_config->thumbscroll_hold_threshold)
     {
        vx = 1.0;
        if (_elm_config->thumbscroll_hold_threshold > 0.0)
          vx = (double)(x - _elm_config->thumbscroll_hold_threshold) /
               _elm_config->thumbscroll_hold_threshold;
     }

   if (y > _elm_config->thumbscroll_hold_threshold)
     {
        vy = 1.0;
        if (_elm_config->thumbscroll_hold_threshold > 0.0)
          vy = (double)(y - _elm_config->thumbscroll_hold_threshold) /
               _elm_config->thumbscroll_hold_threshold;
     }

   if (EINA_DBL_NONZERO(vx) || EINA_DBL_NONZERO(vy)) _scroll_manager_on_hold_animator_add(sd, vx*sx, vy*sy);
   else _scroll_manager_on_hold_animator_del(sd);
}


static Eina_Bool
_efl_ui_scroll_manager_post_event_move_direction_restrict_eval(Efl_Ui_Scroll_Manager_Data *sd, Evas_Event_Mouse_Move *ev EINA_UNUSED,
                                                                Evas_Coord dx, Evas_Coord dy)
{
   if (sd->down.dragged) return EINA_FALSE;

   sd->down.hdir = -1;
   sd->down.vdir = -1;

   if (dx > 0) sd->down.hdir = LEFT;
   else if (dx < 0)
      sd->down.hdir = RIGHT;
   if (dy > 0) sd->down.vdir = UP;
   else if (dy < 0)
      sd->down.vdir = DOWN;

   if (!(sd->block & EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL))
     sd->down.dir_x = EINA_TRUE;

   if (!(sd->block & EFL_UI_LAYOUT_ORIENTATION_VERTICAL))
     sd->down.dir_y = EINA_TRUE;

   return EINA_TRUE;
}

static Eina_Bool
_efl_ui_scroll_manager_post_event_move_hold_eval(Efl_Ui_Scroll_Manager_Data *sd, Evas_Event_Mouse_Move *ev,
                                                 Evas_Coord dx, Evas_Coord dy)
{
  if (!sd->down.dragged)
    {
       if(((dx * dx) + (dy * dy)) >
          (_elm_config->thumbscroll_threshold * _elm_config->thumbscroll_threshold))
         {
            if (_elm_config->scroll_smooth_start_enable)
              {
                 sd->down.x = ev->cur.canvas.x;
                 sd->down.y = ev->cur.canvas.y;
                 sd->down.dragged_began_timestamp = ev->timestamp / 1000.0;
              }
            // TODO 다른조건들도 can_scroll 안쪽으로 넣는다?
            if ((((_efl_ui_scroll_manager_can_scroll(sd, sd->down.hdir) || sd->bounce_horiz) && sd->down.dir_x) ||
                ((_efl_ui_scroll_manager_can_scroll(sd, sd->down.vdir) || sd->bounce_vert) && sd->down.dir_y)))
              {
                 _efl_ui_scroll_manager_drag_start(sd);
                 sd->down.dragged = EINA_TRUE;
                 ev->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
              }
            else if (!sd->down.dragged)
              return EINA_FALSE;
         }
      return EINA_TRUE;
    }

    if (sd->down.want_reset)
      {
         sd->down.x = ev->cur.canvas.x;
         sd->down.y = ev->cur.canvas.y;
         sd->down.want_reset = EINA_FALSE;
      }

    if (sd->down.dir_x) dx = sd->down.sx - (ev->cur.canvas.x - sd->down.x);
    else dx = sd->down.sx;
    if (sd->down.dir_y) dy = sd->down.sy - (ev->cur.canvas.y - sd->down.y);
    else dy = sd->down.sy;

    _efl_ui_scroll_manager_bounce_weight_apply(sd, &dx, &dy);
    _scroll_manager_hold_animator_add(sd, dx, dy);

    return EINA_TRUE;
}


static Eina_Bool
_efl_ui_scroll_manager_post_event_move(void *data,
                            Evas *e EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Evas_Event_Mouse_Move *ev = sd->event_info;
   sd->event_info = NULL;
   Evas_Coord dx, dy;

   dx = ev->cur.canvas.x - sd->down.x;
   dy = ev->cur.canvas.y - sd->down.y;

   _efl_ui_scroll_manager_post_event_move_direction_restrict_eval(sd, ev, dx, dy);

   if (!sd->freeze)
     {
        if (!sd->hold)
          {
             if (!_efl_ui_scroll_manager_post_event_move_hold_eval(sd, ev, dx, dy))
               return EINA_TRUE;
          }
        else
          {
             _efl_ui_scroll_manager_post_event_move_on_hold_eval(sd, ev);
          }
     }

   return EINA_FALSE;
}

static void
_efl_ui_scroll_manager_down_coord_eval(Efl_Ui_Scroll_Manager_Data *sd,
                            Evas_Coord *x,
                            Evas_Coord *y)
{
   if (!sd->pan_obj) return;

   if (sd->down.dir_x) *x = sd->down.sx - (*x - sd->down.x);
   else *x = sd->down.sx;
   if (sd->down.dir_y) *y = sd->down.sy - (*y - sd->down.y);
   else *y = sd->down.sy;

   _efl_ui_scroll_manager_bounce_weight_apply(sd, x, y);
}

static Eina_Bool
_efl_ui_scroll_manager_hold_enterer(void *data)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Evas_Coord fx = 0, fy = 0;

   sd->down.hold_enterer = NULL;
   fx = sd->down.hold_x;
   fy = sd->down.hold_y;

   if ((_elm_config->scroll_smooth_amount > 0.0) &&
       (_elm_config->scroll_smooth_time_window > 0.0))
     {
        int i, count = 0;
        Evas_Coord basex = 0, basey = 0, x, y;
        double dt, tdiff, tnow, twin, ttot;
        double xx, yy, tot;
        struct
          {
             Evas_Coord x, y;
             double t;
          } pos[100];

        tdiff = sd->down.est_timestamp_diff;
        tnow = ecore_loop_time_get();
        twin = _elm_config->scroll_smooth_time_window;
        for (i = 0; i < 60; i++)
          {
             if ((sd->down.history[i].timestamp - tdiff) > tnow)
               continue;
             if ((sd->down.history[i].timestamp >
                 sd->down.dragged_began_timestamp) || (count == 0))
               {
                  x = sd->down.history[i].x;
                  y = sd->down.history[i].y;
                  _efl_ui_scroll_manager_down_coord_eval(sd, &x, &y);
                  if (count == 0)
                    {
                       basex = x;
                       basey = y;
                    }
                  dt = (tnow + tdiff) - sd->down.history[i].timestamp;
                  if ((dt > twin) && (count > 0)) break;
                  if ((dt > 0.0) && (count == 0))
                    {
                       pos[count].x = x - basex;
                       pos[count].y = y - basey;
                       pos[count].t = 0.0;
                       count++;
                    }
                  pos[count].x = x - basex;
                  pos[count].y = y - basey;
                  pos[count].t = dt;
                  count++;
               }
          }
        if (count > 0)
          {
             xx = 0.0;
             yy = 0.0;
             tot = 0.0;
             ttot = pos[count - 1].t;
             for (i = 0; i < count; i++)
               {
                  double wt;

                  if (ttot > 0.0)
                    {
                       if (i < (count - 1))
                         wt = (ttot - pos[i].t) * (pos[i + 1].t - pos[i].t);
                       else
                         wt = 0.0;
                    }
                  else wt = 1.0;

                  xx += ((double)(pos[i].x)) * wt;
                  yy += ((double)(pos[i].y)) * wt;
                  tot += wt;
               }
             if (tot > 0.0)
               {
                  xx = basex + (xx / tot);
                  yy = basey + (yy / tot);
                  fx =
                    (_elm_config->scroll_smooth_amount * xx) +
                    ((1.0 - _elm_config->scroll_smooth_amount) * fx);
                  fy =
                    (_elm_config->scroll_smooth_amount * yy) +
                    ((1.0 - _elm_config->scroll_smooth_amount) * fy);
               }
          }
     }

   Eina_Position2D cur = efl_ui_scrollable_content_pos_get(sd->obj);
   if (sd->down.dir_x)
     cur.x = fx;
   if (sd->down.dir_y)
     cur.y = fy;

   efl_ui_scrollable_content_pos_set(sd->obj, cur);

   return EINA_FALSE;
}

static void
_efl_ui_scroll_manager_hold_animator(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;

   ecore_idle_enterer_del(sd->down.hold_enterer);
   sd->down.hold_enterer =
     ecore_idle_enterer_before_add(_efl_ui_scroll_manager_hold_enterer, sd);
}

static void
_efl_ui_scroll_manager_on_hold_animator(void *data, const Efl_Event *event EINA_UNUSED)
{
   double t, td;
   double vx, vy;
   Evas_Coord x, y;
   Eina_Position2D cur = {0, 0};
   Efl_Ui_Scroll_Manager_Data *sd;

   sd = data;
   t = ecore_loop_time_get();
   if (sd->down.onhold_tlast > 0.0)
     {
        td = t - sd->down.onhold_tlast;
        vx = sd->down.onhold_vx * td *
          (double)_elm_config->thumbscroll_hold_threshold * 2.0;
        vy = sd->down.onhold_vy * td *
          (double)_elm_config->thumbscroll_hold_threshold * 2.0;
        cur = efl_ui_scrollable_content_pos_get(sd->obj);
        x = cur.x;
        y = cur.y;

        if (sd->down.dir_x)
          {
             sd->down.onhold_vxe += vx;
             x = cur.x + (int)sd->down.onhold_vxe;
             sd->down.onhold_vxe -= (int)sd->down.onhold_vxe;
          }

        if (sd->down.dir_y)
          {
             sd->down.onhold_vye += vy;
             y = cur.y + (int)sd->down.onhold_vye;
             sd->down.onhold_vye -= (int)sd->down.onhold_vye;
          }

        efl_ui_scrollable_content_pos_set(sd->obj, EINA_POSITION2D(x, y));
     }
   sd->down.onhold_tlast = t;
}

static void
_efl_ui_scroll_manager_mouse_move_event_cb(void *data,
                                Evas *e,
                                Evas_Object *obj EINA_UNUSED,
                                void *event_info)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Evas_Event_Mouse_Move *ev;
   Eina_Position2D cur = {0, 0};

   if (!sd->pan_obj) return;
   if (!_scroll_manager_thumb_scrollable_get(sd)) return;
   if (!sd->down.now) return;

   ev = event_info;

   if ((!sd->hold) && (!sd->freeze))
     {
        if (_scroll_manager_animating_get(sd))
          {
            if (!_scroll_manager_animators_drop(sd->obj)) return;
            cur = efl_ui_pan_position_get(sd->pan_obj);
            sd->down.sx = cur.x;
            sd->down.sy = cur.y;
            sd->down.x = sd->down.history[0].x;
            sd->down.y = sd->down.history[0].y;
          }
   }

#ifdef SCROLLDBG
   DBG("::: %i %i\n", ev->cur.canvas.x, ev->cur.canvas.y);
#endif
   memmove(&(sd->down.history[1]), &(sd->down.history[0]),
           sizeof(sd->down.history[0]) * (60 - 1));
   sd->down.history[0].timestamp = ev->timestamp / 1000.0;
   sd->down.history[0].x = ev->cur.canvas.x;
   sd->down.history[0].y = ev->cur.canvas.y;
   sd->event_info = event_info;

   if (!(ev->event_flags & EVAS_EVENT_FLAG_ON_HOLD))
     evas_post_event_callback_push(e, _efl_ui_scroll_manager_post_event_move, sd);

   if (sd->down.dragged)
     ev->event_flags |= EVAS_EVENT_FLAG_ON_HOLD;
}

static void
_scroll_event_object_attach(Evas_Object *obj)
{
   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(obj, sd);

   evas_object_event_callback_add
     (sd->event_rect, EVAS_CALLBACK_MOUSE_WHEEL, _efl_ui_scroll_manager_wheel_event_cb,
     sd);
   evas_object_event_callback_add
     (sd->event_rect, EVAS_CALLBACK_MOUSE_DOWN,
     _efl_ui_scroll_manager_mouse_down_event_cb, sd);
   evas_object_event_callback_add
     (sd->event_rect, EVAS_CALLBACK_MOUSE_UP,
     _efl_ui_scroll_manager_mouse_up_event_cb, sd);
   evas_object_event_callback_add
     (sd->event_rect, EVAS_CALLBACK_MOUSE_MOVE,
     _efl_ui_scroll_manager_mouse_move_event_cb, sd);
}

static void _efl_ui_scroll_manager_pan_content_changed_cb(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_pan_viewport_changed_cb(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_pan_geometry_moved_cb(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_pan_position_changed_cb(void *data, const Efl_Event *event);
static void _efl_ui_scroll_manager_pan_content_size_changed_cb(void *data, const Efl_Event *event);

static void
_efl_ui_scroll_manager_content_resized(Efl_Ui_Scroll_Manager_Data *sd, Eina_Size2D content)
{
   sd->content_info.w = content.w;
   sd->content_info.h = content.h;

   sd->content_info.resized = EINA_TRUE;
   efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_SIZE_CHANGED, NULL);
   efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_POS_CHANGED, NULL);
   efl_ui_scroll_manager_bar_visibility_update(sd->obj);
   _page_resize_request(sd, EINA_FALSE);
   _efl_ui_scroll_manager_wanted_region_set(sd->obj);
   if (!sd->scrolling) _page_sync(sd);
}

static void
_efl_ui_scroll_manager_pan_content_size_changed_cb(void *data, const Efl_Event *event)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;
   Eina_Size2D *content = event->info;

   _efl_ui_scroll_manager_content_resized(sd, *content);
}

static void
_efl_ui_scroll_manager_pan_content_changed(Efl_Ui_Scroll_Manager_Data *sd)
{
   Eina_Size2D sz = {0, 0};

   if (sd->pan_obj) sz = efl_ui_pan_content_size_get(sd->pan_obj);
   _efl_ui_scroll_manager_content_resized(sd, sz);
}

static void
_efl_ui_scroll_manager_pan_content_changed_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   _efl_ui_scroll_manager_pan_content_changed(data);
}

static void
_efl_ui_scroll_manager_pan_viewport_update(Efl_Ui_Scroll_Manager_Data *sd)
{
   efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_SIZE_CHANGED, NULL);
   efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_POS_CHANGED, NULL);
   efl_ui_scroll_manager_bar_visibility_update(sd->obj);
}

static void
_efl_ui_scroll_manager_pan_viewport_changed_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;

   if (!sd->pan_obj) return;

   _efl_ui_scroll_manager_pan_viewport_update(sd);
   _page_resize_request(sd, EINA_TRUE);
   _efl_ui_scroll_manager_wanted_region_set(sd->obj);
   if (!sd->scrolling) _page_sync(sd);
}

/* Moving the viewport on the screen changes none of the sizes the pages are
 * measured against. */
static void
_efl_ui_scroll_manager_pan_geometry_moved_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;

   if (!sd->pan_obj) return;

   _efl_ui_scroll_manager_pan_viewport_update(sd);
   _efl_ui_scroll_manager_wanted_region_set(sd->obj);
}

static void
_efl_ui_scroll_manager_pan_position_changed_cb(void *data, const Efl_Event *event EINA_UNUSED)
{
   Efl_Ui_Scroll_Manager_Data *sd = data;

   if (!sd->pan_obj) return;

   efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_POS_CHANGED, NULL);
   efl_ui_scroll_manager_bar_visibility_update(sd->obj);
}

static void
_efl_ui_scroll_manager_pan_resized_cb(void *data,
                                      Evas *e EINA_UNUSED,
                                      Evas_Object *obj EINA_UNUSED,
                                      void *event_info EINA_UNUSED)
{
   Eo *manager = data;
   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(manager, sd);

   efl_gfx_entity_size_set(sd->event_rect, efl_gfx_entity_size_get(obj));
}

static void
_efl_ui_scroll_manager_pan_moved_cb(void *data,
                                      Evas *e EINA_UNUSED,
                                      Evas_Object *obj EINA_UNUSED,
                                      void *event_info EINA_UNUSED)
{
   Eo *manager = data;
   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(manager, sd);

   efl_gfx_entity_position_set(sd->event_rect, efl_gfx_entity_position_get(obj));
}

static void
_efl_ui_scroll_manager_scrollbar_h_visibility_apply(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (sd->hbar_visible)
     {
        Efl_Ui_Layout_Orientation type = EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL;
        efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_SHOW, &type);
     }
   else
     {
        Efl_Ui_Layout_Orientation type = EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL;
        efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_HIDE, &type);
     }
}

static void
_efl_ui_scroll_manager_scrollbar_v_visibility_apply(Efl_Ui_Scroll_Manager_Data *sd)
{
   if (sd->vbar_visible)
     {
        Efl_Ui_Layout_Orientation type = EFL_UI_LAYOUT_ORIENTATION_VERTICAL;
        efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_SHOW, &type);
     }
   else
     {
        Efl_Ui_Layout_Orientation type = EFL_UI_LAYOUT_ORIENTATION_VERTICAL;
        efl_event_callback_call(sd->parent, EFL_UI_SCROLLBAR_EVENT_BAR_HIDE, &type);
     }
}

static void
_efl_ui_scrollbar_h_visibility_adjust(Eo *obj)
{
   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(obj, sd);
   int scroll_h_vis_change = 0;
   Evas_Coord w;

   w = sd->content_info.w;
   Eina_Rect view = efl_ui_scrollable_viewport_geometry_get(sd->obj);

   switch (sd->hbar_mode)
     {
      case EFL_UI_SCROLLBAR_MODE_AUTO:
         if (sd->hbar_visible)
           {
              if (w <= view.w)
                {
                   scroll_h_vis_change = 1;
                   sd->hbar_visible = EINA_FALSE;
                }
           }
         else
           {
              if (w > view.w)
                {
                   scroll_h_vis_change = 1;
                   sd->hbar_visible = EINA_TRUE;
                }
           }
         break;
      case EFL_UI_SCROLLBAR_MODE_ON:
         if (!sd->hbar_visible)
           {
              scroll_h_vis_change = 1;
              sd->hbar_visible = EINA_TRUE;
           }
         break;
      case EFL_UI_SCROLLBAR_MODE_OFF:
         if (sd->hbar_visible)
           {
              scroll_h_vis_change = 1;
              sd->hbar_visible = EINA_FALSE;
           }
         break;
      default:
         break;
     }

   if (scroll_h_vis_change) _efl_ui_scroll_manager_scrollbar_h_visibility_apply(sd);
}

static void
_efl_ui_scrollbar_v_visibility_adjust(Eo *obj)
{
   EFL_UI_SCROLL_MANAGER_DATA_GET_OR_RETURN(obj, sd);
   int scroll_v_vis_change = 0;
   Evas_Coord h;

   h = sd->content_info.h;
   Eina_Rect view = efl_ui_scrollable_viewport_geometry_get(sd->obj);

   switch (sd->vbar_mode)
     {
      case EFL_UI_SCROLLBAR_MODE_AUTO:
         if (sd->vbar_visible)
           {
              if (h <= view.h)
                {
                   scroll_v_vis_change = 1;
                   sd->vbar_visible = EINA_FALSE;
                }
           }
         else
           {
              if (h > view.h)
                {
                   scroll_v_vis_change = 1;
                   sd->vbar_visible = EINA_TRUE;
                }
           }
         break;
      case EFL_UI_SCROLLBAR_MODE_ON:
         if (!sd->vbar_visible)
           {
              scroll_v_vis_change = 1;
              sd->vbar_visible = EINA_TRUE;
           }
         break;
      case EFL_UI_SCROLLBAR_MODE_OFF:
         if (sd->vbar_visible)
           {
              scroll_v_vis_change = 1;
              sd->vbar_visible = EINA_FALSE;
           }
         break;
      default:
         break;
     }
   if (scroll_v_vis_change) _efl_ui_scroll_manager_scrollbar_v_visibility_apply(sd);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollbar_bar_visibility_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool *hbar, Eina_Bool *vbar)
{
   if (hbar) *hbar = sd->hbar_visible;
   if (vbar) *vbar = sd->vbar_visible;
}

EOLIAN static void
_efl_ui_scroll_manager_bar_visibility_update(Eo *obj, Efl_Ui_Scroll_Manager_Data *sd EINA_UNUSED)
{
   _efl_ui_scrollbar_h_visibility_adjust(obj);
   _efl_ui_scrollbar_v_visibility_adjust(obj);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollbar_bar_position_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, double posx, double posy)
{
   Evas_Coord x, y;
   Eina_Position2D min = {0, 0}, max = {0, 0};

   if (sd->down.dragged || _scroll_manager_animating_get(sd)) return;

   max = efl_ui_pan_position_max_get(sd->pan_obj);
   min = efl_ui_pan_position_min_get(sd->pan_obj);
   x = _round(posx * (double)max.x + min.x, 1);
   y = _round(posy * (double)max.y + min.y, 1);
   /* the theme echoes its drag back from the layout, whatever moved it */
   _content_pos_apply(sd, EINA_POSITION2D(x, y));
   _efl_ui_scroll_manager_wanted_coordinates_update(sd, x, y);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollbar_bar_position_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, double *posx, double *posy)
{
   if (!sd->pan_obj) return;

   double vx = 0, vy = 0;
   Eina_Position2D min = {0, 0}, max = {0, 0}, cur = {0, 0};

   min = efl_ui_pan_position_min_get(sd->pan_obj);
   max = efl_ui_pan_position_max_get(sd->pan_obj);
   cur = efl_ui_pan_position_get(sd->pan_obj);

   if (max.x > 0) vx = (double)(cur.x - min.x) / (double)max.x;
   else vx = 0.0;

   if (vx < 0.0) vx = 0.0;
   else if (vx > 1.0)
     vx = 1.0;

   if (posx) *posx = vx;

   if (max.y > 0) vy = (double)(cur.y - min.y) / (double)max.y;
   else vy = 0.0;

   if (vy < 0.0) vy = 0.0;
   else if (vy > 1.0)
     vy = 1.0;

   if (posy) *posy = vy;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollbar_bar_size_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, double *width, double *height)
{
   if (!sd->pan_obj) return;

   Evas_Coord w = 0, h = 0, vw = 0, vh = 0;
   double size = 0.0;

   Eina_Rect r = efl_ui_scrollable_viewport_geometry_get(sd->obj);
   vw = r.w;
   vh = r.h;

   w = sd->content_info.w;
   if (w < 1) w = 1;
   size = (double)vw / (double)w;
   if (size > 1.0) size = 1.0;

   if (width) *width = size;

   h = sd->content_info.h;
   if (h < 1) h = 1;
   size = (double)vh / (double)h;
   if (size > 1.0) size = 1.0;

   if (height) *height = size;
}

EOLIAN static void
_efl_ui_scroll_manager_pan_set(Eo *obj, Efl_Ui_Scroll_Manager_Data *sd, Eo *pan)
{
   if (sd->pan_obj == pan) return;

   if (sd->pan_obj)
     {
        efl_event_callback_del
           (sd->pan_obj, EFL_CONTENT_EVENT_CONTENT_CHANGED, _efl_ui_scroll_manager_pan_content_changed_cb, sd);
        efl_event_callback_del
           (sd->pan_obj, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, _efl_ui_scroll_manager_pan_viewport_changed_cb, sd);
        efl_event_callback_del
           (sd->pan_obj, EFL_GFX_ENTITY_EVENT_POSITION_CHANGED, _efl_ui_scroll_manager_pan_geometry_moved_cb, sd);
        efl_event_callback_del
           (sd->pan_obj, EFL_UI_PAN_EVENT_PAN_CONTENT_POSITION_CHANGED, _efl_ui_scroll_manager_pan_position_changed_cb, sd);
        efl_event_callback_del
           (sd->pan_obj, EFL_UI_PAN_EVENT_PAN_CONTENT_SIZE_CHANGED, _efl_ui_scroll_manager_pan_content_size_changed_cb, sd);
     }

   sd->pan_obj = pan;
   _efl_ui_scroll_manager_pan_content_changed(sd);
   if (!pan)
     return;

   efl_event_callback_add
     (sd->pan_obj, EFL_CONTENT_EVENT_CONTENT_CHANGED, _efl_ui_scroll_manager_pan_content_changed_cb, sd);
   efl_event_callback_add
     (sd->pan_obj, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, _efl_ui_scroll_manager_pan_viewport_changed_cb, sd);
   efl_event_callback_add
     (sd->pan_obj, EFL_GFX_ENTITY_EVENT_POSITION_CHANGED, _efl_ui_scroll_manager_pan_geometry_moved_cb, sd);
   efl_event_callback_add
     (sd->pan_obj, EFL_UI_PAN_EVENT_PAN_CONTENT_POSITION_CHANGED, _efl_ui_scroll_manager_pan_position_changed_cb, sd);
   efl_event_callback_add
     (sd->pan_obj, EFL_UI_PAN_EVENT_PAN_CONTENT_SIZE_CHANGED, _efl_ui_scroll_manager_pan_content_size_changed_cb, sd);
   evas_object_event_callback_add(sd->pan_obj, EVAS_CALLBACK_RESIZE,
                                       _efl_ui_scroll_manager_pan_resized_cb, obj);
   evas_object_event_callback_add(sd->pan_obj, EVAS_CALLBACK_MOVE,
                                       _efl_ui_scroll_manager_pan_moved_cb, obj);
}

EOLIAN static Eina_Bool
_efl_ui_scroll_manager_efl_ui_scrollable_scroll_hold_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd)
{
   return sd->hold;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_scroll_hold_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool hold)
{
   sd->hold = hold;
}

EOLIAN static Eina_Bool
_efl_ui_scroll_manager_efl_ui_scrollable_scroll_freeze_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd)
{
   return sd->freeze;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_scroll_freeze_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool freeze)
{
   sd->freeze = freeze;
   if (sd->freeze)
     {
        _scroll_manager_on_hold_animator_del(sd);
     }
   else
     _efl_ui_scroll_manager_bounce_eval(sd);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_bounce_enabled_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool horiz, Eina_Bool vert)
{
   sd->bounce_horiz = !!horiz;
   sd->bounce_vert = !!vert;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_bounce_enabled_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool *horiz, Eina_Bool *vert)
{
   if (horiz) *horiz = sd->bounce_horiz;
   if (vert) *vert = sd->bounce_vert;
}

/* Scrolls to a region, to the nearest page where an axis snaps. The scroll that
 * an interrupted animation was is over where this leaves the content, and
 * reports the page it comes to rest on. EINA_FALSE says that a handler of
 * what that reports deleted the scroller, and nothing of the manager may be
 * touched after that.
 */
static Eina_Bool
_scroll_region(Efl_Ui_Scroll_Manager_Data *sd, Eina_Rect rect, Eina_Bool animation)
{
   Eina_Position2D before = sd->current_page;
   Eina_Position2D cur = sd->pan_obj ? efl_ui_pan_position_get(sd->pan_obj)
                                     : EINA_POSITION2D(0, 0);
   Eina_Position2D reach = cur, pos;
   Evas_Coord x = rect.x, y = rect.y;

   sd->page_wanted_set = EINA_FALSE;
   if (!_scroll_manager_animators_drop(sd->obj)) return EINA_FALSE;

   if (_efl_ui_scroll_manager_content_region_show_internal(sd->obj, &x, &y, rect.w, rect.h))
     reach = EINA_POSITION2D(x, y);
   pos = _page_snap(sd, reach);

   if (sd->scrolling && _page_enabled(sd))
     {
        /* a resize that waited for the slide just dropped keeps this page */
        sd->page_heading = _page_at(sd, pos);
        sd->page_heading_set = EINA_TRUE;
     }

   if (animation)
     {
        /* it heads for the page it will rest on, in one animation */
        if ((pos.x != cur.x) || (pos.y != cur.y))
          _scroll_manager_scrollto(sd, pos.x, pos.y);
        if (sd->scrolling && !sd->down.now && !_scroll_manager_animating_get(sd))
          return _efl_ui_scroll_manager_scroll_stop(sd);

        return EINA_TRUE;
     }

   if ((pos.x != reach.x) || (pos.y != reach.y))
     {
        /* the page it settles on is what is wanted, not what was asked for */
        rect.x = pos.x;
        rect.y = pos.y;
     }
   sd->wx = (sd->is_mirrored ? _efl_ui_scroll_manager_x_mirrored_get(sd->obj, rect.x) : rect.x);
   sd->wy = rect.y;
   sd->ww = rect.w;
   sd->wh = rect.h;
   /* the jump is where the content is from now on: it uses up a resize that
    * waited, unless a finger is down, whose end is what decides */
   if (!sd->down.now)
     {
        sd->page_resize_pending = EINA_FALSE;
        sd->page_resize_viewport = EINA_FALSE;
     }
   if ((pos.x != cur.x) || (pos.y != cur.y))
     {
        _content_pos_apply(sd, pos);
        sd->down.sx = pos.x;
        sd->down.sy = pos.y;
        sd->down.x = sd->down.history[0].x;
        sd->down.y = sd->down.history[0].y;
     }

   if (sd->scrolling && !sd->down.now)
     return _efl_ui_scroll_manager_scroll_stop(sd);

   return _page_report(sd, before);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_scroll(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Rect rect, Eina_Bool animation)
{
   _scroll_region(sd, rect, animation);
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_gravity_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, double x, double y)
{
   sd->gravity_x = x;
   sd->gravity_y = y;
   Eina_Position2D max = efl_ui_pan_position_max_get(sd->pan_obj);
   sd->prev_cw = max.x;
   sd->prev_ch = max.y;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_gravity_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, double *x, double *y)
{
   if (x) *x = sd->gravity_x;
   if (y) *y = sd->gravity_y;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_movement_block_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Efl_Ui_Layout_Orientation block)
{
   sd->block = block;
}

EOLIAN static Efl_Ui_Layout_Orientation
_efl_ui_scroll_manager_efl_ui_scrollable_movement_block_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd)
{
   return sd->block;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_looping_set(Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool loop_h, Eina_Bool loop_v)
{
   if (sd->loop_h == loop_h && sd->loop_v == loop_v) return;

   sd->loop_h = loop_h;
   sd->loop_v = loop_v;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_ui_scrollable_looping_get(const Eo *obj EINA_UNUSED, Efl_Ui_Scroll_Manager_Data *sd, Eina_Bool *loop_h, Eina_Bool *loop_v)
{
   *loop_h = sd->loop_h;
   *loop_v = sd->loop_v;
}

EOLIAN static Eo *
_efl_ui_scroll_manager_efl_object_constructor(Eo *obj, Efl_Ui_Scroll_Manager_Data *sd)
{
   obj = efl_constructor(efl_super(obj, MY_CLASS));

   memset(sd, 0, sizeof(*sd));

   sd->parent = efl_parent_get(obj);

   sd->obj = obj;

   sd->step.x = 32 * elm_config_scale_get();
   sd->step.y = 32 * elm_config_scale_get();
   sd->page.x = 0;
   sd->page.y = 0;
   sd->loop_h = EINA_FALSE;
   sd->loop_v = EINA_FALSE;
   sd->wheel_enabled = EINA_TRUE;

   sd->hbar_mode = EFL_UI_SCROLLBAR_MODE_AUTO;
   sd->vbar_mode = EFL_UI_SCROLLBAR_MODE_AUTO;
   sd->hbar_visible = EINA_TRUE;
   sd->vbar_visible = EINA_TRUE;

   sd->bounce_horiz = _elm_config->thumbscroll_bounce_enable;
   sd->bounce_vert = _elm_config->thumbscroll_bounce_enable;

   sd->block = EFL_UI_LAYOUT_ORIENTATION_DEFAULT;
   sd->scrolling = EINA_FALSE;

   sd->event_rect = evas_object_rectangle_add(evas_object_evas_get(sd->parent));
   efl_key_data_set(sd->event_rect, "_elm_leaveme", obj);
   efl_canvas_group_member_add(sd->parent, sd->event_rect);
   efl_ui_widget_sub_object_add(sd->parent, sd->event_rect);

   efl_gfx_color_set(sd->event_rect, 0, 0, 0, 0);
   efl_gfx_entity_visible_set(sd->event_rect, EINA_TRUE);
   efl_canvas_object_repeat_events_set(sd->event_rect, EINA_TRUE);

   _scroll_event_object_attach(obj);

   //FIXME : mostly bar-related callback is added after scroll manager creation,
   // so when constructor of manager is called, callback is not registered.
   //efl_ui_scroll_manager_bar_visibility_update(sd->obj);

   return obj;
}

EOLIAN static void
_efl_ui_scroll_manager_efl_object_destructor(Eo *obj, Efl_Ui_Scroll_Manager_Data *sd)
{
   ecore_idle_enterer_del(sd->down.hold_enterer);
   ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->down.hold_animator, _efl_ui_scroll_manager_hold_animator, sd);
   ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->down.onhold_animator, _efl_ui_scroll_manager_on_hold_animator, sd);
   ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->bounce.x.animator, _efl_ui_scroll_manager_bounce_x_animator, sd);
   ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->bounce.y.animator, _efl_ui_scroll_manager_bounce_y_animator, sd);
   ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->scrollto.x.animator, _efl_ui_scroll_manager_scroll_to_x_animator, sd);
   ELM_ANIMATOR_DISCONNECT(sd->event_rect, sd->scrollto.y.animator, _efl_ui_scroll_manager_scroll_to_y_animator, sd);

   if (!efl_invalidating_get(sd->pan_obj))
     {
        evas_object_event_callback_del_full(sd->pan_obj, EVAS_CALLBACK_RESIZE,
                                            _efl_ui_scroll_manager_pan_resized_cb, obj);
        evas_object_event_callback_del_full(sd->pan_obj, EVAS_CALLBACK_MOVE,
                                            _efl_ui_scroll_manager_pan_moved_cb, obj);
        efl_event_callback_del
           (sd->pan_obj, EFL_CONTENT_EVENT_CONTENT_CHANGED, _efl_ui_scroll_manager_pan_content_changed_cb, sd);
        efl_event_callback_del
           (sd->pan_obj, EFL_GFX_ENTITY_EVENT_SIZE_CHANGED, _efl_ui_scroll_manager_pan_viewport_changed_cb, sd);
        efl_event_callback_del
           (sd->pan_obj, EFL_GFX_ENTITY_EVENT_POSITION_CHANGED, _efl_ui_scroll_manager_pan_geometry_moved_cb, sd);
        efl_event_callback_del
           (sd->pan_obj, EFL_UI_PAN_EVENT_PAN_CONTENT_POSITION_CHANGED, _efl_ui_scroll_manager_pan_position_changed_cb, sd);
        efl_event_callback_del
           (sd->pan_obj, EFL_UI_PAN_EVENT_PAN_CONTENT_SIZE_CHANGED, _efl_ui_scroll_manager_pan_content_size_changed_cb, sd);
     }
   efl_destructor(efl_super(obj, MY_CLASS));
}

#include "efl_ui_scroll_manager.eo.c"
