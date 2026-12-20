#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "efl_ui_suite.h"

/* The default theme draws a legacy widget and its efl counterpart from one
 * body of parts. A pair here is a legacy group and the efl group that serves
 * the same widget, and what is checked is narrow: the minimum size, which of
 * the parts named in _parts each of the two has, and where those parts sit in
 * the default state of the group, at two sizes and two scales, with a
 * rectangle of a minimum size swallowed in each swallow part so that a part
 * that scales it on one side only shows. Signals, programs, the other states
 * and the pixels drawn are not looked at.
 *
 * The legacy anchor scales its icon with the widget and the efl one never
 * did, and the theme keeps each as it was: that pair is compared at scale 1
 * only, and the efl one is checked on its own to keep its icon size at
 * scale 2.
 *
 * The pairs marked "one group" are a single group under two names, and so
 * compare a group with itself: they keep the second name in the theme. */

typedef struct
{
   const char *legacy;
   const char *efl;
   Eina_Bool scale_one_only;
} Theme_Pair;

static const Theme_Pair _groups[] = {
   { "elm/button/base/default", "efl/button" },
   { "elm/button/base/anchor", "efl/button:anchor", EINA_TRUE },
   { "elm/button/base/blank", "efl/button:blank" },
   { "elm/button/base/overlay", "efl/button:overlay" },
   { "elm/check/base/default", "efl/check" },
   { "elm/check/base/toggle", "efl/check:toggle" },
   { "elm/radio/base/default", "efl/radio" },
   { "elm/tooltip/base/default", "efl/tooltip" },
   { "elm/tooltip/base/transparent", "efl/tooltip:transparent" }, /* one group */
   { "elm/bg/base/default", "efl/bg" }, /* one group */
   { "elm/frame/base/default", "efl/frame" },
   { "elm/frame/base/icon", "efl/frame:icon" },
   { "elm/frame/base/border", "efl/frame:border" },
   { "elm/frame/base/overlay", "efl/frame:overlay" },
   { "elm/frame/base/icon_overlay", "efl/frame:icon_overlay" },
   { "elm/frame/base/border_overlay", "efl/frame:border_overlay" },
   { "elm/frame/base/pad_small", "efl/frame:pad_small" }, /* one group */
   { "elm/frame/base/pad_medium", "efl/frame:pad_medium" }, /* one group */
   { "elm/frame/base/pad_large", "efl/frame:pad_large" }, /* one group */
   { "elm/frame/base/pad_huge", "efl/frame:pad_huge" }, /* one group */
   { "elm/frame/base/outdent_top", "efl/frame:outdent_top" }, /* one group */
   { "elm/frame/base/outdent_bottom", "efl/frame:outdent_bottom" }, /* one group */
   { "elm/frame/base/outline", "efl/frame:outline" }, /* one group */
};

typedef struct
{
   const char *legacy;
   const char *efl;
   Eina_Bool swallow;
} Part_Pair;

static const Part_Pair _parts[] = {
   { "elm.swallow.content", "efl.content", EINA_TRUE },
   { "elm.swallow.background", "efl.background", EINA_TRUE },
   { "elm.swallow.icon", "efl.icon", EINA_TRUE },
   { "elm.swallow.contents", "efl.contents", EINA_TRUE },
   { "elm.text", "efl.text", EINA_FALSE },
};

static const double _scales[] = { 1.0, 2.0 };
static const Eina_Size2D _sizes[] = { { 160, 60 }, { 320, 200 } };

static Eo *win;

static void
theme_pairs_setup(void)
{
   win = win_add(NULL, "win", EFL_UI_WIN_TYPE_BASIC);
}

static Evas_Object *
_theme_group_load(const char *group)
{
   Evas_Object *edje = edje_object_add(evas_object_evas_get(win));
   const char *path = elm_theme_group_path_find(NULL, group);

   ck_assert_msg(path != NULL, "group %s is not in the default theme", group);
   ck_assert_msg(edje_object_file_set(edje, path, group), "group %s does not load", group);
   return edje;
}

static void
_swallow_sample(Evas_Object *edje, const char *part)
{
   Evas_Object *content = evas_object_rectangle_add(evas_object_evas_get(edje));

   evas_object_size_hint_min_set(content, 12, 12);
   ck_assert_msg(edje_object_part_swallow(edje, part, content),
                 "%s cannot swallow an object", part);
}

static void
_layout_at(Evas_Object *edje, double scale, Eina_Size2D size)
{
   edje_object_scale_set(edje, scale);
   evas_object_resize(edje, size.w, size.h);
   edje_object_calc_force(edje);
}

static Eina_Rect
_part_geometry(Evas_Object *edje, const char *part)
{
   Eina_Rect r = EINA_RECT_ZERO();

   edje_object_part_geometry_get(edje, part, &r.x, &r.y, &r.w, &r.h);
   return r;
}

static void
_part_same(Evas_Object *legacy, const char *legacy_part, Evas_Object *efl,
           const char *efl_part, const char *what)
{
   Eina_Rect legacy_r = _part_geometry(legacy, legacy_part);
   Eina_Rect efl_r = _part_geometry(efl, efl_part);

   ck_assert_msg(eina_rectangle_equal(&legacy_r.rect, &efl_r.rect),
                 "%s: %s is at %d,%d %dx%d and %s at %d,%d %dx%d", what,
                 legacy_part, legacy_r.x, legacy_r.y, legacy_r.w, legacy_r.h,
                 efl_part, efl_r.x, efl_r.y, efl_r.w, efl_r.h);
}

EFL_START_TEST(theme_pairs_same_geometry)
{
   unsigned int i, j, k, m;

   for (i = 0; i < EINA_C_ARRAY_LENGTH(_groups); i++)
     {
        Evas_Object *legacy = _theme_group_load(_groups[i].legacy);
        Evas_Object *efl = _theme_group_load(_groups[i].efl);
        Evas_Coord legacy_w, legacy_h, efl_w, efl_h;

        edje_object_size_min_get(legacy, &legacy_w, &legacy_h);
        edje_object_size_min_get(efl, &efl_w, &efl_h);
        ck_assert_msg((legacy_w == efl_w) && (legacy_h == efl_h),
                      "%s asks for at least %dx%d, %s for %dx%d",
                      _groups[i].legacy, legacy_w, legacy_h, _groups[i].efl, efl_w, efl_h);

        for (j = 0; j < EINA_C_ARRAY_LENGTH(_parts); j++)
          {
             const char *legacy_part = _parts[j].legacy;
             const char *efl_part = _parts[j].efl;

             ck_assert_msg(edje_object_part_exists(legacy, legacy_part) ==
                           edje_object_part_exists(efl, efl_part),
                           "%s has %s, but %s has %s, only in one of them",
                           _groups[i].legacy, legacy_part, _groups[i].efl, efl_part);
             if (!edje_object_part_exists(efl, efl_part)) continue;

             if (_parts[j].swallow)
               {
                  _swallow_sample(legacy, legacy_part);
                  _swallow_sample(efl, efl_part);
               }

             for (k = 0; k < EINA_C_ARRAY_LENGTH(_scales); k++)
               {
                  if (_groups[i].scale_one_only && (_scales[k] != 1.0)) continue;

                  for (m = 0; m < EINA_C_ARRAY_LENGTH(_sizes); m++)
                    {
                       char what[256];

                       snprintf(what, sizeof(what), "%s against %s at scale %.0f, %dx%d",
                                _groups[i].legacy, _groups[i].efl, _scales[k],
                                _sizes[m].w, _sizes[m].h);
                       _layout_at(legacy, _scales[k], _sizes[m]);
                       _layout_at(efl, _scales[k], _sizes[m]);
                       _part_same(legacy, legacy_part, efl, efl_part, what);
                    }
               }
          }
        evas_object_del(legacy);
        evas_object_del(efl);
     }
}
EFL_END_TEST

EFL_START_TEST(theme_anchor_icon_not_scaled)
{
   Evas_Object *edje = _theme_group_load("efl/button:anchor");
   Eina_Size2D size = { 160, 60 };
   Eina_Rect r1, r2;

   _swallow_sample(edje, "efl.content");
   edje_object_part_text_set(edje, "efl.text", "Sample");
   edje_object_signal_emit(edje, "efl,content,set", "efl");
   edje_object_signal_emit(edje, "efl,text,set", "efl");
   edje_object_message_signal_process(edje);

   _layout_at(edje, 1.0, size);
   r1 = _part_geometry(edje, "efl.content");
   _layout_at(edje, 2.0, size);
   r2 = _part_geometry(edje, "efl.content");
   ck_assert_msg(eina_rectangle_equal(&r1.rect, &r2.rect),
                 "efl.content is at %d,%d %dx%d at scale 1 and %d,%d %dx%d at scale 2",
                 r1.x, r1.y, r1.w, r1.h, r2.x, r2.y, r2.w, r2.h);
   evas_object_del(edje);
}
EFL_END_TEST

static void
_close_signal_cb(void *data, Evas_Object *obj EINA_UNUSED,
                 const char *emission EINA_UNUSED, const char *source EINA_UNUSED)
{
   unsigned int *count = data;

   (*count)++;
}

/* The close button of the border styles tells whoever put the frame there,
 * with the signal documented in efl_ui_frame.eo. */
EFL_START_TEST(theme_frame_border_close_signal)
{
   static const char *groups[] = { "efl/frame:border", "efl/frame:border_overlay" };
   unsigned int i;

   efl_gfx_entity_size_set(win, EINA_SIZE2D(400, 300));
   for (i = 0; i < EINA_C_ARRAY_LENGTH(groups); i++)
     {
        Evas_Object *edje = _theme_group_load(groups[i]);
        Evas *e = evas_object_evas_get(edje);
        Eina_Rect close;
        unsigned int count = 0;

        evas_object_move(edje, 0, 0);
        _layout_at(edje, 1.0, _sizes[1]);
        evas_object_show(edje);
        edje_object_signal_callback_add(edje, "efl,action,close", "efl",
                                        _close_signal_cb, &count);
        close = _part_geometry(edje, "close");
        ck_assert_msg(!eina_rectangle_is_empty(&close.rect), "%s has no close button", groups[i]);

        evas_event_feed_mouse_move(e, close.x + (close.w / 2), close.y + (close.h / 2), 0, NULL);
        evas_event_feed_mouse_down(e, 1, EVAS_BUTTON_NONE, 0, NULL);
        edje_object_message_signal_process(edje);
        ck_assert_msg(count == 0, "%s closes when the button is pressed, not released", groups[i]);
        evas_event_feed_mouse_up(e, 1, EVAS_BUTTON_NONE, 0, NULL);
        /* The click is one round of signals and the program that answers it
         * emits the close signal in the next. */
        edje_object_message_signal_process(edje);
        edje_object_message_signal_process(edje);
        ck_assert_msg(count == 1, "%s emitted efl,action,close %u times for one click",
                      groups[i], count);

        evas_object_del(edje);
     }
}
EFL_END_TEST

/* efl/scroller:flush used to be efl/scroller:popup/no_inset_shadow, which
 * themes and applications written against it still ask for. */
EFL_START_TEST(theme_pairs_renamed_scroller_style)
{
   Evas_Object *flush = _theme_group_load("efl/scroller:flush");
   Evas_Object *old = _theme_group_load("efl/scroller:popup/no_inset_shadow");
   unsigned int k;

   for (k = 0; k < EINA_C_ARRAY_LENGTH(_scales); k++)
     {
        _layout_at(flush, _scales[k], _sizes[0]);
        _layout_at(old, _scales[k], _sizes[0]);
        _part_same(old, "efl.content", flush, "efl.content",
                   "the old and the new scroller style");
     }
   evas_object_del(flush);
   evas_object_del(old);
}
EFL_END_TEST

void
efl_ui_test_theme_pairs(TCase *tc)
{
   tcase_add_checked_fixture(tc, theme_pairs_setup, NULL);
   tcase_add_test(tc, theme_pairs_same_geometry);
   tcase_add_test(tc, theme_anchor_icon_not_scaled);
   tcase_add_test(tc, theme_pairs_renamed_scroller_style);
   tcase_add_test(tc, theme_frame_border_close_signal);
}
