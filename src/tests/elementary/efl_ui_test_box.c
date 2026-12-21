#ifdef HAVE_CONFIG_H
# include "elementary_config.h"
#endif

#include <Efl_Ui.h>
#include <Elementary.h>
#include "elm_suite.h"
#include "elm_priv.h"

#define COORD_EQ(a, b) (!!(abs(a - b) < 2))
#define GEOMETRY_EQ(a, b) (COORD_EQ(a.x, b.x) && COORD_EQ(a.y, b.y) && \
                           COORD_EQ(a.w, b.w) && COORD_EQ(a.h, b.h))

typedef struct {
   Eina_Size2D              max;
   Eina_Size2D              min;
   double                   weightx;
   double                   weighty;
   double                   alignx;
   double                   aligny;
   int                      marginl;
   int                      marginr;
   int                      margint;
   int                      marginb;
   Efl_Gfx_Hint_Aspect mode;
   Eina_Size2D              aspect;
   Eina_Bool                fillx;
   Eina_Bool                filly;
   Eina_Size2D              layout_size;
   Eina_Size2D              layout_expected;
   Eina_Rect                expected;
   char                     testname[1024];
} Hint;

static Hint hints[] = {
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(0, 0), 1, 1, 0.5, 0.5, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 200),
     EINA_RECT(0, 0, 200, 200), "[0]" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.3, 0.5, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 200),
     EINA_RECT(0, 0, 200, 200), "[1]" },
   { EINA_SIZE2D(50, 150), EINA_SIZE2D(70, 70), 1, 1, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 200),
     EINA_RECT((200 - 70) * 0.3, (200 - 150) * 0.7, 70, 150), "[2]" },
   { EINA_SIZE2D(150, -1), EINA_SIZE2D(70, 70), 0, 0, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_FALSE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 200),
     EINA_RECT((200 - 70) * 0.3, (200 - 70) * 0.2, 70, 70), "[3]" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 0, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_TRUE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 200),
     EINA_RECT((200 - 70) * 0.3, (200 - 70) * 0.2, 70, 70), "[4]" },
   { EINA_SIZE2D(150, 150), EINA_SIZE2D(70, 70), 1, 0, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_TRUE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 200),
     EINA_RECT((200 - 70) * 0.3, (200 - 70) * 0.2, 70, 70), "[5]" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 0, 1, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 210),
     EINA_RECT((200 - 70) * 0.3, 0, 70, 70 * 3), "[6]" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 0, 1, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT((300 - 70) * 0.3, (300 - 70 * 3) * 0.7, 70, 70 * 3), "[7]" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 0, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 210),
     EINA_RECT((200 - 70) * 0.3, 0, 70, 70 * 3), "[8]" },
   { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 0, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT((300 - 70) * 0.3, (300 - 70 * 3) * 0.2, 70, 70 * 3), "[9]" },
   { EINA_SIZE2D(-1, 150), EINA_SIZE2D(70, 70), 0, 1, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 210),
     EINA_RECT((200 - 70) * 0.3, 0, 70, 70 * 3), "[10]" },
   { EINA_SIZE2D(-1, 150), EINA_SIZE2D(70, 70), 0, 1, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT((300 - 70) * 0.3, (300 - 70 * 3) * 0.7, 70, 70 * 3), "[11]" },
   { EINA_SIZE2D(-1, 150), EINA_SIZE2D(70, 70), 1, 0, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(200, 200), EINA_SIZE2D(200, 210),
     EINA_RECT((200 - 70) * 0.3, 0, 70, 70 * 3), "[12]" },
   { EINA_SIZE2D(-1, 150), EINA_SIZE2D(70, 70), 1, 0, 0.3, 0.7, 0, 0, 0, 0,
     EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
     EINA_SIZE2D(300, 300), EINA_SIZE2D(300, 300),
     EINA_RECT((300 - 70) * 0.3, (300 - 70 * 3) * 0.2, 70, 70 * 3), "[13]" },
};

static Hint hints2[][2] = {
   {
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.3, 0.7, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_FALSE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT((150 - 70) * 0.3, (150 - 70) * 0.7, 70, 70), "[1/1 weight btn]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_FALSE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT((150 - 70) * 0.8, (150 - 70) * 0.2 + 150, 70, 70), "[1/1 weight btn2]" }
   },
   {
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 0, 0.3, 0.7, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_FALSE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT((150 - 70) * 0.3, 0, 70, 70), "[0/1 weight btn]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_VERTICAL, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT((150 - ((300 - 70) / 3)) * 0.8, 70, (300 - 70) / 3, (300 - 70)), "[0/1 weight btn2]" }
   },
   {
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 0, 0.3, 0.7, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_FALSE, EINA_FALSE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT((150 - 70) * 0.3, (300 - 280) * 0.2, 70, 70), "[0/0 weight btn]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 0, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_HORIZONTAL, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_FALSE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT((150 - 70) * 0.8, (300 - 280) * 0.2 + 70, 70, 70 * 3), "[0/0 weight btn2]" }
   },
};

static Hint hints3[][3] = {
   {
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.3, 0.7, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT(0, 0, 150, 100), "[1/1/1 weight_l btn]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 100), 1, 1, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT(0, 100, 150, 100), "[1/1/1 weight_l btn2]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 300), EINA_SIZE2D(150, 300),
        EINA_RECT(0, 100 + 100, 150, 100), "[1/1/1 weight_l btn3]" }
   },
   {
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.3, 0.7, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 270), EINA_SIZE2D(150, 270),
        EINA_RECT(0, 0, 150, 85), "[1/1/1 weight_m btn]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 100), 1, 1, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 270), EINA_SIZE2D(150, 270),
        EINA_RECT(0, 85, 150, 100), "[1/1/1 weight_m btn2]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 270), EINA_SIZE2D(150, 270),
        EINA_RECT(0, 100 + 85, 150, 85), "[1/1/1 weight_m btn3]" }
   },
   {
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.3, 0.7, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 200), EINA_SIZE2D(150, 240),
        EINA_RECT(0, 0, 150, 70), "[1/1/1 weight_s btn]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 100), 1, 1, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 200), EINA_SIZE2D(150, 240),
        EINA_RECT(0, 70, 150, 100), "[1/1/1 weight_s btn2]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(70, 70), 1, 1, 0.8, 0.2, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_NONE, EINA_SIZE2D(0, 0), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(150, 200), EINA_SIZE2D(150, 240),
        EINA_RECT(0, 170, 150, 70), "[1/1/1 weight_s btn3]" }
   },
   {
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(0, 0), 1, 1, 0.5, 0.5, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(300, 900), EINA_SIZE2D(300, 900),
        EINA_RECT(100, 0, 100, 300), "[aspect resize btn]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(0, 0), 1, 1, 0.5, 0.5, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(300, 900), EINA_SIZE2D(300, 900),
        EINA_RECT(100, 300, 100, 300), "[aspect resize btn2]" },
      { EINA_SIZE2D(-1, -1), EINA_SIZE2D(0, 0), 1, 1, 0.5, 0.5, 0, 0, 0, 0,
        EFL_GFX_HINT_ASPECT_BOTH, EINA_SIZE2D(1, 3), EINA_TRUE, EINA_TRUE,
        EINA_SIZE2D(300, 900), EINA_SIZE2D(300, 900),
        EINA_RECT(100, 300 + 300, 100, 300), "[aspect resize btn3]" }
   },
};

static Eo *win, *layout;

static void
btn_hint_set(Eo *btn, Hint *hint)
{
   efl_gfx_entity_size_set(layout, hint->layout_size);
   efl_gfx_hint_size_min_set(layout, hint->layout_size);
   efl_gfx_hint_size_max_set(btn, hint->max);
   efl_gfx_hint_size_min_set(btn, hint->min);
   efl_gfx_hint_weight_set(btn, hint->weightx, hint->weighty);
   efl_gfx_hint_align_set(btn, hint->alignx, hint->aligny);
   efl_gfx_hint_fill_set(btn, hint->fillx, hint->filly);
   efl_gfx_hint_aspect_set(btn, hint->mode, hint->aspect);
   efl_canvas_group_calculate(layout);
}

static void
btn_geom_assert(Hint *hint, Eina_Rect btn_geom)
{
   Eina_Size2D layout_size, layout_min;

   layout_size = efl_gfx_entity_size_get(layout);
   layout_min = efl_gfx_hint_size_combined_min_get(layout);
   layout_size.w = layout_size.w > layout_min.w ? layout_size.w : layout_min.w;
   layout_size.h = layout_size.h > layout_min.h ? layout_size.h : layout_min.h;

   ck_assert_msg(GEOMETRY_EQ(btn_geom, hint->expected),
                 "Case %s failed... button geometry: (%d, %d, %d, %d) expected geometry: (%d, %d, %d, %d)",
                 hint->testname, btn_geom.x, btn_geom.y, btn_geom.w, btn_geom.h,
                 hint->expected.x, hint->expected.y, hint->expected.w, hint->expected.h);
   ck_assert_msg(COORD_EQ(layout_size.w, hint->layout_expected.w) &&
                 COORD_EQ(layout_size.h, hint->layout_expected.h),
                 "Case %s failed... layout size: (%d, %d) expected size: (%d, %d)",
                 hint->testname, layout_size.w, layout_size.h,
                 hint->layout_expected.w, hint->layout_expected.h);
}

static void
layout_setup()
{
   win = win_add(NULL, "win", ELM_WIN_BASIC);

   layout = efl_add(EFL_UI_BOX_CLASS, win);
}

EFL_START_TEST (efl_ui_box_class_check)
{
   const char *class;

   class = efl_class_name_get(layout);

   ck_assert(class != NULL);
   ck_assert(!strcmp(class, "Efl.Ui.Box"));
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_layout_update)
{
   int i, max_index = (sizeof(hints) / sizeof(Hint));

   efl_gfx_arrangement_content_align_set(layout, 0.8, 0.2);
   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   Eo *btn = efl_add(EFL_UI_BUTTON_CLASS, layout,
                     efl_pack_end(layout, efl_added));

   for (i = 0; i < max_index; i++)
     {
        btn_hint_set(btn, &hints[i]);
        btn_geom_assert(&hints[i], efl_gfx_entity_geometry_get(btn));
     }
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_layout_update_pack)
{
   int i, max_index2, max_index3;
   Eo *btn, *btn2, *btn3;

   efl_gfx_arrangement_content_align_set(layout, 0.8, 0.2);
   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   max_index2 = ((sizeof(hints2) / sizeof(Hint)) / 2);
   max_index3 = ((sizeof(hints3) / sizeof(Hint)) / 3);

   btn = efl_add(EFL_UI_BUTTON_CLASS, layout,
                 efl_pack_end(layout, efl_added));
   btn2 = efl_add(EFL_UI_BUTTON_CLASS, layout,
                  efl_pack_end(layout, efl_added));

   for (i = 0; i < max_index2; i++)
     {
        btn_hint_set(btn, &hints2[i][0]);
        btn_hint_set(btn2, &hints2[i][1]);
        btn_geom_assert(&hints2[i][0], efl_gfx_entity_geometry_get(btn));
        btn_geom_assert(&hints2[i][1], efl_gfx_entity_geometry_get(btn2));
     }

   btn3 = efl_add(EFL_UI_BUTTON_CLASS, layout,
                  efl_pack_end(layout, efl_added));

   for (i = 0; i < max_index3; i++)
     {
        btn_hint_set(btn, &hints3[i][0]);
        btn_hint_set(btn2, &hints3[i][1]);
        btn_hint_set(btn3, &hints3[i][2]);
        btn_geom_assert(&hints3[i][0], efl_gfx_entity_geometry_get(btn));
        btn_geom_assert(&hints3[i][1], efl_gfx_entity_geometry_get(btn2));
        btn_geom_assert(&hints3[i][2], efl_gfx_entity_geometry_get(btn3));
     }

   // aspect resize test
   hints3[3][0].layout_expected = hints3[3][0].layout_size = EINA_SIZE2D(150, 450);
   hints3[3][1].layout_expected = hints3[3][1].layout_size = EINA_SIZE2D(150, 450);
   hints3[3][2].layout_expected = hints3[3][2].layout_size = EINA_SIZE2D(150, 450);
   hints3[3][0].expected = EINA_RECT(50, 0, 50, 150);
   hints3[3][1].expected = EINA_RECT(50, 150, 50, 150);
   hints3[3][2].expected = EINA_RECT(50, 300, 50, 150);

   btn_hint_set(btn, &hints3[3][0]);
   btn_hint_set(btn2, &hints3[3][1]);
   btn_hint_set(btn3, &hints3[3][2]);
   btn_geom_assert(&hints3[3][0], efl_gfx_entity_geometry_get(btn));
   btn_geom_assert(&hints3[3][1], efl_gfx_entity_geometry_get(btn2));
   btn_geom_assert(&hints3[3][2], efl_gfx_entity_geometry_get(btn3));

   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);
   hints3[3][0].layout_expected = hints3[3][0].layout_size = EINA_SIZE2D(300, 900);
   hints3[3][1].layout_expected = hints3[3][1].layout_size = EINA_SIZE2D(300, 900);
   hints3[3][2].layout_expected = hints3[3][2].layout_size = EINA_SIZE2D(300, 900);
   hints3[3][0].expected = EINA_RECT(0, 300, 100, 300);
   hints3[3][1].expected = EINA_RECT(100, 300, 100, 300);
   hints3[3][2].expected = EINA_RECT(200, 300, 100, 300);

   btn_hint_set(btn, &hints3[3][0]);
   btn_hint_set(btn2, &hints3[3][1]);
   btn_hint_set(btn3, &hints3[3][2]);
   btn_geom_assert(&hints3[3][0], efl_gfx_entity_geometry_get(btn));
   btn_geom_assert(&hints3[3][1], efl_gfx_entity_geometry_get(btn2));
   btn_geom_assert(&hints3[3][2], efl_gfx_entity_geometry_get(btn3));

   hints3[3][0].layout_expected = hints3[3][0].layout_size = EINA_SIZE2D(150, 450);
   hints3[3][1].layout_expected = hints3[3][1].layout_size = EINA_SIZE2D(150, 450);
   hints3[3][2].layout_expected = hints3[3][2].layout_size = EINA_SIZE2D(150, 450);
   hints3[3][0].expected = EINA_RECT(0, 150, 50, 150);
   hints3[3][1].expected = EINA_RECT(50, 150, 50, 150);
   hints3[3][2].expected = EINA_RECT(100, 150, 50, 150);

   btn_hint_set(btn, &hints3[3][0]);
   btn_hint_set(btn2, &hints3[3][1]);
   btn_hint_set(btn3, &hints3[3][2]);
   btn_geom_assert(&hints3[3][0], efl_gfx_entity_geometry_get(btn));
   btn_geom_assert(&hints3[3][1], efl_gfx_entity_geometry_get(btn2));
   btn_geom_assert(&hints3[3][2], efl_gfx_entity_geometry_get(btn3));
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_size)
{
#define USERMIN_CHECK(a, b) \
   efl_canvas_group_calculate(layout); \
   user_min = efl_gfx_hint_size_min_get(layout); \
   ck_assert_msg(COORD_EQ(user_min.w, (a)) && COORD_EQ(user_min.h, (b)), \
                 "Case box_size failed... user_min: (%d, %d) expected user_min: (%d, %d)", \
                 user_min.w, user_min.h, (a), (b));

#define MIN_CHECK(a, b) \
   efl_canvas_group_calculate(layout); \
   min = efl_gfx_hint_size_combined_min_get(layout); \
   ck_assert_msg(COORD_EQ(min.w, (a)) && COORD_EQ(min.h, (b)), \
                 "Case box_size failed... min: (%d, %d) expected min: (%d, %d)", \
                 min.w, min.h, (a), (b));

   Eo *btn, *btn2, *btn3;
   Eina_Size2D min, user_min;

   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   btn = efl_add(EFL_UI_BUTTON_CLASS, layout,
                 efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
                 efl_pack_end(layout, efl_added));

   USERMIN_CHECK(0, 0);
   MIN_CHECK(100, 100);

   btn2 = efl_add(EFL_UI_BUTTON_CLASS, layout,
                  efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
                  efl_pack_end(layout, efl_added));
   btn3 = efl_add(EFL_UI_BUTTON_CLASS, layout,
                  efl_gfx_hint_size_min_set(efl_added, EINA_SIZE2D(100, 100)),
                  efl_pack_end(layout, efl_added));
   USERMIN_CHECK(0, 0);
   MIN_CHECK(100, 300);

   efl_pack_unpack(layout, btn2);
   USERMIN_CHECK(0, 0);
   MIN_CHECK(100, 200);

   efl_pack_unpack(layout, btn3);
   USERMIN_CHECK(0, 0);
   MIN_CHECK(100, 100);

   efl_pack_unpack(layout, btn);
   USERMIN_CHECK(0, 0);
   MIN_CHECK(0, 0);

   efl_pack_end(layout, btn);
   efl_gfx_hint_size_min_set(layout, EINA_SIZE2D(200, 200));
   USERMIN_CHECK(200, 200);
   MIN_CHECK(200, 200);

   efl_pack_end(layout, btn2);
   efl_pack_end(layout, btn3);
   USERMIN_CHECK(200, 200);
   MIN_CHECK(200, 300);

#undef USERMIN_ASSERT
#undef MIN_ASSERT
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_pack_unpack)
{
#define BTN_NUM 6
   Eo *o, *btn[BTN_NUM];
   Eina_Iterator *itr;
   int i;

   for (i = 0; i < BTN_NUM; i++)
     btn[i] = efl_add(EFL_UI_BUTTON_CLASS, layout);

   //pack test
   ck_assert(efl_pack(layout, btn[1]));
   ck_assert_ptr_eq(efl_pack_content_get(layout, 0), btn[1]);
   ck_assert_int_eq(efl_pack_index_get(layout, btn[1]), 0);
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_end(layout, btn[1]));
   EXPECT_ERROR_END;
   EXPECT_ERROR_START;
   ck_assert(!efl_pack(layout, NULL));
   EXPECT_ERROR_END;
   ck_assert(efl_pack_after(layout, btn[3], btn[1]));
   ck_assert_ptr_eq(efl_pack_content_get(layout, 1), btn[3]);
   ck_assert_int_eq(efl_pack_index_get(layout, btn[3]), 1);
   ck_assert(efl_pack_after(layout, btn[5], NULL));
   ck_assert_ptr_eq(efl_pack_content_get(layout, 2), btn[5]);
   ck_assert_int_eq(efl_pack_index_get(layout, btn[5]), 2);
   ck_assert_ptr_eq(efl_pack_content_get(layout, -1), btn[5]);
   ck_assert_int_eq(efl_pack_index_get(layout, btn[5]), 2);
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_after(layout, btn[5], NULL));
   EXPECT_ERROR_END;
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_after(layout, NULL, btn[5]));
   EXPECT_ERROR_END;
   ck_assert(efl_pack_before(layout, btn[4], btn[5]));
   ck_assert(efl_pack_begin(layout, btn[0]));
   ck_assert_ptr_eq(efl_pack_content_get(layout, 0), btn[0]);
   ck_assert_int_eq(efl_pack_index_get(layout, btn[0]), 0);
   ck_assert(efl_pack_at(layout, btn[2], 2));
   ck_assert_ptr_eq(efl_pack_content_get(layout, 2), btn[2]);
   ck_assert_int_eq(efl_pack_index_get(layout, btn[2]), 2);

   ck_assert_int_eq(efl_content_count(layout), BTN_NUM);

   i = 0;
   itr = efl_content_iterate(layout);
   EINA_ITERATOR_FOREACH(itr, o)
     {
        ck_assert_ptr_eq(o, btn[i++]);
     }
   eina_iterator_free(itr);

   /* btn array index :  0   1   2   3   4   5
    * children  index :  0   1   2   3   4   5
    * negative  index : -6  -5  -4  -3  -2  -1
    */
   //negative index test
   for (i = -1; i >= -BTN_NUM; i--)
     {
        o = efl_pack_content_get(layout, i);
        ck_assert_ptr_eq(o, btn[BTN_NUM + i]);
        ck_assert_int_eq(efl_pack_index_get(layout, o), BTN_NUM + i);
     }

   //unpack test
   ck_assert_ptr_eq(efl_pack_unpack_at(layout, 2), btn[2]);
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_unpack(layout, btn[2]));
   EXPECT_ERROR_END;
   efl_pack_at(layout, btn[2], 2);
   ck_assert(efl_pack_unpack(layout, efl_pack_content_get(layout, 2)));
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_unpack(layout, btn[2]));
   EXPECT_ERROR_END;

   efl_pack_at(layout, btn[2], 2);
   ck_assert_ptr_eq(efl_pack_unpack_at(layout, efl_pack_index_get(layout, btn[2])), btn[2]);

   EXPECT_ERROR_START;
   ck_assert(!efl_pack_unpack(layout, NULL));
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_content_count(layout), BTN_NUM - 1);

   efl_pack_unpack_all(layout);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert(!efl_invalidated_get(btn[0]));

   for (i = 0; i < BTN_NUM; i++)
     efl_pack_end(layout, btn[i]);

   efl_pack_clear(layout);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert(efl_invalidated_get(btn[0]));
#undef BTN_NUM
}
EFL_END_TEST

/* Efl.Pack_Linear.pack_end is a constructor of the box: each call packs one
 * more child, in the order given, and the layout places them. */
EFL_START_TEST (efl_ui_box_pack_end_at_construction)
{
   Eo *kids[3];
   Eo *box, *o;
   Eina_Iterator *itr;
   Eina_Rect g, previous = EINA_RECT(0, 0, 0, 0);
   int i;

   for (i = 0; i < 3; i++)
     {
        kids[i] = efl_add(EFL_UI_BOX_CLASS, win);
        efl_gfx_hint_size_min_set(kids[i], EINA_SIZE2D(40, 10 * (i + 1)));
        efl_gfx_hint_weight_set(kids[i], 0, 0);
     }

   box = efl_add(EFL_UI_BOX_CLASS, win,
                 efl_pack_end(efl_added, kids[0]),
                 efl_pack_end(efl_added, kids[1]),
                 efl_pack_end(efl_added, kids[2]));
   ck_assert(box != NULL);
   ck_assert_int_eq(efl_content_count(box), 3);
   for (i = 0; i < 3; i++)
     {
        ck_assert_ptr_eq(efl_pack_content_get(box, i), kids[i]);
        ck_assert_int_eq(efl_pack_index_get(box, kids[i]), i);
        ck_assert_ptr_eq(efl_ui_widget_parent_get(kids[i]), box);
     }

   i = 0;
   itr = efl_content_iterate(box);
   EINA_ITERATOR_FOREACH(itr, o)
     ck_assert_ptr_eq(o, kids[i++]);
   eina_iterator_free(itr);
   ck_assert_int_eq(i, 3);

   efl_gfx_entity_geometry_set(box, EINA_RECT(0, 0, 100, 300));
   efl_canvas_group_calculate(box);
   get_me_to_those_events(win);
   efl_canvas_group_calculate(box);
   for (i = 0; i < 3; i++)
     {
        g = efl_gfx_entity_geometry_get(kids[i]);
        ck_assert_int_eq(g.h, 10 * (i + 1));
        ck_assert_int_gt(g.w, 0);
        ck_assert_int_le(g.x + g.w, 100);
        ck_assert_int_ge(g.y, previous.y + previous.h);
        previous = g;
     }
   ck_assert_int_le(previous.y + previous.h, 300);

   /* The children belong to the box: deleting it deletes them. */
   efl_ref(kids[0]);
   efl_ref(kids[2]);
   efl_del(box);
   ck_assert(efl_invalidated_get(kids[0]));
   ck_assert(efl_invalidated_get(kids[2]));
   efl_unref(kids[0]);
   efl_unref(kids[2]);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_properties)
{
   double h, v;
   unsigned int ph, pv;

   //align test
   efl_gfx_arrangement_content_align_get(layout, &h, &v);
   ck_assert(EINA_DBL_EQ(h, 0.5));
   ck_assert(EINA_DBL_EQ(v, 0.5));

   efl_gfx_arrangement_content_align_set(layout, 0.3, 0.8234);
   efl_gfx_arrangement_content_align_get(layout, &h, &v);
   ck_assert(EINA_DBL_EQ(h, 0.3));
   ck_assert(EINA_DBL_EQ(v, 0.8234));

   efl_gfx_arrangement_content_align_set(layout, -0.23, 123);
   efl_gfx_arrangement_content_align_get(layout, &h, &v);
   ck_assert(EINA_DBL_EQ(h, -1));
   ck_assert(EINA_DBL_EQ(v, 1));

   //padding test
   efl_gfx_arrangement_content_padding_get(layout, &ph, &pv);
   ck_assert_int_eq(ph, 0.0);
   ck_assert_int_eq(pv, 0.0);

   efl_gfx_arrangement_content_padding_set(layout, 3, 8234);
   efl_gfx_arrangement_content_padding_get(layout, &ph, &pv);
   ck_assert_int_eq(ph, 3);
   ck_assert_int_eq(pv, 8234);

   //direction test
   ck_assert_int_eq(efl_ui_layout_orientation_get(layout), EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_DEFAULT);
   ck_assert_int_eq(efl_ui_layout_orientation_get(layout), EFL_UI_LAYOUT_ORIENTATION_VERTICAL);

   efl_ui_layout_orientation_set(layout, EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);
   ck_assert_int_eq(efl_ui_layout_orientation_get(layout), EFL_UI_LAYOUT_ORIENTATION_HORIZONTAL);

   //homogeneous test
   ck_assert_int_eq(efl_ui_box_homogeneous_get(layout), 0);

   efl_ui_box_homogeneous_set(layout, 123);
   ck_assert_int_eq(efl_ui_box_homogeneous_get(layout), 1);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_internal)
{
   Efl_Ui_Widget *w = efl_add(EFL_UI_BUTTON_CLASS, win);

   efl_ui_widget_internal_set(layout, EINA_TRUE);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(w), win);
   efl_pack(layout, w);
   ck_assert_ptr_eq(efl_ui_widget_parent_get(w), win);
}
EFL_END_TEST

/* Tab goes through a box's children in the order they are packed in, not
   the order the focus manager happened to hear of them -- which, as they
   are all shown at once, is the reverse. */
EFL_START_TEST (efl_ui_box_focus_order)
{
   Eo *a, *b, *c;

   efl_content_set(win, layout);
   a = efl_add(EFL_UI_BUTTON_CLASS, layout, efl_pack_end(layout, efl_added));
   b = efl_add(EFL_UI_BUTTON_CLASS, layout, efl_pack_end(layout, efl_added));
   c = efl_add(EFL_UI_BUTTON_CLASS, layout, efl_pack_begin(layout, efl_added));
   get_me_to_those_events(win);

   efl_ui_focus_util_focus(c);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_NEXT), a);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_NEXT), b);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_PREVIOUS), a);
   ck_assert_ptr_eq(efl_ui_focus_manager_move(win, EFL_UI_FOCUS_DIRECTION_PREVIOUS), c);
}
EFL_END_TEST

static int
_iterated(Eo *container, Eo *wanted)
{
   Eina_Iterator *it = efl_content_iterate(container);
   Eo *child;
   int n = 0;

   EINA_ITERATOR_FOREACH(it, child)
     {
        if (child == wanted) n++;
     }
   eina_iterator_free(it);
   return n;
}

static void
_removed_cb(void *data, const Efl_Event *ev EINA_UNUSED)
{
   (*(int *)data)++;
}

static Eo *
_mover(Eo *parent)
{
   Eo *m = efl_add(EFL_UI_BUTTON_CLASS, parent);

   efl_gfx_hint_size_min_set(m, EINA_SIZE2D(20, 20));
   return m;
}

static void
_calculate(Eo *container, int x, int y)
{
   efl_gfx_entity_geometry_set(container, EINA_RECT(x, y, 100, 100));
   efl_canvas_group_calculate(container);
}

typedef enum
{
   TAKEN_BY_BOX,
   TAKEN_AS_CONTENT,
   TAKEN_AS_SUB_OBJECT
} Taker_Kind;

/* What takes the child from the box: another box, a frame as its content,
   or a widget adopting it as a sub object. */
static Eo *
_taker_add(Taker_Kind kind)
{
   switch (kind)
     {
      case TAKEN_BY_BOX: return efl_add(EFL_UI_BOX_CLASS, win);
      case TAKEN_AS_CONTENT: return efl_add(EFL_UI_FRAME_CLASS, win);
      default: return efl_add(EFL_UI_LAYOUT_CLASS, win);
     }
}

static void
_taken_by(Taker_Kind kind, Eo *taker, Eo *child)
{
   switch (kind)
     {
      case TAKEN_BY_BOX:
         ck_assert(efl_pack_end(taker, child));
         break;
      case TAKEN_AS_CONTENT:
         ck_assert(efl_content_set(taker, child));
         break;
      default:
         ck_assert(efl_ui_widget_sub_object_add(taker, child));
         break;
     }
}

static void
_box_child_taken(Taker_Kind kind)
{
   Eo *first = _mover(win), *moved = _mover(win), *last = _mover(win);
   Eo *taker;
   int removed = 0;

   taker = _taker_add(kind);

   ck_assert(efl_pack_end(layout, first));
   ck_assert(efl_pack_end(layout, moved));
   ck_assert(efl_pack_end(layout, last));
   efl_event_callback_add(layout, EFL_CONTAINER_EVENT_CONTENT_REMOVED, _removed_cb, &removed);
   _calculate(layout, 0, 0);

   _taken_by(kind, taker, moved);
   _calculate(taker, 300, 300);
   _calculate(layout, 0, 0);

   ck_assert_int_eq(efl_content_count(layout), 2);
   ck_assert_int_eq(_iterated(layout, moved), 0);
   ck_assert_int_eq(_iterated(layout, first), 1);
   ck_assert_int_eq(_iterated(layout, last), 1);
   ck_assert_ptr_eq(efl_pack_content_get(layout, 1), last);
   ck_assert_int_eq(efl_pack_index_get(layout, moved), -1);
   ck_assert_int_eq(removed, 1);
   ck_assert_ptr_ne(efl_canvas_object_render_parent_get(moved), layout);
   /* a plain widget parent places nothing: the old box must not either */
   if (kind == TAKEN_AS_SUB_OBJECT) efl_gfx_entity_position_set(moved, EINA_POSITION2D(300, 300));
   _calculate(layout, 0, 0);
   ck_assert_int_ge(efl_gfx_entity_position_get(moved).x, 300);
   ck_assert_int_ge(efl_gfx_entity_position_get(moved).y, 300);

   /* deleting the old box leaves what it lost alone */
   efl_del(layout);
   layout = NULL;
   ck_assert_int_eq(removed, 1);
   ck_assert(!efl_invalidated_get(moved));
   ck_assert(efl_invalidated_get(first));
   ck_assert(efl_invalidated_get(last));
   _calculate(taker, 300, 300);
   ck_assert_int_ge(efl_gfx_entity_position_get(moved).x, 300);

   /* and the new container is the one to delete it */
   efl_del(taker);
   ck_assert(efl_invalidated_get(moved));
}

EFL_START_TEST (efl_ui_box_child_taken_by_another_box)
{
   _box_child_taken(TAKEN_BY_BOX);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_child_taken_as_content)
{
   _box_child_taken(TAKEN_AS_CONTENT);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_child_taken_as_sub_object)
{
   _box_child_taken(TAKEN_AS_SUB_OBJECT);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_child_deleted_after_being_taken)
{
   Eo *moved = _mover(win);
   Eo *other = efl_add(EFL_UI_BOX_CLASS, win);

   ck_assert(efl_pack_end(layout, moved));
   ck_assert(efl_pack_end(other, moved));
   efl_del(moved);
   _calculate(layout, 0, 0);
   _calculate(other, 100, 100);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert_int_eq(efl_content_count(other), 0);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_child_deleted_but_referenced)
{
   Eo *kept = _mover(win), *dead = _mover(win);

   ck_assert(efl_pack_end(layout, kept));
   ck_assert(efl_pack_end(layout, dead));
   efl_ref(dead);
   efl_del(dead);
   ck_assert_int_eq(efl_content_count(layout), 1);
   ck_assert_int_eq(_iterated(layout, dead), 0);
   ck_assert_ptr_eq(efl_pack_content_get(layout, 0), kept);
   efl_unref(dead);
}
EFL_END_TEST

/* A radio another container takes leaves the group of the radio box. */
EFL_START_TEST (efl_ui_box_radio_taken_leaves_the_group)
{
   Eo *radios = efl_add(EFL_UI_RADIO_BOX_CLASS, win);
   Eo *other = efl_add(EFL_UI_RADIO_BOX_CLASS, win);
   Eo *r1 = efl_add(EFL_UI_RADIO_CLASS, win, efl_ui_radio_state_value_set(efl_added, 1));
   Eo *r2 = efl_add(EFL_UI_RADIO_CLASS, win, efl_ui_radio_state_value_set(efl_added, 2));

   ck_assert(efl_pack_end(radios, r1));
   ck_assert(efl_pack_end(radios, r2));
   efl_ui_selectable_selected_set(r1, EINA_TRUE);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(radios), 1);

   /* taken by another box with its own group: it joins that one */
   ck_assert(efl_pack_end(other, r1));
   ck_assert_int_eq(efl_content_count(radios), 1);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(radios), -1);
   efl_ui_selectable_selected_set(r2, EINA_TRUE);
   ck_assert(!efl_ui_selectable_selected_get(r1));
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(radios), 2);
   efl_ui_selectable_selected_set(r1, EINA_TRUE);
   ck_assert(efl_ui_selectable_selected_get(r2));
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(radios), 2);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(other), 1);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_radio_taken_by_a_frame_leaves_the_group)
{
   Eo *radios = efl_add(EFL_UI_RADIO_BOX_CLASS, win);
   Eo *frame = efl_add(EFL_UI_FRAME_CLASS, win);
   Eo *r1 = efl_add(EFL_UI_RADIO_CLASS, win, efl_ui_radio_state_value_set(efl_added, 1));
   Eo *r2 = efl_add(EFL_UI_RADIO_CLASS, win, efl_ui_radio_state_value_set(efl_added, 2));

   ck_assert(efl_pack_end(radios, r1));
   ck_assert(efl_pack_end(radios, r2));
   efl_ui_selectable_selected_set(r1, EINA_TRUE);

   ck_assert(efl_content_set(frame, r1));
   ck_assert_int_eq(efl_content_count(radios), 1);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(radios), -1);
   efl_ui_selectable_selected_set(r2, EINA_TRUE);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(radios), 2);
   efl_ui_selectable_selected_set(r1, EINA_TRUE);
   ck_assert(efl_ui_selectable_selected_get(r2));
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(radios), 2);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_radio_failed_pack_keeps_the_group)
{
   Eo *a = efl_add(EFL_UI_RADIO_BOX_CLASS, win);
   Eo *b = efl_add(EFL_UI_RADIO_BOX_CLASS, win);
   Eo *r1 = efl_add(EFL_UI_RADIO_CLASS, win, efl_ui_radio_state_value_set(efl_added, 1));
   Eo *r2 = efl_add(EFL_UI_RADIO_CLASS, win, efl_ui_radio_state_value_set(efl_added, 2));
   Eo *stranger = _mover(win);

   ck_assert(efl_pack_end(a, r1));
   ck_assert(efl_pack_end(a, r2));

   /* the anchor is not a child of b: nothing happens */
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_before(b, r1, stranger));
   EXPECT_ERROR_END;
   ck_assert_int_eq(efl_content_count(a), 2);
   efl_ui_selectable_selected_set(r1, EINA_TRUE);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(a), 1);
   efl_ui_selectable_selected_set(r2, EINA_TRUE);
   ck_assert(!efl_ui_selectable_selected_get(r1));
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(a), 2);

   /* packing it again where it is stays in the group */
   EXPECT_ERROR_START;
   ck_assert(!efl_pack_end(a, r1));
   EXPECT_ERROR_END;
   efl_ui_selectable_selected_set(r1, EINA_TRUE);
   ck_assert(!efl_ui_selectable_selected_get(r2));
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(a), 1);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_radio_fallback_taken_leaves_the_group)
{
   Eo *a = efl_add(EFL_UI_RADIO_BOX_CLASS, win);
   Eo *b = efl_add(EFL_UI_RADIO_BOX_CLASS, win);
   Eo *r1 = efl_add(EFL_UI_RADIO_CLASS, win, efl_ui_radio_state_value_set(efl_added, 1));
   Eo *r2 = efl_add(EFL_UI_RADIO_CLASS, win, efl_ui_radio_state_value_set(efl_added, 2));

   ck_assert(efl_pack_end(a, r1));
   ck_assert(efl_pack_end(a, r2));
   efl_ui_selectable_fallback_selection_set(a, r1);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(a), 1);

   ck_assert(efl_pack_end(b, r1));
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(a), -1);
   ck_assert_ptr_eq(efl_ui_selectable_fallback_selection_get(a), NULL);
   efl_ui_selectable_selected_set(r2, EINA_TRUE);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(a), 2);
   efl_ui_selectable_selected_set(r2, EINA_FALSE);
   ck_assert_int_eq(efl_ui_radio_group_selected_value_get(a), -1);
}
EFL_END_TEST

EFL_START_TEST (efl_ui_box_unpack_and_pack_back)
{
   Eo *a = _mover(win), *b = _mover(win);
   int removed = 0;

   ck_assert(efl_pack_end(layout, a));
   ck_assert(efl_pack_end(layout, b));
   efl_event_callback_add(layout, EFL_CONTAINER_EVENT_CONTENT_REMOVED, _removed_cb, &removed);

   ck_assert(efl_pack_unpack(layout, a));
   ck_assert_int_eq(removed, 1);
   ck_assert_int_eq(efl_content_count(layout), 1);
   ck_assert_int_eq(_iterated(layout, a), 0);
   ck_assert(efl_pack_begin(layout, a));
   ck_assert_int_eq(efl_content_count(layout), 2);
   ck_assert_ptr_eq(efl_pack_content_get(layout, 0), a);

   ck_assert(efl_pack_unpack_all(layout));
   ck_assert_int_eq(removed, 3);
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert(!efl_invalidated_get(a));
   ck_assert(!efl_invalidated_get(b));
   ck_assert(efl_pack_end(layout, a));
   ck_assert(efl_pack_end(layout, b));

   ck_assert(efl_pack_clear(layout));
   ck_assert_int_eq(efl_content_count(layout), 0);
   ck_assert(efl_invalidated_get(a));
   ck_assert(efl_invalidated_get(b));
}
EFL_END_TEST

static int _box_errors;

static void
_count_errors(const Eina_Log_Domain *d EINA_UNUSED, Eina_Log_Level level,
              const char *file EINA_UNUSED, const char *fnc EINA_UNUSED,
              int line EINA_UNUSED, const char *fmt EINA_UNUSED,
              void *data EINA_UNUSED, va_list args EINA_UNUSED)
{
   if (level == EINA_LOG_LEVEL_ERR) _box_errors++;
}

/* A box has no cells: the hint changes neither the order nor the layout, and
 * nothing is logged about it. */
EFL_START_TEST (efl_ui_box_ignores_hint_cell)
{
   Eo *a = efl_add(EFL_UI_BUTTON_CLASS, win);
   Eo *b = efl_add(EFL_UI_BUTTON_CLASS, win);
   Eina_Rect a_with, b_with, a_without, b_without;
   Eina_Iterator *it;
   Eo *o;
   int i = 0;

   efl_gfx_entity_size_set(layout, EINA_SIZE2D(300, 300));
   efl_gfx_hint_size_min_set(a, EINA_SIZE2D(20, 20));
   efl_gfx_hint_size_min_set(b, EINA_SIZE2D(20, 20));
   efl_gfx_hint_cell_set(a, 4, 4, 3, 3);
   efl_gfx_hint_cell_set(b, 0, 0, 1, 1);

   _box_errors = 0;
   eina_log_print_cb_set(_count_errors, NULL);
   ck_assert(efl_pack(layout, a));
   ck_assert(efl_pack(layout, b));
   efl_canvas_group_calculate(layout);
   eina_log_print_cb_set(NULL, NULL);
   ck_assert_int_eq(_box_errors, 0);

   it = efl_content_iterate(layout);
   EINA_ITERATOR_FOREACH(it, o)
     ck_assert_ptr_eq(o, (i++ == 0) ? a : b);
   eina_iterator_free(it);
   ck_assert_int_eq(i, 2);

   a_with = efl_gfx_entity_geometry_get(a);
   b_with = efl_gfx_entity_geometry_get(b);

   efl_gfx_hint_cell_set(a, -1, -1, 1, 1);
   efl_gfx_hint_cell_set(b, -1, -1, 1, 1);
   efl_canvas_group_calculate(layout);
   a_without = efl_gfx_entity_geometry_get(a);
   b_without = efl_gfx_entity_geometry_get(b);

   ck_assert(eina_rectangle_equal(&a_with.rect, &a_without.rect));
   ck_assert(eina_rectangle_equal(&b_with.rect, &b_without.rect));
}
EFL_END_TEST

void efl_ui_test_box(TCase *tc)
{
   tcase_add_checked_fixture(tc, layout_setup, NULL);
   tcase_add_test(tc, efl_ui_box_class_check);
   tcase_add_test(tc, efl_ui_box_layout_update);
   tcase_add_test(tc, efl_ui_box_layout_update_pack);
   tcase_add_test(tc, efl_ui_box_size);
   tcase_add_test(tc, efl_ui_box_pack_unpack);
   tcase_add_test(tc, efl_ui_box_properties);
   tcase_add_test(tc, efl_ui_box_pack_end_at_construction);
   tcase_add_test(tc, efl_ui_box_internal);
   tcase_add_test(tc, efl_ui_box_focus_order);
   tcase_add_test(tc, efl_ui_box_child_taken_by_another_box);
   tcase_add_test(tc, efl_ui_box_child_taken_as_content);
   tcase_add_test(tc, efl_ui_box_child_taken_as_sub_object);
   tcase_add_test(tc, efl_ui_box_child_deleted_after_being_taken);
   tcase_add_test(tc, efl_ui_box_child_deleted_but_referenced);
   tcase_add_test(tc, efl_ui_box_radio_taken_leaves_the_group);
   tcase_add_test(tc, efl_ui_box_radio_taken_by_a_frame_leaves_the_group);
   tcase_add_test(tc, efl_ui_box_radio_failed_pack_keeps_the_group);
   tcase_add_test(tc, efl_ui_box_radio_fallback_taken_leaves_the_group);
   tcase_add_test(tc, efl_ui_box_unpack_and_pack_back);
   tcase_add_test(tc, efl_ui_box_ignores_hint_cell);
}
